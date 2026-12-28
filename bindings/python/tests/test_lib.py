"""How the package finds bare_shared. BARE_LIBRARY: the library that was built."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from bare import _lib

BUILT = os.environ["BARE_LIBRARY"]


class Find(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(prefix="bare ü "))
        self.addCleanup(shutil.rmtree, self.dir, ignore_errors=True)
        self.name = _lib.NAMES[0]

    def look(self, variable, *folders):
        env = {k: v for k, v in os.environ.items() if k != "BARE_LIBRARY"}
        if variable:
            env["BARE_LIBRARY"] = str(variable)
        with mock.patch.dict(os.environ, env, clear=True), mock.patch.object(_lib, "FOLDERS", list(folders)):
            return _lib.find()

    def test_the_variable_wins(self):
        (self.dir / self.name).touch()
        self.assertEqual(self.look(BUILT, self.dir), str(Path(BUILT).resolve()))

    def test_then_the_folders_in_order(self):
        (self.dir / "b").mkdir()
        (self.dir / "b" / self.name).touch()
        self.assertEqual(self.look(None, self.dir / "a", self.dir / "b"), str((self.dir / "b" / self.name).resolve()))

    def test_missing_says_where_it_looked_and_how_to_build(self):
        with self.assertRaises(ImportError) as e:
            self.look(None, self.dir / "a", self.dir / "b")
        for part in (str(self.dir / "a"), str(self.dir / "b"), "BARE_LIBRARY", "-DBARE_BUILD_SHARED=ON"):
            self.assertIn(part, str(e.exception))

    def test_a_wrong_variable_is_not_passed_over(self):
        with self.assertRaisesRegex(ImportError, "nowhere"):
            self.look(self.dir / "nowhere.dll", Path(BUILT).parent)

    def test_loads_from_a_folder_with_other_letters(self):
        copy = self.dir / Path(BUILT).name
        shutil.copy(BUILT, copy)
        code = "from bare import _raw; print(_raw.lib.bare_pixel_scale.restype.__name__)"
        run = subprocess.run([sys.executable, "-c", code], capture_output=True, text=True, env={**os.environ, "BARE_LIBRARY": str(copy)})
        self.assertEqual((run.stdout.strip(), run.returncode), ("c_float", 0), run.stderr)

    def test_a_file_that_is_no_library(self):
        bad = self.dir / self.name
        bad.write_text("no")
        code = "import bare._raw"
        run = subprocess.run([sys.executable, "-c", code], capture_output=True, text=True, env={**os.environ, "BARE_LIBRARY": str(bad)})
        self.assertIn("ImportError", run.stderr)
        self.assertIn("could not be loaded", run.stderr)


if __name__ == "__main__":
    unittest.main()
