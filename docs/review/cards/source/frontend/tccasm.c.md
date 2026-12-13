# source/frontend/tccasm.c

## `asm_instr`

- hash: 6be719be64
- status: draft
- report: entry-store-ignores-asm-output-in-entry-block.md, asm-output-narrow-lvalue-stored-as-word.md, asm-goto-output-not-stored-on-jump-edge.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites+reports

**Says.**  Parses an asm statement and its operands, then records it as ASM_INPUT / INLINE_ASM / ASM_OUTPUT (or, for
system instructions at -O1+, as an internal call), or without IR assembles it directly.

**Needs.**
1. Every value the asm reads, including the address of an output that is written through a pointer, is a use before INLINE_ASM.
2. Every output is a def or store after INLINE_ASM, of the operand's own width (char, short, bit-field).
3. Passes treat the asm output and a "memory" clobber as a memory write.
4. A memory-constraint operand stays an lvalue with an address, for every memory constraint letter.
5. The saved operand's address vreg still exists at code generation.
6. Flag and jump-chain input values become 0/1 before the next operand's code.
7. With `asm goto`, outputs are valid on the jump edges as well as on fall-through.
8. `asm goto` target labels are real CFG edges for every pass.
9. The machine-call rewrite keeps operand order, width and memory effects.
10. Operand and label count stay within MAX_ASM_OPERANDS.

**Checked by.**
1. 2149, 2217-2222
2. NOTHING for width: 2230 passes the lvalue on, and the store emitted for it is a word `str` (asm-output-narrow-lvalue-stored-as-word.md)
3. NOTHING in this function (marker only, 2230); left to each pass
4. 2200-2210 marks the operand, but parse_asm_operands 1959 exempts only 'm' from gv, so "Q" is lost (see Open)
5. NOTHING (open report asm-memory-operand-loses-its-address.md)
6. 1967-1970
7. NOTHING: 2228-2230 puts the outputs only after INLINE_ASM (asm-goto-output-not-stored-on-jump-edge.md)
8. 2082-2097 records them; the passes are not checked here (many open asm-goto reports)
9. 2171-2191; asm_machine_call_name was not read
10. 1908, 2061

**Tried.**
- 2: s1.c (bf), nar.c, mc2.c judged o0 (wrong at -O0; nar and s1 also at -O1/-O2) -> asm-output-narrow-lvalue-stored-as-word.md;
  disassembly of ch.c and bf.c shows a word `str` at -O0 and -O2. s1.c's `arr` line also differs at -O1 (3031): the
  known entry-store bug (right with TCC_DISABLE_PASS=entry_store).
- 3: o1.c judged hit, right with TCC_DISABLE_PASS=entry_store (docs/bugs/entry-store-ignores-asm-output-in-entry-block.md); h1.c output in a non-entry block: same; mc.c "memory" clobber: same.
- 4: q4.c fails to build at -O0 (`undefined symbol 'r0'`); m1.c ("o" constraint) fails with "unknown constraint 'o'"; q2.c at -O1 loads *p, then assembles `ldr r0, r0` as a pc-relative load.
- 7: g1.c (local output), g2.c (global output) judged o0: the output is lost on the jump -> asm-goto-output-not-stored-on-jump-edge.md.
- 9: mc3.c array, global and pointer outputs in a loop: same. mbf.c bit-field output keeps its neighbours at -O2.
- 1, 6: s1.c, o1.c, h1.c pointer outputs and `&&` input: no difference attributable to these (attacked, not guarded).

**Open.**
The narrow/bit-field output and asm-goto output defects are filed in this pack (reports above). Not filed (verdict
"error", tcc rejects valid code rather than miscompiling):
- A "Q" input `*p` is turned into a value by parse_asm_operands (out/q4.c, out/q2.c); "o" is an unknown constraint (out/m1.c).
Not run: lines 2245-2289 (non-IR path), check_only labels 2084-2086, backward `asm goto` label_jind. Not read: asm_machine_call_name,
asm_check_constraints, tcc_ir_asm_add.

## `asm_parse_directive`

- hash: cb545d905a
- status: draft
- report: asm-balign-zero-crashes-compiler.md, asm-set-to-later-label-evaluates-to-zero.md, asm-org-thumb-function-symbol-off-by-one.md, asm-previous-ignores-text-data-bss.md, asm-elseif-and-other-if-forms-misassembled-in-skipped-block.md, asm-type-function-then-c-declaration-redefinition.md, asm-align-omitted-fill-and-max-skip-rejected.md, asm-section-entsize-group-args-rejected.md, asm-org-fill-argument-rejected.md, asm-macro-default-arguments-rejected.md, asm-common-gas-directives-unknown.md, asm-file-directive-breaks-later-strings.md, asm-nested-macro-endm-not-found.md, asm-type-hash-function-rejected.md, asm-long-symbol-plus-constant-rejected.md, asm-macro-arg-not-substituted-in-string.md, asm-balign-pads-code-with-zeros.md, asm-nested-rept-endr-not-found.md, asm-popsection-wrong-section-prev-pointer-not-stack.md, asm-int-expr-truncates-sizes-and-counts.md, asm-data-text-subsection-number-end-of-line-expected.md, asm-global-non-identifier-segfault.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: reports

**Says.**  Consumes one assembler directive and applies it: emits bytes/relocations at `ind`, switches sections, changes symbol attributes, or controls macro/rept/conditional expansion.

**Needs.**
1. Alignment padding is never negative, for every accepted `n` (0 included).
2. Every GAS operand form of an accepted directive is parsed to the end of the line.
3. A symbol assigned by `.set`/`=` gets the expression's value, also when its symbol is defined later.
4. `.org` measures a symbol's offset without the Thumb bit and never moves backwards.
5. `.previous` returns to the section left by the last switch of any kind.
6. `.popsection` returns to the section of the matching push.
7. Skipping a conditional block stops at its own `.else`/`.endif`, whatever conditional forms are nested or chained.
8. `.type`/`.globl`/`.weak` leave the symbol usable by the C code that declares it before or after.
9. A new section gets the flags and type GAS would give it from the arguments or the name.
10. Data directives emit the operand's value at the directive's width, with a relocation for a symbol, or an error.
11. A NOBITS section gets no bytes but `ind` advances by the size.
12. `.rept`/`.macro` collect the body up to the matching terminator.
13. `.incbin` writes the requested bytes at `ind` of the current section.
14. The directives GAS programs commonly use are recognised.
15. A directive leaves the lexer flags as it found them.
16. Padding that can be executed has no effect (nop in code).

**Checked by.**
1. NOTHING for `.balign 0` (695 accepts it; 697 computes a negative size). Report.
2. NOTHING (679, 710-714, 931-933, 867-877, 1162-1168). Reports.
3. NOTHING (598-603 in set_symbol). Report.
4. 929 (backwards); Thumb bit NOTHING (927). Report.
5. NOTHING (only 1170). Report.
6. NOTHING: open report asm-popsection-wrong-section-prev-pointer-not-stack.md.
7. 649-657 for `.if/.ifdef/.ifndef` only. Report.
8. NOTHING for `.type %function` followed by a C declaration (1099-1100). Report.
9. NOTHING: 1133, 1157-1160 use only the `w`/`x` letters, and the section type argument is skipped (1167).
10. 753-769, 978: word/quad/short/byte paths; `sym + constant` NOTHING (756 -> gen_expr32). Report. Widths over 32 bits: open report asm-int-expr-truncates-sizes-and-counts.md.
11. 716, 752; strings and `.fill` through g(), with no test here (v_bss.c: same).
12. `.macro` 883; `.rept` 836; nesting: open report asm-nested-rept-endr-not-found.md, `.macro` in `.macro` NOTHING (883). Report.
13. 1372-1381, 1390.
14. NOTHING (`.zero`, `.2byte`, `.4byte`, `.comm`, `.local`, `.equ`, ...). Report.
15. NOTHING for `.file` (1020 clears PARSE_FLAG_TOK_STR and never restores it). Report. `.macro` restores its flag (902).
16. NOTHING (709, 722): open report asm-balign-pads-code-with-zeros.md.

**Tried.**
- 9: `.section .data.mine` without flags: object flags are `A` (GNU as: `WA`), but a write from C worked on QEMU; `.noinit,"aw",%nobits` comes out PROGBITS. No wrong output seen, so no report.
- 14: m.c, v_comm.c, v_local.c: error (report).
- 2: `.type f, #function` (v_typehash.c): error (report).
- 11: `.fill` and `.asciz` in `.bss` (v_bss.c): same.
- 12: nested `.macro` (v_nmac.c): error (report).
- 10: `.long tab_x + 4` (v_addend.c): error (report).
- 9: l.c (`.section .data.mine` without flags): tcc prints `7` as it should; the o0 is the program's own `\\n` in the printf text, not a bug.
- 15: `.file` then `.asciz` (v_file.c): error; `.file` then `.ident` (v_file2.c): compiler crash (report).
- 10, 12, 13: `.fill`, `.rept`, `.string`/`.ascii`/`.asciz`, `.quad`, `.hword`, `.ident`, `.size`, `.weak`, `.hidden`, `.pushsection`/`.popsection`, `.macro` with `.if`/`.else` (v_cov.c): same (258 of 445 lines ran).

**Open.**
- The whole function was read. No program ran: `.incbin` (1305-1392), `.symver`, the x86 and RISC-V cases, `.text N` subsections (1011, open report), the `.fill` range errors.
- `.incbin` (13): skip and count by reading only.
- Emission in a dry run or under nocode_wanted: 716-725 and 752 test neither; `ir/codegen.c` skips INLINE_ASM in the dry run, by reading only.
- `.space` of thousands of bytes between a literal load and its pool: see asm-literal-pool-not-flushed-before-large-inline-asm.md.
- `.fill` with a negative repeat is a hard error here, a warning in GNU as.

## `tcc_assemble_internal`

- hash: 598bcf8998
- status: draft
- report: asm-macro-arg-not-substituted-in-string.md, asm-thumb-func-consumed-by-assignment.md, asm-macro-substitutes-bare-identifier.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.** Assembles the token stream up to EOF statement by statement (comment, directive, local label, label, assignment, macro expansion by recursion, opcode) and restores `parse_flags`.

**Needs.**
1. `parse_flags` is restored on return, and a recursive call keeps the preprocess setting.
2. A `#` statement is skipped up to the end of line, `;` included.
3. A numeric local label defines the same number that `Nb`/`Nf` look up.
4. After a label or assignment the rest of the line is parsed as a new statement.
5. A label or assignment defines exactly that symbol with that value.
6. Macro arguments are split as GAS splits them, and a wrong count is diagnosed.
7. Exactly the `\arg` references of the body are replaced, all of them.
8. The expansion runs to its end and the caller's token stream resumes after the invocation line.
9. A statement ends at `;` or end of line, otherwise an error.

**Checked by.**
1. 1450, 1610, 1585 (errors leave through `tcc_error`).
2. 1467-1468.
3. 1479-1483 for decimal numbers. `asm_expr_unary` reads references in base 0, but GNU as rejects leading-zero labels, so valid programs agree.
4. 1486, 1498, 1503.
5. NOTHING for a pending `.thumb_func` on an assignment (report).
6. 1526-1541 for comma-separated arguments. NOTHING for GAS space separation, defaults and `:req` (these end in errors).
7. NOTHING: strings (report), bare identifiers (report).
8. 1584-1586, 1595-1596.
9. 1605-1606.

**Tried.**
- 5: `.thumb_func; K = 4` gives 5 (out/tf.c, o0).
- 6: empty argument, argument `+2`, `1+2*3`, `(4)`: same (out/empty.c), mix.c matches GAS semantics.
- 7: `.asciz "\val"` gives the wrong bytes (out/str.c, o0).
- 3: `010:` with `010b` differs (out/oct.c), discarded because GNU as rejects it.
- 8: recursive macro under `.if`, macro in `.rept`, two on one line, local labels inside expansions: same (out/num.c, out/misc.c). out/mix.c's `o0` was my wrong expected value (`1f` binds to the label inside the macro), not a bug.
- 2, 4: `x: # a ; ...`, `7: ; z:`, `.set` and `=` followed by `;`: same (out/hash.c).

**Open.** Standalone `.S` input (`do_preprocess`, line 1454) was not run. `tcc_debug_line` with `-g` was not checked. Error recovery with `parse_flags` and the token stack after `tcc_error` inside a macro was not checked. out/misc.c first hit the known nested `.rept` report.

## `asm_expr`

- hash: f80efe2c72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper: parse a GAS expression (value, one symbol, pcrel flag) via asm_expr_cmp.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial).

**Tried.**  nothing

**Open.**  nothing

## `asm_int_expr`

- hash: 55958469b5
- status: draft
- report: asm-if-condition-truncated-to-int.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses an expression and returns its value as int, error if it has a symbol.

**Needs.**  1. The value fits in int (callers use it as a count, a size or an `.if` truth value).
2. No symbol part remains.

**Checked by.**  1. NOTHING (line 521 narrows uint64_t to int).
2. line 519-520.

**Tried.**  1. `.if 0x100000000`: judged `o0` (out/p1.c), new bug asm-if-condition-truncated-to-int.md.

**Open.**  pcrel flag is not checked, but a pcrel value keeps its sym so line 519 rejects it.

## `asm_new_label1`

- hash: ae6357ed66
- status: draft
- report: asm-thumb-func-consumed-by-assignment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Defines (or redefines) label LABEL in section SH_NUM at VALUE, applying a pending .thumb_func and the Thumb bit.

**Needs.**  1. Redefinition only of .set/extern symbols or local labels.
2. A pending .thumb_func goes only to a label, not to an assignment.
3. A function symbol gets bit 0.

**Checked by.**  1. lines 536-543.
2. NOTHING (known report).
3. lines 556-572.

**Tried.**  2. known: asm-thumb-func-consumed-by-assignment.md.

**Open.**  Local-label (is_local==1) redefinition path through goto new_label not run (41-542 not reached).

## `asm_new_label`

- hash: 0014083622
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Defines a label at the current section and offset `ind`.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial).

**Tried.**  nothing

**Open.**  nothing

## `set_symbol`

- hash: 15c4082405
- status: draft
- report: asm-thumb-func-consumed-by-assignment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Handles `label = expr`: defines LABEL as a constant or symbol+offset in the symbol's section.

**Needs.**  1. Value is expression value plus the base symbol's value (a Thumb function bit is included in st_value).
2. A pcrel expression is not representable.
3. No pending .thumb_func.

**Checked by.**  1. line 594-598 (asm_sym_offset not used, so a function base carries bit 0 into the assigned value).
2. NOTHING (pcrel is dropped).
3. NOTHING (known report).

**Tried.**  2. Not run by Sonnet; verifier's out/p5.c (`.set five, 5` / `.set six, five + 1`) `same`, 9 of 10 lines. (`.equ` is not a known directive in tcc: "known instruction expected".)

**Open.**  `x = func + 4` gives the Thumb bit in x; GAS does the same for a function symbol, so not claimed. Not tested.

## `use_section1`

- hash: 31338a8c7b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Switches the current section, saving the offset of the old one and loading the new one.

**Needs.**  1. Old section's data_offset is stored from `ind`.

**Checked by.**  1. line 605.

**Tried.**  nothing

**Open.**  nothing

## `use_section`

- hash: ae85d13bab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Switches to the section named NAME (created if absent).

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed (trivial).

**Tried.**  nothing

**Open.**  nothing

## `push_section`

- hash: 29120b631f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Saves the current section in the new section's `prev` and switches to it.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  out/g3.c (verifier): `.pushsection`/`.popsection` in a top-level asm, all lines ran, output correct.

**Open.**  Same-section re-push and nesting are the known pop report's class (the `prev` pointer is not a stack).

## `pop_section`

- hash: e43884d70f
- status: draft
- report: asm-popsection-wrong-section-prev-pointer-not-stack.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Switches back to the current section's `prev` and clears it.

**Needs.**  1. `prev` is the section saved by the most recent push.
2. A push exists.

**Checked by.**  1. NOTHING (open report asm-popsection-wrong-section-prev-pointer-not-stack.md). 2. line 627.

**Tried.**  Known report, not reproduced. out/g3.c (verifier): a matched push/pop ran 6 of 7 lines, output correct.

**Open.**  nothing

## `asm_skip_conditional`

- hash: f68e4d7f9e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Skips a not-taken branch to its `.endif` (or to a matching `.else`), counting nested .if/.ifdef/.ifndef.

**Needs.**  1. Every conditional opener that the directive parser knows is counted.
2. EOF is an error.

**Checked by.**  1. lines 644-651; the parser handles only if/ifdef/ifndef (lines 1283-1285), so complete.
2. line 642.

**Tried.**  Nested if/else in taken and untaken branches: out/p3.c `same`.

**Open.**  Line 643 (EOF error) not run.

## `tcc_assemble`

- hash: 1a80123367
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Assembles the current file with text as default section and flushes the section offset at the end.

**Needs.**  1. The section offset is stored at the end.

**Checked by.**  1. line 1627.

**Tried.**  nothing

**Open.**  nothing

## `tcc_assemble_inline`

- hash: 2a06acd430
- status: draft
- report: asm-inline-text-error-reported-at-function-end.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Assembles an inline asm string by opening a buffer, running the assembler and restoring lexer state.

**Needs.**  1. Lexer idnum and macro state restored on every exit.
2. Error path restores via asm_inline_recover.

**Checked by.**  1. lines 1662-1666.
2. asm_inline_recover.

**Tried.**  Rework 2026-12-10: out/rw_asmerr.c (diag mode, an unknown mnemonic) ran its error exit: 13 of 19 lines, the normal tail 1659-1667 not; asm_inline_recover then put the state back, `same`. out/rw_asmline.c: `o0`, the text error is reported at the function's closing brace (assembly runs at codegen, codegen.c:1373, with the lexer line at the end of the body): asm-inline-text-error-reported-at-function-end.md.

**Open.**  nothing

## `asm_inline_recover`

- hash: a4a6426a96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  After an error in inline asm text, closes the :asm: buffers and restores lexer state.

**Needs.**  1. Saved values still valid.

**Checked by.**  1. statics set in tcc_assemble_inline.

**Tried.**  Rework 2026-12-10, the judge's diag mode (compiles failing programs against `expect-error` comments): out/rw_asmerr.c (an unknown mnemonic in an asm statement, then a C error in a later function) ran it, 11 of 12 lines (not 1676, the early return), `same` at every level: the later function's error is still reported, the C parse resumes. out/rw_asmline.c is `o0`: the asm text error is reported at the function's closing brace, not the asm statement's line (report asm-inline-text-error-reported-at-function-end.md; the cause is codegen-time assembly, not this function).

**Open.**  The early return (line 1676, `asm_inline` already clear) did not run.

## `find_constraint`

- hash: 608147f7a0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Parses an operand reference (`N` or `[name]`) and returns its index, or -1.

**Needs.**  1. Digit string does not overflow int.
2. Index in range.

**Checked by.**  1. NOTHING (line 1703 overflows for a long digit string; only invalid input).
2. line 1706.

**Tried.**  1. Invalid-input only; verifier's out/p5.c (`=&r`, `+r`, named `[res]` operands) `same`, 20 of 24 lines.

**Open.**  Not run by any program.

## `subst_asm_operands`

- hash: 94f9ee4850
- status: draft
- report: inline-asm-arm-q-r-h-operand-modifiers-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Copies the asm template, replacing `%N`/`%[x]` with the operand text.

**Needs.**  1. Modifier letters valid for the target.
2. Operand index valid.

**Checked by.**  1. NOTHING (known report: %Q/%R/%H rejected).
2. line 1766-1767.

**Tried.**  1. known: inline-asm-arm-q-r-h-operand-modifiers-rejected.md. Verifier's out/p5.c (positional and named operands) `same`, 23 of 31 lines.

**Open.**  Not run by my programs.

## `asm_macro_find`

- hash: e84d36aa72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the asm macro with token NAME from the global list, or NULL.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, its lines ran.

**Open.**  nothing

## `asm_macros_free`

- hash: 4b79528ef1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees every macro body and node and empties the list.

**Needs.**  none beyond the types (each body freed once; list nodes malloc'd)

**Checked by.**  trivial

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, its lines ran.

**Open.**  nothing

## `tcc_asm_cleanup`

- hash: 9742f577ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees macros and clears the static last_text_section when a TCCState dies.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, its lines ran.

**Open.**  nothing

## `asm_get_prefix_name`

- hash: ab47c572c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Interns PREFIX followed by decimal N as a token.

**Needs.**  1. result fits buf (prefix <= ~50 chars)

**Checked by.**  1. snprintf truncates safely; callers pass "L.."/"LG."

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, its lines ran.

**Open.**  nothing

## `asm_get_local_label_name`

- hash: bac4871501
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Token of the local-label name `L..N`.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, its lines ran.

**Open.**  nothing

## `asm2cname`

- hash: 8ab332b8d3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps an asm label token to the C-table name: drops the leading `_`, or prepends `.` (addeddot) when no `_` and no `.`, if leading_underscore.

**Needs.**  1. name fits newname[256]
2. mapping is injective enough that two asm names do not collide

**Checked by.**  1. NOTHING (snprintf truncates silently; a >255-char asm label is truncated and could collide)
2. tcc_state->leading_underscore is 0 on the ARM Thumb target, so the function returns v at once

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`: 4 of 14 lines, the early return. 1. a >255-char label needs leading_underscore, which this target never sets: not reachable here

**Open.**  x86_64 build with leading_underscore not tried

## `asm_label_c_sym`

- hash: 8843c18449
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the file-scope C symbol with asm label LABEL (non-asm, a function or object).

**Needs.**  1. only real file-scope symbols returned

**Checked by.**  1. tests sym_scope, v range, !IS_ASM_SYM, FUNC or VT_SYM

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, 4 of 6 lines (not 127-128).

**Open.**  walk of global_stack only; a C symbol with an asm label not run

## `asm_label_find`

- hash: 22c059a61b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the visible symbol for asm name V (static or file scope), else the C symbol with that asm label.

**Needs.**  1. block-scope non-static C symbols skipped
2. v mapped by asm2cname

**Checked by.**  1. line 138 loop
2. line 136

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, 8 of 9 lines (not 139).

**Open.**  nothing

## `asm_label_push`

- hash: c94d9a18c7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pushes a global asm symbol (VT_ASM|EXTERN|STATIC) for V, remembering the asm label when a dot was added.

**Needs.**  1. v mapped by asm2cname
2. addeddot records original

**Checked by.**  1. line 147
2. lines 152-153

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, its lines ran.

**Open.**  nothing

## `get_asm_sym`

- hash: 3d29d24a95
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the asm symbol NAME or creates one, copying csym->c if given.

**Needs.**  1. csym->c copied only for a newly created symbol

**Checked by.**  1. line 170-174

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, 6 of 7 lines (not 174, the csym copy).

**Open.**  a found symbol ignores csym by design; nothing run

## `asm_section_sym`

- hash: b303beee96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the `L.<section>` label symbol, defining it at offset 0 of SEC if missing.

**Needs.**  1. label name fits buf[100]
2. a clashing user label `L.name` is reused

**Checked by.**  1. NOTHING (snprintf truncates; section names > 97 chars)
2. NOTHING

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, all 5 lines (the `.` label path). 1. only via a long section name: not tried
2. user label L.text then `.` arithmetic would use its offset: not tried

**Open.**  pcrel use of '.' with a user-defined L.<sec> label

## `asm_sym_offset`

- hash: 7945fd83de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Value of a label for subtraction, with Thumb bit 0 removed for STT_FUNC on ARM.

**Needs.**  1. only STT_FUNC carries bit 0

**Checked by.**  1. line 320 tests the type; data labels keep st_value as is

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same` (data labels only; not 321, the STT_FUNC branch).

**Open.**  a non-FUNC symbol in Thumb code with bit 0 set (via .thumb_func before label with .type object) not tried

## `asm_expr_prod`

- hash: 06a15d3204
- status: draft
- report: asm-expr-signed-div-mod-evaluated-unsigned.md, asm-expr-shift-count-out-of-range.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Evaluates `* / % << >>` of two assembler operands on `uint64_t` values and rejects label operands.

**Needs.**  1. Neither operand has a symbol.
2. Divisor is not zero for `/` and `%`.
3. `/` and `%` are signed as in GAS.
4. A shift count is below 64.

**Checked by.**  1. line 339. 2. lines 347, 355. 3. NOTHING (open report asm-expr-signed-div-mod-evaluated-unsigned.md). 4. NOTHING.

**Tried.**  Shift by 66: `mov %0, #(1 << 66) + 5` gives 9, GAS gives 5 (out/g2.c, o0): new report asm-expr-shift-count-out-of-range.md.

**Open.**  `>>` logical matches GAS; INT64_MIN / -1 is not reachable while the division is unsigned.

## `asm_expr_logic`

- hash: c1c1e0d173
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Evaluates `& | ^` over products; label operands rejected.

**Needs.**  1. no label operand

**Checked by.**  1. line 383

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, 19 of 20 lines.

**Open.**  bitwise ops are sign-agnostic: nothing wrong found

## `asm_expr_cmp`

- hash: c691279b6c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Evaluates `== != < >= <= >` signed, then negates the result to GAS -1/0.

**Needs.**  1. no label operand
2. signed compare
3. result -1/0
4. the range test at 476 only admits tokens of the set

**Checked by.**  1. line 480
2. int64_t casts lines 491-500
3. line 506
4. line 476 (range admits Nset/Set/ULE... which hit `default`: v -> -v of the unchanged left value; the lexer never yields them in asm)

**Tried.**  out/t2.c (verifier: .macro, numeric local label, label differences, `* / % << >> & | ^ >`): judge `same`, 13 of 31 lines; t1.c `(-7)<2` gives -1 like gas.

**Open.**  (-7)<2 gives -1, equal to gas in t1.c

## `asm_check_operands`

- hash: 3d5b056fb6
- status: draft
- report: inline-asm-arm-q-r-h-operand-modifiers-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Reports errors for bad constraints and `%` references in the asm text without generating code.

**Needs.**  1. Its modifier letters match those subst_asm_operands accepts.
2. Reference index is below operands + labels.

**Checked by.**  1. NOTHING: the Q/R/H modifiers are rejected here (open report). 2. line 1823 via find_constraint.

**Tried.**  Known report met; no program spent. out/g3.c (verifier) ran 13 of 17 lines, output correct.

**Open.**  `%` at end of string: str steps onto NUL, find_constraint returns -1, error; fine.

## `tcc_asm_emit_inline`

- hash: 667d797ec2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Loads inputs, substitutes operands in the text, assembles it and stores outputs; a section change in the text is undone with a warning.

**Needs.**  1. Operands and string are non-NULL.
2. The section after the assembly is the one before.
3. The text's own register/stack effects are accounted for by the caller.

**Checked by.**  1. lines 1840-1843. 2. lines 1866-1872. 3. caller (IR codegen).

**Tried.**  out/g3.c (verifier) ran 19 of 23 lines, output correct.

**Open.**  Output stores of narrow lvalues are the open report asm-output-narrow-lvalue-stored-as-word.md (in asm_gen_code, not here).

## `maybe_substitute_inline_const_arg`

- hash: 1c74eda428
- status: draft
- report: inline-body-writes-ident-misses-parenthesised-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Replaces a local-variable operand by the recorded constant of an inlined call argument.

**Needs.**  1. The slot (vreg, offset) is the parameter's slot.
2. The body never writes or takes the address of the parameter.

**Checked by.**  1. line 1889. 2. NOTHING here: the recording side in call.c checks it, with the open report on parenthesised writes.

**Tried.**  Known report; not run. out/g3.c (verifier): always_inline body with constant arguments as asm inputs, 8 of 9 lines ran, output correct.

**Open.**  nothing

## `asm_global_instr`

- hash: 1ceab43095
- status: draft
- report: asm-global-non-identifier-segfault.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: reports

**Says.**  Assembles a top-level asm() string in the text section.

**Needs.**  1. Section state is restored after the asm.
2. The text ends with ';'.

**Checked by.**  1. NOTHING: a `.section` left in force carries into later C code, as GAS does too. 2. line 2304.

**Tried.**  out/g1.c: `.section .mydata` then a function: gcc also puts the function there (rc 139 on gcc): not a bug. out/g3.c (verifier): 14 of 15 lines ran, output correct.

**Open.**  nothing

## `asm_expr_sum`

- hash: 090c9a7419
- status: draft
- report: asm-sym-minus-dot-emitted-as-abs32-pcrel-ignored.md, asm-forward-label-difference-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Parses `a + b` / `a - b` chains over asm_expr_logic operands into one ExprValue (value, at most one symbol, pcrel flag), folding same-section label differences.

**Needs.**
1. `sym + sym` is refused (only one symbol is stored).
2. `+` keeps the symbol of whichever operand has one, and its pcrel flag.
3. `a - a` (same symbol) gives 0 with no symbol.
4. `x - sym` with e2.sym undefined/unknown is refused or evaluated correctly (also forward labels).
5. `sym1 - sym2` both defined in one section gives the constant offset, Thumb bit 0 excluded.
6. `sym - label_in_current_section` yields a PC-relative value that downstream emits as a PC-relative reloc.
7. v arithmetic is done in a type that matches GAS (64-bit, wrap).
8. `e2.sym` set to NULL after pcrel is not reused (line 455).

**Checked by.**
1. line 416-417.
2. line 419-420 for sym; pcrel NOTHING.
3. line 431-434.
4. line 441-442 (refuses; too strictly for forward labels: report).
5. line 443-448, asm_sym_offset 317.
6. NOTHING (pcrel is set at 454 and never read on ARM, only x86_64-asm.c gen_expr32 reads it: report).
7. line 418, 424 (uint64 wrap, no UB for addr_t unsigned; not checked further).
8. line 455 has no effect (e2 is a local copy); harmless.

**Tried.**
- 6: out/d2.c, c2.c (o0), c1.c, b1.c, c3.c, d1.c (error "non-zero addend on REL architecture"): `ro - .` emits an absolute reloc (report asm-expr-sym-minus-dot-pcrel-flag-unused.md).
- 5: out/a1.c (o0, verifier): `ext - .` with ext and the slots both in .data is folded to the right constant (its last three lines agree); the first four lines print `ext - slot`, which depends on where tcc places the C global against the asm data: a layout difference, not a bug.
- 2: out/d1.c (pcrel through `+`) could not discriminate: `+ const` already fails the addend check.
- 4: out/a2.c, a3.c: forward label difference rejected (reported).
- 3,5: out/b2.c: label differences, `(b-a)-(b-a)`, `. - b` agree with hosts.

**Open.**  Lines 417, 420, 434, 442, 449-455 ran only partly (b2.c: 21/31 lines). Not tried: `sym - label` in the cur section with sym undefined external, `-` with e2.sym of a weak/alias symbol, ARM function symbols (asm_sym_offset STT_FUNC), 32-bit wrap of `v`.
