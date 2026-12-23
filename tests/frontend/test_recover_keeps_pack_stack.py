"""Error recovery keeps the #pragma pack state the directives read so far left.

The file-scope (and function-body) recovery point saved the pack stack when it
was armed, and putting it back after an error undid every push read in between:
the structs after the error were laid out unpacked and the matching pop was
refused with "out of pack stack".  A replay (inline expansion, defer body) still
restores the state it was entered with.
"""

import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def compile_src(tcc, tmp_path, source):
    src = tmp_path / "r.c"
    src.write_text(source)
    return subprocess.run([tcc, "-ccompat", "-c", "-o", str(tmp_path / "r.o"), str(src)],
                          capture_output=True, text=True)


def errors(r):
    return [l.split("error: ", 1)[1] for l in r.stderr.splitlines() if "error: " in l]


def test_file_scope_error_keeps_the_push(tcc, tmp_path):
    r = compile_src(tcc, tmp_path, """#pragma pack(push, 1)
int x = y;
struct S { char c; int v; };
_Static_assert(sizeof(struct S) == 5, "packed");
#pragma pack(pop)
int z;
""")
    assert errors(r) == ["'y' undeclared"], r.stderr


def test_file_scope_error_keeps_the_pop(tcc, tmp_path):
    r = compile_src(tcc, tmp_path, """#pragma pack(push, 1)
struct A { char c; int v; };
#pragma pack(pop)
int x = y;
struct B { char c; int v; };
_Static_assert(sizeof(struct A) == 5, "A packed");
_Static_assert(sizeof(struct B) == 8, "B natural");
""")
    assert errors(r) == ["'y' undeclared"], r.stderr


def test_body_error_keeps_the_push(tcc, tmp_path):
    r = compile_src(tcc, tmp_path, """int f(void)
{
#pragma pack(push, 1)
  int q = nope;
  struct S { char c; int v; };
  _Static_assert(sizeof(struct S) == 5, "packed");
#pragma pack(pop)
  return q;
}
""")
    assert errors(r) == ["'nope' undeclared"], r.stderr


def test_replayed_inline_body_still_restores(tcc, tmp_path):
    # a pack state a failed inline replay was entered with comes back
    r = compile_src(tcc, tmp_path, """#pragma pack(push, 2)
static inline int g(void) { struct T { char c; int v; }; return sizeof(struct T); }
#pragma pack(pop)
struct U { char c; int v; };
_Static_assert(sizeof(struct U) == 8, "natural again");
int h(void) { return g(); }
""")
    assert r.returncode == 0, r.stderr
