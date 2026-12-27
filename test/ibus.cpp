// SPDX-License-Identifier: GPL-3.0-or-later
#include <ibus.h>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {
    std::string preedit, committed;
    int         deleted = 0;
    int         forwardedBs = 0;

    void        check(bool result, const std::string& message) {
        if (!result) {
            std::cerr << message << " (preedit=" << preedit << ", commit=" << committed << ", deleted=" << deleted << ", bs=" << forwardedBs << ")\n";
            std::exit(1);
        }
    }

    void drain(gint64 waitUs = 20000) {
        auto end = g_get_monotonic_time() + waitUs;
        do {
            while (g_main_context_iteration(nullptr, FALSE)) {}
            g_usleep(500);
        } while (g_get_monotonic_time() < end);
    }

    void observe(IBusInputContext* context) {
        g_signal_connect(context, "commit-text", G_CALLBACK(+[](IBusInputContext*, IBusText* text, gpointer) { committed += text->text; }), nullptr);
        g_signal_connect(context, "update-preedit-text", G_CALLBACK(+[](IBusInputContext*, IBusText* text, guint cursor, gboolean visible, gpointer) {
                             preedit = visible ? text->text : "";
                             check(!visible || cursor == ibus_text_get_length(text), "preedit cursor");
                         }),
                         nullptr);
        g_signal_connect(context, "delete-surrounding-text", G_CALLBACK(+[](IBusInputContext*, int offset, guint size, gpointer) {
                             check(offset == -static_cast<int>(size), "deletion before cursor");
                             deleted += size;
                         }),
                         nullptr);
        g_signal_connect(context, "forward-key-event", G_CALLBACK(+[](IBusInputContext*, guint keyval, guint, guint state, gpointer) {
                             if (keyval == IBUS_KEY_BackSpace && !(state & IBUS_RELEASE_MASK))
                                 ++forwardedBs;
                         }),
                         nullptr);
    }

    bool key(IBusInputContext* context, guint symbol, guint state = 0) {
        auto handled = ibus_input_context_process_key_event(context, symbol, 0, state);
        drain();
        return handled;
    }

    void type(IBusInputContext* context, const std::string& keys) {
        for (char c : keys)
            check(key(context, c), "unhandled key " + std::string(1, c));
    }

    void testPreedit(IBusInputContext* context, bool vni) {
        type(context, vni ? "tie61ng" : "tieengs");
        check(preedit == "tiếng" && committed.empty(), "preedit");
        check(!key(context, 's', IBUS_RELEASE_MASK) && preedit == "tiếng", "ignore release");
        check(key(context, IBUS_KEY_space) && committed == "tiếng " && preedit.empty(), "space commits once");
        type(context, vni ? "hoa2" : "hoaf");
        check(preedit == "hoà", "modern style");
        check(key(context, IBUS_KEY_Escape) && preedit == (vni ? "hoa2" : "hoaf"), "raw");
        check(key(context, IBUS_KEY_Escape) && preedit == "hoà", "restore");
        check(key(context, IBUS_KEY_BackSpace) && preedit == "ho", "erase a character");
        check(key(context, IBUS_KEY_BackSpace, IBUS_CONTROL_MASK) && preedit.empty(), "erase word");
        type(context, vni ? "vie65t" : "vieejt");
        check(!key(context, IBUS_KEY_Return) && committed == "tiếng việt", "enter");
        check(!key(context, 'a', IBUS_CONTROL_MASK), "pass shortcut");
        type(context, "a");
        ibus_input_context_reset(context);
        drain();
        check(committed == "tiếng việta" && preedit.empty(), "reset commits exactly once");
        ibus_input_context_set_content_type(context, IBUS_INPUT_PURPOSE_PASSWORD, 0);
        drain();
        check(!key(context, 'a') && preedit.empty(), "password bypass");
        ibus_input_context_set_content_type(context, IBUS_INPUT_PURPOSE_FREE_FORM, IBUS_INPUT_HINT_PRIVATE);
        drain();
        check(!key(context, 'x') && preedit.empty(), "private input");
        ibus_input_context_set_content_type(context, IBUS_INPUT_PURPOSE_FREE_FORM, 0);
        ibus_input_context_set_capabilities(context, IBUS_CAP_FOCUS);
        drain();
        check(!key(context, 'a') && preedit.empty(), "no preedit support");
    }

    void report(IBusInputContext* context, const char* text, guint cursor, guint anchor) {
        ibus_input_context_set_surrounding_text(context, ibus_text_new_from_string(text), cursor, anchor);
        drain();
    }

    void testDirect(IBusInputContext* context) {
        report(context, " ", 1, 1);
        type(context, "b");
        report(context, " b", 2, 2);
        type(context, "a");
        check(deleted == 0 && committed == "ba", "append without deleting the prefix");
        report(context, " ba", 3, 3);
        type(context, "s");
        check(deleted == 1 && committed == "baá", "change the last vowel only");
        key(context, IBUS_KEY_space);
        committed.clear();
        deleted = 0;
        report(context, "đ ", 2, 2);
        type(context, "a");
        check(committed == "a" && preedit.empty(), "direct start");
        report(context, "đ a", 3, 3);
        type(context, "w");
        check(deleted == 1 && committed == "aă", "replace one character");
        report(context, "đ ă", 3, 3);
        type(context, "s");
        check(deleted == 2 && committed == "aăắ", "Unicode offsets");
        report(context, "đ x", 3, 3);
        type(context, "n");
        check(deleted == 2 && committed == "aăắn" && preedit.empty(), "changed text must not be erased");
        key(context, IBUS_KEY_space);
        report(context, "abc", 3, 1);
        type(context, "a");
        check(deleted == 2 && preedit == "a", "respect selection");
        key(context, IBUS_KEY_space);
        committed.clear();
        deleted = 0;
        report(context, "abc ", 4, 4);
        type(context, "aw");
        check(deleted == 1 && committed == "aă" && preedit.empty(), "fast async direct typing");
        // Delayed echo of earlier state "a" must not abort the active word.
        report(context, "abc a", 5, 5);
        type(context, "s");
        check(deleted == 2 && committed == "aăắ" && preedit.empty(), "delayed surrounding echo");
    }

    void testFeatures(IBusInputContext* context, GSettings* settings) {
        // 1. Brackets including uppercase { } -> Ơ Ư
        g_settings_set_boolean(settings, "brackets", TRUE);
        g_settings_sync();
        drain();
        report(context, "", 0, 0);
        type(context, "[");
        key(context, IBUS_KEY_space);
        type(context, "]");
        key(context, IBUS_KEY_space);
        type(context, "{");
        key(context, IBUS_KEY_space);
        type(context, "}");
        key(context, IBUS_KEY_space);
        check(committed == "ơ ư Ơ Ư " && preedit.empty(), "brackets lowercase and uppercase");
        committed.clear();
        deleted = 0;

        // 2. Line history: type "chao ", backspace over space, type "f" -> "chào"
        report(context, "", 0, 0);
        type(context, "chao");
        check(key(context, IBUS_KEY_space), "space commits word");
        report(context, "chao ", 5, 5);
        check(!key(context, IBUS_KEY_BackSpace), "backspace passes through to erase separator");
        report(context, "chao", 4, 4);
        type(context, "f");
        check(deleted == 2 && committed == "chao ào", "line history restores previous word");
        key(context, IBUS_KEY_space);
        committed.clear();
        deleted = 0;

        // 3. Macros expansion
        GVariantBuilder builder;
        g_variant_builder_init(&builder, G_VARIANT_TYPE("a(ss)"));
        g_variant_builder_add(&builder, "(ss)", "ko", "không");
        g_variant_builder_add(&builder, "(ss)", "zz", "first\nsecond");
        g_settings_set_value(settings, "shortcuts", g_variant_builder_end(&builder));
        g_settings_set_boolean(settings, "macros-enabled", TRUE);
        g_settings_sync();
        drain();
        report(context, "", 0, 0);
        type(context, "ko");
        key(context, IBUS_KEY_space);
        check(deleted == 1 && committed == "kohông ", "macro expansion in direct mode");
        committed.clear();
        deleted = 0;

        ibus_input_context_set_content_type(context, IBUS_INPUT_PURPOSE_TERMINAL, 0);
        drain();
        report(context, "", 0, 0);
        type(context, "zz");
        key(context, IBUS_KEY_space);
        check(!deleted && committed.find("first") == std::string::npos, "terminal skips multiline macros");
        ibus_input_context_set_content_type(context, IBUS_INPUT_PURPOSE_FREE_FORM, 0);
        drain();
        committed.clear();
        deleted = 0;

        // 4. Modifier tap word-break (Control_L)
        report(context, "", 0, 0);
        type(context, "aa");
        key(context, IBUS_KEY_Control_L, 0);
        key(context, IBUS_KEY_Control_L, IBUS_RELEASE_MASK);
        type(context, "s");
        check(deleted == 1 && committed == "aâs", "Control_L tap breaks word");
        key(context, IBUS_KEY_space);
        committed.clear();
        deleted = 0;

        // 5. Firefox/Google Docs bounce (Reset+FocusOut+FocusIn with no SetSurroundingText)
        // finishes active word via Backspace and switches subsequent words to Preedit.
        report(context, "", 0, 0);
        type(context, "a");
        ibus_input_context_reset(context);
        ibus_input_context_focus_out(context);
        ibus_input_context_focus_in(context);
        drain(10000);
        type(context, "w");
        drain(80000);
        check(forwardedBs == 1 && deleted == 0 && committed == "aă", "canvas bounce finishes word via Backspace");
        key(context, IBUS_KEY_space);
        drain(80000);
        committed.clear();
        forwardedBs = 0;
        deleted     = 0;
        type(context, "tieengs");
        check(preedit == "tiếng" && committed.empty(), "canvas fallback uses Preedit for subsequent words");
        key(context, IBUS_KEY_space);
        committed.clear();

        // 6. Canvas fallback (blank surrounding after 1-char commit -> Backspace mode)
        report(context, "abc", 3, 3);
        type(context, "a");
        report(context, "\xe2\x80\x8b", 1, 1);
        type(context, "w");
        drain(80000);
        check(forwardedBs == 1 && committed == "aă", "canvas fallback switches to Backspace mode");
        key(context, IBUS_KEY_space);
        drain(80000);
        committed.clear();
        forwardedBs = 0;

        // 7. Explicit Backspace mode with delayed commit
        g_settings_set_int(settings, "typing-mode", 2);
        g_settings_sync();
        drain();
        type(context, "aw");
        drain(80000);
        check(forwardedBs == 1 && committed == "aă", "explicit Backspace mode");
        key(context, IBUS_KEY_space);
        committed.clear();
        type(context, "a");
        report(context, "abc a", 5, 5);
        check(ibus_input_context_process_key_event(context, IBUS_KEY_w, 0, 0), "replace a reported vowel");
        report(context, "abc ", 4, 4);
        check(committed == "aă", "confirmed IBus deletion releases commit before timeout");
        key(context, IBUS_KEY_space);
        committed.clear();
        type(context, "a");
        check(ibus_input_context_process_key_event(context, IBUS_KEY_w, 0, 0), "start deferred replacement");
        ibus_input_context_set_content_type(context, IBUS_INPUT_PURPOSE_PASSWORD, 0);
        drain(80000);
        check(committed == "a", "pending replacement cancelled on password transition");
        ibus_input_context_set_content_type(context, IBUS_INPUT_PURPOSE_FREE_FORM, 0);
        drain();
        type(context, "s");
        check(committed == "as", "leaving private input starts a new word");
    }
}

int main(int argc, char** argv) {
    check(argc == 2 && g_getenv("IBUS_COMPONENT_PATH"), "run with ibus-session.sh");
    std::string mode     = argv[1];
    auto*       settings = g_settings_new("local.photon.VNKey.IBus");
    g_settings_set_boolean(settings, "vni", mode == "vni");
    g_settings_set_boolean(settings, "direct", mode == "direct" || mode == "async" || mode == "features");
    g_settings_set_int(settings, "typing-mode", (mode == "direct" || mode == "async" || mode == "features") ? 0 : 3);
    g_settings_sync();
    ibus_init();
    auto* bus = ibus_bus_new();
    check(ibus_bus_is_connected(bus), "private daemon");
    auto* context = ibus_bus_create_input_context(bus, "photon-test");
    check(context, "create input context");
    observe(context);
    guint caps = IBUS_CAP_FOCUS | IBUS_CAP_PREEDIT_TEXT;
    if (mode != "async")
        caps |= IBUS_CAP_SURROUNDING_TEXT;
    ibus_input_context_set_capabilities(context, caps);
    ibus_input_context_focus_in(context);
    check(ibus_bus_set_global_engine(bus, "photon-vnkey"), "activate native engine");
    drain();
    auto* desc = ibus_input_context_get_engine(context);
    check(desc && std::string(ibus_engine_desc_get_name(desc)) == "photon-vnkey", "engine name");
    if (mode == "async") {
        type(context, "vieejt");
        check(preedit == "việt" && committed.empty(), "client without surrounding text stays in preedit");
    } else if (mode == "separator") {
        type(context, "chaof hoaf,");
        check(committed == "chào hoà," && preedit.empty(), "keep separators with their words");
    } else if (mode == "direct")
        testDirect(context);
    else if (mode == "features")
        testFeatures(context, settings);
    else
        testPreedit(context, mode == "vni");
    ibus_input_context_focus_out(context);
    g_object_unref(settings);
    g_object_unref(context);
    g_object_unref(bus);
}
