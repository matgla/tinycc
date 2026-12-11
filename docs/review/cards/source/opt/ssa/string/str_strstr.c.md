# source/opt/ssa/string/str_strstr.c

## `strstr_off`

- hash: 41c3518652
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte offset of the first match of t in s; 0 for empty t; -1 if none.

**Needs.**  1. s, t are NUL-terminated
2. empty needle gives 0 like C

**Checked by.**  1. caller: search2_eval gets strings from rodata symref whose NUL lies within st_size (const_eval.c)
2. line 21

**Tried.**  Programs a1 (offset, empty, hay+k, embedded NUL), a2, a3: same.

**Open.**  nothing

## `strpbrk_off`

- hash: 24463b8aa2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte offset of the first char of s in set t, -1 if none (also for empty t).

**Needs.**  1. NUL-terminated s, t

**Checked by.**  1. caller guarantee as above

**Tried.**  a1 f4/f5/f7, a3 f4: same.

**Open.**  nothing

## `search2_eval`

- hash: f805b0e4d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Succeeds when the call is valued and both args are constant strings and arg0 resolves to a SYMREF; yields that symref and the offset.

**Needs.**  1. call result used (is_valued)
2. s and t are immutable strings (read-only section, not lval, not tentative)
3. s and sym denote the same address incl. addend
4. sym is a SYMREF

**Checked by.**  1. line 40
2. ir_opt_get_constant_string_from_symref rejects SHF_WRITE, lval, tentative (const_eval.c)
3. lines 45-48: two separate evaluators (const_eval.c / const_string_eval.c) walk ASSIGN/ADD chains independently; the string one checks volatile and has_single_def, the operand one omits volatile but the first call runs first
4. line 50

**Tried.**  a1 (hay+3, hay+7, hay+18 end), a2 (q+=2;q+=1, phi of two pointers, weak chain), a3 (alias, writable static modified, local array): same. Weak const symbol overridden at link time not tried (single-file judge).

**Open.**  weak/ifunc-style link-time override of a const definition; negative or past-end ADD addends in the two evaluators

## `search2_fold`

- hash: 7fb36b90a0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces the strstr/strpbrk call with ASSIGN of NULL (imm 0) or sym+addend+off.

**Needs.**  1. eval succeeded
2. result pointer = sym addend + off, same btype
3. params nopped, dest kept
4. result imm is NULL (0)

**Checked by.**  1. line 64
2. lines 73-78
3. lines 81-84
4. line 69: irop_make_imm32(-1 vreg, 0 val)

**Tried.**  a1/a2/a3 results match hosts at all levels.

**Open.**  nothing

## `strstr_can_fold`

- hash: a27f861879
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper: delegates to search2_eval/search2_fold with its off function.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing needed

**Open.**  nothing

## `strstr_fold`

- hash: 8b4bc8bc54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper: delegates to search2_eval/search2_fold with its off function.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing needed

**Open.**  nothing

## `strpbrk_can_fold`

- hash: f51e750590
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper: delegates to search2_eval/search2_fold with its off function.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing needed

**Open.**  nothing

## `strpbrk_fold`

- hash: c6cada8799
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper: delegates to search2_eval/search2_fold with its off function.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing needed

**Open.**  nothing
