# source/opt/ssa/string/str_strchr.c

## `search_eval`

- hash: cfc283cb1f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact


**Says.**  Returns 1 and the string-literal symref plus the index of the first/last match of (unsigned char)c in the constant string arg0 (-1 if absent; the NUL counts), or 0 when nothing is known.

**Needs.**
1. call has a used result
2. both params fetched
3. c is a constant (low byte used, as strchr converts to char)
4. arg0 is a non-lval address of a constant, NUL-terminated, read-only string
5. the string operand is a SYMREF whose addend equals the offset of the `s` pointer (the two evaluators agree)
6. the object is not modified at run time

**Checked by.**
1. line 34
2. lines 36-38
3. line 39, 47
4. ir_opt_eval_const_string / ir_opt_get_constant_string_from_symref (const_eval.c): non-lval, non-tentative, non-SHF_WRITE, memchr NUL within st_size; line 41
5. line 44 and const_string_eval.c: ir_opt_eval_const_string_operand (the ADD path adds to the symref addend; const_eval.c adds to the pointer) -- the ADD paths themselves do not bound-check, valid programs stay inside the object
6. read-only section test in ir_opt_get_constant_string_from_symref

**Tried.**  programs out/a1.c (negative offset p-2, p-3, NUL search, s+5), a3.c (loop with p+i, const array with embedded NUL, strrchr of q+1, variable-free ADD); 20/24 lines ran. a3.c is same. a1.c is judge o0: f3's strchr("hello", 0x168) prints 0 at -O0 (hosts 10) because the unfolded call goes to __tcc_strchr, which does not convert c to char (known: strchr-char-conversion.md); -O1/-O2 fold it here to 10, right (line 39/47 take the low byte). a2.c (strchr/strrchr with a runtime c = 0x168) is o0 at every level, same known bug, and shows __tcc_strrchr has it too. Condition 5/ADD bounds: not reachable by a valid program.

**Open.**  Weak or aliased const objects (link-time override) not tried; line 35, 38-40, 45 not run.

## `search_fold`

- hash: 8294eadf2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites


**Says.**  Replaces the strchr/strrchr call by ASSIGN of NULL (imm 0) or of the symref &lit+addend+off, after nopping the call params.

**Needs.**
1. search_eval succeeded (result fact)
2. not found gives null pointer: imm32 0 (arg order vreg=-1, val=0)
3. found gives symref with sr->addend + off, same sym/flags
4. result is a plain address (not lval) with pointer btype
5. call params removed, dest kept

**Checked by.**
1. line 71
2. line 76
3. lines 80-84
4. search_eval line 44 plus const-string non-lval check (sym.is_lval is 0)
5. lines 88-91

**Tried.**  out/a1.c, a3.c: found, not found, NUL target, strrchr, offsets, loops; same at all levels.

**Open.**  line 83 (!sr) never ran; vreg of sym is reused for the result operand, no failure seen.

## `strchr_can_fold`

- hash: fb269a02c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact


**Says.**  Predicate: true when search_eval can resolve a first-match search.

**Needs.**
none beyond the types

**Checked by.**
same as search_eval

**Tried.**  none

**Open.**  nothing

## `strchr_fold`

- hash: d686e2fa35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact


**Says.**  Calls search_fold with last=0.

**Needs.**
none beyond the types

**Checked by.**
search_fold

**Tried.**  none

**Open.**  nothing

## `strrchr_can_fold`

- hash: 990e8bb05c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact


**Says.**  Predicate: true when search_eval can resolve a last-match search.

**Needs.**
none beyond the types

**Checked by.**
same as search_eval

**Tried.**  none

**Open.**  nothing

## `strrchr_fold`

- hash: b07bedd5fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact


**Says.**  Calls search_fold with last=1.

**Needs.**
none beyond the types

**Checked by.**
search_fold

**Tried.**  none

**Open.**  nothing
