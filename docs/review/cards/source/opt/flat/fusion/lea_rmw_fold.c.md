# source/opt/flat/fusion/lea_rmw_fold.c

## `tcc_ir_opt_lea_rmw_fold`

- hash: 4fa84a0976
- status: draft
- report: sl-forward-lea-map-temp-defined-twice.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For a TEMP that holds `Addr[StackLoc[X]]` (plain LEA/ASSIGN), possibly plus constants through `ADD #K` copies, inside the
first basic block after it, it turns every 8-byte deref of the temp (load operand or STORE base) into a direct `StackLoc[X+K]` operand
and NOPs the LEA and the ADDs.

**Needs.**
1. The temp denotes exactly one address (single definition, or every use is reached only from this definition).
2. Every use of the temp and of each derived temp is a deref we rewrite or an `ADD #K` (no escape, no compare, no copy).
3. The derived temps have the same single-definition property.
4. The fold is a value no-op: the same bytes are accessed (same width, offset sum, signedness, volatile marks).
5. After the fold, the other passes see the slot's accesses correctly (slot still address-taken through any other LEA; overlapping accesses of a different width).
6. A merge of narrow content into the slot (bitfield `(load & ~m) | bits` store) is not folded where later passes would drop it.
7. The LEA source is a plain frame slot (not vreg-backed, not llocal, not lval).
8. Offset arithmetic `aoff + K` and `base+off` does not overflow or leave the object (UB in C).

**Checked by.**
1. lines 82-90, 149-153: uses at or after the first JUMP/JUMPIF are refused; a second def of the temp counts as a reference (line 140-144) and is refused as `ok=0` unless it is the ADD case. The second-arm def of a conditional address (`T3 <-- T2`) is only seen when the first def is the LEA scanned, via the bb_end rule. A LEA in the last arm with no jump after it would not be protected (the compiler always ends a ternary with an ASSIGN from the other arm, so I could not build it).
2. lines 146-186: any reference that is neither ADD-with-imm nor a single lval deref sets ok=0.
3. line 171-176: `nvr` must be a TEMP, not lval, list not full; a second def of nvr is a reference with ref_nonlval=1 that is not an ADD of av -> ok=0 (line 165-168).
4. lines 191-201 (btype INT64/FLOAT64 only), 249-254 (copies btype, unsigned, complex, ldouble, access marks).
5. NOTHING in this function (it relies on other passes); line 197 comment states the narrow case is excluded for this reason.
6. lines 210-228: only when the stored value's immediate def is OR/AND.
7. lines 66-71.
8. NOTHING.

**Tried.**
- 5: out/a2.c, b1.c, b2.c, c1.c, f1.c (unions, 8-byte accesses at offsets 0 and 4 overlapping 4-byte accesses; judged "same"); out/g1.c, g2.c (second LEA of the slot escapes to a global through a call, folded stores/loads between calls; same); out/b3.c, d2.c, c3.c (loops, goto, switch around folded derefs; same).
- 6: out/e1.c, e2.c, e3.c, e4.c (64-bit bitfield and OR/AND RMW through constant array indices; same). Lines 217-223 ran only for the OR/AND found case, a copy (ASSIGN) between the OR and the STORE was not produced by the compiler.
- 8: not tried (needs UB).
- Side find: while attacking 1 with `*(c ? &x[1] : &x[0]) = 77` the program was a "hit", but the culprit is sl_forward (out/h2.c, report above), not this function.

**Open.**  Params (is_param) slots: the apply path never ran for a param (out/d1.c), so `is_param_flag` is untested. Lines 137-138, 143, 151, 162-164, 167-168, 174-175 (ADD with the immediate on the left, dest-lval refs, and the failure branches) ran rarely or never; ADD #K interposer with a negative sum ran once only (c1.c). Condition 8 not checked. Every use of a LEA temp before the LEA index (loop back-edge) is not scanned (line 116 starts at i+1), I found no shape with a multiply-defined temp reaching there.
