"""What the widgets give back when nothing happens. No window: Bare answers with nothing done (and says so on stderr)."""
import unittest

import bare


class Values(unittest.TestCase):
    def test_a_slider_gives_its_number_back_exactly(self):
        self.assertEqual(bare.slider(0.1, 0, 1), 0.1)       # not 0.10000000149, the nearest 32-bit number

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
