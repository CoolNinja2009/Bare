"""What the widgets give back when nothing happens. No window: Bare answers with nothing done (and says so on stderr)."""
import unittest

import bare


class Values(unittest.TestCase):
    def test_a_slider_gives_its_number_back_exactly(self):
        self.assertEqual(bare.slider(0.1, 0, 1), 0.1)       # not 0.10000000149, the nearest 32-bit number

    def test_a_slider_in_whole_numbers(self):
        n = bare.slider(16777217, 0, 2e7, whole=True)       # a 32-bit float has no such number
        self.assertEqual((n, type(n)), (16777217, int))
        with self.assertRaises(TypeError):
            bare.slider(2.5, 0, 10, whole=True)

    def test_a_label_beside_the_text_and_as_the_text(self):
        bare.button("x", label="Close")
        self.assertIs(bare.checkbox("on", True, label="Night mode"), True)
        bare.list_item("a", False, label="The file a")
        bare.button(label="Save")                           # apps from before the option `label` may call them so
        self.assertIs(bare.checkbox(label="Wrap", value=True), True)
        bare.list_item(label="a", selected=False)

    def test_what_is_missing_is_named(self):
        for call, why in ((lambda: bare.button(), "needs its text"), (lambda: bare.checkbox(value=True), "needs its text"),
                          (lambda: bare.checkbox("a"), "value"), (lambda: bare.list_item("a"), "selected")):
            with self.assertRaisesRegex(TypeError, why):
                call()

    def test_a_checkbox_gives_a_bool(self):
        self.assertIs(bare.checkbox("a", True), True)

    def test_input_gives_the_text_back(self):
        for text in ("né 🙂", "x" * 9000, ""):
            self.assertEqual(bare.input(text).text, text)
        self.assertEqual(bare.input("a\0b").text, "a")

    def test_wrong_types(self):
        with self.assertRaises(TypeError):
            bare.input(5)
        with self.assertRaises(TypeError):
            bare.slider("4", 0, 1)
        with self.assertRaisesRegex(TypeError, "bare.Doc"):
            bare.editor("text")


if __name__ == "__main__":
    unittest.main()
