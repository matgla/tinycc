#!/usr/bin/env python3
"""review_coder.py (the coder of bugdesk_review.py; was fsec/run2.py) DIR [--rounds 2] [--max-tokens N] [--resume K]: one-shot group review by a model without tool calls.
Round 1: code.md -> card + programs.  Judge them.  Round k+1: verdicts + the lines no program ran yet (quoted from
code.md) -> more programs.  --resume K rebuilds the talk from DIR/fsec/r1..rK.md and out/rK_*.c, judges nothing again
and goes on with round K+1.  Log in DIR/fsec/."""
import json, os, re, subprocess, sys, time, urllib.request

URL = os.environ.get("FSEC_URL", "http://127.0.0.1:8199/v1/chat/completions")
d = os.path.abspath(sys.argv[1]); rounds = 2; maxtok = 24000
a = sys.argv[2:]
if "--rounds" in a: rounds = int(a[a.index("--rounds") + 1])
resume = int(a[a.index("--resume") + 1]) if "--resume" in a else 0
if "--max-tokens" in a: maxtok = int(a[a.index("--max-tokens") + 1])
log = os.path.join(d, "fsec"); out = os.path.join(d, "out"); os.makedirs(log, exist_ok=True); os.makedirs(out, exist_ok=True)

SYSTEM = """You are an expert reviewer of C compiler optimizer code. You look for missing conditions that make an
optimization pass produce wrong code (miscompiles), and you prove them with small C test programs."""

TASK = """Below is code.md for a group of small functions from one file of a TinyCC fork (ARM Thumb-2 target, SSA/IR
optimizer). It has each function body with line numbers, the helpers they share, the IR ops, bug classes the file is
exposed to, open bug reports about the file (already known, not targets) and callers.

You cannot run tools. Write your whole answer now, in this format:

## Card
For each function, a section `### NAME` with:
- kind: trivial (getter, lookup, predicate whose "no" is always safe) or deciding (returns a fact a rewrite relies on, or rewrites)
- Says: one sentence, what it returns or does.
- Needs: numbered conditions that must hold for the rewrite to be correct (for trivial: "none beyond the types").
- Checked by: for each condition, the line number that ensures it, or NOTHING.
- Suspect: the condition you believe is missing, or "none".

## Programs
Up to {N} test programs, each in its own ```c block, first line a comment `// target: FUNCTION - condition N - why`.
Each program attacks one suspect condition (a deciding function with a NOTHING). Rules: a complete C file with
#include <stdio.h> and main; the attacked code in __attribute__((noinline)) functions taking their inputs as
parameters; print the results with printf; no undefined behaviour; no dependence on the size of long or of pointers;
write `signed char` / `unsigned char`, never plain char. A tool will compile each program with gcc, clang and tcc at
-O0/-O1/-O2/-Os: a difference between tcc levels while the hosts and tcc -O0 agree is a real miscompile ("hit").

{CODE}"""

ROUND2 = """The tool ran your programs. Verdicts: "hit" = real miscompile; "same" = no difference (it lists how many
lines of each function in the group ran: a program that ran few lines of its target did not reach it); "missed" = no
function reached a quarter of its lines; "unclean"/"rejected" = invalid program (UB or compile error); "o0" = tcc -O0
itself differs from the hosts (wrong code too, reported like a hit); "irexec" = the IR the front end made from your program, run on generated inputs, changes behaviour after
the named pass (a real miscompile whose trigger your main did not pass: keep the shape, fix the inputs). For an IR
program (tcc_ir body) "hit" means irexec or the IR verifier saw the named pass change or break your IR.

{VERDICTS}

Write up to {N} new programs in the same format (```c blocks, first line `// target: ...`), aimed at what has not been
reached or reached but not broken. Then a section `## Verdict` with: new bugs (only programs judged hit), which
functions are deciding, which conditions stay NOTHING."""

UNREACHED = """

## Lines no program has run yet
Programs reached the target, but these lines never ran in any of them (with the lines around them). The guards that
return early sit here: a miscompile needs a program that gets past them or takes the branch none took. Aim every new
program at one of these lines and name it in the first comment (`// target: FUNCTION - line N - why`); explain in one
sentence before each program which input makes that line run.

{SNIPPETS}"""


def unreached(v):
    """lines that no program reaching the target ran: the intersection of the judge's `not:` lists"""
    sets = [set(int(x) for x in m.split(", ")) for m in re.findall(r"\d+ of \d+ lines of \w+ ran; not: ([\d, ]+)", v)]
    if not sets: return ""
    lines = sorted(set.intersection(*sets))
    src = {}
    for l in code.splitlines():
        m = re.match(r"\s*(\d+) ", l)
        if m: src.setdefault(int(m.group(1)), l)
    # error paths (an allocation or insert that failed): no C input reaches them, they only waste a round
    err = re.compile(r"<\s*0\s*\)|==\s*NULL\s*\)|\(\s*!\s*\w+\s*\)\s*$")
    lines = [n for n in lines if not (n - 1 in src and err.search(src[n - 1]) and re.search(r"return\b", src.get(n, "")))]
    snip, done = [], set()
    for n in lines:
        rng = [i for i in range(n - 4, n + 2) if i in src and i not in done]
        if not rng: continue
        done.update(rng)
        snip.append("```\n" + "\n".join(src[i] + ("    <-- never ran" if i in lines else "") for i in rng) + "\n```")
    return UNREACHED.replace("{SNIPPETS}", "\n".join(snip)) if snip else ""


IRFB = """

## The IR the front end made from your best programs
What the passes start from (one block per function but main). Compare it with the IR shape the function needs: if the
shape is not there, change the C, not the inputs.

{DUMPS}"""


def ir_feedback(files, v, k=3, cap=4000 if os.environ.get("FSEC_TIR") else 2500):
    """the frontend IR (the judge's --ir-dump, DIR/ir/STEM.ir) of the k programs that ran most lines of the target"""
    ran = {}
    for m in re.finditer(r"^\S+\s+(\S+)\.c (?:(\d+) of \d+ lines|.*?\"coverage\": \"(\d+) of)", v, re.M):
        ran[m.group(1)] = int(m.group(2) or m.group(3) or 0)
    best = sorted((f for f in files if os.path.exists(os.path.join(d, "ir", os.path.basename(f)[:-2] + ".ir"))),
                  key=lambda f: -ran.get(os.path.basename(f)[:-2], 0))[:k]
    dumps = []
    for f in best:
        t = open(os.path.join(d, "ir", os.path.basename(f)[:-2] + ".ir")).read()
        dumps.append("### %s (%d lines of the target ran)\n```\n%s```" % (os.path.basename(f), ran.get(os.path.basename(f)[:-2], 0),
                                                                    t[:cap] + ("...\n" if len(t) > cap else "")))
    fb = IRFB
    if os.environ.get("FSEC_TIR"):   # the judge wrote them with TCC_IR_SAVE: the format of a tcc_ir body
        fb = fb.replace("shape is not there, change the C, not the inputs.", "shape is not there, change the C, not the "
                        "inputs. These dumps are IR files (TCC_IR_SAVE): a tcc_ir body can start from one and change it "
                        "into the shape the path needs.")
    return fb.replace("{DUMPS}", "\n".join(dumps)) if dumps else ""


CROSS = """

## Across the two kinds (both are still required in this round)
- A C program that ran many lines of the target but did not break it: its IR is in the dumps below (an IR file, as
  TCC_IR_SAVE wrote it). Start an IR program from it and change it into the shape the path needs.
- An IR program that came close (it ran many lines, or was rejected for a small reason): write the C that makes the
  front end produce that shape, so the bug is shown from source too."""


def feedback(files, v):
    names = "\n".join(f"{os.path.basename(f)}: target line = {open(f).readline().strip()}"
                      + (" [IR]" if TIR_RE.search(open(f).read()) else " [C]") for f in files)
    return (ROUND2.replace("{N}", "6").replace("{VERDICTS}", names + "\n\n" + v) + unreached(v)
            + (CROSS if os.environ.get("FSEC_TIR") else "") + ir_feedback(files, v))


def chat(msgs, tag):
    """streamed: thinking and answer go to ~/.cache/tinycc-review/fsec/stream/<model>/stream.txt as they come
    (\x01H request start, \x01T thinking, \x01S answer: the live view's stream box reads it)"""
    body = {"model": os.environ.get("FSEC_MODEL", "fsec"), "messages": msgs, "max_tokens": maxtok, "stream": True,
            "stream_options": {"include_usage": True},
            "temperature": float(os.environ.get("FSEC_TEMP", "0.3")), "top_p": float(os.environ.get("FSEC_TOP_P", "1.0"))}
    if float(os.environ.get("FSEC_DRY", "0.8")):
        body["dry_multiplier"] = float(os.environ.get("FSEC_DRY", "0.8"))
    if os.environ.get("FSEC_TOP_K"): body["top_k"] = int(os.environ["FSEC_TOP_K"])
    if os.environ.get("FSEC_KWARGS"): body["chat_template_kwargs"] = json.loads(os.environ["FSEC_KWARGS"])
    model = os.path.basename(os.path.dirname(d)); task = os.path.basename(d)
    sd = os.path.join(os.environ.get("FSEC_STREAM_DIR") or os.path.expanduser("~/.cache/tinycc-review/fsec/stream"), model); os.makedirs(sd, exist_ok=True)
    sf = open(os.path.join(sd, "stream.txt"), "a", buffering=1)
    sf.write("\x01H%s %s %s %s\n" % (time.strftime("%T"), model, task, tag))
    t = time.time(); think, ans, kind, fin, usage, timings = [], [], None, None, {}, {}
    r = urllib.request.Request(URL, json.dumps(body).encode(), {"Content-Type": "application/json"})
    with urllib.request.urlopen(r, timeout=7200) as resp:
        for raw in resp:
            line = raw.decode("utf-8", "replace").strip()
            if not line.startswith("data:"): continue
            data = line[5:].strip()
            if data == "[DONE]": break
            try: ev = json.loads(data)
            except ValueError: continue
            if ev.get("usage"): usage = ev["usage"]
            if ev.get("timings"): timings = ev["timings"]
            for ch in ev.get("choices") or []:
                dl = ch.get("delta") or {}
                for k, txt, acc in (("T", dl.get("reasoning_content"), think), ("S", dl.get("content"), ans)):
                    if txt:
                        acc.append(txt); sf.write(("\x01" + k if k != kind else "") + txt); kind = k
                if ch.get("finish_reason"): fin = ch["finish_reason"]
    sf.write("\n"); sf.close()
    dt = time.time() - t
    m = {"content": "".join(ans), "reasoning_content": "".join(think)}
    full = {"choices": [{"message": m, "finish_reason": fin}], "usage": usage, "timings": timings}
    with open(os.path.join(log, tag + ".json"), "w") as f: json.dump({"secs": dt, "resp": full}, f, indent=1)
    with open(os.path.join(log, tag + ".md"), "w") as f: f.write(m["content"])
    if m["reasoning_content"]:
        with open(os.path.join(log, tag + ".think"), "w") as f: f.write(m["reasoning_content"])
    if not usage.get("completion_tokens") and timings:   # llama.cpp streams timings, usage only on request
        usage = {"prompt_tokens": timings.get("prompt_n"), "completion_tokens": timings.get("predicted_n")}
        full["usage"] = usage
        with open(os.path.join(log, tag + ".json"), "w") as f: json.dump({"secs": dt, "resp": full}, f, indent=1)
    tps = timings.get("predicted_per_second") or (usage.get("completion_tokens", 0) / max(dt, 1))
    print(f"{tag}: {dt:.0f} s, prompt {usage.get('prompt_tokens')} out {usage.get('completion_tokens')} "
          f"({tps:.0f} tok/s), finish {fin}", flush=True)
    return m["content"]


def programs(text, prefix):
    blocks = re.findall(r"```c\n(.*?)```", text, re.S)
    files = []
    for i, b in enumerate(blocks, 1):
        p = os.path.join(out, f"{prefix}_{i}.c"); open(p, "w").write(b); files.append(p)
    return files


def judge(files):
    res = []
    for i in range(0, len(files), 4):
        chunk = files[i:i + 4]
        try:
            r = subprocess.run([os.path.join(d, "judge")] + chunk, capture_output=True, text=True, timeout=600)
            txt = r.stdout + (r.stderr[-2000:] if r.returncode else "")
        except subprocess.TimeoutExpired:
            txt = "timeout for " + " ".join(chunk)
        res.append(txt)
    v = "\n".join(res)
    print(v, flush=True)
    return v


TIR_RE = re.compile(r"__attribute__\s*\(\(\s*tcc_ir\s*\)\)")
MISSING = """Your answer has {HAVE} but no {KIND} program. The rule is both kinds in every round: write {N} {KIND} programs
now for the same paths (```c blocks, first line `// target: ...`, the same path as their twins). Only the programs, no
other text."""


def kinds(text):
    """(C programs, IR programs) in an answer's ```c blocks"""
    blocks = re.findall(r"```c\n(.*?)```", text, re.S)
    ir = sum(1 for b in blocks if TIR_RE.search(b))
    return len(blocks) - ir, ir


def both_kinds(msgs, ans, tag):
    """FSEC_TIR: a round must have C and IR programs; ask once for the missing kind, append the answer"""
    if not os.environ.get("FSEC_TIR"):
        return ans
    c, ir = kinds(ans)
    if c and ir:
        print(f"{tag}: {c} C, {ir} IR programs", flush=True)
        return ans
    if not c and not ir:
        return ans
    kind, have = ("IR (tcc_ir)", "%d C programs" % c) if c else ("C", "%d IR programs" % ir)
    print(f"{tag}: only {have}: asking for {kind} programs", flush=True)
    more = chat(msgs + [{"role": "assistant", "content": ans},
                        {"role": "user", "content": MISSING.replace("{HAVE}", have).replace("{KIND}", kind)
                         .replace("{N}", str(max(2, min(4, c or ir))))}], tag + "b")
    c2, ir2 = kinds(ans + "\n" + more)
    print(f"{tag}: after the re-ask {c2} C, {ir2} IR programs" + ("" if c2 and ir2 else " (INCOMPLETE round)"), flush=True)
    return ans + "\n\n" + more


code = open(os.path.join(d, "code.md")).read()
TIR_NOTE = """

# Write every path twice: once in C and once in IR (IR files, debug compiler)

USER RULE: for each path you attack, write at least one C program AND at least one IR program. Not only C, not only
IR. The C program shows the bug is reachable from source; the IR program puts the exact shape the path needs in front
of the pass when C cannot make it. In IR: a function marked
`__attribute__((tcc_ir))` has an IR body; the compiler puts it where the front end's IR would go and runs every pass on
it. Such a program needs no main (a C main is allowed but not run) and no host compiler sees it. The verdict for it
comes from irexec: the IR as you wrote it is run on generated inputs (it picks the parameter values itself), then again
after every pass, at -O1/-O2/-Os; a pass that changes what the function returns or stores is a "hit" naming that pass.
So the IR you write must itself be well defined for every input (no read of an unset vreg, no out-of-range access):
irexec's reference is your IR, not C. A loader error comes back as "rejected" with the line and reason.

Same ```c block format and `// target:` first line; give the IR program the same path in its target line as its C
twin. The format:

{TIRDOC}"""
if os.environ.get("FSEC_TIR"):   # 2026-12-06: the coder may write IR bodies (feat/ir-load)
    root = os.environ.get("TCC_REVIEW_ROOT") or os.path.expanduser("~/repos/yasos.zig/libs/tinycc")
    doc = open(os.path.join(root, "docs/ir_checks.md")).read()
    doc = doc.split("## IR files", 1)[1].split("\n## ", 1)[0] if "## IR files" in doc else ""
    code += TIR_NOTE.replace("{TIRDOC}", "## IR files" + doc)
RUNTIME_NOTE = """

# The target is RUNTIME code, not the compiler

These functions are in lib/: the runtime every program is linked with (64-bit division, soft-float arithmetic and
conversions, string/memory helpers, atomics, checkers). They are not part of the compiler, so a program reaches them only
by running them: write C whose operations the ARM compiler turns into calls to them (unsigned/signed 64-bit `/` and `%`,
`float`/`double` arithmetic, comparisons and conversions to and from integers of each width, ...), with the operands as
parameters of noinline functions so nothing folds. Do not call a helper by name (the hosts that check the output do not
have it). The judge measures which lines of the target ran ON THE TARGET and compares tcc's output with the hosts': a
wrong result from the runtime shows at every -O level, -O0 included (verdict o0, which counts as a find here). Attack the
helper's own conditions: the edge values of each path (0, 1, the largest values, a divisor above 2^32, a power of two,
denormals, infinities, NaN, -0.0, values that round at the last bit). "not compiled for the target" means the function
does not exist on ARM (a preprocessor guard): say so and do not try further."""
funcs_rt = [l.split()[0] for l in open(os.path.join(d, "functions")) if l.strip()] if os.path.exists(os.path.join(d, "functions")) else []
if funcs_rt and all(f.startswith("lib/") for f in funcs_rt):   # 2026-12-06: the judge measures lib/ on the target now
    code += RUNTIME_NOTE
if os.environ.get("FSEC_PATHS"):   # experiment 2: another model's analysis, the paths to attack
    code += ("\n\n# Analysis by another reviewer: the missing conditions and the paths to attack\n\n"
             "Follow these paths: turn each into programs that reach the function and make the levels differ. The "
             "analysis can be wrong about details (what the front end emits, which global the pass watches): check "
             "it against the code above.\n\n" + open(os.environ["FSEC_PATHS"]).read())
msgs = [{"role": "system", "content": SYSTEM + os.environ.get("FSEC_SYS_EXTRA", "")}, {"role": "user", "content": TASK.replace("{N}", "8").replace("{CODE}", code)}]
if resume:
    import glob
    for k in range(1, resume + 1):
        ans = open(os.path.join(log, f"r{k}.md")).read()
        msgs.append({"role": "assistant", "content": ans})
        files = sorted(glob.glob(os.path.join(out, f"r{k}_*.c")), key=lambda f: int(re.findall(r"_(\d+)\.c$", f)[0]))
        v = open(os.path.join(log, f"r{k}.verdicts")).read()
        msgs.append({"role": "user", "content": feedback(files, v)})
    if os.environ.get("FSEC_REWORK"):   # 2026-12-06: a rework, the verifier's reasons for not accepting the review
        msgs[-1]["content"] += "\n\n" + open(os.environ["FSEC_REWORK"]).read()
    print(f"resumed after round {resume}", flush=True)
    ans = chat(msgs, f"r{resume + 1}")
else:
    ans = chat(msgs, "r1")
ans = both_kinds(msgs, ans, "r%d" % (resume + 1))
msgs.append({"role": "assistant", "content": ans})
NO_PROGRAMS = ("Your answer has no program: no ```c block{EMPTY}. Write the programs now, each a complete C file in its "
               "own ```c block, as the task says; keep the analysis short.")
for k in range(resume + 1, rounds + 1):
    files = programs(ans, f"r{k}")
    if not files:   # 2026-12-07: an answer spent on thinking (empty content) ended the loop with 0 programs; ask once more
        print(f"round {k}: no programs, asking again", flush=True)
        msgs.append({"role": "user", "content": NO_PROGRAMS.replace("{EMPTY}", "; it was empty" if not ans.strip() else "")})
        ans = chat(msgs, f"r{k}b")
        msgs.append({"role": "assistant", "content": ans})
        files = programs(ans, f"r{k}")
    print(f"round {k}: {len(files)} programs", flush=True)
    if not files: break
    tj = time.time()
    v = judge(files)
    print(f"judge r{k}: {len(files)} programs in {time.time() - tj:.0f} s", flush=True)
    open(os.path.join(log, f"r{k}.verdicts"), "w").write(v)
    if k == rounds: break
    msgs.append({"role": "user", "content": feedback(files, v)})
    ans = chat(msgs, f"r{k + 1}")
    ans = both_kinds(msgs, ans, f"r{k + 1}")
    msgs.append({"role": "assistant", "content": ans})
