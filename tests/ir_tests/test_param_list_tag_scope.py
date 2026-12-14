"""A struct/union/enum tag first named in a parameter list (decl/declarator.c).

Its scope is the list (C 6.2.1p4): it is a new type, gone when the list ends,
whichever parameter names it.  The first parameter's base type was read before
the list's scope opened, so its tag stayed visible at file scope and a later
`struct s` matched it, while the same tag in a later parameter was a new type
each time: `f(struct s *, int)` declared twice was accepted, `g(int, struct s *)`
was an error that never named the tag.  Now every position behaves alike and a
warning names the tag where the list declares it (gcc's words).
"""

import subprocess
from pathlib import Path

import pytest

CURRENT_DIR = Path(__file__).parent
TCC = CURRENT_DIR.parent.parent / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

WARN = "'struct s' declared inside parameter list will not be visible outside of this definition or declaration"
REDEF = "incompatible types for redefinition of"


def _compile(tmp_path, body, ext=".c"):
    src = tmp_path / ("t" + ext)
    src.write_text(body)
    proc = subprocess.run(
        [str(TCC), "-Wno-unused-parameter", "-Wno-missing-prototypes", "-fmax-errors=0", "-c", str(src), "-o",
         str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )
    diags = []
    for line in proc.stderr.splitlines():
        parts = line.split(": ", 2)
        if len(parts) == 3 and parts[1] in ("warning", "error"):
            diags.append((int(parts[0].rsplit(":", 1)[1]), parts[1], parts[2]))
    return proc.returncode, diags


@pytest.mark.parametrize("ext", [".c", ".yc"])
@pytest.mark.parametrize(
    "proto",
    ["int f(struct s *b, int x)", "int f(int x, struct s *b)"],
    ids=["first", "second"],
)
def test_tag_in_list_scoped_at_any_position(tmp_path, proto, ext):
    rc, diags = _compile(tmp_path, f"{proto};\n{proto} {{ return x; }}\n", ext)
    assert rc == 1
    assert (1, "warning", WARN) in diags
    assert (2, "warning", WARN) in diags
    assert any(l == 2 and k == "error" and REDEF in m for l, k, m in diags), diags


def test_tag_from_first_param_not_visible_after(tmp_path):
    # the first parameter's tag no longer leaks to file scope
    rc, diags = _compile(tmp_path, "int f(struct s *b);\nint g(int x, struct s *b);\nint g(int x, struct s *b);\n")
    assert rc == 1
    assert any(l == 3 and k == "error" and REDEF in m for l, k, m in diags), diags


def test_function_pointer_param_tag(tmp_path):
    rc, diags = _compile(tmp_path, "void h(void (*cb)(struct s *));\n")
    assert rc == 0
    assert diags == [(1, "warning", WARN)]


@pytest.mark.parametrize(
    "body",
    [
        # declared before the list: the file-scope tag, no diagnostic
        "struct s;\nint f(struct s *b, int x);\nint f(struct s *b, int x) { return x; }\n"
        "int g(int x, struct s *b);\nint g(int x, struct s *b) { return x; }\n",
        "struct s { int a; };\nint f(struct s *b);\nint f(struct s *b) { return b->a; }\n",
        # an anonymous one is not named
        "int e(enum { A, B } x) { return x; }\n",
    ],
    ids=["forward", "complete", "anon_enum"],
)
def test_no_new_diagnostics(tmp_path, body):
    rc, diags = _compile(tmp_path, body)
    assert rc == 0
    assert [d for d in diags if "parameter list" in d[2] or d[1] == "error"] == []


def test_tag_defined_in_definition_list(tmp_path):
    # a definition's own tag still types its parameter in the body
    rc, diags = _compile(tmp_path, "int k(int y, struct s { int a; } x) { return x.a + y; }\n")
    assert rc == 0
    assert diags == [(1, "warning", WARN)]
