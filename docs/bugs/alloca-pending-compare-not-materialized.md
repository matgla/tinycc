# `__builtin_alloca(a < b)` and `__builtin_alloca(a && b)` pass the raw comparison operand as the byte count

**Status:** open · **Severity:** correctness (miscompile / stack overflow, every level) · **Found:** 2026-12-14 (review of `unary_builtin_alloca`) · **Reported by:** Gemini 3.1 Pro (Antigravity)

## Summary
`unary_builtin_alloca` converts its argument with `parse_builtin_params(0, "l")` (`size_t`, 32-bit unsigned on ARM) and passes `size_sv = *vtop` straight to `tcc_ir_gen_vla_alloc` (and `bcheck_alloca`). Because converting a 32-bit `VT_CMP`/`VT_JMP` expression (such as `a < b` or `a && b`) to `unsigned long` leaves the pending comparison unmaterialized on `vtop`, `VLA_ALLOC` receives `a` or `b` as the allocation size instead of `0`/`1`, crashing at runtime when the operand is large.

Separately, when `tcc_state->ir == NULL` (file-scope unevaluated contexts like `_Generic(__builtin_alloca(1), ...)`), `unary_builtin_alloca` skips `if (tcc_state->ir)` and leaves `size_t` on `vtop` instead of pushing `void *`.

## Reproducer
`/tmp/tinycc-review/alloca_cmp.c`:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b) {
    volatile char *p = __builtin_alloca(a < b);
    p[0] = 42;
    return p[0];
}
__attribute__((noinline)) int g(int a, int b) {
    volatile char *p = __builtin_alloca(a && b);
    p[0] = 7;
    return p[0];
}
int main(void) {
    printf("%d %d\n", f(100000000, 200000000), g(1, 100000000));
    return 0;
}
```
- `gcc -O2` and `clang -O2 -fsanitize=undefined,address`: `42 7` (`rc=0`)
- `armv8m-tcc` (QEMU `mps2-an505`) at `-O0`, `-O1`, `-O2`, `-Os`: crashes with `rc=-6` (allocates `100000000` bytes on the stack).

File-scope type bug (`/tmp/tinycc-review/cplx_types.c`):
```c
_Static_assert(_Generic(__builtin_alloca(1), void *: 1, default: 0), "alloca must be void*");
```
- `gcc -c`, `clang -c`: `rc=0`
- `armv8m-tcc -ccompat -O0 -c`: fails `_Static_assert` (`error: alloca must be void*`).

## Root cause
Pass: none (front end). `source/frontend/gen/builtin/fp.c`, `unary_builtin_alloca`:
- Lines 53, 59, 65-66, 75: `parse_builtin_params(0, "l")` leaves `VT_CMP`/`VT_JMP` pending on `vtop`. Even under `-b` (line 65), `if (vtop->r & VT_LVAL)` only materializes lvalues, not pending compares/jumps.
- Line 54 (`if (tcc_state->ir)`): when `tcc_state->ir == NULL`, nothing pops the argument or pushes `void *`.

Missing conditions:
1. Materialize any `VT_CMP`/`VT_JMP`/`VT_JMPI` (or lvalue) on `vtop` via `gv(RC_INT)` before passing `size_sv` to `tcc_ir_gen_vla_alloc` and `bcheck_alloca`.
2. Always pop the parsed size argument and push `void *` even when `tcc_state->ir == NULL`.

## Regression lock
none.

## Likely fix
Call `gv(RC_INT)` before `size_sv = *vtop;` at `fp.c:59`, and add an `else { vpop(); type.t = VT_VOID; mk_pointer(&type); vpushi(0); vtop->type = type; }` when `!tcc_state->ir`.

**Fix complexity:** S
