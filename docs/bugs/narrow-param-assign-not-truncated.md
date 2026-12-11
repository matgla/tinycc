# Assignment to a char or short parameter is not truncated

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_irop_from_token`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`h = n`, `h++`, `h += n`, `h /= n` on an `unsigned short` or `signed char` parameter leave the full 32-bit value in the
parameter. Later reads see the untruncated value. A local of the same type is right. Wrong at every level, -O0
included.

## Reproducer
`out/h.c` (also `out/f.c`, `out/g.c`, and line 16 of `out/c.c`):

```c
#include <stdio.h>
__attribute__((noinline)) void f(unsigned short h, int n){ h=n; printf("%d\n",h); }
__attribute__((noinline)) void g(unsigned short h, int n){ h++; printf("%d\n",h); (void)n; }
__attribute__((noinline)) void k(signed char h, int n){ h+=n; printf("%d\n",h); }
int main(){f(1,70000);g(65535,0);k(127,1);return 0;}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `4464` `0` `-128` |
| tcc -O0, -O1, -O2, -Os | `70000` `65536` `128` |

The judge's verdict is `o0`; -O1/-O2/-Os were run on QEMU with `tcc_run`. `out/g.c`: `param(65535,127,3)` prints
`65538 130` (hosts `2 -126`); its `local` (an `unsigned short` local, `h /= n`) prints the right `43691`.

## Root cause
Pass: none (front end).
`source/frontend/gen/store/vstore.c: vstore`, lines 1615-1621: for a `char`/`short` destination the cast is delayed
(`delayed_cast = 1`, `VT_MUSTCAST`), on the assumption that the store truncates. The delayed cast is resolved only
for an ASSIGN destination (line 1814: `if (op == TCCIR_OP_ASSIGN && (vtop->r & VT_MUSTCAST...)) force_charshort_cast();`),
and ASSIGN is chosen only for a `VT_LOCAL` destination with a vreg (line 1757). A parameter destination gets
`P0 <-- T1 [STORE]` (frontend IR of `out/f.c`: `T1 <-- T0 DIV P1; P0 <-- T1 [STORE]`), a register-resident value
that nothing narrows. The local in `out/g.c` gets `T5 <-- T4 SHL #16; V0 <-- T5 SHR #16`.

Missing condition: the pending char/short cast is resolved for every destination that is not narrow memory (a
parameter vreg as well as a local vreg).

## Regression lock
none

## Likely fix
At line 1814, also call `force_charshort_cast()` when the destination is a parameter vreg
(`TCCIR_DECODE_VREG_TYPE(vtop[-1].vr) == TCCIR_VREG_TYPE_PARAM`), or when the STORE's destination is not an lvalue in
memory. Check the value of the assignment expression (`x = (h = n)`) too.

**Fix complexity:** S
