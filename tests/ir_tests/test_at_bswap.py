"""@bswap(x): the bytes of x reversed (source/frontend/gen/builtin/misc.c).

Sized and typed by the operand itself, before promotion (Zig's @byteSwap): a
uint16_t is one rev16 and stays uint16_t, an int16_t stays signed, a uint64_t
is two revs with no __bswapdi3 call (REV64 on the register pairs: no push, no
split), a one-byte integer is itself.  A halfword is rev + lsr #16, so no
uxth is needed on either side of it.  Constants
fold, also in a static initializer.  Runtime results: 913_at_bswap.c.
"""

import pytest

from test_at_min_max import LEVELS, TCC, _compile, _errors, _insns

pytestmark = pytest.mark.skipif(not TCC.exists(), reason="needs armv8m-tcc")

SRC = r"""
#include <stdint.h>
uint16_t b16(uint16_t x) { return @bswap(x); }
uint32_t b32(uint32_t x) { return @bswap(x); }
uint64_t b64(uint64_t x) { return @bswap(x); }
uint8_t b8(uint8_t x) { return @bswap(x); }
uint32_t w16(uint32_t x) { return __builtin_bswap16(x); }
uint64_t l64(const uint64_t *p) { return @bswap(*p); }
"""

REV = ("rev", "rev.w")


@pytest.mark.parametrize("opt", LEVELS)
def test_code(tmp_path, opt):
    proc, obj = _compile(tmp_path, SRC, opt, "-fno-pic", "-mno-sb-relative-got")
    assert proc.returncode == 0, proc.stderr
    b16, b32, b64, b8, w16, l64 = (_insns(obj, f) for f in ("b16", "b32", "b64", "b8", "w16", "l64"))
    assert sum(i in REV for i in b16) == 1 and "rev16" not in b16, b16
    assert sum(i in REV for i in b32) == 1, b32
    assert sum(i in REV for i in b64) == 2 and not any(i.startswith("b") and i not in ("bx",) for i in b64), b64
    assert not any(i.startswith("rev") for i in b8), b8
    # the 32-bit operand of bswap16 is used as it is: no extension before or after
    assert not any(i.startswith(("uxth", "ubfx", "lsl")) for i in w16), w16
    if opt != "-O0":
        # straight on the register pairs: r0:r1 -> r0:r1 is rev, rev, mov
        assert b64 == ["rev", "rev", "mov", "bx"], b64
        assert not any(i.startswith(("push", "mov")) for i in l64), l64


def test_types_and_constants(tmp_path):
    body = r"""
#include <stdint.h>
_Static_assert(sizeof(@bswap((uint16_t)1)) == 2, "uint16_t stays 2 bytes");
_Static_assert(sizeof(@bswap((uint64_t)1)) == 8, "uint64_t stays 8 bytes");
_Static_assert(_Generic(@bswap((int16_t)1), int16_t: 1, default: 0), "int16_t stays int16_t");
_Static_assert(_Generic(@bswap((const uint32_t)1), uint32_t: 1, default: 0), "qualifiers dropped");
_Static_assert(@bswap((uint32_t)0x11223344) == 0x44332211, "folds");
_Static_assert(@bswap((uint16_t)0xabcd) == 0xcdab, "folds 16");
_Static_assert(@bswap((int16_t)0x80) == (int16_t)0x8000, "keeps the sign");
_Static_assert(@bswap(0x0102030405060708ull) == 0x0807060504030201ull, "folds 64");
static const uint32_t g = @bswap((uint32_t)0x01020304);
"""
    proc, _ = _compile(tmp_path, body)
    assert proc.returncode == 0, proc.stderr


ERR = "@bswap needs an integer operand (not a bit-field, bool, enum or pointer)"


@pytest.mark.parametrize(
    "body,err",
    [
        ("float f(float x) { return @bswap(x); }", ERR),
        ("_Bool f(_Bool x) { return @bswap(x); }", ERR),
        ("int *f(int *p) { return @bswap(p); }", ERR),
        ("struct s { unsigned a : 8; }; int f(struct s v) { return @bswap(v.a); }", ERR),
        ("enum e { A }; enum e f(enum e x) { return @bswap(x); }", ERR),
        ("int g; static unsigned x = @bswap((unsigned)g);", "initializer element is not constant"),
    ],
)
def test_rejected(tmp_path, body, err):
    proc, _ = _compile(tmp_path, body)
    assert err in _errors(proc), proc.stderr


def test_yasc(tmp_path):
    body = (
        "module t;\n"
        "export public { unsigned long long f(unsigned long long x); }\n"
        "unsigned long long f(unsigned long long x) { return @bswap(x); }\n"
    )
    proc, obj = _compile(tmp_path, body, "-O1", "-fno-pic", "-mno-sb-relative-got", name="t.yc")
    assert proc.returncode == 0, proc.stderr
    assert sum(i in REV for i in _insns(obj, "f")) == 2


@pytest.mark.parametrize("opt", ["-O1", "-O2", "-Os"])
def test_constant_through_a_variable_folds(tmp_path, opt):
    """A REV64 / bswap16 whose operand cprop makes constant folds (fold_rev64,
    fold_bitop1): no rev at run time."""
    body = r"""
#include <stdint.h>
uint64_t k64(void) { uint64_t c = 0x0102030405060708ull; return @bswap(c); }
uint32_t k16(void) { uint32_t c = 0x1234; return __builtin_bswap16(c); }
"""
    proc, obj = _compile(tmp_path, body, opt, "-fno-pic", "-mno-sb-relative-got")
    assert proc.returncode == 0, proc.stderr
    for f in ("k64", "k16"):
        assert not any(i.startswith("rev") for i in _insns(obj, f)), (f, _insns(obj, f))
