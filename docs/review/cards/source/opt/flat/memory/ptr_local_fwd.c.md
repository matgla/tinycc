# source/opt/flat/memory/ptr_local_fwd.c

## `tcc_ir_opt_ptr_local_fwd`

- hash: 293344738d
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Finds pointer locals P whose every definition is `LEA P <-- &V` (or a copy of such a pointer; or, with a CFG dataflow, a use where exactly one &V reaches) and rewrites `*T` (T a copy of P / of &V) into a direct access of local V, with UBFX/SBFX for byte/halfword reads of a 32-bit V; then NOPs the plumbing (T copies, unread P and its LEAs).

**Needs.**
1. Every def of a single-target P is `LEA P <-- &V`, same non-volatile V, no indexed/lval LEA.
2. No other writer of P's home: no other dest def, no `&P`, no postinc op, no asm output.
3. A copy VAR is resolved only if all its defs are 32-bit value copies of VARs already resolved to the same V.
4. A multi-target pointer is resolved at a use only if the CFG walk shows exactly one &V reaching it (the CFG shows every edge: no computed goto, asm goto, returns_twice, IJUMP; the walk settled; unknown def = TOP; at most 63 targets).
5. Every def of T yields &V (all defs agree; postinc, arithmetic or any other def = conflict).
6. The access through T is not volatile and V is not volatile.
7. Width/type of the access equals the template's btype; mixed width only for LOAD INT8/INT16 from an INT32 V at offset 0 (little endian), sign taken from the access.
8. A template for V exists whose operand encoding is right for this slot (cloned first access or synthesized all-32/all-64-bit).
9. A nested function / captured variable can not write P behind the pass's back.
10. Dead-plumbing sweep: NOP a LEA / copy / T def only if nothing reads the vreg: the use scan sees every operand that reads it.
11. P is not a parameter or other VAR defined without an instruction (else a read before the first def would see the param value, not &V).

**Checked by.**
1. ptr_local_fwd.c: 114-127 (same V), 109-117 (volatile, src2, lval), 130-138 (other defs conflict).
2. 130-138 (other dests), 162-171 (LEA of P drops it), 173-191 (postinc); asm outputs are has_dest ops so they hit 133.
3. 262-299 (round loop, `tgt != this_tgt` give up; src must be ptr_target >= 0, INT32, value read).
4. 391-395 (resol_ok), 448 (size cap), 505 (TOP for unknown def), 509 (nbits < 63), 550 (settled), 564 (single bit only).
5. 705-788 (merge to PLF_CONFLICT; non-copy defs start as CONFLICT; postinc 720-727).
6. 107, 115, 278, 345 (V volatile), 672; 822 (access volatile).
7. 837-851.
8. 831 (tmpl_ok), 589-691.
9. 81.
10. 874-904 scans src1/src2/dest only; MAC ops' fourth operand is not scanned, safe only because the pass (pipeline_table.c 118) runs before MLA/FMA/indexed fusion. Nothing in the function itself enforces it.
11. 109 (only `TCCIR_VREG_TYPE_VAR` dests count) -- params are type PARAM in the IR (seen in dump: `P0`), so they never qualify; no line checks "defined without instruction" explicitly, the type split does it.

**Tried.**
- 3 (copy VARs): c1.c (copy of p, reassigned from &b / unknown q on some paths), c4.c (goto loop) , h2.c (copy chain of 11 VARs, past the 8-round cap): same.
- 4: d1.c, d4.c (resolution ran: lines 566-575, rewrite 830-858), d2.c, d3.c, c2.c, c3.c, h1.c (swap p/q in loop, third target added), b2.c (switch in loop), i3.c (computed goto): same.
- 4 (63 targets cap): h3.c, 70 locals each targeted by one pointer: same.
- 2: b1.c, e1.c, e2.c (asm output/in-out on P, asm input only use of P), g2.c (`&q` through `**pp`): same.
- 6: g2.c (volatile V, volatile pointer): same.
- 7: b3.c (signed/unsigned char and short reads of an int V, char V), g1.c (float read by char*, unsigned short/char reads and write between), k in g1.c (_Bool, short), g3.c (long long, `*(int*)&a` of 64-bit V, double): same.
- 8: i1.c (V set only by a call result, V param address taken, 64-bit V): same.
- 11: a1.c-a4.c (pointer params reassigned to &v, read before): same, IR shows params are P-type and never reach the LEA tracking.
- i2.c (setjmp/longjmp with p changed after setjmp) was "unclean": the hosts disagree (value of non-volatile local after longjmp is indeterminate), so it proves nothing; resol_ok has an explicit returns_twice guard (392), the single-def case does not need one.

**Open.**
- Weak: the code hardly ran in the CFG rewrite paths 494, 499-502, 538-543 (events for VAR defs of non-LEA copy with ptr_target source, set with TOP in loops): hit only partly by h1/d3.
- Not reached: lines 106-110 (direct_lea without any VAR LEA), 178-189 (postinc with P, no postinc exists at this stage), 296-298, 380-384, 719-727 (postinc temps), 758-762, 767-770 (T <-- &V direct LEA temps that reach through temp_val; the pass seems to see `V <-- &V` forms only), 823-826: the code that guards them did not run.
- Need 10 depends on pass order (no 4-operand ops yet): not tested, as no program can make MLA exist before this pass; if the pass ever runs after fusion, a pointer used only as the MLA accumulator would lose its LEA.
- Instructions outside every CFG block (unreachable code) could hold defs the walk misses; not tried, and unreachable code is not executed.
- 64-bit value-copy path (lea64, lines 754-755) only touched by g3.c / i1.c h(); LEA of a 64-bit V through a copy VAR with 32-bit LEAs mixed is not tried.

## `plf_vreg_is_volatile`

- hash: afdf7c813d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if `vr` is negative/invalid or its `IRLiveInterval` has `is_volatile`, and 0 otherwise.

**Needs.**  None beyond the types (`ir != NULL`; `tcc_ir_get_live_interval` returns non-NULL for valid `vr >= 0`).

**Checked by.**  `ptr_local_fwd.c:56-59`.

**Tried.**  Trivial (4/5 lines executed in `out/test_ecc_plf.c`).

**Open.**  Nothing.

## `plf_op_writes_temp_value`

- hash: aec8c77724
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `q` has a destination operand and `dest` is not an lvalue (writing the temp's value rather than storing through it).

**Needs.**  None beyond the types (`q->op` is valid and `dest` is `q`'s dest; `LOAD_POSTINC`/`STORE_POSTINC` are handled by caller `ptr_local_fwd.c:720`).

**Checked by.**  `ptr_local_fwd.c:65-67`, `ptr_local_fwd.c:720-730`.

**Tried.**  Trivial (3/4 lines executed in `out/test_ecc_plf.c`).

**Open.**  Nothing.
