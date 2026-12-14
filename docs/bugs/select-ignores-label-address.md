# The select pass takes an arm away although `goto *p` enters it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_opt_jumpif_invert`) · **Reported by:** claude-sonnet-5-5 (program), claude-opus-5-5 (cause)

## Summary
An arm of an `if` holds a label whose address is taken. The pass rewrites the arm and the indirect jump lands elsewhere. Wrong code at -O0
(first program) and at -O1, -O2, -Os (second).

## Reproducer
```c
#include <stdio.h>
volatile int sink;
__attribute__((noinline)) int g(int a, int b, int sel){
  static void *tab[1] = {&&B};
  int r = 0;
  if (sel) goto *tab[0];
  r = 3;
  if (a < b) { B: goto D; }
  r += 10;
  sink = r;
  D: r += 1000;
  return r;
}
int main(void){
 for(int a=0;a<3;a++)for(int b=0;b<3;b++)for(int s=0;s<2;s++) printf("%d ",g(a,b,s));
 puts("");return 0;}
```

Host: `1013 1000 1003 1000 ...`; tcc -O0: `1013 1010 1003 1010 ...`.

```c
#include <stdio.h>
volatile int sink;
__attribute__((noinline)) int g(int a, int b, int sel){
  static void *tab[2] = {&&B, &&C};
  int r = 0;
  if (sel) goto *tab[sel-1];
  r = 3;
  if (a < b) goto C;
  B: goto D;
  C: r += 10;
  sink = r;
  D: r += 1000;
  return r;
}
int main(void){
 for(int a=0;a<3;a++)for(int b=0;b<3;b++)for(int s=0;s<3;s++) printf("%d ",g(a,b,s));
 puts("");return 0;}
```

Host and tcc -O0: `1003 1000 1010 ...`; tcc -O1, -O2, -Os: `1003 1010 1010 ...`. Both are right with `TCC_DISABLE_PASS=select`.

## Root cause
`source/opt/flat/cfg/if_convert.c`, `tcc_ir_opt_select`. `jt_cnt` counts JUMP, JUMPIF and SWITCH_TABLE edges. A label reached by IJUMP is in none of them.
The line that rewrites these two shapes was not traced.

Missing condition: **no label whose address is taken lies in the rewritten arms**.

## Regression lock
None.

## Likely fix
Not tried. Count the labels of `label_pos` whose address is taken in `jt_cnt`, or return 0 for a function with an IJUMP. `asm goto` labels need the
same look. Same class: `jumpif-invert-ignores-label-address.md`.

**Fix complexity:** S

**Related:** `tcc_ir_opt_post_ra_forward_diamond` (if_convert.c) has the same gap, hidden today by this bug: fix both together (its review card, Open).
