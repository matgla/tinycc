# cmp_field_fuse treats an in-place field and a shifted-down field with equal masks as the same value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of tcc_ir_opt_cmp_field_fuse) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
`(x & 0xffffff00) != (y >> 8)` has mask 0xffffff00 on both sides, so it is fused into `x ^ y`, although the right side is shifted down by 8 bits.

## Reproducer
`out/pos.c`

```c
#include <stdio.h>
#define NI __attribute__((noinline))
struct W { unsigned v; };
NI int f(struct W p, struct W q){ unsigned x = p.v, y = q.v; if ((x & 0xffffff00u) != (y >> 8) || (x & 0xffu) != (y & 0xffu) || x == 5) return 0; return 1; }
int main(void){ struct W a, b; a.v = 0x12345600u; b.v = 0x12345600u; printf("%d\n", f(a,b)); a.v = 0x00123400u; b.v = 0x12340000u; printf("%d\n", f(a,b)); return 0; }
```

Expected (hosts, tcc -O0): `0 1`. tcc -O1, -O2, -Os: `1 0`.

## Root cause
Pass `cmp_field_fuse`, `source/opt/flat/scalar/cmp_field_fuse.c`: `cmpf_trace` (lines 79-119) returns only a base and a mask in base-word positions; `tcc_ir_opt_cmp_field_fuse` line 154 (and 192) compares the masks only.

Missing condition: both sides of each compare shift their field by the same amount (AND shifts by 0, SHR s by s, SHL a/SHR b by b-a).

## Regression lock
none

## Likely fix
Return the shift from `cmpf_trace` and require it equal on both sides at lines 154 and 192.

**Fix complexity:** S
