# `c >= A && c <= B` is two compares and two branches

**Status:** open · **Severity:** performance (no wrong code) · **Found:** 2026-12-02, tcc `6d2b0bb6f5` against gcc 15.2 `-O2 -mfdpic -fPIE` on yasvi (`docs/yasvi_measurements.md` in the YasOS tree, "Where tcc's code is behind gcc's") · **Reported by:** claude-opus-5-5

## Summary

A range test with constant bounds keeps both compares. gcc uses one subtraction and one unsigned compare, and folds the two letter ranges of `isalpha` into one test (`bic #32`). On text scanners this is the inner loop.

## Reproducer

[`repro/perf-range-test-two-compares.c`](repro/perf-range-test-two-compares.c), `armv8m-tcc -ccompat -O2 -c`:

```c
int f(int c) { return c >= 'a' && c <= 'z'; }
int g(int);
int h(int c) { if (c >= '0' && c <= '9') return g(c); return 0; }
```

`f` (tcc): `cmp #97; blt; cmp #122; ite le; movle; movgt; b; movs #0; bx`.
gcc: `subs #97; cmp #25; ite hi; movhi; movls; bx`.

`h` (tcc): `cmp #48; blt; cmp #57; bgt`. gcc: `sub #48; cmp #9; bls`.

## Root cause

Not looked into. No pass was found to form the range test; `source/opt/flat/cfg/` and `source/opt/ssa/cfg/` hold the branch folds.

## Likely fix

On the `&&`/`||` diamond of two compares of one value with constants: `(unsigned)(x - lo) <= hi - lo`. Only when the
value's second read has no side effects, and with care for `hi < lo` and for bounds at the ends of the type. The `||` of two
ranges that differ in one bit (`a-z`, `A-Z`) is a second step.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: a new range-test fold ((unsigned)(x - lo) <= hi - lo) for the two-compare diamond must be added to the branch folds in opt/flat/cfg or opt/ssa/cfg; the shape is clear but it is new analysis with edge cases (overflow, hi < lo, type ends).)
