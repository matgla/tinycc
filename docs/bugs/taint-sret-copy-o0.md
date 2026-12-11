# -Wtainted-format: struct returned by value loses taint at -O0 but not at -O1 (sret pointer lives in a frame slot)

**Status:** open · **Severity:** correctness (false negative of -Wtainted-format) · **Found:** 2026-12-03 (review of taint.c tf_encode) · **Reported by:** claude-sonnet-5-5

## Summary
mk() writes the struct through the hidden result pointer, which at -O0 is saved with 'StackLoc[-4] <-- P0 [STORE]' and reloaded; the encoder does not map that slot to the parameter, so the summary of mk writes nothing into parameter 0. Diagnostic differs between -O0 and -O1.

## Reproducer
Program: out/v3.c (needs out/pre.h)

```
#include "pre.h"
struct S { int a; int b; char *f; };
static struct S mk(char *f){ struct S s; s.a=0; s.b=0; s.f=f; return s; }
int main(void){ struct S s = mk(getenv("X")); return printf(s.f); }
```

Command: `/home/mateusz/repos/yasos.zig/libs/tinycc/armv8m-tcc -ccompat -Wtainted-format -O0 -c out/v3.c -o /dev/null`

Output: no diagnostic at -O0; one warning at -O1 and -O2 (out/v3.c). out/u2.c is the 2-word variant

## Root cause
(hypothesis from the IR dump, not confirmed by a patch)
source/ir/taint.c: tf_encode 1034-1045 / tf_op 731-732: a store of P0 to StackLoc[-4] (not a declared object in taint_fobjs, so tf_frame gives id=nfobj, an anonymous location) and the later reload `T6 <-- StackLoc[-4]` are not connected, so the store through T6 is a write through an unknown pointer.

Missing condition: an untracked frame slot that holds a parameter must carry the parameter's mask on reload

## Regression lock
none

## Likely fix
register compiler-made frame slots (sret pointer, spilled parameters) in taint_fobjs or alias them to the parameter slot in tf_frame

**Fix complexity:** M
