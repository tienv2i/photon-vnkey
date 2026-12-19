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
void check(bool ok, const std::string &message) {
    if (!ok) { std::cerr << "FAIL " << message << '\n'; std::exit(1); }
}
struct Field final : InputContext {
    std::string line;
    explicit Field(Instance &instance) : InputContext(instance.inputContextManager(), "editor") {
        created();
        setCapabilityFlags(CapabilityFlags{CapabilityFlag::Preedit, CapabilityFlag::SurroundingText});
        focusIn();
        sync();
    }
    ~Field() override {destroy();}
    const char *frontend() const override {return "test";}
    void sync() {
        auto len = g_utf8_strlen(line.c_str(), -1);
        surroundingText().setText(line,len,len);
    }
    void commitStringImpl(const std::string &text) override {line += text;}
    void deleteSurroundingTextImpl(int offset,unsigned size) override {
        check(offset == -int(size), "delete before cursor");
        auto count = g_utf8_strlen(line.c_str(),-1);
        check(count >= size, "delete within word");
        line.resize(g_utf8_offset_to_pointer(line.c_str(), count-size) - line.c_str());
    }
    void forwardKeyImpl(const ForwardKeyEvent &) override {}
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
    type("aw");
    check(key(FcitxKey_Escape) && field.line.ends_with("aw"),"raw");
    type(" aa");
    check(key(FcitxKey_BackSpace) && field.line.ends_with(" "),"backspace");
    menu[0]->activate(&field);
    type("Vie65t ");
    check(field.line.ends_with("Việt "),"VNI menu");
    menu[0]->activate(&field);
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
    type(" ");
    check(field.line.ends_with("chào "),"commit preedit");
    field.setCapabilityFlags(CapabilityFlag::Password);
    check(!key(FcitxKey_a),"password passthrough");
    std::filesystem::remove_all(root);
}
