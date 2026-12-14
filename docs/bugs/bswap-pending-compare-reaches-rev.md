# `__builtin_bswap32/64` of `a && b` or `(unsigned)(a > b)` reverses the wrong register

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (review of `gen_bswap`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`gen_cast` from int to unsigned int leaves a pending VT_CMP / VT_JMP value as it is, and `gen_bitop1(TCCIR_OP_REV)`
puts REV on it without materialising the 0/1. Same condition as
`bit-builtin-argument-pending-compare-not-materialised.md`, on the REV path that report does not cover.

## Reproducer
```c
#include <stdio.h>
#define NI __attribute__((noinline))
NI unsigned f6(int a,int b){ return __builtin_bswap32(a<b) ^ __builtin_bswap32(a||b); }
NI unsigned h6(int a,int b){ unsigned x=__builtin_bswap32(a&&b); return x; }
NI unsigned long long g7(int a,int b){ return __builtin_bswap64((unsigned)(a>b)); }
int main(void){ printf("%x\n",f6(1,2)); printf("%x\n",h6(1,2)); printf("%llx\n",g7(2,1)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `0 1000000 100000000000000` |
| tcc -O0, -O1 (judge `o0`) | `3000000 2000000 200000000000000` |

Program: `out/f.c`.

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp2.c:208-210 and :244/:268, `gen_bswap` (emitter:
misc.c:83-91 `gen_bitop1`).
Missing condition: a pending VT_CMP / VT_JMP operand is turned into a value before REV takes it.

## Regression lock
none

## Likely fix
`gv(RC_INT)` before `tcc_ir_put` in `gen_bitop1` (covers clz/rbit users too).

**Fix complexity:** S

## Second way
yasc's `@bswap(x)` (source/frontend/gen/builtin/misc.c:971-994, `unary_at_builtin`) reaches the same `gen_bswap`
(misc.c:991, source/frontend/gen/builtin/fp2.c:145) and the same REV emitter as `__builtin_bswap32`: a pending
VT_CMP operand of 4 bytes (`a > b` as int, or cast to `uint32_t`, which `gen_cast` leaves pending) gets REV without its
0/1 being materialised. The 2-byte (`(uint16_t)(a && b)`) and 8-byte (`(uint64_t)(a > b)`) forms print right here,
the 16-bit one presumably because its cast to a narrower type materialises the value first (inference, not traced).

```c
#include <stdio.h>
#include <stdint.h>
__attribute__((noinline)) uint32_t f1(int a, int b) { return @bswap((uint32_t)(a > b)); }
__attribute__((noinline)) int32_t f2(int a, int b) { return @bswap(a > b); }
int main(void)
{
  printf("%x %x\n", (unsigned)f1(1, 2), (unsigned)f2(1, 2));
  printf("%x %x\n", (unsigned)f1(2, 1), (unsigned)f2(2, 1));
  return 0;
}
```

| | output |
|---|---|
| expected (no host builds `@bswap`; the C meaning) | `0 0` / `1000000 1000000` |
| tcc -O0, -O1 | `1000000 1000000` / `2000000 2000000` |

Programs: `out/bs.c` (tcc_run at -O0 and -O1), `out/m1.c` (judge `o0`, stated output, `cmpsw(1, 2)`).
The fix the report proposes (`gv(RC_INT)` before `tcc_ir_put` in `gen_bitop1`) covers this path too; a regression
test should include `@bswap((uint32_t)(a > b))`.
