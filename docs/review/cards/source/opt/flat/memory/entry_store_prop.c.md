# source/opt/flat/memory/entry_store_prop.c

## `tcc_ir_opt_param_home_fwd`

- hash: f3fd575f85
- status: draft
- report: param-home-fwd-ignores-derived-pointer-store.md, param-home-fwd-ignores-static-chain.md
- by: Kimi (exact model version unavailable), 2026-12-03; updated by Antigravity, 2026-12-18
- kind: rewrites

**Says.** A word of a by-value parameter that still has its incoming value can be read as the incoming PARAM (or the TEMP loaded from the incoming stack word), and its entry home store can go when no other read needs the home.

**Needs.**

1. The candidate home store runs unconditionally before every use that is rewritten.
2. The saved operand is the value stored at entry and is never redefined into another value before a rewritten use.
3. A forwarded read observes exactly the stored four bytes, with no volatile access, trapping access or extension change.
4. Every direct access overlapping the home is seen: every write rejects the home, and every read is either forwarded or keeps the entry store.
5. Every address through which another instruction can read or write the home also rejects it, including pointers derived from another offset in the same object.
6. Dropping the entry store is allowed only when no unforwarded read remains; keeping a home because of a partial or non-word read must not discard that read's bytes.
7. Inline asm, label addresses and returns-twice calls cannot introduce an unobserved change or a second entry into the region.
8. The home limit and the call/register-pressure budget may only decline a rewrite, never make an accepted rewrite wrong.
9. The scans' instruction indices and operand facts remain valid while all selected homes are rewritten.
10. No other function reads or writes the home through the static chain.
11. The width taken for an aggregate operand covers every home the operand overlaps.
12. A saved PARAM is not written through its own address (`&p`).

**Checked by.**

1. Candidates are collected only before the first non-entry jump target or control-flow instruction (1678-1685); collection is a straight prefix of the function entry.
2. Only a PARAM or a TEMP whose nearest earlier definition is an accepted incoming stack-word LOAD is saved (1693-1706, `phf_stack_word_load` at 1642-1655). Other PARAM/TEMP destination writes mark the candidate bad (1750-1756), except FUNCPARAM setup instructions.
3. Both the store and replacement read must be non-64-bit, non-complex INT32, non-llocal and non-volatile (1688-1695, 1822-1825). Volatile homes and reads are excluded or retained at 1691, 1789 and 1824.
4. All four operand positions are scanned (1729-1791). Widths and complex extents are computed at 1767-1773; direct overlapping stores set `bad`, indexed/block/other writes abort (1775-1784), and non-exact or volatile reads set `keep` (1785-1790). The entry store is removed only for `!bad && !keep` (1843-1847).
5. NOTHING for derived pointers. Only a direct non-lvalue STACKOFF whose own offset intersects `[lo,hi)` aborts (1760-1765). A base outside that range followed by pointer arithmetic or `STORE_INDEXED` is not resolved: the report.
6. `keep` prevents only the store deletion (1785-1790, 1843-1847); the pass never deletes a read. Exact reads are replaced at 1805-1841.
7. The function returns without rewriting for inline asm, label addresses, returns-twice calls, static-chain children, and parents with nested functions (1664-1666).
8. Collection stops at `PHF_MAX` candidates (1677-1678), and a call makes the whole pass return when candidates exceed the budget (1794-1803). Both paths leave the IR unchanged.
9. All candidate and alias scans finish before the rewrite loop (1728-1803 versus 1805-1848). The rewrites change operands and turn only entry STOREs into NOPs; no instruction is inserted or removed, so saved indices remain valid.
10. Entry check `ir->has_static_chain || (tcc_state && tcc_state->nb_nested_funcs > 0)` (1665) skips both static-chain children writing parent stack slots and parents whose stack slots may be captured.
11. NOTHING. An operand without a scalar width gets `hi - lo`, the extent of the homes, not its own size: one that starts below `lo` can be
    skipped although it reaches a home.
12. NOTHING in the pass: it does not ask for `addrtaken`.

**Tried.**

- 5: `/tmp/tinycc-review/param_home_fwd/param_home_fwd_2.c`, reduced from `gcc.dg/20020607-1.c`: host and -O0 print `1 0 0 0 0 0`; -O1/-O2/-Os print `1 0 7 0 0 7`; disabling `param_home_fwd` restores the host result. The dump shows `Addr[StackLoc[-20]]; STORE_INDEXED #8` writing the `-12` home whose read became `P3`. See the report.
- 5, second shape: `param_home_fwd_v/phfd_dwrite.c`, a plain STORE through `k ? &s.c : &g`: `6 6` for `9 6` at -O1 up. In the report.
- 5, read only: `phfd_dread.c` stayed right because all three entry stores were still there, so `Addr[StackLoc[-12]]` is inside
  `[lo,hi)` and the pass returns.
- 10: `phfb_nested.c` (the child writes) and `phfc_nestread.c` (the child reads) are wrong at -O1 up. See the report.
- 2, stack-word TEMP path: reached by `phfc_nesttemp.c`, with `-fno-pic` only, and wrong there because of condition 10. The five-word
  `param_home_fwd_3.c` is left alone with `-fno-pic` too; in `param_home_fwd_4.c` SRA had removed all candidate homes.
- 12: `phf_addrparam.c` stayed right because a scalar parameter reaches the home through a TEMP (`T0 <-- P0 [LOAD]`), which is no candidate.

**Open.** A correct (not miscompiled) rewrite of a stack-word TEMP was not seen. Condition 5 for a read without a write has no program.
Condition 11: no aggregate operand on a home was seen in a dump. Condition 12: whether an earlier pass can make a scalar parameter's
store `StackLoc <-- P` was not checked. The fourth operand of UMAAL was not attacked separately.

- verified: Claude Opus 5.5, 2026-12-03: the report is right and reproduced, and has a second shape; needs 10, 11 and 12 were missing, 10 is a
  bug; 7 claimed that ordinary calls cannot reach an unescaped home. `chk.sh` takes the dump and the IR interpreter run without the
  `-fno-pic` that run.py uses, so its dump can show a pass declining that rewrites in the program that ran.

## `tcc_ir_opt_entry_store_prop`

- hash: cee60a5715
- status: draft
- report: entry-store-scan-passes-ijmp.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Collects the constant (or stack-address) stores of the entry block, drops every entry that something later may overwrite (stores, block copies, asm, escaped addresses, pointer stores), and forwards the survivors into later reads of the same slot (deref through a LEA temp, LOAD_INDEXED, direct StackLoc reads, folded arithmetic operands).

**Needs.**
1. A collected store dominates every later read: the entry scan covers only straight-line code from instruction 0.
2. Nothing between the store and the read writes the slot: direct stores, STORE_INDEXED, STORE_POSTINC, BLOCK_COPY.
3. Asm (outputs, memory clobbers) in the entry block as well as after it does not write the slot.
4. No call or pointer store writes the slot through an escaped address.
5. A pointer used for forwarding names exactly one address (single definition) at the read.
6. A forwarded value has the width and signedness of the read.
7. Volatile reads are not forwarded.
8. Overlapping partial stores kill the entry.

**Checked by.**
1. 491, 496 stop at jump target, JUMP, JUMPIF only: IJMP is not tested (bug entry-store-scan-passes-ijmp.md).
2. 590-598 (overlap in the entry), 653-724 (after), 1159, 1186 (idx gate), 1347 (runtime index).
3. 672 for asm after the entry block; the entry block itself: NOTHING (known bug entry-store-ignores-asm-output-in-entry-block.md).
4. 726-786 (address taken, escape map), 1216-1256 (call params), 1259-1292.
5. 823-868 `maybe` flag, 1391, 1442.
6. 1469, 1542, 1604-1606 (Phase 3b and 3c); Phase 3 (1397-1417) has no width test: attacked, not guarded.
7. 1378, 1436, 1526, 1587.
8. 590-598, 708-716.

**Tried.**  
- 6: w1.c, w2.c, w4.c (narrow char read at an int/short entry's offset through a cast pointer): same, Phase 3 did not fire (the address-taken scan at 741 removes the entries).
- 5: x2.c, x4.c (pointer chosen by a condition, store through it): same.
- 2/4: y1.c (struct copy after a store), y2.c (runtime byte store), y4.c (runtime aliasing store): same; x1.c, y3.c: missed (under a quarter ran).
- x3.c: unclean (UB), not retried.

**Open.**  Weak on Phase 3 (width) and on Phase 3b/3c folds: the code ran in about a third of the lines per program. Phase 2 LEA tracking (876-1092) only partly reached. Lines 1-443 helpers (esp_*) were not reviewed.

## `ir_opt_get_rodata_bytes`

- hash: 4a72d3b3e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a pointer to the bytes of a read-only, defined, relocation-free symbol object (and bytes left after the addend), else NULL.

**Needs.**  1. symref valid, addend >= 0
2. sym defined (not tentative, not undef), section read-only with data
3. object lies inside section data
4. no relocation inside the object
5. out_size does not underflow (addend <= st_size)
6. the object cannot be replaced at link time (weak)

**Checked by.**  1: l.36. 2: l.40,46,50,52. 3: l.58 (uses whole st_size, conservative). 4: l.67. 5: NOTHING in this function (addend > st_size gives huge out_size); the only caller passes the source of a BLOCK_COPY (an initializer image or the strcpy fold's string literal, whose addend stays inside the literal). 6: NOTHING (no sym->a.weak test); a BLOCK_COPY source is an anonymous symbol, never weak.

**Tried.**  out/cov2.c (verifier, scpy: the strcpy fold's BLOCK_COPY from a string literal): same, 18 of 32 lines. A strcpy from `"abcdefghijk" + 4` (addend 4) also gives the -O0 output at -O1.

**Open.**  Weak or alias const objects as BLOCK_COPY source were not constructed; the offset+st_size bound ignores addend (conservative). Deciding function.

## `esp_slot`

- hash: 4157996e0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pointer to the address-map cell of a vreg, or NULL.

**Needs.**  none beyond the types

**Checked by.**  Trivial: bounds t in 1..3 and p <= max[t] (l.102); vr<0 (l.99).

**Tried.**  none

**Open.**  nothing

## `esp_value_vreg`

- hash: ffa1d3ff70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The vreg whose own value (not a dereference) the operand reads, or -1.

**Needs.**  none beyond the types

**Checked by.**  Trivial; -1 is the safe answer (lval, llocal, sym).

**Tried.**  none

**Open.**  nothing

## `esp_operand_addr`

- hash: fb61126fee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frame-object address an operand evaluates to: direct local non-lval STACKOFF, else the map cell of its value vreg.

**Needs.**  1. a direct StackLoc address is non-lval, non-llocal, local
2. a vreg operand read as a value, not deref, gives the map cell

**Checked by.**  1: l.127. 2: l.134 via esp_value_vreg.

**Tried.**  Read only; direct-address and vreg paths covered by chain_short.c (same).

**Open.**  Does not fold the direct offset to the object base (callers do). Deciding.

## `esp_merge`

- hash: 2d3e9875b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Joins address `a` into `*into` on the NONE<ONE<MANY lattice; returns 1 if it changed.

**Needs.**  1. returns 1 exactly when *into changed (fixpoint termination)
2. two different offsets give MANY

**Checked by.**  1: l.147,152, else 0 (l.143,154). 2: l.149.

**Tried.**  chain_short.c reached 8 of 10 lines.

**Open.**  Compares raw off; callers fold to object base first for direct operands only. Deciding.

## `esp_is_derivation`

- hash: 713f424ba2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for ops whose vreg result may be an address derived from an operand.

**Needs.**  none beyond the types

**Checked by.**  Trivial: a missing op only makes uses escape (esp_for_each_escape treats them as escaping operands).

**Tried.**  none

**Open.**  nothing

## `esp_object_base`

- hash: ccecdbb762
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Start offset of the frame object holding `off`, or `off` itself when unknown.

**Needs.**  none beyond the types

**Checked by.**  Trivial; unknown object keeps raw offset, which merges to MANY with other offsets (safe).

**Tried.**  none

**Open.**  nothing

## `esp_build_map`

- hash: 37062e9ba8
- status: draft
- report: esp-escape-ignored-when-fixpoint-fails.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds per-vreg frame-object map to a fixpoint; returns 0 if 64 rounds did not converge.

**Needs.**  1. every derivation def is merged (flow-insensitive)
2. a 0 return is honoured by the caller as 'everything escapes'

**Checked by.**  1: l.209-230. 2: NOTHING in the caller (see bug): the failed map yields no escapes and the caller only invalidates when something was collected.

**Tried.**  out/chain.c: 90-link reverse chain, tcc -O1/-O2/-Os give 4 instead of 176 (hit). Short chain: correct.

**Open.**  Whether other pointer-carrying operands beyond slot 2 exist. Deciding.

## `esp_free_map`

- hash: a4c4a84a7a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the three per-type vreg tables.

**Needs.**  none beyond the types

**Checked by.**  Trivial (also fine after memset-zero map; tables allocated l.201 before any early exit).

**Tried.**  none

**Open.**  nothing

## `esp_for_each_escape`

- hash: 20ca87e179
- status: draft
- report: esp-escape-ignored-when-fixpoint-fails.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Calls fn for each escaping use of a frame address through the map; returns 0 when the map failed.

**Needs.**  1. on map failure the caller must be able to learn nothing was checked
2. every non-skipped operand use of a tracked address is reported

**Checked by.**  1: returns ok, but reports nothing; the caller's `esc.count + esc.many > 0` guard defeats it: NOTHING (bug). 2: l.261-280; skips only CMP/TEST_ZERO, indexed/postinc/blockcopy/prefetch bases.

**Tried.**  chain.c hit.

**Open.**  Only operand slots 0-2 are examined; INLINE_ASM operand escape is an open report. Deciding.

## `esp_collect`

- hash: 5f16e8a4d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accumulates distinct escaping object offsets, or the many flag.

**Needs.**  none beyond the types

**Checked by.**  Trivial dedup/append; realloc doubling.

**Tried.**  none

**Open.**  nothing

## `esp_fold_imm`

- hash: d5db9dca2f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Folds ADD/SUB/MUL/AND/OR/XOR of two uint32 immediates with wraparound; default is XOR.

**Needs.**  1. only called with the six ops
2. wraparound uint32 matches int32 semantic

**Checked by.**  1: caller line ~1528 filters ops (not read here). 2: unsigned arithmetic.

**Tried.**  out/cov1.c (verifier, fold: `100 - a[0]`, `a[0] * 3`, `a[0] ^ 12` after a call): same, 8 of 14 lines.

**Open.**  Caller's op filter not verified.

## `esp_ro_param`

- hash: fbd9d6fb91
- status: draft
- report: dls-yf-view-var-argument-read-not-recorded.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True if the FUNCPARAMVAL feeds a call parameter the callee neither escapes nor writes.

**Needs.**  none beyond the types (answer depends on tcc_ir_yf_param)

**Checked by.**  Delegates to lifetime.c tcc_ir_yf_param (noescape && readonly); run by out/ro0.yc (rework).

**Tried.**  out/cov3.c (verifier, #pragma yasc, a `const int *` parameter): same, but esp_ro_param did not run: ir->yf_calls is only filled under -fyasc-facts in the safe default (strict lifetimes, call.c:1594), and the judge builds every program with -ccompat (qemu_run ccompat=True). Rework 2026-12-10: a .yc file is judged in yasc mode and tcc compiles it in the safe default whatever -ccompat says (libtcc.c:2501-2506, yasc_file_enter), so strict lifetimes and -fyasc-facts are on: out/ro0.yc (`const int *view` parameter, `&a[0]` passed directly): same, esp_ro_param 6 of 6 lines ran, esp_in_ro 4 of 5. out/ro1.yc and out/ro2.yc (the address kept in a `const int *view` variable): hit at -O1/-O2/-Os, fixed by TCC_DISABLE_PASS=dead_local_slot (not by entry_store) and by -fno-yasc-facts: the stores are deleted by dead_local_slot, not by this pass (report dls-yf-view-var-argument-read-not-recorded.md).

**Open.**  Correctness of the readonly summary (lifetime.c tcc_ir_yf_note_call) not examined; a write-through (non-const) view argument not tried.

## `esp_in_ro`

- hash: 2b11f94526
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if off lies in one of the read-only object ranges.

**Needs.**  none beyond the types

**Checked by.**  Trivial half-open range test.

**Tried.**  none

**Open.**  nothing

## `phf_stack_word_load`

- hash: b42fb71c04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the entry LOAD defining TEMP vr from an incoming stack-argument word, or -1.

**Needs.**  1. the nearest earlier def is a plain int32 non-volatile param-slot LOAD
2. the stack word is not rewritten between the load and `before` (caller)

**Checked by.**  1: l.1647-1653. 2: caller, not read here.

**Tried.**  out/cov2.c (verifier, straddle: a 12-byte struct in r2, r3 and one stack word, read in a loop): same, 11 of 14 lines.

**Open.**  The backward scan does not stop at a jump target; relies on TEMP single def and the caller for 2. Deciding.

## `esp_ro_objects`

- hash: 078d3212ad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the frame extents (lo,hi) whose every non-lvalue address occurrence is the argument of a call parameter that yasc facts mark noescape and readonly (directly, or through a single-def temp whose uses are all such arguments); calls then cannot change them.

**Needs.**
1. Without yasc facts (`ir->yf_calls` NULL) the result is empty.
2. Every address of the object is found: all operand slots, in every instruction, with no form the scan skips (non-STACKOFF tags, VAR-backed vreg != -1, 4th operand).
3. Extent identity: the same object always yields the same (lo,hi) key, and different views of one object do not become different keys.
4. A temp counted as a safe carrier has exactly one def and every use is a read-only parameter argument.
5. A param position (call id, param idx) maps to the callee's declared parameter that is const and view (sret shift, by-value structs, wide args, indirect calls).
6. A hole in the extent table (too many objects) yields none, and the arrays do not overflow.
7. Direct (lvalue) accesses to the object are writes/reads the caller's pass sees, not calls' effects.

**Checked by.**
1. line 357.
2. lines 400 (only STACKOFF, non-lval, vreg -1 forms are taken as addresses; any other form that holds a frame address is not seen by this function) and 395: k<3 only. NOTHING for the VAR-backed form (related to open report dls-yf-view-var-argument-read-not-recorded, not met here).
3. lines 403-404, 414-416 (extents merged in frame.c: tcc_ir_frame_object_at); a failed lookup falls back to (off,off+1): NOTHING for that fallback with an escaped neighbour.
4. lines 381-384 (tdef counts defs up to 2, tbad on any other use), 412.
5. tcc_ir_yf_param (lifetime.c 525-538) via line 349; the encoding of idx is trusted: NOTHING in this file.
6. lines 419-420, 427.
7. NOTHING here (caller's business, entry_store_prop.c 741-782, 1225-1244).

**Tried.**
- out/a1.yc: `inout` pointer then `const view` param after a long long, a two-int struct by value, and extra int params; the call writes a[0], b is read only; a[0] must be re-read after the call: same (57 of 64 lines ran). Param index shift for wide arguments does not occur.
- out/a2.yc: the same with a struct-return buffer (sret), the const view parameter before and after the inout one, and a call through a function pointer: same.
- 5: by-value struct, long long, sret and indirect calls give the right param index (no program missed).

**Open.**
- Lines 365, 376, 392, 404-406, 416, 420 never ran in my programs (no non-frame-object extents, no 4th-operand ops, no overflow of ESP_MAX_RO).
- The (off,off+1) fallback when the object is not in the frame table was not attacked.
- Weak: only 2 programs; the function is tame, it errs towards "not read-only" on every form it does not know.
