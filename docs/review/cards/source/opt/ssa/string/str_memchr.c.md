# source/opt/ssa/string/str_memchr.c

## `memchr_eval`

- hash: 7efa2589e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For a valued memchr call with constant n, constant needle and a constant string at a SYMREF, returns the match index (or -1 = NULL) and the symref operand.

**Needs.**
1. The call's result is used (valued call).
2. arg0 resolves to a constant string `s` that is exactly the bytes at sym+addend, still unmodified at the call.
3. n is the real constant size_t count; the scan reads only bytes of `s` (n <= strlen(s)+1, so no byte past the first NUL).
4. needle is compared as unsigned char (memchr converts int c to unsigned char).
5. The operand `sym` is a plain address SYMREF (not an lval load) so a rewrite can offset its addend.

**Checked by.**
1. str_memchr.c:28.
2. const_eval.c: ir_opt_eval_const_string / const_string_eval.c: ir_opt_eval_const_string_operand (not read beyond their callers' contract); line 39 checks tag is SYMREF.
3. Line 34 (n evaluated) and line 43 (n > strlen+1 rejected; embedded NUL only makes this stricter).
4. Line 45 casts `(unsigned char)needle`; ir_opt_fold_memchr_offset compares unsigned char.
5. NOTHING in this function (line 39 checks only the tag); is_lval is not tested here.

**Tried.**  5: programs out/c.c, out/d.c (judge "same"): needle 511 and -1 against "\xff", needle 0 at n=strlen and strlen+1, offsets s+1/g+2/g+4, n=0..5, embedded NUL string (no fold), mutated local/global writable arrays (no fold: eval refuses, or the fold agrees). Note the front end folds memchr on literal arguments before the IR (out/b.c), so only variable-routed arguments reach this pass.

**Open.**  Whether const_string_eval can return a string for a writable array modified through an alias between definition and call (the evaluators' own correctness, not this file); not probed past the programs above.

## `memchr_can_fold`

- hash: 62b9f1cbb7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: runs memchr_eval and returns its verdict without writing anything.

**Needs.**  none beyond the types

**Checked by.**  n/a (agrees with memchr_fold by construction: both call memchr_eval).

**Tried.**  nothing needed.

**Open.**  nothing.

## `memchr_fold`

- hash: 3857ac74e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites the memchr FUNCCALLVAL into `ASSIGN dest <- NULL(imm 0) or symref(addend+off)` and nops the call parameters.

**Needs.**
1. memchr_eval's facts hold (see above).
2. NULL result is the pointer 0 (imm32 value 0, vreg -1 = none).
3. Match result is the address sym+addend+off, an address (not lval) with pointer-compatible btype.
4. The symref pool entry is copied before any pool realloc invalidates `sr`.
5. The old call parameters are dead after the rewrite, and src2 is cleared.

**Checked by.**
1. Line 65.
2. Line 70: irop_make_imm32(-1, 0, ...): args are (vreg, val), so value is 0.
3. Line 79 reuses sym.is_lval and sym btype from the evaluated operand; NOTHING asserts is_lval == 0 (relies on const_string_eval returning an address operand).
4. Line 78: sr->sym/addend/flags are read as arguments before tcc_ir_pool_add_symref runs, so a realloc inside it is harmless.
5. Line 82 ir_opt_nop_call_params; line 85.

**Tried.**  3: out/c.c (14 of 16 lines ran, judge "same"; match and NULL branches both ran in t1/t2/t3). Line 77 (sr NULL) and 66 are unreachable-in-practice defensive returns.

**Open.**  The res btype is taken from the string operand, not the call's dest type; with an ASSIGN to a pointer dest both are 32-bit so no observable difference found.
