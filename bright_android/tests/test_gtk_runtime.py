"""GTK runtime tests: real GTK pages driving the real service over D-Bus.

Port of test_gui_runtime.py. The pages are the GTK ones (gtk_gui.py). The
client is the real BrightAndroidClient, talking to the service subprocess from
_service_harness.py on a private session bus. Dialogs are replaced with a
recording fake, so the tests can read what the user would see without a modal
dialog blocking them.

Needs PyGObject with GTK3, dbus-python and dbus-daemon, and a display (CI runs
it under xvfb-run). Skipped otherwise.
"""

import os
import shutil
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

from bright_android import gtk_gui
from bright_android.core import config as ba_config
from bright_android.core.service_client import BrightAndroidClient
from bright_android.tests import test_dbus_integration as integ

AVAILABLE = gtk_gui.GTK_AVAILABLE and integ.AVAILABLE
SKIP_REASON = "needs PyGObject with GTK3, dbus-python and dbus-daemon, under xvfb-run"


def pump(predicate, timeout=20.0):
    """Run the GLib main loop until predicate() is true. Lets worker results arrive."""
    from gi.repository import GLib
    deadline = time.monotonic() + timeout
    context = GLib.MainContext.default()
    while not predicate():
        if time.monotonic() > deadline:
            raise AssertionError("timed out waiting for the GTK page to finish")
        while context.pending():
            context.iteration(False)
        time.sleep(0.01)
    while context.pending():
        context.iteration(False)


class RecordingUi:
    """Stands in for the GTK dialogs. Records what the user would have seen."""

    def __init__(self, answers=None):
        self.answers = list(answers or [])
        self.info, self.critical, self.asked = [], [], []

    def confirm(self, title, message):
        self.asked.append(title)
        return self.answers.pop(0) if self.answers else True

    def notify(self, title, message, error=False):
        (self.critical if error else self.info).append((title, message))

    def show_text(self, title, text):
        self.info.append((title, text))

    def choose_apk(self):
        return None


class _HarnessCase(unittest.TestCase):
    ENV = {}

    @classmethod
    def setUpClass(cls):
        if not AVAILABLE:
            return
        cls.h = integ.Harness(FAKE_DELAY="0.3", **cls.ENV)
        cls.h.start()

    @classmethod
    def tearDownClass(cls):
        if AVAILABLE:
            cls.h.stop()

    def setUp(self):
        # The page reads settings in this process and the service writes them.
        # Point both at one temporary config file.
        cfg_dir = Path(self.h.home) / ".config" / "bright-android"
        cfg_dir.mkdir(parents=True, exist_ok=True)
        self._cfg = [
            mock.patch.object(ba_config, "CONFIG_DIR", str(cfg_dir)),
            mock.patch.object(ba_config, "CONFIG_FILE", str(cfg_dir / "config.ini")),
            mock.patch.object(ba_config, "SYSTEM_CONFIG", str(cfg_dir / "no-system.ini")),
        ]
        for p in self._cfg:
            p.start()
        self.config_file = cfg_dir / "config.ini"

    def tearDown(self):
        for p in self._cfg:
            p.stop()

    def client(self):
        return BrightAndroidClient()

    def status_fn(self):
        return {"running": False, "initialized": True, "detail": ""}


@unittest.skipUnless(AVAILABLE, SKIP_REASON)
class SettingsPageTests(_HarnessCase):

    def _page(self, ui):
        return gtk_gui.SettingsPage(self.client(), ui=ui, runner=gtk_gui.run_in_background,
                                    running_fn=lambda: False)

    def test_save_writes_changed_settings_in_one_call(self):
        ui = RecordingUi()
        page = self._page(ui)
        page.checks[("storage", "shared_pictures")].set_active(True)
        page.checks[("developer", "adb_enabled")].set_active(False)
        page.save_settings()
        pump(lambda: ("Settings Saved", "Android settings have been saved.") in ui.info or ui.critical)
        self.assertEqual(ui.critical, [])
        text = self.config_file.read_text()
        self.assertIn("shared_pictures = true", text)

    def test_save_with_no_changes_sends_nothing(self):
        ui = RecordingUi()
        page = self._page(ui)
        page.save_settings()
        self.assertEqual(ui.info, [("Settings Saved", "No changes to save.")])
        self.assertFalse(self.config_file.exists())

    def test_restart_stops_then_starts_through_service(self):
        ui = RecordingUi()
        page = self._page(ui)
        before = len(self.h.backend_calls())
        page.restart_runtime()
        pump(lambda: ui.info or ui.critical)
        self.assertEqual(ui.critical, [])
        self.assertIn(("Restarted", "Android runtime restarted."), ui.info)
        self.assertEqual(self.h.backend_calls()[before:][-1], "start_session")


@unittest.skipUnless(AVAILABLE, SKIP_REASON)
class SettingsDeniedTests(_HarnessCase):
    ENV = {"FAKE_DENY": "1"}

    def test_denied_save_reports_error_and_writes_nothing(self):
        ui = RecordingUi()
        page = gtk_gui.SettingsPage(self.client(), ui=ui, runner=gtk_gui.run_in_background,
                                    running_fn=lambda: False)
        page.checks[("storage", "shared_pictures")].set_active(True)
        page.save_settings()
        pump(lambda: ui.critical or ui.info)
        self.assertEqual(ui.info, [])
        self.assertEqual(len(ui.critical), 1)
        title, message = ui.critical[0]
        self.assertEqual(title, "Settings Not Saved")
        self.assertIn("denied by test policy", message)
        self.assertFalse(self.config_file.exists())


@unittest.skipUnless(AVAILABLE, SKIP_REASON)
class RuntimeControlTests(_HarnessCase):

    def test_start_then_stop_from_home_page(self):
        page = gtk_gui.HomePage(self.client(), status_fn=self.status_fn,
                                runner=gtk_gui.run_in_background)
        page.start_runtime()
        pump(lambda: not page._busy)
        self.assertIn("start_session", self.h.backend_calls())
        page.stop_runtime()
        pump(lambda: not page._busy)
        self.assertIn("stop_session", self.h.backend_calls())

    def test_init_from_home_page_runs_through_service(self):
        page = gtk_gui.HomePage(self.client(), status_fn=self.status_fn,
                                runner=gtk_gui.run_in_background)
        page.init_runtime()
        pump(lambda: not page._busy)
        self.assertIn("init", self.h.backend_calls())
        self.assertNotIn("failed", page.progress_label.get_text())


@unittest.skipUnless(AVAILABLE, SKIP_REASON)
class RuntimeFailureTests(_HarnessCase):
    ENV = {"FAKE_FAIL": "start,init"}

    def test_failed_start_shows_service_message(self):
        page = gtk_gui.HomePage(self.client(), status_fn=self.status_fn,
                                runner=gtk_gui.run_in_background)
        page.start_runtime()
        pump(lambda: not page._busy)
        text = page.progress_label.get_text()
        self.assertIn("Starting failed", text)
        self.assertIn("container failed to boot", text)


@unittest.skipUnless(AVAILABLE, SKIP_REASON)
class ApplicationsPageTests(_HarnessCase):
    ENV = {"FAKE_FAIL": "install"}

    def _page(self, ui):
        return gtk_gui.ApplicationsPage(self.client(), list_fn=lambda: (True, []), ui=ui,
                                        inspect_apk=lambda p: (True, "ok"),
                                        runner=gtk_gui.run_in_background,
                                        running_fn=lambda: True)

    def test_uninstall_asks_then_calls_service(self):
        ui = RecordingUi()
        page = self._page(ui)
        page.uninstall_app("com.example.app", "Example")
        self.assertEqual(ui.asked, ["Uninstall Application"])
        self.assertIn(("Uninstalled", "Example has been uninstalled."), ui.info)
        self.assertIn("uninstall_app:com.example.app", self.h.backend_calls())

    def test_launch_of_missing_app_reports_failure(self):
        ui = RecordingUi()
        page = self._page(ui)
        page.launch_app("com.example.missing")
        self.assertEqual(len(ui.critical), 1)
        self.assertEqual(ui.critical[0][0], "Launch Failed")

    def test_install_failure_is_reported(self):
        ui = RecordingUi()
        page = self._page(ui)
        apk = Path(tempfile.mkdtemp()) / "example.apk"
        apk.write_bytes(b"x")
        # The service refuses installs while the runtime is stopped. Start it so
        # the request reaches the injected install failure.
        self.client().start_runtime()
        try:
            page._do_install(str(apk))
            pump(lambda: ui.critical or ui.info)
        finally:
            shutil.rmtree(apk.parent, ignore_errors=True)
        self.assertEqual(len(ui.critical), 1)
        self.assertEqual(ui.critical[0][0], "Installation Failed")
        self.assertIn("INSTALL_FAILED", ui.critical[0][1])


if __name__ == "__main__":
    unittest.main()
