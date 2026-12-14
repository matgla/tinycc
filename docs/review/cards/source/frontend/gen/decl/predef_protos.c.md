# source/frontend/gen/decl/predef_protos.c

## `tccgen_predef_sig_type`

- hash: e2df6e042a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a signature code char to a CType (unknown codes silently void).

**Needs.**  1. every code in the table's sig strings is one of the handled letters
2. 'l'/'L' width matches the target long (LONG_SIZE); 'z' is size_t (unsigned int on ARM)

**Checked by.**  1. table audited by eye against include/tccdecls.h: all letters v i u z l L x X p P s S handled; sigs match the declarations
2. line 136/139 use LONG_SIZE; 'z' = unsigned int is right for ARM only (x86_64 not a target of this path)

**Tried.**  a2.c (every letter used, all 42 lines ran, same); a3.c clzl/clrsbl at 32-bit long agree on ARM (host differs only by long size).

**Open.**  Default case maps a typo letter to void silently; no static check of table letters.

## `tccgen_predef_proto_index`

- hash: e1f9fe6d90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the table index of a `__builtin_NAME` string, or -1.

**Needs.**  1. str has the prefix and a non-empty rest
2. rest shorter than name[17] (no false match, no overread)
3. exact name match (strncmp + terminator)

**Checked by.**  1. line 215
2. line 219
3. line 224

**Tried.**  a1/a2/a7 judged same (a4 o0: the known VLA bug, see tccgen_predef_proto_build). Lines 216/220 (reject paths) not reached by programs but are plain returns.

**Open.**  Duplicate table entry "ffsll" (rows 4 and the last): index always returns the first, so the second is only built when tccgen_predef_protos_arm queues it by scan. Harmless: build always pushes a Sym.

## `tccgen_predef_proto_name`

- hash: 935a4d8b94
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes PP_PREFIX+name of entry i into buf and returns its length.

**Needs.**  1. buf holds PP_PREFIX_LEN + 17 bytes
2. i in range

**Checked by.**  1. both callers size buf as PP_PREFIX_LEN + sizeof(name) (lines 259, 341)
2. callers loop to NB_PREDEF_PROTOS / pointer difference into the table

**Tried.**  a2.c ran all 5 lines, same.

**Open.**  nothing

## `tccgen_predef_proto_queue`

- hash: 3f887cb903
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks table entry i as due for building unless already built.

**Needs.**  1. i < 64 (two words)
2. a built entry is not queued again

**Checked by.**  1. pp_queue_fits typedef line 209 (NB <= 64)
2. line 241 (pp_top[i])

**Tried.**  a2: same. Line 242 (already built) not reached.

**Open.**  nothing

## `tccgen_predef_protos_arm`

- hash: 2fb3341aa4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resets state, anchors at global_stack and queues entries whose names were interned before arming.

**Needs.**  1. called once with global_stack at its final base
2. state from a prior unit is cleared (pp_top freed by disarm)

**Checked by.**  1. state.c: tcc_compile (pending flag) before parsing
2. disarm at unit end (state.c:525); line 251 sets pp_top = NULL without freeing

**Tried.**  -D__builtin_ffsll=... on the command line (CLI): compiles fine. Line 262 not reached by judged programs (pragma option comes after arming).

**Open.**  pp_top = NULL at 251 would leak if arm ran twice without disarm; disarm is the only clearing path.

## `tccgen_predef_protos_disarm`

- hash: b7d02c5759
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears all predef-proto state and frees pp_top.

**Needs.**  1. nothing materializes after it onto the popped stack

**Checked by.**  1. state.c:525 comment: runs before the pop; armed=0 makes sym_find skip find_unseen, queued=0 stops flush hooks

**Tried.**  a1, a2, a7 run it (9/9 lines), same; a3-a6 are o0 (explained under tccgen_predef_proto_build).

**Open.**  nothing

## `tccgen_predef_proto_interned`

- hash: 3e797f509c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Intern hook: queues the entry if the new token is a predef name.

**Needs.**  1. ts name valid (spill file read ok)

**Checked by.**  1. tok_name reloads spilled names

**Tried.**  a2: same.

**Open.**  Whether the hook runs on every intern path (tok_alloc only was read via callers; not read in full).

## `tccgen_predef_proto_find_unseen`

- hash: 8573dcb5af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  sym_find fallback for a never-interned builtin slot: builds and returns the prototype.

**Needs.**  1. v names a __builtin_ predef
2. no recursion into itself while building
3. result is the Sym of the proto

**Checked by.**  1. lines 288-290
2. pp_flushing in flush (line 391)
3. line 293 sym_find after flush

**Tried.**  a7.c reached lines 288-290 (non-predef lookup returns NULL); lines 291-293 not reached by any program.

**Open.**  Path 291-293 never ran: needs a fixed-id lookup of an unseen predef name from codegen; no source program found to trigger it.

## `tccgen_predef_proto_build`

- hash: c74a512470
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds the function type and external Sym for one prototype like the parser would.

**Needs.**  1. param Syms not left on the local stack
2. func_args counts word slots
3. FUNC_ELLIPSIS iff '.'
4. asm label from rename
5. return type pushes at least one Sym

**Checked by.**  1. sym_pop keep at 321, local_scope bumped 307
2. line 312
3. line 317
4. line 337
5. line 329 sym_push always

**Tried.**  a2 runs 36/36 lines; a7 same (a4 o0 came from a known VLA param bug, not this). Verification (Opus): the o0 verdicts of a4.c, a5.c and a6.c are all the known docs/bugs/vla-pointer-param-bound-never-evaluated.md: a pointer-to-VLA parameter `int (*q)[n]` (a4/a5: `[__builtin_popcount(7)]`, which tcc does not fold into a constant; a6: `[three(7)]`, no builtin at all), whose bound is never stored, so `sizeof *q` reads stack garbage. Not this group's code. a3.c's o0 is the program's dependence on the size of long (clzl/clrsbl of a 64-bit long on the hosts, 32-bit on ARM; see tccgen_predef_sig_type): not a bug.

**Open.**  arg_size for long long params counts 2 words: matches the text path? only checked by a2 results.

## `tccgen_predef_proto_materialize`

- hash: 7181c57395
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds entry i and splices its Syms into global_stack at table position.

**Needs.**  1. build pushed >=1 Sym above old_top
2. chains [bot..top] and the x walk terminate
3. IR/local state restored

**Checked by.**  1. build always pushes the return Sym (line 329)
2. list walks stop at old_top/at, which are on the stack
3. lines 359-361

**Tried.**  a2 (many orders), a7: same. Lines 374-375, 378 not reached by all; 378 never.

**Open.**  Reorder splice with an open keep-pop parameter list (comment in header) only exercised by a4's prototype-scope use.

## `tccgen_predef_protos_flush`

- hash: 20367389f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds every queued prototype, lowest index first, until none remain.

**Needs.**  1. no reentry
2. queue drains even when building queues more

**Checked by.**  1. pp_flushing (391-393)
2. while loop at 394

**Tried.**  a2, a7: same (a4 o0: the known VLA bug).

**Open.**  pp_flushing is not reset if materialize longjmps on error; disarm resets it.
