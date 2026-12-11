# yasc slice index: a 64-bit index is cut to 32 bits before the bounds check

**Status:** open · **Severity:** correctness (bounds check bypass, wrong element read) · **Found:** 2026-12-11 (Sonnet review of `slice_index`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`s[i]` with a `long long` / `unsigned long long` index casts i to `unsigned int` (index_operand,
yasc_slices.c:227) before comparing with len, so 4294967298 passes as 2 and no trap is made.

## Reproducer
`out/a1.c` (judge verdict o0), len-4 slice, `get(s, 4294967298LL)`:
| build | output | rc |
|---|---|---|
| stated (yasc: `// expect: 3`, `// expect-rc: 1`; docs/yasc_cheatsheet.md: "`s[i]` ... checked at every `-O` (`udf #254` past the end)") | `3` | 1 (trap) |
| tcc -O0 / -O1 / -O2 / -Os | `3`, `3` | 0 |

## Root cause
source/frontend/gen/expr/yasc_slices.c: index_operand (line 227) `gen_cast_s(VT_INT | VT_UNSIGNED)` truncates a
64-bit index; slice_index (422) then checks the truncated value.
Missing condition: the check must see the whole index: an index wider than 32 bits whose high half is not zero must trap.

## Regression lock
none

## Likely fix
In index_operand, for a VT_LLONG operand, compare the high word with zero (trap if non-zero) before narrowing,
or do the `>=u len` comparison in 64 bits (zero-extend len).

**Fix complexity:** S
