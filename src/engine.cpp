// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"
#include <fcitx/action.h>
#include <fcitx/instance.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/userinterfacemanager.h>
#include <fcitx-config/iniparser.h>
#include <fcitx-config/configuration.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/misc.h>
#include <glib.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

extern "C" size_t pv_compose(const char *, size_t, uint32_t, char *, size_t);

namespace fcitx {
namespace {
constexpr auto     file              = "conf/photon-vnkey.conf";
constexpr size_t   maxKeys           = 64;
constexpr size_t   maxHistory        = 32;
// GNOME Shell queues forwarded keys on wl_keyboard behind text-input-v3 commits; D-Bus clients queue them in GTK/Qt.
constexpr uint64_t ibusForwardWaitUs = 40000;
constexpr uint64_t dbusForwardWaitUs = 20000;
using Clock                          = std::chrono::steady_clock;
FCITX_CONFIGURATION(Pair,
    Option<std::string> key{this, "Key", "Key", ""};
    Option<std::string> value{this, "Value", "Value", ""};);
FCITX_CONFIGURATION(Settings,
    Option<bool> vni{this, "VNI", "VNI", false};
    Option<int, IntConstrain> mode{this, "TypingMode", "Chế độ", 0, IntConstrain(0, 3)};
    Option<bool> freeTone{this, "FreeMarking", "Bỏ dấu tự do", true};
    Option<bool> modern{this, "ModernStyle", "Dấu kiểu mới", true};
    Option<bool> toneFirst{this, "BackspaceRemovesTone", "Xóa dấu trước", false};
    Option<int, IntConstrain> w{this, "WMode", "W → ư", 1, IntConstrain(0, 2)};
    Option<bool> brackets{this, "Brackets", "[ ] → ơ ư", false};
    Option<bool> autoRestore{this, "AutoRestore", "Tự khôi phục từ tiếng Anh", true};
    Option<bool> commitOnReset{this, "CommitOnReset", "Giữ chữ Preedit khi bấm chuột", true};
    Option<std::string> wordBreakKey{this, "WordBreakKey", "Ngắt từ", "Control_L"};
    Option<std::string> deleteWordKey{this, "DeleteWordKey", "Xóa từ đang soạn", "Control+BackSpace"};
    Option<std::string> restoreKey{this, "RestoreKey", "Khôi phục phím gốc", "Escape"};
    Option<std::string> toggleMacroKey{this, "ToggleMacroKey", "Bật/tắt gõ tắt", ""};
    Option<std::string> toggleMethodKey{this, "ToggleMethodKey", "Đổi Telex / VNI", ""};
    Option<bool> macros{this, "MacrosEnabled", "Gõ tắt", false};
    Option<bool> exact{this, "CaseSensitive", "Phân biệt hoa thường", true};
    Option<std::vector<Pair>> table{this, "Shortcuts", "Bảng gõ tắt", {}};
    Option<std::vector<Pair>> apps{this, "Applications", "Ứng dụng", {}};);

enum class Mode { Auto, Surrounding, Backspace, Preedit, Terminal };

struct Segment {
    std::string keys, text;
    bool        rawMode     = false;
    bool        isSeparator = false;
};

struct Word : InputContextProperty {
    std::string                      keys, text;
    std::vector<Segment>             history;
    std::string                      pendingCommit;
    std::vector<Key>                 pendingKeys;
    std::unique_ptr<EventSourceTime> pendingTimer;
    Mode                             mode          = Mode::Auto;
    bool                             inlineText     = false;
    bool                             rawMode        = false;
    KeySym                           pendingTapSym  = FcitxKey_None;
    bool                             focusBounce    = false;
    bool                             pendingActive  = false;
    bool                             canvasFallback = false;
    Clock::time_point                lastReplace    = {};
    Clock::time_point                lastCommit    = {};
    size_t                           commandLength = 0;
    Clock::duration sinceEdit() const {
        return std::min(Clock::now() - lastReplace, Clock::now() - lastCommit);
    }
    void clearPending() {
        pendingActive = false;
        pendingCommit.clear();
        pendingKeys.clear();
        if (pendingTimer)
            pendingTimer->setEnabled(false);
    }
    void clear() {
        keys.clear();
        text.clear();
        rawMode       = false;
        commandLength = 0;
    }
    void clearAll() {
        clear();
        history.clear();
        focusBounce = false;
        clearPending();
    }
    void pushHistory(Segment seg) {
        if (seg.text.empty())
            return;
        if (history.size() >= maxHistory)
            history.erase(history.begin());
        history.push_back(std::move(seg));
    }
};

glong popUtf8Tail(std::string &s, glong count) {
    glong removed = 0;
    while (removed < count && !s.empty()) {
        const char *prev = g_utf8_find_prev_char(s.c_str(), s.c_str() + s.size());
        if (!prev)
            break;
        s.resize(static_cast<size_t>(prev - s.c_str()));
        ++removed;
    }
    return removed;
}

void flushPending(InputContext *ic, Word &word, bool commit = true) {
    if (!word.pendingActive)
        return;
    const auto text = std::move(word.pendingCommit);
    const auto keys = std::move(word.pendingKeys);
    word.clearPending();
    if (!commit)
        return;
    if (!text.empty()) {
        word.lastCommit = Clock::now();
        ic->commitString(text);
    }
    for (const auto &k : keys) {
        ic->forwardKey(k, false);
        ic->forwardKey(k, true);
    }
}

void schedulePending(Instance *instance, InputContext *ic, Word &word, uint64_t waitUs) {
    word.pendingActive      = true;
    const uint64_t deadline = now(CLOCK_MONOTONIC) + waitUs;
    if (word.pendingTimer) {
        word.pendingTimer->setTime(deadline);
        word.pendingTimer->setOneShot();
        return;
    }
    word.pendingTimer = instance->eventLoop().addTimeEvent(
        CLOCK_MONOTONIC, deadline, 1000, [ic, &word](EventSourceTime *timer, uint64_t) {
            if (!ic->hasFocus() && word.focusBounce && word.sinceEdit() < std::chrono::milliseconds(150)) {
                timer->setTime(now(CLOCK_MONOTONIC) + 10000);
                timer->setOneShot();
                return false;
            }
            flushPending(ic, word, ic->hasFocus());
            return false;
        });
}

void forwardBackspaces(InputContext *ic, glong count) {
    const Key backspace(FcitxKey_BackSpace, KeyStates(), 22);
    for (glong i = 0; i < count; ++i) {
        ic->forwardKey(backspace, false);
        ic->forwardKey(backspace, true);
    }
}

uint64_t forwardWaitUs(InputContext *ic) {
    const std::string_view fe = ic->frontend();
    if (fe == "ibus")
        return ibusForwardWaitUs;
    if (fe == "dbus")
        return dbusForwardWaitUs;
    return 0;
}

void erasePendingChar(Instance *instance, InputContext *ic, Word &word) {
    if (popUtf8Tail(word.pendingCommit, 1) == 0) {
        word.lastReplace = Clock::now();
        forwardBackspaces(ic, 1);
        schedulePending(instance, ic, word, forwardWaitUs(ic));
    }
}

Key parseKey(const std::string &spec) {
    if (spec.empty())
        return Key();
    return Key(spec).normalize();
}

bool matchesTap(KeySym sym, const Key &bound) {
    return bound.isValid() && bound.isModifier() && bound.states() == KeyStates() && sym == bound.sym();
}

bool matchesPress(const Key &actual, const Key &bound) {
    return bound.isValid() && !bound.isModifier() && actual.check(bound);
}

bool isBlankSurrounding(const std::string &text) {
    const char *p = text.c_str();
    while (*p) {
        const gunichar c = g_utf8_get_char(p);
        if (!g_unichar_isspace(c) && c != 0x200B && c != 0xFEFF && c != 0x00A0)
            return false;
        p = g_utf8_next_char(p);
    }
    return true;
}

bool hasAutofillSelection(InputContext *ic) {
    const auto &s = ic->surroundingText();
    if (!s.isValid() || s.cursor() == s.anchor())
        return false;
    const auto start = std::min(s.cursor(), s.anchor());
    const auto end   = std::max(s.cursor(), s.anchor());
    if (start != s.cursor())
        return false;
    const auto &line   = s.text();
    const char *base   = line.c_str();
    const char *pStart = g_utf8_offset_to_pointer(base, start);
    const char *pEnd   = g_utf8_offset_to_pointer(base, end);
    if (std::string_view(pStart, static_cast<size_t>(pEnd - pStart)).find('\n') != std::string_view::npos)
        return false;
    if (ic->capabilityFlags().test(CapabilityFlag::Url))
        return true;
    // Firefox's address bar omits CapabilityFlag::Url; match single-line selection running to text end.
    return line.find('\n') == std::string::npos && end == static_cast<unsigned>(g_utf8_strlen(base, -1));
}

void show(InputContext *ic, const Word &word) {
    Text text;
    if (!word.text.empty()) {
        text.append(word.text, word.mode == Mode::Preedit ? TextFormatFlag::Underline : TextFormatFlag::NoFlag);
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

bool deletePreviousWord(InputContext *ic) {
    const auto &s = ic->surroundingText();
    if (!ic->capabilityFlags().test(CapabilityFlag::SurroundingText) || !s.isValid() || s.cursor() != s.anchor() || s.cursor() == 0)
        return false;
    const auto &line = s.text();
    const char *base = line.c_str();
    const char *end = g_utf8_offset_to_pointer(base, s.cursor());
    const char *pos = end;
    while (pos > base) {
        const char *prev = g_utf8_prev_char(pos);
        if (!g_unichar_isspace(g_utf8_get_char(prev)))
            break;
        pos = prev;
    }
    if (pos > base) {
        const char *prev = g_utf8_prev_char(pos);
        const bool isWord = g_unichar_isalnum(g_utf8_get_char(prev)) || *prev == '_';
        pos = prev;
        while (pos > base) {
            prev = g_utf8_prev_char(pos);
            const gunichar c = g_utf8_get_char(prev);
            if (g_unichar_isspace(c) || (g_unichar_isalnum(c) || c == '_') != isWord)
                break;
            pos = prev;
        }
    }
    const auto erase = g_utf8_strlen(pos, end - pos);
    if (erase <= 0)
        return false;
    ic->deleteSurroundingText(-erase, erase);
    return true;
}

bool hasSurroundingCheck(InputContext *ic, const Word &word) {
    if (word.canvasFallback)
        return false;
    const bool hasText = ic->capabilityFlags().test(CapabilityFlag::SurroundingText) && ic->surroundingText().isValid();
    return hasText && (word.mode == Mode::Surrounding || ic->frontend() != std::string_view("ibus"));
}

void popHistoryWord(Word &word) {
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

// Pop a trailing separator (letting BackSpace pass through) and load the preceding word into word.
bool popSeparatorForBackspace(InputContext *ic, Word &word) {
    if (word.inlineText || word.history.empty() || !word.history.back().isSeparator)
        return false;
    const auto &sep = word.history.back();
    if (hasSurroundingCheck(ic, word)) {
        std::string expected = sep.text;
        if (word.history.size() >= 2 && !word.history[word.history.size() - 2].isSeparator)
            expected = word.history[word.history.size() - 2].text + expected;
        if (!matches(ic, expected)) {
            word.history.clear();
            return false;
        }
    }
    word.history.pop_back();
    if (!word.history.empty() && !word.history.back().isSeparator) {
        auto prev    = std::move(word.history.back());
        word.history.pop_back();
        word.keys    = std::move(prev.keys);
        word.text    = std::move(prev.text);
        word.rawMode = prev.rawMode;
    }
    return true;
}

void replaceText(Instance *instance, InputContext *ic, Word &word, const std::string &next) {
    if (!word.inlineText) {
        size_t common = 0;
        while (common < word.text.size() && common < next.size() && word.text[common] == next[common])
            ++common;
        while (common && common < next.size() && (next[common] & 0xc0) == 0x80)
            --common;
        const auto erase = g_utf8_strlen(word.text.c_str() + common, -1);
        const bool useBackspace = word.mode == Mode::Backspace
            || (word.mode == Mode::Surrounding && !ic->capabilityFlags().test(CapabilityFlag::SurroundingText));
        if (useBackspace) {
            const uint64_t    waitUs = forwardWaitUs(ic);
            const std::string suffix = common < next.size() ? next.substr(common) : std::string();
            if (waitUs > 0 && (erase > 0 || word.pendingActive)) {
                const bool wasPending = word.pendingActive;
                glong      extraErase = erase;
                if (wasPending)
                    extraErase -= popUtf8Tail(word.pendingCommit, erase);
                if (extraErase > 0) {
                    if (!wasPending && hasAutofillSelection(ic))
                        ++extraErase;
                    word.lastReplace = Clock::now();
                    forwardBackspaces(ic, extraErase);
                    schedulePending(instance, ic, word, waitUs);
                }
                word.pendingCommit += suffix;
            } else {
                glong count = erase;
                if (count > 0) {
                    if (hasAutofillSelection(ic))
                        ++count;
                    word.lastReplace = Clock::now();
                }
                forwardBackspaces(ic, count);
                if (!suffix.empty()) {
                    word.lastCommit = Clock::now();
                    ic->commitString(suffix);
                }
            }
        } else if (word.mode == Mode::Terminal) {
            // VTE sends DEL to the PTY for each physical Backspace; send DEL + suffix in one commit.
            std::string chunk(erase, '\x7f');
            if (common < next.size()) chunk.append(next, common);
            if (!chunk.empty()) ic->commitString(chunk);
        } else {
            if (erase) ic->deleteSurroundingText(-erase, erase);
            if (common < next.size()) {
                word.lastCommit = Clock::now();
                ic->commitString(next.substr(common));
            }
        }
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
    Key wordBreakKey, deleteWordKey, restoreKey, toggleMacroKey, toggleMethodKey;

    void syncKeys() {
        wordBreakKey    = parseKey(*settings.wordBreakKey);
        deleteWordKey   = parseKey(*settings.deleteWordKey);
        restoreKey      = parseKey(*settings.restoreKey);
        toggleMacroKey  = parseKey(*settings.toggleMacroKey);
        toggleMethodKey = parseKey(*settings.toggleMethodKey);
    }

    void toggleRaw(InputContext *ic, Word &word) const {
        if (word.keys.empty())
            return;
        word.rawMode = !word.rawMode;
        std::array<char, maxKeys * 4> buf{};
        const auto length = pv_compose(word.keys.data(), word.keys.size(), flags(word.rawMode), buf.data(), buf.size());
        replaceText(instance, ic, word, std::string(buf.data(), length));
        if (word.text.empty())
            word.clear();
    }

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

    unsigned flags(bool raw = false) const {
        return (*settings.vni ? 1 : 0) | (*settings.freeTone ? 0 : 2) | (*settings.modern ? 0 : 4)
            | (*settings.w == 1 ? 8 : *settings.w == 2 ? 16 : 0) | (*settings.brackets ? 32 : 0)
            | (*settings.toneFirst ? 64 : 0) | (*settings.autoRestore ? 128 : 0)
            | (raw ? 256 : 0);
    }

    void begin(InputContext* ic, Word& word) const {
        word.mode = static_cast<Mode>(*settings.mode);
        for (const auto& rule : *settings.apps) {
            if (*rule.key != ic->program())
                continue;
            if (*rule.value == "Auto")
                word.mode = Mode::Auto;
            else if (*rule.value == "Preedit")
                word.mode = Mode::Preedit;
            else if (*rule.value == "Backspace")
                word.mode = Mode::Backspace;
            else if (*rule.value == "Direct")
                word.mode = Mode::Surrounding;
            break;
        }
        const auto             caps     = ic->capabilityFlags();
        const std::string_view frontend = ic->frontend();
        const auto&            program  = ic->program();
        const bool             gtk4     = (frontend == "dbus" && !caps.test(CapabilityFlag::KeyEventOrderFix)) || (frontend == "ibus" && program.starts_with("gtk4-im:"));
        const bool             hasText  = caps.test(CapabilityFlag::SurroundingText) && ic->surroundingText().isValid();
        // GTK4 drops the terminal purpose for VTE, and ignores forwarded keys.
        const bool vte = !hasText &&
            ((gtk4 && (program == "ptyxis" || program == "kgx" || program == "gtk4-im:ptyxis" || program == "gtk4-im:kgx")) ||
             (frontend == "ibus" && (program == "org.gnome.Ptyxis.desktop" || program == "org.gnome.Console.desktop" || program == "org.gnome.Terminal.desktop")));
        const bool noKeys = gtk4 || frontend == "xim" || (frontend == "fcitx4" && !(caps & CapabilityFlags{CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText}));
        // DEL commits fail to erase text in KGX through GNOME Shell.
        const bool shellConsole = frontend == "ibus" && program == "org.gnome.Console.desktop";
        const bool terminalDel  = vte || (caps.test(CapabilityFlag::Terminal) && !hasText && program != "Alacritty" && program != "alacritty");
        if (word.mode == Mode::Auto) {
            // GNOME Shell's ibus bridge has async/broken deleteSurroundingText in Chromium contenteditable.
            if (hasText && frontend != "ibus" && !word.canvasFallback)
                word.mode = Mode::Surrounding;
            else if (program.starts_with("SDL") || (shellConsole && caps.test(CapabilityFlag::Preedit)))
                word.mode = Mode::Preedit;
            else if (terminalDel)
                word.mode = Mode::Terminal;
            else if (noKeys)
                word.mode = Mode::Preedit;
            else
                word.mode = Mode::Backspace;
        } else if (word.mode == Mode::Backspace) {
            if (program.starts_with("SDL") || (shellConsole && !hasText && caps.test(CapabilityFlag::Preedit)))
                word.mode = Mode::Surrounding;
            else if (terminalDel)
                word.mode = Mode::Terminal;
            else if (noKeys)
                word.mode = Mode::Surrounding;
        }
        word.inlineText = word.mode == Mode::Preedit || (word.mode == Mode::Surrounding && !hasText);
    }

    bool expand(InputContext *ic, Word &word) const {
        if (!*settings.macros || word.keys.empty()) return false;
        for (const auto &row : *settings.table) {
            const auto &key = *row.key;
            if (key.empty() || row.value->empty()) continue;
            bool match = *settings.exact ? key == word.keys : !g_ascii_strcasecmp(key.c_str(), word.keys.c_str());
            if (match) {
                replaceText(instance, ic, word, *row.value);
                return true;
            }
        }
        return false;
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
        connections.emplace_back(method.connect<SimpleAction::Activated>([this](InputContext* ic) {
            if (ic)
                finish(ic, *ic->propertyFor(&words));
            settings.vni.setValue(!*settings.vni);
            save();
        }));
        connections.emplace_back(macro.connect<SimpleAction::Activated>([this](InputContext*) {
            settings.macros.setValue(!*settings.macros);
            save();
        }));
        connections.emplace_back(preferences.connect<SimpleAction::Activated>([](InputContext*) { startProcess({PV_SETTINGS}); }));
        reloadConfig();
    }
    void reloadConfig() override {
        RawConfig raw;
        readAsIni(raw, file);
        if (!raw.valueByPath("TypingMode")) {
            const auto *legacy = raw.valueByPath("Preedit");
            if (legacy && *legacy == "True") raw.setValueByPath("TypingMode", "3");
        }
        if (!raw.valueByPath("RestoreKey")) {
            const auto *legacy = raw.valueByPath("RestoreRaw");
            if (legacy && *legacy == "False") raw.setValueByPath("RestoreKey", "");
        }
        if (!raw.valueByPath("DeleteWordKey")) {
            const auto *legacy = raw.valueByPath("CtrlBackspace");
            if (legacy && *legacy == "False") raw.setValueByPath("DeleteWordKey", "");
        }
        settings.load(raw);
        syncKeys();
        refresh();
    }
    const Configuration *getConfig() const override { return &settings; }
    void setConfig(const RawConfig &config) override {
        settings.load(config, true);
        syncKeys();
        save();
    }
    void activate(const InputMethodEntry &, InputContextEvent &event) override {
        auto *ic = event.inputContext();
        auto &word = *ic->propertyFor(&words);
        const bool keepBounce = word.focusBounce && word.sinceEdit() < std::chrono::milliseconds(150);
        word.focusBounce = false;
        if (!keepBounce) {
            word.clearAll();
            word.canvasFallback = false;
        }
        for (auto *action : {&method, &macro, &preferences})
            ic->statusArea().addAction(StatusGroup::InputMethod, action);
    }
    void reset(const InputMethodEntry &, InputContextEvent &event) override {
        auto *ic = event.inputContext();
        auto &word = *ic->propertyFor(&words);
        word.pendingTapSym = FcitxKey_None;
        // VTE terminals emit reset on PTY cursor redraws (fish, TUI apps); keep direct terminal words intact.
        if (!word.inlineText && word.mode == Mode::Terminal)
            return;
        // Web editors (Draft.js, Gemini, Google Docs) emit reset on DOM/selection updates after commit or BackSpace.
        if (!word.inlineText && (word.mode == Mode::Backspace || word.mode == Mode::Surrounding)
            && (!word.keys.empty() || !word.history.empty() || word.pendingActive)
            && word.sinceEdit() < std::chrono::milliseconds(150)) {
            word.focusBounce = true;
            return;
        }
        flushPending(ic, word, *settings.commitOnReset);
        const bool commit = *settings.commitOnReset && !ic->capabilityFlags().test(CapabilityFlag::ClientUnfocusCommit);
        finish(ic, word, commit);
        word.history.clear();
        word.focusBounce = false;
    }
    void deactivate(const InputMethodEntry &, InputContextEvent &event) override {
        auto *ic = event.inputContext();
        auto &word = *ic->propertyFor(&words);
        word.pendingTapSym = FcitxKey_None;
        // Web editors (Chromium, Lexical, Google Docs) briefly toggle focus on commit or BackSpace.
        if (event.type() == EventType::InputContextFocusOut && !word.inlineText
            && (word.mode == Mode::Backspace || word.mode == Mode::Surrounding)
            && (!word.keys.empty() || !word.history.empty() || word.pendingActive)
            && word.sinceEdit() < std::chrono::milliseconds(150)) {
            word.focusBounce = true;
            return;
        }
        flushPending(ic, word, event.type() != EventType::InputContextFocusOut);
        finish(ic, word, event.type() != EventType::InputContextFocusOut);
        word.history.clear();
        word.focusBounce = false;
    }
    std::string subModeIconImpl(const InputMethodEntry &, InputContext &) override { return PV_ICON; }
    void keyEvent(const InputMethodEntry &, KeyEvent &event) override {
        auto*      ic   = event.inputContext();
        auto&      word = *ic->propertyFor(&words);
        const auto key  = event.key();
        const auto sym  = key.sym();
        if (event.isRelease()) {
            if (word.pendingTapSym != FcitxKey_None && sym == word.pendingTapSym) {
                word.pendingTapSym = FcitxKey_None;
                if (matchesTap(sym, wordBreakKey)) {
                    finish(ic, word);
                    word.history.clear();
                } else if (matchesTap(sym, restoreKey)) {
                    toggleRaw(ic, word);
                } else if (matchesTap(sym, toggleMethodKey)) {
                    finish(ic, word);
                    word.history.clear();
                    settings.vni.setValue(!*settings.vni);
                    save();
                } else if (matchesTap(sym, toggleMacroKey)) {
                    settings.macros.setValue(!*settings.macros);
                    save();
                }
            }
            return;
        }
        if (ic->capabilityFlags() & CapabilityFlag::PasswordOrSensitive) {
            word.pendingTapSym = FcitxKey_None;
            word.clearPending();
            finish(ic, word, false);
            word.history.clear();
            return;
        }
        if (key.isModifier()) {
            if (matchesTap(sym, wordBreakKey) || matchesTap(sym, restoreKey)
                || matchesTap(sym, toggleMethodKey) || matchesTap(sym, toggleMacroKey))
                word.pendingTapSym = sym;
            else
                word.pendingTapSym = FcitxKey_None;
            return;
        }
        word.pendingTapSym = FcitxKey_None;
        if (word.pendingActive && !word.pendingKeys.empty()) {
            word.pendingKeys.push_back(key);
            event.filterAndAccept();
            return;
        }
        if (matchesPress(key, toggleMethodKey)) {
            finish(ic, word);
            word.history.clear();
            settings.vni.setValue(!*settings.vni);
            save();
            event.filterAndAccept();
            return;
        }
        if (matchesPress(key, toggleMacroKey)) {
            settings.macros.setValue(!*settings.macros);
            save();
            event.filterAndAccept();
            return;
        }
        if (matchesPress(key, wordBreakKey)) {
            finish(ic, word);
            word.history.clear();
            event.filterAndAccept();
            return;
        }
        const auto mods = key.states() & KeyStates{KeyState::Ctrl, KeyState::Alt, KeyState::Super, KeyState::Mod5};
        if (matchesPress(key, deleteWordKey)) {
            const bool isNativeCtrlBs = sym == FcitxKey_BackSpace && mods == KeyState::Ctrl;
            if (!word.text.empty()) {
                if (word.inlineText) {
                    word.clearAll();
                    show(ic, word);
                    event.filterAndAccept();
                    return;
                }
                if (word.mode == Mode::Terminal
                    || (word.mode == Mode::Surrounding && matches(ic, word.text))
                    || (word.mode == Mode::Backspace && !isNativeCtrlBs)) {
                    replaceText(instance, ic, word, "");
                    word.clear();
                    event.filterAndAccept();
                    return;
                }
                if (word.mode == Mode::Surrounding)
                    word.history.clear();
                word.clear();
                if (word.pendingActive) {
                    word.pendingKeys.push_back(key);
                    event.filterAndAccept();
                }
                return;
            }
            if (ic->frontend() != std::string_view("ibus") && deletePreviousWord(ic)) {
                popHistoryWord(word);
                event.filterAndAccept();
                return;
            }
            const auto             caps         = ic->capabilityFlags();
            const std::string_view frontend     = ic->frontend();
            const auto&            program      = ic->program();
            const bool             shellConsole = frontend == "ibus" && program == "org.gnome.Console.desktop";
            if (!shellConsole && (word.mode == Mode::Terminal || caps.test(CapabilityFlag::Terminal))) {
                popHistoryWord(word);
                ic->commitString("\x17");
                event.filterAndAccept();
                return;
            }
            if (!word.inlineText && word.mode == Mode::Backspace)
                popHistoryWord(word);
            if (word.pendingActive) {
                word.pendingKeys.push_back(key);
                event.filterAndAccept();
            }
            return;
        }
        if (matchesPress(key, restoreKey) && !word.keys.empty()) {
            toggleRaw(ic, word);
            event.filterAndAccept();
            return;
        }
        if (mods) {
            finish(ic, word);
            word.history.clear();
            if (word.pendingActive) {
                word.pendingKeys.push_back(key);
                event.filterAndAccept();
            }
            return;
        }
        if (word.canvasFallback && ic->surroundingText().isValid() && !isBlankSurrounding(ic->surroundingText().text()))
            word.canvasFallback = false;
        if (!word.inlineText && !word.text.empty() && hasSurroundingCheck(ic, word) && !matches(ic, word.text)) {
            const auto &s = ic->surroundingText();
            // Canvas editors (Google Docs/Sheets/Slides) clear their hidden contenteditable right after a commit.
            if (word.mode == Mode::Surrounding && sym != FcitxKey_Return && g_utf8_strlen(word.text.c_str(), -1) == 1
                && s.isValid() && isBlankSurrounding(s.text())) {
                word.canvasFallback = true;
                word.mode           = Mode::Backspace;
            } else {
                word.clearAll();
            }
        }
        auto ch = Key::keySymToUnicode(sym);
        // A terminal must see the command before Return, including for live completion.
        if (word.commandLength) {
            if (sym == FcitxKey_BackSpace) {
                --word.commandLength;
                if (word.pendingActive) {
                    erasePendingChar(instance, ic, word);
                    event.filterAndAccept();
                }
                return;
            }
            if (ch < 128 && (g_ascii_isalnum(ch) || ch == '-' || ch == '_' || ch == ':' || ch == '.')) {
                ++word.commandLength;
                if (word.pendingActive) {
                    word.pendingCommit.push_back(static_cast<char>(ch));
                    event.filterAndAccept();
                }
                return;
            }
            word.commandLength = 0;
        }
        if (ch == '/' && word.keys.empty()) {
            begin(ic, word);
            if (word.inlineText || word.mode == Mode::Backspace || word.mode == Mode::Terminal) {
                word.history.clear();
                word.commandLength = 1;
                if (word.pendingActive) {
                    word.pendingCommit.push_back('/');
                    event.filterAndAccept();
                }
                return;
            }
        }
        // Let BackSpace clear an active address-bar autocomplete selection without erasing the last typed letter.
        if (sym == FcitxKey_BackSpace && !word.inlineText && !word.pendingActive && hasAutofillSelection(ic))
            return;
        if (sym == FcitxKey_BackSpace && word.keys.empty()) {
            if (popSeparatorForBackspace(ic, word)) {
                if (word.pendingActive) {
                    erasePendingChar(instance, ic, word);
                    event.filterAndAccept();
                }
                return;
            }
            if (!word.inlineText && !word.history.empty() && !word.history.back().isSeparator) {
                if (!hasSurroundingCheck(ic, word) || matches(ic, word.history.back().text)) {
                    auto prev    = std::move(word.history.back());
                    word.history.pop_back();
                    word.keys    = std::move(prev.keys);
                    word.text    = std::move(prev.text);
                    word.rawMode = prev.rawMode;
                } else {
                    word.history.clear();
                }
            }
        }
        if (sym == FcitxKey_BackSpace && !word.keys.empty()) ch = '\b';
        else if (!(ch < 128 && (g_ascii_isalpha(ch) || (*settings.vni && g_ascii_isdigit(ch))
                  || (!*settings.vni && *settings.brackets && (ch == '[' || ch == ']' || ch == '{' || ch == '}'))))) {
            const bool isSep = sym == FcitxKey_space || (ch < 128 && (g_ascii_ispunct(ch) || g_ascii_isdigit(ch)));
            bool expanded = false;
            if (sym == FcitxKey_space || sym == FcitxKey_Return || (ch < 128 && g_ascii_ispunct(ch)))
                expanded = expand(ic, word);
            if (isSep && !word.inlineText) {
                if (expanded) {
                    word.history.clear();
                } else {
                    if (!word.text.empty())
                        word.pushHistory({word.keys, word.text, word.rawMode, false});
                    if (!word.history.empty()) {
                        const char sepChar = sym == FcitxKey_space ? ' ' : static_cast<char>(ch);
                        word.pushHistory({std::string(1, sepChar), std::string(1, sepChar), false, true});
                    }
                }
            } else {
                word.history.clear();
            }
            finish(ic, word);
            if (word.pendingActive) {
                if (isSep) {
                    word.pendingCommit.push_back(sym == FcitxKey_space ? ' ' : static_cast<char>(ch));
                } else if (sym == FcitxKey_BackSpace) {
                    erasePendingChar(instance, ic, word);
                } else {
                    word.pendingKeys.push_back(key);
                }
                event.filterAndAccept();
            }
            return;
        }
        if (word.keys.size() >= maxKeys) {
            finish(ic, word);
            word.history.clear();
        }
        if (word.keys.empty()) begin(ic, word);
        word.keys.push_back(static_cast<char>(ch));
        std::array<char, maxKeys * 4> buf{};
        const auto length = pv_compose(word.keys.data(), word.keys.size(), flags(word.rawMode), buf.data(), buf.size());
        replaceText(instance, ic, word, std::string(buf.data(), length));
        if (word.text.empty()) word.clear();
        event.filterAndAccept();
    }
};
}
}

fcitx::InputMethodEngine *createPhoton(fcitx::Instance *instance) { return new fcitx::Photon(instance); }
