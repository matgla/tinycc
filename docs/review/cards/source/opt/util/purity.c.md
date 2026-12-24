# source/opt/util/purity.c

## `ir_opt_name_in`

- hash: dc8bb86d77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if name equals one entry of the NUL-separated, double-NUL-terminated list.

**Needs.**
1. list ends with an empty string (all callers pass literals)
2. NULL name -> 0

**Checked by.**
1. every literal ends with the implicit extra NUL
2. line 20

**Tried.**  - Prefix compare k[0]==name[0] is only a filter; strcmp decides. Empty name vs list: k[0]=='\0' never reached.

**Open.**  nothing

## `ir_opt_is_memcpy_or_memmove_name`

- hash: 677f8e9e2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if name is memcpy/memmove or an __aeabi_ variant.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed (trivial; a "no" is safe, apart from the asm-label issue in helper-table-name-ignores-asm-label.md).

**Tried.**  none

**Open.**  nothing

## `ir_opt_memset_params`

- hash: 3697032fbb
- status: draft
- report: aeabi-memset-args-swapped-in-const-string-eval.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Gives the size and fill argument positions for memset and __aeabi_memset.

**Needs.**
1. memset(dst,fill,n): size 2, fill 1
2. __aeabi_memset(dst,n,fill): size 1, fill 2
3. name must denote the library function

**Checked by.**
1. lines 40-41, 46-47 (match the ABI; the open report is about a caller that reads it wrongly)
2. callers via ir_opt_helper_table_name, which uses the C name only: see helper-table-name-ignores-asm-label.md

**Tried.**  a2.c ran the function (not a memset).

**Open.**  __aeabi_memset4/8 and clr variants are not handled (safe: 0).

## `tcc_ir_is_pure_aeabi`

- hash: b52521a033
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 for an __aeabi_ arithmetic, compare or conversion helper (or __bswapsi2/__bswapdi3) whose call touches no memory and may be dropped or merged.

**Needs.**
1. Every name listed reads only its arguments and writes no memory (no errno, no FP exception state the program can see).
2. The name means the runtime's helper, not a function of this unit.

**Checked by.**
1. the list at 60-66 (integer div/mod trap only on a zero divisor, UB; softfloat keeps no visible state).
2. callers go through ir_opt_helper_table_name (jump_thread.c:220, body_essential.c:83, dse.c:456).

**Tried.**  q1.c: dead `a*b + a/b`, float `c*c - c`, `d/e + d%e` and live double/float/long long ops at -O0..-Os: same; 5 of 6 lines ran (not 66, bswap).

**Open.**  nothing.

## `ir_opt_is_pure_helper_name`

- hash: 3a3704972b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 for isnan/__isnan/__isnanf/__aeabi_f2d/__aeabi_d2f: const helpers whose equal-argument calls are interchangeable.

**Needs.**  none beyond the types (the caller passes a library name: ir_opt_helper_table_name).

**Checked by.**  none beyond the types.

**Tried.**  q1.c: a `static int isnan(int)` with a side effect called three times keeps all three calls (`1 3`) at every level: the static is filtered out by ir_opt_sym_is_library_helper before this table. p1.c (an external `isnan` with a side effect) is `unclean`: the hosts disagree (gcc keeps the library meaning, as tcc does by design, ir_opt_sym_is_library_helper 92-99).

**Open.**  nothing.

## `ir_opt_sym_is_library_helper`

- hash: 2323d045b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 when SYM can only be the library's function: not static/inline, undefined here, or defined here with external linkage and a name without a `__` prefix (a reserved library name).

**Needs.**
1. A static or inline function of this unit is never treated as the library's.
2. A defined `__` runtime helper is the runtime's own source: its body is the definition.
3. An external definition of a reserved library name keeps the library meaning (C11 7.1.3, gcc does the same).

**Checked by.**
1. line 86. 2. line 99. 3. line 99 (deliberate; a program relying on its own body is UB).

**Tried.**  1.: q1.c static isnan, same at -O0..-Os (9 of 10 lines ran). 3.: p1.c unclean (UB, the hosts disagree).

**Open.**  nothing.

## `ir_opt_helper_table_name`

- hash: 32a92907c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  The callee's name when ir_opt_sym_is_library_helper says it is the library's, else NULL.

**Needs.**  none beyond ir_opt_sym_is_library_helper.

**Checked by.**  none beyond the types.

**Tried.**  q1.c: 2 of 2 lines ran, same.

**Open.**  nothing.

## `ir_opt_is_readonly_str_helper_name`

- hash: 1fdd76fa3f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if name is one of the __tcc_str* read-only string helpers.

**Needs.**
1. name denotes the runtime helper
2. helpers only read memory

**Checked by.**
1. callers use ir_opt_helper_table_name (asm label issue: helper-table-name-ignores-asm-label.md)

**Tried.**  asm-label variant not run separately; same mechanism as a1.c.

**Open.**  unused-result-only reasoning in dse.c/temp_worklist.c not examined here.

## `ir_opt_is_flag_cmp_helper_name`

- hash: 4546fa1788
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if name is __aeabi_cfcmple or __aeabi_cdcmple.

**Needs.**
1. name denotes the runtime helper (flags-only effect)

**Checked by.**
1. callers via ir_opt_helper_table_name; asm label: see helper-table-name-ignores-asm-label.md

**Tried.**  a2.c/a3.c ran it (3 of 4 lines; no flag-compare call in them, so line 124 never matched).

**Open.**  nothing

## `ir_opt_is_pure_fallthrough_instruction`

- hash: 777cbba427
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the IR op at idx may be skipped over in branch merging: NOP/ASSIGN/logic ops/param ops, or a call to a pure helper returning a value.

**Needs.**
1. idx in range
2. op has no side effect observable to the scan
3. a FUNCCALLVAL callee is a pure helper (not a user function)

**Checked by.**
1. line 135
2. lines 141-150
3. lines 152-156 (null sym -> 0; table name); asm-label gap: helper-table-name-ignores-asm-label.md

**Tried.**  a3.c (opus verification): branch.c redundant zero-test / fp-compare scans over `r ^= k` and `r |= k & 8` between two equal tests run lines 135-150; same at every level. A FUNCCALLVAL between the tests (151-156) not reached.

**Open.**  FUNCPARAMVAL/VOID treated as pure assumes the call is checked by the scan caller (not examined).
