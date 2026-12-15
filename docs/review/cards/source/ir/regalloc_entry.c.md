# source/ir/regalloc_entry.c

## `ra_split_spilled`

- hash: f1e62402c7
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For spilled (and, in the live-through group, register-resident) integer vregs it renames groups of uses (and defs) to fresh temps and inserts `ASSIGN` copies (write-back after a def, reload before a use, loop-entry copy, pre-loop copy for live-through values) so that the rescan can give the short ranges registers; returns the number of edits.

**Needs.**
1. No computed goto, inline asm or returns-twice call in the function (copies and renames cannot be seen by those).
2. Every use/def of a candidate has a shape a plain temp can replace (not address, llocal, struct, pair, excluded op, narrow store, double indirection); otherwise the candidate is left alone.
3. A renamed use reads the same value V would hold there: single def -> the def (or leader) dominates it; several defs -> straight-line from def/leader with no def of V between.
4. A def-group write-back `V <- T` is dropped only when V has one def and no V use is left (including loop-entry copies that read V).
5. Loop group: V cannot change inside the loop (defs outside, one def dominating the header) and every entry into the loop passes a copy; no side entry; every entry edge can host a copy that no jump skips; backedge/latches must skip it.
6. A copy is never placed between a flag setter and its reader (a 16-bit MOVS would clobber flags).
7. Copies carry the right width: narrow defs keep their width; reload/entry/live-through copies are full words, so the slot or register must hold the extended value.
8. Live-through group: P dominates every renamed use, V's def dominates P, no path from the def reaches a renamed use around P, V has one def, the loop does not reach a kept use.
9. The vreg-indexing tables (`cand`, indexed type*max_vreg_pos+pos) are never indexed by a vreg allocated during this call (position >= max_vreg_pos aliases another type's slot).
10. `ra_split_insert` remaps every index-keyed structure (jump targets, switch tables, frame scopes, labels, jump-target flags) and orders copies so skip-copies (land=0) precede landing copies, write-backs precede entry copies that read V.
11. Renaming covers every operand slot where the vreg is read or written (src1, src2, accum, STORE/STORE_INDEXED dest base); no other slot exists.
12. Region/straight-line tests (call-free, no re-entering backward jump, no jump target in (a,b]) use an up-to-date `is_jump_target` / maxsrc.

**Checked by.**
1. 1130 (func_has_label_addr, inline_asm_count, returns_twice); `ra_split_op_excluded` also lists INLINE_ASM/SETJMP/IJUMP.
2. 1306-1307 and 1318-1323 (bad[c]), 1143-1157 candidate filter, 829-847 `ra_split_use_operand`, 1015-1041 `ra_split_def_kind`.
3. 1935-1937, 1952-1955 (def group: dominance or STRAIGHT + DEF_BETWEEN), 1986, 1996-1998 (reload group); loop group 1812-1817.
4. 1969 (`!single || rest>0 || loop_reads`), 1892 (loop_reads), 1308 only via uses[].
5. 1531-1541 (reducible), 1810-1818 (defs outside, dominating), 1840-1862 (entry edges; 1852 refuses a jump-target terminator), 1856 + 1117-1120 (fall-through entry, switch/ijump excluded), land=0 at 1889.
6. Def groups 1926 and reload 1989 (`ra_split_flags_live_before`), lt group 1051-1070 / 1706. Loop group (1851-1857, copy before a JUMPIF or at the header start): NOTHING.
7. Def group 1966-1970; entry/reload/lt copies are INT32 by construction (1889, 2024, 1785); loop-group def width test 1814-1816; PARAM candidates (nd==0, 1803) have no width test: NOTHING for narrow params.
8. 1650-1652, 1655-1658, 1661-1680, 1682-1698, 1710, 1717, 1726-1741 (read, not exercised: see Open).
9. 1160, 1221, 1140 range tests on lookup; later lookups are never made on renamed operands (uses/defs lists are built before any allocation at 1864/1944/2010).
10. 917-994 `ra_split_insert`: sorts by `ra_split_copy_cmp`, `tcc_ir_label_sync` (919), JUMP/JUMPIF remap (969-979), switch tables (980-987), `tcc_ir_frame_scope_remap` (992), jump-target flag moved to the landing copy (963-966).
11. 850-873 (`ra_split_rename_uses`) vs 1296-1298 and 1367-1369 (the lists use the same slots).
12. 1396-1409, 1426 (jtp prefix recomputed on every call), 1417-1424; jump-target flags are recomputed from the CFG only in `tcc_ir_cfg_build`, but jtp uses the stored `is_jump_target` flag: NOTHING (relies on earlier passes keeping the flag exact).

**Tried.**
- 6 (loop-group entry copy before a JUMPIF / at a header start whose next instruction reads flags): out/h1.c, i1.c, i2.c, i3.c (entry by conditional goto, do-while, goto-in), same; the generated code never put a copy between cmp and the branch (judge shows 1854-1855 ran in h1/h2, h-copy at a JUMP).
- 7 narrow PARAMs in the loop group: out/a4.c, e3.c (uchar/schar/ushort params, high pressure loop, caller passes values above 8 bits) same; narrow VAR/TEMP defs with def and reload groups: out/e1.c, e2.c same.
- 12: out/h2.c (switch entering the loop at two places), out/h3.c (continue/break in nested loops) same.
- 3/4/5 broadly: out/ba1.c, ba2.c, a-/c-/d-/g-series (12 carriers, multi-def merge values across calls, if/else defs, nested loops) same; g1.c ran the reload groups, g2.c the multi-def def groups.
- 9: read only; no program can observe it as lookups precede allocation.

**Open.**
- Lines 1649-1797 (live-through group body: candidate checks, NCD, picks, renames) did not run in any of ~37 programs, although lines 1604-1648 (need, entry edges, candidate scan) ran in c1/d1/d2/j1/j2: every candidate was rejected at 1645 or 1647 (not found out which; the appended candidates may all be coalesced or have two defs after phi resolution). Conditions 8 and the lt part of 5/6 are only read, not attacked.
- Reload group (2000-2024) ran only in g1.c; its multi-def branch (SPLIT_STRAIGHT) was run in g2.c but weakly.
- Sources of `is_jump_target` (12) and other index-keyed IR state beyond those remapped in `ra_split_insert` (e.g. call-sequence ids are not index keyed; BLOCK_COPY/VLA/frame scope other than 992) were not audited.
- Loop-group copy placement before a JUMPIF without a flag check (1851-1855) is a likely hole whose trigger (a MOVS-form reg-reg copy after the rescan between a CMP and its taken-to-header JUMPIF) I could not produce.
- x86_64 `ra_split_copy_btype` branch not reviewed (ARM only).

## `tcc_ir_ssa_regalloc`

- hash: 1e17991c83
- status: draft
- report: rmw-byte-clear-ignores-phi-operand-use.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Runs the whole flat -> SSA -> de-SSA -> linear-scan pipeline on one function: flat loop transforms, CFG/SSA build, SSA opts, phi resolution, post-RA-prep rewrites, interval build, allocation (with unhoist and spill-split re-rounds), and writes the register assignment into the IR.

**Needs.**
1. Every flat pass that runs while SSA state exists (lines 3030-3069) must account for phi operands as readers, and must keep the SSA use counts honest.
2. After any pass that changes instruction count or block structure, the CFG and `ssa->block_phis` are rebuilt before the next consumer.
3. `ra_ch` gates (unroll cascade, ra:licm CFG rebuild, ra:loop_unroll cleanup) are reset for each pass, so a gate never reads another pass's result.
4. A frame relayout happens once, and the spill base it moves is not reused stale in a repeated round (unhoist `round--; continue`).
5. Interval removal after relayout (3608-3616) does not disturb arrays indexed by interval.
6. Types (fp/64-bit/complex) of every vreg, including phi dest/operands, are set before phi resolution and allocation.
7. Rounds terminate (unhoist at most once per temp; split only rounds 0,1).
8. -O0 path (ra_o0_direct) skips SSA and phi-dependent steps consistently.

**Checked by.**
1. NOTHING for ssa:rmw_byte_clear (3032): scan sees only instructions. HIT, see report. memmove_global_fwd (3049-3066) does re-add phi uses.
2. regalloc_entry.c 3272-3279, 3319-3329, 3371-3378, 3386-3393, 3411-3417, 3457-3464, 3472-3478, 3487-3493, 3510-3516, 3527-3532, 3678-3684: each rebuild resizes and zeroes block_phis.
3. regalloc_priv.h RA_FLAT_PASS sets `(changed) = 0` first (line 324); line 2735 saves loop_unroll's result explicitly.
4. frame.c: tcc_ir_frame_relayout `ir->frame_relaid` once-only guard (3180).
5. ra_alive_build indexes by vreg (regalloc_scan.c AVIDX), not by interval index.
6. regalloc_entry.c 3088-3189 (per operand and per phi).
7. 3662 comment + ra_unhoist_spilled_intervals (not read), 3672 `round < 2`.
8. ra_o0_direct checks at 2931, 2942, 3235, 3558-3577, 3721, 3729.

**Tried.**
(1 other flat passes in window) memmove_global_fwd: not attacked.
(5) not attacked beyond reading.
(7) not attacked; ra_unhoist_spilled_intervals body not read.

**Open.**  Only the orchestration body was reviewed (all 2573-3740); the 40 helper passes it calls were not, except rmw_byte_clear and RA_FLAT_PASS, relayout's once-guard, ra_alive_build's indexing. Not looked at: ra_unhoist_spilled_intervals, ra_split_spilled, stale-state hazards for tcc_ir_opt_memmove_global_load_fwd (flat pass NOP-ing/rewriting instructions with phi uses alive) beyond the use-count rebuild, mem-ssa path (opt-in). The judged programs only covered 301 of 486 lines (the rmw run: not -O0/unroll/split paths).

## `ra_bump_sink`

- hash: 48015425aa
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-03
- kind: rewrites

**Says.**  Moves a pure `T <- P ADD/SUB #imm` (vreg to vreg, int32) down to P's last read inside its block (part 1), then forwards the reads of a
once-defined TEMP `T` of a copy `T <- P` to P when the next write of P is the bump `P <- T op ...`, NOPs the copy (part 2). Returns how many it changed.

**Needs.**
1. Part 1: nothing between the ADD and its landing slot reads T or writes T (the old T must stay dead, the new one not read early).
2. Part 1: nothing in the window writes P (the ADD must read the same P).
3. Part 1: every read of T or P by an instruction in the window is visible in dest/src1/src2/slot3 of that instruction.
4. Part 1: no instruction in the window may move up (branch, target, call, asm, flags, VLA, non-local, excluded or MAC op), and the window is bounded.
5. Part 1: the ADD is pure (int32, both operands plain vregs, immediate src2, T != P, not a spill-encoded or 64-bit half).
6. Part 1: jump-target and alignment marks stay with their position; a label on the ADD itself keeps its instruction set.
7. Part 1: the landing slot is at or below the last read of P and above the stopping instruction.
8. Part 2: T is a TEMP, mentioned at least twice, defined exactly once (the copy), and every other mention is a read inside the walked window.
9. Part 2: P is not written between the copy and `end`, and the first write of P both reads T and is the bump.
10. Part 2: no T read in the window is spill-encoded (local/llocal), and the window stops at the same hazards as part 1.
11. Part 2: the rewrite covers every operand the walk counted (src1, src2, dest, slot3), and gives the rewritten reads P's `is_param`.
12. Part 2: the mention bookkeeping stays consistent for a later copy of the same T or of a TEMP P.

**Checked by.**
1. 2138-2139 (`ra_bump_operand_hit(o[m], dv)` -> halt), plus 2143 for the is_lval dest case. NOTHING for operands outside dest/src1/src2/slot3 (all ops with more have `IROP_A_SLOT3` or are excluded: config.c 15-150).
2. 2140-2144 (P as non-lval dest -> halt; spill-encoded P -> halt).
3. 2129-2136; exclusions 2113. NOTHING beyond that list (e.g. `IR_HZ_HINT` ops, `PREFETCH`, carry no vreg).
4. 2113-2114 (`stop_hz`, `ra_split_op_excluded`, `is_mac`, `++seen > 64`), 2113 `is_jump_target`.
5. 2094-2107.
6. 2164-2176 (marks copied per position, ADD takes the landing slot's marks).
7. 2153-2162 (`last_read`, `to`).
8. 2233-2236 (TEMP, `mentions >= 2`), 2262-2264 (T as def -> ok=0), 2285 (`reads == mentions[t] - 1`), 2210-2217 (counting). NOTHING that a TEMP position is never reused for another value (`next_temporary_variable`, not read).
9. 2267-2271 (`writes_p`), 2274-2283 (`end = k` only if it reads T), 2285 (`end < 0`).
10. 2263 (local/llocal T -> ok=0), 2245-2247.
11. 2288-2308, `o.is_param = s1.is_param` at 2294/2298/2302/2306.
12. 2310-2316.

**Tried.**  No verdict at all: `DIR/judge` failed four times (12 programs) before running anything, in its shared coverage build
(`.../oc/work/cov`: link of `armv8m-tcc` with `undefined reference to __gcov_init`, from concurrent reviews rebuilding the same directory). It is
not mine to fix, so everything below is "the pass fired, IR read with `armv8m-tcc -dump-ir-passes=all`", never "same" or "hit".
1. out/b1b.c, b1d.c, b1e.c, b2b.c, b3b.c: pass fires (-O1/-O2/-Os), IR after it read; no early read of T seen.
2, 5, 7. out/b1b.c `*p++ = *q++`: second bump stops the first (2122), `P1 <-- P1 ADD #1` lands above the back edge.
6. out/b3a.c: `goto` into the loop body at the store; pass does not fire there.
9. out/b3b.c: `p` rewritten by `p = w` between two bumps; IR read, no forwarding across the write seen.
8, 11, 12. weak: part 2 not seen firing in any dumped program (b1b keeps `T3 <-- P1 / P1 <-- T3 ADD #1`); only read.

**Open.**
- Judge outage: none of the programs has a verdict; rerun out/b1b.c b1d.c b1e.c b2b.c b3b.c.
- Part 2's `is_param` copy onto an lval (address) operand was not checked in the backend.
- Whether a TEMP index can be reused after its block ends (condition 8) was not read in the generator.
- Re-judged 2026-12-04 once the judge worked again (it was broken in the review: stale coverage objects, then a python without `pexpect`): the 11 programs in out/ give 7 same, 2 unclean (the hosts disagree: b1c.c, b3b.c), 2 rejected (b1d.c, b3a.c do not compile under clang); no hit.

## `ra_lp64_widen_addresses`

- hash: 68fac31cee
- status: draft
- report: lp64-widen-addresses-widens-narrowed-int.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.** On an LP64 target it collects every vreg that holds an address (a LEA dest, or a copy / pointer arithmetic / bit op / select / phi of one), marks it 64-bit, and rewrites to INT64 every non-lvalue INT32 operand that names such a vreg, plus the INT32 dest of any other 64-bit vreg, so the backend reads and writes the whole 8 bytes.

**Needs.** Every condition that must hold for the result to be right, one per line, numbered.

1. The address set is closed: every instruction that can produce a value derived from an address is in the switch, so no address temp is left 32-bit.
2. The marking reaches its fixpoint: 16 rounds are enough for any order of definitions in the instruction array.
3. A marked vreg really holds a whole address: a value whose C type is narrower than 64 bits (`int i = (int)p`, a `short`, a `char`) must not be marked.
4. Every definition of a marked or otherwise 64-bit vreg writes all 8 bytes of its slot, or no 64-bit use can see the bytes it did not write.
5. A use of a marked vreg that is a deliberate narrow read keeps its own width: the compare, shift or copy that consumes it stays 32-bit.
6. Lvalue operands and non-vreg operands keep their btype, so no memory access or constant changes width.
7. Every vreg an instruction names lies inside the allocated set (type VAR..PARAM, position below `next_*`), otherwise `ra_addr_slot` answers NULL and the value silently stays 32-bit.
8. Every form an address takes in an operand is recognised: symbol, frame offset, LEA dest, and a temp derived from them.
9. A phi that is turned into INT64 has only address operands, because the phi loop marks all of them and the resolved copies become 8 bytes wide.
10. No pass that runs after this one creates an address temp with INT32 btype (phi resolution, ra:licm, ra:loop_unroll, ra:fwd_diamond, ra:backedge_phi_hoist).
11. No marked vreg is a struct, float, complex or ldouble value, whose accesses must not become 8 bytes wide.
12. A vreg that becomes 64-bit has a home of at least 8 bytes (a parameter home, a narrow local's frame slot).

**Checked by.** For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or NOTHING.

1. 2388-2405 (LEA, ASSIGN, ADD, SUB, AND, OR, XOR, SELECT) and 2412-2440 (phis); the other ops fall into `default` at 2403-2404: NOTHING.
2. 2372 (`guard < 16`) is a bound, not a proof of convergence: NOTHING.
3. 2381-2383 and 2416 exclude only STRUCT, FLOAT32 and FLOAT64; an INT32, INT16 or INT8 dest of an ASSIGN from an address is marked at 2400-2401: NOTHING.
4. 2457 considers only INT32 dests, 2466-2470 widen a dest only for `li->is_llong && !li->is_float`; an INT8 or INT16 dest of a marked vreg is left narrow: NOTHING.
5. 2471-2479 widen uses of a marked vreg as well (k = 1 and k = 2), although the comment at 2463-2464 says a narrow use keeps its btype: NOTHING.
6. 2457 (`o.is_lval`, tag != VREG, btype != INT32 all `continue`): checked.
7. 2335 answers NULL past the count; the counts are read at 2366-2368: NOTHING in this function.
8. 2346-2347 (SYMREF, STACKOFF with a negative vreg) and 2390-2391 (LEA): checked for those; an address that reaches a temp as an immediate or through a positive-vreg stackoff: NOTHING.
9. 2416-2439 test only the phi's own btype, never the operands' types: NOTHING.
10. The single call at regalloc_entry.c:3192 is before `ra_resolve_phis` and before the post-RA passes: NOTHING.
11. 2381-2383 and 2416 for struct and float; complex and ldouble: NOTHING.
12. `frontend/gen/sym/symtab.c` marks pointer parameters and variables 64-bit (1431-1433, 1469-1470); for a narrow home: NOTHING.

**Tried.** For each NOTHING without a report: what was run and did not break it.

The judged compiler is 32-bit, so this function is not in it: all 16 judged programs answer "0 of 0 lines of ra_lp64_widen_addresses ran". Every LP64 result below comes from `x86_64-tcc` at -O0, -O1, -O2 and -Os in `out/` against gcc and clang `-O2 -fPIE -pie`, not from DIR/judge.

1. out/c1_addr_cse_loop.c, out/c2_select_addr.c, out/c9_addr_frame_call.c, out/c10_addr_bitops.c, out/c11_addr_in_struct.c, out/c12_chain_fwd.c: address temps from a CSE in a loop, a select, a call, 64-bit masks, a struct member and a 20-long copy chain all stay whole; same at every level, and "same" from DIR/judge.
2. out/c6_guard16.c (20 copies each defined before its source, in a loop) and out/c12_chain_fwd.c (the same chain in definition order): same at every level; at -O0 the copies' dests are lvalue operands, which are not marked, and at -O1 and up they are forwarded, so 16 rounds were never exceeded.
3. out/c16_narrow_frame.c, out/c17_narrow_global.c, out/c18_control_nonaddr.c, out/c22_cmp_param_ctrl.c: a narrowing ASSIGN from an address keeps its width as long as the value is only read through the frontend's explicit extension (SHL #32 / SAR #32); same at every level.
4. out/c23_narrow_def16.c and out/c24_narrow_def8.c: a marked value defined at 16 and at 8 bits reads back correctly, because the frontend's extension ops keep the narrow btype; same at every level.
5. Broken on the LP64 build: out/c19_cmp_narrow.c prints 0, out/c20_shift_narrow.c prints 0 and out/c21_cmp_narrow_global.c prints "0 1" at -O1, -O2 and -Os, where gcc, clang and tcc -O0 print 1, 1 and "1 0"; a narrowed address value is compared and shifted at 64 bits. out/c22_cmp_param_ctrl.c (the same code on a pointer parameter, which this pass does not mark) is right at every level, so the marking is the trigger. DIR/judge answers "same, 0 of 0 lines ran" for all four, so there is no judged hit and no report.
7. Not attacked: nothing between this pass and the end of the function allocates vregs, and the three counts are read from `ir` at the top of the pass.
8. Not attacked: no program makes a pass materialise an address as an immediate or as a stackoff with a non-negative vreg.
9. out/c7_union_pun.c (a union punned between a pointer and a long long): same at every level on the LP64 build; not judged, its result depends on the size of a pointer.
10. Not attacked.
11. Not attacked.
12. Not attacked.

**Open.** What was not looked at or is not clear; or nothing.

- The function cannot be reached through DIR/judge at all. `source/backend/arch/arm/thumb/arm-thumb-defs.h:147` has `PTR_SIZE 4`, `armv8m-tcc -E -dM` prints `__SIZEOF_POINTER__ 4`, and the call at `source/ir/regalloc_entry.c:3192` sits inside `#if PTR_SIZE == 8`; the coverage build reports "0 of 0 lines of ra_lp64_widen_addresses ran" for all 16 judged programs. The only compiler on this machine that contains the function is `x86_64-tcc`, which the pipeline does not judge, so no verdict from DIR/judge is evidence about it, and no defect in it can be filed as a report.
- The defect in Tried 5 is a real miscompile of this function on `x86_64-tcc`: a marked vreg that holds a value narrowed to `int` has its INT32 uses rewritten to INT64 (2471-2479, against the comment at 2463-2464), so `i < 0` and `i >> 3` on a narrowed address run at 64 bits. Likely fix: do not mark the dest of an ASSIGN whose dest btype is narrower than its source btype, or leave the btype of uses of a marked vreg alone as the comment says. Programs: out/c19_cmp_narrow.c, out/c20_shift_narrow.c, out/c21_cmp_narrow_global.c.
- Known bug met, not this function's: out/c3_phi_addr_loop.c is a "hit" on the ARM target (want 603, got 6 at -O1, -O2 and -Os, irexec names ssa:licm_field_ptr), which is docs/bugs/licm-field-ptr-hoists-over-pointer-change.md. out/c13_narrow_int.c is "unclean" (the hosts disagree) because its result depends on bit 31 of a local's address.
- Not looked at: how the passes after this one build address temps; whether flags other than `is_lval` (for example `is_addr`) change what the backend does with a widened operand; behaviour with LDOUBLE_SIZE 16 and with complex dests; the 16-round guard under an IR order that is not dominance order.
- 2026-12-04 (Claude Opus 5.5): the x86_64 defect in Tried 5 checked by hand on x86_64-tcc and filed as lp64-widen-addresses-widens-narrowed-int.md.

## `ra_promote_multidef_temps_to_vars`

- hash: f654e48fde
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Before SSA construction it turns every TEMP that is defined in two or more blocks and read in a block that does not define it into a fresh VAR (all its operands renamed), so SSA places a phi for it; it does nothing for single-block CFGs, functions that take a label address, functions with IJUMP/SETJMP/NL_SETJMP, or when no TEMP qualifies.

**Needs.**
1. It runs only where SSA renaming follows (the new VARs are renamed back to SSA temps); otherwise they stay plain multi-def VARs (harmless for correctness, bad for code).
2. Every def of a TEMP is seen: plain-dest ops yes; STORE-family dests and lval dests are uses, not defs; ops that write a pointer back (LOAD/STORE_POSTINC) must not exist yet.
3. Every TEMP whose value reaches a read over a path without a def in the reader's block is promoted: a read in a block with no def of the TEMP, and also a read in a def-block that comes before the def there (loop-carried, or reached from a def in another block).
4. Every read is found: src1, src2, the accumulator of MAC ops, and the dest of STORE, STORE_INDEXED, STORE_POSTINC (address use); a dest that is an lval of any other op is also a read.
5. Every operand naming a promoted TEMP is rewritten (dest, src1, src2, accum), with is_lval/is_local/tag kept; no vreg sits anywhere else (pool slot +3 of SELECT/indexed ops holds an immediate).
6. The (TEMP, block) set answers membership exactly: no false "defined here", table never full, probe ends.
7. The new VAR is promotable and has the type of the TEMP (width, signedness, float/double/64-bit); the VAR intervals are grown for it.
8. A function in which the TEMP would stay multi-def is only correct if every later pass treats a multi-def TEMP as not-SSA.

**Checked by.**
1. Lines 111-123 for label addresses, IJUMP, SETJMP, NL_SETJMP (mirrors ssa.c: ssa_has_unsupported_ops). `func_has_asm_goto`, which ssa_has_unsupported_ops also refuses, is not tested here: NOTHING (effect is only the unrenamed VARs).
2. Lines 50-62 (ra_def_temp_of: has_dest, not STORE/STORE_INDEXED/STORE_POSTINC/FUNCPARAM*, not lval, TEMP type). LOAD_POSTINC/STORE_POSTINC are made only after SSA (regalloc_post.c line 1853), so none exist here.
3. Lines 185-203 find a read only in a block with no def of the TEMP. A read before the def inside a def-block is not found: NOTHING (lines 133-134, 200; the caller loop_bottom_test.c line 364 says the function declines such a TEMP on purpose).
4. Lines 189-193. A dest lval of an op other than the three stores (FUNCCALLVAL whose dest call_result.c line 321 makes the pointer, ASM_OUTPUT "=m"): NOTHING.
5. Lines 216-237 (REMAP over dest, src1, src2 and the accum of MAC ops). The pool slot +3 of SELECT/LOAD_INDEXED/STORE_INDEXED is an immediate (tccir.h lines 2074-2097), so nothing else holds a vreg. Operand tags/lval bits are untouched by irop_set_vreg.
6. Lines 174-176 size the table at twice the number of defs that go in (load <= 0.5); key biased by 1 (lines 78, 85) so slot 0 is empty; every instruction has a block (cfg.c lines 303-311), so no key of -1.
7. Line 209 (tcc_ir_vreg_alloc_var grows the arrays, vreg.c lines 134-146). Type: regalloc_entry.c lines 3094-3135 set float/double/64-bit from the operand btypes after SSA; width and signedness: NOTHING in this function (var_btype in ssa.c line 800 comes from the defs).
8. NOTHING in this function; the SSA passes gate on `def_count` (branch.c, vrp.c line 203, stack_resolve.c, dead_global_stores.c), ssa:tmp_block_const (scalar/tmp_block_const.c) exists for multi-def TEMPs, ssa.c line 1103 comments the same.

**Tried.**
- 3, 8: pointer/index walks that iv_strength_reduction leaves as an unpromoted multi-def TEMP (`T3 <- &g; T3 <- T3 ADD #8` in the preheader, `T3 <- T3 ADD #8` in the loop; seen in the ssa_promote dump): out/c1.c, d1.c, k1.c, k2.c, s1.c (b1.c is unclean: signed overflow, used only for its IR dump) (do-while, nested, early exit, constant and variable trips, global const arrays, signed/unsigned/short/long long): all "same".
- 3: ternary of side-effecting calls, nested, in loops, with `&&`/`||` merges: out/d2.c, j2.c (same).
- 2, 4: the TEMP as address of a store, compound assignment, post-increment, call target, switch index, array index, VLA index, memcpy, struct assignment and return through a ternary pointer: out/g1.c, l1.c (g1 is a hit through disp.c, see report; the rest of g1 and l1 same); 64-bit and double results stored through it: m1.c (same; the call-result store fold did not fire).
- 7: ternary results of long long, double, float, signed/unsigned char, short, _Bool, mixed arms, narrow constants: out/e1.c, f1.c, r1.c (same).
- 1: functions with `&&label` and ternary calls (promotion skipped at line 111, `missed` = no difference): out/j1.c, j2.c; with `asm goto` (promotion runs, SSA does not): o1.c (same).
- 5, ASM: ternary values as inline-asm inputs, "+r" in-place, "+m" through a ternary pointer: out/n1.c, t1.c (same).

**Open.**
- The promotion is not what fails in h2.c/h3.c/h4.c: disp.c folds the copy before this function runs; hit written up in disp-fusion-forwards-copy-into-multidef-base.md. Known bugs met: none listed in README (lea-fold-ternary-second-arm-use-reached-from-first.md is the same shape in lea_fold).
- Condition 3 (read before the def inside a def-block) stays "attacked, not guarded": the leftover multi-def TEMP exists (b1.c s2, c1.c w2) and the later passes handled it every time; I did not find a pass that takes it for single-def. Condition 4 (lval dest of non-STORE ops) not reached by any program: the fold that makes a FUNCCALLVAL with lval dest never fired.
- Line 193 (the STORE_POSTINC half of the address-use test) and the accum read at line 191 for MAC ops never ran in any program (MAC ops and POSTINC are made after this pass); lines 164 and 172 (the "nothing to decide" exits) ran only in some programs.
- Outside this function, tcc -O0 (verdict `o0`) loses an inline-asm output through a ternary of calls: out/q2.c (`__asm__("adds %0,%1,#3" : "=r"(*(c ? ip(a) : ip(b))) ...)` stores nothing at -O0, hosts do); with "+r" the program faults at -O0. Not in README (asm-memory-operand-loses-its-address.md is -O1 and another shape); no -O1 comparison possible, so no report.
- Whole function reviewed (lines 97-241); nothing skipped.
- 2026-12-04 (Claude Opus 5.5): Sonnet's program for this function hit a bug in disp fusion instead (disp-fusion-forwards-copy-into-multidef-base.md, on the disp card).

## `ra_unhoist_one`

- hash: 86e6d3f6db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  For one hoisted-address/constant temp, rewrites every use back to its symbol (+addend) or immediate and NOPs the single defining ASSIGN; returns 0 and changes nothing when the temp appears anywhere it cannot be restored.

**Needs.**
1. The temp has exactly one definition, an ASSIGN of exactly the recorded symref+addend (or imm32), non-lval.
2. No rewrite happens unless every occurrence is a restorable one (all-or-nothing: the scan loop must finish before any write).
3. Every occurrence slot is one the operand can legally hold as symref/imm in that op (op whitelist; lval only for sym with addend 0; not complex).
4. A dest-slot occurrence that is a write (not lval, no MEM_WRITE) is only the def; no other def.
5. The restored operand keeps the access properties of the use: btype of lval accesses, signedness, width of a narrow STORE_INDEXED/STORE_POSTINC value, IROP_AUX_UNDERALIGN (and other aux), is_const/local flags.
6. The new symref denotes the same object as the def's symref (same sym after canonicalisation, same addend, flags).
7. All slots read via the accessors (dest, src1, src2, accum) are the real operand positions for the op (has_* flags, MAC accumulator).
8. Operands that name the temp by vreg but tag != VREG (e.g. in pool-only/aux forms such as calls, phi args, switch tables, IJUMP, inline asm) do not exist or are not missed.
9. The temp's vreg is not otherwise live-in/out via structures outside the instruction list (phis, hoisted_addr dupes, interval tables); caller rebuilds the allocation.
10. def instruction index is the only one NOPed and nothing branches to it as a target requiring it (NOP stays in place).

**Checked by.**
1. 295-308 (def>=0 and op==ASSIGN, src match 299-306)
2. 283-315 first pass returns 0 before 316 loop writes
3. 310 (ra_unhoist_op_ok, lval, is_complex)
4. 295-297
5. 331 (lval btype kept), 335 (is_unsigned) -- NOTHING for aux/UNDERALIGN, narrow STORE_INDEXED value btype (333 forces INT32, 331 forces PTR)
6. 301-304 (sym/addend); symref flags: NOTHING (new entry flags 0, def's flags never compared)
7. 289-292
8. NOTHING (only the four slots of compact instructions are scanned; calls' arg lists, phis, asm operands are not examined)
9. NOTHING here; callers regalloc_entry.c:365/610 and the realloc at 3657
10. 342

**Tried.**
- 5 (aux): f0/g0 (out/): packed _Complex global at odd address beside 10 hoisted globals under register pressure (modelled on tests 1001): unhoist ran (44/53 lines) but verdict same; I could not confirm the packed global's temp was the one unhoisted.
- 5 (narrow STORE_INDEXED value): d0.c byte store of (unsigned char)&g3; the stored value reaches STORE_INDEXED through a narrowing ASSIGN temp, not the hoisted temp, so the hoist never made that shape.
- 5 const path: d1.c, c1-c3 (big constants in XOR/MUL/MOD/stores): const-hoist/unhoist (lines 333, 338-339) never ran, c-series missed.
- 1/4: b1.c, d0/d1, e0-e2: single-def sym hoists unhoisted correctly (same).
- 6, 8: nothing run that distinguishes them (no alias/asm/call-arg shape reached the function).

**Open.**  Weak: the code hardly ran. Lines 297, 303-305, 311, 315 (every refusal path), 333 and 338-339 (constant temp restore, accum slot) never ran in any program of mine. Suspicion, unproven: nw (331/333) is built fresh, so IROP_AUX_UNDERALIGN of the original use (which the hoist carries over, tests/ir_tests/1001) is dropped on unhoist: an unaligned packed _Complex/LDRD access whose hoisted temp is spilled could get an LDRD at an odd address; and a narrow value (INT8/INT16) in STORE_INDEXED/STORE_POSTINC becomes PTR/INT32 width (gah_use_btype exists to prevent exactly that). I did not get a program where the right temp was spilled. No new bug report written.

## `ra_remat_rewrite`

- hash: 967709832e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  For the spilled single-def TEMPs the census keeps (`T <- #imm` or `T <- &local`, directly or through up to 4 copies), it replaces every non-defining reference with the source operand (copied from the instruction `src_idx`, `is_unsigned` taken from the reference) and turns the temp's defining ASSIGN into a NOP; returns the number of temps removed.

**Needs.**
1. The temp has exactly one definition, a plain ASSIGN, and no other instruction writes it (second dests, call or asm outputs, STORE-through-temp excluded correctly).
2. That definition dominates every use, so the constant/address is the same at each use (SSA single def).
3. The source is position-independent: an imm that is 32-bit int, or `&local` (frame address) with no vreg, no lval, no symbol; the value is the same at every use site (no sp-relative drift under VLA/alloca/pushed args).
4. Every other reference is a plain value use (VREG tag, not lval, not complex) in an op slot that accepts an imm / frame address (`ra_unhoist_op_ok`); dest only for MEM_WRITE ops; MAC accumulator slot included.
5. The replacement operand has the same width/type as the reference (a narrow-typed use of a wide constant would lose its truncation).
6. The dropped def is the def of the temp, not of a copy source other temps still read; the chain's source instruction still exists unrewritten when copied (copies read `src_idx`, whose src1 is not a vreg).
7. Register needs are unchanged: the restored operand loads into a scratch the way the spilled reload did (no op gets more non-register operands than the codegen can scratch).
8. The pool indexes and slot positions written match those read (has_dest/has_src1 offsets, accumulator at base+3).
9. `def_idx`/`want` indexing is in range (position < nt, def_idx pair array sized nt).

**Checked by.**
1. regalloc_entry.c: ra_remat_census 434 (def_idx -1 -> i only for ASSIGN, else -2; lval/MEM_WRITE dests skipped as non-defs); op-with-second-dest not examined, see Open.
2. NOTHING in this function or the census; relies on SSA single-def form (a use before the def in program order is not checked).
3. regalloc_entry.c: ra_remat_census 445-451 (imm: tag IMM32, not lval/sym/complex, INT32, cheap; stackoff: local, not lval/llocal, no vreg). Drift of sp under alloca/pushed args: NOTHING here (codegen's STACKOFF handling).
4. regalloc_entry.c: ra_remat_census 496-498 (tag VREG, not lval/complex, op whitelist, dest only for MEM_WRITE); MAC accumulator through the slot-3 loop 489.
5. regalloc_entry.c: ra_remat_census 446 (dest btype INT32 for imm) and 457 (copy hops btype equal). The type of the *use* operand is NOT compared with the imm's: NOTHING.
6. regalloc_entry.c: ra_remat_census 477-478 (src_idx must be found), 470-475 (follows chain); rewrite reads `def_idx[2p+1]` (541-543).
7. NOTHING in this function (claim in the comment at 250/565 only; a codegen property).
8. tccir_operand.c: tcc_ir_op_set_dest/src1/src2/accum offsets match getters; regalloc_entry.c 533-536 mirrors census 486-489. The set_accum range check silently drops a write out of range (no one checks the result).
9. regalloc_entry.c 541 `p >= nt`, 432 `p >= nt`; pairs array 504 sized `2*nt`.

**Tried.**  27 programs in out/ (judge, re-run 2026-12-10: 23 `same`, no hit or o0; m3.c, p3.c unclean (the hosts disagree), r2.c, r4.c unclean (signed overflow under UBSan), so those four prove nothing):
- r1,r3,n1-n4 (m1,m3 variants): 8-12 live ints plus local arrays, indexed loads/stores, `&local` pointers: lines 527-546 ran.
- m1,m4,p1,p2,p4,q2,q3: constants/addresses in src2 of ADD/SUB/MUL/DIV/SHL/CMP and the MLA accumulator: line 547 ran in p1,p2,p4,q2,q3 (not in m1; m4 found no candidate) and 548 in q1,q4, same.
- v1: VLA in the loop with `&local` args to calls with stack-passed args; v3: struct by value and stack args; v2: 64-bit arithmetic with constants.
- w1-w4: narrow (char/short/_Bool) casts of large constants, same (w2, w3 found no candidate: only 11 lines ran).
Ran, no difference; the narrow-use-of-wide-constant and sp-drift conditions were never seen to fire (probably the pass rarely picked them).

**Open.**  Weak: lines 551-553 and 527-548 did not run in 4 of the 23 clean programs (m2, m4, w2, w3), and the actual spilled-temp pass fires only under high pressure, so only a few constants/addresses were really rematerialized; I could not tell which. Condition 1 for ops with a second def operand (UMULL, calls, asm) was not tried; condition 2 (def dominates uses) was assumed; condition 5 and 7 are plausible weaknesses with no program that exercised them. I did not read the earlier card. Its report frontend-int-to-ulong-cast-32bit-lowering.md is not carried over: it is an -O0 front-end claim that names no pass of this function, and its expected output assumes a 64-bit long (on ARM `unsigned long` is 32 bits, so tcc's 2147483684 is right).

## `ra_split_insert`

- hash: b700b41b47
- status: draft
- report: ra-split-insert-ijump-target-unremapped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Rebuilds the instruction array with the planned copies (`T <- V` ASSIGNs) inserted before their `before` index, and renumbers the JUMP/JUMPIF immediates, the switch tables, the labels and the frame scopes through `old_to_new`.

**Needs.**
1. Every operand that carries an instruction index is remapped: JUMP/JUMPIF immediates, switch targets and default, labels (asm goto, `&&l`), IJUMP targets, frame scopes.
2. A skip copy (land=0) is not run by a jump to its `before`; a land copy (land=1) is run by every entry, jumps and fall-through alike.
3. `is_jump_target` stays true on whatever now receives the jumps (the first landing copy), and no instruction loses it wrongly.
4. A target equal to old_n (end of function) maps to the end or to a landing copy there.
5. The new array is large enough (old_n + ncp), the operand pool has room for 2 slots per copy, and the old array is freed once.
6. Copies get a fresh orig_index, which the label records then follow.
7. Everything else indexed by instruction position (side tables outside the compact array) is renumbered by this function or by a caller.
8. The copy's type and signedness match the vreg it moves (set by the caller).

**Checked by.**
1. 971-987 for JUMP, JUMPIF and switch tables. Labels: 919 (`tcc_ir_label_sync`) and 992 (`tcc_ir_frame_scope_remap`). IJUMP: NOTHING (open report ra-split-insert-ijump-target-unremapped.md).
2. 949-950, 958 and 962 (landing is the first land copy; skip copies come first through the sort at 1001-1002).
3. 963-966.
4. 957-958 and 975.
5. 921-928, 988-991. Allocation sizes are right by counting; wp <= old_n + ncp.
6. 954 and frame.c:label_resolve/scope_remap.
7. NOTHING in this function. The caller at 2037 does not renumber anything else either.
8. 939-944 copy the btype and is_unsigned from the plan. The planner decides them (caller).

**Tried.**
- 1: a1.c (switch with 6 cases in a loop under pressure, plus `goto *tab[]`), a2.c and a3.c (loops and gotos with calls): same. Switch-table remap (981-986) ran in a1 only. IJUMP was not attacked, since it is a known report.
- 2, 3: b1-b3, c1-c3, d1, d2 (`continue`, latch and join blocks, reload groups) tried to make a land copy (`ra_split_lt_point` with `at == start`) or the reload leader at a jump target. Lines 950 and 964-965 never ran, so land=1 was not reached: the card does not cover it.
- 5: the pool-growth loop (925-927) ran in a2.c only (same).

**Open.**
- The land=1 path (950, 964-965) was not executed by any of the 11 programs, so it is only read (the pool growth 925-927 ran in a2.c).
- Need 7 is unchecked: I did not look for per-instruction side tables outside compact_instructions.
- asm goto targets were not run (no program with ARM `asm goto` was written).
- The data-table form of SWITCH_TABLE (tccir.h:505) was not looked at.
- Weak: the function ran, but its distinctive paths (land copies moving `is_jump_target`) did not.

## `tcc_ir_restamp_ldouble`

- hash: 0545aef1bd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  On x86_64 only (`LDOUBLE_SIZE == 16 && !TCC_IR_SMALL_QUAD`; an empty function on ARM), collects every non-lvalue VREG operand that carries `ldbl`, and stamps `ldbl`, `is_complex` and btype FLOAT64 back onto every other non-lvalue VREG operand (dest, src1, src2) of the same vreg that lost the mark.

**Needs.**
1. The function body exists in the compiler that runs the program (x86_64 build; on ARM `LDOUBLE_SIZE` is 8 and it compiles to nothing).
2. Pass 0 sees every definition or use of the vreg that still has the mark, so the set is complete (NOP skipped, operands read within the pool bounds).
3. A vreg in the set holds a 16-byte value at every non-lvalue use. No vreg is shared by a long double and another type, and no non-lvalue use of it is deliberately narrower (a half, a CVT to double, an INT32 view), because the stamp forces FLOAT64 + is_complex.
4. A vreg is never marked with two kinds (1 = long double, 2 = _Complex long double). The set holds duplicates and the binary search takes any one of them.
5. The set is sorted by the full key `vr << 2 | kind` and searched by `vr` only, so equal-vreg entries are adjacent and the search is correct.
6. Operands that are not VREG-tagged (stack slot, physical register, spilled) or that are lvalues keep their own mark. Nothing here restores them, so the allocator and later passes must keep `ldbl` on them.
7. The rewrite goes through `tcc_ir_set_*` into the same pool slot that was read. `has_dest/src1/src2` match, the STORE_INDEXED btype special case does not apply to FLOAT64, and nothing else in the operand is lost.
8. The function runs after the last pass that substitutes operands: at codegen entry, and after ssa_phi_opt, which is before regalloc.
9. Memory: `cap` doubling does not overflow, `tcc_realloc` does not return NULL, `set` is freed on both paths (the `break` at `!cnt` reaches `tcc_free(NULL)`).

**Checked by.**
1. NOTHING that I could run: the judge used armv8m-tcc for this function, where it is empty.
2. regalloc_entry.c:2509-2528 (pass 0 walks all non-NOP quads, reads through the bounds-checked getters).
3. NOTHING (no line tests the vreg's type; it relies on one type per vreg).
4. NOTHING (no line makes the kinds unique).
5. regalloc_entry.c:2564 sort (restamp_cmp, 2493-2497) and 2536-2545 search; the order on the full key makes equal vregs adjacent, so this holds.
6. NOTHING for operands after allocation; lines 2519 and 2530 skip them.
7. regalloc_entry.c:2515 (has_* test before the read) and 2552-2557; tccir_operand.c:1668-1686.
8. codegen.c:3989 and regalloc_entry.c:3083. The first covers passes after the allocator. Not tested.
9. regalloc_entry.c:2525-2526 (`cap` doubling from 16; the int product only overflows beyond 2^27 entries), 2567.

**Tried.**
- 3 long double programs (out/a1.c, a2.c, a3.c: phi/select, loops, arrays, structs, _Complex long double, switch, compare, double round trips). The judge ran them with armv8m-tcc, where the function is compiled out, and where long double is 8 bytes and the hosts' is 10. Every verdict is `o0` for that reason. They are not bugs: the earlier card's long-double-arith-binary64-at-o0 was closed 2026-12-10 for the same reason (with long double as binary64, as AAPCS and arm-none-eabi-gcc have it, its program prints tcc's sums exactly).
- The judge's x86 mode (`review_reach.x86_only`) did not pick this function, so no run executed it. I did not run x86_64-tcc outside the judge.

**Open.**
- Weak: the function's lines never ran, in any program. Needs 3, 4 and 6 are unexercised and have no guard line.
- To test it, a judge in x86_64 mode (reach data listing the function as x86-only) is required. Then try a vreg shared by long double and double, _Complex long double next to a long double that it is split into, and spilled long double values under register pressure.

## `ra_remat_census`

- hash: e8231f77c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Clears `want[t]` unless TEMP t can be recomputed at each use (2 = `T <- #cheap imm32`, 3 = `T <- &local`, through up to 4 copies) and returns each survivor's def index and the index of the instruction whose src1 is the source.

**Needs.**
1. t has exactly one definition, a plain ASSIGN (no second def, also not as a call/UMULL/other op's dest).
2. The ASSIGN chain from t ends (within 4 hops) at an imm32 / local-address src1; copies keep btype, are not lval, and the value is not changed by any hop.
3. The immediate is INT32, non-symbolic, not lval/complex; the constant is cheap to rebuild.
4. The stack-offset source is a plain local address (not llocal, not lval, no vreg).
5. Every other reference to t is a whole-value read (VREG tag, not lval, not complex) in an op whose encoder takes imm/stackoff there; a MEM_WRITE op's dest only as an address.
6. A reference narrower or wider than the definition (operand btype differs from the imm's INT32) does not get the wrong width after rewrite.
7. Every reference is found: all 4 operand slots of every non-NOP op (dest, src1, src2, accumulator).
8. References outside the operand pool (switch tables, IJUMP, phis, asm operand lists, hoisted-addr table, live-interval records) are not affected.
9. Second walk (src_idx) ends at the same instruction the first walk accepted; hop bound identical.
10. want[] positions >= nt and temps with no def (def_idx -1) are not dereferenced.

**Checked by.**
1. 434 (def_idx -1 -> i only for the first ASSIGN, else -2); 424-430 skips only non-writes and lval dests; a second def in a non-dest slot (UMULL dest_hi etc.): NOTHING for that slot.
2. 442, 456-457 (btype equality, TEMP, not lval, position < nt); each copy is itself single-def (def_idx[u] >= 0 in the loop condition, 442).
3. 445-446 (tag, lval, sym, complex, dest btype INT32, ra_remat_imm_cheap 392-407).
4. 450-451.
5. 494-498 (tag VREG, lval, complex, ra_unhoist_op_ok 253-274, slot-0 only for MEM_WRITE ops). That the encoder of every listed op takes an imm / stackoff in every slot: NOTHING here (the callers and machine ops decide).
6. NOTHING for operands that read the temp narrower than INT32 (496 tests tag/lval/complex but not btype of o); only the copy-hop test at 457 compares btype.
7. 484-490 (slots 0-3, has_dest/has_src1/has_src2/is_mac).
8. NOTHING (the function reads only the operand pool; phis, switch tables, IJUMP targets, asm operands are not examined).
9. 442 vs 469 (both 4 hops; second walk follows only VREG src1, which the first walk guaranteed); 477-478 guards a miss.
10. 432 and 456-457 (p >= nt), 466 (want < 2 skipped), 442 (def_idx[u] >= 0); 470 reads def_idx[u] only after the first walk accepted it.

**Tried.**
- 3 (cheap imm) at several widths with 10+ live constants in loops (b1, d1, d2): same.
- 4 with 7 live local arrays and pointer copies (c2, e1, f2): same, stackoff path ran.
- 5 with shifts/div/mod/cmp/ror/mul by a recomputed constant as src1 (d1): same.
- 6 with u8/s8/u16 and 64-bit mixes of 32-bit constants (c1, d2, e2): same; imm path ran only partly (c1 did not reach 446-447).
- 1 with ternary-defined constants and conditional pointers (f1, f2): same.
- 5/8 with variadic/struct-return calls and switch using the constants (f1): same; the stackoff path did not run there.
- Copy chains of 5 constants / 4 pointer copies (e1): same.

**Open.**
- Lines 433 and 478 never ran in any program. (Verifier: 497 ran in a1, c2, e2, f2 and 498 ran in f2, per fsec/r1.verdicts, so the legality-pass rejection did run; no output differed.)
- Weak: the pressure programs spilled few TEMPs, so the rewrite (ra_remat_rewrite) with spilled imm/stackoff operands ran in a small share of cases; all verdicts "same".
- Conditions 6 and 8 have no guard in this function; I found no program that breaks them within 10 programs.
- The whole function (102 lines) was read.

## `ra_mark_rematerializable`

- hash: b6f1b92b43
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  After allocation marks every single-definition TEMP whose definition is `T <- #imm32` (int32, not a symbol or
frame address, not an -Os shared constant) as rematerializable and records (temp, constant) pairs for machine_op, which
then loads a spilled one with `mov #imm` instead of a reload.

**Needs.**
1. Exactly one definition of the TEMP in the final IR (every op with a dest counted).
2. That definition is a plain ASSIGN of an int32 immediate into a register value (not an lval dest).
3. The recorded constant is the one the def assigns (no later rewrite between here and codegen).
4. remat_kind of every other TEMP is cleared, the old remat_imm list is freed.
5. The def is kept (only one machine_op shape rematerializes; others read the slot).
6. -Os shared constants (no_remat) are not marked.

**Checked by.**
1. 641-653 (an lval dest `*T = x` also counts as a def of T: conservative, two defs -> no mark).
2. 684-690.
3. Called last in the RA pass (regalloc_entry.c:3737), after ra_remat_spilled_temps.
4. 626-633.
5. 705-713 (the def is not dropped).
6. 693-694.

**Tried.**  v1.c (verifier): eight live 32-bit constants across a call in a loop (spills), a constant temp defined on
two paths (`c ? 0x1234 : -5`), 64-bit and int constants as values and in stores: same, 65 of 69 lines ran (the remat
list was filled, 695-703).

**Open.**  Line 694 (-Os no_remat) and 650 (a TEMP position past the interval table) not run; machine_op's use of the
mark (machine_op.c:342) not read in detail.

## `ra_def_temp_of`

- hash: c5e87228bd
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the `TEMP` index (`0 <= t < ntmp`) defined as a plain non-lvalue destination by instruction `q`, or `-1` when `q` does not define a plain `TEMP`.

**Needs.**
1. `q->op` is not `NOP`, has a destination (`irop_config[q->op].has_dest`), and is not a store-class or `FUNCPARAM*` op whose slot-0 operand is an address/non-def.
2. `dest` is a non-lvalue `TCCIR_VREG_TYPE_TEMP` with position `< ntmp`.
3. `q` is not a `TCCIR_OP_JUMP`/`TCCIR_OP_JUMPIF` whose `has_dest` holds an immediate target.
4. No non-`STORE` op with `has_dest` defines a `TEMP` via an `is_lval` or `STACKOFF` operand; any other multi-block-def `TEMP` is also caught by the caller's use scan.

**Checked by.**
1. `regalloc_entry.c:52-57`.
2. `regalloc_entry.c:58-62`.
3. `regalloc_entry.c:58-59` (`tcc_ir_op_dest_vreg` returns `-1` for immediates).
4. `regalloc_entry.c:59` (`tcc_ir_op_dest_is_lval(ir, q)`) and `ssa.c` (`STORE` with `StackLoc(V)`/`TEMP` only exists post-`ssa_rename`, whereas `ra_promote_multidef_temps_to_vars` runs before `tcc_ir_ssa_construct` at `2935`).

**Tried.**  `out/p_multidef_temp.c`.

**Open.**  Nothing.

## `ra_blockset_mix`

- hash: 1aaf992284
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Mixes a 64-bit hash key for the open-addressed `(TEMP, block)` membership table.

**Needs.** none beyond the types.

**Checked by.**  `regalloc_entry.c:72-73`.

**Tried.**  `out/p_multidef_temp.c`.

**Open.**  Nothing.

## `ra_blockset_add`

- hash: 63bbc4de99
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Inserts `key` (stored biased as `key + 1`) into the power-of-two linear-probing table `set[0..cap-1]`.

**Needs.**
1. `cap` is a power of two `>= 2` and `set` is zero-initialized with strictly fewer than `cap` distinct keys inserted (caller sizes at `>= 2 * ndefs`).
2. `key != UINT64_MAX` so `k = key + 1 != 0` (since `0` marks an empty slot).

**Checked by.**
1. Caller `regalloc_entry.c:174-176` (`dcap = 16; while (dcap < ndefs * 2) dcap <<= 1;`, `tcc_mallocz`).
2. Caller `regalloc_entry.c:181` (`(uint64_t)t * nblk + (uint64_t)cfg->instr_to_block[i]`, where `cfg->instr_to_block[i] >= 0` in `cfg.c:300-310`).

**Tried.**  `out/p_multidef_temp.c`.

**Open.**  Nothing.

## `ra_blockset_has`

- hash: 38ce1389b4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `key` (`key + 1`) is present in the open-addressed table `set[0..cap-1]`, and 0 otherwise.

**Needs.**
1. `cap` is a power of two `>= 2` and `set` contains at least one `0` slot so the probe loop terminates.
2. `key != UINT64_MAX` so `k = key + 1 != 0`.

**Checked by.**
1. Caller `regalloc_entry.c:174-176` (load factor `<= 0.5`).
2. Caller `regalloc_entry.c:195, 200` (`cfg->instr_to_block[i] >= 0`).

**Tried.**  `out/p_multidef_temp.c`.

**Open.**  Nothing.

## `ra_unhoist_op_ok`

- hash: 211514c821
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 when opcode `op` accepts a restored `SYMREF`, `IMM32`, or `STACKOFF` operand in place of a hoisted/rematerialized temporary vreg.

**Needs.**
1. Every opcode returning 1 lowers correctly in codegen when any of its non-def operand slots holds `SYMREF`, `IMM32`, or `STACKOFF` (`&local`).
2. No opcode returning 1 carries a side-table annotation (such as `barrel_shifts`) that forbids replacing `src2` with an immediate (`tccir_operand.c:1709`).
3. When the caller substitutes the restored operand into `slot`, it preserves narrow `btype` (for `STORE_INDEXED` `src1`, which encodes store width `STRB`/`STRH`/`STR`) and `IROP_AUX_UNDERALIGN` (for packed accesses).

**Checked by.**
1. `regalloc_entry.c:255-273` (allowlist matches `global_addr_hoist.c:238-270`).
2. `regalloc_entry.c:3545-3738` vs `source/backend/generators/regalloc.c:571` (`tcc_ir_barrel_shift_fusion` runs in `run_post_ra_optimizations` *after* `tcc_ir_ssa_regalloc`, so `barrel_shifts` is not populated yet).
3. NOTHING in `ra_unhoist_one` (`331-339`) or `ra_remat_rewrite` (`543-548`): both preserve only `o.is_unsigned`, overwriting `o.btype` with `IROP_BTYPE_PTR` / `IROP_BTYPE_INT32` (which widens `STORE_INDEXED` `src1` when `o.btype` was `INT8`/`INT16`) and clearing `o.aux` (`IROP_AUX_UNDERALIGN`).

**Tried.**  `out/p_unhoist.c`, `out/p_remat_spilled.c`.

**Open.**  See `CANDIDATES.md` (#2).

## `ra_unhoist_spilled_intervals`

- hash: cf94b1e444
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Between linear scan and spill splitting, restores hoisted addresses/constants in `ir->hoisted_addr` that spilled (`r0 < 0 && stack_location != 0`) back to per-use operands via `ra_unhoist_one`, returning the count undone.

**Needs.**
1. `ha->vreg` is checked against `iv[i].vreg` after coalesced-member allocations have been propagated from their representatives.
2. `ra_unhoist_one` verifies `ha->vreg` has a single `ASSIGN` definition matching `(ha->sym, ha->addend)` and all uses are in `ra_unhoist_op_ok` ops.
3. `ra_unhoist_one` distinguishes a `TCCIR_OP_STORE` whose `dest` (`slot == 0`) is an in-place `!is_lval` vreg def from a memory store use, and preserves `o.btype` (`STORE_INDEXED` `src1`) and `o.aux` (`IROP_AUX_UNDERALIGN`) when restoring operands.

**Checked by.**
1. Caller `regalloc_entry.c:3627-3657` (coalesced allocations propagated before calling `ra_unhoist_spilled_intervals`).
2. `regalloc_entry.c:295-315` (`ra_unhoist_one`).
3. NOTHING in `ra_unhoist_one`: `295` skips `IR_HZ_MEM_WRITE` on `slot == 0`, `331-335` drops `o.btype` (`!o.is_lval`) and `o.aux`. (`global_addr_hoist` only creates fresh single-`ASSIGN` temps, mitigating the `STORE`-def check, but `o.btype`/`o.aux` are dropped on restored uses.)

**Tried.**  `out/p_unhoist.c`.

**Open.**  See `CANDIDATES.md` (#2).

## `ra_remat_imm_cheap`

- hash: 193ec46f58
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `v` can be materialized on Thumb-2 in a single `MOVW`/`MOV`/`MVN` without a literal-pool load (or unconditionally 1 on `x86_64`).

**Needs.** none beyond the types (cost heuristic; either answer is safe, and `398-407` accurately matches Thumb-2 `0..0xFFFF`, replicated-byte patterns, and 8-bit rotated modified immediates and their bitwise complements).

**Checked by.**  `regalloc_entry.c:398-408`.

**Tried.**  `out/p_remat_spilled.c`.

**Open.**  Nothing.

## `ra_remat_spilled_temps`

- hash: ae9bc52cbe
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Post-allocation, finds spilled non-address-taken non-volatile `TEMP`s whose single definition chain resolves to a cheap immediate or frame address (`&local`) and delegates to `ra_remat_rewrite` to inline the source at every use and NOP the def.

**Needs.**
1. Only truly spilled temps (`(r0 & PREG_SPILLED) || offset != 0`, and `r0 == PREG_NONE || (r0 & PREG_SPILLED)`) that are not `addrtaken` or `is_volatile` are passed in `want[]`.
2. `ra_remat_census` sees EVERY definition of each candidate `TEMP` (including an in-place `TCCIR_OP_STORE` def `T <- val [STORE]` where `d.tag == IROP_TAG_VREG && !d.is_lval`) and rejects multi-def temps.
3. `ra_remat_census` rejects `slot == 0` in `TCCIR_OP_STORE` unless `o.is_lval` is set (only a deref store uses `o` as an address; `!o.is_lval` is an in-place def).
4. `ra_remat_rewrite` preserves `o.btype` when rewriting `STORE_INDEXED` `src1` (store width) and `o.aux` (`IROP_AUX_UNDERALIGN`).

**Checked by.**
1. `regalloc_entry.c:579-584`.
2. NOTHING: `ra_remat_census:428-430` skips any op with `IR_HZ_MEM_WRITE`, so an in-place `TCCIR_OP_STORE` def of a `TEMP` (produced by `ssa_rename` at `ssa.c:1117-1122`) is not counted as a second def.
3. NOTHING: `ra_remat_census:496-497` allows `slot == 0` whenever `ir_op_has(q->op, IR_HZ_MEM_WRITE)` is true, so `ra_remat_rewrite:545` would overwrite the `dest` of an in-place `TCCIR_OP_STORE` def with `#imm` or `&local`.
4. NOTHING: `ra_remat_rewrite:543-548` only copies `nw.is_unsigned = o.is_unsigned`, overwriting `o.btype` on `STORE_INDEXED` `src1` with `INT32`.

**Tried.**  `out/p_remat_spilled.c`.

**Open.**  See `CANDIDATES.md` (#1, #2). Also `ra_remat_spilled_temps` does not check `iv->no_remat` (unlike `ra_mark_rematerializable:693`), though `os_const_share` shares `-Os` constants outside `0..255` with `no_remat = 1`.

## `ra_unhoist_spilled_addrs`

- hash: 15a88d31fa
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Post-allocation, restores any remaining `ir->hoisted_addr` entries whose interval ended up spilled (`(r0 & PREG_SPILLED) || offset != 0`) back to per-use operands via `ra_unhoist_one`.

**Needs.**
1. Only spilled intervals (`tcc_ir_try_get_live_interval` non-NULL, spilled, not in a register) are unhoisted.
2. Same `ra_unhoist_one` conditions as `ra_unhoist_spilled_intervals` (preserving `o.btype` on `STORE_INDEXED` `src1` and `o.aux` `IROP_AUX_UNDERALIGN`).

**Checked by.**
1. `regalloc_entry.c:605-609`.
2. NOTHING in `ra_unhoist_one:331-339` (see `ra_unhoist_spilled_intervals`).

**Tried.**  `out/p_unhoist.c`.

**Open.**  See `CANDIDATES.md` (#2).

## `ra_cfg_cleanup`

- hash: cfc413a999
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: rewrites

**Says.**  Runs an iterative flat CFG/DCE cleanup cascade (`jump_threading`, `bool_diamond_branch`, `eliminate_fallthrough`, `jumpif_invert(0)`, `compact_nops`, `orphan_cmp_elim`, `dce`) followed by `gens_call_result_ex` and `ra_late_cleanup_group` up to 3 outer rounds.

**Needs.**
1. Each constituent pass preserves labels (`&&label`, `asm goto`), volatile accesses, and switch tables.
2. `tcc_ir_opt_jumpif_invert(ir, 0)` is called with `allow_backward = 0` so loop latches are preserved for `ssa:loop_rotate`.
3. `compact_nops` cleans NOPs left by the CFG passes before `dce` / downstream loop passes.

**Checked by.**
1. Delegated to constituent passes (see open reports `jumpif-invert-ignores-label-address.md`, `label-addresses-of-dropped-blocks-compare-equal.md`, `orphan-cmp-elim-drops-volatile-flag-compare-argument.md`).
2. `regalloc_entry.c:736`.
3. `regalloc_entry.c:737-738` (note: if `orphan_cmp_elim` or `dce` makes changes on `i == 7` or when `jump_threading..jumpif_invert` return `0` on the next iteration, `compact_nops` is skipped until `ra_late_cleanup_group` changes or `regalloc_entry.c:2891`).

**Tried.**  `out/p_cfg_cleanup.c`.

**Open.**  Delegates to passes with existing open reports (`jumpif-invert-ignores-label-address.md`, `label-addresses-of-dropped-blocks-compare-equal.md`, `orphan-cmp-elim-drops-volatile-flag-compare-argument.md`).

## `ra_split_flag_reader`

- hash: 693af96e42
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if opcode `op` reads condition flags (`ir_op_has(op, IR_HZ_FLAGS_READ)`).

**Needs.** none beyond the types (all flag-reading ops carry `IR_HZ_FLAGS_READ` in `op_props.c`).

**Checked by.**  `regalloc_entry.c:764` and `op_props.c`.

**Tried.**  `out/p_split_flags_and_calls.c`.

**Open.**  Nothing.

## `ra_split_flag_setter`

- hash: f3164e71e0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if opcode `op` writes condition flags (`ir_op_has(op, IR_HZ_FLAGS_SET)`).

**Needs.** none beyond the types (all flag-setting ops carry `IR_HZ_FLAGS_SET` in `op_props.c`).

**Checked by.**  `regalloc_entry.c:769` and `op_props.c`.

**Tried.**  `out/p_split_flags_and_calls.c`.

**Open.**  Nothing.

## `ra_split_flags_live_before`

- hash: 88bd393b86
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Forward-scans from instruction `i` within the current fall-through region and returns 1 if a flag reader is reached before any flag setter, jump target, unconditional jump, or return.

**Needs.**
1. Flags are not live into a jump target (`k > i && q->is_jump_target` stops the scan) or across an unconditional `JUMP` or `RETURN*`.
2. Any non-fallthrough block terminator (`IJUMP`, `SWITCH_TABLE`, `LONGJMP`, `NL_LONGJMP`, `BUILTIN_RETURN`, `TRAP`) stopping fall-through does not hide a live-flags cross-block path (returning 1 conservatively across it is safe).
3. Every flag reader/setter in the IR is classified by `ra_split_flag_reader` / `ra_split_flag_setter`.

**Checked by.**
1. `regalloc_entry.c:779-786`.
2. `regalloc_entry.c:777-788` (if a non-fallthrough terminator precedes a flag reader without `is_jump_target`, returning 1 is safe).
3. `regalloc_entry.c:781-784`.

**Tried.**  `out/p_split_flags_and_calls.c`.

**Open.**  Nothing.

## `ra_split_op_excluded`

- hash: d868f1a3ad
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 for IR opcodes whose operands cannot be split (post-inc, inline asm, call-seq/varargs, switch/ijump, block-copy, VLA, setjmp/longjmp, nested-chain, 64-bit mul/pack, zext/bfi, carry-flag ops, return-address).

**Needs.**
1. Every opcode that updates an operand in place, reads extra operands beyond `dest`/`src1`/`src2`/`accum`, requires register pairs/pinned positions, or relies on exact op coupling is excluded.
2. Callers (`ra_split_spilled:1293, 1306`, `ra_split_def_kind:1037`, `ra_bump_sink:2113, 2245`) check `ra_split_op_excluded` before rewriting operands or reordering instructions.

**Checked by.**
1. `regalloc_entry.c:795-809` (cross-checked against `op_props.c:21-144`; `SELECT` `pool[+3]` is an immediate condition, `LOAD_INDEXED`/`STORE_INDEXED` `pool[+3]` is an immediate scale).
2. `regalloc_entry.c:1037, 1293, 2113, 2245`.

**Tried.**  `out/p_split_flags_and_calls.c`.

**Open.**  Nothing.

## `ra_split_is_call`

- hash: e031eaa804
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if instruction `q` clobbers caller-saved registers (a non-inline-machine `FUNCCALL*`, `BUILTIN_APPLY`, soft-float implicit call, or `BLOCK_COPY` lowering to `memcpy`).

**Needs.**
1. Must agree exactly with `ra_build_call_prefix` (`regalloc.c:73-96`) so `SPLIT_REGION_OK(ra_split_is_call ? d + 1 : d, eff)` matches `call_prefix`.

**Checked by.**
1. `regalloc_entry.c:815-821` matches `regalloc.c:83-92` condition-for-condition.

**Tried.**  `out/p_split_flags_and_calls.c`.

**Open.**  Nothing.

## `ra_split_use_operand`

- hash: 1cf8df6de3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 (and writes the temp operand `to` to `*out` if non-NULL) when `s` reads a split candidate in a shape a scalar temp can replace (`VREG`, or `is_local && is_lval` spill-encoded var value), and 0 otherwise.

**Needs.**
1. `s` is not an `llocal` (`*slot`), struct, or complex operand.
2. If `s` is `is_local`, `s.is_lval` is set (value read, not the variable's address `Addr[StackLoc]`); otherwise `s.tag == IROP_TAG_VREG`.
3. `s` is not a 64-bit register pair on 32-bit targets (a single temp cannot hold a pair when split copies are 32-bit).
4. `s`'s width (`btype`), signedness (`is_unsigned`), dereference bit (`is_lval` when `!is_local`), and alignment `aux` flags are preserved on `*out`, while `tag = IROP_TAG_VREG`, `is_param = 0`, `u.imm32 = 0`.

**Checked by.**
1. `regalloc_entry.c:831` (`if (irop_is_llocal(s) || s.btype == IROP_BTYPE_STRUCT || s.is_complex) return 0;`).
2. `regalloc_entry.c:834-839`.
3. Caller `regalloc_entry.c:1144` (`iv->reg_type != LS_REG_TYPE_INT`, `ra_split_spilled` filters out `LS_REG_TYPE_LLONG` and FP intervals).
4. `regalloc_entry.c:833, 837, 840-843` (`IROperand t = s;` preserves `btype`, `is_unsigned`, `aux`, and `is_lval` when `!irop_is_local(s)`).

**Tried.**  `out/p_split_def_reload.c`, `out/p_split_flags_and_narrow.c`, `out/p_split_loop_lt.c`.

**Open.**  Nothing.

## `ra_split_rename_uses`

- hash: 7d482f20a1
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: rewrites

**Says.**  Rewrites every use operand of `from` in instruction `q` (`src1`, `src2`, MAC `accum`, and `STORE`/`STORE_INDEXED` `dest`) to `to` via `ra_split_use_operand`.

**Needs.**
1. Every instruction slot that can read `from` as a use is visited (including `src1`, `src2`, MAC `accum`, and `STORE`/`STORE_INDEXED` base/pointer `dest`).
2. `q` is not an op with extra/pinned/updated-in-place operands (`LOAD_POSTINC`, `STORE_POSTINC`, `INLINE_ASM`, `ASM_INPUT`, `ASM_OUTPUT`, `BFI`, etc.).
3. For `TCCIR_OP_STORE`, `dest` is only renamed when it is a pointer-deref use (`d.is_lval && !irop_is_local(d)`), NOT when `q` is a `STORE`-form def (`StackLoc(V)` or in-place `TEMP`) that also happens to read `from` in `src1`.

**Checked by.**
1. `regalloc_entry.c:853-872` (`has_src1`, `has_src2`, `tcc_ir_op_is_mac`, `TCCIR_OP_STORE`, `TCCIR_OP_STORE_INDEXED`; `TCCIR_OP_SELECT` `pool[+3]` is an immediate condition).
2. Caller `regalloc_entry.c:1293, 1306-1307` (`ra_split_op_excluded(q->op)` disqualifies candidate `c` if it appears in any excluded op).
3. NOTHING in `ra_split_rename_uses` itself: `ra_split_use_operand` accepts `irop_is_local && is_lval` (VAR slot def) and `IROP_TAG_VREG && !is_lval` (TEMP in-place def). Caller `ra_split_spilled:1387-1393` puts `dk > 0` in `defs[]`, not `uses[]`, so only a `TCCIR_OP_STORE` that both defines `V` (`dk == 2`) and reads `V` in `src1` (e.g. `STORE StackLoc(V) <-- V`) could enter `uses[]` and have its `dest` overwritten.

**Tried.**  `out/p_split_def_reload.c`, `out/p_split_excluded_ops.c`, `out/p_split_loop_lt.c`.

**Open.**  Whether a self-storing `TCCIR_OP_STORE StackLoc(V) <-- V` can survive to `ra_split_spilled` (see `CANDIDATES.md`).

## `ra_split_copy_btype`

- hash: c4d01d834d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `IROP_BTYPE_INT64` (and marks both `a` and `b` 64-bit) when either vreg is 64-bit under `TCC_TARGET_X86_64`, and `IROP_BTYPE_INT32` otherwise.

**Needs.**
1. On 32-bit targets (`!TCC_TARGET_X86_64`), neither `a` nor `b` is a 64-bit register pair or FP interval.
2. On `x86_64`, 64-bit int/double operands use `IROP_BTYPE_INT64` and both endpoints share 64-bit live-interval type bits.

**Checked by.**
1. Caller `regalloc_entry.c:1144` (`iv->reg_type != LS_REG_TYPE_INT` excludes `LS_REG_TYPE_LLONG`, `FLOAT`, `DOUBLE` on ARM).
2. `regalloc_entry.c:880-888`.

**Tried.**  `out/p_split_def_reload.c`, `out/p_split_flags_and_narrow.c`.

**Open.**  Nothing.

## `ra_split_rename_def`

- hash: 2e92211b2d
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: rewrites

**Says.**  Rewrites the destination vreg of defining instruction `q` from `from` to `to`, converting a `TCCIR_OP_STORE`-form def into `TCCIR_OP_ASSIGN`.

**Needs.**
1. `q` defines `from` as a plain register value or `STORE`-form def (not a deref store `*from = x`, `STORE_INDEXED`, `STORE_POSTINC`, narrow `STORE`, or excluded op).
2. When `q->op == TCCIR_OP_STORE`, `dest` and `src1` share pool slots 0 and 1 with `TCCIR_OP_ASSIGN`, and `src1` is a valid source for `TCCIR_OP_ASSIGN`.
3. The converted `TCCIR_OP_ASSIGN` dest gets the copy `btype` from `ra_split_copy_btype(ir, from, to)`, while non-`STORE` ops keep `d`'s original `btype` and `is_unsigned`.

**Checked by.**
1. Caller `regalloc_entry.c:1318-1322, 1387-1389` (`ra_split_def_kind(ir, q, dv) > 0`).
2. `source/ir/gen/config.c:56-57` (`STORE` and `ASSIGN` both `{1, 1, 0}`) and `arm-thumb-alu.c:3291` (`tcc_gen_machine_assign_mop` supports all `src1` operand kinds).
3. `regalloc_entry.c:905, 911-912`.

**Tried.**  `out/p_split_def_reload.c`, `out/p_split_flags_and_narrow.c`.

**Open.**  Nothing.

## `ra_split_copy_cmp`

- hash: bef135e3bb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Total-order `qsort` comparator for `RaSplitCopy` records ordering by `(before, land, entry)` ascending.

**Needs.** none beyond the types.

**Checked by.**  `regalloc_entry.c:999-1009` (uses `<` / `-` on bounded 0/1 flags `land` and `entry`).

**Tried.**  `out/p_split_def_reload.c`, `out/p_split_loop_lt.c`.

**Open.**  Nothing.

## `ra_split_def_kind`

- hash: b349efb441
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Classifies `q`'s destination w.r.t. `v`: returns `0` if `q` does not define `v` (including pointer-deref stores `STORE`/`STORE_INDEXED`/`STORE_POSTINC`), `2` for a full-word `TCCIR_OP_STORE`-form def (`VAR` slot or in-place `TEMP`), `1` for a splittable normal def, and `-1` for an unsplittable def.

**Needs.**
1. Instructions without `has_dest` or whose dest vreg != `v` return `0`.
2. `STORE_INDEXED` and `STORE_POSTINC` return `0` (their `dest` is a base address use, never a def of `v`).
3. `TCCIR_OP_STORE` returns `-1` for non-`INT32` or complex dests, `2` for `VAR` `STACKOFF && is_local && is_lval && !is_llocal` or `TEMP` `VREG && !is_lval && !is_local && !is_llocal`, and `0` for pointer-deref stores (which the caller validates).
4. Normal defs require `!ra_split_op_excluded(q->op)`, `VREG`, `!is_lval`, `!is_local`, `!is_llocal`, `!is_complex`, and integer word/narrow `btype` (`INT32`/`INT8`/`INT16`).

**Checked by.**
1. `regalloc_entry.c:1017-1021`.
2. `regalloc_entry.c:1034-1035`.
3. `regalloc_entry.c:1023-1033`.
4. `regalloc_entry.c:1036-1040`.

**Tried.**  `out/p_split_def_reload.c`, `out/p_split_flags_and_narrow.c`, `out/p_split_excluded_ops.c`.

**Open.**  Nothing.

## `ra_split_lt_point`

- hash: 0116f46e5b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns a safe copy-insertion index at the end of block `[start, term]` (`term` a `JUMP`/`JUMPIF`) where condition flags are dead (backing up before the feeding flag-setter if needed), setting `*land = 1` when that index is the block's jump-target start, or `-1` if none exists.

**Needs.**
1. If condition flags are live before `term`, the copy moves before the unique preceding flag-setter in `[start, term - 1]`.
2. No flag-reader sits between the chosen `at` and `term`, and flags are not live before `at` itself (nor is `at` itself a flag-reader).
3. If `ir->compact_instructions[at].is_jump_target` is set, `at` must equal `start` and `*land = 1` is reported so every entry to the block executes the copy.
4. No non-flag-setter/reader instruction in `(at, term)` clobbers flags in codegen (copies only occur where `flags_live_before` is 0).

**Checked by.**
1. `regalloc_entry.c:1050-1061`.
2. `regalloc_entry.c:1059, 1062-1063`.
3. `regalloc_entry.c:1065-1069`.
4. Caller `ra_split_spilled` bails on `inline_asm_count > 0` (`1130`), and `ra_split_lt_point` stops at any flag-reader (`1059`).

**Tried.**  `out/p_split_loop_lt.c`.

**Open.**  Note that `ra_split_spilled`'s loop group (`regalloc_entry.c:1851-1855`) places `T <- V` at `term` (`JUMPIF`) directly without calling `ra_split_lt_point` or `ra_split_flags_live_before`.

## `ra_loop_members`

- hash: 46a8ec5774
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Marks `member[]` with header `h` and every block that can reach any back-edge latch of `h` without passing through `h`, returning the member block count.

**Needs.**
1. `cfg` has valid dominators computed (`tcc_ir_cfg_dominates` works) and `member` / `walk` have at least `cfg->num_blocks` elements.
2. Every back edge `p -> h` where `h` dominates `p` is seeded, and the reverse predecessor walk stops at `h`.
3. All control-flow predecessors are present in `cfg->preds` (no hidden entries via `IJUMP`, `asm goto`, or `SETJMP`).

**Checked by.**
1. Caller `regalloc_entry.c:1250, 1482-1483`.
2. `regalloc_entry.c:1082-1102`.
3. Caller `regalloc_entry.c:1130` (`if (ir->func_has_label_addr || ir->inline_asm_count > 0 || tcc_ir_calls_returns_twice(ir)) return 0;`).

**Tried.**  `out/p_split_loop_lt.c`, `out/p_split_switch_fallthrough.c`.

**Open.**  Nothing.

## `ra_term_falls_through`

- hash: 990d1d0a38
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 when a block ending in `op` can fall through in layout order (i.e. `op` is neither `TCCIR_OP_SWITCH_TABLE` nor `TCCIR_OP_IJUMP`).

**Needs.** none beyond the types (callers at `1630-1632` and `1851-1856` already require `p` in `hbb->preds`, `pb->end_idx == hbb->start_idx`, `op != JUMP/JUMPIF`, and bail on `INLINE_ASM`/`SETJMP` at `1130`).

**Checked by.**  `regalloc_entry.c:1119`.

**Tried.**  `out/p_split_switch_fallthrough.c`.

**Open.**  Nothing.

## `ra_bump_operand_hit`

- hash: 3ef169436b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 when operand `o` holds a non-immediate vreg equal to `v`.

**Needs.** none beyond the types (`v >= 0` in `ra_bump_sink:2107, 2233`, and `ra_bump_sink` checks `is_local`/`is_llocal` and def vs read separately).

**Checked by.**  `regalloc_entry.c:2081`.

**Tried.**  `out/p_bump_sink.c`.

**Open.**  Nothing.

## `ra_addr_slot`

- hash: 2908bfb613
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  (`#if PTR_SIZE == 8`, x86_64 only) Returns a pointer to the address-tracking byte `a->b[type][pos]` for a valid `VAR`/`TEMP`/`PARAM` vreg `vr`, or `NULL`.

**Needs.** none beyond the types (`vr >= 0`, decoded type in `[VAR, PARAM]`, `pos < a->n[t]` checked at `2335`).

**Checked by.**  `regalloc_entry.c:2335`.

**Tried.**  Compiled on ARMv8-M (`PTR_SIZE == 4`, compiled out); audited by inspection for `PTR_SIZE == 8`.

**Open.**  Compiled out on ARMv8-M (`PTR_SIZE == 4`).

## `ra_addr_operand`

- hash: 6d499eb78f
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  (`#if PTR_SIZE == 8`, x86_64 only) Returns 1 when non-lvalue operand `o` is a symbol reference, a local stack address (`STACKOFF` with `vreg < 0`), or a vreg marked as holding an address in `a`.

**Needs.**
1. Dereference operands (`o.is_lval`) are excluded (they read memory, not an address).
2. `SYMREF` and negative-vreg `STACKOFF` (`&local`) return 1; `VREG`s consult `ra_addr_slot(a, vreg)`.
3. Any non-`LEA` op taking `&V` (`STACKOFF` with `vreg >= 0`) of an address-taken `VAR` would return 0 (handled for `TCCIR_OP_LEA` by `ra_lp64_widen_addresses:2390`).

**Checked by.**
1. `regalloc_entry.c:2343`.
2. `regalloc_entry.c:2345-2351`.
3. `regalloc_entry.c:2390` (`case TCCIR_OP_LEA: addr = 1;`).

**Tried.**  Compiled on ARMv8-M (`PTR_SIZE == 4`, compiled out); audited by inspection for `PTR_SIZE == 8`.

**Open.**  Compiled out on ARMv8-M (`PTR_SIZE == 4`); `ra_lp64_widen_addresses` has open report `lp64-widen-addresses-widens-narrowed-int.md`.

## `restamp_cmp`

- hash: f8352345fa
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  (`#if LDOUBLE_SIZE == 16 && !TCC_IR_SMALL_QUAD`, x86_64 only) Total-order `qsort` comparator for `int64_t` values.

**Needs.** none beyond the types.

**Checked by.**  `regalloc_entry.c:2495-2496` (comparison without subtraction overflow).

**Tried.**  Compiled on ARMv8-M (`LDOUBLE_SIZE == 8`, compiled out); audited by inspection.

**Open.**  Compiled out on ARMv8-M (`LDOUBLE_SIZE == 8`).
