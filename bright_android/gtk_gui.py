"""Bright Android GTK3 front end (port of the PyQt6 gui.py, in slices).

Slice 1: window shell and the Home page (status, start, stop, initialize).
The Applications, Settings and Compatibility pages are placeholders until
they are ported. The PyQt6 app (gui.py) remains the shipped UI until the port
is complete.

Runs on Tiny Core's GTK3 and PyGObject. Work runs on a thread; results come
back on the GTK main loop through GLib.idle_add, so widgets are only touched
from the main thread.
"""

from __future__ import annotations

import threading
from pathlib import Path
from typing import Callable, Optional

try:
    import gi
    gi.require_version("Gtk", "3.0")
    from gi.repository import GLib, Gtk
    GTK_AVAILABLE = True
except (ImportError, ValueError):  # pragma: no cover - exercised on hosts without GTK
    GLib = None
    Gtk = None
    GTK_AVAILABLE = False

APP_NAME = "Bright Android"


def _on_main(fn: Callable, *args) -> None:
    """Run fn on the GTK main loop. Used for every widget update from a thread."""
    GLib.idle_add(lambda: (fn(*args), False)[1])


def run_in_background(func: Callable, on_done: Callable[[bool, str], None],
                      progress_cb: Optional[Callable[[str], None]] = None) -> None:
    """Run func on a thread, then call on_done(success, error) on the main loop."""

    def worker():
        try:
            func(progress_cb=progress_cb) if progress_cb else func()
            _on_main(on_done, True, "")
        except Exception as exc:  # the service reports errors as exceptions
            _on_main(on_done, False, str(exc))

    threading.Thread(target=worker, daemon=True).start()


def immediate_runner(func: Callable, on_done: Callable[[bool, str], None],
                     progress_cb: Optional[Callable[[str], None]] = None) -> None:
    """Synchronous runner for tests: same contract as run_in_background."""
    try:
        func(progress_cb=progress_cb) if progress_cb else func()
        on_done(True, "")
    except Exception as exc:
        on_done(False, str(exc))


class HomePage(Gtk.Box if GTK_AVAILABLE else object):
    """Status and runtime controls. Matches the Qt HomePage's core actions."""

    def __init__(self, client, status_fn: Callable[[], dict],
                 runner: Callable = run_in_background):
        if not GTK_AVAILABLE:
            raise RuntimeError("GTK3 is not available")
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        self.set_border_width(24)
        self.client = client
        self.status_fn = status_fn
        self.runner = runner
        self._busy = False

        self.status_label = Gtk.Label(label="Checking status...", xalign=0)
        self.pack_start(self.status_label, False, False, 0)

        self.detail_label = Gtk.Label(label="", xalign=0, wrap=True)
        self.pack_start(self.detail_label, False, False, 0)

        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        self.start_btn = Gtk.Button(label="Start")
        self.stop_btn = Gtk.Button(label="Stop")
        self.init_btn = Gtk.Button(label="Initialize")
        self.refresh_btn = Gtk.Button(label="Refresh")
        self.start_btn.connect("clicked", lambda *_: self.start_runtime())
        self.stop_btn.connect("clicked", lambda *_: self.stop_runtime())
        self.init_btn.connect("clicked", lambda *_: self.init_runtime())
        self.refresh_btn.connect("clicked", lambda *_: self.refresh_status())
        for button in (self.start_btn, self.stop_btn, self.init_btn, self.refresh_btn):
            row.pack_start(button, False, False, 0)
        self.pack_start(row, False, False, 0)

        self.progress_label = Gtk.Label(label="", xalign=0)
        self.pack_start(self.progress_label, False, False, 0)

    # --- status -------------------------------------------------------

    def refresh_status(self) -> None:
        result: dict = {}

        def load(progress_cb=None):
            result["data"] = self.status_fn()

        self.runner(load, lambda ok, err: self._on_status_loaded(ok, err, result.get("data")))

    def _on_status_loaded(self, success: bool, error: str, data: Optional[dict] = None) -> None:
        if not success:
            self.apply_status({"error": error})
            return
        self.apply_status(data or {})

    def apply_status(self, data: dict) -> None:
        """Render a status dict: {'running': bool, 'error': str, 'detail': str}."""
        if data.get("error"):
            self.status_label.set_text("Status unavailable")
            self.detail_label.set_text(data["error"])
            self._set_controls(initialized=False, running=False)
            return
        running = bool(data.get("running"))
        self.status_label.set_text("Running" if running else "Stopped")
        self.detail_label.set_text(data.get("detail", ""))
        self._set_controls(initialized=bool(data.get("initialized", True)), running=running)

    def _set_controls(self, initialized: bool, running: bool) -> None:
        busy = self._busy
        self.start_btn.set_sensitive(initialized and not running and not busy)
        self.stop_btn.set_sensitive(running and not busy)
        self.init_btn.set_sensitive(not initialized and not busy)
        self.refresh_btn.set_sensitive(not busy)

    # --- actions ------------------------------------------------------

    def _operation(self, name: str, method: Callable[..., None]) -> None:
        if self._busy:
            return
        self._busy = True
        self.progress_label.set_text(f"{name}...")
        self._set_controls(initialized=True, running=False)

        def done(success: bool, error: str) -> None:
            self._busy = False
            self.progress_label.set_text("" if success else f"{name} failed: {error}")
            self.refresh_status()

        def progress(message: str) -> None:
            _on_main(self.progress_label.set_text, message)

        self.runner(lambda progress_cb=None: method(progress_cb=progress_cb), done, progress)

    def start_runtime(self) -> None:
        self._operation("Starting", self.client.start_runtime)

    def stop_runtime(self) -> None:
        self._operation("Stopping", self.client.stop_runtime)

    def init_runtime(self) -> None:
        self._operation("Initializing", self.client.initialize_runtime)


class Ui:
    """Dialog helpers. The default uses real GTK dialogs; tests pass a fake."""

    def __init__(self, parent=None):
        self.parent = parent

    def confirm(self, title: str, message: str) -> bool:
        dialog = Gtk.MessageDialog(transient_for=self.parent, modal=True,
                                   message_type=Gtk.MessageType.QUESTION,
                                   buttons=Gtk.ButtonsType.YES_NO, text=title)
        dialog.format_secondary_text(message)
        answer = dialog.run()
        dialog.destroy()
        return answer == Gtk.ResponseType.YES

    def notify(self, title: str, message: str, error: bool = False) -> None:
        dialog = Gtk.MessageDialog(transient_for=self.parent, modal=True,
                                   message_type=Gtk.MessageType.ERROR if error else Gtk.MessageType.INFO,
                                   buttons=Gtk.ButtonsType.OK, text=title)
        dialog.format_secondary_text(message)
        dialog.run()
        dialog.destroy()

    def choose_apk(self):
        chooser = Gtk.FileChooserDialog(title="Select APK File", transient_for=self.parent,
                                        action=Gtk.FileChooserAction.OPEN)
        chooser.add_buttons("Cancel", Gtk.ResponseType.CANCEL, "Open", Gtk.ResponseType.OK)
        apk_filter = Gtk.FileFilter()
        apk_filter.set_name("Android packages (*.apk)")
        apk_filter.add_pattern("*.apk")
        chooser.add_filter(apk_filter)
        answer = chooser.run()
        path = chooser.get_filename() if answer == Gtk.ResponseType.OK else None
        chooser.destroy()
        return path


def default_inspect_apk(path: str):
    """Return (compatible, message) for an APK, as the Qt page shows it."""
    from bright_android.core import apk_validator
    compat = apk_validator.is_compatible_x86_64(path)
    info = apk_validator.get_app_info(path)
    message = (f"File: {Path(path).name}\n"
               f"Size: {info['size_bytes'] // (1024 * 1024)} MB\n"
               f"Architectures: {', '.join(compat['architectures'])}\n\n"
               f"{compat['reason']}")
    return compat["compatible"], message


def default_running() -> bool:
    from bright_android.core import waydroid_manager
    return bool(waydroid_manager.is_running())


def default_list_apps():
    """Return (running, apps) for the Applications page."""
    from bright_android.core import waydroid_manager
    if not waydroid_manager.is_running():
        return False, []
    return True, waydroid_manager.list_apps()


class ApplicationsPage(Gtk.Box if GTK_AVAILABLE else object):
    """Install, launch, list and uninstall Android apps (port of ApplicationsPage)."""

    def __init__(self, client, list_fn: Callable = default_list_apps,
                 ui=None, inspect_apk: Callable = default_inspect_apk,
                 runner: Callable = run_in_background,
                 running_fn: Callable = default_running):
        if not GTK_AVAILABLE:
            raise RuntimeError("GTK3 is not available")
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        self.set_border_width(24)
        self.client = client
        self.list_fn = list_fn
        self.running_fn = running_fn
        self.ui = ui or Ui()
        self.inspect_apk = inspect_apk
        self.runner = runner
        self._busy = False

        title = Gtk.Label(label="Android Applications", xalign=0)
        self.pack_start(title, False, False, 0)

        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        self.install_btn = Gtk.Button(label="Install APK...")
        self.refresh_btn = Gtk.Button(label="Refresh")
        self.install_btn.connect("clicked", lambda *_: self.install_apk())
        self.refresh_btn.connect("clicked", lambda *_: self.refresh_apps())
        row.pack_start(self.install_btn, False, False, 0)
        row.pack_start(self.refresh_btn, False, False, 0)
        self.pack_start(row, False, False, 0)

        note = Gtk.Label(
            label=("Bright Android runs on x86_64. Applications with only ARM native code "
                   "will not run without additional translation libraries. Pure Java/Kotlin "
                   "apps work universally."),
            xalign=0, wrap=True)
        self.pack_start(note, False, False, 0)

        self.progress_label = Gtk.Label(label="", xalign=0)
        self.pack_start(self.progress_label, False, False, 0)

        self.apps_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        self.pack_start(self.apps_box, True, True, 0)
        self._set_message("Loading applications...")

    # --- list ---------------------------------------------------------

    def _set_message(self, text: str) -> None:
        self._clear_rows()
        self.apps_box.pack_start(Gtk.Label(label=text, xalign=0, wrap=True), False, False, 0)
        self.apps_box.show_all()

    def _clear_rows(self) -> None:
        for child in self.apps_box.get_children():
            self.apps_box.remove(child)

    def refresh_apps(self) -> None:
        result: dict = {}

        def load(progress_cb=None):
            result["data"] = self.list_fn()

        def done(success: bool, error: str) -> None:
            if not success:
                self._set_message(f"Error: {error}")
                return
            running, apps = result.get("data", (False, []))
            self.apply_app_list(running, apps)

        self.runner(load, done)

    def apply_app_list(self, running: bool, apps: list) -> None:
        if not running:
            self._set_message("Start Android to view installed applications.\n"
                              "Go to Android Home and press Start Android.")
            return
        if not apps:
            self._set_message("No Android applications installed.\n"
                              "Use 'Install APK...' to add applications.")
            return
        self._clear_rows()
        for app in apps:
            self.apps_box.pack_start(self._app_row(app), False, False, 0)
        self.apps_box.show_all()

    def _app_row(self, app: dict) -> "Gtk.Box":
        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        name = Gtk.Label(label=app["name"], xalign=0)
        package = Gtk.Label(label=app["package"], xalign=0)
        launch = Gtk.Button(label="Launch")
        uninstall = Gtk.Button(label="Uninstall")
        launch.connect("clicked", lambda *_: self.launch_app(app["package"]))
        uninstall.connect("clicked", lambda *_: self.uninstall_app(app["package"], app["name"]))
        row.pack_start(name, True, True, 0)
        row.pack_start(package, True, True, 0)
        row.pack_start(launch, False, False, 0)
        row.pack_start(uninstall, False, False, 0)
        return row

    # --- install ------------------------------------------------------

    def _set_busy(self, busy: bool, text: str = "") -> None:
        self._busy = busy
        self.install_btn.set_sensitive(not busy)
        self.refresh_btn.set_sensitive(not busy)
        self.progress_label.set_text(text)

    def install_apk(self) -> None:
        if self._busy:
            return
        path = self.ui.choose_apk()
        if not path:
            return
        compatible, message = self.inspect_apk(path)
        if compatible:
            if not self.ui.confirm("Install APK", message + "\n\nInstall this application?"):
                return
        else:
            if not self.ui.confirm("APK Compatibility Warning",
                                   message + "\n\nThis APK may not work on x86_64 Android. Install anyway?"):
                return

        if not self.running_fn():
            if not self.ui.confirm("Start Android",
                                   "Android runtime needs to be started before installing apps.\n"
                                   "Start it now?"):
                return
            self._set_busy(True, "Starting Android...")
            self.runner(lambda progress_cb=None: self.client.start_runtime(progress_cb=progress_cb),
                        lambda ok, err: self._after_start(ok, err, path))
            return
        self._do_install(path)

    def _after_start(self, ok: bool, err: str, path: str) -> None:
        if not ok:
            self._set_busy(False)
            self.ui.notify("Start Failed", f"Could not start Android: {err}", error=True)
            return
        self._do_install(path)

    def _do_install(self, path: str) -> None:
        name = Path(path).name
        self._set_busy(True, f"Installing {name}...")
        self.runner(lambda progress_cb=None: self.client.install_apk(path, progress_cb=progress_cb),
                    lambda ok, err: self._on_install_done(ok, err))

    def _on_install_done(self, success: bool, error: str) -> None:
        self._set_busy(False)
        if success:
            self.ui.notify("Success", "Application installed successfully.")
        else:
            self.ui.notify("Installation Failed", error, error=True)
        self.refresh_apps()

    # --- launch and uninstall -----------------------------------------

    def launch_app(self, package: str) -> None:
        try:
            self.client.launch_app(package)
        except Exception as exc:
            self.ui.notify("Launch Failed", str(exc), error=True)

    def uninstall_app(self, package: str, name: str) -> None:
        if not self.ui.confirm("Uninstall Application",
                               f"Are you sure you want to uninstall '{name}' ({package})?"):
            return
        try:
            self.client.uninstall_app(package)
            self.ui.notify("Uninstalled", f"{name} has been uninstalled.")
        except Exception as exc:
            self.ui.notify("Uninstall Failed", str(exc), error=True)
        self.refresh_apps()


class PlaceholderPage(Gtk.Box if GTK_AVAILABLE else object):
    """Stands in for a page not yet ported from the Qt app."""

    def __init__(self, title: str):
        if not GTK_AVAILABLE:
            raise RuntimeError("GTK3 is not available")
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        self.set_border_width(24)
        label = Gtk.Label(label=f"{title}: not yet ported to GTK. Use the current app for this page.",
                          xalign=0, wrap=True)
        self.pack_start(label, False, False, 0)


class BrightAndroidWindow(Gtk.Window if GTK_AVAILABLE else object):
    """Main window: a notebook with one tab per page."""

    PAGES = ("Home", "Applications", "Settings", "Compatibility")

    def __init__(self, client, status_fn: Callable[[], dict],
                 runner: Callable = run_in_background, ui=None,
                 list_fn: Callable = default_list_apps,
                 running_fn: Callable = default_running,
                 inspect_apk: Callable = default_inspect_apk):
        if not GTK_AVAILABLE:
            raise RuntimeError("GTK3 is not available")
        super().__init__(title=APP_NAME)
        self.set_default_size(900, 600)
        self.notebook = Gtk.Notebook()
        self.add(self.notebook)

        self.home = HomePage(client, status_fn, runner=runner)
        self.notebook.append_page(self.home, Gtk.Label(label="Home"))
        self.apps = ApplicationsPage(client, list_fn=list_fn, ui=ui or Ui(self),
                                     inspect_apk=inspect_apk, runner=runner,
                                     running_fn=running_fn)
        self.notebook.append_page(self.apps, Gtk.Label(label="Applications"))
        for title in self.PAGES[2:]:
            self.notebook.append_page(PlaceholderPage(title), Gtk.Label(label=title))

        self.connect("destroy", Gtk.main_quit)
        self.show_all()
        self.home.refresh_status()
        self.apps.refresh_apps()


def default_status() -> dict:
    """Status for the real device: runtime state and the compatibility summary."""
    from bright_android.core import waydroid_manager, compatibility
    compat = compatibility.run_full_check()
    runtime = waydroid_manager.get_status()
    return {
        "running": bool(runtime.get("running")),
        "initialized": bool(compat.get("packages", {}).get("waydroid_installed", True)),
        "detail": f"Session: {runtime.get('session', 'unknown')}",
    }


def main() -> None:
    if not GTK_AVAILABLE:
        raise SystemExit("GTK3 is not available on this system")
    from bright_android.core.service_client import ServiceClient
    client = ServiceClient()
    BrightAndroidWindow(client, default_status)
    Gtk.main()


if __name__ == "__main__":
    main()
