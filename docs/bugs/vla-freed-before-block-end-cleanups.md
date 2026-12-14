# A block's VLAs are released before its cleanups run at the closing brace

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `try_call_scope_cleanup`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
At a block's normal end SP is restored first and the cleanup functions are called afterwards, so their frames
overwrite VLAs that are still alive.

## Reproducer
```c
#include <stdio.h>
struct H { int *p; int n; };
static int seen;
__attribute__((noinline)) void done(struct H *h)
{
  volatile int scratch[32];
  for (int i = 0; i < 32; i++) scratch[i] = -7;
  for (int i = 0; i < h->n; i++) seen += h->p[i];
}
__attribute__((noinline)) void run(int n)
{
  {
    int a[n];
    for (int i = 0; i < n; i++) a[i] = i + 1;
    struct H h __attribute__((cleanup(done))) = {a, n};
  }
}
int main(void) { run(8); printf("%d\n", seen); return 0; }
```

| | output |
|---|---|
| gcc, clang | `36` |
| tcc -O0 | `-56` (judge `o0`, out/vlaorder.c) |
| tcc -O1, -O2 | `268435908` |
| tcc -Os | `268435902` |

Levels run on QEMU with `tcc_run`. The cleanup receives `&h` (not a VLA), so this is not `cleanup-of-vla-gets-slot-address.md`.

## Root cause
Pass: none (front end). source/frontend/gen/stmt/block.c:89-93, `prev_scope`: `vla_leave(o->prev)` comes before
`block_cleanup(o->prev)`. `leave_scope` (break/continue/return) has the right order. (The order is read from the source, block.c:89 and 93; that it
is the whole cause is an inference: the swap was not tried.)
Missing condition: the stack is released only after every cleanup of the scope has run.

## Regression lock
none

## Likely fix
Call `vla_leave` after `block_cleanup` in `prev_scope`; check the pending-goto landing pads inside `block_cleanup`.

**Fix complexity:** S
