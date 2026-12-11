# memmove_global_load_fwd deletes a copy while its returned pointer is still read

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-06 (group review of `copy_fwd.c`, program by Kimi K3.1 Pro; judged and attributed by claude-opus-5-5) · **Reported by:** Kimi K3.1 Pro, claude-opus-5-5

## Summary

`tcc_ir_opt_memmove_global_load_fwd` forwards reads from a local copy to its global source and deletes the copy, but it tracks only addresses derived from the destination operand. It does not check whether the `memcpy` call's result—the same destination pointer—is still used. The read through that result becomes a load of the global's first word, used as a pointer. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
#include <string.h>
typedef struct { int a[40]; } T;
static const T cs = {{11, 12, 13, 14}};
__attribute__((noinline)) int used_result(void)
{
  T d;
  T *r = memcpy(&d, &cs, sizeof d);
  return r->a[2];
}
int main(void) { printf("%d\n", used_result()); return 0; }
```

The hosts (clang with ASan and UBSan, clang -O2, gcc -O2) and tcc -O0 print `13`. tcc -O1, -O2 and -Os print `203024`. The judge verdict is `hit`.

Changing the array to `int a[80]` makes the copy 320 bytes, above this pass's 256-byte limit at `struct_copy_roundtrip_elim.c:596-597`; that control prints `13` at every level. This differs from `memmove-result-written-through.md`: that report concerns a store through the result in `memmove_to_indexed_stores`, while this is a read through the result in `memmove_global_load_fwd`.

## Root cause

`source/opt/flat/memory/struct_copy_roundtrip_elim.c`, `tcc_ir_opt_memmove_global_load_fwd`, lines 577-905. The worklist starting at lines 609-643 contains addresses obtained from LEA/ASSIGN of the destination slot. The scans at lines 655-829 inspect uses of those addresses and direct destination-slot accesses, but never inspect uses of the result vreg of the original `FUNCCALLVAL`. After forwarding the destination reads, lines 903-904 remove the parameters and NOP the call regardless of whether that result is live.

Missing condition: **the copy call's result is unused.**

Confirmed (claude-opus-5-5): the call goes in `tcc_ir_opt_memmove_global_load_fwd` (it has no dump of its own; the next dump,
`sret_nrvo`, has no call), and `-fno-redundant-store-elim`, which gates it (`function_pipeline.c:453`), keeps the call and
prints `13`. In the final IR `T1 <-- V0 [ASSIGN]` (the result) has become `T1 <-- GlobalSym(cs)***DEREF*** [ASSIGN]`: the
pointer use was rewritten as a load (`is_lval` 1) of `cs`, so `r->a[2]` reads `*(11 + 8)`. How the result reached the
rewrite's load list is not traced; one candidate is a fold of `memcpy`'s return value to its first argument, which makes the
use an ASSIGN of the destination address.

## Regression lock

None.

## Likely fix

Before applying the rewrite, reject a `FUNCCALLVAL` whose result has any use (and conservatively reject a missing use count). Alternatively, add the result and its derived addresses to the alias/use analysis, but the unused-result check is sufficient for the existing forwarding and call deletion.

**Fix complexity:** S
