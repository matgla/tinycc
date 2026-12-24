"""The checker's record of a variable must not depend on what the heap held.

tcc_ir_lt_add_var grew the table with tcc_realloc and left one field
(yread_arg: the argument of an inlined call the variable is read through)
unset, so a variable passed to an inlined `out` parameter was reported as read
before it had a value whenever the memory was recycled (libc pwd.yc, grp.yc).
glibc's perturb fills fresh memory, which makes the defect repeatable.
"""

import os
import subprocess
from pathlib import Path

import pytest

TCC = Path(__file__).parent.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
#pragma yasc
struct S { int x; int y; };
static inline int sum(struct S *s) { return s->x + s->y; }
static inline int fill(out struct S *s, int n) {
  *s = (struct S){.x = n, .y = n + 1};
  return n;
}
"""

FILLED = PRELUDE + """\
int filled(int n);
int filled(int n) {
  struct S b = undefined;
  int r = fill(&b, n);
  return r + b.y;
}
"""

# the real defect the check is there for still has to be reported
UNSET = PRELUDE + """\
int unset(void);
int unset(void) {
  struct S b = undefined;
  return sum(&b);
}
"""


def compile_dirty(tmp_path, src, opt):
    path = tmp_path / "t.yc"
    path.write_text(src)
    env = dict(os.environ, GLIBC_TUNABLES="glibc.malloc.tcache_count=0:glibc.malloc.perturb=85")
    return subprocess.run([str(TCC), opt, "-c", str(path), "-o", str(tmp_path / "t.o")],
                          capture_output=True, text=True, env=env, timeout=60)


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_out_argument_is_not_a_read(tmp_path, opt):
    r = compile_dirty(tmp_path, FILLED, opt)
    assert r.returncode == 0, r.stderr
    assert "no value yet" not in r.stderr


@pytest.mark.parametrize("opt", ["-O1", "-O2", "-Os"])
def test_read_of_an_unset_variable_is_reported(tmp_path, opt):
    r = compile_dirty(tmp_path, UNSET, opt)
    assert r.returncode != 0 and "'b'" in r.stderr, r.stderr
