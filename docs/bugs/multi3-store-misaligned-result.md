# try_inline_multi3 writes a misaligned result buffer with STRD

**Status:** open · **Severity:** correctness (runtime fault: unaligned STRD) · **Found:** 2026-12-07 (review of `try_inline_multi3`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The expansion stores the product as two `unsigned long long` writes into the call's result lvalue. With NRVO that lvalue is the
program's destination, which may be misaligned (a packed 16-byte type, or a member of a packed struct). The backend emits `STRD`.

## Reproducer

`out/packed_result.c` (packed result type) and `out/member_result.c` (naturally aligned type, packed destination member); both judged `hit`; also `out/packed_type.c` (packed type, all three buffers misaligned), `hit`.

```c
#include <stdio.h>
#include <stdint.h>
typedef struct __attribute__((packed)) { uint64_t lo, hi; } TI;
__attribute__((noinline)) TI __multi3(TI a, TI b) {
  uint64_t al = a.lo, bl = b.lo;
  uint64_t a0 = al & 0xffffffffu, a1 = al >> 32, b0 = bl & 0xffffffffu, b1 = bl >> 32;
  uint64_t t = a0 * b0, u = a1 * b0 + (t >> 32), v = a0 * b1 + (u & 0xffffffffu);
  TI o;
  o.lo = v << 32 | (t & 0xffffffffu);
  o.hi = a1 * b1 + (u >> 32) + (v >> 32) + al * b.hi + a.hi * bl;
  return o;
}
static unsigned char buf[40];
static TI x, y;
__attribute__((noinline)) void f(TI *r) { *r = __multi3(x, y); }
int main(void) {
  x.lo = 0x123456789abcdef1ULL; x.hi = 3; y.lo = 0xffffffff00000001ULL; y.hi = 5;
  TI *r = (TI *)(buf + 1);
  f(r);
  uint64_t lo = r->lo, hi = r->hi;
  printf("%llx %llx\n", (unsigned long long)hi, (unsigned long long)lo);
  return 0;
}
```

Output:
- hosts, tcc `-O0`: `6d3a06d08e38e330 777777879abcdef1`
- tcc `-O1`, `-O2`, `-Os`: no output, HardFault CFSR=0x01000000 (unaligned); in `f`: `add.w r1, r0, #8; strd r4, r5, [r1]` (`r0 = r`, odd)
- tcc `-O1` with `TCC_DISABLE_PASS=inline:multi3`: `6d3a06d08e38e330 777777879abcdef1` (right; also right for member_result.c and packed_type.c)

## Root cause

Pass `inline:multi3`, `source/frontend/gen/builtin/call.c`: `m3_push_result` (line 230) builds a fresh lvalue (`vsetc` clears
`underaligned`) and `m3_half_of_top` (line 240) retypes it to `unsigned long long`; the stores (`vstore`) at lines 381 and 386 of
`try_inline_multi3` then claim 8-byte alignment.

Missing condition: the 64-bit stores need a result lvalue that is at least word aligned; otherwise they must be marked underaligned.

## Regression lock

None.

## Likely fix

Set `vtop->underaligned = 1` in `m3_half_of_top` when the result may be misaligned. The destination's own mark does not
reach `ret` (the packed-member case), so mark every NRVO destination (`nrvo_vreg` or `nrvo_ptr_vreg` != -1), or do not take
the expansion's NRVO path for a destination that is not proven aligned.

**Fix complexity:** S
