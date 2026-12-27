// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/engine.h"
#include "../src/input-timing.h"
#include <fcitx/action.h>
#include <fcitx/statusarea.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx-config/iniparser.h>
#include <fcitx-utils/event.h>
#include <glib.h>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <memory>
#include <thread>

using namespace fcitx;
void check(bool ok, const std::string& message) {
    if (!ok) {
        std::cerr << "FAIL " << message << '\n';
        std::exit(1);
    }
}
struct Field final : InputContext {
    std::string line;
    int presses = 0, releases = 0, deletions = 0, commits = 0;
    std::vector<KeySym> forwardedOther;
    const char* frontendName;
    explicit Field(Instance& instance, const char* program = "editor", const char* frontend = "test") :
        InputContext(instance.inputContextManager(), program), frontendName(frontend) {
        created();
        setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::SurroundingText});
        focusIn();
        sync();
    }
    ~Field() override {destroy();}
    const char* frontend() const override {
        return frontendName;
    }
    void sync() {
        auto len = g_utf8_strlen(line.c_str(), -1);
        surroundingText().setText(line,len,len);
    }
    void commitStringImpl(const std::string &text) override {
        ++commits;
        line += text;
    }
    void deleteSurroundingTextImpl(int offset,unsigned size) override {
        ++deletions;
        check(offset == -int(size), "delete before cursor");
        auto count = g_utf8_strlen(line.c_str(),-1);
        check(count >= size, "delete within word");
        line.resize(g_utf8_offset_to_pointer(line.c_str(), count-size) - line.c_str());
    }
    void forwardKeyImpl(const ForwardKeyEvent& event) override {
        if (event.key().sym() != FcitxKey_BackSpace) {
            if (!event.isRelease()) {
                forwardedOther.push_back(event.key().sym());
                if (event.key().sym() == FcitxKey_Return)
                    line += '\n';
            }
            return;
        }
        if (event.isRelease()) {
            ++releases;
            return;
        }
        ++presses;
        check(!line.empty(), "no removal before field start");
        line.resize(g_utf8_find_prev_char(line.c_str(), line.c_str() + line.size()) - line.c_str());
    }
    void updatePreeditImpl() override {}
};

#ifdef PHOTON_TEST_X11
#include "x11-input.h"
#endif

int main(int argc, char** args) {
    auto        path = (std::filesystem::temp_directory_path() / "pv-test-XXXXXX").string();
    const char* root = mkdtemp(path.data());
    check(root != nullptr, "temp directory");
    setenv("HOME",root,1);
    setenv("XDG_CONFIG_HOME",root,1);
    setenv("XDG_DATA_HOME",root,1);
    setenv("XDG_CACHE_HOME",root,1);
    char name[]="photon-tests", disabled[]="--disable=all";
    char *argv[]={name,disabled,nullptr};
    Instance instance(2,argv);
    instance.addonManager().registerDefaultLoader(nullptr);
    instance.initialize();
    std::unique_ptr<InputMethodEngine> engine(createPhoton(&instance));
    Field field(instance);
    InputMethodEntry entry("photon-vnkey","Photon VNKey","vi","photon-vnkey");
#ifdef PHOTON_TEST_X11
    if (argc == 2) {
        const auto result = testXInput(instance, *engine, entry, args[1]);
        std::filesystem::remove_all(root);
        return result;
    }
#endif
    photon::InputTiming timing;
    check(timing.waitUs(20000) == 20000, "initial delay");
    timing.observed(15000);
    check(timing.waitUs(20000) == 30000, "delay includes report jitter");
    timing.timeout(30000);
    check(timing.waitUs(20000) == 60000, "missing report increases the delay");
    timing.observed(200000);
    check(timing.waitUs(20000) == 120000, "delay has a ceiling");
    for (int i = 0; i < 6; ++i)
        timing.observed(1000);
    check(timing.waitUs(20000) == 8000, "fast reports retire old delays");

    InputContextEvent activate(&field,EventType::InputContextFocusIn);
    engine->activate(entry,activate);
    auto menu = field.statusArea().actions(StatusGroup::InputMethod);
    check(menu.size()==3,"three menu actions");
    auto key = [&](KeySym sym, KeyStates states = KeyStates(), bool release = false) {
        KeyEvent event(&field, Key(sym, states), release);
        engine->keyEvent(entry, event);
        field.sync();
        return event.accepted();
    };
    auto type = [&](const std::string &keys) {
        for (char c : keys) {
            if (!key(static_cast<KeySym>(c))) {
                field.line += c;
                field.sync();
            }
        }
    };
    // Mode 0 (Auto) prefers SurroundingText when valid.
    type("tieengs vieetj ko dc toi di hoc :) ");
    check(field.line == "tiếng việt ko dc toi di hoc :) ", field.line);
    check(field.deletions > 0 && field.presses == 0, "Auto prefers SurroundingText when available");
    // Auto-restore English words in Auto/Surrounding mode.
    type("text world restore ");
    check(field.line.ends_with("text world restore "), "auto-restore English words: " + field.line);
    // Tap Control_L (press + release) breaks word; Control_R does not.
    type("tieen");
    check(!key(FcitxKey_Control_L), "Control_L press passes through");
    check(!key(FcitxKey_Control_L, KeyStates(), true), "Control_L release passes through");
    type("s ");
    check(field.line.ends_with("tiêns "), "Control_L tap breaks the word");
    type("tieen");
    check(!key(FcitxKey_Control_R), "Control_R passes through");
    type("s ");
    check(field.line.ends_with("tiến "), "Control_R keeps the word");
    // Esc toggles EN <-> VI, including after BackSpace.
    type("aw");
    check(key(FcitxKey_Escape) && field.line.ends_with("aw"), "Esc restores raw");
    check(key(FcitxKey_Escape) && field.line.ends_with("ă"), "Esc toggles back to Vietnamese");
    check(key(FcitxKey_Escape) && field.line.ends_with("aw"), "Esc toggles to raw again");
    type(" tieengs");
    check(key(FcitxKey_BackSpace) && field.line.ends_with("tiến"), "backspace in word");
    check(key(FcitxKey_Escape) && field.line.ends_with("tieens"), "Esc restores raw after backspace");
    type(" aa");
    check(key(FcitxKey_BackSpace) && field.line.ends_with(" "), "backspace deletes composed char");
    // Ctrl+Backspace in Surrounding mode deletes active word, then deletes previous words repeatedly.
    type("xin chaof");
    check(!key(FcitxKey_Control_L), "Control_L press before Ctrl+Backspace");
    check(key(FcitxKey_BackSpace, KeyState::Ctrl) && field.line.ends_with("xin "), "1st Ctrl+Backspace erases active word in Surrounding");
    check(key(FcitxKey_BackSpace, KeyState::Ctrl) && field.line.ends_with(" "), "2nd Ctrl+Backspace erases previous committed word in Surrounding");
    check(!key(FcitxKey_Control_L, KeyStates(), true), "Control_L release after Ctrl+Backspace");
    menu[0]->activate(&field);
    type("Vie65t ");
    check(field.line.ends_with("Việt "), "VNI menu");
    menu[0]->activate(&field);
    // Auto falls back to Backspace when SurroundingText is unavailable.
    field.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit});
    const int before = field.presses;
    type("tieengs");
    check(field.line.ends_with("tiếng") && field.inputPanel().clientPreedit().empty(), "Auto falls back to Backspace without surrounding text");
    check(field.presses == before + 4 && field.presses == field.releases, "replace only changed suffix");
    // Ctrl+Backspace in Backspace mode clears state and passes through to app.
    check(!key(FcitxKey_Control_L), "Control_L press in Backspace");
    check(!key(FcitxKey_BackSpace, KeyState::Ctrl), "Ctrl+Backspace passes through in Backspace mode");
    check(!key(FcitxKey_Control_L, KeyStates(), true), "Control_L release in Backspace");
    // Auto-restore English word in Backspace mode.
    type(" text ");
    check(field.line.ends_with(" text "), "auto-restore in Backspace mode: " + field.line);
    // Auto falls back to Preedit when neither Surrounding nor Backspace is safe (GTK4 without KeyEventOrderFix).
    {
        Field gtk4App(instance, "gedit", "dbus");
        gtk4App.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit});
        for (char c : std::string("tieengs")) {
            KeyEvent ev(&gtk4App, Key(static_cast<KeySym>(c)), false);
            engine->keyEvent(entry, ev);
            check(ev.accepted(), "gtk4 auto preedit accepts key");
        }
        check(gtk4App.line.empty() && gtk4App.inputPanel().clientPreedit().toString() == "tiếng", "Auto falls back to Preedit on GTK4 without KeyEventOrderFix");
        // reset() commits preedit when ClientUnfocusCommit is absent and CommitOnReset is true.
        InputContextEvent resetEv(&gtk4App, EventType::InputContextReset);
        engine->reset(entry, resetEv);
        check(gtk4App.line == "tiếng" && gtk4App.inputPanel().clientPreedit().empty(), "reset commits preedit when client lacks ClientUnfocusCommit");
        // With ClientUnfocusCommit, reset() must not double-commit.
        gtk4App.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::ClientUnfocusCommit});
        for (char c : std::string("aw")) {
            KeyEvent ev(&gtk4App, Key(static_cast<KeySym>(c)), false);
            engine->keyEvent(entry, ev);
        }
        engine->reset(entry, resetEv);
        check(gtk4App.line == "tiếng" && gtk4App.inputPanel().clientPreedit().empty(), "reset skips commit when ClientUnfocusCommit is set");
    }
    type(" ");
    type("/status");
    check(field.line.ends_with(" /status") && !key(FcitxKey_Return), "raw command in Backspace mode");
    field.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Terminal, CapabilityFlag::Preedit});
    type("aw");
    check(field.line.ends_with("a\x7f"
                               "ă"),
          "terminal receives DEL before replacement");
    check(!key(FcitxKey_Return), "terminal handles Return after immediate typing");
    // Ctrl+Backspace in Terminal mode erases active word with DEL, then previous words with Ctrl+W.
    type("ab");
    check(key(FcitxKey_BackSpace, KeyState::Ctrl) && field.line.ends_with("ab\x7f\x7f"), "1st Ctrl+Backspace erases active word in Terminal");
    check(key(FcitxKey_BackSpace, KeyState::Ctrl) && field.line.ends_with("\x17"), "2nd Ctrl+Backspace sends Ctrl+W in Terminal");
    auto typeInTerminal = [&](Field& console, const std::string& keys) {
        console.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit});
        for (char c : keys) {
            KeyEvent event(&console, Key(static_cast<KeySym>(c)), false);
            engine->keyEvent(entry, event);
            check(event.accepted(), "terminal accepts Telex keys");
        }
    };
    auto sendText = [&](Field& app, const std::string& keys) {
        for (char c : keys) {
            KeyEvent event(&app, Key(static_cast<KeySym>(c)), false);
            engine->keyEvent(entry, event);
            if (!event.accepted())
                app.line += c;
        }
    };
    for (auto [name, frontend] : {std::pair{"xterm", "xim"}, {"GLFW_Application", "ibus"}, {"gtk4-im:kgx_kgx.desktop", "ibus"}}) {
        Field term(instance, name, frontend);
        typeInTerminal(term, "aw");
        check(term.line == "a\x7fă" && !term.presses, std::string(name) + " erases through the PTY");
    }
    for (const auto* frontend : {"wayland", "wayland_v2"}) {
        Field term(instance, "kitty", frontend);
        term.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Terminal, CapabilityFlag::SurroundingText, CapabilityFlag::Preedit});
        sendText(term, "daau");
        check(term.line == "da\x7fâu" && !term.deletions, "Terminal purpose overrides empty surrounding text");
    }
    {
        Field zed(instance, "zed-editor", "xim");
        typeInTerminal(zed, "aw");
        check(zed.line == "ă" && zed.presses == 1, "GPUI receives Backspace and commit together");
        Field game(instance, "SDL_App", "ibus");
        typeInTerminal(game, "aw");
        check(game.line.empty() && !game.presses && game.inputPanel().clientPreedit().toString() == "ă", "SDL keeps preedit");
    }
    for (const auto* program : {"ptyxis", "kgx"}) {
        Field terminal(instance, program, "dbus");
        typeInTerminal(terminal, "aw");
        check(terminal.line == "a\x7fă" && terminal.inputPanel().clientPreedit().empty(), "GTK Fcitx keeps direct typing");
        // Spurious VTE reset mid-word (fish/TUI redraw) must not drop the active word.
        Field redraw(instance, program, "dbus");
        typeInTerminal(redraw, "bo");
        InputContextEvent resetEv(&redraw, EventType::InputContextReset);
        engine->reset(entry, resetEv);
        typeInTerminal(redraw, "o");
        check(redraw.line == "bo\x7fô", "VTE terminal survives mid-word reset: " + redraw.line);
    }
    {
        Field tg(instance, "org.telegram.desktop.desktop", "ibus");
        tg.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText});
        Field brave(instance, "brave-browser.desktop", "ibus");
        brave.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText});
        Field gemini(instance, "brave-browser.desktop", "ibus");
        gemini.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText});
        Field geminiSwitch(instance, "brave-browser.desktop", "ibus");
        geminiSwitch.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText});
        Field geminiDelayed(instance, "brave-browser.desktop", "ibus");
        geminiDelayed.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText});
        Field braveHist(instance, "brave-browser.desktop", "ibus");
        braveHist.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText});
        Field draftJs(instance, "brave-browser.desktop", "ibus");
        draftJs.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText});
        Field omnibox(instance, "brave-browser.desktop", "ibus");
        omnibox.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText, CapabilityFlag::Url});
        Field gdocs(instance, "firefox", "dbus");
        gdocs.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText, CapabilityFlag::KeyEventOrderFix});
        Field fbSearch(instance, "firefox", "dbus");
        fbSearch.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText, CapabilityFlag::KeyEventOrderFix});
        Field selApp(instance, "firefox", "ibus");
        selApp.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::SurroundingText});
        Field                            browser(instance, "chromium", "wayland_v2");
        std::unique_ptr<EventSourceTime> reportCheck;
        Field                            webBrowser(instance, "gtk3-im:firefox", "ibus");
        Field                            webTerminal(instance, "code", "wayland");
        Field                            address(instance, "org.mozilla.firefox.desktop", "wayland");
        Field                            document(instance, "soffice", "ibus");
        Field                            privateField(instance, "firefox", "ibus");
        Field                            editor(instance, "sublime_text", "dbus");
        editor.setCapabilityFlags(CapabilityFlags{CapabilityFlag::SurroundingText, CapabilityFlag::Preedit, CapabilityFlag::KeyEventOrderFix});
        Field konsole(instance, "org.kde.konsole", "wayland");
        konsole.setCapabilityFlags(
            CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::ClientUnfocusCommit, CapabilityFlag::SurroundingText});
        auto konsoleKey = [&](KeySym sym) {
            KeyEvent event(&konsole, Key(sym), false);
            engine->keyEvent(entry, event);
            return event.accepted();
        };
        int                                tgCommitsBefore = 0;
        std::vector<std::function<void()>> steps           = {
            // Step 0: Telegram huyfnh (deferred commit + rapid follow-up batching).
            [&]() {
                // Traditional placement rewrites both vowels, exercising two deferred backspaces.
                RawConfig style;
                style.setValueByPath("ModernStyle", "False");
                engine->setConfig(style);
                for (char c : std::string("huyf")) {
                    KeyEvent ev(&tg, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    check(ev.accepted(), "telegram ibus accepts key");
                }
                check(tg.presses == 2 && tg.line == "h", "ibus defers commit after BackSpace: " + tg.line);
                tgCommitsBefore = tg.commits;
                for (char c : std::string("nh")) {
                    KeyEvent ev(&tg, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    check(ev.accepted(), "telegram rapid follow-up key accepted");
                }
                check(tg.presses == 2 && tg.commits == tgCommitsBefore, "rapid edits batch into pendingCommit without extra BackSpaces");
            },
            // Step 1: Verify huyfnh committed atomically, then test huynhf + tieesn + Return.
            [&]() {
                check(tg.line == "huỳnh" && tg.commits == tgCommitsBefore + 1, "telegram huyfnh commits atomically: " + tg.line);
                RawConfig style;
                style.setValueByPath("ModernStyle", "True");
                engine->setConfig(style);
                tg.line.clear();
                {
                    KeyEvent ret(&tg, Key(FcitxKey_Return), false);
                    engine->keyEvent(entry, ret);
                }
                for (char c : std::string("huynhf tieesn")) {
                    KeyEvent ev(&tg, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    if (!ev.accepted())
                        tg.line += c;
                }
                {
                    KeyEvent ret(&tg, Key(FcitxKey_Return), false);
                    engine->keyEvent(entry, ret);
                    check(ret.accepted(), "Return queued behind pending ibus commit");
                }
                check(tg.forwardedOther.empty(), "Return must not fire before pending commit flushes");
            },
            // Step 2: Verify huynhf tieesn + Return, then test BackSpace during deferred window.
            [&]() {
                check(tg.line == "huỳnh tiến\n" && tg.forwardedOther.size() == 1 && tg.forwardedOther[0] == FcitxKey_Return,
                      "telegram huynhf tieesn + Return lands in order: " + tg.line);
                tg.line.clear();
                for (char c : std::string("tieengs ")) {
                    KeyEvent ev(&tg, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    if (!ev.accepted())
                        tg.line += c;
                }
                {
                    KeyEvent bs1(&tg, Key(FcitxKey_BackSpace), false);
                    engine->keyEvent(entry, bs1);
                    check(bs1.accepted(), "BackSpace pops pending separator");
                    KeyEvent bs2(&tg, Key(FcitxKey_BackSpace), false);
                    engine->keyEvent(entry, bs2);
                    check(bs2.accepted(), "BackSpace edits restored word inside pendingCommit");
                }
            },
            // Step 3: Verify BackSpace during deferred window, then run Brave/Gemini ibus scenarios.
            [&]() {
                check(tg.line == "tiến", "BackSpace during deferred window preserves word: " + tg.line);
                // Do not sync surroundingText after each key to simulate GNOME Shell ibus lag.
                for (char c : std::string("booot")) {
                    KeyEvent ev(&brave, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    check(ev.accepted(), "brave ibus accepts key");
                }
                // Transient FocusOut -> FocusIn right after BackSpace replacement (Gemini empty contenteditable).
                for (char c : std::string("ow")) {
                    KeyEvent ev(&gemini, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    check(ev.accepted(), "gemini ow accepts key");
                }
                InputContextEvent resetEv(&gemini, EventType::InputContextReset);
                InputContextEvent focusOut(&gemini, EventType::InputContextFocusOut);
                InputContextEvent focusIn(&gemini, EventType::InputContextFocusIn);
                engine->reset(entry, resetEv);
                engine->deactivate(entry, focusOut);
                engine->activate(entry, focusIn);
                engine->reset(entry, resetEv);
                {
                    KeyEvent ev(&gemini, Key(FcitxKey_r), false);
                    engine->keyEvent(entry, ev);
                    check(ev.accepted(), "gemini r accepts key after focus bounce");
                }
                // Real IM switch must still clear the active word.
                for (char c : std::string("ow")) {
                    KeyEvent ev(&geminiSwitch, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                }
                InputContextEvent switchOut(&geminiSwitch, EventType::InputContextSwitchInputMethod);
                InputContextEvent switchIn(&geminiSwitch, EventType::InputContextFocusIn);
                engine->deactivate(entry, switchOut);
                engine->activate(entry, switchIn);
                {
                    KeyEvent ev(&geminiSwitch, Key(FcitxKey_r), false);
                    engine->keyEvent(entry, ev);
                }
                // Delayed FocusIn (>150ms) setup.
                for (char c : std::string("ow")) {
                    KeyEvent ev(&geminiDelayed, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                }
                // Line History Stack in Backspace mode (Brave ibus).
                for (char c : std::string("xin chao ")) {
                    KeyEvent ev(&braveHist, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    if (!ev.accepted())
                        braveHist.line += c;
                }
                {
                    KeyEvent bs(&braveHist, Key(FcitxKey_BackSpace), false);
                    engine->keyEvent(entry, bs);
                    check(!bs.accepted(), "backspace deletes separator natively in Backspace mode");
                    braveHist.line.pop_back();
                }
                {
                    KeyEvent ev(&braveHist, Key(FcitxKey_f), false);
                    engine->keyEvent(entry, ev);
                }
                // Draft.js / Pinterest comment box toggles text-input-v3 (reset + FocusOut + FocusIn) after every commit.
                InputContextEvent draftReset(&draftJs, EventType::InputContextReset);
                InputContextEvent draftOut(&draftJs, EventType::InputContextFocusOut);
                InputContextEvent draftIn(&draftJs, EventType::InputContextFocusIn);
                for (char c : std::string("huyfnh")) {
                    KeyEvent ev(&draftJs, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    engine->reset(entry, draftReset);
                    engine->deactivate(entry, draftOut);
                    engine->activate(entry, draftIn);
                }
                // Chromium Omnibox inline autocomplete: selected suffix after cursor needs +1 BackSpace.
                for (char c : std::string("tie")) {
                    KeyEvent ev(&omnibox, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                }
                // Simulate Chromium selecting autocomplete suffix "nganh.com" after "tie".
                omnibox.line = "tienganh.com";
                omnibox.surroundingText().setText(omnibox.line, 3, 12);
                {
                    KeyEvent ev(&omnibox, Key(FcitxKey_e), false);
                    engine->keyEvent(entry, ev);
                    check(ev.accepted(), "omnibox e accepted");
                }
                // 2 BackSpaces must be sent: 1 to clear selection + 1 to erase 'e'.
                check(omnibox.presses == 2, "omnibox sends +1 BackSpace for autocomplete selection");
                // Simulate the 1st BackSpace clearing the selected suffix and the 2nd erasing 'e'.
                omnibox.line = "ti";
                omnibox.surroundingText().setText(omnibox.line, 2, 2);
                // Pressing BackSpace on "com" with selected autocomplete "/abcde" clears only the suggestion, not 'm'.
                {
                    Field urlBs(instance, "brave-browser.desktop", "ibus");
                    urlBs.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText, CapabilityFlag::Url});
                    for (char c : std::string("com")) {
                        KeyEvent ev(&urlBs, Key(static_cast<KeySym>(c)), false);
                        engine->keyEvent(entry, ev);
                    }
                    urlBs.line = "com/abcde";
                    urlBs.surroundingText().setText(urlBs.line, 3, 9);
                    KeyEvent bs1(&urlBs, Key(FcitxKey_BackSpace), false);
                    engine->keyEvent(entry, bs1);
                    check(!bs1.accepted(), "1st BackSpace passes through to clear autocomplete selection");
                    urlBs.line = "com";
                    urlBs.surroundingText().setText(urlBs.line, 3, 3);
                    KeyEvent bs2(&urlBs, Key(FcitxKey_BackSpace), false);
                    engine->keyEvent(entry, bs2);
                    check(bs2.accepted() && urlBs.line == "co", "2nd BackSpace erases 'm' after autocomplete cleared: " + urlBs.line);
                }
                // Canvas editor (Google Docs on Firefox dbus): blank surroundingText + reset + deferred dbus commit.
                InputContextEvent gdocsReset(&gdocs, EventType::InputContextReset);
                for (char c : std::string("huyfnh")) {
                    KeyEvent ev(&gdocs, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    check(ev.accepted(), "gdocs accepts key");
                    gdocs.surroundingText().setText("\xe2\x80\x8b", 1, 1);
                    engine->reset(entry, gdocsReset);
                }
                // Facebook search box on Firefox dbus: temporarily drops SurroundingText flag with stale text after huyf.
                for (char c : std::string("huy")) {
                    KeyEvent ev(&fbSearch, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    fbSearch.sync();
                }
                {
                    KeyEvent ev(&fbSearch, Key(FcitxKey_f), false);
                    engine->keyEvent(entry, ev);
                }
                // Firefox drops SurroundingText capability while surroundingText still holds stale "huy".
                fbSearch.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::KeyEventOrderFix});
                for (char c : std::string("nh")) {
                    KeyEvent ev(&fbSearch, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                }
                // Non-autocomplete selection + BackSpace on ibus Backspace mode clears active word state.
                for (char c : std::string("xin ban")) {
                    KeyEvent ev(&selApp, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                    if (!ev.accepted())
                        selApp.line += c;
                    selApp.sync();
                }
                selApp.surroundingText().setText("xin ban", 7, 4);
                {
                    KeyEvent bs(&selApp, Key(FcitxKey_BackSpace), false);
                    engine->keyEvent(entry, bs);
                    check(!bs.accepted(), "BackSpace on selection passes through and clears word state");
                }
                selApp.line = "xin ";
                selApp.sync();
                for (char c : std::string("tieengs")) {
                    KeyEvent ev(&selApp, Key(static_cast<KeySym>(c)), false);
                    engine->keyEvent(entry, ev);
                }
            },
            // Step 4: Verify Brave/Gemini/History/Draft.js/Omnibox/Google Docs/FB Search results and delayed FocusIn.
            [&]() {
                check(brave.line == "boot" && brave.deletions == 0 && brave.presses > 0, "Auto avoids ibus deleteSurroundingText in Brave: " + brave.line);
                check(gemini.line == "ở", "gemini owr survives transient focus bounce: " + gemini.line);
                check(geminiSwitch.line == "ơr", "IM switch clears active word: " + geminiSwitch.line);
                check(braveHist.line == "xin chào", "Backspace mode restores previous word from history: " + braveHist.line);
                check(draftJs.line == "huỳnh", "Draft.js per-commit reset preserves active word: " + draftJs.line);
                check(omnibox.line == "tiê", "omnibox autocomplete does not duplicate vowel: " + omnibox.line);
                check(gdocs.line == "huỳnh" && gdocs.deletions == 0 && gdocs.presses > 0,
                      "canvas editor falls back to Backspace with deferred dbus commit: " + gdocs.line);
                check(fbSearch.line == "huỳnh", "Firefox transient SurroundingText drop preserves active word: " + fbSearch.line);
                check(selApp.line == "xin tiếng", "Vietnamese resumes after selection BackSpace on ibus: " + selApp.line);
                InputContextEvent delayedOut(&geminiDelayed, EventType::InputContextFocusOut);
                InputContextEvent delayedIn(&geminiDelayed, EventType::InputContextFocusIn);
                engine->deactivate(entry, delayedOut);
                std::this_thread::sleep_for(std::chrono::milliseconds(160));
                engine->activate(entry, delayedIn);
                {
                    KeyEvent ev(&geminiDelayed, Key(FcitxKey_r), false);
                    engine->keyEvent(entry, ev);
                }
                check(geminiDelayed.line == "ơr", "delayed FocusIn clears active word: " + geminiDelayed.line);
            },
            [&]() {
                for (char c : std::string("da"))
                    check(konsoleKey(static_cast<KeySym>(c)), "Konsole accepts direct input");
                check(konsole.line == "da" && konsole.inputPanel().clientPreedit().empty(), "Konsole commits immediately");
                for (char c : std::string("au"))
                    check(konsoleKey(static_cast<KeySym>(c)), "Konsole accepts Telex replacement");
                check(konsole.line == "d" && konsole.presses == 1 && konsole.releases == 1 && !konsole.deletions, "Konsole waits for Backspace before committing the suffix");
                check(konsoleKey(FcitxKey_Return), "Konsole queues Return");
            },
            [&]() {
                check(konsole.line == "dâu\n", "Konsole submits the accented word before Return: " + konsole.line);
                for (char c : std::string("tieengs "))
                    check(konsoleKey(static_cast<KeySym>(c)), "Konsole batches rapid edits");
            },
            [&]() {
                check(konsole.line == "dâu\ntiếng ", "Konsole preserves rapid tone changes and Space: " + konsole.line);
                check(!konsoleKey(FcitxKey_BackSpace), "Konsole handles physical Backspace after Space");
                konsole.line.pop_back();
                check(konsoleKey(FcitxKey_f), "Konsole restores the previous word despite empty surrounding text");
            },
            [&]() { check(konsole.line == "dâu\ntiềng", "Konsole edits the previous tone: " + konsole.line); },
            [&]() {
                sendText(document, "a");
                document.line = "abcd";
                document.surroundingText().setText(document.line, 1, 4);
                sendText(document, "w");
                check(!document.presses && !document.deletions, "Writer selection must not erase the preceding letter");
                sendText(address, "a");
                address.line = "ab";
                address.surroundingText().setText(address.line, 1, 2);
                sendText(address, "w");
                check(address.line.empty() && address.presses == 2, "Firefox clears the suggestion before rewriting the vowel");
                address.sync();
                address.updateSurroundingText();
                sendText(address, "n");
                check(address.line.empty(), "Surrounding update does not commit reentrantly");
                reportCheck = instance.eventLoop().addTimeEvent(CLOCK_MONOTONIC, now(CLOCK_MONOTONIC) + 5000, 1000, [&](EventSourceTime*, uint64_t) {
                    check(address.line == "ăn", "Confirmed deletion releases the replacement before the fallback timer");
                    return false;
                });
                sendText(browser, "tieengs");
                check(browser.line == "ti" && browser.presses == 1, "Wayland waits when a canvas reports no typed text");
                sendText(editor, "daau");
                check(editor.line == "d" && editor.presses == 1, "Silent editor defers replacement");
                sendText(privateField, "aw");
                privateField.setCapabilityFlags(CapabilityFlag::Password);
            },
            [&]() {
                check(address.line == "ăn", "Firefox address bar receives the replacement once");
                check(browser.line == "tiếng" && !browser.deletions, "Wayland canvas preserves rapid edits");
                check(editor.line == "dâu", "Silent editor applies one replacement");
                check(privateField.line.empty(), "Pending replacement never reaches a password field");
                privateField.setCapabilityFlags(CapabilityFlag::Preedit);
                sendText(privateField, "s");
                check(privateField.line == "s", "Leaving private input starts a new word");
            },
            [&]() {
                sendText(webBrowser, "abc ");
                webBrowser.updateSurroundingText();
                sendText(webTerminal, "chao ");
                webTerminal.updateSurroundingText();
            },
            [&]() {
                webBrowser.updateSurroundingText();
                webTerminal.updateSurroundingText();
            },
            [&]() {
                sendText(webBrowser, "aw");
                check(!webBrowser.presses && webBrowser.inputPanel().clientPreedit().toString() == "ă", "Firefox xterm.js hides commits on IBus");
                sendText(webTerminal, "tieengs");
                check(webTerminal.line == "chao " && webTerminal.inputPanel().clientPreedit().toString() == "tiếng",
                      "xterm.js composes subsequent words without deleting unseen letters");
                sendText(webTerminal, " ");
                check(webTerminal.line == "chao tiếng ", "xterm.js commits once");
                webTerminal.sync();
                webTerminal.updateSurroundingText();
                sendText(webTerminal, "a");
                webTerminal.sync();
                sendText(webTerminal, "w");
                check(webTerminal.line == "chao tiếng ă" && webTerminal.deletions == 1, "visible editor in the same window resumes direct input");
            },
        };
        size_t idx = 0;
        std::unique_ptr<EventSourceTime> driver;
        std::function<void()> next;
        next = [&]() {
            if (idx >= steps.size()) {
                instance.eventLoop().exit();
                return;
            }
            steps[idx++]();
            if (idx >= steps.size()) {
                instance.eventLoop().exit();
                return;
            }
            driver = instance.eventLoop().addTimeEvent(
                CLOCK_MONOTONIC, now(CLOCK_MONOTONIC) + 55000, 1000,
                [&](EventSourceTime*, uint64_t) {
                    next();
                    return false;
                });
        };
        next();
        instance.eventLoop().exec();
    }
    // Line History Stack in SurroundingText mode: multi-word backspace, Esc raw restore, Ctrl+Backspace sync, cursor safety.
    {
        Field hist(instance, "editor", "test");
        auto hkey = [&](KeySym sym, KeyStates states = KeyStates(), bool release = false) {
            KeyEvent ev(&hist, Key(sym, states), release);
            engine->keyEvent(entry, ev);
            if (!ev.accepted() && !release) {
                if (sym == FcitxKey_BackSpace && !hist.line.empty())
                    hist.line.resize(g_utf8_find_prev_char(hist.line.c_str(), hist.line.c_str() + hist.line.size()) - hist.line.c_str());
                else if (sym < 128 && states == KeyStates())
                    hist.line += static_cast<char>(sym);
            }
            hist.sync();
            return ev.accepted();
        };
        auto htype = [&](const std::string& s) {
            for (char c : s)
                hkey(static_cast<KeySym>(c));
        };
        htype("xin chao ");
        check(!hkey(FcitxKey_BackSpace), "backspace deletes space and restores chao");
        htype("f");
        check(hist.line == "xin chào", "Surrounding restores previous word for tone marking: " + hist.line);
        // Continue backspacing through "chào" and " " to reach "xin".
        for (int i = 0; i < 4; ++i)
            check(hkey(FcitxKey_BackSpace), "backspace inside restored word");
        check(hist.line == "xin ", "word erased back to space: " + hist.line);
        check(!hkey(FcitxKey_BackSpace), "backspace deletes space before xin");
        htype("f");
        check(hist.line == "xìn", "multi-word history backspace reaches earlier word: " + hist.line);
        // Esc restores raw keys after returning to a composed word.
        htype(" tieengs ");
        check(!hkey(FcitxKey_BackSpace), "backspace before Esc raw restore");
        check(hkey(FcitxKey_Escape) && hist.line == "xìn tieengs", "Esc restores raw on popped word: " + hist.line);
        // Ctrl+Backspace pops history in sync with deleted words.
        hist.line.clear();
        hist.sync();
        hkey(FcitxKey_Return);
        htype("mot hai ba");
        check(hkey(FcitxKey_BackSpace, KeyState::Ctrl) && hist.line == "mot hai ", "1st Ctrl+BS erases active word");
        check(hkey(FcitxKey_BackSpace, KeyState::Ctrl) && hist.line == "mot ", "2nd Ctrl+BS erases previous word and pops history");
        check(!hkey(FcitxKey_BackSpace), "BS after Ctrl+BS deletes space and restores mot");
        htype("oj");
        check(hist.line == "một", "editing word before Ctrl+BS deleted words: " + hist.line);
        // Navigation keys clear history.
        htype(" chao ");
        hkey(FcitxKey_Left);
        check(!hkey(FcitxKey_BackSpace), "BS after Left arrow does not restore");
        htype("f");
        check(hist.line == "một chaof", "Left arrow cleared history: " + hist.line);
        // Mismatched surrounding text (cursor jumped via click) clears history safely.
        hist.line = "chao ";
        hist.sync();
        hkey(FcitxKey_Return);
        htype("chao ");
        hist.line = "other ";
        hist.sync();
        check(!hkey(FcitxKey_BackSpace), "BS with mismatched surrounding text passes through");
        htype("f");
        check(hist.line == "otherf", "mismatched surrounding text did not corrupt other word: " + hist.line);
    }
    // Line History Stack in Terminal mode (VTE).
    {
        Field term(instance, "kgx", "dbus");
        term.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit});
        for (char c : std::string("xin chao ")) {
            KeyEvent ev(&term, Key(static_cast<KeySym>(c)), false);
            engine->keyEvent(entry, ev);
            if (!ev.accepted())
                term.line += c;
        }
        KeyEvent bs(&term, Key(FcitxKey_BackSpace), false);
        engine->keyEvent(entry, bs);
        check(!bs.accepted(), "terminal backspace deletes space natively");
        term.line.pop_back();
        KeyEvent fkey(&term, Key(FcitxKey_f), false);
        engine->keyEvent(entry, fkey);
        check(fkey.accepted() && term.line == "xin chao\x7f\x7fào", "terminal restores previous word from history: " + term.line);
    }
    {
        Field console(instance, "org.gnome.Console.desktop", "ibus");
        typeInTerminal(console, "tieengs");
        check(console.line.empty() && console.inputPanel().clientPreedit().toString() == "tiếng", "KGX composes without sending DEL to the shell");
        KeyEvent space(&console, Key(FcitxKey_space), false);
        engine->keyEvent(entry, space);
        check(!space.accepted() && console.line == "tiếng" && console.presses == 0, "KGX commits once before space");
    }
    // Mode 1 = SurroundingText.
    RawConfig mode;
    mode.setValueByPath("TypingMode", "1");
    engine->setConfig(mode);
    field.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::SurroundingText});
    const int delBefore = field.deletions;
    type("aw ");
    check(field.deletions == delBefore + 1 && field.line.ends_with("ă "), "surrounding text mode");
    // Mode 2 = explicit Backspace even with SurroundingText present.
    mode.setValueByPath("TypingMode", "2");
    engine->setConfig(mode);
    const int pressBefore = field.presses;
    type("aw ");
    check(field.presses > pressBefore && field.line.ends_with("ă "), "explicit Backspace mode");
    // Mode 3 = Preedit.
    mode.setValueByPath("TypingMode", "3");
    engine->setConfig(mode);
    field.setCapabilityFlags(CapabilityFlag::Preedit);
    type("/abc");
    check(field.line.ends_with("/abc") && field.inputPanel().clientPreedit().empty(), "slash command must reach the terminal before Enter");
    check(!key(FcitxKey_Return), "terminal handles Return");
    type("tieengs");
    check(field.inputPanel().clientPreedit().toString() == "tiếng", "preedit resumes after Return");
    // Ctrl+Backspace in Preedit clears active preedit and accepts event.
    check(!key(FcitxKey_Control_L), "Control_L press in preedit");
    check(key(FcitxKey_BackSpace, KeyState::Ctrl) && field.inputPanel().clientPreedit().empty(), "Ctrl+Backspace clears active preedit");
    check(!key(FcitxKey_Control_L, KeyStates(), true), "Control_L release in preedit");
    type(" /status");
    check(field.line.ends_with(" /status"), "Telex must not change a command");
    type(" vieetj");
    check(field.inputPanel().clientPreedit().toString() == "việt", "Vietnamese command arguments");
    type(" /");
    check(!key(FcitxKey_BackSpace), "native deletion of slash");
    field.line.pop_back();
    type("aw");
    check(field.inputPanel().clientPreedit().toString() == "ă", "preedit after deleting slash");
    type(" ");
    // Disabling AutoRestore and CommitOnReset via settings.
    field.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::SurroundingText});
    RawConfig config;
    config.setValueByPath("TypingMode", "0");
    config.setValueByPath("AutoRestore", "False");
    config.setValueByPath("CommitOnReset", "False");
    config.setValueByPath("MacrosEnabled", "True");
    config.setValueByPath("Shortcuts/0/Key", "ko");
    config.setValueByPath("Shortcuts/0/Value", "không");
    config.setValueByPath("Applications/0/Key", "editor");
    config.setValueByPath("Applications/0/Value", "Preedit");
    config.setValueByPath("Shortcuts/1/Key", "zz");
    config.setValueByPath("Shortcuts/1/Value", "first\nsecond");
    config.setValueByPath("Applications/1/Key", "firefox");
    config.setValueByPath("Applications/1/Value", "Preedit");
    engine->setConfig(config);
    {
        Field shell(instance, "xfce4-terminal", "dbus");
        shell.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::KeyEventOrderFix});
        sendText(shell, "zz ");
        check(shell.line == "zz " && !shell.presses, "Multiline macros stay literal in a shell");
        Field browser(instance, "gtk3-im:firefox_firefox.desktop", "ibus");
        sendText(browser, "aa");
        check(browser.inputPanel().clientPreedit().toString() == "â", "App rules match toolkit and Snap names");
        sendText(browser, " zz ");
        check(browser.line == "â first\nsecond ", "Multiline macros expand in editors");
    }
    type("ko Ko ");
    check(field.line.ends_with("không Ko "), "case-sensitive macro " + field.line);
    type("coongty text ");
    check(field.line.ends_with("côngty tẽt "), "AutoRestore=False keeps Telex transform: " + field.line);
    type("chaof");
    check(field.inputPanel().clientPreedit().toString() == "chào", "per-app preedit");
    check(!key(FcitxKey_Control_L), "Control_L press in preedit");
    check(!key(FcitxKey_Control_L, KeyStates(), true), "Control_L release in preedit");
    check(field.line.ends_with("chào") && field.inputPanel().clientPreedit().empty(), "Control_L tap commits preedit");
    type("s");
    check(field.inputPanel().clientPreedit().toString() == "s", "new preedit word after Control_L");
    InputContextEvent resetEv(&field, EventType::InputContextReset);
    engine->reset(entry, resetEv);
    check(field.line.ends_with("chào") && field.inputPanel().clientPreedit().empty(), "CommitOnReset=False drops preedit on reset");
    type("s ");
    check(field.line.ends_with("chàos "), "commit preedit");
    // Custom shortcuts: Shift_R tap breaks word, Alt+BackSpace deletes word, F2 toggles raw, Ctrl+Alt+V toggles VNI, Ctrl+Alt+M toggles macro.
    {
        RawConfig custom;
        custom.setValueByPath("TypingMode", "0");
        custom.setValueByPath("WordBreakKey", "Shift_R");
        custom.setValueByPath("DeleteWordKey", "Alt+BackSpace");
        custom.setValueByPath("RestoreKey", "F2");
        custom.setValueByPath("ToggleMethodKey", "Control+Alt+v");
        custom.setValueByPath("ToggleMacroKey", "Control+Alt+m");
        custom.setValueByPath("MacrosEnabled", "False");
        custom.setValueByPath("Shortcuts/0/Key", "ko");
        custom.setValueByPath("Shortcuts/0/Value", "không");
        engine->setConfig(custom);
        Field sc(instance, "notes");
        auto skey = [&](KeySym sym, KeyStates states = KeyStates(), bool release = false) {
            KeyEvent ev(&sc, Key(sym, states), release);
            engine->keyEvent(entry, ev);
            sc.sync();
            return ev.accepted();
        };
        auto stype = [&](const std::string& s) {
            for (char c : s) {
                if (!skey(static_cast<KeySym>(c))) {
                    sc.line += c;
                    sc.sync();
                }
            }
        };
        // Shift_R tap breaks word instead of Control_L.
        stype("tieen");
        check(!skey(FcitxKey_Shift_R) && !skey(FcitxKey_Shift_R, KeyStates(), true), "Shift_R tap passes through");
        stype("s ");
        check(sc.line == "tiêns ", "custom WordBreakKey Shift_R breaks word: " + sc.line);
        // F2 toggles raw instead of Escape.
        stype("aw");
        check(skey(FcitxKey_F2) && sc.line.ends_with("aw"), "custom RestoreKey F2 restores raw: " + sc.line);
        check(skey(FcitxKey_F2) && sc.line.ends_with("ă"), "custom RestoreKey F2 toggles back: " + sc.line);
        // Alt+BackSpace deletes active word.
        check(skey(FcitxKey_BackSpace, KeyState::Alt) && sc.line == "tiêns ", "custom DeleteWordKey Alt+BackSpace erases active word: " + sc.line);
        // Ctrl+Alt+V switches to VNI.
        check(skey(FcitxKey_v, KeyStates{KeyState::Ctrl, KeyState::Alt}), "custom ToggleMethodKey accepted");
        stype("Vie65t ");
        check(sc.line.ends_with("Việt "), "custom ToggleMethodKey switches to VNI: " + sc.line);
        check(skey(FcitxKey_v, KeyStates{KeyState::Ctrl, KeyState::Alt}), "custom ToggleMethodKey switches back to Telex");
        // Ctrl+Alt+M enables macros.
        check(skey(FcitxKey_m, KeyStates{KeyState::Ctrl, KeyState::Alt}), "custom ToggleMacroKey accepted");
        stype("ko ");
        check(sc.line.ends_with("không "), "custom ToggleMacroKey enables macros: " + sc.line);
    }
    // Vim mode: terminal auto-detect (nvim + Enter -> Normal -> ciw Insert -> Esc -> :wq -> shell).
    {
        RawConfig vimCfg;
        vimCfg.setValueByPath("TypingMode", "0");
        vimCfg.setValueByPath("VimMode", "1");
        vimCfg.setValueByPath("RestoreKey", "Escape");
        engine->setConfig(vimCfg);
        Field shell(instance, "konsole", "dbus");
        for (char c : std::string("nvim")) {
            KeyEvent event(&shell, Key(static_cast<KeySym>(c)), false);
            engine->keyEvent(entry, event);
        }
        check(shell.line == "nvim", "Konsole over D-Bus commits commands directly");
        KeyEvent enter(&shell, Key(FcitxKey_Return), false);
        engine->keyEvent(entry, enter);
        KeyEvent normal(&shell, Key(FcitxKey_d), false);
        engine->keyEvent(entry, normal);
        check(!normal.accepted(), "Konsole recognizes Vim with empty surrounding text");

        Field search(instance, "org.kde.konsole", "wayland");
        search.line = "find ";
        for (char c : std::string("aa")) {
            search.sync();
            KeyEvent event(&search, Key(static_cast<KeySym>(c)), false);
            engine->keyEvent(entry, event);
        }
        check(search.line == "find â" && search.deletions == 1 && !search.presses, "Konsole search uses real surrounding text");

        Field term(instance, "kgx", "dbus");
        term.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit});
        auto tkey = [&](KeySym sym, KeyStates states = KeyStates()) {
            KeyEvent ev(&term, Key(sym, states), false);
            engine->keyEvent(entry, ev);
            return ev.accepted();
        };
        for (char c : std::string("nvim a.txt"))
            tkey(static_cast<KeySym>(c));
        check(!tkey(FcitxKey_Return), "Return starts auto-Vim in terminal");
        // In Normal mode, dd and ciw pass straight through without Telex transforms.
        for (char c : std::string("ddciw"))
            check(!tkey(static_cast<KeySym>(c)), "Vim Normal command passes through");
        // After ciw, Insert mode composes Vietnamese normally.
        term.line.clear();
        for (char c : std::string("vieetj"))
            check(tkey(static_cast<KeySym>(c)), "Vim Insert mode accepts Vietnamese keys");
        check(term.line.ends_with("ệt"), "Vim Insert mode composes Vietnamese: " + term.line);
        // Esc exits Insert mode in one press without reverting the Vietnamese word.
        const std::string beforeEsc = term.line;
        check(!tkey(FcitxKey_Escape), "Esc passes through to exit Vim Insert mode");
        check(term.line == beforeEsc, "Esc in Vim does not revert Vietnamese word to raw");
        check(!tkey(FcitxKey_d) && !tkey(FcitxKey_d), "Back in Vim Normal mode after Esc");
        // :wq + Return exits auto-Vim back to shell.
        for (char c : std::string(":wq"))
            check(!tkey(static_cast<KeySym>(c)), "Vim command line passes through");
        check(!tkey(FcitxKey_Return), ":wq Return passes through and leaves auto-Vim");
        term.line.clear();
        for (char c : std::string("aw"))
            check(tkey(static_cast<KeySym>(c)), "Shell resumes Vietnamese after leaving Vim");
        check(term.line == "a\x7fă", "Shell composes normally after :wq: " + term.line);
    }
    // GNOME Shell Overview search (ClutterText) ignores forwarded BackSpace; Auto and Backspace use SurroundingText.
    {
        RawConfig gsCfg;
        gsCfg.setValueByPath("TypingMode", "0");
        gsCfg.setValueByPath("DeleteWordKey", "Control+BackSpace");
        engine->setConfig(gsCfg);
        for (const char *shellProg : {"gnome-shell", "gnome-shell-overview"}) {
            Field overview(instance, shellProg, "ibus");
            auto gkey = [&](KeySym sym, KeyStates states = KeyStates()) {
                KeyEvent ev(&overview, Key(sym, states), false);
                engine->keyEvent(entry, ev);
                overview.sync();
                return ev.accepted();
            };
            for (char c : std::string("huynhf"))
                check(gkey(static_cast<KeySym>(c)), "GNOME Shell accepts Vietnamese key");
            check(overview.line == "huỳnh" && overview.deletions > 0 && overview.presses == 0,
                  "GNOME Shell uses SurroundingText instead of forwarded BackSpace: " + overview.line);
            check(gkey(FcitxKey_space) && overview.line == "huỳnh ",
                  "GNOME Shell commits Space directly: " + overview.line);
            for (char c : std::string("anh"))
                check(gkey(static_cast<KeySym>(c)), "GNOME Shell accepts second word");
            check(overview.line == "huỳnh anh", "GNOME Shell preserves space between words: " + overview.line);
            // Backspace through "anh", the space separator, and into "huỳnh".
            for (int i = 0; i < 4; ++i)
                check(gkey(FcitxKey_BackSpace), "GNOME Shell BackSpace deletes via SurroundingText");
            check(overview.line == "huỳnh" && overview.presses == 0,
                  "GNOME Shell BackSpace deletes word and space separator: " + overview.line);
            check(gkey(FcitxKey_BackSpace) && overview.line == "huỳn" && overview.presses == 0,
                  "GNOME Shell BackSpace edits previous word: " + overview.line);
            check(gkey(FcitxKey_BackSpace, KeyState::Ctrl) && overview.line.empty() && overview.presses == 0,
                  "GNOME Shell Ctrl+BackSpace uses SurroundingText: " + overview.line);
            check(!gkey(FcitxKey_space), "GNOME Shell passes Space through when search is empty");
            check(!gkey(FcitxKey_Return), "GNOME Shell passes Return through");
            // Escape passes through to cancel/close Overview even with an active Vietnamese word.
            for (char c : std::string("tieens"))
                check(gkey(static_cast<KeySym>(c)), "GNOME Shell accepts word before Escape");
            check(!gkey(FcitxKey_Escape) && overview.line == "tiến",
                  "GNOME Shell Escape passes through without toggling raw: " + overview.line);
            // Clearing search text externally must not trigger canvasFallback to Backspace mode.
            overview.line.clear();
            overview.sync();
            check(gkey(FcitxKey_a), "GNOME Shell accepts first letter");
            overview.line.clear();
            overview.sync();
            check(gkey(FcitxKey_a) && overview.line == "a" && overview.presses == 0,
                  "GNOME Shell does not fall back to Backspace on cleared text: " + overview.line);
            // Immediate Reset/FocusOut when closing Overview clears state without focusBounce carryover.
            InputContextEvent resetEv(&overview, EventType::InputContextReset);
            engine->reset(entry, resetEv);
            InputContextEvent outEv(&overview, EventType::InputContextFocusOut);
            engine->deactivate(entry, outEv);
            InputContextEvent inEv(&overview, EventType::InputContextFocusIn);
            engine->activate(entry, inEv);
            overview.line.clear();
            overview.sync();
            check(gkey(FcitxKey_a) && overview.line == "a",
                  "GNOME Shell clears state on fast Overview close: " + overview.line);
        }
        // Preedit mode in GNOME Shell still commits Space, slash, and deletes via SurroundingText.
        gsCfg.setValueByPath("TypingMode", "3");
        engine->setConfig(gsCfg);
        Field preeditShell(instance, "gnome-shell", "ibus");
        auto pkey = [&](KeySym sym) {
            KeyEvent ev(&preeditShell, Key(sym), false);
            engine->keyEvent(entry, ev);
            preeditShell.sync();
            return ev.accepted();
        };
        for (char c : std::string("huynhf"))
            check(pkey(static_cast<KeySym>(c)), "GNOME Shell Preedit accepts Vietnamese key");
        check(pkey(FcitxKey_space) && preeditShell.line == "huỳnh ",
              "GNOME Shell Preedit commits word and Space: " + preeditShell.line);
        check(pkey(FcitxKey_slash) && preeditShell.line == "huỳnh /",
              "GNOME Shell Preedit commits slash directly: " + preeditShell.line);
        check(pkey(FcitxKey_BackSpace) && preeditShell.line == "huỳnh ",
              "GNOME Shell Preedit BackSpace deletes outside active word: " + preeditShell.line);
    }
    // Deletion state resets: slash command Ctrl+BackSpace and punctuation Ctrl+BackSpace in Backspace mode.
    {
        RawConfig delCfg;
        delCfg.setValueByPath("TypingMode", "0");
        engine->setConfig(delCfg);
        auto skey = [&](Field& f, KeySym sym, KeyStates states = KeyStates()) {
            KeyEvent ev(&f, Key(sym, states), false);
            engine->keyEvent(entry, ev);
            if (!ev.accepted() && states == KeyStates() && sym < 128)
                f.line += static_cast<char>(sym);
            f.sync();
            return ev.accepted();
        };
        // Ctrl+BackSpace after a slash command clears commandLength so Vietnamese resumes after the preceding space.
        Field slashApp(instance, "writer", "test");
        slashApp.setCapabilityFlags(CapabilityFlag::Preedit);
        for (char c : std::string("xin /abc"))
            skey(slashApp, static_cast<KeySym>(c));
        check(!skey(slashApp, FcitxKey_BackSpace, KeyState::Ctrl), "Ctrl+BackSpace passes through in Backspace mode after slash");
        slashApp.line = "xin ";
        slashApp.sync();
        for (char c : std::string("tieengs"))
            skey(slashApp, static_cast<KeySym>(c));
        check(slashApp.line == "xin tiếng", "Vietnamese resumes after Ctrl+BackSpace on slash command: " + slashApp.line);
        // Ctrl+BackSpace after punctuation in Backspace mode without surrounding check drops stale history.
        Field punctApp(instance, "writer", "test");
        punctApp.setCapabilityFlags(CapabilityFlag::Preedit);
        for (char c : std::string("xin chao, "))
            skey(punctApp, static_cast<KeySym>(c));
        check(!skey(punctApp, FcitxKey_BackSpace, KeyState::Ctrl), "Ctrl+BackSpace after punctuation passes through");
        punctApp.line = "xin ";
        punctApp.sync();
        check(!skey(punctApp, FcitxKey_BackSpace), "BackSpace after punctuation Ctrl+BackSpace does not restore deleted word");
        punctApp.line = "xin";
        punctApp.sync();
        skey(punctApp, FcitxKey_space);
        for (char c : std::string("tieengs"))
            skey(punctApp, static_cast<KeySym>(c));
        check(punctApp.line == "xin tiếng", "Vietnamese works after punctuation Ctrl+BackSpace: " + punctApp.line);
    }
    field.setCapabilityFlags(CapabilityFlag::Password);
    check(!key(FcitxKey_a),"password passthrough");
    std::filesystem::remove_all(root);
}
