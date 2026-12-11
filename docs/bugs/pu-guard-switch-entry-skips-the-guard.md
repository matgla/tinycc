# A guard in front of a loop is taken for the only way in, although a switch-table entry jumps to the loop's first instruction

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `pu_rewrite`) · **Reported by:** MiniMax-M4

## Summary

`ssa:loop_unroll_partial` unrolls a bottom-tested loop whose zero-trip test is a guard `CMP a,b; JUMPIF !cond -> exit`
right in front of it.  `pu_has_guard` checks that no `JUMP`/`JUMPIF` other than the back edge targets the loop's
first instruction, and `pu_rewrite` then leaves the entry test out of the preheader and sends a `switch` table entry
that targets the loop start to the preheader (lines 906-914).  A `switch` entry is not a `JUMP`/`JUMPIF`, so the guard
is believed to dominate the preheader although the `case` label reaches it without the guard.  Entered with
`i >= n`, the distance `n - i` wraps and the unrolled loop runs about 2^31/2 trips.

## Reproducer

`out/g_sw.c` in the review directory (`#pragma comment(option, "-funroll-loops")`, ARM Cortex-M33, run under QEMU):

```c
__attribute__((noinline)) int g_sw(int n, int c)
{
  int s = 0, i = 8;
  switch (c) {
  case 3: s = 300; break;
  ...
  case 2:
    if (i < n) {
  case 1:
  L: do { a[i] = (signed char)i; i++; } while (i < n);
    }
  }
  return s;
}
```

Output of `g_sw(5,1)` is 0 in every host (clang -O0 with ASan/UBSan, clang -O2, gcc -O2) and in tcc -O0, -O1 and -Os:
the guard `8 < 5` fails, `case 1` never runs the loop.  tcc -O2 prints nothing: the unrolled loop starts at
`i = 8` with `D = 5 - 8` and stores past `a[64]` until the run dies.

    want (hosts, tcc -O0, -O1, -Os):  0
0
0
0
300
8 9 10

    tcc -O2:                          (no output; the run does not finish)

## Root cause

`source/opt/ssa/loop/loop_unroll_partial.c`: `pu_has_guard` (481) scans only `TCCIR_OP_JUMP`/`TCCIR_OP_JUMPIF`
instructions for a target equal to `L->start` (506-512); `ir->switch_tables` is never consulted, although
`pu_rewrite` itself retargets `default_target` and `targets[]` equal to `S + need` to the preheader (906-914).
`pu_try` (1071) passes `guard = 1`, and `pu_rewrite` then skips the entry test (956: `L->legacy && !guard`).

**Missing condition:** a `switch`-table entry that targets the loop's first instruction must count as an entry of the
loop, so that a guard in front of the loop is not taken for the only way in.

## Regression lock

none

## Likely fix

In `pu_has_guard`, after the instruction scan, reject when any `ir->switch_tables[t]` has
`default_target == L->start` or `targets[j] == L->start`; the loop is then unrolled with its own entry test in the
preheader (956-960), which is correct for any entry.

**Fix complexity:** S

## Second site: pu_init_const, the exact form (same missing switch-entry scan, one shared helper)

### Summary

When the counter starts at a constant and the bound is an immediate, `pu_const_trips` computes the trip count and
`pu_try` asks `pu_rewrite` for the `exact` form: the preheader and the remainder are dropped and the unrolled loop
ends with the loop's own test, so the trip count must be a multiple of k for *every* way into the loop.
`pu_init_const` establishes "the initialisation reaches the loop on every path" by looking for jumps into
(init, start], but it looks at `JUMP`/`JUMPIF` instructions only.  A `switch` entry to the loop's `case` label is an
entry that skips the assignment the count was computed from; the unrolled loop then rounds the real trip count up to a
multiple of k and runs up to k-1 trips too many.

### Reproducer

`out/m1_exact_switch.c` in the review directory (`#pragma comment(option, "-funroll-loops")`, ARM Cortex-M33, QEMU):

```c
__attribute__((noinline)) int f(int c)
{
  int i = 0;
  switch (c) {
  case 3: i = 7;
  case 4:
    do { a[i] = 1; i++; } while (i < 41);
    break;
  case 1: a[0] = 11; break;
  ... (eight more cases, so the switch becomes a table)
  default: a[0] = -1; break;
  }
  return a[40] + a[41];
}
```

`f(4)` enters at the `case 4` label with `i == 0`: 41 trips, `a[0..40]` written, `a[41]` untouched.  The pass reads
`i = 7` as the initialisation (34 trips, a multiple of 2), takes the exact form and drops the remainder; the unrolled
loop runs 42 trips and writes `a[41]`.

    want (hosts, tcc -O0, -O1, -Os):  0
0

    tcc -O2:                          2
0


(`TCC_UNROLL_TRACE=1` reports `f [6..12] bottom k=2 body=3 guard=0 trips=34`.)

### Root cause

`source/opt/ssa/loop/loop_unroll_partial.c`: `pu_init_const` (649) — the backward scan stops at a jump or a jump target
(659, 669) and the second loop rejects `JUMP`/`JUMPIF` with a target in `(init, L->start]` (674-682), but
`ir->switch_tables` is not consulted.  `pu_const_trips` (688) returns 34, `pu_try` (1071) sets `exact`, and
`pu_rewrite` (992-1003) NOPs the original loop and ends the copies with the loop's own test.

**Missing condition:** the exact form may only be used when every entry into the loop runs the initialisation the trip
count was computed from, and a `switch`-table entry to the loop start (or to any instruction after that
initialisation) is an entry that does not.

### Regression lock

none

### Likely fix

In `pu_init_const`, reject when a `switch` table has `default_target` or `targets[j]` equal to `L->start` or in
`(init, L->start]`, the same way the `JUMP`/`JUMPIF` scan does.  (A helper shared with the `pu_has_guard` fix would
keep the two entry scans from drifting apart.)

**Fix complexity:** S
