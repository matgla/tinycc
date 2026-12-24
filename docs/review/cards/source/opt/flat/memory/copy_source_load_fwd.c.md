# source/opt/flat/memory/copy_source_load_fwd.c

## `tcc_ir_opt_copy_source_load_fwd`

- hash: caf5126569
- status: draft
- report: csfwd-ignores-alias-symbol.md, csfwd-ignores-asm-goto-label.md, csfwd-ignores-alias-write-in-call.md
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.** Where a local frame slot holds a copy of a global's bytes, it rewrites a later read of that slot into a read of
the same bytes of the global (same width, same signedness) and returns the number of rewritten operands, 0 if it bailed
for the function or found no copy.

**Needs.** Every condition that must hold for a rewrite to be right, one per line, numbered.

1. At `store_idx` the frame bytes [base_off, base_off+width) really hold the global's bytes (sym, addend) at that width:
   for a field copy, a single-def TEMP loaded from exactly that place; for a store-forwarded copy, the value the nearest
   earlier global store wrote and nothing since; for a block copy, a verbatim n-byte copy helper from that global into
   that frame slot.
2. The read lies inside [base_off, base_off+width) and its own width fits there.
3. No instruction between the copy and the read writes the global bytes [new_addend, new_addend+lw) in any bit the
   read's consumers can observe.
4. No instruction between the copy and the read writes the local bytes [loff, loff+lw), and no other live object shares
   those frame bytes.
5. No call between the copy and the read writes either range.
6. Every path that reaches the read runs the copy: nothing jumps into (cstore, i] from outside it and nothing jumps
   backwards into it.
7. The source global is not volatile, so redirecting the read neither adds nor removes an observable access.
8. The rewritten slot is a plain value read, not an address or an opaque id, and keeps the read's width and signedness.
9. The offsets it adds and compares do not overflow 32 bits.
10. The local copy's own volatility is respected: redirecting a volatile local read removes an observable access.

**Checked by.** For each number: the line that tests it, or NOTHING.

1. Field copy 789-824 (TEMP 790, single def 792-797, LOAD 801-802, symref lval 805-809, width 823); block copy 754-781.
   Store-forwarded copy `csf_store_forwarded_source` 606-662: the chain keeps vregs, not (vreg, definition) pairs, and
   the match at 642-645 compares the vreg alone — NOTHING for "the vreg was not redefined between the global store and
   the copy".
2. 876-896.
3. 944-950 with `csf_store_effect` 401-427; the test at 406 compares `Sym *`: report csfwd-ignores-alias-symbol.md. The
   bit-level half, `csf_store_changed_mask` 202-226 with `csf_and_of_same_location` 138-196, reads one definition of
   the OR's input (144) — NOTHING for "the OR's input has no other definition".
4. 944-950 with `csf_store_effect` 429-453; an escaped frame bails at 672.
5. 952-976: 957 trusts the purity value (a listed bug, see Tried); 974 asks the callee's mod-ref summary about one
   `Sym *`: report csfwd-ignores-alias-write-in-call.md.
6. 685-711 and 920-930; the target scan records JUMP and JUMPIF only: report csfwd-ignores-asm-goto-label.md. IJUMP and
   SWITCH_TABLE bail for the function at 690-717.
7. 813 and 768.
8. 852-875 with `csf_slot_is_value_read` 463-510; the new operand's btype and signedness 1033-1038.
9. NOTHING.
10. NOTHING.

**Tried.** For each NOTHING without a report: what was run and did not break it.

- e_alias.c: hit. -O1, -O2 and -Os print `0`, the hosts and tcc -O0 print `1`; with the pass disabled the read is left
  alone. Report csfwd-ignores-alias-symbol.md.
- z1_alias_call.c: hit. Same outputs, the callee writes the global through the alias; with the pass disabled it prints
  `1`. Report csfwd-ignores-alias-write-in-call.md.
- j1_asm_goto_real.c: hit. The hosts and tcc -O0 print `0 1`, -O1, -O2 and -Os print `0 0`; with the pass disabled it
  prints `0 1`. Report csfwd-ignores-asm-goto-label.md.
- y1_tcc_strlen.c: hit (-O1 and up print `0`, the hosts and -O0 print `1`), but the cause is the listed purity-table
  bug: a static function named `__tcc_strlen` is answered PURE, so 957 skips the mod-ref query. Known bug
  purity-table-overrides-the-body-and-lists-modf.md, no new report.
- a_block_extern.c (condition 3): same. A block-scope `extern` of the global is one symbol in tcc, so the store was
  seen and the region was called dirty.
- b_asm_goto.c, b2_asm_goto.c (condition 6): same. An empty asm goto has no runtime edge, so no wrong code is produced
  even though the pass cannot see the label.
- c_user_memcpy.c, c2_user_memcpy.c (condition 1): same. The block-copy path did record a copy for a user-defined
  `memcpy` (52-byte struct), but tcc called its own helper, so the copy was real.
- d_redef_chain.c, d2_redef.c (condition 1): missed and same. The store-forwarded shape never appeared: the copy was
  folded away, or the redefinition stayed a frame STORE that 648 rejects.
- h1_rwm2def.c, h2_rmw2def.c, h3_rmw2def.c, rwm_mask.c, rwm_nostore.c (condition 3): same. A two-definition input of the
  OR always goes through an extra ASSIGN, and a conditionally assigned local has an lval dest that 982-984 takes for a
  write, so the bit-mask path was never reached.
- p1_var_region.c (condition 4): same. A VAR-dest op in the region is not a write.
- w1_later_def.c (condition 5): same. A callee defined later in the file is taken to write (949).
- base1.c: the shape that fires the pass (`x = G; t = G.i; x.i != t`), used to read every rejection.

**Open.** What was not looked at or is not clear.

- Condition 9: the int32 offset arithmetic at 912, 896 and 408 was not tried; it needs an object of about 2 GiB.
- Condition 10: no program with an output difference was built for a volatile local copy.
- Condition 1 and 3: the two gaps found by reading (`csf_store_forwarded_source` matching a vreg that was redefined
  meanwhile; `csf_and_of_same_location` reading one definition of a two-definition vreg) were not reached by a program.
  A second gap in the demand side, `csf_demanded_of_result` 315-329 not looking at MLA-accumulator and SELECT-condition
  uses before the definition, was also only reasoned about.
- Condition 6: not clear whether the flat IR can tell an asm goto from a plain asm statement; the fix may have to bail
  on any inline asm.
- `csf_global_field_read_exists` 534-559 and `csf_reaches_compare` 570-593 are profitability gates; they decide what
  the pass does, not whether it is right, and were not reviewed beyond the programs above. One consequence was met: a
  read whose only other read of the field is its own compare operand is refused (b_asm_goto.c, d2_redef.c).
- Lines 1-78 of the file were not read.
- 2026-12-04 (Claude Opus 5.5): body changed (cbc54ada91 -> caf5126569) by cece2109f6: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); conditions above unaffected.

## `csf_addr_frame_off`

- hash: db55c19fb2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  trivial. Returns 1 and the int frame offset when memloc_of resolves the address to a frame slot.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  nothing

**Open.**  nothing

## `csf_ones_mask`

- hash: 7e6857ee41
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Superset of bits a 32-bit-or-narrower temp can have set, following ASSIGN/AND/OR/XOR/SHL/SHR-by-constant defs up to depth.

**Needs.**
1. sz>4 or unknown gives all bits
2. the defining instruction is the one reaching `at_idx` (single def)
3. shifts by 0..31 only; ASSIGN of a narrow signed value does not hide sign-extension
4. an immediate is truncated to 32 bits

**Checked by.**
1. line 97 (btype size >4, depth); unknown btype has size 0 and falls through to the temp/def path
2. lines 102-106 (temp only, tcc_ir_find_defining_instruction)
3. lines 125-129 for shifts; for ASSIGN (113-114) the operand width is not applied: a narrow signed source operand is taken as its stored bits
4. line 100

**Tried.**  a5.c ran lines 99-100, 114-117 through csf_store_changed_mask; the signed-extension case is the new bug csf-changed-mask-ignores-read-width.md (fault is in csf_and_of_same_location).

**Open.**  Redefinition of the temp between d and at_idx relies on find_defining_instruction; not attacked.

## `csf_and_of_same_location`

- hash: 17af26b010
- status: draft
- report: csf-changed-mask-ignores-read-width.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides that `op` is `<read of (sym, addend)> & imm` with nothing writing memory between read and store, returning imm as the kept mask.

**Needs.**
1. the AND input reads exactly the stored location (same sym, addend)
2. the read has the store's width and zero/sign extension does not change bits above the stored word's own
3. no memory write, call or asm between read and the store
4. the single def of the temp reaches at_idx

**Checked by.**
1. lines 170, 179 (sym, off)
2. NOTHING (read btype never compared)
3. loop 185-193, not covering LOAD_INDEXED-free writes: STORE, STORE_INDEXED, STORE_POSTINC, BLOCK_COPY, calls, asm are listed; other writers (VLA, SETJMP, atomics-as-ops) not
4. tcc_ir_find_defining_instruction

**Tried.**  2: out/a5.c (signed char read of a union, int store): hit, see csf-changed-mask-ignores-read-width.md

**Open.**  Writers not on the list (line 188-191) were not tried; alias symbols are the known open reports.

## `csf_store_changed_mask`

- hash: 56da408985
- status: draft
- report: csf-changed-mask-ignores-read-width.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bits a STORE to (sym, saddend) can change: ~keep | ones(rest) for `(G & keep) | rest`, else all bits.

**Needs.**
1. the store value is a single-def OR of an AND-of-same-location and another value
2. ~keep covers every bit the AND's result takes from outside the word
3. ones(rest) is a superset of the other side
4. width <=4

**Checked by.**
1. lines 208-217
2. NOTHING (depends on csf_and_of_same_location width/sign)
3. csf_ones_mask depth 6
4. line 206

**Tried.**  2: out/a5.c hit (csf-changed-mask-ignores-read-width.md). Reached with the caller line 415.

**Open.**  The shift into read coordinates is in the caller.

## `csf_width_mask`

- hash: 1ef65ab477
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  trivial. Mask of the low `bytes` bytes; all 64 bits for bytes <=0 or >=8.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  nothing

**Open.**  nothing

## `csf_op_width_mask`

- hash: 9c03ddb218
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  trivial. csf_width_mask of the operand's btype size.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  nothing

**Open.**  nothing

## `csf_demanded_of_input`

- hash: 7f9cadc333
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bits of source slot `slot` of instruction idx that can affect any consumer (AND-mask, shifts by constant, ASSIGN/ZEXT/OR/XOR transparent).

**Needs.**
1. in_mask bounds by the operand's width
2. SHL/SHR demand shifts the right way by k<=63 on a value of the instruction width
3. AND with immediate other uses the immediate's value at the operation width
4. ZEXT/ASSIGN: no sign-extending widening makes more source bits matter

**Checked by.**
1. line 257
2. lines 285-290
3. lines 280-281 (imm truncated by in_mask)
4. NOTHING for ASSIGN of a wider destination from signed narrow source (d & in_mask drops the sign bit's dependence on high result bits)

**Tried.**  a5.c exercised 280-281; not the shift or ASSIGN-sign cases.

**Open.**  Sign-extending ASSIGN (narrow source, wide dest) not attacked: demanded bits of dest above the source width all depend on the source sign bit.

## `csf_slot_is_value_read`

- hash: d71bb5a05f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether source slot is a plain value read (an lval operand there means place contents) rather than an address/opaque id.

**Needs.**
1. every op treating a slot as an address or id is listed
2. default 1 is safe only for ops whose both slots are values

**Checked by.**
1. the case list 468-498
2. NOTHING for ops not listed (e.g. new ops added later); not checked

**Tried.**  a4.c ran lines through 507.

**Open.**  Not attacked: ops outside the list (SELECT's cond, MLA's accum) are handled by neither.

## `csf_is_block_copy_helper`

- hash: 9d49fff01d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  trivial. True for the memcpy/memmove names and their AEABI variants.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  nothing

**Open.**  nothing

## `csf_global_field_read_exists`

- hash: 4cb1b94c74
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Profitability gate: some other instruction reads exactly (sym, addend, btype) as an lval symref.

**Needs.**
1. only a heuristic; a wrong answer costs code size, not correctness

**Checked by.**
1. NOTHING needed for soundness

**Tried.**  Used in a5.c (gate passed through V0 load).

**Open.**  Nothing for correctness.

## `csf_reaches_compare`

- hash: 9317da4ee6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Profitability gate: the value reaches a CMP/TEST_ZERO/FCMP through pure temp steps within depth/budget.

**Needs.**
1. only a heuristic; wrong answer is a missed or useless forward

**Checked by.**
1. NOTHING needed for soundness

**Tried.**  a5.c passed via CMP.

**Open.**  Nothing for correctness.

## `csf_demanded_of_result`

- hash: 27ac121570
- status: draft
- report: csf-demanded-of-result-store-indexed-base-as-redef.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns a bitmask of bits of instruction `idx`'s `TEMP` destination observed by any consumer, falling back to `CSF_ALL64` on unmodelled uses or limits.

**Needs.**
1. `depth > 0`, `*budget >= 0`, and instruction `idx` has a single-def non-lval, non-sym `TEMP` destination `vr`.
2. No instruction before `idx` reads `vr` (e.g. around a back-edge) in any operand slot.
3. Every forward use up to an unconditional redefinition is accumulated via `csf_demanded_of_input`, including `src1`/`src2` on a self-redefining instruction, and returning `CSF_ALL64` for `STORE_INDEXED`/`STORE_POSTINC` `dest` uses, `lval` `dest`, `MLA`/`UMAAL` accumulators, `SELECT` condition, and barrel-shifted uses.
4. Does not stop scanning at a conditional redefinition across branches.

**Checked by.**
1. `copy_source_load_fwd.c:300-309`
2. `copy_source_load_fwd.c:315-329` (checks `src1`/`src2`; NOTHING for `MLA`/`SELECT`/`UMAAL` or `lval` `dest` before `idx`)
3. `copy_source_load_fwd.c:336-360` (checks `dest_is_lval`, `MLA` accum, `SELECT` cond, barrel shift; NOTHING for `STORE_INDEXED`/`STORE_POSTINC` `dest` with `is_lval == 0` which hits `break` at 341, NOTHING for `src1`/`src2` before `break` when `dest == vr`, NOTHING for `UMAAL`)
4. NOTHING (`break` at `copy_source_load_fwd.c:341` is purely linear).

**Tried.**  `out/test_csf_demand_bug2.c` (`hit` at `-O1`/`-O2`/`-Os`: `x.p[2] = 777` emits `STORE_INDEXED` with `dest == T20` and `is_lval == 0`, causing `csf_demanded_of_result` to break and return `demand == 0`, so `G.p = other` is ignored and `777` overwrites `other[2]`; `same` with `TCC_DISABLE_PASS=copy_source_load_fwd`). Also `out/test_csf_demand.c`, `out/test_csf_fwd_src5.c`, `out/test_csf_fwd_src6.c` (37/49 lines, `same`).

**Open.**  `csf-demanded-of-result-store-indexed-base-as-redef.md` filed; conditional redef and `UMAAL` remain by inspection.

## `csf_store_effect`

- hash: c07b6f37da
- status: draft
- report: csf-changed-mask-ignores-read-width.md, csfwd-ignores-alias-symbol.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Classifies whether store `idx` may write the forwarded global range `[gaddend, gaddend+width)` of `gsym` (`1`), the local copy range `[lbase, lbase+width)` (`2`), neither (`0`), or is opaque (`-1`).

**Needs.**
1. `wbytes` reflects the actual stored byte width (`src1.btype` for `STORE_INDEXED`, `dest.btype` for `STORE`).
2. `STORE_INDEXED` checks `SYMREF` base against `gsym` and its aliases, returning `-1` for any non-`SYMREF` base.
3. Global `SYMREF` dest checks `gsym` and its aliases; overlapping byte ranges return `0` only if `(changed & demand) == 0` with sound `changed` (accounting for read width in `csf_and_of_same_location`) and sound `demand`.
4. Direct `VAR`/`PARAM` local writes (`irop_is_local && !is_sym && !is_llocal && vreg >= 0`) cannot overlap `lbase` (anonymous `StackLoc` with `vreg == -1`) or `gsym`.
5. Resolvable frame stores (`csf_addr_frame_off`) overlapping `[lbase, lbase+width)` return `2`; opaque pointer stores return `-1`.

**Checked by.**
1. `copy_source_load_fwd.c:381-383` (uses `dest.btype`, safe because `STORE_INDEXED` returns at 388-398 without using `wbytes`)
2. `copy_source_load_fwd.c:388-398` (NOTHING for symbol aliases — `csfwd-ignores-alias-symbol.md`)
3. `copy_source_load_fwd.c:401-427` (NOTHING for symbol aliases — `csfwd-ignores-alias-symbol.md`; `csf_and_of_same_location` read width — `csf-changed-mask-ignores-read-width.md`; pairs with `csf_demanded_of_result` when `demand == 0`)
4. `copy_source_load_fwd.c:435-444` and `memref.c:93` (`memloc_of` requires `vreg == -1` for `MEMLOC_FRAME`)
5. `copy_source_load_fwd.c:447-454`

**Tried.**  `out/test_csf_fwd_src5.c` (26/43 lines, `same`), `out/test_rse_csf_cov.c` (19/43 lines covering `STORE_INDEXED` at 390-397, `same`), and `out/test_csf_demand_bug2.c` (`hit` via `demand == 0` from `csf_demanded_of_result`).

**Open.**  Nothing beyond the two open reports and `csf-demanded-of-result-store-indexed-base-as-redef.md`.

## `csf_store_forwarded_source`

- hash: b49cc42ae4
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Matches a local-copy store `x <- Tw` whose value traces via `ASSIGN`s back to a preceding non-volatile global store `G.f <- Tv` with no intervening memory writes or calls, returning `G.f` and the store index.

**Needs.**
1. Chased `ASSIGN` chain stays within 8 hops, uses non-lval/non-sym sources, and no intermediate vreg in `chain` is redefined between `j` and `cd`.
2. Nearest preceding `TCCIR_OP_STORE` `j` targets a non-volatile `SYMREF` lvalue (both `sym->type.t & VT_VOLATILE` and `d.is_volatile` clear) whose `src1` matches `chain`.
3. No instruction in `(j, copy_idx)` writes memory, calls, runs asm/setjmp, or transfers/joins control (`JUMP`, `JUMPIF`, `is_jump_target`) so `j` dominates `copy_idx` with `G.f == x`.

**Checked by.**
1. `copy_source_load_fwd.c:614-627` (NOTHING for intermediate `chain` redefinition between `j` and `cd`)
2. `copy_source_load_fwd.c:631-646` (checks `r->sym->type.t & VT_VOLATILE` at 638; NOTHING for `d.is_volatile`)
3. `copy_source_load_fwd.c:648-656` (checks 7 write/call/asm ops; NOTHING for `JUMP`/`JUMPIF`/`is_jump_target`/`SETJMP`/`ASM_OUTPUT`/other `dest.is_lval` ops).

**Tried.**  `out/test_csf_fwd_src6.c` (39/42 lines, `same`), `out/test_csf_cond_bug.c` (`same` — `VAR`s emit `LOAD` rather than `ASSIGN` and caller line 796 requires single-def `vvr`).

**Open.**  Missing control-flow/jump-target check in `(j, copy_idx)` and `d.is_volatile` check by inspection; no C reproducer hit `ASSIGN` across a branch.
