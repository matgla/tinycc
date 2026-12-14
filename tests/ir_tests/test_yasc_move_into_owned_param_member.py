"""yasc: a value move() takes out of a view parameter's owned member, stored
into an owned parameter's owned member (`n->next = move(l->head)`), is that
member's object -- not a view of the parameter.  lifetime.c's view-escape
check skips stores the frontend marked as stores into an owned pointer.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
struct node { struct node *?owned next; struct node *?peer; int v; };
struct list { struct node *?owned head; struct node *?cur; };
struct node *?g;
"""
PRELUDE_LINES = PRELUDE.count("\n")
LEVELS = ["-O0", "-O1", "-O2", "-Os"]
LIST = "void f(inout struct list *l, struct node *owned n);\nvoid f(inout struct list *l, struct node *owned n)\n{\n"
SLOT = ("void f(inout struct node *?owned *list, struct node *owned n);\n"
        "void f(inout struct node *?owned *list, struct node *owned n)\n{\n")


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
        if len(parts) == 3 and parts[1] in ("error", "warning"):
            out.append((int(parts[0].rsplit(":", 1)[1]) - PRELUDE_LINES, parts[2]))
    return out


CLEAN = {
    "member_of_view_param": LIST + "  n->next = move(l->head);\n  l->head = move(n);\n}\n",
    "through_slot_param": SLOT + "  n->next = move(*list);\n  *list = move(n);\n}\n",
    "local_owner": LIST + "  struct node *owned m = move(n);\n  m->next = move(l->head);\n  l->head = move(m);\n}\n",
    "view_into_same_object": LIST + "  n->next = move(l->head);\n  l->head = move(n);\n  l->head->peer = l->cur;\n}\n",
}


@pytest.mark.parametrize("name", sorted(CLEAN))
@pytest.mark.parametrize("opt", LEVELS)
def test_clean(tmp_path, name, opt):
    assert _errors(tmp_path, CLEAN[name], opt) == []


BAD = {
    # (the old head dropped as well: l->head was valid on entry)
    "view_member_into_owned_node": (LIST + "  n->peer = l->cur;\n  l->head = move(n);\n}\n", [
        (4, "'l' is a view: it cannot leave the function (it is stored through a parameter)"),
        (5, "'l->head' leaks: it still owns memory when it is assigned again"),
    ]),
    "owned_member_without_move": (LIST + "  n->next = l->head;\n  l->head = move(n);\n}\n", [
        (4, "ownership moves out of a member or through a pointer here: write move(...)"),
    ]),
    "view_member_into_global": (LIST + "  g = l->cur;\n  n->next = move(l->head);\n  l->head = move(n);\n}\n", [
        (4, "'l' is a view: it cannot leave the function (it is stored in global 'g')"),
    ]),
}


@pytest.mark.parametrize("name", sorted(BAD))
@pytest.mark.parametrize("opt", LEVELS)
def test_reported(tmp_path, name, opt):
    body, expected = BAD[name]
    assert _errors(tmp_path, body, opt) == expected
