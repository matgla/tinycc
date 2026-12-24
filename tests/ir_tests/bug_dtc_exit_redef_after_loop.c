/*
 *  TCC Tests - counted-down loops: reading the loop's exit counter on the paths
 *  out of the loop, past a redefinition that only some of them run through
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public License;
 * either version 2 of the License, or (at your option) any later version.
 */

/* ssa:decrement_to_carry (source/opt/flat/loop/decrement_carry.c) rewrites
 * `for (; n >= K; n -= K)` into the guard-predecremented form, so every exit
 * leaves n exactly one K below the source loop's exit value.  A read of n after
 * the loop is then only correct with the +K fixup the pass inserts at the
 * common exit.  Whether such a read exists was decided by a linear scan of the
 * instructions after the loop that stopped at the first redefinition of n: a
 * `n = ...` sitting on only one path out of the loop — an arm of an if, the
 * body of a later loop — hid the reads on the other paths, the fixup was
 * dropped, and those readers saw n one K too low (cond_redef(22, 0) returned 13
 * instead of 17).  The same scan also missed a read that the loop's exits reach
 * but that sits before the loop in the layout (read_after_back_goto).  Both are
 * questions about the CFG: a redefinition counts only where it sits on every
 * path from the loop's exits to the read.
 *
 * Every shape is checked against the same function written as a while loop, at
 * -O0, -O1, -O2 and -Os.  The rest pin the neighbouring decisions: a read the
 * fixup must still serve, a redefinition on every path out of the loop, and a
 * loop entered from one arm only — its exit block is shared with the other arm,
 * so a fixup there would run on paths that never entered the loop. */

#include <stdio.h>

/* `n = 5` on the if's true arm; n is read after the if on both arms. */
__attribute__((noinline)) int cond_redef(unsigned n, int c) {
  int r = 0;
  for (; n >= 4; n -= 4)
    r += 3;
  if (c)
    n = 5;
  return (int)n + r;
}

static int ref_cond_redef(unsigned n, int c) {
  int r = 0;
  while (n >= 4) {
    r += 3;
    n -= 4;
  }
  if (c)
    n = 5;
  return (int)n + r;
}

/* The read is in the arm without the redefinition. */
__attribute__((noinline)) int read_other_arm(unsigned n, int c) {
  int r = 0;
  for (; n >= 4; n -= 4)
    r += 3;
  if (c) {
    n = 5;
    return r;
  }
  return (int)n + r;
}

static int ref_read_other_arm(unsigned n, int c) {
  int r = 0;
  while (n >= 4) {
    r += 3;
    n -= 4;
  }
  if (c) {
    n = 5;
    return r;
  }
  return (int)n + r;
}

/* The redefinition is in the body of a later loop, which the c == 0 path runs
 * zero times before reading n. */
__attribute__((noinline)) int redef_in_later_loop(unsigned n, int c) {
  int r = 0;
  for (; n >= 4; n -= 4)
    r += 3;
  for (int i = 0; i < c; i++)
    n = 7;
  return (int)n + r;
}

static int ref_redef_in_later_loop(unsigned n, int c) {
  int r = 0;
  while (n >= 4) {
    r += 3;
    n -= 4;
  }
  for (int i = 0; i < c; i++)
    n = 7;
  return (int)n + r;
}

/* A break is a third exit the fixup cannot cover, and the redefinition that
 * follows covers only the path that did not break. */
__attribute__((noinline)) int break_then_redef(unsigned n, int c) {
  int r = 0;
  for (; n >= 4; n -= 4) {
    r += 3;
    if (c)
      break;
  }
  if (!c)
    n = 9;
  return (int)n + r;
}

static int ref_break_then_redef(unsigned n, int c) {
  int r = 0;
  while (n >= 4) {
    r += 3;
    if (c)
      break;
    n -= 4;
  }
  if (!c)
    n = 9;
  return (int)n + r;
}

/* The read is in a block laid out *before* the loop, which only the path out of
 * the loop reaches.  Whether the loop's value is still read is a question about
 * the CFG, not about the order the instructions happen to be in. */
__attribute__((noinline)) int read_after_back_goto(unsigned n) {
  int r = 0;
  goto enter;
again:
  r += 1;
  return (int)n + r;
enter:
  for (; n >= 4; n -= 4)
    r += 3;
  goto again;
}

static int ref_read_after_back_goto(unsigned n) {
  int r = 0;
  goto enter;
again:
  r += 1;
  return (int)n + r;
enter:
  while (n >= 4) {
    r += 3;
    n -= 4;
  }
  goto again;
}

/* n is read before the redefinition: the fixup must still run. */
__attribute__((noinline)) int read_then_redef(unsigned n, int c) {
  int r = 0;
  for (; n >= 4; n -= 4)
    r += 3;
  int v = (int)n;
  if (c)
    n = 5;
  return v + r;
}

static int ref_read_then_redef(unsigned n, int c) {
  int r = 0;
  while (n >= 4) {
    r += 3;
    n -= 4;
  }
  int v = (int)n;
  if (c)
    n = 5;
  return v + r;
}

/* n is redefined on every path out of the loop: nothing after it can see the
 * loop's exit value, so no fixup is needed either way. */
__attribute__((noinline)) int redef_every_path(unsigned n) {
  int r = 0;
  for (; n >= 4; n -= 4)
    r += 3;
  n = 1;
  return (int)n + r;
}

static int ref_redef_every_path(unsigned n) {
  int r = 0;
  while (n >= 4) {
    r += 3;
    n -= 4;
  }
  n = 1;
  return (int)n + r;
}

/* Only one arm of the if holds the loop, so its exit block has a third
 * predecessor and a fixup there would add K to the other arm's n too. */
__attribute__((noinline)) int shared_exit(unsigned n, int c) {
  int r = 0;
  if (c) {
    for (; n >= 4; n -= 4)
      r += 3;
  } else {
    r += 100;
  }
  return (int)n + r;
}

static int ref_shared_exit(unsigned n, int c) {
  int r = 0;
  if (c) {
    while (n >= 4) {
      r += 3;
      n -= 4;
    }
  } else {
    r += 100;
  }
  return (int)n + r;
}

#define CHECK(call, ref)                                                    \
  do {                                                                      \
    int got = (call), want = (ref);                                         \
    if (got != want) {                                                      \
      printf("%s(%u,%d)=%d want %d\n", #call, n, c, got, want);            \
      bad++;                                                                \
    }                                                                       \
  } while (0)

int main(void) {
  int bad = 0;

  for (unsigned n = 0; n <= 40; n++) {
    for (int c = 0; c <= 1; c++) {
      CHECK(cond_redef(n, c), ref_cond_redef(n, c));
      CHECK(read_other_arm(n, c), ref_read_other_arm(n, c));
      CHECK(redef_in_later_loop(n, c), ref_redef_in_later_loop(n, c));
      CHECK(break_then_redef(n, c), ref_break_then_redef(n, c));
      CHECK(read_after_back_goto(n), ref_read_after_back_goto(n));
      CHECK(read_then_redef(n, c), ref_read_then_redef(n, c));
      CHECK(shared_exit(n, c), ref_shared_exit(n, c));
      CHECK(redef_every_path(n), ref_redef_every_path(n));
    }
  }

  /* Enough iterations to cross several K boundaries. */
  unsigned edge[] = { 1000u, 1023u, 1024u, 1025u, 0xFFFFu };
  for (int i = 0; i < 5; i++)
    for (int c = 0; c <= 1; c++) {
      unsigned n = edge[i];
      CHECK(cond_redef(n, c), ref_cond_redef(n, c));
      CHECK(read_other_arm(n, c), ref_read_other_arm(n, c));
      CHECK(redef_in_later_loop(n, c), ref_redef_in_later_loop(n, c));
      CHECK(break_then_redef(n, c), ref_break_then_redef(n, c));
      CHECK(read_after_back_goto(n), ref_read_after_back_goto(n));
      CHECK(read_then_redef(n, c), ref_read_then_redef(n, c));
      CHECK(shared_exit(n, c), ref_shared_exit(n, c));
    }

  printf(bad ? "FAIL %d\n" : "OK %d\n", bad);
  return bad != 0;
}
