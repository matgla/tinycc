# The 32-bit type macros are `int`, but arm-none-eabi-gcc predefines them as `long int`

**Status:** open · **Severity:** gcc compatibility (type identity diverges; no size, ABI or codegen effect on Arm) · **Found:** 2026-12-04 (while fixing predefined-type-macros-missing.md: every `*TYPE__` macro diffed against `arm-none-eabi-gcc -dM -E -x c /dev/null`) · **Reported by:** qwen4-35b-iq4_xs

## Summary

tcc defines the four 32-bit type macros as `int` / `unsigned int` on every data model, but
arm-none-eabi-gcc predefines them as `long int` / `long unsigned int` on this target — the ARM EABI
(AC5) convention that `int32_t` has been `long int` for decades. Both are 32 bits and share Arm's
register class, so nothing in codegen or the ABI follows; the divergence is type identity. With
newlib's headers (what the IR tests' `-isystem/usr/arm-none-eabi/include` provides) `int_least32_t`
is `int` under tcc and `long int` under gcc, and `PRIiLEAST32` is `"i"` under tcc and `"li"` under
gcc — each toolchain internally consistent, the two different from each other.

Every other `*TYPE__` difference left after predefined-type-macros-missing.md is fixed is spelling
only (`short` vs `short int`, `unsigned short` vs `short unsigned int`, `long long` vs
`long long int` — same types) or a deliberate platform choice: `__WCHAR_TYPE__` is `int` here
because this tree emulates Linux/glibc for YasOS (where `wchar_t` is `int`), not arm-none-eabi's
bare-metal `unsigned int`; checked and not a defect.

## Reproducer

No -O level matters; this is a preprocessor divergence:

```console
$ ./armv8m-tcc -dM -E -x c /dev/null | grep -E '__(U)INT(LAST)?32_TYPE__'
#define __INT32_TYPE__ int
#define __UINT32_TYPE__ unsigned int
#define __INT_LEAST32_TYPE__ int
#define __UINT_LEAST32_TYPE__ unsigned int
$ arm-none-eabi-gcc -dM -E -x c /dev/null | grep -E '__(U)INT(LAST)?32_TYPE__'
#define __INT32_TYPE__ long int
#define __UINT32_TYPE__ long unsigned int
#define __INT_LEAST32_TYPE__ long int
#define __UINT_LEAST32_TYPE__ long unsigned int
```

The C-level consequence with newlib's headers:

```c
#include <stdint.h>
int_least32_t x;   /* tcc: int;  arm-none-eabi-gcc: long int (machine/_default_types.h) */
```

## Root cause

`include/tccdefs.h`, the unconditional "derived integer types" and "Least-width integer types"
sections (~lines 249-261): `__INT32_TYPE__`, `__UINT32_TYPE__`, `__INT_LEAST32_TYPE__` and
`__UINT_LEAST32_TYPE__` are defined `int` / `unsigned int` for every data model, and the ILP32
branch (`#if __SIZEOF_POINTER__ == 4`) does not override them. The divergence is
ILP32/Arm-specific: on LP64 host gcc agrees with tcc (`__INT32_TYPE__ int` there too).

Consumers, checked while filing:
- newlib `machine/_default_types.h` typedefs `__int_least32_t` / `__uint_least32_t` from
  `__INT_LEAST32_TYPE__` / `__UINT_LEAST32_TYPE__`; `sys/_intsup.h` maps the same macros through
  its keyword-to-number trick to the printf suffix (`int` → 2 → `""`, `long int` → 6 → `"l"`), so
  the `PRI*LEAST32`/`SCN*LEAST32` macros follow the typedef on each side.
- the tree's own `include/tcc_stdint.h` hardcodes `typedef int int32_t` and ignores the macros.

## Regression lock

None.

## Likely fix

Override the four macros in the ILP32 branch (`#if __SIZEOF_POINTER__ == 4` of `include/tccdefs.h`)
with `long` / `unsigned long` — arm-none-eabi-gcc's values. Before landing, check consumers that
assume `int32_t == int` (format strings, `_Generic`/`_Static_assert` type identity in YasOS code);
the tree's own headers and the current IR tests do not depend on it. Keep LP64/LLP64 at
`int`/`unsigned int` (host gcc agrees there).