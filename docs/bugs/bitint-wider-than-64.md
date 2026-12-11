# `_BitInt(N)` wider than 64 bits

**Status:** open (feature; USER DECISION 2026-12-04: add it) · **Depends on:** [bitint-up-to-64.md](bitint-up-to-64.md) (do that first) · **Severity:** rejects valid C23 · **Found:** 2026-12-04 (code-size corpus: `gcc.dg/torture/bitint-*.c` with large widths, e.g. `bitint-99.c`) · **Reported by:** claude-opus-5-5

## Summary

After `_BitInt(N <= 64)` exists, widths above 64 (clang on 32-bit Arm: `BITINT_MAXWIDTH` 128; arm-none-eabi-gcc has no `_BitInt`) need multi-word values:
an array of 32-bit limbs in memory, operations done limb by limb.

## Reproducer

```c
#include <stdio.h>
int main(void)
{
  unsigned _BitInt(128) a = 0xffffffffffffffffuwb;
  a = a * a;                      /* 0xfffffffffffffffe0000000000000001 */
  printf("%llx %llx\n", (unsigned long long)(a >> 64), (unsigned long long)a);
  return 0;
}
```

Expected (host gcc 16 -std=c23): `fffffffffffffffe 1`.

## Likely fix

Wide values live in memory only (like structs); add/sub/logic/shift/compare as limb loops generated in the frontend
or as runtime helpers, mul and div/mod through helpers with libgcc's interface (`__mulbitint3`,
`__divmodbitint4`), conversions to/from float through `__floatbitint*` / `__fixtfbitint*`-style helpers. Literals
of any width. Parameter / return passing as clang does on 32-bit Arm (in memory beyond 64 bits), checked with clang -S. Raise
`BITINT_MAXWIDTH` only as far as the tests go.

## Registered test

`tests/ir_tests/bug_bitint_wide.c` (expected output from gcc). It fails on the unfixed compiler at every level, and so does `make test` until this report is fixed. Run only it: `cd tests/ir_tests && ../../.venv/bin/python -m pytest -q test_qemu.py -k bitint_wide`.

## Plan

1. Needs bitint-up-to-64.md merged first.
2. Wide values are memory objects (like structs): `type_size` = ceil(N/64)*8 (clang's Arm layout), passed and
   returned in memory per clang's `-S` output.
3. Operations as calls to tinycc runtime helpers on limb arrays (`lib/bitint.c`): add, sub, and/or/xor, shifts,
   compare, mul (`__mulbitint3` interface), div/mod (`__divmodbitint4`), conversions to/from long long and
   double; the frontend lowers a wide op to one call with pointers to the operands and the result.
4. Literals of any width; `BITINT_MAXWIDTH` raised to 128 (the test needs 128).

**Fix complexity:** L (estimate by claude-opus-5-5: multi-word arithmetic, runtime helpers, ABI)
