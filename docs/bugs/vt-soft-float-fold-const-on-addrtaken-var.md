# value_tracking marks an address-taken variable constant after a soft-float fold, then substitutes the stale value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `vt_try_fold_soft_float`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When a folded soft-float helper call (`__aeabi_fmul`, ...) has an address-taken VAR as its destination,
`vt_try_fold_soft_float` records the variable as a constant through `vt_mark_dest_const`. The ASSIGN-immediate path
refuses to do that for an address-taken VAR (line 1453); the soft-float path does not. A later store through a pointer
to the variable does not invalidate it, and the next read gets the stale constant.

## Reproducer
`out/vt_softfloat_addrtaken.c` (also `out/a1.c`, function `f`), the judge's soft-float target:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int k)
{
  float x = (float)k;
  float y = 3.5f;
  x = y * 2.0f;      /* __aeabi_fmul(3.5, 2.0) -> V0 (x), folded: V0 marked const 7.0 */
  float *p = &x;
  *p = y + 1.0f;     /* store through the alias: x is now 4.5 */
  return (int)x;     /* the stale 7.0 is substituted */
}
int main(void) { printf("%d\n", f(3)); return 0; }
```

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `4` |
| tcc -O0 | `4` |
| tcc -O1, -O2, -Os | `7` (`f` is `movs r0, #7; bx lr`) |
| tcc -O1, -O2 with `TCC_DISABLE_PASS=value_tracking` | `4` |

## Root cause
Pass: `value_tracking`. `source/opt/flat/scalar/value_tracking.c`: `vt_try_fold_soft_float` (683) rewrites
`CALL __aeabi_fmul --> V0` to `V0 <-- #0x40e00000` and at line 713 calls `vt_mark_dest_const` (234-244), which does
`VT_SET_CONST` on any VAR destination. The ASSIGN-immediate path (1447-1462) first tests `is_addrtaken` (and
`has_control_flow && var_def_count > 1`); this path tests neither. The IR after value_tracking shows the store
`T0***DEREF*** <-- #4.5` kept and the final `__aeabi_f2iz(V0)` replaced by `T2 <-- #7`.
Inference (from reading, consistent with the IR): the address is held in a VAR (`V2 <-- &V0`, `T0 <-- V2`), which
`vt_step_lea` (1233) does not map (it needs a TEMP dest), so `vt_step_store` (1266) does not tie the store to V0; and
`vt_invalidate_addrtaken_consts` only drops VARs that `vt_step_store` put on its list. The other users of the helper
(`vt_fold_call_to_const`, line 316; `vt_try_fold_void_float_compare`, line 816) probably share the fault (not tried).

Missing condition: a folded call's VAR destination is tracked as a constant only if it is not address-taken (and not
multiply defined under control flow), as for an ASSIGN.

## Regression lock
none

## Likely fix
In `vt_mark_dest_const`, take `is_addrtaken` (and `var_def_count`/`has_control_flow`) and `VT_INVALIDATE` instead of
`VT_SET_CONST` in those cases, as the ASSIGN path does.

**Fix complexity:** S
