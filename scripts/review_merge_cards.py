#!/usr/bin/env python3
"""review_merge_cards.py BYLINE DIR...: append DIR/card.md (a review pack's card, after Opus re-judged it) to
docs/review/cards/<path>.md of the shared tree (TCC_REVIEW_ROOT, default ~/repos/yasos.zig/libs/tinycc); <path> is
the source file named on the first line of DIR/code.md.  Every `- by:` line of the card becomes BYLINE (e.g.
"GLM-5.4, 2026-12-06").  A function that already has a section there stops the merge (assert): a card is written
once; a re-review replaces the old section by hand.  The process around it: docs/review/cloud.md."""
import os, sys, re, pathlib
ROOT = pathlib.Path(os.environ.get("TCC_REVIEW_ROOT") or pathlib.Path.home() / "repos/yasos.zig/libs/tinycc"); C = ROOT / "docs/review/cards"
by = sys.argv[1]
for d in map(pathlib.Path, sys.argv[2:]):
    path = re.match(r"# \S+ in (\S+)", (d / "code.md").read_text().splitlines()[0])[1]
    card = (d / "card.md").read_text().rstrip() + "\n"
    card = re.sub(r"^- by:.*$", "- by: " + by, card, flags=re.M)   # every section of a group card
    f = C / (path + ".md"); f.parent.mkdir(parents=True, exist_ok=True)
    old = f.read_text() if f.exists() else "# %s\n" % path
    card = re.sub(r"\A# .*\n+", "", card)   # a group card may start with the file heading
    names = re.findall(r"^## `(\w+)`", card, flags=re.M); name = ", ".join(names)
    for n in names: assert "## `%s`" % n not in old, (f, n)
    f.write_text(old.rstrip() + "\n\n" + card)
    print("merged", name, "->", f.relative_to(ROOT))
