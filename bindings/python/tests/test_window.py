"""The window's module where no app is needed, and Ctrl+C on a driver of SDL's without a desktop."""
import gc
import importlib.util
import os
import re
import subprocess
import sys
import tempfile
import threading
import unittest
import weakref
from pathlib import Path

import bare

HERE = Path(__file__).resolve().parent
PACKAGE = HERE.parent / "bare"
DRIVER = "offscreen" if sys.platform == "linux" else "dummy"        # neither shows anything; the dummy has no Vulkan

# The design leaves these to bare.raw.
RAW_ONLY = """bare_canvas_ bare_canvas_read bare_shader bare_shader_free bare_pass_ bare_draw_ bare_compute_ bare_buffer bare_buffer_update
    bare_buffer_free bare_ray_tracing bare_scene bare_scene_move bare_scene_free bare_blue_noise bare_denoise_ bare_denoise_guides
    bare_denoise_jitter""".split()
# The layer does these another way: files are opened by Python, and transparent= is an option.
REPLACED = "bare_window bare_doc_load bare_doc_save bare_font_load bare_image_load bare_window_transparent".split()


class Coverage(unittest.TestCase):
    def test_nothing_of_bare_h_is_forgotten(self):
        text = "".join(p.read_text(encoding="utf-8") for p in PACKAGE.glob("*.py") if p.name not in ("_raw.py", "_options.py"))
        used = set(re.findall(r"lib\.(bare_\w+)", text))
        self.assertEqual(sorted(set(bare.raw.FUNCTIONS) - used - set(RAW_ONLY) - set(REPLACED)), [])
        self.assertEqual(sorted(used & set(RAW_ONLY + REPLACED)), [])

    def test_all_names_exist_once(self):
        import importlib
        seen = {}
        for name in ("app", "doc", "elements", "media", "widgets"):
            module = importlib.import_module("bare." + name)
            for n in module.__all__:
                self.assertTrue(hasattr(module, n), n)
                self.assertIs(getattr(bare, n), getattr(module, n))
                self.assertNotIn(n, seen, f"{n} is in {seen.get(n)} and {name}")
                seen[n] = name


class Values(unittest.TestCase):
    def test_theme_copies_can_be_changed(self):
        t = bare.theme_dark()
        was = t.accent.r
        t.accent = bare.rgb((was + 1) % 256, 0, 0)
        self.assertEqual(bare.theme_dark().accent.r, was)
        self.assertNotEqual(bare.theme_light().background.r, bare.theme_dark().background.r)

    def test_unknown_window_option(self):
        with self.assertRaisesRegex(TypeError, "did you mean 'frameless'"):
            bare.window(100, 100, "a", framless=True)


    def test_loading_before_the_window_says_so(self):
        for load in (lambda: bare.Image.from_pixels(1, 1, bytes(4)), lambda: bare.Image.from_memory(b"x"), lambda: bare.font_from_memory(b"x"),
                     lambda: bare.font_later("a.ttf"), lambda: bare.text_pixels("a"), lambda: bare.image_decode(b"x"), lambda: bare.picture("a")):
            with self.assertRaisesRegex(RuntimeError, "open the window first"):
                load()

    def test_a_theme_keeps_what_its_styles_point_to(self):
        base = bare.Box(radius=3)
        gone = weakref.ref(base)
        t = bare.theme_dark()
        t.card = bare.Box(style=base)
        bare.set_theme(t)
        del t, base
        gc.collect()
        self.assertIsNotNone(gone())        # C still has its address

    def test_every_belongs_to_the_windows_thread(self):
        from bare import _call
        told = []

        def other():
            try:
                bare.every(1)
            except RuntimeError as e:
                told.append(str(e))
        _call.begin()
        thread = threading.Thread(target=other)
        thread.start()
        thread.join()
        _call.end()
        self.assertRegex(" ".join(told), "another thread")

    def test_quit_does_not_free_twice(self):
        from bare import _call
        freed = []
        _call.begin()
        _call._waiting.append((freed.append, "image", _call.run_number()))      # let go of by a thread during bare_quit()
        _call._waiting.append((freed.append, "document", None))
        _call.end()
        self.assertEqual(freed, ["document"])


class Types(unittest.TestCase):
    def test_a_type_checker_accepts_correct_programs(self):
        if not importlib.util.find_spec("mypy"):
            self.skipTest("no mypy")
        files = [HERE / "typed.py", *(HERE.parent / "examples").glob("*.py")]
        with tempfile.TemporaryDirectory() as cache:
            for file in files:
                run = subprocess.run([sys.executable, "-m", "mypy", "--cache-dir", cache, "--check-untyped-defs", str(file)], capture_output=True, text=True,
                                     cwd=HERE, env={**os.environ, "MYPYPATH": str(PACKAGE.parent)})
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


class Interrupt(unittest.TestCase):
    def test_an_apps_own_handler_decides(self):
        run = subprocess.run([sys.executable, str(HERE / "apps" / "interrupt.py"), "own"], capture_output=True, text=True, timeout=15,
                             env={**os.environ, "SDL_VIDEO_DRIVER": DRIVER})
        if "no window" in run.stdout:
            self.skipTest("no window without a desktop here")
        self.assertEqual(run.stdout.split(), ["handled", "went", "on"], run.stderr)

    def test_ctrl_c_ends_an_idle_app(self):
        for loop in ("frame", "run"):
            with self.subTest(loop=loop):
                run = subprocess.run([sys.executable, str(HERE / "apps" / "interrupt.py"), loop], capture_output=True, text=True, timeout=15,
                                     env={**os.environ, "SDL_VIDEO_DRIVER": DRIVER})
                if "no window" in run.stdout:
                    self.skipTest("no window without a desktop here")
                self.assertRegex(run.stdout, "interrupted", run.stderr)
                self.assertLess(float(run.stdout.split()[-1]), 1.0)
                self.assertEqual(run.returncode, 0, run.stderr)


if __name__ == "__main__":
    unittest.main()
