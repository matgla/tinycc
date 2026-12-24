"""Implied warnings and the options that adjust them.

-Wextra with -Wall brings the unused parameters, but not after an explicit
-Wno-unused (gcc); -Wconversion brings -Wsign-conversion, also when
-Wno-error=sign-conversion came before it (that one only says the warning is
not an error).
"""

import subprocess

import pytest

from conftest import _find_compiler

UNUSED = "int f(int x) { return 1; }\nint main(void) { return f(2); }\n"
SIGN = "int f(unsigned x) { return x; }\nint main(void) { return f(1u); }\n"


@pytest.fixture
def run(request, tmp_path):
    tcc = str(_find_compiler(request.config.getoption("--compiler")).resolve())

    def go(source, *flags):
        src = tmp_path / "t.c"
        src.write_text(source)
        r = subprocess.run([tcc, "-ccompat", "-c", *flags, str(src), "-o", str(tmp_path / "t.o")],
                           capture_output=True, text=True)
        return r
    return go


@pytest.mark.parametrize("flags", [("-Wextra", "-Wall", "-Wno-unused"), ("-Wno-unused", "-Wextra", "-Wall")])
def test_wno_unused_keeps_unused_parameter_quiet(run, flags):
    r = run(UNUSED, *flags)
    assert r.returncode == 0 and "unused parameter" not in r.stderr, r.stderr


def test_wextra_wall_still_warns_unused_parameter(run):
    r = run(UNUSED, "-Wextra", "-Wall")
    assert "unused parameter" in r.stderr, r.stderr


def test_wno_error_before_wconversion_still_warns(run):
    r = run(SIGN, "-Wno-error=sign-conversion", "-Wconversion", "-Werror")
    assert r.returncode == 0, r.stderr
    assert "may change the sign" in r.stderr, r.stderr


def test_wno_sign_conversion_stays_off(run):
    r = run(SIGN, "-Wno-sign-conversion", "-Wconversion")
    assert "may change the sign" not in r.stderr, r.stderr
