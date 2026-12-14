# CMP+SELECT peephole compares with the address of `*(int *)ADDR` instead of the value read (-O1 up)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `tcc_gen_machine_subs_eq_select_01`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A read of a constant address is a `MACH_OP_IMM` with `needs_deref`. `tcc_gen_machine_subs_eq_select_01` tests only
`src2.kind == MACH_OP_IMM` (line 2725), and its caller (`case TCCIR_OP_CMP`, source/ir/codegen.c) tests only the
kind too (line 5736). The peephole emits `SUBS dst, src1, #ADDR`: the load is gone and the address is the comparand.

## Reproducer
`out/subsdref.c`, judged `hit`.
```c
#include <stdio.h>
#ifdef __TINYC__
__attribute__((noinline)) int ne(int x) { return x == *(int *)0x20000000 ? 0 : 1; }
__attribute__((noinline)) int rd(void) { return *(volatile int *)0x20000000; }
__attribute__((noinline)) int check(int x) { return ne(x) == (x != rd()); }
#else
__attribute__((noinline)) int check(int x) { return x != 0; }
#endif
int main(void) { printf("%d\n", check(0x20000000)); return 0; }
```
| level | output |
|---|---|
| hosts, tcc -O0 | `1` |
| tcc -O1, -O2, -Os | `0` |

Code of `ne`: -O0 `mov.w r1,#0x20000000; ldr r2,[r1]; cmp r0,r2; ite ne; ...` (right);
-O1 `subs.w r0,r0,#536870912; it ne; movne r0,#1; bx lr` (the read is gone).

## Root cause
Pass: none (the codegen SUBS+IT peephole in `case TCCIR_OP_CMP`, source/ir/codegen.c:5729-5762, gated by `cg_peep`;
no TCC_DISABLE_PASS name). `-O1 -fno-peephole` keeps the `ldr` and is right (disassembly checked), which locates the
fault in this peephole. Function: source/backend/arch/arm/thumb/arm-thumb-alu.c, `tcc_gen_machine_subs_eq_select_01`,
line 2725, and the caller's test at source/ir/codegen.c:5736.
Missing condition: `src2.needs_deref` must be 0 (return 0 otherwise). The caller already rejects a 64-bit `src1`; a
64-bit `src2` is not shown to reach here (inference: a defensive `src2.is_64bit` test costs nothing).
Same class as thumb-mul-by-const-mop-multiplies-by-deref-address.md, different function.

## Regression lock
none

## Likely fix
Add `if (src2.needs_deref || src2.is_64bit || src1.is_64bit) return 0;` at the top of the function (and
`!subs_a.src2.needs_deref` in the caller's test at codegen.c:5736, so the CMP is emitted normally).

**Fix complexity:** S
