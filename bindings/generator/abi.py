"""bindings/abi/abi.c: a program that prints how the C compiler lays bare.h out, for the languages to compare with."""
from .exports import NOTE

HEAD = f"""/* {NOTE}
 *
 * Prints how this compiler lays bare.h out, a fact on each line, for the
 * tests of the other languages to compare with their own. */
#include "bare.h"
#include <stddef.h>
#include <stdio.h>

#define SIZE(type)          printf("size " #type " %u\\n", (unsigned)sizeof(type))
#define OFFSET(type, field) printf("offset " #type "." #field " %u\\n", (unsigned)offsetof(type, field))
#define VALUE(name, value)  printf("value " name " %.17g\\n", (double)(value))

"""


def write(model):
    structs = {s.name: s for s in model.structs}
    parts = []          # functions of their own: one with everything is slow to compile
    for s in model.structs:
        if not s.opaque:
            parts.append([f"SIZE({s.name});"] + [f"OFFSET({s.name}, {f.name});" for f in s.fields])
    for e in model.enums:
        parts.append([f'VALUE("{n}", {n});' for n, _ in e.values])
    for c in model.constants:
        if c.type in structs:
            parts.append([f"{c.type} c = {c.name};"] + [f'VALUE("{c.name}{path}", c{path});' for path in leaves(structs, structs[c.type])])
        elif c.type.endswith("]"):
            parts.append([f"float c[] = {{ {c.name} }};"] + [f'VALUE("{c.name}[{i}]", c[{i}]);' for i in range(len(c.value))])
        else:
            parts.append([f'VALUE("{c.name}", {c.name});'])
    out = [HEAD]
    for i, lines in enumerate(parts):
        out.append(f"static void part{i}(void) {{\n" + "".join(f"    {line}\n" for line in lines) + "}\n\n")
    out.append("int main(void) {\n" + "".join(f"    part{i}();\n" for i in range(len(parts))) + "    return 0;\n}\n")
    return {"abi/abi.c": "".join(out)}


def leaves(structs, s, path=""):
    """The path of every number in a struct: .color.r, .bezier[2]"""
    for f in s.fields:
        here = f"{path}.{f.name}"
        if f.type.kind == "struct":
            yield from leaves(structs, structs[f.type.name], here)
        elif f.type.kind == "array":
            yield from (f"{here}[{i}]" for i in range(f.type.count))
        else:
            yield here
