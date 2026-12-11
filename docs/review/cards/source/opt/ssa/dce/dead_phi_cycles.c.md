# source/opt/ssa/dce/dead_phi_cycles.c

## `dce_dead_phi_cycles`

- hash: 1d26749fbf
- status: draft
- report: none
- by: claude-sonnet-5-5 and claude-opus-5-5 (second reading), 2026-12-03
- kind: rewrites

**Says.**  Removes SSA phis whose TEMP dest no instruction or live phi reads (also copy cycles of ASSIGNs and phis), then recounts uses and runs dce_temp_worklist.

**Needs.**
1. Every instruction that reads a TEMP vreg marks it live: src1, src2, the accumulator of every MAC op, the dest wherever it is an address (STORE*, ASM_OUTPUT, BLOCK_COPY).
2. An ASSIGN to a TEMP dest reads its src1 only when the dest is live: the dest of an ASSIGN is never an address.
3. A phi or ASSIGN with a live dest keeps all its TEMP operands live (fixed point).
4. A phi outside every loop whose dest is graph-dead has no reader left.
5. A phi in a loop is removed only if a direct scan finds dest and operands unread; the region test must contain every block of every cycle, irreducible ones too.
6. A TEMP at or above vinfo_cap (made by a pass without growing vinfo) is no ASSIGN or phi dest: such a dest counts as dead (170, 187) and its sources would not be marked.
7. After a removal, use counts and phi-use lists are rebuilt before dce_temp_worklist.

**Checked by.**
1. 148-156. The gaps: line 152 takes MLA only; the other MAC ops (FMA, SMLA*, UMAAL) are made after SSA (`opt/ra/*_fusion.c`), MLA itself in gens_fusion.c. ASM_OUTPUT
   with a TEMP address (`T1***DEREF*** <--`) is not in line 154, but the operand's address is also the src1 of an ASM_INPUT, which marks it. BLOCK_COPY is made only by
   block_copy_init.c:299 on a frame slot.
2. NOTHING here. No ASSIGN with a TEMP address as its dest in the IR of 1685 c-torture files after ssa:sccp at -O2 (only ASM_OUTPUT has one).
3. 159-200.
4. Follows from 1-3.
5. 20-41: every cycle contains edges that go back in the layout, and the spans [header, latch] of those edges together cover it from its first block to its last, so no block of a cycle is
   missed. (The first reading had this as unguarded.) `goto *p` and `asm goto` edges are in the CFG.
6. NOTHING here. The passes that allocate temps without growing vinfo (deref_indexed, addr_reassoc, copy_fwd) define them by LOAD_INDEXED, ADD and shifts, whose sources lines 148-151 mark in any case.
7. 246-262.

**Tried.**
- 4, 5, removal code: out/s2_phi.c runs 225, 231, 235-236 and 245-263 (dead webs outside loops, irreducible loop, loop laid out before its test): same. The removal also ran for 123 of 4058 corpus files.
- 1, asm output through a phi of pointers, outside and in a loop: out/s2_asmout.c: same.
- 1, struct copy, memset, VLA, switch, indirect call, 64-bit phi: out/s2_copy.c: same.
- 1, 3: swaps, fib cycles, calls (a1-a3, b1, b2, d1, d2): same. 2: volatile reads (c1.c, c2.c): a dropped read is not visible in the output.

**Open.**  Nothing known. Items 2 and 6 hold by what the other passes do, not by a test here.
