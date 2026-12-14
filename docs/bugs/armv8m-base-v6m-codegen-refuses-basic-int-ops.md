# Cortex-M23 (armv8-m.base) and armv6-m: `a & b`, `a << b`, `a * b` (-O0) and `a / b`, `a * 3` (every level) stop with "thop_emit: no variant matched"

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-11 (Sonnet review of `thop_feats_from_march`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
With a t32-less profile (`-march=armv8-m.base`, `-mcpu=cortex-m23`, `-march=armv6-m`, all built by
`thop_feats_from_march`), the Thumb backend emits T32-only encodings for plain int code and has no T16 fallback,
so the compile stops with `thop_emit: '<op>': no variant matched ... missing features: t32` and
`compiler_error: received invalid opcode: 0x0`. Further, the armv8-m.base profile lacks `.div`, although ARMv8-M
Baseline has SDIV/UDIV (arm-none-eabi-gcc emits `sdiv` for it). The judge cannot pass `-march`/`-mcpu`, so this was
found and checked with direct armv8m-tcc runs only.

## Reproducer
```c
int f(int a,int b){return a*b;}
int h(int a,int b){return a&b;}
int s(int a,int b){return a<<b;}
int g(int a){return a*3;}
int d(int a,int b){return a/b;}
```
`armv8m-tcc -ccompat -O<n> -mcpu=cortex-m23 -mthumb -mfloat-abi=soft -c` (one function per file):

| function | arm-none-eabi-gcc -march=armv8-m.base / armv6-m | tcc -O0 | tcc -O1 / -O2 |
|---|---|---|---|
| `a * b` | `muls` | `'mul': no variant matched (T1: missing features: t32)` | ok (`muls r0, r1`) |
| `a & b` | `ands` | `'and': no variant matched (T2: missing features: t32)` | ok |
| `a << b` | `lsls` | `'lsl': no variant matched` | ok |
| `a / b` | `sdiv` (v8-M.base), `__aeabi_idiv` (v6-M) | `'sdiv': no variant matched (T1: missing features: t32, div)` | same |
| `a * 3` | `lsls` + `adds` | `'add': no variant matched (T4: missing features: t32)` | same |

Same results with `-march=armv8-m.base` and `-march=armv6-m`. `a + b`, `a - b`, `a % b` compile. At -O1 a larger
function (`int x=a*b; return x+a+b+c;`) also fails with `'mla': no variant matched`.

## Root cause
Pass: none (Thumb backend instruction selection).
- At -O0 the operands are in three distinct registers (on cortex-m33 the same code is `mul.w r2, r0, r1`,
  `and.w r2, r0, r1`, `lsl.w r2, r0, r1`). The T16 forms need rd equal to a source; e.g.
  source/backend/arch/arm/thumb/thop_mul.c:68-84 `th_mul` uses `TH_MUL_T16` (`muls`, line 36) only when
  `rd == rm || rd == rn` and otherwise falls to the T32 entry (line 37) with no `mov rd, rn; muls rd, rm` fallback for
  a t32-less profile. `and`/`lsl` behave the same way (inference from the messages and the cortex-m33 disassembly).
- `a * 3` becomes `add.w rd, rn, rn, lsl #1` at every level (cortex-m33 disassembly), a T32-only shifted-register
  form (mul-by-constant lowering, arm-thumb-alu.c:2175 `thumb_try_mul_by_const_mop` / 2765 `mla_imm_mul_as_shift`;
  which one is used here is inferred).
- `a / b`: source/backend/arch/arm/thumb/thumb.c:65 `THOP_PROFILE_ARMV8M_BASE_CORE` has no `.div`, and
  thop_shapes_def.h:940-946 `THOP_SHAPE_DIV` requires `.t32 = 1, .div = 1`; on v6-M there is no lowering to the
  `__aeabi_idiv` helper.

Missing condition: on a profile without t32, every IR operation is lowered to T16 sequences (or a library call), and
the armv8-m.base profile carries the SDIV/UDIV feature it has.

## Regression lock
none

## Likely fix
Add `.div = 1` to `THOP_PROFILE_ARMV8M_BASE_CORE` and let the DIV shape (the 32-bit SDIV/UDIV encodings exist in
v8-M Baseline) require `div` only; call `__aeabi_idiv`/`__aeabi_uidiv` when `div` is absent. In the three-operand
ALU/MUL wrappers, when T32 is not available and rd is neither source, emit `mov rd, rn` then the two-operand T16 form
(taking care when rd == rm). Make the mul-by-constant lowering use `lsls` + `adds` without a shifted operand on
t32-less profiles. Not verified.

**Fix complexity:** L
