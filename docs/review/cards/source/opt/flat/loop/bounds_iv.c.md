# source/opt/flat/loop/bounds_iv.c

## `biv_loop`

- hash: c539e1e7ce
- status: draft
- report: bounds-iv-entry-copy-counter-redefined.md
- by: Kimi K3.1 Pro, 2026-12-04
- kind: rewrites

**Says.**  For a bottom-tested `V += 1` loop whose entry proves `V < Y`, folds compares before the increment that this invariant decides, forwards their temporary copies, and removes a newly unreachable trap run; returns the number of folded compares.

**Needs.**
1. The detected loop starts at its header and ends in a conditional back edge to that header, preceded by a CMP.
2. The back edge is an unshifted, nonvolatile, signed or unsigned `V < Y`, with `V` a plain non-TEMP 32-bit register.
3. `V` is not address-taken and has exactly one in-loop definition, immediately before the back-edge CMP: unshifted `V = old_V + 1`.
4. `Y` is a 32-bit constant or a plain, non-address-taken register with no definition in the loop.
5. No entry other than the proven fall-through path can enter the loop, including through direct, indirect, switch-table, or `asm goto` edges.
6. Every fall-through entry establishes current `V < Y`: the preceding guard's taken edge leaves the loop and its negation is the back-edge relation on the same values, or known constants establish the relation.
7. If the entry guard reads `V` through a temporary copy, no definition of `V` between the copy and guard may make that copy stale.
8. Signed compare folding requires a known nonnegative initial `V`; unsigned and signed relations must not be interchanged without that fact.
9. Each candidate is before the increment and reads the current `V`, directly or through valid single-definition copies made in the trip.
10. The other operand equals the stable `Y`, or is a constant at least `Y` in both signed and unsigned 32-bit order when needed by the folded predicates.
11. Each predicate's true/false verdict follows from `V < Y` and the relation of its other operand to `Y`.
12. Removing the CMP leaves no other consumer of its flags.
13. Forwarding a temporary copy is valid for every read and cannot cross a redefinition or an unsupported operand use.
14. A true branch may delete only an otherwise unreachable run of NOP/TRAP instructions, and jump-target metadata must remain correct.

**Checked by.**
1. 346-355; `loop_detect.c:tcc_ir_detect_loops` supplies the header/back-edge indices.
2. 356-363, with `biv_cmp_of` at 307-323.
3. 365-373, with `biv_count_defs`, `biv_defines`, and `biv_through_copy`.
4. 375-379.
5. 380 and `biv_entered_from_outside` at 243-260 for direct, indirect, and switch-table edges; NOTHING for `asm goto` (known `bounds-iv-ignores-asm-goto-entry.md`).
6. 383-412.
7. NOTHING; `biv_cmp_of` follows the copy without checking source stability (new report).
8. 413-415 and 440-445; the unsigned predicates are selected separately at 434-439.
9. 418-426 and `biv_through_copy` at 152-166; 3 excludes intervening definitions of `V` in the loop.
10. 428-430 and `biv_holds` at 278-297.
11. 432-450.
12. 451-457; `codegen.c:7287-7294` consumes/kills pending flags at branches.
13. 464-467 and `biv_forward_copy` at 173-222; the possible sources are the stable `V` or the `Y` proved stable by 10.
14. 469-490 and `biv_jumped_to` at 225-239; the latter also lacks an `asm goto` case, not separately attacked here.

**Tried.**
- `out/intended_unsigned.c` and `out/intended_signed.c`: same; the intended entry guard and false-compare rewrite ran (65/113 lines).
- `out/compare_verdicts.c`: same; all signed/unsigned predicate verdict groups ran (83/113).
- `out/constant_bounds.c` and `out/constant_entry.c`: same; constant other operands and guardless known-constant entry.
- `out/bound_copy.c`: same; a stable pre-loop bound copy and a copy across a join.
- `out/sanitized_vla_loop.c`: same after removing invalid zero-length VLA calls; sanitizer copy forwarding and trap deletion ran (76/113).
- `out/postincrement_entry_guard.c`: hit; `f(1)` is `100` for hosts/`-O0` but `7` at `-O1`, `-O2`, and `-Os`, attributed to `ssa:bounds_iv`; reported.
- `out/known_asm_goto_entry.c`: hit; `f(3,1)` is `100` for hosts/`-O0` but `1` at optimized levels, the known `asm goto` entry bug.
- Early layout probes `control*.c`, `canonical_*.c`, and `shifted_entry_guard*.c`: missed or stopped before the rewrite; dumps showed the wrong branch/back-edge shape or a separate SHL rather than a shifted CMP.
- `out/redefined_entry_counter*.c`: no rewrite because the explicit old-value local is a VAR, not a TEMP; the post-increment program above supplied the actual TEMP case.
- `out/address_taken_bailouts.c`: weak/missed (16/113), but it reached the address-taken counter rejection as intended.

**Open.**  The previously reported `asm goto` entry hole remains open. No line range of `biv_loop` was left unreviewed; no other unresolved condition was found.

## `biv_forward_copy`

- hash: 4108972b10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: rewrites

**Says.**  For a single-def TEMP `T <- S` (ASSIGN/LOAD of a plain INT32 vreg) made in [from, def), it replaces every read of T in (copy, def) by S, turns the copy into a NOP and, if S is a TEMP, does the same for S; returns 1 if it rewrote, 0 if it refused.

**Needs.**
1. T is a TEMP with exactly one definition in the whole function.
2. That definition is in [from, def), so inside the loop and before the counter's increment.
3. The definition is a plain copy (ASSIGN/LOAD) of an INT32 vreg that is not a memory access through it.
4. S holds the same value at every rewritten read as at the copy: nothing writes S between the copy and the read, on any path (loop-carried or inner-loop paths included).
5. Every read of T is a plain src1/src2 inside (copy, def); no read as dest, as the 4th operand, before the copy, after def, or through lval/local/llocal.
6. Every read of T executes only after the copy has executed in the same trip (the copy dominates the reads); otherwise the read saw an earlier trip's T.
7. A rewritten read carries no property that S's operand lacks (width, signedness, shift/extension flags): the whole operand is overwritten with S's.
8. The copy's own dest keeps no semantics that the plain forward would lose (a dest narrower than S would truncate).
9. The recursion into S meets conditions 1-8 for S, with `from`/`def` unchanged.

**Checked by.**
1. 176 (biv_tdefs[pos] != 1, counted over the function by biv_scan_temps).
2. 179.
3. 183 with biv_plain_vreg (60-70): btype INT32, no sym/imm/llocal, lval only for a local VAR.
4. NOTHING in this function. The callers keep it true: bounds_iv.c: biv_loop reaches `xa` only via biv_through_copy == V, V's single def is `def` (biv_count_defs), and `xb` must be Y or a copy of Y made before the loop (biv_holds), so its copy fails 179. The recursion (221) does not test that S is V or loop-invariant.
5. 186-206 (all instructions, 4 slots, lines 195-198 and 203).
6. NOTHING: only textual order (`i <= copy`, 203). No dominance test, no jump check.
7. NOTHING: btype/sign flags of the read operand are not compared (213/215 replace the operand wholesale).
8. NOTHING: the dest type of the copy is not read; 183 only looks at src.
9. 220-221 recursion re-enters the checks of 176-206 for S; hop count is unbounded (the caller's biv_through_copy has 4).

**Tried.**
- 4: read-after-copy in an inner loop with a call, plus xor of the same element in the inner loop (m2.c, c2.c): same.
- 6: copy inside `if (m) continue;` and in a `?:` branch (m1.c, m3.c): same; the front end never gave a temp read after a join.
- 7: pointer forms (`q[i].b`, short, unsigned char, char[3] arrays; SHL/MUL src1 reads, line 213 ran) and `(int)(unsigned)i`, `(i,i)`, `+i` indexes (h1-h4, k1-k4): same.
- 5, 9: reads from compound assign, ternary, switch, `a[i]++` (c1.c, c4.c): same; lines 177, 180, 184, 204, 221 never ran, so the refusals and the copy-of-copy recursion are untested.
- 8: `(unsigned char)` casts and char arrays (d2.c, c3.c): missed, the loops were not rotated, so never reached.

**Open.**
- Lines 177, 180, 184, 204, 221 never ran in any program; the copy-of-copy recursion was not reached (no source shape gave T2 <- T1 <- V).
- Loops with a deref store, or a body of more than a few instructions, are not rotated, so the pass never sees them; most shapes with several checks per trip were "missed".
- Condition 4 for S in the recursion (a copy of a non-V VAR) and 6, 7, 8 are not shown false or true.
- VLA `int a[n]` got no check under -fsanitize=bounds, so the Y-copy path (biv_holds, xb) was not reached.
