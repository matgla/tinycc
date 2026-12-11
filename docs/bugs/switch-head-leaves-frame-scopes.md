# switch_head moves the case bodies and leaves the blocks' frame scopes behind

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (card of `tcc_ir_opt_switch_head`) · **Reported by:** claude-opus-5-5

## Summary

A block in a case body declares two arrays and their addresses escape. The frame layout gives both the same bytes, and the second
overwrites the first while its pointer is still read. Plain C, wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
volatile int v;
__attribute__((noinline)) int *fill(int *p, int x) { for (int i = 0; i < 8; i++) p[i] = x; return p; }
__attribute__((noinline)) int sum(const int *p, const int *q) { int s = 0; for (int i = 0; i < 8; i++) s += p[i] + q[i]; return s; }
__attribute__((noinline)) int f(int x)
{
  int r = 0;
  switch (x) {
  case 1: {
    int a[8];
    int *p = fill(a, 1);
    v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++;
    v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++; v++;
    int b[8];
    r = sum(p, fill(b, 100));
    break;
  }
  case 100: case 200: case 300: case 400: case 500: case 600: case 700: case 800: case 900:
  case 1000: case 1100: case 1200: case 1300: case 1400: case 1500: case 1600: r = 2;
  }
  return r;
}
int main(void) { printf("%d\n", f(1)); return 0; }
```

808 at -O0 and in clang, **1600** at -O1, -O2 and -Os. Right with `TCC_DISABLE_PASS=switch_head` (seen at -O1 and -O2), and at -O1 also
with `TCC_DISABLE_PASS=frame_relayout` or `frame_colour`.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. clang with `-fsanitize=undefined,address` is silent.
The IR interpreter (`TCC_IR_EXEC=250`) reports it at -O1, -O2 and -Os (`after regalloc: input 102`) and is silent with
`TCC_DISABLE_PASS=switch_head`. The second program below is reported at -O1.

The shape matters: the stale end must fall between the first use of `a` and the first use of `b`. That takes a dispatch longer than the code
from `b` to the end of the block (16 compares here), and enough code between the two arrays (the `v++`). With an end before
the first use of `a`, `frame.c:2685` extends the lifetime to the end of the function and the code is right.

### The same with a loop

A value carried round a loop, in an array whose address does **not** escape. `fill`, `sum` and the other cases are those above:

```c
__attribute__((noinline)) int f(int x)
{
  int r = 0;
  switch (x) {
  case 1: {
    int a[8];
    for (int i = 0; i < 8; i++) a[i] = v + i;
    int n = 0;
    do {
      r += a[(n + v) & 7]; a[(n + v + 1) & 7] += n;
      { int b[8]; r += sum(fill(b, 100), b); }
    } while (++n < 4);
    break;
  }
  ...
```

6409 at -O0, -O2, -Os and in clang, **6700** at -O1.

## Root cause

`TCC_FRAME_DBG=1` at -O1, the two arrays of `f` (`a` is seg 1, `b` is seg 0):

```
seg 0 ... esc=1 idx=[141,151] ... -> -32       with switch_head
seg 1 ... esc=1 idx=[41,109]  ... -> -32
seg 0 ... esc=1 idx=[102,109] ... -> -64       without
seg 1 ... esc=1 idx=[2,109]   ... -> -32
```

The bodies moved from 2 to 41, the block's end stayed at 109. `source/ir/frame.c`, `frame_lifetimes` (2682-2693), ends an escaped object at its
block's end (`tcc_ir_frame_scope_block`), which is an instruction index: "every pass that moves instructions must move it like a
jump target" (frame.c:290). `source/opt/flat/cfg/switch_head.c`, `tcc_ir_opt_switch_head`, renumbers jumps, switch tables and label
positions (147-166) and then permutes [b, e) (178-185). It does not touch `frame_objs`.

The second program fails at `frame.c:2717`: an object of a block is kept alive round a loop only if the loop ends inside its block. With the
stale end the loop reaches past it, so `a` ends at its last reference in source order (69, and 83 with the scope moved) and `b` gets its bytes.

Only the stale **end** does harm. The bodies move to higher indices only, so a stale start is too low, and 2717, the only place in the layout
that asks for it, then keeps an object alive longer. The lifetime checks read the scopes before this pass (`backend/generators/function.c:1328`
before `:1339`). The IR interpreter does not see the stale scopes: it copies them when optimisation starts
(`irexec.c: tcc_ir_exec_begin`) and renews objects (`xv_enter_blocks`) only while it runs the frontend's IR.

Missing condition: **the scope starts and ends inside [b, e) move with the instructions**.

## Regression lock

None. `tests/ir_tests/684_frame_scope_end_moved.c` is the same fault in the loop unroller.

## Likely fix

Two were built in a copy of the tree and run on both programs, at -O0, -O1, -O2 and -Os: both give the right result. No test suite was run.

1. Exact, preferred. With `ld = e - d`, after the permutation, for each object: an end in (b + 1, d] moves by `ld`, a start in (b, d)
   moves by `ld`, everything else stays (a block around the switch ends at e or later). A new function in `source/ir/frame.c`, next to
   `tcc_ir_frame_scope_widen`, about ten lines.
2. `tcc_ir_frame_scope_widen(ir, b, e - 1)`, as `loop_relayout.c:120`. One line, but it undoes the sharing of arrays between cases:
   `tests/ir_tests/740_block_scope_frame_sharing.c` goes from 260 to 324 bytes of frame.

Frame bytes of 261 files with a `switch` (ir_tests, gcc.c-torture, tests2, -O2; sum of the `sub sp`, a few objects could not be disassembled and
count 0): 19464 as it is, 19464 with 1, 19528 with 2. `.text` is 135064 in all three.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: tcc_ir_opt_switch_head in opt/flat/cfg/switch_head.c only needs to move the frame scope starts/ends inside the permuted range (a ~10-line helper next to tcc_ir_frame_scope_widen in ir/frame.c); the fix was built and verified in the report.)
