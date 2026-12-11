"""yasc: a member's value plus an offset (`c->b + c->n`) handed to a parameter
that may write through it does not make the call forget that `c->b` is not
null -- the callee reaches what c->b points to, not c.  lifetime.c took an
ADD of a value loaded through c (`*T + x`) for a pointer into c; it now
points into the member's target, whose own members the call forgets.

So `c->b[k]` is `*c->b` everywhere: checks c->b's nullness, and a store
there is not a write through c (a member's target is not const through the
struct: -Wparam-access says drop inout).
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
struct D { char *?q; };
struct C { char *?owned b; unsigned n; struct D *?owned d; };
void wr(inout char *d, unsigned n);
void use(char *p);
void reset(inout struct C *c);
void clr(inout struct D *d);
void f(inout struct C *c, unsigned k);
"""
PRELUDE_LINES = PRELUDE.count("\n")
LEVELS = ["-O0", "-O1", "-O2", "-Os"]
HEAD = "void f(inout struct C *c, unsigned k)\n{\n"
CHECKED_B = HEAD + "  if (c->b == nullptr) return;\n"
CHECKED_D = HEAD + "  if (c->d == nullptr) return;\n  if (c->d->q == nullptr) return;\n"


def _errors(tmp_path, body, opt):
    src = tmp_path / "t.yc"
    src.write_text(PRELUDE + body)
    proc = subprocess.run(
        [str(TCC), "-Wlifetime", "-Wparam-access", "-c", opt, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] in ("error", "warning"):
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


CLEAN = {
    "member_plus_member": CHECKED_B + "  wr(c->b + c->n, c->n);\n  use(c->b);\n  c->n = k;\n}\n",
    "member_plus_param": CHECKED_B + "  wr(c->b + k, k);\n  use(c->b);\n  c->n = k;\n}\n",
    "member_plus_constant": CHECKED_B + "  wr(c->b + 2, 2);\n  use(c->b);\n  c->n = k;\n}\n",
    "member_itself": CHECKED_B + "  wr(c->b, 2);\n  use(c->b);\n  c->n = k;\n}\n",
    "other_member_survives": CHECKED_D + "  if (c->b == nullptr) return;\n  clr(c->d + k);\n  use(c->b);\n  c->n = k;\n}\n",
}


@pytest.mark.parametrize("name", sorted(CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_clean(tmp_path, name, opt):
    assert _errors(tmp_path, CLEAN[name], opt) == []


NULL_ARG = "a pointer that may be null is passed as argument 1 of 'use', which is not '?'"
DEREF_B = "'c->b' may be null where it is dereferenced"
UNWRITTEN = "'c' is inout, but 'f' writes nothing through it: drop inout"
BAD = {
    # the object itself handed over: its members are forgotten
    "object_handed": (CHECKED_B + "  reset(c);\n  use(c->b);\n  c->n = k;\n}\n", [(5, NULL_ARG)]),
    # the member's target handed over: its members are, the member is not
    "target_members_forgotten": (CHECKED_D + "  clr(c->d + k);\n  use(c->d->q);\n  c->n = k;\n}\n", [(6, NULL_ARG)]),
    # after the object went to a call, c->b[k] checks c->b as *c->b does
    "indexed_after_object_handed": (CHECKED_B + "  reset(c);\n  c->b[k] = 1;\n}\n", [(5, DEREF_B)]),
    "deref_after_object_handed": (CHECKED_B + "  reset(c);\n  *c->b = 1;\n  (void)k;\n}\n", [(5, DEREF_B)]),
    # a member's target is not const through the struct: a store there
    # writes nothing through c, indexed (c->b[k]) or not (*c->b)
    "write_member_target_indexed": (CHECKED_B + "  c->b[k] = 1;\n}\n", [(2, UNWRITTEN)]),
    "write_member_target_deref": (CHECKED_B + "  *c->b = 1;\n  (void)k;\n}\n", [(2, UNWRITTEN)]),
    "write_member_member_target": (CHECKED_D + "  c->d->q = nullptr;\n  (void)k;\n}\n", [(2, UNWRITTEN)]),
    "read_member_target_only": (CHECKED_B + "  use(c->b + k);\n}\n", [(2, UNWRITTEN)]),
}


@pytest.mark.parametrize("name", sorted(BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_reported(tmp_path, name, opt):
    body, expected = BAD[name]
    assert _errors(tmp_path, body, opt) == expected
