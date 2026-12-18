# source/obj/tccld.c

## `ld_next_token`

- hash: 923045bd0e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Reads the next linker-script token into `p->tok`, `p->tok_buf` and `p->tok_num`, skipping blanks and comments.

**Needs.**
1. A name ends where GNU ld ends it in the current context: in an expression `-` and `*` are operators.
2. Every number form takes its `K`/`M` suffix and has the right value.
3. Compound assignment operators (`+=`, `-=`, ...) reach the parser as something it acts on or rejects.
4. `/* */` is skipped, and a lone `/` stays an operator.
5. A `/*` inside a file-name pattern is not taken as a comment.
6. A quoted name means the same as the unquoted name.
7. Push-back never loses a character (at most two pending).
8. A long token cannot overflow `tok_buf`.
9. `<<` and `>>` are distinguishable from `<` and `>`.

**Checked by.**
1. NOTHING (146, 239, 256, 279: one name set for every context). WRONG, see Tried.
2. Decimal and octal: 207-226. Hex: NOTHING (188-197 never looks for a suffix). WRONG.
3. NOTHING (296-324 returns `+` alone). WRONG.
4. 105-126, 129-130.
5. NOTHING (105-108). WRONG for `*/*.o`.
6. NOTHING (173; no parser site tests `LDTOK_STRING`). WRONG.
7. 67-71, 93-94, 129-130.
8. 169, 190, 203, 258, 281.
9. 306-307, 317-318; `tccld.c` line 621 reads `tok_buf[1]`.

**Tried.**  `armv8m-tcc -nostdlib t.o -Wl,-oformat=elf32-littlearm -T X.ld` (`out/run.sh X.ld`, symbol values read from `.data`), compared with `arm-none-eabi-ld` on the same object. NOT judged: see Open.
1. `out/minus.ld`: `_x = _b-_a` gives 0 (GNU 0x1000), `_z = _a*2` gives 0 (GNU 0x4000), no diagnostic. `out/dotminus.ld`: `_x = .-4` gives 0 (GNU 0x2ffc). `out/names.ld`: `_x*2`, `_x-1` give 0 (GNU 8, 3).
2. `out/hexsuf.ld`: `0x10K` gives 0x10 (GNU 0x4000), `0x2M` gives 2 (GNU 0x200000), silent. `out/memk.ld`: `LENGTH = 0x40K` stops with "expected ':'" (GNU links). `out/octsuf.ld` (`010K`, `4k`): same as GNU.
3. `out/pluseq.ld`: `. += 0x100` and `_y += 4` are silently ignored (0x3000 and 1; GNU 0x3100 and 5).
4. `out/comments.ld` (`**/`, `/***/`, `5/*z*//5`): same as GNU.
5. `out/slashpat.ld`: `*/*.o(.text*)` stops with "expected '}'" (GNU links).
6. `out/quoted.ld`: `"_x" = 5;` is ignored, then "undefined symbol '_x'" (GNU links).
7. `out/nospace.ld` and `out/comments.ld` (lone `/`): expected values. The `/` plus non-comment path was not isolated.
8. Not run; read only.

- Judged (verification): `out/plain.c` (any program; the judge's fixed mps2 script) "same", 83 of 101 lines ran
  (not 166-174 quoted names, 219-220, 306-308, 314-321). `out/pragma.c` is `error` but invalid: `pragma.ld` defines no
  `_x_probe`. `out/t.c` is a linker probe (rejected by the hosts).

**Open.**
- Weak as a judged result: the judge links in a separate step with its fixed mps2 script, so no program can choose the script. `out/pragma.c` (`-T` by pragma) ended in "error: undefined symbol". No hit or o0 exists, so no bug report file was written, although 1, 2, 3, 5 and 6 differ from GNU ld.
- Likely fixes: 1 needs an expression mode in the lexer (`-` must stay a name character for section names such as `.note.gnu.build-id`); 2 is a suffix check on the hex path (S); 3 needs operator tokens and parser support (M).
- 3 and 6 are partly the parser's fault; the parser was not reviewed.
- `//` line comments (120-126) are not GNU ld syntax; effect not tried.
- Line 178 `|| (c == '0')` is redundant. `strtoull` overflow and `addr_t` truncation not tried.

## `ld_parse_sections`

- hash: ee37ffbe53
- status: draft
- report: constructor-destructor-priority-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Parses `SECTIONS { ... }` into `p->ld` (output sections with address, NOLOAD, regions, phdr; symbols; location counter) and returns 0, or -1 on a reported error.

**Needs.**
1. Every statement GNU ld allows here is parsed or refused with an error, never dropped or misread.
2. `sym = expr` between sections gets the value of `.` at that point in the layout.
3. `. = x` and `. += x` both move the location counter.
4. An output section header with ALIGN()/SUBALIGN()/an address expression still binds its name, patterns and region.
5. `/DISCARD/ : {}` neither ends SECTIONS nor changes the meaning of what follows.
6. PROVIDE()/PROVIDE_HIDDEN()/HIDDEN()/ASSERT() at SECTIONS level are not output sections.
7. At most 64 output sections are stored.
8. Every field of a new slot is initialised.
9. Suffix clauses are accepted in any order.
10. An unknown region or phdr name is an error.
11. LOADADDR() that cannot be resolved makes the link fail.
12. Truncated input terminates.

**Checked by.**
1. NOTHING (1400-1402 and the missing else after 1280 skip silently).
2. NOTHING (1264-1277 takes the parse-time counter, which sections do not advance; expr_uses_dot is ignored).
3. 1119 for `=` only; `+=` NOTHING (also inside a section: ld_parse_output_section_contents).
4. NOTHING (1280 and 1343 expect nothing else between name, ':' and '{').
5. NOTHING.
6. NOTHING (1280: any NAME followed by '(' is an output section).
7. 1130, 1283.
8. 1137-1140, 1289-1292, the rest by ld_script_init's memset (`align` is 0, not 1, on the 1287 path; effect not checked).
9. 1211-1253, 1353-1395.
10. NOTHING (1218, 1246, 1360, 1388 keep -1; 1227-1233, 1369-1375 keep phdr_idx -1).
11. 1273-1274 at this level; inside a section the return at 1202/1347 is ignored, relying on tcc_error_noabort having recorded it (not run).
12. 1112, 1173, 1323.

**Tried.**  Direct links, not the judge (out/probe.sh with out/p.c; readelf of the ELF; nothing executed). All linked without a diagnostic unless said.
- 2: `.text : {...} > F  sym = .;` gives sym = 0, expected the end of .text (out/etext.ld).
- 3: `. += 0x400;` in .stack reserves nothing; `. = . + 0x400;` does (out/pluseq.ld, out/eqplus.ld).
- 4: `.data : ALIGN(8) {...} > R AT > F` puts .data at 0x10000028, in flash (out/align1.ld).
- 4: `.data ALIGN(8) : ...` and `.text ORIGIN(F) :` linked with the usual addresses in readelf; the misparse was not shown to change them (out/align2.ld, out/addrx.ld; their "undefined sym" is expected, no sym there).
- 5: `/DISCARD/ : {...}` before .data puts .data/.bss at 0x100008f0, in flash, not RAM (out/discard.ld).
- 6: `PROVIDE(sym = 0x1234);` leaves sym undefined (out/provide.ld; a weak reference links as 0). ASSERT(1, "x") did no visible harm (out/assert.ld).
- 1, fixed script of the judge: out/sects.c "same", 60 of 136 lines.
- 10: not run.

**Open.**  Weak under the judge: it links every program with one fixed -T script (objects are built with -c, so `#pragma comment(option)` cannot replace it), so none of the faults above has a "hit"/"o0" and no NAME.md was written. Which of them the layout code shares with the parser was not traced. The dotted branch 1114-1255 is reached only by `. name` with a space, since `.text` lexes as one NAME. out/ctor.c: armv8m-tcc rejects `__attribute__((constructor(101)))` ("')' expected"), a front-end matter outside this function (judge `error`; reported at verification: constructor-destructor-priority-rejected.md). out/p.c is rejected (host link fails, linker-script probe).

## `ld_getc`

- hash: 62cca2ae92
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the next character: the pushed-back cc (then cc2), else the next byte of the string or of the fd buffer, else EOF.

**Needs.**
1. cc == -1 means empty, so a pushed-back EOF is the same as nothing pushed.
2. At most two characters are pushed back at a time.
3. A byte of 0xFF is not returned as -1 (EOF).

**Checked by.**
1. a pushed-back EOF is re-read as EOF: the string path hits '\0' again, the fd path read() returns 0 again (lines 76, 83).
2. tccld.c: ld_skip_whitespace pushes 2 only after consuming 2; ld_next_token pushes 1 after a getc.
3. fd path: rbuf is unsigned char (line 46). String path: `p->str[...]` is plain char, so 0xFF reads as -1 only on hosts with signed char; on ARM it is unsigned. NOTHING on x86 hosts.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Traced '/' + c2 pushback chains: the state stays at depth <= 2. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 14 of 17 lines of ld_getc ran; not: 76-78; same.

**Open.**  3: a string script (ld_script_parse_string) with a byte >= 0x80 on a signed-char host. Not a program anyone wrote; not pursued.

## `ld_ungetc`

- hash: cb14405d52
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes c on a two-deep stack (cc over cc2).

**Needs.**
none beyond the types

**Checked by.**
none needed (trivial)

**Tried.**  nothing (trivial) Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 4 of 4 lines of ld_ungetc ran; same.

**Open.**  The depth-2 limit is kept by callers (see ld_getc 2).

## `ld_skip_whitespace`

- hash: 0e9d220418
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Consumes blanks, block comments and line comments, leaving the first other character pushed back (a lone '/' pushes back '/' and the char after it).

**Needs.**
1. `/*/` is not a closed comment, `/**/` is.
2. An unterminated comment ends at EOF and leaves EOF pushed back.
3. A '/' not starting a comment is left for the tokenizer with its follower in order (cc='/', cc2=c2).

**Checked by.**
1. prev starts 0 and is set after the close test (lines 111-117).
2. while loop ends on EOF (line 112) then `continue` reads EOF again and ends at line 134.
3. lines 129-130 push c2 then c.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 16 of 22 lines of ld_skip_whitespace ran; not: 120, 123-125, 129-131; same.

**Open.**  nothing.

## `ld_is_name_start`

- hash: 71de15da45
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a letter, '_' or '$'.

**Needs.**
none beyond the types

**Checked by.**
none needed (trivial)

**Tried.**  nothing (trivial) Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 2 of 2 lines of ld_is_name_start ran; same.

**Open.**  nothing

## `ld_is_name_char`

- hash: 9d29191d11
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a letter, digit or one of _ . * $ -.

**Needs.**
none beyond the types

**Checked by.**
none needed (trivial)

**Tried.**  nothing (trivial) Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 2 of 2 lines of ld_is_name_char ran; same.

**Open.**  '-' and '*' are name characters, so `a-4` and `a*2` lex as one name; ld does the same for '-' unspaced, but `*` in an expression is a difference from GNU ld; not a miscompile of C.

## `ld_expect`

- hash: b4df423250
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Advances past tok if it is the expected one and returns 0; otherwise reports an error (noabort), still advances, and returns its result.

**Needs.**
1. The error is counted so the link fails.
2. The token is consumed so that parsing makes progress.

**Checked by.**
1. tcc_error_noabort (line 334/340) increments the error count.
2. ld_next_token on both paths (lines 335, 341, 345); at EOF it keeps EOF so loops that test EOF end.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 5 of 12 lines of ld_expect ran; not: 332-336, 340-342; same.

**Open.**  Return value is ignored by every caller shown; the errors are reported through the counter.

## `ld_add_pattern`

- hash: 97ec7746c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a zeroed pattern (glob, given keep) to the output section's array, doubling the capacity from 4, and returns it.

**Needs.**
1. capacity grows before the write at nb_patterns.
2. new_capacity * sizeof does not overflow.
3. The new slot is fully initialised.

**Checked by.**
1. line 355 grows when nb >= cap.
2. NOTHING; int doubling from 4 would need 2^31/sizeof patterns, unreachable.
3. memset line 367.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. tcc_realloc aborts rather than returning NULL, so the NULL branch is dead. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 12 of 13 lines of ld_add_pattern ran; not: 361; same.

**Open.**  nothing.

## `ld_free_patterns`

- hash: 69b4cb83a3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the pattern array and zeroes pointer, count and capacity.

**Needs.**
1. A later ld_add_pattern starts from an empty state.
2. No double free.

**Checked by.**
1. lines 378-381 reset all three.
2. pointer set to NULL on line 378.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 7 of 7 lines of ld_free_patterns ran; same.

**Open.**  nothing.

## `ld_expr_nonlinear_if`

- hash: 4b805802ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Marks the expression non-linear in LOADADDR when either operand carried a LOADADDR coefficient, and clears the result coefficient.

**Needs.**
1. The flag is set exactly when an operand has coef != 0.
2. expr_coef is 0 afterwards (callers also set their local).

**Checked by.**
1. line 553.
2. line 555.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), parsed by this code, but that script has no *, /, %, <<, >>, &, ^ or | in an expression, so the judged p1.c does not run this function; no C program can reach it without another linker script.

**Open.**  unreachable: its callers (tccld.c:579, 626, 645, 660, 675) are the *, /, %, <<, >>, &, ^, | branches of the linker-script expression parser; the judged link is a separate tcc call (tests/ir_tests/qemu/mps2-an505/Makefile:266, objects from the -c step at :260) with the fixed -T linker_script.ld (Makefile:226/240), which has none of these operators, and a program cannot bring its own script: a `#pragma comment(option, "-T...")` acts only on the -c compile, and files, quote includes, .incbin/.include are refused (review_pipeline.py:58). Not examined by a run: a coefficient that is non-zero but wraps to 0 (e.g. 2^32 * L in 32-bit addr_t) is read as no LOADADDR; contrived.

## `ld_parse_mul`

- hash: 4f07e5c1c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses primary { (* / %) primary }, returning the value and leaving the LOADADDR coefficient in expr_coef.

**Needs.**
1. `*` keeps linearity: coef = c1*v2 + c2*v1, and both non-zero is flagged.
2. / and % flag and zero the coefficient.
3. Division by zero is handled.
4. The local coef survives the primary call that clobbers expr_coef.

**Checked by.**
1. lines 572-574.
2. line 579-580.
3. line 581/583 skip the operation, so `x / 0` evaluates to x silently (GNU ld reports an error): NOTHING flags it; wrong script accepted, not found by a program.
4. coef read right after each primary (561, 568).

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 6 of 21 lines of ld_parse_mul ran; not: 564-569, 572-575, 579-584; same.

**Open.**  Division by zero silently yields the dividend.

## `ld_parse_add`

- hash: 186968d287
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses mul { (+ -) mul }, summing values and coefficients.

**Needs.**
1. coef follows the value for + and -.
2. The local coef survives the right operand.

**Checked by.**
1. lines 603-609.
2. local coef (594) and p->expr_coef read right after ld_parse_mul (604, 609).

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 12 of 14 lines of ld_parse_add ran; not: 608-609; same.

**Open.**  nothing.

## `ld_parse_shift`

- hash: 290e8e2705
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses add { (<< >>) add }; a shift of a LOADADDR term is marked non-linear and the coefficient becomes 0.

**Needs.**
1. `<<`/`>>` is recognised only with the second char in tok_buf[1].
2. Shift count < width of addr_t.
3. Operands with a coefficient set the nonlinear flag.

**Checked by.**
1. line 621; ld_next_token resets tok_buf[1] on every operator token.
2. NOTHING: `1 << 32` is UB in C with 32-bit addr_t, host dependent.
3. line 626.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 6 of 14 lines of ld_parse_shift ran; not: 623-631; same.

**Open.**  Shift count not checked. Same on lines 629/631.

## `ld_parse_and`

- hash: 467980d5b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses shift { op shift }, folding with the operator and flagging LOADADDR coefficients as non-linear.

**Needs.**
1. Operands with a coefficient set the nonlinear flag and the result coefficient is 0.
2. The right operand's coefficient is read before it is overwritten.

**Checked by.**
1. ld_expr_nonlinear_if.
2. the call is after the right operand is parsed, before the next iteration.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 6 of 10 lines of ld_parse_and ran; not: 643-646; same.

**Open.**  nothing.

## `ld_parse_xor`

- hash: ed0064f229
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses and { op and }, folding with the operator and flagging LOADADDR coefficients as non-linear.

**Needs.**
1. Operands with a coefficient set the nonlinear flag and the result coefficient is 0.
2. The right operand's coefficient is read before it is overwritten.

**Checked by.**
1. ld_expr_nonlinear_if.
2. the call is after the right operand is parsed, before the next iteration.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 6 of 10 lines of ld_parse_xor ran; not: 658-661; same.

**Open.**  nothing.

## `ld_parse_or`

- hash: fbe13f6209
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses xor { op xor }, folding with the operator and flagging LOADADDR coefficients as non-linear.

**Needs.**
1. Operands with a coefficient set the nonlinear flag and the result coefficient is 0.
2. The right operand's coefficient is read before it is overwritten.

**Checked by.**
1. ld_expr_nonlinear_if.
2. the call is after the right operand is parsed, before the next iteration.

**Tried.**  Reading only; the judge takes C programs and cannot feed a linker script to the parser, so no program was run. Verification (2026-12-09): every judged program links with tests/ir_tests/qemu/mps2-an505/linker_script.ld (-T), which tcc's own linker parses, so p1.c (a trivial program) runs it: 6 of 10 lines of ld_parse_or ran; not: 673-676; same.

**Open.**  nothing.

## `ld_parse_expr`

- hash: a216a54295
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Entry of a top-level linker-script expression: clears the LOADADDR/dot/coefficient state, then parses and returns the value (deciding: it is also called for nested ALIGN() arguments).

**Needs.**  1. The state describes only this expression, so it is reset on entry.
2. It must not be re-entered inside an enclosing expression that still needs that state.

**Checked by.**  1. lines 684-689.
2. NOTHING: ld_parse_primary (tccld.c:416) calls it for the ALIGN() argument, which wipes expr_has_loadaddr, expr_loadaddr_name, expr_uses_dot and expr_loadaddr_nonlinear gathered so far (the paren branch at 525 uses ld_parse_or for exactly this reason).

**Tried.**  Read only: the judge cannot feed a custom linker script (no host links bare-metal ARM). Verifier: out/v1.c runs this function (8 of 8 lines) through the default linker script, same.

**Open.**  Suspected, unproven by the judge: `sym = LOADADDR(.data) + ALIGN(4);` loses the LOADADDR (has_loadaddr=0, plain constant, no LMA added); `. + ALIGN(4)` inside a section loses expr_uses_dot so the symbol becomes absolute (section_idx -1); `LOADADDR(.a) | 1 + ALIGN(4)` clears the nonlinear flag. Fix: ALIGN should call ld_parse_or and restore expr_coef. Needs a script-level test.

## `ld_symbol_set_loadaddr`

- hash: 627bdd7807
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Records sym as LOADADDR(x)+addend when the expression is linear with coefficient 1, refuses other coefficients/nonlinear forms, and does nothing when it cancelled to 0.

**Needs.**  1. Only coef 1 and not nonlinear may be recorded.
2. The state read is that of the whole expression (see ld_parse_expr item 2).
3. val is the value with LOADADDR=0.

**Checked by.**  1. line 702.
2. NOTHING beyond ld_parse_expr's reset (see its card).
3. ld_parse_primary line 484 gives val=0 for LOADADDR.

**Tried.**  Read only; no script could be fed.

**Open.**  Coefficient is addr_t (unsigned): `coef != 1` with e.g. 2*LOADADDR is refused, fine; a coefficient wrapping to 1 (2^32+1 with 32-bit addr_t) is not reachable by literal sizes tried only on paper.

## `ld_parse_memory_attributes`

- hash: ad95630dec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses an optional `(rwxa!)` attribute list and returns the LD_MEM_* mask; `!` inverts the whole mask.

**Needs.**  1. Letters map to flags.
2. `!` inverts only the attributes after it (GNU ld semantics).
3. The list ends at ')' or EOF.

**Checked by.**  1. switch lines 738-759.
2. NOTHING: invert is global (line 765-766), so `(rw!x)` yields ALLOC only, not R|W plus not-X.
3. line 725.

**Tried.**  Read only; mask is not observable through a C program.

**Open.**  Deviation from GNU for `!` mid-list; unknown letters (i, l) are ignored. Not judged.

## `ld_parse_memory`

- hash: 9f9e384523
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `MEMORY { name (attrs) : ORIGIN = e, LENGTH = e ... }` into ld->memory_regions.

**Needs.**  1. Count below LD_MAX_MEMORY_REGIONS.
2. A slot is fully initialised (ld is zeroed by ld_script_init).
3. Duplicate names are not detected.

**Checked by.**  1. line 782.
2. ld_script_init memset.
3. NOTHING (find_memory_region returns the first).

**Tried.**  Read only.

**Open.**  A duplicate region name silently shadows; ld_expect errors on ':' are not propagated as -1 but are reported via tcc_error_noabort.

## `ld_parse_header_at`

- hash: 07a6ccdcd5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `AT(expr)` after a section header and stores the load address, rejecting LOADADDR inside it.

**Needs.**  1. Only an AT keyword starts it.
2. The expression holds no LOADADDR.
3. The closing ')' is consumed.

**Checked by.**  1. line 971.
2. line 978 (but ALIGN() inside AT() wipes the flag first: `AT(LOADADDR(.x)+ALIGN(4))` passes unrefused, see ld_parse_expr).
3. line 981.

**Tried.**  Read only.

**Open.**  Depends on the unproven ALIGN reset in ld_parse_expr.

## `ld_parse_entry`

- hash: 736f18f5f7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Parses `ENTRY(name)` and copies the name into ld->entry_point.

**Needs.**  1. Name fits entry_point.
2. Parentheses balanced.

**Checked by.**  1. line 1418.
2. lines 1413, 1424.

**Tried.**  Read only.

**Open.**  nothing

## `ld_script_init`

- hash: d2432047b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Zeroes the script and sets the two current indexes to -1.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `ld_script_cleanup`

- hash: 39d115fda8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees each output section's pattern array.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `ld_script_parse_string`

- hash: 1a58376094
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Top-level command loop over a script string: dispatches MEMORY, PHDRS, SECTIONS, ENTRY and skips other tokens.

**Needs.**  1. Each command parser advances at least one token.
2. The first error stops the loop.

**Checked by.**  1. each parser starts with ld_next_token.
2. `ret == 0` loop condition.

**Tried.**  Read only. Verifier (claude-opus-5-5): out/v1.c (a plain program) runs the other 14 functions through the default linker script (ld_script_parse), but not this one: its only callers are tests/unit/arm/armv8m/test_ld_script.c, so no judged program reaches it.

**Open.**  unreachable: no caller in source/ (grep 2026-12-10: only its definition tccld.c:1539 and prototype tccld.h:167; the linker reads scripts through ld_script_parse, tccld.c:1483); called only by the unit test tests/unit/arm/armv8m/test_ld_script.c, which no judged program builds. Unlike the fd variant (line 1483) it does not know OUTPUT_FORMAT etc., but skipping tokens is equivalent.

## `ld_script_find_memory_region`

- hash: c573766095
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the first region of that name or -1.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `ld_script_find_output_section`

- hash: 855bf8b132
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the first output section of that name or -1.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `ld_script_find_or_create_symbol`

- hash: 142b5cdee4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the named symbol, creating it undefined if absent; -1 when the table is full.

**Needs.**  1. Table bound checked.
2. All fields of a new slot set.

**Checked by.**  1. line 1619.
2. lines 1622-1629 (ld is zeroed; has_loadaddr, loadaddr_name[0] stay 0 from memset).

**Tried.**  Read only.

**Open.**  Callers at 493 (DEFINED) and 502 create symbols as a side effect of reading them; harmless since defined=0.

## `ld_pattern_matches`

- hash: 26305e5bb2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Cheap prefix rejection, then the glob match.

**Needs.**  1. prefix_len <= strlen of the literal head of pattern.
2. name is read only as far as it matches the pattern prefix.

**Checked by.**  1. set by ld_parse_section_pattern (not in this group).
2. loop stops at first mismatch, and a NUL in name mismatches the non-NUL pattern byte.

**Tried.**  Read only.

**Open.**  prefix_len correctness lives in the pattern parser, not read.

## `ld_find_output_section`

- hash: 2b9f34a5c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Output section index whose patterns (first) or exact name match, with the pattern index.

**Needs.**  1. First matching section wins in script order.
2. pat_idx is set only on success.

**Checked by.**  1. loops 1652-1672.
2. line 1649.

**Tried.**  Read only.

**Open.**  Pattern of a later section is not tried before an earlier section's exact name; GNU also goes in script order, so equal.

## `ld_section_should_keep`

- hash: ce4379568c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when some KEEP pattern matches the section name.

**Needs.**  none beyond ld_pattern_matches

**Checked by.**  trivial: a 'no' only allows GC of a matching section; the pattern flag is set by the parser

**Tried.**  none

**Open.**  nothing

## `ld_parse_primary`

- hash: 899531a985
- status: draft
- report: ld-align-arg-resets-outer-expr-state.md, ld-script-unary-not-align2-sizeof-addr-misparsed.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Parses one linker-script primary (number, `.`, ALIGN/ORIGIN/LENGTH/LOADADDR/DEFINED, symbol, parenthesised, `~x`, `-x`), returns its value and leaves the LOADADDR coefficient in p->expr_coef.

**Needs.**
1. Every token that starts a primary is consumed or diagnosed.
2. A nested expression (ALIGN argument) keeps the enclosing expression's LOADADDR / dot / nonlinear state.
3. p->expr_coef is the LOADADDR coefficient of the returned value (0 when none) on every path.
4. `~` of a LOADADDR-bearing operand marks the expression nonlinear.
5. A builtin that is not implemented (SIZEOF, ADDR) does not yield a silent 0.
6. ALIGN(a): a is a non-zero power of two.
7. A second, different LOADADDR section in one expression is marked nonlinear (name compare, lines 475, 513).
8. Unknown memory region / symbol in ORIGIN/LENGTH/DEFINED does not read out of range (idx checks).
9. Unary minus keeps the coefficient negated.

**Checked by.**
1. NOTHING (`!`, unary `+`: no branch, line 532-544).
2. NOTHING (line 416 calls ld_parse_expr, which resets, lines 684-689).
3. line 546 sets it on every path; inner ALIGN/ORIGIN paths leave coef 0.
4. line 536-537.
5. NOTHING (lines 450, 459).
6. NOTHING (line 418; ALIGN(0) gives 0, non-power-of-two gives a wrong mask).
7. lines 475, 513.
8. lines 427, 440, 503 (idx >= 0).
9. line 543.

**Tried.**  
- 2: `sym_a = LOADADDR(.data) + ALIGN(16)` links to 0x20000030, LOADADDR dropped (new bug, out/a1.ld).
- 1: `!0` gives 0 (GNU 1); `+3` gives 3 and `5 + +3` gives 8, both right by accident (the additive loop eats the `+`); ALIGN(x, y) is an error (new bug 2). (Opus: corrected, `+3` is 3, not 0.)
- 5: `SIZEOF(.text) + 4` = 4, `ADDR(.data)` = 0.
- 6: `ALIGN(0)` = 0 (not run through a section with a non-zero lc).
- Other forms worked: `~0 & 0xff` = 0xff, `-(-3)`, `2 - -3`, `ORIGIN(ram)+LENGTH(ram)`.

- Coverage (Opus): out/cov1.c links out/cov1.ld (the judge's mps2 script plus LOADADDR+ALIGN, ORIGIN/LENGTH, `~`, unary `-`, `()`, DEFINED, SIZEOF, ADDR, a LOADADDR-carrying symbol, `!`) through `#pragma comment(option, "-T...")`: same, 94 of 97 lines ran (not 476, 514, 537). The output does not read the script symbols, so the two bugs stay hand-linked evidence.

**Open.**  The judge's hosts do not link with a tcc script, so the wrong values have no judge verdict; the bug runs were armv8m-tcc by hand (about 20 scripts, not saved except a1.ld/a1.c). Not tried: LOADADDR of an undefined section, DEFINED on a symbol defined later, ld_symbol_set_loadaddr consumers, 64-bit addr_t shifts, ALIGN with a non-power-of-two argument, LOADADDR(.x) inside ALIGN.

## `ld_script_parse`

- hash: af42addd5f
- status: draft
- report: ld-toplevel-provide-overrides-definitions.md, ld-boundary-names-override-user-definitions.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Tokenises a linker script and fills the LDScript with memory regions, PHDRS, output sections, ENTRY and top-level symbol assignments; returns 0 or -1.

**Needs.**
1. Every top-level command that is not a plain `name = expr` is either parsed with its own semantics or skipped whole (PROVIDE, PROVIDE_HIDDEN, HIDDEN, ASSERT, EXTERN...).
2. Skipped parenthesised commands (INPUT, GROUP, ...) consume exactly to their matching `)`.
3. A failed parse (-1) is reported with an error and leaves no half-built entry visible to layout.
4. Symbol-table overflow (idx < 0) is reported, not silently dropped.
5. Numbers (hex, K/M/G suffix) tokenise to the right value, with no overflow of tok_buf.
6. Top-level assignment with LOADADDR is refused or resolved, never given a wrong address.

**Checked by.**
1. NOTHING
2. 1490-1501 (depth count); INCLUDE without parentheses is not covered (1486-1489)
3. 1520 (only for LOADADDR errors); the sub-parsers' errors are noabort and ret is propagated at 1469-1481
4. NOTHING (1513 has no else)
5. ld_next_token 190, 203 (buffer bound); K/M/G in 207-221 ok for small values
6. 1518 via ld_symbol_set_loadaddr 702

**Tried.**
1. out/t2.c: top-level `PROVIDE(vv = 5);` over an object-defined `vv` -> tcc -O0 prints garbage, hosts print 3 (new bug, toplevel-provide-overrides-definitions.md); control out/t8.c (the same PROVIDE as the first line inside SECTIONS) prints 3 (verifier, 2026-12-11; out/t6.c, the script without PROVIDE, is same).
- 1/5: out/t1.c, t3.c, t4.c, t5.c, t7.c (top-level PROVIDE of an undefined symbol, `big = 0x7fffffffK`, HIDDEN(...)) were rejected by the judge (host link fails or no `#ifdef __TINYC__`): they show nothing.
4. Not tried (programs would need 1000s of symbols).

**Open.**  Only 5 programs were judged. Not looked at: HIDDEN/ASSERT/EXTERN at top level beyond PROVIDE, INCLUDE without parentheses, suffix tokens such as `1K` inside MEMORY, the sub-parsers' own bodies beyond reading them. Weak: the parser's fall-through branches ran little.

## `ld_section_matches_pattern`

- hash: 78e2cb0a5b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 if the whole section name matches the glob pattern (`*` any run, `?` one char, everything else literal), else 0.

**Needs.**
1. Neither string is read past its NUL (every read is guarded by *p / *s).
2. A literal char matches only itself; mismatch returns 0 at once.
3. `?` consumes exactly one char, so it cannot match the empty remainder.
4. `*` matches any run, including empty and, via the recursive retry, every split point of s.
5. A trailing `*` matches any rest; consecutive `**` behave like one.
6. When s runs out first, only `*` may remain in p; when p runs out first, s must be empty.
7. Empty name matches only empty or all-star patterns.
8. Cost stays tolerable on adversarial patterns.
9. Pattern syntax equals what GNU ld accepts in scripts (`[..]` classes, `\` escape).

**Checked by.**
1. 1703 (loop cond), 1708, 1711, 1736, 1739
2. 1724, 1729-1731
3. 1703 (`*s` required to enter the loop), 1739 (`*p == '\0'`)
4. 1711-1716 (tries every suffix), 1708
5. 1708, 1736
6. 1736-1739
7. 1703 and 1736-1739
8. NOTHING (nested `*` backtracks O(n^k); no memo)
9. NOTHING (no `[]` or `\` handling; they match literally)

**Tried.**
8. out/g2.c: 30-char "aaa..." against `*a*a*a*a*a*a*a*b`, `a*a*a?a*`, `*?*?*?*a`: finished fast at that size, only the hit-path was exercised, same.
9. Not run: needs a linker script; judge only compiles C. The function is small enough to read for it.
2-7. out/g1.c: 8 names x 17 patterns (empty, `**`, `?*`, `*?`, `*a*b*`, `.t?xt`...), a copy of the function judged: same on all levels. The judge's line count is for the real function in tccld.c, which ran 11 of 23 lines in g1.c/g2.c (through the link of every judged program: literal match and mismatch paths); its `*` and `?` paths (1707-1717, 1721-1722) and 1731, 1737 ran only in the copy.

**Open.**  The real function in tccld.c ran only on the patterns of the harness link (literal paths, 11 of 23 lines); its `*`/`?` paths were exercised only through a judged copy. Callers (`ld_pattern_matches`, prefix_len logic, ld_find_output_section) not reviewed. The known report ld-boundary-names-override-user-definitions concerns other code. Weak: the function itself is correct for its glob subset; the only gaps are the missing `[]`/`\` syntax and worst-case time.

## `ld_parse_section_pattern`

- hash: 45d6a7b18d
- status: draft
- report: ld-section-pattern-question-mark-wildcard.md, ld-section-pattern-bare-star-dropped.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Parses a linker-script input-section clause `filepat(secpat...)` (with `SORT*` and `EXCLUDE_FILE`) and appends matching `LDSectionPattern` entries to output section `os`.

**Needs.**
1. `p` and `os` are non-NULL and `p->tok` is at the start of an input-section clause (`filepat` or `(`).
2. Every valid section pattern inside `(...)` — including bare `*`, patterns with `?` or `*`, and `.` — stays intact and gets `LD_PAT_GLOB` whenever `*` or `?` is present.
3. `SORT` / `SORT_BY_NAME` sets `pat->sort = 1` only within its `(...)`, while `SORT_NONE` must not sort by name.
4. `EXCLUDE_FILE(...)` must filter out matching input files (or diagnose if unsupported) and terminate on EOF.
5. Any leading file pattern before `(` must filter input files (or diagnose if unsupported).
6. Pattern strings fit `pat->pattern` (128 bytes) and `ld_add_pattern` allocation failures do not dereference NULL.

**Checked by.**
1. Callers (`tccld.c:1011, 1053, 1094`) pass valid `p, os`.
2. NOTHING for `?` and bare `*`:
   - `ld_is_name_char` (`tccld.c:144-147`) omits `'?'`, splitting `*(.mysec?)` into `".mysec"` + `'?'`, and line 949 checks only `strchr(pat->pattern, '*') != NULL`. See `ld-section-pattern-question-mark-wildcard.md` (`pat_qmark.c`, `o0`).
   - `ld_next_token` (`tccld.c:232-248`) emits `p->tok == '*'` for bare `*`, and line 944 checks only `LDTOK_NAME || '.'`, dropping `*` via line 957. See `ld-section-pattern-bare-star-dropped.md` (`pat_star.c`, `o0`).
3. Lines 920-928, 939-943, 950 track `sort_depth` for nested `(` / `)`. NOTHING for `SORT_NONE`: line 920 checks `!strncmp(p->tok_buf, "SORT", 4)` and sets `pat->sort = 1` for `SORT_NONE(...)` too (verified via CLI in `/tmp/`: `arm-none-eabi-ld` preserves `.arr.b` before `.arr.a`, `armv8m-tcc` sorts `.arr.a` before `.arr.b`).
4. NOTHING for file exclusion: lines 929-938 skip `( ... )` without recording any exclusion filter (`ld_cov.c` covers lines 931-936); `p->tok != LDTOK_EOF` exits on EOF and line 960 calls `ld_expect(p, ')')`.
5. NOTHING: lines 902-906 skip the leading file pattern without recording it.
6. Line 948 truncates via `pstrcpy` at 127 chars; line 947 checks `if (pat)`.

**Tried.**
- `out/ld_cov.c` (`DIR/judge`, `same`, 32 of 32 lines ran): covers `EXCLUDE_FILE(...)` and unknown punctuation inside `*(...)`.
- `out/pat_qmark_ctrl.c`, `out/pat_star_ctrl.c` (`DIR/judge`, `same`): controls for the two filed reports.

**Open.**
- `SORT_NONE` and `EXCLUDE_FILE` diffs against GNU ld were verified via CLI in `/tmp/` (`arm-none-eabi-ld` vs `armv8m-tcc`), because `judge` compares against hosts without a custom `.ld` script.

## `ld_parse_output_section_contents`

- hash: 670f702fdc
- status: draft
- report: ld-heap-start-ignores-align-after-unaligned-ram-end.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Parses statements inside a linker-script output section `{ ... }` (location-counter assignments, `KEEP`, `PROVIDE`/`PROVIDE_HIDDEN`, section patterns, and symbol assignments) into `os`, `p->ld->location_counter`, and `p->ld->symbols`.

**Needs.**
1. `p`, `p->ld`, and `os` are non-NULL, and `os->start_lc` records `location_counter` on entry.
2. Input-section statements beginning with a non-glob filename (e.g. `t.o(.mysec)`) or bare section reference must be parsed as section patterns rather than dropped.
3. `PROVIDE`, `PROVIDE_HIDDEN`, `HIDDEN`, and `sym = expr` assignments preserve visibility, mark `section_idx = -1` when neither `.` nor `LOADADDR` is read, propagate `ld_symbol_set_loadaddr` errors, and compute offsets/alignments that hold after layout.
4. Exhausting `LD_MAX_SYMBOLS` (128) in `ld_script_find_or_create_symbol` must report an error or consume `= expr` instead of leaving `= expr` tokens inside `{ ... }` or `PROVIDE(...)`.
5. Location counter updates (`. = expr`) maintain `os->current_offset = location_counter - os->start_lc` without corrupting adjacent statements on unsupported commands.

**Checked by.**
1. Lines 987, 1000; callers (`tccld.c:1202, 1347`) initialize `os` and `p->ld`.
2. NOTHING: line 1050 only calls `ld_parse_section_pattern` when `strchr(p->tok_buf, '*') || p->tok_buf[0] == '*'`; a non-glob filename like `t.o(.mysec)` enters `else` (1056) and hits the empty stub at lines 1085-1089 (`/* Reparse as pattern */`), dropping the section pattern (verified via CLI in `/tmp/`: `arm-none-eabi-ld` places `.mysec` in `.bss`, `armv8m-tcc` drops it as an orphan).
3. Lines 1014-1049 (`PROVIDE`, `PROVIDE_HIDDEN`), lines 1035/1073 (`ld_symbol_set_loadaddr`), lines 1041/1079 (`!p->expr_uses_dot && !p->expr_has_loadaddr`). NOTHING for `HIDDEN(sym = expr)`: `"HIDDEN"` enters `else` (1056), skips `(`, and parses `sym = expr` as `LD_SYM_GLOBAL`. See `ld-heap-start-ignores-align-after-unaligned-ram-end.md` for parse-time `. = ALIGN(n)` offset loss in NOLOAD sections.
4. NOTHING: lines 1022 and 1064 check `if (idx >= 0)` without consuming `= expr` or diagnosing overflow when `idx == -1`.
5. Lines 991-1004 handle `. = expr`; unsupported tokens are skipped at line 1098.

**Tried.**
- `out/ld_cov.c` (`DIR/judge`, `same`, 64 of 66 lines ran): covers `KEEP`, `PROVIDE_HIDDEN`, `PROVIDE`, `*`, `*pat`, absolute `PROVIDE`/assignment, `. = expr`, and `;`.

**Open.**
- Lines `1036, 1074` (error return on nonlinear `LOADADDR()`) were not tested under `judge`.
- Non-glob input-file patterns (`t.o(.mysec)`) require linking `.o` files (multi-file CLI), so verified via CLI in `/tmp/` rather than single-file `judge`.

## `ld_script_add_standard_symbols`

- hash: 91e37df842
- status: draft
- report: ld-boundary-names-override-user-definitions.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Pre-registers the 20 standard boundary symbol names (`__bss_start__`, `end`, `_etext`, etc.) into `ld->symbols` after linker-script parsing.

**Needs.**
1. `ld` is non-NULL.
2. `ld->symbols` has capacity (`LD_MAX_SYMBOLS = 128`) for all 20 names not already in the script, or overflow is diagnosed.
3. Pre-registering these names must not cause `ld_update_symbol_values` / `ld_apply_symbols` to overwrite user object definitions or top-level script assignments of those names.

**Checked by.**
1. Caller `source/obj/tccelf_ld.c:658` passes `s1->ld_script` after `ld_script_parse`.
2. NOTHING: line 1829 ignores the `-1` return value of `ld_script_find_or_create_symbol` when `LD_MAX_SYMBOLS` (128) is reached.
3. NOTHING: adds all 20 names unconditionally with `defined = 0, section_idx = -1`, and `ld_update_symbol_values` (`tccelf_ld.c:1033-1081`) overwrites user variables and top-level assignments of those names; see `ld-boundary-names-override-user-definitions.md`.

**Tried.**
- `out/t_base.c` (`DIR/judge`, `same`, 4 of 4 lines ran).

**Open.**
- Overflow when a script already defines > 108 symbols before `ld_script_add_standard_symbols` runs was not tested.
