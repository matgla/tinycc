#!/usr/bin/env python3
"""review_reach.py [--rebuild]: which compiler functions a C program the judge accepts can reach at all.

USER 2026-12-06 ("każde review kończy się błędem"): triage picked functions the judge cannot test.  The judge compares
tcc with gcc and clang on the host, so a program must be plain C both accept; yasc code (module.c: `module`, `export`),
GNU nested functions (clang refuses them) and paths behind flags the judge does not pass are out of its reach, and a
review of them ends "no program ran a line of the target" however many reworks it gets.

This compiles a corpus (tests/tests2 and tests/ir_tests, the files clang accepts as the judge would) with the judge's
coverage compiler at the judge's levels (yasc files too: the judge has a yasc mode) and records every function that ran a line: ~/.cache/tinycc-review/reach.json,
{"tcc": mtime of the coverage compiler, "files": [instrumented source paths], "reached": ["path:func", ...]}.  It is
rebuilt when the coverage compiler is newer.  `unreachable(path, func)` says whether a function is out of the judge's
reach: its file is instrumented and no corpus program ran it.  ROOT is TCC_REVIEW_ROOT or the shared tree."""
import concurrent.futures as cf, json, os, pathlib, re, subprocess, sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = pathlib.Path(os.environ.get("TCC_REVIEW_ROOT") or os.path.expanduser("~/repos/yasos.zig/libs/tinycc")).resolve()
WORK = pathlib.Path(os.environ.get("TCC_REVIEW_DIR", "~/.cache/tinycc-review")).expanduser()
OUT = WORK / "reach.json"
LEVELS = ("0", "1", "2", "s")   # the levels the judge's coverage counts (review_pipeline.lines_run_many: -O0 too, 2026-12-10)
JOBS = 16
# the flags of the IR checks (bounds.c, taint.c, lifetime.c: their tcc_ir_*_active) for the diagnostics mode's reach
DIAG_FLAGS = ["-Wall", "-Wextra", "-Warray-bounds=2", "-Wtainted-format", "-Wlifetime"]
# 2026-12-10 (USER "zrób 1-4"): the program options of the judge (review_pipeline.program_opts), one pass each, so a
# function only they run is in reach in that mode: `// flags:` (these four), `// float-abi: hard`, `// judge: format`,
# `// judge: tir`
OPT_FLAGS = "-g -fsanitize=undefined -fstack-protector-strong"   # not -fstack-usage: it writes .su files into the tree
OPT_LEVELS = ("0", "1")
MODES = ("flags", "hard", "format", "tir")
STRICT = ["-Werror=unsequenced", "-Werror=return-type", "-Werror=implicit-function-declaration", "-Werror=uninitialized"]


def corpus():
    fs = sorted((ROOT / "tests/tests2").glob("*.c")) + sorted((ROOT / "tests/ir_tests").glob("*.c"))
    return [f for f in fs if f.stat().st_size < 200000]


def accepted(f):
    """clang takes it as the judge's host builds do (no nested functions), or it is yasc, which the judge's yasc mode
    takes without a host (2026-12-08)"""
    import re
    if re.search(r"^\s*#\s*pragma\s+yasc\b", f.read_text(errors="replace"), re.M): return True
    r = subprocess.run(["clang", "-fsyntax-only", "-w", *STRICT, str(f)], capture_output=True, cwd=f.parent, timeout=60)
    return r.returncode == 0


def build(log=print):
    sys.path.insert(0, str(HERE)); os.environ.setdefault("TCC_REVIEW_ROOT", str(ROOT))
    import review_pipeline as rp
    tcc = rp.coverage_compiler(); cov = tcc.parent
    fs = corpus()
    with cf.ThreadPoolExecutor(JOBS) as ex:
        hosted = [f for f, a in zip(fs, ex.map(accepted, fs)) if a]
    # 2026-12-08: a program no host builds states its output (review_pipeline.judge_stated), so every corpus file is
    # one the judge takes on ARM; the x86_64 mode asks the hosts, so it takes only theirs
    ok = fs
    log("reach: %d of %d corpus files are plain C the hosts build" % (len(hosted), len(fs)))
    base = WORK / "reach"; subprocess.run(["rm", "-rf", "--", str(base)]); base.mkdir(parents=True)
    x86 = [f for f in hosted if not re.search(r"^\s*#\s*pragma\s+yasc\b", f.read_text(errors="replace"), re.M)]
    tx = rp.coverage_compiler_x86()
    rp.ensure_hard_libs(tcc); rp.ensure_hard_libs(tcc, "")

    # the judge's build (rp.COV_BUILD: its flags and tcc's own link step) per level, 2026-12-08: a bare -c left the
    # linker unmeasured; and the x86_64 mode's build, so a shared function only x86_64-tcc runs is in reach there
    def one(i_f):
        i, f = i_f; k = i % JOBS; g, gx, gd = base / ("g%d" % k), base / ("gx%d" % k), base / ("gd%d" % k)
        gm = {m: base / ("m%s%d" % (m, k)) for m in MODES}
        y = base / ("y%d" % k)   # the first -fmodule-dir of a yasc file (rp.mod_flags): a module writes its interface there
        for d in (g, gx, gd, y, *gm.values()): d.mkdir(exist_ok=True)
        # the program options: flags and hard float through the judge's build; tcc -format twice; the IR round trip
        for m, extra, fabi in (("flags", OPT_FLAGS, ""), ("hard", "", "hard")):
            for lv in OPT_LEVELS:
                subprocess.run(["rm", "-rf", "--", str(base / ("o%d" % k))])
                subprocess.run([str(rp.RUN_PY), "-c", rp.COV_BUILD, str(f), str(base / ("o%d" % k)), lv, str(tcc),
                                " ".join([extra] + rp.mod_flags(f, y, tcc, fabi)).strip(), fabi],
                               cwd=ROOT, env=dict(os.environ, GCOV_PREFIX=str(gm[m])), capture_output=True, timeout=300)
        genv = {"GCOV_PREFIX": str(gm["format"])}
        rc, out, _ = rp.tcc_format(f, gm["format"], tcc, genv)
        if rc == 0:
            (gm["format"] / ("fmt1" + f.suffix)).write_text(out)
            rp.tcc_format(gm["format"] / ("fmt1" + f.suffix), gm["format"], tcc, genv)
        try: rp.tir_roundtrip_level(f, gm["tir"], "1", {}, tcc, {"GCOV_PREFIX": str(gm["tir"])})
        except Exception: pass
        # the diagnostics mode (review_pipeline.judge_diag): the checks' flags, no -w, -O0 too.  Its compile is
        # sandboxed (only the job dir is writable), so the job dir is where the counters go
        for lv in ("0",) + LEVELS:
            rp.diag_compile(f, gd, lv, DIAG_FLAGS, cc=tcc, env={"GCOV_PREFIX": str(gd)})
        for lv in LEVELS:
            # a fresh output dir: make takes an ELF of the last level (or of a same-named file) as up to date
            subprocess.run(["rm", "-rf", "--", str(base / ("b%d" % k))])
            subprocess.run([str(rp.RUN_PY), "-c", rp.COV_BUILD, str(f), str(base / ("b%d" % k)), lv, str(tcc),
                            " ".join(rp.mod_flags(f, y, tcc, ""))], cwd=ROOT,
                           env=dict(os.environ, GCOV_PREFIX=str(g)), capture_output=True, timeout=300)
            if f in xs:
                subprocess.run([str(tx), "-ccompat", "-B%s" % ROOT, "-w", "-O" + lv, str(f), "-o", str(base / ("x%d" % k)), "-lm"],
                               env=dict(os.environ, GCOV_PREFIX=str(gx)), capture_output=True, timeout=120)
    xs = set(x86)
    # one gcda tree per worker slot, so no two compilers merge into one file at once (i % JOBS runs in order)
    with cf.ThreadPoolExecutor(JOBS) as ex:
        list(ex.map(lambda k: [one((i, f)) for i, f in enumerate(ok) if i % JOBS == k], range(JOBS)))
    names = {}
    for q in (ROOT / "source").rglob("*.c"): names.setdefault(q.name, []).append(str(q.relative_to(ROOT)))
    bybase = {k: v[0] for k, v in names.items() if len(v) == 1}
    reached, files = set(), set()
    reached_x86, reached_diag = set(), set()
    reached_mode = {m: set() for m in MODES}
    for g in sorted(base.glob("g*")) + sorted(base.glob("m*")):
        mm = next((m for m in MODES if re.fullmatch("m%s\\d+" % m, g.name)), None)
        into = reached_mode[mm] if mm else reached_x86 if g.name.startswith("gx") else reached_diag if g.name.startswith("gd") \
            else reached
        for gcda in g.rglob("*.gcda"):
            gcno = pathlib.Path("/", gcda.relative_to(g)).with_suffix(".gcno")
            if not gcno.is_file(): continue
            subprocess.run(["cp", str(gcno), str(gcda.parent)])
            out = subprocess.run(["gcov", "--json-format", "--stdout", gcda.name], cwd=gcda.parent, capture_output=True,
                                 text=True).stdout
            for doc in out.splitlines():
                for fl in json.loads(doc)["files"]:
                    p = os.path.normpath(fl["file"]); i = p.find("source/")
                    if i >= 0: p = p[i:]
                    # an arch sub-make compiles in its own directory: gcov names "arm-thumb-asm.c" bare (2026-12-08:
                    # the inline assembler was "unreachable"); a name only one source file has is that file
                    elif p in bybase: p = bybase[p]
                    else: continue
                    if into is reached: files.add(p)
                    for fn in fl.get("functions", []):
                        if fn.get("execution_count"): into.add("%s:%s" % (p, fn["name"]))
    d = {"tcc": tcc.stat().st_mtime, "corpus": len(ok), "files": sorted(files), "reached": sorted(reached),
         "reached_x86": sorted(reached_x86), "reached_diag": sorted(reached_diag - reached)}
    for m in MODES: d["reached_" + m] = sorted(reached_mode[m] - reached - reached_diag)
    json.dump(d, open(OUT, "w"))
    log("reach: %d functions ran in %d instrumented files (%s)" % (len(reached), len(files), OUT))
    return d


_D = {}


def data(log=print, rebuild=False):
    if not _D or rebuild:
        try: d = json.load(open(OUT))
        except (OSError, ValueError): d = None
        tcc = WORK / "cov" / "armv8m-tcc"
        if rebuild or not d or "reached_tir" not in d or not tcc.exists() or d["tcc"] < tcc.stat().st_mtime: d = build(log)
        _D.clear(); _D.update(d, files_set=set(d["files"]), reached_set=set(d["reached"]),
                              reached_x86_set=set(d["reached_x86"]), reached_diag_set=set(d["reached_diag"]),
                              **{"reached_%s_set" % m: set(d.get("reached_" + m, ())) for m in MODES})
    return _D


def unreachable(path, func, log=print):
    """True when the judge cannot reach the function: no plain-C corpus program ran it, or its file is not in the ARM
    compiler the judge runs at all (the hardware-FPU variants; x86_64 has a judge mode of its own since 2026-12-08).
    lib/ is the runtime, measured on the target (runtime_lines): only a file the ARMv8-M runtime does not build is out."""
    if path.startswith("lib/"):
        # 2026-12-08: a runtime file the ARMv8-M runtime does not build (lib/atomic.S's A32 code, bcheck.c, the x86_64
        # helpers) runs in no program the judge makes: two __atomic_compare_exchange_N reviews of A32 code ended incomplete
        import review_rtcov
        return path not in review_rtcov.RUNTIME
    if path.startswith("source/backend/arch/x86_64/"): return False   # judged in x86_64 mode (review_pipeline.x86_target)
    if not path.startswith("source/"): return False
    d = data(log); k = "%s:%s" % (path, func)
    # in reach on ARM, or else in the x86_64 mode (judged there: review_pipeline.x86_target via x86_only)
    return (path not in d["files_set"] or k not in d["reached_set"]) and k not in d["reached_x86_set"] and \
        k not in d["reached_diag_set"] and not any(k in d["reached_%s_set" % m] for m in MODES)


def mode(path, func):
    """the judge mode that reaches the function: "x86" (x86_64-tcc on the host), "diag" (only with the checks' -W flags:
    a `// diag:` program), "flags" / "hard" / "format" / "tir" (only with that program option), "" (the plain one) or
    None (out of reach)"""
    if path.startswith("source/backend/arch/x86_64/"): return "x86"
    d = data(lambda *a: None); k = "%s:%s" % (path, func)
    if path in d["files_set"] and k in d["reached_set"]: return ""
    if k in d["reached_x86_set"]: return "x86"
    if k in d["reached_diag_set"]: return "diag"
    return next((m for m in MODES if k in d.get("reached_%s_set" % m, ())), None)


def x86_only(path, func):
    """a function of a shared file (source/opt, ...) that the ARM build of the corpus never runs and the x86_64 one does:
    the judge takes it in x86_64 mode.  The judge does not rebuild the reach data for this: no data, False"""
    if not _D:
        try: d = json.load(open(OUT))
        except (OSError, ValueError): return False
        if "reached_diag" not in d: return False
        _D.update(d, files_set=set(d["files"]), reached_set=set(d["reached"]), reached_x86_set=set(d["reached_x86"]),
                  reached_diag_set=set(d["reached_diag"]))
    k = "%s:%s" % (path, func)
    return k not in _D["reached_set"] and k in _D["reached_x86_set"]


if __name__ == "__main__":
    d = data(rebuild="--rebuild" in sys.argv)
    for a in sys.argv[1:]:
        if ":" in a: print(a, "UNREACHABLE" if unreachable(*a.split(":", 1)) else "reached")
