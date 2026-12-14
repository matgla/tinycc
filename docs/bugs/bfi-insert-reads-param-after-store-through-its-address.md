# bitfield_insert_to_bfi moves the read of an address-taken parameter from the AND to the OR, over a call that writes the parameter

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_bitfield_insert_to_bfi`) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`(w & MASK) | ((f(&w) & 0xFF) << 4)` with a parameter `w` whose address is taken: the AND reads `w` before the call, and the call
writes `w` through the pointer. The pass turns the AND/SHL/OR into one `BFI w, v` at the place of the OR, so `w` is read after
the call. The result has the new `w` in the bits outside the field. Wrong code at -O1, -O2 and -Os; -O0 is right (the pass
does not run there).

The order of evaluation of the two operands of `|` is unspecified in C, but clang -O0/-O2 (ASan, UBSan), gcc -O2 and tcc -O0
all read `w` first and the judge calls the programs valid.

## Reproducer

`b1.c` (judge: **hit**):

```c
#include <stdio.h>
__attribute__((noinline)) unsigned setp(unsigned *p, unsigned x) { *p = 0xFFFFFFFFu; return x; }
__attribute__((noinline)) unsigned f(unsigned w, unsigned v)
{
  unsigned *p = &w;
  return (w & 0xFFFFF00Fu) | ((setp(p, v) & 0xFFu) << 4);
}
int main(void)
{
  printf("%08x\n", f(0x12345678u, 0xABCDu));
  return 0;
}
```

Output: hosts and tcc -O0 `12345cd8`; tcc -O1, -O2, -Os `fffffcdf`.

Same fault, other shapes (both judged **hit**):

- `b7.c`: no shift, field at bit 0: `(w & 0xFFFFFF00u) | (setp(p, v) & 0xFFu)`: want `123456cd`, got `ffffffcd` (-O1, -O2, -Os).
- `b8.c`: the pointer is a global set before the call (`gp = &w;`, callee does `*gp = 0u`), field at bit 20: want `1cd45678`,
  got `0cd00000`.

Controls, judged **same**: `b5.c` (clear mask 0xFF, the Thumb-2 gate at line 401 skips the pass), `b9.c` (the write
comes after the OR), `a1.c`..`a3.c` (the AND result goes through a local `t`, a VAR: the pass does not take it, line 381).

## Root cause

```
before the pass (b1.c)                after the pass
0000: V0 <-- &P0                      0000: V0 <-- &P0
0001: T0 <-- P0 AND #-4081            0001: NOP
0002: PARAM0[call_0] V0               0002: PARAM0[call_0] V0
0003: PARAM1[call_0] P1               0003: PARAM1[call_0] P1
0004: CALL setp --> T1                0004: CALL setp --> T1       writes P0
0005: T2 <-- T1 AND #255              0005: T2 <-- T1 AND #255
0006: T3 <-- T2 SHL #4                0006: NOP
0007: T4 <-- T0 OR T3                 0007: T4 <-- P0 BFI T2      reads the new P0
```

`source/opt/flat/scalar/bitfield.c`, `tcc_ir_opt_bitfield_insert_to_bfi`: the loop at 468-491 proves that `W` (`word_vr`) is
unchanged between the AND and the OR only by looking for an instruction whose destination is `word_vr` (line 484). A parameter
whose address is taken (`V0 <-- &P0`) is a vreg that a call or a store through a pointer also writes; neither has `P0` as
destination. The BFI reads `P0` at the OR.

Missing condition: **the word W is not a variable whose address is taken (or no call, store or asm lies between the AND and the OR when it is)**.

(`V`, the value, cannot have this problem: line 454 needs it to be a TEMP with a known bit range.)

## Regression lock

None.

## Likely fix

In the loop at 468-491, set `safe = 0` for an instruction that is a call, a store, `ASM` or a block copy when
`tcc_ir_vreg_flag_addrtaken_get(ir, word_vr)` is set; or refuse such a `word_vr` before the loop. The simplest: after line 407,
`if (tcc_ir_vreg_flag_addrtaken_get(ir, word_vr)) continue;`. (Check that the flag is already set when this pass runs; it is set
in `setup_register_allocation` for the setjmp case, and by the frontend for `&param`.)

**Fix complexity:** S
