"""-Wlifetime: `o = c ? move(p->a) : move(*q)` moves in each arm.

The arms meet in a temp defined in two blocks; what it copies differs per
arm, so the owned variable given the join copies nothing known: each arm
moves its own member where it is.  A test of o then tells about the member
moved on the way: null, it owned nothing (the unlink idiom returns early
when there is nothing to unlink)."""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"
# the libc contracts, not the compiler's system libc (yasc_libc/stdlib.h)
LIBC = ("-isystem", str(CURRENT_DIR / "yasc_libc"))

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
#include <stdlib.h>
typedef struct N { struct N *?owned next; } N;
typedef struct { char *?owned a; char *?owned b; } P;
void n_free(N *owned n);
@discard int use(char *?p);
"""

CLEAN = {
    "unlink": """void f(inout N *?owned *list, inout N *?prev)
{
  N *?owned removed = prev != nullptr ? move(prev->next) : move(*list);
  if (removed == nullptr)
    return;
  if (prev != nullptr)
    prev->next = move(removed->next);
  else
    *list = move(removed->next);
  n_free(move(removed));
}""",
    "both_restored": """void f(inout P *p, int c)
{
  char *?owned o = c ? move(p->a) : move(p->b);
  if (c)
    p->a = nullptr;
  else
    p->b = nullptr;
  free(o);
}""",
}

BAD = {
    "used_after_arm_move": ("""void f(inout P *p, int c)
{
  char *?owned o = c ? move(p->a) : move(p->b);
  use(p->a);
  if (c)
    p->a = nullptr;
  else
    p->b = nullptr;
  free(o);
}""", "'p->a' may be used after it was moved"),
    "arm_left_moved": ("""void f(inout P *p, int c)
{
  char *?owned o = c ? move(p->a) : move(p->b);
  if (!c)
    p->b = nullptr;
  free(o);
}""", "'p->a' may be moved when 'f' returns"),
}


def _diags(tmp_path, src, opt):
    path = tmp_path / "t.yc"
    path.write_text(PRELUDE + src + "\n")
    proc = subprocess.run([str(TCC), *LIBC, "-Wno-missing-prototypes", "-c", "-fmax-errors=0", opt, str(path), "-o",
                           str(tmp_path / "t.o")], capture_output=True, text=True)
    return [line for line in proc.stderr.splitlines() if ": warning: " in line or ": error: " in line]


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2"])
@pytest.mark.parametrize("name", sorted(CLEAN))
def test_clean(tmp_path, name, opt):
    assert _diags(tmp_path, CLEAN[name], opt) == []


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2"])
@pytest.mark.parametrize("name", sorted(BAD))
def test_reported(tmp_path, name, opt):
    src, want = BAD[name]
    got = _diags(tmp_path, src, opt)
    assert len(got) == 1 and want in got[0], got
