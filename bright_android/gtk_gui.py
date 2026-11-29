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
                 runner: Callable = run_in_background):
        if not GTK_AVAILABLE:
            raise RuntimeError("GTK3 is not available")
        super().__init__(title=APP_NAME)
        self.set_default_size(900, 600)
        self.notebook = Gtk.Notebook()
        self.add(self.notebook)

        self.home = HomePage(client, status_fn, runner=runner)
        self.notebook.append_page(self.home, Gtk.Label(label="Home"))
        for title in self.PAGES[1:]:
            self.notebook.append_page(PlaceholderPage(title), Gtk.Label(label=title))

        self.connect("destroy", Gtk.main_quit)
        self.show_all()
        self.home.refresh_status()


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
