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
            list_fn=lambda: (False, []), running_fn=lambda: False,
            config=FakeConfig(), compat_check_fn=lambda: {})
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

    def stop_runtime(self, progress_cb=None):
        self.calls.append(("stop",))

    def set_configs(self, changes, progress_cb=None):
        self.calls.append(("set_configs", list(changes)))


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


class FakeConfig:
    """Dict-backed stand-in for bright_android.core.config."""

    def __init__(self, values=None):
        self.values = dict(values or {})

    def get_bool(self, section, key, default):
        raw = self.values.get(f"{section}/{key}")
        if raw is None:
            return default
        return str(raw).lower() == "true"

    def get_value(self, section, key, default=None):
        return self.values.get(f"{section}/{key}", default)


class ComputeChangesTests(unittest.TestCase):

    def test_unchanged_values_send_nothing(self):
        store = {("a", "b"): "true"}
        changes = gtk_gui.compute_changes({("a", "b"): True}, lambda s, k: store.get((s, k)))
        self.assertEqual(changes, [])

    def test_changed_value_is_sent(self):
        store = {("a", "b"): "false"}
        changes = gtk_gui.compute_changes({("a", "b"): True}, lambda s, k: store.get((s, k)))
        self.assertEqual(changes, [("a/b", True)])

    def test_missing_value_is_sent(self):
        changes = gtk_gui.compute_changes({("a", "b"): False}, lambda s, k: None)
        self.assertEqual(changes, [("a/b", False)])


class ReportTextTests(unittest.TestCase):

    def test_report_shows_status_and_waydroid_state(self):
        report = {
            "hardware_readiness": {"status": "supported", "summary": "Ready", "blockers": [],
                                   "warnings": [], "recommendations": []},
            "can_install": True, "can_run": False,
            "packages": {"waydroid_installed": False},
        }
        text = gtk_gui.build_report_text(report)
        self.assertIn("Overall status: [OK] Ready", text)
        self.assertIn("Can install runtime: YES", text)
        self.assertIn("Waydroid installed: no", text)

    def test_blockers_are_listed(self):
        report = {"hardware_readiness": {"status": "unsupported", "summary": "No",
                                         "blockers": ["no binder"]}}
        text = gtk_gui.build_report_text(report)
        self.assertIn("[NO] no binder", text)


@unittest.skipUnless(gtk_gui.GTK_AVAILABLE, "needs PyGObject with GTK3")
class SettingsPageTests(unittest.TestCase):

    def make(self, values=None, ui=None, running=False, logs=""):
        self.client = FakeAppsClient()
        stored = {f"{sec}/{key}": str(default).lower()
                  for _t, items in gtk_gui.SETTING_GROUPS
                  for sec, key, _label, default in items}
        stored.update(values or {})
        self.config = FakeConfig(stored)
        self.ui = ui or FakeUi()
        return gtk_gui.SettingsPage(self.client, config=self.config, ui=self.ui,
                                    runner=gtk_gui.immediate_runner,
                                    running_fn=lambda: running,
                                    logs_fn=lambda n: logs)

    def test_loads_stored_values_into_checkboxes(self):
        page = self.make(values={"runtime/auto_start": "true"})
        self.assertTrue(page.checks[("runtime", "auto_start")].get_active())
        self.assertFalse(page.checks[("storage", "shared_documents")].get_active())

    def test_save_without_changes_says_so(self):
        ui = FakeUi()
        page = self.make(ui=ui)
        page.save_settings()
        self.assertEqual(ui.notes[-1][0], "Settings Saved")
        self.assertEqual(self.client.calls, [])

    def test_save_sends_only_changed_values(self):
        page = self.make()
        page.checks[("runtime", "auto_start")].set_active(True)
        page.save_settings()
        self.assertEqual(self.client.calls, [("set_configs", [("runtime/auto_start", True)])])

    def test_restart_needs_confirmation(self):
        page = self.make(ui=FakeUi(confirms=[False]))
        page.restart_runtime()
        self.assertEqual(self.client.calls, [])

    def test_restart_stops_then_starts_when_running(self):
        page = self.make(ui=FakeUi(confirms=[True]), running=True)
        page.restart_runtime()
        self.assertEqual(self.client.calls, [("stop",), ("start",)])

    def test_remove_data_needs_two_confirmations(self):
        ui = FakeUi(confirms=[True, False])
        page = self.make(ui=ui)
        page.remove_data()
        self.assertEqual(ui.notes, [])
        self.assertEqual(len(ui.asked), 2)

    def test_remove_data_reports_not_implemented_after_two_yes(self):
        ui = FakeUi(confirms=[True, True])
        page = self.make(ui=ui)
        page.remove_data()
        self.assertEqual(ui.notes[-1][0], "Not Implemented")

    def test_logs_are_shown_in_a_text_dialog(self):
        shown = {}

        class LogUi(FakeUi):
            def show_text(self, title, text):
                shown["title"], shown["text"] = title, text

        page = self.make(ui=LogUi(), logs="boot ok")
        page.show_logs()
        self.assertEqual(shown["text"], "boot ok")


@unittest.skipUnless(gtk_gui.GTK_AVAILABLE, "needs PyGObject with GTK3")
class CompatibilityPageTests(unittest.TestCase):

    def test_check_result_is_shown(self):
        report = {"hardware_readiness": {"status": "supported", "summary": "Ready"}}
        page = gtk_gui.CompatibilityPage(check_fn=lambda: report,
                                         runner=gtk_gui.immediate_runner)
        page.run_check()
        start, end = page.buffer.get_bounds()
        self.assertIn("Overall status: [OK] Ready", page.buffer.get_text(start, end, False))


class ImportTests(unittest.TestCase):

    def test_module_imports_without_gtk(self):
        # Importing must never fail, even on hosts without GTK.
        self.assertIsInstance(gtk_gui.GTK_AVAILABLE, bool)


if __name__ == "__main__":
    unittest.main()
