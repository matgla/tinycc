# source/frontend/gen/builtin/string.c

## `unary_funcall_opt_string_builtins`

- hash: a729e08dea
- status: draft
- report: strlen-fold-result-type-int.md, string-fold-reads-unrelocated-const-bytes.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Replaces a call to a string/memory function, recognised by name, with a folded constant, a pointer into a
constant string, or a call to a `__tcc_*` helper.

**Needs.**
1. The callee is the library function: name and signature.
2. A folded value has the call's declared type.
3. Bytes read at compile time are the bytes at run time: not writable, not tentative.
4. No relocation changes those bytes.
5. The definition read cannot be replaced at link time (weak).
6. A fold reads no further than the object and than the call would.
7. Dropping the call keeps every side effect of the arguments, volatile reads included.
8. Re-emitted parameters hold the same values as the original ones.
9. memchr's folded result is an address (not a load) with the declared pointer type.
10. The helper call returns the declared type and acts as the library function.
11. -fno-builtin and -fno-builtin-NAME are honoured.

**Checked by.**
1. Name: string.c:445; static or NO_BUILTIN_ALL: call.c:1852-1854. Signature: NOTHING.
2. Redirects: string.c:654, 626. Folds (strlen): NOTHING (string.c:769 pushes int).
3. string.c:48, 61.
4. NOTHING.
5. NOTHING.
6. string.c:81-85, 487-488, 508, 547.
7. Argument code stays (call.c:155-170). A volatile lvalue read only by the NOPed parameter: NOTHING.
8. call.c: tcc_ir_codegen_cmp_jmp_set before the save; otherwise attacked only.
9. string.c:41-47, 562.
10. string.c:626, 654-664, 743-744.
11. -fno-builtin: call.c:1853. Per-name form: NOTHING.

**Tried.**
- 1: out/idx.c, a user's `index` -> "o0", wrong at every level: known, docs/bugs/string-calls-redirects-user-posix-named-functions.md (its frontend part).
- 2: out/lentype.c -> "o0", wrong at every level (strlen-fold-result-type-int.md). out/lenhit.c (via inline wrapper) -> missed.
- 4: out/reloc.c -> "o0", wrong at every level (string-fold-reads-unrelocated-const-bytes.md). out/relochit.c, out/reloc0.c -> missed.
- 5: not run: needs two translation units; out/weak.c written, never judged.
- 7: out/vol.c disassembly: `strncmp(a, vp, 0)` with `char *volatile vp` emits no read of vp (not judgeable).
- 8: out/args.c (bitfield, comparison, ?: arguments), out/addr.c, out/nest.c -> same.
- 6, 9: out/chr.c, out/sret.c -> same.
- 10: out/loop.c, out/mv.c, out/nest.c -> same.
- 11: per-name option not run.

**Open.**
- Three real defects (1, 2, 4) differ already at -O0: 1 is filed (string-calls-redirects-user-posix-named-functions.md), 2 and 4 have reports in this pack.
- The __builtin_memcmp_eq folds (string.c:495-515) never ran.
- Needs 5, 7, 11 are from reading (7 also from disassembly), not from a judged program.

## `gen_inline_abs_from_vtop`

- hash: 85b58c3b64
- status: draft
- report: abs-builtin-volatile-operand-read-twice.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Replaces `vtop` with its signed or unsigned absolute value (constant-folded for `VT_CONST`, `__tcc_*absu` helper call for 64-bit or unsigned runtime operands, or `(x ^ (x >> 31)) - (x >> 31)` for 32-bit signed runtime operands).

**Needs.**
1. Operand on `vtop` is already converted to the builtin's parameter type (signed when `!is_unsigned`, correct 32/64 width), and is not a pending `VT_CMP`/`VT_JMP` or `VT_BITFIELD` on the 32-bit signed path.
2. Runtime 32-bit signed operand is not a `volatile` lvalue (else `vdup()` reads it twice).
3. `VT_CONST` result keeps the builtin's return signedness and `VT_LONG` flag (`VT_UNSIGNED` cleared when `!is_unsigned`).

**Checked by.**
1. `primary.c:634-641` casts to `get_builtin_abs_param_type`; `string.c:368, 416` call `gv(RC_INT)` for `VT_BITFIELD` on the 64-bit and unsigned paths; `try_inline_builtin_call` relies on `gfunc_param_typed` (NOTHING if `FUNC_OLD`).
2. NOTHING (`string.c:445`: `vdup()` duplicates `vtop` directly — open report `abs-builtin-volatile-operand-read-twice.md`).
3. `string.c:335` sets `VT_UNSIGNED` when `is_unsigned`; when `!is_unsigned`, `string.c:340-349` leaves `vtop->type.t` unchanged (would retain `VT_UNSIGNED` if fed an unsigned `VT_CONST` via `FUNC_OLD`).

**Tried.**  `out/t15_abs_uabs_cov.c` (77/80 lines, signed & unsigned 32/64-bit constants including `INT_MIN`/`LLONG_MIN`, runtime, bit-fields, `VT_CMP`/`VT_JMP`, `same`).

**Open.**  Behavior when reached via `FUNC_OLD` (`int abs();`) with an `unsigned` argument is unjudged due to C23 hosts rejecting `int abs();` with arguments.

## `is_zero_length_builtin_compare`

- hash: ca46043b12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the value is a plain integer constant (no lvalue, no symbol) equal to 0.

**Needs.**
1. sv is a bare constant, not an lvalue or symbol address
2. c.i == 0 means the n argument is 0 (as size_t)

**Checked by.**
1. line 93 mask test
2. line 93 (c.i is 64-bit; a long long 2^32 is non-zero here and falls on to the generic path, which truncates to 0 and folds to 0 - same answer)

**Tried.**  none needed

**Open.**  Trivial: a 'no' answer only sends the call to the generic fold path.

## `try_get_constant_size_t`

- hash: 0106f18cbb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Extracts a constant integer argument as size_t; returns 0 for non-constants.

**Needs.**
1. sv non-null, constant, not lvalue/symbol
2. truncation of c.i to size_t equals the conversion the call would do

**Checked by.**
1. lines 98, 101
2. line 104 cast; matches the implicit conversion to size_t (checked with 3.0, -1, 0x100000003ULL in a1.c, results agree with hosts)

**Tried.**  none

**Open.**  Host-size artefact: 0x100000000ULL strncmp differs from the 64-bit host only because size_t is 32 bit on ARM (not a bug).

## `try_get_constant_uchar`

- hash: 0a6a7568bd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Extracts a constant integer as unsigned char; returns 0 for non-constants.

**Needs.**
1. sv non-null, constant, not lvalue/symbol
2. truncation to unsigned char equals memchr's conversion of c

**Checked by.**
1. lines 110, 113
2. line 116 cast; memchr('c'+256), memchr(99.0), memchr(-157) agree with hosts (a1.c)

**Tried.**  none

**Open.**  none

## `fold_builtin_strcmp_result`

- hash: e0ccaffa0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes strcmp of two constant strings as the byte difference (unsigned chars).

**Needs.**
1. both strings NUL-terminated
2. comparison uses unsigned bytes
3. sign matches the runtime strcmp (magnitude is unspecified)

**Checked by.**
1. caller try_get_constant_string guarantees terminators
2. lines 122, 130
3. same lines

**Tried.**  none

**Open.**  strcmp("a\xff","a\x01") > 0 agrees (a2.c). Magnitude of result vs runtime __tcc_strcmp not compared (unspecified by C).

## `fold_builtin_strncmp_result`

- hash: 54614bc232
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes strncmp of two constant strings for count n.

**Needs.**
1. n==0 gives 0 without reading
2. stops at NUL in both
3. reads at most n bytes, unsigned

**Checked by.**
1. line 135
2. line 142
3. lines 138,140-141

**Tried.**  none

**Open.**  Embedded NUL, n beyond length, 0xff vs 'a', n==0 in a2.c all agree.

## `fold_builtin_memcmp_result`

- hash: 7795a36e77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes memcmp of two constant buffers of n bytes, unsigned difference.

**Needs.**
1. n bytes readable in both
2. compares through NULs
3. unsigned compare

**Checked by.**
1. caller (line 487-488) n_const <= len+1 for both
2. loop 153-159 has no NUL stop
3. lines 155-156

**Tried.**  none

**Open.**  memcmp with embedded NUL and 0xff agree (a2.c). Caller's len+1 bound relies on try_get_constant_string returning the true object length (open report string-fold-reads-unrelocated-const-bytes covers const objects).

## `fold_builtin_memchr_offset`

- hash: ea56f7a7f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the first byte equal to c among the first n bytes; offset or -1; always returns 1 (0 only for null out).

**Needs.**
1. n bytes readable
2. c already unsigned char
3. scan includes NUL

**Checked by.**
1. caller line 547 n_const <= len+1
2. caller try_get_constant_uchar
3. loop 171-178 no NUL stop

**Tried.**  none

**Open.**  memchr hit/miss, NUL needle, byte after embedded NUL checked (a1.c, a2.c); all agree.

## `get_builtin_abs_info`

- hash: bd67b36320
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a function name to 'is an abs builtin' and sets is_unsigned for the u* names.

**Needs.**
1. name is exactly one of the listed names
2. is_unsigned is set only for u* names

**Checked by.**
1. strcmp at 188-193
2. lines 186, 195

**Tried.**  none

**Open.**  Whether the callee really is the libc function is checked by the caller (builtin_abs_decl_match, call.c); not reviewed.

## `try_inline_builtin_call`

- hash: 8b0cb2c94c
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Checks that `nb_args == 1` and `func_name` is an abs-family name, derives `shift_amount` from `args[0].type`, pushes `args[0]`, and invokes `gen_inline_abs_from_vtop`.

**Needs.**
1. Caller already verified `builtin_abs_decl_matches(call_func_sym, func_name)` and rolled back `FUNCPARAMVAL` ops.
2. `args[0]` was already converted to the expected parameter type (so `bt == VT_LLONG` and signedness match the builtin, not just whatever argument type was passed under `FUNC_OLD`).

**Checked by.**
1. `call.c:2293-2297`.
2. `call.c:2042, 2204` (`gfunc_param_typed`) converts only when prototyped (`func_type != FUNC_OLD`); NOTHING in `try_inline_builtin_call` (`string.c:468-473`) converts `args[0]` to `get_builtin_abs_param_type`.

**Tried.**  `out/t03_abs_calls.c` (8/10 lines, `same`) and `out/t15_abs_uabs_cov.c` (8/10 lines, `same`).

**Open.**  `FUNC_OLD` (`int abs();` with `unsigned int` arg) rejected by C23 host `gcc` (`out/t05_abs_old_unsigned.c`).

## `try_get_constant_string`

- hash: 4451bf5de2
- status: draft
- report: string-fold-reads-unrelocated-const-bytes.md, strlen-fold-result-type-int.md, yasc-static-slice-nul-string-length-includes-terminator.md, strcpy-block-copy-unaligned-source-symbol.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Extracts a pointer to a NUL-terminated compile-time constant string in a read-only data section from `sv` and sets `*out_len`, or returns NULL.

**Needs.**
1. `sv` is a `VT_CONST | VT_SYM` address (and if `VT_LVAL`, must be `VT_ARRAY`, not a pointer object).
2. `sv->sym` is defined (not tentative, not `SHN_UNDEF`, not `STT_FUNC`), in a non-writable section (`!(sec->sh_flags & SHF_WRITE)`), with `esym->st_size > 0`.
3. `offset_in_sym = (addr_t)sv->c.i < esym->st_size`, `offset = esym->st_value + sv->c.i < sec->data_offset`, and a `'\0'` exists within `min(esym->st_size - offset_in_sym, sec->data_offset - offset)`.
4. No relocation (`sec->reloc`) overlaps the read bytes, and the symbol cannot be overridden (`STB_WEAK`) or have `volatile` bytes.

**Checked by.**
1. `string.c:41-47`.
2. `string.c:48-68`.
3. `string.c:70-87`.
4. NOTHING for `sec->reloc` (open report `string-fold-reads-unrelocated-const-bytes.md`), `STB_WEAK`, or `VT_VOLATILE`.

**Tried.**  `out/t04_str_const.c` (27/38 lines, `strlen`, `strcmp`, `strncmp`, `memcmp`, `memchr`, mutable array, `same`) and `out/t13_str_edge.c` (29/38 lines, `const char *`, `const volatile`, unterminated array, out-of-bounds offset, function pointer, `same`).

**Open.**  `STB_WEAK` cross-TU override cannot be tested in single-file judge mode; `sec->reloc` gap is covered by `string-fold-reads-unrelocated-const-bytes.md`.

## `get_builtin_abs_param_type`

- hash: e957de1724
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial: maps an abs-family builtin token (`TOK_builtin_{u,}{,l,ll,imax,umax}abs`) to its declared parameter `CType` (`VT_INT`, `BUILTIN_ABS_LONG`, `VT_LLONG`, `BUILTIN_ABS_INTMAX`), returning 0 for other tokens.

**Needs.**  none beyond the types.

**Checked by.**  `string.c:211-235` (pure switch; `BUILTIN_ABS_LONG` and `BUILTIN_ABS_INTMAX` at `string.c:203, 205` match ILP32/LP64).

**Tried.**  `out/t15_abs_uabs_cov.c` (12/17 lines via `__builtin_abs`, `__builtin_labs`, `__builtin_llabs`, `same`).

**Open.**  nothing.

## `builtin_abs_decl_matches`

- hash: 6477e9b976
- status: draft
- report: builtin-abs-decl-matches-ignores-complex-bitint.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if a call to `func_sym` named `func_name` matches one of the 8 abs-family library signatures and may be inlined.

**Needs.**
1. `func_sym`, `func_sym->type.ref`, and `func_name` are valid (returning 1 when NULL is only safe if callers guard).
2. The function is neither `static` nor `inline`, and has no conflicting `asm_label`.
3. Return type and single parameter type match the exact plain integer type (not `_Complex`, `VT_VECTOR`, `_BitInt`, or `enum`), and unprototyped `FUNC_OLD` is not accepted without argument conversion.

**Checked by.**
1. `string.c:245-246` returns 1 when NULL; `call.c:2293` only calls when `func_name != NULL`, though `call_func_sym` could theoretically be NULL if `call_name_tok` came elsewhere.
2. `string.c:248-249` checks `VT_STATIC | VT_INLINE`; NOTHING checks `func_sym->asm_label`.
3. `string.c:296, 306` mask only `(VT_BTYPE | VT_LONG | VT_UNSIGNED)`, ignoring `VT_COMPLEX`, `VT_VECTOR`, `VT_BITINT`, `VT_ENUM` (new bug `builtin-abs-decl-matches-ignores-complex-bitint.md`). `string.c:299-300` unconditionally returns 1 for `FUNC_OLD`.

**Tried.**  `out/t07a_uabs_complex_ret.c` (`o0`: `705` vs `5`), `out/t07b_uabs_complex_param.c` (`o0`: `7` vs `2149584840`), `out/t12_uabs_bitint.c` (`o0`: `40095` vs `40005`), `out/t12b_uabs_bitint_param.c` (`o0`: `40` vs `10`); `out/t06_abs_asmlabel.c` and `out/t07d_uabs_asmlabel.c` (`unclean`: hosts disagreed between clang and gcc); `out/t05_abs_old_unsigned.c` (`rejected` by gcc in C23 mode).

**Open.**  `FUNC_OLD` (`int abs();` with `unsigned int` arg) and `asm_label` on `abs`/`uabs` could not be judged cleanly because GCC 15 defaults to C23 (`int abs()` means `(void)`) and folds `abs`/`uabs` despite `__asm__`.
