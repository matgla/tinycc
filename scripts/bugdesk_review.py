#!/usr/bin/env python3
"""bugdesk_review.py: local-model reviews for the bug desk (USER 2026-12-06), the 2026-12-05 experiments made a tool.

  bugdesk_review.py setups
        the setups, how each works and what it found
  bugdesk_review.py run FILE:FUNC [FILE:FUNC...] [--setup NAME | --to TARGET] [--list BATCH] [--with FILE...]
        [--no-report] [--fresh]
        review functions one after the other with a setup (default: next35, the one that found bugs).  The pack is
        review_pack.py's code.md plus the whole file of the function (and --with files: the code that writes the state
        the function reads; the rcmp hit needed barrel_shift.c).  Dirs ~/.cache/tinycc-review/fsec/<setup>/<task> and
        <setup>-l2/<task>: the bug desk's monitor shows them, /report writes their report.  A loop that hits gets its
        stage-3 report (bugdesk_reports.report) unless --no-report.  Work done is kept: a rerun goes on where it
        stopped (--fresh starts again).
  bugdesk_review.py triage [--family F | --path PREFIX] [--risk high,mid] [-n 20] [--groups 10] [--model qwen-9b]
        a small fast model reads the candidate functions in chunks and scores how likely each hides a missing
        condition; writes ~/.cache/tinycc-review/triage/<time>.md (scores, reasons) and <time>.list: the batch, in
        the order to review it.  USER 2026-12-06: the list is packs, not only functions: `func FILE FUNC` (one high or
        mid risk function) and `group PACKDIR` (a review_pack.py group pack of small low-risk functions of one file,
        made under triage/<time>-packs/, scored by its best function), most promising first.  Functions a pack in a
        cloud sandbox or an earlier local review already has are left out.
  End to end: `run --list BATCH` (no BATCH: the newest triage list) reviews the NEXT pack of the batch: the first
        whose loops are not done yet (USER 2026-12-06: one pack per call; -n N for N packs, --all for the rest); a loop with hits gets the duplicate check and, unless it is a
        duplicate, a report or a second-way section (bugdesk_reports.report); triage/<time>.done.md sums the batch up.
        When the run's packs are done, Flash-Next verifies the set and commits cards, reports and the run's report on
        deliver/readonly (bugdesk_verify.py; --no-commit skips it); an incomplete pack is a notice in the bug desk.
        --to glm|minimax hands the batch to the cloud queue instead (bugdesk_cloud.py: the packs go to the
        provider's sandbox, its runner works through them).  Nothing goes into the shared tree by itself: the way a
        report gets there is docs/review/cloud.md.
  bugdesk_review.py summary [BATCH]
        what a batch holds: every pack with its file, functions, lines, risk and triage score; the sums
  bugdesk_review.py start ARGS...
        the same command as a user unit (bugdesk-review), log ~/.cache/tinycc-review/fsec/bugdesk-review.log

One model on the card at a time (bugdesk_ai.Engine, claim bugdesk-review); the chat service waits while it runs.
The compiler and its sources are the shared tree's (TCC_REVIEW_ROOT, default yasos.zig/libs/tinycc); the judge is
this branch's review_pipeline.py (irexec verdict, --ir-dump)."""
import glob, json, os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bugdesk_ai as ai

H = os.path.expanduser("~")
F = ai.FSEC
TRI = ai.CFG.CACHE + "/triage"
TREE = ai.TREE
UNIT = "bugdesk-review"
LOG = F + "/bugdesk-review.log"
SYSTEM = "You are an expert reviewer of C compiler optimizer code."

# name: analyst (None: the coder works alone), coder, loops (2: the analyst revises from the coder's programs, verdicts,
# unreached lines and IR, and a fresh coder tries again), coder rounds per loop
SETUPS = {
    "qwen35": dict(analyst="qwen4-35b", coder="qwen4-35b", loops=2, rounds=2, how="""\
Qwen4-35B-Q8 (Strata) analyses the pack, writes programs for 2 rounds, revises from verdicts/IR, and tries 2 more
rounds (falls back to Flash-Next after 2x fail).""",
                   found="""default setup (USER 2026-12-15)."""),
    "next35": dict(analyst="flash-next", coder="qwen4-35b", loops=2, rounds=2, how="""\
Flash-Next (Strata) analyses the pack: what the pass rewrites, the conditions with the line that ensures each or
NOTHING, and for each gap a path (missing condition, the IR the pass must see, the C shape that makes it, inputs and
what a miscompile prints).  Qwen4-35B writes programs for the paths, 2 rounds with the judge (round 2 gets the
verdicts, the lines no program ran and the frontend IR of the best programs).  Then Flash-Next revises: it names the
first guard the programs stopped at, says from the IR why the best ones did not break the rewrite, carries over the
untried paths; a fresh 35B coder tries the revised paths for 2 more rounds.""",
                   found="""\
hits in 2 of 4 tasks (rcmp2 5: the known barrel-shift bug; gdcse 6: a probable new bug), the only setup with any.  rcmp2 (rcmp_can_drop + barrel_shift.c): 5 hits, the known redundant-cmp barrel-shift
bug (2 in loop 1, 3 in loop 2), confirmed by TCC_DISABLE_PASS=ra:redundant_cmp; without barrel_shift.c in the
pack 0.  gdcse (gdcse_apply + the pass file): 6 hits in loop 2, a computed goto through a local `void *targets[]`; not
the gdcse bug (wrong with every pass off): a probable new ungated bug.
dix2, pcc2: 0 (the coder could not turn the IR shape into C).  Loop 1 alone found nothing in gdcse.  ~20 min a task."""),
    "next35-tir": dict(analyst="flash-next", coder="qwen4-35b", loops=2, rounds=2, tir=True, how="""\
next35 where the coder writes every path both in C and in IR (__attribute__((tcc_ir)), feat/ir-load; USER: not only C,
not only IR): a round with one kind only is asked once more for the other, and logged INCOMPLETE if still one-sided.
The IR program puts the shape the analyst names in front of the pass as written.  An IR program is judged by irexec and the IR verifier at
-O1/-O2/-Os (no hosts, no QEMU); round 2 shows the IR of the best programs as IR files (TCC_IR_SAVE) to edit.""",
                       found="""not run yet (2026-12-06)."""),
    "next35-1": dict(analyst="flash-next", coder="qwen4-35b", loops=1, rounds=2, how="""\
next35 without the revision: Flash-Next paths, then Qwen4-35B 2 rounds.""",
                     found="""\
rcmp2: 2 hits; gdcse: 0 (its 6 came only after the revision).  ~10 min a task.  For a quick look at many functions."""),
    "gem35": dict(analyst="gemma-26b", coder="qwen4-35b", loops=2, rounds=2, how="""\
next35 with Gemma 4 26B-A4B as the analyst (no Strata needed).""",
                  found="""\
rcmp2, dix2, pcc2, gdcse2: 0 hits in both loops (rcmp2 is where next35 found 5).  ~15 min a task."""),
    "next-gemma": dict(analyst="flash-next", coder="gemma-26b", loops=2, rounds=2, how="""\
next35 with Gemma 4 26B-A4B as the coder.""",
                       found="""\
gdcse2: 0 hits in both loops, from the Flash-Next paths that gave next35 its hits: Gemma is a weak coder.  ~25 min."""),
    "bolt-next": dict(analyst="bolt", coder="flash-next", loops=1, rounds=3, how="""\
Nemotron 3.5 Bolt analyses, Flash-Next writes the programs for 3 rounds (round 3 aims at the lines never run).""",
                      found="""\
gdcse: 23 programs, every line of the function ran, 0 hits.  Bolt's paths with the 35B coder (2 loops): 1 hit, false
(setjmp + a non-volatile local, C 7.13.2.1)."""),
    "single-35b": dict(analyst=None, coder="qwen4-35b", loops=1, rounds=3, how="""\
Qwen4-35B alone: card + programs, 3 rounds with the judge.""",
                       found="""\
not run alone.  The single models that were (Bolt, Nemotron Super, Muse Glimmer on gdcse) found nothing."""),
    "single-next": dict(analyst=None, coder="flash-next", loops=1, rounds=3, how="""\
Flash-Next alone: card + programs, 3 rounds with the judge.""",
                        found="""\
not run alone; as the coder in bolt-next it reached every line and found nothing."""),
    "nemochonk": dict(analyst=None, coder="nemochonk", loops=1, rounds=3, how="""\
NemoChonk Nano 95B-A7B IQ3_S (ROCm0, llama-server) alone: card + programs in 1 loop, 3 rounds with the judge.""",
                      found="""not run yet."""),
    "nemochonk-ac": dict(analyst="nemochonk", coder="nemochonk", loops=1, rounds=2, how="""\
NemoChonk Nano 95B-A7B IQ3_S (ROCm0, llama-server): STAGE1 analysis -> 2 coder rounds (1 loop, no revision).""",
                         found="""not run yet."""),
    "muse-glimmer": dict(analyst="muse-glimmer", coder="muse-glimmer", loops=2, rounds=2, how="""\
Muse Glimmer 1.5 30B UD-Q4_K_XL (ROCm0, dflash n=7 prob, 128K q8 KV): STAGE1 analysis -> 2 coder rounds -> revise -> 2 coder rounds.""",
                         found="""not run yet."""),
    "muse-glimmer-1": dict(analyst="muse-glimmer", coder="muse-glimmer", loops=1, rounds=2, how="""\
Muse Glimmer 1.5 30B UD-Q4_K_XL (ROCm0, dflash n=7 prob, 128K q8 KV): STAGE1 analysis -> 2 coder rounds (1 loop, no revision).""",
                           found="""not run yet."""),
}
DEFAULT = "qwen35"

STAGE1 = """Below is code.md for a function of a TinyCC fork (ARM Thumb-2 target, SSA/IR optimizer): its body with line
numbers, the helpers it uses, the IR ops, the bug classes it is exposed to and its callers.

Your job is ANALYSIS ONLY: another model will write the test programs from what you write. Do not write programs.

1. Say in two sentences what the function (and its pass) does and which IR shape it rewrites.
2. List the conditions the rewrite needs to be correct, each with the line that ensures it or NOTHING.
3. For every condition with NOTHING or a doubtful line, a section `### Path N: <one line>` with:
   - Missing condition: one sentence.
   - IR the pass must see: the instructions, in order, with the property that breaks the rewrite.
   - C shape that produces it: which C constructs (globals, pointers, labels, loops, asm, types) give that IR, and
     what the front end does with them; name the exact kind of variable the pass watches (e.g. a global pointer, not
     a local one).
   - Why the guard misses it: the line and the reason.
   - Inputs and observable difference: what a correct program prints and what the miscompiled one would print.
   Order the paths from the most likely real bug to the least.

{CODE}"""

REVISE = """{CODE}

# Your analysis (loop 1)

{PATHS}

# What the coder did with it

A coder wrote test programs from your analysis. A tool compiled each with gcc, clang and tcc at -O0/-O1/-O2/-Os.
Verdicts: "hit" = real miscompile; "o0" = tcc -O0 already differs from the hosts, also real wrong code; "same" = no difference (with how many lines of the target ran and which did not);
"missed" = the target was not reached; "unclean"/"rejected" = invalid program.

{PROGRAMS}

## Verdicts
{VERDICTS}
{UNREACHED}
{IRDUMPS}
# Your job now (ANALYSIS ONLY, no programs)

1. If most programs ran only a few lines of the target, they all stop at the same early guard: name that guard (its
   line), say which property of the IR it wants, and from the IR dumps below say what the front end made instead and
   which exact C shape gives the IR the guard accepts (e.g. a pointer parameter instead of a local array).
2. For the best programs (the ones that ran most lines), say in one or two sentences each why they did not break the
   rewrite: the IR the front end really made (see the dumps) differs from what the path assumed, a guard held, or the
   observable difference was not printed. An "irexec" verdict is a real miscompile found on generated inputs: keep that
   shape and say which inputs trigger it.
3. List the loop-1 paths no program targeted (compare the paths with the `// target:` first lines of the programs).
   Untested is not refuted: carry each of them over to the revision, with a sharper C shape.
4. Then write the revised analysis in the same format as loop 1 (`### Path N: ...` sections with Missing condition, IR
   the pass must see, C shape that produces it, Why the guard misses it, Inputs and observable difference). Drop only the
   paths the programs refuted, sharpen the C shape of the ones still open, add new ones. Order from the most likely
   real bug to the least."""


STAGE1_GROUP = STAGE1.replace(
    "Below is code.md for a function of a TinyCC fork",
    "Below is code.md for a GROUP of functions from one file of a TinyCC fork").replace(
    "its body with line\nnumbers, the helpers it uses",
    "every body with line\nnumbers (and the whole file at the end), the helpers they use").replace(
    "1. Say in two sentences what the function (and its pass) does and which IR shape it rewrites.",
    "1. Say in two sentences what the pass does and which IR shape it rewrites; sort the functions into trivial\n"
    "   (getters, lookups, predicates whose 'no' is always safe) and deciding (they rewrite, or return a fact a rewrite\n"
    "   relies on). Look at the group as a whole: a predicate and the rewrite it allows must agree.\n"
    "   Analyse only the deciding ones below; in each path name the FUNCTION it attacks.")
assert STAGE1_GROUP != STAGE1


def say(*a):
    print(time.strftime("%T"), *a, flush=True)


def setups_text():
    out = []
    for n, s in SETUPS.items():
        roles = ("%s -> %s" % (s["analyst"], s["coder"]) if s["analyst"] else s["coder"] + " alone")
        out.append("%s%s: %s, %d loop%s x %d rounds\n  how:   %s\n  found: %s" % (
            n, " (default)" if n == DEFAULT else "", roles, s["loops"], "s" if s["loops"] > 1 else "", s["rounds"],
            s["how"].replace("\n", "\n         "), s["found"].replace("\n", "\n         ")))
    return "\n\n".join(out)


# ---------------------------------------------------------------- the pack

def numbered(path, cap=3000):
    lines = open(os.path.join(TREE, path)).readlines()
    body = "".join("%5d %s" % (i, l) for i, l in enumerate(lines[:cap], 1))
    return body + ("      ... (%d more lines)\n" % (len(lines) - cap) if len(lines) > cap else "")


def task(path, func, extra=()):
    """the pack dir fsec/tasks/<file>__<func>: code.md (+ the whole file, + extra files), functions, judge"""
    name = os.path.splitext(os.path.basename(path))[0].replace("-", "_") + "__" + func
    t = os.path.join(F, "tasks", name)
    if not os.path.exists(t + "/code.md"):
        os.makedirs(os.path.dirname(t), exist_ok=True)
        lst = t + ".list"; open(lst, "w").write("%s %s\n" % (path, func))
        r = subprocess.run([sys.executable, TREE + "/scripts/review_pack.py", "func", os.path.dirname(t), "--list", lst,
                            "--by", "bugdesk-review"], cwd=TREE, capture_output=True, text=True)
        os.unlink(lst)
        if not os.path.exists(t + "/code.md"):
            raise RuntimeError("review_pack.py made no pack for %s:%s: %s" % (path, func, (r.stderr or r.stdout)[-800:]))
        with open(t + "/code.md", "a") as f:
            # 2026-12-05: without the code that collects / writes what the function reads, every program missed
            for p in [path] + list(extra):
                f.write("\n# the whole file %s: what it collects, what ends a region, the driver\n\n" % p)
                f.write(numbered(p))
    open(t + "/functions", "w").write("%s %s\n" % (path, func))
    j = t + "/judge"
    open(j, "w").write('#!/bin/bash\n# judge FILE.c ...: the irexec judge (frontend IR dumps into ../ir next to out/)\n'
                       'f=(); for x in "$@"; do f+=("$(realpath "$x")"); done\nd="$(dirname "${f[0]}")/../ir"\n'
                       'cd %s && TCC_REVIEW_ROOT=%s exec %s/slot python3 %s/review_pipeline.py eval '
                       '--func %s:%s --ir-dump "$d" "${f[@]}"\n' % (TREE, TREE, ai.CFG.CACHE, HERE, path, func))
    os.chmod(j, 0o755)
    return t, name


def group_task(pack):
    """a review_pack.py group pack -> fsec/tasks/grp_<pack>: its code.md + the whole file, one judge for every function"""
    pack = os.path.abspath(pack); name = "grp_" + os.path.basename(pack)
    funcs = [l.split()[:2] for l in open(pack + "/functions") if l.strip()]
    t = os.path.join(F, "tasks", name)
    if not os.path.exists(t + "/code.md"):
        os.makedirs(t, exist_ok=True)
        shutil.copy(pack + "/code.md", t + "/code.md")
        with open(t + "/code.md", "a") as f:
            f.write("\n# the whole file %s: what it collects, what ends a region, the driver\n\n" % funcs[0][0])
            f.write(numbered(funcs[0][0]))
    shutil.copy(pack + "/functions", t + "/functions")
    j = t + "/judge"
    open(j, "w").write('#!/bin/bash\n# judge FILE.c ...: the irexec judge, every function of the group\n'
                       'f=(); for x in "$@"; do f+=("$(realpath "$x")"); done\nd="$(dirname "${f[0]}")/../ir"\n'
                       'cd %s && TCC_REVIEW_ROOT=%s exec %s/slot python3 %s/review_pipeline.py eval '
                       '%s --ir-dump "$d" "${f[@]}"\n' % (TREE, TREE, ai.CFG.CACHE, HERE,
                                                         " ".join("--func %s:%s" % (a, b) for a, b in funcs)))
    os.chmod(j, 0o755)
    return t, name


def prep(src, d, paths=None):
    os.makedirs(d, exist_ok=True)
    for f in ("code.md", "functions", "judge"): shutil.copy(os.path.join(src, f), d)
    if paths is not None: open(d + "/paths.md", "w").write(paths)


# ---------------------------------------------------------------- the loop

def unreached(code, v):
    sets = [set(int(x) for x in m.split(", ")) for m in re.findall(r"\d+ of \d+ lines of \w+ ran; not: ([\d, ]+)", v)]
    if not sets: return ""
    lines = sorted(set.intersection(*sets)); src = {}
    for l in code.splitlines():
        m = re.match(r"\s*(\d+) ", l)
        if m: src.setdefault(int(m.group(1)), l)
    return "\n## Lines no program ran\n" + "\n".join(src.get(n, str(n)) for n in lines) + "\n"


def ir_dumps(d, ver, k=4, cap=2500):
    """the frontend IR of the k programs that ran most lines of the target (the judge's --ir-dump)"""
    ran = {}
    for m in re.finditer(r"^\S+\s+(\S+)\.c (?:(\d+) of \d+ lines|.*?\"coverage\": \"(\d+) of)", ver, re.M):
        ran[m.group(1)] = int(m.group(2) or m.group(3) or 0)
    have = [os.path.basename(f)[:-3] for f in glob.glob(d + "/ir/r*_*.ir")]
    best = sorted(have, key=lambda x: (-ran.get(x, 0), x))[:k]
    if not best: return ""
    return "\n## The IR the front end made from the best programs (what the passes start from)\n" + "\n".join(
        "### %s.c (%d lines of the target ran)\n```\n%s```" % (x, ran.get(x, 0), open(f"{d}/ir/{x}.ir").read()[:cap])
        for x in best) + "\n"


def revision_prompt(d):
    code = open(d + "/code.md").read()
    files = sorted(glob.glob(d + "/out/r*_*.c"), key=lambda f: [int(x) for x in re.findall(r"\d+", os.path.basename(f))])
    progs = "\n".join("### %s\n```c\n%s```" % (os.path.basename(f), "".join(open(f).readlines()[:120])) for f in files)
    ver = "\n".join(open(f).read() for f in sorted(glob.glob(d + "/fsec/r*.verdicts")))
    return (REVISE.replace("{CODE}", code).replace("{PATHS}", open(d + "/paths.md").read()).replace("{PROGRAMS}", progs)
            .replace("{VERDICTS}", ver).replace("{UNREACHED}", unreached(code, ver)).replace("{IRDUMPS}", ir_dumps(d, ver)))


def analyse(eng, model, prompt, d, stream):
    eng.stream = os.path.join(F, "stream", stream, "stream.txt")
    t = time.time()
    try:
        out = eng.ask_with_fallback(model, [{"role": "system", "content": SYSTEM}, {"role": "user", "content": prompt}],
                                    "analyst")
    except Exception as e:
        raise RuntimeError("analyst %s gave no answer after %.0f s (prompt %d chars; %s); see "
                           "the engine log" % (model, time.time() - t, len(prompt), e))
    open(d + "/paths.md", "w").write(out)
    say("%s: analyst %s %.0f s, paths.md %d bytes" % (d.split("/fsec/")[-1], eng.name or model, time.time() - t, len(out)))


REWORK_ROUNDS = 2


def _coder_env(eng, model, d, paths, tir):
    eng.use(model)
    m = ai.MODELS[model]; b = m["body"]
    env = dict(os.environ, FSEC_URL=eng.url() + "/chat/completions",
               FSEC_MODEL=ai._strata_model(m) if m["engine"] == "strata" else model,
               FSEC_DRY="0" if m["engine"] == "strata" else str(b.get("dry_multiplier", 0.8)),
               FSEC_TEMP=str(b.get("temperature", 0.6)), FSEC_TOP_P=str(b.get("top_p", 0.95)))
    if b.get("top_k"): env["FSEC_TOP_K"] = str(b["top_k"])
    if b.get("chat_template_kwargs"): env["FSEC_KWARGS"] = json.dumps(b["chat_template_kwargs"])
    if paths: env["FSEC_PATHS"] = d + "/paths.md"
    if tir: env["FSEC_TIR"] = env["REVIEW_TIR"] = "1"   # the coder may write IR bodies; the judge dumps IR files
    return env


def code(eng, model, d, rounds, paths, tir=False, rework=None):
    """rework: a file with the verifier's reasons; the coder resumes after its last round for REWORK_ROUNDS more"""
    log = d + ".log"   # fsec/<variant>/<task>.log, as the experiments wrote it (the monitor reads it)
    if not rework and os.path.exists(log) and "judge r%d:" % rounds in open(log).read():
        say(d.split("/fsec/")[-1], "coder already done"); return
    env = _coder_env(eng, model, d, paths, tir)
    args = ["--rounds", str(rounds)]
    if rework:
        last = max([int(m) for f in glob.glob(d + "/fsec/r*.verdicts") for m in re.findall(r"/r(\d+)\.verdicts$", f)] or [0])
        if last:
            args = ["--resume", str(last), "--rounds", str(last + REWORK_ROUNDS)]; env["FSEC_REWORK"] = rework
        else:   # the coder judged nothing (an empty answer): the rounds again from the start
            say(d.split("/fsec/")[-1], "rework: no round to resume, the coder starts again")
    t = time.time()
    used_model = model
    with open(log, "a" if rework else "w") as lg:   # a rework appends: the log keeps "judge r<rounds>:" of the review
        if rework: lg.write("\n# rework\n"); lg.flush()
        for attempt in (1, 2):
            subprocess.run([sys.executable, HERE + "/review_coder.py", d, "--max-tokens", "32000"] + args,
                           env=env, stdout=lg, stderr=subprocess.STDOUT)
            # USER 2026-12-07: a loop whose coder judged nothing (no program in any round, even when asked again) does not
            # just end: it starts again once in a fresh talk, and after 2x fail falls back to Flash-Next
            if glob.glob(d + "/fsec/r*.verdicts"): break
            lg.flush()
            if attempt == 1:
                say(d.split("/fsec/")[-1], "the coder wrote no program: the loop starts again")
                lg.write("\n# the coder wrote no program: the loop starts again\n"); lg.flush()
                for f in glob.glob(d + "/fsec/r*") + glob.glob(d + "/out/r*.c"): os.unlink(f)
                args = ["--rounds", str(rounds)]; env.pop("FSEC_REWORK", None)
            elif model != ai.FALLBACK_MODEL:
                say(d.split("/fsec/")[-1], "%s failed 2x: falling back to %s" % (model, ai.FALLBACK_MODEL))
                lg.write("\n# %s failed 2x: falling back to %s\n" % (model, ai.FALLBACK_MODEL)); lg.flush()
                for f in glob.glob(d + "/fsec/r*") + glob.glob(d + "/out/r*.c"): os.unlink(f)
                args = ["--rounds", str(rounds)]; env.pop("FSEC_REWORK", None)
                used_model = ai.FALLBACK_MODEL
                env = _coder_env(eng, used_model, d, paths, tir)
                subprocess.run([sys.executable, HERE + "/review_coder.py", d, "--max-tokens", "32000"] + args,
                               env=env, stdout=lg, stderr=subprocess.STDOUT)
                if not glob.glob(d + "/fsec/r*.verdicts"):
                    lg.write("\n# fallback %s wrote no program: the pack stops\n" % used_model)
                    raise RuntimeError("%s: coder failed 2x on %s and fallback %s wrote no program"
                                       % (d.split("/fsec/")[-1], model, used_model))
            else:
                lg.write("\n# the coder wrote no program twice: the pack stops\n")
                raise RuntimeError("%s: the coder wrote no program, twice (an empty answer: the model spent it on "
                                   "thinking); the loop was started again once" % d.split("/fsec/")[-1])
    lines = open(log).read().split("\n")
    if rework: lines = lines[len(lines) - lines[::-1].index("# rework"):]
    say("%s: %scoder %s %.0f s: %s" % (d.split("/fsec/")[-1], "rework " if rework else "", used_model, time.time() - t,
                                       " | ".join(l for l in lines if re.match(r"(judge r\d+:)", l))))


def hits(d):
    """the programs that found something: hit, irexec or o0 (USER 2026-12-07: wrong already at -O0 is reported too,
    for every pack, not only runtime ones)"""
    return sum(len(re.findall(r"^(hit|irexec|o0)\s", open(v).read(), re.M)) for v in glob.glob(d + "/fsec/r*.verdicts"))


def review(eng, setup, path, func, extra, report=True, fresh=False, group=None):
    """one pack through the setup's loops; group = a review_pack.py group pack dir (path/func are then ignored)"""
    s = SETUPS[setup]
    src, name = group_task(group) if group else task(path, func, extra)
    d1, d2 = "%s/%s/%s" % (F, setup, name), "%s/%s-l2/%s" % (F, setup, name)
    if fresh:
        for x in (d1, d2):
            shutil.rmtree(x, ignore_errors=True)
            if os.path.exists(x + ".log"): os.unlink(x + ".log")
    say("review %s with %s" % ("group " + os.path.basename(group) if group else "%s:%s" % (path, func), setup))
    prep(src, d1)
    if s["analyst"] and not os.path.exists(d1 + "/paths.md"):
        analyse(eng, s["analyst"], (STAGE1_GROUP if group else STAGE1).replace("{CODE}", open(d1 + "/code.md").read()),
                d1, setup + "-analyst")
    code(eng, s["coder"], d1, s["rounds"], bool(s["analyst"]), s.get("tir", False))
    done = [d1]
    if s["loops"] > 1 and s["analyst"]:
        prep(src, d2)
        if not os.path.exists(d2 + "/paths.md"):
            analyse(eng, s["analyst"], revision_prompt(d1), d2, setup + "-analyst")
        code(eng, s["coder"], d2, s["rounds"], True, s.get("tir", False))
        done.append(d2)
    return report_loops(eng, done, report)


def report_loops(eng, done, report=True):
    res = []
    for d in done:
        n = hits(d); msg = ""
        say("%s: %d hit%s" % (d.split("/fsec/")[-1], n, "" if n == 1 else "s"))
        if n and report and not os.path.exists(d + "/report.md"):
            import bugdesk_reports as br
            # USER 2026-12-15: Qwen4-35B-Q8 checks for duplicates and writes the report (2x fail -> Flash-Next)
            eng.stream = F + "/stream/report/stream.txt"
            ask = lambda pr, label: eng.ask_with_fallback("qwen4-35b", [{"role": "user", "content": pr}], label)
            p, msg = br.report(d.split("/fsec/")[-1], ask, say)
            say(d.split("/fsec/")[-1], "report:", msg, p or "")
        elif n and os.path.exists(d + "/report.md"):
            msg = "report.md (earlier)"
        res.append((d, n, msg))
    return res


def rework(eng, setup, it, why, rejected=(), report=True):
    """USER 2026-12-06 ("review odrzuciło raport, można dodać jakiś rework"): once, when the verifier calls a pack
    incomplete or rejects a report.  Each loop's coder resumes for REWORK_ROUNDS more rounds with the verifier's reasons;
    a rejected report is set aside (report.rejected.md) and written again, with the reason, from the new evidence.
    rejected: the loop dirs whose report was rejected, with the reason.  Returns the loops' results, as review() does."""
    s = SETUPS[setup]; name = item_name(it)
    ds = ["%s/%s/%s" % (F, setup, name)] + (["%s/%s-l2/%s" % (F, setup, name)] if s["loops"] > 1 and s["analyst"] else [])
    say("rework %s: %s" % (name, why[:300]))
    note = ("# Rework: the verifier did not accept this review\n\nA verifier read the code, the paths and every verdict so "
            "far and did not accept the review, for these reasons:\n\n%s\n\nWrite programs for what it names as untested "
            "or wrong; the lines no program ran yet are listed above. Do not repeat a program that already ran: each must "
            "reach a condition no earlier program reached, or fix what made an earlier one rejected." % why)
    for d in ds:
        if not os.path.isdir(d): continue
        open(d + "/rework.md", "w").write(note)
        r = dict(rejected).get(d)
        if r and os.path.exists(d + "/report.md"):
            open(d + "/rework.report.md", "w").write("## The reason\n\n%s\n\n## The rejected report\n\n%s"
                                                     % (r, open(d + "/report.md").read()))
            os.replace(d + "/report.md", d + "/report.rejected.md")
        code(eng, s["coder"], d, s["rounds"], bool(s["analyst"]), s.get("tir", False), rework=d + "/rework.md")
    return report_loops(eng, [d for d in ds if os.path.isdir(d)], report)


# ---------------------------------------------------------------- triage

TRIAGE = """You sort functions of a C compiler's optimizer (a TinyCC fork, SSA/IR passes, ARM Thumb-2) by how likely a
reviewer finds a miscompile in them. For each function below give a score 0-9:
- 0-2: getters, printers, lookups, predicates whose "no" is always safe, bookkeeping.
- 3-5: decides a fact a rewrite relies on, few conditions, guards visible.
- 6-9: rewrites IR or returns a fact a rewrite relies on, needs several conditions (aliasing, volatile, side effects,
  control flow, types/widths, labels, calls), and some are not visibly checked.
Answer only with one line per function, in the order given, exactly: `NAME | SCORE | reason in at most 15 words`.

{FUNCS}"""


def reviewed():
    """'FILE FUNC' of every function a pack already has (a cloud sandbox pack, an earlier local review task) and
    'STEM FUNC' of the older single-function sandbox dirs <file stem>__<func>, which have no functions file"""
    s = set()
    for f in glob.glob(ai.CFG.CACHE + "/*/grp_*/functions") + glob.glob(F + "/tasks/*/functions"):
        s |= {" ".join(l.split()[:2]) for l in open(f) if l.strip()}
    for c in glob.glob(ai.CFG.CACHE + "/*/*__*/code.md") + glob.glob(F + "/*/*__*/code.md"):
        n = os.path.basename(os.path.dirname(c))
        if not n.startswith("grp_"): s.add(n.replace("__", " ", 1))
    return s


def is_reviewed(done, path, func):
    return "%s %s" % (path, func) in done or "%s %s" % (os.path.splitext(os.path.basename(path))[0].replace("-", "_"), func) in done


def tree_review_list():
    """the shared tree's review_list.py, loaded from its path: putting TREE/scripts first on sys.path made every later
    import (bugdesk_verify, ...) take the tree's merged copy instead of this checkout's"""
    if "review_list" not in sys.modules or not sys.modules["review_list"].__file__.startswith(TREE):
        import importlib.util
        spec = importlib.util.spec_from_file_location("review_list", TREE + "/scripts/review_list.py")
        m = importlib.util.module_from_spec(spec); sys.modules["review_list"] = m; spec.loader.exec_module(m)
    return sys.modules["review_list"]


def candidates(family=None, prefix=None, risks=("high", "mid")):
    R = tree_review_list()
    fs = R.functions(); R.state(fs); done = reviewed()
    out = [r for r in fs.values() if r["risk"] in risks and r["path"] not in R.TOOLS and r["status"] != "ok"
           and (family is None or r["family"] == family) and (prefix is None or r["path"].startswith(prefix))
           and r["status"] in ("todo", "STALE")   # a current card (draft/ok/proved): someone reviewed it
   # runtime packs stay in: the judge measures lib/ on the target (review_rtcov.py); a function the ARM build lacks is out
           and not re.search(r"dump|print|debug|selftest", r["name"]) and not is_reviewed(done, r["path"], r["name"])
           and (r["family"] != "runtime" or arm_has(r["path"], r["name"]))]
    import review_reach as RR   # 2026-12-06: what no plain-C program reaches cannot be judged
    n0 = len(out); out = [r for r in out if not RR.unreachable(r["path"], r["name"], say)]
    if n0 > len(out): say("triage: %d candidates left out, out of the judge's reach (review_reach.py)" % (n0 - len(out)))
    return sorted(out, key=lambda r: (r["path"], r["line"]))


_ARM_SYMS = {}


def arm_has(path, func):
    """does the ARM build of a runtime file (arm-none-eabi-gcc, the target's macros) contain the function?  lib/libtcc1.c's
    __udivmoddi4 is #if !defined __arm__: reviewing it reviewed nothing (2026-12-06)"""
    from review_rtcov import RUNTIME
    if path not in RUNTIME: return False   # not in lib/Makefile's ARMv8-M runtime (bcheck.c, the x86 files): never on the target
    if path not in _ARM_SYMS:
        o = os.path.join(F, ".armsyms.o")
        r = subprocess.run(["arm-none-eabi-gcc", "-mcpu=cortex-m33", "-mthumb", "-mfloat-abi=soft", "-O0", "-w",
                            "-DTCC_ATOMICS_PLAIN", "-I", TREE + "/include", "-I", TREE + "/lib", "-I",
                            os.path.dirname(os.path.join(TREE, path)), "-c", os.path.join(TREE, path), "-o", o],
                           capture_output=True)
        _ARM_SYMS[path] = set(subprocess.run(["arm-none-eabi-nm", o], capture_output=True, text=True).stdout.split()) \
            if r.returncode == 0 else None
    syms = _ARM_SYMS[path]
    return True if syms is None or not path.endswith(".c") else func in syms   # assembly, or gcc cannot build it: keep it


def group_packs(stem, n, family=None):
    """n group packs of low-risk functions (review_pack.py group) that repeat no reviewed function, under STEM-packs/;
    BY and DUMP are placeholders, filled in when a pack goes to a cloud sandbox"""
    d = stem + "-packs"; shutil.rmtree(d, ignore_errors=True)
    cmd = [sys.executable, TREE + "/scripts/review_pack.py", "group", d, "-n", str(n * 3), "--risk", "low",
           "--max-funcs", "30", "--max-lines", "900", "--by", "@@BY@@", "--dump", "@@DUMP@@"]
    if family: cmd += ["--family", family]
    subprocess.run(cmd, cwd=TREE, capture_output=True, text=True)
    done, keep = reviewed(), []
    for g in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        fn = [l.split()[:2] for l in open("%s/%s/functions" % (d, g)) if l.strip()]
        if len(keep) < n and not any(is_reviewed(done, a, f) for a, f in fn):
            keep.append("%s/%s" % (d, g)); done |= {"%s %s" % (a, f) for a, f in fn}
        else: shutil.rmtree("%s/%s" % (d, g))
    return keep


def triage(eng, model="qwen4-35b", family=None, prefix=None, risks=("high", "mid"), n=20, chunk=10, cap=70, groups=0):
    os.makedirs(TRI, exist_ok=True)
    stem = os.path.join(TRI, time.strftime("%Y%m%d-%H%M"))
    rs = candidates(family, prefix, risks)
    packs = group_packs(stem, groups, family) if groups else []
    if packs:   # the functions of the group packs are scored too: a pack's score is its best function's
        R = tree_review_list()
        fs = R.functions(); inpack = {}
        for pk in packs:
            for l in open(pk + "/functions"):
                if l.strip():
                    a, b = l.split()[:2]; r = fs.get((a, b))
                    if r: inpack[(a, b)] = pk; rs.append(r)
    if not rs: raise RuntimeError("no candidate function")
    say("triage: %d functions with %s (%d in %d group packs)" % (len(rs), model, len(packs) and len(inpack), len(packs)))
    eng.stream = os.path.join(F, "stream", "triage", "stream.txt")
    prev_eff = getattr(eng, "effort", None)
    if model == "qwen4-35b": eng.effort = "low"
    scored, files = [], {}
    try:
        for i in range(0, len(rs), chunk):
            part = rs[i:i + chunk]; text = []
            for r in part:
                ls = files.setdefault(r["path"], open(os.path.join(TREE, r["path"])).readlines())
                body = ls[r["line"] - 1:r["line"] - 1 + min(r["loc"], cap)]
                text.append("## %s (%s)\n```c\n%s%s```" % (r["name"], r["path"], "".join(body),
                                                            "  ...\n" if r["loc"] > cap else ""))
            out = eng.ask_with_fallback(model, [{"role": "user", "content": TRIAGE.replace("{FUNCS}", "\n".join(text))}],
                                        "triage %d" % i)
            got = {}
            for l in out.splitlines():
                m = re.match(r"\W*([A-Za-z_]\w*)\W*\|\s*(\d)\s*\|\s*(.*)", l)
                if m: got[m[1]] = (int(m[2]), m[3].strip())
            for r in part:
                sc, why = got.get(r["name"], (-1, "(no score)"))
                scored.append((sc, r, why))
            say("triage: %d/%d" % (min(i + chunk, len(rs)), len(rs)))
    finally:
        eng.effort = prev_eff
    scored.sort(key=lambda x: (-x[0], x[1]["path"], x[1]["line"]))
    open(stem + ".md", "w").write("# triage %s by %s (%s)\n\n| score | function | risk | loc | why |\n|---|---|---|---|---|\n"
                                  % (time.strftime("%F %T"), model, family or prefix or "all") + "".join(
        "| %d | %s:%s | %s | %d | %s |\n" % (sc, r["path"], r["name"], r["risk"], r["loc"], why) for sc, r, why in scored))
    # the batch: the top n single functions and the group packs, merged by score, most promising first
    items, best = [], {}
    for sc, r, why in scored:
        pk = packs and inpack.get((r["path"], r["name"]))
        if pk: best[pk] = max(best.get(pk, -1), sc)
        elif sc >= 0 and sum(1 for x in items if x[1].startswith("func")) < n:
            items.append((sc, "func %s %s" % (r["path"], r["name"])))
    items += [(sc, "group " + pk) for pk, sc in best.items()]
    items.sort(key=lambda x: -x[0])
    open(stem + ".list", "w").write("# triage %s by %s: the batch for `run --list`, in order; # score at the end\n" % (
        time.strftime("%F %T"), model) + "".join("%s  # %d\n" % (it, sc) for sc, it in items))
    say("triage: %s.md, batch %s.list (%d packs: %d functions, %d groups)" % (
        stem, stem, len(items), sum(1 for x in items if x[1].startswith("func")), len(best)))
    return stem


def batch_items(lst):
    """the packs of a batch file: ('func', path, func) or ('group', packdir); the old 'FILE FUNC' lines are funcs"""
    out = []
    for l in open(lst):
        l = l.split("#", 1)[0].split()
        if not l: continue
        if l[0] == "group": out.append(("group", l[1]))
        elif l[0] == "func": out.append(("func", l[1], l[2]))
        else: out.append(("func", l[0], l[1]))
    return out


def batch_summary(items, lst=None, target=None):
    """USER 2026-12-06: what a batch holds before it runs: every pack with its file, functions and lines, and the sums"""
    R = tree_review_list()
    fs = R.functions(); score = {}
    if lst:   # the triage scores: `# N` after a line (new lists) or the table of the .md next to it (old lists)
        for l in open(lst):
            m = re.match(r"\s*(?:func\s+)?(\S+)\s+(\S+)\s*#\s*(\d+)", l)
            if m: score[(m[1], m[2])] = m[3]
            m = re.match(r"\s*group\s+(\S+)\s*#\s*(\d+)", l)
            if m: score[m[1]] = m[2]
        md = re.sub(r"\.list$", ".md", lst)
        if os.path.exists(md):
            for m in re.finditer(r"^\| (\d+) \| ([^:|]+):(\w+) \|", open(md).read(), re.M):
                score.setdefault((m[2], m[3]), m[1])
    rows, tf, tl, files = [], 0, 0, set()
    for i, it in enumerate(items, 1):
        if it[0] == "group":
            fn = [tuple(l.split()[:2]) for l in open(it[1] + "/functions") if l.strip()]
            name, sc = "group " + os.path.basename(it[1]).rsplit("_", 1)[0], score.get(it[1], "")
        else:
            fn = [(it[1], it[2])]; name, sc = it[2], score.get((it[1], it[2]), "")
        loc = sum(fs[f]["loc"] for f in fn if f in fs); tf += len(fn); tl += loc; files |= {f[0] for f in fn}
        risk = "/".join(sorted({fs[f]["risk"] for f in fn if f in fs}))
        rows.append("%3d. %-44s %-46s %3d fn %5d lines  %-8s%s" % (i, name[:44], fn[0][0][:46], len(fn), loc, risk,
                                                                 "  score " + sc if sc else ""))
    head = "batch %s%s: %d packs, %d functions, %d lines" % (os.path.basename(lst) if lst else "(command line)",
                                                          " with " + target if target else "", len(items), tf, tl)
    files = sorted(files)
    return "\n".join([head, "  files: %d (%s)" % (len(files), ", ".join(os.path.basename(f) for f in files[:12])
                                                  + (", ..." if len(files) > 12 else ""))] + rows)


def item_name(it):
    return "grp_" + os.path.basename(os.path.abspath(it[1])) if it[0] == "group" else \
        os.path.splitext(os.path.basename(it[1]))[0].replace("-", "_") + "__" + it[2]


def item_done(setup, it):
    """every loop of the setup ran its coder to the last round on this pack"""
    s = SETUPS[setup]; dirs = ["%s/%s/%s" % (F, setup, item_name(it))]
    if s["loops"] > 1 and s["analyst"]: dirs.append("%s/%s-l2/%s" % (F, setup, item_name(it)))
    for d in dirs:
        try:
            t = open(d + ".log").read()
            if "# the coder wrote no program twice" in t: return True   # tried and stopped: the next /review goes on
            if "judge r%d:" % s["rounds"] not in t: return False
        except OSError: return False
    return True


def out_of_reach(it):
    """the pack is out of the judge's reach (review_reach.py): its function, or more than half of a group's, no plain-C
    program the judge accepts runs (yasc modules, GNU nested functions, flag-only paths).  USER 2026-12-06: such reviews always ended incomplete"""
    import review_reach as RR
    fs = [tuple(l.split()[:2]) for l in open(os.path.abspath(it[1]) + "/functions") if l.strip()] if it[0] == "group" \
        else [(it[1], it[2])]
    # a group is out when more than half of its functions are (a module.c group had 2 reachable of 30)
    try: return sum(RR.unreachable(p, f, say) for p, f in fs) * 2 > len(fs)
    except Exception as e: say("reach check failed: %s" % e); return False


def taken_elsewhere(setup, it, cards=None):
    """where another review already has a function of the pack ('' = nowhere): a pack of another local setup or of a
    Claude Code / cloud sandbox (fsec/sonnet55, son55, glm5b, ...), or a current card.  USER 2026-12-07: triage checks
    this when it writes the list, but a list waits for hours; the run checks it again (the same functions went to a
    local run and to Sonnet)"""
    mine = {"%s/%s" % (F, setup), "%s/%s-l2" % (F, setup)}
    fns = [(it[1], it[2])] if it[0] == "func" else \
        [tuple(l.split()[:2]) for l in open(os.path.abspath(it[1]) + "/functions") if l.strip()]
    keys = {"%s %s" % (p, f) for p, f in fns} | {"%s %s" % (os.path.splitext(os.path.basename(p))[0].replace("-", "_"), f)
                                                 for p, f in fns}
    for c in glob.glob(ai.CFG.CACHE + "/*/*__*/code.md") + glob.glob(F + "/*/*__*/code.md"):
        d = os.path.realpath(os.path.dirname(c))
        if os.path.dirname(d) in mine: continue
        n = os.path.basename(d)
        if not n.startswith("grp_") and n.replace("__", " ", 1) in keys: return d
    for f in glob.glob(ai.CFG.CACHE + "/*/grp_*/functions") + glob.glob(F + "/*/grp_*/functions") + \
            glob.glob(F + "/tasks/*/functions"):
        d = os.path.realpath(os.path.dirname(f))
        if os.path.dirname(d) in mine or (it[0] == "group" and d == os.path.realpath(it[1])): continue
        if keys & {" ".join(l.split()[:2]) for l in open(f) if l.strip()}: return d
    for p, f in fns:
        st = (cards or {}).get((p, f))
        if st and st not in ("todo", "STALE"): return "a current card (%s) of %s" % (st, f)
    return ""


def card_states():
    """(path, func) -> card status of the shared tree (review_list): todo / STALE / draft / ok / proved"""
    try:
        R = tree_review_list(); fs = R.functions(); R.state(fs)
        return {(r["path"], r["name"]): r["status"] for r in fs.values()}
    except Exception as e:
        say("card states unknown (%s): only the packs are checked" % e); return {}


def next_items(items, setup, n=1):
    """the first n packs of a batch that are not done with this setup (n=0: all of them); a pack out of the judge's
    reach is skipped, and said; so is a pack another review has taken since the triage (a pack this setup started is
    kept: the run resumes it)"""
    left = [it for it in items if not item_done(setup, it)]
    cards, keep = card_states(), []
    for it in left:
        started = any(os.path.isdir("%s/%s/%s" % (F, x, item_name(it))) for x in (setup, setup + "-l2"))
        where = "" if started else taken_elsewhere(setup, it, cards)
        if where: say("skipped %s: reviewed elsewhere since the triage: %s" % (item_name(it), where.replace(H, "~")))
        else: keep.append(it)
    left = keep
    out = [it for it in left if not out_of_reach(it)]
    if len(out) < len(left):
        say("skipped, out of the judge's reach (no plain-C program runs them): %s"
            % ", ".join(item_name(it) for it in left if it not in out))
    return out[:n] if n else out, len(out)


def find_item(name):
    """(item, batch) of a pack by its name (item_name), the newest triage batch that has it first; (None, None)"""
    for lst in sorted(glob.glob(TRI + "/*.list"), key=os.path.getmtime, reverse=True):
        for it in batch_items(lst):
            if item_name(it) == name: return it, lst
    return None, None


def newest_list():
    ls = sorted(glob.glob(TRI + "/*.list"), key=os.path.getmtime)
    return ls[-1] if ls else None


# ---------------------------------------------------------------- cli

LAST = F + "/bugdesk-review.last"


def interrupted():
    """(argv, why) of the last started command when it did not end ('all done' or a triage list is its last word), else (None, why)"""
    try: argv = json.load(open(LAST))
    except (OSError, ValueError): return None, "no earlier run to continue"
    try: tail = open(LOG).read().rstrip().splitlines()[-1:]
    except OSError: tail = []
    if argv[0] == "triage":   # a triage is done when it has written a list newer than the start
        if os.path.exists(LAST) and newest_list() and os.path.getmtime(newest_list()) >= os.path.getmtime(LAST):
            return None, "the last /triage finished"
    elif tail and "all done" in tail[0]: return None, "the last run finished (all done)"
    return argv, ""


def start(args, remember=True):
    """the command as the bugdesk-review user unit; '' or why it did not start"""
    if ai.unit_active(UNIT): return "a review runs already (journalctl --user -u %s, %s)" % (UNIT, LOG)
    if remember:
        os.makedirs(F, exist_ok=True); json.dump(list(args), open(LAST, "w"))
    subprocess.run(["systemctl", "--user", "reset-failed", UNIT], capture_output=True)
    subprocess.run(["systemd-run", "--user", "--collect", "--quiet", "--unit=" + UNIT, "-p", "TimeoutStopSec=150",
                    "-p", "StandardOutput=append:" + LOG, "-p", "StandardError=inherit",
                    sys.executable, os.path.abspath(__file__)] + list(args), check=True)
    return ""


def main(argv):
    if not argv or argv[0] in ("-h", "--help", "help"): print(__doc__); return 0
    cmd, a = argv[0], argv[1:]
    if cmd == "setups": print(setups_text()); return 0
    if cmd == "summary":   # summary [BATCH]: what the batch holds (default the newest triage list)
        lst = a[0] if a else newest_list()
        if not lst: print("no triage list"); return 1
        print(batch_summary(batch_items(lst), lst)); return 0
    if cmd == "start":
        why = start(a); print(why or "started %s, log %s" % (UNIT, LOG)); return 1 if why else 0

    def opt(k, default=None):
        if k in a: i = a.index(k); v = a[i + 1]; del a[i:i + 2]; return v
        return default

    def flag(k):
        if k in a: a.remove(k); return True
        return False
    import signal
    signal.signal(signal.SIGTERM, lambda *x: (_ for _ in ()).throw(SystemExit(143)))
    eng = ai.Engine(lambda x: say(x), me=UNIT)
    try:
        if cmd == "triage":
            triage(eng, opt("--model", "qwen4-35b"), opt("--family"), opt("--path"),
                   tuple(opt("--risk", "high,mid").split(",")), int(opt("-n", "20")), groups=int(opt("--groups", "10")))
            return 0
        if cmd == "rework":   # rework SETUP PACK [--force]: the bug desk's verify tab (USER 2026-12-06)
            force = flag("--force")
            if len(a) != 2: print("rework SETUP PACK [--force]"); return 2
            setup, name = a
            it, lst = find_item(name)
            if not it: say("rework: no triage batch has the pack %s" % name); return 1
            import bugdesk_verify as bv
            if force:   # asked by hand: a pack reworked once may be reworked again
                for d in bv.loops(setup, it):
                    if os.path.exists(d + "/rework.md"): os.replace(d + "/rework.md", d + "/rework.%d.md" % time.time())
            res = [(d, hits(d), "") for d in bv.loops(setup, it) if os.path.isdir(d)]
            bv.finish(eng, setup, [(it, res, None)], lst, say, rework=lambda it, why, rej: rework(eng, setup, it, why, rej))
            say("all done"); return 0
        if cmd == "run":
            setup = opt("--to") or opt("--setup", DEFAULT); lst = opt("--list")
            import bugdesk_cloud as CL
            if setup not in SETUPS and setup not in CL.PROVIDERS and setup not in CL.ALIASES:
                print("targets: %s (local), %s (cloud)" % (", ".join(SETUPS), ", ".join(CL.PROVIDERS))); return 2
            extra = []
            while "--with" in a: extra.append(opt("--with"))
            report, fresh, nocommit = not flag("--no-report"), flag("--fresh"), flag("--no-commit")
            want = 0 if flag("--all") else int(opt("-n", "1"))   # USER 2026-12-06: one pack per call
            todo = [("func",) + tuple(x.split(":", 1)) for x in a]
            if not todo and not lst: lst = newest_list()   # no packs named: the newest triage batch
            if lst:
                allb = batch_items(lst)
                if setup in SETUPS:
                    pick, left = next_items(allb, setup, want)
                    say("batch %s: %d of %d packs left with %s, this run takes %d" % (os.path.basename(lst), left, len(allb),
                                                                                   setup, len(pick)))
                    if not pick: say("nothing left in the batch: /triage for a new one"); return 0
                else:
                    pick = allb[:want] if want else allb   # the cloud queue skips packs a sandbox already has
                todo += pick
            if not todo or any(x[0] == "func" and len(x) != 3 for x in todo):
                print("run FILE:FUNC... or --list BATCH (or a triage list to take)"); return 2
            if setup not in SETUPS:   # a cloud provider: the packs go to its queue, its runner does the rest
                try: print(batch_summary(todo, lst, setup))
                except Exception as e: print("(no summary: %s)" % e)
                prov = CL.provider(setup); new = CL.add_items(prov, todo)
                say("cloud %s: queued %d of %d packs: %s" % (prov, len(new), len(todo), " ".join(new)))
                return 0
            try: say(batch_summary(todo, lst, setup))
            except Exception as e: say("batch %s: %d packs with %s (no summary: %s)" % (lst or "(command line)", len(todo), setup, e))
            summary, done = [], []
            for i, it in enumerate(todo, 1):
                label = "group " + os.path.basename(it[1]) if it[0] == "group" else "%s:%s" % it[1:]
                say("pack %d/%d: %s" % (i, len(todo), label))
                try:
                    res = review(eng, setup, it[1] if it[0] == "func" else None, it[2] if it[0] == "func" else None,
                                 extra, report, fresh, group=it[1] if it[0] == "group" else None)
                    summary += ["| %d | %s | %s | %d | %s |" % (i, label, d.split("/fsec/")[-1], n, m or "-") for d, n, m in res]
                    done.append((it, res, None))
                except Exception as e:
                    import traceback; traceback.print_exc(); say("review %s failed: %s" % (label, e))
                    summary.append("| %d | %s | - | - | FAILED: %s |" % (i, label, str(e)[:120]))
                    done.append((it, None, str(e)[:300]))
                if lst:   # after every pack: the batch's state so far
                    open(re.sub(r"\.list$", "", lst) + ".done.md", "w").write(
                        "# batch %s with %s (%d/%d packs)\n\n| # | pack | loop | hits | report |\n|---|---|---|---|---|\n%s\n"
                        "\nA report here is the local pipeline's; it reaches the shared tree only as docs/review/cloud.md says.\n"
                        % (os.path.basename(lst), setup, i, len(todo), "\n".join(summary)))
            if done and not nocommit:   # USER 2026-12-06: Flash-Next verifies the whole run and commits it
                import bugdesk_verify as bv
                try: bv.finish(eng, setup, done, lst, say,
                               rework=lambda it, why, rej: rework(eng, setup, it, why, rej, report))
                except Exception as e:
                    import traceback; traceback.print_exc(); say("verify failed: %s" % e)
                    bv.notify("warn", "verify of the run failed: %s" % e)
            say("all done")
            return 0
    finally:
        eng.stop()
    print(__doc__); return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
