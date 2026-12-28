"""bare_shared lets out all of bare.h and nothing else. BARE_LIBRARY: the library."""
import ctypes
import os
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
NAMES = [line.strip() for line in (HERE.parent / "exports" / "bare_shared.def").read_text().splitlines() if line.startswith("    ")]


class Exports(unittest.TestCase):
    lib = ctypes.CDLL(os.environ["BARE_LIBRARY"])

    def test_every_function_is_there(self):
        self.assertGreater(len(NAMES), 150)
        self.assertEqual([n for n in NAMES if not hasattr(self.lib, n)], [])

    def test_the_insides_are_not(self):
        self.assertEqual([n for n in ("SDL_Init", "bare_ctx_create", "bare__hash_str", "stbi_load") if hasattr(self.lib, n)], [])


if __name__ == "__main__":
    unittest.main()
