# TCC_IR_SAVE drops the base integer type of `_Complex long long` / `_Complex short` / `_Complex char`

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-16 (group review of `source/ir/tir.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`tir_decl_str` relies on `type_to_str` (`source/frontend/gen/type/compare.c`) to spell types. `type_to_str` handles `VT_COMPLEX` only for `VT_FLOAT`, `VT_DOUBLE`, and `VT_LDOUBLE`, and for all integer complex types (`_Complex long long`, `_Complex int`, `_Complex short`, `_Complex char`) prints bare `"_Complex"`. TinyCC parses bare `_Complex` as 8-byte `int _Complex`, so for `_Complex long long` (16 bytes) inside a struct, `tir_emit_struct`'s `_Static_assert` fails and the saved IR file is rejected.

## Reproducer
`out/b_cpx_llong_struct.c` (`// judge: tir`):
```c
// judge: tir
#include <stdio.h>

struct CpxLL {
  _Complex long long z;
};

__attribute__((noinline)) long long f(struct CpxLL *p)
{
  return __real__ p->z + __imag__ p->z + (long long)sizeof(struct CpxLL);
}

int main(void)
{
  struct CpxLL b = { 3 + 4i };
  printf("%lld\n", f(&b));
  return 0;
}
```
Saved `f.c`:
```c
struct CpxLL
{
  _Complex z;
};
_Static_assert(sizeof(struct CpxLL) == 16, "tir: struct CpxLL has another layout");
```
- `-O0`, `-O1`, `-O2`, `-Os`: `judge` verdict `hit` (`rejected`: `f.c:7: error: tir: struct CpxLL has another layout`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_decl_str` (line 323) calls `source/frontend/gen/type/compare.c:type_to_str` (lines 114-124), whose `if (t & VT_COMPLEX)` branch handles only `VT_FLOAT`, `VT_DOUBLE`, and `VT_LDOUBLE` and falls back to `"_Complex"` without spelling `bt` (`VT_BYTE`, `VT_SHORT`, `VT_INT`, `VT_LLONG`, `VT_LONG`).
Missing condition: formatting a `VT_COMPLEX` type must include its integer base type (e.g. `char _Complex`, `short _Complex`, `int _Complex`, `long _Complex`, `long long _Complex`).

## Regression lock
none

## Likely fix
In `source/frontend/gen/type/compare.c:type_to_str` (lines 114-124), emit the integer base type before `" _Complex"` for `VT_BYTE`, `VT_SHORT`, `VT_INT`, and `VT_LLONG` (respecting `VT_LONG` and `VT_UNSIGNED` / `VT_DEFSIGN`).

**Fix complexity:** S
