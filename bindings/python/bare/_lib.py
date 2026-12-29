"""Finds and loads bare_shared, the compiled Bare."""
import ctypes
import os
import sys
from pathlib import Path

if sys.platform == "win32":
    NAMES = ["bare_shared.dll"]
elif sys.platform == "darwin":
    NAMES = ["libbare_shared.dylib"]
else:
    NAMES = ["libbare_shared.so"]

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]

# Beside this file, for a package that carries it; then where this repository's build puts it.
FOLDERS = [HERE] + [REPO / build / place for build in ("build", "build-msvc")
                    for place in ("bin", "bindings", "bin/Release", "bin/Debug")]

HOW = """Build it in Bare's folder:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBARE_BUILD_SHARED=ON
    cmake --build build --target bare_shared --config Release
or put the path of the library into the environment variable BARE_LIBRARY."""


def find() -> str:
    """The path of the library. ImportError if there is none."""
    chosen = os.environ.get("BARE_LIBRARY")
    if chosen:
        if not Path(chosen).is_file():
            raise ImportError(f"BARE_LIBRARY is {chosen}, and there is no such file. {HOW}")
        return str(Path(chosen).resolve())
    for folder in FOLDERS:
        for name in NAMES:
            if (folder / name).is_file():
                return str((folder / name).resolve())
    looked = "\n".join(f"    {folder}" for folder in FOLDERS)
    raise ImportError(f"{NAMES[0]}, the compiled Bare, was not found in\n{looked}\n{HOW}")


def load() -> ctypes.CDLL:
    path = find()
    try:
        return ctypes.CDLL(path)      # CDLL gives Python's lock back during each call: bare_frame sleeps while the app is idle
    except OSError as e:
        bits = 64 if sys.maxsize > 2**32 else 32
        raise ImportError(f"{path} could not be loaded by this {bits}-bit Python: {e}") from e
