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

    def show_text(self, title: str, text: str) -> None:
        dialog = Gtk.Dialog(title=title, transient_for=self.parent, modal=True)
        dialog.add_button("Close", Gtk.ResponseType.CLOSE)
        view = Gtk.TextView(editable=False, cursor_visible=False, monospace=True)
        view.get_buffer().set_text(text)
        scroller = Gtk.ScrolledWindow()
        scroller.set_min_content_width(600)
        scroller.set_min_content_height(400)
        scroller.add(view)
        dialog.get_content_area().pack_start(scroller, True, True, 0)
        dialog.show_all()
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


def build_report_text(report: dict) -> str:
    """Turn a compatibility report into the text the Compatibility page shows.

    Pure function (no GTK), so the report wording is testable on any host.
    """
    hw = report.get("hardware_readiness", {})
    lines = ["=== Bright Android Hardware Readiness Report ===", ""]
    icon = {"supported": "OK", "supported_with_limitations": "WARN",
            "unsupported": "NO"}.get(hw.get("status", ""), "?")
    lines.append(f"Overall status: [{icon}] {hw.get('summary', 'Unknown')}")
    lines.append("")

    if hw.get("blockers"):
        lines.append("--- Blocking Issues ---")
        lines += [f"  [NO] {b}" for b in hw["blockers"]]
        lines.append("")
    if hw.get("warnings"):
        lines.append("--- Limitations / Warnings ---")
        lines += [f"  [WARN] {w}" for w in hw["warnings"]]
        lines.append("")
    if hw.get("recommendations"):
        lines.append("--- Recommendations ---")
        lines += [f"  - {r}" for r in hw["recommendations"]]
        lines.append("")

    lines.append(f"Can install runtime: {'YES' if report.get('can_install') else 'NO'}")
    lines.append(f"Can run apps now:    {'YES' if report.get('can_run') else 'NO'}")
    lines.append("")

    cpu = report.get("cpu", {})
    lines.append("--- CPU & Architecture ---")
    lines.append(f"  Architecture: {cpu.get('arch', '?')} "
                 f"({'ok' if cpu.get('compatible') else 'not compatible'}; x86_64 required)")
    lines.append(f"  CPU cores: {cpu.get('cores', '?')}")
    if cpu.get("model"):
        lines.append(f"  Model: {cpu['model']}")
    lines.append("")

    binder = report.get("binder", {})
    memfd = report.get("memfd", {})
    lines.append("--- Kernel & Memory ---")
    lines.append(f"  Binder: {'available' if binder.get('binder_available') else 'not available'}")
    if binder.get("module_needs_loading"):
        lines.append("    Module needs loading: pkexec modprobe binder_linux")
    lines += [f"    {d}" for d in binder.get("details", [])]
    lines.append(f"  memfd: {'available' if memfd.get('memfd_available') else 'missing'}")
    lines += [f"    {d}" for d in memfd.get("details", [])]
    lines.append("")

    wayland = report.get("wayland", {})
    gfx = report.get("graphics", {})
    lines.append("--- Session & Graphics ---")
    lines.append(f"  Wayland session: {'running' if wayland.get('wayland_available') else 'not detected'}")
    lines += [f"    {d}" for d in wayland.get("details", [])]
    lines.append(f"  GPU: {gfx.get('renderer', 'unknown')}")
    lines.append(f"  Vendor: {gfx.get('vendor', 'unknown')}")
    lines.append(f"  OpenGL: {gfx.get('gl_version', 'unknown')}")
    if gfx.get("software_rendering"):
        lines.append("  Warning: software rendering detected (very slow)")
    lines += [f"    {d}" for d in gfx.get("details", [])]
    lines.append("")

    ram = report.get("ram", {})
    swap = report.get("swap", {})
    lines.append("--- Memory ---")
    lines.append(f"  RAM total: {ram.get('total_mb', 0)} MB  (available: {ram.get('available_mb', 0)} MB)")
    lines += [f"    {d}" for d in ram.get("details", [])]
    if not swap.get("swap_available"):
        lines.append(f"  Swap: {swap.get('swap_total_mb', 0)} MB (none configured)")
    else:
        lines.append(f"  Swap: {swap.get('swap_total_mb', 0)} MB ({swap.get('swap_free_mb', 0)} MB free)")
    lines += [f"    {d}" for d in swap.get("details", [])]
    lines.append("")

    disk = report.get("disk", {})
    lines.append("--- Storage ---")
    lines.append(f"  Free space: {disk.get('available_gb', 0):.1f} GB of {disk.get('total_gb', 0):.1f} GB")
    lines += [f"    {d}" for d in disk.get("details", [])]
    lines.append("")

    pkgs = report.get("packages", {})
    init = report.get("initialized", {})
    lines.append("--- Runtime Status ---")
    if pkgs.get("waydroid_installed"):
        lines.append(f"  Waydroid installed: yes {pkgs.get('waydroid_version', '')}".rstrip())
    else:
        lines.append("  Waydroid installed: no (install: sudo apt install waydroid)")
    lines.append(f"  Android image: {'initialized' if init.get('initialized') else 'not initialized'}")
    lines += [f"    {d}" for d in init.get("details", [])]
    lines.append(f"  Running now: {'YES' if report.get('running') else 'NO'}")
    return "\n".join(lines)


def default_run_check() -> dict:
    from bright_android.core import compatibility
    return compatibility.run_full_check()


class CompatibilityPage(Gtk.Box if GTK_AVAILABLE else object):
    """Compatibility report (port of CompatibilityPage). The text is built by build_report_text."""

    def __init__(self, check_fn: Callable[[], dict] = default_run_check,
                 runner: Callable = run_in_background):
        if not GTK_AVAILABLE:
            raise RuntimeError("GTK3 is not available")
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        self.set_border_width(24)
        self.check_fn = check_fn
        self.runner = runner

        title = Gtk.Label(label="Compatibility Check", xalign=0)
        self.pack_start(title, False, False, 0)

        self.buffer = Gtk.TextBuffer()
        view = Gtk.TextView(buffer=self.buffer, editable=False, cursor_visible=False,
                            monospace=True, wrap_mode=Gtk.WrapMode.WORD)
        scroller = Gtk.ScrolledWindow()
        scroller.add(view)
        self.pack_start(scroller, True, True, 0)

        self.recheck_btn = Gtk.Button(label="Re-check")
        self.recheck_btn.connect("clicked", lambda *_: self.run_check())
        self.pack_start(self.recheck_btn, False, False, 0)

    def run_check(self) -> None:
        result: dict = {}

        def load(progress_cb=None):
            result["report"] = self.check_fn()

        def done(success: bool, error: str) -> None:
            if success:
                self.show_text(build_report_text(result.get("report", {})))
            else:
                self.show_text(f"Compatibility check failed: {error}")

        self.runner(load, done)

    def show_text(self, text: str) -> None:
        self.buffer.set_text(text)


SETTING_GROUPS = [
    ("Startup", [
        ("runtime", "auto_start", "Start Android automatically on login", False),
        ("runtime", "start_on_demand", "Start Android when an app is launched", True),
    ]),
    ("Desktop Integration", [
        ("integration", "clipboard_share", "Share clipboard between desktop and Android", True),
        ("integration", "notification_forward", "Forward Android notifications to desktop", True),
        ("integration", "app_integration", "Show Android apps in launcher", True),
        ("appearance", "freeform_windows", "Freeform window mode (multi-window apps)", True),
    ]),
    ("Shared Folders", [
        ("storage", "shared_downloads", "Downloads", True),
        ("storage", "shared_documents", "Documents", False),
        ("storage", "shared_pictures", "Pictures", False),
    ]),
    ("Developer Options", [
        ("developer", "adb_enabled", "Enable ADB debugging (port 5555)", False),
        ("developer", "show_logs", "Show runtime logs", False),
        ("developer", "nogpu_mode", "Disable GPU acceleration (software rendering)", False),
    ]),
]


def compute_changes(wanted: dict, current_value) -> list:
    """Return (name, value) for settings whose checkbox differs from the stored value.

    wanted maps (section, key) to the checkbox state. current_value(section, key)
    returns the stored value or None. Only changed values are sent, so the service
    authorizes and writes just what the user changed.
    """
    changes = []
    for (section, key), want in wanted.items():
        current = current_value(section, key)
        if current is None or (str(current).lower() == "true") != bool(want):
            changes.append((f"{section}/{key}", bool(want)))
    return changes


def default_config():
    from bright_android.core import config
    return config


class SettingsPage(Gtk.Box if GTK_AVAILABLE else object):
    """Startup, integration, storage, developer options and maintenance (port of SettingsPage)."""

    def __init__(self, client, config=None, ui=None, runner: Callable = run_in_background,
                 running_fn: Callable = default_running,
                 logs_fn: Callable = lambda lines: ""):
        if not GTK_AVAILABLE:
            raise RuntimeError("GTK3 is not available")
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        self.set_border_width(24)
        self.client = client
        self.config = config or default_config()
        self.ui = ui or Ui()
        self.runner = runner
        self.running_fn = running_fn
        self.logs_fn = logs_fn
        self.checks: dict = {}
        self._busy = False

        self.pack_start(Gtk.Label(label="Android Settings", xalign=0), False, False, 0)

        scroller = Gtk.ScrolledWindow()
        content = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        for group_title, items in SETTING_GROUPS:
            frame = Gtk.Frame(label=group_title)
            box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
            box.set_border_width(8)
            for section, key, label, _default in items:
                check = Gtk.CheckButton(label=label)
                self.checks[(section, key)] = check
                box.pack_start(check, False, False, 0)
            frame.add(box)
            content.pack_start(frame, False, False, 0)
        scroller.add(content)
        self.pack_start(scroller, True, True, 0)

        maintenance = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        self.logs_btn = Gtk.Button(label="View Runtime Logs")
        self.restart_btn = Gtk.Button(label="Restart Android Runtime")
        self.remove_btn = Gtk.Button(label="Remove Android Data")
        self.uninstall_btn = Gtk.Button(label="Uninstall Android Runtime")
        self.logs_btn.connect("clicked", lambda *_: self.show_logs())
        self.restart_btn.connect("clicked", lambda *_: self.restart_runtime())
        self.remove_btn.connect("clicked", lambda *_: self.remove_data())
        self.uninstall_btn.connect("clicked", lambda *_: self.uninstall_runtime())
        for button in (self.logs_btn, self.restart_btn, self.remove_btn, self.uninstall_btn):
            maintenance.pack_start(button, False, False, 0)
        self.pack_start(maintenance, False, False, 0)

        self.save_btn = Gtk.Button(label="Save Settings")
        self.save_btn.connect("clicked", lambda *_: self.save_settings())
        self.pack_start(self.save_btn, False, False, 0)

        self.load_settings()

    # --- load and save ------------------------------------------------

    def load_settings(self) -> None:
        for section, key, _label, default in (item for _t, items in SETTING_GROUPS for item in items):
            self.checks[(section, key)].set_active(
                self.config.get_bool(section, key, default))

    def _set_busy(self, busy: bool) -> None:
        self._busy = busy
        self.save_btn.set_sensitive(not busy)
        self.restart_btn.set_sensitive(not busy)

    def save_settings(self) -> None:
        if self._busy:
            return
        wanted = {key: check.get_active() for key, check in self.checks.items()}
        changes = compute_changes(wanted, self.config.get_value)
        if not changes:
            self.ui.notify("Settings Saved", "No changes to save.")
            return
        self._set_busy(True)
        self.runner(lambda progress_cb=None: self.client.set_configs(changes),
                    self._on_settings_saved)

    def _on_settings_saved(self, success: bool, error: str) -> None:
        self._set_busy(False)
        if success:
            self.ui.notify("Settings Saved", "Android settings have been saved.")
        else:
            self.ui.notify("Settings Not Saved", error, error=True)

    # --- maintenance --------------------------------------------------

    def restart_runtime(self) -> None:
        if self._busy:
            return
        if not self.ui.confirm("Restart Android", "Restart the Android runtime?"):
            return

        def restart(progress_cb=None):
            if self.running_fn():  # read-only check
                self.client.stop_runtime()
            self.client.start_runtime()

        self._set_busy(True)
        self.runner(restart, self._on_restart_done)

    def _on_restart_done(self, success: bool, error: str) -> None:
        self._set_busy(False)
        if success:
            self.ui.notify("Restarted", "Android runtime restarted.")
        else:
            self.ui.notify("Restart Failed", error, error=True)

    def remove_data(self) -> None:
        if not self.ui.confirm("Remove Android Data",
                               "This will delete ALL Android application data, including installed "
                               "apps, photos, and settings inside Android.\n\n"
                               "This action CANNOT be undone. Are you sure?"):
            return
        if not self.ui.confirm("Confirm Deletion",
                               "Type ERASE to confirm deletion of all Android data."):
            return
        self.ui.notify("Not Implemented",
                       "Data reset requires administrator privileges.\n"
                       "Run: pkexec waydroid session stop && pkexec rm -rf /var/lib/waydroid/data")

    def uninstall_runtime(self) -> None:
        if self.ui.confirm("Uninstall Android Runtime",
                           "This will remove the Android runtime and all associated data.\n\n"
                           "Do you want to continue?"):
            self.ui.notify("Uninstall", "Use your package manager to remove waydroid:\n"
                                        "sudo apt remove waydroid")

    def show_logs(self) -> None:
        logs = self.logs_fn(200)
        self.ui.show_text("Android Runtime Logs",
                          logs if logs else "No logs available (is Android running?)")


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
                 inspect_apk: Callable = default_inspect_apk,
                 compat_check_fn: Callable = default_run_check,
                 config=None, logs_fn: Callable = lambda lines: ""):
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
        self.settings = SettingsPage(client, config=config, ui=ui or Ui(self), runner=runner,
                                     running_fn=running_fn, logs_fn=logs_fn)
        self.notebook.append_page(self.settings, Gtk.Label(label="Settings"))
        self.compat = CompatibilityPage(check_fn=compat_check_fn, runner=runner)
        self.notebook.append_page(self.compat, Gtk.Label(label="Compatibility"))

        self.connect("destroy", Gtk.main_quit)
        self.show_all()
        self.home.refresh_status()
        self.apps.refresh_apps()
        self.compat.run_check()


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
