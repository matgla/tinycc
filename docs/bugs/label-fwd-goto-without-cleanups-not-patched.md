# A forward `goto` taken where no cleanup is pending is never patched when another forward goto to the same label started a cleanup chain

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-09 (Sonnet review of `block_cleanup`, `try_call_cleanup_goto`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A forward `goto L` in a scope with no cleanups links its JMP on the label's own chain (`s->jnext`, block.c:1469). A later
forward `goto L` from a scope that has cleanups pushes a pending-goto chain on `s->next` (block.c:1457-1467). When `L:`
is defined, block.c:1527-1536 sees `s->next` non-NULL and patches only the pending chains (`pcl->jnext`); the
`else if (s->jnext >= 0)` branch is skipped, so the first goto's JMP keeps its unresolved target and falls through to
the code after it (-O0) instead of reaching `L`; at -O1 and up the same unpatched JMP branches back to its own
compare, an endless loop.

## Reproducer
```c
#include <stdio.h>
static void cl(int *p) { printf("cl%d\n", *p); }
__attribute__((noinline)) int f(int n)
{
  int r = 0;
  if (n > 5)
    goto fwd;
  {
    int a __attribute__((cleanup(cl))) = 1;
    {
      int b __attribute__((cleanup(cl))) = 2;
      if (n == 0) goto fwd;
      r += 1;
    }
    r += 2;
  }
  fwd:
  return r;
}
int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", f(1));
  printf("%d\n", f(6));
  return 0;
}
```
(out/b3.c; out/b4.c, out/a2.c are variants.)

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `cl2 cl1 0` / `cl2 cl1 3` / `0` |
| tcc -O0 (judge `o0`) | `cl2 cl1 0` / `cl2 cl1 3` / `cl2 cl1 3` |
| tcc -O1, -O2, -Os | hangs in `f(6)` (QEMU timeout; no output captured) |

`f(6)` must jump over both blocks; tcc runs them (both cleanups and the body). Disassembly of `f`: at -O0 the
`goto fwd` for `n > 5` is `b.w` to the very next instruction (`26: b.w 2a`, chain end never patched); at -O1 it is
`a: bgt.n 8`, a branch to its own `cmp r0, #5`.

## Root cause
Pass: none (front end, IR generation). source/frontend/gen/stmt/block.c, label definition (lines 1527-1536): the `if (s->next) {...} else if (s->jnext >= 0)`
is exclusive. Found while checking the group `block_cleanup` / `try_call_cleanup_goto`, whose own code is right: each
pending goto has its own chain.

Missing condition: when a label is defined, the label's own forward chain `s->jnext` is patched even if pending cleanup chains exist.

## Regression lock
none

## Likely fix
Patch `s->jnext` (if >= 0) unconditionally, in addition to the `s->next` chains.

**Fix complexity:** S
