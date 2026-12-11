# entry_store takes a store after `goto *p` for an entry-block store and forwards it to the read after the join

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_entry_store_prop`) · **Reported by:** claude-sonnet-5-5

## Summary
Phase 1 collects "entry stores" up to the first JUMP, JUMPIF or jump target. An IJMP (`goto *p`) stops nothing, and the labels it reaches are not marked as jump targets. A store in the arm after it counts as an entry store, though it runs on one path only. Wrong code at -O1, -O2 and -Os.
Not the bug of [sl_forward](sl-forward-computed-goto-label.md): `TCC_DISABLE_PASS=sl_forward` still gives the wrong result for w5.c.

## Reproducer
Program: `~/.cache/tinycc-review/batch3/tcc_ir_opt_entry_store_prop/out/w5.c`
```c
#include <stdio.h>
__attribute__((noinline)) int f(int k, int m){ int a[2]={1,2}; static void *t[2]; t[0]=&&A; t[1]=&&B; goto *t[k&1];
 A: a[0]=5; goto D;
 B: ;
 D: if (m) k += 3; else k -= 1;
 return a[0] + k; }
int main(void){ printf("%d %d\n", f(0,1), f(1,0)); return 0; }
```
clang, gcc, tcc -O0: `8 1`. tcc -O1, -O2, -Os: `8 5` (with `TCC_DISABLE_PASS=sl_forward`; without it the smaller w3.c gives `5 5` instead of `5 1`).

## Root cause
```
0008: IJMP T4
0009: StackLoc[-12] <-- #5 [STORE]      collected as an entry store (last write wins over #1)
...
0011: T3 <-- StackLoc[-12] [LOAD]       becomes T3 <-- #5
```
`source/opt/flat/memory/entry_store_prop.c`, `tcc_ir_opt_entry_store_prop`, Phase 1 loop (488-642): stops at `is_jump_target` (491) and at JUMP/JUMPIF (496), not at IJMP; the label of `A` has no `is_jump_target`. Phase 3c (1596-1620) then forwards the value (the read follows the store by index).

Missing condition: **the entry-block scan ends at an IJMP (and at any other instruction that leaves the block), not only at JUMP and JUMPIF**.

## Likely fix
`break` in Phase 1 on `TCCIR_OP_IJUMP` (and on SWITCH_TABLE, asm goto) like on JUMP.

**Fix complexity:** S
