/* ssa:loop_guard_elim: seq_region_step accepts a counter step that lives
 * inside an inner loop of the region and models it as one step per trip.  The
 * next loop's guard is then judged provably untaken and NOPped, and that loop
 * runs although its guard is false
 * (docs/bugs/loop-guard-elim-step-in-inner-loop.md). */
#include <stdio.h>

#define NI __attribute__((noinline))

/* Report's reproducer: the middle loop steps i twice per trip through its
 * inner for, so it leaves with i = 7 and the last loop's guard i < 7 is false.
 * The pass models one +1 per trip, gets 6, and drops the guard: the last loop
 * then runs once (s += 1000, i = 8) -> 102108 instead of 2107. */
NI int inner(const signed char *v) {
  int i, j, s = 0;
  for (i = 0; i < 3; i++) s += v[i];
  if (i < 6) do { for (j = 0; j < 2; j++) { s += v[i]; i++; } } while (i < 6);
  if (i < 7) do { s += 1000; i++; } while (i < 7);
  return s * 100 + i;
}

/* Same shape with a plain top-tested for as the middle loop (c_inner_top.c in
 * the review): identical wrong value before the fix. */
NI int inner_top(const signed char *v) {
  int i, s = 0;
  for (i = 0; i < 3; i++) s += v[i];
  for (; i < 6; ) { for (int j = 0; j < 2; j++) { s += v[i]; i++; } }
  if (i < 7) do { s += 1000; i++; } while (i < 7);
  return s * 100 + i;
}

/* Positive control: the counted-loop chain the pass exists for (gcc-torture
 * memclr / memcpy family).  The middle loop is genuinely zero-trip (i == 4 on
 * entry), so dropping its guard is correct and must keep working. */
NI int chain(const signed char *v) {
  int i, s = 0;
  for (i = 0; i < 4; i++) s += v[i];
  for (; i < 4; i++) s += v[i];
  for (; i < 8; i++) s += v[i];
  return s * 10 + i;
}

/* Control: an inner loop AFTER the step.  The step still runs once per trip,
 * the true exit value keeps the last guard false; the fix may keep the guard
 * here, but nothing may miscompile it. */
NI int inner_after(const signed char *v) {
  int i, j, s = 0;
  for (i = 0; i < 2; i++) { s += v[i]; for (j = 0; j < 3; j++) s += 1; }
  if (i < 2) do { s += 1000; i++; } while (i < 2);
  return s * 100 + i;
}

int main(void) {
  signed char v[16];
  for (int k = 0; k < 16; k++) v[k] = (signed char)k;
  printf("%d %d %d %d\n", inner(v), inner_top(v), chain(v), inner_after(v));
  return 0;
}