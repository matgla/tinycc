"""-Wcast-qual: an array is not a pointer level.

`(const char (*)[4])p` with `char (*p)[4]` was "to be safe all intermediate
pointers ... must be 'const' qualified": cast_qual_check counted the array as
a level whose pointer is not const.  gcc and clang are silent.
"""

import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def warnings(tcc, tmp_path, body, params):
    src = tmp_path / "q.c"
    src.write_text("void test(" + params + ")\n{\n" + body + "\n}\n")
    r = subprocess.run([tcc, "-ccompat", "-c", "-Wcast-qual", "-o", str(tmp_path / "q.o"), str(src)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return [l.split("warning: ", 1)[1] for l in r.stderr.splitlines() if "warning:" in l]


def test_adding_const_below_an_array_is_quiet(tcc, tmp_path):
    w = warnings(tcc, tmp_path, "    (void)(const char (*)[4])a4;\n    (void)(const int (*)[2][3])a23;",
                 "char (*a4)[4], int (*a23)[2][3]")
    assert w == [], w


def test_dropping_const_below_an_array_is_still_reported(tcc, tmp_path):
    w = warnings(tcc, tmp_path, "    (void)(char (*)[4])c4;", "const char (*c4)[4]")
    assert len(w) == 1 and "discards 'const'" in w[0], w


def test_the_pointer_level_check_is_kept(tcc, tmp_path):
    w = warnings(tcc, tmp_path, "    (void)(const char **)pp;", "char **pp")
    assert len(w) == 1 and "intermediate pointers" in w[0], w


def test_pointers_inside_an_array_are_still_levels(tcc, tmp_path):
    w = warnings(tcc, tmp_path, "    (void)(const char *(*)[4])pa;", "char *(*pa)[4]")
    assert len(w) == 1 and "intermediate pointers" in w[0], w
