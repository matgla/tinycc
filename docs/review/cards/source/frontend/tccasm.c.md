# source/frontend/tccasm.c

## `asm_instr`

- hash: 8115754396
- status: draft
- report: asm-input-bitfield-lvalue-read-as-raw-word.md, asm-empty-output-list-string-constant-expected.md, asm-m-input-inline-constant-param-becomes-immediate.md, asm-goto-label-number-ignores-plus-operand-hidden-input.md, asm-clobber-adjacent-string-literals-not-concatenated.md, inline-body-writes-ident-misses-parenthesised-write.md, entry-store-ignores-asm-output-in-entry-block.md, asm-vfp-register-constraint-t-unknown.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: rewrites+reports

**Says.**  Parses a GCC `asm` statement (operands, clobbers, goto labels) and, in IR mode, records it as ASM_INPUT / INLINE_ASM / ASM_OUTPUT markers.

(Line numbers are code.md's; the current tccasm.c has the same body 647 lines lower, asm_instr at 3015.)

**Needs.**
1. An empty output or input list before `)` parses (`asm("x" : )`).
2. Every input operand is a loaded value (bit-field extracted, flags/jumps materialised, register lvalue loaded) unless it is "m".
3. An operand naming an always_inline parameter that the asm writes is not replaced by the constant argument.
4. An "m" operand is never replaced by a constant.
5. Every output (incl. "=m" of an array element / member) is a store the optimisers see; a "=m"/"+m"/"=r"(*p) pointer is also a use.
6. is_rw is computed for outputs before markers are emitted.
7. An asm goto label that leaves a scope runs that scope's cleanups / VLA release (GNU semantics; see Tried).
8. Output stubs exist for exactly the labels the asm text reaches.
9. Clobber list, labels and operands stay under MAX_ASM_OPERANDS.
10. Narrow (char/short/bit-field) outputs are stored at their width.
11. A clobber made of adjacent string literals is their concatenation.
12. A numbered label reference `%lN` uses GCC's numbering (one hidden input per "+" output before the labels).

**Checked by.**
1. NOTHING (2399 calls parse_asm_operands unconditionally; it returns early only on ':', 2282)
2. NOTHING for VT_CONST bit-field lvalues (2337-2350 only cover register/LLOCAL/CMP/JMP)
3. NOTHING here (2312 substitutes any input; the map entry is dropped only for C writes, analysis.c inline_body_writes_ident)
4. NOTHING (2312 does not look at the constraint)
5. 2550, 2610-2627 (marks every "m"-class operand's marker volatile_access, outputs included), 2632; the "=m" element output is marked, its wrong read comes from entry_store (pass), not from this function
6. 2535-2541
7. NOTHING
8. 2469 asm_text_reaches_label
9. 2441, 2287
10. NOTHING (open report asm-output-narrow-lvalue-stored-as-word.md, not re-run)
11. NOTHING (2419 takes one TOK_STR)
12. NOTHING (2445 stores labels right after the operands; find_constraint indexes them directly)

**Tried.**
- 1: out/emptyout.c, e2.c -> error (asm-empty-output-list-string-constant-expected.md).
- 2: out/bfin.c, a.c, d.c -> o0: global bit-field input is the raw word at every level; local and `p->c` fine (asm-input-bitfield-lvalue-read-as-raw-word.md).
- 3: out/wr1.c, c2.c -> hit: known, second way of inline-body-writes-ident-misses-parenthesised-write.md.
- 4: out/rdm.c, c.c `rd(5)` -> hit (compile error at -O1 up) (asm-inline-param-written-by-asm-output-keeps-constant-arg.md, rewritten to the "m" path only).
- 5: out/mout.c, m.c -> hit: "=m"(arr[1]) / "=m"(t[1].b) read the initializer at -O1 up; right with TCC_DISABLE_PASS=entry_store: known entry-store-ignores-asm-output-in-entry-block.md. Scalar "=m"(par), "+m"(z), "=r"(*get(p)) right.
- 7: out/clg.c, vlag.c, k.c -> o0 against the stated output, rejected: arm-none-eabi-gcc 15.2 skips the cleanup and keeps the VLA exactly as tcc does, clang refuses clg.c and leaks in vlag; only gcc 16 unwinds.
- 8: b.c and i.c ran the output-stub path (2469-2488) with no difference.
- 10: a.c narrow() cases ran without a difference for inputs.
- 11: out/e5.c -> error (asm-clobber-adjacent-string-literals-not-concatenated.md).
- 12: out/e4.c -> error, GCC compiles `%l2` (asm-goto-label-number-ignores-plus-operand-hidden-input.md).
- g.c, j.c -> error `unknown constraint 't'`: known asm-vfp-register-constraint-t-unknown.md.
- e1.c (`asm __inline__`), e3.c (`%=`) -> error: GNU extensions tcc does not implement; not filed.
- h.c ran the machine-call path (2557-2584, mrs/msr) with no difference; b.c, i.c, n.c same.

**Open.**  No program ran: the clobber-list error paths and the label MAX_ASM_OPERANDS / "label identifier" errors (2441-2444), a label already LABEL_DECLARED (2455-2456), more than one goto label (2502), check_only mode (2460-2468), the "m"-operand addrtaken of a scalar local/param in a same program (2617-2626 ran only in hit programs), and the legacy non-IR tail (2659-2704). `asm inline` and `%=` are unimplemented GNU extensions. Whether an asm goto edge out of a cleanup/VLA scope should unwind stays open (compilers disagree).

## `asm_parse_directive`

- hash: 7ef194bff3
- status: draft
- report: asm-section-text-name-not-executable-align-zero-pad.md, asm-size-before-label-definition-rejected.md, asm-if-logical-and-or-rejected.md, asm-macro-invocation-counter-at-rejected.md, asm-macro-empty-separator-rejected.md, asm-balign-zero-crashes-compiler.md, asm-org-thumb-function-symbol-off-by-one.md, asm-previous-ignores-text-data-bss.md, asm-section-entsize-group-args-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: reports

**Says.**  Assembles one GAS directive at the current token (alignment/space, data, .fill, .rept, .macro, .org, symbol attributes, strings, sections, conditionals, .incbin, Thumb markers) into the current section.

**Needs.**
1. An alignment value is a power of two, and padding in an executable section is nop, not zero.
2. A section opened by `.section` has the flags of its name/arguments (executable for code).
3. `.skip/.space/.org/.fill/.align` advance `ind` by exactly the bytes emitted; NOBITS sections only advance `ind`.
4. Data directives emit the width of their name (.word 4 on ARM, .short 2, .byte 1, .quad 8).
5. `.globl/.weak/.hidden` change binding of an already-defined or later-defined label.
6. `.org` target is not behind `ind`, and a symbol operand is in the current section.
7. `.rept` body re-assembled count times, nested constructs closed correctly.
8. `.ascii/.asciz/.string` emit exactly the string bytes (NUL only for the latter two).
9. `.section/.pushsection/.previous/.popsection` restore the right section.
10. `.type` sets ELF type and the Thumb bit once.

**Checked by.**
1. 881 (power of two), 901-908 (nop only if SHF_EXECINSTR; see 2)
2. NOTHING for name-derived defaults (1390, 1435-1439): reported, secnop.c
3. 910-931, 978-981 (bss .fill/.byte path in bss.c)
4. 940-951, 964-975
5. 1204-1212 (setg.c, weak.c ran)
6. 1175-1180 (orgabs.c)
7. 1049-1055 (rept.c; nested .rept known)
8. 1231-1234
9. 1427-1431, 1446-1450: known reports (.previous, .popsection)
10. 1360-1369

**Tried.**
- secnop.c: `.section .text.myfn` + `.balign` between cmp and beq: wrong code, new bug.
- setg.c: `.set` twice then `.globl` + `.long`: same.
- weak.c: `.weak` of undefined symbols: host differs only because the host folds `&wx == 0` itself (not a bug).
- orgabs.c: `.org` to absolute offset in .data: same.
- bss.c: .fill/.ascii/.byte/.long/.skip in .bss: same.
- rept.c: .rept with .set counter, recursive macro with .if, `.rept 0`: same.
- sec.c: `.section .data.mine` with no flags, written to at run time: same (section writable by linker default).
- fill.c: `.fill` with a negative repeat: `error` here; GNU as only warns and ignores the `.fill`, clang's assembler crashes. The GAS manual wants repeat >= 0, so the program is invalid: not filed (see Open).
- size2.c: `.size qq, 4` before `qq:`: `error` "label not found" (1321), GNU as accepts: asm-size-before-label-definition-rejected.md.
- ifand.c: `.if (1 == 1) && (2 == 2)`: `error`, asm expressions have no `&&`/`||` (asm_expr, not this function): asm-if-logical-and-or-rejected.md.
- macat.c: `\@` in a macro body: `error` (macro expansion in tcc_assemble_internal): asm-macro-invocation-counter-at-rejected.md.
- macpar.c: `\v\()` in a macro body: `error` (same place): asm-macro-empty-separator-rejected.md.
- s2.c, st.c: rejected by the host build (ARM-only asm / link), no verdict.

**Open.**  The card is weak: one run per directive family, 190-220 of 701 lines ran per program. Not run: .incbin, .macro attributes/defaults, .file, .ident, .type, .fpu, .cpu, the .if family past `.if`/`.else`, .string/.ascii in macros, .quad with symbols. `.org` with a negative expression (`size` goes negative) not tried (invalid in GAS). `@nobits` section type is ignored at 1419-1425 (the section stays PROGBITS; the earlier card saw `.noinit,"aw",%nobits` come out PROGBITS with no wrong output) and was not tested. Carried over from the earlier card: `.symver`, the x86 and RISC-V cases and the `.fill` range errors never ran; emission in a dry run or under nocode_wanted is checked by reading only; `.space` of thousands of bytes between a literal load and its pool: asm-literal-pool-not-flushed-before-large-inline-asm.md; `.fill` with a negative repeat is a hard error here, a warning in GNU as.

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
- report: asm-int-expr-truncates-sizes-and-counts.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Evaluates an assembler expression, rejects any symbol reference, and returns `(int)e.v`.

**Needs.**
1. Expression has no symbol (`!e.sym`).
2. 64-bit values above 32 bits are not silently truncated for directive sizes/counts.

**Checked by.**
1. Lines `794-795`.
2. NOTHING (line `796` silently returns `(int)e.v` — open report `asm-int-expr-truncates-sizes-and-counts.md`).

**Tried.**  `out/probe.c` (`.skip 1 * 4, 0`).

**Open.**  `asm-int-expr-truncates-sizes-and-counts.md`.

## `asm_new_label1`

- hash: ea759fcfb6
- status: draft
- report: asm-set-reassign-keeps-earlier-references-at-old-value.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Defines or updates an assembler symbol (`is_local` 0=label, 1=local/section anchor, 2=`.set`) with section `sh_num` and `value`, consuming `.thumb_func` and setting bit 0 for defined `STT_FUNC` Thumb symbols.

**Needs.**
1. Rejects defining/rebinding a C `r0/r1`-regpair-returning function in asm.
2. Rejects redefining a non-local, non-`VT_EXTERN` label.
3. Re-assigning a `.set` symbol (`is_local == 2`, `VT_EXTERN` set) updates the existing ELF symbol in place so prior references observe the new value.
4. Only real labels (`is_local == 0`) consume `s1->thumb_func`; defined Thumb `STT_FUNC` symbols carry bit 0.
5. Clears `VT_EXTERN` iff `is_local != 2`.

**Checked by.**
1. Line `804` (`gfunc_regpair_asm_sym(..., REGPAIR_ASM_DEFINE)`).
2. Lines `816-817`.
3. NOTHING (line `814` takes `goto new_label` when `IS_ASM_SYM(sym) && (sym->type.t & VT_EXTERN)` and `st_shndx != SHN_UNDEF`, creating a second ELF symbol — open report `asm-set-reassign-keeps-earlier-references-at-old-value.md`).
4. Lines `836-852`.
5. Lines `854-855`.

**Tried.**  `out/probe.c` (numeric local `1:`, global labels); `out/p_thumb_label.c` (`.thumb_func` sets `STT_FUNC` and `st_value & 1 == 1`).

**Open.**  `asm-set-reassign-keeps-earlier-references-at-old-value.md`.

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

- hash: 18b580dded
- status: draft
- report: asm-set-thumb-function-symbol-off-by-one.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Evaluates the RHS of `.set`/`.equ`/`=`/` .thumb_set` and either defines `label` immediately or queues a `PendingSet` if `e.sym` is not yet defined.

**Needs.**
1. When `e.sym` is defined, its section offset excludes the Thumb interworking bit (`asm_sym_offset(esym)`).
2. When `e.sym` is undefined, `label` stays `SHN_UNDEF` with `ST_ASM_SET` and a `PendingSet` is added; otherwise `label` gets `esym->st_shndx` (or `SHN_ABS`) and prior pending sets for `sym->v` are cancelled.

**Checked by.**
1. NOTHING (line `877` adds raw `esym->st_value` — open report `asm-set-thumb-function-symbol-off-by-one.md`).
2. Lines `878-892`.

**Tried.**  `out/probe.c` (`.set p_fwd, p_later + 4` resolved to `p_later + 4`, cancelling earlier `.set p_fwd, p_later + 8`).

**Open.**  `asm-set-thumb-function-symbol-off-by-one.md`.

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

- hash: b4ed1669c3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Pushes `(cur_text_section, last_text_section)` onto `pushed_sections`, updates `last_text_section = cur_text_section`, and switches to section `name`.

**Needs.**  none beyond the types.

**Checked by.**  Lines `912-921`.

**Tried.**  `out/probe.c` (nested `.pushsection .rodata` / `.pushsection .data` / `.popsection` / `.previous` / `.popsection`).

**Open.**  nothing.

## `pop_section`

- hash: 9f619a211b
- status: draft
- report: asm-popsection-without-pushsection-is-a-hard-error.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Pops the top `PushedSection` node, switches back to `p->sec`, and restores `last_text_section` (or `p->sec` if `p->last` was `NULL`).

**Needs.**
1. Empty `pushed_sections` emits a warning and keeps the current section instead of aborting compilation (matching GAS).
2. Restores `p->sec` and `p->last` (defaulting `last_text_section` to `p->sec` when `p->last == NULL`).

**Checked by.**
1. NOTHING (lines `927-928` call `tcc_error` — open report `asm-popsection-without-pushsection-is-a-hard-error.md`).
2. Lines `936-938`.

**Tried.**  `out/probe.c` (nested `.pushsection`/`.popsection` with `.previous`).

**Open.**  `asm-popsection-without-pushsection-is-a-hard-error.md`.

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

- hash: 719b031f21
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Frees all defined `AsmMacro` nodes, their default argument token strings (`defs[i]`), and their bodies, resetting `asm_macros` to `NULL`.

**Needs.**  none beyond the types.

**Checked by.**  Lines `213-222`.

**Tried.**  not directly probed across multiple `TCCState` lifetimes; called from `tcc_asm_cleanup:227`.

**Open.**  nothing.

## `tcc_asm_cleanup`

- hash: 07df47fd16
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Tears down unit-level assembler state (`asm_macros`, `pending_sets`, unbalanced `pushed_sections`, and `last_text_section`) when `TCCState` is deleted.

**Needs.**  none beyond the types.

**Checked by.**  Lines `227-239`.

**Tried.**  not directly probed across multiple `TCCState` lifetimes; called from `tccpp.c:9581`.

**Open.**  nothing.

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

- hash: ad8dd90d4f
- status: draft
- report: asm-expr-signed-div-mod-evaluated-unsigned.md
- by: Antigravity, 2026-12-15
- kind: reports

**Says.**  Evaluates multiplicative and shift operators (`*`, `/`, `%`, `<<`, `>>`) on `ExprValue` into `pe`.

**Needs.**
1. Both operands are pure constants (`!pe->sym && !e2.sym`).
2. Division and modulo reject `e2.v == 0`.
3. `/` and `%` perform signed 64-bit division/remainder (matching GAS) without `INT64_MIN / -1` UB.
4. `<<` and `>>` check `e2.v < 64` (warning and yielding `0` otherwise); `>>` is logical shift right on 64-bit `uint64_t`.

**Checked by.**
1. Lines `599-600`.
2. Lines `607, 611`.
3. NOTHING (lines `608, 613` divide `uint64_t` unsigned — open report `asm-expr-signed-div-mod-evaluated-unsigned.md`).
4. Lines `619-639` (`e2.v` is `uint64_t`, so negative counts are `>= 64`).

**Tried.**  `out/probe.c` (`(6 * 7) / 3`, `19 % 5`, `1 << 3`, `16 >> 2`).

**Open.**  `asm-expr-signed-div-mod-evaluated-unsigned.md`.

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

## `pending_sets_cancel`

- hash: 0e1b414283
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Marks every queued `PendingSet` entry for token `alias` as `done = 1` so a newer `.set`/`=` assignment supersedes earlier unresolved ones.

**Needs.**  none beyond the types.

**Checked by.**  Lines `89-91` iterate `pending_sets` and set `p->done = 1` on `p->alias == alias`; both callers (`pending_set_add:98`, `set_symbol:892`) pass `sym->v` (post-`asm2cname`).

**Tried.**  `out/probe.c` (`.set p_fwd, p_later + 8` followed by `.set p_fwd, p_later + 4` resolves to `p_later + 4`).

**Open.**  nothing.

## `pending_set_add`

- hash: ea7fc29833
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Cancels any earlier pending assignment for `alias` and prepends a new `PendingSet(alias->v, target->v, addend)` onto `pending_sets`.

**Needs.**
1. `alias` and `target` are non-NULL and `sym_find(p->target)` resolves to the intended target `Sym` when `asm_resolve_pending_sets` runs.
2. Any prior unresolved `PendingSet` for `alias->v` is marked `done`.

**Checked by.**
1. Caller `set_symbol:885-887` guarantees non-NULL `sym` and `e.sym`; `tcc_asm_end_file` resolves at file scope (and `asm_resolve_pending_sets(0)` runs after each asm unit, leaving unresolved entries for `tcc_asm_end_file`).
2. Line `98`: `pending_sets_cancel(alias->v)`.

**Tried.**  `out/probe.c` exercises superseded forward `.set` resolved at file end.

**Open.**  nothing.

## `pending_sets_free`

- hash: 0af27d2a46
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Frees all nodes in `pending_sets` and resets `pending_sets` to `NULL`.

**Needs.**  none beyond the types.

**Checked by.**  Lines `110-115`.

**Tried.**  not directly probed; standard list teardown called at `tcc_asm_end_file` (`asm_resolve_pending_sets:196`) and `tcc_asm_cleanup:228`.

**Open.**  nothing.

## `tcc_asm_end_file`

- hash: fa1351eb2b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Runs `asm_resolve_pending_sets(1)` at compilation-unit end to finalize all remaining pending `.set`/`=` assignments before `tccelf_end_file`.

**Needs.**  none beyond the types.

**Checked by.**  Line `250`, called from `libtcc.c:2581`.

**Tried.**  `out/probe.c` (`.set p_fwd, p_later + 4` resolved before ELF emission).

**Open.**  nothing.

## `asm_macro_name_char`

- hash: 0976d2b558
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns non-zero iff `c` is an ASCII identifier character (`[a-zA-Z0-9_]`).

**Needs.**  none beyond the types.

**Checked by.**  Line `257`.

**Tried.**  `out/probe.c` (`\a-\b` inside string).

**Open.**  GAS also allows `.` and `$` in macro parameter names, though `.macro` parameter parsing (`tccasm.c:1548`) already requires `tok >= TOK_IDENT`.

## `asm_macro_arg_text`

- hash: 61d9ca91d8
- status: draft
- report: asm-macro-quoted-arg-keeps-literal-quotes.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Appends the source-spelling text of macro argument token string `arg` into `out`.

**Needs.**
1. Empty arguments (`TOK_EOF` immediately) produce no text, and `TOK_LINENUM` tokens are skipped.
2. `TOK_PPNUM` and `TOK_PPSTR` tokens append their raw payload (`cv.str.size - 1` bytes).
3. Quoted macro arguments (`"hello"`, tokenized as `TOK_STR` under `PARSE_FLAG_TOK_STR`) match GAS's quote-stripped argument text when substituted into a body string.

**Checked by.**
1. Lines `271-274`.
2. Lines `275-278`.
3. NOTHING (`281-283` calls `get_tok_str(TOK_STR, &cv)` which wraps the string in quotes `\"hello\"`, so `.asciz "pre_\a"` with arg `"hello"` becomes `pre_"hello"` in `tcc` vs `pre_hello` in `gcc`/`clang`/GAS; candidate bug `out/p_macro_quoted_arg.c`).

**Tried.**  `out/probe.c` (identifiers, numbers, multi-token `1+2`); `out/p_macro_quoted_arg.c` fails (`pre_"hello"` vs `pre_hello`).

**Open.**  See `CANDIDATES.md` (`p_macro_quoted_arg.c`); also multi-token space-separated arguments (`a b`) are joined without spaces because `TokenString` does not preserve whitespace (and GAS splits space-separated args unless `<...>`).

## `asm_macro_subst_string`

- hash: 3f1822e3d5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Substitutes every `\name` matching a parameter of macro `m` inside raw string token `cv` (`TOK_PPSTR`) with `asm_macro_arg_text(arg_strs[k])`, emitting a raw `TOK_PPSTR` token into `expanded`.

**Needs.**
1. `\name` only matches when the full identifier run (`asm_macro_name_char`) equals `m->args[k]` (`\a_y` does not substitute `\a`).
2. Unmatched `\name` and `\x` escapes are preserved verbatim for `next()` to convert, and the resulting `TOK_PPSTR` carries NUL-inclusive `size`.
3. Special macro escapes (`\@` counter, `\()` empty separator) inside body strings are handled.

**Checked by.**
1. Lines `308-315`.
2. Lines `324-331`.
3. NOTHING for `\@` and `\()` (covered by `asm-macro-invocation-counter-at-rejected.md` and `asm-macro-empty-separator-rejected.md` for macro bodies in general).

**Tried.**  `out/probe.c` (`"x-\a-\b"`, `"\a:\b"`); `armv8m-tcc -c` on `"x\a_y\b"` and `"\\a"`.

**Open.**  nothing beyond the open macro escape reports (`\@`, `\()`, bad-escape diagnostic location).
