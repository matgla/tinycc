"""-Woverflow for constant arithmetic on a signed _BitInt(N), N not 32 or 64.

fe_check_overflow only knew 32 and 64 bits, so `(_BitInt(8))100 + (_BitInt(8))100`
was checked against the 64-bit range and never warned.
"""

import subprocess

import pytest

from conftest import _find_compiler


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def warnings(tcc, tmp_path, body):
    src = tmp_path / "b.c"
    src.write_text("void test(void)\n{\n" + body + "\n}\n")
    r = subprocess.run([tcc, "-ccompat", "-c", "-Woverflow", "-o", str(tmp_path / "b.o"), str(src)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return [l.split("b.c:", 1)[1] for l in r.stderr.splitlines() if "warning:" in l]


def test_overflowing_bitint_constants_warn(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """    _BitInt(2) b2 = (_BitInt(2))1 + (_BitInt(2))1;
    _BitInt(8) b8 = (_BitInt(8))100 + (_BitInt(8))100;
    _BitInt(16) b16 = (_BitInt(16))30000 + (_BitInt(16))30000;
    _BitInt(40) b40 = (_BitInt(40))(1LL << 38) + (_BitInt(40))(1LL << 38);
    _BitInt(8) m8 = (_BitInt(8))(-100) - (_BitInt(8))100;
    _BitInt(12) x12 = (_BitInt(12))100 * (_BitInt(12))100;
    _BitInt(56) x56 = (_BitInt(56))(1LL << 40) * (_BitInt(56))(1LL << 40);
    (void)b2; (void)b8; (void)b16; (void)b40; (void)m8; (void)x12; (void)x56;""")
    assert [x.split(":")[0] for x in w] == ["3", "4", "5", "6", "7", "8", "9"], w
    assert "'_BitInt(8)'" in w[1] and "results in '-56'" in w[1], w


def test_bitint_constants_that_fit_are_quiet(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """    _BitInt(8) a = (_BitInt(8))100 + (_BitInt(8))27;
    _BitInt(8) b = (_BitInt(8))(-100) - (_BitInt(8))28;
    _BitInt(12) c = (_BitInt(12))40 * (_BitInt(12))50;
    _BitInt(40) d = (_BitInt(40))(1LL << 37) + (_BitInt(40))(1LL << 37);
    unsigned _BitInt(8) u = (unsigned _BitInt(8))200 + (unsigned _BitInt(8))100;
    (void)a; (void)b; (void)c; (void)d; (void)u;""")
    assert w == [], w


def test_bitint_division_overflow(tcc, tmp_path):
    w = warnings(tcc, tmp_path, """    _BitInt(8) q = (_BitInt(8))(-128) / (_BitInt(8))(-1);
    (void)q;""")
    assert len(w) == 1 and "'_BitInt(8)'" in w[0], w
