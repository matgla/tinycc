# cmp_field_fuse deletes live instructions that sit between two fused compares

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of tcc_ir_opt_cmp_field_fuse) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
The assignment `k = c & 0x3f` between two compare units disappears.

## Reproducer
`out/live.c`

```c
#include <stdio.h>
#define NI __attribute__((noinline))
struct W { unsigned v; };
NI int f(struct W p, struct W q, unsigned c){ unsigned x = p.v, y = q.v, k = 100; if ((x & 0xff) != (y & 0xff) || (k = c & 0x3f, (x & 0xff00) != (y & 0xff00)) || x == 5) return k + 1000; return k; }
int main(void){ struct W a, b; a.v = 0x1234; b.v = 0x1234; printf("%d\n", f(a,b,55)); b.v = 0x1334; printf("%d\n", f(a,b,55)); return 0; }
```

Expected (hosts, tcc -O0): `55 1055`. tcc -O1, -O2, -Os: `100 1100`.

## Root cause
Pass `cmp_field_fuse`, `source/opt/flat/scalar/cmp_field_fuse.c`: `cmpf_is_extract_op` (line 128) accepts any AND/SHL/SHR/ASSIGN as a feeder (line 172), and lines 216-217 NOP the whole span `[i, last_cmp)`.

Missing condition: every instruction removed from the span defines a temporary used only by the removed compares (and no base is redefined in the span).

## Regression lock
none

## Likely fix
While scanning, require each non-NOP feeder to define a TEMP whose only uses are inside the unit compare chain; otherwise end the run.

**Fix complexity:** M
