# The 0/1 result of an inlined predicate is built and tested again

**Status:** open · **Severity:** performance (no wrong code) · **Found:** 2026-12-02, tcc `6d2b0bb6f5` against gcc 15.2 `-O2 -mfdpic -fPIE` on yasvi (`docs/yasvi_measurements.md` in the YasOS tree, "Where tcc's code is behind gcc's") · **Reported by:** claude-opus-5-5

## Summary

A `_Bool` function inlined into a condition leaves `movs #1; b; cbz` (or `ite; mov; mov; b; cbz`) at the join, where every path but the last
already knows where it goes. gcc branches straight to the target.

## Reproducer

[`repro/perf-inlined-bool-not-threaded.c`](repro/perf-inlined-bool-not-threaded.c), `armv8m-tcc -ccompat -O2 -c`:

```c
static inline _Bool ident(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
int f(const char *p, int n) { int i = 0; while (i < n && ident(p[i])) i++; return i; }
```

tcc: a letter runs `movs r3,#1; nop; cbz r3` after its `ble`; the last test builds the bool with
`ite eq; moveq; movne; b` and then tests it with the same `cbz`. gcc: `bls` to the loop's increment, `beq` to it for `'_'`.

With two predicates joined by `||` (`ident` = `start || digit`, yasvi's `word_end`) there are two such joins per turn.
A lower case letter there costs 23 instructions in tcc and 8 in gcc (this includes the other `perf-` reports).

## Root cause

Not looked into. The passes meant for it are `source/opt/flat/cfg/jump_thread.c`, `bool_diamond_branch.c` and `source/opt/ssa/cfg/or_bool_diamond.c`; which check turns this shape away is to be found.

## Likely fix

Thread a predecessor that puts a constant in the tested value to the branch's target.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: cause not isolated: the change goes into jump_thread.c / bool_diamond_branch.c / opt/ssa/cfg/or_bool_diamond.c (threading a constant-bool predecessor to the branch target), but which check rejects the shape must be found first.)
