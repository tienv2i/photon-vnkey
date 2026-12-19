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
    auto key = [&](KeySym sym) {
        KeyEvent event(&field,Key(sym),false);
        engine->keyEvent(entry,event);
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
    type("tieengs vieetj ko dc coongty toi di hoc :) ");
    check(field.line=="tiếng việt ko dc côngty toi di hoc :) ",field.line);
    check(field.presses > 0 && field.presses == field.releases && field.deletions == 0, "Backspace is the default even with surrounding text");
    type("tieen");
    check(!key(FcitxKey_Control_L), "Control_L passes through");
    type("s ");
    check(field.line.ends_with("tiêns "), "Control_L breaks the word");
    type("tieen");
    check(!key(FcitxKey_Control_R), "Control_R passes through");
    type("s ");
    check(field.line.ends_with("tiến "), "Control_R keeps the word");
    type("aw");
    check(key(FcitxKey_Escape) && field.line.ends_with("aw"), "raw");
    type(" aa");
    check(key(FcitxKey_BackSpace) && field.line.ends_with(" "), "backspace");
    menu[0]->activate(&field);
    type("Vie65t ");
    check(field.line.ends_with("Việt "), "VNI menu");
    menu[0]->activate(&field);
    field.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::FormattedPreedit});
    const int before = field.presses;
    type("tieengs");
    check(field.line.ends_with("tiếng") && field.inputPanel().clientPreedit().empty(), "direct typing without surrounding text");
    check(field.presses == before + 4 && field.presses == field.releases, "replace only changed suffix");
    type(" ");
    type("/status");
    check(field.line.ends_with(" /status") && !key(FcitxKey_Return), "raw command in Backspace mode");
    field.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Terminal, CapabilityFlag::Preedit});
    type("aw");
    check(field.line.ends_with("a\x7f"
                               "ă"),
          "terminal receives DEL before replacement");
    check(!key(FcitxKey_Return), "terminal handles Return after immediate typing");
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
    }
    {
        Field console(instance, "org.gnome.Console.desktop", "ibus");
        typeInTerminal(console, "tieengs");
        check(console.line.empty() && console.inputPanel().clientPreedit().toString() == "tiếng", "KGX composes without sending DEL to the shell");
        KeyEvent space(&console, Key(FcitxKey_space), false);
        engine->keyEvent(entry, space);
        check(!space.accepted() && console.line == "tiếng" && console.presses == 0, "KGX commits once before space");
    }
    RawConfig mode;
    mode.setValueByPath("TypingMode", "1");
    engine->setConfig(mode);
    field.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::SurroundingText});
    type("aw ");
    check(field.deletions == 1 && field.line.ends_with("ă "), "surrounding text mode");
    mode.setValueByPath("TypingMode", "2");
    engine->setConfig(mode);
    field.setCapabilityFlags(CapabilityFlag::Preedit);
    type("/abc");
    check(field.line.ends_with("/abc") && field.inputPanel().clientPreedit().empty(), "slash command must reach the terminal before Enter");
    check(!key(FcitxKey_Return), "terminal handles Return");
    type("tieengs");
    check(field.inputPanel().clientPreedit().toString() == "tiếng", "preedit resumes after Return");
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
    field.setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::SurroundingText});
    RawConfig config;
    config.setValueByPath("TypingMode","0");
    config.setValueByPath("MacrosEnabled","True");
    config.setValueByPath("Shortcuts/0/Key","ko");
    config.setValueByPath("Shortcuts/0/Value","không");
    config.setValueByPath("Applications/0/Key","editor");
    config.setValueByPath("Applications/0/Value","Preedit");
    engine->setConfig(config);
    type("ko Ko ");
    check(field.line.ends_with("không Ko "),"case-sensitive macro " + field.line);
    type("chaof");
    check(field.inputPanel().clientPreedit().toString()=="chào","per-app preedit");
    check(!key(FcitxKey_Control_L), "Control_L passes through in preedit");
    check(field.line.ends_with("chào") && field.inputPanel().clientPreedit().empty(), "Control_L commits preedit");
    type("s");
    check(field.inputPanel().clientPreedit().toString()=="s", "new preedit word after Control_L");
    type(" ");
    check(field.line.ends_with("chàos "),"commit preedit");
    field.setCapabilityFlags(CapabilityFlag::Password);
    check(!key(FcitxKey_a),"password passthrough");
    std::filesystem::remove_all(root);
}
