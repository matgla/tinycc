# local_only_body_elide takes a pointer loaded from a local object for a pointer into the frame

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of tcc_ir_opt_local_only_body_elide) · **Reported by:** claude-sonnet-5-5

## Summary

At -O2 and -Os a function that stores through a pointer which it first read back from its own frame (an address-taken parameter, a local array or struct of pointers) is emptied to `return 0`. The store into the caller's object is lost.

## Reproducer

Files: `out/b1.c` (store), `out/b5.c` (memset), `out/b6.c` (pointer + offset); all judged "hit".

```c
#include <stdio.h>
int G[2];
__attribute__((noinline)) int f(int *p){ int **pp=&p; **pp = 7; return 0; }
int main(void){ f(&G[0]); printf("%d\n",G[0]); return 0; }
```

clang/gcc/tcc -O0, -O1: `7`. tcc -O2, -Os: `0`. b5 (`memset(*pp,1,4)`): `16843009` vs `0`. b6 (`int *q=*pp+1; *q=7`): `7` vs `0`.

IR before the pass (b1):

```
V0 <-- &P0
T0 <-- V0 [ASSIGN]
T1 <-- T0***DEREF*** [ASSIGN]      <- a LOAD of the value stored in the frame slot
T1***DEREF*** <-- #7 [STORE]
RETURNVALUE #0
```

## Root cause

`source/opt/flat/dce/body_essential.c: tcc_ir_opt_local_only_body_elide`, pass 1 (lines 1221-1252), through `lob_is_local_ptr_op` (line 36). The ASSIGN/STORE/ADD/SUB/MLA cases mark the destination TEMP as a local-frame pointer when the source operand is a marked TEMP, without looking at `is_lval` of that operand. An lval source is a load through the marked TEMP: it yields the value held in the frame, which can be any pointer (here the caller's `p`). The same helper is used for the PARAM of a memset/memcpy first argument (line 1325), with the same hole.

Missing condition: a source operand that is a dereference (`is_lval`) of a local pointer is not itself a local pointer.

## Regression lock

none known.

## Likely fix

In pass 1 (ASSIGN/STORE, ADD, SUB, MLA operands) and in pass 2b, count a TEMP operand only when `!op.is_lval`; keep the is_lval form only for the destination of a STORE in pass 2a (add a parameter to `lob_is_local_ptr_op`, or test `is_lval` at the callers).

**Fix complexity:** S
