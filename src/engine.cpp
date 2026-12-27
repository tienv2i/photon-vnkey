// SPDX-FileCopyrightText: 2026 Photon VNKey contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.h"
#include "input-timing.h"
#include "x11-backspace.h"
#include "compose.h"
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
#include <optional>
#include <string>
#include <vector>

namespace fcitx {
namespace {
constexpr auto     file              = "conf/photon-vnkey.conf";
constexpr size_t   maxKeys           = photon::maxKeys;
constexpr size_t   maxHistory        = 32;
// GNOME Shell queues forwarded keys on wl_keyboard behind text-input-v3 commits; D-Bus clients queue them in GTK/Qt.
constexpr uint64_t ibusForwardWaitUs = 40000;
constexpr uint64_t queuedForwardWaitUs = 20000;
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
    Option<int, IntConstrain> vimMode{this, "VimMode", "Chế độ Vim", 1, IntConstrain(0, 2)};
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
enum class VimPhase { Off, Normal, Visual, CommandLine, Insert };

struct VimTracker {
    VimPhase    phase     = VimPhase::Off;
    bool        autoVim   = false;
    bool        suspended = false;
    std::string seq;
    std::string shellLine;
    std::string cmdLine;

    bool active(int mode) const { return mode == 2 || autoVim; }
    void enterNormal() {
        phase = VimPhase::Normal;
        seq.clear();
        cmdLine.clear();
    }
    void leaveAuto() {
        autoVim = false;
        phase   = VimPhase::Off;
        seq.clear();
        cmdLine.clear();
        shellLine.clear();
    }
};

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
    photon::InputTiming              timing;
    photon::XTarget                  target;
    glong                            queuedErases = 0;
    uint64_t                         waitBudgetUs = 0;
    Clock::time_point                hiddenSince{};
    bool                             webTerminal  = false;
    bool                             hiddenReport = false;
    std::optional<unsigned>          expectedCursor;
    size_t                           expectedBytes = 0;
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
    VimTracker                       vim;
    void                             resetWebField() {
        webTerminal    = false;
        hiddenReport   = false;
        hiddenSince    = {};
        canvasFallback = false;
    }
    Clock::duration sinceEdit() const {
        return std::min(Clock::now() - lastReplace, Clock::now() - lastCommit);
    }
    void clearPending() {
        pendingActive = false;
        queuedErases  = 0;
        expectedCursor.reset();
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
        target      = {};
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
    if (word.target.window && (word.queuedErases || !ic->hasFocus() || !word.target.focused())) {
        word.clearAll();
        return;
    }
    const auto text = std::move(word.pendingCommit);
    const auto keys = std::move(word.pendingKeys);
    word.clearPending();
    if (ic->capabilityFlags() & CapabilityFlag::PasswordOrSensitive) {
        word.clearAll();
        return;
    }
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

constexpr uint64_t frameGapUs   = 10000;
constexpr uint64_t wineCommitUs = 25000;

bool               deliverPending(InputContext* ic, Word& word, EventSourceTime* timer) {
    if (word.queuedErases) {
        if (!ic->hasFocus() || (ic->capabilityFlags() & CapabilityFlag::PasswordOrSensitive) || !word.target.erase()) {
            word.clearAll();
            return false;
        }
        --word.queuedErases;
        timer->setTime(now(CLOCK_MONOTONIC) + (word.queuedErases ? frameGapUs : wineCommitUs));
        timer->setOneShot();
        return true;
    }
    if (word.expectedCursor && ic->hasFocus() && !(ic->capabilityFlags() & CapabilityFlag::PasswordOrSensitive))
        word.timing.timeout(word.waitBudgetUs);
    flushPending(ic, word, ic->hasFocus());
    return false;
}

void schedulePending(Instance *instance, InputContext *ic, Word &word, uint64_t waitUs) {
    word.pendingActive      = true;
    word.waitBudgetUs       = waitUs;
    const uint64_t deadline = now(CLOCK_MONOTONIC) + (word.queuedErases ? frameGapUs : waitUs);
    if (word.pendingTimer) {
        word.pendingTimer->setTime(deadline);
        word.pendingTimer->setOneShot();
        return;
    }
    word.pendingTimer = instance->eventLoop().addTimeEvent(CLOCK_MONOTONIC, deadline, 1000, [ic, &word](EventSourceTime* timer, uint64_t) {
        if (!word.target.window && !ic->hasFocus() && word.focusBounce && word.sinceEdit() < std::chrono::milliseconds(150)) {
            timer->setTime(now(CLOCK_MONOTONIC) + 10000);
            timer->setOneShot();
            return true;
        }
        return deliverPending(ic, word, timer);
    });
}

bool forwardBackspaces(InputContext* ic, Word& word, glong count) {
    if (word.target.window) {
        // A Wine game can consume only one Backspace per frame.
        if (word.target.client == photon::XClient::Wine) {
            word.queuedErases += count;
            if (word.pendingActive)
                return true;
            --word.queuedErases;
            count = 1;
        }
        for (glong i = 0; i < count; ++i) {
            if (!ic->hasFocus() || !word.target.erase()) {
                word.clearAll();
                return false;
            }
        }
        return true;
    }
    const Key backspace(FcitxKey_BackSpace, KeyStates(), 22);
    for (glong i = 0; i < count; ++i) {
        ic->forwardKey(backspace, false);
        ic->forwardKey(backspace, true);
    }
    return true;
}

std::string_view appName(std::string_view name, bool ibus) {
    constexpr std::string_view suffix = ".desktop";
    if (name.size() >= suffix.size() && name.substr(name.size() - suffix.size()) == suffix)
        name.remove_suffix(suffix.size());
    if (ibus) {
        const auto prefix = name.find("-im:");
        if (prefix != name.npos)
            name.remove_prefix(prefix + 4);
        // Snap clients may repeat their name on either side of an underscore.
        const auto separator = name.find('_');
        if (separator != name.npos && name.substr(0, separator) == name.substr(separator + 1))
            name = name.substr(0, separator);
    }
    return name;
}

bool reportsText(InputContext* ic) {
    const auto& text = ic->surroundingText();
    return ic->capabilityFlags().test(CapabilityFlag::SurroundingText) && text.isValid() && !text.text().empty();
}

bool isTerminalIC(InputContext* ic) {
    if (ic->capabilityFlags().test(CapabilityFlag::Terminal))
        return true;
    if (reportsText(ic))
        return false;
    const std::string_view frontend = ic->frontend();
    const auto             name     = appName(ic->program(), frontend == "ibus");
    // Some toolkits omit terminal purpose, including kitty's GLFW client on X11.
    if ((frontend == "ibus" && name == "GLFW_Application") || (frontend == "xim" && name == "xterm"))
        return true;
    for (const auto* terminal : {"org.kde.konsole", "konsole", "kitty", "Alacritty", "alacritty", "com.mitchellh.ghostty", "gnome-terminal-server", "xfce4-terminal", "kgx",
                                 "ptyxis", "org.gnome.Ptyxis", "org.gnome.Console", "org.gnome.Terminal"})
        if (name == terminal)
            return true;
    return false;
}

bool isGtk4(InputContext* ic) {
    const std::string_view frontend = ic->frontend();
    return (frontend == "dbus" && !ic->capabilityFlags().test(CapabilityFlag::KeyEventOrderFix)) || (frontend == "ibus" && ic->program().compare(0, 8, "gtk4-im:") == 0);
}

bool usesTerminalDel(InputContext* ic, std::string_view name, bool gtk4) {
    // Alacritty pastes multi-character commits literally in bracketed paste mode.
    if (ic->capabilityFlags().test(CapabilityFlag::Terminal))
        return name != "Alacritty" && name != "alacritty";
    const std::string_view frontend = ic->frontend();
    if (frontend == "xim")
        return name == "xterm";
    if (gtk4 && (name == "kgx" || name == "ptyxis"))
        return true;
    return frontend == "ibus" && (name == "GLFW_Application" || name == "org.gnome.Ptyxis" || name == "org.gnome.Terminal" || name == "org.gnome.Console");
}

uint64_t forwardWaitUs(InputContext* ic, const Word& word) {
    if (word.target.window)
        return word.target.client == photon::XClient::Wine ? wineCommitUs : queuedForwardWaitUs;
    const std::string_view fe = ic->frontend();
    if (fe == "ibus")
        return ibusForwardWaitUs;
    if (fe == "dbus" || fe == "wayland" || fe == "wayland_v2" || fe == "fcitx4")
        return queuedForwardWaitUs;
    return 0;
}

void erasePendingChar(Instance *instance, InputContext *ic, Word &word) {
    if (popUtf8Tail(word.pendingCommit, 1) == 0) {
        word.lastReplace = Clock::now();
        word.expectedCursor.reset();
        if (forwardBackspaces(ic, word, 1))
            schedulePending(instance, ic, word, forwardWaitUs(ic, word));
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

bool hasChar(std::string_view set, char c) {
    return set.find(c) != std::string_view::npos;
}

bool isGnomeShell(InputContext *ic) {
    if (ic->frontend() != std::string_view("ibus"))
        return false;
    const auto &program = ic->program();
    return program == "gnome-shell" || program == "gnome-shell-overview";
}

bool startsVimCommand(std::string_view line) {
    while (!line.empty()) {
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t'))
            line.remove_prefix(1);
        const size_t end = line.find_first_of(" \t");
        const auto   tok = line.substr(0, end);
        if (tok.empty())
            return false;
        if (tok.find('=') != std::string_view::npos || tok == "sudo" || tok == "env" || tok == "doas") {
            if (end == std::string_view::npos)
                return false;
            line.remove_prefix(end);
            continue;
        }
        const size_t slash = tok.rfind('/');
        const auto   base  = slash == std::string_view::npos ? tok : tok.substr(slash + 1);
        return base == "vi" || base == "vim" || base == "nvim" || base == "view"
            || base == "vimdiff" || base == "vimx" || base == "gvim" || base == "mvim";
    }
    return false;
}

bool isVimQuitCommand(std::string_view cmd) {
    if (cmd.empty() || cmd[0] != ':')
        return false;
    cmd.remove_prefix(1);
    while (!cmd.empty() && cmd.front() == ' ')
        cmd.remove_prefix(1);
    const size_t sp = cmd.find(' ');
    if (sp != std::string_view::npos)
        cmd = cmd.substr(0, sp);
    if (!cmd.empty() && cmd.back() == '!')
        cmd.remove_suffix(1);
    return cmd == "q" || cmd == "qa" || cmd == "wq" || cmd == "wqa"
        || cmd == "x" || cmd == "xa" || cmd == "quit" || cmd == "exit";
}

// Parse a Normal/Visual key sequence and update VimTracker phase.
void stepVimNormal(VimTracker &vim, char c) {
    if (vim.phase == VimPhase::Visual) {
        if (hasChar("csSCRIA", c)) {
            vim.phase = VimPhase::Insert;
            vim.seq.clear();
        } else if (hasChar(":/?", c)) {
            vim.phase   = VimPhase::CommandLine;
            vim.cmdLine = std::string(1, c);
            vim.seq.clear();
        } else if (hasChar("vVdxXyYDJuU~<>=pP", c)) {
            vim.enterNormal();
        }
        return;
    }
    vim.seq.push_back(c);
    std::string_view s = vim.seq;
    size_t           i = 0;
    if (!s.empty() && s[0] >= '1' && s[0] <= '9') {
        while (i < s.size() && s[i] >= '0' && s[i] <= '9')
            ++i;
    }
    s.remove_prefix(i);
    if (s.empty())
        return;
    const char             first = s[0];
    const std::string_view rest  = s.substr(1);
    if (hasChar("iaIAoOsSCR", first)) {
        vim.phase = VimPhase::Insert;
        vim.seq.clear();
        return;
    }
    if (hasChar(":/?", first)) {
        vim.phase   = VimPhase::CommandLine;
        vim.cmdLine = std::string(1, first);
        vim.seq.clear();
        return;
    }
    if (hasChar("vV", first)) {
        vim.phase = VimPhase::Visual;
        vim.seq.clear();
        return;
    }
    if (first == 'Z') {
        if (rest.empty())
            return;
        if (vim.autoVim && (rest[0] == 'Z' || rest[0] == 'Q'))
            vim.leaveAuto();
        else
            vim.seq.clear();
        return;
    }
    if (hasChar("rmqz@fFtT`'", first)) {
        if (!rest.empty())
            vim.seq.clear();
        return;
    }
    if (first == 'g') {
        if (rest.empty())
            return;
        if (rest[0] == 'i' || rest[0] == 'I') {
            vim.phase = VimPhase::Insert;
            vim.seq.clear();
            return;
        }
        if (rest[0] == 'v') {
            vim.phase = VimPhase::Visual;
            vim.seq.clear();
            return;
        }
        if (!hasChar("uU~?qw", rest[0])) {
            vim.seq.clear();
            return;
        }
        std::string_view m = rest.substr(1);
        size_t           k = 0;
        if (!m.empty() && m[0] >= '1' && m[0] <= '9') {
            while (k < m.size() && m[k] >= '0' && m[k] <= '9')
                ++k;
        }
        m.remove_prefix(k);
        if (m.empty())
            return;
        if (hasChar("fFtT`'gia", m[0]) && m.size() < 2)
            return;
        vim.seq.clear();
        return;
    }
    if (hasChar("cdy<>=", first)) {
        std::string_view m = rest;
        size_t           k = 0;
        if (!m.empty() && m[0] >= '1' && m[0] <= '9') {
            while (k < m.size() && m[k] >= '0' && m[k] <= '9')
                ++k;
        }
        m.remove_prefix(k);
        if (m.empty())
            return;
        if (m[0] == first) {
            vim.phase = first == 'c' ? VimPhase::Insert : VimPhase::Normal;
            vim.seq.clear();
            return;
        }
        if (hasChar("fFtT`'gia", m[0]) && m.size() < 2)
            return;
        vim.phase = first == 'c' ? VimPhase::Insert : VimPhase::Normal;
        vim.seq.clear();
        return;
    }
    vim.seq.clear();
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

bool isFirefox(std::string_view name) {
    for (const auto* browser : {"org.mozilla.firefox", "zen", "app.zen_browser.zen", "librewolf", "io.gitlab.librewolf-community", "waterfox", "net.waterfox.waterfox", "floorp",
                                "one.ablaze.floorp", "mullvadbrowser", "mullvad-browser", "net.mullvad.MullvadBrowser", "icecat"})
        if (name == browser)
            return true;
    return name.substr(0, 7) == "firefox";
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
    // Firefox and its forks omit the URL flag on their address bars.
    if (line.find('\n') != std::string::npos || end != static_cast<unsigned>(g_utf8_strlen(base, -1)))
        return false;
    const auto name = appName(ic->program(), ic->frontend() == std::string_view("ibus"));
    return isFirefox(name);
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
bool matches(InputContext* ic, const std::string& old, bool allowSelection = false) {
    const auto &s = ic->surroundingText();
    if (!s.isValid() || (!allowSelection && s.cursor() != s.anchor()))
        return false;
    const auto &line = s.text();
    const auto end = size_t(g_utf8_offset_to_pointer(line.c_str(), s.cursor()) - line.c_str());
    return end >= old.size() && line.compare(end - old.size(), old.size(), old) == 0;
}

bool deleteBeforeCursor(InputContext *ic) {
    const auto &s = ic->surroundingText();
    if (!ic->capabilityFlags().test(CapabilityFlag::SurroundingText) || !s.isValid() || s.cursor() != s.anchor() || s.cursor() == 0)
        return false;
    ic->deleteSurroundingText(-1, 1);
    return true;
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
    if (word.target.window || word.canvasFallback || word.mode == Mode::Terminal || (word.mode == Mode::Backspace && isTerminalIC(ic)))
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

void expectDeletion(InputContext* ic, Word& word, glong count) {
    word.expectedCursor.reset();
    const auto& s = ic->surroundingText();
    if (word.target.window || word.pendingActive || !reportsText(ic) || count > s.cursor() || s.anchor() < s.cursor() || !matches(ic, word.text, true))
        return;
    const auto* base    = s.text().c_str();
    const auto* begin   = g_utf8_offset_to_pointer(base, s.cursor() - count);
    const auto* end     = g_utf8_offset_to_pointer(base, s.anchor());
    word.expectedCursor = s.cursor() - count;
    word.expectedBytes  = s.text().size() - (end - begin);
}

void deletionReported(InputContext* ic, Word& word) {
    if (!word.pendingActive || !word.expectedCursor || !ic->hasFocus())
        return;
    const auto& s = ic->surroundingText();
    if (!s.isValid() || s.cursor() != *word.expectedCursor || s.anchor() != s.cursor() || s.text().size() != word.expectedBytes)
        return;
    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - word.lastReplace);
    word.timing.observed(elapsed.count());
    // Wayland can drop a commit made inside a surrounding text update.
    word.expectedCursor.reset();
    word.pendingTimer->setTime(now(CLOCK_MONOTONIC));
    word.pendingTimer->setOneShot();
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
            const uint64_t    waitUs = forwardWaitUs(ic, word);
            const std::string suffix = common < next.size() ? next.substr(common) : std::string();
            if (waitUs > 0 && (erase > 0 || word.pendingActive)) {
                const bool wasPending = word.pendingActive;
                glong      extraErase = erase;
                if (wasPending)
                    extraErase -= popUtf8Tail(word.pendingCommit, erase);
                if (extraErase > 0) {
                    expectDeletion(ic, word, extraErase);
                    if (!wasPending && hasAutofillSelection(ic))
                        ++extraErase;
                    word.lastReplace = Clock::now();
                    if (!forwardBackspaces(ic, word, extraErase))
                        return;
                    schedulePending(instance, ic, word, word.expectedCursor ? word.timing.waitUs(waitUs) : waitUs);
                }
                word.pendingCommit += suffix;
            } else {
                glong count = erase;
                if (count > 0) {
                    if (hasAutofillSelection(ic))
                        ++count;
                    word.lastReplace = Clock::now();
                }
                if (count && !forwardBackspaces(ic, word, count))
                    return;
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
    std::unique_ptr<HandlerTableEntry<EventHandler>> surroundingWatcher;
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
        return photon::Options{*settings.vni, *settings.freeTone, *settings.modern, *settings.w, *settings.brackets, *settings.toneFirst, *settings.autoRestore}.flags(raw);
    }

    static bool mayHostTerminal(std::string_view name) {
        if (isFirefox(name))
            return true;
        for (std::string_view app : {"code", "codium", "vscodium", "cursor", "windsurf", "antigravity", "epiphany", "org.gnome.Epiphany", "orca", "vaultid", "chromium",
                                     "google-chrome", "brave", "microsoft-edge"})
            if (name == app || (name.size() > app.size() && name.substr(0, app.size()) == app && name[app.size()] == '-'))
                return true;
        return false;
    }

    static bool useWebPreedit(InputContext* ic, Word& word, std::string_view name) {
        const auto caps = ic->capabilityFlags();
        if (!caps.test(CapabilityFlag::Preedit) || !caps.test(CapabilityFlag::SurroundingText) || caps.test(CapabilityFlag::Url) || !ic->surroundingText().isValid() ||
            !mayHostTerminal(name))
            return false;
        if (!isBlankSurrounding(ic->surroundingText().text())) {
            word.resetWebField();
            return false;
        }
        // Empty reports immediately after a commit can also be a slow editor.
        if ((word.canvasFallback || word.hiddenReport) && word.hiddenSince != Clock::time_point{} && Clock::now() - word.hiddenSince >= std::chrono::milliseconds(60))
            word.webTerminal = true;
        if (word.hiddenSince == Clock::time_point{})
            word.hiddenSince = Clock::now();
        return word.webTerminal && !word.pendingActive;
    }

    Mode configuredMode(std::string_view program, std::string_view frontend, std::string_view name) const {
        const Pair* match = nullptr;
        for (const auto& rule : *settings.apps) {
            if (*rule.key == program) {
                match = &rule;
                break;
            }
            if (!match && !name.empty() && appName(*rule.key, frontend == "ibus") == name)
                match = &rule;
        }
        if (match) {
            const auto& value = *match->value;
            if (value == "Auto")
                return Mode::Auto;
            else if (value == "Preedit")
                return Mode::Preedit;
            else if (value == "Backspace")
                return Mode::Backspace;
            else if (value == "Direct")
                return Mode::Surrounding;
        }
        return static_cast<Mode>(*settings.mode);
    }

    void begin(InputContext* ic, Word& word) const {
        const auto             caps     = ic->capabilityFlags();
        const std::string_view frontend = ic->frontend();
        const auto&            program  = ic->program();
        const auto             name     = appName(program, frontend == "ibus");
        word.mode                       = configuredMode(program, frontend, name);
        if (!word.pendingActive)
            word.target = {};
        const bool hasText = caps.test(CapabilityFlag::SurroundingText) && ic->surroundingText().isValid();
        if (word.mode == Mode::Auto || word.mode == Mode::Backspace) {
            const auto client = photon::xClient(frontend, name);
            if (client != photon::XClient::None) {
                if (!word.pendingActive)
                    word.target = photon::focusedTarget(client);
                word.inlineText = !word.target.window;
                word.mode       = word.inlineText ? Mode::Preedit : Mode::Backspace;
                return;
            }
            if (word.mode == Mode::Auto && useWebPreedit(ic, word, name)) {
                word.inlineText = true;
                word.mode = Mode::Preedit;
                return;
            }
            const bool gtk4     = isGtk4(ic);
            const bool terminal = isTerminalIC(ic);
            // GPUI draws forwarded keys and commits together. Other XIM clients may reorder them.
            const bool gpui   = name == "zed-editor" || name == ".zed-editor-wrapped" || name == "zed" || name == "teams";
            const bool noKeys = gtk4 || isGnomeShell(ic) || (frontend == "xim" && !gpui) ||
                (frontend == "fcitx4" && !(caps & CapabilityFlags{CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText}));
            // KGX behind GNOME Shell ignores DEL. SDL only consumes commits and preedit.
            if (name.substr(0, 3) == "SDL" || (terminal && frontend == "ibus" && name == "org.gnome.Console" && caps.test(CapabilityFlag::Preedit)))
                word.mode = Mode::Preedit;
            else if (terminal && usesTerminalDel(ic, name, gtk4))
                word.mode = Mode::Terminal;
            else if (terminal && frontend == "dbus" && (name == "org.kde.konsole" || name == "konsole"))
                word.mode = Mode::Backspace;
            else if (hasText && !terminal && !word.canvasFallback && (noKeys || (word.mode == Mode::Auto && frontend != "ibus")))
                word.mode = Mode::Surrounding;
            else
                word.mode = noKeys ? Mode::Preedit : Mode::Backspace;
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
                // Newlines in a shell commit can execute a command.
                if (row.value->find_first_of("\r\n") != std::string::npos && (word.webTerminal || isTerminalIC(ic)))
                    return false;
                replaceText(instance, ic, word, *row.value);
                return true;
            }
        }
        return false;
    }

public:
    explicit Photon(Instance *owner) : instance(owner) {
        instance->inputContextManager().registerProperty("PhotonVNKeyState", &words);
        surroundingWatcher = instance->watchEvent<EventType::InputContextSurroundingTextUpdated>(EventWatcherPhase::PostInputMethod, [this](SurroundingTextUpdatedEvent& event) {
            auto* ic   = event.inputContext();
            auto& word = *ic->propertyFor(&words);
            if (word.hiddenSince != Clock::time_point{} && ic->surroundingText().isValid()) {
                if (!isBlankSurrounding(ic->surroundingText().text()))
                    word.resetWebField();
                else if (word.lastCommit >= word.hiddenSince)
                    word.hiddenReport = true;
            }
            deletionReported(ic, word);
        });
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
            word.timing = {};
            word.resetWebField();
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
        if (!word.inlineText && !isGnomeShell(ic) && (word.mode == Mode::Backspace || word.mode == Mode::Surrounding)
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
        if (word.target.window && event.type() == EventType::InputContextFocusOut) {
            word.clearAll();
            return;
        }
        // Web editors (Chromium, Lexical, Google Docs) briefly toggle focus on commit or BackSpace.
        if (event.type() == EventType::InputContextFocusOut && !word.inlineText && !isGnomeShell(ic)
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
            word.resetWebField();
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
        const auto ch   = Key::keySymToUnicode(sym);
        const int  vMode = *settings.vimMode;
        if (vMode == 0 && word.vim.autoVim)
            word.vim.leaveAuto();
        if (vMode == 1 && !word.vim.autoVim && (word.webTerminal || isTerminalIC(ic))) {
            if (sym == FcitxKey_Return || sym == FcitxKey_KP_Enter) {
                std::string_view trimmed = word.vim.shellLine;
                while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t'))
                    trimmed.remove_prefix(1);
                while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t'))
                    trimmed.remove_suffix(1);
                if (startsVimCommand(trimmed) || (word.vim.suspended && trimmed == "fg")) {
                    word.vim.autoVim   = true;
                    word.vim.suspended = false;
                    word.vim.enterNormal();
                }
                word.vim.shellLine.clear();
            } else if (sym == FcitxKey_BackSpace && !mods) {
                if (!word.vim.shellLine.empty())
                    word.vim.shellLine.pop_back();
            } else if (!mods && ch >= 32 && ch < 127) {
                if (word.vim.shellLine.size() < 128)
                    word.vim.shellLine.push_back(static_cast<char>(ch));
            } else {
                word.vim.shellLine.clear();
            }
        }
        if (word.vim.active(vMode)) {
            if (word.vim.phase == VimPhase::Off)
                word.vim.phase = VimPhase::Insert;
            const bool ctrl = mods == KeyState::Ctrl;
            if (ctrl && word.vim.autoVim && (sym == FcitxKey_z || sym == FcitxKey_Z)) {
                finish(ic, word);
                word.history.clear();
                word.vim.leaveAuto();
                word.vim.suspended = true;
                return;
            }
            const bool vimEsc = sym == FcitxKey_Escape
                || (ctrl && (sym == FcitxKey_bracketleft
                             || ((sym == FcitxKey_c || sym == FcitxKey_C)
                                 && (word.vim.autoVim || word.vim.phase == VimPhase::CommandLine))));
            if (vimEsc) {
                finish(ic, word);
                word.history.clear();
                word.vim.enterNormal();
                return;
            }
            if (word.vim.phase == VimPhase::CommandLine) {
                if (sym == FcitxKey_Return || sym == FcitxKey_KP_Enter) {
                    if (word.vim.autoVim && isVimQuitCommand(word.vim.cmdLine))
                        word.vim.leaveAuto();
                    else
                        word.vim.enterNormal();
                } else if (sym == FcitxKey_BackSpace && !mods) {
                    if (word.vim.cmdLine.empty())
                        word.vim.enterNormal();
                    else
                        word.vim.cmdLine.pop_back();
                } else if (!mods && ch >= 32 && ch < 127 && word.vim.cmdLine.size() < 128) {
                    word.vim.cmdLine.push_back(static_cast<char>(ch));
                }
                return;
            }
            if (word.vim.phase == VimPhase::Normal || word.vim.phase == VimPhase::Visual) {
                if (!mods && ch >= 32 && ch < 127)
                    stepVimNormal(word.vim, static_cast<char>(ch));
                else
                    word.vim.seq.clear();
                return;
            }
        }
        if (matchesPress(key, deleteWordKey)) {
            word.commandLength = 0;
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
            if (!word.target.window && (ic->frontend() != std::string_view("ibus") || isGnomeShell(ic)) && deletePreviousWord(ic)) {
                popHistoryWord(word);
                event.filterAndAccept();
                return;
            }
            const auto             caps         = ic->capabilityFlags();
            const std::string_view frontend     = ic->frontend();
            const auto&            program      = ic->program();
            const bool             shellConsole = frontend == "ibus" && appName(program, true) == "org.gnome.Console";
            if (!shellConsole && (word.mode == Mode::Terminal || caps.test(CapabilityFlag::Terminal))) {
                popHistoryWord(word);
                ic->commitString("\x17");
                event.filterAndAccept();
                return;
            }
            if (!word.inlineText && word.mode == Mode::Backspace) {
                while (!word.history.empty() && word.history.back().isSeparator && word.history.back().text == " ")
                    word.history.pop_back();
                if (!word.history.empty() && !word.history.back().isSeparator)
                    word.history.pop_back();
                else if (!hasSurroundingCheck(ic, word))
                    word.history.clear();
                else
                    popHistoryWord(word);
            }
            if (word.pendingActive) {
                word.pendingKeys.push_back(key);
                event.filterAndAccept();
            }
            return;
        }
        // Let Escape cancel/close GNOME Shell Overview instead of toggling raw text in place.
        if (matchesPress(key, restoreKey) && !word.keys.empty() && !(isGnomeShell(ic) && sym == FcitxKey_Escape)) {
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
        const auto& surrounding = ic->surroundingText();
        const bool  selection   = !word.inlineText && !word.pendingActive && ic->capabilityFlags().test(CapabilityFlag::SurroundingText) && surrounding.isValid() &&
            surrounding.cursor() != surrounding.anchor();
        if (selection) {
            if (!word.text.empty() && !isGtk4(ic) && !isGnomeShell(ic) && hasAutofillSelection(ic) && matches(ic, word.text, true)) {
                if (sym == FcitxKey_BackSpace)
                    return;
                word.mode = Mode::Backspace;
            } else {
                word.clearAll();
                if (sym == FcitxKey_BackSpace)
                    return;
            }
        }
        if (surrounding.isValid() && !isBlankSurrounding(surrounding.text())) {
            word.resetWebField();
        }
        if (!selection && !word.pendingActive && !word.inlineText && !word.text.empty() && hasSurroundingCheck(ic, word) && !matches(ic, word.text)) {
            const auto &s = ic->surroundingText();
            // Canvas editors (Google Docs/Sheets/Slides) clear their hidden contenteditable right after a commit.
            if (word.mode == Mode::Surrounding && !isGnomeShell(ic) && !isGtk4(ic) && sym != FcitxKey_Return && g_utf8_strlen(word.text.c_str(), -1) == 1 && s.isValid() &&
                isBlankSurrounding(s.text())) {
                word.canvasFallback = true;
                word.mode           = Mode::Backspace;
            } else {
                word.clearAll();
            }
        }
        auto chEdit = ch;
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
            if (chEdit < 128 && (g_ascii_isalnum(chEdit) || chEdit == '-' || chEdit == '_' || chEdit == ':' || chEdit == '.')) {
                ++word.commandLength;
                if (word.pendingActive) {
                    word.pendingCommit.push_back(static_cast<char>(chEdit));
                    event.filterAndAccept();
                }
                return;
            }
            word.commandLength = 0;
        }
        if (chEdit == '/' && word.keys.empty() && !isGnomeShell(ic)) {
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
        if (sym == FcitxKey_BackSpace && word.keys.empty()) {
            if (popSeparatorForBackspace(ic, word)) {
                if (word.pendingActive) {
                    erasePendingChar(instance, ic, word);
                    event.filterAndAccept();
                } else if (isGnomeShell(ic) && deleteBeforeCursor(ic)) {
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
        if (sym == FcitxKey_BackSpace && !word.keys.empty()) chEdit = '\b';
        else if (!(chEdit < 128 && (g_ascii_isalpha(chEdit) || (*settings.vni && g_ascii_isdigit(chEdit))
                  || (!*settings.vni && *settings.brackets && (chEdit == '[' || chEdit == ']' || chEdit == '{' || chEdit == '}'))))) {
            const bool isSep = sym == FcitxKey_space || (chEdit < 128 && (g_ascii_ispunct(chEdit) || g_ascii_isdigit(chEdit)));
            bool expanded = false;
            if (sym == FcitxKey_space || sym == FcitxKey_Return || (chEdit < 128 && g_ascii_ispunct(chEdit)))
                expanded = expand(ic, word);
            if (isSep && !word.inlineText) {
                if (expanded) {
                    word.history.clear();
                } else {
                    if (!word.text.empty())
                        word.pushHistory({word.keys, word.text, word.rawMode, false});
                    if (!word.history.empty()) {
                        const char sepChar = sym == FcitxKey_space ? ' ' : static_cast<char>(chEdit);
                        word.pushHistory({std::string(1, sepChar), std::string(1, sepChar), false, true});
                    }
                }
            } else {
                word.history.clear();
            }
            const bool hadWord = !word.text.empty();
            finish(ic, word);
            if (word.pendingActive) {
                if (isSep) {
                    word.pendingCommit.push_back(sym == FcitxKey_space ? ' ' : static_cast<char>(chEdit));
                } else if (sym == FcitxKey_BackSpace) {
                    erasePendingChar(instance, ic, word);
                } else {
                    word.pendingKeys.push_back(key);
                }
                event.filterAndAccept();
            } else if (isGnomeShell(ic)) {
                // GNOME Shell ClutterText in Overview drops unhandled async IM keys when it lacks stage focus.
                if (isSep && (sym != FcitxKey_space || hadWord || !ic->surroundingText().text().empty())) {
                    word.lastCommit = Clock::now();
                    ic->commitString(std::string(1, sym == FcitxKey_space ? ' ' : static_cast<char>(chEdit)));
                    event.filterAndAccept();
                } else if (sym == FcitxKey_BackSpace && deleteBeforeCursor(ic)) {
                    event.filterAndAccept();
                }
            }
            return;
        }
        if (word.keys.size() >= maxKeys) {
            finish(ic, word);
            word.history.clear();
        }
        if (word.keys.empty()) begin(ic, word);
        word.keys.push_back(static_cast<char>(chEdit));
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
