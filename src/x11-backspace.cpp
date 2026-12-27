// SPDX-License-Identifier: GPL-3.0-or-later
#include "x11-backspace.h"
#include <cstdlib>
#include <memory>
#include <string>
#include <glib.h>
#ifdef PHOTON_X11
#include <fcitx-utils/keysym.h>
#include <xcb/xcb.h>
#include <xcb/xcb_keysyms.h>
#include <xcb/xtest.h>
#endif

namespace photon {
    XClient xClient(std::string_view frontend, std::string_view name) {
        // These XIM clients can apply forwarded keys after a later commit.
        if (frontend == "xim") {
            if (name.substr(0, 4) == "wine")
                return XClient::Wine;
            if (name == "wordcraft")
                return XClient::WordCraft;
        }
        // WPS ignores IBus forwarded keys and surrounding deletions.
        if (frontend == "ibus" && (name == "wps" || name == "wpp" || name == "et" || name == "wpsoffice"))
            return XClient::Wps;
        return XClient::None;
    }

#ifdef PHOTON_X11
    namespace {
        template <class T>
        auto reply(T* p) {
            return std::unique_ptr<T, decltype(&std::free)>(p, std::free);
        }

        xcb_connection_t* connection() {
            static std::unique_ptr<xcb_connection_t, decltype(&xcb_disconnect)> handle(nullptr, xcb_disconnect);
            if (!handle || xcb_connection_has_error(handle.get()))
                handle.reset(xcb_connect(nullptr, nullptr));
            return handle && !xcb_connection_has_error(handle.get()) ? handle.get() : nullptr;
        }

        xcb_window_t focus(xcb_connection_t* c) {
            const auto r = reply(xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
            return r && r->focus > XCB_INPUT_FOCUS_POINTER_ROOT ? r->focus : 0;
        }

        bool belongsTo(xcb_connection_t* c, xcb_window_t window, XClient client) {
            // Keyboard focus can belong to a child of the window carrying WM_CLASS.
            while (window) {
                auto request = xcb_get_property(c, false, window, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 0, 128);
                auto prop    = reply(xcb_get_property_reply(c, request, nullptr));
                if (!prop)
                    return false;
                if (xcb_get_property_value_length(prop.get())) {
                    std::string_view names(static_cast<const char*>(xcb_get_property_value(prop.get())), xcb_get_property_value_length(prop.get()));
                    while (!names.empty()) {
                        const auto  end = names.find('\0');
                        std::string name(names.substr(0, end));
                        for (auto& ch : name)
                            ch = g_ascii_tolower(ch);
                        if (xClient(client == XClient::Wps ? "ibus" : "xim", name) == client)
                            return true;
                        if (client == XClient::Wine && name.size() > 4 && name.compare(name.size() - 4, 4, ".exe") == 0)
                            return true;
                        if (end == names.npos)
                            break;
                        names.remove_prefix(end + 1);
                    }
                    return false;
                }
                auto parent = reply(xcb_query_tree_reply(c, xcb_query_tree(c, window), nullptr));
                if (!parent || parent->parent == parent->root)
                    return false;
                window = parent->parent;
            }
            return false;
        }
    }

    XTarget focusedTarget(XClient client) {
        if (client == XClient::None || !std::getenv("DISPLAY"))
            return {};
        auto*      c      = connection();
        const auto window = c ? focus(c) : 0;
        if (!window || !belongsTo(c, window, client))
            return {};
        std::unique_ptr<xcb_key_symbols_t, decltype(&xcb_key_symbols_free)> symbols(xcb_key_symbols_alloc(c), xcb_key_symbols_free);
        if (!symbols)
            return {};
        auto keys = reply(xcb_key_symbols_get_keycode(symbols.get(), FcitxKey_BackSpace));
        if (!keys || !*keys)
            return {};
        // XTEST on Xwayland can trigger a desktop permission prompt.
        const auto* session = std::getenv("XDG_SESSION_TYPE");
        const bool  system  = client != XClient::Wps && session && std::string_view(session) == "x11" && !std::getenv("WAYLAND_DISPLAY");
        if (system) {
            const auto* extension = xcb_get_extension_data(c, &xcb_test_id);
            if (!extension || !extension->present)
                return {};
        }
        return {window, *keys, system, client};
    }

    bool XTarget::focused() const {
        auto* c = window ? connection() : nullptr;
        return c && focus(c) == window;
    }

    bool XTarget::erase() const {
        auto* c = window ? connection() : nullptr;
        if (!c || focus(c) != window)
            return false;
        xcb_key_press_event_t event{};
        event.detail      = key;
        event.event       = window;
        event.root        = xcb_setup_roots_iterator(xcb_get_setup(c)).data->root;
        event.same_screen = 1;
        for (auto type : {XCB_KEY_PRESS, XCB_KEY_RELEASE}) {
            event.response_type = type;
            if (system)
                xcb_test_fake_input(c, type, key, XCB_CURRENT_TIME, XCB_NONE, 0, 0, 0);
            else
                xcb_send_event(c, true, window, type == XCB_KEY_PRESS ? XCB_EVENT_MASK_KEY_PRESS : XCB_EVENT_MASK_KEY_RELEASE, reinterpret_cast<const char*>(&event));
        }
        return xcb_flush(c) > 0;
    }
#else
    XTarget focusedTarget(XClient) {
        return {};
    }
    bool XTarget::focused() const {
        return false;
    }
    bool XTarget::erase() const {
        return false;
    }
#endif
}
