"""-Woverride-init through anonymous structs and unions.

ovr_find_field recorded one step per designator and took `cumofs == 0` for "F
is a direct member of the union": an anonymous struct's later member (nonzero
offset) was not seen as the union's member, and two members at offset 0 of an
anonymous struct inside a union looked like two members of the union.  It now
records a step per level.
"""

import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def warnings(tcc, tmp_path, source):
    src = tmp_path / "o.c"
    src.write_text(source)
    r = subprocess.run([tcc, "-ccompat", "-c", "-Woverride-init", "-o", str(tmp_path / "o.o"), str(src)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return [l.split("o.c:", 1)[1].split(":")[0] for l in r.stderr.splitlines() if "warning:" in l]


def test_union_with_anonymous_struct_member_overridden(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """union U1 {
  struct { int x; int y; };
  int z;
};
union U1 u1 = { .y = 1, .z = 2 };
""")
    assert w == ["5"], w


def test_struct_with_anonymous_union_member_overridden(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """struct S1 {
  int tag;
  union {
    struct { int a; int b; };
    int c;
  };
};
struct S1 s1 = { .b = 1, .c = 2 };
""")
    assert w == ["8"], w


def test_two_members_of_an_anonymous_struct_in_a_union_are_not_an_override(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """union U3 {
  struct { struct {} e; int x; };
};
union U3 u3 = { .e = {}, .x = 1 };
""")
    assert w == [], w


def test_members_of_one_anonymous_struct_do_not_override(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """union U1 {
  struct { int x; int y; };
  int z;
};
union U1 u1 = { .x = 1, .y = 2 };
""")
    assert w == [], w


def test_plain_union_override_still_warns(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """union V { int a; char b; };
union V v = { .a = 1, .b = 2 };
""")
    assert w == ["2"], w
