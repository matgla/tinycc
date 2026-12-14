# w1c check misses the error in a function with more than 256 tracked frame words

**Status:** open · **Severity:** missing diagnostic · **Found:** 2026-12-11 (Sonnet review of `tcc_ir_w1c_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ra_loc` stops adding locations at `RA_MAX_LOCS` (256) and returns -1. A local register copy whose frame word comes
after the table is full is untracked: its stores record nothing and its loads give "holds nothing", so a w1c field
written back as read is not reported.

## Reproducer
`out/a2.c`: 300 stores to a local `uint32_t arr[300]`, `sink(arr)`, then
```c
  ctrl_t v = *r;
  v.b.en = 1;
  *r = v; // expect-error: w1c field      (line 314)
```
(`ctrl_t` is `union { uint32_t raw; struct { uint32_t en:1, irq:1 w1c, _r:6, div:8, _r2:16; } b; }`, `#pragma yasc`.)
Controls `out/c100.c`, `out/c240.c`: the same body with 100 and 240 words of the array.

| build | a2.c (300 words) | c100.c / c240.c |
|---|---|---|
| expected | error at line 314 | error |
| tcc -O0 / -O1 | no error | `error: w1c field 'irq' is written back as it was read` (lines 112 / 252) |

Judge: `o0 a2.c host (0, '314: error: w1c field\n'), tcc -O0 (0, "8: warning: 'f' defined but not used\n")`.
The check runs on the raw IR before any pass, so every level is the same.

## Root cause
Pass: none (yasc register-access check).
source/ir/regaccess.c:97-105 `ra_loc`: returns -1 once `c->nloc == RA_MAX_LOCS` (`#define RA_MAX_LOCS 256`, line 35).
The collection loop of `tcc_ir_w1c_check` (434-471) adds a location for every frame word stored to, in instruction
order, so (by reading; not traced) the 300 array words fill the table before `v`'s word. Then the store branch of `ra_instr` (391-396) and
`ra_value` (208-212) treat "no location" as "holds nothing". The overflow is silent.
Missing condition: every frame word of the objects the w1c notes copy into or out of gets a location, or an overflow
is handled conservatively.

## Regression lock
none.

## Likely fix
Collect the frame words of the noted objects first (the memmove/FUNCPARAMVAL loop at 456-471 and the stores inside the
notes' ranges) and only then the others, or allocate the location table dynamically (`nloc` is already counted).

**Fix complexity:** S
