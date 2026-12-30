"""Windows, the loop, themes, and what the user does."""
from __future__ import annotations

import ctypes
import functools
import signal
import socket
import threading
from ctypes import byref
from typing import TYPE_CHECKING, Callable

from . import _call, _raw
from ._call import callback, check, check_thread, color, options, site, utf8
from ._raw import BareBlurBox, BareContrast, BareMonitor, BareRect, BareTheme, BareVec2, lib
from .doc import decode

if TYPE_CHECKING:
    from typing_extensions import Unpack

    from ._options import FocusRingOptions, TextStyleOptions, WindowOptionsOptions, WindowOptionsRest

__all__ = ["window", "window_early", "window_start", "prepare", "frame", "run", "frame_inside", "quit", "quit_loop", "window_new", "use",
           "window_free", "window_open", "window_show", "window_shown", "window_focus", "window_focused", "window_resize",
           "window_anchor", "window_place", "window_rect", "window_click_through", "window_native", "window_minimize",
           "window_maximize", "window_maximized", "window_set_size", "window_close", "window_cpu", "window_cpu_on",
           "window_low_power", "window_guard_close", "window_close_asked", "window_frames", "window_backdrop", "window_backdrop_mode",
           "window_blur", "window_size", "background", "title", "pixel_scale", "continuous", "wake", "wake_in", "every", "time", "dt",
           "monitors", "monitors_changed", "theme", "set_theme", "theme_dark", "theme_light", "mouse", "wheel", "mouse_back",
           "mouse_forward", "key_down", "key_pressed", "clipboard", "set_clipboard", "file_dialog", "file_chosen",
           "file_dropped", "files_over", "text_width", "announce", "a11y_value", "system_contrast", "set_focus_ring",
           "set_corner_limit"]

_kept = {}        # callbacks that C holds until quit()


def _window_thread(function):
    """For calls that touch the window: another thread gets an exception, not a crash."""
    @functools.wraps(function)
    def call(*args, **kwargs):
        check_thread()
        return function(*args, **kwargs)
    return call


# ---- opening, and the loop -------------------------------------------------------


def window(width: int, height: int, title: str, **o: Unpack[WindowOptionsRest]) -> bool:
    """Opens the window. Options: min_width, frameless, transparent, maximized, topmost, ..."""
    made = options(_raw.BareWindowOptions, {**o, "width": width, "height": height, "title": title})
    _call.begin()
    return lib.bare_window_with_(byref(made))


def window_early(width: int, height: int, title: str, **o: Unpack[WindowOptionsRest]) -> bool:
    """Opens the window before the rest of the program is ready; window() with the same options follows."""
    made = options(_raw.BareWindowOptions, {**o, "width": width, "height": height, "title": title})
    _call.begin()
    return lib.bare_window_early_(byref(made))


@_window_thread
def window_start() -> None:
    """Shows a window that was opened with prepared=True in its next frame."""
    lib.bare_window_start()


@_window_thread
def prepare() -> None:
    """Starts what takes long in opening a window, before window()."""
    lib.bare_prepare()


@_window_thread
def frame() -> bool:
    """while bare.frame(): the UI. False when the window is closed. It sleeps while nothing happens."""
    _listen_for_ctrl_c()
    _call.release_waiting()
    more = lib.bare_frame()
    check()
    return more


@_window_thread
def run(function: Callable[[], None]) -> None:
    """Calls `function` for each frame until the window closes. Unlike the loop with frame() it also draws while the window
    is being resized on Windows."""
    inside, interrupted = False, []

    def step(user):
        nonlocal inside
        try:
            inside = True
            _call.release_waiting()
            function()
            inside = False
        except BaseException:
            inside = False
            lib.bare_quit_loop()
            raise

    # Python would call the handler at the first step of the callback, before its `try`, where ctypes drops what it raises, such as
    # KeyboardInterrupt. So outside of `function` that ends the loop, and is raised after it.
    def interrupt(number, where):
        if inside:
            return before(number, where)
        try:
            before(number, where)
        except BaseException as e:
            interrupted.append(e)
            lib.bare_quit_loop()

    _listen_for_ctrl_c()
    main = threading.current_thread() is threading.main_thread()
    before = signal.getsignal(signal.SIGINT) if main else None
    made = callback(_raw.bare_run_frame, step, None)
    if callable(before):
        signal.signal(signal.SIGINT, interrupt)
    try:
        lib.bare_run(made, None)
    finally:
        if callable(before) and signal.getsignal(signal.SIGINT) is interrupt:      # else the app has set another since
            signal.signal(signal.SIGINT, before)
    check()
    if interrupted:
        raise interrupted[0]


@_window_thread
def frame_inside(function: Callable[[], None]) -> None:
    """One more frame from inside a loop that the system runs on this thread, such as a drag to another program."""
    made = callback(_raw.bare_frame_inside_frame, lambda user: function(), None)
    lib.bare_frame_inside(made, None)
    check()


@_window_thread
def quit() -> None:
    """Closes the windows and frees everything but documents."""
    _stop_listening()
    _call.release_waiting()
    lib.bare_quit()
    _kept.clear()
    _call.end()


@_window_thread
def quit_loop() -> None:
    """frame() gives False from the next call on."""
    lib.bare_quit_loop()


# Ctrl+C: Python only marks it, and raises KeyboardInterrupt when C returns, which an idle bare_frame doesn't. Python can write
# to a socket at once, though; a thread waits for that and wakes the app. It costs nothing while nothing happens.
_ears = None


def _listen_for_ctrl_c():
    global _ears
    if _ears is not None:
        return
    _ears = ()
    if threading.current_thread() is not threading.main_thread():
        return
    ours, pythons = socket.socketpair()
    pythons.setblocking(False)
    before = signal.set_wakeup_fd(pythons.fileno(), warn_on_full_buffer=False)
    if before != -1:                       # asyncio, say, has it: theirs stays
        signal.set_wakeup_fd(before)
        ours.close(), pythons.close()
        return

    def wait():
        while ours.recv(64):
            lib.bare_wake()
        ours.close()
    threading.Thread(target=wait, name="bare Ctrl+C", daemon=True).start()
    _ears = (pythons,)


def _stop_listening():
    global _ears
    if _ears:
        now = signal.set_wakeup_fd(-1) if threading.current_thread() is threading.main_thread() else -1
        if now not in (-1, _ears[0].fileno()):
            signal.set_wakeup_fd(now)      # somebody took it over since
        _ears[0].close()
    _ears = None


# ---- more windows ----------------------------------------------------------------


def window_new(**o: Unpack[WindowOptionsOptions]) -> int:
    """Another window: if bare.use(w): its UI, after the main window's. RuntimeError if it can't be made."""
    check_thread()
    made = options(_raw.BareWindowOptions, o)
    _call.begin()
    w = lib.bare_window_new_(byref(made))
    if not w:
        raise RuntimeError("the window could not be made")
    return w


@_window_thread
def use(w: int) -> bool:
    """From here on calls go to this window. False when it is hidden, closed or has nothing new to show."""
    return lib.bare_use(w)


@_window_thread
def window_free(w: int) -> None:
    """Closes it for good."""
    lib.bare_window_free(w)


@_window_thread
def window_open(w: int) -> bool:
    return lib.bare_window_open(w)


@_window_thread
def window_show(w: int, on: bool = True) -> None:
    lib.bare_window_show(w, on)


@_window_thread
def window_shown(w: int) -> bool:
    return lib.bare_window_shown(w)


@_window_thread
def window_focus(w: int) -> None:
    lib.bare_window_focus(w)


@_window_thread
def window_focused(w: int) -> bool:
    return lib.bare_window_focused(w)


@_window_thread
def window_resize(w: int, width: float, height: float) -> None:
    lib.bare_window_resize(w, width, height)


@_window_thread
def window_anchor(w: int, monitor: int, anchor: int, x: float = 0, y: float = 0) -> None:
    lib.bare_window_anchor(w, monitor, anchor, x, y)


@_window_thread
def window_place(w: int, x: float, y: float, width: float, height: float) -> None:
    lib.bare_window_place(w, BareRect(x, y, width, height))


@_window_thread
def window_rect(w: int) -> BareRect:
    return lib.bare_window_rect(w)


@_window_thread
def window_click_through(w: int, on: bool) -> None:
    lib.bare_window_click_through(w, on)


@_window_thread
def window_native(w: int) -> int | None:
    """Windows: the HWND. None elsewhere."""
    return lib.bare_window_native(w)


# ---- the current window ----------------------------------------------------------


@_window_thread
def window_minimize() -> None:
    lib.bare_window_minimize()


@_window_thread
def window_maximize() -> None:
    """Between maximised and restored."""
    lib.bare_window_maximize()


@_window_thread
def window_maximized() -> bool:
    return lib.bare_window_maximized()


@_window_thread
def window_set_size(width: int, height: int, maximized: bool = False) -> None:
    lib.bare_window_set_size(width, height, maximized)


@_window_thread
def window_close() -> None:
    """As the close button."""
    lib.bare_window_close()


@_window_thread
def window_cpu(on: bool) -> None:
    """The CPU draws the window, and the GPU is let go. Windows only."""
    lib.bare_window_cpu(on)


@_window_thread
def window_cpu_on() -> bool:
    return lib.bare_window_cpu_on()


@_window_thread
def window_low_power(on: bool) -> None:
    """With two GPUs, draw on the one that saves power. Before prepare() and the first window."""
    lib.bare_window_low_power(on)


@_window_thread
def window_guard_close(on: bool) -> None:
    """The close button only makes window_close_asked() True, for "Save changes?"."""
    lib.bare_window_guard_close(on)


@_window_thread
def window_close_asked() -> bool:
    return lib.bare_window_close_asked()


@_window_thread
def window_frames(function: Callable[[bytes, int, int, int, bool], None] | None) -> bool:
    """Gives every frame that the current window draws to function(pixels, width, height, pitch, bgra). None ends it."""
    def got(user, pixels, width, height, pitch, bgra):
        function(ctypes.string_at(pixels, height * pitch), width, height, pitch, bgra)
    made = callback(_raw.BareFrameFn, got, None) if function else _raw.BareFrameFn()
    done = lib.bare_window_frames(made, None)
    _kept.setdefault("frames", []).append(made)       # one for each window that asked
    return done


@_window_thread
def window_backdrop() -> int:
    """An image of the desktop behind the window; 0 until there is one."""
    return lib.bare_window_backdrop()


@_window_thread
def window_backdrop_mode(mode: int, refresh_seconds: float = 0) -> None:
    lib.bare_window_backdrop_mode(mode, refresh_seconds)


@_window_thread
def window_blur(boxes: list[dict]) -> bool:
    """Blurs the desktop behind these boxes: dicts of rect, radius, opacity and id."""
    made = (BareBlurBox * len(boxes))(*(options(BareBlurBox, b) for b in boxes))
    return lib.bare_window_blur(made, len(boxes))


@_window_thread
def window_size() -> BareVec2:
    return lib.bare_window_size()


@_window_thread
def background(c) -> None:
    lib.bare_background(color(c))


@_window_thread
def title(text: str) -> None:
    lib.bare_title(utf8(text))


@_window_thread
def pixel_scale() -> float:
    """Physical pixels for a logical one."""
    return lib.bare_pixel_scale()


@_window_thread
def continuous(on: bool) -> None:
    """Draws without a pause, also when nothing happens."""
    lib.bare_continuous(on)


def wake() -> None:
    """Asks for a frame. The one call that another thread may make."""
    lib.bare_wake()


@_window_thread
def wake_in(seconds: float) -> None:
    lib.bare_wake_in(seconds)


def every(seconds: float) -> bool:          # no @_window_thread: site() counts functions, and checks the thread itself
    """if bare.every(1): count += 1

    True once every `seconds`, and the app wakes for it. Call it in every frame: a frame without the call starts it over. In a loop,
    give each row a container with an id, so that each has its own timer."""
    return lib.bare_every_(seconds, *site(1))


@_window_thread
def time() -> float:
    """Seconds since window()."""
    return lib.bare_time()


@_window_thread
def dt() -> float:
    """Seconds since the last frame."""
    return lib.bare_dt()


@_window_thread
def monitors() -> list[BareMonitor]:
    room = (BareMonitor * 32)()
    return list(room[:lib.bare_monitors(room, 32)])


@_window_thread
def monitors_changed() -> bool:
    return lib.bare_monitors_changed()


# ---- themes ----------------------------------------------------------------------


@_window_thread
def theme() -> BareTheme:
    """The current theme: bare.theme().card is a style, .accent a colour. To change one, change a copy: theme_dark()."""
    return lib.bare_theme().contents


@_window_thread
def set_theme(theme: BareTheme) -> None:
    if not isinstance(theme, BareTheme):
        raise TypeError("set_theme() takes what theme_dark(), theme_light() or theme() gave")
    lib.bare_set_theme(byref(theme))
    _kept["theme"] = theme, dict(theme._objects or {})      # C copies the theme, not the styles that its styles point to


@_window_thread
def theme_dark() -> BareTheme:
    """A copy that you can change."""
    return BareTheme.from_buffer_copy(lib.bare_theme_dark().contents)


@_window_thread
def theme_light() -> BareTheme:
    """A copy that you can change."""
    return BareTheme.from_buffer_copy(lib.bare_theme_light().contents)


# ---- the user --------------------------------------------------------------------


@_window_thread
def mouse() -> BareVec2:
    return lib.bare_mouse()


@_window_thread
def wheel() -> BareVec2:
    return lib.bare_wheel()


@_window_thread
def mouse_back() -> bool:
    return lib.bare_mouse_back()


@_window_thread
def mouse_forward() -> bool:
    return lib.bare_mouse_forward()


@_window_thread
def key_down(key: int) -> bool:
    """bare.KEY_A is held now."""
    return lib.bare_key_down(key)


@_window_thread
def key_pressed(key: int) -> bool:
    """It went down in this frame, or repeats."""
    return lib.bare_key_pressed(key)


@_window_thread
def clipboard() -> str:
    return decode(lib.bare_clipboard() or b"")


@_window_thread
def set_clipboard(text: str) -> None:
    lib.bare_set_clipboard(utf8(text))


@_window_thread
def file_dialog(id: int, kind: int, filters: str | None = None, path=None) -> None:
    """Opens the system's dialog: bare.FILE_OPEN, FILE_SAVE or FILE_FOLDER. The answer comes from file_chosen(id).
    filters: "Pictures:png;jpg|Text:txt"."""
    lib.bare_file_dialog(id, kind, None if filters is None else utf8(filters), None if path is None else utf8(str(path)))


@_window_thread
def file_chosen(id: int) -> str | None:
    """The path, for one frame; "" when the user cancelled; None when there is no answer."""
    path = lib.bare_file_chosen(id)
    return None if path is None else decode(path)


@_window_thread
def file_dropped() -> str | None:
    """The path of a file dropped on the window, for one frame."""
    path = lib.bare_file_dropped()
    return None if path is None else decode(path)


@_window_thread
def files_over() -> bool:
    """Files are being dragged over the window."""
    return lib.bare_files_over()


@_window_thread
def text_width(string: str, **o: Unpack[TextStyleOptions]) -> float:
    return lib.bare_text_width(utf8(string), byref(options(_raw.BareTextStyle, o)))


# ---- accessibility ---------------------------------------------------------------


@_window_thread
def announce(text: str, interrupt: bool = False) -> None:
    """Says something to a screen reader."""
    lib.bare_announce(utf8(text), interrupt)


@_window_thread
def a11y_value(id: int = 0) -> float | None:
    """What a screen reader set the slider `id` to in this frame (0: the open element)."""
    v = ctypes.c_float()
    return v.value if lib.bare_a11y_value(id, byref(v)) else None


@_window_thread
def system_contrast() -> BareContrast:
    """The system's high contrast: .on and its colours."""
    out = BareContrast()
    lib.bare_system_contrast(byref(out))
    return out


@_window_thread
def set_focus_ring(**o: Unpack[FocusRingOptions]) -> None:
    lib.bare_set_focus_ring(options(_raw.BareFocusRing, o))


@_window_thread
def set_corner_limit(radius: float) -> None:
    lib.bare_set_corner_limit(radius)


@_window_thread
def set_middle_scroll(on: bool) -> None:
    lib.bare_set_middle_scroll(on)
