# and64_narrow turns a volatile 64-bit read into a 32-bit `ldr` (-O1 up)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `tcc_ir_opt_and64_narrow`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`and64_narrow` rewrites `T(i64) = X AND #mask` with a zero high mask word to a 32-bit AND, and narrows `src1` to
32 bits. When `src1` is a memory operand (`GlobalSym***DEREF***`) rather than a vreg, that changes the access: a
volatile `uint64_t` is then read with one 32-bit `ldr` instead of the 64-bit access the program asks for
(C 6.7.4: a volatile object is accessed as written; a device register read of 8 bytes becomes 4). The value is right
on little-endian, so the output-comparing judge cannot see it; the disassembly can.

## Reproducer
```c
#include <stdint.h>
extern volatile uint64_t g;
unsigned r(void) { unsigned t = g & 0xff; return t; }
```
`r` at -O0, and at -O1 with `TCC_DISABLE_PASS=and64_narrow` (8-byte read):
```
   0:	f8d9 3000 	ldr.w	r3, [r9]        R_ARM_THM_BF18 g
   4:	e9d3 2c00 	ldrd	r2, ip, [r3]
   8:	b2d0      	uxtb	r0, r2
```
at -O1, -O2, -Os (4-byte read):
```
   0:	f8d9 3000 	ldr.w	r3, [r9]        R_ARM_THM_BF18 g
   4:	6819      	ldr	r1, [r3, #0]
   6:	b2c8      	uxtb	r0, r1
```
Frontend IR: `T0 <-- GlobalSym(1400)***DEREF*** AND #255`. Original program:
`and64_narrow__tcc_ir_opt_and64_narrow/out/v.c`.

## Root cause
Pass: `and64_narrow` (source/opt/function_pipeline.c:335, -O1 up; `TCC_DISABLE_PASS=and64_narrow` restores the
`ldrd`).
- source/opt/flat/fusion/and64_narrow.c:99-101 only requires `irop_needs_pair(src1)`; lines 128-130 set
  `ns1.btype = IROP_BTYPE_INT32` on it, which for an lvalue operand is the width of the load.
Missing case: `src1.is_lval` (at least when `tcc_ir_access_is_volatile(ir, src1)`). The header comment (lines 36-37)
assumes the narrowing changes nothing another reader sees, which holds for vregs only. (The former
and64-narrow-wrong-value-in-64bit-mix.md was not an and64_narrow defect: phi copies shared orig_index 0 with the
first instruction, test bug_phi_copy_orig_index_alias.)

## Regression lock
none

## Likely fix
`if (src1.is_lval && tcc_ir_access_is_volatile(ir, src1)) continue;` before the rewrite (a non-volatile 64-bit load
narrowed to its low word is fine on little-endian Arm).

**Fix complexity:** S
