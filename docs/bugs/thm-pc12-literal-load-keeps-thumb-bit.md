# R_ARM_THM_PC12 literal load from a function symbol reads one byte late

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `relocate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ldr.w r, func` (func defined later) loads from `func + 1`: the Thumb bit of the symbol value is used as part of
the data address.

## Reproducer
Program `out/ldrfn.c`. Judge: o0. The hosts take the `#else` model; by AAELF, R_ARM_THM_PC12 is `S + A - Pa` (no
Thumb bit T), so the load must read the first word of `later`.

| build | output |
|---|---|
| hosts (model) | `1` `10` |
| tcc -O0, -O1, -O2, -Os | `0` `10` |

```c
#include <stdio.h>
#include <stdint.h>
int later(int);
__attribute__((noinline)) int f(int a)
{
#ifdef __arm__
  unsigned r;
  const unsigned char *p;
  unsigned v;
  __asm__ volatile("ldr.w %0, later" : "=r"(r));
  p = (const unsigned char *)((uintptr_t)later & ~(uintptr_t)1);
  v = p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
  return (r == v) + a;
#else
  return 1 + a;
#endif
}
__attribute__((noinline)) int later(int x) { return x * 3 + 7; }
int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", later(1));
  return 0;
}
```

## Root cause
Pass: none (linker). `source/backend/arch/arm/arm-link.c:relocate`, R_ARM_THM_PC12 (case at 344, offset at line 359), uses `val` with bit 0 set (read from the code; inference, not traced: the run shows only that the loaded word differs from the first word of `later`). R_ARM_THM_PC8 (case at 380, offset at line 395)
does the same, and by reading its `x & 3` test (line 396) would reject `ldrd` from a function (not run).
Missing condition: a literal load addresses data, so the Thumb bit of an STT_FUNC symbol must not be in the offset.

## Regression lock
none

## Likely fix
In both cases clear bit 0 of `val` when the symbol is STT_FUNC. Leave R_ARM_THM_ALU_PREL_11_0 (adr) as it is.

**Fix complexity:** S
