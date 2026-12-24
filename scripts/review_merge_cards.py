#!/usr/bin/env python3
"""review_merge_cards.py BYLINE DIR...: append DIR/card.md (a review pack's card, after Opus re-judged it) to
docs/review/cards/<path>.md of the shared tree (TCC_REVIEW_ROOT, default ~/repos/yasos.zig/libs/tinycc); <path> is
the source file named on the first line of DIR/code.md.  Every `- by:` line of the card becomes BYLINE (e.g.
"GLM-5.4, 2026-12-06").  A function that already has a section there stops the merge (assert): a card is written
once; a re-review replaces the old section by hand.  The process around it: docs/review/cloud.md."""
import os, sys, re, pathlib
import os as _os, sys as _sys; _sys.path.insert(0, _os.path.dirname(_os.path.realpath(__file__))); import bugdesk_config as CFG
ROOT = pathlib.Path(CFG.TREE); C = ROOT / "docs/review/cards"
by = sys.argv[1]
for d in map(pathlib.Path, sys.argv[2:]):
    first = re.match(r"# \S+ in (\S+)", (d / "code.md").read_text().splitlines()[0])[1]
    # a pack of several files (review_pack.py group --cross): DIR/functions says which file each function is in
    where = {}
    if (d / "functions").exists():
        for path, name in (l.split()[:2] for l in (d / "functions").read_text().splitlines() if l.strip()):
            assert where.setdefault(name, path) == path, (d, name, "is in two files of the pack")
    card = (d / "card.md").read_text().rstrip() + "\n"
    card = re.sub(r"^- by:.*$", "- by: " + by, card, flags=re.M)   # every section of a group card
    card = re.sub(r"\A# .*\n+", "", card)   # a group card may start with the file heading
    by_file = {}
    for sec in re.split(r"(?=^## `)", card, flags=re.M):
        m = re.match(r"## `(\w+)`", sec)
        if m: by_file.setdefault(where.get(m[1], first), []).append((m[1], sec.rstrip() + "\n"))
    merged = []
    for path, secs in by_file.items():   # every file is checked before any is written
        f = C / (path + ".md")
        old = f.read_text() if f.exists() else "# %s\n" % path
        for n, _ in secs: assert "## `%s`" % n not in old, (f, n)
        merged.append((f, old.rstrip() + "\n\n" + "\n".join(s for _, s in secs), ", ".join(n for n, _ in secs)))
    for f, text, names in merged:
        f.parent.mkdir(parents=True, exist_ok=True); f.write_text(text)
        print("merged", names, "->", f.relative_to(ROOT))
