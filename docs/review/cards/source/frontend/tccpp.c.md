# source/frontend/tccpp.c

## `macro_subst_tok_1`

- hash: 0b5d715d20
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Appends the expansion of macro `s` to `tok_str`: for object-like or function-like macros with a body, substitutes arguments into the body and recursively expands; for special macros (`__LINE__`, `__FILE__`, `__DATE__`, `__TIME__`, `__COUNTER__`, `__has_builtin`), appends the computed literal token.

**Needs.**
1. `s` is a valid, defined macro symbol (non-NULL `s->v` with a correct body or special-macro identity).
2. For a function-like macro being invoked: the argument list matches the parameter specification under the active dialect (variadic allowance, zero-parameter `()` handling).
3. For a function-like macro NOT being invoked (next token is not `(`): the macro name and any peeked whitespace are emitted exactly once, with no duplication from the outer expansion continuing from the same stream position.
4. Token pasting (`##`): the concatenated text must form a valid preprocessing token or be diagnosed as invalid; the temporary lexer must terminate within the pasted buffer.

**Checked by.**
1. `source/frontend/tccpp.c: macro_subst` (line 8143 calls this only after `define_find` confirmed `s != NULL`).
2. L7888 tests `(` presence; L7912–7983 enforce argument count. The too-many-args path (L7932–7938) and the too-few-args path (L7977–7979, gated on `!gnu_ext`) were never reached by any program.
3. L7894–7902 handle the non-invocation restore. NOTHING fully exercised: L7896 (`xs_mark`) and L7899–7901 (emitting peeked whitespace) never ran because no program reached this path with `PARSE_FLAG_SPACES` active in the saved flag state.
4. NOTHING. `macro_twosharps` (L7607–7612) re-lexes the pasted text without a prior validity guard; no program produced a paste whose text begins with `//` or `/*`.

**Tried.**
2. 15 programs ran the function (verdicts: all "same"); none reached L7932–7938 or L7977–7979. The too-few-args path requires `gnu_ext` to be false; all programs used default (GNU-extension) mode.
3. r1_1.c reached L7888 (non-invocation branch taken) but L7896 and L7899–7901 did not run because spaces were not preserved in normal compilation mode. r2_1.c, r2_2.c, r2_5.c, r2_6.c attempted the macro-body-without-`(` shape but were rejected by the parser (undeclared identifier or unterminated invocation) before the preprocessor output was observable. r3_2.c, r3_3.c, r3_4.c, r3_5.c, r4_1.c, r4_3.c, r4_4.c, r4_6.c reached the non-invocation branch (L7888–7897) but not L7899–7901. All verdicts: "same".
4. No program produced a `##` paste starting a comment introducer. The open report `pp-paste-to-line-comment-never-ends.md` describes this exact scenario (pasting `/` and `/` yields `//`, the temporary lexer never terminates).

**Open.** The non-invocation whitespace-duplication path (Need 3) requires `-E` mode to be observable; no program in this pack used that mode. The `##`-to-comment path (Need 4) is described by the open report `pp-paste-to-line-comment-never-ends.md` but was not triggered by any program here. The system-macro provenance tracking (`xs`/`pp_arg_sys` propagation through `macro_view` and `arg->dx`) was not tested by any program.

## `next`

- hash: d92c0a40e8
- status: draft
- report: pragma-pack-push-in-saved-body-not-deferred.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Fetches the next token after macro substitution, applying or deferring `TOK_PACK_REPLAY` pack/dialect/error markers, recognizing `_Pragma`, suppressing expansion of `constexpr` declarator names, and converting preprocessor tokens to C tokens.

**Needs.**
1. The outer pack stack is restored when a saved or replayed function body ends, so that a `TOK_PACK_REPLAY` pack action (push/set) inside the body does not leak into later file-scope declarations.
2. A `_Pragma` whose operand carries a state-changing action (pack, fp_contract, dialect) inside a body being saved or replayed is deferred as a `TOK_PACK_REPLAY` marker rather than applied immediately.
3. A deferred lexer-error marker (`TCC_PCH_REPLAY_ERROR`) is raised when the saved body is parsed, not when the body is being saved.
4. `pp_pack_captures` counts only captures that require pack-state save/restore at the body boundary.
5. A `constexpr` declarator name delivered through a macro token stream is not macro-expanded.
6. `yasc_constexpr_name` is cleared once the parser has moved past the declarator-name context, not only at four specific punctuation tokens.
7. `pp_sys_end_pending` is set only when the last token consumed was spelled by a system macro, not merely by parity of `macro_stack->xs->n`.
8. A `TOK_LINENUM` in a token stream requires a valid current `BufferedFile` before `file->line_num` is written.

**Checked by.**
1. NOTHING. L8341–8356 decide whether to capture or apply the marker but do not guard or restore the pack stack at the saved-body boundary.
2. NOTHING. L8458–8461 calls `handle_pragma_operator()` immediately; no deferral into `pp_pragma_capture` occurs.
3. NOTHING. L8341 tests `(tokc.i >> 16) != TCC_PCH_REPLAY_ERROR || s1->save_body_jmp`, which the reviewer identifies as the wrong proxy for the actual parse phase.
4. NOTHING. L8347 tests a numeric range (`< TCC_PCH_REPLAY_YASC`), not a semantic classification of pack-state actions.
5. NOTHING. L8403 calls `pp_constexpr_name_here()` which explicitly returns 0 when `macro_ptr != NULL` (L8601), so a name from a macro expansion is never recognized.
6. NOTHING. L8427 clears the flag only for `[`, `=`, `;`, `,`; other boundaries that end the declarator-name context are not handled.
7. NOTHING. L8368 uses `macro_stack->xs->n & 1`, a parity proxy that the reviewer says does not match the actual system-token status.
8. NOTHING. L8332 writes `file->line_num = tokc.i` unconditionally; no null-file guard exists despite L8320 acknowledging `file` can be null.

**Tried.**
1. 12 programs ran the `TOK_PACK_REPLAY` branch; 2 hit (r1_4.c, r2_1.c: `sizeof(struct After)` = 6 instead of 5 at -O1/-O2/-Os), 10 same. Report: `pack-state-leak-through-pragma-restart.md`.
2. 6 programs hit (r1_2.c, r1_1.c, r1_5.c, r2_2.c, r1_6.c, r4_2.c: compile error "out of pack stack" at -O1/-O2/-Os); multiple same programs used balanced actions. Report: `pragma-pack-push-in-saved-body-not-deferred.md`.
3. No program targeted a deferred-error marker inside a saved body.
4. r1_6.c reached the `pp_pack_captures` increment (same verdict); the counter's effect on compilation was not observable.
5. No program targeted a `constexpr` declarator name produced by a macro expansion.
6. No program targeted `yasc_constexpr_name` surviving past an unlisted boundary.
7. No program targeted the system-macro quietness parity test.
8. No program targeted `TOK_LINENUM` with `file == NULL`.

**Open.** Conditions 3–8 were not targeted by any program; their correctness is unverified. The exact mechanism by which the pack state leaks (which marker is applied late, dropped, or replayed out of order) is not established by the evidence in the pack-state-leak report. The `pragma_parse()` internals and the code that creates `TOK_PACK_REPLAY` pack markers are outside the pack and were not inspected.

## `next_nomacro_raw`

- hash: fefde87a16
- status: draft
- report: pp-formfeed-vtab-not-whitespace.md, pp-ucn-in-identifier-rejected.md, pp-utf8-bom-rejected.md, pp-digit-separator-rejected.md, lone-cr-not-a-line-break.md, utf16-utf32-utf8-string-and-char-prefixes-rejected.md, digraphs-not-recognized.md, backtick-pp-token-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-sonnet-5-5, 2026-12-16
- kind: reports

**Says.** Lexes the next preprocessing token at `file->buf_ptr` into `tok`/`tokc` without macro expansion, running directives and popping finished includes on the way.

**Needs.**
1. All non-newline whitespace and comments separate tokens, and show as space tokens under `PARSE_FLAG_SPACES`.
2. Line splices are invisible inside every token and between tokens.
3. One spelling gives one TokenSym on the fast path, the splice/refill path and for lazy builtins.
4. Every valid identifier spelling is one identifier (ASCII, `$`, UTF-8, UCN).
5. A leading BOM is not a token.
6. `#` is a directive only as the first token of a line; comments and whitespace keep that state.
7. A pp-number takes the whole C pp-number (C23 digit separators included); u/U/u8 prefixes belong to their literal.
8. Longest-match punctuators, digraphs included; `..` gives two `.` tokens. Any other non-space character is a pp-token, an error only if it survives preprocessing.
9. `L` is a string/char prefix only when a quote follows, splices aside.
10. At the end of a file: an implicit newline, the guard macro recorded only if nothing follows `#endif`, include popped.
11. A directive or `#embed` leaves beginning-of-line state right for the next token.
12. A GAS dot-digit directive is told from a number, also across a buffer refill (asm files).

**Checked by.**
1. Lines 6525-6530, 7049-7050 and 7063-7064 for space, tab and comments; NOTHING for `\f` `\v` `\r` (6531-6535).
2. Lines 6538, 6596, 6721-6764 (`PEEKC`).
3. Lines 6729-6748, 6765 (`tok_alloc`).
4. Lines 6658-6660, 6718, 7105 for ASCII, `$`, UTF-8; NOTHING for UCN.
5. NOTHING.
6. Lines 6604, 6613, 7117-7118.
7. Lines 6812-6817 for the C11 pp-number; NOTHING for `'` or for u/U/u8 (only `L`, 6769-6783).
8. Lines 6864-6876 and the operator cases 6883-7075; NOTHING for digraphs, nor for a stray character under `#x` (7104-7115 errors).
9. Lines 6771-6789.
10. Lines 6541-6590, 7117.
11. Lines 6613-6633.
12. NOTHING (6840-6848 read `p - 1` and scan only the current buffer).

**Tried.**
- 1: `out/ws.c`, `out/ws_fv.c` o0, `out/wsdef.c` error: bug (pp-formfeed-vtab-cr-not-whitespace.md; its CR case is lone-cr-not-a-line-break.md).
- 4: `out/ucn.c` error: pp-ucn-in-identifier-rejected.md.
- 5: `out/bom.c` error: pp-utf8-bom-rejected.md.
- 2, 3: `out/splice.c`, `out/splice2.c`, `out/utfsplice.c` same (splices in `...`, operators, numbers, `L` names, a UTF-8 name).
- 7: `out/sep.c` rejected (the judge does not take `-std=c23`); `out/sep2.c` error: pp-digit-separator-rejected.md.
- 10: `out/self.c` rejected (the judge forbids `#embed`); `out/self2.c` same (self-include, no final newline).
- 8, 11: `out/splice.c`, `out/asm.c` (`@`, `.2byte` in inline asm) same.
- 12: not run; the judge takes no `.S` file, and inline asm is lexed from one buffer.

**Open.**
- No program ran (counted runs): lines 6547, 6555, 6562-6564 (end-of-file errors), 6623-6628 (`#embed` resume), 6658-6660 (`$`), 6815-6817, 6903-6904, 6911-6912, 6941, 6977-6978, 7013-7014, 7043-7047, 7058-7062 (fallthrough comment marks), 7068-7069, 7103-7115 (`@`, stray characters; 7105 is reached by bom.c only, not counted).
- `#embed` (6619-6633) is forbidden by the judge; a self-include does not show whether the guard cache was right.
- A `.4byte` cut by a buffer end in a `.S` file looks wrong from the code; unconfirmed.
- Not run: asm-file paths, -E flags beyond white space, yasc `c_header`, comment-across-refill warnings, buffer-refill boundaries.
- The rejections of u/U/u8, digraphs and backtick are filed reports (read from the earlier card, not rerun here).
- Lexing is shared by all levels, so the judge's level comparison says little here.

## `parse_number`

- hash: 796a32ec6c
- status: draft
- report: pp-hex-octal-constant-over-int-max-unsigned.md, hex-float-literal-double-rounding.md, hex-float-exponent-overflow-wraps.md, imaginary-integer-constant-truncated-to-int.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.**  Turns the spelling of a pp-number into `tok` (the constant's type) and `tokc` (its value), or raises a diagnostic.

**Needs.**
1. Digits, prefix and punctuation are copied into `token_buf` without overflow.
2. An integer's value is exact modulo 2^64, and overflow is detected.
3. An integer's type is the first of C's list (by base and suffix, ILP32) that holds it.
4. In `#if`, a constant is unsigned only if it has a `u` suffix or does not fit intmax_t.
5. A decimal float is rounded once to the type of its suffix.
6. A hex/binary float is rounded once to the type of its suffix, subnormals included.
7. A huge exponent gives infinity or zero.
8. A `_Float16` / bf16 literal is rounded once to that format.
9. An imaginary constant keeps the type and value of its real spelling.
10. Every GNU float spelling with `i`/`j` is accepted, hex floats included.
11. Malformed spellings are rejected.

**Checked by.**
1. 5927, 6142, 6149, 6157, 6163, 6172
2. 6353
3. 6415-6436, 6458-6469
4. NOTHING (6450 uses `ucount`, which 6432 sets from the value alone). FAILS.
5. 6209, 6222, 6278 (strtof/strtod of the whole spelling), for float and double
6. 6029-6030 (sticky bit) covers 64-bit digit loss for normal doubles only; for float and subnormals NOTHING (6031-6032, 6063, 6077). FAILS.
7. NOTHING (6020 overflows `int`). FAILS.
8. NOTHING (6047, 6194 go through float; 6211, 6273 through double). FAILS for f16.
9. NOTHING (6479 gives every integer imaginary `TOK_CINT_I`). FAILS.
10. NOTHING (6156-6319 handles `i` for decimal only). FAILS.
11. 5997, 6003, 6017, 6169, 6349, 6367, 6376, 6386-6390, 6484; NOTHING for `lL`/`Ll` (6368 compares `*(p - 1)`, which is always `ch`), `l` after `wb`, and `0x` with no digits. FAILS.

**Tried.**  All in `out/`. No "hit" is possible for a lexer fault (every level reads the same token). Verification 2026-12-07 filed
the confirmed ones as reports in this pack (named per line).
- 4: ppsign.c, o0: `#if -1 < 0x80000000` and `-1 < 037777777777` are false; `0xffffffff - 0x100000000 < 0` is false. Fix (S): in 6450 use `wb_uns || n >= 2^63`. (pp-hex-octal-constant-over-int-max-unsigned.md)
- 6: hexround.c, o0: `0x1.000001000000001p0f` gives 3f800000, hosts 3f800001; `0x1.0000000000000001p-1075` gives 0, hosts the smallest subnormal. Fix (M): round `bn` with sticky once, to the target precision and exponent. (hex-float-literal-double-rounding.md)
- 7: hugeexp.c, o0: `0x1p4294967296` and `0x1p-4294967296` give 1.0, hosts inf and 0. Fix (S): saturate `exp_val`. (hex-float-exponent-overflow-wraps.md)
- 8: f16round.c, o0: `1.00048828125000001f16` gives 1.0, clang 1+2^-10 (gcc left out of the program: x86 excess precision).
  Not a bug: a decimal constant may be the nearest value or either neighbour (C11 6.4.4.2p3); the gcc branch prints a hard-coded answer.
- 9: imagint.c, o0: `5000000000LLi` has size 8 and imaginary part 705032704 (hosts 16, 5000000000); `__imag__ 0xffffffffUi > 0` is 0. The token stores one 32-bit word, so the fix is M. (imaginary-integer-constant-truncated-to-int.md)
- 10: heximag.c, tcc error "invalid number" on `0x1p3i`. Fix (S).
- 11: badsfx2.c, o0: `1lL + 1Ll + 1wbL + 0x` compiles and gives 3. Invalid program accepted (missing diagnostic), not a miscompile: no report.
- 2, 3, 5: inttypes.c reports "o0" only because it prints `long` against LP64 hosts; the tcc types and values are right for ILP32. intcov.c: same (195 of 324 lines).

**Open.**
- Not exercised by a judged "same": `f16`/`f32`/`f64`/`D*` suffix branches (the hosts reject `f32`, sfxcov.c), bf16, binary floats, `number too long`, `yasc_lit_on` (6403-6412; `yasc_lit_read` not read).
- bf16 double rounding through `strtod` (6273) was not run (clang rejects the suffix).
- `DF`/`DD`/`DL` are binary approximations by design.

## `tcc_predefs_base`

- hash: d6400c143f
- status: draft
- report: pragma-signed-char-stale-char-unsigned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Appends to `cs` the `#define`s (and builtin declarations, or a flag asking for them) that describe the target and options of this unit.

**Needs.**
1. Option-derived macros agree with the options in force where the program reads them.
2. `__ARM_ARCH*` and `__ARM_FEATURE_*` agree with the architecture the backend generates for (`-march`, `-mcpu`).
3. `__ARM_FEATURE_DSP` gives the same answer as the backend.
4. `__ARM_FP`, `__ARM_PCS_VFP`, `__ARM_FEATURE_FMA` agree with `-mfpu` and `-mfloat-abi`.
5. `__SIZEOF_*__` equal the sizes the front end uses.
6. `__BASE_FILE__` is a string literal that evaluates to the file name.
7. `s1->march_str` is still valid memory when read.
8. The builtin declarations reach the parser exactly once, and never reach `-E` output.

**Checked by.**
1. NOTHING (9380-9391 are written once; a later option pragma does not update them).
2. NOTHING (9298-9307 are unconditional).
3. 9308, predef_march_has_dsp 9277-9283 (compared by reading with thumb.c: thop_feats_from_march).
4. 9314-9367, partly: not compared with the backend for every `-mfpu`.
5. 9396-9404.
6. NOTHING (9491, and 9538 in the caller, print the name with `%s`, unescaped).
7. NOTHING (libtcc.c stores `optarg`; the pragma handler frees its string after `tcc_set_options`).
8. 9456, 9474-9488 (9477 flag, or 9481 text).

**Tried.**
1. `-fsigned-char` by pragma: broke (`out/schar.c`, `out/opt.c`, both `o0`).
2. No judge program (pragma comes too late). `armv8m-tcc -march=armv6-m` and `armv8-m.base` with `-dM -E` both give `__ARM_ARCH_8M_MAIN__`, `__ARM_FEATURE_IDIV`, `__ARM_FEATURE_LDREX 7`.
5. `out/sizes.c`: same (47 of 83 lines ran).
6. File named `a\tb.c`, `armv8m-tcc -E -P`: `__BASE_FILE__` gives `"a\tb.c"` (a tab), `__FILE__` gives `"a\\tb.c"`. The judge cannot build such a name (its Makefile fails), so no report.
7. Not run.

**Open.**  Needs 2 and 6 were seen by hand but have no judged program, so no report. Need 7 is from reading only and
would need a second translation unit (or the backend reading `march_str` later). The assembler, `-E`, `-run`,
bounds-check, backtrace, leading-underscore, SSP and non-default FPU arms did not run under the judge.

## `parse_escape_string`

- hash: 806eeee05c
- status: draft
- report: raw-nul-truncates-string-literal.md, narrow-first-wide-concat-rejected.md, wide-concat-narrow-piece-widened-bytewise.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Appends to `outstr` the elements (bytes, or `nwchar_t` if `is_long`) of one literal's body, with escapes and
UCNs evaluated and a terminating 0.

**Needs.**
1. The whole body is consumed, including any zero byte in it.
2. Octal escapes take at most three digits.
3. Hex escapes take every following hex digit and at least one.
4. `\u` / `\U` take exactly 4 / 8 digits.
5. A UCN is UTF-8 in a narrow literal and one element in a wide one.
6. Simple escapes (and GNU `\e`) have their values.
7. Raw source characters pass bytewise (narrow) or are decoded from UTF-8 (wide), including the range limits.
8. A narrow piece that will join a wide literal is evaluated as wide.
9. An escape value out of range for the element type is diagnosed.
10. A UCN that names a forbidden code point (below 0xA0 except `$ @` and backquote, surrogate, above 0x10FFFF) is diagnosed.
11. An unknown escape before a non-ASCII character keeps that character whole.
12. The decoding loop never reads past the terminator.

**Checked by.**
1. NOTHING (5528 stops at the first zero byte; report).
2. 5549, 5554.
3. 5583 (at least one), 5586 (stops at the first non-digit).
4. 5566, 5569, 5583, 5589.
5. 5590-5596; `unicode_to_utf8`.
6. 5598-5627, 5620.
7. 5638, 5648-5695, 5699.
8. NOTHING (known report docs/bugs/wide-concat-narrow-piece-widened-bytewise.md, out/wide.c line 4; `alloc.c: decl_initializer` widens bytes).
9. NOTHING.
10. Narrow: `unicode_to_utf8` rejects surrogates and > 0x10FFFF only. Wide, and below 0xA0: NOTHING.
11. NOTHING for wide (5630-5635 take only the lead byte).
12. 5528, 5549, 5554, 5583, 5699 (a 0 fails each test). A backslash before the terminator cannot come from the lexer
    except with a raw NUL (not run).

**Tried.**
- 1: `out/nul.c` o0 at -O0/-O1/-O2 (raw NUL), report raw-nul-truncates-string-literal.md.
- 2-6: `out/esc.c` same (octal limits, long hex, adjacent literals, UCN encoding boundaries, stringification).
- 5, 7: `out/wide.c` matched the hosts on every line except the concatenation one (known report).
- 9, 10: not run; these programs are invalid, so the judge cannot decide them.
- 11: not run (implementation-defined).

**Open.**
- `"a" L"b"` (narrow piece first) is valid C11, but tcc stops with "unhandled string literal merging"
  (`out/nfirst.c`, `out/nfirstp.c`; alloc.c:101/129). Judge verdict "error": a rejection of valid code, report narrow-first-wide-concat-rejected.md.
- Ill-formed UTF-8 in wide literals (5714-5718): not run, the judge cannot read non-UTF-8 files (`out/bad.c`).
- `TCC_TARGET_PE` UTF-16 branch (5726-5737) not reviewed on a PE target.

## `pragma_parse`

- hash: 479b8da981
- status: draft
- report: push-macro-same-definition-twice.md, deferred-body-ignores-option-pragma.md, tccpp-pack-capture-leaks-after-pop.md, tccpp-pragma-pack-push-saved-body-pop-underflow.md, pragma-option-b-crashes-on-static-data.md, pragma-signed-char-stale-char-unsigned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.** Carries out the `#pragma` line just read (macro save/restore, yasc, once, pack, comment, STDC, GCC/tcc/clang) and returns 1, or 0 when the line is to be skipped or passed through.

**Needs.**
1. Every `push_macro` saves one level; the matching `pop_macro` restores that level.
2. A saved "undefined" or empty macro is restored as undefined or empty respectively.
3. `pack` set/push/pop change the pack state as written, in source order.
4. `pack` in a saved function body acts on the body and on the file scope after it, once.
5. Every `pack` form that GCC accepts is accepted.
6. `comment(option)` affects the code after it and no code before it.
7. `STDC FP_CONTRACT` governs the functions in its range, including saved bodies.
8. `visibility` push/pop stay within the stack and apply to the declarations between them.
9. `once` marks the current file, however it is included again.
10. Under `-E`, a kept pragma recompiles with the same meaning.
11. yasc / tcc pragmas (c_header, import, c_begin/c_end, iso646, yasc_constexpr) act as the source says.

**Checked by.**
1. NOTHING (4872-4881: one flag per Sym) -> push-macro-same-definition-twice.md
2. 4870-4871, 4885
3. 4966-5011
4. 5015-5020, decl.c: save_function_body; see open pack reports
5. NOTHING (4999-5003, 4986: `pack(0)`, `pack(push, id, n)`, `pack(pop, id)` and deep nesting are errors)
6. NOTHING (5046) -> deferred-body-ignores-option-pragma.md
7. 5073-5080 (deliberately to end of file, comment 5053-5060)
8. 5164, 5188
9. 4932, search_cached_include 4503
10. 4903-4945, 5097, 5137, 5145
11. 4896-4929, 5092-5141

**Tried.**
- 2: empty object and function-like macros, double push of an undefined name, function-like redefinition: no difference (judged "missed", so weak).
- 3: push/dup/set/reset/pop at file scope, in a struct and in a body: no difference.
- 4: unbalanced pack in a static inline and in a noinline body: no difference ("missed").
- 5: `pack(0)`, `pack(push, lbl, 1)`, eight pushes: tcc -O0 stops with an error (judge "error", not "o0", so no report). Programs out/pack0.c, out/packid.c, out/packdeep.c; host acceptance was not shown by the judge.
- 7: FP_CONTRACT ON/OFF at file scope and in a body: no difference.
- 8: nested visibility push/pop of the four kinds in one unit: no difference (no linking effect observable).

**Open.**
- 9, 10, 11 were not run: `-E` output, yasc paths and multi-file `once` (symlinks).
- Whether 5 is intended; PACK_STACK_SIZE limits nesting.
- 8 across translation units, and block-scope declarations in saved bodies.

## `preprocess`

- hash: de93e9c17c
- status: draft
- report: pp-elifdef-elifndef-ignored.md, pp-line-macro-filename-off-by-one.md, pp-line-filename-directory-prepended.md, pp-skipped-error-line-comment-not-lexed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Runs one directive after its `#`: updates the macro table, the conditional stack, the include/embed input or the line/file position, and skips the groups that are not taken.

**Needs.**
1. Every conditional directive of C23 is recognised, in active and skipped groups.
2. At most one group of a chain is taken; `#elif` after a taken group is not evaluated.
3. `#else` / `#elif` / `#endif` match an `#if` of the same file; the stack does not overflow.
4. A file is recorded as include-guarded only if all of it is inside one `#ifndef` without other groups.
5. After `#line` / a line marker the next line has number N, however the operands were produced.
6. After `#line`, `__FILE__` is the name as given.
7. Each directive consumes exactly its logical line, comments included.
8. `parse_flags` is restored on every normal exit.
9. A `constexpr` macro is not undefined in a yasc unit; other `#undef` works.
10. `#error` / `#warning` in a saved body are reported once, where the body is parsed.

**Checked by.**
1. NOTHING (no `#elifdef` / `#elifndef`): report.
2. 5381-5389, 5395.
3. `#endif`: 5405. `#else` / `#elif`: 5368, 5375 test only the global stack, not `file->ifdef_stack_ptr`. Overflow: 5362.
4. 5347-5354, 5392-5393, 5410-5416; the end-of-file test is in `next_nomacro_raw`.
5. 5450-5453 is wrong for a macro operand: report.
6. NOTHING (`tccpp_putfile` prepends a directory): report.
7. 5513, 5510, 5383; NOTHING for comments on `#error` / `#warning` lines (5469): see the skipped-line report.
8. 5515; error exits do not return here.
9. 5321-5325.
10. 5476-5482, `recover.c: tcc_pp_diag_deferred`.

**Tried.**
- 1: `elifdef.c`, `elifndef.c`: o0.
- 2: `misc.c` (`#elif` with comments, `1/0` after a taken group): same.
- 4: `guard.c` with `g1.h`, `g2.h` (directives after the guard's `#endif`, `#else` in a later group): `-E` output equals gcc's (the judge rejects it: `#include "` is forbidden).
- 5: `linemac.c`: o0; `lines.c`: o0 (macro-supplied `#line L` and `#line 300 S` off by one: pp-line-macro-filename-off-by-one.md; the directory in `__FILE__`: pp-line-filename-directory-prepended.md).
- 6: `linefile.c`: o0.
- 7: `skipcom2.c`: o0; `warncom.c`: rejected by clang, gcc prints 1 and tcc 2; `skipcom.c`: error (tcc rejects a valid program with a multi-line comment on a skipped `#error`; same report as skipcom2.c).

**Open.**
- Hardly run: `#embed`, `#include` search, `#pragma`, assembler mode, `#!`, yasc `#undef` (9) and deferred diagnostics (10) were only read or not looked at.
- A stray `#else` / `#elif` in an included file that closes over the includer's `#if` looks accepted (3); invalid code, not run.
- The active-line comment case (`warncom.c`) has no judge verdict.

## `tok_str_add2`

- hash: 9c17ea490e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Appends token `t` to `s` as one word, plus its payload from `cv` when `TOK_HAS_VALUE(t)`, in the layout that `tok_get` and `tok_str_word_count` read back.

**Needs.**
1. Every `t` with `TOK_HAS_VALUE` (0xc0..0xd6, 23 codes) has a payload case in both switches.
2. Words reserved >= words written, for every kind, including a string of size 0.
3. Words written per kind equal the words `tok_get` and `tok_str_word_count` consume.
4. The words kept are enough to restore the value: 32-bit kinds lose nothing, and the reader's sign/zero extension fits the kind.
5. `long double` is stored in the form the lexer left in `cv` and the reader restores.
6. `capacity` is the real size of the buffer `str` points to (inline or heap, also after shrink/fit).
7. Growth keeps the words already there.
8. `cv->str.data` does not point into the part of `s` being written, or into a buffer of `s` that growth moves.
9. Equal strings give equal words (padding zeroed).

**Checked by.**
1. 2990-3034 and 3045-3090, against `tcc.h` 0xc0..0xd6 (read through; `default` is unreachable for value tokens).
2. 3033, 3040-3041, 3066; size 0: `str[len]` is zeroed at 3071, and the size is 0 anyway.
3. `tccpp.c: tok_str_word_count`, `tok_get` (read through, same groups for LONG_SIZE 4 and 8).
4. `tok_get` (CUINT/CULONG zero-extend, the others sign-extend). CINT_I truncation is the open report imaginary-integer-constant-truncated-to-int (the lexer's type choice).
5. 3111-3112 with `tcc.h` 163-164: on ARM `TCC_USING_DOUBLE_FOR_LDOUBLE` is set, so 3096-3108 is compiled out.
6. 2976; `tok_str_fit`, `tok_str_shrink`, `tok_str_ensure_heap` set `allocated_len` to the size allocated.
7. `tok_str_realloc` 2349-2350, 2367.
8. NOTHING. 3071 zeroes the last word before the `memcpy` at 3072, and `tok_str_realloc` may free or overwrite (union with `small_buf`) the source. It relies on callers copying between different strings; the caller list was only sampled.
9. 3071.

**Tried.**
- 8: no program found that appends a string to the string holding its bytes. `unget_tok` takes a new string while `unget_buf` is in use (read only, `str->len` test). str.c, body.c: same.
- Also run, all same: str.c (string lengths 0..13, 55..65, 127..129, 300, literal and stringized), num.c (every constant kind but wb, through macro arguments and a paste), wb.c (`wb`/`uwb`), redef.c (identical macro redefinition, pack pragmas in a saved body). The one o0 seen was an invalid test (plain `char` signedness of `'\377'`), changed to `'\177'`.

**Open.**
- Not all of the ~80 call sites were checked for condition 8.
- The 12- and 16-byte `long double` paths (x86_64: 16) were not run. The 4 copied words include host padding bytes, so word-by-word comparison of saved bodies might differ for equal constants; not examined.
- 3096-3108 is dead in every configuration seen (`tcc.h` 163-164 defines the macro whenever `LDOUBLE_SIZE == 8`).
- A "same" here says little about 8: the programs only exercise ordinary copies.

## `next_argstream`

- hash: e32399d7d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Returns the next token of a function-like macro call's argument stream (peeking past spaces when ws_str is set, else reading it into tok/tokc), popping finished macro levels up to the file.

**Needs.**
1. peek mode must not consume the stream: macro_ptr stays, spaces are re-added by the caller
2. an exhausted level is ended and its nested_list entry freed exactly once
3. pp_arg_sys describes the token read
4. file tokens: tab/linefeed read as ' ', #embed rejected

**Checked by.**
1. tccpp.c 7700-7708 (local m; macro_ptr moved only by TOK_GET at 7713)
2. 7717-7721 (one end_macro, one pop per level)
3. 7712 computed before TOK_GET from the offset in the viewed string; 7729 zero for file tokens
4. 7731-7735

**Tried.**  Peek mode pops the nested_list entry of a level that ends without '(' following (7717-7721), as stock tcc. Not a new defect.

**Open.**  Spaces dropped in peek mode at a level end are re-read from the parent: not checked beyond reading.

## `yasc_tok_matters`

- hash: 471274c0a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for '*' and the yasc qualifier/statement keywords owned..error_name.

**Needs.**
none beyond the types

**Checked by.**
1. consecutive range in tcctok.h (474..533) -- relied on, not checked at the line

**Tried.**  Not tried; a miss only loses the markers.

**Open.**  Whether every yasc keyword lies in the range.

## `yasc_tok_type_start`

- hash: 8b9612855b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when T, after '(', starts a type: a storage/qualifier/signed keyword, a basic-type keyword up to enum (not void itself), or a typedef name.

**Needs.**
none beyond the types

**Checked by.**
1. range UNSIGNED..SIGNED3 and VOID+1..ENUM from tcctok.h: covers _Float*, _BitInt, _Complex, _Decimal*; typeof/__typeof__ (80-82) are outside

**Tried.**  a2.c: `((typeof(x))(y))` C macro in yasc: same (compiles and runs OK without markers, so the miss is harmless there). a3.c _Float16 cast: same.

**Open.**  typeof casts are not marked; no failing program found.

## `macro_subst_tok`

- hash: 3a111a7ef0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Expands macro S through macro_subst_tok_1, warns about NULL in yasc, and wraps an outermost regular-C expansion in yasc off/on markers when it holds '*', a yasc keyword or a cast.

**Needs.**
1. c_macro depth counter balanced
2. markers only around the expansion produced by this call (start offset)
3. a type after '(' is found even with spaces between
4. the markers pair: off inserted at start, on appended

**Checked by.**
1. 7785-7789 (+= and -= of same c_macro, no early return between)
2. start = tok_str->len at 7776, scan from start
3. NOTHING direct: a1.c `( (  int  ) (x))` bodies compile, so spaces are not stored in the body after '('
4. 7807-7809

**Tried.**  a1.c (4 cast spellings, stated output 20): same; a2.c, a3.c: same.

**Open.**  The error return of macro_subst_tok_1 (0 with a stash marker) goes through the scan too: not examined.

## `macro_args_free`

- hash: 8322f1858e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the arguments read so far and the partial argument string of a failed invocation.

**Needs.**
1. only entries 0..nb-1 are freed, each .d and .dx; their .e/.ex not yet set
2. str's heap data and xs freed once; str->xs cleared
3. no double free by the caller

**Checked by.**
1. 7824-7828 (callers pass arg_index, args filled by mallocz)
2. 7830-7836
3. macro_args_eof is NORETURN, macro_args_error returns without further use of args

**Tried.**  out/d1.c, out/d2.c (opus verify, // diag): too few, too many args and EOF in an invocation: same at every level, 7 and 10 of 11 lines.

**Open.**  Not exercised: no program with a wrong argument count was judged; an open-report area. args may be NULL with nb 0: tcc_free(NULL) is fine.

## `macro_args_eof`

- hash: 9aad03243e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Frees what the invocation read and raises 'EOF in invocation of macro'.

**Needs.**
1. nothing leaked/ double freed before the error is raised

**Checked by.**
1. 7843

**Tried.**  out/d2.c (opus verify, // diag): `F(1,` at end of file gives "EOF in invocation of macro" at every level: same, 3 of 3 lines.

**Open.**  tcc_error recovers (core/recover.c): the caller's state (parse_flags restored?) is not restored here: parse_flags keeps the |= SPACES|LINEFEED flags set at 7883. Not checked.

## `macro_args_error`

- hash: 78f09ecc31
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Frees the args, restores parse_flags and returns 0 after adding the error's stash marker to the output.

**Needs.**
1. parse_flags restored
2. the marker is added to the output stream

**Checked by.**
1. 7852
2. 7853-7854

**Tried.**  out/d1.c (opus verify, // diag): both messages at every level: same, 6 of 6 lines.

**Open.**  tcc_error_stash may itself recover; then tok_str is left unchanged. Not looked at.

## `pp_lex_into`

- hash: 0902987dfd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Lexes TEXT into OUT with spaces kept inside a pushed private buffer.

**Needs.**
1. flags restored after
2. buffer large enough, NUL-terminated
3. the loop ends

**Checked by.**
1. 8207-8208
2. 8194-8196
3. EOF at 8201 or NUL at 8204

**Tried.**  Not run: called only for a _Pragma operand under -E; the judge never preprocesses only.

**Open.**  unreachable: its only caller is handle_pragma_operator tccpp.c:8268, in the `s1->output_type == TCC_OUTPUT_PREPROCESS` branch (tccpp.c:8257), i.e. tcc -E (libtcc.c:5218); the judge never preprocesses only and refuses -E in `// flags:`/`// diag:` (only -W/-f flags), and -fmodule-deps, the one -f flag that sets TCC_OUTPUT_PREPROCESS (libtcc.c:4919), runs yasc_module_scan with output_type switched to TCC_OUTPUT_OBJ (module.c:8152), so the -E branch is not taken there either (rework 2026-12-10, claude-opus-5-5). Text containing a NUL byte stops early (8204): harmless. tcc_error inside next_nomacro leaves the buffer pushed: not examined.

## `macro_number`

- hash: c61816fbd9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the integer an object-like macro's body spells (one number, parentheses allowed), else -1; tok/tokc preserved.

**Needs.**
1. function-like or empty macros give -1
2. exactly one integer token and nothing else
3. parentheses balanced
4. only int-sized token kinds are accepted
5. tok, tokc restored

**Checked by.**
1. 8507
2. 8519-8525, 8529
3. 8529 depth counted as sum only: `)5(` or `()5` passes (balance never checked as non-negative)
4. 8519 (llong not accepted)
5. 8527-8528

**Tried.**  out/y1.c (opus verify, stated output): `#define EZZTOP 250`, `error.EZZTOP` = 250: same, 21 of 23 lines. out/y2.c with `#define EZZTOP (250)`: hit (compile error "error name expected" at -O1 up): the replayed body hands pp_error_name the expanded `( 250 )`, which it does not take; see the report on pp_error_name. `#define E ()5` reasoned only.

**Open.**  Not judged: the front yasc paths here (error.NAME) need a yasc program; skipped for budget. A body that is a negative number gives -1 which equals 'not a number'.

## `pp_error_name`

- hash: 589038b779
- status: draft
- report: yasc-error-name-parenthesized-macro-rejected-in-saved-body.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads the name after `error.` unexpanded and returns its errno number if the name is an object-like number macro, a number token's value, else -1.

**Needs.**
1. NAME read without expansion
2. flags restored
3. value via macro_number only for a defined macro
4. on a replayed body (macro already expanded), the expansion `( N )` of a parenthesized number macro gives N

**Checked by.**
1. 8541-8543
2. 8543
3. 8548 (define_find may return NULL: macro_number accepts NULL)
4. NOTHING: 8544-8546 take a bare number token only; out/y2.c (report yasc-error-name-parenthesized-macro-rejected-in-saved-body.md)

**Tried.**  out/y1.c (opus verify): same, 7 of 11 lines. out/y2.c: hit at -O1/-O2/-Os, valid program rejected: in a saved-and-replayed body (every function at -O1 up, a static inline at -O0) the macro is expanded already and a parenthesized number `( 250 )` is neither the number token of 8544 nor a name (8547), so -1 and "error name expected".

**Open.**  Number tokens: tokc.i returned for CLLONG without range check (check_error_range in the caller bounds it).

## `pp_errno_macros`

- hash: 87c115a7c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls CB for every defined E[A-Z0-9]+ object-like macro whose number is 1..255.

**Needs.**
1. skip dead/shadowed definitions
2. name filter before evaluating
3. range 1..255

**Checked by.**
1. 8562
2. 8566-8572
3. 8574

**Tried.**  out/y1.c (opus verify): a file-local `#define EZZA 7` is named by error_name: same, 14 of 15 lines.

**Open.**  `E1` style names accepted (digits); same as the stated pattern.

## `pp_constexpr_name_here`

- hash: a7b6cb72d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Looks past blanks in the file for '=' (not '==') or '[' to decide the macro name is a declarator.

**Needs.**
1. only when the name was read from the file
2. no comment/line continuation between name and '='

**Checked by.**
1. 8601
2. NOTHING: comments and backslash-newline are not skipped, so `constexpr int X /*c*/ = 1` where X is a macro is read as type; the answer then is 'no' (the expansion is used)

**Tried.**  out/y1.c (opus verify): `#define LIM 5` then `constexpr int LIM = 5;`: same, 4 of 5 lines.

**Open.**  A comment before '=' makes a redefinition of a constexpr macro take its value: untested, would be diagnosed anyway.

## `yasc_source_line`

- hash: ffb9f89615
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the text of one line of the current file.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  out/y1.c (opus verify): same, 2 of 2 lines.

**Open.**  nothing

## `yasc_source_lines`

- hash: aad8c2f5f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads N lines of the current file; 0 if nothing read.

**Needs.**
1. n>0, line>=1 supplied by callers

**Checked by.**
callers clamp (module.c 1666, 2250)

**Tried.**  out/y3.c (opus verify): `constexpr char Q[] = P "cd";` joins a constexpr string: same, 4 of 5 lines.

**Open.**  The comment says 'main file' but uses `file` (the current one, maybe an include): not checked.

## `yasc_const_define`

- hash: 897a1ded7c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Forwards to yasc_const_define_c with the same spelling twice.

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  Not run: no caller in the tree (only the tcc.h prototype; grep), so no program can reach it.

**Open.**  unreachable: no caller in source/ (rework 2026-12-10, claude-opus-5-5: `grep -rn 'yasc_const_define *('` finds only the definition tccpp.c:8623 and the tcc.h:4591 prototype; the callers use yasc_const_define_c / yasc_const_define_body directly); dead code.

## `pp_header_name`

- hash: 23f5571b9e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reads the header name of #include/#embed/__has_include/__has_embed into name (truncated to size-1) and returns its delimiter.

**Needs.**
1. name is NUL-terminated and fits size
2. computed form: tokens concatenated until a quoted/angle form; ends at linefeed with an error
3. parse_flags restored on every exit

**Checked by.**
1. pstrncpy/pstrcat bound by size (3682, 3702); silently truncates a longer name
2. 3697-3701 strlen test and TOK_LINEFEED error
3. 3707 restores on normal exit; tcc_error longjmps out, the caller's flags are reset by the error path

**Tried.**  e2.c/e3.c (opus verification) ran 20 of 21 lines (direct, computed `#include HDR`, __has_include, __has_embed forms), same at all levels. Direct and computed forms read by reading; nothing run for truncation beyond 1023 chars (it opens a different, shorter file name rather than corrupting memory).

**Open.**  Truncation is silent; tokens after the first complete quoted token in the computed loop are not joined.

## `pp_note_main_include`

- hash: 154956a186
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Records the include as <name> or the realpath of the found file for importers.

**Needs.**
1. note allocation holds the name
2. path is the file actually opened

**Checked by.**
1. strlen+3 for "<", name, ">", NUL (3720)
2. callers pass buf after tcc_open succeeded or the cache hit

**Tried.**  e2.c/e3.c (C, -ccompat) did not run it. Rework 2026-12-10: y1.c (`#pragma yasc` program, stated output, includes <stdio.h>, <stdlib.h>, <stdio.h> again at the main file's top level: parse_include note_main, the cached-include path 3820 and the open path 3827) 8/12 lines, same at every level; the "h" branch 3725-3728 (realpath of a quoted include) did not run.

**Open.**  The quoted-include branch (3725-3728) is not reachable under the judge: `#include "..."` is refused (review_pipeline.py:59 FORBIDDEN). What importers do with the notes (module.c) was not run.

## `pp_in_yasc_dir`

- hash: b19102b653
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when BF, or the header it is next to, came from an -iyasc directory.

**Needs.**
1. include_next_index 1 means 'next to the previous file'
2. index i-2 is a valid include_paths slot

**Checked by.**
1. loop at 3741
2. bounds test 3743

**Tried.**  none; needs an -iyasc include directory, which the judge does not pass.

**Open.**  unreachable: its only caller parse_include (tccpp.c:3845) tests s1->nb_yasc_include_paths first, which only -iyasc sets (libtcc.c:2926, option at 4856); the judge passes no -iyasc and `// flags:` refuses it (review_pipeline.py FLAG_OK accepts only -g, -f..., -D/-U, -W).

## `embed_param_slot`

- hash: fe2ec9c57c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a #embed parameter name (also __name__) to its token slot and sets *is_limit for limit.

**Needs.**
1. bare fits 32 bytes
2. only exact names match

**Checked by.**
1. len - 4 < sizeof bare (3891)
2. strcmp chain

**Tried.**  e3.c (`__has_embed(__FILE__ limit(0))`, `__limit__(3)`): 11 of 14 lines, same.

**Open.**  none

## `embed_params_free`

- hash: 75cc7817e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the three optional token strings.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  ran in e3.c (5 of 8 lines).

**Open.**  nothing

## `embed_open`

- hash: 18603a32c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Opens an embed file like #include searches: absolute, beside the includer, then -I and system dirs; returns fd or -1.

**Needs.**
1. path holds dir + name within size
2. include/system index k in range
3. true_filename dir prefix fits path

**Checked by.**
1. pstrcpy/pstrcat bounded by size (4021-4028)
2. 4019-4025
3. NOTHING: pstrncpy(path, p, basename-p) at 4015 is not bounded by size

**Tried.**  e3.c ran 22 of 25 lines (beside-file and missing-file searches), same. 3: path is 1024 and the includer's directory part is longer only for paths over 1023 bytes; not run (paths that long are not creatable in the judge dir).

**Open.**  Overflow only for a >1023-byte includer directory; not exercised. `delim` '<' skips the beside-file step as intended.

## `embed_add_tokens`

- hash: 025367a6dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Appends a token string's words to str when present.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing: only reached from parse_embed, and the judge rejects `#embed` ("forbidden: #embed").

**Open.**  unreachable: only caller parse_embed (tccpp.c:4076, 4084), reached only from the `#embed` directive (tccpp.c:5333), which the judge refuses by design (review_pipeline.py:59 FORBIDDEN `#\s*embed`, checked at 566).

## `parse_embed`

- hash: 993902e0a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: reports

**Says.**  Expands #embed into a comma-separated TOK_CINT list with prefix/suffix/if_empty, honouring limit.

**Needs.**
1. limit <0 means unbounded, 0 none
2. read size is positive and <= buf
3. prefix only before the first element, suffix only if count>0
4. file found

**Checked by.**
1. 4058-4062
2. 4062
3. 4075, 4084
4. 4052

**Tried.**  Not run: the judge rejects `#embed` ("forbidden: #embed", tried by the verifier). Reading only; the reading loop is simple and the bounds are by construction.

**Open.**  unreachable: its only caller is the `#embed` directive (tccpp.c:5333), refused by the judge by design (review_pipeline.py:59 FORBIDDEN `#\s*embed`). Read error closes fd but leaks ep/str on the error longjmp; harmless on the aborting error path.

## `has_embed`

- hash: 81513118c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 0 (not found or unsupported parameter), 1 (non-empty) or 2 (empty) for __has_embed.

**Needs.**
1. found file returns 0 only if absent
2. limit(0) is empty
3. an unreadable file (e.g. a directory) is not 'empty'

**Checked by.**
1. 4105
2. 4107
3. NOTHING: read error n<0 gives 2 at 4109

**Tried.**  e3.c: limit(0) -> 2, non-empty -> 1, missing -> 0, 11 of 12 lines, same. 3: judged it too exotic (a directory as embed name); not run.

**Open.**  A directory name returns 2 instead of 0; not tried with the judge.

## `pp_assertion_value`

- hash: 9c036519e8
- status: draft
- report: pp-assertion-treated-as-macro.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps `#kind(value)` to 0/1, only cpu, machine, system known.

**Needs.**
1. the kind is a known assertion kind
2. value tests the assertion, not a macro

**Checked by.**
1. 4150
2. NOTHING (see pp_assertion_macro_defined)

**Tried.**  a3.c (o0, pp-assertion-treated-as-macro.md), a1.c, a2.c (verdict `error`: the macro-expanded answer is rejected, same report).

**Open.**  none

## `pp_parse_assertion`

- hash: 4d7cfb0881
- status: draft
- report: pp-assertion-treated-as-macro.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses `#kind(value)` after '#' in an #if expression into a TOK_CINT 0/1.

**Needs.**
1. kind and value are read without macro substitution
2. syntax errors diagnosed

**Checked by.**
1. NOTHING: next() at 4160, 4165, 4169, 4174 expands macros
2. 4162-4176

**Tried.**  a1.c/a2.c: `#define foo 1` / `#define arm 1` makes the assertion an error (`identifier in preprocessor assertion expected`).

**Open.**  Assertion `#` as the unary token inside #if with a macro token for the kind was not probed.

## `pp_next_nosubst`

- hash: 45dce60efe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads the next token without expansion, from the macro stream if one is active.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  ran in e2.c/e3.c (4 of 5 lines).

**Open.**  nothing

## `tcc_builtin_supported`

- hash: 997416e413
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Looks up a builtin's name in the supported list.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  e2.c (__has_builtin): 6 of 6 lines.

**Open.**  nothing

## `pp_error`

- hash: 8c48fff1b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Builds the 'bad preprocessor expression' message by appending the rest of the line's tokens.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  Rework 2026-12-10: d1.c (`// diag: -Wall`, `#if 1 + (2 *` with `// expect-error: bad preprocessor expression`) 6/6 lines, same at -O0..-Os (called from error1, libtcc.c:1923).

**Open.**  nothing

## `search_cached_include`

- hash: 35f7c56df2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the include-cache entry for FILENAME (exact path, or for a #pragma once entry the same file under a different spelling) and, with ADD, creates an empty one.

**Needs.**  1. the hash uses only the basename, so equal paths and the once-aliases (equal basename) land in one bucket
2. the allocation holds filename plus its NUL (struct has filename[1])
3. the new entry is linked at the bucket head and its 1-based index stored
4. a non-once entry with a different spelling is never matched

**Checked by.**  1. 4482-4493 hash the basename; 4503 requires equal basename for the alias path
2. 4510 sizeof(CachedInclude)+strlen (struct's filename[1] covers the NUL; checked from tccpp use only)
3. 4513-4516
4. 4503 `e->once` guard

**Tried.**  nothing needed: no NOTHING entries. Verification (2026-12-09): the added p1.c runs it (24 of 25 lines of search_cached_include ran; not: 4504), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  The alias test is only as strong as normalized_PATHCMP (not in this group). Not run under the judge: it needs an include of one file by two spellings, a semantics question rather than a miscompile.

## `pragma_diagnostic`

- hash: 52cfbc97b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `push|pop|ignored|warning|error "-Wname"` after `diagnostic` and hands the action, option, file and line to tcc_pragma_diagnostic.

**Needs.**  1. in a _Pragma buffer the place is the enclosing real file
2. the action word is valid, else warning only
3. the option is a string token for actions that take one
4. f is non-NULL

**Checked by.**  1. 4531-4532 walks back while name starts with ':' and has prev
2. 4538-4542
3. 4546-4550
4. 4531 tests f for the loop, but 4553 uses f->filename unconditionally; file is never NULL during a pragma

**Tried.**  no NOTHING. Verification (2026-12-09): the added p1.c runs it (17 of 21 lines of pragma_diagnostic ran; not: 4540-4541, 4548-4549), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  Only reads: tc_pragma_diagnostic's own handling not in the group. The `tok` from get_tok_str of a non-identifier (e.g. a string) is compared by strcmp: get_tok_str can return NULL for bogus ids (4595/4605) but tok here comes from next(), so valid.

## `pp_yasc_file`

- hash: 87672de837
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the current file (and the state) as yasc and defines __YASC__ once.

**Needs.**  1. file is the real file, not a :pragma: buffer
2. __YASC__ defined as 1 exactly once

**Checked by.**  1. callers: 3848 (include, real file) and the `#pragma yasc` handler (file is the real file there; a _Pragma("yasc") would mark the temporary buffer)
2. 4567 define_find test

**Tried.**  no NOTHING reachable; point 1 was only read, not run. Verification (2026-12-09): the added p2.c runs it (14 of 14 lines of pp_yasc_file ran), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  Whether _Pragma("yasc") reaches this with file = ":pragma:" buffer (then file->yasc is lost at tcc_close) was not tried.

## `pp_system_header`

- hash: 5d385035d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Marks the file holding a #pragma GCC system_header (the real file if inside a _Pragma buffer) as system from this line, unless it is the main file.

**Needs.**  1. a _Pragma buffer resolves to its enclosing file
2. the main file is excluded (warning)
3. line_num is the pragma's line

**Checked by.**  1. 4587-4588
2. 4589 compares include_stack_ptr: inside a _Pragma buffer the pushed buffer is an include_stack entry, so for the main file the stack holds one :pragma: entry and the test is false -> f (main file) is marked sys.
3. 4594 uses f->line_num of the real file

**Tried.**  Point 2 doubtful, read only: `_Pragma("GCC system_header")` in the main file. tcc_open_bf pushes on include_stack, so include_stack_ptr != include_stack; the main file would then be marked as system header silently, hiding its warnings. Not tried with the judge (warnings come from -W diag mode; time budget). Verification (2026-12-09): the added p1.c runs it (6 of 9 lines of pp_system_header ran; not: 4588, 4593-4594), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  The main-file _Pragma case: possible missing warning/false suppression; unconfirmed, no program run.

## `pp_system_header_pp`

- hash: 6e96fdbbb3
- status: draft
- report: pragma-option-e-switches-action-mid-file-no-output.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  In tcc -E, consumes `GCC system_header` (returns 1) else restores the tokens (returns 0).

**Needs.**  1. tok is the first pragma word
2. when the second word is not system_header, GCC plus the second word are put back in order

**Checked by.**  1. 4604
2. 4612 unget_tok(t) restores only t (GCC); the second word (tok after next_nomacro) is not ungot, but it is still in the stream? tok has been consumed by next_nomacro: unget_tok(t) pushes back the current tok state, so the caller sees GCC then continues reading after the second word, losing it only if next_nomacro advanced past it.

**Tried.**  read only. Verification (2026-12-09): reached only under tcc -E (output_type TCC_OUTPUT_PREPROCESS), which the judge never runs: no judged program can reach it. Rework (2026-12-10): `#pragma comment(option, "-E")` switches output_type mid-file, so the -E branch at tccpp.c:4934 runs on a compile: out/e1.c (pragma -E, then `#pragma GCC system_header`) ran lines 4603-4610 (all but 4605 and 4612, coverage build), judged o0 (no object or executable written, exit 0): new report pragma-option-e-switches-action-mid-file-no-output.md; out/e4.c ran 4605 too, judged error (same report).

**Open.**  Line 4612 (`#pragma GCC <other>` under -E: unget_tok) not run. The loss of the second word in tcc -E output (e.g. `#pragma GCC visibility push`) is not checked: no judge mode writes tcc -E output.

## `pp_yasc_mark`

- hash: a2491d08da
- status: draft
- report: pragma-option-e-switches-action-mid-file-no-output.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Queues a c_begin/c_end marker for tcc -E; silently drops it when 16 are waiting.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing (trivial) Verification (2026-12-09): reached only under tcc -E (output_type TCC_OUTPUT_PREPROCESS), which the judge never runs: no judged program can reach it. Rework (2026-12-10): out/e4.c (`#pragma comment(option, "-E")`, then `_Pragma("tcc c_begin")`) runs it from tccpp.c:8253 (lines 4629-4631 ran, coverage build), judged error: the -E switch itself is the bug, pragma-option-e-switches-action-mid-file-no-output.md. Line 8354 (a yasc unit's TOK_PACK_REPLAY marker under -E) not run.

**Open.**  Drop at 16 pending marks (pp_yasc_marks[16]): the marks are written only by pp_yasc_marks_flush in tcc -E output, which no judge mode produces (see that section), so an unbalanced output cannot be judged.

## `pp_yasc_marks_flush`

- hash: 083dbecb1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Writes the queued markers to the -E output and empties the queue.

**Needs.**  1. markers written in order
2. nmarks reset after writing

**Checked by.**  1. 4636-4641
2. 4642

**Tried.**  no NOTHING. Verification (2026-12-09): reached only under tcc -E (output_type TCC_OUTPUT_PREPROCESS), which the judge never runs: no judged program can reach it.

**Open.**  unreachable: its only callers are in tcc_preprocess's output loop (tccpp.c:9927, 9954), and tcc_preprocess runs only when output_type is TCC_OUTPUT_PREPROCESS before the parse starts (libtcc.c:2545-2550: a command-line -E); no judge mode runs tcc -E, and the `#pragma comment(option, "-E")` route switches the type only after tccgen_compile was chosen (out/e1.c, e4.c: lines 4636-4642 not run; pragma-option-e-switches-action-mid-file-no-output.md). Loss of markers at the 16 limit is in pp_yasc_mark.

## `pp_yasc_pragma`

- hash: b3599e0170
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Applies a yasc on/off marker now, records it in a saved body if one is being captured, and sets file->yasc.

**Needs.**  1. file->yasc set on the real file
2. the marker is captured once for a saved body

**Checked by.**  1. 4655-4656 sets file of whatever buffer is current: through _Pragma (8290) that is the :pragma: buffer, and the real file's yasc is not changed; s1->yasc is patched at 8298 but file->yasc of the real file stays, so after an #include returns the dialect comes back from the stale file->yasc
2. 4650

**Tried.**  NOTHING for 1 via _Pragma. Read only; no program: a difference observable by the judge needs a construct whose meaning depends on the dialect, not found in the budget. Verification (2026-12-09): the added p3.c runs it (9 of 9 lines of pp_yasc_pragma ran), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  The _Pragma("tcc c_begin") + #include in between case.

## `pp_file_lines`

- hash: c0b5a04a34
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends the text of lines FIRST..LAST of the file (re-read from disk or stdin copy) to OUT, dropping CRs; 1 if the range was complete.

**Needs.**  1. line numbers are shifted by #line's line_delta to physical lines
2. a missing file or short file gives 0
3. nothing appended beyond LAST

**Checked by.**  1. 4668-4669
2. 4677, 4695
3. 4679 loop ends once line > last

**Tried.**  no NOTHING. A first > last range appends nothing and returns 1. Verification (2026-12-09): the added p2.c runs it (19 of 28 lines of pp_file_lines ran; not: 4672-4675, 4678, 4684-4689), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  A file changed on disk after it was read would give different text: not checked. Lone '\r' line endings are counted by '\n' only, where tcc counts them as in handle_stray; not tried.

## `pp_file_line_has`

- hash: 8b9b745abf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if the physical line LINE contains `c_header` and WORD.

**Needs.**  1. line read OK
2. the cstr is NUL-terminated before strstr
3. cs freed

**Checked by.**  1. 4709 ok&&
2. 4708
3. 4710

**Tried.**  no NOTHING. Verification (2026-12-09): the added p2.c runs it (7 of 7 lines of pp_file_line_has ran), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  The test is a substring check: `c_header` and `begin` anywhere (e.g. in a comment on a different pragma line) pass.

## `pp_yasc_c_header_add`

- hash: 29ce4b803b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends one block (line, size, place) to three parallel growing arrays in the state.

**Needs.**  1. capacity grown for all three arrays together
2. place array is bytes
3. nb increments after all three writes

**Checked by.**  1. 4718-4723
2. 4723 realloc(cap) bytes, place as char array
3. 4727

**Tried.**  no NOTHING. Verification (2026-12-09): the added p2.c runs it (10 of 10 lines of pp_yasc_c_header_add ran), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  Allocation sizes are int-limited only by the cap doubling; not a concern.

## `pp_yasc_c_header`

- hash: f8d07f58f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Handles `#pragma yasc c_header begin [after|unguarded]` / `end`: records the begin line and at `end` copies the lines in between into the module header text.

**Needs.**  1. only in the main file
2. begin/end are balanced
3. begin line and end line really contain the pragma (a #line did not move them)
4. the text copied is lines begin+1..end-1
5. place is the one given at begin

**Checked by.**  1. 4745
2. 4749, 4767
3. 4775-4776 (substring test only)
4. 4788
5. 4790 (open_place saved at 4757-4762)

**Tried.**  no NOTHING. Verification (2026-12-09): the added p2.c runs it (25 of 38 lines of pp_yasc_c_header ran; not: 4743, 4746, 4750, 4754, 4760-4764, 4768, 4774, 4779-4782), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  If `end` is reached with the module header not requested the state is just cleared (4773). A pragma inside an #if 0 group is not seen: the begin is not recorded either, so consistent.

## `pp_yasc_import_inject`

- hash: 779f1e6adf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes a token string `__yasc_pragma_import "NAME" LINE ;` for the parser and sets pp_embed_pending.

**Needs.**  1. name copied before the token string is used
2. CValue str fields set
3. the string lives long enough

**Checked by.**  1. tok_str_add2 copies the bytes (memcpy at 3072)
2. 4809-4810
3. begin_macro(ts, 1) frees it at end

**Tried.**  no NOTHING. Verification (2026-12-09): the added p2.c runs it (13 of 13 lines of pp_yasc_import_inject ran), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  none

## `pp_yasc_import`

- hash: 708c11c6d6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reads a dotted module name after `#pragma yasc import`, checks yasc mode and injects the import.

**Needs.**  1. a name made of identifier tokens separated by '.'
2. nothing after the name
3. yasc defined
4. the #include line number is passed only for a direct main-file include

**Checked by.**  1. 4830, 4834
2. 4839
3. 4842
4. 4846 (include_stack_ptr == stack+1)

**Tried.**  no NOTHING. Verification (2026-12-09): the added p2.c runs it (15 of 19 lines of pp_yasc_import ran; not: 4831, 4836, 4840, 4843), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  none

## `tccpp_setfile`

- hash: 5569c93e91
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Renames the current file's reported filename to an already resolved one, keeping the old true_filename.

**Needs.**  1. true_filename not freed/lost when it aliased filename
2. pstrcpy bounded by the buffer size
3. debug info told

**Checked by.**  1. 4213-4214
2. 4215 sizeof file->filename (array)
3. 4216

**Tried.**  no NOTHING. Verification (2026-12-09): the added p1.c runs it (7 of 7 lines of tccpp_setfile ran), judged same (p1.c: includes, GCC diagnostic pragmas, #line, a GCC system_header pragma; p2.c: a #pragma yasc program, whose <stdio.h> goes through c_header/import; p3.c: #pragma tcc c_begin/c_end in yasc).

**Open.**  If true_filename already was a strdup'ed pointer, the old one is not changed: fine (it keeps the real path).

## `tccpp_setfile_replay`

- hash: b9ee0d5654
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Renames the current file to a saved name and sets its yasc dialect and system-header flag from that name.

**Needs.**  1. filename is a name saved from file->filename (already resolved).
2. `file` is non-NULL.
3. file->yasc and s1->yasc agree afterwards.

**Checked by.**  1. callers (unused.c, decl.c) pass saved names; tccpp_setfile does not prepend a directory.
2. callers open a buffer first (unused.c: tcc_open_bf).
3. lines 5224-5225 set both together.

**Tried.**  p3.c (line markers, `same`), p4.c, p5_*.c (yasc): all 6 lines ran, no difference.

**Open.**  The dialect of a name that was never marked yasc: not tried beyond decl.c's own comment.

## `tccpp_putfile`

- hash: a3e0f2367b
- status: draft
- report: pp-line-filename-directory-prepended.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the reported file name from a `#line` / `.file` string, prefixed with the real file's directory when it is not absolute.

**Needs.**  1. buf holds the result: the directory plus filename fits in 1024 bytes.
2. A relative name is verbatim for `__FILE__` (gcc).

**Checked by.**  1. 5242 pstrcat truncates, so no overflow, but a long name is silently cut.
2. NOTHING here: the directory is always prepended (known report).

**Tried.**  2: known report only; p3.c ran the path (no __FILE__ used).

**Open.**  Not re-reproduced: the reports are open.

## `pp_line_marker`

- hash: e7cad744da
- status: draft
- report: line-directive-filename-escapes-not-processed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  After a gcc line marker `# N "file" flags`, reads the flags and sets file->sys and the yasc dialect (stack of dialects over 1 / 2 flags).

**Needs.**  1. flags: 1 << digit, so `flags & 2` is flag 1 (enter) and `flags & 4` is flag 2 (return).
2. Enter/return nest; returns beyond depth 0 are ignored.
3. More than 32 nested entries: the dialect stack saturates.
4. The line feed is the token that stops the flag loop.

**Checked by.**  1. lines 5262-5264 and 5269, 5276 are consistent.
2. 5276 `pp_marker_depth > 0`.
3. 5271 and 5278: only depth < 32 is shifted in/out; a pop from depth 32 to 31 restores the entry pushed at level 31, correct.
4. loop ends on the first non-flag token.

**Tried.**  Marker lines with flags 1, 1 3, 2 3, none, 4 in p3.c, compared with clang/gcc on __LINE__: same (clang rejects 2 with an empty stack, gcc differs on it, so that case is not judged). A deeper stack of 33 entries was not tried.

**Open.**  Flag 4 on its own is read (1<<4 ignored) and does nothing. tcc_yasc_mark_file is never undone for a name later reused by a regular C file: not tried (needs -E output with yasc).

## `parse_string`

- hash: 79b57849f6
- status: draft
- report: raw-nul-truncates-string-literal.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Unescapes a string or character token into tokcstr and sets tok / tokc.

**Needs.**  1. len counts the quotes and the L prefix.
2. A copy of the body is NUL-terminated and long enough (buf[128] or heap).
3. The literal contains no raw NUL (known).
4. A narrow single char has the target char's signedness; multi-char is unsigned bytes.
5. n >= 1 for a char constant.

**Checked by.**  1. 5759-5761.
2. 5762-5765: len >= 128 goes to the heap, len+1 bytes.
3. NOTHING (known report).
4. 5794-5795, 5789.
5. 5780 reports an error (deferred).

**Tried.**  3: known report. p2.c ran strings of 125..131 bytes with escapes at the end and two joined 130-byte literals, plus `'\''`, `'\\'`, 'ab', '\0\1': same as the hosts.

**Open.**  Wide strings around 128 characters: the judge forbids <wchar.h>, so not tried. Lines 5781-5783 and 5805 (error paths, L strings) not run.

## `bn_lshift`

- hash: 8947d3046b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Shifts a BN_SIZE-word number left by `shift` bits and ORs `or_val` into the low word.

**Needs.**  1. 0 < shift < 32 (a shift of 0 makes `v >> 32` undefined).
2. or_val fits below the shift.
3. Bits shifted out of the top word are lost.

**Checked by.**  1. hexfloat_digit's callers pass 4 or 1 (5946-5948).
2. a digit value is < 16, below 2^shift for shift 4, and < 2 for binary digits (5996 rejects t >= b).
3. hexfloat_digit 5852 only calls it when used + shift <= 64.

**Tried.**  p1.c (hex floats up to 25 digits): same as the hosts, apart from the known double rounding.

**Open.**  Open: nothing.

## `bn_zero`

- hash: 8f3b77ba3f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets every word of the BN_SIZE-word number to zero.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  no program

**Open.**  nothing

## `hexfloat_digit`

- hash: 951899e736
- status: draft
- report: hex-float-literal-double-rounding.md, hex-float-exponent-overflow-wraps.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Adds one hex or binary digit to the 64-bit mantissa; a digit that no longer fits is dropped, scaling the exponent (integer part) and feeding the sticky bit.

**Needs.**  1. used = bit length of bn.
2. Leading zeros take no room; fraction zeros count in frac_bits.
3. A digit that fits is shifted in; one that does not fit is dropped, and once dropped no later digit may be added.
4. Dropped integer digits add `shift` to exp_extra; a dropped fraction digit adds nothing.
5. A nonzero dropped digit sets sticky, and the caller rounds with it (known: it does not reach the float rounding).

**Checked by.**  1. 5842-5845.
2. 5846-5851.
3. `used` never shrinks, so once used + shift > 64 it stays so.
4. 5859-5860.
5. 5861-5862; the loss afterwards is the known double-rounding report.

**Tried.**  p1.c: leading zeros after a point, 25-digit integer parts and mantissas, 0b-style digits left out because clang rejects them: only the sticky/float case differs (`0x1.0000010000000000000000001p0f` gives 3f800000 instead of 3f800001), which is the known double-rounding report.

**Open.**  Binary floats were not run (clang does not accept them).

## `yg_is_cqual`

- hash: fcaeb8d473
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for the three spellings of const, volatile and restrict, and for _Atomic.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  p4.c ran it: `const char *const volatile *const q`, same.

**Open.**  nothing

## `yg_is_word`

- hash: f54c5c3db8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for the yasc pointer words owned, view, borrows, takes, c_api and for C qualifiers.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  p4.c ran it.

**Open.**  nothing

## `yg_fill`

- hash: 39cb41a12e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  When 5 or fewer bytes of the buffer remain, reads the next buffer and keeps the remaining bytes before it (unget area) so a lookahead sees them contiguous.

**Needs.**  1. n is 0..5 and unget is large enough (unget[8]).
2. The file is read from an fd (a string buffer has no next block).
3. After the refill, buf_ptr is n bytes before buffer[0] and holds the same bytes.
4. At EOF the sentinel follows the n bytes.

**Checked by.**  1. 7142, tcc.h unget[8].
2. 7142 `fd < 0`.
3. 7145-7148.
4. handle_eob sets *buf_end = CH_EOB at len 0.

**Tried.**  p5_5.c, p5_3.c, p5_1.c: a yasc file with `, ?out int *p` placed so the `?` ends 5, 3 and 1 bytes before the 8192 boundary: output matches the stated one (lines 7144-7148 ran).

**Open.**  Not tried: a refill at the end of an included yasc file, -fstack-usage / -Wimplicit-fallthrough state that handle_eob updates, and stdin.

## `yg_at_word`

- hash: fc4b4dc149
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the source continues with WORD followed by a non-identifier character.

**Needs.**  1. The bytes WORD and one more are readable at buf_ptr (yg_fill makes 6 available for "owned").
2. The character after is not an identifier or digit character.

**Checked by.**  1. 7155: yg_fill.
2. 7157.

**Tried.**  p4.c (`out_v`, `out`, `?out` as a name) and p5_*.c: same.

**Open.**  Open: nothing.

## `next_nomacro_yasc`

- hash: 51f8d04f9d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Reads a raw token, then (in yasc) runs the pointer-word glue, repeating when the glue drops the token.

**Needs.**  1. lex_from is the buffer pointer before the raw token.
2. In a C section or file the state is idle.
3. A change of file resets the glue state.
4. `glued` means the token starts where the previous one ended in the same file.

**Checked by.**  1. 7325.
2. 7327-7330.
3. 7332-7333.
4. 7334; lex_tok_start == lex_from.

**Tried.**  p4.c: `a *out`, `b* out`, `a ?out_v`, `(a ? out : 3)`, C qualifiers; p5_*.c across a buffer refill: same as stated output.

**Open.**  Included yasc files and a C-section switch (`c_begin`) were not tried; the 7323, 7329-7330 and 7335 lines did not run (the C-section and `continue` paths).

## `next_nomacro`

- hash: 9e1ffbfa90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Picks the yasc lexer for yasc source outside -E and asm, otherwise the raw lexer.

**Needs.**  1. yg_state is idle on the raw path.

**Checked by.**  1. 7348.

**Tried.**  p4.c, p3.c: same.

**Open.**  nothing

## `macro_arg_find`

- hash: 62da12eb5e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the macro argument whose parameter token equals tok, or NULL.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  no program (ran under p2.c)

**Open.**  nothing

## `peek_file`

- hash: f32e5f471f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: deciding

**Says.**  Skips blanks and comments in the file after a function-like macro name and returns the next character (adding the spaces to ws_str).

**Needs.**  1. The next character is returned with buf_ptr pointing at it.
2. A `/` that is not a comment is put back.
3. Newlines are counted and mark BOL.
4. \r, \f, \v are skipped without being added to ws_str.

**Checked by.**  1. 7674-7675.
2. 7657.
3. 7670.
4. 7665-7668.

**Tried.**  Only the paths used by p2.c ran (11 of 26 lines); comments and newlines between a macro name and its `(` were not tried.

**Open.**  Open: lines 7649-7671 were never reached by my programs.

## `yasc_const_define_body`

- hash: 961a0e1386
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Defines the constexpr's object macro from BODY (after checking an earlier plain #define agrees), hides it in a skipped/open `constexpr if` arm, and with REPLAY appends `#define`+pragma text as a c_header block.

**Needs.**
1. body is 0-terminated and heap-owned by the macro afterwards
2. an earlier non-constexpr macro of the name has the same body, else error
3. an earlier macro is object-like (a function-like one with the same body is a different macro)
4. skip arm: str freed once, not defined; open arm: defined and queued for hiding
5. c_text is valid C for the same value

**Checked by.**
1. 8746-8748 (empty body: len 1, ensure_heap non-NULL)
2. 8751-8755
3. NOTHING (macro_is_equal compares bodies only; define_push too)
4. 8760-8765
5. caller decl.c: yasc_const_str_spelling / yasc_const_decl (not read here)

**Tried.**  3: a1.c `#define N(x) 5` then `constexpr int N = 5;`: accepted, N becomes an object macro, N prints 5 at every level; no wrong code seen, only a missing diagnostic of doubtful value. Programs a1, a3 (judged same, 13-15 of 23 lines).

**Open.**  The replay lines 8768-8779 and the error line 8755 were not reached (they need an exported constexpr / a module); the known open report yasc-constexpr-int-min-macro-is-long-long concerns the caller's spelling.

## `yasc_define_text`

- hash: 6593ba3eb3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Defines `alias NAME(P) BODY` text as a #define in a private buffer, restoring the lexer state, and marks it MACRO_CONSTEXPR.

**Needs.**
1. every piece of lexer state parse_define/next_nomacro touch is saved and restored (macro_ptr, tok, tokc, flags)
2. buffer ends in '\n', tcc_open_bf/close balanced even on error
3. v is the macro's name token

**Checked by.**
1. 8790-8811 (macro_stack is not saved: macro_ptr NULL hides the stack from next, begin_macro not used)
2. 8799-8801, 8806; on tcc_error the longjmp recovery is the caller's concern
3. 8804, 8812

**Tried.**  Alias with params and body (a2.c) ran all 24 lines, output as expected.

**Open.**  Error path inside parse_define leaves macro_ptr NULL / file open; not tried (recover.c unwinds).

## `yasc_expand_tokens`

- hash: 7f813a8c6b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns RAW fully macro-expanded in a fresh token string.

**Needs.**
1. RAW is 0-terminated
2. nested list starts empty
3. no pending function-macro args needing following tokens (an unterminated call is handled by macro_subst reading past RAW's end)

**Checked by.**
1. callers add 0 (module.c 1208)
2. 8820
3. NOTHING

**Tried.**  3: a3.c constexpr if with macro condition ran all 5 lines, same.

**Open.**  A function-like macro name at the end of RAW: macro_subst_tok would read macro_ptr from a view over RAW; not tried.

## `yasc_read_raw_parens`

- hash: 393e5f9ef4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Reads tokens up to the matching ')' without expansion into a new string; tok ends as ')'.

**Needs.**
1. parens balanced via level
2. linefeeds skipped, EOF is an error
3. tokens with values are copied with tokc

**Checked by.**
1. 8840-8843
2. 8834-8838
3. 8844

**Tried.**  a3.c nested parens `((A + (1)) == 4)`: same, 11 of 14 lines.

**Open.**  EOF error path 8836-8838 not run; string-valued tokens copied via tok_str_add2 not checked.

## `yasc_c_header_block`

- hash: 24f77ffec2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers the c_header text from AT on as a block, if any was added.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  out/v1.c (added in verification: a module unit exporting constexprs and a constexpr if, `import float as fl` with fl.FLT_* constants, @assert and an @assert alias, __INT_MAX__): same.

## `unget_tok`

- hash: 8bb3f34580
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes back the current token on a macro string and makes LAST_TOK current.

**Needs.**
1. static unget_buf reused only when empty (len 0), else heap string with alloc
2. a token with value copied with its CValue
3. EOF is not pushed

**Checked by.**
1. 8864-8865
2. 8867
3. 8866

**Tried.**  Run by every yasc program (a1-a3), nested-use branch 8865 ran in a3.c; same.

**Open.**  The static buffer's len reset in end_macro not read.

## `pp_subst_constexpr`

- hash: cab6332b98
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Replaces tok by the value of constexpr macro S, then optionally the current token after it.

**Needs.**
1. s is an object macro (macro_subst_tok on it, no args to read)
2. the current token is saved before begin_macro changes tok
3. begin_macro with alloc 1 frees the string

**Checked by.**
1. caller yasc_ns_constexpr (module.c) returns constexpr macros only
2. 8883-8884 precedes 8886
3. 8886

**Tried.**  Not reached: needs imported module `M.NAME`, which the judge programs could not set up in one file. out/v1.c (added in verification: a module unit exporting constexprs and a constexpr if, `import float as fl` with fl.FLT_* constants, @assert and an @assert alias, __INT_MAX__): same.

**Open.**  A constexpr alias macro with parameters (yasc_define_text sets MACRO_CONSTEXPR on function-like ones) returned by yasc_ns_constexpr would make macro_subst_tok read args from the stream; not tried.

## `pp_next_unexpanded`

- hash: 115690175d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Next token from the macro string being read or the file, without expansion.

**Needs.**
1. end of macro strings popped
2. LINENUM applied, pack replay refused
3. SYM_FIELD stripped

**Checked by.**
1. 8897-8901
2. 8905-8911
3. 8915

**Tried.**  Not reached by programs (the @assert operand path). out/v1.c (added in verification: a module unit exporting constexprs and a constexpr if, `import float as fl` with fl.FLT_* constants, @assert and an @assert alias, __INT_MAX__): same.

**Open.**  nothing beyond the conditions above.

## `putdef`

- hash: df411aec2e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes `#define P` plus ` 1` unless P already has a space.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

## `putdefs`

- hash: 3a4d4be3e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls putdef on each NUL-separated string until an empty one.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

## `pp_skip_predef_macros`

- hash: 634bcb9caf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Cached env probe: is TCC_SKIP_PREDEF_MACROS set.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  Not run and not reachable in this build: its only caller (tccpp.c:9425-9431) is under `#if !CONFIG_TCC_PREDEF_TABLE`, and tcc.h:595 defaults CONFIG_TCC_PREDEF_TABLE to 1 (the function is not in armv8m-tcc's symbols).

**Open.**  unreachable: compiled out of every judged build: the only caller, tcc_predefs_base (tccpp.c:9425), sits under `#if !CONFIG_TCC_PREDEF_TABLE` and tcc.h:595 sets CONFIG_TCC_PREDEF_TABLE 1 (neither armv8m-tcc nor x86_64-tcc has the symbol); even there it only reads the compiler's environment variable TCC_SKIP_PREDEF_MACROS.

## `pp_double_predef_macros`

- hash: b4fd7269fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Cached env probe: is TCC_DOUBLE_PREDEF_MACROS set.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  Not run and not reachable in this build: its only caller (tccpp.c:9425-9431) is under `#if !CONFIG_TCC_PREDEF_TABLE`, and tcc.h:595 defaults CONFIG_TCC_PREDEF_TABLE to 1 (the function is not in armv8m-tcc's symbols).

**Open.**  unreachable: compiled out of every judged build: the only caller, tcc_predefs_base (tccpp.c:9430), sits under `#if !CONFIG_TCC_PREDEF_TABLE` and tcc.h:595 sets CONFIG_TCC_PREDEF_TABLE 1 (neither armv8m-tcc nor x86_64-tcc has the symbol); even there it only reads the compiler's environment variable TCC_DOUBLE_PREDEF_MACROS.

## `predef_hash`

- hash: 0b934326df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Hashes a name of LEN bytes into the predef table.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

## `predef_entry_active`

- hash: febc61a48a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tells whether a predef entry applies under the C version and underscore options.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  out/v1.c (added in verification: a module unit exporting constexprs and a constexpr if, `import float as fl` with fl.FLT_* constants, @assert and an @assert alias, __INT_MAX__): same.

## `tcc_predef_try_materialize`

- hash: 40658323bc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Defines the predefined macros named STR when a new identifier is interned, for active entries.

**Needs.**
1. entry matches by length and bytes
2. both leading-underscore entries are visited, only the active one defined
3. ts is linked before materialising

**Checked by.**
1. 9259
2. 9261-9266
3. caller tok_alloc_new 1268

**Tried.**  Every program runs it (a1-a3, 6 of 9 lines); the materialise lines 9261-9262 not reached in them. out/v1.c (added in verification: a module unit exporting constexprs and a constexpr if, `import float as fl` with fl.FLT_* constants, @assert and an @assert alias, __INT_MAX__): same: the materialise lines 9261-9262 ran.

**Open.**  predef_materialize not in this group.

## `macro_is_equal`

- hash: e70f16aff2
- status: draft
- report: macro-redef-kind-params-not-compared.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the two replacement lists spell the same token for token (or either is NULL), else 0; a NULL list is "equal to anything".

**Needs.**
1. Both lists are compared as spellings, in order, to the 0 terminator.
2. A NULL body (empty macro) is equal only to an empty body.
3. The caller compares the macro kind and parameter list itself.
4. Float constants of different values differ.

**Checked by.**
1. 3377-3386 (loop + `!(*a || *b)` for unequal lengths); tokcstr copy at 3381 protects against get_tok_str's shared buffer.
2. parse_define stores an empty body as a 0-terminated token string (tccpp.c:4458 tok_str_ensure_heap), not NULL, so the loop's length test handles it: verifier run, `#define X` then `#define X 1` (and the reverse) warns "X redefined". The NULL case at 3374 is only the builtin startup defines (NULL str).
3. NOTHING: define_push passes only `o->d, s->d`; kind (MACRO_FUNC) and `next` chain are not compared. Program out/redef_kind.c: `o0` (no warning where gcc/clang warn). New bug macro-redef-kind-params-not-compared.md.
4. 3383 via get_tok_str: the 1.0 / 2.5 case warned (out/redef_ok.c same), so PPNUM spelling is compared.

**Tried.**  out/redef_ok.c (float spelling, differing token, identical function-like): behaves like the hosts. Point 2 checked by hand (verifier, above).

**Open.**  Tokens whose get_tok_str is a fixed text (TOK_CFLOAT "<float>" etc.) if they can occur in a stored body.

## `define_slot`

- hash: 69e9a00949
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Open-addressing hash lookup of the Sym slot of a token number; creates (and grows) on request, else NULL.

**Needs.**
1. tok is nonzero (0 marks an empty entry).
2. The table never fills (probe loop terminates).
3. Rehash keeps every entry.

**Checked by.**
1. Callers pass ident tokens >= TOK_IDENT (define_find range check 3511; define_set passes ts->tok).
2. 3419: grows at load > 1/2.
3. 3426-3428 reinserts into the new map; nb reset at 3425, recursion cannot grow again (load <= 1/4 afterwards).

**Tried.**  out/redef_ok.c ran the lookup/insert paths (27 of 29 lines); the growth path was reached by tcc's own startup defines.

**Open.**  Nothing.

## `define_set`

- hash: 4591d3510f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores s (or clears) in the token's slot and sets has_define accordingly.

**Needs.**  has_define is true exactly when the slot holds a non-NULL Sym.

**Checked by.**  3440-3443: create only when s != NULL; a NULL slot on clearing is skipped, has_define false.

**Tried.**  Ran in out/redef_ok.c.

**Open.**  Nothing.

## `pp_unit_is_yasc`

- hash: 59d565fa0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Whether the outermost buffered file (the unit's main file) is yasc.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING needed; the answer only selects error vs warning for a constexpr redefinition.

**Tried.**  out/cx_undef.c (verifier, `// diag: -Wall`, `#pragma yasc`): `#undef` of a constexpr constant gets "'constexpr' constant 'K' cannot be undefined" at -O0 and every level (judge `same`, 4 of 5 lines ran).

**Open.**  A buffer pushed for `:`-named internal text at the bottom of the chain is not examined.

## `define_push`

- hash: 0f29a675ac
- status: draft
- report: macro-redef-kind-params-not-compared.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Pushes a new macro Sym, makes it the token's definition, and warns (or errors for a yasc constexpr) when it differs from a previous one.

**Needs.**
1. The old definition is looked up before the new one is installed.
2. "Different" covers kind, parameters and body.
3. Flags (YASC, SYS) reflect the defining file.

**Checked by.**
1. 3461 before 3476.
2. Only the body: 3478 (macro_is_equal). Kind and parameters: NOTHING (out/redef_kind.c `o0`).
3. 3462-3470 (file chain skipping `:` buffers).

**Tried.**  out/redef_kind.c (object vs function-like, parameter count) -> o0, filed as macro-redef-kind-params-not-compared.md. out/redef_ok.c: identical, different body: right.

**Open.**  The constexpr error path (3480-3483) and the SYS flag were not run.

## `define_undef`

- hash: f856df1789
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears the has_define state of the symbol's token.

**Needs.**  The token's TokenSym exists or is a lazy builtin that was never a macro.

**Checked by.**  3493 range check, 3496 NULL slot.

**Tried.**  Ran (7 of 7 lines) through free_defines at end of compile.

**Open.**  After a redefinition the older Sym is still on define_stack; popping the newer one clears the macro rather than restoring the older (the callers' unwinding order, free_defines, is only run to the base at file end; not examined).

## `define_restore`

- hash: 3eb78536ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Re-installs a Sym hidden by define_undef.

**Needs.**  none beyond the types (s->v is an ident token with a materialized table_ident slot).

**Checked by.**  The Sym was defined before, so its TokenSym was materialized (define_push calls tok_ensure).

**Tried.**  out/cif.c (verifier, `#pragma yasc`, stated output): a file-scope `constexpr if (__arm__) { constexpr int K = 7; } else { constexpr int K = 9; }` hides and restores K at the group's end (module.c:1319); K reads 7 after the group (judge `same`, 3 of 3 lines ran).

**Open.**  Nothing.

## `define_find`

- hash: 68fb1d79dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  The current macro Sym of token v, or NULL.

**Needs.**  has_define implies the slot exists (3518 dereferences the result of define_slot(...,0)).

**Checked by.**  define_set keeps has_define in step with the slot (3440-3443).

**Tried.**  Ran in out/redef_ok.c, 7 of 8 lines.

**Open.**  Nothing.

## `skip_logical_line`

- hash: a937af1d11
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the pointer to the newline (or EOF) ending the logical line that starts after p, following backslash-newline splices.

**Needs.**
1. p+1 <= buf_end so len does not underflow.
2. A backslash is found only on this physical line, otherwise the line end is returned.
3. A refill at buf_end continues correctly.

**Checked by.**
1. Callers pass buf_ptr-1 (skip_to_eol), buf_ptr is within the buffer.
2. 3531 bounds memchr to nl.
3. 3538 plus handle_bs's refill at CH_EOB (not run).

**Tried.**  Ran in out/redef_ok.c via `#define` lines without extra tokens (12 of 14 lines); no program with extra tokens and a splice.

**Open.**  Lines 3538 and 3544 (buffer-end refill, EOF) not reached.

## `free_defines`

- hash: 67950ccb9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pops macros down to b, freeing bodies and un-defining them.

**Needs.**  The stack reaches b; a popped macro's token is cleared.

**Checked by.**  Loop 3551; 3556 define_undef.

**Tried.**  Ran at end of every compile.

**Open.**  Restoring an older definition under a popped redefinition (see define_undef).

## `maybe_run_test`

- hash: ba672ddcad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  For `tcc -dt -run`, defines the nth `test_*` identifier.

**Needs.**  none beyond the types (debug option only).

**Checked by.**  NOTHING needed.

**Tried.**  not reached: its only caller (tccpp.c:4238) runs for `tcc -dt -run`, a driver mode the judge does not have (it builds and runs ELF images on QEMU).

**Open.**  unreachable: a driver mode and flag the judge refuses by design. The only caller is tccpp.c:4237-4238, guarded by `s1->run_test`. run_test is set only in driver/tcc.c:580-584, when -dt (dflag & 16) is given and the output type is TCC_OUTPUT_MEMORY (-run) or TCC_OUTPUT_PREPROCESS (-E); libtcc.c:3344 clears it. The judge always builds a linked image (or -c for diag), and its `// flags:` and `// diag:` filters accept only -g, -f..., -D/-U, -W (review_pipeline.py:175, 390), so -dt cannot be passed. A `#pragma comment(option)` runs after the driver has fixed run_test and the output type. (rework 2026-12-10, claude-opus-5-5)

## `skip_to_eol`

- hash: 46148598b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Skips the rest of a directive's line, warning about extra tokens if asked.

**Needs.**  tok != TOK_LINEFEED implies buf_ptr is just past the current token and in the buffer.

**Checked by.**  3578, callers' state.

**Tried.**  Ran (6 of 7 lines) via directives in out/redef_ok.c.

**Open.**  Splice and comment interaction on the skipped part not tried.

## `inc_name_hash`

- hash: 5a353f34fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Case-folding FNV-1a hash of len bytes of a name.

**Needs.**  none beyond the types.

**Checked by.**  none needed (only used as a filter, a collision gives "may hold").

**Tried.**  Ran.

**Open.**  Nothing.

## `inc_dir_list`

- hash: 181e1514a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Cached list of name hashes of a directory's entries, built once per path pointer.

**Needs.**
1. The cache is keyed by the path pointer.
2. An unreadable directory is "unknown", not empty.
3. The list is stored after growth (realloc may move it).

**Checked by.**
1. 3620 compares pointers (path strings stay alive: not examined).
2. 3629.
3. 3644 stores the final `list`.

**Tried.**  Ran 20 of 20 lines.

**Open.**  A directory created after the first lookup stays cached.

## `inc_dir_may_hold`

- hash: 5cbc0874fd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  False only if the directory certainly has no entry matching the first path component of name.

**Needs.**  Answer "no" only when the component's hash is absent from a known listing.

**Checked by.**  3653 (empty, `.` and `..` give yes), 3656 (unknown gives yes), 3659-3662.

**Tried.**  Ran (11 of 13 lines); the includes of stdio.h resolved.

**Open.**  Symlinked or case-differing entries: the hash is case-folded, so a yes is the safe direction.

## `predef_march_has_dsp`

- hash: 12a331cf47
- status: draft
- report: predef-arm-feature-dsp-ignores-mcpu.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Returns 1 if `march` is NULL, contains a `+dsp` extension, or starts with `armv7e-m`, `armv8-m.main`, or `armv8.1-m.main`, and 0 otherwise.

**Needs.**
1. When `-march` is NULL and `-mcpu` is given, `-mcpu`'s resolved architecture must decide DSP support rather than returning 1 unconditionally.
2. When `march` is non-NULL, `+dsp` and the Mainline base profiles return 1, matching `thumb.c:thop_feats_from_march`.

**Checked by.**
1. NOTHING — already reported in `docs/bugs/predef-arm-feature-dsp-ignores-mcpu.md` (`tcc_predefs_base` passes `s1->march_str` without consulting `s1->mcpu_str`).
2. Checked at `tccpp.c:9301-9305` (mirrors `thumb.c:thop_feats_from_march`, which has no `+nodsp` extension either).

**Tried.** `out/march_dsp.c` and `out/march_nodsp.c` (`same`, 3/8 lines ran; `#pragma comment(option, "-march=...")` runs after `tcc_predefs_base`, and `DIR/judge` does not pass `-march` on the CLI).

**Open.** Nothing beyond `predef-arm-feature-dsp-ignores-mcpu.md`.

## `preprocess_start`

- hash: 8b19b112cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resets per-unit preprocessor state, sets identifier classes, and pushes the <command line> buffer with predefines, -D and -include text.

**Needs.**  1. `file` is the open main file (it dereferences file->yasc, file->filename).
2. Per-unit state is fully reset on every unit.
3. cstr freed after copy; buffer size equals cstr.size.

**Checked by.**  1. caller (tccpp: tcc_open_bf in the driver) opens the main file before the call.
2. lines 9500-9525 reset the fields; others reset in tccpp_new.
3. line 9541-9543 tcc_open_bf(initlen=cstr.size) then memcpy.

**Tried.**  Not run through the judge beyond the o0 program above, which exercised the predefine path (the program ran through this function). Verifier: out/pp1.c judged `same`, 40 of 43 lines ran.

**Open.**  Reset completeness for fields added later; multi-unit (tcc_compile twice) state not probed.

## `preprocess_end`

- hash: 1064045ee4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Unwinds macro stack, closes every open file and frees the preprocessor state after an error or at the end.

**Needs.**  1. All macro expansion levels and files are popped before tccpp_delete.
2. Calling it after normal end (nothing open) is harmless.

**Checked by.**  1. lines 9552-9557 loops.
2. both loops are guarded by their own condition.

**Tried.**  Ran as part of every judged program (normal end path); the error/setjmp path not exercised. Verifier: out/pp1.c, 10 of 11 lines ran (`same`).

**Open.**  error path with unterminated #if inside include not probed.

## `set_idnum`

- hash: 02ca7efc4c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: trivial

**Says.**  Stores an identifier-class value for char c in isidnum_table and returns the old one.

**Needs.**  none beyond the types

**Checked by.**  Callers pass c in [CH_EOF,255]: tccpp_new, preprocess_start ('$','.'); table indexed c - CH_EOF.

**Tried.**  none (trivial) Verifier: out/pp1.c (an identifier with `$`), 4 of 4 lines ran (`same`).

**Open.**  nothing

## `pp_line`

- hash: 1ce9c28624
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Emits the line marker (blank lines, #line, or # N) for -E output and updates line_ref/pp_sys.

**Needs.**  1. d >= 0 when blank lines are printed (loop ends if d<=0 anyway).
2. Output format flags consistent with the include level.

**Checked by.**  1. line 9745 `while (d > 0)`, so negative d is safe; d<8 guard at 9743.
2. 9743-9756 branches.

**Tried.**  -E output not run through the judge (judge builds code, not -E text). Verifier: unreachable for the judge: only `tcc -E` output calls it, and no judge mode or `// flags:` option runs -E.

**Open.**  unreachable: reached only from tcc -E output: tcc_preprocess (tccpp.c:9888-9956), called only at libtcc.c:2550 when output_type == TCC_OUTPUT_PREPROCESS, which only the command-line -E sets (tcc.c:545, 707); the -dD/-dM printing (pp_debug_defines tccpp.c:9800, tok_print 9724) runs inside it. No judge build runs -E (compile/link, diag -c, format, tir), `// flags:` refuses -E, and `#pragma comment(option, "-E")` in a compile does not reach tcc_preprocess (rework 2026-12-10: it warns "-E: overriding compiler action" and the compile fails on the headers). Not looked at: -E correctness of filenames needing escaping in `#line "%s"` (backslash/quote).

## `pp_need_space`

- hash: a8867b0ee5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Tells whether -E output must print a space between tokens a and b to prevent unintended pasting.

**Needs.**  1. Every pair that would lex differently when adjacent gets a space (e.g. '.' with number, '<' '<' is not covered).
2. Answer 'yes' is always safe.

**Checked by.**  1. NOTHING: only +,-,E and ident/number pairs are covered; other pastes such as '<' then '<' or '&' '&' rely on the caller's other rules.
2. by construction (extra space only changes whitespace).

**Tried.**  Not exercised: no judge mode compares -E text. Verifier: unreachable for the judge (tcc -E / macro debug printing only).

**Open.**  unreachable: reached only from tcc -E output: tcc_preprocess (tccpp.c:9888-9956), called only at libtcc.c:2550 when output_type == TCC_OUTPUT_PREPROCESS, which only the command-line -E sets (tcc.c:545, 707); the -dD/-dM printing (pp_debug_defines tccpp.c:9800, tok_print 9724) runs inside it. No judge build runs -E (compile/link, diag -c, format, tir), `// flags:` refuses -E, and `#pragma comment(option, "-E")` in a compile does not reach tcc_preprocess (rework 2026-12-10: it warns "-E: overriding compiler action" and the compile fails on the headers). Not examined: pairs like `-` `>`, `.` `.`, `<` `<=`.

## `pp_check_he0xE`

- hash: 65ed890405
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: trivial

**Says.**  Returns 'E' for a PPNUM token whose last char is e/E, else t (so a following +/- gets a space).

**Needs.**  none beyond the types

**Checked by.**  p is the NUL-terminated PPNUM text, non-empty (strchr(p,0)[-1] reads before p only if empty; a PPNUM is never empty).

**Tried.**  none (trivial) Verifier: unreachable for the judge (tcc -E output only).

**Open.**  unreachable: reached only from tcc -E output: tcc_preprocess (tccpp.c:9888-9956), called only at libtcc.c:2550 when output_type == TCC_OUTPUT_PREPROCESS, which only the command-line -E sets (tcc.c:545, 707); the -dD/-dM printing (pp_debug_defines tccpp.c:9800, tok_print 9724) runs inside it. No judge build runs -E (compile/link, diag -c, format, tir), `// flags:` refuses -E, and `#pragma comment(option, "-E")` in a compile does not reach tcc_preprocess (rework 2026-12-10: it warns "-E: overriding compiler action" and the compile fails on the headers).

## `tok_ensure`

- hash: 59a9526493
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns table_ident[v-TOK_IDENT], materialising a lazy builtin slot first.

**Needs.**
1. v >= TOK_IDENT, and v - TOK_IDENT inside table_ident (allocated)
2. a null slot with v-TOK_IDENT >= NB_BUILTIN_TOKS is never asked

**Checked by.**
1. callers pass ids obtained from tok_alloc or fixed TOK_ constants (predef_protos.c, external_global_sym); no test in the function (1346 reads before the range test)
2. 1347 only guards the builtin range; a user id whose slot is null would return NULL

**Tried.**  No program: callers use interned or fixed ids.

**Open.**  Not asked: a caller with an id from a stale TCCState.

## `tok_find`

- hash: 70823f778b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the interned TokenSym for str[0..len) or NULL; interns nothing.

**Needs.**
1. same hash as tok_alloc
2. a lazy builtin that is not materialised counts as not found (documented)

**Checked by.**
1. 1358-1361 same TOK_HASH_FUNC as tok_alloc 1375-1380
2. 1362-1364 walks hash_ident only: not materialised builtins are absent, by design

**Tried.**  Only caller (predef_protos.c 261) queues a prototype per already interned name; a miss is safe.

**Open.**  nothing

## `tok_alloc_const`

- hash: f2b72cd893
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tok_alloc of a NUL-terminated string, returning the token id.

**Needs.**
1. str non-NULL

**Checked by.**
1. callers pass literals

**Tried.**  none

**Open.**  nothing

## `next_c`

- hash: bf190ef507
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Advances buf_ptr and returns that char, refilling at the buffer end.

**Needs.**
1. buf_ptr+1 stays inside buffer+1 (EOB sentinel)
2. a refill at CH_EOB only when buf_ptr >= buf_end

**Checked by.**
1. 1716 tests both; the sentinel at buf_end (1681) stops the walk

**Tried.**  none

**Open.**  nothing

## `handle_stray_noerror`

- hash: ffff35f4d6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  After a backslash it skips `\\[\r]\n` pairs (counting lines) and returns the next char, or puts the backslash back.

**Needs.**
1. the pushed-back chars fit before buffer[0] (BufferedFile.unget[8])
2. line_num counts every spliced newline
3. a splice at the end of a buffer survives the refill

**Checked by.**
1. tcc.h:1585 unget[8]: 1740 and 1745 write at most 2 bytes before buffer
2. 1731 and newl label
3. handle_eob refills inside next_c; buf_ptr is reset to buffer

**Tried.**  No program: all three have a guard; the unget area is large enough for \\ + \r.

**Open.**  a splice split exactly at a refill together with ft_carry

## `handle_bs`

- hash: 0cc4340b06
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Wrapper: moves buf_ptr to *p-1, runs ninp, writes the position back.

**Needs.**
1. *p points into file->buffer

**Checked by.**
1. callers (comments, parse_line_comment)

**Tried.**  none

**Open.**  nothing

## `handle_stray`

- hash: 9212bb7bac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Same as handle_bs, but errors on a stray backslash unless PARSE_FLAG_ACCEPT_STRAYS.

**Needs.**
1. *p inside file->buffer

**Checked by.**
1. PEEKC macro, 1777-1779

**Tried.**  none

**Open.**  nothing

## `skip_spaces`

- hash: 6c34b3964f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Skips blanks (IS_SPC) with splices, returns the first other char.

**Needs.**
1. buf_ptr points at the char before the first to read
2. isidnum_table index ch-CH_EOF valid for ch in [-1,255]

**Checked by.**
1. 1785 steps back; ninp returns a byte or CH_EOF(-1)

**Tried.**  none

**Open.**  nothing

## `parse_line_comment`

- hash: af9d8e01e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns p at the `\n` (or EOF) that ends a `//` comment, honouring `\\\n` splices.

**Needs.**
1. a backslash is never skipped
2. the scan ends at the buffer's EOB sentinel (0)

**Checked by.**
1. 1803/1806 stop on `\n` and `\\`; the sentinel byte is not tested: CH_EOB is '\\' by definition in tcc (CH_EOB = '\\'), so 1803 stops on it and handle_bs refills

**Tried.**  none

**Open.**  the line-continued comment text is passed to fallthrough_comment_text including the splice (no mark then; harmless)

## `ft_lit`

- hash: 104958193a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Consumes literal w at *pp if at least strlen(w) bytes remain and match.

**Needs.**
1. e >= *pp

**Checked by.**
1. 1915 length test before memcmp

**Tried.**  none

**Open.**  nothing

## `ft_tail`

- hash: 68b0e96087
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if only [ \t.!] precede the end or a `-`.

**Needs.**
1. q <= e

**Checked by.**
1. 1923 bounds

**Tried.**  none

**Open.**  nothing

## `fallthrough_comment_text`

- hash: 82180353dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Returns 1 when the comment text is one of gcc's =3 fall-through comments (case variants, `-fallthrough`, `@fallthrough@`, `lint -fallthrough`).

**Needs.**
1. p <= e after trimming
2. every alternative of gcc's three regexes is accepted, nothing more
3. the text may begin or end anywhere in a comment (multi-line)

**Checked by.**
1. 1941-1944 trim, 1958 leading [ \t.!]; ft_lit bounds each probe
2. prefix/mid/end tables 1931-1940 and 1976 ft_tail
3. text is the whole comment from the caller (7019-7030), or head+tail (ft_comment_across)

**Tried.**  Variants /* fall through */ /* FALLTHRU */ /* intentional fallthrough - why */ // else fall through in ft_a/b/c sweeps: no false negative.

**Open.**  not compared with gcc's regex for every case mix (`Fall Through` etc.)

## `ft_label_after`

- hash: bc0914e7be
- status: draft
- report: ft-label-after-split-comment-at-buffer-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  From the end of a fall-through comment: skips blanks and further comments and answers 1 (case/default, with lines = newlines passed), 0 no, -1 buffer ended first.

**Needs.**
1. a comment or `/` cut by the buffer end gives -1, never 0 (so ft_pending re-scans)
2. `case`/`default` are whole words
3. lines counts every newline before the label
4. a word cut by the buffer end is saved in ft_partial (<= 6 bytes)

**Checked by.**
1. NOTHING: 1997-1998 `q + 1 >= e` returns 0, and a lone `/` at e-1 (1993/2001 need q+1<e) breaks at 2007-2008 as a non-label -> 0
2. 2020 isidnum test; 2012-2018 partial word
3. 1991-1996 counts newlines inside both kinds of comments
4. 2012: size 8 ft_partial holds e-q <= 6

**Tried.**  b1.c b2.c b3.c: o0 (false 'may fall through' at the label's switch).

**Open.**  2020 reads *q at q==e (the sentinel) when `case` ends exactly at the buffer end: `casex` across the boundary counts as case (a mark on a line with no case: harmless); the resumed scan after a cut comment starts mid-comment.

## `fallthrough_comment`

- hash: dc0aeabfc0
- status: draft
- report: ft-label-after-split-comment-at-buffer-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  If the comment text is a fall-through comment, marks the label's line or arms ft_pending.

**Needs.**
1. the mark's line = line_num + newlines before the label
2. r<0 is turned into ft_pending only for a file with fd >= 0

**Checked by.**
1. 2034-2036 lines from ft_label_after
2. NOTHING for r == 0 on a cut comment: see ft_label_after

**Tried.**  same programs

**Open.**  string inputs (fd < 0) never arm pending, correct (whole text is in the buffer)

## `ft_comment_across`

- hash: 4fbb493c10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Rebuilds the text of a comment that crossed one refill from ft_carry and the new buffer and calls fallthrough_comment.

**Needs.**
1. from/head/tail are within ft_carry and text
2. exactly one refill happened (caller 7020/7030)
3. start still addresses the old buffer

**Checked by.**
1. 2049 range test (head<0, from>carry_len, size)
2. caller ft_refills == refills+1
3. 2046 start is the old pointer: valid because the buffer is reused

**Tried.**  ft_a/b/c sweeps (about 100 boundaries): comments crossing the boundary were recognised (no false warning other than the ft_label_after cases).

**Open.**  a comment longer than 256 bytes crossing a refill (returns silently: false warning); comment crossing two refills

## `tok_name_tmp`

- hash: 4c1ebc772a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a NUL-terminated name for token V, reading a spilled name into a per-slot (v & (NAME_TMP_SLOTS-1)) cache, valid until the next call that hits the same slot.

**Needs.**  1. v is a user identifier (>= TOK_IDENT, < tok_ident) with a table_ident entry, else get_tok_str handles it.
2. The slot buffer is big enough for len+1 (realloc before the read).
3. The slot's cached tok matches v, else it is re-read.
4. The caller is done with the name before another token mapping to the same slot is asked for.

**Checked by.**  1: line 1043 (range and NULL tests).
2: lines 1048-1052.
3: line 1046 (name_tmp[k].tok != v); tok is set after the read, line 1054.
4: callers: function.c copies it with tcc_strdup at once; stack_usage.c uses it at once (not rechecked in depth).

**Tried.**  No program of its own, but every judged program runs all 11 lines, spill read included (out/wide_redef.c, out/ucn.c: same): names of a header-heavy unit are spilled and read back already, a large unit is not needed.

**Open.**  A spill offset still in the write buffer vs one already flushed to the file is not told apart by the line counts.

## `tok_name_load`

- hash: f9f9863557
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reads a spilled token name back into the names arena, relinks ts->str to it and returns it.

**Needs.**  1. ts->str has the low bit set (spilled); offset is ts->str>>1.
2. The arena bump is len+2 rounded to even: room for name, NUL and padding.
3. The padding byte is zeroed as toksym_name_copy does.

**Checked by.**  1: caller tok_name (tcc.h) tests the bit.
2: line 1061.
3: lines 1063-1064; for odd len the byte at len+1 does not exist (len+2 rounded down covers len+1 bytes... (len+2)&~1 = len+1), correct.

**Tried.**  out/wide_redef.c, out/ucn.c: same, 7/7 lines (spilled names loaded in every program).

**Open.**  as tok_name_tmp: buffer vs file read not told apart.

## `cstr_realloc`

- hash: 406185e372
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows the CString buffer to the next power of two (min 8) that holds new_size.

**Needs.**  1. new_size > 0 and the doubling does not overflow int.
2. tcc_realloc never returns NULL (it errors).

**Checked by.**  1: NOTHING (a >1 GiB string wraps the int); not reachable in a test.
2: libtcc.c: tcc_realloc.

**Tried.**  1: not testable within the judge's limits (needs 1 GiB string).

**Open.**  nothing else

## `cstr_ccat`

- hash: ecbcdb7959
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one byte to the CString, growing it when needed.

**Needs.**  1. cstr_realloc leaves size_allocated >= size.
2. ch is stored as a byte (truncated).

**Checked by.**  1: lines 1094-1095.
2: implicit conversion at line 1096.

**Tried.**  none

**Open.**  nothing

## `unicode_to_utf8`

- hash: ff30dcd7d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes the UTF-8 encoding of Uc at b and returns the end; errors for surrogates and > 0x10ffff.

**Needs.**  1. Room for 4 bytes at b.
2. Uc is a valid scalar value, else error.

**Checked by.**  1: callers use char buf[4] (cstr_u8cat).
2: lines 1106, 1110, 1112.

**Tried.**  out/ucn.c (`\u00e9`, `\u20ac`, `\U0001F600` in a narrow string): same, 8/14 lines; 1103-1109 and the error at 1113-1114 not run.

**Open.**  nothing

## `cstr_u8cat`

- hash: 6adad52979
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends the UTF-8 form of ch to the CString.

**Needs.**  1. ch converts to a valid code point (negative ints become huge uint32 and are rejected).

**Checked by.**  1: unicode_to_utf8 errors (line 1114).

**Tried.**  out/ucn.c: same, 4/4 lines.

**Open.**  nothing

## `cstr_cat`

- hash: 8f321e172f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends len bytes of str, or strlen(str)+len+1 bytes when len <= 0 (0: with NUL, -1: without).

**Needs.**  1. str is not NULL when the length is > 0.
2. cstr->size + len does not overflow int.
3. Buffer is large enough before memmove.

**Checked by.**  1: line 1135 skips the copy for len 0.
2: NOTHING (needs >1 GiB).
3: lines 1133-1134.

**Tried.**  2: not reachable within the judge.

**Open.**  nothing

## `cstr_wccat`

- hash: 003330f087
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one nwchar_t to the CString.

**Needs.**  1. Room for sizeof(nwchar_t) bytes.
2. data + size - sizeof(nwchar_t) is suitably aligned for nwchar_t.

**Checked by.**  1: lines 1145-1146.
2: NOTHING: if a narrow byte was appended before, the store is unaligned; callers (init alloc.c, parse_string) keep one kind of char in a string.

**Tried.**  out/ucn.c (L"..." with `\u`, `\x1000`, `\U0001F600`, concatenated wide literals): same, 6/7 lines (not 1146).

**Open.**  Unaligned store only matters on a host that traps on it.

## `cstr_new`

- hash: 73203450a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zero-initialises the CString.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `cstr_free`

- hash: 1bc870c0fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the buffer; the struct keeps a dangling data pointer.

**Needs.**  1. Callers reset it with cstr_new or do not use it again.

**Checked by.**  1: callers (diag_out.c state_end calls cstr_new after; stack_usage.c ends).

**Tried.**  none

**Open.**  A caller reusing without cstr_new not searched.

## `cstr_reset`

- hash: 05bbc1e82e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets size to 0 and keeps the buffer.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none

**Open.**  nothing

## `add_char`

- hash: 48a81a1e68
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends C to the CString as it would show in a diagnostic: escaped quotes, printable as is, \n, else three octal digits.

**Needs.**  1. For wide characters >= 512 the three octal digits cover only 9 bits, so two different wide chars can print the same.
2. Callers use the text only for display and for macro_is_equal.

**Checked by.**  1: NOTHING (lines 1220-1222 take only (c>>6)&7, (c>>3)&7, c&7).
2: macro_is_equal (tccpp.c) compares get_tok_str text.

**Tried.**  out/wide_redef.c (diag, wide-string macro redefinition): same, add_char did not run. out/ucn.c (a string literal stringified with `#`): same, 6/12 lines; the octal branch (1220-1222, the NOTHING above) and 1213-1216 not run.

**Open.**  Wide characters > 0x1ff through add_char's octal escape (1220-1222) not reached; why the wide-string redefinition does not reach it was not followed.

## `tok_alloc_new`

- hash: 947cc9dd2f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Allocates a new identifier TokenSym, links it into table_ident, and materialises an active predefined macro of that name.

**Needs.**  1. tok_ident is below SYM_FIRST_ANOM.
2. table_ident is large enough for index i.
3. The entry is linked before the predef materialisation so recursion finds it.
4. *pts is the tail of the right hash chain.

**Checked by.**  1: line 1234.
2: lines 1239-1254.
3: lines 1259-1268.
4: caller tok_alloc; recursion in predef_materialize may add ids to other chains, and pts is already stored (line 1264).

**Tried.**  Read the code.

**Open.**  The predef materialisation is not done for builtin ids (tok_materialize_builtin); no keyword was found in the predefine table.

## `tok_materialize_builtin`

- hash: 2c37d2bdb4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Creates the TokenSym of a builtin token id on first use and enters it into hash_ident and table_ident.

**Needs.**  1. tok is in the builtin range (callers check).
2. The keyword name is hashed the same as tok_alloc hashes it.
3. A predefined macro with a builtin's name would not be materialised here.

**Checked by.**  1: tok_ensure line 1347 and kw_lookup_materialize.
2: same TOK_HASH_FUNC loop, lines 1309-1312.
3: NOTHING.

**Tried.**  3: not checked whether tcc_predef_macros names intersect keywords; not run.

**Open.**  Intersection of tcc_predef_macros and builtin keywords.

## `kw_lookup_materialize`

- hash: 680786d559
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Looks the name up in the static keyword index and returns its materialised TokenSym or NULL.

**Needs.**  1. full_hash is the full hash, masked here with KW_HASH_SIZE.
2. Length and bytes both match.

**Checked by.**  1: caller tok_alloc passes full_hash.
2: line 1331.

**Tried.**  none

**Open.**  nothing

## `tok_reading_compile_replay`

- hash: c2cafae878
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when the innermost macro-stack entry is the function-compile replay (trivial predicate).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  (Verifier) out/p2.c: self-recursive static inline / auto-inline functions whose self-call ends the return expression: not reached (cause not established). Rework 2026-12-10: out/r1.c (fib with `fib(n - 1) + fib(n - 2)`, a self-call whose result is used afterwards, a void self-call mid-body: the one-level self-expansion of call.c:1915 from the standalone borrowed-token replay) ran 2 of 2 lines (judge: same at every level).

**Open.**  nothing

## `tok_str_borrow`

- hash: 36f5f428d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a fresh header that reads STR's first LEN tokens in place (data pointer shared, src=STR).

**Needs.**  1. LEN <= str->len (and STR's buffer, read back if spilled, stays alive while the header is replayed)
2. the header is never freed with its data (alloc >= 2 in begin_macro / end_macro)

**Checked by.**  1. callers: module.c (len=str->len), decl.c (body_len), begin_macro_kept (str->len); decl.c sets compile_ts->owner. 2. end_macro: `if (str->alloc >= 2) str->data.str = NULL`.

**Tried.**  Read callers; p1.c (pack replay of saved bodies at -O1) ran every line, no difference.

**Open.**  The 'stays until tok_str_release_spilled' lifetime of a spilled STR is not tried.

## `pp_in_c`

- hash: df5069073c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True in a C unit of a yasc-capable compile (not in the yasc dialect).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `begin_macro`

- hash: 9a41c3a6e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes STR on the macro stack, saving ptr, line, tok and a serial, and starts reading its buffer.

**Needs.**  1. STR's header has all macro-stack fields (not a short kept string)
2. alloc matches how STR's data/header is owned

**Checked by.**  1. begin_macro_kept borrows into a full header; other callers use tok_str_alloc. 2. each caller passes 0/1/2/3 by ownership.

**Tried.**  Read callers (function.c vla tokens alloc=2, module.c, decl.c).

**Open.**  Callers' alloc choice only read, not every one.

## `begin_macro_kept`

- hash: 2d5ccbfa3e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Replays a kept string through a borrowed full header that owns STR and frees both at end_macro.

**Needs.**  1. STR->len is the whole token list
2. STR not otherwise freed by the caller (decl.c sets fn->func_str = NULL first)

**Checked by.**  1. tok_str_borrow(str, str->len). 2. decl.c: fn->func_str = NULL before the call.

**Tried.**  p1.c: all 5 lines ran.

**Open.**  Nothing.

## `end_macro`

- hash: 688c9b4a5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pops the top macro entry, restoring ptr and line, and frees or resets it according to alloc.

**Needs.**  1. macro_stack is non-NULL
2. alloc 0: header is a static tokstr_buf, only reset
3. alloc >= 2: borrowed data not freed
4. alloc 3: owner freed too
5. tok/tokc are restored by the caller (save_tok is not restored here)

**Checked by.**  1. callers pair with begin_macro. 2-4. lines 2937-2952. 5. NOTHING here: callers (decl.c saved_outer_tok) restore tok.

**Tried.**  p1.c ran 16/17 lines (not 2942).

**Open.**  The xs reset line 2942 not run.

## `end_macro_to`

- hash: f118b760ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pops entries until TARGET is popped.

**Needs.**  1. TARGET is on the stack, else it pops everything
2. entries above TARGET are ok to drop silently

**Checked by.**  1. NOTHING: if TARGET is absent the loop empties the stack (line 2962). Callers decl.c:2158 and alloc.c:1348 hold a view/init_str they pushed.

**Tried.**  Read callers; did not construct a case where TARGET was already popped.

**Open.**  Whether speculative parse can pop TARGET itself is not shown.

## `tok_str_add_tok`

- hash: ad6c2a0e0c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends the current token, preceded by a TOK_LINENUM when the line changed.

**Needs.**  1. file is non-NULL
2. tokc matches tok

**Checked by.**  1. callers during preprocessing. 2. next().

**Tried.**  p1.c ran 7/7.

**Open.**  Nothing.

## `tok_str_add2_spc`

- hash: a9d3a0ed6f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a token, inserting a pending space token first if need_spc==3.

**Needs.**  1. capacity computed as in tok_str_add2 (s->allocated_len > 0 else small)
2. a non-value token needs 2 words, handled by the fast path
3. the space goes before a value token via tok_str_add

**Checked by.**  1. line 3154. 2. line 3157. 3. line 3167.

**Tried.**  p1.c ran 16/16.

**Open.**  Spilled string (allocated_len < 0) not tried; not appended to in practice.

## `pp_apply_pack_replay`

- hash: e011b2a76b
- status: draft
- report: tccpp-pack-capture-leaks-after-pop.md, pack-state-leak-through-pragma-restart.md, pragma-pack-push-in-saved-body-not-deferred.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Applies one deferred pack/yasc/fp_contract/error action from a TOK_PACK_REPLAY code to the live state.

**Needs.**  1. pack stack bounds on push/dup/pop
2. code format (kind<<16)|value, kinds known
3. the action is applied exactly once, in source order

**Checked by.**  1. lines 3268, 3273, 3279. 2. switch (unknown kind ignored). 3. NOTHING here: open reports cover captured-vs-immediate application.

**Tried.**  p1.c: nested push/pop in a replayed body ran, same.

**Open.**  Kinds SET, PUSH_DUP, YASC, FP_CONTRACT not run; value 0xffff masks.

## `pp_apply_pack_replays`

- hash: c3226cb135
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Applies every deferred pack action in [P,END), skipping error markers and file-local yasc markers.

**Needs.**  1. [P,END) lies on token boundaries
2. ERROR and bit-2 YASC markers are skipped

**Checked by.**  1. caller supplies whole tokens; tok_get advances by token size. 2. line 3305-3306.

**Tried.**  p1.c ran 7/7.

**Open.**  Nothing.

## `pp_pack_install`

- hash: 3477adeac2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Installs a snapshot {depth, stack[0..depth]} as the live pack state, or the default when NULL.

**Needs.**  1. snap[0] < PACK_STACK_SIZE
2. snap has depth+1 entries

**Checked by.**  1-2. snapshots come from pp_pack_snapshot/enter of a valid state (depth <= PACK_STACK_SIZE-1).

**Tried.**  p1.c ran 7/7 with depth 3.

**Open.**  Nothing.

## `pp_pack_snapshot`

- hash: 4a5aa4e386
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a heap copy of the pack state, or NULL for the default state.

**Needs.**  1. the live pointer is inside the stack
2. NULL means depth 0 and value 0

**Checked by.**  1. pack_stack_ptr maintained by apply/pragma code. 2. line 3334.

**Tried.**  p1.c ran 8/8.

**Open.**  Nothing.

## `pp_pack_enter`

- hash: b3764a8b99
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Saves the live pack state into SAVED and installs SNAP.

**Needs.**  1. SAVED has PACK_STACK_SIZE+1 ints
2. depth <= PACK_STACK_SIZE-1

**Checked by.**  1-2. callers' buffers; push errors at PACK_STACK_SIZE-1 (3268).

**Tried.**  p1.c ran 6/6.

**Open.**  Buffer sizes in callers not read.

## `pp_pack_leave`

- hash: 27341ff03b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Restores the pack state saved by pp_pack_enter.

**Needs.**  1. SAVED was filled by pp_pack_enter and is never NULL

**Checked by.**  1. a saved[0]/depth always exists, so pp_pack_install never takes the NULL path; callers pair enter/leave.

**Tried.**  p1.c ran 3/3.

**Open.**  An error longjmp between enter and leave skips the restore: not looked at.

## `tok_str_new`

- hash: 4d6a32731f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resets a TokenString to empty, inline-buffer state, clearing the spill, owner, src, sys and sys-range fields. Trivial.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  `alloc`, `prev`, `save_line_num`, `data` are left unset: begin_macro sets them; not checked at every reader.

## `tok_str_alloc`

- hash: c0d67925c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a tal-allocated, tok_str_new-initialised TokenString. Trivial.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  The vla callers overwrite data.str/allocated_len with a borrowed buffer; tok_str_free would then free it (their duty).

## `tok_str_free_str`

- hash: b2a82c9ad7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  tcc_free of a heap token buffer (NULL ok). Trivial.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `tok_str_free`

- hash: ba0c32a39c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Drops the string's sys-range entry and spill record, frees its heap buffer when allocated_len>0, frees the header.

**Needs.**  1. the header came from tok_str_alloc or tok_str_keep (tal_free hands foreign pointers to tcc_free)
2. allocated_len>0 means data.str is an owned heap buffer
3. a spilled string (allocated_len<0) must not free data.str

**Checked by.**  1. tccpp.c: tok_str_keep (USE_TAL off: tal_free is tcc_free, realloc keeps a malloc block)
2. the vla borrowed buffers set allocated_len=1 and go through begin_macro alloc=2, not tok_str_free (callers: function.c)
3. line 2309 tok_str_spill_forget sets allocated_len to 0 first

**Tried.**  out/spill1.c: 300+ kept bodies freed after replay, judged same.

**Open.**  A kept (16-byte) header is read only through the first three fields and data.str here; true by the layout.

## `tok_str_ensure_heap`

- hash: 0fb93ce5a2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Moves an inline buffer to the heap and returns the heap buffer, or NULL for a zero-length string.

**Needs.**  1. len==0 returns NULL only when no heap buffer is owned
2. the string is not spilled (allocated_len<0)

**Checked by.**  1. NOTHING: a len==0 string with allocated_len>0 returns NULL and the buffer stays owned by s (leaks in decl.c:235, where tok_str_new follows)
2. callers use it on strings being built

**Tried.**  1. only a leak (no wrong code): a heap buffer with len==0 needs a string that grew and was reset; not reached with a program that prints differently.

**Open.**  Whether declarator.c:557 can see len==0 with a heap buffer; leak at worst.

## `tok_str_realloc`

- hash: e5a4d02a98
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a buffer of at least new_size ints for s: the inline one, a new heap one, or the grown heap one.

**Needs.**  1. s->len ints are preserved on every transition
2. size doubles from a positive allocated_len
3. s is not spilled (allocated_len<0)

**Checked by.**  1. memcpy of s->len at 2350; tcc_realloc keeps the content
2. line 2362: allocated_len>0 there (0 handled above)
3. callers append only to strings being built

**Tried.**  out/spill1.c grows a 900-statement body through all doublings: same.

**Open.**  Doubling overflow past 2^30 ints not reachable.

## `tok_str_shrink`

- hash: 4c652a316f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reallocs a heap buffer down to len when over half of it is slack and the slack exceeds the inline size.

**Needs.**  1. s is heap (allocated_len>0 when the test passes)
2. len>0

**Checked by.**  1. allocated_len > 2*len with len>0 implies allocated_len>0
2. line 2379 exact > 0

**Tried.**  -

**Open.**  Only caller is the macro-argument result at tccpp.c:7560.

## `tok_str_fit`

- hash: e0d7b7cfe6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trims a heap buffer to exactly len.

**Needs.**  1. s is not spilled; allocated_len>0 when the test passes
2. len==0 with a heap buffer: realloc(p,0) must be safe and the result unused

**Checked by.**  1. test at 2395 needs allocated_len>len>=0, so >0
2. NOTHING: with len==0 the string becomes inline (allocated_len 0) and data.str may be NULL, harmless as len==0

**Tried.**  2. read; not reachable with a wrong output (decl.c:1103 saved bodies are never empty: they hold at least '{' '}').

**Open.**  nothing

## `tok_str_keep`

- hash: 00a882dbc6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Moves a finished TokenString out of the arena: tokens to the heap, header cut to 16 bytes (TOKSTR_KEPT_SIZE), returns the new header.

**Needs.**  1. no later reader uses a field past data.str on the kept header
2. the old pointer is dead after the call (rekey of the sys range)
3. len==0 gets a 1-int buffer

**Checked by.**  1. decl.c keep sites only spill/replay through begin_macro_kept (header of its own); tok_str_free/forget read only the first fields
2. sys_ranges_rekey line 2431
3. line 2423 n=len>0?len:1

**Tried.**  out/spill1.c: 400 kept bodies replayed and freed: same.

**Open.**  Every consumer of a kept header (begin_macro_kept, tok_str_borrow) not read.

## `spill_path_for`

- hash: 1b7e3738b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds <outfile>.<pid>.spill, or <basename>.o.<pid>.spill, or a.out.<pid>.spill.

**Needs.**  1. result fits the buffer (1024)
2. strdup'ed result is freed by the caller

**Checked by.**  1. NOTHING: snprintf truncates a long -o path; the file then opens elsewhere or fails (tok_spill_off), the output is unchanged
2. tok_spill_open/close

**Tried.**  1. truncation can only change where a temporary file is made; judge cannot pass -o.

**Open.**  Only the first branch ran under the judge.

## `tok_spill_open`

- hash: 51fc5e59ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Opens (once) the spill file, unlinks it on Unix, sets tok_spill_off on failure.

**Needs.**  1. fd>=0 means open and usable
2. failure disables spilling without error

**Checked by.**  1. line 2501 and the fd reset at 2746
2. line 2509

**Tried.**  out/spill1.c: opened and unlinked: same. The failure path (2509) was not run.

**Open.**  Path string leaks on open failure.

## `spill_flush`

- hash: 8db0d1db04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes the pending buffer to the file at spill_flushed and advances.

**Needs.**  1. on failure the buffer is kept and spill_flushed unchanged
2. a short write counts as failure

**Checked by.**  1. lines 2538-2539 return before the updates
2. line 2536 compares with spill_wlen

**Tried.**  out/spill1.c: flushes ran (8 of 12 lines).

**Open.**  A short write leaves partial bytes in the file beyond spill_flushed; overwritten later.

## `tcc_spill_active`

- hash: a9e2c6fb09
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when spilling is on and has not failed. Trivial.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `tcc_spill_append`

- hash: 6b4c5d9838
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends n bytes to the spill and returns their offset, or -1.

**Needs.**  1. the returned offset is where tcc_spill_read finds the bytes (buffer or file)
2. n>SPILL_WBUF goes straight to the file with an empty buffer
3. failure returns -1 and keeps the caller's copy

**Checked by.**  1. line 2576 and 2572 use spill_flushed+spill_wlen / spill_flushed
2. line 2560 flushes first (always true for n>WBUF)
3. lines 2561, 2570

**Tried.**  out/spill1.c: a 3600-int body (> 8192 bytes) took the direct path: same.

**Open.**  nothing

## `tcc_spill_read`

- hash: 78c5544f97
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reads n bytes at off from the write buffer or the file.

**Needs.**  1. a record is entirely in the buffer or entirely in the file
2. off was returned by tcc_spill_append

**Checked by.**  1. append never splits a record (flush before, or direct write)
2. callers (symtab.c, tccpp.c:1053)

**Tried.**  out/spill1.c: replay of 400 bodies: same.

**Open.**  Read error paths (2592, 2597) not run.

## `tok_str_spill`

- hash: 3b4f29d367
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Moves a finished kept string's buffer into the spill file (spill_pos = offset+1, allocated_len -1) unless spilling is off, the buffer is not heap, it is short, or it is already spilled.

**Needs.**
1. s is finished and never appended to (no stale xs/pointers into the buffer).
2. data.str is a heap buffer (allocated_len > 0).
3. offset fits an int.

**Checked by.**
1. decl.c: save_function_body, init spill (both call tok_str_keep first). 2. line 2606. 3. line 2610.

**Tried.**  p1-p3 (80+ spilled bodies and initializers): same.

**Open.**  nothing

## `tok_str_unspill`

- hash: 93c524e19c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Reads a spilled string back into a fresh heap buffer, makes it allocated_len == len and registers it in tok_spill_loaded.

**Needs.**
1. spill_pos is set. 2. len is the length that was spilled. 3. The loaded list can grow.

**Checked by.**
1. line 2620. 2. NOTHING beyond 'spilled strings are not appended to'; an append after unspill changes len and leaves spill_pos stale, but tok_spill_drop_loaded sees the swapped buffer and clears spill_pos. 3. lines 2627-2631.

**Tried.**  p1-p3 read bodies back many times: same.

**Open.**  A stale buf pointer that a later allocation reuses with allocated_len == len (needs len 1 after growth: not reachable for len >= 8).

## `tok_spill_drop_loaded`

- hash: bcca78c4c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the read-back copy if s still holds exactly it, else forgets the spill copy (spill_pos = 0).

**Needs.**
1. A buffer the string still owns unchanged is the same bytes as the spill file. 2. A changed buffer must not be freed.

**Checked by.**
1,2. line 2643 compares pointer and allocated_len == len.

**Tried.**  p1-p3: same.

**Open.**  Pointer equality with a dangling buf after realloc; judged unreachable.

## `tok_str_release`

- hash: e5ff1fa493
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Drops the read-back copy of s from the loaded list and frees it.

**Needs.**
1. The caller itself caused the read (reload flag) or nothing replays s. 2. No pointer into the buffer is held.

**Checked by.**
1. callers unused.c: scan (reload before access), icf.c. 2. caller duty; NOTHING in the function.

**Tried.**  p1-p3: same.

**Open.**  Callers' no-live-pointer duty not audited beyond unused.c/icf.c.

## `tok_str_release_replayed`

- hash: e05885ded7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Redirects every macro level sitting on s's final TOK_EOF to a static end token and releases the copy.

**Needs.**
1. s is loaded (allocated_len > 0), last word is TOK_EOF. 2. No level is inside s except at the final word. 3. No other pointer into the buffer remains (borrowed views' data.str are not freed by end_macro).

**Checked by.**
1. lines 2678, 2681. 2. lines 2684-2688. 3. NOTHING (borrowed TokenStrings keep a dangling data.str; end_macro does not free them).

**Tried.**  p1-p3: same; lines 2682/2685/2688 (early returns) never ran.

**Open.**  Early-return paths (a level still inside s) not reached; no program made a level stand inside a body when release_parsed ran.

## `tok_str_release_parsed`

- hash: efcd8a0a2b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Releases the copies of the deferred body and of the owners of borrowed (alloc 2) levels once the function is parsed.

**Needs.**
1. No later read of those buffers before the backend ends except the final EOF.

**Checked by.**
1. function.c comment; tok_str_release_replayed guards.

**Tried.**  p1-p3: same.

**Open.**  alloc == 3 levels (owner) are not handled here; assumed to be dropped elsewhere.

## `tok_str_release_spilled`

- hash: dee92ea492
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Drops every read-back copy when no macro level is active.

**Needs.**
1. Nothing replays a string (macro_stack empty). 2. No other holder of a buffer pointer.

**Checked by.**
1. line 2713. 2. callers decl.c file scope, emit.c after inline expansion.

**Tried.**  p1-p3: same.

**Open.**  Pointers held outside macro_stack (e.g. a local p in a scanner running across the call) not audited.

## `tok_str_spill_forget`

- hash: 130e5ef862
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Removes s from the loaded list and clears its spill state when s is freed.

**Needs.**
1. Entries for s are removed. 2. A spilled s has no buffer to free. 3. spill_pos cleared.

**Checked by.**
1. lines 2725-2727. 2. 2728-2732. 3. 2733.

**Tried.**  p1-p3: same.

**Open.**  nothing

## `tok_str_spill_close`

- hash: 739aed3c0c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Closes and removes the spill file and frees all spill state at the end of the compile.

**Needs.**
1. Fd closed, path unlinked unless already. 2. Buffers and list reset so a following compile starts clean.

**Checked by.**
1,2. lines 2739-2756.

**Tried.**  p1-p3: same (2743, the unlink branch, did not run: unlinked at open).

**Open.**  Strings still spilled after close would read a dead file; not looked at.

## `tok_str_word_count`

- hash: cf03da46bf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the number of ints a token and its value occupy in a token string.

**Needs.**
1. Must equal what tok_str_add2 writes for every valued token (same case lists, same size rules).

**Checked by.**
1. Compared case by case with tok_str_add2: lists and counts agree (strings 2+(n+3)/4 = 1+1+(n+3)/4).

**Tried.**  p3 holds CINT, CFLOAT, CDOUBLE, CLDOUBLE, CLLONG, STR, LSTR, PPNUM tokens; same. But the judge's line counts (p1-p3, y1) show only the valueless return and the string case ran here: 2783 (the 2-word return), 2789-2800 (the 3-word return), 2803 (long double) and 2811-2812 did not, so the numeric cases were not tested through this function (verification, 2026-12-10).

**Open.**  The 2- and 3-word numeric cases (2783, 2799, 2803) never ran; TOK_CLONG on 32-bit; the LONG_SIZE 8 branch not run.

## `tok_str_add_words`

- hash: 800ed84aeb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends words ints from src to s, growing it.

**Needs.**
1. src does not alias s's buffer. 2. s is not spilled: capacity is read before tok_str_buf, and an unspill would make it stale (heap overflow with len+words <= 16). 3. words > 0.

**Checked by.**
1. callers pass other strings (insert_yasc_mark copies to body). 2. NOTHING in the function; callers add only to strings being built (lead_yasc runs before spill). 3. line 2822.

**Tried.**  p1-p3: same.

**Open.**  If a caller ever appended to a kept spilled string, the capacity ordering would overflow the heap; not reachable now.

## `tok_str_insert_yasc_mark`

- hash: 8eb08afe8b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Inserts a dialect-marker pair before s's tokens from start and shifts the xs positions >= start by its size.

**Needs.**
1. s not spilled. 2. All xs positions >= start move by 2. 3. body copy is freed.

**Checked by.**
1. caller order in save_function_body and tccpp.c:7807. 2. lines 2842-2845. 3. line 2847.

**Tried.**  y1.c (verification, 2026-12-10: yasc file with a `#pragma tcc c_begin` section holding C macros with '*' and a static inline body, used from yasc code; stated output): same, 12 of 15 lines ran (not 2843-2845: no xs positions).

**Open.**  The xs shift (2842-2845) was not reached.

## `tok_str_lead_yasc`

- hash: c874f721be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Trivial wrapper: inserts a yasc mark at the start of s.

**Needs.**
none beyond the types

**Checked by.**
none beyond the types

**Tried.**  y1.c (verification): same, 3 of 3 lines ran (an inline body saved in a c_begin section of a yasc file).

**Open.**  nothing

## `tok_str_add_tokstream`

- hash: 5914b98767
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a TOK_EOF-terminated stream (without the EOF) to s.

**Needs.**
1. src is a well-formed stream (word_count steps land on TOK_EOF).

**Checked by.**
1. caller tccpp.c:7538 passes macro bodies.

**Tried.**  p3: same.

**Open.**  nothing

## `tok_str_add`

- hash: dae5078311
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one int token to s, growing it when full.

**Needs.**
1. s is not spilled (tok_str_buf is read before the capacity test, so even a spilled one is ok).

**Checked by.**
1. line 2872-2873.

**Tried.**  p1-p3: same.

**Open.**  nothing

## `token_lookup_cache_clear`

- hash: 8715e816e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zeroes the whole token lookup cache.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  long1.c, e1.c, e2.c: 3 of 3 lines ran, same (verification 2026-12-10).

**Open.**  nothing

## `token_lookup_cache_find`

- hash: 367e99b976
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the cached TokenSym for (hash,len) if its name equals STR, else NULL.

**Needs.**  1. a cache slot's ts is a live TokenSym (never freed before the cache is cleared)
2. a hit has the same bytes as STR, not only the same hash and length
3. tok_name(ts) may read the spill file back; ts->len is valid

**Checked by.**  1. tccpp.c: tccpp_new line 9608 and tccpp_delete line 9652 clear it; TokenSyms live in the arena until toksym_free_all
2. line 555 (ts->len and memcmp)
3. tok_name (tcc.h 4044)

**Tried.**  long1.c, e1.c, e2.c: 7 of 8 lines ran (not 556), same at -O0..-Os (verification 2026-12-10).

**Open.**  a second TCCState in one process shares the static cache; the clear in tccpp_new covers it, not run

## `token_lookup_cache_store`

- hash: 098ac7d400
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes ts, hash and len into the slot for HASH (direct mapped, overwrites).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  long1.c, e1.c, e2.c: 6 of 6 lines ran, same (verification 2026-12-10).

**Open.**  nothing

## `skip`

- hash: 7d8e79e5c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Errors unless the current token is C, then advances.

**Needs.**  1. the message buffer holds the token text
2. get_tok_str of C is not NULL

**Checked by.**  1. pstrcpy truncates to 40 bytes (line 592)
2. NOTHING in this function: get_tok_str returns NULL for a bogus id (lines 1595, 1605)

**Tried.**  e2.c (`return (x + 1;`): the error path 592-593 ran, `')' expected (got ";")` as expected; long1.c, e1.c ran the match path (verification 2026-12-10).

**Open.**  a NULL from get_tok_str(c) reaches pstrcpy; callers pass real token codes. Known reports on the file are not about it

## `expect`

- hash: 67c6f3087f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Always reports '<msg> expected' through tcc_error.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  e1.c (`*x` on an int): `pointer expected`, 2 of 2 lines ran (verification 2026-12-10).

**Open.**  nothing

## `tal_new`

- hash: 7ce85fa1f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Allocates a TinyAlloc and its buffer of SIZE bytes, stores it in *PAL if PAL is given.

**Needs.**  1. tcc_malloc does not return NULL

**Checked by.**  1. tcc_malloc aborts on failure

**Tried.**  nothing can run: not compiled (USE_TAL is off, line 612; the code sits in `#ifdef USE_TAL`).

**Open.**  unreachable: compiled out of every judged target: tccpp.c:612 leaves `/* #define USE_TAL */` commented out, so tccpp.c:623-627 make tal_new an empty macro and the body (tccpp.c:680, inside `#ifdef USE_TAL` up to line 864) is not built; its callers tccpp.c:833 (tal_realloc_impl) and 9597 (tccpp_new, the macro) never call it; no build in source/ or the Makefile defines USE_TAL.

## `tal_delete`

- hash: f4e7fe4be4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Frees the whole chain of TinyAllocs and their buffers.

**Needs.**  1. the chain ends in NULL
2. no pointer into a buffer is used afterwards

**Checked by.**  1. tal_new zeroes the struct
2. caller

**Tried.**  nothing can run: not compiled without USE_TAL.

**Open.**  unreachable: compiled out (USE_TAL commented out at tccpp.c:612; tccpp.c:627 makes it an empty macro); the body at tccpp.c:691 sits in `#ifdef USE_TAL`; callers tccpp.c:9689 and 9696 (inside `#ifdef USE_TAL` at 9695) get the empty macro or are not built.

## `tal_free_impl`

- hash: fdb0377f69
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Gives P back to the TinyAlloc whose buffer holds it, rewinding the bump pointer when the count reaches 0, else tcc_free.

**Needs.**  1. P was allocated from this chain or by tcc_malloc
2. nb_allocs counts live chunks

**Checked by.**  1. caller
2. NOTHING (tal_realloc and the allocator are not in this group)

**Tried.**  nothing can run: not compiled without USE_TAL.

**Open.**  unreachable: compiled out (USE_TAL commented out at tccpp.c:612); without it tal_free is `tcc_free(p)` (tccpp.c:623-624), the body at tccpp.c:732 is inside `#ifdef USE_TAL`; the name in driver/hot_functions.txt:246 is a list entry, not a caller.

## `toksym_bump`

- hash: 3cb5bb101c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns SIZE bytes from the arena: from the current chunk, from a new 8 KB chunk, or from a private chunk linked behind the current one when SIZE > 256.

**Needs.**  1. a request larger than the free tail gets a new chunk
2. a big chunk keeps the current chunk's free tail and linking
3. the retired chunk's tail is zeroed (it is spilled whole)
4. a big chunk when the arena is empty leaves p == end == NULL, so every user of p must cope with a NULL p
5. returned memory is aligned for its user (names to 2, heads to pointer size)

**Checked by.**  1. line 905
2. lines 912-921
3. lines 926-927
4. NOTHING in toksym_bump; tok_names_spill line 1009 computes toksym_names.p - chunk for the current chunk and p is NULL there
5. chunk header size and malloc alignment; sizes rounded by callers

**Tried.**  long1.c (three identifiers over 256 bytes): 22 of 22 lines ran, big chunks linked behind the current one, same at -O0..-Os; e1/e2 ran the small path (verification 2026-12-10). Read-only argument for 4.: tok_names_spill runs once, after the keywords were interned, so the first chunk is a normal one.

**Open.**  item 4: only a TU whose first name arena request is >256 bytes, with no earlier name; not reachable as far as read. A long identifier loaded back by tok_name_load after the spill into the then empty arena is also a big first chunk, but no second spill follows. Not tested

## `toksym_arena_free`

- hash: 59c858aff7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees every chunk of the arena and resets it to empty.

**Needs.**  1. the chain ends in NULL
2. nothing points into the arena afterwards

**Checked by.**  1. toksym_bump sets prev NULL on the first chunk, big or normal
2. tok_names_spill rewrites every ts->str before line 1034; toksym_free_all runs at exit

**Tried.**  long1.c, e1.c, e2.c: 7 of 7 lines ran, same (verification 2026-12-10).

**Open.**  TokenSyms whose str was an even pointer into the arena but missed by the loop (ts NULL slots only) are fine; names of tokens beyond table_ident are none

## `toksym_name_copy`

- hash: e8f128801b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies LEN bytes of STR into the name arena, NUL terminated, size rounded up to even, padding zeroed.

**Needs.**  1. the result is 2-aligned so bit 0 can tag a spilled name
2. every byte up to the rounded size is initialised (spilled whole)
3. LEN >= 0

**Checked by.**  1. size is even and the chunk base is 8-aligned
2. lines 957-959: len+1 bytes written, the padding byte for an even len
3. callers pass strlen or token lengths

**Tried.**  long1.c, e1.c, e2.c: 7 of 7 lines ran, same (verification 2026-12-10).

**Open.**  nothing

## `toksym_new`

- hash: 05ec3a5d38
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Takes a TokenSym from the heads arena, sets len and a copied name; other fields left to the caller.

**Needs.**  1. the other fields (tok, hash_next, has_define, sym_identifier) are set by the caller
2. the head is pointer-aligned

**Checked by.**  1. tok_alloc_new lines 1258-1263, tok_materialize_builtin; both set them
2. line 965 rounding

**Tried.**  long1.c, e1.c, e2.c: 5 of 5 lines ran, same (verification 2026-12-10).

**Open.**  heads memory is not zeroed: fields the callers forget would be garbage; both callers set them all

## `toksym_free_all`

- hash: c965e9adfd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees both arenas and the name_tmp slots.

**Needs.**  1. the table_ident entries are not used afterwards
2. name_tmp slots reset

**Checked by.**  1. caller at shutdown
2. lines 977-979

**Tried.**  long1.c, e1.c, e2.c: 8 of 8 lines ran, same (verification 2026-12-10).

**Open.**  the lookup cache is cleared elsewhere (line 9652); it must be cleared before any use after the free, and tccpp_delete does it

## `toksym_chunk_cmp`

- hash: d0b6264380
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Orders two chunk pointers by address.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  long1.c: 3 of 3 lines ran (more than one name chunk), same (verification 2026-12-10).

**Open.**  nothing

## `tok_names_spill`

- hash: ad46925e6f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes every arena name to the spill file, tags each ts->str as (offset<<1)|1 and frees the name chunks.

**Needs.**  1. the chunks are sorted so the binary search finds the chunk holding the name
2. used bytes of the current chunk are p - chunk data, others their size
3. every ts->str that is even points into some arena chunk
4. offsets fit in 31 bits
5. on failure nothing changed
6. later readers can load a name by its tagged offset

**Checked by.**  1. line 1006 qsort and 1023-1030 search
2. line 1009
3. NOTHING beyond the allocators: ts->str is only set by toksym_name_copy and tok_name_load; a ts below v[0] would be mapped to chunk 0
4. line 1011
5. line 1013 (but the earlier chunks were appended already: the file grows, harmless)
6. tok_name_load line 1059

**Tried.**  long1.c (names over 256 bytes, so several chunks): 27 of 30 lines ran (not 999, 1013-1014: the failure path), same at -O0..-Os (verification 2026-12-10). Read: a big first chunk (p NULL) would give a wild used at 1009; not reachable as read.

**Open.**  item 3 and the p NULL case, as in toksym_bump; a name of exactly 255-257 bytes at a chunk edge is not tested

## `tokfp_add`

- hash: e48337fda7
- status: draft
- report: tokfp-imaginary-constants-not-hashed.md, self-comparison-missed-after-real-imag-extension.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Mixes the current token (kind, and for constants the value) into the running hash `fe_tokfp_h` (FNV-like, polynomial in 0x100000001B3), keeps the previous hash in `fe_tokfp_prev` and counts tokens in `fe_tokfp_n`.

**Needs.**  1. Two tokens that differ in kind or value (any kind with `TOK_HAS_VALUE`) get different `v`.
2. The hash is polynomial: h' = h*K + v, so a span's hash is `e.h - s.h*K^n` (infix.c: tokfp_span, fe_span_paren rely on exactly this and on `'('`+1 / `')'`+1).
3. Called once per token delivered by next().

**Checked by.**  1. tccpp.c:58-74 for the integer, float, double/long double and string kinds; NOTHING for `TOK_CFLOAT_I`, `TOK_CDOUBLE_I`, `TOK_CLDOUBLE_I`, `TOK_CINT_I` (0xcd-0xd0) and `TOK_PPNUM`/`TOK_PPSTR`/`TOK_PACK_REPLAY`.
2. line 77 (`h*K + v`), matches infix.c:379-386.
3. tccpp.c:8469 and 8493 (both exits of next()); a `goto restart` skips the add, a token replayed from a macro goes through the first exit.

**Tried.**  imaginary constants: `sizeof(q[(int)__imag__(z + 2i)])` against `q[(int)__imag__(z + 1i)]` in memset gives a false -Wsizeof-pointer-memaccess (judge `o0`, out/imag6.c, imag5.c) -> tokfp-imaginary-constants-not-hashed.md. -Wtautological-compare (out/imag2-4.c) does not show it, because tcc misses the self-comparison of any operand with `__imag__`/`__real__`/`__extension__` after a binary operator: out/imag3.c (judge `o0`, line 5 not warned) and the reduction out/taut1.c (`o0`) -> self-comparison-missed-after-real-imag-extension.md (verification, 2026-12-10). gvn1.c, gvn2.c, imag4.c: `irexec` (IR interpreter after ssa:gvn), the binaries print the right values at -O0/-O1/-O2 (tcc_run): not a miscompile (see Open).

**Open.**  `TOK_PPNUM`/`TOK_PPSTR` reach next()'s second exit only after conversion, so they are probably never hashed raw (not checked). 64-bit hash collisions are accepted by design. Lines 63-64 (float) never ran. `imag4.c` at -O1: ssa:gvn makes `(int)__imag__(z+1.0i) == (int)__imag__(z+2.0i)` return 1 (the judge says `irexec`, not `hit`: not confirmed as a binary miscompile, not reported).

## `tok_macro_stack`

- hash: 3bd0aae876
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the current macro stack top.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `lex_error_stuck`

- hash: 163b2fa67e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Marks the compile fatal and reports the given lexer error.

**Needs.**  1. `error_fatal` is set before `tcc_error` so the error cannot be recovered from.

**Checked by.**  1. line 141 sets it before 142.

**Tried.**  nothing needed (no NOTHING).

**Open.**  The only callers are the two unterminated-comment errors (tccpp.c:1871, 1893); whether they stop reading at EOF is theirs.

## `tok_macro_restore`

- hash: 4704316f22
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Puts back a saved macro stack top and read pointer.

**Needs.**  1. STACK is still a live element of the macro stack (not freed) and PTR points into its buffer.

**Checked by.**  1. decl.c:1055 (save_function_body) and function.c:812 (checks `tok_macro_stack() == fr->mstack` after popping) do it; the function itself does not.

**Tried.**  nothing needed (no NOTHING).

**Open.**  Did not try to make a caller restore a stack that was freed by the dropped replays; both callers above pop only what lies above STACK.

## `sys_hash`

- hash: 75f62d5ad3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Hashes a TokenString address to an unsigned.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `sys_slot`

- hash: 6e124d8d7e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the slot of S in the open-addressed table, or the empty slot where it would go.

**Needs.**  1. `sys_tab` is not NULL and `sys_tab_mask+1` is a power of two.
2. The table has at least one empty slot (else the loop never ends).

**Checked by.**  1. callers guard with `tok_sys_ranges` (find, line 197; tok_str_free 2307; rekey 2413/2430), and sys_ranges_get allocates the table before sys_tab_put (210-215). `sys_ranges_drop` and `sys_ranges_rekey` are static and only called under that guard.
2. sys_ranges_get grows when 2*(n+1) > mask, so the load stays at most 1/2.

**Tried.**  nothing needed (no NOTHING).

**Open.**  A stale entry for a TokenString freed without tok_str_free (address reuse) was looked for in tok_str_free/tok_str_keep and 9675; none found.

## `sys_ranges_find`

- hash: 1a92d2ad19
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns S's entry, or NULL.

**Needs.**  1. `sys_tab` is valid whenever `tok_sys_ranges` is nonzero.

**Checked by.**  1. the ternary tests `tok_sys_ranges` first; sys_ranges_remove/rekey decrement it only after the table has one entry fewer, and the free at 9675 zeroes both.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `sys_tab_put`

- hash: 1e52077492
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores R in the slot of its string.

**Needs.**  1. R->s has no entry yet (else it takes the slot of the old one: no duplicate).
2. The table has room.

**Checked by.**  1. sys_ranges_get (find first), rekey (removes `from`, `to` must be new: tok_str_keep gives a fresh pointer), rehash (distinct keys).
2. as sys_slot 2.

**Tried.**  nothing needed (no NOTHING).

**Open.**  `to` of a rekey already in the table (a stale entry) would be overwritten without freeing its ranges; not constructed.

## `sys_ranges_get`

- hash: 36cb248d3b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Finds or creates S's ranges entry, growing the table first.

**Needs.**  1. After growth the load is at most 1/2 and every old entry is in the new table.
2. `tok_sys_ranges` counts the entries.
3. The new entry is zeroed (n = cap = 0, b = NULL).

**Checked by.**  1. line 210: 2*(n+1) > mask, doubling from 64; rehash 216-218 uses the new mask (set at 215) and the old array is freed after.
2. line 224 and the removal/rekey decrements/increments.
3. tcc_mallocz (libtcc.c:924).

**Tried.**  nothing needed (no NOTHING).

**Open.**  Table growth: out/sys2.c (`// diag: -Wall`, 40 saved static inline bodies using macros defined under a `# 1 "sysmac.h" 1 3` system line marker) runs all 18 lines, judge `same` (verification, 2026-12-10).

## `sys_ranges_remove`

- hash: 959bb0c764
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees a slot's entry and re-places the rest of its probe run so lookups still find them.

**Needs.**  1. Every entry that followed in the run is re-put (otherwise a later lookup stops at the hole).
2. `*slot` is non-NULL.
3. The count is decremented once.

**Checked by.**  1. lines 236-244: all slots up to the next empty one are lifted out and re-put (sys_tab_put).
2. sys_ranges_drop tests `*slot` at 250.
3. line 235.

**Tried.**  nothing needed (no NOTHING).

**Open.**  Re-put order: an entry may land in an earlier hole, never past an empty slot, so the invariant holds. Not run.

## `sys_ranges_drop`

- hash: 75b947477b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Removes S's entry if there is one.

**Needs.**  1. `sys_tab` valid (the caller tests `tok_sys_ranges`).

**Checked by.**  1. tccpp.c:2307.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `sys_ranges_rekey`

- hash: d95c0fcde9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Moves an entry from the string FROM to TO (TO is the same string after a realloc/copy).

**Needs.**  1. FROM's run is re-placed after the entry leaves (as remove).
2. TO has no entry.
3. The count is unchanged at the end.

**Checked by.**  1. lines 261-272.
2. NOTHING: tok_str_keep gives a fresh address; a stale entry on that address is not excluded.
3. lines 260 and 275.

**Tried.**  2. Looked for a free of a TokenString that bypasses tok_str_free (tccpp.c: tal_free at 2312 and 2412 only): none.

**Open.**  Whether a stale entry can exist at 9675's teardown order was not looked at.

## `sys_ranges_add`

- hash: 21c05b4e95
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a bound, doubling the array.

**Needs.**  1. `r->n <= r->cap` and `b` is NULL when `cap == 0`.
2. The bound is not below the last one (the array stays ascending).

**Checked by.**  1. line 280-284.
2. callers: tok_str_sys_save adds `to->len` (only grows; a repeat removes instead, 522) and tok_str_sys_copy copies an ascending array after `t->n = 0`.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `bounds_below`

- hash: 68197ea51a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Counts the entries of an ascending array that are below POS (binary search).

**Needs.**  1. B is ascending.
2. 0 <= N.

**Checked by.**  1. sys_ranges_add's callers keep it ascending (see there).
2. r->n.

**Tried.**  nothing needed (no NOTHING).

**Open.**  nothing

## `sys_ranges_at`

- hash: d550ddf16d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 when an odd number of toggles lie below POS, i.e. the offset is inside a system-macro range.

**Needs.**  1. The bounds are toggles in ascending order: even index starts a range, odd index ends it.
2. POS is an offset in R's own string.

**Checked by.**  1. tok_str_sys_save (522-525): a start/end at the same offset cancel.
2. pp_sys_tok passes `pos - tok_str_buf(m)` of the replay `m` whose `src` is the key.

**Tried.**  nothing needed (no NOTHING).

**Open.**  Whether `m->src` always names the string whose offsets the ranges use after tok_str_keep/copy was not looked at.

## `xs_state`

- hash: 241fce434e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the token starting at word OFF lies in an odd number of toggles (a system macro's), by counting bounds <= OFF.

**Needs.**  none beyond the types (b ascending, n its count; NULL x = all user).

**Checked by.**  none beyond the types.

**Tried.**  nothing needed.

**Open.**  nothing.

## `xs_new`

- hash: 5797d531aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns a PPSys with n == 0, from the pool or zeroed.

**Needs.**  none beyond the types.

**Checked by.**  none beyond the types.

**Tried.**  nothing needed.

**Open.**  nothing.

## `xs_free`

- hash: b80e9483a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Gives X back to the pool of 8 or frees it; NULL and xs_all are ignored.

**Needs.**
1. X is owned by the caller alone (no other TokenString/MacroArg/macro_view.xv holds it afterwards).
2. X is not a pointer into a const object other than xs_all.

**Checked by.**
1. tccpp.c: macro_subst_tok_1 (7993-7994, 8010-8013), macro_args_free (7827/7834), each frees what it took from str.xs / args[i].dx / .ex once; end_macro keeps tokstr_buf.xs.
2. line 354 (xs_all).

**Tried.**  nothing.

**Open.**  aliasing of mx/jx with args[].dx after macro_arg_subst was read, not exercised beyond p5/p6 (12-deep nesting, `##` bodies); lines 361-362 (pool full) never ran: a nest of 9 live PPSys was not reached (the 12-deep S_ID chain frees innermost first).

## `xs_mark_slow`

- hash: 49efaa0b55
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Toggles the state at word S->len: pushes S->len as a bound, or pops the last bound when it is the same position (an empty range).

**Needs.**
1. The caller calls it only when the state must change (xs_mark does), so a toggle is right.
2. Bounds stay ascending: S->len never lower than the last bound (xs_trunc, xs_copy's rewind keep it).
3. S->xs is never xs_all (const) when it writes.

**Checked by.**
1. line 387 xs_mark; every other caller goes through xs_mark.
2. NOTHING in this function; xs_trunc 409 and xs_copy 395-401 set len back only after cutting later bounds / only above `at`.
3. tccpp.c: macro_arg_subst `*out = str.xs` (a fresh PPSys), mx = &xs_all only reaches macro_subst/macro_twosharps as `in` (read only).

**Tried.**  2.: p5/p6 (about 35 uses: nested, empty args `S_ID()`, `S_EMPTY`, `, ## __VA_ARGS__`, 12-deep nest) agree with -O0 and the expected warnings at all levels. Lines 372-373 ran in p5.

**Open.**  none.

## `xs_mark`

- hash: c35ebb58a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Marks a toggle at S->len when the current parity differs from SYS.

**Needs.**
1. SYS is 0 or 1.
2. S->len is the position of the token about to be added (a pending space is added after the mark).

**Checked by.**
1. all callers pass a boolean (body_sys, name_sys, pp_arg_sys, xk & 1, xs_state).
2. tccpp.c: callers mark then tok_str_add2_spc (the space joins the new state).

**Tried.**  nothing.

**Open.**  nothing.

## `xs_copy`

- hash: 0a08018777
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Replays SRC's toggles inside the LEN words just appended at AT to S, with S's own state continued from AT.

**Needs.**
1. SRC's offsets are relative to the copied string's start and the copy kept the words (tok_str_add_tokstream copies to TOK_EOF exactly).
2. A bound == LEN is outside (the next token's); bound 0 is carried by the first xs_mark.
3. S's state at AT before the call is what the previous tokens left (continued).

**Checked by.**
1. 7536-7540: `len = str.len - at`; arg->d / arg->e are built with the same marks that build dx / ex (7957-7967, 7528-7531).
2. lines 396 and 398.
3. NOTHING in this function (xs_mark at 396 toggles to SRC's state at 0 whatever S's state is).

**Tried.**  1.: p5, p6, p7: args used twice (S_TWICE), nested, empty, a space-leading arg: same at -O0..-Os, expected warnings. 3.: the same programs.

**Open.**  xs_copy with SRC == NULL and S->xs non-NULL (line 7539 `sx || str.xs`) is covered only by user args after sys tokens (S_PAIR(v, ...)).

## `xs_trunc`

- hash: 9d02be9fd8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Drops every bound above S->len (the toggles after a cut-back).

**Needs.**
1. S->len is the new length, bounds ascending.
2. A bound == len stays (the position of the removed token): a following xs_mark at len cancels or keeps it by parity.

**Checked by.**
1. xs_mark_slow keeps bounds ascending.
2. line 409 (`>`, not `>=`).

**Tried.**  line 410 never ran: in macro_arg_subst the cut is `, ## VA` with only `##` and spaces after the comma, all of the same state, so no bound is above len. Programs p5/p6 (S_VA, S_LOG, S_VA2, empty and non-empty VA_ARGS) ran the call.

**Open.**  a `,` that is the value word of some token (TOK_CINT 44) scanned backwards at 7490 is the caller's, not this one's.

## `pp_tok_starts`

- hash: 20a09a4f80
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Start words of the last and the one-before-last parser tokens in BUF before word POS (-1 if none).

**Needs.**
1. Every token the parser does not see is skipped here: 0, ' ', TOK_LINENUM, TOK_PACK_REPLAY, TOK_EOF, TOK_LINEFEED.
2. tok_get steps over the whole token (values).

**Checked by.**
1. line 425; next() skips also TOK_EMBED_RESUME (8484), and a _Pragma operator with its operand (8458): NOTHING.
2. tok_get.

**Tried.**  1.: not run: an #embed list or _Pragma inside a system macro's expansion followed by a warning needing `both`. Not worth a program: the heuristic ('both' = last two tokens) only misclassifies a warning that gcc leaves to the operator's location anyway.

**Open.**  TOK_EMBED_RESUME and _Pragma tokens counted as parser tokens would shift `before`; unverified.

## `pp_sys_end_set`

- hash: 66f7eb1b5e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records where the file stood (file, buf_ptr, line) and which token was read after a system macro's expansion ended.

**Needs.**
1. Called at the first token read after the expansion (8395) and again after its arguments are read (8416), with the same pending flag cleared once.
2. FILE may be NULL.

**Checked by.**
1. next() 8393-8416. 2. the file ternaries.

**Tried.**  nothing.

**Open.**  nothing.

## `pp_sys_end_here`

- hash: 6e4bc56fbc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True while the file has not moved since pp_sys_end_set.

**Needs.**
1. A new expansion's tokens come from memory without reading the file, so (file, buf_ptr, line) differ only when something was read.
2. A pointer coincidence with a reloaded buffer is not possible between set and test.

**Checked by.**
1. 8416 (set again past the arguments). 2. NOTHING: a buffer refill that lands on the same address and line is not excluded.

**Tried.**  p11 (`1 << S_C40 S_RP`, `char c = S_BIG S_SEMI`): 3 of 3 lines ran, answers as the rule says, same at all levels.

**Open.**  buf_ptr equality across a buffer refill (tcc_fill_buffer resets buf_ptr to the start of the same buffer, the line number would differ only if no newline was consumed): not tried.

## `pp_sys_tok`

- hash: a1a2d87947
- status: draft
- report: sys-array-init-size-pass-loud.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Whether the token read last (and with BOTH the one before it) was spelled by a system header's macro, for a live expansion by xs and for a replay by the saved string's ranges.

**Needs.**
1. A replayed saved string is asked for its ranges: every replay of a ranged string is consulted (alloc >= 2 with src).
2. Offset arithmetic: toggle at a token's first word counts for that token (b < pos, b <= start).
3. `before` is the previous parser token (pp_tok_starts).
4. The token before an expansion's first token is the last one of the expansion that ended right before (pp_sys_end_tok/here).
5. A string with its own ranges replayed with alloc 1 (init/alloc.c:750 `begin_macro(init_str, 1)` of the string skip_or_save_block saved; the tok_str_clone copies) is consulted too.

**Checked by.**
1. 468, 472: only alloc >= 2 with m->src.
2. 473, 478, 482, 490 and sys_ranges_at / xs_state both count bounds below pos.
3. 477, 486.
4. 493.
5. NOTHING.

**Tried.**  1,2,3,4: p4-p7, p11 agree at -O0..-Os with the rules (user arg speaks, sys tokens quiet, lookahead past the expansion speaks). 5.: reported.

**Open.**  5. is a new bug: sys-array-init-size-pass-loud.md (decl_initializer_alloc replays the saved initializer of an unsized array with alloc 1; verified 2026-12-10: the deferred-static clone path is quiet, the alloc.c path is loud). Lines 483, 488-490 (cur < 0, before < 0 across expansions) ran only partly (p11).

## `tcc_sys_macro_here`

- hash: c8f74769c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  pp_sys_tok(0): is the token read last a system macro's.

**Needs.**  none beyond pp_sys_tok.

**Checked by.**  none beyond the types.

**Tried.**  nothing needed.

**Open.**  nothing.

## `tcc_sys_macro_prev`

- hash: 3e1e557419
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  pp_sys_tok(1): the token read last and the one before it both are.

**Needs.**  none beyond pp_sys_tok.

**Checked by.**  none beyond the types.

**Tried.**  nothing needed.

**Open.**  nothing.

## `tok_str_sys_save`

- hash: ed09000240
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records in TO's ranges a toggle at TO->len when the token just read changes state from SYS to the live answer; returns the new state.

**Needs.**
1. NOW is the answer for the token about to be added (called before tok_str_add_tok, with macro_stack set).
2. A touching or empty range is cancelled (r->b[n-1] == len).
3. TO has no stale ranges (a fresh string or one dropped on free) so bounds stay ascending.
4. When the same answer is 0 for a string with no ranges, nothing is allocated.

**Checked by.**
1. initializer.c:99-101 `sys || tok_macro_stack()`, then the add.
2. line 522.
3. tok_str_free drops ranges (comment 172-176); tok_str_alloc gives a fresh string.
4. line 519 (find).

**Tried.**  line 523 never ran in p5-p11 (a sys range ending exactly where the next one starts: two sys tokens separated only by an empty user expansion); p6 f9/f10/f13/f15 (S_EMPTY, S_ID()) did not reach it, the toggles are merged earlier in xs_mark_slow.

**Open.**  a string re-saved from len 0 with stale ranges (3.) was not found to be reachable.

## `tok_str_sys_copy`

- hash: 37a3fc8423
- status: draft
- report: sys-array-init-size-pass-loud.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Gives TO a copy of FROM's ranges (replacing its own).

**Needs.**
1. TO holds the same words as FROM, so offsets carry over.
2. If FROM has no ranges TO is left as it is (a fresh string has none).
3. The copy is read by the replay of TO.

**Checked by.**
1. decl.c:1902-1905, 2783-2786, inline/emit.c:347-354 (memcpy / word copy).
2. line 535: TO fresh in all three callers.
3. NOTHING for an alloc-1 replay of the clone (decl.c:1923 size pass): pp_sys_tok ignores alloc 1 (sys-array-init-size-pass-loud.md); the warnings that program shows come from init/alloc.c:750, not from the clone.

**Tried.**  q1.c (unsized static arrays of system-macro initializers, deferred at -O1 up): 7 of 8 lines ran (ranges copied), same at -O0..-Os, no false warning. sys-array-init-size-pass-loud.c (judge `o0`) is the alloc.c:750 replay, not this copy. Inline function copies (p7 g1-g3, a nested function): the judge gave no line counts for p7 (o0 verdict on the array lines), so whether the inline copies ran and agreed with -O0 is not shown.

**Open.**  the emit.c:354 and decl.c:2786 callers have no program proving them equal.

## `parse_pp_string`

- hash: ab5f38b011
- status: draft
- report: lone-cr-not-a-line-break.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Skips (str NULL) or copies (str set) a string/char/header-name body without interpreting escapes, starting at the opening quote, and returns the pointer after the closing `sep`; a raw newline ends a skipped string and is an error in a copied one.

**Needs.**
1. The closing `sep` ends the body only when not escaped (`\"`, `\\`, with `\`-newline splices removed first).
2. A `\`+newline splice anywhere (also between `\` and the escaped char, and at an I/O buffer end) is invisible and bumps `line_num` exactly once.
3. The char after an escaping `\` is taken literally; if it is a newline it must not extend the string (unterminated).
4. Raw newline: error if copying, string ends if skipping, `line_num` not skewed.
5. A lone CR is a line break (as in the hosts): it must count a line and end the string.
6. EOF inside a string is an error (not a read past the buffer).
7. `str` receives exactly the bytes between the quotes, with splices removed.

**Checked by.**
1. 2064, 2068, 2078-2090
2. 2070 (handle_bs/ninp does `line_num++` once per splice), 2086
3. NOTHING (2082-2090 add_char of a `\n` after `\\` with no check)
4. 2097-2113
5. NOTHING (2115-2127 `\r` not followed by `\n` just continues)
6. 2071-2076, 2122-2123 (CH_EOF; buffer end is the `\\` sentinel via handle_bs)
7. 2131-2132

**Tried.**
- 3: out/p3.c, out/p5.c (judged "rejected"/"same": unterminated/invalid under hosts, no evidence either way); `\\`+LF at a real end of line is not reachable in a valid program (hosts reject), so the missing check is only a rejects-invalid-accepts case.
- 2: out/p1.c (900 strings with `\\`, `\"`, splices, offsets that cross the I/O buffer boundary, in `#if 0` and copied): same; out/p4.c, out/p2.c (CRLF): same; out/p9.c: same.
- 5: out/p6.c, out/p7.c, out/p8.c: o0, tcc counts lone CR as no line (lone-cr-not-a-line-break.md). out/p10.c (added at verification): a `//` comment ended by a lone CR swallows `x = 5;` (tcc `1 5`, hosts `5 6`), o0, same report.

**Open.**  Header-name caller (line 3680, `<...>` and `"..."` in #include) was not run with a real include; 2105-2107 (error path for raw LF in copied string) is diagnostics only and was not run; coverage of 2073-2076, 2117-2126 is thin (only through p6).

## `tccpp_new`

- hash: 77c1ce23b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Resets the preprocessor's per-file state: character class table, token allocators, the ident table (builtin slots lazy/NULL), string buffers, and pushes the dummy macros for __LINE__, __FILE__, __DATE__, __TIME__, __COUNTER__, __has_builtin.

**Needs.**
1. isidnum_table has an entry for every c in [CH_EOF, 255]: 257 entries, the array is 256 - CH_EOF.
2. Bytes 128..255 are identifier characters; '$' and '.' are fixed up by the caller after this call.
3. table_ident has room for NB_BUILTIN_TOKS + 1 slots, and every builtin slot is NULL, since tcc_malloc does not zero.
4. Nothing of a previous file survives: hash_ident, token lookup cache, define_map, the toksym arenas, the include hash, the string buffers.
5. cstr_buf and tokstr_buf start with the capacity get_tok_str and the token writers assume.
6. tok_ident covers the whole builtin range, so every builtin id below tok_ident is valid and lazy.
7. The 6 dummy macros are defined, `defined()` is true for them, and they are not reported as redefined.
8. Callers run it once per file, after the previous tccpp_delete.

**Checked by.**
1. 9566 and tcc.h/tccpp.c:113 (`isidnum_table[256 - CH_EOF]`); the loop starts at CH_EOF at 9579
2. 9593-9594; preprocess_start 9526-9527 sets '$' and '.'
3. 9600-9603 (while loop) and 9607 memset of exactly NB_BUILTIN_TOKS entries
4. tccpp_delete 9645-9652 (toksym_free_all, define_map freed and zeroed, table_ident NULL, cache clear); hash_ident 9609, cached_includes_hash 9610 and the cache clear 9608 here
5. 9612-9616
6. 9623
7. 9627-9632; define_push 3471-3476 materializes the slot with tok_ensure. At startup `o` is NULL, so there is no redefinition warning.
8. libtcc.c:2527 preprocess_start; tccpp.c:9561 preprocess_end -> tccpp_delete

**Tried.**
- Hosts-judged program (out/a1.c): __LINE__, defined(__FILE__/__DATE__/__TIME__/__COUNTER__/__has_builtin), __COUNTER__ twice, `$` and UTF-8 identifiers, #undef __LINE__ — same.
- out/a2.c: #define of a builtin-slot name (__COUNTER__ redefined), UCN identifiers, __has_builtin, __has_include — same.
- 5 (buffer capacities): no program run; the capacities are constants.
- 4 (a second file in the same process): not run, since the judge compiles a single file.

**Open.**  Weak: line 9602 (the doubling loop) never ran, because TOK_IDENT_PREALLOC already exceeds NB_BUILTIN_TOKS + 1 in this build; the x86_64 build (tokens pass 1024) was not tried. Nothing else not clear. Condition 4 for define_map across several files in one process was only read, not run. out/a3.c is invalid (my own mistake: `int CAT(_,_LINE__)` is not valid C), it proves nothing.

## `yasc_glue`

- hash: 7a18ef1676
- status: draft
- report: yasc-glue-line-splice-in-peeked-word.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Rewrites yasc pointer words as the file is lexed (`*?w` → `* maybe w`, `*@(a, b)` → `* a b`, `a[?n]`, `(?out`), drops the group's `@(`, `,`, `)` (returns 1) and reports misplaced spacing.

**Needs.**
1. The state machine is reset when a token cannot continue a pointer-word sequence, at a linefeed, and on a file change.
2. "Against" (`glued`) is true exactly when no whitespace/comment stands between the two tokens, and the raw-byte peeks (`@(`, `?out`, `?owned`/`?view`) see the source as the lexer would, also at a buffer end.
3. Group parentheses are counted, only the outer `@(`, depth-1 `,` and final `)` are dropped.
4. `?` is turned into TOK_maybe only where it cannot be a ternary.
5. C qualifiers (`* const volatile`) are accepted as C writes them; a yasc word after them is refused.
6. A word never swallows an ordinary identifier / expression (`a * b`, `*p ? x : y`, `c ?x : y`).
7. The diagnostics are not given inside macro bodies (SPACES flag).

**Checked by.**
1. 7173, 7242, 7251, 7313; tccpp.c 7332-7333: next_nomacro_yasc (file change)
2. 7176 (glued && !yg_space), caller 7334 (lex_tok_start == lex_from); buffer end: yg_fill 7142-7148, called by yg_at_word and 7284. NOTHING for a line splice before the peeked byte (7285, 7152): see report
3. 7183-7191
4. 7251, 7260, 7268, 7275 (the last two peek at the word: `?owned`/`?view` glued is taken as maybe, see Open)
5. 7209-7221, 7232-7233
6. 7242-7243, 7313 (an identifier resets to IDLE)
7. 7163

**Tried.**
- 2: `?`, `@` and `?out` placed at each of the 8 last bytes of an 8192-byte buffer (out/b_out.c, b_view.c, b_grp.c): same, correct output
- 2/4: glued ternaries `c ?name : k` whose `?` ends the buffer, 16 positions, plus `__LINE__` after (out/b_tern.c): same
- 2: line splice after `*` (s1.c) works; after `@` (s2.c) and `?` (s5.c) rejected, see report
- 3/5: `*@(const, view)` and `*?view` through function-like macros and macro arguments (m1.c; the 2/3 mismatches there were my wrong expected values)
- 6: `c ?owned1 : qq`, `view_n`, `outz` identifiers with a keyword prefix (m2.c): same
- 6: `c ?view : 0` and `a * view` are refused ("a pointer's word goes against its '*'" / syntax error) (g1.c, g2.c). Not reported: `view` is a documented yasc keyword (v1.c: a local named `view` is refused with "'view' is a yasc keyword"), though a parameter and a struct field named `view` are accepted silently
- -E on `*@(const, view)` keeps the text (e1.c; rejected by the judge: no expect lines)
- s3.c (`*?\<nl>view`, o0) and s4.c (macros `PW`/`PC`, o0): tcc's output is right, the stated expect lines were wrong (f(nullptr) gives 0; 1+1+1 = 3); not a bug. s2.c/s5.c: error verdict, the report.

**Open.**  Unterminated `*@(` at EOF or across a directive linefeed (7172 resets GROUP/ARGS to IDLE); `?` at depth 2 in a group (7194 refuses `*@(borrows(a ? b : c), view)`), not tried; `prev` is not reset on a file change; -fstack-usage col_base and -Wimplicit-fallthrough carries across yg_fill's early handle_eob not looked at.

## `handle_eob`

- hash: 371a114be2
- status: draft
- report: ft-label-after-split-comment-at-buffer-end.md, ft-pending-dropped-on-blank-buffer.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Refills file->buffer when buf_ptr has reached buf_end (read, stdin copy, column base, carried tail, pending fall-through label rescan) and returns the next byte or CH_EOF.

**Needs.**
1. The refill happens only at the real end of the buffer; EOF gives an empty buffer ending in CH_EOB, and returns CH_EOF.
2. The read length fits the buffer (IO_BUF_SIZE, one byte for CH_EOB).
3. A failed read (len < 0) acts as EOF.
4. stdin content is kept whole in src_copy.
5. -fstack-usage column base: bytes of the current line before buffer[0] stay right across refills.
6. The carried tail for the comment text (ft_carry) is the true end of the old buffer.
7. A fall-through label that follows a comment the old buffer ended in is still found in the new buffer, however many buffers (blanks) lie between.
8. A `case` / `default` word cut by the buffer end is joined from ft_partial and the new bytes without overflow (w[24]).
9. The diagnostic line for the mark is the label's line.

**Checked by.**
1. 1633, 1703-1708
2. 1658 (IO_BUF_SIZE; buffer[1] extra byte for CH_EOB, tcc.h BufferedFile)
3. 1661-1662
4. 1663-1671
5. 1651-1653 (not run by me)
6. 1642-1644 (not run by me)
7. NOTHING (1699 ignores -1; known gap, see report)
8. 1690-1694 (6 + 16 + 1 <= 24)
9. 1696, 1700 (line_num at refill already counts the old newlines)

**Tried.**
7. out/ft_blank_buffer_a.c, _b.c: blank run over a whole buffer: false warning (new bug). _d.c with one boundary: clean.

**Open.**
- Lines 1639-1645, 1650-1653, 1662, 1666-1671, 1685-1697 mostly not run (stdin, -fstack-usage, partial `case` word across buffers, read error).
- `ft_label_after` with `case` / `default` exactly at buffer end (e - q == 4 / 7) takes the word as complete even if the next buffer continues it (`casex`): harmless, the mark sits on a non-label line; not tried.

## `pp_yasc_unexpanded_arg`

- hash: 10be3abfcb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Reads the operand of yasc `@assert(` up to the matching `)` without expanding macros, spells it into TEXT (one space for white space), and returns the operand's tokens macro-expanded; or, for an operand saved earlier (MARKER, "text", flag, expanded tokens), returns the saved tokens and sets *FLAG.

**Needs.**
1. Every token up to the matching `)` is read exactly once and none after it (tok ends on the `)`).
2. Brackets nest: ( [ { counted; a closing `}`/`]` at level 0 is an error; EOF/line feed is an error and parse_flags is restored.
3. parse_flags is restored on every normal exit.
4. TEXT is the source spelling: white space (also line breaks) kept as one space, adjacent word tokens never run together, strings and numbers spelled as written.
5. Tokens read from an enclosing macro (macro_ptr) are read to the end of that macro, TOK_LINENUM keeps file->line_num right, ' ' skipped.
6. The saved form (MARKER only first, "text", int flag) restores TEXT and *FLAG and returns the tokens unexpanded again.
7. The expansion of the raw tokens does not read past the end of the operand (function-like macro name last) and uses an empty nested list.
8. raw/out token strings do not leak or alias; cstr is NUL-terminated.

**Checked by.**
1. 8975/8967-8972 (the `)` is consumed by the read, never added to raw); the raw 0 at 8996 ends macro_subst.
2. 8963-8973, 8958-8962
3. 8960 and 8992 (the error path restores before tcc_error; expect() at 8970 does not, but it is fatal)
4. 8981-8989 (line change, word/word, space flag); tokens from macros carry no spaces: spelling "n>2.5" (documented in the comment 8978-8980)
5. pp_next_unexpanded 8894-8917
6. 8945-8957, 8994-8995
7. 8996 (the 0 terminator); macro_subst 8144-8148
8. 8993

**Tried.**
- out/b1.c: function-like macro name last in the operand with `;` on the next line, float constant from a macro, char/suffix literals: no swallowed token, text right.
- out/a2.c, out/c1.c: nested macros with args, `n+++n`, compound literal, strings with parens, comments and line breaks inside the operand, NDEBUG on/off: text right (c1 "same", 48 of 54 lines).
- out/c3.c: operand from a macro parameter: spaces are lost (`"b""c\n"`) as the comment says; text only (differs from C's #x, not judged a bug).
- armv8m-tcc by hand: unterminated operand and `(1]` give a clean error.

- Verifier: the judge's `o0` on a2.c, b1.c and c3.c comes only from wrong stated lines: the line numbers (L9/L14/L19, L1 stated; tcc prints the real source lines 18/22/26 and 17/23/27), `S(n,  ==)` stated with two spaces (the function keeps one, item 4), b1's `[fm]` stated for `[n == 0 || fm]`, and the documented loss of spaces in tokens from a macro (`n>2.5`, c3). a1.c's `error` ('fm' undeclared) is right: `fm` without `(` is no macro call and no `fm` object exists in a1. No defect.

**Open.**  Lines 8949, 8953 (marker followed by a non-string / non-int: not reached), 8970 (`}` at level 0), 8985 not run by the judge; the saved-body path (8945-8957) only ran through the judge's -O1/-O2 levels, never with a user token named __yasc_assert_operand. A `#pragma` inside a macro operand (TOK_PACK_REPLAY error) not tried. Weak: 48 of 54 lines ran, no condition found missing.

## `tok_alloc`

- hash: 53184ac220
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the unique TokenSym for the name (str,len): from the lookup cache, the hash chain, a lazily materialized builtin, or a new ident (which may also define a predefined macro of that name).

**Needs.**
1. The hash covers all len bytes, unsigned; a cache hit is accepted only if len and bytes equal (not only the hash).
2. The cache never returns a stale TokenSym (after tccpp_delete / new state).
3. The chain walk compares len and bytes through tok_name (also for spilled names).
4. `pts` is still the chain tail when tok_alloc_new runs (nothing between the walk and the append inserts into that chain).
5. A builtin name always yields the reserved id TOK_IDENT+ki, never a fresh id; materializing is idempotent.
6. table_ident has a slot for the new id (growth keeps the builtin range zeroed and old entries) and ids stay below SYM_FIRST_ANOM.
7. Name copy is NUL-terminated, even-sized, even-aligned (low bit of ts->str is the spill flag); very long names work.
8. A predefined macro of that name is defined exactly once, with the options in force, after the entry is linked; the recursion (body idents, parameter names) leaves tok/tokc/pp_expr/define_stack consistent.
9. len == 0 / str == NULL does no harm.

**Checked by.**
1. tccpp.c:555 (len + memcmp), 1395.
2. tccpp.c:9608 and 9652 (cache cleared in tccpp_new / tccpp_delete).
3. tccpp.c:1395.
4. tccpp.c:1440-1447: kw_lookup_materialize only touches the head of a chain on a hit, and a hit returns; a miss touches nothing. tok_alloc_new links (1264) before recursing (1268).
5. tccpp.c:1440, 1301 (idempotent).
6. tccpp.c:1234, 1239-1255, 9600-9605 (memset of the builtin range).
7. tccpp.c:955-960 (size (len+2)&~1, NUL), 907-923 (big names).
8. tccpp.c:9252-9266, 9174-9188, 9239-9241. Option-dependence of "active" (cversion, leading_underscore) is tested once, at first interning: NOTHING for an option changed later by `#pragma comment(option, ...)`.
9. tccpp.c:1377 (loop skipped), memcmp length 0, toksym_name_copy len 0.

**Tried.**
- 8: out/a1.c, a2.c, a3.c: predefined names as macro parameters, via ##, in #ifdef/#if defined, #undef, #define over a predefined name; all same.
- 6, 7: out/b1.c: 6000 locals with names of 1..100+ chars and a 5000-char identifier; same.
- 3: out/b2.c: identifiers spelled with line splices (slow lexer path calls tok_alloc), pasted names; same.
- Not tried: the option-pragma case in 8; a predefined name that is also a builtin keyword (kw path skips tcc_predef_try_materialize); MACRO_SYS decided by the file where the name is first interned.

**Open.**  Weak: the function is small and fully covered (24 of 24 lines), but the programs mostly exercise the plain paths. The second-order cases listed under Tried (option change after interning, builtin-keyword-named predefines, MACRO_SYS by first-interning file) are not reviewed. The #if 0 asm block (1408-1434) is dead.

## `parse_comment`

- hash: 05fa1d7d8d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Scans from the `*` of `/*` to the matching `*/`, updating `file->line_num` on newlines and line splices, and returns the pointer past `/`, or diagnoses an unterminated comment at EOF.

**Needs.**
1. Entry `p` points to the `*` immediately following `/` in `file`'s buffer, with `file->buf_end` sentinel `CH_EOB` (`'\\'`).
2. Every `'\n'` inside the comment (and every `\\\n` / `\\\r\n` splice) increments `file->line_num` exactly once.
3. A `/* ... */` comment spanning an I/O buffer boundary (`file->buf_end`), including `*` at `buf_end - 1` followed by `/` or `*` in the next buffer, refills via `handle_eob()` without skipping characters or falsely closing.
4. Stray `\` characters inside the comment (not followed by `\n`, `\r\n`, or `CH_EOF`) do not trigger errors or lose a subsequent `*/`.
5. Reaching `CH_EOF` inside the comment stops via `lex_error_stuck` rather than reading past `buf_end` or returning normally.

**Checked by.**
1. `tccpp.c:2188-2190` (`preprocess_skip`) and `tccpp.c:7036-7040` (`next_nomacro_raw`) only call `parse_comment(p)` when `*p == '*'`; `libtcc.c:2361` and `tccpp.c:1681` plant `CH_EOB` at `*buf_end`.
2. `tccpp.c:1862-1865`, `1872-1875`, `1894-1897` increment `file->line_num` on `'\n'`; `1869, 1889` call `handle_bs(&p)` (`1754-1761`) -> `ninp()` (`1722-1749`) which increments `file->line_num` on `\\\n` and `\\\r\n`.
3. `tccpp.c:1856-1860` sets `p = file->buf_end; c = '\\';` when `p + 1 >= file->buf_end`, entering `1869` `handle_bs(&p)` -> `handle_eob()`; `1886-1889` reads `CH_EOB` (`'\\'`) at `*++p` after `*` and likewise calls `handle_bs(&p)`, looping to `star:` at `1898-1900` if the next byte is `'*'`.
4. `tccpp.c:1751, 1758` (`ninp()`) calls `handle_stray_noerror(0)` (`err = 0`), pushing back `'\\'` at `1745` so the next iteration (`1829`) steps past `'\\'` and `1888-1901` treats `'\\'` as non-`'/'`.
5. `tccpp.c:1870-1871`, `1892-1893` call `lex_error_stuck("unexpected end of file in comment", 0)` on `CH_EOF`.

**Tried.**
- `out/t01_comment_skip.c` and `out/t26_pp_cov_extra.c` (42 of 46 lines of `parse_comment` ran, including `1874, 1878, 1889, 1900` for `\\\n\n`, `\\\n*`, `*\\`, and `*\\\n*`; `same` against hosts). Lines `1858-1859` (exact `/*` at `buf_end`) and `1871, 1893` (unterminated-comment abort) did not run.

**Open.**
- Lone `'\r'` (Mac CR without `'\n'`) inside a block comment does not increment `file->line_num` (`lone-cr-not-a-line-break.md`).

## `preprocess_skip`

- hash: 8c2c13b968
- status: draft
- report: pp-skip-slash-backslash-keeps-sol.md, pp-skipped-error-line-comment-not-lexed.md, pp-elifdef-elifndef-ignored.md, lone-cr-not-a-line-break.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Skips tokens in an untaken `#if`/`#elif`/`#else` branch up to its matching `#else`, `#elif`, or `#endif` (setting `file->buf_ptr` past the directive token and `tok` to that directive), updating `file->line_num` and respecting nested conditionals, comments, and string/char literals.

**Needs.**
1. Any non-whitespace preprocessing token before `#` on a logical line clears `start_of_line` so `#else`/`#elif`/`#endif`/`#if` later on that line is not treated as a directive.
2. Comments (`/* ... */`, `// ...`) and string/character literals inside the skipped group are lexed before directive recognition so `#else`/`#endif` inside them do not end or nest the group, even after `#error`/`#warning`.
3. Nested `#if`/`#ifdef`/`#ifndef` increment depth `a` and `#endif` decrements `a`; all matching `#else`/`#elif`/`#elifdef`/`#elifndef`/`#endif` at `a == 0` end skipping.
4. Line splices (`\\\n`, `\\\r\n`) and lone `\r` update `file->line_num` and preserve `start_of_line` only when splicing at start-of-line.
5. Reaching `CH_EOF` inside the skipped block reports an unterminated `#if` error (`#endif` expected).

**Checked by.**
1. NOTHING for `case '\\':` (`2167-2173`, stray `\` returns `'\\'` and `continue`s) and `case '/':` (`2183-2196`, `/` not followed by `*` or `/` `continue`s); both leave `start_of_line == 1` (`pp-skip-slash-backslash-keeps-sol.md`). Other tokens go through `break;` to `2229` (`start_of_line = 0`).
2. NOTHING for `case '/':` when `in_warn_or_error` is set (`2184-2185` jumps to `_default`, `pp-skipped-error-line-comment-not-lexed.md`); normal lines call `parse_pp_string` (`2180`), `parse_comment` (`2190`), `parse_line_comment` (`2194`).
3. `tccpp.c:2204-2209` handles `TOK_ELSE`/`TOK_ELIF`/`TOK_ENDIF`/`TOK_IF`/`TOK_IFDEF`/`TOK_IFNDEF`; NOTHING for C23 `#elifdef`/`#elifndef` (`pp-elifdef-elifndef-ignored.md`).
4. `tccpp.c:2163-2165` (`'\n'`) and `2168` (`handle_bs`) count `\n` and `\\\n`; NOTHING for lone `'\r'` (`2160-2162` skips `'\r'`, `lone-cr-not-a-line-break.md`).
5. `tccpp.c:2169-2170` calls `expect("#endif")` on `CH_EOF` (and `parse_comment`/`parse_pp_string` report EOF inside unclosed comments/strings).

**Tried.**
- `out/t03_preprocess_skip_slash.c` (`/ #else` in `#if 0`) and `out/t25_preprocess_skip_bs.c` (`\ #else` in `#if 0`) both judged `o0` (`host`: `1`, `tcc -O0`: `2`).
- `out/t01_comment_skip.c` and `out/t02_preprocess_skip_sol.c` ran 60 of 65 lines of `preprocess_skip` (`same` on nested `#if`, strings, `/* \n */ #else`, and `int y = 0; /* \n */ #else`).

**Open.**
- Error recovery / abort lines `2170`, `2178` (`in_warn_or_error` quote), and ASM mode `2214-2215` were not run under `judge`.

## `tok_get`

- hash: 122df48991
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Decodes one token and its `CValue` payload (if any) from the `int` token stream `*pp` into `*t` and `cv`, advancing `*pp` past the token.

**Needs.**
1. Every `TOK_HAS_VALUE(t)` kind (`TOK_CCHAR` `0xc0` through `TOK_CUBITINT` `0xd6`) reads the exact number of `int` words written by `tok_str_add2` (`tccpp.c:2968-3131`).
2. Unsigned 32-bit integer tokens (`TOK_CUINT`, and `TOK_CULONG` when `LONG_SIZE == 4`) zero-extend `(unsigned)*p++` into `cv->i`, while signed 32-bit tokens sign-extend `*p++`.
3. String/number-spelling tokens (`TOK_STR`, `TOK_LSTR`, `TOK_PPNUM`, `TOK_PPSTR`) set `cv->str.size = *p++`, point `cv->str.data` into the stream, and advance `p` by `(size + sizeof(int) - 1) / sizeof(int)` words; callers must not retain `cv->str.data` past the stream's lifetime.
4. `TOK_CLDOUBLE` and `TOK_CLDOUBLE_I` decode 2, 3, or 4 words matching `LDOUBLE_SIZE` (and widen `double -> long double` when `sizeof(long double) > LDOUBLE_SIZE`).

**Checked by.**
1. `tccpp.c:3179-3251` covers every enum in `tcc.h:3629-3656` (`TOK_CCHAR..TOK_CUBITINT`), matching `tok_str_add2` (`tccpp.c:2988-3129`) word for word (`TOK_LINENUM`, `TOK_PACK_REPLAY`, `TOK_CFLOAT_I`, `TOK_CDOUBLE_I`, `TOK_CLDOUBLE_I`, `TOK_CINT_I`, `TOK_CBITINT`, `TOK_CUBITINT` all present).
2. `tccpp.c:3192-3197` casts `(unsigned)*p++` for `TOK_CUINT` and 32-bit `TOK_CULONG`; `3181-3191` assigns `*p++` for `TOK_CINT`/`TOK_CLONG`/`TOK_CCHAR`/`TOK_LCHAR`/`TOK_CINT_I`/`TOK_LINENUM`/`TOK_PACK_REPLAY`.
3. `tccpp.c:3202-3209` matches `tccpp.c:3060-3074`; callers needing persistence copy `cv->str` (`handle_pragma_operator` at `8259-8260`).
4. `tccpp.c:3222-3261` matches `tccpp.c:3089-3126` (`LDOUBLE_SIZE` 8, 12, 16 and cross-widening at `3230-3233`).

**Tried.**
- `out/t04_tok_get_types.c` ran all 33 of 33 lines of `tok_get` (int, uint, long, ulong, llong, ullong, char, wchar, float, double, ldouble, string, wide string in macro and inline-replay streams) with verdict `same`.

**Open.**
- `TOK_CINT_I` stores 1 word (`int`), matching `tok_str_add2`; truncation of wide imaginary integer literals (`5000000000LLi`) originates in `parse_number` (`imaginary-integer-constant-truncated-to-int.md`).

## `parse_include`

- hash: 6f0bfad01e
- status: draft
- report: pp-include-abspath-searches-incdirs.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Resolves and opens (or tests for `__has_include`/`__has_include_next`) a `#include`/`#include_next` header name, honoring include-guard/`#pragma once` caching and pushing the opened `BufferedFile` onto `include_stack` when `test == 0`.

**Needs.**
1. An absolute header name (`IS_ABSPATH(name)`) must be checked only directly at `i == 0` and must not fall back to searching the file's directory or `-I` / system include directories if opening `name` fails.
2. `#include_next` / `__has_include_next` (`do_next != 0`) must start searching strictly after `file->include_next_index`, never revisiting earlier directories.
3. The directory hash filter (`inc_dir_may_hold`) must retry all directories unfiltered (`filter = 0`) before reporting not-found when any directory was skipped.
4. Cached includes (`search_cached_include`) skip re-opening only when `e->once` is set or `define_find(e->ifndef_macro)` is currently defined.
5. For `test == 0`, opening a file must skip trailing directive tokens (`skip_to_eol(1)`), bound `include_stack` (`INCLUDE_STACK_SIZE`), propagate `file->sys` and `file->yasc_dir`, and record `target_deps` / debug `BINCL`.

**Checked by.**
1. NOTHING: `tccpp.c:3765-3771` tries `i == 0` for `IS_ABSPATH(name)`, and on `tcc_open < 0` the `for (;;)` loop advances to `i == 1` and `i >= 2`, concatenating `dir + "/" + name` (`pp-include-abspath-searches-incdirs.md`).
2. `tccpp.c:3759-3764` starts `i` at `file->include_next_index` and increments before checking.
3. `tccpp.c:3787-3793`, `3802-3806` sets `skipped = 1` when filtering and resets `filter = 0; i = first;` on reaching the end.
4. `tccpp.c:3811-3822` checks `e && (define_find(e->ifndef_macro) || e->once)`.
5. `tccpp.c:3756-3757`, `3835-3865` check `INCLUDE_STACK_SIZE`, set `include_next_index`, `file->sys`, `file->yasc_dir`, `target_deps`, `tcc_debug_bincl`.

**Tried.**
- `out/t05_include_abspath.c` (`__has_include("/stdio.h")`) judged `o0` (`host`: `0`, `tcc -O0`: `1`).
- `out/t22_expr_has_cov.c` and `out/t26_pp_cov_extra.c` ran 52 of 68 lines of `parse_include` (`same`), covering `<...>`, `include_next`, not-found `__has_include` with `inc_dir_may_hold` fallback (`3787, 3791-3795`), and nonexistent abspath (`3770` via `t26`).

**Open.**
- `yasc_header_module` (`3798`), `pp_in_yasc_dir` (`3845-3849`), `pp_note_main_include` (`3820, 3827`), and `gen_deps` (`3854-3862`) did not run under `judge` (needs `-iyasc` / `-MD` / multi-file module).
- When `test == 1` (`__has_include`) is reached from a macro expansion (`#define HI __has_include(<stdio.h>)`), `pp_header_name` (`3676`) reads `skip_spaces()` from `file->buf_ptr`, falling into the computed-name loop (`3694-3703`) where tokens inside `<...>` may be macro-expanded.

## `embed_params`

- hash: 4a194de6ba
- status: draft
- report: pp-has-embed-macro-params-use-next-nomacro.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Parses `#embed` (`end == TOK_LINEFEED`) or `__has_embed` (`end == ')'`) parameters into `ep` (`limit`, `prefix`, `suffix`, `if_empty`, `unsupported`), returning at `tok == end`.

**Needs.**
1. Parameter names, `::`, and the token following each parameter must be read from the active token stream (`macro_ptr` when `__has_embed` is produced by macro expansion, otherwise `file`).
2. Standard parameter names (`limit`, `prefix`, `suffix`, `if_empty`, and `__name__` forms) require `'('` and balanced parentheses; `limit(...)` is evaluated via `expr_preprocess(s1, 1)` and must be `>= 0`.
3. Unknown or `vendor::name` parameters reject `#embed` (`end == TOK_LINEFEED`) and mark `ep->unsupported = 1` for `__has_embed`, skipping an optional `(...)` balanced token sequence.
4. Unexpected `TOK_LINEFEED` or `TOK_EOF` before `end` or inside `(...)` diagnoses missing `')'`.

**Checked by.**
1. NOTHING: `tccpp.c:3923, 3927, 3930, 3935, 3956, 3980` unconditionally call `next_nomacro()`, bypassing `macro_ptr` (`pp-has-embed-macro-params-use-next-nomacro.md`).
2. `tccpp.c:3886-3905` (`embed_param_slot`), `3945-3955` (`expr_preprocess(s1, 1)` and `ep->limit < 0` check), `3960-3979` (balanced `(...)`).
3. `tccpp.c:3924-3949` parses `vendor::name`, errors when `end == TOK_LINEFEED`, sets `ep->unsupported = 1` otherwise, and `continue`s if `tok != '('`.
4. `tccpp.c:3918-3919`, `3965-3966` check `TOK_LINEFEED || TOK_EOF`.

**Tried.**
- `out/t14_embed_macro_file.c` (`#define M __has_embed(__FILE__ limit(1))`) judged `error` (`tcc -O0`: `'(' expected after #embed parameter 'limit'`, while `clang`/`gcc -std=c23 -pedantic` compile cleanly and print `1`).
- `out/t15_embed_params_dup.c` ran 44 of 54 lines of `embed_params` (`limit`, `__limit__`, `prefix`, `suffix`, `if_empty`, nested `(...)`, `vendor::opt`, verdict `same`).
- `out/t10_embed_params_cov.c` (`__has_embed(<stdio.h> ...)`): judged `o0` (`host`: `24`, `tcc -O0`: `31`) only because `embed_open` (`tccpp.c:3994`) intentionally searches `sysinclude_paths` for `<stdio.h>` whereas GCC/Clang do not search `/usr/include` for `#embed`; C23 leaves `#embed <...>` search paths implementation-defined.

**Open.**
- `#embed` directive (`end == TOK_LINEFEED`, line `3942`) is forbidden by `judge` (`rejected: forbidden: #embed` on `out/t06_embed_macro_param.c`).
- Duplicate standard parameters (e.g. `prefix(1) prefix(2)`) overwrite `*slot` (`3976-3978`) without an error (C23 constraint violation; `t19_embed_dup_param.c` was `rejected` by clang ASan).

## `expr_preprocess`

- hash: f3c6aedefb
- status: draft
- report: pp-assertion-treated-as-macro.md, pp-hex-octal-constant-over-int-max-unsigned.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Macro-expands and evaluates a `#if`/`#elif` expression (returning `0`/`1`) or `#embed limit(...)` expression up to its matching `')'` (returning its `int64_t` value).

**Needs.**
1. `pp_expr` is set to `1` during token collection, saved/restored around nested `limit(...)` (`close_paren != 0`), and cleared on normal return (and `tok` restored to the terminating `TOK_LINEFEED`/`TOK_EOF`/`')'`).
2. `defined`, `__has_attribute`, `__has_include`, `__has_include_next`, and `__has_embed` evaluate to `0` or `1`/`2` without macro-expanding the operand of `defined` or `__has_attribute`.
3. Remaining undefined identifiers become `TOK_CINT` `0` (except yasc constexpr calls via `yasc_cfn_pp`), and string/float constants are rejected.
4. Balanced `(` / `)` are tracked when `close_paren != 0` so nested parentheses inside `limit(...)` do not terminate early.
5. Empty expressions are rejected (`str->len == 0`), and `expr_const64()` evaluates the collected token stream up to `TOK_EOF` with C preprocessor integer semantics (64-bit, `intmax_t` / `uintmax_t` only for `u` suffix or values `>= 2^63`).

**Checked by.**
1. `tccpp.c:4201, 4205, 4305, 4313, 4315` save/set/restore `pp_expr` and `tok`.
2. `tccpp.c:4229-4291` handles `defined` (calling `next_nomacro()` at `4231`), `__has_attribute` (`pp_next_nosubst()` at `4258`), `__has_include`/`__has_include_next` (`parse_include`), `__has_embed` (`has_embed`); `macro_subst:8192` suppresses expansion after `TOK_DEFINED`/`TOK___HAS_ATTRIBUTE` (`t07_expr_defined_macro.c` shows `4231` `next_nomacro()` would fail on macro-generated `defined`, which is UB in C11 6.10.1p4).
3. `tccpp.c:4226-4227` rejects `TOK_STR..TOK_CLDOUBLE`; `4292-4299` handles `yasc_cfn_pp` and replaces remaining idents with `0`.
4. `tccpp.c:4222-4225` tracks `depth` when `close_paren != 0`.
5. `tccpp.c:4302-4312` checks `str->len == 0` and `tok != TOK_EOF`; NOTHING for `#if #cpu(...)` ignoring user macros (`pp-assertion-treated-as-macro.md`), and NOTHING for `expr_const64()` treating un-suffixed hex/octal constants above `INT_MAX` as unsigned (`pp-hex-octal-constant-over-int-max-unsigned.md`).

**Tried.**
- `out/t22_expr_has_cov.c` and `out/t24_yasc_pp_cov.c` ran 73+ of 88 lines of `expr_preprocess` (`same`), covering `defined`, `__has_attribute` (direct and via macro), `__has_include`, `__has_include_next`, `__has_embed` with nested `limit((1 + 1))`, undefined idents, and yasc `yasc_cfn_pp`. Unhit lines are error exits (`4219, 4227, 4236, 4247, 4260, 4263, 4267, 4276, 4279, 4287, 4303, 4312`), `-run-test` (`4237-4238`), and `#cpu` assertion (`4212`).

**Open.**
- C23 `#if true` / `#if false` (`out/t08_expr_c23_true.c` was rejected by `judge` because `-std=c23` is not in allowed `// flags:`).
- `#if 1.0fi` (`TOK_CFLOAT_I` = `0xcd > TOK_CLDOUBLE` = `0xcc`) bypasses `4226` and relies on `expr_const64()` rejecting it.

## `parse_define`

- hash: c89616036b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Parses a `#define` macro definition (name, optional function-like parameter list with varargs, replacement tokens with whitespace and `TOK_PPJOIN` markers) and installs it via `define_push`, restoring `parse_flags` and `.`-identifier mode.

**Needs.**
1. Rejects invalid macro names (`v < TOK_IDENT || v == TOK_DEFINED`) and restores `parse_flags` on normal return.
2. Recognizes `MACRO_FUNC` iff `'('` immediately follows the macro name without intervening space (`PARSE_FLAG_SPACES` on the first `next_nomacro()`), and parses parameters with `'.'` temporarily not an identifier char (`set_idnum('.', 0)`), supporting C99 `...` (`TOK___VA_ARGS__`) and GNU `name...`.
3. Restores `'.'` identifier mode for the replacement body, preserves inter-token whitespace via `str.need_spc |= 1` / `tok_str_add2_spc`, and accepts stray `'\'` in the body.
4. Converts `TOK_TWOSHARPS` to `TOK_PPJOIN` (setting `MACRO_JOIN`) and rejects `##` at either end of the replacement list (`t0 == 0` or `t0 == TOK_PPJOIN`).

**Checked by.**
1. `tccpp.c:4372-4373` checks macro name; `4452` restores `saved_parse_flags`.
2. `tccpp.c:4380-4383` enables `PARSE_FLAG_SPACES` around `next_nomacro()` to distinguish `tok == '('`; `4387-4421` clears/restores `set_idnum('.', dotid)`, handles `TOK_DOTS` and `tok == TOK_DOTS && gnu_ext`, and checks `varg < TOK_IDENT`, `tok != ',' || is_vaargs`.
3. `tccpp.c:4421, 4429-4449` restores `set_idnum`, sets `PARSE_FLAG_ACCEPT_STRAYS | PARSE_FLAG_SPACES | PARSE_FLAG_LINEFEED`, coalesces `is_space(tok)` into `str.need_spc |= 1`.
4. `tccpp.c:4440-4446`, `4455-4457` converts `TOK_TWOSHARPS` -> `TOK_PPJOIN`, sets `t |= MACRO_JOIN`, and jumps to `bad_twosharp` if `t0 == 0` or `t0 == TOK_PPJOIN`.

**Tried.**
- `out/t20_parse_define_twosharp.c` ran 55 of 62 lines of `parse_define` (`same`), covering `MACRO_OBJ`, `MACRO_FUNC`, C99 `...`, GNU `rest...`, spaces, and `TOK_PPJOIN`; only the 7 `tcc_error` lines (`4373, 4407-4408, 4415, 4443, 4456-4457`) did not run.

**Open.**
- Line `4419` calls `next_nomacro()` for the first body token before `4421` restores `set_idnum('.', dotid)` (in ASM mode, a leading `.` on the first body token is not lexed as part of an identifier).
- Redefinition checks in callee `define_push` do not compare macro kind or parameter lists (`macro-redef-kind-params-not-compared.md`).

## `macro_twosharps`

- hash: 2875d2d7ec
- status: draft
- report: pp-paste-to-line-comment-never-ends.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Evaluates all `TOK_PPJOIN` (`##`) token pastes in a substituted macro body `ptr0`, re-lexing concatenated spellings into tokens and returning a heap token array plus updated `PPSys` origin marks `*out`.

**Needs.**
1. Consecutive `##` operators across non-empty or empty (`TOK_PLCHLDR`) operands concatenate their spellings left-to-right (skipping spaces adjacent to `TOK_PPJOIN` and dropping empty placemarkers), preserving non-pasted tokens unchanged.
2. Concatenated text in `:paste:` is re-lexed solely as preprocessing tokens (never as `//` or `/*` comments) and terminates when the `:paste:` buffer is exhausted or no progress is made.
3. Multi-token invalid pastes emit a warning (`tcc_warning`) and separate the tokens with `' '`.
4. `PPSys` origin marks `*out` are propagated for both pasted tokens (taking the LHS origin `sys`) and unpasted tokens.

**Checked by.**
1. `tccpp.c:7606-7625`, `7649-7654` skips `' '` around `TOK_PPJOIN`, skips `TOK_PLCHLDR`, appends `get_tok_str` to `tokcstr`, and emits unpasted `t1 != TOK_PLCHLDR` directly.
2. `tccpp.c:7629-7646` re-lexes via `next_nomacro()` until `*file->buf_ptr == 0`; NOTHING prevents `//` or `/*` from being lexed as a comment (`pp-paste-to-line-comment-never-ends.md`).
3. `tccpp.c:7638-7644` loops, adds `' '`, and warns when `*file->buf_ptr != 0`.
4. `tccpp.c:7602`, `7635-7636`, `7651-7652`, `7658` records `sys` via `xs_mark`.

**Tried.**
- `out/t20_parse_define_twosharp.c` and `out/t23_paste_warn_sys.c` ran 42 of 48 lines of `macro_twosharps` (`same`), covering `a ## b`, `a ## b ## c`, empty LHS/middle/RHS `TOK_PLCHLDR`, and `##` with `<limits.h>` macro names. Unhit lines: `7636, 7652` (`xs_mark` on system-header-defined `##` macro) and `7640-7644` (invalid-paste warning).

**Open.**
- When a `##` macro is defined in a system header, lines `7636, 7652` (`xs_mark`) were not run under `judge`.

## `macro_subst`

- hash: 9c3be1480b
- status: draft
- report: crashes-on-gcc-dg.md, pragma-operator-in-macro-acts-after-whole-list-expanded.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Rescans `macro_str` for macro invocations, expanding unblocked macros via `macro_subst_tok` into `tok_str` while enforcing recursion suppression (`nested_list`/`SYM_FIELD`), `nosubst` for `defined`/`__has_attribute`, yasc `M.NAME` guarding, and `PPSys` origin marks.

**Needs.**
1. Any macro whose name is currently in `*nested_list` must not be expanded again and is marked `SYM_FIELD` so subsequent rescans also skip it.
2. When a nested function-like macro invocation consumes the remainder of `macro_view` while scanning arguments, `macro_subst` must detect `macro_stack != &macro_view` and exit instead of popping another frame or continuing past `macro_view`.
3. Under `pp_expr`, the operand identifier of `defined` or `__has_attribute` (including inside `(...)`) must have `nosubst = 1` so it is not macro-expanded, and `nosubst` is returned to the caller if the replacement list ends right after the operator/`(`.
4. In yasc mode with `yasc_ns_active`, `M.NAME` where `NAME` is `MACRO_CONSTEXPR` is left unexpanded (`after == 2`).
5. `_Pragma` produced inside a replacement list must execute before following tokens in the same list are rescanned, and `pragma_parse`-triggered `macro_subst` must not crash (`crashes-on-gcc-dg.md`).

**Checked by.**
1. `tccpp.c:8152-8157` finds `t` in `*nested_list` and sets `t |= SYM_FIELD`.
2. `tccpp.c:8166-8170` breaks when `macro_stack != &macro_view`; otherwise `8171-8172` advances `macro_str = macro_ptr` and pops `macro_view`.
3. `tccpp.c:8144, 8187-8193, 8201` skips `define_find` result when `nosubst`, keeps `nosubst` across `'('`, sets `nosubst = 1` on `TOK_DEFINED`/`TOK___HAS_ATTRIBUTE` with `pp_expr`, and returns `nosubst`.
4. `tccpp.c:8148-8150`, `8186` tracks `after` and skips expansion when `after == 2 && (s->type.t & MACRO_CONSTEXPR) && yasc_ns_active && tcc_state->yasc`.
5. NOTHING: `macro_subst` treats `TOK__Pragma` as a normal token and keeps rescanning following tokens (`pragma-operator-in-macro-acts-after-whole-list-expanded.md`), and `gcc.dg/cpp/_Pragma6.c` crashes (`crashes-on-gcc-dg.md`).

**Tried.**
- `out/t20_parse_define_twosharp.c`, `out/t22_expr_has_cov.c`, and `out/t26_pp_cov_extra.c` ran 42 of 47 lines total across runs (`same`), covering `macro_stack != &macro_view` (`C()`), `sym_find2` recursion suppression (`REC_A`/`REC_B` in `t26`), and `nosubst` across `__has_attribute(HA_ARG)` (`8188, 8193` in `t22`).

**Open.**
- Lines `8139-8140, 8184` (`in != NULL` toggle tracking for system-header macro bodies) and `8149-8150` (yasc `M.NAME`) did not run under `judge`.

## `handle_pragma_operator`

- hash: dab3c4334a
- status: draft
- report: pragma-pack-push-in-saved-body-not-deferred.md, pragma-operator-in-macro-acts-after-whole-list-expanded.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Parses `_Pragma("...")`, destringizes the string literal, and either emits `#pragma <text>` on its own line under `-E` or runs `pragma_parse` on `<text>\n` in an isolated `:pragma:` buffer with `macro_ptr`/`macro_stack` saved and restored.

**Needs.**
1. Parses `( string-literal )` via `next()` (consuming macro-produced tokens too) and diagnoses any other operand form.
2. Destringizing follows C11 6.10.9 (decoding `\"` and `\\` without turning `\n` etc. into control characters) and copies `text` out of shared token buffers before reading `')'`.
3. Under `-E` (`TCC_OUTPUT_PREPROCESS`), preserves `tcc c_begin`/`c_end` markers or injects `\n#pragma <text>\n` via `pp_lex_into` + `begin_macro(inj, 1)`.
4. In real compile, isolates `macro_ptr`/`macro_stack` during `pragma_parse`, preserves `s1->yasc` across `:pragma:` open/close unless `pp_yasc_pragma` changed it, and acts on the enclosing file (not `:pragma:`) for file-keyed pragmas (`once`, `GCC system_header`).
5. Inside a saved/replayed function body (`pp_pragma_capture`), state-changing `_Pragma` actions (`pack`, `FP_CONTRACT`) must be deferred like `#pragma`, and inside a macro list `_Pragma` must run before subsequent tokens rescan.

**Checked by.**
1. `tccpp.c:8251-8268, 8328-8330` enforces `'('`, `TOK_STR`, `')'` under `PARSE_FLAG_PREPROCESS | PARSE_FLAG_TOK_STR | PARSE_FLAG_TOK_NUM`.
2. `tccpp.c:8259-8262` copies `tokc.str` before reading `')'`; NOTHING restricts unescaping to `\"`/`\\` (`PARSE_FLAG_TOK_STR` runs `parse_string`, which also decodes `\n` etc.).
3. `tccpp.c:8271-8296` handles `tcc c_begin`/`c_end` and injects `#pragma` tokens via `pp_lex_into` + `begin_macro(inj, 1)`.
4. `tccpp.c:8302-8323` saves/NULLs/restores `macro_ptr`/`macro_stack`/`parse_flags`/`yasc`; NOTHING fixes `file->true_filename` for `:pragma:` (`tccpp.c:8313` + `libtcc.c:2362-2363`), so `pragma_parse` (`4932`) marks `":pragma:"` for `_Pragma("once")` instead of the enclosing file (untested in single-file `judge` because clang ignores `#pragma once` in the main file on `#include __FILE__` while gcc honors it).
5. NOTHING: deferred capture (`pragma-pack-push-in-saved-body-not-deferred.md`) and macro-list ordering (`pragma-operator-in-macro-acts-after-whole-list-expanded.md`) are open bugs.

**Tried.**
- `out/t11_pragma_once_op.c` and `out/t12_pragma_op_cov.c` ran 36 of 58 lines of `handle_pragma_operator` (`same`), covering direct `_Pragma("pack(push, 1)")`, macro `DO_PRAGMA(pack(pop))`, and `_Pragma("push_macro(\"VAL\")")` / `_Pragma("pop_macro(\"VAL\")")` with `\"` escapes.

**Open.**
- `-E` paths (`8274-8277`, `8285-8295`) and error paths (`8254, 8257, 8266-8267, 8328-8330`) did not run under `judge`.
- Single-file `judge` cannot verify `_Pragma("once")` in an included header (see Checked by 4; `out/t17_pragma_once_exec.c` gave `unclean` because hosts disagree on `#pragma once` in the main file).

## `yasc_const_define_c`

- hash: e6815d65c7
- status: draft
- report: yasc-const-define-c-splits-float-literal.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Tokenizes `c_text` (when `c_text != spelling`) or builds a `TOK_PPNUM` (with optional unary `'-'`) from `spelling`, and defines the `constexpr` macro via `yasc_const_define_body`.

**Needs.**
1. When `c_text != spelling`, whitespace (`' '`, `'\t'`) between tokens must collapse to a single `' '` token (`parse_define` parity for `macro_is_equal`).
2. Character constants `'...'` (with `\` escapes) must become a single `TOK_PPSTR` token.
3. Numeric preprocessing tokens (`pp-number`) must consume `'.'`, `'+'`/`'-'` after `'e'`/`'E'`/`'p'`/`'P'`, and start at `'.'` followed by a digit.
4. Identifiers and two-character operators (`<<`, `>>`, `&&`, `||`, `<=`, `>=`, `==`, `!=`) must be tokenized into their matching token IDs.
5. When `c_text == spelling`, `spelling` is a decimal constant (with optional leading `'-'`), or `yasc_cif_skip` discards the token string immediately in `yasc_const_define_body`.

**Checked by.**
1. Checked at `tccpp.c:8676-8685`.
2. Checked at `tccpp.c:8686-8703`.
3. NOTHING (`tccpp.c:8704-8719` only reads `isnum(*q) || isid(*q)` and misses `'.'` and exponent signs, breaking float literals in `decl.c:yasc_const_aggr_decl`).
4. Checked at `tccpp.c:8720-8739`.
5. Checked at `tccpp.c:8744-8754`; callers `decl.c:yasc_const_decl` (lines 861, 944) and `decl.c:yasc_const_aggr_decl` (line 668).

**Tried.**
- `out/yasc_const_ok2.c` (`same`, 66/66 lines ran): integer `constexpr` constants with spaces, `'A'`, `0x10`, `<<`, `>>`, `<=`, `>=`, `==`, `!=`, `&&`, `||`, identifier references, struct initializer with `.a = 3`, and split-line `-7`/`9` all match `#define`s and run cleanly.
- `out/yasc_aggr_fp.c` (`error` at `-O0`, `-O1` also fails) and `out/yasc_aggr_fp_dot.c` (`error` at `-O0`): `{ 1.5, 2.5e-1 }` and `{ .5 }` in `constexpr struct S` fail to compile (`error: lvalue expected`, `error: exponent digits expected`, `error: field name expected`); filed `yasc-const-define-c-splits-float-literal.md`.

**Open.** Nothing beyond `yasc-const-define-c-splits-float-literal.md` (`decl.c:yasc_const_aggr_decl` does not allow string/char literals or find `=` when an array declarator has `[N]` between the name and `=`, which is in `decl.c`, not `yasc_const_define_c`).

## `predef_materialize`

- hash: d8b31475e3
- status: draft
- report: predef-materialize-parses-numbers-instead-of-ppnum.md, predef-materialize-drops-whitespace-between-tokens.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Replays one `TCCPredefMacro` entry's parameter list and pre-tokenized body from `tcc_predef_macros[]` / `tcc_predef_toks[]` and defines it with `define_push`.

**Needs.**
1. `tok`, `tokc`, and `pp_expr` must be saved and restored around materialization, and `pp_expr` cleared so `#if`-context `intmax_t` promotion does not leak.
2. Function-like parameter names inside `e->name`'s `(...)` must be interned cleanly without stray spaces and pushed in order onto `define_stack` with `SYM_FIELD`.
3. `PDT_NUM` tokens must keep their raw `TOK_PPNUM` spelling (not `parse_number()`'s typed `TOK_C*` token) so `#` stringification, `##` pasting, `-dM`, and `macro_is_equal` match `parse_define`.
4. Whitespace `' '` tokens separating tokens in `tccdefs.h` must be preserved in `str` (`parse_define` parity).
5. The token string must be 0-terminated and fitted before `define_push`.

**Checked by.**
1. Checked at `tccpp.c:9196-9197, 9209-9210, 9261-9263`.
2. Checked at `tccpp.c:9214-9233` (`gen_predef_table.c` strips spaces in `tccdefs_table_.h` param lists on this target, though `predef_materialize` does not skip spaces if any were present).
3. NOTHING (`tccpp.c:9244-9247` calls `parse_number()` and stores `TOK_CFLOAT`/`TOK_CDOUBLE`/`TOK_CINT`/etc.).
4. NOTHING (`gen_predef_table.c:165-169` skips whitespace and `tccpp.c:9236-9252` emits no `' '` tokens).
5. Checked at `tccpp.c:9256-9259`.

**Tried.**
- `out/predef_num_str.c` (`o0`, hosts `1`, tcc -O0 `0`): `XSTR(__FLT_MAX__)` stringifies to `"<float>"`; filed `predef-materialize-parses-numbers-instead-of-ppnum.md`.
- `out/predef_spc_str.c` (`o0`, hosts `1`, tcc -O0 `0`) and `out/predef_redef.c` (`o0`, hosts clean, tcc `-Wall` warns `warning: __INT8_TYPE__ redefined`): `XSTR(__INT8_TYPE__)` stringifies to `"signedchar"` and `#define __INT8_TYPE__ signed char` warns redefined; filed `predef-materialize-drops-whitespace-between-tokens.md`.

**Open.** Function-like predef parameter parsing (`tccpp.c:9220-9231`) does not skip whitespace around commas if `tccdefs_table_.h` ever carries spaces in a parameter list; currently `armv8m-gen/tccdefs_table_.h` has no spaces there.

## `tccpp_delete`

- hash: 8acb3b1cbe
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Frees all preprocessor state (`cached_includes`, `toksym_*` arenas and `name_tmp`, `define_map`, `table_ident`, `token_lookup_cache`, `tokcstr`, `cstr_buf`, `tokstr_buf`, `xs_pool`, `sys_tab`, `unget_buf`, and `tokstr_alloc`).

**Needs.**
1. All arenas, hash tables, cached includes, and static token/string buffers allocated by `tccpp_new` or during preprocessing must be freed and their static pointers/counts reset before any subsequent `tccpp_new`.

**Checked by.** Checked at `tccpp.c:9661-9720`; `tccpp_new` (`tccpp.c:9593-9655`) re-initializes `tokcstr`, `cstr_buf`, `tokstr_buf`, `unget_buf`, `table_ident`, `hash_ident`, and `token_lookup_cache` (`tccpp_delete` is only called from `preprocess_end` at line 9583).

**Tried.** Every judged C/yasc file ran `27 of 34` lines (`9692-9694`, `9698-9701`, `9708` are error-leftover `sys_tab` entries, `xs_pool` cleanup, and oversized `unget_buf` cleanup) with ASan clean.

**Open.** Lines `9692-9694`, `9698-9701`, `9708` (error-path `sys_tab` / `xs_pool` / heap `unget_buf` cleanup) were not triggered by the valid test programs.
