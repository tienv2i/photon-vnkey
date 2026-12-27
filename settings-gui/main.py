#!/usr/bin/python3
# SPDX-FileCopyrightText: 2026 Photon VNKey contributors
# SPDX-License-Identifier: GPL-3.0-or-later
import sys
from pathlib import Path

import dbus
import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Gdk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gdk, Gio, GLib, Gtk

IBUS = Path(sys.argv[0]).name == "ibus-photon-vnkey-settings"
IBUS_KEYS = {
    "VNI": "vni",
    "TypingMode": "typing-mode",
    "FreeMarking": "free-marking",
    "ModernStyle": "modern-style",
    "WMode": "w-mode",
    "Brackets": "brackets",
    "BackspaceRemovesTone": "backspace-removes-tone",
    "AutoRestore": "auto-restore",
    "CommitOnReset": "commit-on-reset",
    "MacrosEnabled": "macros-enabled",
    "CaseSensitive": "case-sensitive",
    "WordBreakKey": "word-break-key",
    "DeleteWordKey": "delete-word-key",
    "RestoreKey": "restore-key",
    "ToggleMacroKey": "toggle-macro-key",
    "ToggleMethodKey": "toggle-method-key",
}


def ibus_config():
    settings = Gio.Settings.new("local.photon.VNKey.IBus")
    data = {key: settings.get_value(name).unpack() for key, name in IBUS_KEYS.items()}
    if not settings.get_boolean("direct") and data["TypingMode"] == 0:
        data["TypingMode"] = 3
    pairs = settings.get_value("shortcuts").unpack()
    data["Shortcuts"] = {str(i): {"Key": k, "Value": v} for i, (k, v) in enumerate(pairs)}
    return data


def save_ibus(data):
    settings = Gio.Settings.new("local.photon.VNKey.IBus")
    settings.delay()
    for key, name in IBUS_KEYS.items():
        if key not in data:
            continue
        if key in ("WMode", "TypingMode"):
            ok = settings.set_int(name, int(data[key]))
        elif key.endswith("Key"):
            ok = settings.set_string(name, str(data[key]))
        else:
            ok = settings.set_boolean(name, bool(data[key]))
        if not ok:
            settings.revert()
            return False
    if "TypingMode" in data and not settings.set_boolean("direct", int(data["TypingMode"]) != 3):
        settings.revert()
        return False
    if "Shortcuts" in data:
        pairs = rows(data["Shortcuts"])
        if not settings.set_value("shortcuts", GLib.Variant("a(ss)", pairs)):
            settings.revert()
            return False
    settings.apply()
    Gio.Settings.sync()
    return True


URI = "fcitx://config/addon/photon-vnkey"
MODES = ["Tự động", "SurroundingText", "Backspace", "Preedit"]
MODE_KEYS = ("Auto", "Direct", "Backspace", "Preedit")
DEFAULTS = {"VNI": False, "TypingMode": 0, "FreeMarking": True, "ModernStyle": True,
                "BackspaceRemovesTone": False, "WMode": 1, "Brackets": False,
                "AutoRestore": True, "CommitOnReset": True, "VimMode": 1,
                "WordBreakKey": "Control_L", "DeleteWordKey": "Control+BackSpace",
                "RestoreKey": "Escape", "ToggleMacroKey": "", "ToggleMethodKey": "",
                "MacrosEnabled": False, "CaseSensitive": True}

HOTKEYS = [
    ("WordBreakKey", "Ngắt từ", "Kết thúc từ đang soạn, giữ nguyên chữ"),
    ("DeleteWordKey", "Xóa từ đang soạn", "Xóa nhanh từ đang gõ hoặc từ liền trước"),
    ("RestoreKey", "Khôi phục phím gốc / EN↔VI", "Chuyển đổi giữa chữ tiếng Việt và phím gốc"),
    ("ToggleMacroKey", "Bật/tắt gõ tắt nhanh", "Bật hoặc tắt bảng gõ tắt"),
    ("ToggleMethodKey", "Đổi nhanh Telex ↔ VNI", "Chuyển đổi kiểu gõ Telex và VNI"),
]
MODIFIER_KEYVALS = {
    Gdk.KEY_Control_L, Gdk.KEY_Control_R,
    Gdk.KEY_Shift_L, Gdk.KEY_Shift_R,
    Gdk.KEY_Alt_L, Gdk.KEY_Alt_R,
    Gdk.KEY_Super_L, Gdk.KEY_Super_R,
    Gdk.KEY_Meta_L, Gdk.KEY_Meta_R,
}
KEY_LABELS = {
    "Control_L": "Ctrl trái",
    "Control_R": "Ctrl phải",
    "Shift_L": "Shift trái",
    "Shift_R": "Shift phải",
    "Alt_L": "Alt trái",
    "Alt_R": "Alt phải",
    "Super_L": "Super trái",
    "Super_R": "Super phải",
    "Escape": "Esc",
}


def format_key(spec):
    if not spec:
        return "Tắt"
    if spec in KEY_LABELS:
        return KEY_LABELS[spec]
    return spec.replace("Control+", "Ctrl+").replace("Escape", "Esc")


def build_key_spec(keyval, state):
    name = Gdk.keyval_name(keyval)
    if not name:
        return ""
    if keyval in MODIFIER_KEYVALS:
        return name
    parts = []
    if state & Gdk.ModifierType.CONTROL_MASK:
        parts.append("Control")
    if state & Gdk.ModifierType.ALT_MASK:
        parts.append("Alt")
    if state & Gdk.ModifierType.SUPER_MASK:
        parts.append("Super")
    if (state & Gdk.ModifierType.SHIFT_MASK) and (parts or len(name) > 1):
        parts.append("Shift")
    parts.append(name)
    return "+".join(parts)


def controller():
    obj = dbus.SessionBus().get_object("org.fcitx.Fcitx5", "/controller")
    return dbus.Interface(obj, "org.fcitx.Fcitx.Controller1")


def pack(data):
    if isinstance(data, dict):
        return dbus.Dictionary({str(k): pack(v) for k, v in data.items()}, signature="sv")
    return dbus.String(str(data))


def rows(data):
    if not data:
        return []
    return [(str(data[i]["Key"]), str(data[i]["Value"])) for i in sorted(data, key=int)]


def combo(title, choices):
    return Adw.ComboRow(title=title, model=Gtk.StringList.new(choices))


def button(icon, tooltip, callback):
    widget = Gtk.Button(icon_name=icon, tooltip_text=tooltip, valign=Gtk.Align.CENTER)
    widget.connect("clicked", callback)
    return widget


def group(page, title=""):
    section = Adw.PreferencesGroup(title=title)
    page.add(section)
    return section


STYLE = """
.photon-settings .navigation-sidebar row {
    border-radius: 4px;
    border: 1px solid transparent;
}
.photon-settings .navigation-sidebar row:selected {
    background-color: alpha(@accent_bg_color, 0.16);
    border-color: alpha(@accent_bg_color, 0.75);
    color: @window_fg_color;
}
.photon-settings .navigation-sidebar row:selected image {
    color: @accent_color;
}
.photon-settings .boxed-list {
    border-radius: 5px;
    box-shadow: 0 0 0 1px alpha(@window_fg_color, 0.15);
}
.photon-settings .boxed-list > row {
    min-height: 48px;
}
.photon-settings button:not(.circular) {
    border-radius: 4px;
}
.photon-settings .dialog-actions button {
    min-width: 72px;
}
"""


def setup_style(app):
    provider = Gtk.CssProvider()
    if hasattr(provider, "load_from_string"):
        provider.load_from_string(STYLE)
    else:
        provider.load_from_data(STYLE.encode())
    Gtk.StyleContext.add_provider_for_display(
        Gdk.Display.get_default(), provider, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
    )


class Window(Adw.ApplicationWindow):
    def __init__(self, app, data):
        super().__init__(application=app, title="Cài đặt Photon VNKey", default_width=828, default_height=580)
        self.add_css_class("photon-settings")
        self.set_icon_name("ibus-photon-vnkey" if IBUS else "local.photon.VNKey.Settings")
        self.overlay = Adw.ToastOverlay()
        self.stack = Gtk.Stack(hexpand=True, vexpand=True)
        self.sidebar = Gtk.ListBox(css_classes=["navigation-sidebar"])
        self.overlay.set_child(self.layout())
        self.set_content(self.overlay)
        self.controls = {}
        self.hotkeys = {}
        self.hotkey_buttons = {}
        self.recording_key = None
        self.pending_mod = None
        self.sections = {}
        self.drafts = {}
        self.tables = {k: rows(data.get(k)) for k in ("Shortcuts", "Applications")}
        self.initial = data

        key_ctrl = Gtk.EventControllerKey()
        key_ctrl.set_propagation_phase(Gtk.PropagationPhase.CAPTURE)
        key_ctrl.connect("key-pressed", self.on_key_pressed)
        key_ctrl.connect("key-released", self.on_key_released)
        self.add_controller(key_ctrl)

        general = self.page("general", "Chung", "preferences-system-symbolic")
        typing = self.page("typing", "Quy tắc", "document-edit-symbolic")
        theme = Gtk.IconTheme.get_for_display(self.get_display())
        hotkey_icon = "preferences-desktop-keyboard-shortcut-symbolic"
        if not theme.has_icon(hotkey_icon):
            hotkey_icon = "preferences-desktop-keyboard-symbolic" if theme.has_icon("preferences-desktop-keyboard-symbolic") else "input-keyboard-symbolic"
        hotkeys_page = self.page("hotkeys", "Phím tắt", hotkey_icon)
        self.table_page("Shortcuts", "Gõ tắt", "insert-text-symbolic")
        if not IBUS:
            self.table_page("Applications", "Ứng dụng", "applications-system-symbolic")

        basic = group(general, "Bộ gõ")
        self.option(basic, "VNI", "Kiểu gõ", ["Telex", "VNI"])
        self.option(basic, "TypingMode", "Chế độ gõ", MODES)
        if not IBUS:
            self.option(basic, "VimMode", "Chế độ Vim", ["Tắt", "Tự động (Terminal)", "Luôn bật"])

        marking = group(typing, "Quy tắc bỏ dấu")
        self.option(marking, "FreeMarking", "Bỏ dấu tự do")
        self.option(marking, "ModernStyle", "Dấu kiểu mới")
        self.option(marking, "WMode", "W → ư", ["Tắt", "Trừ đầu từ", "Luôn bật"])
        self.option(marking, "Brackets", "[ ] → ơ ư")

        editing = group(general, "Xóa &amp; khôi phục")
        self.option(editing, "BackspaceRemovesTone", "Backspace xóa dấu trước")
        self.option(editing, "AutoRestore", "Tự khôi phục từ tiếng Anh")
        self.option(editing, "CommitOnReset", "Giữ chữ Preedit khi bấm chuột")

        hotkey_group = group(hotkeys_page, "Phím tắt điều khiển")
        hotkey_group.set_description("Bấm vào nút phím tắt rồi nhấn phím hoặc tổ hợp phím mới để gán.")
        for key, title, subtitle in HOTKEYS:
            self.add_hotkey_row(hotkey_group, key, title, subtitle)

        self.controls["VNI"].connect("notify::selected", self.toggle_telex)
        self.toggle_telex()
        self.sidebar.connect("row-selected", self.select_page)
        self.sidebar.select_row(self.sections["general"])

    def add_hotkey_row(self, parent, key, title, subtitle):
        value = str(self.initial.get(key, DEFAULTS[key]))
        self.hotkeys[key] = value
        row = Adw.ActionRow(title=title, subtitle=subtitle, activatable=True)
        pill = Gtk.Button(label=format_key(value), valign=Gtk.Align.CENTER)
        pill.connect("clicked", lambda _, k=key: self.toggle_record(k))
        row.connect("activated", lambda _, k=key: self.toggle_record(k))
        clear_btn = button("edit-clear-symbolic", "Tắt phím tắt", lambda _, k=key: self.set_hotkey(k, ""))
        clear_btn.add_css_class("flat")
        default_btn = button("edit-undo-symbolic", "Về mặc định", lambda _, k=key: self.set_hotkey(k, DEFAULTS[key]))
        default_btn.add_css_class("flat")
        row.add_suffix(pill)
        row.add_suffix(clear_btn)
        row.add_suffix(default_btn)
        parent.add(row)
        self.hotkey_buttons[key] = pill

    def toggle_record(self, key):
        previous = self.recording_key
        self.pending_mod = None
        if previous == key:
            self.recording_key = None
            self.refresh_hotkey_button(key)
            return
        self.recording_key = key
        if previous:
            self.refresh_hotkey_button(previous)
        self.refresh_hotkey_button(key)

    def set_hotkey(self, key, spec):
        if self.recording_key == key:
            self.recording_key = None
            self.pending_mod = None
        self.hotkeys[key] = spec
        self.refresh_hotkey_button(key)

    def refresh_hotkey_button(self, key):
        btn = self.hotkey_buttons[key]
        if self.recording_key == key:
            btn.set_label("Nhấn phím…")
            btn.add_css_class("suggested-action")
        else:
            btn.set_label(format_key(self.hotkeys[key]))
            btn.remove_css_class("suggested-action")

    def on_key_pressed(self, _ctrl, keyval, _keycode, state):
        if not self.recording_key:
            return False
        if keyval in MODIFIER_KEYVALS:
            self.pending_mod = keyval
            return True
        self.pending_mod = None
        spec = build_key_spec(keyval, state)
        if spec:
            self.set_hotkey(self.recording_key, spec)
        return True

    def on_key_released(self, _ctrl, keyval, _keycode, _state):
        if not self.recording_key or self.pending_mod != keyval:
            return False
        self.pending_mod = None
        spec = build_key_spec(keyval, Gdk.ModifierType(0))
        if spec:
            self.set_hotkey(self.recording_key, spec)
        return True

    def layout(self):
        header = Adw.HeaderBar()
        header.add_css_class("flat")
        header.set_title_widget(Adw.WindowTitle(title=self.get_title()))

        side = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, width_request=186)
        side.add_css_class("sidebar")
        side.append(self.sidebar)
        brand = Gtk.Box(spacing=10, valign=Gtk.Align.END, vexpand=True)
        brand.set_margin_start(16)
        brand.set_margin_bottom(16)
        theme = Gtk.IconTheme.get_for_display(self.get_display())
        icon = self.get_icon_name() if theme.has_icon(self.get_icon_name()) else "input-keyboard-symbolic"
        brand.append(Gtk.Image(icon_name=icon, pixel_size=32))
        labels = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        labels.append(Gtk.Label(label="Photon VNKey", xalign=0, css_classes=["heading"]))
        labels.append(Gtk.Label(label="IBus" if IBUS else "Fcitx5", xalign=0, css_classes=["dim-label", "caption"]))
        brand.append(labels)
        side.append(brand)

        body = Gtk.Box()
        body.append(side)
        body.append(Gtk.Separator(orientation=Gtk.Orientation.VERTICAL))
        body.append(self.stack)

        footer = Gtk.Box(css_classes=["dialog-actions"], spacing=8, margin_top=10, margin_bottom=10, margin_start=12, margin_end=12)
        reset = Gtk.Button(label="Mặc định", tooltip_text="Đặt lại tùy chọn, giữ nguyên các bảng")
        reset.connect("clicked", self.reset)
        footer.append(reset)
        footer.append(Gtk.Box(hexpand=True))
        cancel = Gtk.Button(label="Hủy")
        cancel.connect("clicked", lambda _: self.close())
        footer.append(cancel)
        save = Gtk.Button(label="Lưu", css_classes=["suggested-action"])
        save.connect("clicked", self.save)
        footer.append(save)

        layout = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        for child in (header, Gtk.Separator(), body, Gtk.Separator(), footer):
            layout.append(child)
        return layout

    def page(self, name, title, icon):
        content = Adw.PreferencesPage()
        self.stack.add_titled(content, name, title)
        label = Gtk.Box(spacing=12, margin_start=6, margin_end=6, margin_top=6, margin_bottom=6)
        label.append(Gtk.Image(icon_name=icon, pixel_size=18))
        label.append(Gtk.Label(label=title))
        row = Gtk.ListBoxRow(child=label)
        row.set_name(name)
        self.sections[name] = row
        self.sidebar.append(row)
        return content

    def select_page(self, _sidebar, row):
        if row is None:
            return
        if self.recording_key:
            self.toggle_record(self.recording_key)
        self.stack.set_visible_child_name(row.get_name())

    def option(self, parent, key, title, choices=None):
        row = combo(title, choices) if choices else Adw.SwitchRow(title=title)
        self.controls[key] = row
        value = self.initial.get(key, DEFAULTS[key])
        self.set_value(row, int(value) if key in ("WMode", "TypingMode", "VimMode") else str(value) == "True")
        if isinstance(parent, Adw.ExpanderRow):
            parent.add_row(row)
        else:
            parent.add(row)

    @staticmethod
    def set_value(row, value):
        if isinstance(row, Adw.ComboRow):
            row.set_selected(int(value))
        else:
            row.set_active(value)

    def toggle_telex(self, *_):
        for name in ("WMode", "Brackets"):
            self.controls[name].set_visible(not self.controls["VNI"].get_selected())

    def reset(self, *_):
        self.initial = DEFAULTS.copy()
        self.recording_key = None
        self.pending_mod = None
        for key, row in self.controls.items():
            self.set_value(row, DEFAULTS[key])
        for key in self.hotkeys:
            self.set_hotkey(key, DEFAULTS[key])
        self.toast("Đã đặt lại tùy chọn. Bảng gõ tắt và ứng dụng được giữ nguyên." if not IBUS else "Đã đặt lại tùy chọn. Bảng gõ tắt được giữ nguyên.")

    def toast(self, text):
        self.overlay.add_toast(Adw.Toast(title=text))

    def table_page(self, key, title, icon):
        content = self.page(key, title, icon)
        table = self.tables[key]
        macro = key == "Shortcuts"
        if macro:
            options = group(content, "Gõ tắt")
            self.option(options, "MacrosEnabled", "Bật gõ tắt")
            self.option(options, "CaseSensitive", "Phân biệt hoa thường")
        form = group(content, "Bảng gõ tắt" if macro else "Chế độ gõ theo ứng dụng")
        name = Adw.EntryRow(title="Viết tắt" if macro else "Tên ứng dụng")
        value = Adw.EntryRow(title="Thay bằng") if macro else combo("Chế độ", MODES)
        if not macro:
            form.set_description("Dùng tên chương trình, ví dụ firefox hoặc org.kde.konsole.")
        form.add(name)
        form.add(value)
        listing = group(content)
        widgets = []

        def redraw():
            for widget in widgets:
                listing.remove(widget)
            widgets.clear()
            for left, right in table:
                label = right if macro else MODES[MODE_KEYS.index(right) if right in MODE_KEYS else 0]
                row = Adw.ActionRow(title=left, subtitle=label, use_markup=False)
                remove = button("user-trash-symbolic", "Xóa", lambda _, item=(left, right): delete(item))
                remove.add_css_class("flat")
                row.add_suffix(remove)
                listing.add(row)
                widgets.append(row)

        def delete(item):
            table.remove(item)
            redraw()

        def add(_=None):
            left = name.get_text().strip()
            right = value.get_text() if macro else MODE_KEYS[value.get_selected()]
            if not left or not right.strip():
                self.toast("Nhập đủ hai trường")
                return False
            if macro and (not left.isascii() or not left.isalpha() or len(left) > 64):
                self.toast("Dùng 1–64 chữ cái a–z")
                return False
            table[:] = [(k, v) for k, v in table if k != left]
            table.append((left, right))
            name.set_text("")
            if macro:
                value.set_text("")
            redraw()
            name.grab_focus()
            return True

        def finish_draft():
            if not name.get_text() and not (macro and value.get_text()):
                return True
            return add()

        self.drafts[self.sections[key]] = finish_draft
        submit = Gtk.Button(label="Thêm", tooltip_text="Thêm hoặc cập nhật")
        submit.connect("clicked", add)
        form.set_header_suffix(submit)
        (value if macro else name).connect("entry-activated", add)
        redraw()

    def save(self, *_):
        for row, finish in self.drafts.items():
            if not finish():
                self.sidebar.select_row(row)
                return
        result = {}
        for key, row in self.controls.items():
            if isinstance(row, Adw.ComboRow):
                result[key] = row.get_selected() if key in ("WMode", "TypingMode", "VimMode") else bool(row.get_selected())
            else:
                result[key] = row.get_active()
        for key, spec in self.hotkeys.items():
            result[key] = spec
        for key, table in self.tables.items():
            result[key] = {i: {"Key": k, "Value": v} for i, (k, v) in enumerate(table)}
        if IBUS:
            if save_ibus(result):
                self.close()
            else:
                self.toast("Không lưu được cấu hình IBus.")
            return
        try:
            controller().SetConfig(URI, pack(result))
        except dbus.DBusException:
            self.toast("Không lưu được. Kiểm tra Fcitx5.")
            return
        self.close()


def activate(app):
    window = app.get_active_window()
    if not window:
        data = ibus_config() if IBUS else controller().GetConfig(URI)[0]
        window = Window(app, data)
    window.present()


if __name__ == "__main__":
    app_id = "local.photon.VNKey.IBus.Settings" if IBUS else "local.photon.VNKey.Settings"
    app = Adw.Application(application_id=app_id)
    app.connect("startup", setup_style)
    app.connect("activate", activate)
    sys.exit(app.run(sys.argv))
