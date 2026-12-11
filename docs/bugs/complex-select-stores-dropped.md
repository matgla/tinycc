# `c ? z : -z` on `_Complex float` drops the copy stores at -O1/-O2/-Os (cimagf gives 0)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of dce_dead_stackloc_stores; NOT that function) · **Reported by:** claude-sonnet-5-5

## Summary
The two stores that copy z into the frame slot of the select result (`StackLoc[-12]`, `StackLoc[-8]`) are gone between ra:umaal and ra:cmp_imm_swap, with a frame renumbering, while a PARAM still reads the slot; cimagf sees 0.

## Reproducer
Program: ~/.cache/tinycc-review/batch2/dce_dead_stackloc_stores/out/c2.c (simpler c1.c uses conjf)
```c
#include <stdio.h>
#include <complex.h>
__attribute__((noinline)) float f2(float x, float y, int c) { float _Complex z = x + y * I; float _Complex w = c ? z : -z; return cimagf(w); }
int main(void){ printf("%g\n", f2(2,5,0)); return 0; }
```
host (clang asan/-O2, gcc -O2) and tcc -O0: `-5`; tcc -O1, -O2, -Os: `0`.

## Root cause
Pass: not found. dce_dead_stackloc_stores is not it (gdb: it never calls ssa_opt_nop_instr in this compile); disabling ssa:dce, ra:cmp_imm_swap, ra:umaal, ra:struct_arg_split, ra:redundant_cmp, ra:licm, ssa:var_forward, ssa:copy_fwd, ssa:load_cse does not change the result. The IR dump labelled after ra:cmp_imm_swap is the first with the stores missing and the slots renumbered (-24 -> -16).
Missing condition: the later pass that merges or drops the slots does not see the PARAM read of the 8-byte complex slot as a read of both stores.

## Likely fix
Find the pass that renumbers the frame there (slot sharing or dead-slot elimination in the ra stage) and make it count a PARAM/struct-typed lval read as covering the whole complex value.

**Fix complexity:** M

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output. With each of 320 pass names switched off in turn the output stayed 0, so the fault is in no pass with a switch, or in more than one.
