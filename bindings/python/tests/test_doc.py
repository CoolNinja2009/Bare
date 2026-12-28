"""Documents, without a window."""
import gc
import shutil
import tempfile
import unittest
from pathlib import Path

import bare


class Doc(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(prefix="bare ü 中 "))
        self.addCleanup(shutil.rmtree, self.dir)

    def test_reading(self):
        d = bare.Doc("a\nb")
        self.assertEqual((d.lines, d.line(1), d.text, d.modified), (2, "b", "a\nb", False))
        for i in (2, -1):
            with self.assertRaises(IndexError):
                d.line(i)

    def test_editing_and_undo(self):
        d = bare.Doc("one")
        d.select((0, 0), (0, 3))
        self.assertEqual((d.selected, d.caret, d.selections), ("one", (0, 3), 1))
        d.insert("two")
        self.assertEqual((d.text, d.modified), ("two", True))
        self.assertTrue(d.undo())
        self.assertEqual((d.text, d.modified), ("one", False))
        self.assertTrue(d.redo())
        self.assertFalse(d.redo())
        d.select((0, 0), (0, 3))
        d.wrap("<", ">")
        d.toggle_prefix("# ")
        self.assertEqual(d.text, "# <two>")
        d.text = "new"
        self.assertEqual(d.text, "new")

    def test_columns_count_characters(self):
        d = bare.Doc("né🙂x é")
        self.assertEqual(d.find("x"), ((0, 3), (0, 4)))
        d.select((0, 1), (0, 3))
        self.assertEqual((d.selected, d.caret), ("é🙂", (0, 3)))
        self.assertEqual(d.find("é", start=(0, 2)), ((0, 5), (0, 6)))
        self.assertIsNone(d.find("É", bare.FIND_CASE))

    def test_files_keep_their_bytes(self):
        path = self.dir / "a 中.txt"
        for data in (b"a\r\nb\r\n", b"\xef\xbb\xbfa\nb", b"bad \xff\xfe byte\n", b"", "é🙂\n".encode()):
            with self.subTest(data=data):
                path.write_bytes(data)
                d = bare.Doc.load(path)
                self.assertFalse(d.modified)
                d.insert("x")
                self.assertTrue(d.modified)
                d.undo()
                d.save(path)
                self.assertEqual(path.read_bytes(), data)
                self.assertFalse(d.modified)
        self.assertTrue(bare.Doc.load(self.write(b"a\r\nb")).crlf)
        self.assertTrue(bare.Doc.load(self.write(b"\xef\xbb\xbfa")).bom)

    def write(self, data):
        (self.dir / "w").write_bytes(data)
        return self.dir / "w"

    def test_text_goes_round(self):
        d = bare.Doc.load(self.write(b"bad \xff byte"))
        d.text = d.text
        d.save(self.dir / "w")
        self.assertEqual((self.dir / "w").read_bytes(), b"bad \xff byte")

    def test_a_file_that_is_not_there(self):
        with self.assertRaises(FileNotFoundError):
            bare.Doc.load(self.dir / "none")

    def test_closing(self):
        d = bare.Doc("a")
        d.close()
        d.close()
        for use in (lambda: d.text, lambda: d.insert("x"), lambda: d.lines):
            with self.assertRaisesRegex(ValueError, "closed"):
                use()
        with bare.Doc("b") as e:
            self.assertEqual(e.text, "b")
        with self.assertRaises(ValueError):
            e.text

    def test_watching(self):
        d, seen = bare.Doc("né"), []
        d.watch(seen.append)
        d.select((0, 2), (0, 2))
        d.insert("ab")
        self.assertEqual([(c.start, c.new_end, c.old_bytes, c.new_bytes, c.reset) for c in seen], [((0, 3), (0, 5), 0, 2, False)])
        d.text = "all"
        self.assertTrue(seen[-1].reset)
        d.watch(None)
        d.insert("c")
        self.assertEqual(len(seen), 2)

    def test_a_watcher_that_raises(self):
        d = bare.Doc("a")

        def bad(change):
            raise KeyError("mine")
        d.watch(bad)
        with self.assertRaisesRegex(KeyError, "mine"):
            d.insert("b")
        d.watch(None)
        self.assertEqual(d.text, "ba")

    def test_a_watched_document_is_collected(self):
        import weakref
        d = bare.Doc("a")
        d.watch(lambda change: None)
        w = weakref.ref(d)
        del d
        gc.collect()
        self.assertIsNone(w())


if __name__ == "__main__":
    unittest.main()
