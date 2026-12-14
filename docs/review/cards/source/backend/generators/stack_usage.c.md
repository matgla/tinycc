# source/backend/generators/stack_usage.c

## `tcc_stack_usage_wanted`

- hash: 0b727f65a0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns whether any stack option (-fstack-usage, -Wstack-usage, callgraph) is on.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 2/2 lines ran, output correct; hello.c (no flag) ran it too.

**Open.**  nothing.

## `su_get`

- hash: 1dc0d4a3e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the unit's StackUsage, allocating it zeroed on first use.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 4/4 lines ran, output correct.

**Open.**  nothing.

## `su_hash`

- hash: b736009e56
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Mixes a Sym pointer into a 32-bit hash for the slot table.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 4/4 lines ran, output correct.

**Open.**  nothing.

## `su_slot`

- hash: a2f2df197e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Open-addressing lookup (and, with create, insert with doubling rehash) of a function Sym's line/col slot.

**Needs.**
1. cap_slots is a power of two so the mask probes all slots
2. a probe always meets an empty slot (load <= 1/2)
3. rehash keeps every old entry
4. Sym pointers are not reused for another function while su lives

**Checked by.**
1. line 122: 64, doubled
2. line 118: grows when 2*(n+1) > cap
3. lines 124-131 reinsert each old entry
4. NOTHING (a freed/reused Sym address would give a stale slot, whose line/col are overwritten by tcc_stack_usage_declarator at the next definition, so harmless)

**Tried.**  4: read only; the declarator overwrites line and col on every call. out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 21/27 (not the rehash, 125-130) lines ran, output correct.

**Open.**  nothing.

## `tcc_stack_usage_name_column`

- hash: 895b5ec926
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the 1-based byte column of identifier V just read from the file, or 0 if unsure.

**Needs.**
1. not in a macro expansion and the file is a real fd
2. the identifier lies in the buffer just before buf_ptr
3. col_base covers the part of the line before the buffer start after refills

**Checked by.**
1. line 149
2. line 153 (length and memcmp; mismatch -> 0)
3. tccpp.c handle_eob 1648-1653 (sets col_base from the tail of the old chunk)

**Tried.**  A name after a 9000-byte comment on its line (out/col.c): .su column 9036, correct. A name straddling a refill falls back to 0. out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 11/12 lines ran, output correct.

**Open.**  An identifier containing a backslash-newline or UCN: length mismatch gives 0, not looked at further. CR-only line ends not tried.

## `tcc_stack_usage_declarator`

- hash: e3de8a2abe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records the .su line/column of function SYM from the name tokenised in type_decl, else LINE with col 0.

**Needs.**
1. su_name_tok/line belong to this declarator (v matches)
2. nested declarators restore the outer name state

**Checked by.**
1. line 166 compares the token
2. declarator.c 1810/1939 save and restore

**Tried.**  Only a token compare: `int (f)(void){}` and a name reused as a parameter name not run. out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 6/8 (not the col-0 fallback 173-174) lines ran, output correct.

**Open.**  The token compare can match a stale position when the same name was a parameter of an earlier declarator; not tried.

## `su_class`

- hash: 1ea2d783ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Appends one calling-shape letter for a type: i / l / f / d / v / s+size / c|x+size.

**Needs.**
1. every ABI-relevant distinction a call through a cast pointer must separate is kept
2. type_size is valid for a struct (complete)

**Checked by.**
1. switch 194-219 (all <=32-bit integers, pointers, enums, bool are `i`)
2. NOTHING for an incomplete struct return in a mere prototype (prints s-1 or s0; both are equal for equal types, so it only merges more)

**Tried.**  Read only; over-merging is the safe direction for the callgraph.

**Open.**  long double == double on ARM so `d`; not run with hard float. unreachable: only callers tcc_stack_usage_sig (stack_usage.c:231/242), itself reached only under -fcallgraph-info (stack_usage.c:410, call.c:1605 via note_call); the judge refuses -fcallgraph-info by design (re-judged 2026-12-10: out/tail.c and out/cg1.c `rejected`, "no -fstack-usage or -fcallgraph-info: their file cannot be written in the sandbox"; the crash behind that is stack-usage-unwritable-su-file-segfault.md). Earlier runs of out/tail.c were by hand.

## `tcc_stack_usage_sig`

- hash: 38e7da809e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Interns the textual signature of a function type, returning 1+index, 0 for none or when the table holds 0xFFFF.

**Needs.**
1. parameters are walked through sym_first (spilled lists)
2. same signature gives the same id
3. id fits unsigned short (note_call)

**Checked by.**
1. line 238
2. strcmp lines 250-252
3. line 253 caps at 0xFFFF

**Tried.**  out/tail.c: ids and `indirect 1 i(i)` printed correctly at -O0/-O2/-Os.

**Open.**  More than 65535 distinct signatures yields id 0 (silently untyped call); linear search is quadratic; neither run. unreachable: callers stack_usage.c:268 (note_call) and :412 inside `if (s1->callgraph_info)` (stack_usage.c:410); the judge refuses -fcallgraph-info by design (re-judged 2026-12-10: out/tail.c and out/cg1.c `rejected`, "no -fstack-usage or -fcallgraph-info: their file cannot be written in the sandbox"; the crash behind that is stack-usage-unwritable-su-file-segfault.md). Earlier runs of out/tail.c were by hand.

## `tcc_stack_usage_note_call`

- hash: c4bad2f16a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Stores the signature id of an indirect call under its call_id in the IR state's growing array.

**Needs.**
1. ir is the state the later call lowering reads
2. array grown to cover call_id and zero-filled
3. call ids of a function are not stale in the next function

**Checked by.**
1. line 265 and call.c: only under callgraph_info
2. lines 269-275
3. state.c 321-323 frees the array per IR state

**Tried.**  out/tail.c indirect call (h) at three levels.

**Open.**  A direct call after an indirect one reuses nothing; not examined for inlined bodies sharing a call id. unreachable: only caller call.c:1606 inside `if (tcc_state->callgraph_info)`; the judge refuses -fcallgraph-info by design (re-judged 2026-12-10: out/tail.c and out/cg1.c `rejected`, "no -fstack-usage or -fcallgraph-info: their file cannot be written in the sandbox"; the crash behind that is stack-usage-unwritable-su-file-segfault.md). Earlier runs of out/tail.c were by hand.

## `tcc_stack_usage_call_sig`

- hash: 7007d2697c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the signature id noted for a call id, or 0 when none/out of range (range-checked).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  n/a.

**Open.**  unreachable: only caller arm-thumb-call.c:3132 inside `if (ir->su_call_sig)`, an array only tcc_stack_usage_note_call allocates (-fcallgraph-info); the judge refuses -fcallgraph-info by design (re-judged 2026-12-10: out/tail.c and out/cg1.c `rejected`, "no -fstack-usage or -fcallgraph-info: their file cannot be written in the sandbox"; the crash behind that is stack-usage-unwritable-su-file-segfault.md). Earlier runs of out/tail.c were by hand.

## `su_rec_clear`

- hash: 35ffd623cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the strings and callee array of one record.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 6/7 lines ran, output correct.

**Open.**  nothing.

## `tcc_stack_usage_free`

- hash: 94ce82e88b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the unit's records, slots, signature and address-taken tables and clears s1->su.

**Needs.**
1. every owned allocation is freed once
2. s1->su is NULL afterwards (called twice from write and libtcc)

**Checked by.**
1. lines 301-307
2. line 308

**Tried.**  Normal compiles with -fstack-usage -fcallgraph-info run it with no sanitizer complaints. out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 12/12 lines ran, output correct.

**Open.**  nothing.

## `su_elf_name`

- hash: 5df0b8bf3a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the name of symbol SYM_INDEX, including a deferred static's name from the token table.

**Needs.**
1. sym_index in range of the symtab
2. the returned pointer is used before the next tok_name_tmp call or strtab growth

**Checked by.**
1. relocation symbols come from the section being generated
2. su_callees strdups it immediately (line 351) and compares first

**Tried.**  out/tail.c: callee names correct for static and extern functions. out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 5/5 lines ran, output correct.

**Open.**  nothing.

## `su_callees`

- hash: 428ee70c66
- status: draft
- report: stack-usage-unwritable-su-file-segfault.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Collects the distinct direct callees of a body from its BL / B.W relocations, marking tail-only ones.

**Needs.**
1. every direct branch the body made has a reloc of type JUMP24/PC22
2. a BL vs B.W is told from the encoding
3. only relocs of this body are scanned
4. a callee called both ways counts as a normal call

**Checked by.**
1. NOTHING for conditional branches (R_ARM_THM_JUMP19); the generator was seen using BL+B.N around calls, no B<cc>.W to a function observed
2. line 339
3. lines 326, 330-331
4. line 346

**Tried.**  Looked at -O2 disassembly of out/tail.c: all calls are BL with R_ARM_THM_JUMP24; no conditional tail call produced.

**Open.**  Whether any pass emits B<cc>.W to a function symbol (would be missed); not found. unreachable: only caller stack_usage.c:413 inside `if (s1->callgraph_info)` (stack_usage.c:410); the judge refuses -fcallgraph-info by design (re-judged 2026-12-10: out/tail.c and out/cg1.c `rejected`, "no -fstack-usage or -fcallgraph-info: their file cannot be written in the sandbox"; the crash behind that is stack-usage-unwritable-su-file-segfault.md). Earlier runs of out/tail.c were by hand.

## `su_warn_on`

- hash: c7e76afe29
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when a warning's flag byte has WARN_ON set.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  out/w1.c (verifier, `// flags: -Wstack-usage=16 -Wframe-larger-than=16`): 2/2 lines ran, output correct.

**Open.**  nothing.
