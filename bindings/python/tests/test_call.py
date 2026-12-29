"""How keyword arguments become C structs, and which call site an element gets. No window."""
import ctypes
import unittest

import bare
from bare import _call, _raw as R
from bare._call import options


def here():
    return _call.site(1)


def address(c_string):
    return ctypes.cast(c_string, ctypes.c_void_p).value


class Options(unittest.TestCase):
    def test_unknown_option(self):
        with self.assertRaisesRegex(TypeError, "paddin.*did you mean 'padding'"):
            options(R.BareBox, {"paddin": 4})
        with self.assertRaisesRegex(TypeError, "zzz"):
            options(R.BareBox, {"zzz": 4})

    def test_wrong_type_names_the_option(self):
        for name, value in (("width", "300"), ("color", 7), ("color", (1, 2)), ("color", (300, 0, 0)), ("hover", 1.5),
                            ("style", 3), ("id", "save"), ("clip", "no")):
            with self.subTest(name=name), self.assertRaisesRegex(TypeError, name):
                options(R.BareBox, {name: value})

    def test_nested(self):
        o = options(R.BareBox, {"hover": {"scale": 1.5, "color": bare.rgb(1, 2, 3)}, "pad": (1, 2, 3, 4), "offset": (5, 6)})
        self.assertEqual((o.hover.scale, o.hover.color.b, o.pad.left, o.offset.y), (1.5, 3, 4, 6))

    def test_a_mistake_inside_a_nested_one(self):
        with self.assertRaisesRegex(TypeError, "hover.*scal.*did you mean 'scale'"):
            options(R.BareBox, {"hover": {"scal": 1.5}})

    def test_none_is_not_given(self):
        self.assertEqual(options(R.BareBox, {"width": None}).width, 0)

    def test_colours(self):
        self.assertEqual([getattr(bare.hex(0x2878FF), c) for c in "rgba"], [0x28, 0x78, 0xFF, 255])
        self.assertEqual(options(R.BareBox, {"color": (1, 2, 3)}).color.a, 255)
        self.assertEqual(options(R.BareBox, {"color": (1, 2, 3, 4)}).color.a, 4)

    def test_text(self):
        self.assertEqual(options(R.BareInput, {"label": "né 🙂"}).label.decode(), "né 🙂")
        self.assertEqual(options(R.BareInput, {"label": "a\0b"}).label, b"a")
        self.assertEqual(options(R.BareInput, {"label": "a\ud800"}).label, b"a?")       # half of a pair, as Windows' file names can have

    def test_style_keeps_the_box_alive(self):
        o = options(R.BareBox, {"style": bare.Box(radius=16, style=bare.Box(gap=3))})
        junk = [bare.Box(radius=99) for _ in range(100)]
        self.assertEqual((o.style.contents.radius, o.style.contents.style.contents.gap, len(junk)), (16, 3, 100))

    def test_values(self):
        self.assertAlmostEqual(bare.percent(50), -2.5)
        e, s = bare.ease(0.2, bare.EASE_OUT), bare.spring(0.3, 0.7)
        self.assertEqual((e.kind, round(e.bezier[2], 2)), (bare.ANIM_EASE, 0.58))
        self.assertEqual((s.kind, round(s.damping, 2)), (bare.ANIM_SPRING, 0.7))
        self.assertEqual(bare.id("save"), bare.id("save"))
        self.assertNotEqual(bare.id("row", 1), bare.id("row", 2))


class Site(unittest.TestCase):
    def test_one_pointer_per_file(self):
        a, b = here(), here()
        self.assertEqual(address(a[0]), address(b[0]))
        self.assertTrue(a[0].value.endswith(b"test_call.py"))

    def test_the_line_of_the_caller(self):
        a = here()
        b = here()
        self.assertEqual(b[1] - a[1], 1)


if __name__ == "__main__":
    unittest.main()
