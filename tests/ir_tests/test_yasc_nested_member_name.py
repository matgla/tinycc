"""yasc: a check's message names a member reached through embedded structs
by its whole path: `e->command.b`, not `e->b`.

The frontend (unary.c) noted only the last member's token with a member's
address, so lifetime.c's lt_path named the path base + "->" + that token and
dropped `.command`: `e->command.b` and `e->search.b` both said `'e->b'`, which
names neither (and the struct has no member `b`).  Each member record now
carries its name from the chain's object (IRLtMember.ntok, `command.b`), used
for the name only.  A chain starts again at `->` (`e->ptr->b` is unchanged)
and at every new primary expression: the chain was left over from the last
member access, so a later `g.p` continued an earlier `g.p` and was named
`g.p.p`.
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = """\
typedef struct { char *?b; int n; } Cmd;
typedef struct { Cmd inner; int k; } Two;
typedef struct { Cmd command; Cmd search; Two deep; Cmd *?ptr; char *?b; } Ed;
Ed g;
void f(Ed *e);
"""
PRELUDE_LINES = PRELUDE.count("\n")
LEVELS = ["-O0", "-O1", "-O2", "-Os"]
HEAD = "void f(Ed *e)\n{\n"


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


def _deref(name):
    return f"'{name}' may be null where it is dereferenced"


CASES = {
    # the report: two embedded structs, two names
    "siblings": (HEAD + "  e->command.b[0] = 0;\n  e->search.b[0] = 0;\n}\n",
                 [(3, _deref("e->command.b")), (4, _deref("e->search.b"))]),
    "two_levels": (HEAD + "  e->deep.inner.b[0] = 0;\n}\n", [(3, _deref("e->deep.inner.b"))]),
    # neighbours that were right before
    "direct_member": (HEAD + "  e->b[0] = 0;\n}\n", [(3, _deref("e->b"))]),
    "chain_restarts_at_arrow": (HEAD + "  if (e->ptr == nullptr) return;\n  e->ptr->b[0] = 0;\n}\n",
                                [(4, _deref("e->ptr->b"))]),
    # a struct named in place: a local, a global
    "local_struct": (HEAD + "  Ed s = {};\n  s.command.b[0] = 0;\n  (void)e;\n}\n", [(4, _deref("s.command.b"))]),
    "global_struct": (HEAD + "  g.deep.inner.b[0] = 0;\n  (void)e;\n}\n", [(3, _deref("g.deep.inner.b"))]),
    # a member at offset 0 named again: the second `g.command` starts its own
    # chain (it is not a member of the first statement's `g.command.b`)
    "global_named_twice": (HEAD + "  g.command.b[0] = 0;\n  (void)e;\n}\nvoid h(void);\nvoid h(void)\n{\n"
                           "  g.command.b[0] = 0;\n}\n",
                           [(3, _deref("g.command.b")), (9, _deref("g.command.b"))]),
    # checked: nothing said
    "checked": (HEAD + "  if (e->command.b == nullptr) return;\n  e->command.b[0] = 0;\n}\n", []),
}


@pytest.mark.parametrize("name", sorted(CASES))
@pytest.mark.parametrize("opt", LEVELS)
def test_name(tmp_path, name, opt):
    body, expected = CASES[name]
    assert _errors(tmp_path, body, opt) == expected
