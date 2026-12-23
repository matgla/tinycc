"""yasc programs the third batch of docs/bugs reports says are refused, or
compile without a word."""

import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _cc(tmp_path, body, *flags):
    src = tmp_path / "d.yc"
    src.write_text("#pragma yasc\n" + body)
    return subprocess.run([str(TCC), *INCLUDE_FLAGS, "-c", str(src), "-o", str(tmp_path / "d.o"), *flags],
                          capture_output=True, text=True)


@pytest.mark.parametrize("body, says", [
    ("constexpr unsigned _BitInt(4) X = 20;\n", "does not fit"),
    ("constexpr _Bool T = 5;\n", "does not fit"),
    ("constexpr int A = 1.0f;\n", "not an integer"),
    ("constexpr _Float16 H = 3;\n", "no constant of its own"),
    ("constexpr int X = 0xffffffffffffffffULL;\n", "does not fit"),
    ("static ![]int get(void) { return 5; }\nint f(void) { return get() catch 0; }\n", "an error union holds"),
    ("static int f([]!int s) { return s[0]; }\n", "slice of error unions"),
    ("static const int g[6] = {1, 2, 3, 4, 5, 6};\nstatic const []const int bad = g[2:9];\n", "out of bounds"),
    ("static const int g[6] = {1, 2, 3, 4, 5, 6};\nstatic const []const int back = g[4:2];\n", "out of bounds"),
    ("static int first([]const char *view s) { return s[0][0]; }\n"
     "int f(void) { const char *?a[2] = {\"ok\", nullptr}; []const char *?view s = a; return first(s); }\n",
     "does not convert"),
    ("void take([]int *owned s);\nvoid f(void) { int x = 1; int *a[1] = {&x}; take(a); }\n", "does not convert"),
])
def test_refused(tmp_path, body, says):
    proc = _cc(tmp_path, body)
    assert proc.returncode != 0 and says in proc.stderr, proc.stderr


def test_storing_an_int_into_an_error_union_is_no_sign_conversion(tmp_path):
    proc = _cc(tmp_path, "int f(int v);\nint f(int v) { !int r = v; return r catch 0; }\n", "-Wsign-conversion")
    assert proc.returncode == 0 and "may change the sign" not in proc.stderr, proc.stderr
