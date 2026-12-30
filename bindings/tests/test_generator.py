"""The generator: what it reads out of bare.h, and that its committed output is up to date."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "bindings"))

try:
    import pycparser                              # noqa: F401
except ModuleNotFoundError:
    print("skipped: the generator needs pycparser (pip install pycparser)")
    sys.exit(77)

import generate                                   # noqa: E402
from generator.model import parse                 # noqa: E402

HEADER = (ROOT / "include" / "bare.h").read_text(encoding="utf-8")
M = parse(HEADER)


def named(items, name):
    return next(i for i in items if i.name == name)


class Model(unittest.TestCase):
    def test_box(self):
        box = named(M.structs, "BareBox")
        self.assertEqual([f.name for f in box.fields[:4]], ["id", "style", "width", "height"])
        self.assertEqual(box.fields[1].type.kind, "pointer")
        self.assertEqual(box.fields[1].type.to.name, "BareBox")

    def test_array_sizes_come_from_macros(self):
        f = named(named(M.structs, "BarePass").fields, "inputs")
        self.assertEqual((f.type.kind, f.type.count, f.type.to.name), ("array", 16, "BareImage"))

    def test_an_array_of_pointers(self):
        f = named(named(M.structs, "BareShaderCode").fields, "vert_spirv")
        self.assertEqual((f.type.count, f.type.to.kind), (2, "pointer"))

    def test_opaque(self):
        self.assertTrue(named(M.structs, "BareDoc").opaque)
        self.assertFalse(named(M.structs, "BareBox").opaque)

    def test_enum_values(self):
        keys = dict(named(M.enums, "BareKey").values)
        self.assertEqual((keys["BARE_KEY_NONE"], keys["BARE_KEY_ESCAPE"], keys["BARE_KEY_SHORTCUT"]), (0, 1, 1000))
        loose = {n: v for e in M.enums if e.name is None for n, v in e.values}
        self.assertEqual(loose["BARE_BOLD"], 700)

    def test_functions(self):
        f = named(M.functions, "bare_box_")
        self.assertEqual((f.result.kind, f.result.name), ("struct", "BareState"))
        self.assertEqual([p.name for p in f.params], ["box", "file", "line"])
        self.assertTrue(f.params[1].type.to.const)
        self.assertEqual(named(M.functions, "bare_frame").params, [])

    def test_variadic_functions_are_left_out(self):
        self.assertNotIn("bare_textf_", {f.name for f in M.functions})
        self.assertEqual(M.variadic, ["bare_fmt", "bare_textf_"])

    def test_format_attributes_are_not_code(self):
        plain = parse(HEADER.replace("\nBARE__FORMAT(1, 2)\n", "\n").replace("\nBARE__FORMAT_TEXTF\n", "\n"))
        self.assertEqual(plain, M)

    def test_callbacks(self):
        self.assertEqual([p.name for p in named(M.callbacks, "BareHighlighter").params],
                         ["user", "line", "len", "state", "out", "cap"])
        prepare = named(named(M.structs, "BareFinder").fields, "prepare").type     # written in place, so it has no name
        self.assertEqual((prepare.kind, prepare.name), ("callback", "BareFinder_prepare"))
        self.assertEqual(named(M.callbacks, "BareFinder_prepare").params[1].name, "query")
        self.assertEqual(named(M.functions, "bare_run").params[0].type.name, "bare_run_frame")

    def test_constants(self):
        self.assertEqual(named(M.constants, "BARE_GROW").value, -1.0)
        self.assertEqual(named(M.constants, "BARE_MAX_TARGETS").value, 8)
        self.assertEqual(named(M.constants, "BARE_SHADOW_SOFT").value["blur"], 24)

    def test_unknown_value_macro_is_an_error(self):
        with self.assertRaisesRegex(ValueError, "BARE_NEW_THING"):
            parse(HEADER.replace("#define BARE_WHITE", "#define BARE_NEW_THING (7.5f)\n#define BARE_WHITE", 1))

    def test_unknown_function_macro_is_an_error(self):
        with self.assertRaisesRegex(ValueError, "bare_new_call"):
            parse(HEADER.replace("#define BARE_WHITE", "#define bare_new_call(x) (x)\n#define BARE_WHITE", 1))

    def test_a_table_entry_without_a_macro_is_an_error(self):
        with self.assertRaisesRegex(ValueError, "BARE_GROW"):
            parse(HEADER.replace("#define BARE_GROW ", "#define BARE__GROW ", 1))


class Output(unittest.TestCase):
    def test_check_passes_on_the_committed_files(self):
        self.assertEqual(generate.main(["--check"]), 0)


if __name__ == "__main__":
    unittest.main()
