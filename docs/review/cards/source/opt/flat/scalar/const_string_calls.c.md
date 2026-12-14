# source/opt/flat/scalar/const_string_calls.c

## `tcc_ir_opt_const_string_calls`

- hash: b8dc11e47d
- status: draft
- report: string-calls-redirects-user-function.md, string-calls-drops-asm-label.md, frontend-string-redirect-ignores-asm-label.md, frontend-string-redirect-takes-user-function.md, string-calls-ignores-asm-label.md, string-calls-redirects-user-posix-named-functions.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Retargets calls to string builtins to `__tcc_*` helpers, and turns `memcmp(a,b,1)` with a used result into `__tcc_memcmp1(a,b)`.

**Needs.**
1. The callee is the library function, not the program's own function of that name.
2. The declaration has no asm label naming another symbol.
3. The call's argument count and types match the helper's.
4. The call operand is the function itself, not a variable holding a function pointer.
5. Each helper exists in the runtime and behaves as the library function does.
6. For memcmp1: the third argument equals 1 on every path to the call.
7. For memcmp1: the result type is int, and removing the third argument loses no side effect.
8. Rewriting the symref pool entry changes this call only.
9. The parameter removal, callee change and argc change happen together or not at all.

**Checked by.**
1. Partly: line 43 (`purity.c: ir_opt_sym_is_library_helper`: static, inline, defined `__`); a later or external definition: NOTHING (report).
2. NOTHING (report).
3. NOTHING (covered by the first report; a wrong count for a reserved name is not a valid program). Line 88 only requires that argument 2 exists.
4. NOTHING in the function (line 39 takes any symref); the frontend loads the pointer first.
5. NOTHING in the function; `lib/arm_string.S` / `lib/builtin.c` (names found by grep, bodies not read).
6. Lines 88-91, `const_eval.c: ir_opt_eval_const_u64` (open report eval-const-u64-address-taken-after-use.md).
7. Line 79 and line 94 (VT_INT); arguments are evaluated before FUNCPARAM.
8. NOTHING in the function; `tccir_operand.c: tcc_ir_pool_add_symref` does not deduplicate, but a copied operand would share the entry.
9. NOTHING: line 93 drops the parameter before line 94 can fail (out of symbols only).

**Tried.**
- 4: `int (*mempcpy)(int,int)` global pointer, objdump at -O0/-O1: still an indirect call (clang rejects the program, so not judged).
- 4: same with `index`: branches to `__tcc_strchr` at -O1; the frontend redirects that name by arity, so not attributed to this pass.
- 5: strlen, strcmp, strncmp, memcmp1 on runtime strings (memc2.c): same.
- 8: two memcmp calls plus strcmp's address taken (shared.c): same. Inlined memcmp with n = 1, k, 2 (inl.c): same.
- 8: memcmp in a 3-trip loop (unr.c): same, but the memcmp1 lines did not run, so it proves nothing about copied operands.
- 6: n assigned in two branches (tern.c): same.
- 9: not run (needs symbol exhaustion).
- o0 asm2.c, asmlab.c (strcmp with asm label `my_cmp`): -O0 and -O1 print `-1`, hosts `195`; the frontend redirect, not this pass: frontend-string-redirect-ignores-asm-label.md.
- o0 idx.c, stp.c (own `index(int,int)` / `stpcpy(int,int)`): -O0 and -O1 wrong (`0`, `32`); the frontend redirect, not this pass: frontend-string-redirect-takes-user-function.md.

**Open.**  The helper bodies were not compared with the library. Whether any earlier pass copies a call so that two share one symref entry.

