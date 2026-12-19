// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"
#include <fcitx/action.h>
#include <fcitx/instance.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/userinterfacemanager.h>
#include <fcitx-config/iniparser.h>
#include <fcitx-config/configuration.h>
#include <fcitx-utils/misc.h>
#include <glib.h>
#include <algorithm>
#include <array>
#include <string>

extern "C" size_t pv_compose(const char *, size_t, uint32_t, char *, size_t);

namespace fcitx {
namespace {
constexpr auto file = "conf/photon-vnkey.conf";
constexpr size_t maxKeys = 64;
FCITX_CONFIGURATION(Pair,
    Option<std::string> key{this, "Key", "Key", ""};
    Option<std::string> value{this, "Value", "Value", ""};);
FCITX_CONFIGURATION(Settings,
    Option<bool> vni{this, "VNI", "VNI", false};
    Option<bool> preedit{this, "Preedit", "Gạch chân", false};
    Option<bool> freeTone{this, "FreeMarking", "Bỏ dấu tự do", true};
    Option<bool> modern{this, "ModernStyle", "Dấu kiểu mới", true};
    Option<bool> toneFirst{this, "BackspaceRemovesTone", "Xóa dấu trước", false};
    Option<int, IntConstrain> w{this, "WMode", "W → ư", 1, IntConstrain(0,2)};
    Option<bool> brackets{this, "Brackets", "[ ] → ơ ư", false};
    Option<bool> restore{this, "RestoreRaw", "Esc khôi phục phím gốc", true};
    Option<bool> macros{this, "MacrosEnabled", "Gõ tắt", false};
    Option<bool> exact{this, "CaseSensitive", "Phân biệt hoa thường", true};
    Option<std::vector<Pair>> table{this, "Shortcuts", "Bảng gõ tắt", {}};
    Option<std::vector<Pair>> apps{this, "Applications", "Ứng dụng", {}};);

struct Word : InputContextProperty {
    std::string keys, text;
    bool preedit = false;
    bool inlineText = false;
    size_t      commandLength = 0;
    void        clear() {
        keys.clear();
        text.clear();
        commandLength = 0;
    }
};

void show(InputContext *ic, const Word &word) {
    Text text;
    if (!word.text.empty()) {
        text.append(word.text, word.preedit ? TextFormatFlag::Underline : TextFormatFlag::NoFlag);
        text.setCursor(text.textLength());
    }
    if (ic->capabilityFlags().test(CapabilityFlag::Preedit))
        ic->inputPanel().setClientPreedit(text);
    else
        ic->inputPanel().setPreedit(text);
    ic->updatePreedit();
    ic->updateUserInterface(UserInterfaceComponent::InputPanel);
}

void finish(InputContext *ic, Word &word, bool commit = true) {
    if (word.inlineText && !word.text.empty()) {
        const auto text = word.text;
        word.clear();
        show(ic, word);
        if (commit) ic->commitString(text);
    }
    word.clear();
}

// A cursor move must not turn the previous word into a deletion at a new location.
bool matches(InputContext *ic, const std::string &old) {
    const auto &s = ic->surroundingText();
    if (!s.isValid() || s.cursor() != s.anchor()) return false;
    const auto &line = s.text();
    const auto end = size_t(g_utf8_offset_to_pointer(line.c_str(), s.cursor()) - line.c_str());
    return end >= old.size() && line.compare(end - old.size(), old.size(), old) == 0;
}

void replaceText(InputContext *ic, Word &word, const std::string &next) {
    if (!word.inlineText) {
        size_t common = 0;
        while (common < word.text.size() && common < next.size() && word.text[common] == next[common])
            ++common;
        while (common && common < next.size() && (next[common] & 0xc0) == 0x80) --common;
        const auto erase = g_utf8_strlen(word.text.c_str() + common, -1);
        if (erase) ic->deleteSurroundingText(-erase, erase);
        if (common < next.size()) ic->commitString(next.substr(common));
    }
    word.text = next;
    if (word.inlineText) show(ic, word);
}

class Photon final : public InputMethodEngineV2 {
    Settings settings;
    FactoryFor<Word> words{[](InputContext &) { return new Word; }};
    SimpleAction method, macro, preferences;
    std::vector<ScopedConnection> connections;
    Instance *instance;

    void refresh() {
        method.setShortText(*settings.vni ? "Chuyển sang Telex" : "Chuyển sang VNI");
        macro.setShortText(*settings.macros ? "✓ Gõ tắt" : "Gõ tắt");
        instance->inputContextManager().foreachFocused([](InputContext *ic) {
            ic->updateUserInterface(UserInterfaceComponent::StatusArea);
            return true;
        });
    }

    void save() {
        safeSaveAsIni(settings, file);
        refresh();
    }

    unsigned flags() const {
        return (*settings.vni ? 1 : 0) | (*settings.freeTone ? 0 : 2) | (*settings.modern ? 0 : 4)
            | (*settings.w == 1 ? 8 : *settings.w == 2 ? 16 : 0) | (*settings.brackets ? 32 : 0)
            | (*settings.toneFirst ? 64 : 0);
    }

    void begin(InputContext *ic, Word &word) const {
        word.preedit = *settings.preedit;
        for (const auto &rule : *settings.apps) {
            if (*rule.key == ic->program()) {
                word.preedit = *rule.value == "Preedit";
                break;
            }
        }
        // Clients without surrounding text cannot safely replace committed characters.
        word.inlineText = word.preedit || !ic->capabilityFlags().test(CapabilityFlag::SurroundingText)
            || !ic->surroundingText().isValid();
    }

    void expand(InputContext *ic, Word &word) const {
        if (!*settings.macros || word.keys.empty()) return;
        for (const auto &row : *settings.table) {
            const auto &key = *row.key;
            if (key.empty() || row.value->empty()) continue;
            bool match = *settings.exact ? key == word.keys : !g_ascii_strcasecmp(key.c_str(), word.keys.c_str());
            if (match) {
                replaceText(ic, word, *row.value);
                break;
            }
        }
    }

public:
    explicit Photon(Instance *owner) : instance(owner) {
        instance->inputContextManager().registerProperty("PhotonVNKeyState", &words);
        auto &ui = instance->userInterfaceManager();
        ui.registerAction("photon-vnkey-method", &method);
        ui.registerAction("photon-vnkey-macro", &macro);
        ui.registerAction("photon-vnkey-settings", &preferences);
        preferences.setShortText("Cài đặt Photon VNKey");
        preferences.setIcon("preferences-system");
        connections.emplace_back(method.connect<SimpleAction::Activated>([this](InputContext *ic) {
            if (ic) finish(ic, *ic->propertyFor(&words));
            settings.vni.setValue(!*settings.vni);
            save();
        }));
        connections.emplace_back(macro.connect<SimpleAction::Activated>([this](InputContext *) {
            settings.macros.setValue(!*settings.macros);
            save();
        }));
        connections.emplace_back(preferences.connect<SimpleAction::Activated>([](InputContext *) {
            startProcess({PV_SETTINGS});
        }));
        reloadConfig();
    }
    void reloadConfig() override {
        readAsIni(settings, file);
        refresh();
    }
    const Configuration *getConfig() const override { return &settings; }
    void setConfig(const RawConfig &config) override {
        settings.load(config, true);
        save();
    }
    void activate(const InputMethodEntry &, InputContextEvent &event) override {
        auto *ic = event.inputContext();
        ic->propertyFor(&words)->clear();
        for (auto *action : {&method, &macro, &preferences})
            ic->statusArea().addAction(StatusGroup::InputMethod, action);
    }
    void reset(const InputMethodEntry &, InputContextEvent &event) override {
        auto *ic = event.inputContext();
        finish(ic, *ic->propertyFor(&words), false);
    }
    void deactivate(const InputMethodEntry &, InputContextEvent &event) override {
        auto *ic = event.inputContext();
        finish(ic, *ic->propertyFor(&words), event.type() != EventType::InputContextFocusOut);
    }
    std::string subModeIconImpl(const InputMethodEntry &, InputContext &) override { return PV_ICON; }
    void keyEvent(const InputMethodEntry &, KeyEvent &event) override {
        if (event.isRelease()) return;
        auto *ic = event.inputContext();
        auto &word = *ic->propertyFor(&words);
        const auto key = event.key();
        const auto sym = key.sym();
        if (ic->capabilityFlags() & CapabilityFlag::PasswordOrSensitive) {
            finish(ic, word, false);
            return;
        }
        if (key.isModifier()) return;
        if (key.states() & KeyStates{KeyState::Ctrl, KeyState::Alt, KeyState::Super, KeyState::Mod5}) {
            finish(ic, word);
            return;
        }
        if (!word.inlineText && !word.text.empty() && !matches(ic, word.text)) word.clear();
        if (sym == FcitxKey_Escape && *settings.restore && !word.keys.empty()) {
            if (word.keys.find('\b') == std::string::npos) replaceText(ic, word, word.keys);
            finish(ic, word);
            event.filterAndAccept();
            return;
        }
        auto ch = Key::keySymToUnicode(sym);
        // A terminal must see the command before Return, including for live completion.
        if (word.commandLength) {
            if (sym == FcitxKey_BackSpace) {
                --word.commandLength;
                return;
            }
            if (ch < 128 && (g_ascii_isalnum(ch) || ch == '-' || ch == '_' || ch == ':' || ch == '.')) {
                ++word.commandLength;
                return;
            }
            word.commandLength = 0;
        }
        if (ch == '/' && word.keys.empty()) {
            begin(ic, word);
            if (word.inlineText)
                word.commandLength = 1;
            return;
        }
        if (sym == FcitxKey_BackSpace && !word.keys.empty()) ch = '\b';
        else if (!(ch < 128 && (g_ascii_isalpha(ch) || (*settings.vni && g_ascii_isdigit(ch))
                  || (!*settings.vni && *settings.brackets && (ch == '[' || ch == ']' || ch == '{' || ch == '}'))))) {
            if (sym == FcitxKey_space || sym == FcitxKey_Return || (ch < 128 && g_ascii_ispunct(ch)))
                expand(ic, word);
            finish(ic, word);
            return;
        }
        if (word.keys.size() >= maxKeys) finish(ic, word);
        if (word.keys.empty()) begin(ic, word);
        word.keys.push_back(static_cast<char>(ch));
        std::array<char, maxKeys * 4> buf{};
        const auto length = pv_compose(word.keys.data(), word.keys.size(), flags(), buf.data(), buf.size());
        replaceText(ic, word, std::string(buf.data(), length));
        if (word.text.empty()) word.clear();
        event.filterAndAccept();
    }
};
}
}

fcitx::InputMethodEngine *createPhoton(fcitx::Instance *instance) { return new fcitx::Photon(instance); }
