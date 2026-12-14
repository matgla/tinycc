# cmp_field_fuse writes XOR into a JUMPIF operand slot and the XOR reads its own result

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of tcc_ir_opt_cmp_field_fuse) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
When the last unit has no feeder (`x != y`), the XOR is placed on the previous JUMPIF. The IR becomes `T4 <-- V0 XOR T4`.

## Reproducer
`out/slot.c`

```c
#include <stdio.h>
#define NI __attribute__((noinline))
struct W { unsigned v; };
NI int f(struct W p, struct W q){ unsigned x = p.v, y = q.v; if ((x & 0xffffu) != (y & 0xffffu) || x != y || x == 5) return 0; return 1; }
int main(void){ struct W a, b; a.v = 0x12345678u; b.v = 0x12345678u; printf("%d\n", f(a,b)); b.v = 0x12355678u; printf("%d\n", f(a,b)); a.v = 0; b.v = 0; printf("%d\n", f(a,b)); return 0; }
```

Expected (hosts, tcc -O0): `1 0 1`. tcc -O1, -O2, -Os: `0 0 1`.

## Root cause
Pass `cmp_field_fuse`, `source/opt/flat/scalar/cmp_field_fuse.c`: lines 208-223 reuse the `operand_base` of whatever instruction occupies `xor_slot`. A JUMPIF has two operand slots, XOR needs three, so src2 lands in the next CMP's src1, which line 239 then overwrites with the XOR result.

Missing condition: the instruction reused for XOR/AND owns at least three operand pool slots.

## Regression lock
none

## Likely fix
Allocate fresh operand slots for the new XOR/AND instead of reusing the old base (or only fuse when the target slots are three-operand instructions).

**Fix complexity:** S
