"""-Wlifetime: a use after a `drop` call says "freed" whether or not the call was
inlined.  In an inlined body the argument is bound to the parameter by a copy,
which said "moved".
"""

import re
import subprocess
from pathlib import Path

import pytest

TCC = Path(__file__).parents[2] / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

SOURCE = """\
#pragma yasc
void *owned malloc(unsigned n);
void free(drop void *?owned p);
int g(void);
static inline void drop_it(drop int *owned p) { free(p); }
static inline void drop_deep(drop int *owned p) { drop_it(p); }
static inline void keep_it(int *owned p) { *p = 2; free(p); }
int use(void) {
  int *owned p = malloc(4);
  drop_it(p);
  return *p;
}
void twice(void) {
  int *owned p = malloc(4);
  drop_it(p);
  drop_it(p);
}
int maybe(int c) {
  int *owned p = malloc(4);
  if (c)
    drop_it(p);
  *p = 1;
  free(p);
  return 0;
}
int deep(void) {
  int *owned p = malloc(4);
  drop_deep(p);
  return *p;
}
int moved(void) {
  int *owned p = malloc(4);
  keep_it(move(p));
  drop_it(p);
  return 0;
}
"""

WANT = [
    (11, "'p' is used after it was freed"),
    (16, "'p' is freed twice"),
    (22, "'p' may be used after it was freed"),
    (29, "'p' is used after it was freed"),
    (34, "'p' is used after it was moved"),
]


@pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])
def test_a_drop_call_frees_at_every_level(tmp_path, level):
    src = tmp_path / "t.yc"
    src.write_text(SOURCE)
    proc = subprocess.run([str(TCC), "-Wno-missing-prototypes", "-ccompat", "-Wlifetime", level, "-c", str(src), "-o",
                           str(tmp_path / "t.o")], capture_output=True, text=True)
    got = [(int(n), m) for n, m in re.findall(r":(\d+): error: (.*)", proc.stderr)]
    assert got == WANT, proc.stderr
