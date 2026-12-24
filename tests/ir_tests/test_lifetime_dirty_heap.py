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


# the inlined `p` is set from a temporary; the scan for plain copies of an out
# parameter looked the temporary up in a table not filled yet (generation
# 0 == 0), and a zero there meant variable 0: `p` was taken for a copy of `z`
# (libc time/zone.yc)
NOT_A_COPY = """\
#pragma yasc
struct zi { long off; int isdst; };
const unsigned char *types;
static inline unsigned be16(unsigned char *p) { return cast<as(unsigned)>(p[0]) << 8 | p[1]; }
void ztype(out struct zi *z, unsigned long type);
void ztype(out struct zi *z, unsigned long type) {
  z->off = cast<bits(int)>(be16(types + type * 6));
  z->isdst = 0;
}
"""


def compile_dirty(tmp_path, src, opt, perturb=85):
    path = tmp_path / "t.yc"
    path.write_text(src)
    env = dict(os.environ, GLIBC_TUNABLES="glibc.malloc.tcache_count=0:glibc.malloc.perturb=%d" % perturb)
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


@pytest.mark.parametrize("opt", ["-O0", "-O1", "-O2", "-Os"])
def test_pointer_from_a_temporary_is_no_copy_of_the_out_parameter(tmp_path, opt):
    r = compile_dirty(tmp_path, NOT_A_COPY, opt, perturb=255)  # fresh memory reads as 0
    assert r.returncode == 0, r.stderr
