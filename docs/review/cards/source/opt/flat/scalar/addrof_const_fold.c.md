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

- hash: ec8741814e
- status: draft
- report: acf-look-through-ignores-addrtaken-var.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Resolves a `STORE` value operand `*val` (`src1`) through at most one single-def `TEMP` (`ASSIGN`/`LOAD` of `IMM32`/`SYMREF`, or `ASSIGN`/`LOAD` of a single-def `VAR` written earlier by `STORE`/`ASSIGN` of `IMM32`/`SYMREF`), updating `*val` with `src1`'s `btype` and returning the resolved operand tag.

**Needs.**
1. On the first hop (`src1` is a `TEMP`), `t1` has no definitions after `def_idx` before `i`, and `def_idx` dominates `i` with no intervening redefinition.
2. When `def_q` is `ASSIGN`/`LOAD` of a `VAR` `v1` (second hop), `var_def_count[v1] == 1` implies `v1` is not modified between its `STORE`/`ASSIGN` (`j`) and `def_idx`, so `v1` is neither address-taken nor `volatile`, and no aliasing store/call/asm occurs in `(j, def_idx)`.
3. Replacing `effective_val.btype = src1.btype` preserves the runtime value (no truncation/extension mismatch when `rsrc` or `def_src` is wider/narrower than `v1` or `src1`, and matching `is_unsigned`).
4. `def_src` on the second hop is a value read of `v1`, not an address operand (`STACKOFF` without `is_lval` / `LEA`).

**Checked by.**
1. `acf_look_through:43-50` checks `def_count == 1` in `[0, i)` and callers (`param_addrof_const_fold:117`, `local_addrof_const_fold:432`) enforce single-BB (`IR_FN_JUMP | IR_FN_IJUMP | IR_FN_SWITCH_TABLE | IR_FN_INNER_TARGET`).
2. NOTHING — `var_def_count` (`addrof_const_fold.c:148-160, 467-478`) counts only `dest_vreg == VAR`, ignoring `LEA`/pointer stores (`*q = 99`), calls, and `is_volatile`. Confirmed miscompile in `out/t08_acf2.c` (`acf-look-through-ignores-addrtaken-var.md`).
3. NOTHING — `acf_look_through:67,94` unconditionally overwrites `effective_val.btype = src1.btype` without checking width/signedness truncation on `v1` or `def_q`; `param-addrof-fold-narrow-store.md` and `narrow-store-addrof-fold.md` already cover the caller's store width.
4. `acf_look_through:59` restricts `def_q` to `TCCIR_OP_ASSIGN` or `TCCIR_OP_LOAD` (and `74` checks `VREG_TYPE_VAR`).

**Tried.**
- `out/t08_acf2.c` (`hit` at `-O1/-O2/-Os`, `ZZ_padrof`: `test_acf_param_addrtaken` returns `5` instead of `99`; `test_acf_param_narrow` `same` `44` because frontend already truncated `300` to `44`).

**Open.**
- Whether a `volatile` `VAR` `v1` or an `ASSIGN T1 <-- StackOff[V1]` address operand can reach line 73 (`def_svr`) is untested; `t08_acf2.c` did not run the `local_addrof_const_fold` path (`ptr_local_fwd` folded `*(&x) = y` first).
