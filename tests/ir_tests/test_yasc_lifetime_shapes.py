"""-Wlifetime over a generated matrix of shapes: place x prefix x operation.

The checker reconstructs which place an operand names (a local, a member of a
local struct, an element of an array, a member reached through a pointer)
from the raw IR; most of its false leaks were one shape combination it got
wrong (a register local read as the struct declared before it, `e->o[1].p`
read as `e[22].p`, `e->command.b` named `e->b`).  Each of those is a point in
this matrix:

  place     an owned member: of a local struct, a nested struct, an array
            element at a constant or variable index, through an inout
            pointer parameter (nested, an array member's element), a global
  prefix    what is declared before the place's object: nothing, an owned
            local, an alloca buffer, another struct
  operation clean code (moved out and returned, freed, replaced, moved back,
            regrown through takes) -- or one defect whose diagnostic names
            the place exactly (used after the move, freed twice, a leak)

Clean code must give no diagnostic at all; a defect exactly its own, by the
place's full name, and nothing else."""

import itertools
import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"
# the libc contracts, not the compiler's system libc (yasc_libc/stdlib.h)
LIBC = ("-isystem", str(CURRENT_DIR / "yasc_libc"))

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

LEVELS = ["-O0", "-O2"]

# libc's own: a call to free keeps what is known of the program's globals
PRELUDE = """\
#include <stdlib.h>
@discard int use(char *?p);
void fill(inout char *?owned(free) *pp);
alias void *borrows(frame) stack(unsigned size) = __builtin_alloca;
typedef struct { char *?owned f; int k; } S;
typedef struct { int k; S in; } O;
typedef struct { int n; S arr[3]; } W;
S g;
char *?owned gv;
"""
PRELUDE_LINES = PRELUDE.count("\n")


class Place:
    """expr: the member; name: how a diagnostic names it; params: the
    function's parameters; setup / teardown: around the operation"""

    def __init__(self, key, expr, name, params="void", setup="", teardown=""):
        self.key, self.expr, self.name = key, expr, name
        self.params, self.setup, self.teardown = params, setup, teardown


PLACES = [
    Place("local", "s.f", "s.f", setup="  S s = {.f = malloc(4), .k = 1};\n", teardown="  free(s.f);\n"),
    Place("nested", "o.in.f", "o.in.f", setup="  O o = {.k = 1, .in = {.f = malloc(4), .k = 2}};\n",
          teardown="  free(o.in.f);\n"),
    Place("array0", "a[0].f", "a[0].f",
          setup="  S a[2] = {{.f = malloc(4), .k = 1}, {.f = malloc(4), .k = 2}};\n",
          teardown="  free(a[0].f);\n  free(a[1].f);\n"),
    Place("array1", "a[1].f", "a[1].f",
          setup="  S a[2] = {{.f = malloc(4), .k = 1}, {.f = malloc(4), .k = 2}};\n",
          teardown="  free(a[0].f);\n  free(a[1].f);\n"),
    Place("array_i", "a[i].f", "a[i].f", params="unsigned i",
          setup="  S a[2] = {{.f = malloc(4), .k = 1}, {.f = malloc(4), .k = 2}};\n",
          teardown="  free(a[0].f);\n  free(a[1].f);\n"),
    Place("local_arr_member", "wl.arr[1].f", "wl.arr[1].f",
          setup="  W wl = {.n = 0};\n  wl.arr[1].f = malloc(4);\n",
          teardown="  free(wl.arr[0].f);\n  free(wl.arr[1].f);\n  free(wl.arr[2].f);\n"),
    Place("alias", "sp->f", "sp->f", setup="  S s = {.f = malloc(4), .k = 1};\n  S *sp = &s;\n",
          teardown="  free(s.f);\n"),
    Place("param", "p->f", "p->f", params="inout S *p"),
    Place("param_nested", "q->in.f", "q->in.f", params="inout O *q"),
    Place("param_arr1", "w->arr[1].f", "w->arr[1].f", params="inout W *w"),
    Place("param_arri", "w->arr[i].f", "w->arr[i].f", params="inout W *w, unsigned i"),
    Place("global", "g.f", "g.f"),
    Place("global_ptr", "gv", "gv"),
]

# what comes before the place's object (and is released after the teardown);
# no calls: a call that is not libc's forgets the globals and what it may
# write through, and an overwrite after it is not known to leak
PREFIXES = {
    "none": ("", ""),
    "owned_local": ("  char *?owned pre = malloc(1);\n", "  free(pre);\n"),
    "alloca": ("  char *buf = stack(8);\n  buf[0] = 1;\n", ""),
    "other_struct": ("  S other = {.f = nullptr, .k = 0};\n  other.k = 2;\n", "  free(other.f);\n"),
    "int_local": ("  int cnt = rand();\n", "  if (cnt > 9)\n    use(nullptr);\n"),
    "array_before": ("  char tmp[4] = {0};\n  tmp[1] = 2;\n", "  if (tmp[1] > 9)\n    use(nullptr);\n"),
}

# clean operations: (body with P for the place, returns the owned v)
CLEAN_OPS = {
    "move_return": ("  char *?owned v = move(P);\n  P = nullptr;\n", True),
    "move_free": ("  char *?owned v = move(P);\n  P = nullptr;\n  use(v);\n  free(v);\n", False),
    "free_reset": ("  free(P);\n  P = nullptr;\n", False),
    "replace": ("  char *?owned v = malloc(2);\n  free(P);\n  P = move(v);\n", False),
    "move_back": ("  char *?owned v = move(P);\n  if (v)\n    use(v);\n  P = move(v);\n", False),
    "regrow": ("  char *?owned v = move(P);\n  char *?owned grown = realloc(move(v), 8);\n"
               "  if (!grown)\n    P = move(v);\n  else\n    P = move(grown);\n", False),
    "in_branch": ("  if (use(nullptr) > 0) {\n    free(P);\n    P = nullptr;\n  }\n", False),
    "in_loop": ("  for (int j = 0; j < 2; j++) {\n    char *?owned v = move(P);\n    use(v);\n    P = move(v);\n  }\n",
                False),
    "inout_address": ("  fill(&P);\n", False),
}

# defects: (body, the diagnostic, with N for the place's name)
BAD_OPS = {
    "use_after_move": ("  char *?owned v = move(P);\n  use(P);\n  P = move(v);\n",
                       "'N' is used after it was moved"),
    "freed_twice": ("  free(P);\n  free(P);\n  P = nullptr;\n", "'N' is freed twice"),
    "local_leaks": ("  {\n    char *?owned v = move(P);\n    P = nullptr;\n    use(v);\n  }\n",
                    "'v' leaks: it still owns memory at the end of its scope"),
    "overwritten": ("  P = malloc(3);\n", "'N' leaks: it still owns memory when it is assigned again"),
    "branch_freed_twice": ("  if (use(nullptr) > 0)\n    free(P);\n  free(P);\n  P = nullptr;\n", "'N' may be freed twice"),
}


# a[i] may be any element: what it owns is said "may"
WANT = {("array_i", "overwritten"): "'N' leaks: it may still own memory when it is assigned again"}


def _source(place, prefix, body, returns):
    pre, post = PREFIXES[prefix]
    body = body.replace("P", place.expr)
    ret = "char *?owned" if returns else "void"
    tail = "  return v;\n" if returns else ""
    return f"{ret} f({place.params})\n{{\n{pre}{place.setup}{body}{place.teardown}{post}{tail}}}\n"


def _diags(tmp_path, src, opt):
    path = tmp_path / "t.yc"
    path.write_text(PRELUDE + src)
    proc = subprocess.run([str(TCC), *LIBC, "-Wno-missing-prototypes", "-Wno-unused-variable", "-c", "-fmax-errors=0", opt,
                           str(path), "-o", str(tmp_path / "t.o")], capture_output=True, text=True)
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] in ("warning", "error") and "use of '__builtin_alloca'" not in parts[2]:
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


# Known defects, by (place, operation), every prefix and level: strict, so a
# fix shows up as XPASS and its entry goes.
KNOWN = {}


def _cases(ops):
    out = []
    for place, prefix, op in itertools.product([p.key for p in PLACES], PREFIXES, ops):
        why = KNOWN.get((place, op))
        marks = [pytest.mark.xfail(reason=why, strict=True)] if why else []
        out.append(pytest.param(place, prefix, op, marks=marks, id=f"{place}-{prefix}-{op}"))
    return out


CLEAN_CASES = _cases(CLEAN_OPS)
BAD_CASES = _cases(BAD_OPS)
BY_KEY = {p.key: p for p in PLACES}


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("place,prefix,op", CLEAN_CASES)
def test_clean(tmp_path, place, prefix, op, opt):
    body, returns = CLEAN_OPS[op]
    src = _source(BY_KEY[place], prefix, body, returns)
    got = _diags(tmp_path, src, opt)
    assert got == [], src


@pytest.mark.parametrize("opt", LEVELS)
@pytest.mark.parametrize("place,prefix,op", BAD_CASES)
def test_reported(tmp_path, place, prefix, op, opt):
    pl = BY_KEY[place]
    body, want = BAD_OPS[op]
    want = WANT.get((place, op), want)
    src = _source(pl, prefix, body, False)
    want = want.replace("N", pl.name)
    got = _diags(tmp_path, src, opt)
    msgs = [m for _, m in got]
    assert any(want in m for m in msgs), (src, got)
    # nothing else: no second error about a place the defect did not touch
    assert all(want in m for m in msgs), (src, got)
