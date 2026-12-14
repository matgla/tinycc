# ra:load_postinc / ra:store_postinc fuses over a label that only `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `ra_load_postinc_fuse`) · **Reported by:** claude-sonnet-5-5

## Summary

The fusion `D <- *P; ...; P <- P + #k` into `ldr D,[P],#k` (and the store twin) walks forward from the access and stops at a quad whose
`is_jump_target` is set. A label whose address is taken (`&&L`, reached by `goto *t`) is not flagged: `compact_nops` re-derives
`is_jump_target` from JUMP, JUMPIF and switch tables only. The add after the label is folded into the access above it, and the
computed-goto path, which skips the access, enters the label with P not incremented. Wrong code at -O1, -O2 and -Os. Not in the list of
open reports (the other label-address reports concern other passes).

## Reproducer

Program: ~/.cache/tinycc-review/batch3/ra_load_postinc_fuse/out/hit_f.c (store twin: hit_st.c; a loop shape: b1.c, function g).

```c
#include <stdio.h>
__attribute__((noinline)) int f(const int *p,int c){
  int a=0; void *t=&&L;
  if(c) goto *t;
  a=*p;
 L:
  p+=1;
  return a*10+*p;
}
int main(void){int v[4]={1,2,3,4};
 printf("%d\n",f(v,0)); printf("%d\n",f(v,1)); return 0;}
```

-O0 and clang (ASan, UBSan, -O2) and gcc -O2: `12` then `2`. tcc -O1, -O2, -Os: `12` then `1`. At -O1 the code is `ldr.w r2,[r0],#4` before
the label, and the `goto *t` path lands after it with r0 not advanced. The store twin: `2 9` / `2 1` wanted, `2 9` / `1 1` got.

## Root cause

`source/ir/regalloc_post.c`, `ra_load_postinc_fuse`, window loop at line 1655 (`if (jq->is_jump_target) break;`) and the same test at
1688/1750. The flag is the only entry test. `source/opt/flat/dce/compact_nops.c` (lines 181-205) rebuilds it without label-address targets; the
function never looks at `ir->func_has_label_addr` (compare `source/opt/ra/return_sink.c:258`).
Missing condition: a label whose address is taken is an entry to the window, so the fusion must not cross it (or not run in a function with `func_has_label_addr`).

## Regression lock

none.

## Likely fix

Return early from `ra_load_postinc_fuse` when `ir->func_has_label_addr` is set (as `return_sink` does), or make `compact_nops` keep the flag on
label-address targets, which fixes every pass that trusts the flag.

**Fix complexity:** S
