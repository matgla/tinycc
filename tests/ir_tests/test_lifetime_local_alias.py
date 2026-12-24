"""-Wlifetime: a local struct reached through a pointer variable (`p = &b`) is
followed as the local, or said not to be.  It was dropped with nothing said.
"""

import re
import subprocess
from pathlib import Path

import pytest

TCC = Path(__file__).parents[2] / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
#pragma yasc
void *?owned malloc(unsigned long n);
void free(drop void *?owned p);
struct box { char *?owned buf; int n; };
struct box *borrows(b) id(struct box *b);
int *borrows(b) count(struct box *b);
int peek(struct box *b);
int fill(out struct box *b);
static int open_it(out struct box *b);
static int open_it(out struct box *b)
{
  return fill(b);
}
int f(int c);
int f(int c)
{
  struct box b = undefined;
  struct box d = undefined;
  b.n = c;
  d.n = c;
  d.buf = nullptr;
  b.buf = malloc(4);
"""
UNFOLLOWED = "'%s' is reached in a way the lifetime check does not follow: what it owns is not checked"
LEAKS = "'b.buf' leaks: it still owns memory at return"
AGAIN = "'%s' leaks: it still owns memory when it is assigned again"

REPORTED = {
    "leak": ("  struct box *p = &b;\n  p->n = 1;\n  return p->n;\n", [LEAKS]),
    "leak_passed_on": ("  struct box *p = &b;\n  return peek(p);\n", [LEAKS]),
    "overwritten": ("  char *?owned *q = &b.buf;\n  *q = nullptr;\n  return c;\n", [AGAIN % "*q"]),
    "returned_by_a_call": ("  struct box *p = id(&b);\n  free(b.buf);\n  return p->buf ? 1 : 0;\n", [UNFOLLOWED % "b"]),
    "assigned_twice": ("  struct box *p = &b;\n  if (c)\n    p = &d;\n  p->n = 1;\n  return c;\n",
                       [UNFOLLOWED % "b", UNFOLLOWED % "d"]),
}

CLEAN = {
    "freed": "  struct box *p = &b;\n  p->n = 1;\n  free(b.buf);\n  return p->n;\n",
    "freed_through": "  struct box *p = &b;\n  p->n = 1;\n  free(move(p->buf));\n  p->buf = nullptr;\n  return p->n;\n",
    "passed_on": "  struct box *p = &b;\n  int r = peek(p);\n  free(b.buf);\n  return r;\n",
    "inlined_out": "  struct box e = undefined;\n  int r = open_it(&e);\n  free(b.buf);\n  free(e.buf);\n  return r;\n",
    "other_result": "  int *p = count(&b);\n  int r = *p;\n  free(b.buf);\n  return r;\n",
}

levels = pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])


def _errors(tmp_path, body, level):
    src = tmp_path / "t.c"
    src.write_text(PRELUDE + body + "}\n")
    proc = subprocess.run([str(TCC), "-Wlifetime", "-fmax-errors=0", level, "-c", str(src), "-o", str(tmp_path / "t.o")],
                          capture_output=True, text=True)
    return re.findall(r": error: (.*)", proc.stderr)


@levels
@pytest.mark.parametrize("name", sorted(REPORTED))
def test_reported(tmp_path, name, level):
    body, want = REPORTED[name]
    assert _errors(tmp_path, body, level) == want


@levels
@pytest.mark.parametrize("name", sorted(CLEAN))
def test_clean(tmp_path, name, level):
    assert _errors(tmp_path, CLEAN[name], level) == []
