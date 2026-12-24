# source/opt/analysis/alias.c

## `ir_opt_store_btype_size_bytes`

- hash: d04e69061a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of an access of the given IROP btype; 0 for STRUCT/FUNC/unknown.

**Needs.**  Deciding (many passes rely on it).
1. The width is the real access width: complex FLOAT32/FLOAT64 (is_complex, two halves) is 8/16 bytes, but only the btype is passed, so the result is 4/8.
2. 0 is treated as "unknown" by every caller.

**Checked by.**  1: NOTHING in this function; dead_lea_store.c: dlea_read_width doubles it for is_complex, other callers (const_sim.c, copy_source_load_fwd.c csf_store_effect, byte_store_merge.c, licm.c) do not. 2: callers default (4, 1, or skip); not uniformly (memloc_of gives size 0).

**Tried.**  1: p1/p3 (struct copy then complex-float store into union, then compare with the global), p2 (const_sim loop, complex store over a known slot, read of the upper half): all "same", the passes did not engage or are guarded elsewhere.

**Open.**  Complex stores in const_sim, csf_store_effect, byte_store_merge, memloc_of were not shown to be wrong; could not make a path reach them.

## `ir_opt_stack_slot_range_for_offset`

- hash: 7fbfefe943
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives the [offset, offset+size) range of the frame slot that contains the frame offset; 0 if none.

**Needs.**  Deciding.
1. The slot found contains frame_offset (exact-offset hit may be a slot whose size is smaller, or 0).
2. Slots do not overlap, else the first match is taken.
3. Unknown offset answers 0 and the caller treats that as "may alias".

**Checked by.**  1: the by-offset hit is not range-checked (tcc_ir_stack_slot_by_offset matches the start offset only, which is contained); size<=0 rejected line 62. 2: NOTHING. 3: licm.c: licm_slot_addr_escapes (`&&` chain falls to refs=1).

**Tried.**  out/p6.c (loop reading t[0] with &t[1], &u[0] taken outside the loop; licm_slot_addr_escapes): 7/19 lines, same at every level.

**Open.**  Overlapping slots (reused/shared stack slots) not examined.

## `stackoff_same_slot`

- hash: 56694acbe1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when both operands are STACKOFF with equal imm32, local and llocal flags.

**Needs.**  Deciding (a "yes" is used as same address).
1. imm32 is the offset: false for STRUCT-typed operands (offset in u.s.aux_data), so two different slots could compare equal on pool index.
2. Width/lval/param flags are not compared; callers must.

**Checked by.**  1: NOTHING (licm.c comment says operand_references_slot cannot be used for STRUCT operands, confirming the hazard). 2: callers.

**Tried.**  out/p5.c sb6() (`if (a > b) t[0] = 1; else t[0] = 0; if (t[0])`, the stack_bool diamond shape): 4/4 lines, same at every level.

**Open.**  Struct-typed STACKOFF operands with equal pool index but different offsets not built.

## `operand_references_slot`

- hash: 52ba886fc7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Same test as stackoff_same_slot with the operand/slot roles named.

**Needs.**  Same as stackoff_same_slot: exact offset only (an operand inside a larger slot at a different offset is "no"), imm32 only valid for non-STRUCT.

**Checked by.**  1, 2: NOTHING; an "inside the slot at another offset" operand answers 0, which is unsafe for a "may alias" use.

**Tried.**  out/p5.c sb6(): 3/4 lines (80 not), same at every level.

**Open.**  The two functions are duplicates; they must stay in step.

## `is_stack_address_operand`

- hash: 3073d49520
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Operand is a local frame address (STACKOFF, not an lvalue).

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  ran in p2/p3, no difference.

**Open.**  nothing.

## `find_deref_use_operand`

- hash: d4b0689d3f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the single operand of the consumer that dereferences vreg (lval with that vreg); returns which (1, 2, 0=dest).

**Needs.**  Deciding.
1. vreg must not also be used as a plain value in another operand of the same quad (`*p = p`).
2. A 3rd operand (scale of an indexed op) is not scanned.
3. The caller's `which == 3` test never fires (dest is 0): stores are folded despite the comment.

**Checked by.**  1: lea_fold.c: single-use scan of the ADD result (add_uses_real == 1); for the direct LEA use the scan finds first user only (not counted). 2: lea_fold.c LOAD_INDEXED special case before. 3: NOTHING.

**Tried.**  p1-p3 ran this function (16 of 21 lines); no miscompile.

**Open.**  Direct LEA to `*p = p` style consumer not tested; comment/value mismatch in lea_fold.c only.

## `ir_opt_addr_walk`

- hash: 1424bdbddf
- status: draft
- report: symref-cse-drops-unsigned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Follows a TEMP vreg back through at most max_hops single defs (ADD/SUB #imm, LEA, ASSIGN) to `&sym + off` or an anonymous frame slot + off; returns 1 and fills IRAddrKey, else 0.

**Needs.**
1. The vreg is a TEMP inside the def map, and each hop's def is the one that reaches the use (single def, or latest def before before_idx).
2. Only address-preserving ops are crossed: ADD/SUB with an immediate src2, LEA, ASSIGN of an address, with no narrowing/extension.
3. Offsets accumulate without wrap/mixing (sign of SUB, 64-bit acc).
4. The base is a non-lvalue symbol or non-lvalue local frame slot (not a load through it).
5. A frame slot with a VAR vreg is not keyed by offset (all VARs report offset 0).
6. Two keys with different syms mean different objects (alias symbols, weak/extern redeclarations).
7. The def's operand is not clobbered between def and use (no redefinition of the inner vreg after d).

**Checked by.**
1. alias.c:131-135, 139 (def_count == 1), 141 / 144 (def_at; multi-def marked negative in byte_store_merge.c rse def map)
2. alias.c:149-154 (src2 immediate), 181-184 (lval refused); width/extension of dq dest NOT checked
3. alias.c:155-156, 165, 177 (int64_t)
4. alias.c:159, 173-174, 181
5. alias.c:172-174 (VAR vreg refused; non-TEMP rejected at 131)
6. NOTHING (key carries only the Sym*; callers compare syms)
7. alias.c:139 (single def of the outer temp); the inner vreg nv relies on the same single-def test at next hop

**Tried.**
- a1.c, a5.c: frame-array pointer chains with +/- offsets, loops, conditional pointer select: same (dead_local_slot not reached on a1: missed, 0 of 50 lines).
- a3.c: byte stores through buf+k chains: same.
- a2.c/b1.c: alias of a global (`al` aliasing `ga`): hit at -O1+, known bugs global-sl-fwd-ignores-alias-symbol.md (b1, and a2's h; TCC_DISABLE_PASS=global_sl_fwd fixes b1) and load-cse-ignores-alias-symbol.md (a2's h needs global_sl_fwd,ssa:load_cse off). The walk keys by Sym* only.
- a4.c/b2.c/b3.c: byte stores to a global through gb+1/gb+2 pointers: hit, ffff9998 vs 9b9a9998: known bug symref-cse-drops-unsigned.md (ssa:cprop rewrites `*(gb+k)` to `*Tn` and drops is_unsigned, so LDRSB; not this function). a2's f shows it in irexec with input 6.

**Open.**  Lines 135, 140, 146, 150, 153-156, 163, 174-179, 182-191 mostly did not run (SUB, ANY_VREG, LATEST_DEF, frame-slot results): dead_local_slot callers were never reached by my programs. The judge failed to build for a while at the start. Weak card: the SUB/LATEST_DEF paths are unexercised. Condition 6 is attacked, not guarded. Condition 6 is the alias-symbol family of docs/bugs (*-ignores-alias-symbol.md).
