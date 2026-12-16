#!/usr/bin/env python3
"""Set up review tasks for agents, with the context they would otherwise collect themselves.

  review_pack.py func  DIR (--list FILE | --next N [--seed S] [--high-first] [--low] [--min-loc N])
        one directory per function: code.md (body, helpers of the file, callees elsewhere, the IR ops it touches with
        their meaning, the bug classes it is exposed to, open reports about its file, callers), card.md, judge, TASK.md
  review_pack.py group DIR [--max-loc 60] [--max-lines 350] [--max-funcs 15] [--risk low,mid] [--family F] [--cross] [-n N]
        small functions of one file together: one code.md, one card.md with a section each, one judge for all of them
  review_pack.py class DIR CLASS [--chunk 12] [--guarded] [--family F]
        one condition across the tree: the functions where the class can happen, grouped by file, the past reports of
        the class with a program, and a judge for the chunk's functions
  review_pack.py classes
        the classes with their candidate counts (unguarded / guarded)

The task texts are docs/review/tasks/{func,group,class}.md; {DIR}, {BY} and {DATE} are filled in.
"""
import argparse
import collections
import datetime
import pathlib
import random
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import review_list as R  # noqa: E402

BUGS = ROOT / "docs" / "bugs"
TASKS = ROOT / "docs" / "review" / "tasks"
SLOT = pathlib.Path.home() / ".cache" / "tinycc-review" / "slot"
SKIP_NAME = re.compile(r"dump|print|debug|get_op_name|selftest")
# the classes are about passes over the IR; the parser that writes the IR is not a candidate
CLASS_EXCLUDE = re.compile(r"^source/(?:frontend|ir/gen)/")

# A class is one condition that failed in many reports.  trigger: the body does the kind of thing the condition is
# about.  guard: the body names something that deals with it (it may still be the wrong test).  reports: report file
# names of the class.  scope: path prefix.
CLASSES = {
    "hidden-entry": dict(
        title="every way into a block is counted",
        condition="A block can be entered by more than its listed predecessors and the fall-through: a label whose "
                  "address is taken (`&&l`, reached by `goto *p`), an `asm goto` target, a switch table entry, a "
                  "setjmp re-entry. A fact or a rewrite that assumes the known entries only is wrong on the hidden one.",
        trigger=r"TCCIR_OP_JUMP(?:IF)?\b|jump_target|is_target|\bleader|\bpreds?\b|n_preds?\b|block_start|\bjoin|"
                r"\bmerge\b|\brpo\b|\bdom\w*\(",
        guard=r"func_has_label_addr|func_has_asm_goto|asm_goto_target|TCCIR_OP_IJMP|has_ijmp|label_addr|"
              r"SWITCH_TABLE|returns_twice",
        reports=r"computed-goto|label-address|asm-goto|switch-table|goto-entry|ijmp|longjmp-edge",
        scope="source/"),
    "addr-taken-param": dict(
        title="a parameter or local whose address is taken changes behind the IR",
        condition="A PARAM or local variable whose address is taken (`&p`) can be written through that pointer, by a "
                  "call that got the pointer, or by asm, with no defining instruction of its own between the place a "
                  "value was read and the place the pass uses it. A PARAM without a def is not a constant then.",
        trigger=r"\bPARAM\b|is_param\w*|FUNCPARAM|param_\w+\[|\bparams?\b.*(?:==|!=)",
        guard=r"addr_taken|address_taken|addrtaken|escape",
        reports=r"addrtaken|address-taken|through-pointer|through-its-address|through-param|written-through|"
                r"derived-pointer|through-root|param-written|addrof",
        scope="source/"),
    "alias-symbol": dict(
        title="two symbols name one object",
        condition="`__attribute__((alias))`, a block-scope extern and a weak redeclaration give one object two "
                  "symbols. A store through one changes loads through the other; comparing symbols for identity "
                  "is not comparing objects.",
        trigger=r"->sym\b|\bsym\w*\s*[!=]=|same_sym|sym_eq|SYMREF",
        guard=r"alias_sym|is_alias|resolve_alias|st_value|linker address|same_object",
        reports=r"alias-symbol|alias-write|alias-of|block-extern",
        scope="source/"),
    "returns-twice": dict(
        title="setjmp returns a second time",
        condition="After setjmp (or another returns_twice call, NL_SETJMP) control comes back a second time with "
                  "registers restored from the buffer: a value forwarded, kept in a register, or a store removed "
                  "across the call is wrong on the second return.",
        trigger=r"FUNCCALL(?:VAL|VOID)|is_call|tcc_ir_op_is_call|\bcall\w*\b.*(?:clobber|kill)",
        guard=r"setjmp|SETJMP|returns_twice",
        reports=r"setjmp|longjmp",
        scope="source/opt"),
    "asm-effects": dict(
        title="inline asm writes and jumps",
        condition="INLINE_ASM writes its outputs (ASM_OUTPUT) and, with a \"memory\" clobber, any memory; "
                  "`asm goto` may leave the block. A forward or a CSE across it must treat it as a store and a branch.",
        trigger=r"\bforward|_fwd\b|\bcse\b|redundant|known_\w+|TCCIR_OP_STORE.*TCCIR_OP_LOAD|TCCIR_OP_LOAD.*TCCIR_OP_STORE",
        guard=r"INLINE_ASM|ASM_OUTPUT|asm_goto",
        reports=r"\basm-|-asm-",
        scope="source/"),
    "static-chain": dict(
        title="a nested function reads the parent's locals",
        condition="A nested function reaches its parent's locals through the static chain: a store the parent "
                  "makes is read by a call to the nested function, a local can change in that call.",
        trigger=r"\bslot\w*|STACKOFF|stackoff|\bvar_\w+",
        also=r"FUNCCALL|is_call|op_is_call",
        guard=r"static_chain",
        reports=r"static-chain",
        scope="source/opt"),
    "it-block": dict(
        title="an instruction inside an IT block runs conditionally",
        condition="Inside a Thumb IT block an instruction runs only when its condition holds: a value cached from "
                  "it, or an instruction left out because an earlier one 'already did it', is wrong on the other path.",
        trigger=r"\bcache\w*|\blast_\w+|reuse|\bskip\w*|elide|known_\w+",
        guard=r"in_it_block|op_in_it_block|it_block",
        reports=r"\bit-|-it-|it-load|it-block",
        scope="source/backend/arch/arm"),
    "flags": dict(
        title="flags a later instruction reads",
        condition="A CMP or a flag-setting instruction feeds every JUMPIF/SETIF/SELECT up to the next flag write. "
                  "Folding, moving or fusing it must keep the flags of every reader, not only the next one.",
        trigger=r"SETIF|TEST_ZERO|TCCIR_OP_CMP\b|TCCIR_OP_SELECT|sets?_flags|flags_\w+",
        guard=r"flags_read|flag_consumer|flags_read_ahead",
        reports=r"setif|flags|\bcmp-|-cmp-",
        scope="source/"),
    "redefined-between": dict(
        title="nothing between the two instructions a rewrite joins",
        condition="A rewrite that joins a def with a later use, or two instructions, needs every operand unchanged "
                  "and the memory unwritten between them, on every path, counting calls, asm and stores through "
                  "pointers.",
        trigger=r"\bwindow\b|\bscan\w*|\bbetween\b|\bnext_\w+|i\s*\+\s*1\b|\bpeek\w*",
        guard=r"between|redefin|clobber|written",
        reports=r"two-defs|multidef|other-def|redefined|written-between|read-between|changed-after|defined-twice",
        scope="source/opt"),
    "narrow-width": dict(
        title="width and signedness of a narrow value",
        condition="The operand's type is the value's type: a narrow load extends by its own signedness, a store "
                  "keeps only its width, a constant is truncated and extended at the width it is used at, a 64-bit "
                  "value has two halves.",
        trigger=r"\bbtype\b|VT_BYTE|VT_SHORT|zext|sext|is_unsigned|IROP_BTYPE",
        guard=None,
        reports=r"narrow|-sign|signedness|width|zext|wide|64bit|int64|unsigned",
        scope="source/opt"),
}


# ---- the tree ----

FILES = {}


def lines_of(path):
    if path not in FILES:
        FILES[path] = (ROOT / path).read_text(errors="replace").splitlines()
    return FILES[path]


def text(rec, numbered=True, comment=True):
    """The function's source; with the comment right above it."""
    L = lines_of(rec["path"])
    s = rec["line"] - 1
    e = s + rec["loc"]
    while comment and s > 0 and L[s - 1].strip() and not L[s - 1].startswith(("}", "#")):
        s -= 1
    if numbered:
        return "\n".join("%5d %s" % (i + 1, L[i]) for i in range(s, min(e, len(L))))
    return "\n".join(L[s:min(e, len(L))])


def body(rec):
    L = lines_of(rec["path"])
    return "\n".join(L[rec["line"] - 1:rec["line"] - 1 + rec["loc"]])


def signature(rec):
    """The comment above a function and its first lines up to the opening brace."""
    L = lines_of(rec["path"])
    s = e = rec["line"] - 1
    while s > 0 and L[s - 1].strip() and not L[s - 1].startswith(("}", "#")) and e - s < 8:
        s -= 1
    while e < len(L) - 1 and "{" not in L[e] and e - rec["line"] < 6:
        e += 1
    return "\n".join("%5d %s" % (i + 1, L[i]) for i in range(s, e + 1)).rstrip(" {")


def op_meanings():
    """{TCCIR_OP_X: the comment the enum gives it}."""
    res, pending, inside = {}, [], False
    for line in (ROOT / "source/ir/tccir.h").read_text().splitlines():
        if not inside:
            inside = "typedef enum" in line or "enum TccIrOp" in line
            continue
        if line.startswith("}"):
            break
        st = line.strip()
        m = re.match(r"(TCCIR_OP_\w+)\s*,?\s*(?:/\*(.*?)\*/)?", st)
        if m:
            res[m[1]] = " ".join(pending + ([m[2].strip()] if m[2] else [])).strip()
            pending = []
        elif st.startswith(("/*", "*")) or st.endswith("*/"):
            t = re.sub(r"^/?\*+/?|\*+/$", "", st).strip()
            if st.startswith("/*"):
                pending = []
            if t:
                pending.append(t)
        elif not st:
            pending = []
    return res


def reports():
    """{file name: {title, missing, text}} of the open reports."""
    res = {}
    for f in sorted(BUGS.glob("*.md")):
        if f.name in ("README.md", "bugs.md") or f.name.startswith(("kernel-", "perf-", "fuzz_")):
            continue
        t = f.read_text(errors="replace")
        title = next((l[2:].strip() for l in t.splitlines() if l.startswith("# ")), f.stem)
        miss = re.search(r"Missing condition:?\**\s*(.+)", t)
        res[f.name] = dict(title=title, missing=miss[1].strip() if miss else "", text=t)
    return res


def program(rep):
    """The first C block of a report, cut to 50 lines."""
    m = re.search(r"```c\n(.*?)```", rep["text"], re.S)
    if not m:
        return ""
    L = m[1].splitlines()
    return "\n".join(L[:50] + (["... (%d more lines)" % (len(L) - 50)] if len(L) > 50 else []))


class Tree:
    def __init__(self):
        self.funcs = R.functions()
        R.state(self.funcs)
        self.by_name = collections.defaultdict(list)
        for r in self.funcs.values():
            self.by_name[r["name"]].append(r)
        self.ops = op_meanings()
        self.reports = reports()

    def classes_of(self, recs):
        """[(class, guard lines or [])] the bodies are exposed to."""
        res = []
        for key, c in CLASSES.items():
            hit = [r for r in recs if r["path"].startswith(c["scope"]) and re.search(c["trigger"], body(r)) and
                   (not c.get("also") or re.search(c["also"], body(r)))]
            if hit:
                g = [] if not c["guard"] else [
                    "%s:%d %s" % (r["name"], r["line"] + i, l.strip()[:110]) for r in hit
                    for i, l in enumerate(body(r).splitlines()) if re.search(c["guard"], l)]
                res.append((key, g))
        return res

    def related_reports(self, recs):
        names = {r["name"] for r in recs}
        stems = {pathlib.Path(r["path"]).name for r in recs}
        res = []
        for f, rep in self.reports.items():
            t = rep["text"]
            if any(re.search(r"\b%s\b" % re.escape(n), t) for n in names) or any(s in t for s in stems):
                res.append(f)
        return res

    def class_reports(self, key, n=None):
        rx = re.compile(CLASSES[key]["reports"])
        out = [f for f in self.reports if rx.search(f)]
        return out[:n] if n else out


# ---- one code.md ----

def code_md(tree, recs, caller_bytes=6000):
    paths = {r["path"] for r in recs}
    out = []
    for r in recs:
        out += ["# %s in %s (%d lines, %s risk, %s)\n" % (r["name"], r["path"], r["loc"], r["risk"], r["kind"]), text(r), ""]
    # helpers of the same file, breadth first
    seen, size, todo, helpers = {r["name"] for r in recs}, 0, [body(r) for r in recs], []
    while todo and size < 24000:
        t = todo.pop(0)
        for n in dict.fromkeys(re.findall(r"\b([a-z_]\w+)\s*\(", t)):
            h = next((x for x in tree.by_name.get(n, ()) if x["path"] in paths), None)
            if h and n not in seen and size < 24000:
                seen.add(n)
                ht = text(h)
                if len(ht) < 12000:
                    helpers.append(ht + "\n")
                    size += len(ht)
                    todo.append(body(h))
    out += ["# helpers in the same file\n"] + (helpers or ["(none)\n"])
    # callees in other files: short ones whole, long ones by their comment and signature
    ext, size = [], 0
    for t in [body(r) for r in recs] + [h for h in helpers]:
        for n in dict.fromkeys(re.findall(r"\b([a-z_]\w+)\s*\(", t)):
            defs = [x for x in tree.by_name.get(n, ()) if x["path"] not in paths]
            if n in seen or len(defs) != 1 or size > 10000:
                continue
            seen.add(n)
            h = defs[0]
            ht = text(h) if h["loc"] <= 25 else signature(h) + "\n      ... (%d lines)" % h["loc"]
            ext.append("%s:\n%s\n" % (h["path"], ht))
            size += len(ht)
    out += ["# called in other files\n"] + (ext or ["(none)\n"])
    # IR ops the code names
    alltext = "\n".join([body(r) for r in recs] + helpers)
    ops = [o for o in dict.fromkeys(re.findall(r"\bTCCIR_OP_\w+", alltext)) if o in tree.ops]
    out.append("# IR ops named, with the meaning tccir.h gives them\n")
    out += ["- %s: %s" % (o, tree.ops[o] or "(no comment)") for o in ops] or ["(none)"]
    # bug classes
    out.append("\n# bug classes this code is exposed to (from past reports)\n")
    cl = tree.classes_of(recs)
    for key, g in cl:
        c = CLASSES[key]
        ex = tree.class_reports(key, 3)
        out.append("## %s: %s\n%s" % (key, c["title"], c["condition"]))
        out.append("Lines that name a guard: " + ("; ".join(g[:6]) if g else "NONE") + (" (+%d)" % (len(g) - 6) if len(g) > 6 else ""))
        out.append("Past reports: " + ", ".join(ex) + (" ... %d in all" % len(tree.class_reports(key)) if ex else "") + "\n")
    if not cl:
        out.append("(none matched)\n")
    # open reports about this code
    rel = tree.related_reports(recs)
    out.append("# open reports that name these functions or their file (a program that hits one of them is not new)\n")
    for f in rel:
        rep = tree.reports[f]
        out.append("- %s: %s%s" % (f, rep["title"], ("\n  Missing condition: " + rep["missing"]) if rep["missing"] else ""))
    if not rel:
        out.append("(none)")
    # callers
    out.append("\n# callers\n")
    per = max(1500, caller_bytes // len(recs))
    for r in recs:
        g = subprocess.run(["grep", "-rnw", "--include=*.c", "-B3", "-A6", r["name"], "source"], capture_output=True,
                           text=True, cwd=ROOT).stdout
        g = "\n".join(l for l in g.splitlines() if not l.startswith("%s:%d" % (r["path"], r["line"])))
        out.append("## %s\n%s" % (r["name"], g[:per] if g.strip() else "(no caller found by name: a table or a macro)"))
    return "\n".join(out) + "\n"


def judge_sh(d, recs):
    funcs = " ".join("--func %s:%s" % (r["path"], r["name"]) for r in recs)
    j = d / "judge"
    j.write_text('#!/bin/bash\n# judge FILE.c ...\nf=(); for x in "$@"; do f+=("$(realpath "$x")"); done\n'
                 'cd %s && exec %s scripts/review_pipeline.py eval %s "${f[@]}"\n' % (ROOT, SLOT, funcs))
    j.chmod(0o755)


def mode_note(recs):
    """which judge mode reaches the functions (review_reach.mode), for the task: x86_64 or diagnostics only"""
    try:
        import review_reach as RR
        ms = {RR.mode(r["path"], r["name"]) for r in recs}
    except Exception:
        return ""
    if ms == {"x86"} and not all(r["path"].startswith("source/backend/arch/x86_64/") for r in recs):
        return ("\n## Target of this pack\nOnly x86_64-tcc runs this code (the ARM build never does), so the judge takes it "
                "in x86_64 mode: your programs are compiled by x86_64-tcc and run on the host.\n")
    if ms == {"diag"}:
        return ("\n## Target of this pack\nNo plain program runs this code: only the diagnostics mode does (`// diag: "
                "FLAGS` with the check's -W flag, e.g. -Warray-bounds=2, -Wtainted-format, or -Wlifetime with #pragma "
                "yasc). Write programs in that mode: a missing or a false diagnostic is the bug.\n")
    notes = {   # 2026-12-10: the program options (review_pipeline.program_opts)
        "flags": "No plain program runs some of this code: only builds with one of the judge's `// flags:` do (-g, "
                 "-fsanitize=undefined, -fsanitize=bounds, -fstack-protector-strong, ...). Put the flag "
                 "on a `// flags: ...` line of the program; the hosts build it without, so a correct program prints the "
                 "same, and a check that traps a correct program is a bug.",
        "hard": "Some of this code runs only for hard-float (AAPCS-VFP) builds: write `// float-abi: hard` in the "
                "program (built and linked with -mfloat-abi=hard -mfpu=fpv5-sp-d16 and the hard-float newlib).",
        "format": "This code is tcc -format: write programs with `// judge: format` (and `// format-style: Key: "
                  "value` lines for the .tcc-format options). The judge lays the program out, lays that out again, and "
                  "builds and runs both: a token-check failure, a second run that changes the text, or a laid-out "
                  "program that builds or prints differently is a hit.",
        "tir": "This code is the IR-file writer or loader (TCC_IR_SAVE, __attribute__((tcc_ir))): write programs with "
               "`// judge: tir`. The judge saves every function as an IR file at -O0..-Os and compiles it back: a file "
               "the loader refuses is a hit; code that differs is `tirdiff` (the detail has the diff: read it, a field "
               "dropped on the way is a bug, a callee's body the file cannot know is not).",
    }
    got = [m for m in ("flags", "hard", "format", "tir") if m in ms]
    if got and ms <= {"", None, *got}:
        return "\n## Target of this pack\n" + "\n".join(notes[m] for m in got) + "\n"
    return ""


def task_md(d, kind, by, extra=None, recs=None):
    extra = (extra or "") + (mode_note(recs) if recs else "")
    t = (TASKS / (kind + ".md")).read_text()
    t = (t.replace("{DIR}", str(d)).replace("{BY}", by).replace("{DATE}", datetime.date.today().isoformat())
         .replace("{DUMP}", DUMP))
    (d / "TASK.md").write_text(t + (extra or ""))


def card(rec):
    return R.CARD % rec


def in_reach(r):
    """2026-12-10: the judge can run it (review_reach.py); a group formed from every function without a card was mostly
    unreachable ones and the pick dropped it whole (99 of 142 groups, 103 reachable functions with them)"""
    import review_reach
    return not review_reach.unreachable(r["path"], r["name"], lambda *a: None)


def eligible(tree, r, low=False, reach=True):
    return (r["status"] in ("todo", "STALE") and (low or r["risk"] != "low") and not SKIP_NAME.search(r["name"]) and
            r["path"] not in R.TOOLS and len(tree.by_name[r["name"]]) >= 1 and (not reach or in_reach(r)))


def dirname(r):
    return pathlib.Path(r["path"]).stem.replace("-", "_") + "__" + r["name"]


# ---- commands ----

def taken(d):
    """A task directory that already exists holds someone's work: never write over it."""
    if d.exists():
        print("skip %s: exists" % d.name)
        return True
    return False


def cmd_func(tree, a):
    if a.list:
        want = [l.split() for l in open(a.list).read().splitlines() if l.strip() and not l.startswith("#")]
        pick = [tree.funcs[(p, n)] for p, n in want]
    else:
        todo = sorted((r for r in tree.funcs.values() if eligible(tree, r, low=a.low) and a.min_loc <= r["loc"] <= a.max_loc
                       and a.family in (None, r["family"])), key=lambda r: (r["path"], r["name"]))
        rng = random.Random(a.seed)
        hi = [r for r in todo if r["risk"] == "high"]
        if a.high_first:
            pick = rng.sample(hi, min(a.next, len(hi)))
            rest = [r for r in todo if r not in pick]
            pick += rng.sample(rest, min(a.next - len(pick), len(rest)))
        else:
            pick = rng.sample(todo, min(a.next, len(todo)))
    for r in pick:
        d = a.dir / dirname(r)
        if taken(d):
            continue
        (d / "out").mkdir(parents=True, exist_ok=True)
        (d / "code.md").write_text(code_md(tree, [r]))
        (d / "card.md").write_text(card(r))
        judge_sh(d, [r])
        task_md(d, "func", a.by, recs=[r])
        print("%-5s %4d %-14s %s:%s  code.md %d KB" % (r["risk"], r["loc"], r["family"], r["path"], r["name"],
                                                     (d / "code.md").stat().st_size // 1024))


def cut(recs, a):
    """recs, in order, cut into groups of at most --max-lines lines and --max-funcs functions"""
    res, cur, lines = [], [], 0
    for r in recs:
        # one card section and one `functions` line a name: two statics of one name go apart
        if cur and (lines + r["loc"] > a.max_lines or len(cur) >= a.max_funcs or r["name"] in {x["name"] for x in cur}):
            res.append(cur)
            cur, lines = [], 0
        cur.append(r)
        lines += r["loc"]
    return res + [cur] if cur else res


def unpacked(recs):
    """--cross: without the never-reviewed functions another review's pack already holds (a STALE one had its pack long
    ago and is wanted again)"""
    import bugdesk_review as rv
    cards = rv.card_states()
    return [r for r in recs if r["status"] != "todo" or
            not rv.taken_elsewhere("none", ("func", r["path"], r["name"]), cards)]


def bucket(recs, a, key):
    """the groups of recs, made inside each value of key(rec)"""
    by = collections.defaultdict(list)
    for r in sorted(recs, key=lambda r: (r["path"], r["line"])):
        by[key(r)].append(r)
    return [g for k in sorted(by) for g in cut(by[k], a)]


def groups(tree, a):
    risks = set(a.risk.split(","))
    todo = [r for r in tree.funcs.values() if eligible(tree, r, low=True) and r["risk"] in risks and
            r["loc"] <= a.max_loc and a.family in (None, r["family"])]
    if a.cross:
        import review_reach as RR
        mode = {(r["path"], r["name"]): RR.mode(r["path"], r["name"]) or "" for r in todo}
        todo = unpacked(todo)

        def where(r, up):   # one judge mode a group: the pack has one judge and one task note
            d = pathlib.Path(r["path"]).parent
            return (str(d.parents[up - 1] if up and len(d.parents) >= up else d), mode[r["path"], r["name"]])
        res = bucket(todo, a, lambda r: where(r, 0))
        # a small directory's rest goes with its neighbours
        rest = [r for g in res if len(g) < a.min_funcs for r in g]
        res = [g for g in res if len(g) >= a.min_funcs] + bucket(rest, a, lambda r: where(r, 1))
    else:
        res = bucket(todo, a, lambda r: r["path"])
    # a lone function is a func task, not a group
    res = [g for g in res if len(g) >= a.min_funcs]
    # the hardest first: loops, phis, aliasing, overflow... (review_list.HARD) per group, then rewrites, then lines;
    # a file of accessors comes last
    res.sort(key=lambda g: (-sum(len(R.HARD.findall(body(r))) for r in g), -sum("rewrites" in r["kind"] for r in g),
                            -sum(r["loc"] for r in g)))
    return res


def cmd_group(tree, a):
    gs = groups(tree, a)
    print("%d groups, %d functions, %d lines" % (len(gs), sum(map(len, gs)), sum(r["loc"] for g in gs for r in g)))
    made = 0
    for g in gs:
        if made >= a.n:
            break
        stem = pathlib.Path(g[0]["path"]).stem.replace("-", "_")
        files = sorted({r["path"] for r in g})
        # grp_*: what bugdesk_review.taken_elsewhere reads the functions file of
        d = a.dir / (("grp_%s__%s_%d" if a.cross else "%s__%s_%d") % (stem, g[0]["name"], len(g)))
        if taken(d):
            continue
        made += 1
        (d / "out").mkdir(parents=True, exist_ok=True)
        (d / "code.md").write_text(code_md(tree, g))
        (d / "card.md").write_text("\n".join(card(r) for r in g))
        (d / "functions").write_text("".join("%s %s\n" % (r["path"], r["name"]) for r in g))
        judge_sh(d, g)
        note = ("\n## Functions of several files\nThis pack's functions come from %d files (%s), not from one: DIR/functions "
                "names the file of each. Keep one card section per function; each is filed under its own file.\n"
                % (len(files), ", ".join(files))) if len(files) > 1 else ""
        task_md(d, "group", a.by, extra=note, recs=g if a.cross else None)
        print("%3d funcs %4d lines  %-40s code.md %d KB" % (len(g), sum(r["loc"] for r in g),
              files[0] + (" +%d" % (len(files) - 1) if len(files) > 1 else ""), (d / "code.md").stat().st_size // 1024))


def candidates(tree, key, guarded=False, family=None):
    c = CLASSES[key]
    tr, gd = re.compile(c["trigger"]), re.compile(c["guard"]) if c["guard"] else None
    un, gu = [], []
    for r in tree.funcs.values():
        if (not r["path"].startswith(c["scope"]) or CLASS_EXCLUDE.search(r["path"]) or r["path"] in R.TOOLS or
                SKIP_NAME.search(r["name"])):
            continue
        if family and r["family"] != family:
            continue
        if "rewrites" not in r["kind"] and r["risk"] == "low":
            continue
        b = body(r)
        if not tr.search(b) or (c.get("also") and not re.search(c["also"], b)):
            continue
        # the test is often made once at the pass's entry: a file that names the guard anywhere counts as guarded
        g = gd and (gd.search(b) or gd.search("\n".join(lines_of(r["path"]))))
        (gu if g else un).append(r)
    return un, gu


def cmd_classes(tree, a):
    for key, c in CLASSES.items():
        un, gu = candidates(tree, key)
        print("%-18s %4d unguarded %4d guarded  %3d reports  %s" % (key, len(un), len(gu), len(tree.class_reports(key)),
                                                                     c["title"]))


def cmd_class(tree, a):
    key, c = a.cls, CLASSES[a.cls]
    un, gu = candidates(tree, key, family=a.family)
    pick = un + (gu if a.guarded else [])
    pick.sort(key=lambda r: (r["path"], r["line"]))
    # chunks: whole files together while they fit, rewrites ranked first
    by_path = collections.defaultdict(list)
    for r in pick:
        by_path[r["path"]].append(r)
    chunks, cur = [], []
    for path in sorted(by_path, key=lambda p: -sum("rewrites" in r["kind"] for r in by_path[p])):
        for r in by_path[path]:
            if len(cur) >= a.chunk:
                chunks.append(cur)
                cur = []
            cur.append(r)
    if cur:
        chunks.append(cur)
    ex = tree.class_reports(key)
    examples = []
    for f in ex:
        p = program(tree.reports[f])
        if p and len(examples) < 3:
            examples.append("## %s\n%s\n%s\n\n```c\n%s\n```\n" % (f, tree.reports[f]["title"],
                            ("Missing condition: " + tree.reports[f]["missing"]) if tree.reports[f]["missing"] else "", p))
    head = ["# Class %s: %s\n" % (key, c["title"]), c["condition"], "",
            "Guard pattern (a line naming it deals with the class, maybe wrongly): `%s`" % c["guard"] if c["guard"] else
            "No guard pattern: every candidate must be read.", "",
            "## Open reports of this class (%d): a hit of one of them is not new\n" % len(ex)]
    head += ["- %s: %s" % (f, tree.reports[f]["title"]) for f in ex]
    head += ["", "# Examples: programs that hit this class before\n"] + examples
    print("%s: %d unguarded, %d guarded, %d chosen in %d chunks" % (key, len(un), len(gu), len(pick), len(chunks)))
    tr, gd = re.compile(c["trigger"]), re.compile(c["guard"]) if c["guard"] else None
    for i, ch in enumerate(chunks[:a.n] if a.n else chunks):
        d = a.dir / ("%s_%02d" % (key, i + 1))
        if taken(d):
            continue
        (d / "out").mkdir(parents=True, exist_ok=True)
        out = list(head) + ["# Candidates (%d)\n" % len(ch)]
        whole = sum(r["loc"] for r in ch) <= a.max_lines
        for r in ch:
            b = body(r).splitlines()
            trig = ["%5d %s" % (r["line"] + j, l.rstrip()) for j, l in enumerate(b) if tr.search(l)][:10]
            grd = ["%5d %s" % (r["line"] + j, l.rstrip()) for j, l in enumerate(b) if gd and gd.search(l)][:6]
            out.append("## %s in %s:%d-%d (%d lines, %s, %s)\n" % (r["name"], r["path"], r["line"], r["line"] + r["loc"] - 1,
                                                                     r["loc"], r["kind"], "guard named" if grd else "NO guard"))
            out.append("Trigger lines:\n" + "\n".join(trig))
            if grd:
                out.append("Guard lines:\n" + "\n".join(grd))
            if whole:
                out.append("\nBody:\n```c\n%s\n```" % text(r))
            out.append("")
        rel = tree.related_reports(ch)
        out.append("# Other open reports about these files\n")
        out += ["- %s: %s" % (f, tree.reports[f]["title"]) for f in rel if f not in ex] or ["(none)"]
        (d / "candidates.md").write_text("\n".join(out) + "\n")
        (d / "functions").write_text("".join("%s %s\n" % (r["path"], r["name"]) for r in ch))
        (d / "findings.md").write_text("# %s: findings\n\n" % key + "".join(
            "## %s (%s)\n- verdict: \n- line: \n- program: \n- report: none\n\n" % (r["name"], r["path"]) for r in ch))
        judge_sh(d, ch)
        task_md(d, "class", a.by)
        print("%-24s %2d funcs %4d lines  candidates.md %d KB  %s" % (d.name, len(ch), sum(r["loc"] for r in ch),
              (d / "candidates.md").stat().st_size // 1024, ", ".join(sorted({pathlib.Path(r["path"]).name for r in ch}))))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("func")
    p.add_argument("dir", type=pathlib.Path)
    p.add_argument("--list")
    p.add_argument("--next", type=int, default=10)
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--high-first", action="store_true")
    p.add_argument("--max-loc", type=int, default=800)
    # 2026-12-10: a low-risk function over group's --max-loc (60), or alone in its file, was offered by no mode (407 of
    # the 1055 reachable functions without a card)
    p.add_argument("--low", action="store_true", help="low-risk functions too (func mode takes mid/high by default)")
    p.add_argument("--min-loc", type=int, default=0, help="only functions at least this long")
    p.add_argument("--family")
    p = sub.add_parser("group")
    p.add_argument("dir", type=pathlib.Path)
    p.add_argument("--max-loc", type=int, default=60, help="largest function put in a group")
    p.add_argument("--max-lines", type=int, default=350, help="lines per group")
    p.add_argument("--max-funcs", type=int, default=15)
    p.add_argument("--min-funcs", type=int, default=3)
    p.add_argument("--risk", default="low,mid")
    p.add_argument("--family")
    p.add_argument("-n", type=int, default=10, help="groups to set up (0: only count)")
    p.add_argument("--cross", action="store_true", help="a group may take functions of several files of one directory "
                   "(try --max-loc 150 --max-lines 500)")
    p = sub.add_parser("class")
    p.add_argument("dir", type=pathlib.Path)
    p.add_argument("cls", choices=sorted(CLASSES))
    p.add_argument("--chunk", type=int, default=12)
    p.add_argument("--max-lines", type=int, default=1500, help="bodies in candidates.md when a chunk has at most this many "
                   "lines; above it only trigger and guard lines")
    p.add_argument("--guarded", action="store_true", help="the guarded candidates too")
    p.add_argument("--family")
    p.add_argument("-n", type=int, default=0, help="chunks to set up (0: all)")
    sub.add_parser("classes")
    for p in sub.choices.values():
        p.add_argument("--by", default="claude-sonnet-5-5", help="the model that will write, for the card and reports")
        p.add_argument("--dump", default="~/.cache/tinycc-review/batch3/dump", help="the IR dump tool the task names")
    a = ap.parse_args()
    if hasattr(a, "dir"):
        a.dir = a.dir.absolute()
    globals()["DUMP"] = getattr(a, "dump", "")
    tree = Tree()
    globals()["cmd_" + a.cmd](tree, a)


if __name__ == "__main__":
    main()
