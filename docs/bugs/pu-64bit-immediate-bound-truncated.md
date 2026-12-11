# x86_64 -O2: the partial unroller truncates a 64-bit constant loop bound to 32 bits (`i < 5000000020LL` becomes `705032724`): the loop never ends

**Status:** open · **Severity:** correctness (miscompile: hang) · **Found:** 2026-12-11 (Sonnet review of `pu_match`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
On x86_64 (`PTR_SIZE == 8`) `pu_int_btype_ok` accepts a 64-bit counter, and `pu_match` accepts any immediate bound
(`irop_is_immediate(cb)`, loop_unroll_partial.c:611; `pu_invariant` takes an `IROP_TAG_I64` immediate on purpose,
line 327). When the trip distance is not exact, `pu_rewrite` materialises
the bound with `pu_imm(irop_get_imm64_ex(ir, n), bt)` (line 969), and `pu_imm` builds an IMM32 from `(int32_t)v`
(line 88). A bound above 2^31 is cut to its low word: the distance `n - E` goes negative, the unrolled loop's limit is
wrong and the loop runs forever. The same loop with the bound in a register is right.

## Reproducer
`out/b1.c` (also `out/a3.c`, function f1):
```c
#include <stdio.h>
__attribute__((noinline)) long long f1(long long s){ long long c=0; for(long long i=s;i<5000000020LL;i+=4){ c+=i&255; } return c; }
int main(void){
 printf("%lld\n", f1(5000000000LL));
 return 0;}
```

| | output |
|---|---|
| gcc, clang (-m32 and the 64-bit ASan build) | `40` |
| x86_64-tcc -O0, -O1, -Os | `40` |
| x86_64-tcc -O2 | nothing: killed by the 10 s timeout |
| x86_64-tcc -O2, `TCC_DISABLE_PASS=ssa:loop_unroll_partial` | `40` |

The pack is judged in x86_64 mode (the partial unroller is not on by default on ARM: `opt_unroll_loops`, libtcc.c:5348-5350,
and `pu_int_btype_ok` takes only INT32 there, so ARM cannot reach this). With `long long n` passed as an argument instead of the constant, -O2 prints
`40`.

## Root cause
Pass: `ssa:loop_unroll_partial` (disabling it fixes the program).
`x86_64-tcc -O2 -dump-ir-passes=ssa:loop_unroll_partial` shows the preheader the pass writes:
```
0002: CMP V1,#5000000020
0004: T6 <-- #705032724 [ASSIGN]
0005: T7 <-- T6 SUB V1
0006: CMP T7,#16
```
- source/opt/ssa/loop/loop_unroll_partial.c:969: `pu_emit(&w, TCCIR_OP_ASSIGN, tn, pu_imm(irop_get_imm64_ex(ir, n), bt), ...)`
- loop_unroll_partial.c:86-88: `pu_imm` returns `irop_make_imm32(-1, (int32_t)v, bt)` for any `bt`, INT64 too.
Missing condition: `pu_match` (lines 610-611) must refuse an immediate bound that does not fit in int32 when it cannot
be emitted as a 64-bit immediate, or `pu_imm` must make a 64-bit immediate for an INT64 value outside int32.

## Regression lock
none

## Likely fix
Have `pu_imm` emit a 64-bit immediate (the pool's I64 form, as `irop_get_imm64_ex` reads) when `bt` is INT64 and the
value does not fit in int32; or reject such a bound in `pu_match`. The other `pu_imm` calls (step multiples at 778,
826, 947, 991, 1022) take small values bounded by PU_MAX_STEP and the unroll factor.

**Fix complexity:** S
