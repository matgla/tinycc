# Inline asm with local `register T x __asm__("rN")` fails when another live variable is allocated to `rN`

**Status:** open · **Severity:** correctness (valid code rejected) · **Found:** 2026-12-16 (review of `parse_asm_operands` / `tcc_asm_emit_inline`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a function uses a local register variable (`register int rv __asm__("r4") = 7;`) as an inline asm operand while enough other variables are live across the asm statement that IR register allocation assigns `r4` to one of those other variables, compilation fails with `error: asm regvar requests register that's taken already`. `arm-none-eabi-gcc` compiles the program cleanly at `-O0` and `-O2`.

## Reproducer
`out/t15_parse_asm_regvar_live.c` (fails at every -O level):

```c
// expect: 170 40
#include <stdio.h>

__attribute__((noinline))
static int test_regvar_live(int a, int b, int c, int d) {
    int l0 = a + 1;
    int l1 = b + 2;
    int l2 = c + 3;
    int l3 = d + 4;
    register int r0v __asm__("r0") = a * 2;
    register int r1v __asm__("r1") = b * 2;
    int res;
    __asm__("add %0, %1, %2" : "=r"(res) : "r"(r0v), "r"(r1v));
    return res + l0 + l1 + l2 + l3;
}

__attribute__((noinline))
static int test_regvar_r4(int a, int b, int c, int d, int e, int f) {
    int v1 = a + b;
    int v2 = c + d;
    int v3 = e + f;
    int v4 = a * 2;
    int v5 = b * 2;
    register int rv __asm__("r4") = 7;
    int res;
    __asm__("add %0, %1, #1" : "=r"(res) : "r"(rv));
    return res + v1 + v2 + v3 + v4 + v5 - (v1 + v2 + v3 + v4 + v5) + 32;
}

int main(void) {
    printf("%d %d\n", test_regvar_live(10, 20, 30, 40), test_regvar_r4(1, 2, 3, 4, 5, 6));
    return 0;
}
```

Output:
- expected (`arm-none-eabi-gcc -O0` and `-O2` compile cleanly): `170 40\n`
- `tcc -O0`: compile error `t15_parse_asm_regvar_live.c:28: error: asm regvar requests register that's taken already`

## Root cause
Pass: none (front end / IR regalloc / inline asm lowering mismatch).
1. `source/frontend/tccasm.c:2991-2994` (`parse_asm_operands`) records `op->regvar = 1 + (vtop->sym->r & VT_VALMASK)` (`r4` -> `5`).
2. IR register allocation does not pin `rv` to `r4` or keep other live variables out of `r4` across the inline asm, so `v1`..`v5` gets `r4`, causing `tcc_ir_codegen_inline_asm_by_id` (`source/ir/codegen.c:1418`) to set `reserved_regs[4] = 1` (and line 1443 only clears `vals[i].pr0_reg`, not `op->regvar - 1`).
3. `asm_compute_constraints` (`source/backend/arch/arm/thumb/arm-thumb-asm.c:1103-1104`) then sees `is_reg_allocated(op->reg)` and aborts with `asm regvar requests register that's taken already`.

Missing condition: any register named by an inline asm `regvar` operand must be excluded from live non-operand intervals across that `INLINE_ASM` during register allocation (or saved/restored around the asm if held by another live value).

## Regression lock
none

## Likely fix
In the IR register allocator (`source/ir/regalloc*.c` / `source/machine/tccls.c`), mark `op->regvar - 1` as clobbered/forbidden for non-operand intervals live across `TCCIR_OP_INLINE_ASM` (just like `clobber_regs`).

**Fix complexity:** M
