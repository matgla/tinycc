"""yasc: an inlined call forgets what its inout argument's members held only
once every argument is bound, as a call does at the call instruction.

`if (e->current != nullptr) check(e, e->current);` with a static `check`
inlined at -O1 and up bound `e` to the inout parameter first, and binding it
forgot e's maybe members at once (lifetime.c lt_assign), so the next binding
read `e->current` as maybe null: "argument 2 of 'check' ... not '?'" at
-O1/-O2/-Os only.  The forget now waits for the end of the bindings
(tcc_ir_lt_inline_bound).  After the call, the members are still forgotten.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
typedef struct { int v; } Buf;
typedef struct { Buf *?current; int n; } Ed;
void use(Buf *b);
void note(inout Ed *e);
void sw(inout Ed *e);
void f(inout Ed *e);
"""
PRELUDE_LINES = PRELUDE.count("\n")
LEVELS = ["-O0", "-O1", "-O2", "-Os"]


def _errors(tmp_path, body, opt):
    src = tmp_path / "t.yc"
    src.write_text(PRELUDE + body)
    proc = subprocess.run(
        [str(TCC), "-Wlifetime", "-c", opt, str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )
    out = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] == "error":
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


CHECK = "static void check(inout Ed *e, Buf *b) { use(b); note(e); }\n"
CLEAN = {
    "object_then_member": CHECK + "void f(inout Ed *e) { if (e->current != nullptr) check(e, e->current); }\n",
    "member_then_object": "static void check(Buf *b, inout Ed *e) { use(b); note(e); }\n"
    "void f(inout Ed *e) { if (e->current != nullptr) check(e->current, e); }\n",
    "two_members_after_object": "static void check(inout Ed *e, Buf *a, Buf *b) { use(a); use(b); note(e); }\n"
    "void f(inout Ed *e) { if (e->current != nullptr) check(e, e->current, e->current); }\n",
    # the report's shape: a call that may set the member, then the guard
    "guard_after_call": CHECK + "void f(inout Ed *e)\n{\n  if (e->current == nullptr)\n    sw(e);\n"
    "  if (e->current != nullptr)\n    check(e, e->current);\n}\n",
    "nested_inline": "static void inner(inout Ed *e, Buf *b) { use(b); note(e); }\n"
    "static void outer(inout Ed *e) { if (e->current != nullptr) inner(e, e->current); }\n"
    "void f(inout Ed *e) { outer(e); }\n",
}


@pytest.mark.parametrize("name", sorted(CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_clean(tmp_path, name, opt):
    assert _errors(tmp_path, CLEAN[name], opt) == []


USE_NULL = "a pointer that may be null is passed as argument 1 of 'use', which is not '?'"
BAD = {
    # after the call the members are forgotten: the callee may have cleared them
    "member_after_call": (
        CHECK + "void f(inout Ed *e)\n{\n  if (e->current != nullptr) {\n    check(e, e->current);\n"
        "    use(e->current);\n  }\n}\n",
        [(6, USE_NULL)],
    ),
    # the binding forgets them, not only a call in the body
    "member_after_call_writing": (
        "static void check(inout Ed *e, Buf *b) { use(b); e->n = 1; }\n"
        "void f(inout Ed *e)\n{\n  if (e->current != nullptr) {\n    check(e, e->current);\n"
        "    use(e->current);\n  }\n}\n",
        [(6, USE_NULL)],
    ),
}


@pytest.mark.parametrize("name", sorted(BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_bad(tmp_path, name, opt):
    body, want = BAD[name]
    assert _errors(tmp_path, body, opt) == want
