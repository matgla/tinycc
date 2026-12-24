"""-Wlifetime: a global owned pointer (and a global struct's owned member).

Followed for ownership like an inout parameter's member (its nullness is
not followed, as no other global's is): valid on entry, so freeing it
twice, using it after a move and assigning it while it still owns memory are
said; a call that is not libc's may change it (nothing is known after it);
left moved or freed when the function returns, the global still holds a
dangling pointer for the next function: give it a new value."""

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
#include <unistd.h>
typedef struct { char *?owned f; int k; } S;
char *?owned gv;
char *owned gn;
int ?owned(close) gfd = -1;
S g;
void opaque(void);
"""

CLEAN = {
    "moved_out_and_reset": "char *?owned f(void) { char *?owned v = move(gv); gv = nullptr; return v; }",
    "freed_and_replaced": "void f(void) { free(gv); gv = malloc(3); }",
    "freed_and_reset": "void f(void) { free(gv); gv = nullptr; }",
    "tested_free": "void f(void) { if (gv) free(gv); gv = nullptr; }",
    "not_maybe_replaced": "void f(char *owned n) { free(gn); gn = move(n); }",
    "member_freed_and_reset": "void f(void) { free(g.f); g.f = nullptr; }",
    "closed_and_reset": "void f(void) { @discard(close(gfd)); gfd = -1; }",
    # a call that is not libc's may give it a new value
    "call_after_free": "void f(void) { free(gv); opaque(); }",
    # its nullness is not followed, as no other global's is (mntent.yc)
    "lazily_allocated": """void helper(char *p);
int f(void)
{
  if (gv == nullptr && (gv = malloc(64)) == nullptr)
    return 0;
  for (int i = 0; i < 2; i++)
    helper(gv);
  return 1;
}""",
    "address_handed_on": "void fill(inout char *?owned(free) *pp);\nvoid f(void) { fill(&gv); }",
}

BAD = {
    "freed_twice": ("void f(void) { free(gv); free(gv); gv = nullptr; }", "'gv' is freed twice"),
    "replaced": ("void f(void) { gv = malloc(3); }", "'gv' leaks: it still owns memory when it is assigned again"),
    "used_after_move": ("void f(void) { char *?owned v = move(gv); free(gv); gv = move(v); }",
                        "'gv' is used after it was moved"),
    "left_freed": ("void f(void) { free(gv); }",
                   "'gv' is freed when 'f' returns: the global still holds it -- give it a new value or null"),
    "left_moved": ("char *?owned f(void) { return move(gv); }",
                   "'gv' is moved when 'f' returns: the global still holds it -- give it a new value or null"),
    # (said on the path where c is set: freed there)
    "freed_on_one_path": ("void f(int c) { if (c) free(gv); }",
                          "'gv' is freed when 'f' returns: the global still holds it"),
    "not_maybe_left_freed": ("void f(void) { free(gn); }",
                             "'gn' is freed when 'f' returns: the global still holds it -- give it a new value"),
    "member_left_freed": ("void f(void) { free(g.f); }",
                          "'g.f' is freed when 'f' returns: the global still holds it -- give it a new value or null"),
    "handle_left_closed": ("void f(void) { @discard(close(gfd)); }",
                           "'gfd' is released when 'f' returns: the global still holds it"),
}


def _diags(tmp_path, src, opt):
    path = tmp_path / "t.yc"
    path.write_text(PRELUDE + src + "\n")
    proc = subprocess.run([str(TCC), *LIBC, "-Wno-missing-prototypes", "-c", "-fmax-errors=0", opt, str(path), "-o",
                           str(tmp_path / "t.o")], capture_output=True, text=True)
    return [line for line in proc.stderr.splitlines() if ": warning: " in line or ": error: " in line]


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
@pytest.mark.parametrize("name", sorted(CLEAN))
def test_clean(tmp_path, name, opt):
    assert _diags(tmp_path, CLEAN[name], opt) == []


@pytest.mark.parametrize("opt", ["-O0", "-O2"])
@pytest.mark.parametrize("name", sorted(BAD))
def test_reported(tmp_path, name, opt):
    src, want = BAD[name]
    got = _diags(tmp_path, src, opt)
    assert len(got) == 1 and want in got[0], got
