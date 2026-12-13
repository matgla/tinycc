# A constant `_Complex` integer source is extended with the destination's signedness

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `vstore_value_1`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

**Fix complexity:** S

## Summary

Assigning a constant `_Complex` integer to a `_Complex` of another element type builds a temporary of the source's
width but the destination's signedness. The later conversion then sign-extends an unsigned source, or zero-extends a
signed one.

Missing condition: the temporary holding a constant complex source must keep the source type's `VT_UNSIGNED`, not the
destination's.

## Reproducer

`out/cuns.c`:

```c
#include <stdio.h>
__attribute__((noinline)) static void w(_Complex unsigned long long *p)
{ *p = (_Complex int)(-1 - 2i); }
__attribute__((noinline)) static void u(_Complex int *p)
{ *p = (_Complex unsigned char)(200 + 100i); }
__attribute__((noinline)) static void s(_Complex unsigned *p)
{ *p = (_Complex signed char)(-3 - 4i); }
__attribute__((noinline)) static void f(_Complex double *p)
{ *p = (_Complex unsigned)(3000000000u + 4000000000u * 1i); }
int main(void)
{
  _Complex unsigned long long a; _Complex int b; _Complex unsigned c; _Complex double d;
  w(&a); u(&b); s(&c); f(&d);
  printf("%llx %llx\n", (unsigned long long)__real__ a, (unsigned long long)__imag__ a);
  printf("%d %d\n", __real__ b, __imag__ b);
  printf("%x %x\n", __real__ c, __imag__ c);
  printf("%.0f %.0f\n", __real__ d, __imag__ d);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang | `ffffffffffffffff fffffffffffffffe` / `200 100` / `fffffffd fffffffc` / `3000000000 4000000000` |
| tcc -O0, -O1, -O2, -Os | `ffffffff fffffffe` / `-56 100` / `fd fc` / `-1294967296 -294967296` |

Judge verdict `o0`; every level run on QEMU through `tcc_run`.

## Root cause

Pass: none (front end). `source/frontend/gen/store/vstore.c`, `vstore_value_1`, the constant complex integer path:
line 557 (`src_sv.type = vtop->type;`) runs after the constant was popped, so `vtop` is the destination; only the basic
type is replaced with `src_bt`. The comment "use dest type since they match at this point" is false when the element
types differ. The conversion at 602 (`src_elem_type`) then reads `VT_UNSIGNED` from that type.

## Regression lock

None.

## Likely fix

Save `vtop->type` before the `vpop()` at line 511 and build `src_sv.type` (and the two `elem_type`s) from it. Line 480
(floating constant) takes the destination type the same way; it has no signedness there, but should be changed too.
