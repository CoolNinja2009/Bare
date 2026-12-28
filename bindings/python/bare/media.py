"""Fonts, images, sounds and video."""
from __future__ import annotations

import array
import ctypes
import os
import weakref
from ctypes import byref, c_float, c_int
from typing import TYPE_CHECKING, NamedTuple

from . import _call, _raw
from ._call import check_thread, options, release, utf8
from ._raw import BareVideoInfo, lib

if TYPE_CHECKING:
    from typing_extensions import Unpack

    from ._options import PictureOptionsOptions, TextureOptions

__all__ = ["font_load", "font_from_memory", "font_later", "font_add_face", "font_set_default", "font_add_fallback", "Image",
           "picture", "picture_failed", "image_decode", "text_pixels", "TextPixels", "Sound", "Video"]


def _path(path) -> bytes:
    return utf8(os.fsdecode(path))


def _read(path) -> bytes:
    with open(path, "rb") as f:
        return f.read()


def _bytes(data) -> bytes:
    """bytes, bytearray, array, numpy: anything that has its numbers in one piece"""
    return data if isinstance(data, bytes) else memoryview(data).tobytes()


class _Handle:
    """Something of Bare's that goes with the last use of this object, with close(), or with quit()."""
    _kind = ""

    def _hold(self, handle, free):
        self._handle = handle
        self._run = _call.run_number()
        self._free = weakref.finalize(self, release, free, handle, self._run)
        self._free.atexit = False           # the system takes it all back, and the window may be gone

    @property
    def handle(self) -> int:
        """Bare's number for it, for the calls of bare.lib."""
        if not self._free.alive or self._run != _call.run_number():
            raise ValueError(f"this {self._kind} is closed")
        check_thread()
        return self._handle

    def __index__(self) -> int:         # for image=
        return self.handle

    def close(self) -> None:
        self._free()

    def __enter__(self):
        return self

    def __exit__(self, *exception) -> None:
        self.close()


# ---- fonts: they stay until quit() -----------------------------------------------

_font_data = []       # Bare reads from it as long as the font is there


def font_load(path) -> int:
    """A TTF or OTF file, for font=. OSError if it can't be opened, ValueError if it is no font."""
    return font_from_memory(_read(path))


def font_from_memory(data) -> int:
    check_thread()
    data = _bytes(data)
    font = lib.bare_font_from_memory(data, len(data))
    if not font:
        raise ValueError("this is no font that Bare can read")
    _font_data.append(data)
    return font


def font_later(path) -> int:
    """A font whose file is read when it is first needed."""
    check_thread()
    return lib.bare_font_later(_path(path))


def font_add_face(family: int, face: int, weight: int, italic: bool = False) -> None:
    """Makes `face` the bold, italic, ... of `family`."""
    check_thread()
    lib.bare_font_add_face(family, face, weight, italic)


def font_set_default(font: int) -> None:
    check_thread()
    lib.bare_font_set_default(font)


def font_add_fallback(font: int) -> None:
    """For characters that a text's own font doesn't have."""
    check_thread()
    lib.bare_font_add_fallback(font)


# ---- images ----------------------------------------------------------------------


class Image(_Handle):
    """photo = bare.Image.load("a.png"), then bare.box(width=200, height=100, image=photo). Keep it while it is shown."""
    _kind = "image"

    def __init__(self, handle: int):
        """Takes over an image that a call of bare.raw made. Else use load(), from_pixels(), ..."""
        if not handle:
            raise ValueError("this is no picture that Bare can read")
        self._hold(handle, lib.bare_image_free)

    @classmethod
    def load(cls, path) -> Image:
        """PNG, JPEG, BMP, GIF or TGA. OSError if the file can't be opened, ValueError if it is something else."""
        return cls.from_memory(_read(path))

    @classmethod
    def from_memory(cls, data) -> Image:
        """The bytes of a file."""
        check_thread()
        data = _bytes(data)
        return cls(lib.bare_image_from_memory(data, len(data)))

    @classmethod
    def from_pixels(cls, width: int, height: int, rgba) -> Image:
        """4 bytes a pixel, the top row first."""
        check_thread()
        return cls(lib.bare_image_from_pixels(width, height, _pixels(rgba, width, height)))

    @classmethod
    def frames(cls, width: int, height: int, count: int, rgba) -> Image:
        """`count` pictures in a row, of which show_frame() picks one."""
        check_thread()
        return cls(lib.bare_image_frames(width, height, count, _pixels(rgba, width, height * count)))

    @classmethod
    def texture(cls, width: int, height: int, rgba, **o: Unpack[TextureOptions]) -> Image:
        """With mipmaps=True, repeat=True, ... for shaders."""
        check_thread()
        data = _pixels(rgba, width, height)
        made = options(_raw.BareTexture, {**o, "width": width, "height": height})
        made.rgba8 = ctypes.cast(ctypes.c_char_p(data), ctypes.c_void_p)
        return cls(lib.bare_texture_(byref(made)))

    @property
    def size(self) -> tuple[int, int]:
        v = lib.bare_image_size(self.handle)
        return int(v.x), int(v.y)

    def update(self, rgba) -> bool:
        """New pixels of the same size. False if this image can't be changed."""
        return lib.bare_image_update(self.handle, _pixels(rgba, *self.size))

    def show_frame(self, i: int) -> None:
        lib.bare_image_frame(self.handle, i)


def _pixels(data, width: int, height: int) -> bytes:
    data = _bytes(data)
    if width < 1 or height < 1 or len(data) != width * height * 4:      # C would read past the end
        raise ValueError(f"{width} x {height} pixels are {width * height * 4} bytes, not {len(data)}")
    return data


def picture(path, **o: Unpack[PictureOptionsOptions]) -> int:
    """A picture or video for image=, loaded in the background and freed when it isn't shown: call it in each frame.
    0 while it loads."""
    check_thread()
    return lib.bare_picture_(_path(path), options(_raw.BarePictureOptions, o))


def picture_failed(path, **o: Unpack[PictureOptionsOptions]) -> bool:
    check_thread()
    return lib.bare_picture_failed(_path(path), options(_raw.BarePictureOptions, o))


def _take(pointer, size: int) -> bytes:
    try:
        return ctypes.string_at(pointer, size)
    finally:
        lib.bare_free(pointer)


def image_decode(data) -> tuple[bytes, int, int]:
    """The bytes of a file to pixels, 4 bytes each, and the width and height."""
    check_thread()
    data, w, h = _bytes(data), c_int(), c_int()
    pointer = lib.bare_image_decode(data, len(data), byref(w), byref(h))
    if not pointer:
        raise ValueError("this is no picture that Bare can read")
    return _take(pointer, w.value * h.value * 4), w.value, h.value


class TextPixels(NamedTuple):
    pixels: bytes         # a byte each: how much the text covers it
    width: int
    height: int
    x: int                # its top left corner from the pen on the baseline
    y: int
    advance: float        # how far the pen moves


def text_pixels(string: str, font: int = 0, size: float = 16) -> TextPixels | None:
    """A line of text as a mask. None when nothing of it is visible."""
    check_thread()
    w, h, x, y, advance = c_int(), c_int(), c_int(), c_int(), c_float()
    pointer = lib.bare_text_pixels(utf8(string), font, size, byref(w), byref(h), byref(x), byref(y), byref(advance))
    if not pointer:
        return None
    return TextPixels(_take(pointer, w.value * h.value), w.value, h.value, x.value, y.value, advance.value)


# ---- sounds ----------------------------------------------------------------------


class Sound(_Handle):
    """click = bare.Sound.load("click.wav"); click.play()"""
    _kind = "sound"

    def __init__(self, samples, channels: int = 1, rate: int = 48000):
        """From numbers between -1 and 1, those of the channels in turn."""
        check_thread()
        if not (isinstance(samples, array.array) and samples.typecode == "f"):
            samples = array.array("f", samples)
        if channels < 1:
            raise ValueError("a sound has at least one channel")
        room = (c_float * len(samples)).from_buffer(samples) if samples else None
        self._made(lib.bare_sound(room, len(samples) // channels, channels, rate))

    def _made(self, handle):
        if not handle:
            raise ValueError("this is no sound that Bare can read")
        self._hold(handle, lib.bare_sound_free)

    @classmethod
    def load(cls, path) -> Sound:
        """WAV everywhere; on Windows also MP3, FLAC, ... and the sound of a video."""
        check_thread()
        with open(path, "rb"):         # for its OSError: C only says no
            pass
        sound = cls.__new__(cls)
        sound._made(lib.bare_sound_load(_path(path)))
        return sound

    def play(self, volume: float = 1, at: float = 0) -> None:
        """Volume from 0 to 1, starting `at` seconds into it."""
        if at:
            lib.bare_sound_play_at(self.handle, volume, at)
        else:
            lib.bare_sound_play(self.handle, volume)

    def loop(self, volume: float = 1) -> None:
        lib.bare_sound_loop(self.handle, volume)

    def set_volume(self, volume: float) -> None:
        lib.bare_sound_volume(self.handle, volume)

    def stop(self) -> None:
        lib.bare_sound_stop(self.handle)

    @property
    def position(self) -> float:
        return lib.bare_sound_position(self.handle)

    @property
    def length(self) -> float:
        """Seconds."""
        return lib.bare_sound_length(self.handle)

    @property
    def samples(self) -> tuple[array.array, int, int]:
        """The numbers, how many channels, and how many a second for each."""
        frames, channels, rate = c_int(), c_int(), c_int()
        pointer = lib.bare_sound_samples(self.handle, byref(frames), byref(channels), byref(rate))
        out = array.array("f")
        if pointer:
            out.frombytes(ctypes.string_at(pointer, frames.value * channels.value * 4))
        return out, channels.value, rate.value


# ---- video -----------------------------------------------------------------------


class Video(_Handle):
    """The pictures of a video as pixels, for your own drawing. To show one, picture() is simpler."""
    _kind = "video"

    def __init__(self, path, width: int = 0, height: int = 0):
        """width, height: the most pixels that a picture has."""
        check_thread()
        with open(path, "rb"):
            pass
        handle = lib.bare_video_load_(_path(path), _raw.BareVideoOptions(width, height))
        if not handle:
            raise ValueError("this is no video that Bare can read")
        self._hold(handle, lib.bare_video_free)

    def pixels(self, seconds: float) -> tuple[bytes, int, int] | None:
        """The picture at that time, 4 bytes a pixel, its width and height. None before the first is ready."""
        w, h = c_int(), c_int()
        pointer = lib.bare_video_pixels(self.handle, seconds, byref(w), byref(h))
        return (ctypes.string_at(pointer, w.value * h.value * 4), w.value, h.value) if pointer else None

    @property
    def info(self) -> BareVideoInfo:
        """ready, failed, duration, width, height, fps"""
        return lib.bare_video_info(self.handle)
