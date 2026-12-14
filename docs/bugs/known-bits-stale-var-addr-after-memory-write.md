# known_bits keeps "VAR holds &slot" after the VAR is overwritten through memory, and folds `*p` from the old slot

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `kb_cmp_fold_lval_operands`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)
**Fix complexity:** M

## Summary
`p = &a[1]` records `var_addr[p] = a+4`. The fact is dropped only by a later IR instruction whose destination is `p`
itself. A callee that gets `&p`, a callee writing through a saved `&p`, or a store `*pp = ...` changes `p`, but the
fact stays. A later `*p` in the same block is then read from `a[1]`'s known value.

## Reproducer
```c
#include <stdio.h>
int g = 9;
__attribute__((noinline)) void change(int **pp) { *pp = &g; }
__attribute__((noinline)) int f(int x) {
  int a[2];
  int *p = &a[1];
  change(&p);
  a[1] = 5;
  a[0] = x;
  if (*p == x) return 1;
  return a[0] + a[1];
}
int main(void) { printf("%d %d %d\n", f(9), f(5), f(1)); return 0; }
```
| build | output |
|---|---|
| hosts (gcc, clang), tcc -O0 | `1 10 6` |
| tcc -O1, -O2, -Os | `14 1 6` |
| tcc -O1, `TCC_DISABLE_PASS=sl_forward,known_bits` | `1 10 6` |

IR before `known_bits` at -O1 (`out/j.c`):
```
0000: V0 <-- Addr[StackLoc[-8]]
0001: T0 <-- &V0
0002: PARAM0[call_0] T0
0003: CALL GlobalSym(1591) CALL #1
0004: StackLoc[-8] <-- #5 [STORE]
...
0007: T2 <-- V0 [ASSIGN]
0008: CMP T2***DEREF***,P0
```
after `known_bits` line 0008 is `CMP #5,P0`, although the call at 0003 got `&V0`.

Variants with the same output: `out/k.c` (`gpp = &p; change();`), `out/o.c` (`*pp = &g[1];` in the same function,
no call), `out/l.c` (`p` is an asm `+r` operand). `o.c` and `l.c` are right with `known_bits` alone off; `j.c` and `k.c`
need both `known_bits` and `sl_forward` off.

## Root cause
`source/opt/flat/scalar/known_bits.c`: `var_addr[]` is written only by `kb_dest_track_var_addr` (line 903, called at
1431 for a non-lval VAR destination). `kb_store`, `kb_call` and `kb_barrier` never clear it. The stale fact is used
through `vreg_addr_lookup` / `kb_lval_stack_off` by `kb_cmp_fold_lval_operands` (line 1719).

Missing condition: `var_addr[V]` holds only while nothing can have written V, including a store through a pointer, a
call or an asm when V's address is taken.

`sl_forward` also miscompiles `j.c`/`k.c` on its own: with only `known_bits` or only `gen:kb_cmp` off the output stays
wrong. With `sl_forward` off it is still wrong, and with `sl_forward,gen:kb_cmp` off the judge no longer reports a hit.
The `sl_forward` side was not analysed.

## Regression lock
none

## Likely fix
Do not record `var_addr` for an address-taken VAR (or clear all such entries on a STORE through an unknown pointer, a
call and an asm). Check the same condition in `sl_forward`.
