"""bare.h as data: parse() turns the header's text into a Model that the writers read.

It needs no compiler. bare.h only uses the preprocessor for constants, for the
macros of the C API and for C++, so taking the directives out leaves plain C.
"""
import re
from dataclasses import dataclass, field

from pycparser import c_ast, c_parser

from .constants import CONSTANTS, IGNORED, Constant


@dataclass(frozen=True)
class Type:
    kind: str                  # void bool int float enum struct pointer array callback
    name: str = ""             # the name in bare.h: "BareId", "uint8_t", "BareBox"; "" for pointers and arrays
    to: "Type | None" = None   # what a pointer points at, or what an array holds
    count: int = 0             # of an array
    const: bool = False


@dataclass(frozen=True)
class Field:
    name: str
    type: Type


@dataclass(frozen=True)
class Struct:
    name: str
    fields: list
    opaque: bool = False


@dataclass(frozen=True)
class Enum:
    name: "str | None"
    values: list


@dataclass(frozen=True)
class Function:
    name: str
    result: Type
    params: list


Callback = Function


@dataclass
class Model:
    structs: list = field(default_factory=list)
    enums: list = field(default_factory=list)
    functions: list = field(default_factory=list)
    callbacks: list = field(default_factory=list)
    aliases: dict = field(default_factory=dict)     # BareId -> uint64_t
    constants: list = field(default_factory=list)
    variadic: list = field(default_factory=list)    # exported, but no binding can call them


INTS = {"char", "signed char", "unsigned char", "short", "unsigned short", "int", "unsigned", "unsigned int",
        "size_t", "int8_t", "uint8_t", "int16_t", "uint16_t", "int32_t", "uint32_t", "int64_t", "uint64_t", "uintptr_t"}
PRELUDE = "".join(f"typedef int {t};\n" for t in ["bool", "size_t"] + sorted(t for t in INTS if t.endswith("_t") and t != "size_t"))


def parse(header: str) -> Model:
    code, macros = _split(header)
    model = Model(constants=_constants(macros))
    sizes = {c.name: c.value for c in model.constants if c.type == "int"}
    code = re.sub(r"\bBARE_[A-Z0-9_]+\b", lambda m: str(sizes.get(m[0], m[0])), code)
    _Reader(model).read(c_parser.CParser().parse(PRELUDE + code, "bare.h"))
    return model


def _split(header):
    """The code without comments and directives, and the macros: name -> (has parameters, text)."""
    text = re.sub(r"/\*.*?\*/|//[^\n]*", " ", header, flags=re.S).replace("\\\n", " ")
    text = re.sub(r"^#ifdef __cplusplus\n.*?^#endif", "", text, flags=re.S | re.M)
    text = re.sub(r"__attribute__\(\((?:[^()]|\([^()]*\))*\)\)", "", text)
    code, macros = [], {}
    for line in text.split("\n"):
        if not line.lstrip().startswith("#"):
            code.append(line)
            continue
        m = re.match(r"\s*#\s*define\s+(\w+)(\()?(.*)", line)
        if m:
            macros[m[1]] = (bool(m[2]), m[3].strip())
    # Bare's own words for those attributes: BARE__FORMAT(1, 2)
    return re.sub(r"\bBARE__FORMAT\w*(?:\([^()]*\))?", "", "\n".join(code)), macros


def _constants(macros):
    table = {c.name: c for c in CONSTANTS}
    out = []
    for name, (is_function, text) in macros.items():
        if name.startswith(("BARE__", "bare__")) or name in IGNORED:
            continue
        if name in table:
            out.append(table.pop(name))
        elif not is_function and re.fullmatch(r"\d+", text):
            out.append(Constant(name, "int", int(text)))
        else:
            raise ValueError(f"bare.h has a new macro, {name}: add it to CONSTANTS or IGNORED in bindings/generator/constants.py")
    if table:
        raise ValueError(f"bindings/generator/constants.py has what bare.h doesn't: {', '.join(table)}")
    return out


class _Reader:
    def __init__(self, model):
        self.m = model
        self.enum_names, self.struct_names, self.callback_names = set(), set(), set()

    def read(self, tree):
        for node in tree.ext:
            if isinstance(node, c_ast.Typedef):
                if node.coord.line > PRELUDE.count("\n"):
                    self.typedef(node)
            elif isinstance(node.type, c_ast.FuncDecl):
                self.function(node)
            elif isinstance(node.type, c_ast.Enum):
                self.enum(None, node.type)
            else:
                raise ValueError(f"bare.h: don't know what to do with {node.name or type(node.type).__name__}")

    def typedef(self, node):
        inner = node.type.type if isinstance(node.type, c_ast.TypeDecl) else node.type
        if isinstance(inner, c_ast.Struct):
            self.struct_names.add(node.name)
            fields = [Field(d.name, self.type(d.type, f"{node.name}_{d.name}")) for d in inner.decls or []]
            self.m.structs.append(Struct(node.name, fields, inner.decls is None))
        elif isinstance(inner, c_ast.Enum):
            self.enum_names.add(node.name)
            self.enum(node.name, inner)
        elif isinstance(inner, c_ast.PtrDecl) and isinstance(inner.type, c_ast.FuncDecl):
            self.callback(node.name, inner.type)
        elif isinstance(inner, c_ast.IdentifierType):
            self.m.aliases[node.name] = " ".join(inner.names)
        else:
            raise ValueError(f"bare.h: don't know what kind of type {node.name} is")

    def enum(self, name, node):
        values, following = [], 0
        for e in node.values.enumerators:
            if e.value is not None:
                following = _number(e.value)
            values.append((e.name, following))
            following += 1
        self.m.enums.append(Enum(name, values))

    def params(self, node, owner):
        params = node.args.params if node.args else []
        if len(params) == 1 and params[0].name is None:
            return []                                           # (void)
        return [Field(p.name, self.type(p.type, f"{owner}_{p.name}")) for p in params]

    def callback(self, name, node):
        self.callback_names.add(name)
        self.m.callbacks.append(Callback(name, self.type(node.type, name), self.params(node, name)))

    def function(self, node):
        decl = node.type
        if decl.args and any(isinstance(p, c_ast.EllipsisParam) for p in decl.args.params):
            self.m.variadic.append(node.name)
            return
        self.m.functions.append(Function(node.name, self.type(decl.type, node.name), self.params(decl, node.name)))

    def type(self, node, owner):
        """`owner` names a callback whose type is written in place."""
        if isinstance(node, c_ast.PtrDecl):
            if isinstance(node.type, c_ast.FuncDecl):
                self.callback(owner, node.type)
                return Type("callback", owner)
            return Type("pointer", to=self.type(node.type, owner))
        if isinstance(node, c_ast.ArrayDecl):
            return Type("array", to=self.type(node.type, owner), count=_number(node.dim))
        const = "const" in node.quals
        inner = node.type
        name = inner.name if isinstance(inner, (c_ast.Struct, c_ast.Enum)) else " ".join(inner.names)
        if isinstance(inner, c_ast.Struct) or name in self.struct_names:
            return Type("struct", name, const=const)
        if name in self.enum_names:
            return Type("enum", name, const=const)
        if name in self.callback_names:
            return Type("callback", name)
        if name in ("void", "bool"):
            return Type(name, name, const=const)
        if name in ("float", "double"):
            return Type("float", name, const=const)
        if name in INTS or name in self.m.aliases:
            return Type("int", name, const=const)
        raise ValueError(f"bare.h: unknown type {name} in {owner}")


def _number(node):
    if isinstance(node, c_ast.Constant):
        return int(node.value.rstrip("uUlL"), 0)
    if isinstance(node, c_ast.UnaryOp) and node.op == "-":
        return -_number(node.expr)
    if isinstance(node, c_ast.BinaryOp) and node.op in "+-":     # extra_targets[BARE_MAX_TARGETS - 1]
        return _number(node.left) + _number(node.right) * (1 if node.op == "+" else -1)
    raise ValueError(f"bare.h: a number was expected at line {node.coord}")
