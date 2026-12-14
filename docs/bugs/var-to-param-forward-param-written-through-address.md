# ssa:var_to_param_forward forwards an address-taken PARAM over a store through its address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `v2pf_forward_one`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`V <- P [STORE]` (here the binding of an inlined `float` parameter) is deleted and every use of V is replaced by P,
although P's address was taken and `*&P` is written between the copy and the use. A related open report,
var-forward-param-written-through-address.md, is about `ssa:var_forward`; this is `ssa:var_to_param_forward`.

## Reproducer
```c
#include <stdio.h>
static inline __attribute__((always_inline)) int in(float v, float *q, int c)
{
  *q = 9;
  int s = 1;
  if (c)
    s = 2;
  return (int)v * 10 + s + (int)*q * 1000;
}
__attribute__((noinline)) int h(float p, int c) { return in(p, &p, c); }
int main(void) { printf("%d\n", h(4.0f, 1)); return 0; }
```
| build | output |
|---|---|
| hosts (judge), tcc -O0 | `9042` |
| tcc -O1, -O2, -Os | `9092` |
| tcc -O1, -O2, -Os with `TCC_DISABLE_PASS=ssa:var_to_param_forward` | `9042` |

Judge verdict `hit`, irexec names `ssa:var_to_param_forward`. Program: out/k.c. out/i.c (`hit`) adds a second shape:
the write goes through a global pointer set to `&p` (`m()`, `8082` instead of `8022`); a write by a call (`k()`) is
caught by the call-barrier check.

IR before the pass (after `ssa:cprop`): `0000: T0 <- &P0; 0001: V0 <- P0 [STORE]; 0004: T0***DEREF*** <- 9.0f [STORE];
0009: PARAM0[call_1] V0` (the call is the float-to-int helper for `(int)v`). After it: 0001 is a NOP and 0009 reads `P0`.

## Root cause
source/opt/ssa/scalar/cprop.c:v2pf_forward_one (lines 1035-1077). `var_collect_facts` records address-taken status for
VARs only. A `stored_val` that is a PARAM is accepted by `v2v_is_safe_value` (line 1036), and the only check on what
happens between the def and the uses is for calls and asm (lines 1071-1076), not for stores.

Missing condition: a PARAM named by `stored_val` must not be address-taken and must not be written between the def and
any use.

The second half (a direct write `P <- x` between them) is also unchecked; no program reaching it was found.

## Regression lock
None.

## Likely fix
Next to the VAR test at line 1040, return 0 when `stored_vr` is a PARAM whose live interval is `addrtaken`
(`tcc_ir_vreg_flag_addrtaken_get`) or which is the destination of any instruction.

**Fix complexity:** S
