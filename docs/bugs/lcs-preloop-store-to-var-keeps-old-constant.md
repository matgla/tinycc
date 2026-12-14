# lcs_init_var_state: a pre-loop STORE to a local variable leaves its earlier constant in the VAR slot

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `lcs_init_var_state`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`V0 <-- #7 [STORE]` (here made from `*p = 7` with `p = &x`) takes the memory-slot branch and `continue`s. The VAR slot of `V0`
still holds the constant of the earlier `V0 <-- #1 [ASSIGN]`, and the loop is simulated with 1.

## Reproducer

`out/pst.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c) {
  int x = 1, s = 0, i;
  int *p = &x;
  *p = 7;
  for (i = 0; i < 5; i++) s = (s ^ (s << 1)) + x;
  return s;
}
int main(void) { printf("%d\n", f(0)); printf("%d\n", f(1)); return 0; }
```

| | output |
|---|---|
| hosts, tcc -O0, -O1 | `167 167` |
| tcc -O2, -Os | **`41 41`** |
| tcc -O2, `TCC_DISABLE_PASS=ssa:loop_const_sim` | `167 167` |

The judge names `ssa:loop_const_sim`. IR before the pass has
`V0 <-- #1 [ASSIGN]` ... `V0 <-- #7 [STORE]`; after it `V1 <-- #41`.

## Root cause

Pass: `ssa:loop_const_sim`.

`source/opt/flat/loop/const_sim.c`, `lcs_init_var_state`, 1160-1224: the branch for a STORE to a STACKOFF local updates only
`st->mem[]`. The `st->vars[]` slot of the destination vreg is neither set nor cleared.

Missing condition: every instruction that writes a VAR updates or forgets that VAR's slot.

## Regression lock

None.

## Likely fix

In that branch, if `irop_get_vreg(d)` is a VAR, do not `continue` before updating its slot (fall through to the VAR/TEMP slot code from line 1273 on, which
handles STORE and honours `var_flow_unsafe`). Note 1189-1213: for an address source it already writes the slot, but the immediate
and unknown sources do not.

**Fix complexity:** S

## Second way


**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (found while reviewing `ld_step`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

After `mem_inline` the IR is `V0 <- #0 [ASSIGN]; V0 <- #16843009 [STORE]; loop while V0 != 0`. The simulator starts with V0 = 0 and deletes the loop.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
NI int h(void){ int v = 0; __builtin_memset(&v, 1, sizeof v); int c=0; while (v != 0) { c++; v = 0; } return c; }
int main(void){ printf("%d\n", h()); return 0; }
```

File `out/h.c`. Hosts and -O0: `1`. -O2, -Os: `0`. With TCC_DISABLE_PASS=ssa:loop_const_sim: correct output (verified at -O1/-O2). IR dump: the loop disappears after `ssa:loop_const_sim`.

## Root cause

source/opt/flat/loop/const_sim.c: `lcs_init_var_state`, lines 1160-1220 (by reading): a STORE with a local STACKOFF lval destination updates only the memory map and `continue`s; when the destination is a VAR vreg its VAR slot keeps the old value.

Missing condition: a STORE naming a VAR vreg redefines that VAR's slot.

## Regression lock

none

## Likely fix

In that branch, when the destination vreg is a VAR, set its slot from the source (known only for an immediate covering the whole variable), else mark it unknown.

**Fix complexity:** S
