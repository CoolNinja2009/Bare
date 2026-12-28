"""Which functions bare_shared lets out: those of bare.h, and nothing of SDL or of Bare's insides. One list per linker."""

NOTE = "written by bindings/generate.py from include/bare.h: don't edit"


def write(model):
    names = sorted([f.name for f in model.functions] + model.variadic)
    lines = "".join(f"    {n}\n" for n in names)
    return {
        "exports/bare_shared.def": f"; {NOTE}\nEXPORTS\n{lines}",
        "exports/bare_shared.map": f"/* {NOTE} */\n{{\nglobal:\n" + "".join(f"    {n};\n" for n in names) + "local:\n    *;\n};\n",
        "exports/bare_shared.exp": f"# {NOTE}\n" + "".join(f"_{n}\n" for n in names),
    }
