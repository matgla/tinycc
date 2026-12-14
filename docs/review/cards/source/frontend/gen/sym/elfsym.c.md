# source/frontend/gen/sym/elfsym.c

## `elfsym`

- hash: 01973727a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the ElfSym of s, or NULL when s is null or s->c <= 0.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none (trivial)

**Open.**  nothing

## `update_storage`

- hash: 0e402d2da7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies visibility and binding (static/inline local, weak, else global) of sym into its ELF symbol.

**Needs.**
1. sym has a valid ELF index (s->c > 0), else it returns.
2. VT_STATIC|VT_INLINE decides local binding, weak only when not static.

**Checked by.**
1. line 41 via elfsym.
2. lines 47-52.

**Tried.**  p1-p3 ran it with static functions and objects; same.

**Open.**  Weak and visibility paths (45, 50) not run by any program.

## `put_extern_sym`

- hash: 17f1d82577
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Creates or updates the ELF symbol of sym unless in check-only or dead code (nocode_wanted with data or text section).

**Needs.**
1. In dead code, no ELF symbol is made whose section content is dropped, yet sym->c stays 0 for later users.
2. s null means undefined.

**Checked by.**
1. line 221-222 together with greloca lines 246-260 (a missing symbol is an internal error, not a silent miscompile).
2. line 223.

**Tried.**  p2: static locals declared in dead code (`if (0) {static ...; L: ...}` entered by goto and by switch case); same output. Lines 220-222 did not run in the judge, so dead-code reach is unproven.

**Open.**  Whether NODATA_WANTED can be true for a static declared in a jumped-over block; lines 220-222 not reached.

## `greloca`

- hash: 5ff1ce7cdf
- status: draft
- report: global-init-param-shadows-reloc-target.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds a relocation of type against sym (creating its ELF symbol if sym->c <= 0) at offset in section s.

**Needs.**
1. Dead code makes no relocation.
2. sym->c is positive after put_extern_sym.
3. sym is a real symbol (v sane).

**Checked by.**
1. line 231.
2. lines 246-260 (internal error otherwise).
3. lines 237-241.

**Tried.**  Error paths 239-240, 258-259 not reached by any program (internal errors only).

**Open.**  Known report global-init-param-shadows-reloc-target.md is about the caller choosing the wrong Sym, not this function.

## `greloc`

- hash: f7728a141b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  greloca with addend 0.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none (trivial)

**Open.**  nothing

## `gfunc_regpair_address_sym`

- hash: 1ff540ff94
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the symbol an address of sym names: sym, or its AAPCS adapter `sym.aapcs` (created once) when sym is an r0/r1 function.

**Needs.**
1. An undecided function is fixed AAPCS before any address is used.
2. An r0/r1 function has an emitted body and an adapter that is marked used.
3. The adapter name does not collide with a user symbol.
4. The adapter has the argument layout of fn (stack arguments).

**Checked by.**
1. lines 287-288.
2. lines 298-300, 308-309 and emit_adapters.
3. NOTHING
4. gfunc_regpair_emit_adapter (arm-thumb-emit.c), outside this group.

**Tried.**  p3: function pointers to r0/r1 static functions after direct calls, plus alias; same. p1: pointers to a 6-argument r0/r1 function (stack arguments) and an alias to a static r0/r1 function; same (adapter lines not reached there, since order made them AAPCS).

**Open.**  3: a user symbol `f.aapcs` via asm label could collide; not tried (needs unlikely code). Adapter with stack arguments reached only partly.

## `gfunc_regpair_asm_sym`

- hash: 30649e1369
- status: draft
- report: regpair-asm-name-split-across-strings.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For a function named in asm: keeps it AAPCS if undecided, returns its adapter when mentioned, errors when asm defines an r0/r1 function.

**Needs.**
1. An asm name that defines/rebinds an r0/r1 function is always seen here.
2. Only deciding of undecided functions at asm time.

**Checked by.**
1. lines 328-332; the deferred-body case relies on gfunc_regpair_note_asm_names, which misses names split across adjacent string literals.
2. lines 326-327.

**Tried.**  p4 (split-name asm after a direct call) found the miss: regpair-asm-name-split-across-strings.md.

**Open.**  Define versus mention classification by the callers not read.

## `gfunc_regpair_check_redecl`

- hash: 8e9318a221
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Errors when an r0/r1 static function is redeclared naked, weak or non-static.

**Needs.**
1. Every attribute change that needs an AAPCS body is listed.

**Checked by.**
1. lines 341-342; extern linkage, naked, weak only. Other changes (alias target, section) not listed.

**Tried.**  p1 (alias declared after a direct call) same.

**Open.**  Other body-changing attributes (ifunc, section) not tried.

## `gfunc_regpair_emit_adapters`

- hash: 34bcb353a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits the adapters that have an ELF symbol or a used mark and are still undefined, once every body exists.

**Needs.**
1. fn has a body in this TU when its adapter is used.
2. An adapter already defined is skipped.

**Checked by.**
1. lines 362-364 (internal error otherwise).
2. lines 356-358.

**Tried.**  p3 reached the emit path (10 of 13 lines); output same.

**Open.**  Lines 358-360, 364 not reached.

## `gfunc_regpair_note_asm_names`

- hash: 5ae42a207b
- status: draft
- report: regpair-asm-name-split-across-strings.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records every identifier of the asm strings in a saved body, so functions of those names stay AAPCS.

**Needs.**
1. Every name the assembler sees is recorded, i.e. the identifiers of the concatenated string.
2. depth tracks the asm parentheses.
3. Names are deduplicated by full length.

**Checked by.**
1. NOTHING (each TOK_STR scanned alone, lines 399-429)
2. lines 395-398
3. lines 416-419.

**Tried.**  Reported: regpair-asm-name-split-across-strings.md (program p4, rejected at O1+). p5 (`%=` in the asm template) never reaches it: tcc rejects `%=` at every level in the asm operand check (tccasm.c:1824, "invalid operand reference after %"), an unsupported GNU template escape outside this group, judged `error`.

**Open.**  Other asm forms (asm goto, operand names) not tried.

## `gfunc_regpair_asm_named`

- hash: 265e47da89
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether any recorded asm name equals the identifier of fn or of its asm label.

**Needs.**  none beyond the types (a missed name is the fault of the recorder, see gfunc_regpair_note_asm_names)

**Checked by.**  none

**Tried.**  none (trivial)

**Open.**  nothing

## `gfunc_regpair_reset`

- hash: b800cdbe85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the regpair tables and asm-name list and clears the direct-call pointer.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  none (trivial)

**Open.**  nothing

## `elf_names_materialize`

- hash: 6e294e410f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes the deferred symbol names into strtab in symbol order at TU end.

**Needs.**
1. Nobody reads st_name of a deferred symbol before this.
2. Old names are copied before strtab is rewritten.
3. Non-deferred names outside this file's part are left.

**Checked by.**
1. NOTHING in this function (elsewhere: debug_modes disables deferral at put_extern_sym2 line 185).
2. lines 473-477.
3. lines 484-487.

**Tried.**  p1-p3 compile with many static symbols; same output.

**Open.**  Interaction with multiple files per state not tried.

## `put_extern_sym2`

- hash: 1bd1fdf5b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Gives `sym` an ELF symbol (new entry with type/bind/name, or an update of value/size/shndx of the existing one), applies -fvisibility and storage attributes; an asm-defined symbol of the same asm label is adopted first.

**Needs.**
1. A symbol with c<=0 gets a fresh entry; c>0 is updated in place (alias/redeclaration share one entry, not two).
2. An update with SHN_UNDEF never overwrites an already-defined entry (value/size/shndx at 200-202).
3. Type (FUNC/OBJECT/NOTYPE) and bind (LOCAL/GLOBAL) follow sym->type.t; the type is not refreshed on update, so the first creation must be right.
4. The ELF name is the asm label if there is one, else the identifier; deferred-name (188-189) only for plain static names.
5. An asm-defined symbol with the same asm label is taken over only for a definition, not a reference (92-102).
6. -fvisibility applies only to C definitions with no explicit visibility, non-static (208-213).
7. A garbage `v` is never named (109-118).

**Checked by.**
1. 105, 197-203
2. NOTHING (callers: symtab.c put_extern_sym guards; block_copy_init.c:97 tests c<=0)
3. 132-149 (update branch 199-203 does not redo it: NOTHING for a re-typed symbol)
4. 170-174, 184-190
5. 100-101
6. 208-209
7. 109-118 (heuristic, not a guarantee)

**Tried.**
- 2: alias of var/array/static/weak/function (a2.c), extern-after-definition and block-scope extern with -fvisibility=hidden (b3.c, a4.c): same.
- 3: extern then define with incomplete array, function forward use (a4.c, b3.c): same.
- 4/5: top-level asm defining a name, C extern with that asm label read and written (b1.c, c1.c): same; asm label on static and tentative variable (b1.c): same. Definition with a taken asm name (c3/c4) rejected by the hosts, so unjudged.
- &&label with static and local tables, asm goto (a3.c, b4.c): same (caller paths regalloc.c:1231, symtab.c:1699).

**Open.**  Lines 94-101 (asm takeover with a definition), 112, 117, 127, 140, 172-173 reached only in part or never; no PE or leading-underscore build; -fvisibility effect on st_other was not observed (runtime output cannot show it); VT_ASM_FUNC path (139-140) never ran. Weak: the code ran about 40 of 54 lines with the output never depending on the ELF fields. No new bug found.
