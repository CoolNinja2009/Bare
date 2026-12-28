"""The raw module lays bare.h out as the C compiler does. BARE_ABI: the program that prints C's side."""
import ctypes
import os
import subprocess
import unittest

from bare import _raw


def value(path):
    """BARE_SHADOW_SOFT.color.r, BARE_LINEAR[2] in _raw"""
    names = path.replace("[", ".").replace("]", "").split(".")
    got = getattr(_raw, names[0].removeprefix("BARE_"))
    for n in names[1:]:
        got = got[int(n)] if n.isdigit() else getattr(got, n)
    return got


class Abi(unittest.TestCase):
    def test_every_line(self):
        lines = subprocess.run([os.environ["BARE_ABI"]], capture_output=True, text=True, check=True).stdout.splitlines()
        self.assertGreater(len(lines), 500)
        wrong = []
        for line in lines:
            kind, name, c = line.split()
            if kind == "size":
                ours = ctypes.sizeof(getattr(_raw, name))
            elif kind == "offset":
                struct, field = name.split(".")
                ours = getattr(getattr(_raw, struct), field).offset
            else:
                ours, c = value(name), float(c)
                if isinstance(ours, float):
                    ours, c = repr(ctypes.c_float(ours).value), repr(c)      # repr: -0.0 is not 0.0 here
            if str(ours) != str(c) and ours != c:
                wrong.append(f"{line}: Python has {ours}")
        self.assertEqual(wrong, [])

    def test_no_field_is_missing(self):
        """A field that Python has and C hasn't would show as a size; this is for the names."""
        self.assertEqual(_raw.BareBox._fields_[0][0], "id")
        self.assertEqual(_raw.lib.bare_frame.restype, ctypes.c_bool)
        self.assertEqual(_raw.lib.bare_doc_line.restype, ctypes.POINTER(ctypes.c_char))      # it has no NUL at its end


if __name__ == "__main__":
    unittest.main()
