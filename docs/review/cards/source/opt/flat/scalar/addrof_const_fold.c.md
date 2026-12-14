# source/opt/flat/scalar/addrof_const_fold.c

## `tcc_ir_opt_local_addrof_const_fold`

- hash: 0d67fe3ef9
- status: draft
- report: narrow-store-addrof-fold.md, redefined-var-addrof-fold.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  In a single-BB function, for a local V initialised by `V = C0` (STORE) whose address is taken once (`T = &V`) and written once
through T with a constant C1, replaces every later read of V by C1 and NOPs the init, the LEA, the store and the pointer chain.

**Needs.**
1. The function has no jumps (single BB).
2. V is initialised by exactly one constant STORE before the LEA (init_idx), and has exactly one LEA to a TEMP.
3. T (and chained copies) is used only as the dest of one store with a constant, non-64-bit value.
4. The store through T has the width of V, so V == C1 afterwards.
5. Nothing reads V between the init and the store.
6. V is not written again after the store, by any op.
7. No other pointer to V exists (VAR-dest LEA, other TEMP) that reads V afterwards, and the store is not volatile.
8. Chain aliases VAR_a = T are single-def and used only in the chain.
9. The IMM/SYMREF value keeps the right btype in the rewritten operand.

**Checked by.**
1. 432 (features JUMP/IJUMP/SWITCH/INNER_TARGET).
2. 622-630 (init), 503-515 (second LEA disqualifies).
3. 584-603, 659-665.
4. NOTHING.
5. 676-683.
6. 613-640 only for op STORE; other ops NOTHING.
7. NOTHING (VAR-dest LEA never recorded: line 495 needs a TEMP dest).
8. 538-539, 667-670.
9. 713-715 (btype of the reader, not of the store).

**Tried.**
4: narrow stores through (unsigned char*)&x, (unsigned short*)&x: hit (narrow-store-addrof-fold.md); same-width casts fold in earlier passes.
6: x = a, x++, x = a*3, x = ~a after the store: hit (redefined-var-addrof-fold.md), ADD forms not separated from the narrow bug.
7: second pointer p=&x read after the store (h1.c): same, rewrite ran; not shown to be a bug, probably removed earlier.
9: short/unsigned char/float variants (e4.c): same, but rewrite did not run.

**Open.**  The init must be a STORE op before the LEA; the frontend emits ASSIGN, so only `*p = C0` through an earlier VAR-dest LEA
(converted by ptr_local_fwd) reaches the pass; the pass is nearly dead otherwise (most programs: "same", lines 696+ not run).
Chain lines 538-556 and 742-767 never ran (VAR-dest LEA is not a TEMP). SYMREF values and chain aliases not exercised.

## `tcc_ir_opt_param_addrof_const_fold`

- hash: 5535714b99
- status: draft
- report: param-addrof-fold-narrow-store.md, param-addrof-fold-later-write-to-param.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For a PARAM P whose address is taken once (T = &P) and written once through T with an IMM32/SYMREF constant (single basic block), replaces later reads of P with the constant and NOPs the LEA, the store and the LEA->VAR->TEMP chain.

**Needs.**
1. The function is one basic block (no jumps, indirect jumps, switch tables, inner targets).
2. T = &P is the only address of P; T (and its VAR/TEMP aliases) is used only as the dest of the one store.
3. Every read of P is after the store (a read before it sees the incoming value).
4. The store writes the whole of P: same width as P.
5. The stored value is a 32-bit constant (not 64-bit) and equals what the store wrote (look-through is sound).
6. Nothing writes P between the store and a rewritten read (direct write to P).
7. Nothing else can write P after the store (calls, other pointers): no other alias of &P escaped.
8. Aliased VAR chain: the VAR is single-def and its STORE/ASSIGN chain instructions belong to this P.

**Checked by.**
1. function_pipeline.c / line 117 (ir_opt_fn_features); caller also requires !frame_shared_with_nested.
2. lines 185-197 (second LEA of P disqualifies), 305-315 (any other use of T or alias VAR).
3. lines 317-321.
4. NOTHING.
5. lines 277 (tag and 64-bit test), acf_look_through lines 22-103.
6. NOTHING.
7. lines 305-315 (T used elsewhere disqualifies); P's address through other forms is not otherwise checked.
8. lines 134, 158, 222, 386-397.

**Tried.**
4: out/a1.c, out/a3.c: judged hit (narrow store treated as full store), report param-addrof-fold-narrow-store.md.
6: out/a2.c, out/b1.c: judged hit, report param-addrof-fold-later-write-to-param.md.
7: out/a4.c: same, but only 93 of 193 lines ran (no rewrite happened), so it proves nothing.

**Open.**  Not examined: acf_look_through second hop (lines 64-95) with non-trivial VAR initialisation order, 64-bit and SYMREF constants, the VAR-alias chain (lines 200-245) never reached by a rewrite in my programs (a4.c took no chain path). out/b2.c is "o0": tcc -O0 returns 200 for `char f2(char p){ *(&p)=200; return p; }` where hosts give -56 (not this function; not checked against README).

## `acf_look_through`

- hash: 49a6f5aade
- status: draft
- report: addrof-fold-load-source-taken-as-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Given the src1 of a store through an address temp, returns the IMM32/SYMREF constant it stands for (src1 itself, or what its single-def TEMP was assigned/loaded from, or what a single-def VAR held), keeping src1's btype.

**Needs.**
1. For a TEMP src1 defined by a LOAD, the LOAD's src1 operand must be the value itself, not an address to dereference (an lval SYMREF or lval IMM32 is a read of memory, not a constant).
2. The single def of TEMP t1 dominates the store at i (only defs before i are counted; a def after i in a loop is not seen).
3. In the second hop the stored constant is the VAR's value at the load, not some other def: var_def_count==1 and the first STORE/ASSIGN to v1 before def_idx is that def, and it reaches the load.
4. A STORE whose dest VAR is a pointer var being dereferenced (dest is lval) is not a def of v1's value.
5. The constant is 32-bit and its btype/width equals the width used at the store (btype is overwritten with src1's).
6. The loaded VAR is not modified through an alias between its def and the load (address-taken).
7. The result at the caller is only valid when the caller proves the store is the one constant store (callers' concern, see open reports).

**Checked by.**
1. NOTHING (line 57 tests only the tag and 64-bit-ness; is_lval of def_src is never looked at): violated, addrof-fold-load-source-taken-as-address.md
2. line 37 (j < i) for the def count; dominance: NOTHING
3. line 71 (def count 1) and line 73-91 (first match before def_idx); reach: NOTHING
4. line 79 requires VAR dest but never tests dest.is_lval for STORE: NOTHING
5. line 61/72 copy src1's btype: NOTHING for width of the constant
6. NOTHING
7. callers (addrof_const_fold.c: param/local fold; open reports narrow-store-addrof-fold.md etc.)

**Tried.**
- 1: a1,a2,b1,b2,c1,e1,g1,g2 (`*p = g` with global g / arr[0] / *gp, locals via LEA): all "missed", 0 of 51 lines ran. Dumps show ptr_local_fwd and the store-forwarding passes rewrite `p=&x; *p=v` to a direct `V0 <-- T1 [STORE]` before ZZ_ladrof, so the pass never sees a store through a LEA temp with a LOAD source.
- 2,3,4: a3 (conditional def, loop store) same: missed.
- (verifier) 1: out/v1.c, `*(int *)&x = g;` / `= arr[1];` on a parameter (the cast keeps the LEA temp alive past ptr_local_fwd): hit at -O1/-O2/-Os, x reads as &g: addrof-fold-load-source-taken-as-address.md. The local form (`*(int *)&y = g`) stayed right.
- (verifier) out/v2.c, `*(T *)&x = C` forms on params and a local: hit only on the byte store into an int parameter (known: param-addrof-fold-narrow-store.md); the full-width stores and the short store into a zeroed local agree.
- struct field, array element, volatile, signed char, chained pointers (e1,g1): LEA shape that survives (`T4 <-- V0` after ADD) is not recognised by the pass, so look-through was not reached.

**Open.**  Sonnet's 9 programs ran 0 of 51 lines; the verifier's out/v1.c, v2.c reach it through `*(int *)&x = ...` (a cast of the address keeps a direct LEA temp), and condition 1 is violated (report). The second hop (lines 64-95) did not fold in the one form tried (`int t = g; *(int *)&x = t;`: the VAR's def is a LOAD, not STORE/ASSIGN). The local path (line 590) ran only with constant sources.
