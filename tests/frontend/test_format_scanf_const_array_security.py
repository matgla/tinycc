"""-Wformat: scanf writes through its pointers; -Wformat-security with a gap.

* scanf("%d" / "%s" / "%p") and printf("%n") given a pointer to a const object
  warn (they store into it), and scanf("%p") given a pointer to an array
  (`int (*)[4]`, a VT_PTR | VT_ARRAY type) warns.
* A non-literal format with no variadic arguments is a -Wformat-security
  warning also when a non-format parameter sits between the format and `...`:
  the test was `nb_args <= fmt_idx` where it is `nb_args < first`.
"""

import subprocess

import pytest

from conftest import _find_compiler

PROTOS = """int myp(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int mys(const char *fmt, ...) __attribute__((format(scanf, 1, 2)));
int myp_gap(const char *fmt, int tag, ...) __attribute__((format(printf, 1, 3)));
"""


@pytest.fixture
def tcc(request):
    return str(_find_compiler(request.config.getoption("--compiler")).resolve())


def warned_lines(tcc, tmp_path, body, params, *flags):
    src = tmp_path / "f.c"
    src.write_text(PROTOS + "void test(" + params + ")\n{\n" + body + "\n}\n")
    r = subprocess.run([tcc, "-ccompat", "-c", "-Wformat", *flags, "-o", str(tmp_path / "f.o"), str(src)],
                       capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return sorted(int(l.split("f.c:", 1)[1].split(":")[0]) for l in r.stderr.splitlines() if "warning:" in l)


def test_const_pointee_written_by_scanf_and_percent_n(tcc, tmp_path):
    w = warned_lines(tcc, tmp_path, """    mys("%d", cip);
    mys("%s", ccp);
    mys("%p", vcpp);
    myp("%n", cip);""", "const int *cip, const char *ccp, void * const *vcpp")
    assert w == [6, 7, 8, 9], w


def test_scanf_p_array_pointer(tcc, tmp_path):
    w = warned_lines(tcc, tmp_path, '    mys("%p", ap);', "int (*ap)[4]")
    assert w == [6], w


def test_writable_targets_are_quiet(tcc, tmp_path):
    w = warned_lines(tcc, tmp_path, """    mys("%d", ip);
    mys("%s", cp);
    mys("%p", vpp);
    mys("%ms", cpp);
    myp("%n", ip);
    myp("%s", ccp);
    myp("%d %p", 1, cvp);""", "int *ip, char *cp, void **vpp, char **cpp, const char *ccp, const void *cvp")
    assert w == [], w


def test_security_with_a_parameter_between_format_and_arguments(tcc, tmp_path):
    w = warned_lines(tcc, tmp_path, """    myp_gap(s, 42);
    myp_gap(s, 42, 1);
    myp(s);
    myp(s, 1);""", "char *s", "-Wformat-security")
    assert w == [6, 8], w
