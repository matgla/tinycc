# param_nocapture follows a pointer stored in a frame word along a CFG without the longjmp edge

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `nrvo_uses`) · **Reported by:** claude-sonnet-5-5

## Summary

In `params` mode `nrvo_uses` tracks what a private frame word holds, flow-sensitively. In a function with `setjmp`, the
second return sees a value stored after the call, and the CFG has no such edge. The parameter published from that word is
reported "not captured".

## Reproducer

```c
#include <stdio.h>
#include <setjmp.h>
struct R { int a[64]; };
static jmp_buf jb;
int *g;
__attribute__((noinline)) static void keep(int *p) {
  volatile struct { int *w; } s;
  s.w = 0;
  if (setjmp(jb)) { g = s.w; return; }
  s.w = p;
  longjmp(jb, 1);
}
__attribute__((noinline)) struct R f(int k) {
  struct R t, u;
  for (int i = 0; i < 64; i++) t.a[i] = k + i;
  keep(&t.a[0]);
  u = t;
  u.a[0] = 70;
  u.a[1] = *g;
  return u;
}
int main(void) { struct R r = f(5); printf("%d %d\n", r.a[0], r.a[1]); return 0; }
```

`70 5` in clang (ASan, UBSan silent) and at -O0; `70 70` at -O1, -O2 and -Os. Right with `TCC_DISABLE_PASS=param_nocapture`.
`s` is volatile, so its value after `longjmp` is defined.

## Root cause

IR of `keep` after `param_nocapture`:

```
0000: StackLoc[-8] <-- #0 [STORE]
0002: CALL setjmp --> T0
0005: T1 <-- StackLoc[-8] [LOAD]            only the #0 reaches here in the CFG
0006: GlobalSym***DEREF*** <-- T1 [STORE]
0009: StackLoc[-8] <-- P0 [STORE]
0012: CALL longjmp
```

`TCC_NOCAPTURE_DBG=1` prints no escape for `keep`.

`source/opt/flat/memory/sret_nrvo.c`, `nrvo_uses` (words and `mem_cfg`, from line 683); `tcc_ir_analyze_param_nocapture`
(1034) asks `nrvo_frame_hidden` but not `tcc_ir_calls_returns_twice`, which both other users of the file ask (1374, 2190).

Missing condition: **every way from a store of the word to a read of it is an edge of the CFG**.

## Regression lock

None.

## Likely fix

No mask when `tcc_ir_calls_returns_twice(ir)`. The word filter also ignores `volatile`; not tested on its own.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: tcc_ir_analyze_param_nocapture in opt/flat/memory/sret_nrvo.c only needs to return no mask (as lines 1374/2190 do) when tcc_ir_calls_returns_twice(ir).)
