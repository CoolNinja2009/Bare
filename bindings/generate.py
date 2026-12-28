"""Writes the generated parts of Bare's bindings from include/bare.h. Run it after every change to that file.

    python bindings/generate.py            writes them
    python bindings/generate.py --check    only says which are out of date (exit code 1)

It needs pycparser (pip install pycparser). Users of the bindings don't: the output is committed.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bindings"))

from generator import abi, exports, python     # noqa: E402
from generator.model import parse      # noqa: E402

WRITERS = [exports.write, abi.write, python.write]      # each: Model -> {path under bindings/: text}


def main(args):
    model = parse((ROOT / "include" / "bare.h").read_text(encoding="utf-8"))
    stale = []
    for writer in WRITERS:
        for name, text in writer(model).items():
            path = ROOT / "bindings" / name
            if path.exists() and path.read_text(encoding="utf-8") == text:
                continue
            stale.append(name)
            if "--check" not in args:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8", newline="\n")
    for name in stale:
        print(("out of date: " if "--check" in args else "wrote ") + "bindings/" + name)
    if stale and "--check" in args:
        print("run: python bindings/generate.py")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
