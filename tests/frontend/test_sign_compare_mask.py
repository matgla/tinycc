"""-Wsign-compare is quiet when the signed operand cannot be negative: `x & C` (C >= 0).

The never-negative facts came from the -Wconversion records, made only under
-Wconversion: with -Wsign-compare or -Wextra alone `u < (c & 0x7f)` warned.
"""

import subprocess

import pytest

from conftest import _find_compiler

SOURCE = """\
int f(unsigned u, unsigned char c, int i)
{
  int r = 0;
  if (u < (c & 0x7f)) r++;
  if (u < (i & 0xff)) r++;
  return r;
}
int g(unsigned u, int i)
{
  return u < i;
}
"""


@pytest.fixture
def warnings(request, tmp_path):
    tcc = str(_find_compiler(request.config.getoption("--compiler")).resolve())
    src = tmp_path / "t.c"
    src.write_text(SOURCE)

    def go(*flags):
        r = subprocess.run([tcc, "-ccompat", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
                           capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        return [l for l in r.stderr.splitlines() if "different signedness" in l]
    return go


@pytest.mark.parametrize("flags", [("-Wsign-compare",), ("-Wextra",), ("-Wsign-compare", "-Wconversion")])
def test_masked_operand_is_not_negative(warnings, flags):
    lines = warnings(*flags)
    assert len(lines) == 1 and ":10:" in lines[0], lines  # only the plain `u < i`
