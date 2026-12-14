# `__builtin_ffs/popcount/parity(cmp)` passes the compare's operand, not its 0/1 value

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_chk`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The bit builtins (`__builtin_ffs*`, `__builtin_popcount*`, `__builtin_parity*`, the clz/ctz helper calls) cast
their argument with `gen_cast` and hand `vtop` straight to `gen_builtin_libcall`, which emits
`TCCIR_OP_FUNCPARAMVAL` on it. When the argument is a comparison or a logical expression (`a > b`, `a && b`, `!a`),
`vtop` is still a pending VT_CMP / VT_JMP value; the cast of an int to (unsigned) int is a no-op and does not
materialise it. The call then receives whatever register the compare left: for `popcount(a > b)` the `cmp r0, r1`
is followed directly by `bl __popcountsi2`, so the helper gets `a`; for `ffs(a && b)` the false path skips the
0/1 select and passes `b`.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f1(int a, int b) { return __builtin_popcount(a > b); }
__attribute__((noinline)) int f2(int a, int b) { return __builtin_ffs(a && b); }
__attribute__((noinline)) int f3(int a) { return __builtin_ffs(!a); }
int main(void) { printf("%d %d %d\n", f1(7, 5), f2(1, 4), f3(0)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `1 1 1` |
| tcc -O0, -O1, -O2, -Os | `3 3 0` |

Run on QEMU (mps2-an505, `tcc_run`). The pack's `out/ffs.c`, `out/cmp.c`, `out/cmp1.c` show the same (judge verdict
`o0`). -O0 disassembly of `f1`: `cmp r0, r1` / `bl <popcount helper>` with nothing between.

## Root cause
Pass: none (front end).
- source/frontend/gen/builtin/chk.c:660-665: `gen_cast(&arg_type)` then `gen_builtin_libcall(func_tok, 1, VT_INT)`.
- source/frontend/gen/builtin/misc.c:135-139: `gen_builtin_libcall` puts `FUNCPARAMVAL` on `vtop[i - (argc-1)]` as it
  is, without `gv()` / `tcc_ir_codegen_cmp_jmp_set`.
Missing condition: a pending VT_CMP / VT_JMP argument must be turned into a 0/1 value before it becomes a
FUNCPARAMVAL.

## Regression lock
none

## Likely fix
Call `tcc_ir_codegen_cmp_jmp_set(tcc_state->ir)` (as `chk_call` does for its arguments) after the `gen_cast` at
chk.c:664, or do it for every argument inside `gen_builtin_libcall`, which helps every other caller too.

**Fix complexity:** S
