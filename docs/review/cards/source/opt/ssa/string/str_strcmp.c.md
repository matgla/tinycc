# source/opt/ssa/string/str_strcmp.c

## `strcmp_family_eval`

- hash: c6f86c0020
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether a strcmp/strncmp/memcmp call has constant arguments and returns its result (strncmp/memcmp with n == 0 give 0 whatever the pointers are).

**Needs.**
1. The call's value is used (is_valued) and params 0, 1 (and 2) are found.
2. Both pointers are known read-only NUL-terminated bytes at the call (not changed between def and use).
3. For n > 0 the n bytes read lie inside the known string, including its NUL.
4. n is an exact constant.
5. The folded int is acceptable to the caller (sign only is guaranteed by the C standard).

**Checked by.**
1. lines 26-30.
2. ir_opt_eval_const_string (const_eval.c): refuses lval operands, writable sections, volatile, address-taken vregs, multi-def vregs; the symref path needs a non-writable section and a NUL inside the symbol. Not re-audited beyond this.
3. line 56 (n > strlen+1 refused; strlen is computed in uint64, no overflow).
4. lines 43-44, ir_opt_eval_const_u64.
5. NOTHING: strcmp/strncmp fold the exact byte difference, not a sign. Valid programs may not depend on it.

**Tried.**  5: not a defect for valid programs. Programs out/p1.c (const array with pointer arithmetic, negative addend, strcmp/strncmp/memcmp windows) and out/p2.c (writable local buffers changed by an external call or store, embedded NUL in a const array): judge said "same", no miscompile.

**Open.**  The internals of ir_opt_eval_const_string / ir_opt_eval_const_u64 (ADD with a 32-bit negative addend added to a 64-bit-safe pointer) were only read, not attacked on a host with 64-bit pointers.

## `strcmp_can_fold`

- hash: e18c7a9093
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: true exactly when strcmp_family_eval succeeds.

**Needs.**  none beyond the types.

**Checked by.**  Same function as strcmp_fold, so the two always agree.

**Tried.**  nothing needed.

**Open.**  nothing.

## `strcmp_fold`

- hash: 7ba9852a32
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces a foldable strcmp/strncmp/memcmp CALL by ASSIGN dest = imm32 result, nopping the parameter instructions.

**Needs.**
1. The result is the one strcmp_family_eval computes (same function, same state).
2. The call has a destination (is_valued), so ASSIGN keeps it.
3. Parameter setup instructions have no side effects other than feeding the call.
4. src2 cleared.

**Checked by.**
1. line 77 (same evaluation as can_fold).
2. strcmp_family_eval line 26.
3. ir_opt_nop_call_params (call_params.c): not audited here.
4. line 83.

**Tried.**  p1.c ran 8 of 9 lines (only the not-foldable return not reached): same.

**Open.**  Side effects in param setup (a parameter expression with a call or volatile load) nopped by ir_opt_nop_call_params were not attacked.
