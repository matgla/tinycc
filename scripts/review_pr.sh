#!/usr/bin/env bash
# Review a matgla/tinycc pull request with a local model (Glimmer by default).
# A thin wrapper over llmutils' tools/review-pr.py: it uses this checkout as the
# clone and writes --bugs reports into this tree's docs/bugs.
#
#   scripts/review_pr.sh 26                       # review, print, save JSON
#   scripts/review_pr.sh 26 --router http://127.0.0.1:8096/v1   # share the bench's Glimmer
#   scripts/review_pr.sh 26 --bugs                # also file docs/bugs/*.md
#   scripts/review_pr.sh --load ~/.cache/llmutils/review/matgla-tinycc/pr26-*.json --bugs
#
# Every other option: scripts/review_pr.sh --help.  llmutils comes from
# $LLMUTILS_DIR, or else the scripts/llmutils submodule, fetched on first use.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ -n "${LLMUTILS_DIR:-}" ]; then
    llmutils="$LLMUTILS_DIR"
else
    # the submodule is `update = none` (a private repo CI must not clone):
    # fetched here, on first use, and only here
    llmutils="$root/scripts/llmutils"
    if [ ! -f "$llmutils/tools/review-pr.py" ]; then
        echo "LLMUTILS_DIR is not set: fetching the scripts/llmutils submodule" >&2
        git -C "$root" submodule update --init --checkout scripts/llmutils
    fi
fi
tool="$llmutils/tools/review-pr.py"
[ -f "$tool" ] || { echo "no $tool" >&2; exit 2; }
# the venv when llmutils has one (Pygments colours); the tool itself is the standard library
python="$llmutils/venv/bin/python"
[ -x "$python" ] || python=python3

cd "$root"
exec "$python" "$tool" -R matgla/tinycc --clone "$root" "$@"
