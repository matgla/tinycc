# source/opt/flat/scalar/const_string_calls.c

## `tcc_ir_opt_const_string_calls`

- hash: b8dc11e47d
- status: draft
- report: string-calls-ignores-asm-label.md, string-calls-redirects-user-posix-named-functions.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Redirects calls to recognized string/memory library builtins (`strlen`, `memmove`, `bcopy`, ..., `strcmp`, `strncmp`) to their `__tcc_*` runtime helpers, and specializes `memcmp(a, b, 1)` to two-argument `__tcc_memcmp1(a, b)`.

**Needs.**
1. `callee` is actually the standard C/POSIX library function (not a user-defined function with a different prototype, and not renamed via an asm label).
2. For `memcmp(a, b, n)` when `n == 1`, `arg2` reliably evaluates to `1` on every path to `i` and has no `volatile` side-effect dropped by NOPing `FUNCPARAMVAL` 2; `change_callee_sym` succeeds before `arg2` is NOPed, and `argc` is 3.
3. For `STRBI_STRNCMP`, `change_callee_sym(..., "__tcc_strncmp", VT_INT)` produces a compatible call ABI (`FUNC_OLD` returning `VT_INT`).

**Checked by.**
1. `const_string_calls.c:43-44` uses `ir_opt_helper_table_name(callee)` (`purity.c:81-108`), which misses asm labels (`string-calls-ignores-asm-label.md`) and user POSIX-named functions with incompatible prototypes (`string-calls-redirects-user-posix-named-functions.md`).
2. `const_string_calls.c:88-96` uses `ir_opt_eval_const_u64` (which rejects `volatile` vars, `const_eval.c:118`, though `eval-const-u64-address-taken-after-use.md` is open for loop-carried address-taken vars); `ir_opt_nop_call_param(ir, i, 2)` runs before checking `!change_callee_sym(...)` (`93-94`).
3. `const_string_calls.c:103` calls `change_callee_sym` (`FUNC_OLD` `VT_INT`); `t18_memcmp1.c` verified `strncmp` ABI matches on ARMv8-M.

**Tried.**
- `out/t16_str_sim.c` (same; 32/49 lines) and `out/t18_memcmp1.c` (same; 35/49 lines, covering `memcmp(a,b,1)`, `memcmp(a,b,2)`, `strncmp`, `bcopy`, and `volatile size_t n = 1` not folded).

**Open.**
- `ir_opt_nop_call_param` before `change_callee_sym` check (`93-95`) is only reachable on OOM (`sym_push2` / `external_global_sym` failure).
