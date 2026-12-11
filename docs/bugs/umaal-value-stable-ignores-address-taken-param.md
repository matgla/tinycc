# ra:umaal reads an address-taken PARAM after a call or store that changed it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of umaal_try, judge "hit") · **Reported by:** claude-sonnet-5-5

## Summary
`umaal_value_stable` decides that a non-lvalue vreg operand only changes when an instruction names it as destination.
A PARAM whose address is taken (`&c` passed to a call, or stored through a pointer) is read as a plain vreg
(`T5 <-- P2`) but is also written through memory. `umaal_try` moves the read of the multiplier, of the multiplicands
and of the addend words down to the UMAAL at the ADD; a call or store between the read and the ADD that changes the
parameter is not seen, and the UMAAL uses the new value.

## Reproducer
Program: `~/.cache/tinycc-review/son/umaal_try/out/m1.c` (also r2.c, r2_1..r2_5.c: the same with `a` and `b` address-taken, one or two addends).
```c
__attribute__((noinline)) void esc(uint32_t *p) { *p += 3; }
__attribute__((noinline)) uint64_t f(uint32_t a, uint32_t b, uint32_t c)
{
  uint32_t *q = &c;
  uint64_t z = c;          /* read of c before the call */
  uint64_t t = (uint64_t)a * b;
  esc(q);                  /* changes c */
  return t + z;
}
/* f(0x10000, 0x10000, 5) */
```
Output: hosts and tcc -O0: `100000005`, `10000003d` (second call f(7,9,0xfffffffe)); tcc -O1, -O2, -Os: `100000008`, `40`.
IR before ra:umaal: `T5 <-- P2` (read), `PARAM0 T4` / `CALL esc`, `T3 <-- T6 ADD T5`.
After ra:umaal: `T3 <-- P0 UMAAL P1 + lo+hi P2` (P2 read after the call).

## Root cause
Pass ra:umaal, `umaal_value_stable` (source/opt/ra/umaal_fusion.c:63-82), called from `umaal_try` lines 237, 243, 261
(and from `umaal_through_trunc`). The loop at 68-80 only tests a redefinition by dest vreg and labels; it does not
treat a call, store or other memory write as a possible change of an address-taken PARAM/VAR vreg.
Missing condition: a vreg operand whose address is taken (or that a nested function shares) is not stable across a call or memory write.

## Regression lock
none

## Likely fix
In `umaal_value_stable`, when the vreg is a PARAM/VAR that is address-taken (the frame / addr-taken info the other passes use),
return 0 if the range holds a call, a memory write or an asm statement. Or refuse to fuse when the operand is a
non-temp vreg that is address-taken.

**Fix complexity:** S

## Whole program

```c
#include <stdio.h>
#include <stdint.h>
__attribute__((noinline)) void esc(uint32_t *p) { *p += 3; }
__attribute__((noinline)) uint64_t f(uint32_t a, uint32_t b, uint32_t c)
{
  uint32_t *q = &c;
  uint64_t z = c;
  uint64_t t = (uint64_t)a * b;
  esc(q);
  return t + z;
}
int main(void)
{
  printf("%llx\n", (unsigned long long)f(0x10000u, 0x10000u, 5u));
  printf("%llx\n", (unsigned long long)f(7u, 9u, 0xfffffffeu));
  return 0;
}
```
