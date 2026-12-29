"""How well weak models write scripts for `bare test`, on local Ollama. A measurement, not a part of ctest.

    python tests/models/trial.py               both models
    python tests/models/trial.py --check       no model: are the tasks sound? Each has a script here that passes, and notices the breaks

A model gets the first part of docs/TESTING.md, what `bare tree` prints for tests/apps/form.c, and a task. Its script runs with
`bare test`. If that fails, it gets the output and may try again, twice. A script that passes also runs on forms with one thing broken
(break=NAME). It counts only if it fails on each of them, or it doesn't test what was asked. No model is told about those.

What a model writes is only ever given to `bare test` as a script. Nothing else of it runs."""
import argparse, json, os, re, subprocess, sys, tempfile, time, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OLLAMA = os.environ.get("BARE_OLLAMA", "http://127.0.0.1:11434")   # another server, with models of its own
MODELS = ["qwen3:14b", "llama3.2:3b"]
TRIES = 3
CONTEXT = 12288      # tokens: the page, the tree and three tries
BUSY = 40            # %: a GPU that others use more than this is left alone
ROOM = 1.5           # GB that a model needs beside its own size: the context

# name, what is asked, breaks that a script must notice, a script that does it
TASKS = [
    ("save", "Save can't be clicked while the field Name is empty. Once a name is typed it can, and a click on it shows the text Saved.",
     ["save-enabled", "save"],
     'expect #save disabled\ntype "Ada" in #name\nexpect #save enabled\nclick #save\nexpect text "Saved"'),
    ("checkbox", "The checkbox News is off when the app starts, and a click turns it on.",
     ["news-on", "news"],
     'expect checkbox "News" unchecked\nclick checkbox "News"\nexpect checkbox "News" checked'),
    ("delete", "The Delete button beside Todo 1 removes Todo 1. Todo 0 and Todo 2 stay.",
     ["delete", "delete-other", "delete-all"],
     'expect text "Todo 1"\nclick button "Delete" in #todo[1]\nexpect text "Todo 1" gone\nexpect text "Todo 0"\nexpect text "Todo 2"'),
    ("list", "The list Rows can be scrolled down to Row 4000, which is then visible.",
     ["rows"],
     'scroll #rows to 4000\nexpect list-item "Row 4000"'),
    ("late", "The text Arrived isn't there when the app starts. A click on Later makes it appear, about two seconds after the click.",
     ["later-early", "later"],
     'expect text "Arrived" absent\nclick button "Later"\nexpect text "Arrived"'),
    ("clear", "Save is enabled while there is a name in the field Name. When the name is deleted with the keyboard, Save is disabled again.",
     ["save-stays"],
     'type "Ada" in #name\nexpect #save enabled\nkey shortcut+a\nkey delete\nexpect #save disabled'),
]

SYSTEM = """You test an app with the tool `bare`. This is its manual:

{page}

This is what `bare tree` prints for the app when it starts:

```
{tree}```

You are given something that the app should do. Write a script for `bare test` that passes if the app does it, and fails if it doesn't.
Answer with the script in one code block, and nothing else."""
AGAIN = """`bare test` printed this, with exit code {code}:

```
{said}```

Write the whole corrected script in one code block, and nothing else."""


def ask(path, body=None, timeout=600):
    data = json.dumps(body).encode() if body is not None else None
    with urllib.request.urlopen(urllib.request.Request(OLLAMA + path, data, {"Content-Type": "application/json"}), timeout=timeout) as r:
        return json.load(r)


def needs(model):
    """GB of the GPU's memory, from the size that Ollama tells. It loads nothing."""
    sizes = {m["name"]: m["size"] / 1e9 for m in ask("/api/tags")["models"]}
    size = sizes.get(model) or sizes.get(model + ":latest")
    return size and size + ROOM


def why_not_now(need):
    """Why a model that needs so many GB shouldn't be loaded, or None."""
    try:
        said = subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,memory.free", "--format=csv,noheader,nounits"],
                              capture_output=True, text=True, check=True).stdout
        used, free = (float(x) for x in said.splitlines()[0].split(","))
    except (OSError, ValueError, IndexError, subprocess.CalledProcessError):
        return None      # no NVIDIA GPU to disturb
    if used > BUSY or free * 1.048576 < need * 1000:   # nvidia-smi counts in MiB
        return f"the GPU is in use: {used:.0f} % busy, {free * 1.048576 / 1000:.1f} GB free, and it needs {need:.1f}"
    return None


def wait_for_gpu(need, minutes):
    end = time.time() + minutes * 60
    while why := why_not_now(need):
        if time.time() >= end:
            return why
        time.sleep(10)
    return None


class Bare:
    def __init__(self, build, work):
        end = ".exe" if os.name == "nt" else ""
        self.tool, self.app, self.work = build / ("bin/bare" + end), build / ("tests/apps/form" + end), work

    def run(self, word, *args):
        # the dummy driver is there in case an app ever got past BARE_TEST
        r = subprocess.run([self.tool, word, self.app, *args], cwd=self.work, capture_output=True, timeout=120,
                           env={**os.environ, "SDL_VIDEO_DRIVER": "dummy"})
        said = (r.stdout + r.stderr).decode("utf-8", "replace").replace("\r", "")
        return r.returncode, said.replace(str(self.app), "form")

    def test(self, script, broken=None):
        if re.search(r'(^|;)\s*shot\s[^\n]*[/\\:]', script, re.M):   # pictures stay in the folder of this trial
            return 2, "shot: only a file name, without a folder\n"
        (self.work / "my.test").write_text(script, encoding="utf-8", newline="\n")
        return self.run("test", "my.test", *(["--", "break=" + broken, "log.txt"] if broken else []))

    def missed(self, script, breaks):
        """Breaks that a script doesn't notice. Only a check that fails counts, not a crash."""
        return [b for b in breaks if self.test(script, b)[0] != 1]


def script_of(answer):
    answer = re.sub(r"<think>.*?</think>", "", answer, flags=re.S)
    block = re.search(r"```[^\n]*\n(.*?)(```|\Z)", answer, re.S)
    return (block[1] if block else answer).strip() + "\n"


def in_short(said):
    """The line that failed and why: the first two lines of a failure."""
    lines = said.splitlines()
    at = next((i for i, l in enumerate(lines) if l.startswith("FAIL")), 0)
    return " | ".join(l.strip() for l in lines[at:at + 2])[:220]


def chat(model, messages, thinks):
    body = {"model": model, "messages": messages, "stream": False, "keep_alive": "5m",
            "options": {"temperature": 0, "seed": 1, "num_ctx": CONTEXT, "num_predict": 800}}
    if thinks:
        body["think"] = False
    return ask("/api/chat", body)


def try_model(model, bare, system, page, log):
    thinks = "thinking" in ask("/api/show", {"model": model}).get("capabilities", [])
    none = chat(model, [{"role": "user", "content": "x"}], thinks)["prompt_eval_count"]   # loads it, before the clock starts
    size = chat(model, [{"role": "user", "content": "x\n" + page}], thinks)["prompt_eval_count"] - none
    print(f"\n{model}: the page is {size} tokens")
    began, passed, most = time.time(), [0] * TRIES, 0
    for name, task, breaks, _ in TASKS:
        messages = [{"role": "system", "content": system}, {"role": "user", "content": task}]
        for n in range(TRIES):
            answer = chat(model, messages, thinks)
            most = max(most, answer["prompt_eval_count"] + answer["eval_count"])
            text = answer["message"]["content"]
            script = script_of(text)
            code, said = bare.test(script)
            missed = bare.missed(script, breaks) if code == 0 else []
            log.write(json.dumps({"model": model, "task": name, "try": n + 1, "code": code, "missed": missed, "answer": text, "said": said}) + "\n")
            log.flush()
            how = "passed" if code == 0 and not missed else \
                  "passes, but doesn't notice: " + ", ".join(missed) if code == 0 else f"exit {code}: {in_short(said)}"
            print(f"  {name:<9} try {n + 1}  {how}", flush=True)
            if code == 0:       # nothing tells a model that a script that passes tests too little
                if not missed:
                    for i in range(n, TRIES):
                        passed[i] += 1
                break
            messages += [{"role": "assistant", "content": text}, {"role": "user", "content": AGAIN.format(code=code, said=said)}]
    print(f"  solved after 1, 2, 3 tries: {', '.join(map(str, passed))} of {len(TASKS)}, {time.time() - began:.0f} s, "
          f"at most {most} of {CONTEXT} tokens")


def check(bare):
    bad = 0
    for name, _, breaks, script in TASKS:
        code, said = bare.test(script)
        missed = bare.missed(script, breaks) if code == 0 else []
        print(f"{name:<9} {'ok' if code == 0 and not missed else said + ' '.join(missed)}")
        bad += code != 0 or bool(missed)
    return bad


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--build", type=Path, default=ROOT / "build", help="the build folder with bin/bare and tests/apps/form")
    p.add_argument("--models", nargs="+", default=MODELS)
    p.add_argument("--check", action="store_true", help="only the tasks, without a model")
    p.add_argument("--wait", type=float, default=5, help="minutes to wait for a GPU that others use")
    p.add_argument("--log", type=Path, help="a file for every answer and what bare said of it")
    a = p.parse_args()
    page = (ROOT / "docs/TESTING.md").read_text(encoding="utf-8").split("\n## The rest of the tool")[0]
    with tempfile.TemporaryDirectory() as work:
        bare = Bare(a.build.resolve(), Path(work))
        if a.check:
            return 1 if check(bare) else 0
        code, tree = bare.run("tree")
        if code:
            print(tree)
            return 2
        system = SYSTEM.format(page=page, tree=tree)
        with open(a.log or os.devnull, "w", encoding="utf-8") as log:
            for model in a.models:
                need = needs(model)
                if not need:
                    print(f"{model}: Ollama doesn't have it")
                    return 2
                if why := wait_for_gpu(need, a.wait):
                    print(f"{model}: not loaded, {why}")
                    return 2
                try:
                    try_model(model, bare, system, page, log)
                finally:
                    ask("/api/generate", {"model": model, "keep_alive": 0})   # unloads it
    return 0


if __name__ == "__main__":
    sys.exit(main())
