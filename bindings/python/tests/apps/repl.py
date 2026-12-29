"""Code without a file, as in a REPL or a notebook: its file name is <string>."""
import bare

ui = compile("""
if bare.button("Save").clicked:
    n += 1
bare.text(f"Saved {n}")
""", "<string>", "exec")
scope = {"bare": bare, "n": 0}
bare.window(300, 200, "repl")
while bare.frame():
    exec(ui, scope)
bare.quit()
