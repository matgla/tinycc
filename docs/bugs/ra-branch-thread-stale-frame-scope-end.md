# branch_thread inserts instructions without moving frame scope ends

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
`bt_apply_inserts` renumbers branches, switch tables and `defs[]`, but not the block and inline-body scope indices in
`ir->frame_objs`. After k insertions a scope appears to end k instructions early. `tcc_ir_frame_relayout`, which runs
later, then gives an escaped local's stack bytes to another object while its pointer is still read.

## Reproducer
`-O1`, `-O2` and `-Os` print `107616784 / 7`. The hosts and `tcc -O0` print `86093424 / 7`.
With `TCC_DISABLE_PASS=ra:branch_thread` the judge no longer reports a hit. Judged file: `out/s4.c`.

```c
#include <stdio.h>
volatile int sink;
__attribute__((noinline)) int ext(int v) { sink = v; return v & 0xffff; }
__attribute__((noinline)) void fill(int *p, int s) { for (int i = 0; i < 16; i++) p[i] = s + i; }
__attribute__((noinline)) int sum(const int *p) { int r = 0; for (int i = 0; i < 16; i++) r = r * 3 + p[i]; return r; }
int *gp;
__attribute__((noinline)) void publish(int *p) { gp = p; }
__attribute__((noinline)) int use_gp(void) { return sum(gp); }
static inline __attribute__((always_inline)) int step(int v) { int e; if (v > 100) { sink = v; e = 7; } else { sink = 1; e = 0; } return e; }
#define TRY(x) do { int r_ = step(x); if (r_) return r_; } while (0)
__attribute__((noinline)) int f(int a, int b, int c)
{
  TRY(a); TRY(b); TRY(c); TRY(a + 1); TRY(b + 1); TRY(c + 1);
  int out[16];
  int r;
  {
    int in[16];
    fill(in, a);
    publish(in);
    ext(0);
    ext(1);
    ext(2);
    ext(3);
    ext(4);
    ext(5);
    fill(out, b);
    r = use_gp();
  }
  return r + sum(out);
}
int main(void)
{
  printf("%d\n", f(1, 2, 3));
  printf("%d\n", f(1, 200, 3));
  return 0;
}
```

`TCC_FRAME_DBG=1` at `-O2`, the two arrays of `f` (seg 0 is `in`, seg 1 is `out`):

| `ra:branch_thread` | `in` live | `out` live | offsets `in`, `out` |
|---|---|---|---|
| on | `[111,127]` | `[128,134]` | -64, -64 (shared) |
| off | `[105,127]` | `[122,130]` | -128, -64 (separate) |

With the pass on, the code has moved up but the end of `in` is still 127.

## Root cause
`source/opt/ra/branch_thread.c:bt_apply_inserts` (lines 956-1029). Pass: `ra:branch_thread`.

Missing condition: every instruction index held outside the instruction array, including the frame objects' scope
start and end, must be renumbered when instructions are inserted.

`gsym_cse_insert_before` (`source/opt/util/ir_insert.c`) does this with `tcc_ir_frame_scope_insert`. The same class was
reported before as `frame-relayout-stale-inlined-scope-end.md` (named in `source/ir/frame.c`).

## Regression lock
None.

## Likely fix
In `bt_apply_inserts`, after the new array is installed, move the scopes: call `tcc_ir_frame_scope_insert(ir, before)`
once per insert in descending `before` order, or build the old-to-new map and call `tcc_ir_frame_scope_remap`. Check
which side of a scope end an instruction inserted exactly at it belongs to (`insert` counts it inside). Not tried.

**Fix complexity:** S
