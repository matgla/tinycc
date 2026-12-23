# x86_64: functions placed in `.init_array.NNNNN` sections are never run

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-23 (x86_64 gate run of bug_init_array_no_padding) · **Reported by:** claude-sonnet-5-6

## Summary

On x86_64 a plain `__attribute__((constructor))` runs, but a pointer placed in a priority section
`.init_array.00200` does not. armv8m-tcc runs them. `1137_ctor_priority` is not in `x86_64_baseline.txt` either.

## Reproducer

`x86_64-tcc -ccompat` at any level: `tests/ir_tests/bug_init_array_no_padding.c` prints `0 0 0`, expected `2 1 2`.
Same on 1e78ac52a9.

## Root cause

Not investigated.
