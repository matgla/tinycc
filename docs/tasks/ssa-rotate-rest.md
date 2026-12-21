# ssa-rotate-rest: rotate the loops that stay tested at the top

**Status:** open · **Fix complexity:** M · **Depends on:** ssa-rotate · **Board:** required
**Plan:** [step 2b](../plans/opt_single_ssa.md)
**Hidden tests:** 8 files, sha256 528d7c3327a655e4

## Goal

Loops that `ssa:rotate` leaves tested at the top: those that only compute (`while (x) x >>= 1`), and those whose body reads through a pointer.
The first kind loses a jump per trip for nothing. For the second the board decides: fewer instructions were more cycles before (`mibench_dijkstra`
+5.1%, `mibench_stringsearch` +8.7%, `bench_memcpy` +13.7%), because the rotated form leans on scaled-index addresses.

## Steps

1. Loops without a memory access: rotate them. `count`, `gcd` in `LOOPS` go from two jumps to one.
2. Pointer bodies: measure each candidate rule on the board (the three programs above, `mibench_sha`, bubble sort, tests `443` and `277` in cycles) and admit only a
   rule that costs no program there. Try it with the address form the loop has now, before the scaled index.
3. Write the numbers into the plan, also for a rule that lost.

## Done when

- A loop that reads no memory has one jump per trip at `-O2`.
- For pointer bodies: a table of cycles in the plan, and the refusal either narrowed with it or kept with it.
- The gates of section 5 of the plan: suites, block shuffle, executed instructions, size, compile time.

## Visible tests

- `loop_shapes_*.c` at every level, `test_ssa_block_order*`, `test_ssa_ratchet.py`. `strlen`, `count`, `gcd`, `invariant_load` in `LOOP_LIMITS` are the loops tested at the top.

## Hidden tests

- Jumps per trip of five loops that only compute; loops that must not get longer; programs made of loops. Nothing about pointer bodies: that is the board's.

## Not in this task

- Changing how addresses are chosen for the Cortex-M33.
