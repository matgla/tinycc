# `int __attribute__((mode(QI)))` becomes `unsigned char` on ARM (plain char's signedness)

**Status:** open · **Severity:** correctness (wrong code at every level) · **Found:** 2026-12-07 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`mode(QI)` replaces the base type with VT_BYTE but leaves VT_DEFSIGN unset (nothing in `int` sets it). At the end
of `parse_btype_body` the plain-`char` rule (`char_is_unsigned`, on for ARM) treats any VT_BYTE without
VT_DEFSIGN as plain `char` and makes it unsigned. GCC gives `int __attribute__((mode(QI)))` the signedness of
`int`: signed char.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int v) { int __attribute__((mode(QI))) q = v; return q; }
int main(void) { printf("%d\n", f(-1)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `-1` |
| tcc -O0, -O1, -O2, -Os | `255` |

Run on QEMU (mps2-an505, `tcc_run`). The pack's `out/b.c` (judge verdict `o0`) shows the same line; its
`__attribute__((mode(QI))) T r` with `typedef int T` is right (`-1`).

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/btype.c:502-508: `attr_mode` sets `t = (t & ~(VT_BTYPE | VT_LONG)) | u` with `u = VT_BYTE`.
- btype.c:899-903: `if ((t & (VT_DEFSIGN | VT_BTYPE)) == VT_BYTE) t |= VT_UNSIGNED;` cannot tell plain `char`
  from a byte made by `mode()`.
Missing condition: only a type written as plain `char` takes the target's char signedness; a `mode(QI)` byte keeps
the signedness of the integer type it replaced (signed unless `unsigned` was written).

## Regression lock
none

## Likely fix
In the `attr_mode` branch, set VT_DEFSIGN when the new base type is VT_BYTE (the unsigned bit, if written, is
already in `t`).

**Fix complexity:** S
