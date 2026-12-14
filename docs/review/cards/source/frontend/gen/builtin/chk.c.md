# source/frontend/gen/builtin/chk.c

## `chk_call`

- hash: d8b230192e
- status: draft
- report: chk-builtin-fixed-args-not-converted-to-parameter-types.md, chk-builtin-variadic-args-no-default-promotion.md, chk-call-saved-arg-temp-slot-reused.md, fortify-dynamic-object-size-read-after-later-args.md, chk-mem-builtin-result-type-char-pointer.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Parses a `_chk` builtin (or fortified sprintf/vsprintf) and emits a call of the plain or the checking function, leaving its result on vtop.

**Needs.**
1. Fixed arguments and the size are converted to the parameter types.
2. Variadic arguments get the default promotions.
3. A saved argument's temporary slot survives parsing the later arguments.
4. Pending compare/jump values are materialised before being saved.
5. The plain function is chosen only when, for a defined program, it behaves as the checking one.
6. Emitted parameters are in the callee's order and their count matches the call.
7. A variadic callee is called with a variadic type (hard-float ABI).
8. The result type is the builtin's (`void *` for the mem* builtins).
9. In unevaluated context no call is emitted.
10. Every saved argument used later exists.
11. The implicit dynamic size is the value at the destination argument, not one read after later arguments.

**Checked by.**
1. NOTHING for direct builtins (false at -O0); implicit calls: line 145 (chk.c:92).
2. NOTHING for direct builtins (false at -O0); implicit calls: line 199 (chk.c:92).
3. NOTHING (false at -O0).
4. Parsed arguments: lines 144, 147, 177, 198, 201. The implicit size (lines 166-169) has no call here: it relies on
   objsize.c: objsize_push_dynamic pushing only a size, a cast or a product, never a compare or jump.
5. Lines 242-379.
6. Lines 394-430, 450.
7. Lines 437-447; with no base declaration, line 447 pushes an unprototyped helper: NOTHING.
8. NOTHING (false at -O0): lines 224 and 461 give `char *`.
9. Line 217.
10. Lines 127-156; too few arguments stop at `skip` (lines 130, 173).
11. NOTHING (false at -O0): line 168 saves the lvalue of `n`.

**Tried.**  "o0" = tcc -O0 differs from the hosts (confirmed at -O0 and -O1 on QEMU).
- 1: b_wide.c, g_ncpy.c o0 (chk-builtin-fixed-args-not-converted-to-parameter-types.md); h_len64.c (64-bit length in third place) same.
- 2: a_float.c, d_bf.c o0 (chk-builtin-variadic-args-no-default-promotion.md); p_narrowcast.c, q_narrowvar.c, r_narrowret.c same.
- 3: c_tmp.c, e_fort.c, f_cplx.c o0 (chk-call-saved-arg-temp-slot-reused.md).
- 4: j_cmp.c, n_dyn.c same.
- 5: k_ret.c, m_cat.c, o_goto.c (facts across a backward goto, no overflow) same.
- 7: l_noproto.c same (attacked, not guarded).
- 8: t_type.c o0 (`_Generic` picks `char *`, hosts `void *`; chk-mem-builtin-result-type-char-pointer.md).
- 9: s_noeval.c same.
- 11: i_dynsize.c o0 (fortify-dynamic-object-size-read-after-later-args.md).

**Open.**  Conditions 1, 2, 3, 8, 11 are wrong at every level; each has a report in this pack (see Tried). Line
ranges 113-117 (deprecated sprintf) and the `objsize_*` diagnostics were not reviewed.

## `unary_builtin_chk`

- hash: 9618ce7862
- status: draft
- report: bit-builtin-argument-pending-compare-not-materialised.md, chk-builtin-fixed-args-not-converted-to-parameter-types.md, chk-builtin-variadic-args-no-default-promotion.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.** Parses `__builtin_[dynamic_]object_size`, the abort/malloc family, the bit builtins and the `_chk` builtins (through `chk_call`), pushing a constant, a helper function or a call result.

**Needs.**
1. object_size does not evaluate its argument, and a side effect in it makes the answer unknown.
2. abort/malloc/free/calloc/realloc arguments are converted to the library parameter types.
3. abort/malloc family results have the library return type.
4. A bit builtin's argument is converted to the helper's parameter type.
5. That argument is a materialised value (not a pending compare or jump chain) when it becomes a FUNCPARAMVAL.
6. A bit builtin of a constant is a constant expression.
7. `_chk` fixed arguments are converted to the parameter types of the called function.
8. `_chk` variadic arguments get the default argument promotions (float to double, bit-field and narrow values extracted and extended).
9. `_chk` uses the base function only when the size is unknown or the write provably fits.
10. A `_chk` argument already popped from the vstack keeps its value while later arguments are parsed.

**Checked by.**
1. chk.c:501, 508, 527-529
2. NOTHING (line 572 pushes an unprototyped helper; line 574 leaves the call to the generic code with that type)
3. line 569 for PTR_SIZE == 8 only; NOTHING on ARM (type is int)
4. chk.c:661-664
5. NOTHING: gen_cast to signed int of an int is a no-op, so `ffs(a&&b)` and `ffs(!a)` pass a VT_JMP / VT_CMP. WRONG (out/ffs.c, o0)
6. NOTHING (primary.c folds only clz/ctz). Rejected (out/si.c)
7. NOTHING: chk_arg_conv with ftype NULL only does convert_parameter_type. WRONG (out/ms.c, o0)
8. NOTHING for builtins, only the implicit path uses gfunc_param_typed. WRONG (out/fl.c, out/va.c float; out/nar.c bit-field, o0)
9. chk_call decision logic (relies on svalue_get_conservative_*, not reviewed)
10. NOTHING

**Tried.**
- 2: out/wide.c, out/ca.c, calloc with a 64-bit count: no visible difference; wrong by reading only (the count takes r0:r1).
- 3: not run on its own.
- 5: out/ffs.c, host `1 1 1 1`, tcc -O0 `3 3 0 3`; out/cmp.c (`1 2`, `513`) and out/cmp1.c (`2`) the same bug: report bit-builtin-argument-pending-compare-not-materialised.md. popcount/parity are wrong too (cmp.c's `parity(a>b)` gives 1); cmp1.c's popcount/parity lines were right only by the values chosen.
- 6: out/si.c, `static int s = __builtin_popcount(7);` gives "initializer element is not constant".
- 7: out/ms.c, `long long` fill value to memset_chk: host `AAAAA`, tcc -O0/-O1 HardFault. out/wide.c's memset_chk line is the same (its calloc line is right): report chk-builtin-fixed-args-not-converted-to-parameter-types.md.
- 8: out/fl.c and out/va.c print garbage for `%.2f` of a float; out/nar.c prints `255 255` for bit-fields (-1, 7). Plain char/short locals were right. Report chk-builtin-variadic-args-miss-default-promotions.md.
- 10: out/st.c, out/tmp.c (struct-returning calls as two arguments): same / missed.

**Open.**
- The findings are `o0` (wrong at every level, confirmed at -O0 and -O1 on QEMU); reported in the three report files above.
- svalue_get_conservative_*, chk_get_conservative_sprintf_bytes and objsize.c were not reviewed.
- out/os.c was unclean (hosts disagree on dynamic_object_size), so it proves nothing.
- Under NOEVAL a pointer-returning `_chk` is typed `char *`, not `void *` (read only, not run).

## `chk_base_name`

- hash: bfcdacc172
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: trivial

**Says.**  Returns the name without a leading `__tcc_` (the part a warning prints).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial. out/c.c (verifier: -ffortify `sprintf` to the library, `__builtin___memcpy_chk`, `__builtin___strcpy_chk`): same, the function ran.

**Open.**  nothing

## `chk_desc_of`

- hash: b73624d0c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Linear lookup of the chk_table row whose `tok` is T, NULL if none.

**Needs.**  none beyond the types (callers handle NULL: chk.c:711 errors; chk_implicit_call passes two tokens that are in the table).

**Checked by.**  n/a; `chk_implicit_call` uses `desc` unchecked, safe while the table holds both sprintf_chk and vsprintf_chk.

**Tried.**  trivial. out/c.c (verifier: -ffortify `sprintf` to the library, `__builtin___memcpy_chk`, `__builtin___strcpy_chk`): same, the function ran.

**Open.**  nothing

## `chk_arg_conv`

- hash: 3406f888da
- status: draft
- report: chk-builtin-fixed-args-not-converted-to-parameter-types.md, chk-builtin-variadic-args-no-default-promotion.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts vtop to the parameter type (implicit: gfunc_param_typed with the next parameter of FTYPE) or applies default promotion to a builtin's own type.

**Needs.**
1. For an implicit call, `*sa` walks FTYPE's parameters in step with the arguments.
2. For a variadic argument past the last parameter, `*sa` NULL makes gfunc_param_typed promote it.

**Checked by.**
1. `*sa = (*sa)->next` at line 94; gfunc_param_typed in indir.c handles a NULL arg.
2. indir.c: gfunc_param_typed (NULL arg => default promotion).

**Tried.**  out/c.c (verifier, an implicit sprintf and two builtins): same, 7 of 7 lines ran. The builtin (NULL ftype) path is the one of open reports chk-builtin-fixed-args-not-converted... and chk-builtin-variadic-args-no-default-promotion (convert_parameter_type only decays arrays/functions, no promotion).

**Open.**  The implicit path was not run beyond the sprintf program.

## `chk_implicit_call`

- hash: 357e092c4b
- status: draft
- report: fortify-own-sprintf-defined-after-call-fortified.md, fortify-implicit-sprintf-ignores-asm-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a direct call of the library's `sprintf` / `vsprintf` under -ffortify, replaces it by the `_chk` call (parsing the arguments itself, size of destination implicit) and returns 1; otherwise returns 0 with nothing consumed.

**Needs.**
1. Only a function type (not static, not a pointer or K&R) with the exact shape of sprintf (variadic) / vsprintf (prototyped) is taken.
2. Only the C library's function is taken: a program's own definition (or a declaration labelled for another symbol) is not.
3. Nothing is consumed (vtop, tokens) when 0 is returned.
4. When 1 is returned the function value is popped and '(' skipped, the call is complete and on vtop.
5. -ffortify / no-builtin / reverse_funcargs / no-IR states are respected.

**Checked by.**
1. chk.c:732, 738, 740 (func_type; a one-fixed-param `sprintf(char*, ...)` and `void *` result ran fine).
2. 745-746 for a definition BEFORE the call only (report fortify-own-sprintf-defined-after-call-fortified); asm label: NOTHING (new report fortify-implicit-sprintf-ignores-asm-label).
3. 732-743 read only (get_tok_str, no next()); caller call.c:3549.
4. 748-750; call.c:3525 restores temp slots.
5. 733-734.

**Tried.**
- 2: `__asm__("mys")` label on declaration, function defined before: fortified (c2.c, c5.c: o0, wrong at every level; new report).
- 1: `sprintf(char*, ...)`, `sprintf(void*, ...)`, `void *sprintf(...)`, block-scope declaration, `(sprintf)(...)`, vsprintf with va_list: same (b1, b2, c1, a2, a3, c3). a1/a4 (the same shapes with <stdio.h>) are `rejected`: the hosts refuse the conflicting declaration; b3 is `unclean` (f(123456) overflows b[3] on the hosts).
- 2: own definition before call: same (c4, b4).

**Open.**  Lines 735, 741, 746 never ran in my programs apart from the own-definition cases. chk_call (callee) was not reviewed; the fsym->r & VT_SYM guard for weak/alias definitions (`__attribute__((alias))`) was not tried. Only 14 programs used.

