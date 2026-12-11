#!/usr/bin/env python3
"""review_bugtags.py [--show REPORT.md] [--match PASS|FUNC|FILE ...]: tags of the open docs/bugs reports.

USER 2026-12-07 ("musimy naprawić tak prompt, żeby przejrzał faktycznie zgłoszone raporty, może one powinny być jakoś
tagowane i żeby mały model najpierw sprawdzał tagi"): the duplicate check used to grep the open reports for words and
hand Flash-Next the first 70 lines of eight of them, so a "Second way" section further down was never seen.  Now:

1. tags (a tool): every open report gets {passes, files, funcs, title, missing}: the pass names it gives (ssa:/flat:/
   gen:/ra:... and TCC_DISABLE_PASS), the source files and the tinycc C functions it names outside its reproducer, the
   title and its "Missing condition" sentence.  Cached in ~/.cache/tinycc-review/bugtags.json by file mtime.
2. candidates (a tool): the reports whose tags meet the hit's facts (the pass that fixes the program, the functions
   that implement it, the reviewed functions).
3. the duplicate check (bugdesk_reports.dedup) gives Qwen4-35B, the coder still loaded, the candidates WHOLE.
   USER 2026-12-07: Qwen4-35B decides, not Flash-Next (slower) nor a 4B screen (8 GB of RAM beside Strata, and without
   thinking it called every candidate the same bug)."""
import glob, json, os, re, subprocess, sys

H = os.path.expanduser("~")
TREE = os.environ.get("TCC_REVIEW_ROOT") or H + "/repos/yasos.zig/libs/tinycc"
WORK = os.environ.get("TCC_REVIEW_DIR") or H + "/.cache/tinycc-review"
CACHE = WORK + "/bugtags.json"

PASS_RE = re.compile(r"\b((?:ssa|flat|ra|gen|sra|ipa|post|mach|abi|asm|cg):[a-z][a-z0-9_]+(?::[a-z][a-z0-9_]+)?)")
FILE_RE = re.compile(r"\b((?:source|lib|include)/[\w/.-]+\.[ch]|[\w-]+\.c)\b")
ID_RE = re.compile(r"`([A-Za-z_]\w{3,})\s*(?:\([^`]*\))?`|\b([a-z_][a-z0-9_]*_[a-z0-9_]+)\s*\(")
# sections that hold the user's program, not tinycc code: their identifiers are not tags
PROGRAM_SECTIONS = re.compile(r"^## (Reproducer|Reproducers|Program|Full program|Whole program|Repro|Regression lock|"
                              r"Registered test)\b", re.I)


def tree_funcs():
    """names of the functions defined in TREE/source (a definition starts at column 0)"""
    out = subprocess.run(["grep", "-rhoE", r"^[A-Za-z_][A-Za-z0-9_ \*]*\b[A-Za-z_][A-Za-z0-9_]*\s*\(", TREE + "/source",
                          "--include=*.c", "--include=*.h"], capture_output=True, text=True).stdout
    names = set()
    for l in out.splitlines():
        m = re.search(r"(\w+)\s*\($", l)
        if m and m[1] not in ("if", "while", "for", "switch", "return", "sizeof"): names.add(m[1])
    return names


def pass_segments():
    """every ':'-separated part of the tree's pass names (tcc_ir_opt_pass_disabled checks, the pipeline table): a
    report's "ssa:attribute" (a pass it disabled without effect, or a slip) is a tag only if such a pass exists"""
    g = subprocess.run(["grep", "-rhoE", 'tcc_ir_opt_pass_disabled[(]"[^"]+"[)]', TREE + "/source"],
                       capture_output=True, text=True).stdout
    t = subprocess.run(["grep", "-rhoE", r'\bPASS[A-Z_]*\("[^"]+"', TREE + "/source/opt/engine"],
                       capture_output=True, text=True).stdout
    return {seg for n in re.findall(r'"([^"]+)"', g + t) for seg in n.split(":")}


def is_open(text):
    return bool(re.search(r"\*\*Status:\*\*\s*open", text[:800]))


def tags_of(text, funcs, segs):
    keep, prog = [], False
    for l in text.splitlines():
        if l.startswith("## "): prog = bool(PROGRAM_SECTIONS.match(l))
        if not prog: keep.append(l)
    body = "\n".join(keep)
    passes = {p for p in set(PASS_RE.findall(text)) | set(re.findall(r"TCC_DISABLE_PASS=([\w:]+)", text))
              if p.split(":")[1 if ":" in p else 0] in segs}
    files = set(FILE_RE.findall(body))
    ids = {a or b for a, b in ID_RE.findall(body)}
    title = (re.search(r"^# (.+)", text, re.M) or [None, ""])[1]
    m = re.search(r"(?:\*\*Missing condition:\*\*|^## The condition that is missing\s*\n+)\s*(.+)", text, re.M)
    return {"passes": sorted(passes), "files": sorted({os.path.basename(f) for f in files} | files),
            "funcs": sorted(i for i in ids if i in funcs and not i.startswith("__")), "title": title.strip("` "),
            "missing": m[1].strip()[:400] if m else ""}


def index(log=lambda *a: None):
    """{report basename: tags} of the open reports, rebuilt for the files that changed"""
    try: c = json.load(open(CACHE))
    except (OSError, ValueError): c = {}
    funcs, out, dirty = None, {}, False
    for f in sorted(glob.glob(TREE + "/docs/bugs/*.md")):
        b = os.path.basename(f)
        if b == "README.md": continue
        mt = os.stat(f).st_mtime
        if b in c and c[b]["mtime"] == mt:
            if c[b]["open"]: out[b] = c[b]["tags"]
            continue
        text = open(f, errors="replace").read()
        if funcs is None: funcs, segs = tree_funcs(), pass_segments()
        c[b] = {"mtime": mt, "open": is_open(text), "tags": tags_of(text, funcs, segs) if is_open(text) else None}
        dirty = True
        if c[b]["open"]: out[b] = c[b]["tags"]
    for b in [b for b in c if not os.path.exists(TREE + "/docs/bugs/" + b)]: del c[b]; dirty = True
    if dirty:
        os.makedirs(WORK, exist_ok=True)
        json.dump(c, open(CACHE + ".tmp", "w")); os.replace(CACHE + ".tmp", CACHE)
        log("bugtags: %d open reports tagged (%s)" % (len(out), CACHE))
    return out


def candidates(passes=(), funcs=(), files=(), pack_funcs=(), k=12, skip=()):
    """[(basename, score, [tags that met])]: a pass the report gives 6, a C function that implements the pass 4, a
    reviewed function 3, a file 1; a report with only a file in common is not a candidate, and a function or file that
    16 or more reports name counts for nothing"""
    want = [(p, 6, "passes") for p in passes] + [(p.split(":", 1)[-1], 0, "bare") for p in passes]
    want += [(f, 4, "funcs") for f in funcs if f] + [(f, 3, "funcs") for f in pack_funcs if f]
    want += [(os.path.basename(f), 1, "files") for f in files if f]
    ix, out = index(), []
    df = {}   # how many reports carry a tag: one that 16 or more carry tells nothing
    for t in ix.values():
        for kind in ("funcs", "files"):
            for x in t[kind]: df[(kind, x)] = df.get((kind, x), 0) + 1
    want = [x for x in want if x[2] in ("passes", "bare") or df.get((x[2], x[0]), 0) < 16]
    for b, t in ix.items():
        if b in skip: continue
        met, score = [], 0
        for name, w, kind in want:
            if kind == "bare":   # "licm" in a report that writes the pass without its prefix
                if any(p.split(":", 1)[-1] == name for p in t["passes"]): continue
                if name in t["funcs"] or re.search(r"\b%s\b" % re.escape(name), t["title"]): met.append(name); score += 4
            elif name in t[kind] and name not in met: met.append(name); score += w
        if score > 1: out.append((b, score, met))
    return sorted(out, key=lambda x: (-x[1], x[0]))[:k]


if __name__ == "__main__":
    ix = index(print)
    if "--show" in sys.argv: print(json.dumps(ix[os.path.basename(sys.argv[sys.argv.index("--show") + 1])], indent=1))
    if "--match" in sys.argv:
        a = sys.argv[sys.argv.index("--match") + 1:]
        for c in candidates(passes=[x for x in a if ":" in x], funcs=[x for x in a if ":" not in x and "." not in x],
                            files=[x for x in a if x.endswith(".c")]):
            print(c)
