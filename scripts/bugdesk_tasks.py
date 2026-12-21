#!/usr/bin/env python3
"""bugdesk_tasks.py: features and redesigns, the way the bug desk does bugs (USER 2026-12-21).

  bugdesk_tasks.py                      a screen of the open tasks (also the desk's tab, once bugdesk.py has the hook)
  bugdesk_tasks.py list
  bugdesk_tasks.py show NAME
  bugdesk_tasks.py check                the format of docs/tasks, and that the hidden tests are the ones the header names
  bugdesk_tasks.py bench NAME...        make tasks/<name>/{task.json,prompt.md} of the bench and write the header's checksum
  bugdesk_tasks.py grade NAME [--tree DIR] [--suite]     the hidden tests on a copy of DIR (default: this tree)
  bugdesk_tasks.py run NAME [--gpus 7900,b50]   a local model does the task; stops at READY_FOR_REVIEW, delivers nothing

A task is docs/tasks/<slug>.md (docs/tasks/README.md has the format).  Its hidden tests are in the bench directory
(config: paths.bench), tasks/<slug with _>/hidden, never in this tree: an agent that works in the tree cannot read them."""
import hashlib, json, os, re, shutil, subprocess, sys, tempfile, threading, time

HERE = os.path.dirname(os.path.realpath(__file__))
sys.path.insert(0, HERE)
import bugdesk_config as CFG

UNIT = "bench-go"   # the bug desk's own batch unit: one batch at a time, and its queue waits for this one
SECTIONS = ["Goal", "Interface", "Steps", "Done when", "Done so far", "Visible tests", "Hidden tests", "Not in this task", "Notes"]
OPTIONAL = {"Interface", "Done so far", "Notes"}
NOT_TASKS = ("README.md", "TEMPLATE.md")
GRADES = CFG.CACHE + "/tasks"


def tree():
    """the tree the tasks are read from: the one this script is in, when it has docs/tasks"""
    own = os.path.dirname(HERE)
    return own if os.path.isdir(own + "/docs/tasks") else CFG.TREE


def bench_dir(name): return os.path.join(CFG.BENCH, "tasks", name.replace("-", "_")) if CFG.BENCH else ""


def _field(text, key):
    m = re.search(r"\*\*%s:\*\*\s*(.*?)\s*(?:·|$)" % re.escape(key), text, re.M)
    return m.group(1) if m else ""


def load(root=None):
    """[task] in the order they can be done"""
    d = (root or tree()) + "/docs/tasks"
    out = {}
    for f in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        if not f.endswith(".md") or f in NOT_TASKS: continue
        t = open(os.path.join(d, f)).read()
        dep = _field(t, "Depends on")
        out[f[:-3]] = dict(name=f[:-3], file=os.path.join(d, f), text=t, title=(re.search(r"^# (?:[\w-]+: )?(.*)$", t, re.M) or ["", ""])[1],
                           status=_field(t, "Status"), size=_field(t, "Fix complexity"), board=_field(t, "Board"),
                           plan=_field(t, "Plan"), hidden=_field(t, "Hidden tests"),
                           deps=[] if dep in ("", "none") else [x.strip() for x in dep.split(",")])
    for x in out.values(): x["blocked"] = [d for d in x["deps"] if d in out]
    done, order = set(), []
    while len(order) < len(out):
        ready = [x for n, x in out.items() if n not in done and all(d in done for d in x["blocked"])] or \
                [x for n, x in out.items() if n not in done]   # a cycle: `check` says so
        order += ready; done |= {x["name"] for x in ready}
    return order


def find(name):
    t = next((x for x in load() if x["name"] == name.replace("_", "-")), None)
    if not t: sys.exit("no task %s in %s/docs/tasks" % (name, tree()))
    return t


# ---------------------------------------------------------------- hidden tests
def hidden_files(name):
    d = bench_dir(name) + "/hidden"
    return sorted(f for f in os.listdir(d) if os.path.isfile(os.path.join(d, f))) if os.path.isdir(d) else []


def manifest(name):
    """what the header says of the hidden tests: a count and a checksum, so that a change of them shows"""
    files = hidden_files(name)
    if not files: return "0 files"
    h = hashlib.sha256()
    for f in files:
        b = open(os.path.join(bench_dir(name), "hidden", f), "rb").read()
        h.update(b"%s %d\n" % (f.encode(), len(b)) + b)
    return "%d files, sha256 %s" % (len(files), h.hexdigest()[:16])


def _to(f):
    """where a hidden file goes: a unit test (no main(), it includes ut.h) beside the unit tests, else tests/ir_tests"""
    return "tests/unit/arm/armv8m/" + f if f.endswith(".c") and f.startswith("hidden_") and not re.search(r"_\d+\.c$", f) \
        else "tests/ir_tests/" + f


def spec(name):
    files = hidden_files(name); b = name.replace("-", "_")
    progs = [f for f in files if f.endswith(".c") and _to(f).startswith("tests/ir_tests/")]
    tests = [["test_qemu.py", "-k", "hidden_%s_" % b]] if progs else []
    tests += [[f] for f in files if f.startswith("test_") and f.endswith(".py")]
    t = find(name)
    return {"title": "%s: %s (docs/tasks; made by bugdesk_tasks.py)" % (t["name"], t["title"]), "commit": None,
            "report": "docs/tasks/%s.md" % t["name"], "hidden": [{"from": None, "to": _to(f)} for f in files], "register": progs,
            "hidden_tests": tests, "suite": [["test_qemu.py", "-k", "not hidden_"], ["test_atomic_cas_branch_codegen.py"], ["test_ssa_ratchet.py"]],
            "size": t["size"]}


# No "\n5. " / "\n6. " / "\n7. " and no path of a bug report here: batch.py rewrites those lines of a bug's prompt.
PROMPT = """Do the task described in docs/tasks/@NAME@.md in this TinyCC (armv8m-tcc) tree. It is a planned change, not a bug: read the
whole file first, then the section of the plan it links to and docs/tasks/README.md (what visible and hidden tests are).

(a) The names, signatures, files and pass names in the task file are exact: hidden tests use them.
(b) Work in the order of its Steps, one commit per step that stands on its own. Build with `make cross` after each.
(c) Write the tests the task asks for before the code they test, and see them fail. Do not change what a visible test expects,
    except where the task or tests/ir_tests/test_ssa_ratchet.py tells you to lower a limit or to take a name out of a list.
(d) Every line of "Done when" has to be true at the end, measured in this session. Lines that need the board or another machine: say in the
    last commit message that they are not measured.
(e) If the design does not work, stop: keep the task file with `**Status:** partially done`, write what you found under `## Done so far`, and
    commit only what is correct and useful on its own. That is a good result; a hidden symptom is not.
(f) When all is done, delete docs/tasks/@NAME@.md and its line in docs/tasks/README.md, write in the plan what was done and measured, and commit.
(g) Do only this task. A defect you find on the way gets a report in docs/bugs (one new file and its line in the list there), not a fix.

Where the text below speaks of a bug report, it means the task file. One command is allowed besides the ones below:
`make -C tests/unit/arm/armv8m run-ssaopt` (the unit tests of the SSA optimizer, seconds).

Work only inside this directory. Do not read or search anything outside it, and do not use the network.
"""


def bench(name):
    t = find(name); d = bench_dir(name)
    if not hidden_files(name): sys.exit("%s: no hidden tests in %s/hidden; write them first" % (t["name"], d))
    for old in ("prompt.md.orig",):   # batch.py's copy of an earlier prompt
        if os.path.exists(d + "/" + old): os.unlink(d + "/" + old)
    with open(d + "/prompt.md", "w") as f: f.write(PROMPT.replace("@NAME@", t["name"]))
    tmp = d + "/task.json.tmp"
    with open(tmp, "w") as f: json.dump(spec(name), f, indent=2)
    os.replace(tmp, d + "/task.json")   # a running batch reads every task.json
    new = re.sub(r"(\*\*Hidden tests:\*\*).*", lambda m: m.group(1) + " " + manifest(name), t["text"], count=1)
    if new != t["text"]:
        with open(t["file"], "w") as f: f.write(new)
    return "%s: %s, %s" % (t["name"], d, manifest(name))


# ---------------------------------------------------------------- check
def check():
    """[what is wrong], over all tasks"""
    ts = load(); names = {t["name"] for t in ts}; bad = []
    readme = open(tree() + "/docs/tasks/README.md").read()
    listed = set(re.findall(r"^- \[[^\]]*\]\(([\w-]+)\.md\)", readme, re.M))
    bad += ["README.md: no line for %s" % n for n in sorted(names - listed)] + ["README.md: %s is listed and has no file" % n for n in sorted(listed - names)]
    for t in ts:
        def say(x): bad.append("%s: %s" % (t["name"], x))
        if not re.match(r"# %s: \S" % re.escape(t["name"]), t["text"]): say("the title is not '# %s: ...'" % t["name"])
        if t["status"] not in ("open", "partially done"): say("Status is '%s'" % t["status"])
        if t["size"] not in ("S", "M", "L"): say("Fix complexity is '%s'" % t["size"])
        if t["board"] not in ("no", "required"): say("Board is '%s'" % t["board"])
        have = re.findall(r"^## (.*)$", re.sub(r"^```.*?^```", "", t["text"], flags=re.M | re.S), re.M)
        for s in SECTIONS:
            if s not in have and s not in OPTIONAL: say("no section '%s'" % s)
        if [s for s in SECTIONS if s in have] != have: say("sections unknown or out of order: %s" % ", ".join(have))
        for d in t["deps"]:
            if d not in names and not re.search(r"\b%s\b" % re.escape(d), _history()): say("depends on %s, which never was a task" % d)
        for l in re.findall(r"\]\(([^)#]+)(?:#[^)]*)?\)", t["text"]):
            if not re.match(r"\w+://", l) and not os.path.exists(os.path.join(os.path.dirname(t["file"]), l)): say("dead link %s" % l)
        if CFG.BENCH and t["hidden"] != manifest(t["name"]): say("hidden tests are '%s', the header says '%s'" % (manifest(t["name"]), t["hidden"]))
    order = [t["name"] for t in ts]
    bad += ["%s: waits for a task that waits for it" % t["name"] for t in ts if any(order.index(d) >= order.index(t["name"]) for d in t["blocked"])]
    return bad


_HIST = []
def _history():
    """names of the task files that were deleted: finished tasks"""
    if not _HIST:
        r = subprocess.run(["git", "log", "--diff-filter=D", "--name-only", "--format=", "--", "docs/tasks"], cwd=tree(), capture_output=True, text=True)
        _HIST.append(r.stdout)
    return _HIST[0]


# ---------------------------------------------------------------- grade
def _junit(path):
    import xml.etree.ElementTree as ET
    try: cases = list(ET.parse(path).getroot().iter("testcase"))
    except (OSError, ET.ParseError): return 0, ["pytest did not finish"]
    bad = [c.get("name") for c in cases if c.find("failure") is not None or c.find("error") is not None]
    return len(cases) - sum(c.find("skipped") is not None for c in cases), bad


def grade(name, src=None, suite=False, say=print):
    """the hidden tests of a task on a copy of `src`; {"build", "total", "failed": [...]}"""
    sys.path.insert(0, CFG.BENCH)
    import grade as G
    t = find(name); s = spec(name); src = os.path.realpath(src or tree()); h = bench_dir(name) + "/hidden"
    if not s["hidden"]: sys.exit("%s: no hidden tests in %s" % (t["name"], h))
    base = os.path.join(CFG.BENCH_WORK, "tasks-grade"); os.makedirs(base, exist_ok=True)
    work = tempfile.mkdtemp(prefix=t["name"] + "-", dir=base); w = work + "/tree"
    try:
        say("copying %s" % src)
        # not the test logs and build output of ir_tests: they are most of the tree and no test reads them
        subprocess.run(["rsync", "-a", "--exclude=/test-logs", "--exclude=/tests/ir_tests/build", "--exclude=.git", src + "/", w], check=True)
        jobs = str(max(2, (os.cpu_count() or 4) // 2))
        r = subprocess.run(["nice", "-n", "5", "make", "cross", "-j" + jobs], cwd=w, capture_output=True, text=True)
        if r.returncode:
            say((r.stdout + r.stderr)[-2000:]); res = {"build": False, "total": 0, "failed": []}
        else:
            for f in s["hidden"]: shutil.copy(os.path.join(h, os.path.basename(f["to"])), os.path.join(w, f["to"]))
            from pathlib import Path
            G.register_tests(Path(w), s["register"], Path(h))
            res = {"build": True, "total": 0, "failed": []}
            env = dict(os.environ, TCC_TEST_LEVELS="all")
            for i, args in enumerate(s["hidden_tests"] + (s["suite"] if suite else [])):
                say("pytest " + " ".join(args))
                xml = "%s/%d.xml" % (work, i)
                r = subprocess.run(["nice", "-n", "5", w + "/.venv/bin/python", "-m", "pytest", "-q", "-p", "no:cacheprovider", "-n", jobs, "--junitxml=" + xml,
                                    "--basetemp=%s/t%d" % (work, i), *args], cwd=w + "/tests/ir_tests", capture_output=True, text=True, env=env)
                n, bad = _junit(xml)
                if n == 0 and not bad: bad = ["no test was collected: " + (r.stdout + r.stderr)[-300:]]
                res["total"] += n; res["failed"] += bad
    finally:
        shutil.rmtree(work, ignore_errors=True)
    head = subprocess.run(["git", "describe", "--always", "--dirty"], cwd=src, capture_output=True, text=True).stdout.strip()
    res.update(tree=src, head=head, at=time.strftime("%F %T"), hidden=manifest(name), suite=suite)
    os.makedirs(GRADES, exist_ok=True)
    with open("%s/%s.json" % (GRADES, t["name"]), "w") as f: json.dump(res, f, indent=1)
    return res


def last_grade(name):
    try: return json.load(open("%s/%s.json" % (GRADES, name)))
    except (OSError, ValueError): return {}


def verdict(g):
    if not g: return "not graded"
    if not g["build"]: return "BUILD FAILED"
    return "hidden %d/%d%s" % (g["total"] - len(g["failed"]), g["total"], "" if g["failed"] else " PASS")


# ---------------------------------------------------------------- run
def busy():
    if subprocess.run(["systemctl", "--user", "is-active", "-q", UNIT]).returncode == 0: return UNIT + " runs a batch"
    out = subprocess.run(["ps", "-eo", "args"], capture_output=True, text=True).stdout
    return "a batch runs" if re.search(r"^\S*python\S* \S*batch\.py (base|add|auto|run|go|approve|merge|judge|refix|fallback|deliver)\b", out, re.M) else ""


def why_not(t):
    """why a local model cannot start the task now ('' = it can)"""
    if t["blocked"]: return "waits for " + ", ".join(t["blocked"])
    if t["hidden"] != manifest(t["name"]) or not os.path.exists(bench_dir(t["name"]) + "/task.json"): return "run `bugdesk_tasks.py bench %s` first" % t["name"]
    shared = os.path.join(CFG.TREE, "docs/tasks", t["name"] + ".md")
    if not os.path.exists(shared): return "not in the shared tree yet (%s): deliver docs/tasks first" % CFG.TREE
    return busy()


def run(name, gpus="7900"):
    t = find(name); w = why_not(t)
    if w: return "not started: " + w
    if not re.fullmatch(r"(7900|b50)(,(7900|b50))?", gpus): return "not started: --gpus is 7900, b50 or both"
    cmd = ["systemd-run", "--user", "--collect", "--quiet", "--unit=" + UNIT, "--working-directory=" + CFG.BENCH, sys.executable, os.path.realpath(__file__),
           "_batch", t["name"], gpus]
    r = subprocess.run(cmd, capture_output=True, text=True)
    return "started %s: journalctl --user -u %s -f" % (t["name"], UNIT) if r.returncode == 0 else "not started: " + r.stderr.strip()


def _batch(name, gpus):
    """inside the unit: base (the shared branch as committed) -> the model -> merge -> judge; the review is a person's"""
    os.chdir(CFG.BENCH); sys.path.insert(0, CFG.BENCH)
    import batch as B
    b, k = "feat-" + name, 1
    while B.bdir(b).exists(): k += 1; b = "feat-%s-%d" % (name, k)
    def landed(d): return (d / "DELIVERED").exists() and ((d / "ACCEPTED").exists() or (d / "DELIVERED").read_text().startswith("deliver/"))
    prev = sorted((d for d in B.BATCHES.glob("q*") if re.fullmatch(r"q\d+", d.name) and landed(d)), key=lambda d: int(d.name[1:]))
    if not prev: print("no delivered batch to start from"); return 1
    B.on_space(B.bdir(b)); g = gpus.split(",")
    return B.cmd_base(b, str(prev[-1] / "merged" / "template"), [name.replace("-", "_")], sync=True, gpus=g) or B.cmd_auto(b, gpus=g)


# ---------------------------------------------------------------- the screen (bugdesk.py's tab, or on its own)
S = {"cur": 0, "msg": "", "busy": "", "view": None, "top": 0, "gpus": 0}
GPUS = ("7900", "b50", "7900,b50")
_ANSI = dict(g="\033[32m", r="\033[31m", y="\033[33m", d="\033[2m", b="\033[1m", x="\033[0m")


def _bg(what, text):
    if S["busy"]: S["msg"] = "busy: " + S["busy"]; return
    S["busy"] = text
    def work():
        try: S["msg"] = str(what())
        except (Exception, SystemExit) as e: S["msg"] = "%s: %s" % (type(e).__name__, e)
        finally: S["busy"] = ""
    threading.Thread(target=work, daemon=True).start()


def screen(W, H, C=_ANSI):
    ts = load(); S["cur"] = max(0, min(S["cur"], len(ts) - 1))
    if S["view"]:
        t = next((x for x in ts if x["name"] == S["view"]), None)
        if t:
            ls = t["text"].splitlines(); S["top"] = max(0, min(S["top"], len(ls) - 5))
            return [C["b"] + "Bug desk: task " + t["name"] + C["x"] + C["d"] + "   up/down  PgUp/PgDn  Esc back" + C["x"], ""] + [l[:W] for l in ls[S["top"]:S["top"] + H - 4]]
        S["view"] = None
    o = [C["b"] + "Bug desk: features  " + time.strftime("%T") + C["x"],
         C["d"] + "up/down j/k   Enter read   t hidden tests on this tree   R a local model does it (G cards: %s)" % GPUS[S["gpus"]] + C["x"], ""]
    for i, t in enumerate(ts):
        g = last_grade(t["name"]); old = g and g.get("hidden") != manifest(t["name"])
        state = "waits: " + ", ".join(t["blocked"]) if t["blocked"] else "ready" if t["status"] == "open" else t["status"]
        col = C["d"] if t["blocked"] else C["g"]
        o.append("%s%s %s  %-20s %-44s %s%-34s%s %s%s" % (C["b"] if i == S["cur"] else "", ">" if i == S["cur"] else " ", t["size"], t["name"][:20], t["title"][:44],
                 col, state[:34], C["x"], "board " if t["board"] == "required" else "      ", verdict(g) + (" (old tests)" if old else "")) + C["x"])
    if not ts: o.append("no tasks in %s/docs/tasks" % tree())
    if ts:
        t = ts[S["cur"]]; g = last_grade(t["name"]); goal = re.search(r"^## Goal\n\n(.*?)\n\n", t["text"], re.M | re.S)
        o += ["", C["d"] + "── %s ──" % t["name"] + C["x"]] + (goal.group(1).splitlines() if goal else [])
        o += ["", "hidden tests: " + (t["hidden"] if t["hidden"] == manifest(t["name"]) else C["r"] + "changed since the task was written" + C["x"])]
        if g: o.append("last grade %s on %s (%s): %s" % (g["at"], g["tree"], g["head"], ", ".join(map(str, g["failed"][:4])) or "all passed"))
    return (o + [""] * H)[:H - 2] + [C["y"] + (S["busy"] and S["busy"] + "..." or S["msg"]) + C["x"]]


def key(k):
    """True when the key was the screen's"""
    ts = load(); t = ts[S["cur"]] if S["cur"] < len(ts) else None
    if S["view"]:
        step = {"j": 1, "\033[B": 1, "k": -1, "\033[A": -1, "\033[6~": 30, "\033[5~": -30, " ": 30}.get(k)
        if step: S["top"] += step
        elif k in ("\033", "\r", "\n", "q"): S["view"] = None
        else: return False
        return True
    if k in ("j", "\033[B"): S["cur"] += 1
    elif k in ("k", "\033[A"): S["cur"] = max(0, S["cur"] - 1)
    elif k == "G": S["gpus"] = (S["gpus"] + 1) % len(GPUS)
    elif not t: return False
    elif k in ("\r", "\n"): S["view"], S["top"] = t["name"], 0
    elif k == "t": _bg(lambda: "%s: %s" % (t["name"], verdict(grade(t["name"], say=lambda x: S.update(busy="%s: %s" % (t["name"], x))))), "grading " + t["name"])
    elif k == "R": _bg(lambda: run(t["name"], GPUS[S["gpus"]]), "starting " + t["name"])
    else: return False
    return True


def tui():
    import select, termios, tty
    fd = sys.stdin.fileno(); saved = termios.tcgetattr(fd); tty.setcbreak(fd); sys.stdout.write("\033[?25l\033[2J")
    try:
        while True:
            W, H = shutil.get_terminal_size((150, 45))
            sys.stdout.write("\033[H" + "\033[K\n".join(screen(W, H)) + "\033[K\033[J"); sys.stdout.flush()
            if not select.select([fd], [], [], 1)[0]: continue
            k = os.read(fd, 16).decode(errors="replace")
            if not key(k) and k in ("q", "\033"): break
    except KeyboardInterrupt: pass
    finally: termios.tcsetattr(fd, termios.TCSADRAIN, saved); sys.stdout.write("\033[?25h\n")


def main():
    a = sys.argv[1:]
    if not a:
        if sys.stdin.isatty() and sys.stdout.isatty(): return tui()
        print("\n".join(screen(170, 45, dict.fromkeys("grydbx", "")))); return 0
    def opt(name, default=None): return a[a.index(name) + 1] if name in a[:-1] else default
    if a[0] in ("bench", "show", "grade", "run", "_batch") and len(a) < 2: print(__doc__); return 2
    if a[0] == "list":
        for t in load(): print("%s  %-20s %-46s %-16s %s" % (t["size"], t["name"], t["title"][:46], verdict(last_grade(t["name"])), "waits for " + ", ".join(t["blocked"]) if t["blocked"] else "ready"))
    elif a[0] == "show": print(find(a[1])["text"])
    elif a[0] == "check":
        bad = check(); print("\n".join(bad) or "docs/tasks: %d tasks, all right" % len(load())); return bool(bad)
    elif a[0] == "bench":
        for n in a[1:]: print(bench(n))
    elif a[0] == "grade":
        g = grade(a[1], opt("--tree"), "--suite" in a); print(verdict(g)); [print("  failed: " + str(x)) for x in g["failed"][:40]]; return not g["build"] or bool(g["failed"])
    elif a[0] == "run":
        m = run(a[1], opt("--gpus", "7900")); print(m); return m.startswith("not started")
    elif a[0] == "_batch": return _batch(a[1], a[2])
    else: print(__doc__); return 2
    return 0


if __name__ == "__main__": sys.exit(main())
