"""`#pragma GCC diagnostic` with a numbered option: `-Warray-bounds=0` leaves
the warning off, a level on an option that takes none is not that option."""

import subprocess

import pytest

from fe_check_cases import TCC

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def diagnostics(tmp_path, source):
    c = tmp_path / "t.c"
    c.write_text(source)
    r = subprocess.run([str(TCC), "-ccompat", "-O2", "-c", str(c), "-o", str(tmp_path / "t.o")],
                       capture_output=True, text=True, timeout=60)
    assert r.returncode == 0, r.stderr
    return r.stderr


OUT_OF_BOUNDS = "int f(void) { int a[2] = {1, 2}; return a[5]; }\n"


def test_level_zero_is_off(tmp_path):
    assert diagnostics(tmp_path, '#pragma GCC diagnostic warning "-Warray-bounds=0"\n' + OUT_OF_BOUNDS) == ""


@pytest.mark.parametrize("option", ["-Warray-bounds", "-Warray-bounds=1", "-Warray-bounds=2"])
def test_level_is_on(tmp_path, option):
    assert "array subscript 5" in diagnostics(tmp_path, '#pragma GCC diagnostic warning "%s"\n' % option + OUT_OF_BOUNDS)


@pytest.mark.parametrize("option", ["-Wall=1", "-Wunused=1"])
def test_no_number_there(tmp_path, option):
    src = '#pragma GCC diagnostic warning "-Wunsupported"\n#pragma GCC diagnostic warning "%s"\n' % option
    said = diagnostics(tmp_path, src)
    assert "unknown" in said and "'%s'" % option in said
