# Dropping a store of an unwritten narrow value leaves a wider destination outside the narrow type's range

**Status:** open · **Severity:** correctness (miscompile; needs a read of an indeterminate value) · **Found:** 2026-12-07 (review of `dfe_undef_loads`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`int g = t[40];`, where `t` is an `unsigned char` array and byte 40 was never written, must leave
`g` in 0..255: the byte is unspecified, but it is a byte. tcc removes the load and then the store, so
`g` keeps its old value (1000). The same happens with `unsigned short` into `int`.

## Reproducer

```c
#include <stdio.h>
#include <string.h>
int g = 1000;
unsigned char src[64], oo[64];

__attribute__((noinline)) void h(int k)
{
  unsigned char t[48];
  memcpy(t, src, 16);
  if (k)
    t[20] = k;
  memcpy(oo, t, 8);
  g = t[40];
}

int main(void)
{
  for (int i = 0; i < 64; i++)
    src[i] = i;
  h(1);
  printf("%d %d\n", g >= 0 && g <= 255, oo[3]);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan), tcc -O0 | `1 3` |
| tcc -O1, -O2, -Os | `0 3` |
| tcc -O1, -O2 with `TCC_DISABLE_PASS=frame_undef` | `1 3` |
Programs: `out/wide2.c` (above), `out/wide.c` (the `unsigned short` case).

The address of `t` is taken, so the read is of an unspecified value, not undefined behaviour under
C11 6.3.2.1p2.

## Root cause

Pass: frame_undef (TCC_DISABLE_PASS=frame_undef fixes it).
`source/ir/frame_dfe.c`: `dfe_undef_loads` (lines 1757-1763 and 1775-1780); `dfe_undef_stores` by reading only (not
reproduced). They accept a STORE as the TEMP's use by looking at the value operand only. A STORE whose destination
is wider than the loaded value extends that value, and dropping it also drops the extension.

Missing condition: the STORE's destination is no wider than the value the deleted LOAD produced.

## Regression lock
none

## Likely fix

In `dfe_undef_loads`, set `stores[t]` only when `dfe_width(dest)` is non-zero and at most
`dfe_width(src)` of the LOAD; otherwise count the reference in `other[t]`. `dfe_undef_stores` should
get the same test against the TEMP's btype (its undefined TEMPs may be narrow too; not reproduced).

**Fix complexity:** S
