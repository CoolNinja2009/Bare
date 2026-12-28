"""The window, the loop, and what the user does."""
from . import _call
from ._call import check_thread, utf8
from ._raw import lib

__all__ = ["window", "frame", "quit"]


def window(width: int, height: int, title: str) -> bool:
    _call.own_thread()
    return lib.bare_window(width, height, utf8(title))


def frame() -> bool:
    check_thread()
    more = lib.bare_frame()
    _call.check()
    return more


def quit() -> None:
    check_thread()
    lib.bare_quit()
    _call.no_thread()
