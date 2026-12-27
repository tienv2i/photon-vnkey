# SPDX-License-Identifier: GPL-3.0-or-later
import unittest
from unittest.mock import patch

import main
from main import Adw, Gio


def entries(widget):
    if isinstance(widget, Adw.EntryRow):
        yield widget
    for child in widget:
        yield from entries(child)


class SidebarTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = Adw.Application(flags=Gio.ApplicationFlags.NON_UNIQUE)
        cls.app.register()

    def window(self, ibus=False):
        backend = patch.object(main, "IBUS", ibus)
        backend.start()
        self.addCleanup(backend.stop)
        window = main.Window(self.app, {})
        self.addCleanup(window.destroy)
        return window

    def test_navigation(self):
        window = self.window()
        self.assertEqual(window.stack.get_visible_child_name(), "general")
        window.controls["VNI"].set_selected(1)
        window.sidebar.select_row(window.sections["typing"])
        self.assertFalse(window.controls["WMode"].get_visible())
        window.sidebar.select_row(window.sections["hotkeys"])
        window.toggle_record("RestoreKey")
        window.sidebar.select_row(window.sections["Applications"])
        self.assertIsNone(window.recording_key)
        self.assertEqual(window.stack.get_visible_child_name(), "Applications")
        self.assertEqual(window.controls["VNI"].get_selected(), 1)

    @patch.object(main, "controller")
    def test_tables(self, controller):
        window = self.window()
        shortcut, replacement = entries(window.stack.get_child_by_name("Shortcuts"))
        shortcut.set_text("ko")
        window.save()
        self.assertEqual(window.stack.get_visible_child_name(), "Shortcuts")
        controller.assert_not_called()
        replacement.set_text("không")
        replacement.emit("entry-activated")
        window.reset()
        self.assertEqual(window.tables["Shortcuts"], [("ko", "không")])
        (program,) = entries(window.stack.get_child_by_name("Applications"))
        program.set_text("org.kde.konsole")
        window.save()
        data = controller.return_value.SetConfig.call_args.args[1]
        self.assertEqual(data["Shortcuts"]["0"]["Value"], "không")
        self.assertEqual(data["Applications"]["0"]["Key"], "org.kde.konsole")

    @patch.object(main, "save_ibus", return_value=True)
    def test_ibus(self, save):
        window = self.window(ibus=True)
        self.assertNotIn("Applications", window.sections)
        self.assertNotIn("VimMode", window.controls)
        window.controls["CaseSensitive"].set_active(False)
        window.save()
        self.assertFalse(save.call_args.args[0]["CaseSensitive"])
