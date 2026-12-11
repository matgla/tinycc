# cast<bits(T)> of a struct lvalue re-types the place as T: a misaligned place faults

**Status:** open · **Severity:** correctness (valid program faults at -O0) · **Found:** 2026-12-11 (Sonnet review of `yasc_cast_expr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`yc_bit_cast` (source/frontend/gen/type/yasc_cast.c:558-562) turns a struct lvalue into an lvalue of the target type
(`vtop->type = *dt`) without copying. The struct may have alignment 1 (`char[8]`), so the place may be any address
(here a packed member); the target (`double`, `uint64_t`) needs 4 or 8 bytes. The load is then emitted with the target's
wide/aligned instruction (vldr / ldrd) at an odd address: a fault on ARMv8-M. The copy path (line 564) keeps the
alignment of the slot, so only the lvalue path is wrong.

## Reproducer
Programs: `out/g4.c` (double), `out/g5.c` (uint64_t).
```c
#pragma yasc
#include <stdio.h>
#include <stdint.h>
#include <string.h>
// expect: 1
struct b8 { unsigned char b[8]; };
struct u2 { unsigned char pad; struct b8 v; } __attribute__((packed));
static struct u2 g;
__attribute__((noinline)) uint64_t rd2(struct b8 *p) { return cast<bits(uint64_t)>(*p); }
int main(void)
{
  uint64_t d = 1ull << 40;
  memcpy(g.v.b, &d, 8);
  printf("%d\n", (int)(rd2(&g.v) >> 40));
  return 0;
}
```
| build | result |
|---|---|
| stated output | `1` (g4: `4`) |
| tcc -O0 (judge: `o0`) | no output, HardFault CFSR=0x01000000 (UNALIGNED) at `ldrd r0, r1, [r1]` in rd2 |
| tcc -O1 | the same fault |

Also `out/g1.c` (both functions in one program): `o0`, the same fault.

## Root cause
Pass: none (front end, every level). source/frontend/gen/type/yasc_cast.c: yc_bit_cast, lines 558-562: the lvalue shortcut ignores that the destination type's alignment may exceed
the source place's alignment (it also drops volatile/const of the source type: read from the code, not run).
Missing condition: the place may be re-typed as T only when its alignment is at least T's.

## Regression lock
none

## Likely fix
Take the shortcut only when `type_size`'s alignment of the struct is >= that of `dt` (or the place is known aligned);
otherwise use the copy path (slot with alignment max(as, at)).

**Fix complexity:** S
