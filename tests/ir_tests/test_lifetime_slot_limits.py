"""-Wlifetime: the owned members and elements of locals are all followed, or the
local that has too many is named.  Past 64 in a function, 16 in an array or
five types deep they were dropped with nothing said.
"""

import re
import subprocess
from pathlib import Path

import pytest

TCC = Path(__file__).parents[2] / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

PRELUDE = "#pragma yasc\nchar *?owned malloc(unsigned long n);\nvoid f(void);\n"


def _diags(tmp_path, source, level):
    src = tmp_path / "t.c"
    src.write_text(PRELUDE + source)
    proc = subprocess.run([str(TCC), "-Wlifetime", "-fmax-errors=0", level, "-c", str(src), "-o", str(tmp_path / "t.o")],
                          capture_output=True, text=True)
    return re.findall(r": (?:error|warning): (.*)", proc.stderr)


def _structs(n):
    return ("struct s { char *?owned a; };\nvoid f(void)\n{\n" +
            "".join(f"  struct s s{i} = undefined;\n  s{i}.a = malloc(4);\n" for i in range(n)) + "}\n")


def _array(n, i=0):
    return (f"struct box {{ char *?owned p[{n}]; }};\nvoid f(void)\n{{\n  struct box b = undefined;\n"
            f"  b.p[{i}] = malloc(4);\n}}\n")


def _nested(depth):
    out = "struct t0 { char *?owned p; };\n"
    for i in range(1, depth + 1):
        out += f"struct t{i} {{ struct t{i - 1} m; }};\n"
    return out + f"void f(void)\n{{\n  struct t{depth} b = undefined;\n  b{'.m' * depth}.p = malloc(4);\n}}\n"


levels = pytest.mark.parametrize("level", ["-O0", "-O1", "-O2", "-Os"])


@levels
@pytest.mark.parametrize("n", [64, 70, 300])
def test_every_struct_local_is_followed(tmp_path, n, level):
    leaks = [d for d in _diags(tmp_path, _structs(n), level) if "leaks" in d]
    assert len(leaks) == n
    assert any(f"'s{n - 1}.a' leaks" in d for d in leaks)


@levels
@pytest.mark.parametrize("n", [16, 17, 200, 700, 4000])
def test_a_long_array_is_followed(tmp_path, n, level):
    diags = _diags(tmp_path, _array(n, n - 1), level)
    assert any(f"'b.p[{n - 1}]' leaks" in d for d in diags), diags


@levels
@pytest.mark.parametrize("depth", [3, 5, 9])
def test_a_deep_member_is_followed(tmp_path, depth, level):
    diags = _diags(tmp_path, _nested(depth), level)
    assert any(f"'b{'.m' * depth}.p' leaks" in d for d in diags), diags


@levels
@pytest.mark.parametrize("source", [_array(5000), _nested(20), "void f(void)\n{\n  char *?owned b[140][140] = undefined;\n"
                                    "  b[0][0] = malloc(4);\n}\n"], ids=["array", "depth", "function"])
def test_what_is_past_the_limits_is_said(tmp_path, source, level):
    diags = _diags(tmp_path, source, level)
    assert any("'b' owns more than the lifetime check follows" in d for d in diags), diags


@levels
def test_a_big_local_that_owns_nothing_is_not_named(tmp_path, level):
    source = "struct t { int *p[300]; };\nvoid f(void)\n{\n  struct t b = undefined;\n  static int x;\n  b.p[0] = &x;\n}\n"
    assert not [d for d in _diags(tmp_path, source, level) if "lifetime" in d]
