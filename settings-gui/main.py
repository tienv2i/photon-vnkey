#!/usr/bin/python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys
import dbus
import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gtk

URI = "fcitx://config/addon/photon-vnkey"
MODES = ["Tự động", "SurroundingText", "Backspace", "Preedit"]
MODE_KEYS = ("Auto", "Direct", "Backspace", "Preedit")
DEFAULTS = dict(VNI=False, TypingMode=0, FreeMarking=True, ModernStyle=True,
                BackspaceRemovesTone=False, WMode=1, Brackets=False, RestoreRaw=True,
                AutoRestore=True, CtrlBackspace=True, CommitOnReset=True,
                MacrosEnabled=False, CaseSensitive=True)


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


def group(page):
    section = Adw.PreferencesGroup()
    page.add(section)
    return section


class Window(Adw.ApplicationWindow):
    def __init__(self, app, data):
        super().__init__(application=app, title="Photon VNKey", default_width=420, default_height=430)
        self.set_icon_name("local.photon.VNKey.Settings")
        self.overlay = Adw.ToastOverlay()
        self.view = Adw.NavigationView()
        self.overlay.set_child(self.view)
        self.set_content(self.overlay)
        self.controls = {}
        self.tables = {k: rows(data.get(k)) for k in ("Shortcuts", "Applications")}
        self.initial = data
        page, header, content = self.page("Photon VNKey")
        header.pack_start(button("edit-undo-symbolic", "Đặt lại tùy chọn", self.reset))
        save = Gtk.Button(label="Lưu", css_classes=["suggested-action"])
        save.connect("clicked", self.save)
        header.pack_end(save)
        basic = group(content)
        self.option(basic, "VNI", "Kiểu gõ", ["Telex", "VNI"])
        self.option(basic, "TypingMode", "Chế độ", MODES)
        advanced = Adw.ExpanderRow(title="Quy tắc gõ")
        basic.add(advanced)
        self.option(advanced, "FreeMarking", "Bỏ dấu tự do")
        self.option(advanced, "ModernStyle", "Dấu kiểu mới")
        self.option(advanced, "BackspaceRemovesTone", "Backspace xóa dấu trước")
        self.option(advanced, "RestoreRaw", "Esc khôi phục phím gốc")
        self.option(advanced, "AutoRestore", "Tự khôi phục từ tiếng Anh")
        self.option(advanced, "CtrlBackspace", "Ctrl+Backspace xóa từ đang soạn")
        self.option(advanced, "CommitOnReset", "Giữ chữ Preedit khi bấm chuột")
        self.option(advanced, "WMode", "W → ư", ["Tắt", "Trừ đầu từ", "Luôn bật"])
        self.option(advanced, "Brackets", "[ ] → ơ ư")
        self.controls["VNI"].connect("notify::selected", self.toggle_telex)
        self.toggle_telex()
        actions = group(content)
        self.option(actions, "MacrosEnabled", "Gõ tắt")
        for key, title in [("Shortcuts", "Bảng gõ tắt"), ("Applications", "Theo ứng dụng")]:
            row = Adw.ActionRow(title=title, activatable=True)
            row.add_suffix(Gtk.Image(icon_name="go-next-symbolic"))
            row.connect("activated", lambda _, k=key, t=title: self.edit(k, t))
            actions.add(row)
        self.view.add(page)

    def page(self, title):
        header = Adw.HeaderBar()
        content = Adw.PreferencesPage()
        toolbar = Adw.ToolbarView(content=content)
        toolbar.add_top_bar(header)
        return Adw.NavigationPage(title=title, child=toolbar), header, content

    def option(self, parent, key, title, choices=None):
        row = combo(title, choices) if choices else Adw.SwitchRow(title=title)
        previous = self.controls.get(key)
        self.controls[key] = row
        value = previous.get_active() if previous else self.initial.get(key, DEFAULTS[key])
        self.set_value(row, int(value) if key in ("WMode", "TypingMode") else str(value) == "True")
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
        for key, row in self.controls.items():
            self.set_value(row, DEFAULTS[key])
        self.toast("Đã đặt lại tùy chọn. Bảng gõ tắt và ứng dụng được giữ nguyên.")

    def toast(self, text):
        self.overlay.add_toast(Adw.Toast(title=text))

    def edit(self, key, title):
        page, header, content = self.page(title)
        table = self.tables[key]
        form = group(content)
        macro = key == "Shortcuts"
        if macro:
            self.option(form, "CaseSensitive", "Phân biệt hoa thường")
        name = Adw.EntryRow(title="Viết tắt" if macro else "Tên ứng dụng (vd. firefox)")
        value = Adw.EntryRow(title="Thay bằng") if macro else combo("Chế độ", MODES)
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

        def add(_):
            left = name.get_text().strip()
            right = value.get_text() if macro else MODE_KEYS[value.get_selected()]
            if not left or not right.strip():
                self.toast("Nhập đủ hai trường")
                return
            if macro and (not left.isascii() or not left.isalpha() or len(left) > 64):
                self.toast("Dùng 1–64 chữ cái a–z")
                return
            table[:] = [(k, v) for k, v in table if k != left]
            table.append((left, right))
            name.set_text("")
            if macro:
                value.set_text("")
            redraw()
            name.grab_focus()

        header.pack_end(button("list-add-symbolic", "Thêm hoặc cập nhật", add))
        redraw()
        self.view.push(page)

    def save(self, *_):
        result = {"CaseSensitive": str(self.initial.get("CaseSensitive", True)) == "True"}
        for key, row in self.controls.items():
            if isinstance(row, Adw.ComboRow):
                result[key] = row.get_selected() if key in ("WMode", "TypingMode") else bool(row.get_selected())
            else:
                result[key] = row.get_active()
        for key, table in self.tables.items():
            result[key] = {i: {"Key": k, "Value": v} for i, (k, v) in enumerate(table)}
        try:
            controller().SetConfig(URI, pack(result))
        except dbus.DBusException:
            self.toast("Không lưu được. Kiểm tra Fcitx5.")
            return
        self.close()


def activate(app):
    window = app.get_active_window()
    if not window:
        data = controller().GetConfig(URI)[0]
        window = Window(app, data)
    window.present()


if __name__ == "__main__":
    app = Adw.Application(application_id="local.photon.VNKey.Settings")
    app.connect("activate", activate)
    sys.exit(app.run(sys.argv))
