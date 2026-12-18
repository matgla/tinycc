# Inline asm `"=r"` output to a `scalar_storage_order("big-endian")` member crashes with internal error

**Status:** open · **Severity:** correctness (compiler internal error on valid code) · **Found:** 2026-12-16 (review of `parse_asm_operands`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Using a member of a `scalar_storage_order("big-endian")` struct as an inline asm register output (`"=r"(s.x)`) passes an lvalue `SValue` with `sso_reversed == 1` straight into `TCCIR_OP_ASM_OUTPUT`, triggering `error: internal: byte-reversed scalar_storage_order operand reached the IR unswapped`.

## Reproducer
`out/t08_parse_asm_sso_out.c` (fails at every -O level):

```c
#include <stdio.h>

struct __attribute__((scalar_storage_order("big-endian"))) BE {
    int x;
};

__attribute__((noinline))
static int write_local_be(int v) {
    struct BE s = { 0 };
    __asm__("mov %0, %1" : "=r"(s.x) : "r"(v));
    return s.x;
}

int main(void) {
    printf("0x%x\n", (unsigned)write_local_be(0x11223344));
    return 0;
}
```

Output:
- `gcc -O2` (host): compiles and prints `0x11223344\n`
- `tcc -O0`: compile error `t08_parse_asm_sso_out.c:10: error: internal: byte-reversed scalar_storage_order operand reached the IR unswapped`

## Root cause
Pass: none (front end).
`source/frontend/tccasm.c:2995-2999` (`parse_asm_operands`) checks `test_lvalue()` on outputs and leaves `op->vt` pointing to the raw `sso_reversed == 1` lvalue. `asm_instr` (`tccasm.c:3314`) then passes `operands[i].vt` to `tcc_ir_put(..., TCCIR_OP_ASM_OUTPUT, ...)`, whose `svalue_to_iroperand` (`source/ir/tccir_operand.c:396`) aborts on `is_lval && sv->sso_reversed`.

Missing condition: a non-memory (`!strchr(op->constraint, 'm')`) output (or read-write) operand with `vtop->sso_reversed` must write into a native-order temporary and store back through `vstore()` (which performs the big-endian byte swap) instead of passing the unswapped lvalue to `TCCIR_OP_ASM_OUTPUT` / `asm_gen_code`.

## Regression lock
none

## Likely fix
For non-memory inline-asm outputs with `sso_reversed` (or bit-field outputs), allocate a temporary local/vreg for the asm output and emit a `vstore()` into the `sso_reversed` lvalue after `TCCIR_OP_ASM_OUTPUT` (or perform the byte swap in `asm_gen_code` output write-back).

**Fix complexity:** M
