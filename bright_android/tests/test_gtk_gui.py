"""Tests for the GTK3 front end (bright_android/gtk_gui.py), slice 1.

They need PyGObject with GTK3 and a display (CI runs them under xvfb-run).
They skip cleanly when GTK is missing.
"""

import unittest

from bright_android import gtk_gui


@unittest.skipUnless(gtk_gui.GTK_AVAILABLE, "needs PyGObject with GTK3")
class HomePageTests(unittest.TestCase):

    def setUp(self):
        self.calls = []

        class FakeClient:
            def __init__(inner):
                inner.log = self.calls

            def start_runtime(inner, progress_cb=None):
                inner.log.append("start")

            def stop_runtime(inner, progress_cb=None):
                inner.log.append("stop")

            def initialize_runtime(inner, progress_cb=None):
                inner.log.append("init")

        self.client = FakeClient()
        self.page = gtk_gui.HomePage(self.client, status_fn=lambda: {"running": False},
                                     runner=gtk_gui.immediate_runner)

    def test_stopped_status_enables_start_only(self):
        self.page.apply_status({"running": False, "initialized": True})
        self.assertEqual(self.page.status_label.get_text(), "Stopped")
        self.assertTrue(self.page.start_btn.get_sensitive())
        self.assertFalse(self.page.stop_btn.get_sensitive())

    def test_running_status_enables_stop_only(self):
        self.page.apply_status({"running": True, "initialized": True})
        self.assertEqual(self.page.status_label.get_text(), "Running")
        self.assertFalse(self.page.start_btn.get_sensitive())
        self.assertTrue(self.page.stop_btn.get_sensitive())

    def test_error_status_disables_runtime_controls(self):
        self.page.apply_status({"error": "service not reachable"})
        self.assertEqual(self.page.status_label.get_text(), "Status unavailable")
        self.assertEqual(self.page.detail_label.get_text(), "service not reachable")
        self.assertFalse(self.page.start_btn.get_sensitive())
        self.assertFalse(self.page.stop_btn.get_sensitive())

    def test_start_calls_the_service_once(self):
        self.page.start_runtime()
        self.assertEqual(self.calls, ["start"])

    def test_stop_and_init_call_the_service(self):
        self.page.stop_runtime()
        self.page.init_runtime()
        self.assertEqual(self.calls, ["stop", "init"])

    def test_failed_operation_reports_the_error(self):
        def failing_client_start(progress_cb=None):
            raise RuntimeError("waydroid refused")

        self.client.start_runtime = failing_client_start
        self.page.start_runtime()
        self.assertIn("Starting failed: waydroid refused", self.page.progress_label.get_text())

    def test_second_action_is_ignored_while_busy(self):
        pending = {}

        def deferred_runner(func, on_done, progress_cb=None):
            pending["func"], pending["done"] = func, on_done

        page = gtk_gui.HomePage(self.client, status_fn=lambda: {"running": False},
                                runner=deferred_runner)
        page.start_runtime()
        page.stop_runtime()
        self.assertEqual(self.calls, [])
        pending["func"]()
        pending["done"](True, "")
        self.assertEqual(self.calls, ["start"])


@unittest.skipUnless(gtk_gui.GTK_AVAILABLE, "needs PyGObject with GTK3")
class WindowTests(unittest.TestCase):

    def test_window_has_one_tab_per_page(self):
        class NoopClient:
            pass

        window = gtk_gui.BrightAndroidWindow(
            NoopClient(), status_fn=lambda: {"running": False},
            runner=gtk_gui.immediate_runner, ui=FakeUi(),
            list_fn=lambda: (False, []), running_fn=lambda: False)
        self.assertEqual(window.notebook.get_n_pages(), len(gtk_gui.BrightAndroidWindow.PAGES))
        window.destroy()


class FakeUi:
    """Stands in for the GTK dialogs. Answers are set by each test."""

    def __init__(self, path=None, confirms=None):
        self.path = path
        self.confirms = list(confirms or [])
        self.notes = []
        self.asked = []

    def choose_apk(self):
        return self.path

    def confirm(self, title, message):
        self.asked.append(title)
        return self.confirms.pop(0) if self.confirms else False

    def notify(self, title, message, error=False):
        self.notes.append((title, message, error))


class FakeAppsClient:
    def __init__(self):
        self.calls = []

    def install_apk(self, path, progress_cb=None):
        self.calls.append(("install", path))

    def start_runtime(self, progress_cb=None):
        self.calls.append(("start",))

    def launch_app(self, package, progress_cb=None):
        self.calls.append(("launch", package))

    def uninstall_app(self, package, progress_cb=None):
        self.calls.append(("uninstall", package))


@unittest.skipUnless(gtk_gui.GTK_AVAILABLE, "needs PyGObject with GTK3")
class ApplicationsPageTests(unittest.TestCase):

    def make(self, running=True, apps=(), ui=None, compatible=True, inspect_ok=True):
        self.client = FakeAppsClient()
        self.ui = ui or FakeUi()
        apps = list(apps)
        page = gtk_gui.ApplicationsPage(
            self.client,
            list_fn=lambda: (running, apps),
            ui=self.ui,
            inspect_apk=lambda path: (compatible, "File: test.apk"),
            runner=gtk_gui.immediate_runner,
            running_fn=lambda: running,
        )
        return page

    def test_not_running_shows_start_message(self):
        page = self.make(running=False)
        page.refresh_apps()
        self.assertEqual(len(page.apps_box.get_children()), 1)
        self.assertIn("Start Android", page.apps_box.get_children()[0].get_text())

    def test_empty_list_shows_install_hint(self):
        page = self.make(running=True, apps=[])
        page.refresh_apps()
        self.assertIn("No Android applications", page.apps_box.get_children()[0].get_text())

    def test_each_app_gets_a_row(self):
        apps = [{"name": "A", "package": "com.a"}, {"name": "B", "package": "com.b"}]
        page = self.make(running=True, apps=apps)
        page.refresh_apps()
        self.assertEqual(len(page.apps_box.get_children()), 2)

    def test_cancelled_file_choice_installs_nothing(self):
        page = self.make(ui=FakeUi(path=None))
        page.install_apk()
        self.assertEqual(self.client.calls, [])

    def test_compatible_apk_installs_after_confirm(self):
        page = self.make(ui=FakeUi(path="/tmp/x.apk", confirms=[True]), running=True)
        page.install_apk()
        self.assertEqual(self.client.calls, [("install", "/tmp/x.apk")])

    def test_declined_install_calls_nothing(self):
        page = self.make(ui=FakeUi(path="/tmp/x.apk", confirms=[False]), running=True)
        page.install_apk()
        self.assertEqual(self.client.calls, [])

    def test_incompatible_apk_asks_for_a_warning_and_can_still_install(self):
        ui = FakeUi(path="/tmp/x.apk", confirms=[True])
        page = self.make(ui=ui, running=True, compatible=False)
        page.install_apk()
        self.assertEqual(ui.asked, ["APK Compatibility Warning"])
        self.assertEqual(self.client.calls, [("install", "/tmp/x.apk")])

    def test_install_while_stopped_starts_runtime_first(self):
        ui = FakeUi(path="/tmp/x.apk", confirms=[True, True])
        page = self.make(ui=ui, running=False)
        page.install_apk()
        self.assertEqual(self.client.calls, [("start",), ("install", "/tmp/x.apk")])

    def test_declining_to_start_stops_the_install(self):
        ui = FakeUi(path="/tmp/x.apk", confirms=[True, False])
        page = self.make(ui=ui, running=False)
        page.install_apk()
        self.assertEqual(self.client.calls, [])

    def test_uninstall_needs_confirmation(self):
        page = self.make(ui=FakeUi(confirms=[False]))
        page.uninstall_app("com.a", "A")
        self.assertEqual(self.client.calls, [])

    def test_uninstall_confirmed_calls_service_and_notifies(self):
        ui = FakeUi(confirms=[True])
        page = self.make(ui=ui)
        page.uninstall_app("com.a", "A")
        self.assertEqual(self.client.calls, [("uninstall", "com.a")])
        self.assertEqual(ui.notes[-1][0], "Uninstalled")

    def test_launch_failure_is_reported(self):
        ui = FakeUi()
        page = self.make(ui=ui)

        def boom(package, progress_cb=None):
            raise RuntimeError("no such app")

        self.client.launch_app = boom
        page.launch_app("com.missing")
        self.assertEqual(ui.notes[-1][0], "Launch Failed")
        self.assertTrue(ui.notes[-1][2])


class ImportTests(unittest.TestCase):

    def test_module_imports_without_gtk(self):
        # Importing must never fail, even on hosts without GTK.
        self.assertIsInstance(gtk_gui.GTK_AVAILABLE, bool)


if __name__ == "__main__":
    unittest.main()
