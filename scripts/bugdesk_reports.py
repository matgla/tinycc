#!/usr/bin/env python3
"""bugdesk_reports.py: the bug fixer's report tools (USER 2026-12-05/06), used by the AI chat (bugdesk_ai.py).

  report(loop, ask)  stage 3: a docs/bugs report for a loop dir of the local review pipeline
                     (~/.cache/tinycc-review/fsec/<variant>/<task>, with hits) -> LOOP/report.md.  First the
                     duplicate check (USER 2026-12-06): a tool picks the open reports that name the pass that fixes the
                     program (bisected over TCC_DISABLE_PASS when no name of the pack's file does) or the reviewed
                     functions; the model says duplicate / second-way / new (LOOP/dedup.md).  Duplicate: no report;
                     second-way: report.md is the section to append to that report; new: the full report.
  gaps(loops, ask)   what the tools lacked when those reports were written, as top-priority tooling bug reports
                     -> ~/.cache/tinycc-review/chat/gaps-<time>.md

`ask(prompt, label) -> text` is the model (the chat service passes Qwen3.8-Flash-Next on Strata).  The evidence comes
from the review-irexec judge (scripts/review_pipeline.py with the irexec verdict): BUGFIX_REVIEW_SCRIPTS names its
directory, TCC_REVIEW_ROOT the tree whose armv8m-tcc it runs.  Nothing is written into the tinycc tree.

python3 bugdesk_reports.py --evidence LOOP...   gathers LOOP/report.evidence.md and report.facts.json only (CPU, no model).
python3 bugdesk_reports.py --candidates LOOP... the open reports the duplicate check would show the model (after --evidence)."""
import glob, json, os, re, shutil, subprocess, sys, time

H = os.path.expanduser("~")
sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import bugdesk_config as CFG
FSEC = CFG.CACHE + "/fsec"
CHAT = CFG.CACHE + "/chat"
TREE = CFG.TREE
os.environ.setdefault("TCC_REVIEW_ROOT", TREE)
sys.path.insert(0, os.environ.get("BUGFIX_REVIEW_SCRIPTS") or os.path.dirname(os.path.abspath(__file__)))   # review_pipeline with the irexec verdict sits next to this file
_rp = None


def rp():
    """review_pipeline, imported on first use (it builds nothing at import)"""
    global _rp
    if _rp is None:
        import review_pipeline
        _rp = review_pipeline
    return _rp


def fmt():
    return open(TREE + "/docs/bugs/README.md").read().split("## Format", 1)[1].split("`**Tags:**", 1)[0]


def all_pass_names():
    g = subprocess.run(["grep", "-rhoE", 'tcc_ir_opt_pass_disabled[(]"[^"]+"[)]', TREE + "/source"],
                       capture_output=True, text=True).stdout
    # 2026-12-06: the pipeline table's passes (PASS*("name", ...), opt/engine) are checked by name in pipeline_run.c
    t = subprocess.run(["grep", "-rhoE", r'\bPASS[A-Z_]*\("[^"]+"', TREE + "/source/opt/engine"],
                       capture_output=True, text=True).stdout
    return sorted(set(re.findall(r'"([^"]+)"', g + t)))


# what the tools can do, for the model (checked against the tree 2026-12-06; keep it true when a tool changes)
TOOLS = """# The tools of the bug-finding framework (facts)

- The judge (scripts/review_pipeline.py eval): compiles a program with clang (ASan+UBSan), clang -O2, gcc -O2 and tcc
  -O0/-O1/-O2/-Os (Cortex-M33 under QEMU) and compares outputs. Verdicts: hit, same, missed (the target function ran under
  a quarter of its lines, gcov build), unclean, rejected, o0 (tcc -O0 already differs from the agreeing hosts: wrong code
  at -O0, reported like a hit; the -O passes are not the cause), irexec (a program that changes nothing, under TCC_IR_EXEC a
  pass changed what the IR does on generated inputs). On a hit it names the pass irexec blames. --ir-dump writes the
  frontend IR of each function.
- irexec (TCC_IR_EXEC=N, source/ir/irexec.c, docs/ir_checks.md): runs the frontend's IR as the reference on generated
  inputs and after every pass; reports the first pass after which the IR behaves differently. Not covered (counted
  unsupported): variadic functions, asm, VLA, setjmp, complex numbers, nested functions, one-instruction aggregate
  loads/stores, self-recursion, most of libc, and IJUMP (computed goto). TCC_IR_EXEC_DUMP=1 prints the frontend IR and the
  IR after the failing pass (named by function). After register allocation it reports "after regalloc" for every RA pass.
- -dump-ir (debug builds): the IR of each function at "IR BEFORE OPTIMIZATIONS", "IR AFTER LOOP ROTATION", "IR AFTER
  OPTIMIZATIONS"; the sections do not name the function.
- -dump-ir-passes=NAME[,NAME]|all: the IR after each named pass ("=== AFTER <pass> ==="), so the IR before a pass is the
  section of the pass before it; unnamed sections. The orig_index side tables (barrel_shifts, zero_half64,
  shift64_dead_half, bfi_params) are not printed by any dump (docs/bugs/ir-dump-hides-orig-index-side-tables.md).
- TCC_DISABLE_PASS=a,b,...: turns off the passes that ask tcc_ir_opt_pass_disabled("name") (about 190 names). Stages
  without such a check (frontend lowering, parts of codegen) cannot be turned off.
- TCC_IR_VERIFY: IR well-formedness checks after passes.
- The unit tests (tests/unit/arm/armv8m): ir_build.h builds IR by hand (utb_emit, utb_symref, is_jump_target), ir_eval.h
  interprets straight-line IR without memory or globals.
"""

REPORT = """You write a bug report for a TinyCC fork (ARM Thumb-2, SSA/IR optimizer) in the project's report format.
A local review found a C program that the compiler miscompiles. Everything you may rely on is below: the function's
pack with the whole pass file, the reviewer's analysis, the program, the outputs, the IR before the passes and after
the pass that changed the program's behaviour, and runs with suspect passes disabled.

Rules:
- Only claims the material supports. Root cause: the file, function and line from the code shown, and the missing
  condition in one sentence ("Missing condition: ..."). If the evidence shows the bug but the deciding fact lies in
  code not shown (e.g. where a flag is set, the front end, another pass), say exactly what is not shown and what
  must be checked there, instead of guessing.
- The reviewer's analysis can be wrong: check every claim of it against the code, the IR and the outputs.
- Reproducer: the program, the -O levels, the correct output (hosts, and tcc -O0 unless -O0 is the wrong one: an o0
  verdict) and the wrong one; the IR lines the
  pass sees and what it leaves, taken from the dumps (shorten them to the relevant lines).
- Say what the TCC_DISABLE_PASS runs show (which pass name, if any, makes -O1 correct).
- Regression lock: None. Likely fix: one or two options with their cost, then "Not verified (no compiler change made)".
  End with `**Fix complexity:** S|M|L`, then a `## Missing evidence` section (what you needed and did not get, and which
  tool below would give it, or that none does), then a `## Full program` section.
- Header: Status open, Severity correctness (miscompile), Found {DATE} (local review pipeline), Reported by
  {CODER} (report, reproducer) + {ANALYST} (analysis).
- Output only the report in Markdown, nothing before or after it.

# Report format (docs/bugs/README.md)
{FORMAT}

{TOOLS}

# Evidence
{EVIDENCE}

# The reviewer's analysis
{PATHS}

# The function's pack and the pass file
{CODE}"""

GAPS = """You wrote the bug reports below, from the evidence below, with the tools described below. Where a report could
not name the root cause or prove it, find what the TOOLS lacked (not the models, not the prompts). For every gap:
- what was needed, at which point of which report, and why it decides the root cause or the proof;
- why none of the tools described gives it (cite the fact about the tool; a tool that exists is not a gap);
- the smallest change to a tool that would give it, and how the result would have changed the report.
Only gaps the reports actually hit; no wish list. Order them by how much they block finding root causes. Use only
commands and options the tool facts name; say "not verified" for any output you have not seen.

Then write each gap as a bug report in the project's format below, one report per gap, separated by a line with exactly
`=====`. Header: **Status:** open · **Severity:** tooling (blocks bug finding) · **Priority:** top · **Found:** {DATE}
(report review) · **Reported by:** qwen4-35b-q8. Sections: Summary; Reproducer (program, commands, what the tool
prints now vs what it should); Root cause (which tool, file, what it lacks); Regression lock: None; Likely fix (one or
two options with cost, "Not verified"); **Fix complexity:** S|M|L. Start with the analysis, then a line `## Reports`.

# Report format (docs/bugs/README.md)
{FORMAT}

{TOOLS}

{REPORTS}
"""


def loop_dir(name):
    """'next35-l2/gdcse', a path, or a dir -> the loop dir (fsec/<variant>/<task>), or None"""
    for c in (name, os.path.join(FSEC, name), os.path.expanduser(name)):
        c = c.rstrip("/")
        if os.path.isfile(c): c = os.path.dirname(c)
        if os.path.isfile(os.path.join(c, "code.md")) and os.path.isdir(os.path.join(c, "fsec")): return os.path.abspath(c)
    return None


def loops_with_hits(maxage=7 * 86400):
    """[(loop dir, hits, has report.md)] of the last week, newest first"""
    out = []
    for vf in glob.glob(FSEC + "/*/*/fsec/r*.verdicts"):
        d = os.path.dirname(os.path.dirname(vf))
        if time.time() - os.path.getmtime(vf) > maxage or any(x[0] == d for x in out): continue
        n = sum(len(re.findall(r"^(?:hit|irexec|o0)\s", open(f).read(), re.M)) for f in glob.glob(d + "/fsec/r*.verdicts"))
        if n: out.append((d, n, os.path.exists(d + "/report.md")))
    return sorted(out, key=lambda x: -os.path.getmtime(x[0] + "/code.md"))


O0_LINE = re.compile(r"^o0\s+(\S+\.c) host (\(.*?\)), tcc -O0 (\(.*\))$", re.M)


def hits(d):
    """[(program, {want, got, irexec, o0})] of a loop: hit, irexec and (USER 2026-12-07) o0, tcc -O0 already differs
    from the agreeing hosts: wrong code too (ABI, front end, codegen), filed like a hit"""
    import ast
    out = []
    for vf in sorted(glob.glob(d + "/fsec/r*.verdicts")):
        text = open(vf).read()
        for m in re.finditer(r"^(hit|irexec)\s+(\S+\.c) (\{.*\})$", text, re.M):
            p = d + "/out/" + m[2]
            if os.path.exists(p):
                v = json.loads(m[3])
                if m[1] == "irexec":   # irexec verdict: no output difference, the pass irexec saw change the IR
                    v = {"want": None, "got": {v.get("level", "O1"): None}, "irexec": v.get("pass"), "irexec_detail": v}
                out.append((p, v))
        for m in O0_LINE.finditer(text):
            p = d + "/out/" + m[1]
            if not os.path.exists(p): continue
            try: host, base = ast.literal_eval(m[2]), ast.literal_eval(m[3])
            except (ValueError, SyntaxError): continue
            out.append((p, {"want": host[1], "got": {"O0": base[1]}, "irexec": None, "o0": True,
                            "want_rc": host[0], "got_rc": base[0]}))
    # a real output difference first (an -O level against a right -O0 before o0), then irexec named a pass, then the
    # shortest program
    return sorted(out, key=lambda h: (h[1]["want"] is None, bool(h[1].get("o0")), h[1].get("irexec") is None,
                                      len(open(h[0]).read())))


def _pass_names(d, ix):
    base = os.path.basename(open(d + "/functions").read().split()[0])[:-2]
    names = [ix] if ix and ix != "regalloc" else []
    for n in (base, "ra:" + base, "ssa:" + base, "flat:" + base):
        if n not in names: names.append(n)
    return names


def _opt_flags(label):
    """[(-fno-NAME, pass)] of the option-gated passes that run between the dump point `label` and the one before it in
    source/opt/function_pipeline.c (TCC_OPT(tcc_state, opt_X) -> libtcc.c's option table)"""
    if not label: return []
    try:
        pl = open(os.path.join(TREE, "source/opt/function_pipeline.c")).read().split("\n")
        tab = dict(re.findall(r"offsetof\(TCCState, (opt_\w+)\), 0, \"([\w-]+)\"",
                              open(os.path.join(TREE, "source/driver/libtcc.c")).read()))
    except OSError: return []
    at = next((i for i, l in enumerate(pl) if 'DUMP_IR_AFTER_PASS(ir, "%s")' % label in l), None)
    if at is None: return []
    lo = max([i for i in range(at) if "DUMP_IR_AFTER_PASS(" in pl[i]] or [0])
    opts = list(dict.fromkeys(re.findall(r"TCC_OPT\(tcc_state, (opt_\w+)\)", "\n".join(pl[lo:at]))))
    return [("-fno-" + tab[o], o[4:]) for o in opts if o in tab]


def _dumps(src, job, level, passes):
    """(frontend IR of the functions but main, IR after the pass irexec blames, irexec's line, -dump-ir-passes text)"""
    R = rp()
    _, out, err = R.sandbox([R.TCC, "-ccompat", "-w", "-O" + level, "-c", src, "-o", job / "x.o"], job, 120,
                            {"TCC_IR_EXEC": "200", "TCC_IR_EXEC_DUMP": "1"})
    secs = re.split(r"^(=== irexec: .* ===)\n", out, flags=re.M)
    front, after = [], []
    for i in range(1, len(secs) - 1, 2):
        head, body = secs[i], secs[i + 1].rstrip()
        if " main " in head: continue
        (after if " after " in head else front).append(head + "\n" + body[:4000])
    line = next((l for l in err.splitlines() if l.startswith("irexec:") and ("after " in l or "unsupported" in l)), "")
    if not front:   # irexec cannot run it: the -dump-ir section before the optimizations (unnamed)
        _, o2, e2 = R.sandbox([R.TCC, "-ccompat", "-w", "-O" + level, "-dump-ir", "-c", src, "-o", job / "y.o"], job, 120)
        secs2 = re.findall(r"^=== IR BEFORE OPTIMIZATIONS(?:: (\S+))? ===\n(.*?)^=== END IR BEFORE OPTIMIZATIONS(?:: \1)? ===", o2 + e2, re.S | re.M)
        front = ["=== -dump-ir BEFORE OPTIMIZATIONS, %s ===\n%s" % (fn or "function %d of the file (unnamed)" % i, t[:4000])
                 for i, (fn, t) in enumerate(secs2, 1)]
    # the IR around the suspect pass: the section of the pass before it and its own (-dump-ir-passes=all)
    around = ""
    _, o3, e3 = R.sandbox([R.TCC, "-ccompat", "-w", "-O" + level, "-dump-ir-passes=all", "-c", src, "-o", job / "z.o"],
                          job, 120)
    secs3 = re.findall(r"^=== AFTER (\S+?)(?:: \S+)? ===\n(.*?)^=== END AFTER \1(?:: \S+)? ===", o3 + e3, re.S | re.M)
    for n in passes:
        idx = [i for i, (p, _) in enumerate(secs3) if p == n]
        for i in idx[:2]:   # the first two functions that have it (main comes last in the file usually)
            if i > 0 and secs3[i - 1][1] != secs3[i][1]:   # the pass changed something there
                around += "=== before %s (after %s) ===\n%s=== after %s ===\n%s\n" % (
                    n, secs3[i - 1][0], secs3[i - 1][1][:3000], n, secs3[i][1][:3000])
        if around: break
    return "\n".join(front), "\n".join(after), line, around


def _bisect(R, src, job, level, want, names):
    """([pass], note): halve the TCC_DISABLE_PASS set while one half alone still gives the correct output.  Stops when
    neither half does (more than one pass is needed): the note says so and names the smallest set found."""
    cur, n = list(names), 0
    while len(cur) > 1:
        a, b = cur[:len(cur) // 2], cur[len(cur) // 2:]
        for half in (a, b):
            n += 1
            sub = job / ("bis%d" % n); sub.mkdir()
            got, _ = R.tcc_run(src, sub, level, {"TCC_DISABLE_PASS": ",".join(half)})
            if isinstance(got, tuple) and got[1] == want:
                cur = half; break
        else:
            return [], ("- bisect over the gated passes (%d runs): no single pass; the correct output needs %d of them "
                        "off together: %s" % (n, len(cur), ", ".join(cur[:12]) + (" ..." if len(cur) > 12 else "")))
    return cur, "- bisect over the gated passes (%d runs): TCC_DISABLE_PASS=%s alone prints the correct output" % (n, cur[0])


def evidence(d):
    hs = hits(d)
    if not hs: return None
    src0, v = hs[0]
    R = rp()
    job = R.pathlib.Path(R.WORK / "jobs" / ("report_%d" % os.getpid())); job.mkdir(parents=True, exist_ok=True)
    try:
        src = R.pathlib.Path(shutil.copy(src0, job))
        level = next(iter(v["got"]))[1:]
        names = _pass_names(d, v.get("irexec"))
        runs, fixed, errs, flagged = [], [], [], []
        all_ok = False
        if v["want"] is not None:
            every = all_pass_names()
            for n in names + [",".join(every)]:
                sub = job / ("off%d" % len(runs)); sub.mkdir()   # a build dir each: qemu_run reuses a build
                got, err = R.tcc_run(src, sub, level, {"TCC_DISABLE_PASS": n})
                ok = isinstance(got, tuple) and got[1] == v["want"]
                if got == "compile error": errs.append(err[-600:])
                if ok and "," not in n: fixed.append(n)
                if ok and "," in n: all_ok = True
                runs.append("- TCC_DISABLE_PASS=%s -O%s: %s" % ("<every gated pass>" if "," in n else n, level,
                            "prints the correct output" if ok else "still wrong: %r" % (got[1] if isinstance(got, tuple) else got)))
            if all_ok and not fixed:   # 2026-12-06: no name of the pack's file fixes it, every pass off does: bisect
                found, note = _bisect(R, src, job, level, v["want"], every)
                runs.append(note)
                fixed += found
            # 2026-12-07: irexec names a dump label (compact_nops_pre_slfwd): the passes before it since the previous
            # label are gated by -f options (opt_lea_fold, ...), not by TCC_DISABLE_PASS; their -fno- flags, one each
            if not fixed:
                for fl, opt in _opt_flags(v.get("irexec")):
                    sub = job / ("flag%d" % len(runs)); sub.mkdir()
                    rc, out, err = R.sandbox([R.RUN_PY, "-c", R.RUN, src, sub / "build", level + " " + fl], sub, 90)
                    got = "compile error" if "Compilation failed" in err or "Traceback (most recent" in err \
                        else (rc, out.replace("\r", ""))
                    ok = isinstance(got, tuple) and got[1] == v["want"]
                    if ok: flagged.append((fl, opt))
                    runs.append("- -O%s %s (the pass %s, before the dump point %s): %s" % (
                        level, fl, opt, v.get("irexec"), "prints the correct output" if ok else
                        "still wrong: %r" % (got[1] if isinstance(got, tuple) else got)))
        front, after, line, around = _dumps(src, job, level, fixed or names)
    finally:
        shutil.rmtree(job, ignore_errors=True)
    json.dump({"fixed_by": fixed + [o for _, o in flagged], "fixed_by_flag": [f for f, _ in flagged], "tried": names, "every_pass_off_fixes": all_ok, "irexec": v.get("irexec"),
               "program": os.path.basename(src0)}, open(d + "/report.facts.json", "w"), indent=1)
    others = "\n".join("- %s: %s" % (os.path.basename(p), json.dumps(x["got"])[:200]) for p, x in hs[1:6])
    outs = ("- correct (gcc, clang with ASan/UBSan): %r (exit %s)\n- wrong: tcc -O0 %r (exit %s); the judge stops at -O0, so -O1/-O2/-Os"
            " were not compared" % (v["want"], v.get("want_rc"), v["got"]["O0"], v.get("got_rc")) if v.get("o0") else
            "- correct (gcc, clang with ASan/UBSan, tcc -O0): %r\n- wrong: %s" % (v["want"], json.dumps(v["got"]))
            if v["want"] is not None else "- no output difference; irexec: %s" % json.dumps(v.get("irexec_detail")))
    return f"""## Program ({os.path.basename(src0)}, {len(hs)} hits in this loop)
```c
{open(src0).read()}```

## Outputs
{outs}
- irexec (the first pass after which the IR behaves differently on generated inputs): {v.get('irexec')}; {line}

## Passes disabled
{chr(10).join(runs) or '- (not run: no output difference)'}

## IR the front end wrote (what the passes start from)
```
{front or '(none)'}
```

## IR after the pass irexec blames
```
{after or '(none)'}
```

## IR right before and after the suspect pass (-dump-ir-passes=all; side tables are not printed)
```
{around or '(the suspect pass changed nothing visible, or it has no dump)'}
```

## The other hits of the loop
{others or '-'}
""" + ("\n## Tool errors (the evidence above is incomplete)\n```\n%s\n```\n" % errs[0] if errs else "")


def coder_of(d):
    lg = d + "/../" + os.path.basename(d) + ".log"
    if "/nextgem" in d: return "gemma-4-26b-a4b"
    if "/next35" in d or "/exp" in d or "/bolt35" in d: return "qwen4-35b-a3b"
    return "qwen4-35b-q8"


def analyst_of(d):
    if "/qwen35" in d: return "qwen4-35b-q8"
    if "/gem35" in d: return "gemma-4-26b-a4b"
    if "/bolt" in d: return "nemotron-3.5-bolt"
    return "qwen3.8-flash-next"


def _pass_sites(name):
    """(file, function) of every tcc_ir_opt_pass_disabled("name") check in the tree"""
    g = subprocess.run(["grep", "-rnF", 'tcc_ir_opt_pass_disabled("%s")' % name, TREE + "/source"],
                       capture_output=True, text=True).stdout
    out = []
    for m in re.finditer(r'\bPASS[A-Z_]*\("%s",\s*(\w+)' % re.escape(name), subprocess.run(
            ["grep", "-rhE", r'\bPASS[A-Z_]*\("', TREE + "/source/opt/engine"], capture_output=True, text=True).stdout):
        f = subprocess.run(["grep", "-rlE", r"^[[:alpha:]_][[:alnum:]_ *]*\b%s\s*\(" % m[1], TREE + "/source"],
                           capture_output=True, text=True).stdout.split()
        out.append((os.path.relpath(f[0], TREE) if f else "?", m[1]))
    for l in g.splitlines():
        path, ln = l.split(":")[:2]
        lines = open(path, errors="replace").readlines()[:int(ln)]
        fn = next((m[1] for x in reversed(lines) for m in [re.match(r"^[A-Za-z_][\w \*]*?\b(\w+)\s*\(", x)]
                   if m and m[1] not in ("if", "while", "for", "switch", "return")), None)
        out.append((os.path.relpath(path, TREE), fn))
    return out


def candidates(d, facts, k=12):
    """[(report path, score, why)]: the open docs/bugs reports whose tags (review_bugtags: the passes, source files and
    tinycc C functions each report names) meet the pass that fixes the program, the functions that implement it, or
    the functions of the pack; a tool's choice, the models only compare"""
    import review_bugtags as bt
    passes = list(facts.get("fixed_by") or [])
    if facts.get("irexec") and facts["irexec"] != "regalloc" and facts["irexec"] not in passes: passes.append(facts["irexec"])
    funcs, files = [], []
    for n in passes:
        for path, fn in _pass_sites(n): files.append(path); funcs.append(fn)
    pack = []
    for l in open(d + "/functions"):
        p = l.split()
        if len(p) >= 2: pack.append(p[1]); files.append(p[0])
    return [(TREE + "/docs/bugs/" + b, sc, met) for b, sc, met in bt.candidates(passes, funcs, files, pack, k=k)]


DEDUP = """A local review found a C program that a TinyCC fork (ARM Thumb-2, SSA/IR optimizer) miscompiles. Below: the
evidence (program, outputs, which disabled pass makes it correct, the IR around that pass) and the open bug reports a
tool picked as candidates (their tags name that pass, the code that implements it, or the reviewed functions). Decide whether
the bug is already reported.

- duplicate: a candidate has the same pass/function AND the same missing condition AND a program of the same shape
  (the same C construct makes the pass go wrong). Nothing new to write.
- second-way: same pass/function and same missing condition (or the same fix would cover it), but a shape the report
  does not show (another construct, the other direction: a read where the report has a write, ...). Worth a section.
- new: no candidate has this missing condition in this code. A shared pass alone is not a duplicate.

Check every claim against the reports' text; quote it. Answer in exactly this form:

VERDICT: duplicate <file.md> | second-way <file.md> | new
WHY: two to five sentences: the pass and missing condition of the hit, the candidate's own "Missing condition" (quoted),
and what is the same or different.

Then, only for second-way, the section to append to that report, in its style:
## Second way: <one line>
<who found it: "program from the local review pipeline ({ANALYST} + {CODER}), {DATE}">, the program (shortest
hit), the -O levels with correct and wrong output, what the IR shows (from the evidence), and "Missing condition here:" if
it differs in wording. Plain facts only; nothing after the section.

# Evidence
{EVIDENCE}

# Candidate reports (whole)
{CANDIDATES}"""


DEDUP_CHARS = 280000   # all candidates together (~80k tokens): Qwen4-35B's context is 131072 with the evidence


def dedup(d, ev, ask, say=print, coder="qwen4-35b-q8", analyst="qwen4-35b-q8"):
    """(verdict, file or None, text): LOOP/dedup.md.  The tool picks candidates by their tags (review_bugtags); the
    model reads them whole, so a "Second way" section at a report's end counts.  USER 2026-12-07: the model is
    Qwen4-35B (report_loops), not Flash-Next."""
    facts = json.load(open(d + "/report.facts.json")) if os.path.exists(d + "/report.facts.json") else {}
    cands = candidates(d, facts)
    if not cands:
        open(d + "/dedup.md", "w").write("VERDICT: new\nWHY: no open report carries the pass (%s) or the functions as a "
                                         "tag.\n" % ", ".join(facts.get("fixed_by") or ["none found"]))
        return "new", None, ""
    say("duplicate check against %d candidate reports: %s" % (len(cands), ", ".join(os.path.basename(c[0]) for c in cands)))
    texts = [open(f, errors="replace").read() for f, _, _ in cands]
    cap = max(8000, DEDUP_CHARS // len(texts))
    ctext = "\n\n".join("## %s (tags met: %s)\n%s%s" % (os.path.basename(f), ", ".join(h), t[:cap],
                                                        "\n[... cut at %d characters]" % cap if len(t) > cap else "")
                         for (f, _, h), t in zip(cands, texts))
    txt = ask(DEDUP.replace("{EVIDENCE}", ev).replace("{CANDIDATES}", ctext).replace("{DATE}", time.strftime("%F"))
              .replace("{CODER}", coder).replace("{ANALYST}", analyst), "dedup " + d.split("/fsec/")[-1]).strip()
    open(d + "/dedup.md", "w").write(txt + "\n\n<!-- candidates (tags): %s -->\n" % ", ".join(
        "%s %d" % (os.path.basename(f), s) for f, s, _ in cands))
    m = re.search(r"^\W*VERDICT\W*\s*(duplicate|second-way|new)\b\s*`?(\S+?\.md)?", txt, re.M | re.I)
    if not m: return "new", None, txt   # unparsable: write the report, a human sees dedup.md
    verdict, f = m[1].lower(), m[2]
    if verdict != "new" and (not f or not any(os.path.basename(c[0]) == os.path.basename(f) for c in cands)):
        return "new", None, txt         # a file the tool did not offer: do not trust it
    return verdict, f and os.path.basename(f), txt


def report(loop, ask, say=print):
    d = loop_dir(loop)
    if not d: return None, "no loop dir %r (give fsec/<variant>/<task> or its name like next35-l2/gdcse)" % loop
    say("gathering the evidence of %s (compiles under QEMU, about a minute)" % d.split("/fsec/")[-1])
    ev = evidence(d)
    if ev is None: return None, "%s has no hit" % d
    open(d + "/report.evidence.md", "w").write(ev)
    coder = coder_of(d)
    analyst = analyst_of(d)
    # 2026-12-06 USER: check the known reports first; write a report only for a new bug (a section for a new shape)
    verdict, known, txt = dedup(d, ev, ask, say, coder, analyst)
    if verdict == "duplicate":
        open(d + "/report.md", "w").write("<!-- duplicate of docs/bugs/%s: nothing to write; see dedup.md -->\n" % known)
        return d + "/dedup.md", "duplicate of %s (dedup.md)" % known
    if verdict == "second-way":
        sec = txt.split("## Second way", 1)
        body = "## Second way" + sec[1] if len(sec) > 1 else "(the model wrote no section; see dedup.md)\n"
        open(d + "/report.md", "w").write("<!-- append to docs/bugs/%s; see dedup.md -->\n%s" % (known, body.strip() + "\n"))
        return d + "/report.md", "a second way of %s: section in report.md" % known
    p = (REPORT.replace("{DATE}", time.strftime("%F")).replace("{FORMAT}", fmt()).replace("{TOOLS}", TOOLS)
         .replace("{CODER}", coder).replace("{ANALYST}", analyst).replace("{EVIDENCE}", ev)
         .replace("{PATHS}", open(d + "/paths.md").read())
         .replace("{CODE}", open(d + "/code.md").read().split("\n# the whole file ", 1)[0][:120000]))
    if os.path.exists(d + "/rework.report.md"):   # a rework: the verifier rejected the earlier report, and why
        p += ("\n\n# A verifier rejected the earlier version of this report\n\nIts reason is below, then the rejected "
              "report. Write the report again from the evidence above so that the reason no longer holds: claim only what "
              "the evidence shows, and if the evidence does not show a miscompile, say so in the report's first line.\n\n"
              + open(d + "/rework.report.md").read())
    say("writing the report")
    txt = ask(p, "report " + d.split("/fsec/")[-1])
    open(d + "/report.md", "w").write(txt.strip() + "\n")
    return d + "/report.md", "report.md %d bytes" % len(txt)


def gaps(loops, ask, say=print):
    ds = [loop_dir(x) for x in loops]
    bad = [x for x, d in zip(loops, ds) if not d or not os.path.exists(d + "/report.md")]
    if bad: return None, "no report.md for: %s (make one with /report first)" % ", ".join(bad)
    parts = []
    for i, d in enumerate(ds, 1):
        parts.append("# Report %d (%s)\n%s\n\n# Evidence of report %d\n%s" % (
            i, d.split("/fsec/")[-1], open(d + "/report.md").read(), i,
            open(d + "/report.evidence.md").read() if os.path.exists(d + "/report.evidence.md") else "(none)"))
    p = (GAPS.replace("{DATE}", time.strftime("%F")).replace("{FORMAT}", fmt()).replace("{TOOLS}", TOOLS)
         .replace("{REPORTS}", "\n\n".join(parts)))
    say("asking for the tooling gaps of %d reports" % len(ds))
    txt = ask(p, "gaps")
    os.makedirs(CHAT, exist_ok=True)
    out = CHAT + "/gaps-%s.md" % time.strftime("%Y%m%d-%H%M%S")
    open(out, "w").write(txt.strip() + "\n")
    return out, "%d gap reports, %d bytes" % (txt.count("\n=====") + 1 if "## Reports" in txt else 0, len(txt))


if __name__ == "__main__":
    if sys.argv[1:2] == ["--evidence"]:
        for x in sys.argv[2:]:
            d = loop_dir(x); e = evidence(d) if d else None
            if e: open(d + "/report.evidence.md", "w").write(e); print(d + "/report.evidence.md")
            else: print(x, ": no loop dir or no hit")
    elif sys.argv[1:2] == ["--candidates"]:   # the tool's half of the duplicate check (after --evidence), no model
        for x in sys.argv[2:]:
            d = loop_dir(x)
            facts = json.load(open(d + "/report.facts.json"))
            print(d, "fixed by:", facts.get("fixed_by"))
            for f, s, h in candidates(d, facts): print("  %3d %s  (%s)" % (s, os.path.basename(f), ", ".join(h)))
