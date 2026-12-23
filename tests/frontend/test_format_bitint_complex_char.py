"""-Wformat: a _BitInt or _Complex char argument is no int and no char.

fmt_type_ok promoted _BitInt(8) / _BitInt(16) to int, fmt_int_match compared
only the base type, and the %s / %hhd tests took any VT_BYTE pointee, so
`printf("%d", (_BitInt(8))x)` and `%s` with a `_Complex char *` went through.
"""

import subprocess

import pytest

from conftest import _find_compiler

PROTOS = """int myp(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int mys(const char *fmt, ...) __attribute__((format(scanf, 1, 2)));
"""


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def warned_lines(tcc, tmp_path, body, params):
    src = tmp_path / "f.c"
    src.write_text(PROTOS + "void test(" + params + ")\n{\n" + body + "\n}\n")
    r = subprocess.run([tcc, "-ccompat", "-c", "-Wformat", "-o", str(tmp_path / "f.o"), str(src)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return sorted(int(l.split("f.c:", 1)[1].split(":")[0]) for l in r.stderr.splitlines() if "warning:" in l)


BITINT = "_BitInt(8) b8, _BitInt(8) *b8p, _BitInt(32) b32, _BitInt(32) *b32p"


def test_bitint_arguments_are_warned(tcc, tmp_path):
    w = warned_lines(tcc, tmp_path, """    myp("%s", b8p);
    myp("%d", b8);
    myp("%d", b32);
    mys("%hhd", b8p);
    mys("%d", b32p);""", BITINT)
    assert w == [5, 6, 7, 8, 9], w


def test_complex_char_pointer_is_warned(tcc, tmp_path):
    w = warned_lines(tcc, tmp_path, """    myp("%s", ccp);
    mys("%hhd", ccp);
    mys("%s", ccp);""", "_Complex char *ccp")
    assert w == [5, 6, 7], w


def test_plain_chars_and_ints_are_quiet(tcc, tmp_path):
    w = warned_lines(tcc, tmp_path, """    myp("%s", cp);
    myp("%s", ucp);
    myp("%d", c);
    myp("%d", s);
    mys("%hhd", scp);
    mys("%s", cp);
    mys("%d", ip);""", "char *cp, unsigned char *ucp, signed char *scp, char c, short s, int *ip")
    assert w == [], w
