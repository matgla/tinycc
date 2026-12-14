# narrow_bfx_shift reads a parameter/variable source after it was reassigned between the shift and the field extract

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `narrow_bfx_shift`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`UBFX(T = x SHR/SAR #n, #lsb, #w) -> UBFX(x, #lsb+n, #w)` moves the read of `x` (the shift's source)
from the shift's position to the UBFX's position. Only the shift's result is required to be a single-use
TEMP; `x` itself, when it is a parameter or local variable vreg, may be assigned again between the two
instructions, and the rewritten extract then reads the new value. Wrong at -O1, -O2 and -Os; -O0 is right.

## Reproducer
`out/a2.c` (judge: hit; also `out/a1.c` function `h`):
```c
#include <stdio.h>
__attribute__((noinline)) unsigned h(unsigned x, unsigned k) {
  unsigned t = x >> 4;
  x = k;
  return ((t >> 3) & 0xff) + x;
}
int main(void) {
  printf("%u\n", h(0x12345678u, 0xabu));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (hosts) | `343` |
| tcc -O0 | `343` |
| tcc -O1 / -O2 / -Os | `172` |
| tcc -O1, `TCC_DISABLE_PASS=gen:narrow_ubfx` (or `ssa:narrow`) | `343` |

-O1 code of `h`: `mov r0, r1; ubfx r1, r0, #7, #8; adds r0, r1, r0` -- the field is extracted from `k`.
With `gen:narrow_ubfx` disabled: `lsrs r2, r0, #4; mov r0, r1; ubfx r1, r2, #3, #8` (right).

## Root cause
Pass: `ssa:narrow`, generator `gen:narrow_ubfx` (shown by the disabling runs).
`source/opt/ssa/scalar/narrow.c:narrow_bfx_shift`, lines 226-244: `PAIR(.single_use = 1)` only constrains the
shift's result; the guards (lines 236-241) test `psrc1` for 64-bit width only, and `RETIRE_PAIR(psrc1, 1)` +
`REWRITE(..., set_src1_ref(psrc1), ...)` (lines 243-244) re-read `psrc1` at the UBFX.
Missing condition: `psrc1`, when it is not a single-def TEMP (a PARAM or VAR vreg), is not redefined between the
shift and the extract.
(Inference, from the disassembly: the parameter vreg `x` is not renamed in the SSA form this generator sees, so the
`x = k` assignment writes the same vreg the rewritten UBFX reads.)
`narrow_shr` (line 49) has the same shape of guard (it excludes lval/local operands, not a reassigned PARAM/VAR
vreg); no program reached that path with a reassigned source, so it is not shown to be wrong.

## Regression lock
none

## Likely fix
In `narrow_bfx_shift` (and `narrow_shr`) require `psrc1` to be a TEMP vreg or an immediate (reject PARAM/VAR
vregs), or scan the instructions between the pair and `i` for a def of `psrc1`'s vreg (and for stores/calls if it
is address-taken).

**Fix complexity:** S
