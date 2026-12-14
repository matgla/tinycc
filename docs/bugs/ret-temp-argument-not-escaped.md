# frame_lifetimes: a struct result's temporary passed to a call is not escaped, and its bytes go to a later local

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (card of `frame_lifetimes`) · **Reported by:** claude-sonnet-5-5

## Summary

`take(mk(x).a)` passes the address of the temporary that holds the struct returned by `mk`. The callee keeps the pointer; the
temporary lives to the end of the full expression (C11 6.2.4p8), and `rd()` reads through the kept pointer later in the same
expression. The frame layout ends the temporary at the `take` call and gives its bytes to an array that is written in between.
Plain C, wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
struct S { int a[8]; };
static int *keep;
__attribute__((noinline)) struct S mk(int x) { struct S s; for (int i = 0; i < 8; i++) s.a[i] = x + i; return s; }
__attribute__((noinline)) int take(int *p) { keep = p; return 1; }
__attribute__((noinline)) int fill(int *p, int x) { for (int i = 0; i < 8; i++) p[i] = x; return 1; }
static int res; __attribute__((noinline)) int rd(void) { res = keep[3]; return 1; }
__attribute__((noinline)) int f(int x)
{
  int b[8];
  take(mk(x).a) && fill(b, 900 + x) && rd(); return res;
}
int main(void) { printf("%d\n", f(1)); return 0; }
```

`4` at -O0, in clang -O0 and -O2 and gcc -O2 (`-fsanitize=undefined,address` silent); **`901`** at -O1, -O2 and -Os. Right with
`TCC_DISABLE_PASS=frame_colour` or `frame_relayout` (both print 4 at -O1). The same with the array declared in a statement
expression: `take(mk(x).a) && ({ int b[8]; fill(b, 900 + x); }) && rd();`.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`.

## Root cause

`TCC_FRAME_DBG=1`, -O1, `f`:

```
seg 0 [-72,+32) kind=2 esc=0 idx=[0,6]  -> -32      the struct result (FRAME_OBJ_RET_TEMP)
seg 1 [-36,+32) kind=0 esc=1 idx=[8,22] -> -32      b
```

`source/ir/frame.c`, `frame_lifetimes`, the `TCCIR_OP_FUNCPARAMVAL` case (2639-2652, test at 2648):

```c
if (!fl->seg[t].kind && !sret && !(param_call[i] != i && nocapture[param_call[i]]))
    frame_escape(fl, t);
```

`kind` is nonzero for `FRAME_OBJ_ARG_COPY` and for `FRAME_OBJ_RET_TEMP`, and neither escapes. The reason given (2470-2472) is that an
argument's copy is never seen by the callee. That holds for a by-value copy. It does not hold for the temporary of `f().arr`: the
frontend passes its address as an ordinary pointer argument, at any parameter index, and the callee may keep it for the rest of the
full expression. The one use of a RET_TEMP's address that the callee may not keep is the hidden sret pointer (`sret`, already
tested on its own).

Missing condition: **a RET_TEMP's address passed as anything but the sret pointer of a call escapes the object.**

## Regression lock

None.

## Likely fix

Exempt only `FRAME_OBJ_ARG_COPY` in that test (`fl->seg[t].kind != FRAME_OBJ_ARG_COPY`); `sret` and `nocapture` already cover the rest.
Not built. If the frontend passes a by-value struct argument `g(f())` as a FUNCPARAMVAL of the RET_TEMP's address, it would escape
too and lose its sharing; not checked.

**Fix complexity:** S

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output. Right with `TCC_DISABLE_PASS=frame_colour`.
