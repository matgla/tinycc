"""yasc: a member in an element of an array member (`e->arr[1].b`,
`e->arr[i].b`) is checked like any member, and named by its whole path.

The member chain (unary.c lt_chain) ended at `[`, so `.b` was noted at its
offset in the element alone: lifetime.c matched no access to it (`e + 4 +
k * 8` against offset 0) and said nothing, or read it as element k of an
array at `e` (`'e[22].p' is freed twice` for `e->o[1].p`), or dropped the
array (`'g.b'` for `g.arr[2].b`).  The chain now goes on through the element:
at a constant index in place (`arr[1].b` at the offset the index gives), at a
variable one as an element at that index (LT_MEMBER_INNER_IX: lt_path_ix
takes the element's size from the record and names `e->arr[i].b`).

An index that is not one variable (`e->arr[e->k].b`) is never the same twice
and is not followed, as for `c[e->k].b`.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
void free(drop void *?owned p);
typedef struct { char *?b; int n; } Cmd;
typedef struct { Cmd inner; Cmd arr[2]; } Two;
typedef struct { char *?owned p; } O;
typedef struct { int k; Cmd arr[3]; Two deep; Cmd grid[2][2]; O o[2]; Cmd one; } Ed;
Ed g;
void f(inout Ed *e, int i, int j);
"""
PRELUDE_LINES = PRELUDE.count("\n")
LEVELS = ["-O0", "-O1", "-O2", "-Os"]
HEAD = "void f(inout Ed *e, int i, int j)\n{\n"
TAIL = "  (void)e, (void)i, (void)j;\n}\n"


def _errors(tmp_path, body, opt):
    src = tmp_path / "t.yc"
    src.write_text(PRELUDE + body)
    proc = subprocess.run(
        [str(TCC), "-fmax-errors=0", "-Wlifetime", "-c", opt, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] == "error":
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


def _deref(name):
    return f"'{name}' may be null where it is dereferenced"


CASES = {
    # constant index, through a pointer parameter
    "const_index": (HEAD + "  e->arr[1].b[0] = 0;\n" + TAIL, [(3, _deref("e->arr[1].b"))]),
    "const_index_zero": (HEAD + "  e->arr[0].b[0] = 0;\n" + TAIL, [(3, _deref("e->arr[0].b"))]),
    "nested_struct": (HEAD + "  e->deep.arr[1].b[0] = 0;\n" + TAIL, [(3, _deref("e->deep.arr[1].b"))]),
    "two_dimensions": (HEAD + "  e->grid[1][0].b[0] = 0;\n" + TAIL, [(3, _deref("e->grid[1][0].b"))]),
    "checked": (HEAD + "  if (e->arr[1].b == nullptr) return;\n  e->arr[1].b[0] = 0;\n" + TAIL, []),
    "checked_other_element": (HEAD + "  if (e->arr[1].b == nullptr) return;\n  e->arr[2].b[0] = 0;\n" + TAIL,
                              [(4, _deref("e->arr[2].b"))]),
    "checked_kept_across_a_sibling_store": (
        HEAD + "  if (e->arr[1].b == nullptr) return;\n  e->arr[0].n = 2;\n  e->arr[1].b[0] = 0;\n" + TAIL, []),
    # variable index
    "var_index": (HEAD + "  e->arr[i].b[0] = 0;\n" + TAIL, [(3, _deref("e->arr[i].b"))]),
    "var_checked": (HEAD + "  if (e->arr[i].b == nullptr) return;\n  e->arr[i].b[0] = 0;\n" + TAIL, []),
    "var_checked_nested": (
        HEAD + "  if (e->deep.arr[i].b == nullptr) return;\n  e->deep.arr[i].b[0] = 0;\n" + TAIL, []),
    "var_other_index": (HEAD + "  if (e->arr[i].b == nullptr) return;\n  e->arr[j].b[0] = 0;\n" + TAIL,
                        [(4, _deref("e->arr[j].b"))]),
    "var_index_changed": (HEAD + "  if (e->arr[i].b == nullptr) return;\n  i++;\n  e->arr[i].b[0] = 0;\n" + TAIL,
                          [(5, _deref("e->arr[i].b"))]),
    # a local, a global
    "local_const": (HEAD + "  Ed s = {};\n  s.arr[1].b[0] = 0;\n" + TAIL, [(4, _deref("s.arr[1].b"))]),
    "local_var": (HEAD + "  Ed s = {};\n  s.arr[i].b[0] = 0;\n" + TAIL, [(4, _deref("s.arr[i].b"))]),
    "global_const": (HEAD + "  g.arr[2].b[0] = 0;\n" + TAIL, [(3, _deref("g.arr[2].b"))]),
    "global_var": (HEAD + "  g.arr[i].b[0] = 0;\n" + TAIL, [(3, _deref("g.arr[i].b"))]),
    # ownership
    "owned_const_freed_twice": (HEAD + "  free(e->o[1].p);\n  free(e->o[1].p);\n  e->o[1].p = nullptr;\n" + TAIL,
                                [(4, "'e->o[1].p' is freed twice")]),
    "owned_var_freed_twice": (HEAD + "  free(e->o[i].p);\n  free(e->o[i].p);\n  e->o[i].p = nullptr;\n" + TAIL,
                              [(4, "'e->o[i].p' is freed twice")]),
    "owned_freed_and_reset": (HEAD + "  free(e->o[i].p);\n  e->o[i].p = nullptr;\n" + TAIL, []),
    # neighbours: a plain member, an element of an array parameter
    "plain_member": (HEAD + "  e->one.b[0] = 0;\n" + TAIL, [(3, _deref("e->one.b"))]),
    "index_chain_of_its_own": (HEAD + "  if (e->arr[1].b == nullptr) return;\n  e->arr[e->deep.inner.n].n = 0;\n"
                               "  e->arr[1].b[0] = 0;\n" + TAIL, []),
}


@pytest.mark.parametrize("name", sorted(CASES))
@pytest.mark.parametrize("opt", LEVELS)
def test_element_member(tmp_path, name, opt):
    body, expected = CASES[name]
    assert _errors(tmp_path, body, opt) == expected
