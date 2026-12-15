# lcs_init_var_state: a pre-loop store through an unknown pointer records the pointer itself as the stored constant

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-15 (Sonnet review of `lcs_init_var_state`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`*p = 0` where `p` is a VAR vreg holding a pointer that is not a known stack address is IR `V0***DEREF*** <-- #0 [STORE]`.
`lcs_init_var_state` does not take this as a write to memory. It reads the dest's vreg `V0` as the written register and sets
`st->vars[V0] = {known, value 0}`. The loop is then simulated with the pointer equal to 0.

## Reproducer

`out/l.c`:

```c
#include <stdio.h>
static int cell[4] = {9,9,9,9};
__attribute__((noinline)) int *get(int k){ return &cell[k&3]; }
__attribute__((noinline)) unsigned f(int k){
  int *p; unsigned x = 1; int i;
  *(p = get(k)) = 0;
  for (i = 0; i < 7; i++) x = x * 3 + (unsigned)p;
  return x - 1093u * (unsigned)p - 2187u;
}
int main(void){ unsigned r=f(1); printf("%u %d\n",r,cell[1]); return 0; }
```

| | output |
|---|---|
| hosts, tcc -O0, -O1 | `0 0` |
| tcc -O2, -Os | **`2147479276 0`** |
| tcc -O2, `TCC_DISABLE_PASS=ssa:loop_const_sim` | `0 0` |

IR before the pass: `CALL get --> V0`, `V0***DEREF*** <-- #0 [STORE]`, loop `V1 <-- T1 ADD V0`. After: the loop is replaced by
`V1 <-- #2187` (the value for V0 = 0). (Checked with `-dump-ir-passes=ssa:loop_const_sim` at -O2: `0002: CALL ... --> V0`, `0003: V0***DEREF*** <-- #0 [STORE]`,
`0007: V1 <-- #2187 [ASSIGN]`.) Not the same cause as lcs-preloop-store-to-var-keeps-old-constant.md (that one is the
STACKOFF branch at 1160-1224 leaving a VAR slot stale; here the DEREF store falls through to the def code).

## Root cause

Pass: `ssa:loop_const_sim`, function `lcs_init_var_state`, source/opt/flat/loop/const_sim.c 1226-1303.

The STORE with `d.is_lval` through a pointer whose slot is not a known stack address (1238 false) does not `continue`; it falls to
1273-1293, which treats `irop_get_vreg(d)` as the register being defined. For a STORE with a DEREF dest, the vreg is only the
address; the instruction writes memory. 1297-1303 then sets the pointer's slot to the immediate.

Missing condition: a STORE whose dest is an lval of a vreg (a store through the vreg) defines no vreg: it must not update that
vreg's slot, and it may write any memory slot whose address is not known (clobber or demote all `mem` slots).

## Regression lock

None.

## Likely fix

After the `aslot->known && aslot->is_addr` block, if `q->op == TCCIR_OP_STORE && d.is_lval` (and d is not a stack slot), demote all
mem slots (`mem_flow_unsafe[m] = 1`) and `continue`.

**Fix complexity:** S
