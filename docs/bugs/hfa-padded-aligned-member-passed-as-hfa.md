# A float struct with an over-aligned member (padding) is passed as an HFA: the callee reads the padded member from the wrong offset (hard-float)

**Status:** open · **Severity:** correctness (miscompile, ABI) · **Found:** 2026-12-09 (Sonnet review of `hfa_scan`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
AAPCS-VFP takes an aggregate as a homogeneous aggregate only when it has no padding: its size is the element count
times the base type size (GCC `aapcs_vfp_sub_candidate`: "There must be no padding"; clang `isHomogeneousAggregate`
checks the same). `hfa_scan` counts the float/double members only, so
`struct P { float a; float b __attribute__((aligned(8))); }` (size 16, `b` at offset 8) is a 2-float HFA for tcc.
Under -mfloat-abi=hard the caller loads s0/s1 from offsets 0 and 4 and the callee stores s0/s1 back to offsets 0
and 4 of its copy, then reads `b` from offset 8: it gets padding. The same happens for
`struct D { double a; double b __attribute__((aligned(16))); }`. Besides the wrong value inside one TU, the struct is
passed differently from GCC/clang (they pass it in core registers / on the stack).

## Reproducer
```c
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard")
#endif
#include <stdio.h>
struct P { float a; float b __attribute__((aligned(8))); };
__attribute__((noinline)) float sumP(struct P p, float x) { return p.a * 1.0f + p.b * 10.0f + x * 100.0f; }
__attribute__((noinline)) struct P mkP(float a, float b) { struct P p; p.a = a; p.b = b; return p; }
int main(void)
{
  struct P p = mkP(1.0f, 2.0f);
  printf("%g %g\n", (double)p.a, (double)p.b);
  printf("%g\n", (double)sumP(p, 3.0f));
  return 0;
}
```
(the pack's out/p2.c adds the `struct D` variant and a padding-free `struct E { float a; struct {} e; float b; }`
control, which is right.)

| | output (p2.c) |
|---|---|
| hosts (gcc -O2, clang -O2, clang ASan+UBSan) | `1 2` / `321` / `1 2` / `321` / `321` |
| tcc -O0, -O1, -O2, -Os | `1 2` / `301` / `1 2` / `301` / `321` |

Judge verdict: `o0`; every level was run on QEMU (`tcc_run`). The same code is generated with `-mfloat-abi=hard
-mfpu=fpv5-sp-d16` on the command line (no pragma): at -O0 `callP` does `vldr s0,[r4]; vldr s1,[r4,#4]`, and `sumP`
stores s0/s1 to `[r7,#0]`/`[r7,#4]` and loads `b` from `[r7,#8]` (disassembly).

## Root cause
Pass: none (ABI classification).
source/backend/arch/arm/thumb/arm-thumb-emit.c:1585-1599 (`hfa_scan`, struct branch): sums the member counts and
returns them without comparing the struct's size with count * base size; `gfunc_hfa` (1613-1626) and
`is_hgen_float_aggr` (1604-1608) take that count as is. The callers that act on it: arm-thumb-callsite.c:284 (call
layout) and source/ir/gen/params.c:246 / 680 (callee parameter descriptor), struct_arg_split.c:206/290.
Missing condition: an aggregate is an HFA only if `type_size(type) == count * (base == VT_DOUBLE ? 8 : 4)`.
(Inference, not run: a padded struct wider than 8 bytes with count*base > 8, e.g. three floats and an aligned(8)
fourth, would also be returned in s-registers by `gfunc_sret_vfp_words` from the wrong offsets; the same check
fixes it.)

## Regression lock
none

## Likely fix
In the struct branch of `hfa_scan` (or once in `gfunc_hfa` and `is_hgen_float_aggr`), return 0 when
`type_size(type, &align) != count * base_size`.

**Fix complexity:** S
