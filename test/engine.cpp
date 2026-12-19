// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/engine.h"
#include <fcitx/action.h>
#include <fcitx/statusarea.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx-config/iniparser.h>
#include <glib.h>
#include <iostream>
#include <filesystem>
#include <memory>

using namespace fcitx;
void check(bool ok, const std::string& message) {
    if (!ok) {
        std::cerr << "FAIL " << message << '\n';
        std::exit(1);
    }
}
struct Field final : InputContext {
    std::string line;
    int presses = 0, releases = 0, deletions = 0;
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
    void commitStringImpl(const std::string &text) override {line += text;}
    void deleteSurroundingTextImpl(int offset,unsigned size) override {
        ++deletions;
        check(offset == -int(size), "delete before cursor");
        auto count = g_utf8_strlen(line.c_str(),-1);
        check(count >= size, "delete within word");
        line.resize(g_utf8_offset_to_pointer(line.c_str(), count-size) - line.c_str());
    }
    void forwardKeyImpl(const ForwardKeyEvent& event) override {
        check(event.key().sym() == FcitxKey_BackSpace, "only Backspace is forwarded");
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

int main() {
    char root[] = "/tmp/pv-test-XXXXXX";
    check(mkdtemp(root) != nullptr,"temp directory");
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
        Field brave(instance, "brave-browser.desktop", "ibus");
        brave.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit, CapabilityFlag::SurroundingText});
        // Do not sync surroundingText after each key to simulate GNOME Shell ibus lag.
        for (char c : std::string("booot")) {
            KeyEvent ev(&brave, Key(static_cast<KeySym>(c)), false);
            engine->keyEvent(entry, ev);
            check(ev.accepted(), "brave ibus accepts key");
        }
        check(brave.line == "boot" && brave.deletions == 0 && brave.presses > 0, "Auto avoids ibus deleteSurroundingText in Brave: " + brave.line);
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
    engine->setConfig(config);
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
    field.setCapabilityFlags(CapabilityFlag::Password);
    check(!key(FcitxKey_a),"password passthrough");
    std::filesystem::remove_all(root);
}
