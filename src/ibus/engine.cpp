// SPDX-License-Identifier: GPL-3.0-or-later
#include "../compose.h"
#include "../input-timing.h"
#include <optional>
#include <ibus.h>
#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifndef PV_IBUS_SETTINGS
#define PV_IBUS_SETTINGS "/usr/bin/ibus-photon-vnkey-settings"
#endif

namespace {
    constexpr size_t maxHistory    = 32;
    constexpr guint  forwardWaitMs = 40;
    constexpr gint64 bounceGuardUs = 200000;
    constexpr guint  evdevBsCode   = 14;

    enum class Mode { Auto, Surrounding, Backspace, Preedit };

    struct KeySpec {
        guint keyval     = 0;
        guint mods       = 0;
        bool  isModifier = false;
    };

    struct PendingKey {
        guint keyval  = 0;
        guint keycode = 0;
        guint state   = 0;
    };

    struct Segment {
        std::string keys;
        std::string text;
        bool        raw         = false;
        bool        isSeparator = false;
    };

    struct Word {
        photon::InputTiming      timing;
        std::optional<guint>     expectedCursor;
        guint                    expectedLength = 0;
        guint                    waitMs         = 0;
        std::string              keys;
        std::string              text;
        std::vector<std::string> states;
        std::vector<Segment>     history;
        Mode                     mode       = Mode::Auto;
        bool                     inlineText = true;
        bool                     raw        = false;
        photon::Options          options{};

        void clear() {
            keys.clear();
            text.clear();
            states.clear();
            raw = false;
        }

        void clearAll() {
            clear();
            history.clear();
        }

        void pushHistory(Segment seg) {
            if (seg.text.empty())
                return;
            if (history.size() >= maxHistory)
                history.erase(history.begin());
            history.push_back(std::move(seg));
        }
    };

    struct PhotonEngine {
        IBusEngine                                      parent;
        GSettings*                                      settings;
        Word*                                           word;
        IBusPropList*                                   props;
        IBusProperty*                                   methodProp;
        IBusProperty*                                   macroProp;
        std::vector<std::pair<std::string, std::string>>* shortcuts;
        std::string*                                    pendingCommit;
        std::vector<PendingKey>*                        pendingKeys;
        guint                                           pendingTimerId;
        bool                                            pendingActive;
        bool                                            focused;
        bool                                            focusBounce;
        bool                                            canvasFallback;
        bool                                            hasSelection;
        bool                                            surroundingUpdated;
        guint                                           pendingTapSym;
        gint64                                          lastReplaceUs;
        gint64                                          lastCommitUs;
        KeySpec                                         wordBreakKey;
        KeySpec                                         deleteWordKey;
        KeySpec                                         restoreKey;
        KeySpec                                         toggleMacroKey;
        KeySpec                                         toggleMethodKey;
    };

    using PhotonEngineClass = IBusEngineClass;
    G_DEFINE_TYPE(PhotonEngine, photon_engine, IBUS_TYPE_ENGINE)

    PhotonEngine* self(IBusEngine* engine) {
        return reinterpret_cast<PhotonEngine*>(engine);
    }

    bool isModifierKeyval(guint key) {
        switch (key) {
            case IBUS_KEY_Shift_L:
            case IBUS_KEY_Shift_R:
            case IBUS_KEY_Control_L:
            case IBUS_KEY_Control_R:
            case IBUS_KEY_Alt_L:
            case IBUS_KEY_Alt_R:
            case IBUS_KEY_Super_L:
            case IBUS_KEY_Super_R:
            case IBUS_KEY_Meta_L:
            case IBUS_KEY_Meta_R:
            case IBUS_KEY_Caps_Lock:
                return true;
            default:
                return false;
        }
    }

    KeySpec parseKeySpec(const char* raw) {
        KeySpec spec{};
        if (!raw || !*raw)
            return spec;
        std::string_view sv(raw);
        while (!sv.empty()) {
            auto             pos = sv.find('+');
            std::string_view tok = pos == std::string_view::npos ? sv : sv.substr(0, pos);
            if (pos != std::string_view::npos) {
                if (tok == "Control" || tok == "Ctrl")
                    spec.mods |= IBUS_CONTROL_MASK;
                else if (tok == "Alt")
                    spec.mods |= IBUS_MOD1_MASK;
                else if (tok == "Super")
                    spec.mods |= IBUS_SUPER_MASK;
                else if (tok == "Shift")
                    spec.mods |= IBUS_SHIFT_MASK;
                sv.remove_prefix(pos + 1);
            } else {
                std::string name(tok);
                spec.keyval = ibus_keyval_from_name(name.c_str());
                if (spec.keyval == IBUS_KEY_VoidSymbol)
                    spec.keyval = 0;
                break;
            }
        }
        spec.isModifier = spec.keyval != 0 && spec.mods == 0 && isModifierKeyval(spec.keyval);
        return spec;
    }

    bool matchesTap(guint sym, const KeySpec& bound) {
        return bound.keyval != 0 && bound.isModifier && sym == bound.keyval;
    }

    bool matchesPress(guint sym, guint state, const KeySpec& bound) {
        if (bound.keyval == 0 || bound.isModifier)
            return false;
        constexpr guint relevant = IBUS_CONTROL_MASK | IBUS_MOD1_MASK | IBUS_SUPER_MASK | IBUS_SHIFT_MASK;
        if ((state & relevant) != bound.mods)
            return false;
        if (sym < 128 && bound.keyval < 128 && g_ascii_isalpha(sym) && g_ascii_isalpha(bound.keyval))
            return g_ascii_tolower(sym) == g_ascii_tolower(bound.keyval);
        return sym == bound.keyval;
    }

    void syncHotkeys(PhotonEngine* e) {
        auto load = [e](const char* key) {
            gchar*  val  = g_settings_get_string(e->settings, key);
            KeySpec spec = parseKeySpec(val);
            g_free(val);
            return spec;
        };
        e->wordBreakKey    = load("word-break-key");
        e->deleteWordKey   = load("delete-word-key");
        e->restoreKey      = load("restore-key");
        e->toggleMacroKey  = load("toggle-macro-key");
        e->toggleMethodKey = load("toggle-method-key");
    }

    void syncShortcuts(PhotonEngine* e) {
        e->shortcuts->clear();
        GVariant* val = g_settings_get_value(e->settings, "shortcuts");
        if (!val)
            return;
        GVariantIter iter;
        const gchar* k = nullptr;
        const gchar* v = nullptr;
        g_variant_iter_init(&iter, val);
        while (g_variant_iter_next(&iter, "(&s&s)", &k, &v)) {
            if (k && *k && v && *v)
                e->shortcuts->emplace_back(k, v);
        }
        g_variant_unref(val);
    }

    void updateProperties(IBusEngine* engine) {
        auto* e = self(engine);
        if (!e->props)
            return;
        bool  vni    = g_settings_get_boolean(e->settings, "vni") != FALSE;
        bool  macros = g_settings_get_boolean(e->settings, "macros-enabled") != FALSE;
        auto* label  = ibus_text_new_from_string(vni ? "Kiểu gõ: VNI" : "Kiểu gõ: Telex");
        ibus_property_set_label(e->methodProp, label);
        ibus_property_set_state(e->macroProp, macros ? PROP_STATE_CHECKED : PROP_STATE_UNCHECKED);
        ibus_engine_update_property(engine, e->methodProp);
        ibus_engine_update_property(engine, e->macroProp);
    }

    gint64 sinceEditUs(const PhotonEngine* e) {
        gint64 latest = std::max(e->lastReplaceUs, e->lastCommitUs);
        if (latest == 0)
            return bounceGuardUs + 1;
        return g_get_monotonic_time() - latest;
    }

    glong popUtf8Tail(std::string& s, glong count) {
        glong removed = 0;
        while (removed < count && !s.empty()) {
            const char* prev = g_utf8_find_prev_char(s.c_str(), s.c_str() + s.size());
            if (!prev)
                break;
            s.resize(static_cast<size_t>(prev - s.c_str()));
            ++removed;
        }
        return removed;
    }

    void clearPending(PhotonEngine* e) {
        e->word->expectedCursor.reset();
        e->pendingActive = false;
        e->pendingCommit->clear();
        e->pendingKeys->clear();
        if (e->pendingTimerId) {
            g_source_remove(e->pendingTimerId);
            e->pendingTimerId = 0;
        }
    }

    bool restricted(IBusEngine* engine);

    void flushPending(IBusEngine* engine, bool commit = true) {
        auto* e = self(engine);
        if (!e->pendingActive)
            return;
        std::string             text = std::move(*e->pendingCommit);
        std::vector<PendingKey> keys = std::move(*e->pendingKeys);
        clearPending(e);
        if (restricted(engine)) {
            e->word->clearAll();
            e->surroundingUpdated = false;
            return;
        }
        if (!commit)
            return;
        if (!text.empty()) {
            e->lastCommitUs = g_get_monotonic_time();
            ibus_engine_commit_text(engine, ibus_text_new_from_string(text.c_str()));
        }
        for (const auto& k : keys) {
            ibus_engine_forward_key_event(engine, k.keyval, k.keycode, k.state);
            ibus_engine_forward_key_event(engine, k.keyval, k.keycode, k.state | IBUS_RELEASE_MASK);
        }
    }

    gboolean onPendingTimeout(gpointer data) {
        auto* engine      = IBUS_ENGINE(data);
        auto* e           = self(engine);
        e->pendingTimerId = 0;
        if (!e->focused && e->focusBounce && sinceEditUs(e) < bounceGuardUs) {
            e->pendingTimerId = g_timeout_add(10, onPendingTimeout, engine);
            return G_SOURCE_REMOVE;
        }
        if (e->focused && e->word->expectedCursor && !restricted(engine))
            e->word->timing.timeout(e->word->waitMs * 1000);
        flushPending(engine, e->focused);
        return G_SOURCE_REMOVE;
    }

    void schedulePending(IBusEngine* engine) {
        auto* e          = self(engine);
        e->pendingActive = true;
        if (e->pendingTimerId)
            g_source_remove(e->pendingTimerId);
        auto& word        = *e->word;
        word.waitMs       = word.expectedCursor ? (word.timing.waitUs(forwardWaitMs * 1000) + 999) / 1000 : forwardWaitMs;
        e->pendingTimerId = g_timeout_add(word.waitMs, onPendingTimeout, engine);
    }

    void forwardBackspaces(IBusEngine* engine, glong count) {
        for (glong i = 0; i < count; ++i) {
            ibus_engine_forward_key_event(engine, IBUS_KEY_BackSpace, evdevBsCode, 0);
            ibus_engine_forward_key_event(engine, IBUS_KEY_BackSpace, evdevBsCode, IBUS_RELEASE_MASK);
        }
    }

    void erasePendingChar(IBusEngine* engine) {
        auto* e = self(engine);
        if (popUtf8Tail(*e->pendingCommit, 1) == 0) {
            e->lastReplaceUs = g_get_monotonic_time();
            e->word->expectedCursor.reset();
            forwardBackspaces(engine, 1);
            schedulePending(engine);
        }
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
        if (word.inlineText && !word.text.empty()) {
            std::string text = word.text;
            word.clear();
            preedit(engine, {});
            if (commit) {
                self(engine)->lastCommitUs = g_get_monotonic_time();
                ibus_engine_commit_text(engine, ibus_text_new_from_string(text.c_str()));
            }
            return;
        }
        word.clear();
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

    bool supportsSurrounding(IBusEngine* engine) {
        return (engine->client_capabilities & IBUS_CAP_SURROUNDING_TEXT) != 0;
    }

    bool directEnabled(GSettings* settings) {
        if (!g_settings_get_boolean(settings, "direct"))
            return false;
        return g_settings_get_int(settings, "typing-mode") != 3;
    }

    void requestText(IBusEngine* engine) {
        if (supportsSurrounding(engine) && directEnabled(self(engine)->settings) && !restricted(engine))
            ibus_engine_get_surrounding_text(engine, nullptr, nullptr, nullptr);
    }

    bool isBlankSurrounding(const char* text) {
        if (!text)
            return true;
        const char* p = text;
        while (*p) {
            const gunichar c = g_utf8_get_char(p);
            if (!g_unichar_isspace(c) && c != 0x200B && c != 0xFEFF && c != 0x00A0)
                return false;
            p = g_utf8_next_char(p);
        }
        return true;
    }

    bool hasAutofillSelection(IBusEngine* engine) {
        if (!supportsSurrounding(engine) || !self(engine)->hasSelection)
            return false;
        IBusText* text   = nullptr;
        guint     cursor = 0, anchor = 0;
        ibus_engine_get_surrounding_text(engine, &text, &cursor, &anchor);
        if (!text || !text->text || cursor == anchor)
            return false;
        const guint len = ibus_text_get_length(text);
        if (cursor > len || anchor > len || cursor > anchor)
            return false;
        const char* base   = text->text;
        const char* pStart = g_utf8_offset_to_pointer(base, cursor);
        const char* pEnd   = g_utf8_offset_to_pointer(base, anchor);
        if (std::string_view(pStart, static_cast<size_t>(pEnd - pStart)).find('\n') != std::string_view::npos)
            return false;
        guint purpose = 0, hints = 0;
        ibus_engine_get_content_type(engine, &purpose, &hints);
        if (purpose == IBUS_INPUT_PURPOSE_URL)
            return true;
        return std::string_view(base).find('\n') == std::string_view::npos && anchor == len;
    }

    bool endsWithBeforeCursor(IBusText* text, guint cursor, const std::string& suffix) {
        if (!text || !text->text || cursor > ibus_text_get_length(text))
            return false;
        glong len = g_utf8_strlen(suffix.c_str(), -1);
        if (static_cast<guint>(len) > cursor)
            return false;
        const char* begin = g_utf8_offset_to_pointer(text->text, cursor - len);
        return g_str_has_prefix(begin, suffix.c_str());
    }

    bool deletePreviousWord(IBusEngine* engine) {
        if (!supportsSurrounding(engine) || self(engine)->canvasFallback)
            return false;
        IBusText* text   = nullptr;
        guint     cursor = 0, anchor = 0;
        ibus_engine_get_surrounding_text(engine, &text, &cursor, &anchor);
        if (!text || !text->text || cursor != anchor || cursor == 0 || cursor > ibus_text_get_length(text))
            return false;
        const char* base = text->text;
        const char* end  = g_utf8_offset_to_pointer(base, cursor);
        const char* pos  = end;
        while (pos > base) {
            const char* prev = g_utf8_prev_char(pos);
            if (!g_unichar_isspace(g_utf8_get_char(prev)))
                break;
            pos = prev;
        }
        if (pos > base) {
            const char* prev   = g_utf8_prev_char(pos);
            const bool  isWord = g_unichar_isalnum(g_utf8_get_char(prev)) || *prev == '_';
            pos                = prev;
            while (pos > base) {
                prev             = g_utf8_prev_char(pos);
                const gunichar c = g_utf8_get_char(prev);
                if (g_unichar_isspace(c) || (g_unichar_isalnum(c) || c == '_') != isWord)
                    break;
                pos = prev;
            }
        }
        const auto erase = g_utf8_strlen(pos, end - pos);
        if (erase <= 0)
            return false;
        self(engine)->lastReplaceUs      = g_get_monotonic_time();
        self(engine)->surroundingUpdated = false;
        ibus_engine_delete_surrounding_text(engine, -erase, erase);
        return true;
    }

    void popHistoryWord(Word& word) {
        while (!word.history.empty() && word.history.back().isSeparator && word.history.back().text == " ")
            word.history.pop_back();
        if (word.history.empty())
            return;
        if (!word.history.back().isSeparator) {
            word.history.pop_back();
            return;
        }
        while (!word.history.empty() && word.history.back().isSeparator && word.history.back().text != " ")
            word.history.pop_back();
    }

    bool hasSurroundingCheck(IBusEngine* engine) {
        auto* e = self(engine);
        return !e->canvasFallback && e->word->mode == Mode::Surrounding && supportsSurrounding(engine) && e->surroundingUpdated;
    }

    bool popSeparatorForBackspace(IBusEngine* engine) {
        auto* e    = self(engine);
        auto& word = *e->word;
        if (word.inlineText || word.history.empty() || !word.history.back().isSeparator)
            return false;
        const auto& sep = word.history.back();
        if (hasSurroundingCheck(engine)) {
            std::string expected = sep.text;
            if (word.history.size() >= 2 && !word.history[word.history.size() - 2].isSeparator)
                expected = word.history[word.history.size() - 2].text + expected;
            IBusText* text   = nullptr;
            guint     cursor = 0, anchor = 0;
            ibus_engine_get_surrounding_text(engine, &text, &cursor, &anchor);
            if (!text || cursor != anchor || !endsWithBeforeCursor(text, cursor, expected)) {
                word.history.clear();
                return false;
            }
        }
        word.history.pop_back();
        if (!word.history.empty() && !word.history.back().isSeparator) {
            auto prev   = std::move(word.history.back());
            word.history.pop_back();
            word.keys   = std::move(prev.keys);
            word.text   = std::move(prev.text);
            word.raw    = prev.raw;
            word.states = {word.text};
        }
        return true;
    }

    void beginWord(IBusEngine* engine) {
        auto* e    = self(engine);
        auto& word = *e->word;
        word.options = options(e->settings);
        int configured = g_settings_get_int(e->settings, "typing-mode");
        if (!g_settings_get_boolean(e->settings, "direct"))
            configured = 3;
        word.mode = static_cast<Mode>(configured);
        const bool hasText = supportsSurrounding(engine) && !e->hasSelection;
        if (word.mode == Mode::Auto) {
            if (e->canvasFallback)
                word.mode = Mode::Preedit;
            else if (hasText)
                word.mode = Mode::Surrounding;
            else
                word.mode = Mode::Preedit;
        }
        word.inlineText = word.mode == Mode::Preedit || (word.mode == Mode::Surrounding && !hasText);
    }

    void expectDeletion(IBusEngine* engine, glong count) {
        auto* e    = self(engine);
        auto& word = *e->word;
        word.expectedCursor.reset();
        if (e->pendingActive || !supportsSurrounding(engine) || !e->surroundingUpdated)
            return;
        IBusText* text   = nullptr;
        guint     cursor = 0, anchor = 0;
        ibus_engine_get_surrounding_text(engine, &text, &cursor, &anchor);
        if (count > cursor || cursor != anchor || !endsWithBeforeCursor(text, cursor, word.text))
            return;
        word.expectedCursor = cursor - count;
        word.expectedLength = ibus_text_get_length(text) - count;
    }

    void replaceText(IBusEngine* engine, const std::string& next) {
        auto* e    = self(engine);
        auto& word = *e->word;
        if (word.inlineText) {
            word.text = next;
            preedit(engine, next);
            return;
        }
        if (word.text == next)
            return;
        size_t common = 0;
        while (common < word.text.size() && common < next.size() && word.text[common] == next[common])
            ++common;
        while (common && common < next.size() && (next[common] & 0xc0) == 0x80)
            --common;
        const glong       erase  = g_utf8_strlen(word.text.c_str() + common, -1);
        const std::string suffix = common < next.size() ? next.substr(common) : std::string();
        if (!word.text.empty())
            word.states.push_back(word.text);
        if (word.mode == Mode::Backspace && erase > 0)
            expectDeletion(engine, erase);
        e->surroundingUpdated = false;
        if (word.mode == Mode::Backspace) {
            if (erase > 0 || e->pendingActive) {
                const bool wasPending = e->pendingActive;
                glong      extraErase = erase;
                if (wasPending)
                    extraErase -= popUtf8Tail(*e->pendingCommit, erase);
                if (extraErase > 0) {
                    if (!wasPending && hasAutofillSelection(engine))
                        ++extraErase;
                    e->lastReplaceUs = g_get_monotonic_time();
                    forwardBackspaces(engine, extraErase);
                    schedulePending(engine);
                }
                *e->pendingCommit += suffix;
            } else if (!suffix.empty()) {
                e->lastCommitUs = g_get_monotonic_time();
                ibus_engine_commit_text(engine, ibus_text_new_from_string(suffix.c_str()));
            }
        } else {
            if (erase > 0) {
                e->lastReplaceUs = g_get_monotonic_time();
                ibus_engine_delete_surrounding_text(engine, -erase, erase);
            }
            if (!suffix.empty()) {
                e->lastCommitUs = g_get_monotonic_time();
                ibus_engine_commit_text(engine, ibus_text_new_from_string(suffix.c_str()));
            }
        }
        word.text = next;
    }

    void render(IBusEngine* engine) {
        auto&                                 word = *self(engine)->word;
        std::array<char, photon::maxKeys * 4> buffer{};
        auto                                  size = pv_compose(word.keys.data(), word.keys.size(), word.options.flags(word.raw), buffer.data(), buffer.size());
        std::string                           next(buffer.data(), size);
        replaceText(engine, next);
        if (word.text.empty())
            word.clear();
    }

    bool expandMacro(IBusEngine* engine) {
        auto* e    = self(engine);
        auto& word = *e->word;
        if (!g_settings_get_boolean(e->settings, "macros-enabled") || word.keys.empty())
            return false;
        const bool exact = g_settings_get_boolean(e->settings, "case-sensitive") != FALSE;
        for (const auto& [k, v] : *e->shortcuts) {
            bool match = exact ? k == word.keys : g_ascii_strcasecmp(k.c_str(), word.keys.c_str()) == 0;
            if (match) {
                if (v.find_first_of("\r\n") != std::string::npos) {
                    guint purpose, hints;
                    ibus_engine_get_content_type(engine, &purpose, &hints);
                    if (purpose == IBUS_INPUT_PURPOSE_TERMINAL)
                        return false;
                }
                replaceText(engine, v);
                return true;
            }
        }
        return false;
    }

    void toggleRaw(IBusEngine* engine) {
        auto& word = *self(engine)->word;
        if (word.keys.empty())
            return;
        word.raw = !word.raw;
        render(engine);
    }

    bool accepts(guint key, const photon::Options& config) {
        if (key > 127)
            return false;
        if (g_ascii_isalpha(key))
            return true;
        return config.vni ? g_ascii_isdigit(key) : config.brackets && (key == '[' || key == ']' || key == '{' || key == '}');
    }

    void validateSurroundingBeforeEdit(IBusEngine* engine, guint key) {
        auto* e    = self(engine);
        auto& word = *e->word;
        if (e->canvasFallback && supportsSurrounding(engine) && e->surroundingUpdated) {
            IBusText* text   = nullptr;
            guint     cursor = 0, anchor = 0;
            ibus_engine_get_surrounding_text(engine, &text, &cursor, &anchor);
            if (text && !isBlankSurrounding(text->text))
                e->canvasFallback = false;
        }
        if (word.inlineText || word.text.empty() || !hasSurroundingCheck(engine))
            return;
        IBusText* text   = nullptr;
        guint     cursor = 0, anchor = 0;
        ibus_engine_get_surrounding_text(engine, &text, &cursor, &anchor);
        if (!text || cursor > ibus_text_get_length(text)) {
            word.clearAll();
            return;
        }
        if (cursor != anchor) {
            word.clearAll();
            return;
        }
        if (endsWithBeforeCursor(text, cursor, word.text))
            return;
        for (const auto& state : word.states) {
            if (endsWithBeforeCursor(text, cursor, state))
                return;
        }
        // Canvas editors (Google Docs/Sheets/Slides) clear their hidden contenteditable right after a commit.
        if (word.mode == Mode::Surrounding && key != IBUS_KEY_Return
            && g_utf8_strlen(word.text.c_str(), -1) == 1 && isBlankSurrounding(text->text)) {
            e->canvasFallback = true;
            word.mode         = Mode::Backspace;
            return;
        }
        word.clearAll();
    }

    gboolean processKey(IBusEngine* engine, guint key, guint keycode, guint state) {
        auto* e    = self(engine);
        auto& word = *e->word;
        if (state & IBUS_FORWARD_MASK)
            return FALSE;
        if (state & IBUS_RELEASE_MASK) {
            if (e->pendingTapSym != 0 && key == e->pendingTapSym) {
                e->pendingTapSym = 0;
                if (matchesTap(key, e->wordBreakKey)) {
                    finish(engine, true);
                    word.history.clear();
                } else if (matchesTap(key, e->restoreKey)) {
                    toggleRaw(engine);
                } else if (matchesTap(key, e->toggleMethodKey)) {
                    finish(engine, true);
                    word.history.clear();
                    g_settings_set_boolean(e->settings, "vni", !g_settings_get_boolean(e->settings, "vni"));
                } else if (matchesTap(key, e->toggleMacroKey)) {
                    g_settings_set_boolean(e->settings, "macros-enabled", !g_settings_get_boolean(e->settings, "macros-enabled"));
                }
            }
            return FALSE;
        }
        if (restricted(engine)) {
            e->pendingTapSym = 0;
            clearPending(e);
            finish(engine, false);
            word.history.clear();
            e->surroundingUpdated = false;
            return FALSE;
        }
        if (isModifierKeyval(key)) {
            if (matchesTap(key, e->wordBreakKey) || matchesTap(key, e->restoreKey)
                || matchesTap(key, e->toggleMethodKey) || matchesTap(key, e->toggleMacroKey))
                e->pendingTapSym = key;
            else
                e->pendingTapSym = 0;
            return FALSE;
        }
        e->pendingTapSym = 0;
        if (e->pendingActive && !e->pendingKeys->empty()) {
            e->pendingKeys->push_back({key, keycode, state});
            return TRUE;
        }
        if (matchesPress(key, state, e->toggleMethodKey)) {
            finish(engine, true);
            word.history.clear();
            g_settings_set_boolean(e->settings, "vni", !g_settings_get_boolean(e->settings, "vni"));
            return TRUE;
        }
        if (matchesPress(key, state, e->toggleMacroKey)) {
            g_settings_set_boolean(e->settings, "macros-enabled", !g_settings_get_boolean(e->settings, "macros-enabled"));
            return TRUE;
        }
        if (matchesPress(key, state, e->wordBreakKey)) {
            finish(engine, true);
            word.history.clear();
            return TRUE;
        }
        if (matchesPress(key, state, e->deleteWordKey)) {
            const bool isNativeCtrlBs = key == IBUS_KEY_BackSpace && (state & (IBUS_CONTROL_MASK | IBUS_SHIFT_MASK | IBUS_MOD1_MASK | IBUS_SUPER_MASK)) == IBUS_CONTROL_MASK;
            if (!word.text.empty()) {
                if (word.inlineText) {
                    word.clearAll();
                    preedit(engine, {});
                    return TRUE;
                }
                validateSurroundingBeforeEdit(engine, key);
                if (!word.text.empty() && (word.mode == Mode::Surrounding || (word.mode == Mode::Backspace && !isNativeCtrlBs))) {
                    replaceText(engine, "");
                    word.clear();
                    return TRUE;
                }
                word.clear();
                if (e->pendingActive) {
                    e->pendingKeys->push_back({key, keycode, state});
                    return TRUE;
                }
                return FALSE;
            }
            if (deletePreviousWord(engine)) {
                popHistoryWord(word);
                return TRUE;
            }
            if (!word.inlineText && word.mode == Mode::Backspace)
                popHistoryWord(word);
            if (e->pendingActive) {
                e->pendingKeys->push_back({key, keycode, state});
                return TRUE;
            }
            return FALSE;
        }
        if (matchesPress(key, state, e->restoreKey) && !word.keys.empty()) {
            validateSurroundingBeforeEdit(engine, key);
            if (!word.keys.empty()) {
                toggleRaw(engine);
                return TRUE;
            }
        }
        constexpr guint shortcuts = IBUS_CONTROL_MASK | IBUS_MOD1_MASK | IBUS_MOD4_MASK | IBUS_MOD5_MASK | IBUS_SUPER_MASK | IBUS_META_MASK | IBUS_HYPER_MASK;
        if (state & shortcuts) {
            finish(engine, true);
            word.history.clear();
            e->surroundingUpdated = false;
            if (e->pendingActive) {
                e->pendingKeys->push_back({key, keycode, state});
                return TRUE;
            }
            return FALSE;
        }
        validateSurroundingBeforeEdit(engine, key);
        // Let BackSpace clear an active address-bar autocomplete selection without erasing the last typed letter.
        if (key == IBUS_KEY_BackSpace && !word.inlineText && !e->pendingActive && hasAutofillSelection(engine))
            return FALSE;
        if (key == IBUS_KEY_BackSpace && word.keys.empty()) {
            if (popSeparatorForBackspace(engine)) {
                if (e->pendingActive) {
                    erasePendingChar(engine);
                    return TRUE;
                }
                return FALSE;
            }
            if (!word.inlineText && !word.history.empty() && !word.history.back().isSeparator) {
                bool ok = true;
                if (hasSurroundingCheck(engine)) {
                    IBusText* text   = nullptr;
                    guint     cursor = 0, anchor = 0;
                    ibus_engine_get_surrounding_text(engine, &text, &cursor, &anchor);
                    ok = text && cursor == anchor && endsWithBeforeCursor(text, cursor, word.history.back().text);
                }
                if (ok) {
                    auto prev   = std::move(word.history.back());
                    word.history.pop_back();
                    word.keys   = std::move(prev.keys);
                    word.text   = std::move(prev.text);
                    word.raw    = prev.raw;
                    word.states = {word.text};
                } else {
                    word.history.clear();
                }
            }
        }
        if (key == IBUS_KEY_BackSpace && !word.keys.empty()) {
            word.keys.push_back('\b');
            render(engine);
            return TRUE;
        }
        if (word.keys.size() >= photon::maxKeys) {
            finish(engine, true);
            word.history.clear();
        }
        const photon::Options activeOpts = word.keys.empty() ? options(e->settings) : word.options;
        if (accepts(key, activeOpts)) {
            if (word.keys.empty()) {
                beginWord(engine);
                if (word.inlineText && !(engine->client_capabilities & IBUS_CAP_PREEDIT_TEXT))
                    return FALSE;
            }
            word.keys.push_back(static_cast<char>(key));
            render(engine);
            return TRUE;
        }
        const bool isSep = (key == IBUS_KEY_space && !(state & IBUS_SHIFT_MASK))
            || (key >= '!' && key <= '~' && (g_ascii_ispunct(key) || g_ascii_isdigit(key)));
        bool expanded = false;
        if (key == IBUS_KEY_space || key == IBUS_KEY_Return || (key < 128 && g_ascii_ispunct(key)))
            expanded = expandMacro(engine);
        if (isSep && !word.inlineText) {
            if (expanded) {
                word.history.clear();
            } else {
                if (!word.text.empty())
                    word.pushHistory({word.keys, word.text, word.raw, false});
                if (!word.history.empty()) {
                    const char sepChar = key == IBUS_KEY_space ? ' ' : static_cast<char>(key);
                    word.pushHistory({std::string(1, sepChar), std::string(1, sepChar), false, true});
                }
            }
        } else {
            word.history.clear();
        }
        // Keep separators ordered with commits when finishing a word.
        const bool commitSep = !word.text.empty() && key >= ' ' && key <= '~' && !(key == ' ' && (state & IBUS_SHIFT_MASK));
        if (e->pendingActive) {
            finish(engine, true);
            if (isSep)
                e->pendingCommit->push_back(key == IBUS_KEY_space ? ' ' : static_cast<char>(key));
            else if (key == IBUS_KEY_BackSpace)
                erasePendingChar(engine);
            else
                e->pendingKeys->push_back({key, keycode, state});
            return TRUE;
        }
        if (commitSep) {
            if (!word.inlineText) {
                e->lastCommitUs = g_get_monotonic_time();
                ibus_engine_commit_text(engine, ibus_text_new_from_unichar(key));
            } else {
                word.text.push_back(static_cast<char>(key));
            }
        }
        finish(engine, true);
        e->surroundingUpdated = false;
        return commitSep;
    }

    void enable(IBusEngine* engine) {
        auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
        if (parent->enable)
            parent->enable(engine);
        auto* e    = self(engine);
        e->focused = true;
        if (e->props) {
            ibus_engine_register_properties(engine, e->props);
            updateProperties(engine);
        }
        requestText(engine);
    }

    void focusIn(IBusEngine* engine) {
        auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
        if (parent->focus_in)
            parent->focus_in(engine);
        auto*      e          = self(engine);
        e->focused            = true;
        const bool keepBounce = e->focusBounce && sinceEditUs(e) < bounceGuardUs;
        e->focusBounce        = false;
        if (!keepBounce) {
            clearPending(e);
            e->word->clearAll();
            e->word->timing       = {};
            e->canvasFallback     = false;
            e->hasSelection       = false;
            e->surroundingUpdated = false;
        }
        requestText(engine);
    }

    void surrounding(IBusEngine* engine, IBusText* text, guint cursor, guint anchor) {
        auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
        if (parent->set_surrounding_text)
            parent->set_surrounding_text(engine, text, cursor, anchor);
        auto* e               = self(engine);
        e->hasSelection       = cursor != anchor;
        e->surroundingUpdated = !restricted(engine);
        auto& word            = *e->word;
        if (e->pendingActive && e->focused && e->surroundingUpdated && text && word.expectedCursor && cursor == anchor && cursor == *word.expectedCursor &&
            ibus_text_get_length(text) == word.expectedLength) {
            word.timing.observed(g_get_monotonic_time() - e->lastReplaceUs);
            word.expectedCursor.reset();
            if (e->pendingTimerId)
                g_source_remove(e->pendingTimerId);
            e->pendingTimerId = g_idle_add(onPendingTimeout, engine);
        }
    }

    void reset(IBusEngine* engine) {
        auto* e          = self(engine);
        auto& word       = *e->word;
        e->pendingTapSym = 0;
        if (!word.inlineText && (word.mode == Mode::Backspace || word.mode == Mode::Surrounding)
            && (!word.keys.empty() || !word.history.empty() || e->pendingActive)
            && sinceEditUs(e) < bounceGuardUs) {
            // Firefox/Google Docs bounces Reset/FocusOut right after CommitText without sending SetSurroundingText
            // and ignores DeleteSurroundingText. Finish the active word via Backspace and use Preedit next.
            if (word.mode == Mode::Surrounding && !e->surroundingUpdated && !word.keys.empty()) {
                e->canvasFallback = true;
                word.mode         = Mode::Backspace;
            }
            e->focusBounce = true;
            return;
        }
        const bool commit = g_settings_get_boolean(e->settings, "commit-on-reset") != FALSE;
        flushPending(engine, commit);
        // IBus applies the preedit mode on reset; clear our state without double-committing preedit.
        word.clearAll();
        e->focusBounce        = false;
        e->surroundingUpdated = false;
    }

    void focusOut(IBusEngine* engine) {
        auto* e          = self(engine);
        auto& word       = *e->word;
        e->focused       = false;
        e->pendingTapSym = 0;
        if (!word.inlineText && (word.mode == Mode::Backspace || word.mode == Mode::Surrounding)
            && (!word.keys.empty() || !word.history.empty() || e->pendingActive)
            && sinceEditUs(e) < bounceGuardUs) {
            if (word.mode == Mode::Surrounding && !e->surroundingUpdated && !word.keys.empty()) {
                e->canvasFallback = true;
                word.mode         = Mode::Backspace;
            }
            e->focusBounce = true;
        } else {
            flushPending(engine, false);
            word.clearAll();
            e->focusBounce        = false;
            e->hasSelection       = false;
            e->surroundingUpdated = false;
        }
        auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
        if (parent->focus_out)
            parent->focus_out(engine);
    }

    void disable(IBusEngine* engine) {
        auto* e          = self(engine);
        e->focused       = false;
        e->pendingTapSym = 0;
        flushPending(engine, false);
        finish(engine, false);
        e->word->clearAll();
        e->focusBounce        = false;
        e->canvasFallback     = false;
        e->hasSelection       = false;
        e->surroundingUpdated = false;
        auto* parent          = IBUS_ENGINE_CLASS(photon_engine_parent_class);
        if (parent->disable)
            parent->disable(engine);
    }

    void propertyActivate(IBusEngine* engine, const gchar* name, guint) {
        if (!name)
            return;
        auto*            e = self(engine);
        std::string_view prop(name);
        if (prop == "photon-vnkey-method") {
            finish(engine, true);
            e->word->history.clear();
            g_settings_set_boolean(e->settings, "vni", !g_settings_get_boolean(e->settings, "vni"));
        } else if (prop == "photon-vnkey-macro") {
            g_settings_set_boolean(e->settings, "macros-enabled", !g_settings_get_boolean(e->settings, "macros-enabled"));
        } else if (prop == "photon-vnkey-settings") {
            g_spawn_command_line_async(PV_IBUS_SETTINGS, nullptr);
        }
    }

    void onSettingsChanged(GSettings*, const gchar* key, gpointer data) {
        auto*            engine = IBUS_ENGINE(data);
        auto*            e      = self(engine);
        std::string_view name(key ? key : "");
        if (name == "direct" || name == "typing-mode") {
            requestText(engine);
        } else if (name == "vni" || name == "macros-enabled") {
            updateProperties(engine);
        } else if (name == "shortcuts") {
            syncShortcuts(e);
        } else if (name.size() >= 4 && name.substr(name.size() - 4) == "-key") {
            syncHotkeys(e);
        }
    }

    void photon_engine_init(PhotonEngine* engine) {
        engine->word               = new Word;
        engine->shortcuts          = new std::vector<std::pair<std::string, std::string>>;
        engine->pendingCommit      = new std::string;
        engine->pendingKeys        = new std::vector<PendingKey>;
        engine->settings           = g_settings_new("local.photon.VNKey.IBus");
        engine->pendingTimerId     = 0;
        engine->pendingActive      = false;
        engine->focused            = false;
        engine->focusBounce        = false;
        engine->canvasFallback     = false;
        engine->hasSelection       = false;
        engine->surroundingUpdated = false;
        engine->pendingTapSym      = 0;
        engine->lastReplaceUs      = 0;
        engine->lastCommitUs       = 0;

        engine->props      = ibus_prop_list_new();
        g_object_ref_sink(engine->props);
        engine->methodProp = ibus_property_new("photon-vnkey-method", PROP_TYPE_NORMAL, ibus_text_new_from_string("Kiểu gõ: Telex"),
                                               nullptr, ibus_text_new_from_string("Đổi nhanh Telex / VNI"), TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
        engine->macroProp  = ibus_property_new("photon-vnkey-macro", PROP_TYPE_TOGGLE, ibus_text_new_from_string("Gõ tắt"),
                                               nullptr, ibus_text_new_from_string("Bật hoặc tắt bảng gõ tắt"), TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
        auto* settingsProp = ibus_property_new("photon-vnkey-settings", PROP_TYPE_NORMAL, ibus_text_new_from_string("Cài đặt Photon VNKey"),
                                               "preferences-system", ibus_text_new_from_string("Mở cửa sổ cài đặt Photon VNKey"), TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
        ibus_prop_list_append(engine->props, engine->methodProp);
        ibus_prop_list_append(engine->props, engine->macroProp);
        ibus_prop_list_append(engine->props, settingsProp);

        syncHotkeys(engine);
        syncShortcuts(engine);
        g_signal_connect(engine->settings, "changed", G_CALLBACK(onSettingsChanged), engine);
    }

    void photon_engine_class_init(PhotonEngineClass* klass) {
        klass->process_key_event = processKey;
        klass->enable            = enable;
        klass->focus_in          = focusIn;
        klass->set_capabilities  = [](IBusEngine* engine, guint caps) {
            auto* parent = IBUS_ENGINE_CLASS(photon_engine_parent_class);
            if (parent->set_capabilities)
                parent->set_capabilities(engine, caps);
            auto* e               = self(engine);
            e->hasSelection       = false;
            e->surroundingUpdated = false;
            requestText(engine);
        };
        klass->set_surrounding_text = surrounding;
        klass->reset                = reset;
        klass->focus_out            = focusOut;
        klass->disable              = disable;
        klass->property_activate    = propertyActivate;
        G_OBJECT_CLASS(klass)->finalize = [](GObject* object) {
            auto* e = self(IBUS_ENGINE(object));
            clearPending(e);
            delete e->word;
            delete e->shortcuts;
            delete e->pendingCommit;
            delete e->pendingKeys;
            if (e->props)
                g_object_unref(e->props);
            g_object_unref(e->settings);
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
