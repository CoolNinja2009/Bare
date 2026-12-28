"""Between Python and C: options, call sites, and exceptions out of callbacks."""
import ctypes
import difflib
import sys
from collections import deque
from threading import get_ident

from . import _raw
from ._raw import lib

# ---- options ---------------------------------------------------------------------


def utf8(text: str) -> bytes:
    if isinstance(text, bytes):
        return text
    if not isinstance(text, str):
        raise TypeError(f"text expected, not {type(text).__name__}")
    try:
        return text.encode("utf-8", "surrogateescape")     # bytes that weren't UTF-8 go back as they came: os.fsdecode, Doc
    except UnicodeEncodeError:
        return text.encode("utf-8", "replace")


def color(value):
    if isinstance(value, _raw.BareColor):
        return value
    if not isinstance(value, (tuple, list)) or len(value) not in (3, 4):
        raise TypeError("a colour is bare.rgb(r, g, b), bare.hex(0x2878ff) or 3 or 4 numbers")
    if not all(isinstance(v, int) and 0 <= v <= 255 for v in value):
        raise TypeError("the parts of a colour are whole numbers from 0 to 255")
    return _raw.BareColor(*value) if len(value) == 4 else _raw.BareColor(*value, 255)


def _bool(value):
    if not isinstance(value, int):
        raise TypeError(f"True or False expected, not {type(value).__name__}")
    return bool(value)


def _struct(cls):
    def convert(value):
        if isinstance(value, cls):
            return value
        if isinstance(value, dict):
            return options(cls, value)
        if isinstance(value, (tuple, list)):
            return cls(*value)
        raise TypeError(f"{cls.__name__.removeprefix('Bare')}, a dict of its fields or a tuple expected, not {type(value).__name__}")
    return convert


def _pointer(cls):
    def convert(value):
        if isinstance(value, cls):
            return ctypes.pointer(value)      # it keeps `value` alive as long as the options are
        raise TypeError(f"bare.{cls.__name__.removeprefix('Bare')}(...) expected, not {type(value).__name__}")
    return convert


def _array(cls):
    return lambda value: value if isinstance(value, cls) else cls(*value)


def _as_it_is(value):
    return value


def _converter(ctype):
    if ctype is ctypes.c_char_p:
        return utf8
    if ctype is ctypes.c_bool:
        return _bool
    if ctype is _raw.BareColor:
        return color
    if isinstance(ctype, type) and issubclass(ctype, ctypes.Structure):
        return _struct(ctype)
    if isinstance(ctype, type) and issubclass(ctype, ctypes.Array):
        return _array(ctype)
    if hasattr(ctype, "contents") and issubclass(ctype._type_, ctypes.Structure):
        return _pointer(ctype._type_)
    return _as_it_is            # a number, which ctypes checks


_tables = {}


def options(cls, given: dict):
    """A struct of bare.h from keyword arguments. What isn't given, or is None, stays 0: Bare's default."""
    table = _tables.get(cls)
    if table is None:
        table = _tables[cls] = {name: _converter(ctype) for name, ctype in cls._fields_}
    out = cls()
    for name, value in given.items():
        if value is None:
            continue
        convert = table.get(name)
        if convert is None:
            close = difflib.get_close_matches(name, table, 1)
            raise TypeError(f"{cls.__name__.removeprefix('Bare')} has no option '{name}'" + (f"; did you mean '{close[0]}'?" if close else ""))
        try:
            setattr(out, name, convert(value))
        except TypeError as e:
            raise TypeError(f"{name}: {e}") from None
    return out


# ---- call sites ------------------------------------------------------------------

_files = {}          # Bare tells call sites apart by the address of the file's name, so each file has one string, kept for good
_owner = None        # the thread of the window


_run = 0             # counts the calls of quit(), which frees all images and sounds
_waiting = deque()   # what another thread let go of


def begin() -> None:
    """The thread that calls this is the window's from now on."""
    global _owner
    _owner = get_ident()


def end() -> None:
    global _owner, _run
    _run += 1            # first: images that a thread let go of during bare_quit are freed already
    release_waiting()
    _owner = None
    _raised.clear()


def need_window() -> None:
    """For what loads into the window: without one C only says no, and the file would get the blame."""
    if _owner is None:
        raise RuntimeError("open the window first: bare.window(width, height, title)")
    check_thread()


def run_number() -> int:
    return _run


def release(function, handle, run=None) -> None:
    """Frees something of C: now, or in the next frame if this is another thread, as Python may collect an object on any.
    `run`: what quit() has freed already is left alone."""
    if run is not None and run != _run:
        return
    if _owner is None or get_ident() == _owner:
        function(handle)
    else:
        _waiting.append((function, handle, run))


def release_waiting() -> None:
    while _waiting:
        release(*_waiting.popleft())


def check_thread() -> None:
    if _owner is not None and get_ident() != _owner:
        raise RuntimeError("Bare was called from another thread than the one that opened the window. Only bare.wake() can be: "
                           "give the data to the window's thread and wake it")


def site(depth: int):
    """The file and line of the caller, `depth` functions up from the function that asks."""
    if _owner is not None and get_ident() != _owner:
        check_thread()
    frame = sys._getframe(depth + 1)
    name = frame.f_code.co_filename
    file = _files.get(name)
    if file is None:
        file = _files[name] = ctypes.c_char_p(utf8(name))
    return file, frame.f_lineno


# ---- callbacks -------------------------------------------------------------------

_raised = []


def callback(ctype, function, failed=0):
    """`function` for C. An exception can't cross C: it is kept for check(), and C gets `failed`."""
    def call(*args):
        try:
            return function(*args)
        except BaseException as e:
            _raised.append(e)
            return failed
    return ctype(call)


def check() -> None:
    """After each call that can have run a callback: raises what the first one raised."""
    if _raised:
        first = _raised[0]
        _raised.clear()
        raise first
