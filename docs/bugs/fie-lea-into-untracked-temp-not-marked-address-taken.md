# first_iter_exit forgets that a local is address-taken when the LEA result is temp number 512 or higher

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `ld_step`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`ld_step` returns before setting `var_addrtaken` when the LEA destination has no slot. A later call writes the local through the escaped pointer, the pass keeps the old constant and deletes the loop.

## Reproducer

`out/g.c`: 300 statements `s += x * K + (x ^ K2);` (to pass 512 temporaries), then `gp = &v; setg(); while (v > 0) { c++; v--; }` where `setg` does `*gp = 7`.
Hosts and -O0: `7`. -O1, -O2, -Os: `0`. With TCC_DISABLE_PASS=ssa:first_iter_exit: correct output (verified at -O1/-O2). `out/g_small.c` (same program, 50 statements): correct at every level (judge `same`).

## Root cause

source/opt/ssa/loop/first_iter_exit.c: `ld_step`, lines 159-166: the early returns at 160 and 163 come before the `var_addrtaken` update. That the LEA destination is a temp past LD_MAX_TMPS (512, line 17) is an inference from the program shape: the 50-statement `out/g_small.c` is right.

Missing condition: every LEA of a VAR marks it address-taken, whether or not the destination is tracked.

## Regression lock

none

## Likely fix

Decode src1 and set the `var_addrtaken` bit first, then look at the destination.

**Fix complexity:** S
