# ssa:reroll accepts a run whose rename is the identity only for iteration 1, so a later iteration writing a different vreg is dropped

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (Sonnet review of `body_safe_periods` group, reroll.c) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`reroll_is_safe` skips the external-use scan when `run_has_identity_rename` holds.
That function matches only iteration 1 against iteration 0. `count_repeats`
matches every iteration k against iteration 0 with a fresh map, so iteration 3
may map the body's variable x to another variable y (x is internal, y is not,
`vrmap_bind` takes it). The loop is rerolled to run on x four times; y is never
written, and the code after the run reads y.

## Reproducer
`out/p3.c` (judge verdict: hit, pass ssa:reroll):
```c
__attribute__((noinline)) unsigned f(unsigned x, unsigned y, unsigned b, unsigned c, unsigned d)
{
  x ^= b; x -= c; x ^= d;
  x ^= b; x -= c; x ^= d;
  x ^= b; x -= c; x ^= d;
  y ^= b; y -= c; y ^= d;
  return y * 7u + x;
}
// f(3,5,7,11,13) and f(100,200,3,5,9)
```
| | output |
|---|---|
| hosts, tcc -O0, tcc -O1 | `4294967216` `1558` |
| tcc -O2, -Os | `2` `1496` (four rounds on x, y untouched) |
| tcc -O2, -Os with TCC_DISABLE_PASS=ssa:reroll | `4294967216` `1558` |

IR after ssa:reroll (-O2): the four 3-instruction rounds became one loop on P0 (x); P1 (y) is never written:
```
0000: V0 <-- #0 [ASSIGN]
0001: P0 <-- P0 XOR P2
0002: P0 <-- P0 SUB P3
0003: P0 <-- P0 XOR P4
0004: V0 <-- V0 ADD #1
0005: CMP V0,#4
0006: JMP to 1  if "<S"
0007: T12 <-- P1 MUL #7
0008: T13 <-- T12 ADD P0
```

## Root cause
Pass: ssa:reroll (confirmed by the disabling run). source/opt/flat/loop/reroll.c: `run_has_identity_rename` (defined line 377) calls, at line 382,
`block_matches(..., k=1, ...)` only; `reroll_is_safe` (line 446) trusts it for all
N iterations. Iterations 2..N-1 are bound to their own maps in `count_repeats`
(line 314) and may rename an internal def (x) to a vreg outside `defs` (y) (block_matches resets the map per call, line 207; that
vrmap_bind accepts x -> y for iteration 3 is read from the source and matches the IR above, not traced).
Missing condition: the identity rename must hold for every iteration 1..N-1, not only iteration 1.

## Regression lock
none

## Likely fix
In `run_has_identity_rename` loop k over 1..N-1 (pass N), or drop the shortcut when
any `block_matches` for k>=2 yields a non-identity internal binding; otherwise fall
through to `run_safe_no_external_use`.

**Fix complexity:** S
