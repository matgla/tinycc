#!/usr/bin/env python3
"""The per-function review list: docs/review/functions/*.md from the sources and the cards.

A card (docs/review/cards/<source path>.md) holds what a function relies on, with the hash of the body it was written
for.  A bug is a report in docs/bugs/; the card only names it (`- report: NAME.md`).  When the report is gone, the bug
is fixed, maybe in another function, and the card is stale.  The tables under docs/review/functions/ are generated: never edit them.

    scripts/review_list.py               regenerate the tables
    scripts/review_list.py --check       cards that are stale, orphaned or malformed; exit 1 if any
    scripts/review_list.py --fix [--check]   normalise an invalid `- status:` value (a typo, a word that isn't
                                          todo/draft/ok/proved) to draft; add --check to report what's left after
    scripts/review_list.py --next [N] [--family F] [--low]   the next N functions to review, most dangerous first
    scripts/review_list.py --card FILE:FUNC          an empty card for one function, on stdout

Needs universal-ctags (JSON output, `end` fields)."""
import argparse
import hashlib
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
REVIEW = ROOT / "docs" / "review"
BUGS = ROOT / "docs" / "bugs"
STATUSES = ("todo", "draft", "ok", "proved")

# family, what it holds, path prefixes or files; the first match wins
FAMILIES = [
    ("opt-engine", "pipelines, SSA engine, use-def, helpers every pass trusts",
     ["source/opt/engine/", "source/opt/ssa/engine/", "source/opt/util/", "source/opt/framework/",
      "source/opt/function_pipeline.c", "source/opt/include/"]),
    ("opt-analysis", "facts the passes trust: alias, memory SSA, def-use", ["source/opt/analysis/"]),
    ("flat-scalar", "flat IR, values", ["source/opt/flat/scalar/"]),
    ("flat-cfg", "flat IR, control flow", ["source/opt/flat/cfg/"]),
    ("flat-loop", "flat IR, loops", ["source/opt/flat/loop/"]),
    ("flat-memory", "flat IR, memory", ["source/opt/flat/memory/"]),
    ("flat-dce", "flat IR, removal", ["source/opt/flat/dce/"]),
    ("flat-fusion", "flat IR, fusion into machine shapes", ["source/opt/flat/fusion/"]),
    ("flat-ipa", "whole-unit summaries", ["source/opt/flat/ipa/"]),
    ("flat-other", "flat IR, the rest", ["source/opt/flat/"]),
    ("ssa-cfg", "SSA, control flow and value ranges", ["source/opt/ssa/cfg/"]),
    ("ssa-scalar", "SSA, values", ["source/opt/ssa/scalar/"]),
    ("ssa-loop", "SSA, loops", ["source/opt/ssa/loop/"]),
    ("ssa-memory", "SSA, memory", ["source/opt/ssa/memory/"]),
    ("ssa-dce", "SSA, removal", ["source/opt/ssa/dce/"]),
    ("ssa-other", "SSA, the rest", ["source/opt/ssa/"]),
    ("ra-opt", "passes around register allocation", ["source/opt/ra/"]),
    ("lifetime", "-Wlifetime, the yasc ownership checker", ["source/ir/lifetime.c"]),
    ("flow-checks", "the other IR checkers", ["source/ir/bounds.c", "source/ir/taint.c", "source/ir/capi_check.c"]),
    ("regalloc", "register allocation", ["source/ir/regalloc", "source/ir/regaccess.c",
                                          "source/backend/generators/regalloc.c",
                                          # 2026-12-06 USER: the allocator's core and machine layer too
                                          "source/machine/tccls.c", "source/machine/tccmachine.",
                                          "source/backend/arch/arm/arm_regalloc.c",
                                          "source/backend/arch/arm/thumb/arm-thumb-scratch.c"]),
    ("ir", "CFG, SSA construction, frame layout, code merging, emission", ["source/ir/"]),
    ("inliner", "inlining and compile-time evaluation", ["source/frontend/gen/inline/"]),
    ("yasc-checks", "yasc rules checked while parsing",
     ["source/frontend/gen/expr/attr_checks.c", "source/frontend/gen/type/assign_check.c",
      "source/frontend/gen/type/yasc_cast.c", "source/frontend/gen/decl/plain_param.c",
      "source/frontend/gen/decl/c_api.c", "source/frontend/gen/decl/default_arg.c",
      "source/frontend/gen/expr/yasc_", "source/frontend/gen/stmt/defer.c", "source/frontend/gen/stmt/cleanup.c",
      "source/frontend/gen/core/unused.c", "source/frontend/gen/builtin/objsize.c"]),
    ("fold", "constant folding and instrumentation in the frontend",
     ["source/frontend/gen/op/", "source/frontend/gen/type/cast.c", "source/frontend/gen/value/longlong.c"]),
    ("backend", "late function pipeline, code folding, machine peepholes",
     ["source/backend/generators/function.c", "source/backend/generators/icf.c",
      "source/backend/arch/arm/ssa_opt_arm.c", "source/backend/arch/arm/thumb/thumb-outline.c",
      "source/backend/arch/arm/thumb/arm-thumb-emit.c", "source/backend/arch/arm/thumb/arm-thumb-alu.c",
      "source/backend/arch/arm/thumb/arm-thumb-mem.c", "source/backend/arch/arm/thumb/arm-thumb-fp.c",
      "source/backend/arch/arm/thumb/arm-thumb-call.c", "source/backend/arch/arm/thumb/arm-thumb-callsite.c",
      "source/backend/arch/x86_64/x86_64-gen.c"]),
    # 2026-12-06 USER: every source file is on the list.  Code generation first, tools after.
    ("thumb-codegen", "Thumb instruction selection, frames, instruction encoders, the call ABI",
     ["source/backend/arch/arm/thumb/arm-thumb-gen.c", "source/backend/arch/arm/thumb/arm-thumb-frame.c",
      "source/backend/arch/arm/thumb/thumb.", "source/backend/arch/arm/thumb/thop_",
      "source/backend/arch/arm/thumb/arm-thumb-gen.h", "source/machine/tcc_target.h",
      "source/backend/arch/arm/arm_aapcs.c", "source/backend/arch/arm/arm.c", "source/backend/arch/fpu/",
      "source/machine/tccabi.c", "source/backend/generators/stack_usage.c"]),
    ("frontend-gen", "the frontend that generates IR: declarations, expressions, initializers, statements, builtins",
     ["source/frontend/gen/", "source/frontend/svalue.c", "source/frontend/tcctype.h"]),
    ("x86_64", "the x86_64 backend", ["source/backend/arch/x86_64/"]),
    ("asm", "the assemblers", ["source/backend/arch/arm/thumb/arm-thumb-asm.c", "source/frontend/tccasm.c"]),
    ("preprocessor", "the preprocessor and lexer", ["source/frontend/tccpp.c"]),
    ("obj", "ELF reading and writing, the linker, YAFF, debug info", ["source/obj/", "source/backend/arch/arm/arm-link.c"]),
    ("driver", "command line, diagnostics, C header output, tools, memory helpers",
     ["source/driver/", "source/memory/", "source/support/", "source/utils/", "source/include/"]),
    ("runtime", "the runtime linked into programs: soft float, AEABI helpers, builtins, atomics, checkers",
     ["lib/"]),
]

# They check the passes and change nothing.
TOOLS = {"source/ir/irexec.c", "source/ir/irverify.c"}

# What a function does decides which obligation it has (docs/review/README.md).
REWRITES = re.compile(r"->op\s*=[^=]|tcc_ir_(?:op_)?set_(?:dest|src)|tcc_ir_(?:op_)?(?:set|write)_\w*operand|"
                      r"iroperand_pool\[[^]]*\]\s*=[^=]|ssa_opt_(?:replace|nop|rewrite|set)\w*|"
                      r"tcc_ir_(?:insert|put|remove|nop)\w*\(|\bphi->(?:operands|next|dest)\S*\s*=[^=]|"
                      r"ir_opt_\w*(?:nop|replace|rewrite)\w*\(|ir_xform_nop\(|ssa_rewrite_\w+\(|set_accum\(|backpatch\w*\(|"
                      r"compact_nops\(|TCCIR_OP_NOP\s*;")
REPORTS = re.compile(r"\btcc_(?:warning|error|note|pedantic)\w*\s*\(|\b(?:lt|bc|taint)_(?:warn|report|diag|err)\w*\s*\(")
HARD = re.compile(r"loop|phi|dom|alias|escape|overflow|is_lval|is_unsigned|volatile|preds?\b|backedge|lval")


def family(path):
    for name, _, prefixes in FAMILIES:
        if any(path.startswith(p) if p.endswith(("/", "_")) or not p.endswith(".c") else path == p for p in prefixes):
            return name
    return None


def normalise(text):
    """The body without comments and white space: reformatting does not make a card stale."""
    text = re.sub(r'("(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\')|/\*.*?\*/|//[^\n]*', lambda m: m.group(1) or " ", text,
                  flags=re.S)
    return "".join(text.split())


ASM_LABEL = re.compile(r"^\s*(?:_\()?([A-Za-z_.$][\w.$]*)\)?:")
ASM_SYM = re.compile(r"^\s*\.(?:global|globl|type)\s+(?:_\()?([A-Za-z_.$][\w.$]*)")
ASM_MACRO = re.compile(r"^\s*\.macro\s+(\w+)")


def asm_functions(path):
    """[(name, first line, last line)] of one assembly file: ctags gives no extents there.  A function runs from a
    label that is .global or .type'd to the next such label; labels with no instruction before the next one are
    entry aliases and share its body, under the first name.  A .macro ... .endm block is one unit, the macro's
    name: its uses are one-line instantiations."""
    text = (ROOT / path).read_text(errors="replace").splitlines()
    syms = {m[1] for m in map(ASM_SYM.match, text) if m}
    starts, i = [], 0
    while i < len(text):
        m = ASM_MACRO.match(text[i])
        if m:
            j = i
            while j < len(text) and not re.match(r"^\s*\.endm\b", text[j]):
                j += 1
            starts.append((m[1], i, j, True))
            i = j + 1
            continue
        m = ASM_LABEL.match(text[i])
        if m and m[1] in syms:
            starts.append((m[1], i, None, False))
        i += 1
    out, alias = [], None
    for k, (name, a, b, macro) in enumerate(starts):
        if not macro:
            b = (starts[k + 1][1] - 1) if k + 1 < len(starts) else len(text) - 1
            code = [l for l in text[a + 1:b + 1]
                    if l.strip() and not l.strip().startswith((".", "#", "/*", "*", "//", "@", ";"))
                    and not ASM_LABEL.match(l)]
            if not code and k + 1 < len(starts) and not starts[k + 1][3]:
                alias = alias or (name, a)
                continue
            if alias:
                name, a, alias = alias[0], alias[1], None
        out.append((name, a + 1, b + 1))
    return out


def functions():
    """{(path, name): record}; two bodies of one name (#if arms) are hashed together."""
    # 2026-12-06 USER: everything is reviewed, the inline bodies in headers too
    files = sorted(str(p.relative_to(ROOT)) for ext in ("*.c", "*.h") for p in (ROOT / "source").rglob(ext))
    files += sorted(f for f in subprocess.run(["git", "ls-files", "lib"], capture_output=True, text=True, cwd=ROOT,
                                              check=True).stdout.split() if f.endswith((".c", ".h", ".S")))  # lib/tcc/ is built
    files = [f for f in files if family(f) and "/unity/" not in f and f not in TOOLS
             and not pathlib.PurePath(f).name.startswith("test_")]
    asm = [f for f in files if f.endswith(".S")]
    out = subprocess.run(["ctags", "--output-format=json", "--languages=C", "--langmap=C:+.h", "--kinds-C=f", "--fields=+ne", "-f", "-",
                          "--sort=no", "-L", "-"], input="\n".join(f for f in files if f not in asm), capture_output=True,
                         text=True, cwd=ROOT, check=True).stdout
    out += "".join("\n" + json.dumps({"_type": "tag", "path": f, "name": n, "line": a, "end": e})
                   for f in asm for n, a, e in asm_functions(f))
    lines, found = {}, {}
    for row in filter(None, out.splitlines()):
        tag = json.loads(row)
        if tag.get("_type") != "tag" or "end" not in tag:
            continue
        path = tag["path"]
        if path not in lines:
            lines[path] = (ROOT / path).read_text(errors="replace").splitlines()
        body = "\n".join(lines[path][tag["line"] - 1:tag["end"]])
        name = tag["name"]
        if name in ("OPT_GEN_FLAT", "OPT_GEN_SSA", "OPT_GEN_PHI"):  # one generator per macro use: OPT_GEN_FLAT(name, OP) { ... }
            m = re.match(r"\s*OPT_GEN_(?:FLAT|SSA|PHI)\s*\(\s*(\w+)", lines[path][tag["line"] - 1])
            name = m[1] if m else name
        rec = found.setdefault((path, name), {"path": path, "name": name, "family": family(path),
                                                     "line": tag["line"], "loc": 0, "body": ""})
        rec["loc"] += tag["end"] - tag["line"] + 1
        rec["body"] += body
    for rec in found.values():
        body = normalise(rec["body"])
        rec["hash"] = hashlib.sha256(body.encode()).hexdigest()[:10]
        kinds = []
        if REWRITES.search(rec["body"]):
            kinds.append("rewrites")
        if REPORTS.search(rec["body"]):
            kinds.append("reports")
        rec["kind"] = "+".join(kinds) or "fact"
        score = rec["loc"] / 20 + len(HARD.findall(rec["body"])) / 4 + (6 if "rewrites" in kinds else 0)
        rec["score"] = score
        rec["risk"] = "high" if score >= 20 else "mid" if score >= 8 else "low"
        del rec["body"]
    return found


def cards():
    """[(card file, source path, function, fields, text)]"""
    res = []
    for f in sorted((REVIEW / "cards").rglob("*.md")):
        src = str(f.relative_to(REVIEW / "cards"))[:-3]
        for part in re.split(r"^## ", f.read_text(), flags=re.M)[1:]:
            name = part.split("\n", 1)[0].strip().strip("`")
            fields = dict(re.findall(r"^- (\w+): *(.*)$", part, flags=re.M))
            res.append((str(f.relative_to(ROOT)), src, name, fields, part))
    return res


def state(funcs, problems=None):
    """Fill `status` of every function from its card."""
    for rec in funcs.values():
        rec["status"] = "todo"
        rec["card"] = None
        rec["reports"] = []
    for where, src, name, fields, text in cards():
        rec = funcs.get((src, name))
        status = fields.get("status", "")
        bad = None
        reports = [r for r in re.split(r"[,\s]+", fields.get("report", "")) if r and r != "none"]
        gone = [r for r in reports if not (BUGS / r).is_file()]
        if rec is None:
            bad = "no such function in " + src
        elif status not in STATUSES:
            bad = "status must be one of " + ", ".join(STATUSES)
        elif any("/" in r or not r.endswith(".md") for r in reports):
            bad = "`- report:` takes file names of docs/bugs, or none"
        elif re.search(r"^\*\*(Counterexample|Verdict)", text, flags=re.M):
            bad = "the program and its output belong in a report in docs/bugs, not in the card"
        elif not fields.get("by"):
            bad = "no `- by:` line"
        elif status in ("ok", "proved") and not fields.get("reviewed"):
            bad = status + " needs a `- reviewed:` line (who checked the card)"
        elif status in ("ok", "proved") and reports:
            bad = status + " with an open report"
        else:
            rec["card"] = where
            rec["status"] = status
            rec["reports"] = [r for r in reports if r not in gone]
            if gone:
                rec["status"] = "STALE"
                bad = "stale: %s is closed; review the fix, then drop it from `- report:`" % ", ".join(gone)
            if fields.get("hash") != rec["hash"]:
                rec["status"] = "STALE"
                bad = "stale: the card is for %s, the body is %s now" % (fields.get("hash"), rec["hash"])
        if bad and problems is not None:
            problems.append("%s: %s: %s" % (where, name, bad))


def write_tables(funcs):
    out = REVIEW / "functions"
    out.mkdir(parents=True, exist_ok=True)
    note = "Generated by `scripts/review_list.py`; do not edit.\n\n"
    index = ["# Functions to review\n", note,
             "| family | what | functions | lines | high | mid | low | todo | draft | ok | proved | stale | open bug |",
             "|---|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|"]
    keep = {"README.md"}
    total = None
    for fam, what, _ in FAMILIES:
        recs = [r for r in funcs.values() if r["family"] == fam]
        if not recs:
            continue
        keep.add(fam + ".md")
        row = [len(recs), sum(r["loc"] for r in recs)]
        row += [sum(r["risk"] == k for r in recs) for k in ("high", "mid", "low")]
        row += [sum(r["status"] == k for r in recs) for k in STATUSES + ("STALE",)]
        row.append(sum(bool(r["reports"]) for r in recs))
        total = row if total is None else [a + b for a, b in zip(total, row)]
        index.append("| [%s](%s.md) | %s | %s |" % (fam, fam, what, " | ".join(map(str, row))))
        text = ["# %s: %s\n" % (fam, what), note]
        for path in sorted({r["path"] for r in recs}):
            text += ["## [%s](../../../%s)\n" % (path, path), "| function | kind | lines | risk | hash | status | open bug |",
                     "|---|---|--:|---|---|---|---|"]
            for r in sorted((r for r in recs if r["path"] == path), key=lambda r: r["line"]):
                st = r["status"]
                if r["card"]:
                    st = "[%s](../cards/%s.md)" % (st, r["path"])
                bugs = " ".join("[%s](../../bugs/%s)" % (b[:-3], b) for b in r["reports"])
                text.append("| `%s` | %s | %d | %s | %s | %s | %s |" %
                            (r["name"], r["kind"], r["loc"], r["risk"], r["hash"], st, bugs))
            text.append("")
        (out / (fam + ".md")).write_text("\n".join(text))
    index.append("| all | | %s |" % " | ".join(map(str, total)))
    (out / "README.md").write_text("\n".join(index) + "\n")
    for f in out.glob("*.md"):
        if f.name not in keep:
            f.unlink()
    return total


CARD = """## `%(name)s`

- hash: %(hash)s
- status: draft
- report: none
- by:
- kind: %(kind)s

**Says.**  One sentence: what it returns or rewrites.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or
NOTHING.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

**Open.**  What was not looked at or is not clear; or nothing.
"""


SECTION = re.compile(r"(^## `?(?P<name>[^\n`]+)`?\n.*?)(?=^## |\Z)", re.M | re.S)


def fix_statuses():
    """`- status: X` where X isn't todo/draft/ok/proved (a typo or a word some card-writer invented, e.g.
    "verified") breaks --check; there's no good guess at todo/ok/proved from a stray word, but draft is always
    safe (no `- reviewed:` line needed, no conflict with an open report) -- returns what it changed"""
    changed = []
    for f in sorted((REVIEW / "cards").rglob("*.md")):
        text = f.read_text()
        def fix_section(m):
            sec, status = m.group(1), re.search(r"^- status: *(.*)$", m.group(1), flags=re.M)
            if status and status.group(1).strip() not in STATUSES:
                changed.append("%s: %s: status %r -> draft" % (f.relative_to(ROOT), m.group("name").strip(), status.group(1).strip()))
                sec = re.sub(r"^- status: *.*$", "- status: draft", sec, count=1, flags=re.M)
            return sec
        new_text = SECTION.sub(fix_section, text)
        if new_text != text:
            f.write_text(new_text)
    return changed


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--fix", action="store_true", help="normalise an invalid `- status:` value to draft, then --check")
    ap.add_argument("--next", nargs="?", const=10, type=int)
    ap.add_argument("--family")
    ap.add_argument("--max-lines", type=int, default=250, help="--next: leave out longer functions (default 250)")
    ap.add_argument("--low", action="store_true", help="--next: low risk too")
    ap.add_argument("--card")
    args = ap.parse_args()
    if args.fix:
        fixed = fix_statuses()
        print("\n".join(fixed) if fixed else "no invalid status to fix")
        if not args.check:
            return
    funcs = functions()
    problems = []
    state(funcs, problems)
    if args.card:
        path, _, name = args.card.partition(":")
        rec = funcs.get((path, name))
        if not rec:
            sys.exit("no function %s in %s" % (name, path))
        print(CARD % rec, end="")
    elif args.next:
        todo = [r for r in funcs.values() if r["status"] in ("todo", "STALE") and
                args.family in (None, r["family"]) and r["loc"] <= args.max_lines and
                (args.low or r["risk"] != "low" or r["status"] == "STALE")]
        for r in sorted(todo, key=lambda r: -r["score"])[:args.next]:
            print("%-5s %-6s %5d  %s:%d %s" % (r["status"], r["risk"], r["loc"], r["path"], r["line"], r["name"]))
    elif args.check:
        print("\n".join(problems) if problems else "%d functions, every card fits" % len(funcs))
        sys.exit(bool(problems))
    else:
        total = write_tables(funcs)
        print("%d functions, %d lines" % (total[0], total[1]))
        for p in problems:
            print(p, file=sys.stderr)


if __name__ == "__main__":
    main()
