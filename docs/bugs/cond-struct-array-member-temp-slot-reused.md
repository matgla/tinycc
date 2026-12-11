# A second struct `?:` overwrites the temporary behind an earlier `(c ? a : b).arr`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `unary_member`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The result of a struct `?:` is copied into a temporary local. Taking an array member of it turns that local into an
address in a vreg, so nothing on the vstack names the slot any more. The next struct `?:` in the same full expression
gets the same slot and overwrites the first array while a pointer to it is still live (C11 6.2.4p8: it lives to the end
of the full expression).

## Reproducer
`out/s2.c`
```c
#include <stdio.h>
struct S { int arr[4]; long long l; };
__attribute__((noinline)) static struct S mk(int v) { struct S s = {{v, v+1, v+2, v+3}, v * 100LL}; return s; }
__attribute__((noinline)) static int two(const int *a, const int *b) { return a[1] * 1000 + b[2]; }
__attribute__((noinline)) static int run(int c) { struct S a = mk(10), b = mk(20); return two((c ? a : b).arr, (c ? b : a).arr); }
int main(void) { printf("%d\n", run(0)); printf("%d\n", run(1)); return 0; }
```
| build | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `21012` `11022` |
| armv8m-tcc -O0, -O1, -O2 | `11012` `21022` |

`out/r1.c` (the same `?:` pair among other temporaries): hosts `25064` `14376`, tcc -O0/-O1/-O2 `15064` `24376`.

The -O1 IR dump shows both struct copies
writing the same slot (`T3 <-- &?131070`, later `T6 <-- &?131070`).

## Root cause
Pass: none (front end; wrong at every level). The chain below is read from the source and the IR dump (an inference, not shown by a disabling run). `source/frontend/gen/expr/cond.c` (struct result, line 416) takes the slot with
`get_temp_local_var`. `source/frontend/gen/expr/unary.c:unary_member` line 947 calls `gaddrof`, which replaces the
`VT_LOCAL` temporary by a LEA vreg. `get_temp_local_var` (`value/load.c:66`) only sees slots that vstack entries still
name as `VT_LOCAL`/`VT_LLOCAL`.

Missing condition: a temporary struct's slot must stay reserved while an address derived from it can still be used,
that is to the end of the full expression.

## Regression lock
none

## Likely fix
In `cond.c`, give the struct result a slot that is not reused within the full expression (a fresh frame allocation, or
a pin like `pending_call_temp_slots` released at the end of the full expression).

Related (same weakness of `get_temp_local_var`, other producers): docs/bugs/complex-llong-const-cast-temp-slot-not-held.md, docs/bugs/chk-call-saved-arg-temp-slot-reused.md.

**Fix complexity:** S
