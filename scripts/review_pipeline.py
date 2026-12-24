#!/usr/bin/env python3
"""A queue that attacks compiler functions with C programs written by a model and judged by machines.

For each function a model writes small programs (stage 1); clang, gcc, QEMU and the IR interpreter judge them (stage 2).
A program is a hit when it is clean C, the hosts and tcc -O0 agree, and tcc prints something else at -O1, -O2 or -Os.
The model's opinion never counts, so a weak model can cost time but cannot hide or invent a bug.

    scripts/review_pipeline.py add --family ssa-memory -n 20     queue functions, most dangerous first
    scripts/review_pipeline.py add --func FILE:FUNC              queue one, reviewed or not
    scripts/review_pipeline.py run [--max-minutes M]             work until the queue is empty
    scripts/review_pipeline.py status                            queue, calls, tokens, hits per model
    scripts/review_pipeline.py watch                             live: every step, and what the model is writing
    scripts/review_pipeline.py hits                              hits to look at
    scripts/review_pipeline.py pause | resume                    a running manager stops after the current call
    scripts/review_pipeline.py eval FILE.c ...                   judge programs by hand, outside the queue

It writes only to ~/.cache/tinycc-review (TCC_REVIEW_DIR), never to docs/: reports and cards are written by a reviewer from
the hits.  config.json there overrides EXECUTORS.  Programs run in bwrap: read-only file system, no network.
"""
import argparse
import os as _os, sys as _sys; _sys.path.insert(0, _os.path.dirname(_os.path.realpath(__file__))); import bugdesk_config as CFG
import concurrent.futures
import curses
import datetime
import fcntl
import hashlib
import json
import os
import pathlib
import re
import shutil
import sqlite3
import subprocess
import sys
import textwrap
import time
import urllib.error
import urllib.request

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import review_list  # noqa: E402

# TCC_REVIEW_ROOT: the tree whose armv8m-tcc and tests/ir_tests the judge uses (a worktree of this script without a build)
ROOT = pathlib.Path(os.environ["TCC_REVIEW_ROOT"]).resolve() if os.environ.get("TCC_REVIEW_ROOT") else review_list.ROOT
WORK = pathlib.Path(CFG.CACHE)
PAUSE = WORK / "PAUSE"
TCC = ROOT / "armv8m-tcc"
JOBS = 4
LEVELS = ("1", "2", "s")

# daily_calls 0: no limit.  Used in this order; the first one that is enabled, within its limit and not backing off.
EXECUTORS = {
    "strata": {"enabled": True, "url": "http://127.0.0.1:%d/v1/chat/completions" % CFG.PORT_ROUTER, "model": "strata-coder",
               "daily_calls": 0, "max_tokens": 24000, "timeout": 2400},
}

HEADERS = {"stdio.h", "stdint.h", "stddef.h", "stdlib.h", "string.h", "stdarg.h", "stdbool.h", "limits.h", "float.h",
           "math.h", "setjmp.h", "complex.h"}
FORBIDDEN = re.compile(r"\b(system|popen|fopen|freopen|remove|rename|tmpfile|exec[lv]p?e?|fork|getenv|bkpt|svc|swi)\b|"
                       r"#\s*include\s*\"|#\s*(?:embed|include_next)|\.incbin|\.include")

PROMPT = """You attack one function of a C compiler (a TinyCC fork for 32-bit ARM Thumb-2). Find C programs that it compiles wrongly.

Function `%(name)s` in %(path)s:

```c
%(body)s
```

Helpers of the same file it calls:

```c
%(helpers)s
```

Callers:
%(callers)s

Assume there is a bug. First list what must be true for the function to be right, from the meaning of a program, not from what the
code checks. Then attack the conditions that no line ensures. Ideas:
- a name in a loop is one value per trip; a loop entered by `goto` in its middle (dominates is not the same as reaches); 0 or 1 trip;
- two names of one object: alias attribute, two block-scope extern declarations, a union, a char pointer, an offset from a neighbour;
- partial overlap: a byte store into a word, a 64-bit object, a bitfield, a packed member;
- who else writes: a call result, an indexed store, a struct copy, asm, a nested function, a pointer to the variable;
- computed goto, asm goto, switch tables, a jump to the end, setjmp/longjmp;
- signedness, narrow types, wrap at 32 and 64 bits, -0.0 and NaN, volatile;
- each limit (MAX_..., depth): what happens one past it, and who takes the empty answer as a proof.
%(tried)s
Write %(count)d programs, each for a DIFFERENT condition. Rules for each:
- correct C without undefined or unspecified behaviour: no signed overflow, no uninitialised reads, no out-of-bounds, no two calls with
  side effects in one argument list; no dependence on the size of long or of pointers (the host has 64 bits, the target 32);
- a complete file, under 60 lines, that prints its results with printf; only standard headers;
- the code under attack is in functions marked __attribute__((noinline)) that get their inputs as parameters from main, or the
  compiler evaluates everything;
- the first line is a comment: // condition: <the condition that is false here>

Answer with exactly %(count)d blocks ```c ... ``` and nothing else.
"""


def now():
    return datetime.datetime.now().isoformat(timespec="seconds")


def log(text, show=False):
    """One line in events.log, which `watch` shows; also on stdout when `show`."""
    with open(WORK / "events.log", "a") as f:
        f.write("%s %s\n" % (datetime.datetime.now().strftime("%H:%M:%S"), text.replace("\n", "\\n")))
    if show:
        print(text, flush=True)


def database():
    WORK.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(WORK / "queue.db", timeout=30)
    db.row_factory = sqlite3.Row
    db.executescript("""
        CREATE TABLE IF NOT EXISTS task(id INTEGER PRIMARY KEY, path TEXT, name TEXT, hash TEXT, round INT, score REAL,
            state TEXT, note TEXT, UNIQUE(path, name, hash, round));
        CREATE TABLE IF NOT EXISTS call(id INTEGER PRIMARY KEY, task INT, executor TEXT, day TEXT, ok INT, seconds REAL,
            tokens_in INT, tokens_out INT, error TEXT);
        CREATE TABLE IF NOT EXISTS program(id INTEGER PRIMARY KEY, task INT, executor TEXT, file TEXT, condition TEXT,
            verdict TEXT, detail TEXT, compiler TEXT, at TEXT);""")
    return db


def executors():
    res = {k: dict(v) for k, v in EXECUTORS.items()}
    if (WORK / "config.json").is_file():
        for name, conf in json.loads((WORK / "config.json").read_text()).items():
            res.setdefault(name, {}).update(conf)
    return res


# ---- judging a program ----

# run.py without its `make clean`, which removes the build directory every other session uses
# argv: src out level [extra flags] [float abi] (2026-12-10: a program's `// flags:` and `// float-abi: hard`)
RUN = """import pathlib, subprocess, sys
sys.path.insert(0, 'tests/ir_tests')
import qemu_run as q
src, out, level = sys.argv[1:4]
extra, fabi = (sys.argv[4:] + ['', ''])[:2]
r = q.compile_testcase([pathlib.Path(src)], 'mps2-an505', config=q.CompileConfig(
    extra_cflags=('-w -O' + level + ' ' + extra).strip(), clean_before_build=False, output_dir=pathlib.Path(out),
    float_abi=fabi or None))
if not r.success:
    sys.exit('Compilation failed: ' + r.error + chr(10).join(r.output_lines[-8:]))
sys.exit(subprocess.run(q.build_qemu_command('mps2-an505', r.elf_file), shell=True).returncode)
"""
# the judge's build (its flags, tcc's own link step) with the coverage compiler, not run: what is measured is what is
# judged.  2026-12-08: a bare `-c` left the linker (source/obj) "unreachable", and -ffunction-sections paths unmeasured
COV_BUILD = """import pathlib, sys
sys.path.insert(0, 'tests/ir_tests')
import qemu_run as q
src, out, level, cc = sys.argv[1:5]
extra, fabi = (sys.argv[5:] + ['', ''])[:2]
r = q.compile_testcase([pathlib.Path(src)], 'mps2-an505', config=q.CompileConfig(compiler=pathlib.Path(cc),
    extra_cflags=('-w -O' + level + ' ' + extra).strip(), clean_before_build=False, output_dir=pathlib.Path(out),
    float_abi=fabi or None))
sys.exit(0 if r.success else 1)
"""

# ---- program options (USER 2026-12-10: "zrób 1-4": paths behind flags, hard float, tcc -format, IR files) ----
#   // flags: F...        more tcc flags for every build of the program: -g, -fsanitize=undefined|bounds|...,
#                         -fstack-protector[-strong|-all], -f[no-]X, -D/-U.  Not -fstack-usage / -fcallgraph-info:
#                         the .su file goes to make's directory, which the sandbox cannot write, and tcc crashes
#                         then (docs/bugs/stack-usage-unwritable-su-file-segfault.md)  The hosts do not get them:
#                         a correct program prints the same with them (a check that traps a correct program is the bug)
#   // float-abi: hard    built and linked for AAPCS-VFP (-mfloat-abi=hard -mfpu=fpv5-sp-d16, the hard-float newlib)
#   // judge: format      tcc -format mode (judge_format)
#   // judge: tir         the IR-file round trip (judge_tir_roundtrip)
FLAGS = re.compile(r"^\s*//\s*flags:(.*)$", re.M)
FABI = re.compile(r"^\s*//\s*float-abi:\s*(\S+)", re.M)
JUDGE_MODE = re.compile(r"^\s*//\s*judge:\s*(\S+)", re.M)
FLAG_OK = re.compile(r"-g|-f(?:no-)?[\w=,.+-]+|-[DU]\w+(?:=[\w.+-]*)?|-W[\w=,.+-]+")
FLAG_NO = ("-fplugin", "-fdump", "-fprofile", "-fsanitize=address", "-fbounds-check", "-fstack-usage", "-fcallgraph-info")
HARD = ["-mfloat-abi=hard", "-mfpu=fpv5-sp-d16"]


def program_opts(text):
    """{"flags": [...], "fabi": None | "hard", "mode": None | "format" | "tir"}, or a string: why it is rejected"""
    fl = []
    for m in FLAGS.finditer(text):
        fl += m.group(1).split()
    bad = [f for f in fl if not FLAG_OK.fullmatch(f) or f.startswith(FLAG_NO)]
    if bad:
        return ("flags: only -g, -f..., -D/-U and -W (no -b: its runtime is not built for ARMv8-M; no -fstack-usage or "
                "-fcallgraph-info: their file cannot be written in the sandbox; -Wstack-usage=N works): %s" % " ".join(bad))
    m = FABI.search(text)
    fabi = m.group(1) if m else None
    if fabi not in (None, "hard", "soft"):
        return "float-abi: hard or soft, not %s" % fabi
    m = JUDGE_MODE.search(text)
    mode = m.group(1) if m else None
    if mode not in (None, "format", "tir"):
        return "judge: format or tir, not %s" % mode
    return {"flags": fl, "fabi": "hard" if fabi == "hard" else None, "mode": mode}


def opt_cflags(o):
    """the program's flags for a direct tcc call (irexec, the IR dump): its // flags and the hard-float ones"""
    return (o or {}).get("flags", []) + (HARD if (o or {}).get("fabi") else [])


def sandbox(cmd, job, timeout, env=None, limit=True):
    """(return code, stdout, stderr).  Only `job` can be written."""
    full = ["bwrap", "--ro-bind", "/", "/", "--dev", "/dev", "--proc", "/proc", "--tmpfs", "/tmp", "--bind", str(job), str(job),
            "--unshare-net", "--unshare-pid", "--die-with-parent",
            "--chdir", str(ROOT)]
    if limit:  # the sanitizers reserve terabytes and do not start under a limit
        full += ["prlimit", "--as=6000000000"]
    try:
        p = subprocess.run(full + [str(c) for c in cmd], capture_output=True, timeout=timeout,
                           env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1", **(env or {})})
    except subprocess.TimeoutExpired:
        return 124, "", "timeout"
    return p.returncode, p.stdout.decode(errors="replace"), p.stderr.decode(errors="replace")


def compiler_id():
    return hashlib.sha256(TCC.read_bytes()).hexdigest()[:12]


def stale_compiler():
    built = TCC.stat().st_mtime
    return [str(p.relative_to(ROOT)) for p in (ROOT / "source").rglob("*.[ch]") if p.stat().st_mtime > built]


# qemu_run needs pexpect: the tree's venv has it, a system python may not (3.15 did not, 2026-12-04)
RUN_PY = ROOT / ".venv/bin/python" if (ROOT / ".venv/bin/python").is_file() else pathlib.Path(sys.executable)


_HARD_LIBS = set()


def ensure_hard_libs(cc=None, fabi="hard"):
    """the runtime of a compiler (libtcc1-bm/<its hash>/armv8m-libtcc1.a, libsoftfp-hard.a, ...) is made in the tree by
    the first build that needs it; the sandbox cannot write the tree, so the judge makes it once, outside, from a program
    of its own (not the reviewer's).  fabi "" = the soft runtime (2026-12-10: it gained ubsan + ssp, so every compiler's
    archive was rebuilt; a sandboxed make could not)"""
    key = str(cc or TCC) + "/" + (fabi or "soft")
    if key in _HARD_LIBS: return
    import fcntl, tempfile
    with open(WORK / "hard-libs.lock", "w") as lk, tempfile.TemporaryDirectory() as tmp:
        fcntl.flock(lk, fcntl.LOCK_EX)
        t = pathlib.Path(tmp) / "hard.c"
        t.write_text("int main(void) { volatile float f = 1.5f; return (int)(f * f) - 2; }\n")
        subprocess.run([str(RUN_PY), "-c", COV_BUILD, str(t), tmp + "/b", "1", str(cc or TCC), "", fabi], cwd=str(ROOT),
                       capture_output=True, timeout=600)
    _HARD_LIBS.add(key)


_MOD_DIRS = {}


def module_dir(cc=None, fabi=""):
    """the libc modules' interfaces (string.ymi, ...) built by this compiler for this float ABI.  2026-12-10: the
    rootfs ones are the YasOS build's (softfp, fabi1), which no judge build takes (soft fabi0, hard fabi2): every yasc
    program importing a libc module failed to compile.  Built once, outside the sandbox, from libs/libc's sources"""
    import fcntl, hashlib
    cc = pathlib.Path(cc or TCC)
    libc = ROOT.parent / "libc"
    srcs = sorted(p for p in list(libc.glob("*.yc")) + list(libc.glob("*/*.yc"))
                  if re.search(r"^module\s", p.read_text(errors="replace"), re.M))
    newest = max([p.stat().st_mtime for p in srcs] + [cc.stat().st_mtime])
    key = hashlib.sha1(("%s %s %s" % (cc, fabi or "soft", newest)).encode()).hexdigest()[:12]
    if key in _MOD_DIRS: return _MOD_DIRS[key]
    d = WORK / "ymi" / key
    with open(WORK / "ymi.lock", "w") as lk:
        fcntl.flock(lk, fcntl.LOCK_EX)
        if not (d / ".ok").exists():
            shutil.rmtree(d, ignore_errors=True); d.mkdir(parents=True)
            base = [str(cc), "-mcpu=cortex-m33", "-mthumb", *(HARD if fabi else ["-mfloat-abi=soft"]), "-nostdlib",
                    "-nostdinc", "-Ilibs", "-Iinclude", "-I../../source/sys/include", "-I../tinycc/include",
                    "-D__YL_LIBC_SOURCE", "-U_FORTIFY_SOURCE", "-fmodule-dir=%s" % d, "-fsyntax-only"]
            left = srcs
            while left:   # an import builds what it needs; a pass more for any order it could not
                bad = [p for p in left if subprocess.run(base + [str(p)], cwd=str(libc), capture_output=True,
                                                         timeout=120).returncode]
                if len(bad) == len(left):
                    log("module_dir: %d libc modules do not build: %s" % (len(bad), " ".join(p.name for p in bad[:5])))
                    break
                left = bad
            (d / ".ok").write_text("")
    _MOD_DIRS[key] = d
    return d


def mod_flags(src, job, cc=None, fabi=""):
    """-fmodule-dir= for a yasc program: the job first (a program that is a module writes its interface into the first
    one, and the sandbox can write only the job), then the libc modules built for this compiler and ABI"""
    if not yasc_program(src): return []
    return ["-fmodule-dir=%s" % job, "-fmodule-dir=%s" % module_dir(cc, fabi)]


def tcc_run(src, job, level, env=None, opts=None):
    o = opts or {}
    ensure_hard_libs(None, o.get("fabi") or "")
    rc, out, err = sandbox([RUN_PY, "-c", RUN, src, job / ("build" + level), level,
                            " ".join(o.get("flags", []) + mod_flags(src, job, None, o.get("fabi") or "")),
                            o.get("fabi") or ""], job, 90, env)
    if "Compilation failed" in err or "Traceback (most recent call last)" in err:
        return "compile error", err
    return (rc, out.replace("\r", "")), err


# ---- x86_64 mode (USER 2026-12-08: a review of the x86_64 backend could not be judged, the judge ran armv8m-tcc only) ----
# source/backend/arch/x86_64/ is judged with x86_64-tcc on the host: the instrumented build in WORK/cov-x86 both compiles
# the program and counts the lines, so what is judged is what is measured (the tree's x86_64-tcc can be days older)
X86_DIR = "source/backend/arch/x86_64/"
# -Og: at -O0 gcc keeps calls of ARM-only functions in dead branches (docs/bugs/x86-64-build-at-o0-references-arm-only-
# lbuild.md); -Og's maybe-uninitialized breaks -Werror (lifetime-c-maybe-uninitialized-addr-at-og.md); -Wno-error=format
# for trees older than the tir.c fix (2026-12-08)
X86_CFLAGS = "-Wno-error=format -Wno-error=maybe-uninitialized -Og"


def x86_target(target):
    """judged on x86_64-tcc: the x86_64 backend, or a function of a shared file that only the x86_64 compiler runs
    (review_reach: e.g. tcc_ir_opt_x86_sum_idiom, #ifdef TCC_TARGET_X86_64)"""
    ts = [] if not target else [target] if isinstance(target[0], str) else list(target)
    if not ts: return False
    import review_reach
    return all(p.startswith(X86_DIR) or review_reach.x86_only(p, f) for p, f in ts)


def coverage_compiler_x86():
    """x86_64-tcc with line counters in WORK/cov-x86, rebuilt when a source of the tree is newer: no x86_64-tcc of the
    tree is kept up to date to compare with (the ARM coverage compiler follows armv8m-tcc).  Checked once a process."""
    tcc, stamp = WORK / "cov-x86" / "x86_64-tcc", WORK / "cov-x86" / ".instrumented-all"
    if _X86_CHECKED:
        return tcc
    import importlib.util
    spec = importlib.util.spec_from_file_location("coverage_opt", ROOT / "scripts" / "coverage_opt.py")
    coverage_opt = importlib.util.module_from_spec(spec); spec.loader.exec_module(coverage_opt)
    newest = max(p.stat().st_mtime for d in ("source", "include", "lib") for p in (ROOT / d).rglob("*.[chS]"))
    stale = lambda: not tcc.is_file() or not stamp.exists() or stamp.stat().st_mtime < newest
    if stale():
        import fcntl   # judges run side by side: one builds, the others wait for it
        (WORK / "cov-x86").mkdir(parents=True, exist_ok=True)
        with open(WORK / "cov-x86.lock", "w") as lk:
            fcntl.flock(lk, fcntl.LOCK_EX)
            if stale():
                log("building the x86_64 coverage compiler", True)
                coverage_opt.build_instrumented(WORK / "cov-x86", 8, coverage_opt.ALL, coverage_opt.ALL_PREFIXES, "x86_64",
                                                X86_CFLAGS)
                stamp.touch()
    _X86_CHECKED.append(1)
    return tcc


_X86_CHECKED = []


def tcc_run_x86(src, job, level, env=None, opts=None):
    """tcc_run for x86_64: build with the instrumented x86_64-tcc (its counters go to JOB), run on the host.  -ccompat
    as the ARM build has it: without it tcc takes the file as yasc (C23, strict lifetimes; 2026-12-08)"""
    tcc, exe, g = coverage_compiler_x86(), job / ("x86-O" + level), job / "gx"
    g.mkdir(parents=True, exist_ok=True)
    rc, out, err = sandbox([tcc, "-ccompat", "-B%s" % ROOT, "-w", "-O" + level, *(opts or {}).get("flags", []), src, "-o",
                            exe, "-lm"], job, 90,
                           {"GCOV_PREFIX": str(g), **(env or {})})
    if rc:
        return "compile error", err
    rc, out, err = sandbox([exe], job, 10)
    return (rc, out), err


# ---- yasc mode (USER 2026-12-08: yasc code, module.c, was out of the judge's reach: no host compiler takes it) ----
# a program with `#pragma yasc` (or a .yc file) states its own output, which stands in for the hosts:
#   // expect: LINE        one per output line, in order (an empty `// expect:` is an empty line)
#   // expect-rc: N        the exit status, 0 when absent
# tcc -O0 against that is `o0`, the -O levels against -O0 are `hit`, as for C.  A module unit makes main private:
# the program exports it (`export public { int main(void); }`).
YASC = re.compile(r"^\s*#\s*pragma\s+yasc\b", re.M)
EXPECT = re.compile(r"^\s*//\s*expect:[ \t]?(.*)$", re.M)
EXPECT_RC = re.compile(r"^\s*//\s*expect-rc:\s*(-?\d+)", re.M)


def yasc_program(src, text=None):
    return src.suffix == ".yc" or bool(YASC.search(text if text is not None else src.read_text(errors="replace")))


def judge_yasc(src, job, text):
    if not EXPECT.findall(text):
        return "rejected", "a yasc program states its output: // expect: LINE, one per line (no host compiler takes yasc)"
    return judge_stated(src, job, text)


# ---- stated output for C (USER 2026-12-08): a C program no host builds (ARM inline asm, a GNU nested function clang
# refuses) may state its output with the yasc mode's `// expect:` / `// expect-rc:` lines; it is judged against them.
# A program the hosts build is judged by the hosts whatever it states.  No sanitizer looks at it: the verifier must
# read such a program for undefined behaviour.

def judge_stated(src, job, text, x86=False):
    o = program_opts(text)
    if isinstance(o, str): return "rejected", o
    run = lambda s, j, l: (tcc_run_x86 if x86 else tcc_run)(s, j, l, opts=o)
    lines = EXPECT.findall(text)
    rc = EXPECT_RC.search(text)
    want = (int(rc.group(1)) if rc else 0, "".join(l.rstrip() + "\n" for l in lines))
    base, err = run(src, job, "0")
    if base == "compile error":
        return "error", "tcc -O0: " + err[-300:]
    if (base[0], "".join(l.rstrip() + "\n" for l in base[1].splitlines())) != want:
        return "o0", "host %r, tcc -O0 %r" % (want, base)   # "host": the stated output, so hits() and reports read it alike
    log("%s: tcc -O0 prints what the program states" % src.stem)
    wrong = {}
    for level in LEVELS:
        got, _ = run(src, job, level)
        log("%s: tcc -O%s %s" % (src.stem, level, "agrees" if got == base else "DIFFERS: %r" % (got,)))
        if got != base:
            wrong[level] = got
    if not wrong:
        return "same", ""
    level = next(iter(wrong))
    if x86:
        return "hit", json.dumps({"want": base[1], "got": {"O" + k: v[1] if isinstance(v, tuple) else v
                                                           for k, v in wrong.items()}, "irexec": None})
    _, out, err = sandbox([TCC, *([] if yasc_program(src, text) else ["-ccompat"]), "-w", *opt_cflags(o),
                           *mod_flags(src, job, None, o.get("fabi") or ""), "-O" + level, "-c", src, "-o", job / "x.o"], job, 60, {"TCC_IR_EXEC": "200"})
    culprit = re.search(r"after ([\w:]*\w)", out + err)
    return "hit", json.dumps({"want": base[1], "got": {"O" + k: v[1] if isinstance(v, tuple) else v for k, v in wrong.items()},
                              "irexec": culprit.group(1) if culprit else None})


# ---- diagnostics mode (USER 2026-12-08): the IR checks (lifetime, array bounds, taint, ...) run only under -W flags
# and the judge's -w turns them off; their bugs are a wrong or a missing diagnostic, not a wrong output.  A program with
#   // diag: FLAGS                      the -W/-f flags it is compiled with (may be empty), no -w
#   ... // expect-warning: TEXT         a warning on this line whose message contains TEXT (also /* ... */)
#   ... // expect-error: TEXT           an error on this line
# is compiled (-c) at -O0 and each level; the warnings and errors on its own lines must be exactly the expected ones.
# -O0 against the comments is `o0`, a level against -O0 is `hit`; a compiler crash is `error`.  No host is asked.
DIAG = re.compile(r"^\s*//\s*diag:(.*)$", re.M)
EXPECT_DIAG = re.compile(r"(?://|/\*)\s*expect-(warning|error):[ \t]*(.*?)[ \t]*(?:\*/.*)?$", re.M)
DIAG_FLAG = re.compile(r"-W[\w=,.+-]+|-f(?:no-)?[\w=,.+-]+")
DIAG_LINE = re.compile(r"^([^\n:]*):(\d+):(?:\d+:)?\s*(warning|error):\s*(.*)$", re.M)


def diag_flags(text):
    """(flags, the ones refused) of the `// diag:` line; None when the program has none"""
    m = DIAG.search(text)
    if not m: return None
    fl = m.group(1).split()
    return fl, [f for f in fl if not DIAG_FLAG.fullmatch(f) or f.startswith(("-fplugin", "-fdump", "-fprofile"))]


def arm_cc(cc=None, fabi=None):
    """armv8m-tcc as the judge's direct compiles call it (-c, no make): the target flags, and for the coverage
    compiler its own headers and the tests' libc headers"""
    cmd = [cc or TCC, "-mcpu=cortex-m33", "-mthumb"] + (HARD if fabi else ["-mfloat-abi=soft"])
    if cc:
        cov = pathlib.Path(cc).parent
        cmd += ["-B%s" % cov] + ["-I%s" % d for d in (cov / "include", *(ROOT / "tests/ir_tests" / d for d in (
            "libc_includes", "libc_imports", "libc_includes/newlib")))]
    return cmd


def diag_compile(src, job, level, flags, x86=False, cc=None, env=None, fabi=""):
    """[(line, kind, message)] of the program's own lines, sorted; or ('error', text) when the compiler crashed.
    cc: the ARM coverage compiler (lines_run_many), which takes its headers from its own copy"""
    yasc = yasc_program(src)
    if x86: cmd = [cc or coverage_compiler_x86(), "-B%s" % ROOT]
    else: cmd = arm_cc(cc, fabi) + mod_flags(src, job, cc, fabi)   # 2026-12-10: // float-abi: hard was ignored here
    cmd += ([] if yasc else ["-ccompat"]) + flags + ["-O" + level, "-c", src, "-o", job / "diag.o"]
    rc, out, err = sandbox(cmd, job, 60, env)
    if rc < 0 or rc > 1 or re.search(r"internal compiler error|Assertion|Segmentation|ICE:", err):
        return ("error", "tcc -O%s rc %d: %s" % (level, rc, err[-300:]))
    got = {(int(m[2]), m[3], m[4].strip()) for m in DIAG_LINE.finditer(out + err) if os.path.basename(m[1]) == src.name}
    return sorted(got)


def judge_diag(src, job, text, flags, x86=False, fabi=""):
    want = []
    for m in EXPECT_DIAG.finditer(text):
        want.append((text.count("\n", 0, m.start()) + 1, m[1], m[2]))
    def match(got):
        """the got diagnostics equal the wanted ones: each wanted (line, kind) has a message containing its text,
        and nothing else is said"""
        g = list(got)
        for line, kind, sub in want:
            hit = next((x for x in g if x[0] == line and x[1] == kind and sub in x[2]), None)
            if hit is None: return False
            g.remove(hit)
        return not g
    show = lambda ds: "".join("%d: %s: %s\n" % d for d in ds)
    base = diag_compile(src, job, "0", flags, x86, fabi=fabi)
    if isinstance(base, tuple): return "error", base[1]
    if not match(base):
        return "o0", "host %r, tcc -O0 %r" % ((0, show(want)), (0, show(base)))
    log("%s: tcc -O0 says what the program expects" % src.stem)
    wrong = {}
    for level in LEVELS:
        got = diag_compile(src, job, level, flags, x86, fabi=fabi)
        if isinstance(got, tuple): return "error", got[1]
        log("%s: tcc -O%s %s" % (src.stem, level, "agrees" if got == base else "DIFFERS: %r" % (got,)))
        if got != base: wrong[level] = show(got)
    if not wrong: return "same", ""
    return "hit", json.dumps({"want": show(base), "got": {"O" + k: v for k, v in wrong.items()}, "irexec": None})


# ---- tcc -format mode (2026-12-10, source/driver/tcc_format.c).  A program with `// judge: format` (C or yasc) is laid
# out by tcc -format; its own `// format-style: Key: value` lines become the .tcc-format next to it.  tcc -format checks
# that it kept the tokens, so its bugs are: that check failing on a correct file (a bug by its own words), a second
# run changing the output (not idempotent), and a laid-out file that builds or runs differently (a blank in a directive:
# `#define F(x)` -> `#define F (x)`).  Verdicts: hit (one of those), rejected (a file it refuses by design: an unterminated
# comment, a line splice outside a directive; or a program tcc does not build), error (a crash), same.
FORMAT_STYLE = re.compile(r"^\s*//\s*format-style:\s*(.*\S)", re.M)
FORMAT_BUG = "a bug in tcc -format"


def tcc_format(src, job, cc=None, env=None):
    """(return code, stdout, stderr) of tcc -format on src"""
    return sandbox([cc or TCC, "-format", src], job, 60, env)


def judge_format(src, job, text, o):
    styles = FORMAT_STYLE.findall(text)
    if styles:
        (job / ".tcc-format").write_text("".join(s + "\n" for s in styles))
    rc, out, err = tcc_format(src, job)
    if rc < 0 or rc > 1 or re.search(r"internal compiler error|Assertion|Segmentation", err):
        return "error", "tcc -format rc %d: %s" % (rc, err[-300:])
    if rc:
        if FORMAT_BUG in err:
            return "hit", json.dumps({"format": "token check", "why": err.strip()[-400:]})
        return "rejected", "tcc -format refuses it: " + err.strip()[-300:]
    first = job / ("fmt1" + src.suffix)
    first.write_text(out)
    rc2, out2, err2 = tcc_format(first, job)
    if rc2 or out2 != out:
        diff = "".join(list(__import__("difflib").unified_diff(out.splitlines(True), out2.splitlines(True), "once", "twice"))[:40])
        return "hit", json.dumps({"format": "not idempotent", "why": (err2.strip()[-300:] if rc2 else diff)})
    if out == text:
        log("%s: tcc -format changes nothing" % src.stem)
    # what it means: the original and the laid-out file, built and run at -O0 (yasc too: no host needed)
    a, erra = tcc_run(src, job, "0", opts=o)
    if a == "compile error":
        return "rejected", "tcc -O0 does not build the program: " + erra[-300:]
    b, errb = tcc_run(first, job, "0", opts=o)
    if b != a:
        diff = "".join(list(__import__("difflib").unified_diff(text.splitlines(True), out.splitlines(True), "in", "out"))[:60])
        return "hit", json.dumps({"format": "changes the meaning", "want": a[1], "got": {"formatted": b if b == "compile error"
                                  else b[1]}, "why": (errb[-300:] if b == "compile error" else ""), "diff": diff})
    return "same", ""


# ---- IR-file round trip (2026-12-10, source/ir/tir.c): a program with `// judge: tir` is compiled with TCC_IR_SAVE at
# -O0 and each level, every written function file is compiled back, and its code is compared with the C unit's
# (scripts/tir_roundtrip.py, -ffunction-sections).  hit: the loader refuses (or crashes on) what the writer wrote;
# tirdiff: the code differs (a field the writer or the loader drops, or what the C unit knows and the file does not
# say: a callee's body, a static's value; the detail has the diff); rejected: tcc does not build the program; same.
TIR_UNWRITTEN = re.compile(r"^tir: (\S+): \d+ things", re.M)


def tir_roundtrip_level(src, job, level, o, cc=None, env=None):
    """[(function, kind, detail)] for one level, kind as tir_roundtrip.py's; None when the program does not build"""
    sys.path.insert(0, str(ROOT / "scripts"))
    import tir_roundtrip
    save = job / ("save" + level)
    base = arm_cc(cc, o.get("fabi")) + ["-w", *([] if yasc_program(src) else ["-ccompat"]), "-ffunction-sections",
                                        *o.get("flags", []), *mod_flags(src, job, cc, o.get("fabi") or ""), "-O" + level]
    shutil.rmtree(save, ignore_errors=True)
    save.mkdir(parents=True)
    rc, out, err = sandbox(base + ["-c", src, "-o", job / ("a%s.o" % level)], job, 120, {**(env or {}), "TCC_IR_SAVE": str(save)})
    if rc:
        return None
    unwritten = set(TIR_UNWRITTEN.findall(err))
    orig = tir_roundtrip.functions(str(job / ("a%s.o" % level)))
    res = []
    for f in sorted(save.glob("*.c")):
        obj = job / ("f%s_%s.o" % (level, f.stem))
        rc, out, err = sandbox(base + ["-c", f, "-o", obj], job, 120, env)
        # 2026-12-10: a function the writer said it could not write (inline asm, label addresses, ...) is "unwritten"
        # also when the loader then refuses its file: the refusal is the writer's stated gap, not a hit
        if f.stem in unwritten:
            res.append((f.stem, "unwritten", "", f))
        elif rc:
            res.append((f.stem, "rejected", (err.strip().splitlines() or ["rc %d" % rc])[0][:300], f))
        else:
            got = tir_roundtrip.functions(str(obj)).get(f.stem)
            if f.stem not in orig: res.append((f.stem, "dropped", "", f))
            elif got == orig[f.stem]: res.append((f.stem, "same", "", f))
            else:
                diff = "\n".join(list(__import__("difflib").unified_diff(orig[f.stem], got or [], "C", "IR", lineterm=""))[:30])
                res.append((f.stem, "differs", diff, f))
    return res


def judge_tir_roundtrip(src, job, text, o):
    diffs = []
    for level in ("0",) + LEVELS:
        res = tir_roundtrip_level(src, job, level, o)
        if res is None:
            return "rejected", "tcc -O%s does not build the program" % level
        log("%s: IR round trip -O%s: %s" % (src.stem, level, ", ".join("%s %s" % (n, k) for n, k, _, _ in res) or "no function"))
        bad = [(n, d, f) for n, k, d, f in res if k == "rejected"]
        if bad:
            n, d, f = bad[0]
            return "hit", json.dumps({"tir": "rejected", "level": "O" + level, "func": n, "why": d,
                                      "file": f.read_text(errors="replace")[:4000]})
        diffs += [("O" + level, n, d) for n, k, d, _ in res if k == "differs"]
    if diffs:
        return "tirdiff", json.dumps({"differs": [{"level": l, "func": n, "diff": d} for l, n, d in diffs[:6]]})
    return "same", ""


def judge(src, job, x86=False):
    """(verdict, detail).  hit, same, o0 (tcc -O0 differs from the hosts), unclean, rejected, error.
    x86: the program is compiled by x86_64-tcc and run on the host (x86_64 mode) instead of armv8m-tcc under QEMU."""
    job.mkdir(parents=True, exist_ok=True)
    text = src.read_text()
    src = pathlib.Path(shutil.copy(src, job))  # the sandbox has a /tmp of its own
    bad = FORBIDDEN.search(re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S))
    if bad or any(h not in HEADERS for h in re.findall(r"#\s*include\s*<([^>]+)>", text)):
        return "rejected", "forbidden: %s" % (bad.group(0) if bad else "header")
    o = program_opts(text)
    if isinstance(o, str): return "rejected", o
    if x86 and (o["fabi"] or o["mode"]):
        return "rejected", "float-abi and judge: format|tir are ARM modes; this pack is judged on x86_64-tcc"
    if o["mode"] == "format": return judge_format(src, job, text, o)
    if o["mode"] == "tir": return judge_tir_roundtrip(src, job, text, o)
    run = lambda s, j, l: (tcc_run_x86 if x86 else tcc_run)(s, j, l, opts=o)
    d = diag_flags(text)
    if d:
        if d[1]: return "rejected", "diag: only -W and -f flags: %s" % " ".join(d[1])
        if x86 and yasc_program(src, text): return "rejected", "yasc programs are judged on armv8m-tcc only"
        return judge_diag(src, job, text, d[0], x86, o["fabi"] or "")
    if yasc_program(src, text):
        if x86: return "rejected", "yasc programs are judged on armv8m-tcc only"
        return judge_yasc(src, job, text)
    # a printf whose format does not match its argument is UB that depends on the ABI: on ARM a 64-bit vararg takes an
    # aligned register pair, so %llu given a u32 prints garbage under tcc and not on x86_64, a false o0 (2026-12-06,
    # three of six programs of a runtime pack).  -m32 has ARM's 32-bit long, so %lu given a uint64_t is caught too.
    # only the format errors: anything else clang refuses (a GNU nested function, ...) is the host builds' to judge
    rc, _, err = sandbox(["clang", "-m32", "-fsyntax-only", "-Werror=format", src], job, 60)
    fmt = [l for l in err.splitlines() if "-Werror,-Wformat" in l]
    if rc and fmt:
        return "rejected", "format: %s" % fmt[0]
    host = []
    # 2026-12-11: the hosts that give the expected output build for ARM's data model: -m32 (32-bit long and pointers)
    # and -funsigned-char (ARM's plain char).  x86_64 hosts made four false reports in two days (a 64-bit long, x86
    # long double sizes; batch 23 again).  The sanitizer build stays 64-bit (no 32-bit ASan runtime here): it only
    # looks for undefined behaviour, its output need not match.  long double still differs (i386 12 bytes, ARM 8).
    # -malign-double: AAPCS aligns long long and double to 8 in a struct, i386 to 4 (a false o0 in batch 24); with it
    # the hosts' struct layouts match arm-none-eabi-gcc's.
    for name, cmd in (("asan", ["clang", "-O0", "-g", "-fsanitize=undefined,address", "-fno-sanitize-recover=all",
                                "-funsigned-char"]),
                      ("clang", ["clang", "-O2", "-m32", "-malign-double", "-funsigned-char"]),
                      ("gcc", ["gcc", "-O2", "-m32", "-malign-double", "-funsigned-char"])):
        strict = ["-Werror=unsequenced", "-Werror=return-type", "-Werror=implicit-function-declaration", "-Werror=uninitialized",
                  "-Werror=format"]
        if name == "gcc":
            strict = []
        exe = job / name
        rc, _, err = sandbox(cmd + strict + [src, "-o", exe, "-lm"], job, 60)
        if rc:
            why = "%s: %s" % (name, next((l for l in err.splitlines() if "error" in l), err[:200]))
            if EXPECT.search(text):   # no host builds it (ARM asm, a nested function): its stated output stands in
                log("%s: judged against its stated output (%s)" % (src.stem, why))
                return judge_stated(src, job, text, x86)
            return "rejected", why
        rc, out, err = sandbox([exe], job, 10, limit=name != "asan")
        if rc == 124 or rc < 0 or rc > 127 or "Sanitizer" in err or "runtime error" in err:
            return "unclean", "%s: rc %d %s" % (name, rc, next((l for l in err.splitlines() if "rror" in l), ""))
        host.append((rc, out))
        log("%s: %s ok, prints %r" % (src.stem, name, out[:60]))
    if host[1] != host[2]:
        return "unclean", "the hosts disagree: %r" % host
    if host[0] != host[1]:   # the 64-bit sanitizer build: an output that depends on the data model
        log("%s: the 64-bit asan build prints %r, the 32-bit hosts %r: the hosts' output is the expected one"
            % (src.stem, host[0][1][:60], host[1][1][:60]))
    host[0] = host[1]
    if not host[0][1]:
        return "unclean", "prints nothing"
    base, err = run(src, job, "0")
    if base != host[0]:
        return ("error", "tcc -O0: " + err[-300:]) if base == "compile error" else ("o0", "host %r, tcc -O0 %r" % (host[0], base))
    log("%s: tcc -O0 agrees" % src.stem)
    wrong = {}
    for level in LEVELS:
        got, _ = run(src, job, level)
        log("%s: tcc -O%s %s" % (src.stem, level, "agrees" if got == base else "DIFFERS: %r" % (got,)))
        if got != base:
            wrong[level] = got
    if not wrong:
        return "same", ""
    level = next(iter(wrong))
    if x86:   # TCC_IR_EXEC names the pass on the ARM compiler
        return "hit", json.dumps({"want": base[1], "got": {"O" + k: v[1] if isinstance(v, tuple) else v
                                                           for k, v in wrong.items()}, "irexec": None})
    _, out, err = sandbox([TCC, "-ccompat", "-w", *opt_cflags(o), "-O" + level, "-c", src, "-o", job / "x.o"], job, 60,
                          {"TCC_IR_EXEC": "200"})
    culprit = re.search(r"after ([\w:]*\w)", out + err)
    return "hit", json.dumps({"want": base[1], "got": {"O" + k: v[1] if isinstance(v, tuple) else v for k, v in wrong.items()},
                              "irexec": culprit.group(1) if culprit else None})


IREXEC_LINE = re.compile(r"irexec: [^:\n]*:(\w+): after ([\w:]*\w): input (\d+)[^:\n]*: (.*) \(at (-?\d+)\)")


def irexec_check(src, job, opts=None):
    """The program's IR from the frontend, run by irexec on generated inputs after every pass at each level of LEVELS:
    None, or the first difference {level, func, pass, input, why}.  The IR is real (the frontend made it from C) and
    irexec picks the inputs itself, so a program whose main passed the wrong values still shows a pass that miscompiles."""
    for level in LEVELS:
        _, out, err = sandbox([TCC, "-ccompat", "-w", *opt_cflags(opts), "-O" + level, "-c", src, "-o", job / "irexec.o"],
                              job, 120, {"TCC_IR_EXEC": "200"})
        m = IREXEC_LINE.search(out + err)
        if m:
            return {"level": "O" + level, "func": m[1], "pass": m[2], "input": int(m[3]), "why": m[4][:200]}
    return None


# 2026-12-06: a program whose function is written in IR (__attribute__((tcc_ir)), feat/ir-load, source/ir/tir.c): the
# hosts cannot compile it, so the verdict is irexec's (the IR as written, run on generated inputs after every pass)
# and the IR verifier's, at each level of LEVELS.  No QEMU run.
TIR = re.compile(r"__attribute__\s*\(\(\s*tcc_ir\s*\)\)")
IRVERIFY_LINE = re.compile(r"irverify: [^:\n]*:(\w+): after ([\w:]*\w): (.*)")


def judge_tir(src, job):
    """(verdict, detail) for an IR-bodied program: rejected (the loader's error: line and reason), hit (irexec or the
    verifier saw a pass change or break the IR), same."""
    job.mkdir(parents=True, exist_ok=True)
    src = pathlib.Path(shutil.copy(src, job))
    for level in LEVELS:
        rc, out, err = sandbox([TCC, "-ccompat", "-w", "-O" + level, "-c", src, "-o", job / "tir.o"], job, 120,
                               {"TCC_IR_EXEC": "200", "TCC_IR_VERIFY": "1"})
        text = out + err
        if rc and not IREXEC_LINE.search(text) and not IRVERIFY_LINE.search(text):
            errs = [l for l in text.splitlines() if "error" in l][:3]
            return "rejected", "tir: " + (" | ".join(errs) or text.strip()[-300:])
        m = IREXEC_LINE.search(text)
        if m:
            return "hit", json.dumps({"tir": True, "level": "O" + level, "func": m[1], "pass": m[2], "input": int(m[3]),
                                      "why": m[4][:200]})
        m = IRVERIFY_LINE.search(text)
        if m:
            return "hit", json.dumps({"tir": True, "level": "O" + level, "func": m[1], "pass": m[2], "verify": m[3][:200]})
    return "same", ""


def ir_save(src, job):
    """the program's functions but main as IR files (TCC_IR_SAVE, the format a tcc_ir body takes), for the coder"""
    save = job / "save"
    save.mkdir(parents=True, exist_ok=True)
    sandbox([TCC, "-ccompat", "-w", "-O1", "-c", src, "-o", job / "save.o"], job, 120, {"TCC_IR_SAVE": str(save)})
    return "".join("--- %s (TCC_IR_SAVE) ---\n%s\n" % (f.stem, f.read_text()[:6000])
                   for f in sorted(save.glob("*.c")) if f.stem != "main")


def ir_dump(src, job):
    """The IR the frontend wrote for each function but main (what the passes start from), for the reviewer's feedback.
    irexec's dump names the functions; a function irexec cannot run is taken from -dump-ir instead."""
    _, out, _ = sandbox([TCC, "-ccompat", "-w", "-O1", "-c", src, "-o", job / "dump.o"], job, 120,
                        {"TCC_IR_EXEC": "20", "TCC_IR_EXEC_DUMP": "1"})
    parts = re.split(r"^=== irexec: (\w+) as the frontend wrote it ===\n", out, flags=re.M)
    got = ["--- %s ---\n%s" % (parts[i], re.split(r"^===", parts[i + 1], flags=re.M)[0].rstrip())
           for i in range(1, len(parts) - 1, 2) if parts[i] != "main"]
    if got:
        return "\n".join(got) + "\n"
    _, out, err = sandbox([TCC, "-ccompat", "-w", "-O1", "-dump-ir", "-c", src, "-o", job / "dump.o"], job, 120)
    secs = re.findall(r"^=== IR BEFORE OPTIMIZATIONS(?:: (\S+))? ===\n(.*?)^=== END IR BEFORE OPTIMIZATIONS(?:: \1)? ===", out + err, re.S | re.M)
    return "".join("--- %s ---\n%s" % (fn or "function %d (unnamed, in source order)" % i, t) for i, (fn, t) in enumerate(secs, 1))


def evaluate(src, job, target=None, dump_dir=None):
    """judge(), then again for a hit: a loaded machine must not make one.  With target = (path, function) a program that
    changes nothing is `missed` when less than a quarter of the function ran, and the detail says which lines did not run.
    A program that changes nothing (same or missed) goes to irexec_check: a difference there is the verdict `irexec`.
    dump_dir: write the frontend's IR of the program there (STEM.ir) for the reviewer's feedback."""
    try:
        text = src.read_text(errors="replace")
        tir = bool(TIR.search(text))
        x86 = x86_target(target)
        o = program_opts(text)
        o = o if isinstance(o, dict) else {}
        special = bool(o.get("mode"))   # format / IR round trip: no IR dump, no irexec of the program
        verdict = judge_tir(src, job) if tir else judge(src, job, x86)
        if dump_dir and verdict[0] in ("same", "hit", "o0") and not x86 and not special:
            try:
                # REVIEW_TIR=1: the coder writes IR bodies, so give it the IR in the format it writes
                if os.environ.get("REVIEW_TIR"):
                    dump = ir_save(pathlib.Path(shutil.copy(src, job)), job)
                else:
                    dump = ir_dump(pathlib.Path(shutil.copy(src, job)), job)
                (pathlib.Path(dump_dir) / (src.stem + ".ir")).write_text(dump)
            except OSError as e:
                log("%s: no IR dump: %s" % (src.stem, e))
        if verdict[0] == "same" and target:
            targets = [target] if isinstance(target[0], str) else list(target)
            got = lines_run_many(src, targets, job)
            if got is not None:
                # a few lines are the tests at the top that send the program away: under a quarter is "missed"
                texts, reached, idle = [], False, []
                absent = [name for path, name in targets if (path, name) in got and got[(path, name)] is None]
                for path, name in targets:
                    if name in absent: continue
                    ran, other = got.get((path, name), ((), ()))
                    if not ran and len(targets) > 1:
                        idle.append(name)
                        continue
                    reached |= len(ran) >= 0.25 * (len(ran) + len(other))
                    texts.append("%d of %d lines of %s ran" % (len(ran), len(ran) + len(other), name) +
                                 ("; not: " + ranges(other) if ran and other else ""))
                if idle and texts:
                    texts.append("did not run: " + ", ".join(idle))
                if absent:   # 2026-12-06: __udivmoddi4 is #if !defined __arm__: the target runtime has no such code
                    texts.append("not compiled for the target (preprocessor guard): " + ", ".join(absent))
                verdict = ("same" if reached else "missed", " | ".join(texts) or "none of the %d functions ran" % len(targets))
            else:   # 2026-12-08: an empty detail read as "nothing ran" (a runtime pack whose coverage build had failed)
                verdict = ("same", "no line counts: the target's file was not measured (see the judge log)")
            log("%s: coverage: %s" % (src.stem, verdict[1] or "unknown"))
        if verdict[0] in ("same", "missed") and not tir and not x86 and not special and not yasc_program(src, text):
            # a tcc_ir program had irexec in judge_tir already; a yasc one does not compile with -ccompat
            ix = irexec_check(pathlib.Path(shutil.copy(src, job)), job, o)
            if ix:
                ix["coverage"] = verdict[1]
                verdict = ("irexec", json.dumps(ix))
        log("%s: => %s %s" % (src.stem, verdict[0], verdict[1][:200]))
        if verdict[0] == "hit" and not tir:   # irexec on an IR file is deterministic
            log("%s: judged a second time" % src.stem)
            again = judge(src, job, x86)
            if again[0] != "hit":
                verdict = ("error", "a hit the first time only, then " + again[0])
        return verdict
    except OSError as e:
        return "error", str(e)
    finally:
        shutil.rmtree(job, ignore_errors=True)


# ---- did the program get there ----

def coverage_compiler():
    """Build the compiler with line counters in WORK/cov, a copy of the tree, when the sources are newer than it."""
    import importlib.util   # ROOT's coverage_opt.py, the tree measured (this checkout's may be older)
    spec = importlib.util.spec_from_file_location("coverage_opt", ROOT / "scripts" / "coverage_opt.py")
    coverage_opt = importlib.util.module_from_spec(spec); spec.loader.exec_module(coverage_opt)
    tcc = WORK / "cov" / "armv8m-tcc"
    # 2026-12-06: the whole compiler, not only opt/ir/backend: a frontend pack (decl) measured nothing and was called
    # incomplete.  The stamp says the copy was built so; an older one is rebuilt
    stamp = WORK / "cov" / ".instrumented-all"
    stale = lambda: not tcc.is_file() or tcc.stat().st_mtime < TCC.stat().st_mtime or not stamp.exists()
    if stale():
        # 2026-12-11: judges run side by side (one verifier per group): unlocked, every judge that saw the compiler
        # stale rebuilt WORK/cov at once and they broke each other's builds.  One builds, the others wait for it.
        import fcntl
        (WORK / "cov").mkdir(parents=True, exist_ok=True)
        with open(WORK / "cov.lock", "w") as lk:
            fcntl.flock(lk, fcntl.LOCK_EX)
            if stale():
                log("building the coverage compiler", True)
                stamp.unlink(missing_ok=True)   # a judge that comes meanwhile sees it stale and waits on the lock
                coverage_opt.build_instrumented(WORK / "cov", 8, coverage_opt.ALL, coverage_opt.ALL_PREFIXES)
                stamp.touch()
    return tcc


def lines_run(src, path, name, job):
    """(lines of the function that ran, its other lines), all levels of LEVELS together; None when there is no such file."""
    got = lines_run_many(src, [(path, name)], job)
    return got.get((path, name)) if got else None


def runtime_lines(src, targets, job):
    """the lib/ targets: their lines run on the target (review_rtcov.py: arm-none-eabi-gcc --coverage under QEMU).
    {(path, name): (ran, other)}; a function the target build does not compile (#ifdef'd out for ARM) maps to None"""
    files = sorted({p for p, _ in targets})
    (job / "rt").mkdir(parents=True, exist_ok=True)
    src = pathlib.Path(shutil.copy(src, job / "rt"))   # the sandbox has a /tmp of its own
    rc, out, err = sandbox([RUN_PY, pathlib.Path(__file__).resolve().parent / "review_rtcov.py", src, job / "rt", *files],
                           job, 240, {"TCC_REVIEW_ROOT": str(ROOT)}, limit=False)
    try: d = json.loads(out.strip().splitlines()[-1])
    except (ValueError, IndexError):
        log("%s: runtime coverage failed: %s" % (src.stem, (err or out)[-300:])); return {}
    if d.get("error"): log("%s: runtime coverage: %s" % (src.stem, d["error"][:300]))
    res = {}
    for doc in d.get("gcov", []):
        for f in doc["files"]:
            for path, name in targets:
                if not os.path.normpath(f["file"]).endswith(path): continue
                fn = next((x for x in f["functions"] if x["name"] == name), None)
                if fn is None: res[(path, name)] = None; continue
                L = [l for l in f["lines"] if fn["start_line"] <= l["line_number"] <= fn["end_line"]]
                res[(path, name)] = (sorted(l["line_number"] for l in L if l["count"]),
                                     sorted(l["line_number"] for l in L if not l["count"]))
    for t in targets:
        if t not in res and any(os.path.normpath(f["file"]).endswith(t[0]) for doc in d.get("gcov", []) for f in doc["files"]):
            res[t] = None
    return res


def lines_run_many(src, targets, job):
    """{(path, name): (lines that ran, other lines)} for several functions from one instrumented compile; None when no
    target file was compiled.  A function whose file was compiled but that has no line in it is left out.  A runtime
    target (lib/) is measured on the target (runtime_lines); one the ARM build leaves out maps to None."""
    rt = [t for t in targets if t[0].startswith("lib/")]
    if rt:
        got = runtime_lines(src, rt, job)
        rest = [t for t in targets if t not in rt]
        more = lines_run_many(src, rest, job) if rest else {}
        return {**got, **(more or {})} if got or more else None
    x86 = x86_target(targets)
    cov, job = WORK / ("cov-x86" if x86 else "cov"), job / "cov"
    (job / "g").mkdir(parents=True, exist_ok=True)
    src = pathlib.Path(shutil.copy(src, job))
    text = src.read_text(errors="replace")
    d = diag_flags(text)
    o = program_opts(text)
    o = o if isinstance(o, dict) else {"flags": [], "fabi": None, "mode": None}
    genv = {"GCOV_PREFIX": str(job / "g")}
    if o["mode"] == "format":   # as judge_format: tcc -format on the program and on what it wrote
        styles = FORMAT_STYLE.findall(text)
        if styles: (job / ".tcc-format").write_text("".join(s + "\n" for s in styles))
        rc, out, _ = tcc_format(src, job, cov / "armv8m-tcc", genv)
        if rc == 0:
            (job / ("fmt1" + src.suffix)).write_text(out)
            tcc_format(job / ("fmt1" + src.suffix), job, cov / "armv8m-tcc", genv)
    elif o["mode"] == "tir":    # as judge_tir_roundtrip: the writer and the loader at every level
        for level in ("0",) + LEVELS:
            tir_roundtrip_level(src, job, level, o, cov / "armv8m-tcc", genv)
    # 2026-12-10: -O0 too: the judge runs it (the program against the hosts), and -O0-only code was "unreachable"
    for level in () if o["mode"] else ("0",) + LEVELS:
        if d:   # diagnostics mode: compiled as judge_diag does, with its flags and no -w
            diag_compile(src, job, level, d[0], x86, coverage_compiler_x86() if x86 else cov / "armv8m-tcc", genv,
                         "" if x86 else o["fabi"] or "")
            continue
        if x86:   # compiled and linked as tcc_run_x86 does
            sandbox([coverage_compiler_x86(), "-ccompat", "-B%s" % ROOT, "-w", "-O" + level, *o["flags"], src, "-o", job / "x",
                     "-lm"], job, 60, genv)
            continue
        ensure_hard_libs(cov / "armv8m-tcc", o["fabi"] or "")
        sandbox([RUN_PY, "-c", COV_BUILD, src, job / ("b" + level), level, cov / "armv8m-tcc",
                 " ".join(o["flags"] + mod_flags(src, job, cov / "armv8m-tcc", o["fabi"] or "")),
                 o["fabi"] or ""], job, 120, genv)

    # OPT_GEN_SSA(gen, OP) / OPT_GEN_FLAT(gen, OP) put the body in opt_dsl_body_gen / opt_dsl_body_gen_flat: the macro's
    # name takes every generator of the file, a generator's name takes its own body
    def ours(name, fn):
        if name in ("OPT_GEN_FLAT", "OPT_GEN_SSA", "OPT_GEN_PHI"):
            return fn.startswith("opt_dsl_body_") and fn.endswith("_flat") == (name == "OPT_GEN_FLAT")
        return fn in (name, "opt_dsl_body_" + name, "opt_dsl_body_%s_flat" % name)
    res, found = {}, False
    bases = {path.rsplit("/", 1)[1].encode() for path, _ in targets}
    for gcda in (job / "g").rglob("*.gcda"):
        gcno = pathlib.Path("/", gcda.relative_to(job / "g")).with_suffix(".gcno")
        if not gcno.is_file():
            continue
        data = gcno.read_bytes()
        if not any(b in data for b in bases):
            continue
        shutil.copy(gcno, gcda.parent)
        out = subprocess.run(["gcov", "--json-format", "--stdout", gcda.name], cwd=gcda.parent, capture_output=True, text=True).stdout
        for doc in out.splitlines():
            for f in json.loads(doc)["files"]:
                fname = os.path.normpath(f["file"])
                for path, name in targets:
                    # the x86_64 arch sub-make compiles in its own directory: gcov names "x86_64-gen.c" bare
                    if not (fname.endswith(path) or not os.path.isabs(fname) and path.endswith("/" + fname)):
                        continue
                    found = True
                    ran, other = res.setdefault((path, name), (set(), set()))
                    for line in f["lines"]:
                        if ours(name, line.get("function_name") or ""):
                            (ran if line["count"] else other).add(line["line_number"])
    if not found:
        return None
    return {k: (sorted(r), sorted(o - r)) for k, (r, o) in res.items() if r or o}


def ranges(numbers):
    res = []
    for n in numbers:
        if res and n - res[-1][1] <= 2:
            res[-1][1] = n
        else:
            res.append([n, n])
    return ", ".join("%d-%d" % tuple(x) if x[0] != x[1] else str(x[0]) for x in res)


# ---- asking a model ----

def bodies():
    """{(path, name): source text} and the functions by name."""
    texts = {}
    for (path, name), rec in FUNCS.items():
        lines = texts.setdefault(path, (ROOT / path).read_text(errors="replace").splitlines())
        rec["text"] = "\n".join(lines[rec["line"] - 1:rec["line"] - 1 + rec["loc"]])
    return texts


def prompt(task, count, tried):
    key = (task["path"], task["name"])
    rec = FUNCS[key]
    texts = bodies()
    helpers, todo, seen, size = [], [rec["text"]], {task["name"]}, 0
    while todo:
        for word in dict.fromkeys(re.findall(r"\b(\w+)\s*\(", todo.pop(0))):
            h = FUNCS.get((task["path"], word))
            if h and word not in seen and size + len(h["text"]) < 30000:
                seen.add(word)
                size += len(h["text"])
                helpers.append(h["text"])
                todo.append(h["text"])
    callers = []
    for path, lines in texts.items():
        for i, line in enumerate(lines):
            if re.search(r"\b%s\s*\(" % re.escape(task["name"]), line) and not rec["line"] <= i + 1 < rec["line"] + rec["loc"]:
                if path == task["path"] or len(callers) < 6:
                    callers.append("%s:%d\n%s" % (path, i + 1, "\n".join(lines[max(0, i - 4):i + 8])))
    return PROMPT % {"name": task["name"], "path": task["path"], "body": rec["text"], "helpers": "\n\n".join(helpers) or "none",
                     "callers": "\n---\n".join(callers[:6]) or "none found", "count": count,
                     "tried": "\nAlready tried, do not repeat:\n" + "\n".join("- " + t for t in tried) + "\n" if tried else ""}


def ask(conf, text):
    """(answer, tokens in, tokens out)"""
    body = {"model": conf["model"], "messages": [{"role": "user", "content": text}], "max_tokens": conf["max_tokens"],
            "stream": True, "stream_options": {"include_usage": True}}
    req = urllib.request.Request(conf["url"], json.dumps(body).encode(), {"Content-Type": "application/json"})
    answer, usage, start, first, last, chunks = "", {}, time.time(), None, time.time(), 0
    log("asking %s: %d characters" % (conf["model"], len(text)))
    with urllib.request.urlopen(req, timeout=conf["timeout"]) as r, open(WORK / "live.txt", "w") as live:
        for line in r:  # server-sent events; live.txt shows the thinking too
            if not line.startswith(b"data:") or line.strip() == b"data: [DONE]":
                continue
            d = json.loads(line[5:])
            if d.get("error"):
                raise ValueError(str(d["error"])[:300])
            usage = d.get("usage") or usage
            chunks += 1
            if first is None:
                first = time.time()
                log("first token after %.0f s (model load and prompt)" % (first - start))
            if time.time() - last > 30:
                last = time.time()
                log("writing: about %d tokens, %.1f/s, %d blocks started, %s" % (
                    chunks, chunks / max(1, last - first), answer.count("```c"), "answer" if answer else "still thinking"))
            for choice in d.get("choices") or []:
                if choice.get("finish_reason") == "length":
                    log("cut off at max_tokens = %d" % conf["max_tokens"])
                delta = choice.get("delta") or {}
                answer += delta.get("content") or ""
                live.write((delta.get("reasoning_content") or "") + (delta.get("content") or ""))
                live.flush()
    return answer, usage.get("prompt_tokens", 0), usage.get("completion_tokens", 0)


REPAIR = """You wrote C programs that attack the function `%(name)s` (%(path)s) of a C compiler. Those below were not useful. Correct each
one, keep its condition and its first line, and keep it correct C that prints its results. "Lines ran" means
how much of the function the compiler executed on your program. Few or none: find the test that sent it away, in the function or in a
caller, and change the program (the shape of the control flow, the kind of access, a value the compiler cannot compute in advance).

The function:

```c
%(body)s
```

%(programs)s

Answer with exactly %(count)d blocks ```c ... ``` in the same order and nothing else.
"""


def repair_prompt(task, bad):
    rec = FUNCS[task["path"], task["name"]]
    body = "\n".join("%5d %s" % (rec["line"] + k, l) for k, l in enumerate(rec["text"].splitlines()))
    part = "Program %d\n\n```c\n%s```\n\nProblem: %s\n"
    return REPAIR % {"name": task["name"], "path": task["path"], "body": body, "count": len(bad),
                     "programs": "\n".join(part % (k + 1, f.read_text(), re.sub(r"/\S*/", "", d)) for k, (f, v, d) in enumerate(bad))}


def pick(db, backoff):
    today = datetime.date.today().isoformat()
    for name, conf in executors().items():
        used = db.execute("SELECT count(*) FROM call WHERE executor=? AND day=?", (name, today)).fetchone()[0]
        if conf.get("enabled") and backoff.get(name, (0, 0))[0] <= time.time() and (
                not conf["daily_calls"] or used < conf["daily_calls"]):
            return name, conf
    return None, None


# ---- commands ----

def cmd_add(db, args):
    review_list.state(FUNCS)
    if args.func:
        path, _, name = args.func.partition(":")
        if (path, name) not in FUNCS:
            sys.exit("no function %s in %s" % (name, path))
        recs = [FUNCS[path, name]]
    else:
        recs = [r for r in FUNCS.values() if args.family in (None, r["family"]) and r["loc"] <= 250 and r["risk"] != "low" and
                (args.reviewed or r["status"] in ("todo", "STALE"))]
        recs = sorted(recs, key=lambda r: -r["score"])
    added = 0
    for r in recs:
        for rnd in range(args.rounds):
            if added < args.n * args.rounds:
                added += db.execute("INSERT OR IGNORE INTO task(path,name,hash,round,score,state) VALUES(?,?,?,?,?,'todo')",
                                    (r["path"], r["name"], r["hash"], rnd, r["score"])).rowcount
    db.commit()
    print("%d tasks added" % added)


def cmd_run(db, args):
    lock = open(WORK / "lock", "w")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        sys.exit("a manager is running")
    stale = stale_compiler()
    if stale:
        sys.exit("armv8m-tcc is older than %s: build first" % ", ".join(stale[:3]))
    coverage_compiler()
    db.execute("UPDATE task SET state='todo' WHERE state='running'")  # left by a manager that died
    db.commit()
    end = time.time() + args.max_minutes * 60 if args.max_minutes else None
    backoff = {}  # executor: (time, seconds)
    while not (end and time.time() > end) and not PAUSE.exists():
        task = db.execute("SELECT * FROM task WHERE state='todo' ORDER BY round, score DESC LIMIT 1").fetchone()
        if not task:
            break
        FUNCS.clear()
        FUNCS.update(review_list.functions())
        rec = FUNCS.get((task["path"], task["name"]))
        if not rec or rec["hash"] != task["hash"]:
            db.execute("UPDATE task SET state='stale' WHERE id=?", (task["id"],))
            db.commit()
            continue
        name, conf = pick(db, backoff)
        if not name:
            waits = [t - time.time() for t, _ in backoff.values() if t > time.time()]
            if not waits:
                print("no executor: disabled or over the daily limit")
                break
            time.sleep(min(30, max(1, min(waits))))
            continue
        db.execute("UPDATE task SET state='running', note=? WHERE id=?", ("begun " + now(), task["id"]))
        db.commit()
        tried = [r[0] for r in db.execute("SELECT DISTINCT condition FROM program JOIN task ON task.id=program.task "
                                          "WHERE path=? AND name=?", (task["path"], task["name"]))]
        log("task %d: %s:%s round %d -> %s" % (task["id"], task["path"], task["name"], task["round"], name), True)
        folder = WORK / "programs" / ("%d" % task["id"])
        folder.mkdir(parents=True, exist_ok=True)
        start, total, compiler, bad, error = time.time(), 0, compiler_id(), [], None
        for attempt in range(2):  # the programs, then one chance to repair the useless ones
            text = repair_prompt(task, bad) if attempt else prompt(task, args.programs, tried)
            begun, answer, tin, tout, error = time.time(), "", 0, 0, None
            try:
                answer, tin, tout = ask(conf, text)
            except (OSError, ValueError, KeyError, IndexError) as e:
                error = "%s %s" % (type(e).__name__, e)
                if isinstance(e, urllib.error.HTTPError):
                    error += " " + e.read(300).decode(errors="replace")
            db.execute("INSERT INTO call(task,executor,day,ok,seconds,tokens_in,tokens_out,error) VALUES(?,?,?,?,?,?,?,?)", (
                task["id"], name, datetime.date.today().isoformat(), error is None, time.time() - begun, tin, tout, error))
            db.commit()
            if error:
                break
            (folder / ("answer%d.md" % attempt)).write_text(answer)
            files = []
            for k, block in enumerate(re.findall(r"```c\s*\n(.*?)```", answer, flags=re.S)):
                files.append(folder / ("rp%d_%d%s.c" % (task["id"], k, "r" if attempt else "")))
                files[-1].write_text(block)
            with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
                verdicts = list(pool.map(lambda f: evaluate(f, WORK / "jobs" / f.stem, (task["path"], task["name"])), files))
            if compiler != compiler_id() or stale_compiler():
                db.execute("DELETE FROM program WHERE task=?", (task["id"],))
                db.execute("UPDATE task SET state='todo', note='the compiler changed during the run' WHERE id=?", (task["id"],))
                db.commit()
                sys.exit("the compiler or its sources changed: results dropped, the task is queued again. Build, then run again")
            for f, (verdict, detail) in zip(files, verdicts):
                cond = re.search(r"condition:\s*(.*)", f.read_text())
                db.execute("INSERT INTO program(task,executor,file,condition,verdict,detail,compiler,at) VALUES(?,?,?,?,?,?,?,?)", (
                    task["id"], name, str(f), cond.group(1)[:200] if cond else "?", verdict, detail, compiler, now()))
                if verdict in ("hit", "o0", "error"):
                    log("  %s %s %s" % (verdict, f, detail[:200]), True)
            db.commit()
            total += len(files)
            log("  %s: %d programs, %.0f s, %d+%d tokens: %s" % ("repaired" if attempt else "written", len(files), time.time() - begun,
                                                                 tin, tout, " ".join(v for v, _ in verdicts)), True)
            bad = [(f, v, d) for f, (v, d) in zip(files, verdicts) if v in ("rejected", "unclean", "missed")]
            if not bad or PAUSE.exists():
                break
        if error and not total:
            wait = min(3600, max(60, backoff.get(name, (0, 30))[1] * 2))
            backoff[name] = (time.time() + wait, wait)
            db.execute("UPDATE task SET state='todo', note=? WHERE id=?", (error[:300], task["id"]))
            db.commit()
            log("  %s; %s waits %d s" % (error[:200], name, wait), True)
            continue
        if error:
            log("  the repair failed: " + error[:200], True)
        backoff.pop(name, None)
        db.execute("UPDATE task SET state=?, note=? WHERE id=?", ("done" if total else "empty", None, task["id"]))
        db.commit()
    log("manager: " + ("paused" if PAUSE.exists() else "stopped"), True)


def status_lines(db):
    today = datetime.date.today().isoformat()
    res = ["%s | %s | tasks: %s" % (now()[11:], "PAUSED" if PAUSE.exists() else "not paused", ", ".join(
        "%s %d" % tuple(r) for r in db.execute("SELECT state, count(*) FROM task GROUP BY state")) or "none")]
    for t in db.execute("SELECT * FROM task WHERE state='running'"):
        begun = re.fullmatch(r"begun (.*)", t["note"] or "")
        spent = datetime.datetime.now() - datetime.datetime.fromisoformat(begun.group(1)) if begun else None
        res.append("now: %s:%s%s" % (t["path"], t["name"], ", for %d:%02d min" % divmod(spent.total_seconds(), 60) if spent else ""))
    for r in db.execute("SELECT executor, count(*) n, sum(1-ok) bad, sum(seconds) s, sum(tokens_in) i, sum(tokens_out) o, "
                        "sum(day=?) today FROM call GROUP BY executor", (today,)):
        v = dict(db.execute("SELECT verdict, count(*) FROM program WHERE executor=? GROUP BY verdict", (r["executor"],)).fetchall())
        res.append("%s: %d calls (%d today, %d failed), %.0f min, %d+%d tokens; programs: %s" % (
            r["executor"], r["n"], r["today"], r["bad"], r["s"] / 60, r["i"], r["o"], ", ".join("%s %d" % x for x in v.items())))
    return res


def cmd_status(db, args):
    print("\n".join(status_lines(db)))


def tail(name, size=200000):
    """The last lines of a file in WORK, and its age in seconds."""
    f = WORK / name
    if not f.is_file():
        return [], None
    with open(f, "rb") as h:
        h.seek(max(0, f.stat().st_size - size))
        return h.read().decode(errors="replace").replace("\t", "    ").splitlines(), time.time() - f.stat().st_mtime


def watch(screen, db):
    curses.curs_set(0)
    curses.use_default_colors()
    for n, c in ((1, curses.COLOR_RED), (2, curses.COLOR_GREEN), (3, curses.COLOR_CYAN)):
        curses.init_pair(n, c, -1)
    screen.timeout(1000)
    back, focus = [0, 0], 0  # lines scrolled up from the end; 0 follows the end
    while True:
        rows, cols = screen.getmaxyx()
        if rows < 12 or cols < 30:
            if screen.getch() == ord("q"):
                return
            continue
        screen.erase()
        head = status_lines(db)[:5]
        for y, line in enumerate(head):
            screen.addnstr(y, 0, line, cols - 1, curses.A_BOLD)
        top, half = len(head), (rows - len(head) - 1) // 2
        for pane, (title, name, y, height) in enumerate((("events", "events.log", top, half),
                                                         ("model", "live.txt", top + half, rows - 1 - top - half))):
            lines, age = tail(name)
            lines = lines or ["nothing yet: the manager writes here from its next step on (one started before this view existed never does)"]
            lines = [w for l in lines for w in (textwrap.wrap(l, cols - 2, drop_whitespace=False) or [""])]
            room = height - 1
            back[pane] = max(0, min(back[pane], len(lines) - room))
            end = len(lines) - back[pane]
            title = "-- %s%s%s " % (title, "" if age is None else ", written %d s ago" % age,
                                    ", scrolled up %d" % back[pane] if back[pane] else "")
            screen.addnstr(y, 0, title.ljust(cols - 1, "-"), cols - 1, curses.A_REVERSE if pane == focus else curses.color_pair(3))
            for k, line in enumerate(lines[max(0, end - room):end]):
                bad = pane == 0 and re.search(r"=> hit|DIFFERS|  hit ", line)
                screen.addnstr(y + 1 + k, 0, line, cols - 1, curses.color_pair(1 if bad else 2 if "agrees" in line and not pane else 0))
        screen.addnstr(rows - 1, 0, "Tab: pane   Up/Down, PgUp/PgDn: scroll   End: follow   q: leave (the work goes on)", cols - 1)
        key = screen.getch()
        if key == ord("q"):
            return
        if key == 9:
            focus = 1 - focus
        back[focus] += {curses.KEY_UP: 1, curses.KEY_DOWN: -1, curses.KEY_PPAGE: 10, curses.KEY_NPAGE: -10}.get(key, 0)
        if key == curses.KEY_END:
            back[focus] = 0


def cmd_watch(db, args):
    try:
        curses.wrapper(watch, db)
    except KeyboardInterrupt:
        pass


def cmd_hits(db, args):
    for r in db.execute("SELECT program.*, path, name FROM program JOIN task ON task.id=program.task "
                        "WHERE verdict IN ('hit','o0') ORDER BY verdict, path, name"):
        print("%s  %s:%s\n  %s\n  condition: %s\n  %s" % (r["verdict"], r["path"], r["name"], r["file"], r["condition"], r["detail"]))


def cmd_eval(db, args):
    target = [tuple(f.split(":", 1)) for f in args.func] if args.func else None
    target = target[0] if target and len(target) == 1 else target
    if target:
        coverage_compiler()
    files = [pathlib.Path(f).resolve() for f in args.files]
    with concurrent.futures.ThreadPoolExecutor(JOBS) as pool:
        if args.ir_dump:
            os.makedirs(args.ir_dump, exist_ok=True)
        for f, (v, d) in zip(files, pool.map(lambda f: evaluate(f, WORK / "jobs" / ("eval_%s_%s_%d" % (f.stem, hashlib.sha256(str(f).encode()).hexdigest()[:6], os.getpid())), target, args.ir_dump), files)):
            print("%-8s %s %s" % (v, f.name, d))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("add")
    p.add_argument("--family")
    p.add_argument("--func")
    p.add_argument("-n", type=int, default=10)
    p.add_argument("--rounds", type=int, default=1)
    p.add_argument("--reviewed", action="store_true", help="functions that have a card too")
    p = sub.add_parser("run")
    p.add_argument("--max-minutes", type=int)
    p.add_argument("--programs", type=int, default=8)
    for c in ("status", "watch", "hits", "pause", "resume"):
        sub.add_parser(c)
    p = sub.add_parser("eval")
    p.add_argument("--func", action="append", help="FILE:FUNC: say whether the program got there; give it again for "
                   "several functions (one coverage compile, a line each; \"missed\" when none reached a quarter)")
    p.add_argument("--ir-dump", metavar="DIR", help="write the frontend's IR of each program that compiled (STEM.ir) to DIR")
    p.add_argument("files", nargs="+")
    args = ap.parse_args()
    if args.cmd in ("run", "eval") and "TCC_REVIEW_SCOPE" not in os.environ:  # one memory limit for everything started here
        os.environ["TCC_REVIEW_SCOPE"] = "1"
        os.execvp("systemd-run", ["systemd-run", "--user", "--scope", "--quiet", "-p", "MemoryMax=10G", "-p", "MemorySwapMax=0",
                                  sys.executable, *sys.argv])
    db = database()
    if args.cmd == "pause":
        PAUSE.touch()
    elif args.cmd == "resume":
        PAUSE.unlink(missing_ok=True)
    else:
        if args.cmd == "add":
            FUNCS.update(review_list.functions())
        globals()["cmd_" + args.cmd](db, args)


FUNCS = {}

if __name__ == "__main__":
    main()
