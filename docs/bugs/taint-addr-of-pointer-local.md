# -Wtainted-format misses a pointer local filled through its own address (char **q = &p; *q = getenv(..))

**Status:** open · **Severity:** correctness (false negative of -Wtainted-format) · **Found:** 2026-12-03 (review of taint.c tf_encode) · **Reported by:** claude-sonnet-5-5

## Summary
Storing a tainted pointer through the address of a pointer variable does not taint the variable; reading it through *q is reported, reading p is not. Same through a callee (void set(char **o, char *s){ *o = s; } set(&p, getenv(..))).

## Reproducer
Program: out/x3.c (needs out/pre.h)

```
#include "pre.h"
int main(void){ char *p = 0; char **q = &p; *q = getenv("X"); return printf(p); }
```

Command: `/home/mateusz/repos/yasos.zig/libs/tinycc/armv8m-tcc -ccompat -Wtainted-format -O0 -c out/x3.c -o /dev/null`

Output: no diagnostic; out/x4.c (printf(*q)) is reported; out/w2.c (callee variant) also silent; out/w1.c with a global gp is reported

## Root cause
(hypothesis from the IR dump, not confirmed by a patch)
source/ir/taint.c: tf_op (715-731) encodes `V1 <-- &V0` as {TK_SLOT, lval 0}, the same as a copy of the value; a write through that address lands in mem_write of BK_SLOT 'what V0 points to' (tl_of / op_fill 1423) and never in c->cur[V0]. The address of a pointer variable and the object it points to are conflated.

Missing condition: a non-lval vreg operand (address of a variable) must be told from a value copy in tf_op/ TOp, and a store through it must define the slot itself

## Regression lock
none

## Likely fix
give the address-of-slot operand its own TOp kind (or a flag) so the interpreter writes cur[slot]

**Fix complexity:** M
