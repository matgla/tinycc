# cast<bits(T)> of a bit-field copies only the field's bits and reads a whole T

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yc_apply`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A bit-field operand keeps VT_BITFIELD in the type of the temporary, so only N bits are stored; the rest of the T read back is stale stack.

## Reproducer
out/bf.c (also out/fl.c):

```c
// expect: 5 5
// expect: 5
#pragma yasc
#include <stdio.h>
struct S { unsigned a : 3; unsigned b : 29; };
__attribute__((noinline)) static void dirty(void)
{
  volatile unsigned x[32];
  for (int i = 0; i < 32; i++)
    x[i] = 0xffffffffu;
}
__attribute__((noinline)) static unsigned f(struct S s)
{
  return cast<bits(unsigned)>(s.a);
}
__attribute__((noinline)) static int g(struct S s)
{
  return cast<bits(int)>(s.a);
}
int main(void)
{
  struct S s = { 5, 1234 };
  dirty();
  unsigned a = f(s);
  dirty();
  int b = g(s);
  printf("%u %d\n", a, b);
  dirty();
  printf("%u\n", f(s));
  return 0;
}
```
| program | expected (`// expect:`) | tcc -O0 | tcc -O1 | tcc -O2 |
|---|---|---|---|---|
| bf.c | `5 5` / `5` | `4294967293 -3` / `4294967293` | as -O0 | `5 5` / `5` (stale bits happen to be 0) |
| fl.c | `3f800000` / `5` | `3f800000` / `1281` | as -O0 | as -O0 |

Judge verdict o0 for both; -O1/-O2 runs by verification. Whether `bits(T)` of a bit-field should
instead be rejected at compile time (a bit-field has no bytes of its own) is a language question;
either way the current code reads uninitialised stack.

## Root cause
source/frontend/gen/type/yasc_cast.c: yc_apply:763-766 passes the operand to yc_bit_cast with its bit-field type; yc_bit_cast:566-568 clears storage and qualifiers but not VT_BITFIELD. Pass: none (front end).
Missing condition: the operand of bits(T) must be converted to its plain value type before it is copied and its size compared.

## Regression lock
none

## Likely fix
In yc_apply, load a bit-field operand (gv) before the size test and yc_bit_cast; decide whether the size is the declared type's.

**Fix complexity:** S
