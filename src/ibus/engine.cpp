// SPDX-License-Identifier: GPL-3.0-or-later
#include "../compose.h"
#include <ibus.h>
#include <array>
#include <string>

namespace {
    struct Word {
        std::string     keys;
        std::string     text;
        bool            raw    = false;
        bool            direct = false;
        guint           start  = 0;
        photon::Options options{};
    };

    struct PhotonEngine {
        IBusEngine parent;
        GSettings* settings;
        Word*      word;
        bool       fresh;
    };

    using PhotonEngineClass = IBusEngineClass;
    G_DEFINE_TYPE(PhotonEngine, photon_engine, IBUS_TYPE_ENGINE)

    PhotonEngine* self(IBusEngine* engine) {
        return reinterpret_cast<PhotonEngine*>(engine);
    }

    photon::Options options(GSettings* settings) {
        auto enabled = [settings](const char* name) { return g_settings_get_boolean(settings, name) != FALSE; };
        return {enabled("vni"),      enabled("free-marking"),           enabled("modern-style"), g_settings_get_int(settings, "w-mode"),
                enabled("brackets"), enabled("backspace-removes-tone"), enabled("auto-restore")};
    }

    void preedit(IBusEngine* engine, const std::string& text) {
        auto* value  = ibus_text_new_from_string(text.c_str());
        auto  length = ibus_text_get_length(value);
        if (length)
            ibus_text_append_attribute(value, IBUS_ATTR_TYPE_UNDERLINE, IBUS_ATTR_UNDERLINE_SINGLE, 0, length);
        auto mode = g_settings_get_boolean(self(engine)->settings, "commit-on-reset") ? IBUS_ENGINE_PREEDIT_COMMIT : IBUS_ENGINE_PREEDIT_CLEAR;
        ibus_engine_update_preedit_text_with_mode(engine, value, length, length != 0, mode);
    }

    void finish(IBusEngine* engine, bool commit) {
        auto& word = *self(engine)->word;
        if (!word.direct && !word.text.empty()) {
            preedit(engine, {});
            if (commit)
                ibus_engine_commit_text(engine, ibus_text_new_from_string(word.text.c_str()));
        }
        word = {};
    }

    void forget(IBusEngine* engine) {
        // IBus applies the preedit mode on reset and focus changes.
        *self(engine)->word = {};
        self(engine)->fresh = false;
    }

    bool restricted(IBusEngine* engine) {
        guint purpose, hints;
        ibus_engine_get_content_type(engine, &purpose, &hints);
        guint privateHints = IBUS_INPUT_HINT_PRIVATE;
#if IBUS_CHECK_VERSION(1, 5, 34)
        privateHints |= IBUS_INPUT_HINT_HIDDEN_TEXT;
#endif
        return purpose == IBUS_INPUT_PURPOSE_PASSWORD || purpose == IBUS_INPUT_PURPOSE_PIN || (hints & privateHints);
    }

    bool supportsDirect(IBusEngine* engine) {
        // Asynchronous clients may deliver the next key before acknowledging a commit.
        constexpr guint required = IBUS_CAP_SURROUNDING_TEXT | IBUS_CAP_SYNC_PROCESS_KEY;
        return (engine->client_capabilities & required) == required;
    }

    void requestText(IBusEngine* engine) {
        if (supportsDirect(engine) && g_settings_get_boolean(self(engine)->settings, "direct") && !restricted(engine))
            ibus_engine_get_surrounding_text(engine, nullptr, nullptr, nullptr);
    }

    void enable(IBusEngine* engine) {
        auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
        if (parent->enable)
            parent->enable(engine);
        requestText(engine);
    }

    void surrounding(IBusEngine* engine, IBusText* text, guint cursor, guint anchor) {
        auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
        if (parent->set_surrounding_text)
            parent->set_surrounding_text(engine, text, cursor, anchor);
        self(engine)->fresh = cursor == anchor && !restricted(engine);
    }

    bool confirmed(IBusEngine* engine, Word& word) {
        if (!self(engine)->fresh || !supportsDirect(engine))
            return false;
        IBusText* text = nullptr;
        guint     cursor, anchor;
        ibus_engine_get_surrounding_text(engine, &text, &cursor, &anchor);
        if (!text || cursor != anchor || cursor > ibus_text_get_length(text))
            return false;
        if (word.text.empty())
            word.start = cursor;
        if (cursor != word.start + g_utf8_strlen(word.text.c_str(), -1))
            return false;
        auto* begin = g_utf8_offset_to_pointer(text->text, word.start);
        return g_str_has_prefix(begin, word.text.c_str());
    }

    void replaceSuffix(IBusEngine* engine, const char* before, const char* after) {
        while (*before && *after && g_utf8_get_char(before) == g_utf8_get_char(after)) {
            before = g_utf8_next_char(before);
            after  = g_utf8_next_char(after);
        }
        int count = g_utf8_strlen(before, -1);
        if (count)
            ibus_engine_delete_surrounding_text(engine, -count, count);
        if (*after)
            ibus_engine_commit_text(engine, ibus_text_new_from_string(after));
    }

    void render(IBusEngine* engine) {
        auto&                                 word = *self(engine)->word;
        std::array<char, photon::maxKeys * 4> buffer{};
        auto                                  size = pv_compose(word.keys.data(), word.keys.size(), word.options.flags(word.raw), buffer.data(), buffer.size());
        std::string                           next(buffer.data(), size);
        if (!word.direct) {
            preedit(engine, next);
        } else if (word.text != next) {
            // A second edit needs a new surrounding-text report from the client.
            self(engine)->fresh = false;
            replaceSuffix(engine, word.text.c_str(), next.c_str());
        }
        word.text = std::move(next);
        if (word.text.empty())
            word = {};
    }

    bool accepts(guint key, const photon::Options& config) {
        if (key > 127)
            return false;
        if (g_ascii_isalpha(key))
            return true;
        return config.vni ? g_ascii_isdigit(key) : config.brackets && (key == '[' || key == ']');
    }

    bool edit(IBusEngine* engine, guint key, guint state) {
        auto& word = *self(engine)->word;
        if (word.direct && !confirmed(engine, word))
            forget(engine);
        if (key == IBUS_KEY_BackSpace && (state & IBUS_CONTROL_MASK) && !(state & IBUS_SHIFT_MASK) && !word.keys.empty()) {
            if (word.direct)
                replaceSuffix(engine, word.text.c_str(), "");
            finish(engine, false);
            self(engine)->fresh = false;
            return true;
        }
        if (state & IBUS_CONTROL_MASK)
            return false;
        if (key == IBUS_KEY_Escape && !word.keys.empty()) {
            word.raw = !word.raw;
        } else if (key == IBUS_KEY_BackSpace && !word.keys.empty()) {
            word.keys.push_back('\b');
        } else {
            if (word.keys.size() >= photon::maxKeys)
                finish(engine, true);
            if (word.keys.empty())
                word.options = options(self(engine)->settings);
            if (!accepts(key, word.options))
                return false;
            if (word.keys.empty()) {
                word.direct = g_settings_get_boolean(self(engine)->settings, "direct") && confirmed(engine, word);
                if (!word.direct && !(engine->client_capabilities & IBUS_CAP_PREEDIT_TEXT))
                    return false;
            }
            word.keys.push_back(static_cast<char>(key));
        }
        render(engine);
        return true;
    }

    gboolean processKey(IBusEngine* engine, guint key, guint, guint state) {
        if (state & (IBUS_RELEASE_MASK | IBUS_FORWARD_MASK))
            return FALSE;
        if (restricted(engine)) {
            finish(engine, false);
            self(engine)->fresh = false;
            return FALSE;
        }
        if (key == IBUS_KEY_Shift_L || key == IBUS_KEY_Shift_R || key == IBUS_KEY_Caps_Lock || key == IBUS_KEY_Control_L || key == IBUS_KEY_Control_R)
            return FALSE;
        constexpr guint shortcuts = IBUS_MOD1_MASK | IBUS_MOD4_MASK | IBUS_MOD5_MASK | IBUS_SUPER_MASK | IBUS_META_MASK | IBUS_HYPER_MASK;
        if (!(state & shortcuts) && edit(engine, key, state))
            return TRUE;
        auto& word = *self(engine)->word;
        // A passed-through separator can arrive after the next asynchronous commit.
        bool separator = !word.text.empty() && !(state & (shortcuts | IBUS_CONTROL_MASK)) && key >= ' ' && key <= '~' && !(key == ' ' && (state & IBUS_SHIFT_MASK));
        if (separator) {
            if (word.direct)
                ibus_engine_commit_text(engine, ibus_text_new_from_unichar(key));
            else
                word.text.push_back(static_cast<char>(key));
        }
        finish(engine, true);
        self(engine)->fresh = false;
        return separator;
    }

    void photon_engine_init(PhotonEngine* engine) {
        engine->word     = new Word;
        engine->settings = g_settings_new("local.photon.VNKey.IBus");
    }

    void photon_engine_class_init(PhotonEngineClass* klass) {
        klass->process_key_event = processKey;
        klass->enable            = enable;
        klass->set_capabilities  = [](IBusEngine* engine, guint caps) {
            auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
            if (parent->set_capabilities)
                parent->set_capabilities(engine, caps);
            self(engine)->fresh = false;
            requestText(engine);
        };
        klass->set_surrounding_text = surrounding;
        klass->reset                = forget;
        klass->focus_out            = [](IBusEngine* engine) {
            forget(engine);
            auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
            if (parent->focus_out)
                parent->focus_out(engine);
        };
        klass->disable = [](IBusEngine* engine) {
            finish(engine, false);
            forget(engine);
            auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
            if (parent->disable)
                parent->disable(engine);
        };
        G_OBJECT_CLASS(klass)->finalize = [](GObject* object) {
            auto* engine = self(IBUS_ENGINE(object));
            delete engine->word;
            g_object_unref(engine->settings);
            G_OBJECT_CLASS(photon_engine_parent_class)->finalize(object);
        };
    }
}

int main() {
    ibus_init();
    auto* bus = ibus_bus_new();
    if (!ibus_bus_is_connected(bus))
        return 1;
    g_signal_connect(bus, "disconnected", G_CALLBACK(+[](IBusBus*, gpointer) { ibus_quit(); }), nullptr);
    auto* factory = ibus_factory_new(ibus_bus_get_connection(bus));
    ibus_factory_add_engine(factory, "photon-vnkey", photon_engine_get_type());
    if (ibus_bus_request_name(bus, "org.freedesktop.IBus.PhotonVNKey", 0) != 1)
        return 1;
    ibus_main();
    g_object_unref(factory);
    g_object_unref(bus);
}
