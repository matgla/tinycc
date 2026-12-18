# source/opt/flat/memory/escape_copy_call.c

## `tcc_ir_opt_escape_copy_call`

- hash: 68699744a4
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Finds a run of 3..32 strictly alternating `LOAD T <- [stack-passed param word]` / `STORE [local slot word] <- T` quads (a by-value struct copy that survived forwarding) whose destination extent has its address taken, and turns the first four quads into `__aeabi_memmove4(&dst, &param+s0, 4*w)` (3 FUNCPARAMVAL + FUNCCALLVOID) and the rest into NOPs.

**Needs.**
1. Every LOAD reads a plain, non-volatile 4-byte word of one and the same stack-passed parameter, at consecutive word offsets s0, s0+4, ...
2. Every STORE writes the next consecutive plain 4-byte non-volatile word of a frame-local slot (not a param home, not a register-backed slot).
3. LOAD k and STORE k are adjacent quads and STORE k stores exactly LOAD k's temp, so "all loads, then all stores" equals the original order of reads and writes.
4. No quad of the run is a jump target (a label in the middle would land inside the new call setup).
5. The carrier temps have no other use anywhere (the LOADs disappear).
6. Source and destination extents are disjoint (memmove reads everything before it writes; the original copy was forward word by word).
7. Both addresses are 4-byte aligned in the final frame (memmove4 contract, inline LDM/STM).
8. The new call is well formed (fresh call id, PARAM/CALL operand layout) and may sit anywhere, also between the FUNCPARAMVALs of an outer call.
9. The function can now contain a call: LR saved, not tail-call-only, register allocator treats the quads as a call.
10. The source param word range is real memory at the call (the param's memory home is valid and written back; the address `&P+s0` is honoured by the backend, also for s0 != 0).
11. Escape of the destination is only a profitability test; nothing depends on it.

**Checked by.**
1. 111-116 (first LOAD), 137-139 and 145 (every LOAD: same param vreg, INT32, not 64-bit, not llocal, not volatile, offset s0+4w); 119-120 for s0 alignment.
2. 141-144 (STACKOFF, lval, local, not param, no vreg, INT32, not volatile) and 149 (offset d0+4w).
3. 128-133 (L at j, S at j+1, strict ops), 153-159 (STORE source is a TEMP, not lval, equal to the LOAD's dest temp).
4. 107 (first LOAD) and 132 (L and S of every pair) test `is_jump_target`. That flag is set only when a JUMP/JUMPIF targets the quad; a label reached only by `goto *p` or `asm goto` is not proved to carry it. A label inside one by-value copy cannot be written in C, so this is weak, not refuted.
5. 180-183 via ecc_vreg_has_other_use (lines 74-95): every operand slot of every non-NOP quad, including the 4th slot of 3-source ops and ASM_INPUT markers, outside [load, load+2).
6. 141-142 only: destination is a non-param local, source is a param, so the two ranges lie in different parts of the frame. No explicit overlap test; it holds because a param home never is a local slot.
7. 120 and 169 test the IR offset `& 3` only. NOTHING for the final address: IROP_AUX_UNDERALIGN on the operands is never read, and the frame relayout (frame.c frame_offset_align) keeps alignment of an object's start, not of an interior word. Unreachable by the shapes I could build: the frontend turns a copy into a packed or interior member into `__aeabi_memmove`, never into word chunks.
8. 194-227 (call id from `ir->next_call_id++`, operand pool layout as the frontend writes it); nested position tested (i1: a copy inside the argument list of an 8-argument call, f2 with two copies).
9. backend/generators/regalloc.c 1312-1340 (leaf re-check after all passes counts FUNCCALLVOID), ir/codegen.c 4398-4410 (tail-call-only is dropped when stack_size > 0, which a frame-slot destination always implies).
10. 199-200 copies the LOAD's source operand with is_lval cleared; offset s0 != 0 works in o1 (`{signed char c; int a[4]}`, run starts at word 1), q1 and q2 (two struct params behind stack scalars and 64-bit values). NOTHING proves that every param operand form (split reg/stack params) is accepted, but those never reach the pass: their loads carry no param tag (e1, j1-j3 missed).
11. 176-177 (heuristic only; no soundness weight).

**Tried.**
- 4/7 final-address alignment: `memcpy` into `buf+k` with a char array at an odd start (m1, m2, /tmp variants): mem_inline leaves the call, no word chunks; packed-struct member copy (pk*, pq*) goes through `__aeabi_memmove`; packed local copy r1: missed (memmove). Never built a word run into an interior word of an unaligned object.
- 4 label in the run: d1 (computed goto label between `l.x = d.x` and `l.y = d.y`): sub-struct copies are LOAD_INDEXED/STORE_INDEXED, not the chunk shape, judge says missed.
- 6 overlap: no program can put the destination on the param home (by-value params and locals never share a slot); a1-a3, e1-e3 (params split over r0-r3 and stack) never reach the pass because the loads carry no param tag.
- 5 hidden carrier readers: n4 (l modified field by field after the copy, d read again): orphan test refuses (line 185), same output.
- 10 stale param memory: c1 (indexed store into d before the copy), c2/c4 (loop writes d, then copy), c3 (constant stores into d), n1 (write through `&d.a[k]` after the copy), n2/p3 (bump(&d.a[i]) before and after copies, two copies of d), p2 (d written after the copy; sink only reads l), p1 (`gp = &l`; callee writes l through gp), k1 (struct param inlined twice): all `same`, with the rewrite executed (lines 194-237 ran).
- 8 nested call: i1 (copy inside statement expressions in the argument list of an 8-argument call, one and two copies), all `same`; i2 (64-bit neighbours) missed, shape did not reach the pass.
- 2, 3 other widths and offsets: o1 (leading `signed char`, run at s0=4), o2 (trailing char), h1/h2 (`aligned(16)` member, 32-byte struct), b1, q1, q2: `same`.
- Large structs (g33, g40, g70, 24 and 32 words): the frontend emits `__aeabi_memmove4` itself, no chunk run, so the 32-word cap (128) was not exercised.

**Open.**
- Weak: most of the function ran only in the shape "whole struct param, all on the stack, copied into a local whose address is passed to a call". 87-88 of 97 lines ran in those programs; 102, 118, 121, 146, 150, 166, 170, 177, 185 never ran together with the rewrite (118/121/146/150/166 are the reject exits inside the run walk).
- The first LOAD of a copy at a loop head is a jump target (p4) and is refused; so a copy at the top of a loop body never ran through the rewrite.
- Not judged: ECC_MAX_WORDS = 32 boundary (frontend never makes such a run), volatile struct params, setjmp and nested functions, PIC/RWPI call forms, -Os `__tcc_wcopy_N` stubs (judge runs -Os but I did not check which expansion was used).
- Second-order effects: after the rewrite the same quads are a memmove4 call that param_copy_alias, copy_fwd, struct_copy_roundtrip_elim, the frame relayout copy coalescing and the IPA summaries see in later rounds. Only the programs listed above tried that; I did not read those passes' handling of a `&P4` source operand given as a direct PARAM operand (the frontend normally puts it in a temp).
- Judge budget: about 31 generated programs; build of the coverage compiler failed once on a race with another review and worked on retry.

## `ecc_addr_taken_in`

- hash: f583c03fdd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 if any live quad has a non-lvalue, non-llocal STACKOFF operand whose offset lies in [lo, hi), else 0 (the escape proof for the copy-to-memmove4 rewrite).

**Needs.**
1. Every operand slot of every quad is scanned (nops matches the operand layout, including SLOT3 ops).
2. A match is a real address-of the destination extent, not a different frame region with the same numeric offset (param area, spill, llocal).
3. A missed escape (return 0) only suppresses the rewrite, so it is safe. A false match must not change semantics, only decide whether to rewrite.
4. The scan sees the IR as it is when the rewrite runs (no other pass renumbers the quads or offsets between the scan and the rewrite).
5. The offset read for STRUCT-typed operands (aux_data) is the stack offset.

**Checked by.**
1. escape_copy_call.c:57-60 (has_dest + has_src1 + has_src2, plus 1 for SLOT3). The operand count is derived from the config table, not checked against the pool.
2. NOTHING. Line 63 tests tag, is_lval and llocal only. It does not test is_param, is_local or vreg, so a param-home address at the same offset also matches (tccir_operand.c:2105 gives a bare offset).
3. escape_copy_call.c:176 uses it only as a gate. The rewrite at 194-233 is a semantic copy either way, so a false positive costs speed, not correctness.
4. escape_copy_call.c:51 (n is read at call time). The caller's own quads are the only writers.
5. tccir_operand.c:2107-2109.

**Tried.**
2. Two programs (out/a1.c, out/a2.c): stack-passed 3/5/10/33-word struct params copied to locals, with the local's address, a member's address and the param's own address taken, plus a loop and a modified param. The judge said "same" and the function's 17 of 17 lines ran. I could not see whether the rewrite fired, so this is weak evidence.

**Open.**
- Condition 2: with a param-home address in the same numeric range as a local extent, the gate would pass for a non-escaping slot. I could not build such a case. The result would be a missed optimisation, not a miscompile.
- I did not check that the rewrite actually fired in the programs; the judge gives no line counts for the caller.
- A base address below d0 (&s with the copied chunk at s+8) is not seen, so the rewrite is skipped. This is safe but pessimistic.
- Operands of inline asm or switch tables that live outside the pool slots counted by nops were not examined.

## `ecc_vreg_has_other_use`

- hash: 212f5c3ce8
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if vreg `vr` appears in any operand slot (including `IROP_A_SLOT3`) of any non-NOP instruction outside `[skip_from, skip_to)`.

**Needs.**
1. Visits every non-NOP instruction outside `[skip_from, skip_to)`.
2. Scans all operand slots (`has_dest + has_src1 + has_src2 + IROP_A_SLOT3`).
3. Matches `irop_get_vreg(op) == vr && irop_has_vreg(op)`.

**Checked by.**
1. `escape_copy_call.c:77-83`
2. `escape_copy_call.c:84-86`
3. `escape_copy_call.c:87-92`

**Tried.**  `out/test_ecc_plf.c` (13/16 lines, `same`), `out/test_gbs_docse_cov.c` (`s.a` used alongside `&local` escape, `same`).

**Open.**  Line 91 (`return 1`) did not execute in `out/test_gbs_docse_cov.c` (no orphan carrier hit in that test).
