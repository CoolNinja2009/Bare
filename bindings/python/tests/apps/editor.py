"""The editor with a highlighter, an indenter, a finder and a watcher in Python, some of which raise."""
import re

import bare

doc = bare.Doc("né = 1\n# note")
seen, states, by_line, told, fail, whole = [], {}, {}, "fine", False, False
doc.watch(lambda change: seen.append(change))
RED = bare.rgb(255, 0, 0)


def highlight(line, state):
    if fail:
        raise ValueError("bad highlighter")
    states[line] = state
    return [(m.start(), m.end(), RED) for m in re.finditer(r"\d+", line)] + [
        {"start": m.start(), "end": len(line), "italic": True} for m in re.finditer("#", line)], state + 1


def spans(document, line):
    by_line[line] = document.line(line)
    return [bare.raw.BareHighlight(0, 1, RED)]


class Finder:
    def prepare(self, query, flags):
        try:
            self.query = re.compile(query)
        except re.error as e:
            return f"bad: {e.msg}"

    def match(self, line, start):
        m = self.query.search(line, start)
        return m and m.span()

    def replace(self, line, start, end, text):
        return self.query.match(line, start).expand(text)


finder = Finder()
bare.window(700, 500, "editor")
while bare.frame():
    if bare.lib.bare_key_pressed(bare.KEY_F2):
        fail = not fail
        doc.insert("!")
    if bare.key_pressed(bare.KEY_F4):
        bare.editor_open(doc, bare.EDITOR_BAR_REPLACE)         # its shortcut is another one on a Mac
    whole = whole or bare.lib.bare_key_pressed(bare.KEY_F3)
    with bare.column(width=bare.GROW, height=bare.GROW):
        try:
            bare.editor(doc, id=bare.id("code"), label="Code", highlight=highlight, indent=lambda line, col: "»»" if line.endswith(":") else "",
                        finder=finder, spans=spans if whole else None, marks=[(0, 1, RED)], line_numbers=True, height=400)
            told = "fine"
        except ValueError as e:
            told = f"caught {e}"
        bare.text(told)
        bare.text(f"{len(seen)} changes, last ends at {seen[-1].new_end}" if seen else "no changes")
        bare.text(f"second line starts in state {states.get('# note', states.get('!# note'))}")
        bare.text(f"spans saw {by_line}")
        bare.text(repr(doc.text))
bare.quit()
