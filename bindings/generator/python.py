"""Python's raw module (_raw.py: bare.h for ctypes) and the types of the options (_options.py, for type checkers)."""
from .exports import NOTE

INTS = {"char": "c_char", "signed char": "c_byte", "unsigned char": "c_ubyte", "short": "c_short",
        "unsigned short": "c_ushort", "int": "c_int", "unsigned": "c_uint", "unsigned int": "c_uint",
        "size_t": "c_size_t", "uintptr_t": "c_size_t",
        **{f"{u}int{n}_t": f"c_{u}int{n}" for u in ("", "u") for n in (8, 16, 32, 64)}}

RAW_HEAD = f'''"""bare.h for ctypes: its structs, constants and functions under their C names, constants without BARE_.
{NOTE}
"""
from ctypes import (CFUNCTYPE, POINTER, Structure, c_bool, c_char, c_char_p, c_double, c_float, c_int, c_size_t,
                    c_ubyte, c_uint, c_uint8, c_uint32, c_uint64, c_void_p)

from . import _lib

'''

OPTIONS_HEAD = f'''"""What each call takes, for editors and type checkers. Nothing of this is used when a program runs.
{NOTE}
"""
from __future__ import annotations

from typing import Any, Callable, Mapping, Sequence, SupportsIndex, TypedDict, Union

from . import _raw

Color = Union[_raw.BareColor, Sequence[int]]
Callback = Callable[..., Any]

'''


def write(model):
    return {"python/bare/_raw.py": raw(model), "python/bare/_options.py": options(model)}


class Types:
    def __init__(self, model):
        self.aliases = model.aliases

    def int(self, name):
        return INTS[self.aliases.get(name, name)]

    def of(self, t, text=True):
        """The ctypes type. `text`: a char pointer is a string that ends in a NUL."""
        if t.kind == "void":
            return "None"
        if t.kind == "bool":
            return "c_bool"
        if t.kind == "int":
            return self.int(t.name)
        if t.kind == "float":
            return "c_" + t.name
        if t.kind == "enum":
            return "c_int"
        if t.kind in ("struct", "callback"):
            return t.name
        if t.kind == "array":
            return f"{self.of(t.to)} * {t.count}"
        if t.to.kind == "void":
            return "c_void_p"
        if t.to.name == "char" and t.to.const and text:
            return "c_char_p"
        return f"POINTER({self.of(t.to)})"

    def params(self, f):
        """A string that comes with its length has no NUL."""
        names = [p.name for p in f.params] + [""]
        return [self.of(p.type, names[i + 1] != "len") for i, p in enumerate(f.params)]


def raw(model):
    types = Types(model)
    callbacks = {c.name for c in model.callbacks}
    out = [RAW_HEAD]
    for s in model.structs:
        out.append(f"\nclass {s.name}(Structure):\n    pass\n")
    out.append("\n\n")
    for c in model.callbacks:
        # The text that a callback returns has to live on after it, which only a plain address leaves to us.
        result = "c_void_p" if c.result.kind == "pointer" else types.of(c.result)
        out.append(f"{c.name} = CFUNCTYPE({', '.join([result] + types.params(c))})\n")
    for s in model.structs:
        if not s.opaque:
            out.append(f"\n{s.name}._fields_ = [\n" + "".join(f'    ("{f.name}", {types.of(f.type)}),\n' for f in s.fields) + "]\n")
    out.append("\n")
    for e in model.enums:
        out += [f"{short(n)} = {v}\n" for n, v in e.values]
    structs = {s.name: s for s in model.structs}
    for c in model.constants:
        value = struct_value(structs, c.type, c.value) if c.type in structs else tuple(c.value) if isinstance(c.value, list) else c.value
        out.append(f"{short(c.name)} = {value}\n")
    names = [short(n) for e in model.enums for n, _ in e.values if not n.endswith("_")] + [short(c.name) for c in model.constants]
    out.append("\n# what `import *` takes: the constants\n__all__ = [\n" + "".join(f'    "{n}",\n' for n in names) + "]\n")
    out.append("\nFUNCTIONS = {\n")
    for f in model.functions:
        # bare_input_ writes into its buffer; a result with a length beside it has no NUL
        text = not any(p.name == "len" and p.type.kind == "pointer" for p in f.params)
        assert not {p.type.name for p in f.params if p.type.kind == "callback"} - callbacks
        params = "".join(p + ", " for p in types.params(f))
        out.append(f'    "{f.name}": ({types.of(f.result, text)}, ({params.rstrip()})),\n')
    out.append("}\n\nlib = _lib.load()\nfor _name, (_result, _params) in FUNCTIONS.items():\n"
               "    _function = getattr(lib, _name)\n    _function.restype, _function.argtypes = _result, _params\n")
    return "".join(out)


def short(name):
    return name.removeprefix("BARE_")


def struct_value(structs, name, fields):
    types = {f.name: f.type for f in structs[name].fields}
    given = (f"{k}={struct_value(structs, types[k].name, v) if isinstance(v, dict) else v}" for k, v in fields.items())
    return f"{name}({', '.join(given)})"


def options(model):
    out = [OPTIONS_HEAD]
    for s in model.structs:
        if s.opaque or s.name == "BareColor":
            continue
        name, base = s.name.removeprefix("Bare"), "TypedDict"
        whole = f"{name}Options"
        own = APART.get(s.name, ())
        if own:
            base, whole = NAMES.get(s.name, (f"{name}Rest", whole))
            out.append(f"\nclass {base}(TypedDict, total=False):\n")
            out += [f"    {f.name}: {field_hint(s, f)}\n" for f in s.fields if f.name not in own] + ["\n"]
        out.append(f"\nclass {whole}({base}, total=False):\n")
        out += [f"    {f.name}: {field_hint(s, f)}\n" for f in s.fields if not own or f.name in own] + ["\n"]
    return "".join(out)


# Fields that the layer takes as arguments of their own: a checker wants them out of the keywords.
APART = {"BareWindowOptions": ("width", "height", "title"), "BareTexture": ("width", "height", "rgba8"), "BareBox": ("label",)}

# (without those fields, with them), where it isn't ...Rest and ...Options. BoxOptions stays without the label: an app's own
# def my_button(label: str, **o: Unpack[BoxOptions]) would name it twice.
NAMES = {"BareBox": ("BoxOptions", "LabelledBoxOptions")}

# Where the layer takes more than C does.
WIDER = {("BareEditor", "finder"): "Any", ("BareEditor", "marks"): "Sequence[Any]"}


def field_hint(struct, field):
    if field.name == "image":
        return "SupportsIndex"          # an Image too
    return WIDER.get((struct.name, field.name)) or hint(field.type)


def hint(t):
    if t.kind == "bool":
        return "bool"
    if t.kind == "float":
        return "float"
    if t.kind in ("int", "enum"):
        return "int"
    if t.kind == "callback":
        return "Callback"
    if t.kind == "struct":
        return "Color" if t.name == "BareColor" else f"Union[_raw.{t.name}, Mapping[str, Any], Sequence[float]]"
    if t.kind == "pointer" and t.to.name == "char":
        return "str"
    if t.kind == "pointer" and t.to.kind == "struct":
        return f"_raw.{t.to.name}"
    return "Any"
