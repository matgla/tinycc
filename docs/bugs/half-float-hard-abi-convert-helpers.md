# `_Float16` code does not link on x86_64 (ARM hard-float part fixed)

**Status:** open (x86_64: section "Second way", still fails 2026-12-24 at 586333f6bf with `undefined symbol '__gnu_h2f_ieee'`; the ARM hard-float part was fixed 2026-12-23 by adding `fp16.c` to `SOFT_SRCS` in `lib/fp/arm/{rp2350,vfpv4-sp,vfpv5-dp}/Makefile`) · **Severity:** link
error on FPU targets · **Found:** 2026-12-04 (while verifying the `_Float16` fix) · **Reported by:**
qwen3.8-flash-next

## Summary

The binary16 conversion helpers the `_Float16` fix calls (`__gnu_h2f_ieee`, `__gnu_f2h_ieee`, `__truncdfhf2`) were
added to the soft-float runtime only (`lib/fp/soft/fp16.c`, registered in `lib/fp/soft/Makefile`). A program
compiled with `-mfloat-abi=hard` links `libvfpv4sp.a` / `libvfpv5dp.a` / `librp2350fp.a` instead, none of which
defines them, and tcc does not fall back to libgcc for them.

## Reproducer

```c
#include <stdio.h>
volatile float v = 1.5f;
_Float16 h;
int main(void) { h = v; printf("%d\n", (int)(float)h); return 0; }
```

```
$ ./armv8m-tcc -ccompat -mcpu=cortex-m33 -mfloat-abi=hard -O1 t.c
tcc: error: undefined symbol '__gnu_f2h_ieee'
tcc: error: undefined symbol '__gnu_h2f_ieee'
```

The same file with `-mfloat-abi=soft` links and runs (it is what `tests/ir_tests/bug_half_float_types.c` uses).

## Likely fix

Move `fp16.c` up to `lib/fp/`, beside `fp_abi.h`, and list it in every variant's `SRCS`: the file is pure bit
manipulation, needs no FPU and no other part of the FP runtime, and its C signature is ABI-agnostic (the compiler
passes `float` / `double` in the registers the selected ABI says). Its only soft-specific part is
`soft_common.h`'s `FLOAT_EXPONENT_BIAS` / `DOUBLE_EXPONENT_BIAS` — move those to `fp_abi.h` or spell them locally.
`lib/fp/Makefile`'s `check-self-contained` compares `__aeabi_*` names only, so the new `__gnu_*` / `__trunc*hf2`
names do not make the other variants fail it.

Emitting a hardware `VCVT` between half and single instead of the call is a separate question (codegen, and only
for a unit that has one); not part of this report.

## Registered test

None. No test in the tree compiles `_Float16` with a hard float ABI; add one to the FP-ABI runs (`make full-test`'s
hard / softfp part) together with the fix.

**Fix complexity:** S (one shared source file plus the four variant Makefiles)

## Second way

**Found:** 2026-12-10 (Sonnet review of x86_64-gen.c `emit_*` helpers) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

The x86_64 target: x86_64-tcc does not link any `_Float16` conversion either. gen_cvt_half_runtime
(source/frontend/gen/type/cast.c:413) calls `__gnu_h2f_ieee` / `__gnu_f2h_ieee` / `__truncdfhf2`, which
exist only in lib/fp/soft/fp16.c (the ARM soft-float runtime); the x86_64 runtime (lib/Makefile `OBJ-x86_64`,
x86_64-libtcc1.a) has no binary16 helpers, so the link fails. Same cause as the hard-float case above: the
helpers were added to one runtime only.

```c
#include <stdio.h>
__attribute__((noinline)) float h(_Float16 a, _Float16 b) { return (float)(a + b); }
int main(void) { printf("%f\n", h(1.5, 2.25)); return 0; }
```

| build | result |
|---|---|
| hosts (gcc -O2, clang) | `3.750000` |
| x86_64-tcc -ccompat -O0 / -O1 | `tcc: error: undefined symbol '__gnu_h2f_ieee'` (judge verdict `error`) |

A float -> `_Float16` cast alone (`return (_Float16)x;`) fails with `undefined symbol '__gnu_f2h_ieee'`.
Fix: build fp16.c (or equivalents) into every runtime, x86_64-libtcc1.a included. Note (not checked): once it
links, `_Float16` arguments on x86_64 must follow the SysV ABI (passed in xmm, as gcc does) to interoperate.
