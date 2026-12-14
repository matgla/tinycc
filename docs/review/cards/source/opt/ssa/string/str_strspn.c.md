# source/opt/ssa/string/str_strspn.c

## `span_read_args`

- hash: 36ab712cd0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads the two call arguments of a valued strspn/strcspn call as compile-time C strings.

**Needs.**  1. call result is used (FUNCCALLVAL)
2. both args found as params of this call
3. each arg is a string that cannot change before the call (read-only, NUL inside object, no lval/volatile/escaped var, single def)
4. pointer offsets stay in the object

**Checked by.**  1. line 21. 2. lines 23-25. 3. const_eval.c: ir_opt_eval_const_string / ir_opt_get_constant_string_from_symref (non-SHF_WRITE, memchr NUL within st_size, address-taken-between check, single def). 4. NOTHING here (const_eval.c adds the addend with no bound; out of range is UB in C anyway).

**Tried.**  p1 (negative constant added to string pointer, via param, local, +=), p2 (pointer var rewritten through &p after the call in a loop), p3 (offset past an embedded NUL, empty sets): all same, correct values.

**Open.**  The address-taken check covers only [0,use_idx); a loop-carried store after the call was not folded in p2 (not reached, so the single-def/other check stopped it). Weak const definitions overridden at link not testable in one file.

## `span_fold_to_int`

- hash: 0ceef43fee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Turns the call into ASSIGN dest = imm32 v and NOPs its param instructions.

**Needs.**  1. call_idx is a FUNCCALLVAL with a dest
2. params of this call only are removed
3. src2 cleared, imm is int

**Checked by.**  1. strspn_fold/strcspn_fold only reach it after eval succeeded, which needs is_valued (line 21). 2. call_params.c: ir_opt_nop_call_params matches call id. 3. lines 38-39.

**Tried.**  p1, p3 ran this function with correct output.

**Open.**  nothing

## `strspn_eval`

- hash: 139870be3b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes strspn of the two constant strings on the host.

**Needs.**  1. args valid (span_read_args)
2. result fits int

**Checked by.**  1. span_read_args. 2. cast to int; strings are short constants.

**Tried.**  p1, p3: correct.

**Open.**  nothing

## `strspn_can_fold`

- hash: 0ad85a20ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: true iff the eval succeeds.

**Needs.**  none beyond the types (must agree with the fold below: it does, same eval)

**Checked by.**  none

**Tried.**  none needed

**Open.**  nothing

## `strspn_fold`

- hash: 76bf0d4e20
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Re-evaluates and replaces the call by the constant.

**Needs.**  1. same eval answer as can_fold (same state, vreg index dirtied only after)
2. rewrite via span_fold_to_int

**Checked by.**  1. same function eval, no IR change between can_fold and fold. 2. line 65/90.

**Tried.**  p1, p3.

**Open.**  nothing

## `strcspn_eval`

- hash: 1372b7aaf0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes strcspn of the two constant strings on the host.

**Needs.**  1. args valid (span_read_args)
2. result fits int

**Checked by.**  1. span_read_args. 2. cast to int; strings are short constants.

**Tried.**  p1, p3: correct.

**Open.**  nothing

## `strcspn_can_fold`

- hash: f634e3118f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: true iff the eval succeeds.

**Needs.**  none beyond the types (must agree with the fold below: it does, same eval)

**Checked by.**  none

**Tried.**  none needed

**Open.**  nothing

## `strcspn_fold`

- hash: 8374a14a95
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Re-evaluates and replaces the call by the constant.

**Needs.**  1. same eval answer as can_fold (same state, vreg index dirtied only after)
2. rewrite via span_fold_to_int

**Checked by.**  1. same function eval, no IR change between can_fold and fold. 2. line 65/90.

**Tried.**  p1, p3.

**Open.**  nothing
