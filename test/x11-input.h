// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <xcb/xcb.h>
#include <xcb/xcb_keysyms.h>

static int testXInput(Instance& instance, InputMethodEngine& engine, const InputMethodEntry& entry, std::string app) {
    std::unique_ptr<xcb_connection_t, decltype(&xcb_disconnect)> connection(xcb_connect(nullptr, nullptr), xcb_disconnect);
    auto*                                                        c = connection.get();
    check(!xcb_connection_has_error(c), "connect to virtual X server");
    const auto     root   = xcb_setup_roots_iterator(xcb_get_setup(c)).data->root;
    const auto     window = xcb_generate_id(c);
    const uint32_t events = XCB_EVENT_MASK_KEY_PRESS | XCB_EVENT_MASK_KEY_RELEASE;
    xcb_create_window(c, XCB_COPY_FROM_PARENT, window, root, 0, 0, 200, 100, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, XCB_CW_EVENT_MASK, &events);
    xcb_map_window(c, window);
    xcb_set_input_focus(c, XCB_INPUT_FOCUS_PARENT, window, XCB_CURRENT_TIME);
    const std::string wmClass = app == "wine" ? "editor.exe" : app;
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, window, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, wmClass.size() + 1, wmClass.c_str());
    std::free(xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));

    Field client(instance, app.c_str(), app == "wps" ? "ibus" : "xim");
    if (app != "wps")
        client.setCapabilityFlags(CapabilityFlag::Preedit);
    auto type = [&](std::string_view keys) {
        for (char key : keys) {
            KeyEvent event(&client, Key(static_cast<KeySym>(key)), false);
            engine.keyEvent(entry, event);
            check(event.accepted(), "X client accepts Telex");
        }
    };
    {
        const char* wrong = app == "wps" ? "wordcraft" : "wps";
        Field       unrelated(instance, wrong, app == "wps" ? "xim" : "ibus");
        for (char key : std::string("aw")) {
            KeyEvent event(&unrelated, Key(static_cast<KeySym>(key)), false);
            engine.keyEvent(entry, event);
        }
        const auto& panel = unrelated.inputPanel();
        check(unrelated.line.empty() && !unrelated.presses && (panel.clientPreedit().toString() == "ă" || panel.preedit().toString() == "ă"), "Unrelated window uses preedit");
    }
    client.focusIn();
    type("chao");
    check(client.line == "chao", "X client receives direct text before a tone");
    type("f");
    check(client.line == "chao" && !client.presses && !client.deletions, "replacement waits for X events");
    auto timer = instance.eventLoop().addTimeEvent(CLOCK_MONOTONIC, now(CLOCK_MONOTONIC) + 130000, 1000, [&](EventSourceTime*, uint64_t) {
        instance.eventLoop().exit();
        return false;
    });
    instance.eventLoop().exec();
    check(client.line == "chaoào", "commit after removing two vowels: " + client.line);
    const bool synthetic = app == "wps" || std::string_view(std::getenv("XDG_SESSION_TYPE")) == "wayland";
    auto*      symbols   = xcb_key_symbols_alloc(c);
    int        count     = 0;
    while (auto* raw = xcb_poll_for_event(c)) {
        if (raw->response_type == XCB_MAPPING_NOTIFY) {
            std::free(raw);
            continue;
        }
        const auto* key = reinterpret_cast<xcb_key_press_event_t*>(raw);
        check((raw->response_type & 127) == (count % 2 ? XCB_KEY_RELEASE : XCB_KEY_PRESS), "press and release alternate: " + std::to_string(raw->response_type));
        check(bool(raw->response_type & 128) == synthetic, "correct transport for desktop session");
        check(key->event == window && xcb_key_symbols_get_keysym(symbols, key->detail, 0) == FcitxKey_BackSpace, "focused window receives Backspace");
        ++count;
        std::free(raw);
    }
    xcb_key_symbols_free(symbols);
    check(count == 4, "two backspaces reach the window");
    xcb_set_input_focus(c, XCB_INPUT_FOCUS_POINTER_ROOT, XCB_INPUT_FOCUS_POINTER_ROOT, XCB_CURRENT_TIME);
    std::free(xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
    type("s");
    check(!xcb_poll_for_event(c) && client.line == "chaoào", "focus loss cancels replacement");
    return 0;
}
