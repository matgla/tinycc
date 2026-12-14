# x86_64: a signed 32-bit int living in an XMM register converts to float as unsigned

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `x86_fp_mop_impl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When the bits of a `float` are reinterpreted as `int` (memcpy, union) and the value stays in the float's XMM register,
`CVT_ITOF` gets a `MACH_OP_VFP_REG` source. `load_value` reads it with `movd`, which zero-extends, and the 64-bit
`cvtsi2ss`/`cvtsi2sd` then converts a negative int as `2^32 + i`.

## Reproducer
Target x86_64 (x86_64-tcc -ccompat).
`out/e.c` (also `out/f.c`, converting to double; the union form is in `out/a.c`, which prints the right value for
`pun` but the wrong one for `pun2`).

```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) double pun2(float x, float y){ float f = x+y; int i; memcpy(&i,&f,4); float g = i; return g + f; }
int main(void){ printf("%a\n", pun2(-1.5f,-3.f)); }
```

| level | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `-0x1.fb8p+29` |
| tcc -O1, -O2, -Os | `0x1.812p+31` |

Judge verdict `hit` (x86_64-tcc). -O1 code:

```
addss    %xmm1,%xmm0
movd     %xmm0,%r11d      ; zero-extends
cvtsi2ss %r11,%xmm1       ; 64-bit convert, no sign extension
```

## Root cause
Pass: none (x86_64 back end). That the -O1 allocator keeps the int in the float's XMM register is an inference from
the disassembly above (`movd %xmm0,%r11d` straight after the `addss`); -O0 goes through memory and is right.
`source/backend/arch/x86_64/x86_64-gen.c: x86_fp_mop_impl`, lines 3844-3846: only sources narrower than 4 bytes are
extended, on the claim that `load_value` already extends a 4-byte value by its type. That is not true of its
`MACH_OP_VFP_REG` case (lines 640-642, `emit_xmm_to_gpr` at line 451, which takes no `sgn` and always emits a zero-extending `movd`).

Missing condition: a signed 4-byte source must be sign-extended to 64 bits whatever kind of home it has.

## Regression lock
none

## Likely fix
Line 3845: `if (mop_size(&src1) < 8)`, as the x87 `TCCIR_OP_CVT_ITOF` path does at lines 3398-3399. Other readers of `load_value` that rely on a
sign-extended signed int would need the extension in its `MACH_OP_VFP_REG` case instead (a `long long r = i` variant,
`out/p.c`, printed the right value).

**Fix complexity:** S
