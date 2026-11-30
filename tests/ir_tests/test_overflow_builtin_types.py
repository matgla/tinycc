"""__builtin_{add,sub,mul}_overflow (C23's ckd_add and friends) check their
argument types: a third argument that is no pointer crashed the compiler (a
bitwise test of VT_PTR let `int` through), and bool, enum, pointer or
floating results and operands were accepted and computed as integers.
__builtin_smul_overflow had a token and no parser case."""

import subprocess

import pytest

from cross_includes import INCLUDE_FLAGS, ROOT

TCC = ROOT / "armv8m-tcc"

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")


def _cc(tmp_path, body):
    src = tmp_path / "t.c"
    src.write_text(body)
    return subprocess.run(
        [str(TCC), *INCLUDE_FLAGS, "-ccompat", "-std=c23", "-c", "-O1", str(src), "-o", str(tmp_path / "t.o")],
        capture_output=True,
        text=True,
    )


HEAD = "enum E { A };\nstruct S { int x; };\n"
NOT_POINTER = "must be a pointer"
RESULT = "must point to an integer type other than bool and enumerations"
CONST = "points to a const object"
OPERAND = "operand of an overflow builtin must have an integer type"


@pytest.mark.parametrize("op", ["add", "sub", "mul"])
@pytest.mark.parametrize("decl, third, message", [
    ("int r = 0;", "r", NOT_POINTER),
    ("long long r = 0;", "r", NOT_POINTER),
    ("bool r;", "&r", RESULT),
    ("enum E r;", "&r", RESULT),
    ("int *r;", "&r", RESULT),
    ("float r;", "&r", RESULT),
    ("double r;", "&r", RESULT),
    ("struct S r;", "&r", RESULT),
    ("const int r = 0;", "&r", CONST),
])
def test_bad_result(tmp_path, op, decl, third, message):
    proc = _cc(tmp_path, HEAD + "int f(void) { %s return __builtin_%s_overflow(1, 1, %s); }\n" % (decl, op, third))
    assert proc.returncode == 1, (proc.returncode, proc.stderr)
    assert message in proc.stderr


@pytest.mark.parametrize("call", [
    "__builtin_add_overflow(1.0, 1, &r)",
    "__builtin_sub_overflow(1, 1.0f, &r)",
    "__builtin_mul_overflow(p, 1, &r)",
    "__builtin_add_overflow(1, p, &r)",
    "__builtin_add_overflow_p(1.0, 1, r)",
    "__builtin_mul_overflow_p(1, p, r)",
])
def test_bad_operand(tmp_path, call):
    proc = _cc(tmp_path, "int f(int *p) { int r = 0; return %s; }\n" % call)
    assert proc.returncode == 1, (proc.returncode, proc.stderr)
    assert OPERAND in proc.stderr


def test_good_types(tmp_path):
    """every integer type as result; bool, char and enum operands (gcc's too)"""
    types = ["char", "signed char", "unsigned char", "short", "unsigned short", "int", "unsigned",
             "long", "unsigned long", "long long", "unsigned long long"]
    body = HEAD + "typedef int I;\nint f(bool b, char c, enum E e, const I k, volatile short w) {\n int n = 0;\n"
    for i, t in enumerate(types):
        body += " %s r%d; n += __builtin_add_overflow(b, c, &r%d) + __builtin_mul_overflow(e, k, &r%d);\n" % (t, i, i, i)
    body += " volatile I v; n += __builtin_sub_overflow(w, 1u, &v) + __builtin_add_overflow_p(b, e, (short)0);\n"
    body += " int x; n += __builtin_sadd_overflow(1, 2, &x) + __builtin_ssub_overflow(c, w, &x) + __builtin_smul_overflow(k, w, &x);\n return n;\n}\n"
    proc = _cc(tmp_path, body)
    assert proc.returncode == 0, proc.stderr
    assert "warning" not in proc.stderr, proc.stderr
