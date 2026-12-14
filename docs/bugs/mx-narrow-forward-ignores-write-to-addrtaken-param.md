# ssa:loop_unroll_midexit forwards a narrow parameter binding over a store through the address of its source parameter

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (card of `mx_unroll`) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`mx_narrow_store_plan` replaces each read of a narrow VAR `V` (bound by `V <- X [STORE]`, an inlined helper's `unsigned char`
parameter) by `X & mask`, and drops the STORE. For this it checks that `X` is not redefined between the STORE and the read, and
that `X` is not an escaped VAR. A PARAM whose address is taken is neither: `mx_escaped` returns 0 for every vreg that is not a
VAR, and the redefinition test only looks at instructions that have `X` as destination, not at a store through a pointer to `X`.
The read then sees the new value of the parameter instead of the value the helper was called with.

Wrong code at -O2 and -Os, plain C (an `always_inline` helper). The program: `/home/mateusz/.cache/tinycc-review/son55/loop_unroll__mx_unroll/`c3.c`.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
static unsigned char *gp;
static inline __attribute__((always_inline)) int h(unsigned char b)
{
  *gp = 7;
  return b + 1;
}
NI int f(unsigned char n, int c)
{
  unsigned char dummy = 0;
  int s, i;
  gp = c ? &n : &dummy;
  s = 0;
  i = 0;
  for (;;) {
    s += h(n);
    i++;
    if (i == 3) break;
    s ^= 1;
  }
  return s * 1000 + n + dummy;
}
int main(void)
{
  printf("%d %d\n", f(200, 1), f(200, 0));
  return 0;
}
```

| level | output |
|---|---|
| clang -O0/-O2 with ASan+UBSan, gcc -O2, tcc -O0, tcc -O1 | `217007 601207` |
| tcc -O2, tcc -Os | **`24007 601207`** |

The judge names `ssa:loop_unroll_midexit` (`irexec`). With `c = 1`, `gp` points at `n`: the first copy must add `200 + 1`, the others
`7 + 1`.

After `ssa:loop_unroll_midexit`, the first copy (the STORE `V3 <-- P0` is gone):

```
0012: T2 <-- GlobalSym(1589)***DEREF*** [ASSIGN]
0013: T2***DEREF*** <-- #7 [STORE]          writes n
0014: T3 <-- P0 AND #255                    reads n again: 7, not 200
```

Before the pass the same place is `V3 <-- P0 [STORE]` ... `T3 <-- V3 [LOAD]`.

The same program with `unsigned char n = nn;` (a VAR instead of the PARAM) is right: `mx_escaped` stops it (line 997).

## Root cause

`source/opt/ssa/loop/loop_unroll.c`, `mx_narrow_store_plan` (979-1055), with `mx_escaped` (592-602):

- 996-999 accepts `X` as `mx_value_read` (a PARAM read from its home is a STACKOFF lvalue) unless `mx_escaped(xv)`;
- 593-594 `mx_escaped` returns 0 when the vreg is not a VAR, so an address-taken PARAM is never escaped;
- 1046 the memory-hazard test (`mem_hz`) is run only for `x_mem` (X read through a pointer vreg);
- 1048-1052 the redefinition test sees only a destination equal to `xv`; `T***DEREF*** <-- #7 [STORE]` has another destination.

Missing condition: **X, when read from a parameter's stack home, is not changed between the STORE and the last forwarded read (the
parameter's address is not taken, or no memory write lies between them)**.

## Regression lock

None.

## Likely fix

Let `mx_escaped` also answer for `TCCIR_VREG_TYPE_PARAM` (the addrtaken flag, and LEA of the PARAM), or apply the `mem_hz` scan of
`x_mem` to every X read from a stack slot.

**Fix complexity:** S
