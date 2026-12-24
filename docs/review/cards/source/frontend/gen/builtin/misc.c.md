# source/frontend/gen/builtin/misc.c

## `gcc_classify_type`

- hash: 901656eb22
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a type to GCC's __builtin_classify_type class number (bool is 1 here, 4 in gcc and one clang; hosts disagree).

**Needs.**  none beyond the types

**Checked by.**  —

**Tried.**  Judged c1.c, r1.c (char, enum, long long, float, array, function, pointer, struct, union, long double, complex): same as hosts. bool left out: hosts disagree.

**Open.**  nothing

## `gen_bitop1`

- hash: ecc5d47509
- status: draft
- report: bswap-pending-compare-reaches-rev.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Emits a one-operand CLZ/RBIT/REV/REV16 IR op on vtop and replaces vtop with the unsigned int temp result.

**Needs.**  1. vtop is a plain 32-bit value (compare/jump materialised, bit-field extracted)
2. target has bit ops (tcc_machine_has_bit_ops)
3. vtop->sym/c cleared so no stale constant

**Checked by.**  1. NOTHING in this function; callers cast to uint32 (fp2.c) -- the pending-compare case is the open report bswap-pending-compare-reaches-rev.md
2. caller tests tcc_machine_has_bit_ops
3. line 96 clears c.i; vtop->sym is not cleared but r=0

**Tried.**  b1.c (bswap32/64/16, clz/ctz, ffs, popcount on various widths): same, 13/13 lines ran.

**Open.**  pending compare path is the known report; not re-run.

## `vpush_return_address`

- hash: 23f8d158ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Pushes a void* temp holding __builtin_return_address(0) and forces the prologue to save LR.

**Needs.**  1. force_lr_save set before prologue is emitted
2. temp vreg defined by RETURN_ADDRESS op

**Checked by.**  1. line 109
2. lines 113-116

**Tried.**  r1.c leaf function returning __builtin_return_address(0): same, 15/15 lines.

**Open.**  Two calls compared to each other: hosts disagree (inlining), not judged. Hook use in function.c:2052 not tried.

## `gen_builtin_libcall`

- hash: c88f996a98
- status: draft
- report: bswap-pending-compare-reaches-rev.md, islessgreater-integer-operand-not-converted.md, islessgreater-static-initializer-crashes.md, isnanl-isinfl-integer-argument-not-converted.md, copysignl-integer-operand-passed-unconverted.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Emits `TCCIR_OP_FUNCPARAMVAL` for `argc` arguments on `vtop`, emits `TCCIR_OP_FUNCCALLVAL` to helper `func_tok`, pops them, and pushes the result with `ret_type`.

**Needs.**
1. `tcc_state->ir != NULL` (not in `NOEVAL_WANTED` or file-scope static initializer).
2. At least `argc` values sit on `vstack`, each already converted to the helper's parameter type and not a pending `VT_CMP` / `VT_JMP` or raw `VT_BITFIELD`.
3. `ret_type` matches the helper's ABI return type (if `VT_PTR`, caller fills `type.ref` if needed).

**Checked by.**
1. NOTHING in `gen_builtin_libcall` (`misc.c:129` dereferences `tcc_state->ir`); callers must guard (open report `islessgreater-static-initializer-crashes.md`).
2. NOTHING in `gen_builtin_libcall` (`misc.c:135-140` passes `&vtop[...]` straight to `tcc_ir_put`); callers must materialize/cast (open reports `bswap-pending-compare-reaches-rev.md`, `islessgreater-integer-operand-not-converted.md`, `isnanl-isinfl-integer-argument-not-converted.md`, `copysignl-integer-operand-passed-unconverted.md`).
3. `misc.c:146-155` sets `dest.type.t = ret_type` and `vtop->type.t = ret_type`.

**Tried.**  `out/t09_gen_builtin_libcall.c` (21/21 lines, `va_arg`, `isnan`, `copysign`, `fmin`/`fmax`, `bswap32`/`bswap64`, `same`) and `out/t23_libcall_edge.c` (21/21 lines, `va_arg` mix, `ilogb`, bit-field operands to `bswap32`/`fmin`/`copysign`, `same`).

**Open.**  Only the caller-side bugs already tracked in the open reports above.

## `gen_ir_call_args`

- hash: 7c39242031
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Emits an IR call to a helper with args from an SValue array, pushes the result with ret_ctype, returns the call id.

**Needs.**  1. args are plain values (the caller saved them)
2. vtop is free to take the helper symbol

**Checked by.**  1. caller redirect_call_to_tcc_helper nops old params and saves args
2. vpush_helper_func pushes it, popped by --vtop

**Tried.**  s1.c (@src(), default argument path) ran 21/21 lines: same. Not exercised through the __tcc_ helper redirect beyond that.

**Open.**  Helper redirect with struct-typed ret_ctype not tried.

## `at_operand_maybe_negative`

- hash: 80aaafe11e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if an operand of @min/@max may be negative: non-bool, signed, and not a non-negative constant.

**Needs.**  1. unsigned/bool types never negative
2. constant value read at the right width
3. non-constant signed answers 1

**Checked by.**  1. line 216
2. line 220 (llong vs int32)
3. line 223 (only before the error at misc.c:297)

**Tried.**  m1.c, m2.c (unsigned char/short/long long mixes, constants): same; line 223 did not run in either (verdicts: m1 not 223, m2 not 218-223). It is reached only on the error path (misc.c:292-297, a signed non-constant operand with an unsigned result type), so no valid program runs it.

**Open.**  Negative constant mixed with unsigned is an error, not valid-program territory.

## `at_operand`

- hash: c011e288db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites+reports

**Says.**  Checks that an @min/@max operand is a number and fixes its value now: constants stay, others go into a temp.

**Needs.**  1. operand type is integer/bool/float, not array
2. a non-constant is evaluated before the other operand can change it
3. a variable's vreg is copied so later writes do not alter it

**Checked by.**  1. lines 231-236
2. line 239 gv
3. lines 240-247 copy non-TEMP vregs

**Tried.**  m1.c, m3.c: operand modified by the second operand (parameter, local, global, via pointer, ++, +=, nested @min/@max) at all levels: same. Lines 242-247 never ran, error lines 234-235 not run.

**Open.**  Case where gv leaves a VAR vreg (copy at 242-247) never reached.

## `at_cast_first`

- hash: 4ba37378d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Casts vtop[-1] to TYPE by swapping around gen_cast.

**Needs.**  none beyond the types

**Checked by.**  —

**Tried.**  m1/m2/m3: ran 5/5.

**Open.**  nothing

## `at_copy_to`

- hash: 58114d4dc6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Loads SV into a register class and ASSIGNs it to vreg RV.

**Needs.**  1. rv is the result vreg, rc matches its type
2. SV still valid on both arms

**Checked by.**  1. caller at_minmax lines 372-386
2. a and b are temps or constants (at_operand)

**Tried.**  m1-m3: ran 9/9, same.

**Open.**  nothing

## `src_pointer`

- hash: bff04a4528
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Makes T a pointer to its type, view, borrows(static).

**Needs.**  none beyond the types

**Checked by.**  —

**Tried.**  s1.c ran 4/4.

**Open.**  nothing

## `src_struct`

- hash: c6d42aa14f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds a struct Sym with the named fields and lays it out.

**Needs.**  none beyond the types

**Checked by.**  —

**Tried.**  s1.c ran 13/13.

**Open.**  nothing

## `yasc_src_tag`

- hash: 485a8163e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Creates struct __yasc_src and its header at file scope the first time, whatever scope it is called in.

**Needs.**  1. types go on global_stack, not popped with a block or parameter list
2. local_stack/scope restored
3. created once

**Checked by.**  1. lines 484-485, 500
2. 501-502
3. line 480

**Tried.**  s1.c: first use inside a function body, 23/23 lines: same.

**Open.**  First use under an open parameter list (default argument) not tried.

## `yasc_src_reset`

- hash: 2f6e115882
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears the tags and the name/header tables between units.

**Needs.**  none beyond the types

**Checked by.**  —

**Tried.**  ran 9/9 in every program.

**Open.**  nothing

## `src_name_sym`

- hash: cc2034b593
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns an ELF symbol on a string's pool offset, cached by offset.

**Needs.**  1. same offset gives the same symbol
2. table matches pool after reset

**Checked by.**  1. loop 534-536
2. yasc_src_reset

**Tried.**  s1.c: 11/11 lines same.

**Open.**  Multi-unit or gc_unreferenced_statics interplay not tried.

## `src_names_here`

- hash: 0ad5eac24a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills file, function, module names for @src(), following inliner overrides.

**Needs.**  1. pseudo-files skipped to a real file
2. inline replay shows the writing function

**Checked by.**  1. line 549 (bf->prev guard)
2. lines 557-563

**Tried.**  s1.c: 12/13 lines; static inline hf() called from g1 gave consistent names. Line 550 not reached.

**Open.**  Macro-pasted buffer file name not tried deeply.

## `src_header_sym`

- hash: 82fdf1287f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the (cached) .rodata header symbol of the current function: three self-relative words relocated against the file/func/module name strings; a zero-sized symbol where no static data is wanted.

**Needs.**
1. NOSTATIC_WANTED: no section data or relocation is written.
2. The three names are those where the code is written (inlined bodies, macro pseudo-files).
3. Cache key = the three name offsets, so equal names share one header and different names never do.
4. The symbol outlives the open parameter list / block (global_stack, local_stack cleared).

**Checked by.**
1. misc.c 578-579.
2. src_names_here 549-563 (helper); not re-read in depth.
3. memcmp at 584 over names offsets from str_lit_pool_intern (pool shares equal strings).
4. 595-599 sym_sink_to_bottom.

**Tried.**  a1.c (inlined static function used from two callers, default-arg @src(), static yasc_src copy), a3.c (sizeof/dead branch before real use, ?: of two @src(), arrays): same at all levels, all 24 lines ran.

**Open.**  Header reuse across a dead-branch first use then a real use in a default argument inside a parameter list not tried.

## `src_member`

- hash: 850de6e5fc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes `@src().NAME` as a constant (line) or as the address of the interned string (file/func/module); returns 0 for other names.

**Needs.**
1. NAME is compared exactly with the four names.
2. The string is interned only where static data is wanted.
3. Line is the line of the @src() call.

**Checked by.**
1. strcmp loop 612-615.
2. 630-633.
3. caller passes line (cv.i 620).

**Tried.**  a1.c, a3.c: .func/.line/.file under sizeof, in a dead ?: arm, in an inlined body: same at -O0..-O3 and as stated.

**Open.**  Line 619-622 (`.line`) did not run in judged programs except through a1; multi-line @src() operands not tried.

## `yasc_src_header_member`

- hash: 91755715b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  If vtop is a yasc_src and NAME is file/func/module, turns vtop into the header's __fn load (indir) and returns 1, else 0.

**Needs.**
1. vtop is exactly struct __yasc_src.
2. NAME is one of three members.
3. vtop can be dereferenced at offset 0 (an lvalue, or a struct value that indir handles).

**Checked by.**
1. 710.
2. 713.
3. NOTHING (caller decides what vtop is).

**Tried.**  a3.c: `(k ? @src() : @src()).func`, `arr[k].func`, `at.file` of parameter: correct at all levels.

**Open.**  `f().file` on an rvalue struct returned by a call not tried (line 711 branch never ran).

## `yasc_src_object_type`

- hash: dcbf2f8417
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns whether TYPE is struct __yasc_src_fn or an array of it.

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  none needed.

**Open.**  nothing

## `yasc_src_object_check`

- hash: d1bea7d6e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Errors when TYPE is the header type (or array of it).

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  none needed.

**Open.**  error branch (731) not run; a rejected program proves nothing in the judge.

## `self_rel_rvalue`

- hash: ead337c523
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Turns a self-relative lvalue (a yasc_src name) into the pointer: &word + word.

**Needs.**
1. vtop is an lvalue of a word-sized self-relative field.
2. The result type drops SELF_REL/const/volatile.
3. The add is done on byte pointers, not scaled.

**Checked by.**
1. unary.c 1496 guard (VT_SELF_REL && VT_LVAL).
2. 742.
3. 745-747 bytes type.

**Tried.**  a1.c, a3.c: .file/.func through parameter, copy and array element: all 18 lines ran, same at every level.

**Open.**  Volatile or pointer-to-yasc_src chains `p->file` mixed with side effects not tried.

## `self_rel_addr_error`

- hash: 2e495f2fa0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reports the error for taking the address of a yasc_src name.

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  none needed. Verifier (claude-opus-5-5): out/e1.c (`sizeof(&at.file)` on a yasc_src parameter, // expect-error) ran both lines: the error is given at every level (same).

**Open.**  nothing

## `assert_fail_tok`

- hash: acc24cbe3f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the token of a private noreturn declaration `__yasc_assert_fail`, asm label __assert_fail, declaring it on first use.

**Needs.**
1. Declared once, its type surviving the block of first use.
2. Not affected by user declarations or imports.

**Checked by.**
1. sym_find 775; local_stack cleared 778.
2. private name; NOTHING for a user declaring `__yasc_assert_fail` themselves.

**Tried.**  a2.c: first use inside a function body, later uses elsewhere, user-defined __assert_fail with longjmp: same at all levels.

**Open.**  user-declared __yasc_assert_fail not tried (reserved identifier).

## `assert_saved_tok`

- hash: 188947d46b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the marker token `__yasc_assert_operand`.

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  none needed.

**Open.**  nothing

## `assert_operand`

- hash: ac977565e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads the operand text and NDEBUG now, returns its expanded tokens (or the saved ones).

**Needs.**  none beyond the types.

**Checked by.**  -

**Tried.**  none needed.

**Open.**  nothing

## `yasc_assert_call`

- hash: 1b20b098dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether `T (` after PREV is @assert or an alias of it.

**Needs.**
1. tok is '(' and T an identifier.
2. `@` before: name is exactly assert.
3. Otherwise T is a file-scope alias of @assert.

**Checked by.**
1. 814.
2. 817.
3. 818 yasc_tok_alias_is_assert.

**Tried.**  a2.c: `@assert(...)` and `expect(...)` alias in saved bodies: same.

**Open.**  An alias defined after the function body that uses it not tried.

## `yasc_assert_save`

- hash: ea402be23d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends MARKER, "TEXT", NDEBUG flag and the expanded operand tokens to STR, leaving tok at ')'.

**Needs.**
1. NDEBUG is the one in force where the operand is written.
2. Text and tokens are copied completely, nothing leaked or freed early.
3. The reader (assert_operand at replay) parses the same layout.

**Checked by.**
1. assert_operand 803.
2. 829-844.
3. pp_yasc_unexpanded_arg (marker path).

**Tried.**  a2.c: #define/#undef NDEBUG and LIM between functions, macro operand, odd spacing: matches the doc (NDEBUG operand checked not evaluated); all 15 lines ran.

**Open.**  Operand with commas/strings/nested parens, or a token whose CValue is a string, not tried.

## `at_minmax`

- hash: 775577356e
- status: draft
- report: minmax-narrow-unsigned-bitfield-rejected-as-signed-mix.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites+reports

**Says.**  `@min(a,b)` / `@max(a,b)` evaluates both operands once in order, converts them to their common type, and returns a constant (both constant), an FMIN/FMAX result (float) or a cmp/branch copy of the chosen one into a fresh temp (integer).

**Needs.**
1. Both operands are numbers; the common type is formed per C promotions (narrow bit-fields promote to int).
2. A signed operand that may be negative never meets an unsigned result type.
3. The first operand is evaluated into a value that the second cannot change (own temp copy).
4. Constant fold picks by the right signedness/width and for floats keeps NaN-loses semantics.
5. Under nocode_wanted the result is typed but never a constant and emits nothing.
6. The compare uses the unsigned/float/long long variant matching the cast type, and the picked arm assigns the whole value (rc/64-bit) into one vreg that is defined on both paths.
7. The result stack entry is a plain temp value (r=0, vr=rv) of the common type, qualifiers dropped.
8. Float case: IR op with correct float/double vreg type; NaN, per FPU or fmin call.

**Checked by.**
1. at_operand 231 (kind); promotion of bit-fields: NOTHING (bug: minmax-narrow-unsigned-bitfield-rejected-as-signed-mix.md)
2. 289-300
3. 237-247 (gv + ASSIGN to a TEMP vreg)
4. 309-334; float 314-316
5. 337-346
6. 373-386 (gen_op picks ULT/LT by type; at_copy_to 260-270)
7. 387-389, 288
8. 353-360

**Tried.**
- a1.c, a2.c: int/unsigned/long long/float/double/mixed matrices, nested @min/@max, loops, bit-field and volatile operands: same.
- a3.c: static initializers, enum/array size, sizeof, case labels, `&&`/`||`/?: with @min, operand side effects through calls: same.
- b1.c, b2.c (float-abi hard): NaN and -0.0 at run time and in fold, double/float consts: stated output matches.
- c2.c: unsigned vs constants (enum, char, sizeof, ?: of consts), uchar/ushort/bool vs signed: same.
- bug1.c, bug1b.c, c1.c: unsigned bit-field (y:3, z:20) with int or with a signed bit-field: valid program refused at every level, judge `error` (new bug minmax-narrow-unsigned-bitfield-rejected-as-signed-mix.md: at_operand's gv() drops VT_BITFIELD before combine_types can promote it).

**Open.**  Not run: @min(0.0,-0.0) fold vs runtime vminnm sign (minNum allows either); long double (x86_64 report known); 64-bit float soft call path with constants under register pressure; optimizer interaction of the two-path rv temp at -O2 only lightly exercised (same on all above).

## `unary_at_builtin`

- hash: 9dc4a29b9a
- status: draft
- report: bswap-pending-compare-reaches-rev.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Parses `@NAME(...)` (src, min, max, bswap, assert, discard) and leaves the builtin's value on the vstack (or a folded @src() member), else an error naming the known builtins.

**Needs.**
1. `@src().NAME` with NAME file/func/module/line folds to that constant, except inside a default argument, where the caller's location is made at each call.
2. `@src().X` with any other X falls back to the ordinary member access (and its "no member" error).
3. `@min` / `@max` are told apart correctly.
4. `@bswap` takes only an integer of 1, 2, 4 or 8 bytes (not a bit-field, bool, enum or pointer).
5. `@bswap`'s result has the operand's own unqualified type and size (before promotion); a 1-byte operand is returned unchanged as an rvalue.
6. The operand is evaluated once.
7. A pending compare / jump operand is turned into its 0/1 value before REV takes it.
8. `@assert` and `@discard` reach their helpers with the token after the name.
9. Any other name is an error.

**Checked by.**
1. 951 (`yasc_default_marker()`), 954 src_member.
2. 959 (unget_tok('.')).
3. 966 (name[1] == 'a': "max").
4. 982-984.
5. 985-993.
6. 978 (one expr_eq; gen_bswap works on vtop).
7. NOTHING: gen_bswap (fp2.c:145) / gen_bitop1 put REV on the pending value (at-bswap-pending-compare-reaches-rev.md, a second way of bswap-pending-compare-reaches-rev.md).
8. 998-999, 1007-1010.
9. 1013.

**Tried.**
- 7: out/m1.c, out/bs.c: `@bswap((uint32_t)(a > b))` and `@bswap(a > b)` give 0x1000000 / 0x2000000 instead of 0 / 0x1000000 at -O0 and -O1 (judge o0); the 2- and 8-byte forms print right.
- 1, 3, 4-6, 8: out/m1.c: @bswap of uint16/int16/uint32/int32/uint64/uint8 and of a volatile uint16 lvalue, nested @min(@max()), @src().line, @discard(f()) with its side effect counted, @assert: right apart from 7.

**Open.**  Weak: one program (written in verification; the Sonnet session stopped at its spend limit). Not run: @src() as a default argument, `@src().nosuch`, the @bswap refusal paths (bit-field, enum, bool, pointer), NDEBUG @assert.

## `yasc_src_push`

- hash: 90d63c2bc5
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Pushes a `struct __yasc_src` value for `line` onto `vtop`, either as a default-argument `marker`, a `NOEVAL_WANTED` dummy, or a local temporary initialized with `src_header_sym()` and `line`.

**Needs.**
1. Not in a file-scope data initializer (`DATA_ONLY_WANTED`), because `src_header_sym()` needs a pointer relocation.
2. In `-O0` mode, `get_temp_local_var` does not alias another live `@src()` value in the same call/expression.
3. `src_tag` members (`__fn`, `line`) exist in that order and `src_header_sym()` builds the header in `.rodata` (`NOSTATIC_WANTED`-safe).

**Checked by.**
1. `misc.c:661-663` reports `tcc_error`.
2. `misc.c:680` calls `get_temp_local_var`; `call.c` pins argument slots (`pin_call_arg_temp_slot`) and `get_temp_local_var` scans `vstack..vtop`.
3. `misc.c:649, 684-699` via `yasc_src_tag()` (`misc.c:472`) and `src_header_sym()` (`misc.c:570`).

**Tried.**  `out/t11_yasc_src_assert.c` (38/39 lines, `same`) and `out/t21_yasc_two_src.c` (33/39 lines, two `@src()` args on different lines in one call and expression, `same`).

**Open.**  Line 662 (`DATA_ONLY_WANTED` error path) not run under `DIR/judge` (already tested by `tests/ir_tests/test_yasc_src.py`).

## `at_assert`

- hash: ef1d757b95
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Parses `@assert(EXPR)` (with `tok` at `'('`), expands it into `((void)sizeof((EXPR) ? 1 : 0))` under `NDEBUG` or `((EXPR) ? (void)0 : __yasc_assert_fail("EXPR", @src().file, line, @src().func))`, and parses the rewrite via `begin_macro` + `unary()`.

**Needs.**
1. `tok == '('` and the operand is non-empty.
2. `NDEBUG` state is taken from the site where `@assert` is written (including saved inline bodies via `yasc_assert_save` / `pp_yasc_unexpanded_arg`).
3. `__yasc_assert_fail` arguments match `(expr, file, line, func)` (`__assert_fail` signature) and `line` is the call-site line.

**Checked by.**
1. `misc.c:861-869` (`expect`, `tcc_error`).
2. `misc.c:863` -> `assert_operand` -> `pp_yasc_unexpanded_arg` (`tccpp.c:8951`) restores saved `*ndebug` and unexpanded text.
3. `misc.c:907-929` emits `(text, @src().file, (unsigned)line, @src().func)`.

**Tried.**  `out/t11_yasc_src_assert.c` (58/62 lines, `@assert`, `alias` of `@assert`, `NDEBUG`, `same`) and `out/t20_yasc_inline_assert.c` (58/62 lines, `@assert` inside `static inline` with and without `NDEBUG`, `same`).

**Open.**  Error-exit lines `862, 866-868` not run under `DIR/judge`.
