# source/opt/flat/dce/dead_addrvar_elim.c

## `tcc_ir_opt_dead_addrvar_elim`

- hash: 53b3386067
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: rewrites

**Says.**  For each address-taken VAR that the frame-pointer facts show is never read, it NOPs the writes to it by name,
the LEAs of it, the stores through those addresses and the copies and arithmetic that carry them.

**Needs.**
1. The VAR is not read by name in this function.
2. It is not read through any pointer, and its address does not escape, including through a variable that holds it.
3. No other function reads it (static chain).
4. Every access through a deleted address definition is deleted too.
5. A deleted store or copy can only refer to dead objects (the pointer is exact, not one of several).
6. A deleted write is not observable by itself (volatile), whether through a pointer or by name.
7. A deleted copy's destination is not used by anything that remains.
8. The facts are current for this IR.

**Checked by.**
1. 38 (`var_direct_read`, set in `frame_ptr.c: fp_build` step 3).
2. 38 (`read`, `lea_into_var`, `read_all`); `fp_build` step 3 reads the object when the holder's address is taken.
3. NOTHING (dead-addrvar-ignores-static-chain.md).
4. 98-99 are meant to, but never take a STORE_INDEXED with a vreg base (dead-addrvar-keeps-indexed-store.md).
5. 38 (`many`, `inexact`), 52.
6. Through a pointer: `fp_build` step 3 (`tcc_ir_instr_access_is_volatile`). By name (line 79): NOTHING.
7. 38 and `fp_build` steps 2-3 (facts follow the copy; any other use marks the object read).
8. `frame_ptr.c: ir_opt_frame_ptr` (generation and instruction count). Not shown by any verdict.

**Tried.**
- 3: out/chain.c, hit. 4: out/stray.c, hit (out/q.c, r.c, s.c: stray write seen by irexec).
- 6 by name: out/vol.c (`volatile int v; v = a; v = 2;` with an unused `&v + k`): `v = 2` is absent from the -O1 code and
  present with `TCC_DISABLE_PASS=dead_addrvar`. Checked in the disassembly only; the judge compares output and cannot see
  it, so no report.
- 2: out/a.c, d.c, e.c, g.c, i.c (address held in a variable whose own address is passed on): same; no rewrite line ran, so
  they show only that the object was kept. out/sj.c (setjmp/longjmp), out/as.c (asm operands): same, also with nothing deleted.
- 5, 7: out/l.c, m.c, n.c: same; attacked, not proven. out/un.c (loops, pointer to one of two locals): same, nothing deleted.
- 8: out/un.c: same, but no rewrite line ran and the second caller (`regalloc_entry.c:2775`) was not shown reached: weak.
- 4 with memset of a u64 (out/ms.c): same; the LEA was deleted, the store branch (100-104) did not run.

**Open.**
- The volatile by-name write (condition 6) needs a report if a disassembly-only finding is accepted; the fix is a
  volatile test on line 79.
- Inline asm and setjmp/longjmp: one judged program each (as.c, sj.c); no rewrite line ran in either, so they
  prove nothing about deletion.
- The direct call in `regalloc_entry.c:2775` is outside the `dead_addrvar` pipeline entry and was not examined.
- `fp_address_def` and the anonymous StackLoc objects of `frame_ptr.c` were read, not attacked.

## `dav_pos_dead`

- hash: 86b807676b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when VAR position pos is an address-taken VAR that nothing reads (by name, through a pointer, or via a MANY pointer), so every write to it and every LEA/copy of its address may be deleted.

**Needs.**
1. pos is in range and has an object (has_lea, i.e. it is address-taken into a TEMP).
2. No LEA into a VAR (the address escapes the facts).
3. No read through any pointer, and not inexact / MANY.
4. The VAR is never read by name, including as the base of `*v = x` (a use in the dest slot).
5. No MANY node was used anywhere (read_all).

**Checked by.**
1. line 33 and has_lea on line 38.
2. line 38 lea_into_var.
3. line 38 read, inexact, many.
4. frame_ptr.c fp_build step 3: var_direct_read, set from src1/src2/accum operands only. A VAR used as the dest of a non-defining op (`*v = x`, STORE through a VAR pointer) is NOT marked: NOTHING at this function. Reached only if a pass leaves a VAR as a deref-store base.
5. line 39 read_all.

**Tried.**  4: a1.c, a2.c, a3.c -- an address-taken pointer VAR written only through a pointer and then used as a store base. Earlier passes (ptr_local_fwd, dead_var_store) forwarded the stores and removed the LEA before dead_addrvar ran, and the IR stored through a TEMP copy of the VAR (`T5 <-- V0; T5*DEREF <-- ..`), which marks V0 as read by name. Verdict same; no miscompile found.

**Open.**  Whether any pass at -O1/-O2 folds `T <-- V` into a `V***DEREF***` store dest; if so condition 4 is a real gap.

## `dav_var_dead`

- hash: 8dae0e1224
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when vreg vr is a VAR that dav_pos_dead calls dead.

**Needs.**
1. vr is a VAR vreg (not a TEMP/PARAM).
2. Everything dav_pos_dead needs.

**Checked by.**
1. lines 44-45.
2. dav_pos_dead (line 46).

**Tried.**  Nothing separate; a3.c ran lines 44, 46 (line 45, the non-VAR exit, was reached by the other nodes).

**Open.**  nothing

## `dav_node_dead`

- hash: 5da2ed6ac7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when node nd points exactly (not inexact, not MANY) at a dead VAR object, i.e. a store or copy through it may be deleted.

**Needs.**
1. nd is a valid node and points at one object (not NONE or MANY).
2. The node holds no value that is not a tracked address (inexact).
3. The object is a VAR (anonymous StackLocs are not handled here) that is dead.
4. Every other use of the node is itself deleted here, so a kept use does not read a deleted copy (caller's concern: the copy rule at line 109 deletes any ASSIGN/ADD/SUB/LOAD/STORE copy into a node).

**Checked by.**
1. line 52 (nd<0, node_obj<0 covers NONE and MANY).
2. line 52 node_inexact.
3. line 55.
4. fp_build step 3: any non-copy, non-deletable-store use marks the object read, which makes dav_pos_dead 0. A volatile store base counts as read (frame_ptr.c).

**Tried.**  a3.c: all 5 lines ran, same output.

**Open.**  node_defs is not consulted: a node with two defs (e.g. a TEMP redefined in a loop) is joined by fp_join into MANY or inexact, which the checks above cover.
