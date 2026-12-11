# shift_pair_to_ubfx reads an address-taken source after a call or store changed it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_shift_pair_to_ubfx`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`T1 = x SHL a; <call or store through a pointer>; T2 = T1 SHR b` is rewritten to `T2 = UBFX x` at the SHR's site.
When x's address is taken, the call or store changes x without naming its vreg, so the UBFX extracts from the new
value. Wrong at -O1, -O2 and -Os; -O0 is right.

## Reproducer
`out/min.c` (judge: hit):
```c
#include <stdio.h>
static unsigned *gp;
__attribute__((noinline)) static void touch(void) { *gp += 0x1111; }
static inline unsigned body(unsigned t) { touch(); return t >> 12; }
__attribute__((noinline)) static unsigned f(unsigned x)
{
  gp = &x;
  unsigned r = body(x << 8);
  printf("%u\n", x);
  return r;
}
int main(void) { printf("%u\n", f(0x12345678u)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `305424265 214375` |
| tcc -O0 | `305424265 214375` |
| tcc -O1, -O2, -Os | `305424265 214648` |

IR of `f` at -O1 (`-dump-ir`), after loop rotation: `T1 <-- P0 SHL #8; FUNCPARAMVOID; CALL touch; T2 <-- T1 SHR #12`.
After the optimizations: `CALL touch; R4(T3) <-- P0 UBFX #644` (lsb 4, width 20). The code reloads `x` from its slot
after `bl touch` and extracts from it (`ldr r0, [sp, #4]; ubfx r4, r0, #4, #20`).

A store through a pointer in place of the call fails the same way (`out/st2.c`, judge: hit; second line prints
`-205072` at -O1/-O2/-Os, hosts and -O0 `214375`):
```c
static inline int body(int t, unsigned *p, unsigned v) { *p = v; return t >> 12; }
unsigned *gp;
/* in f(unsigned x, unsigned v): */ gp = &x; int r = body((int)(x << 8), gp, v);
```
`out/s.c` (judge: hit) has more variants of the same fault.

## Root cause
Pass: post-RA micro-optimization `tcc_ir_opt_shift_pair_to_ubfx` (called from
source/backend/generators/regalloc.c:574 `run_post_ra_optimizations` at -O1 up; no TCC_DISABLE_PASS gate).
source/opt/flat/fusion/shift_pair_ubfx.c:104-123: the scan between the SHL and the SHR only refuses a jump, a jump
target, or an instruction whose destination vreg is T0 (line 117). A call or a store through a pointer that writes
T0's home in memory is not seen.
Missing condition: if T0 is address-taken (or volatile), nothing between the SHL and the SHR may write memory.

## Regression lock
none

## Likely fix
After line 99: if T0's live interval is `addrtaken` or `is_volatile` and
`!ir_xform_range_preserves_memory(ir, shl_idx, i)` (opt_xform.h, used this way by
source/opt/ssa/scalar/narrow.c:295 in `narrow_mull_lo`), skip. `barrel_shift.c:198-202` refuses every addrtaken or
volatile source; that is simpler.

**Fix complexity:** S
