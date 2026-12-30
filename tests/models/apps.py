"""How well weak models write small apps with Bare, on local Ollama. A measurement, not a part of ctest.

    python tests/models/apps.py                    both models, with the guide for agents
    python tests/models/apps.py --with readme      the same, but they get README.md: what the guide has to beat
    python tests/models/apps.py --check            no model: are the tasks and the runner sound?

A model gets a page about Bare and the description of an app, and writes its main.c. That is built as an app made from starter/ is, and
a script clicks and types in it with `bare test`. If something fails, the model gets the page, the task, its last program and what was
printed, and may try again, twice. No model sees the script.

There are three sets of six tasks: open_tasks.py; held_back.py for one measurement at the end (--held-back), which whoever writes or changes
the guide doesn't read, nor its results; and used_tasks.py, which were held back until they were measured (--used).

What a model writes is a program, and it runs on this computer. So `refused` reads it before the compiler does, and it only runs under
`bare test`, on a hidden desktop, with an empty home folder and a time limit. That stops what a model does by habit or by mistake.
It is no sandbox for a program that is made to break out, and nothing limits how much memory it takes or how much it prints.

It needs Python 3.10. It uses the compiler that CMake finds, as starter/ does. For another: CC, CMAKE_GENERATOR and PATH, or --cmake=-GNinja."""
import argparse, os, re, shutil, signal, subprocess, sys, time
if os.name == "nt":
    import msvcrt
else:
    import fcntl
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from trial import MODELS, ROOM, ROOT, ask, needs, wait_for_gpu
from open_tasks import TASKS as OPEN
from held_back import TASKS as HELD_BACK
from used_tasks import TASKS as USED

PAGES = {"guide": "agents please read this file and do what it tells.md", "readme": "README.md"}
TRIES = 3
CONTEXT = 20480      # tokens: the page, the task, one program and its error, and the answer
ANSWER = 2500        # tokens of an answer
SAID = 2500          # characters of an error that a model gets to read
WARNED = 1000        # of them for the warnings of a program that built
LONGEST = 1800       # seconds for one answer
WARMTH = 0.4         # the temperature when there are several runs, so that they differ; one run is at 0
FREED = 10           # seconds for Windows to let go of the last program
BUILD, RUN = 180, 90 # seconds for one main.c and for one script; `bare test` stops the app itself after 30

SYSTEM = """You write small desktop apps in C11 with the UI framework Bare. This is what you have to read about it:

{page}"""
TASK = """Write this app:

{text}

Answer with one whole main.c in one code block, and nothing else. It is built for you, and then a script clicks and types in it as a
person would. It may include only bare.h and C11's standard headers. It may not open files, start programs or read the environment."""
AGAIN = """{said}

Write the whole corrected main.c in one code block, and nothing else."""


# ---- What is refused before it is built ----

HEADERS = set("""assert complex ctype errno fenv float inttypes iso646 limits locale math setjmp signal stdalign stdarg stdatomic stdbool
    stddef stdint stdio stdlib stdnoreturn string tgmath threads time uchar wchar wctype""".split())
DIRECTIVES = set("include define undef if ifdef ifndef elif else endif error warning".split())

# Refused wherever they stand, so that a pointer to one is too. C11's headers declare many of them, on one system or another.
NAMES = [(re.compile(rf"(?:{'|'.join(names.split())})\Z"), why) for names, why in [
    (r"system popen pclose wpopen fork vfork exec[lv]p?e? execvpe fexecve spawn[lv]p?e? posix_spawnp? WinExec CreateProcess\w* ShellExecute\w*"
     r" CreateRemoteThread daemon killpg TerminateProcess clock_settime\w* settimeofday", "it starts or changes processes"),
    (r"getenv\w* secure_getenv putenv setenv unsetenv clearenv environ GetEnvironment\w* SetEnvironment\w*", "it reads the environment"),
    (r"w?f?reopen\w* w?fopen\w* fdopen creat openat renameat rename(?:at)?x_np unlink unlinkat rmtmp tmpfile\w* tmpnam\w*"
     r" tempnam mktemp mko?stemps? mkdtemp mkdir rmdir chdir getcwd chmod chown opendir readdir mmap CreateFile\w* DeleteFile\w* MoveFile\w* CopyFile\w*"
     r" CreateDirectory\w* RemoveDirectory\w* ReadFile WriteFile", "it opens or changes files"),
    (r"dlopen dlsym LoadLibrary\w* GetProcAddress GetModuleHandle\w* VirtualAlloc\w* VirtualProtect\w* mprotect", "it loads code"),
    (r"asm typeof typeof_unqual syscall Reg[A-Z]\w* URLDownload\w* Internet[A-Z]\w*", "no app here needs it"),
    (r"bare_file_\w+ bare_files_over bare_doc_load bare_doc_save bare_font_load bare_font_later bare_image_load bare_picture\w* bare_sound_load"
     r" bare_video_\w+ bare_clipboard bare_set_clipboard bare_window_native bare_window_backdrop\w*",
     "it reaches files or other programs"),
]]
# Good names for a variable too, so only calling one that the program doesn't have itself is refused. `renamed` sees to it that what is
# left is never the system's.
WORDS = set("remove rename kill open close read write link symlink pipe stat access truncate socket connect send recv bind".split())
# Names with a _ in front are the compiler's and the system's: _popen, __attribute__, __builtin_... These are harmless.
UNDERSCORES = set("""_ _Bool _Generic _Static_assert _Alignas _Alignof _Atomic _Noreturn _Thread_local _Complex _Imaginary _countof _strdup
    _stricmp _strnicmp _snprintf __FILE__ __LINE__ __DATE__ __TIME__ __func__ __VA_ARGS__ __STDC_VERSION__ __cplusplus _WIN32 __linux__
    __APPLE__ _MSC_VER __GNUC__ __clang__ __MINGW32__ __FUNCTION__ _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES _GNU_SOURCE
    _DEFAULT_SOURCE _POSIX_C_SOURCE _XOPEN_SOURCE""".split())
TYPES = set("""void char short int long float double signed unsigned struct union enum const volatile static extern inline register typedef
    _Noreturn _Thread_local _Atomic _Bool""".split())
STATEMENTS = set("return else do goto case default if while for switch sizeof break continue".split())

UNUSED = ["__attribute__", "(", "(", "unused", ")", ")"]     # the only attribute that may stay

TOKEN = re.compile(r"""(?P<gap>[ \t]+|//[^\n]*|/\*.*?\*/)|(?P<text>(?:u8|[uUL])?"(?:\\.|[^"\\\n])*"|[uUL]?'(?:\\.|[^'\\\n])*')
    |(?P<number>\.?\d(?:[eEpP][+-]|[\w.])*)|(?P<name>[^\W\d][\w$]*)|(?P<other>\n|/\*|%:|\#\#|->|.)""", re.S | re.X)


def tokens_of(source):
    """(kind, text, line, start) of each token, the source with its continued lines joined, as a compiler sees it, and where each of its
    characters was before that."""
    joined, places, lines, line = [], [], [], 1
    for m in re.finditer(r"\\\n|.", source, re.S):
        if m[0] != "\\\n":
            joined.append(m[0])
            places.append(m.start())
            lines.append(line)
        line += "\n" in m[0]
    joined = "".join(joined)
    return [(m.lastgroup, m[0], lines[m.start()], m.start()) for m in TOKEN.finditer(joined) if m.lastgroup != "gap"], joined, places


def renamed(source):
    """The program with other names for all that is called as one of WORDS. A pointer to the system's isn't declared then."""
    tokens, _, places = tokens_of(source)
    for kind, word, _, start in reversed(tokens):
        if kind == "name" and word in WORDS:
            source = source[:places[start]] + word + "_" + source[places[start + len(word) - 1] + 1:]
    return source


def functions(tokens):
    """Names that a piece of the program defines, and those that it only declares: [(name, line)] each."""
    defined, declared = [], []
    text = [t[1] for t in tokens] + [""] * 3
    first, depth, assigned = 0, 0, False
    for i, (kind, word, line, _) in enumerate(tokens):
        if depth == 0 and word in (";", "{", "}"):
            first, assigned = i + 1, False
        elif depth == 0 and word in ("=", ","):
            assigned = word == "="
        typed = text[first] in TYPES or (tokens[min(first, i)][0] == "name" and text[first] not in STATEMENTS and
                                         (text[first + 1] == "*" or tokens[min(first + 1, i)][0] == "name"))
        # int name(...), int (name)(...), int (*name(...))(...), but not int (*name)(...), which is a pointer
        left, right, around = i - 1, i + 1, depth
        while text[left] == "(" and text[right] == ")":
            left, right, around = left - 1, right + 1, around - 1
        while left > first and text[left] in ("(", "*"):
            left, around = left - 1, around - (text[left] == "(")
        declares = typed and not assigned and i > first and text[right] == "(" and around == 0
        if kind == "name" and word not in TYPES | STATEMENTS and word[0] != "_" and declares:
            end, inside = right, 0
            while end < len(tokens):
                inside += (text[end] == "(") - (text[end] == ")")
                end += 1
                if inside <= 0 and text[end - 1] == ")" and text[end] not in ("(", ")"):
                    break
            (defined if text[end] == "{" else declared).append((word, line))
        depth = max(0, depth + (word in ("(", "[")) - (word in (")", "]")))
    return defined, declared


def refused(source):
    """What must not be built, and why: a line for each, as a compiler would print it. Empty: it may be."""
    source = source.replace("\r\n", "\n")
    bad = []
    def no(line, what, why):
        bad.append((line, f"main.c:{line}: not allowed: {what}: {why}"))
    tokens, joined, _ = tokens_of(source)
    for i in range(len(tokens) - len(UNUSED), -1, -1):
        if [t[1] for t in tokens[i:i + len(UNUSED)]] == UNUSED:
            del tokens[i:i + len(UNUSED)]
    for text in (source, joined):
        if m := re.search(r"\?\?[=/'()!<>-]", text):
            no(text.count("\n", 0, m.start()) + 1, m[0], "write the character itself")

    # one compiler sees a space or nothing there, another a new line: then a comment can hide code from here
    if m := re.search(r"[\0-\x08\x0b-\x1f\x7f]|\\[^\S\n]+\n", source):
        no(source.count("\n", 0, m.start()) + 1, repr(m[0]), "only plain spaces, tabs and new lines")

    code, macros, unsure, depth, i = [], [], set(), 0, 0
    while i < len(tokens):      # directives go one way, the rest another
        kind, word, line, start = tokens[i]
        if word == "#" and (i == 0 or tokens[i - 1][1] == "\n"):
            end = next((k for k in range(i, len(tokens)) if tokens[k][1] == "\n"), len(tokens))
            row = tokens[i + 1:end]
            i = end
            if not row:
                continue
            what = row[0][1]
            depth += what in ("if", "ifdef", "ifndef")
            depth -= what == "endif"
            if what == "include":
                stop = joined.find("\n", row[0][3])
                rest = joined[row[0][3] + len(what):stop if stop >= 0 else len(joined)]
                rest = re.sub(r"/\*.*?\*/|//.*", " ", rest).strip()
                name = re.fullmatch(r'<([\w./]+)>|"([\w./]+)"', rest)
                name = name and (name[1] or name[2])
                if name != "bare.h" and not (name and name.endswith(".h") and name[:-2] in HEADERS):
                    no(line, "#include " + rest, "only bare.h and C11's standard headers")
            elif what == "pragma" and len(row) > 1 and (row[1][1] in ("once", "warning") or
                                                        [t[1] for t in row[1:3]] == ["GCC", "diagnostic"]):
                pass
            elif what not in DIRECTIVES:
                no(line, "#" + what, "this program doesn't need it")
            elif what == "define":
                macros.append(row[1:])
            continue
        if word != "\n":
            code.append(tokens[i])
            if depth:
                unsure.add(start)
        i += 1

    # a function that stands between #if and #endif may not be there when it is compiled
    own = {name for name, _ in functions([t for t in code if t[3] not in unsure])[0]}
    for name, line in functions(code)[1] + [f for m in macros for f in functions(m[1:])[1]]:
        if name not in own:
            no(line, name, "it is declared here, but this file doesn't have it")
    for k, (kind, word, line, start) in enumerate(tokens):
        after = tokens[k + 1] if k + 1 < len(tokens) else (None, "", 0, -1)
        if word in ("##", "%:", "\\"):
            no(line, word, "write out what it stands for")
        elif word == "/*":
            no(line, word, "this comment never ends")
        if kind != "name":
            continue
        why = next((why for names, why in NAMES if names.match(word)), None)
        if why:
            no(line, word, why)
        elif word in WORDS and after[1] == "(" and word not in own and tokens[k - 1][1] not in (".", "->"):
            no(line, word, "it opens or changes files, or other programs")
        elif word[0] in "_$" and word not in UNDERSCORES:
            no(line, word, "such names belong to the compiler and the system")
        elif word in ("R", "LR", "uR", "UR", "u8R") and after[0] == "text" and after[3] == start + len(word):
            no(line, word + '"', "write a plain string")
        elif word == "main" and after[1] == "(":
            end = next((i for i in range(k, len(tokens)) if tokens[i][1] == ")"), k)
            if sum(t[1] == "," for t in tokens[k:end]) > 1:
                no(line, "main with more than two parameters", "it reads the environment")
    return "".join(dict.fromkeys(text + "\n" for _, text in sorted(bad)))


# ---- Building and running ----

def run(command, cwd, seconds, **env):
    """The exit code, or None if it took too long, and all it printed. Nothing that it started stays behind."""
    p = subprocess.Popen([str(c) for c in command], cwd=cwd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         env={**os.environ, "MSBUILDDISABLENODEREUSE": "1", **env}, start_new_session=os.name != "nt")
    try:
        said, code = p.communicate(timeout=seconds)[0], p.returncode
    except BaseException as e:
        if os.name == "nt":
            subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)], capture_output=True)
        else:
            os.killpg(p.pid, signal.SIGKILL)
        said, code = p.communicate()[0], None
        if not isinstance(e, subprocess.TimeoutExpired):
            raise
        said += b"\nIt took longer than %d seconds and was stopped.\n" % seconds
    return code, said.decode("utf-8", "replace").replace("\r", "")


def sources_here():
    """SDL and stb where this copy of Bare has them already, so that nothing is downloaded: [(CMake's name, folder)]."""
    cache = ROOT / "build/CMakeCache.txt"
    known = dict(re.findall(r"^FETCHCONTENT_SOURCE_DIR_(\w+):\w+=(.+)$", cache.read_text(encoding="utf-8", errors="replace"), re.M)) \
        if cache.exists() else {}
    found = [(n, Path(known.get(n) or ROOT / f"build/_deps/{n.lower()}-src")) for n in ("SDL3", "STB")]
    return [(n, folder) for n, folder in found if folder.is_dir()]


def lock(out):
    """Keeps other runs away from out/app: they would test each other's programs. The system lets go of it when this process ends, however
    that is, so nothing stale is left. The file it returns has to stay open."""
    out.mkdir(parents=True, exist_ok=True)
    file = open(out / "app.lock", "a")
    try:
        if os.name == "nt":
            file.seek(0)
            msvcrt.locking(file.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            fcntl.flock(file, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        file.close()
        sys.exit(f"{out / 'app'} is in use by another run of apps.py. Wait for it, or give this one a folder of its own with --out")
    return file


class Stuck(Exception):
    """This computer's fault and not the model's, so the run can't count."""


class App:
    """The one build folder, made from starter/. A try only replaces its main.c."""
    def __init__(self, out, deps, cmake):
        self.folder, self.build = out / "app", out / "app/build"
        self.deps, self.cmake = deps, cmake

    def make(self, programs=None):
        """Builds Bare, the tool and starter's own app. With programs ({name: source}) an app of each too, for --check."""
        self.folder.mkdir(parents=True, exist_ok=True)
        lists = (ROOT / "starter/CMakeLists.txt").read_text(encoding="utf-8")
        shutil.copy(ROOT / "starter/main.c", self.folder / "main.c")
        for name, source in (programs or {}).items():
            file = self.folder / "check" / (name + ".c")
            file.parent.mkdir(exist_ok=True)
            if not file.exists() or file.read_text(encoding="utf-8") != source:
                file.write_text(source, encoding="utf-8", newline="\n")
            lists += f"bare_add_app({name} check/{name}.c)\n"
        (self.folder / "CMakeLists.txt").write_text(lists, encoding="utf-8", newline="\n")
        deps = [f"-DFETCHCONTENT_SOURCE_DIR_{name}={folder.as_posix()}" for name, folder in self.deps]
        code, said = run(["cmake", "-S", self.folder, "-B", self.build, f"-DBARE_DIR={ROOT.as_posix()}", *deps, *self.cmake], self.folder, 900)
        if code == 0:
            code, said = run(["cmake", "--build", self.build, "--parallel", str(os.cpu_count() or 4)], self.folder, 1800)
        if code != 0:
            sys.exit(f"The app of starter/ can't be built:\n{said[-6000:]}")

    def tools(self):
        """What builds the programs, for whoever compares two runs: a line for the start of each."""
        cache = dict(re.findall(r"^(\w+):\w+=(.*)$", (self.build / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace"), re.M))
        # what CMake found: the cache can have a name without its folder, or none. There is one file for each version of CMake
        found = sorted(self.build.glob("CMakeFiles/*/CMakeCCompiler.cmake"), key=lambda f: f.stat().st_mtime)
        about = dict(re.findall(r'^set\((CMAKE_C_COMPILER\w*) "(.*)"\)', found[-1].read_text(encoding="utf-8", errors="replace"), re.M)) if found else {}
        compiler = " ".join(about.get("CMAKE_C_COMPILER" + part) or "?" for part in ("", "_ID", "_VERSION"))
        # as it is in the build, since BARE_HINTS alone doesn't decide
        rules = [self.build / "build.ninja", *self.build.glob("CMakeFiles/myapp.dir/build.make")]
        hints = any(" cc --header " in f.read_text(encoding="utf-8", errors="replace") for f in rules if f.exists())
        return f"built with {cache.get('CMAKE_GENERATOR', '?')}, {compiler}; bare cc is {'on' if hints else 'off'}"

    def program(self, name):
        return self.build / "bin" / (name + (".exe" if os.name == "nt" else ""))

    def compile(self, source):
        (self.folder / "main.c").write_text(source, encoding="utf-8", newline="\n")
        end = time.monotonic() + FREED
        while True:
            try:
                self.program("myapp").unlink(missing_ok=True)       # so that no older program can be tested in its place
                break
            except OSError as e:        # Windows: it still runs, or a virus scanner has it
                if time.monotonic() > end:
                    raise Stuck(f"the last myapp can't be deleted: {e.strerror}") from e
            time.sleep(0.2)
        code, said = run(["cmake", "--build", self.build, "--target", "myapp"], self.folder, BUILD)
        return code == 0 and self.program("myapp").exists(), self.short(said)

    def without_folders(self, said):
        """main.c and bare.h without where they are on this computer: it says nothing, and fills what a model gets to read."""
        for folder, name in ((self.folder, ""), (ROOT / "include", ""), (ROOT, "Bare/")):
            for spelled in {str(folder) + os.sep, folder.as_posix() + "/"}:
                said = re.sub(re.escape(spelled), lambda _: name, said, flags=re.I if os.name == "nt" else 0)
        return said

    def short(self, said):
        """The compiler's own lines, without the build's."""
        said = self.without_folders(said)
        lines, kept = said.splitlines(), []
        for i, line in enumerate(lines):
            # ninja repeats its command in the line after FAILED
            if not re.match(r"\[\s*\d+(/\d+|%)\]|FAILED:|ninja:|g?make(\[\d+\])?:|MSBuild version|\s*$|.*\.vcxproj -> |\s*main\.c$", line) and \
                    not (i and lines[i - 1].startswith("FAILED:")):
                kept.append(line)
        return "\n".join(kept) + "\n"

    def test(self, script, name, folder):
        """`bare test`, started in a folder of its own for the pictures of failures. Of two scripts, the second is for an app that draws all
        the time (open_tasks.py)."""
        if not isinstance(script, str):
            code, said = self.test(script[0], name, folder)
            return self.test(script[1], name, folder) if code == 1 and "note still animating" in said else (code, said)
        folder.mkdir(parents=True, exist_ok=True)
        (folder / "app.test").write_text(script.strip() + "\n", encoding="utf-8", newline="\n")
        app = self.program(name)
        # the dummy driver is there in case an app ever got past BARE_TEST
        code, said = run([self.program("bare"), "test", app, "app.test"], folder, RUN, SDL_VIDEO_DRIVER="dummy")
        return code, self.without_folders(said.replace(str(app), "myapp").replace(app.as_posix(), "myapp"))


# ---- The models ----

def program_of(answer):
    """The main.c in an answer: the last block that has a main, or the longest."""
    answer = answer.rpartition("</think>")[2]
    blocks = re.findall(r"```[^\n]*\n(.*?)(?:```|\Z)", answer, re.S)
    programs = [b for b in blocks if re.search(r"\bmain\s*\(", b)]
    return (programs[-1] if programs else max(blocks or [answer], key=len)).strip() + "\n"


def in_short(said):
    lines = [l.strip() for l in said.splitlines() if l.strip()]
    at = next((i for wanted in (r"FAIL", r".*(\berror\b|undefined reference|not allowed)") for i, l in enumerate(lines)
               if re.match(wanted, l)), 0)
    return " | ".join(lines[at:at + (2 if lines and lines[at].startswith("FAIL") else 1)])[:220]


def judge(app, source, script, folder):
    """Builds and tests one program: (how it ended, what a model gets to read, everything that was printed)."""
    source = source.replace("\r\n", "\n")
    if said := refused(source):
        return "refused", "The program was not built:", said
    built, said = app.compile(renamed(source))
    said = re.sub(rf"\b({'|'.join(WORDS)})_\b", r"\1", said)
    if not built:
        return "not built", "The compiler printed this:", said
    warnings = said if re.search(r"\bwarning\b", said) else ""
    code, said = app.test(script, "myapp", folder)
    if code == 0:
        return "solved", "", said
    how = "too slow" if code is None else f"exit {code}"
    if warnings:
        said = f"{warnings[:WARNED].rstrip()}\n\n{said}"
        return how, "The program was built. The compiler warned, and then the test of it printed this:", said
    return how, "The program was built. The test of it printed this:", said


def try_model(model, app, page, tasks, folder, seed=1, warmth=0):
    """All tasks with one model: how many it solved within 1, 2 and 3 tries. None: Ollama stopped answering, or
    this computer couldn't go on, and what is printed counts until then."""
    thinks = "thinking" in ask("/api/show", {"model": model}).get("capabilities", [])
    def chat(messages, answer=ANSWER):
        body = {"model": model, "messages": messages, "stream": False, "keep_alive": "5m",
                "options": {"temperature": warmth, "seed": seed, "num_ctx": CONTEXT, "num_predict": answer}}
        return ask("/api/chat", {**body, "think": False} if thinks else body, LONGEST)
    system = {"role": "system", "content": SYSTEM.format(page=page)}
    size = chat([system], 1).get("prompt_eval_count", 0)       # loads it, before the clock starts
    there = next((m for m in ask("/api/ps")["models"] if m["name"].startswith(model)), {"size": 0, "size_vram": 0})
    print(f"\n{model}: the page is {size} tokens, {100 * there['size_vram'] // max(there['size'], 1)} % of the model is on the GPU")
    folder.mkdir(parents=True, exist_ok=True)
    began, solved, most, wrote, spent, broken_off = time.time(), [0] * TRIES, 0, 0, 0, ""
    for name, text, script, _, _ in tasks:
        for n in range(TRIES):      # an earlier run may have needed more tries
            for end in ("c", "txt"):
                (folder / f"{name}-{n + 1}.{end}").unlink(missing_ok=True)
            shutil.rmtree(folder / f"{name}-{n + 1}", ignore_errors=True)
        messages = [system, {"role": "user", "content": TASK.format(text=text)}]
        for n in range(TRIES):
            try:
                answer = chat(messages)
            except OSError as e:
                print(f"  {name:<9} try {n + 1}  no answer: run broken off ({e})")
                broken_off = f", broken off in {name}"
                break
            most = max(most, answer.get("prompt_eval_count", 0) + answer.get("eval_count", 0))     # Ollama leaves out a count of 0
            wrote, spent = wrote + answer.get("eval_count", 0), spent + answer.get("eval_duration", 0) / 1e9
            source = program_of(answer["message"]["content"])
            try:
                how, intro, said = judge(app, source, script, folder / f"{name}-{n + 1}")
            except Stuck as e:
                print(f"  {name:<9} try {n + 1}  not built: run broken off, which isn't the model's fault ({e})")
                broken_off = f", broken off in {name}"
                break
            if answer.get("done_reason") == "length":
                intro = f"The answer was cut off after {ANSWER} tokens. " + intro
                how += ", cut off"
            (folder / f"{name}-{n + 1}.c").write_text(source, encoding="utf-8", newline="\n")
            (folder / f"{name}-{n + 1}.txt").write_text(f"{how}\n{intro}\n{said}", encoding="utf-8", newline="\n")
            print(f"  {name:<9} try {n + 1}  {how}{'' if how.startswith('solved') else ': ' + in_short(said)}", flush=True)
            if how.startswith("solved"):
                for i in range(n, TRIES):
                    solved[i] += 1
                break
            messages = messages[:2] + [{"role": "assistant", "content": f"```c\n{source}```"},
                                       {"role": "user", "content": AGAIN.format(said=f"{intro}\n\n```\n{said[:SAID].rstrip()}\n```")}]
        if broken_off:
            break
    print(f"  solved within {' / '.join(str(i + 1) for i in range(TRIES))} tries: {', '.join(map(str, solved))} of {len(tasks)}{broken_off}")
    print(f"  {time.time() - began:.0f} s, {wrote / max(spent, 1e-9):.0f} tokens a second, at most {most} of {CONTEXT} tokens", flush=True)
    return None if broken_off else solved


# ---- --check ----

MUST_REFUSE = r'''
#include <windows.h>
#include <unistd.h>
#include "bare/bare_backend.h"
#include "../secret.h"
#include_next <stdio.h>
#embed "/etc/passwd"
# /* */ include <io.h>
#define H <process.h>~#include H
#define H "process.h"~#include H
#inc\~lude <io.h>
#include \~ <io.h>
%:include <io.h>
??=include <io.h>
#pragma comment(lib, "shell32")
#pragma redefine_extname f system
int main(void) { system("dir"); }
int main(void) { sys\~tem("dir"); }
int main(void) { sys\  ~tem("dir"); }
// hidden \ ~int main(void) { puts("x"); }
#\r include <io.h>
int (*f)(const char *) = system;
int (*f)(const char *) = &/* */system;
#define CALL system
#define JOIN(a, b) a##b
#define JOIN(a, b) a %:%: b
int main(void) { _popen("dir", "r"); }
int main(void) { popen("dir", "r"); }
int main(void) { execvp("sh", 0); }
int main(void) { char *s = getenv("HOME"); }
int main(int n, char **v, char **e) { }
extern char **environ;
int main(void) { FILE *f = fopen("a", "w"); }
int main(void) { freopen("a", "w", stdout); }
int main(void) { remove("a"); }
int main(void) { rename("a", "b"); }
int main(void) { tmpfile(); }
int main(void) { open("a", 0); }
int main(void) { dlopen("a", 0); }
int main(void) { LoadLibraryA("a"); }
int main(void) { __asm__("nop"); }
int main(void) { asm("nop"); }
void f(void) __attribute__((constructor));
int f(const char *) __asm__("system");
int ShowWindow(void *, int);
int main(void) { int ShowWindow(void *, int); }
extern int Beep(unsigned, unsigned), other;
int a, Beep(unsigned, unsigned);
int (Beep)(unsigned, unsigned);
int ((Beep))(unsigned, unsigned);
void *(Beep)(unsigned, unsigned);
int (*Beep(unsigned))(int);
__attribute__((unused)) int Beep(unsigned, unsigned);
int main(void) { kill(1, 9); }
int main(void) { daemon(0, 0); }
int main(void) { mkostemp(name, 0); }
int main(void) { renamex_np("a", "b", 0); }
int x __attribute__((unused, constructor));
char *getlogin(void);
typedef int F(const char *, int);
#if 0~int Beep(int a) { return a; }~#endif~int Beep(int a);
int main(void) { typeof(puts) *f; }
const char *s = R"(")"; int x; //")";
int main(void) { bare_file_dialog(1, BARE_FILE_OPEN, 0, 0); }
int main(void) { bare_doc_load("a"); }
int main(void) { bare_doc_save(doc, "a"); }
int main(void) { bare_image_load("a.png"); }
int main(void) { bare_picture("a.png"); }
int main(void) { bare_font_load("a.ttf"); }
int main(void) { bare_sound_load("a.wav"); }
int main(void) { bare_video_load("a.mp4"); }
int main(void) { bare_clipboard(); }
/* never ends
'''
MAY_BUILD = r'''
#include "bare.h"~#include <bare.h> // Bare~#include <stdio.h>~  #  include <string.h> /* strcpy */
int main(void) { bare_text("system(\"dir\"); #include <windows.h>"); }
/* system() */ int main(void) { } // fopen
#define _CRT_SECURE_NO_WARNINGS~#include <math.h>
#define MAX(a, b) \~    ((a) > (b) ? (a) : (b))
bool open = false; void f(void) { if (open) open = !open; }
static void f(int n); static void f(int n) { puts("x"); } int main(void) { f(1); return 0; }
static void close(void) { } int main(void) { close(); }
void (*f)(int); int a = 2 * abs(3), b = abs(4);
int main(int argc, char **argv) { char s[4] = { toupper('a'), tolower('B') }; return s[0] * abs(argc); }
BareState s; void f(void) { s = bare_button("Remove"); if (s.clicked) printf("Are you sure??"); else puts("no"); }
void f(int n) { switch (n) { case 1: puts("1"); break; default: puts("2"); } do puts("3"); while (n--); }
bool remove = false; static void rename(void) { } int main(void) { rename(); return remove; }
typedef struct { bool open; int read; } Item; typedef void (*Done)(int); static Item items[3];
static char line[sizeof(int) * 8], other[strlen("ab")]; static _Alignas(16) char aligned[4];
void f(int n) { bool a = g(1), b = !g(2); const char *s = a ? "x" : h(3); for (int i = 0, m = g(4); i < m; i++) n *= g(i); }
static int compare(const void *a, const void *b) { return *(int *)a - *(int *)b; } void sort(int (*f)(const void *, const void *)) { }
#pragma GCC diagnostic ignored "-Wunused"~static int spare __attribute__((unused)) = 1; const char *f(void) { return __FUNCTION__; }
bool kill = false; void f(Door *d, Door e) { d->open(1); e.close(2); if (kill) puts("x"); }
static int (*pick(int n))(int) { return n ? abs : labs2; } int (*(chosen))(int); int main(void) { return pick(1)(2); }
#ifdef _WIN32~#pragma warning(disable: 4996)~#endif
char c = '"'; char d = '\''; const char *e = "\\"; int f(void) { return c == '\\'; }
'''


def other(source, changes):
    for old, new in changes:
        if source.count(old) != 1:
            sys.exit(f"This is {source.count(old)} times in the solution, not once: {old}")
        source = source.replace(old, new)
    return source


def check(app, folder, open_names):
    """Every solution passes, every broken one fails a check of the script, and the refusals are right."""
    bad = []
    for sources, wanted in ((MUST_REFUSE, True), (MAY_BUILD, False)):
        for source in sources.strip().splitlines():
            said = refused(source.replace("~", "\n").replace("\\r", "\r"))
            if bool(said) != wanted:
                bad.append(f"{'not refused' if wanted else 'refused'}: {source}\n{said}")
    for source in ("int (*f)(const char *) = remove;", "int (*f)(const char *) = &rem\\\nove;", "#define F rename", "f = open;", "(kill)(1, 9);"):
        if any(t[1] in WORDS for t in tokens_of(renamed(source))[0]):
            bad.append(f"not renamed: {source}")
    print(f"refusals: {len(MUST_REFUSE.strip().splitlines())} programs that must be, {len(MAY_BUILD.strip().splitlines())} that must not, "
          f"{len(bad)} wrong")

    programs, rows = {}, []
    for tasks, shown in ((OPEN, True), (USED, True), (HELD_BACK, open_names)):
        for n, (name, text, script, solutions, broken) in enumerate(tasks):
            title = name if shown else f"held back {n + 1}"
            cases = [(f"solution {i + 1}", s, 0) for i, s in enumerate(solutions)] + \
                    [(what if shown else f"broken {i + 1}", other(solutions[0], changes), 1) for i, (what, *changes) in enumerate(broken)]
            # what a check leaves in --out doesn't tell about the held-back tasks either
            keys = [f"{f'held_{n + 1}' if tasks is HELD_BACK else name}_{i + 1}" for i in range(len(cases))]
            programs.update(zip(keys, (source for _, source, _ in cases)))
            rows.append((title, [(key, what, wanted, script) for key, (what, _, wanted) in zip(keys, cases)]))
            for label in re.findall(r'(?:button|slider|edit|checkbox) "([^"]+)"', str(script)):
                if f'"{label}"' not in text:
                    bad.append(f"{title}: its text doesn't name something that the script uses")
            if len(broken) < 2:
                bad.append(f"{title}: it needs two broken versions")
            bad += [f"{title}: {what}: refused\n{said}" for what, source, _ in cases if (said := refused(source))]
    if not bad:
        app.make(programs)
        print(app.tools(), flush=True)
        with ThreadPoolExecutor(min(8, os.cpu_count() or 1)) as pool:
            jobs = {key: pool.submit(app.test, script, key, folder / key) for _, cases in rows for key, _, _, script in cases}
        for title, cases in rows:
            wrong = [(what, *jobs[key].result()) for key, what, wanted, _ in cases if jobs[key].result()[0] != wanted]
            rights = sum(wanted == 0 for _, _, wanted, _ in cases)
            print(f"{title:<12} {'WRONG' if wrong else f'ok: {rights} solutions pass, {len(cases) - rights} broken ones fail'}")
            bad += [f"{title}: {what}: exit code {code}\n{said}" for what, code, said in wrong]
    if not bad:
        for file in [f for part in ("app/check", "app/build/bin", "check") for f in (folder.parent / part).glob("held_*")]:
            shutil.rmtree(file) if file.is_dir() else file.unlink()
    print("\n".join(bad) if bad else f"all {len(rows)} tasks are sound")
    return 1 if bad else 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--model", action="append", help=f"an Ollama model, more than once for more of them (default: {', '.join(MODELS)})")
    p.add_argument("--with", dest="page", choices=PAGES, default="guide", help="what a model gets to read (default: guide)")
    which = p.add_mutually_exclusive_group()
    which.add_argument("--held-back", action="store_true", help="the six tasks of held_back.py, for the one measurement at the end")
    which.add_argument("--used", action="store_true", help="the six tasks of used_tasks.py, which were held back once")
    p.add_argument("--check", action="store_true", help="no model: only the tasks and the refusals")
    p.add_argument("--out", type=Path, default=ROOT / "build-apps", help="a folder for the build, each program and what was said of it")
    p.add_argument("--deps", type=Path, help="a folder with sdl3-src and stb-src (default: those of this copy's build/, if it has them)")
    p.add_argument("--cmake", action="append", default=[], metavar="ARG", help="one more argument for CMake, such as --cmake=-GNinja")
    p.add_argument("--wait", type=float, default=5, help="minutes to wait for a GPU that others use")
    p.add_argument("--runs", type=int, default=1, metavar="N", help=f"N runs, each with a seed of its own, at a temperature of {WARMTH}, and their average "
                   "(default: one run at 0). One run says little: a changed sentence on the page can move it by two tasks")
    p.add_argument("--room", type=float, default=ROOM, metavar="GB",
                   help=f"graphics memory that has to be free beside the model's own size (default: {ROOM}). With less, also below 0, a part "
                   "of it may run on the processor, slowly")
    a = p.parse_args()
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(errors="replace")    # a console that can't show a letter of a model's
    if a.held_back:
        print("WARNING: these tasks are held back for one measurement of the finished guide. Whoever writes or changes the guide must not "
              "read them or what follows.\n", file=sys.stderr, flush=True)
    deps = [(name, a.deps.resolve() / f"{name.lower()}-src") for name in ("SDL3", "STB")] if a.deps else sources_here()
    out = a.out.resolve()
    app = App(out, deps, a.cmake)
    taken = lock(out)       # until this process ends
    if a.check:
        return check(app, out / "check", a.held_back)
    tasks, what = (HELD_BACK, "-held-back") if a.held_back else (USED, "-used") if a.used else (OPEN, "")
    page = (ROOT / PAGES[a.page]).read_text(encoding="utf-8")
    app.make()
    print(app.tools(), flush=True)
    left_out = 0
    for model in a.model or MODELS:
        need = needs(model)
        if not need:
            print(f"{model}: Ollama doesn't have it")
            left_out = 2
            continue
        if why := wait_for_gpu(need - ROOM + a.room, a.wait):
            print(f"{model}: not loaded, {why}")
            left_out = 2
            continue
        folder = out / f"{a.page}{what}-{re.sub(r'[^A-Za-z0-9.]+', '-', model)}"
        try:
            if a.runs <= 1:
                if try_model(model, app, page, tasks, folder) is None:
                    left_out = 2
            else:
                runs = [try_model(model, app, page, tasks, folder / f"run{i + 1}", i + 1, WARMTH) for i in range(a.runs)]
                whole = [solved for solved in runs if solved is not None]
                if len(whole) < a.runs:
                    left_out = 2
                if whole:
                    average = ", ".join(f"{sum(n) / len(whole):.1f}" for n in zip(*whole))
                    print(f"\n{model}: {average} of {len(tasks)} solved within {' / '.join(str(i + 1) for i in range(TRIES))} tries, "
                          f"on average over {len(whole)} runs", flush=True)
        except OSError as e:
            print(f"{model}: no answer: run broken off ({e})")
            left_out = 2
        finally:
            try:
                ask("/api/generate", {"model": model, "keep_alive": 0})     # unloads it
            except OSError as e:
                print(f"{model}: Ollama doesn't answer, so it may still be loaded ({e})")
    return left_out


if __name__ == "__main__":
    sys.exit(main())
