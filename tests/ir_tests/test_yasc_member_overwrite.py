"""-Wlifetime: an owned member reached through a pointer or a global, assigned
again before what it held was released, leaks.

On entry an `inout` parameter's target, a global's members (and a struct an
alias points at) may own memory: `p->f = x` without freeing p->f first loses
it.  An `out` target, and a struct just allocated (an owned pointer given a
call's result), hold garbage: assigning their members initializes them.  A
call that may write the member (it is given the struct, or the global is
not known to stay) may have released it: after it, nothing is said."""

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
#include <string.h>
typedef struct { char *?owned f; int k; } S;
void s_free(inout S *p);
void opaque(void);
S g;
typedef struct { S stack[8]; int size; } Stack;
"""

CLEAN = {
    "out_target": "void f(out S *p) { p->f = malloc(4); p->k = 0; }",
    "maybe_out_target": "void f(?out S *p, int c) { if (c) { p->f = malloc(4); p->k = 0; } }",
    "fresh_malloc": """S *?owned f(void)
{
  S *?owned p = malloc(sizeof *p);
  if (!p)
    return nullptr;
  p->f = malloc(4);
  p->k = 1;
  return p;
}""",
    "fresh_calloc_memset": """S *?owned f(void)
{
  S *?owned p = calloc(1, sizeof *p);
  if (!p)
    return nullptr;
  @discard(memset(p, 0, sizeof *p));
  p->f = malloc(4);
  return p;
}""",
    "released_by_call": "void f(inout S *p) { s_free(p); p->f = nullptr; }",
    "freed_first": "void f(inout S *p) { free(p->f); p->f = malloc(2); }",
    "moved_out_first": "char *?owned f(inout S *p) { char *?owned v = move(p->f); p->f = nullptr; return v; }",
    "grown_element": """void f(inout S *?owned *arr, unsigned n)
{
  S *?owned a = reallocarray(move(*arr), n + 1, sizeof(S));
  if (!a)
    return;
  a[n].f = nullptr;
  *arr = move(a);
}""",
    "global_after_call": "void f(void) { opaque(); g.f = malloc(4); }",
    "global_freed_first": "void f(void) { free(g.f); g.f = malloc(4); }",
    # an element at a variable index: which one, and whether it is live, is
    # not followed (the next free slot)
    "slot_at_count": "void f(inout Stack *st, char *owned c) { S *e = &st->stack[st->size++]; e->f = move(c); }",
}

BAD = {
    "inout_nulled": ("void f(inout S *p) { p->f = nullptr; }", "'p->f' leaks: it still owns memory"),
    "inout_replaced": ("void f(inout S *p) { p->f = malloc(2); }", "'p->f' leaks: it still owns memory"),
    "inout_maybe_freed": ("void f(inout S *p, int c) { if (c) free(p->f); p->f = nullptr; }",
                          "'p->f' leaks: it may still own memory"),
    # o.f written: p cannot point into o, p->f is still known
    "after_local_struct_member": ("void f(inout S *p) { S o = {.f = nullptr, .k = 0}; o.f = nullptr; p->f = nullptr;"
                                  " free(o.f); }", "'p->f' leaks: it still owns memory"),
    "alias_at_constant_index": ("void f(inout Stack *st, char *owned c) { S *e = &st->stack[1]; e->f = move(c); }",
                                "'e->f' leaks: it still owns memory"),
    "global_replaced": ("void f(void) { g.f = malloc(4); }", "'g.f' leaks: it still owns memory"),
    "assigned_twice": ("void f(out S *p) { p->f = malloc(4); p->f = malloc(4); }", "'p->f' leaks: it still owns memory"),
    "fresh_assigned_twice": ("""S *?owned f(void)
{
  S *?owned p = malloc(sizeof *p);
  if (!p)
    return nullptr;
  p->f = malloc(4);
  p->f = nullptr;
  return p;
}""", "'p->f' leaks: it still owns memory"),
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
    assert len(got) == 1 and want in got[0] and "when it is assigned again" in got[0], got
