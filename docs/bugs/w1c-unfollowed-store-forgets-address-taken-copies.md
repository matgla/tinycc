# w1c check misses a write-back after a store through any pointer it cannot follow

**Status:** open · **Severity:** missing diagnostic · **Found:** 2026-12-23 (fixing the false error on a store through a local pointer) · **Reported by:** Claude Sonnet 5.6

## Summary
A store through a pointer the check does not follow makes it forget what every address-taken local holds, even
when the pointer cannot point at them (a pointer parameter). The later write-back of the copy is not reported.

## Reproducer
```c
#pragma yasc
// diag: -Wno-missing-prototypes
typedef unsigned uint32_t;
typedef union { uint32_t raw; struct { uint32_t en:1, irq:1 w1c, _r:30; } b; } ctrl_t;
void use(inout ctrl_t *p);
void f(inout volatile ctrl_t *r, out int *other);
void f(inout volatile ctrl_t *r, out int *other)
{
  ctrl_t v = *r;
  use(&v);
  *other = 0;
  *r = v;   /* expected: w1c field 'irq' is written back as it was read */
}
```
Found by reading `source/ir/regaccess.c`.

## Root cause
`source/ir/regaccess.c: ra_instr`, store branch: the address is not classified, so every kind-0 location whose
local has its address taken is cleared.

## Regression lock
none

## Likely fix
Do not clear for a store whose address comes from a parameter or a global, or follow local pointers across blocks.

**Fix complexity:** S
