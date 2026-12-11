# The `cleanup` function of a VLA receives the address of the base-pointer slot, not of the array

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-08 (Sonnet review of `try_call_scope_cleanup`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Same missing condition as `vla-address-of-gives-slot-address.md`, on a path that report does not cover: the cleanup
argument is built by `gaddrof` on the VLA symbol, not by `unary_take_address`.

## Reproducer
```c
#include <stdio.h>
static int seen;
__attribute__((noinline)) void done(void *p) { seen += *(int *)p; }
__attribute__((noinline)) void run(int n) { int a[n] __attribute__((cleanup(done))); a[0] = 42; }
int main(void) { run(5); printf("%d\n", seen); return 0; }
```

| | output |
|---|---|
| gcc, clang | `42` |
| tcc -O0 | `-2130706496` (judge `o0`, out/vla.c) |
| tcc -O1, -O2, -Os | `0` |

Run on QEMU (mps2-an505, `tcc_run`). out/vla2.c (a loop with `continue`, so the `leave_scope` path): hosts `33`,
tcc -O0 `-2097152156`, -O1/-O2/-Os `268457132`.

## Root cause
Pass: none (front end). source/frontend/gen/stmt/cleanup.c:309-313 (`try_call_scope_cleanup`), and the same code at
134-138 (`try_inline_cleanup_call`): `vset` + `gaddrof` on a VT_VLA symbol.
Not fixed by a fix confined to `unary_take_address` (the site of `vla-address-of-gives-slot-address.md`); a fix in a
shared helper could close both.
Missing condition: for a VLA, the address of the object is the base pointer loaded from its slot.
At a block's end the array has also been released already, see `vla-freed-before-block-end-cleanups.md`.

## Regression lock
none

## Likely fix
For `vs->type.t & VT_VLA`, pass the loaded slot value, in both paths.

**Fix complexity:** S
