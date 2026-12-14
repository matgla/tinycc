# source/opt/flat/scalar/redundant_loop_check.c

## `tcc_ir_opt_redundant_loop_check`

- hash: e5f7a3e9fd
- status: draft
- report: redundant-loop-check-guard-does-not-dominate.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  In a detected loop whose first five instructions hold `CMP v,#c ; JUMPIF cond -> outside the loop`, a later `CMP v|copy-of-v,#c ; JUMPIF` is replaced by an unconditional JUMP (or removed) when the negated guard condition implies (or contradicts) its condition.

**Needs.**
1. Every path to the inner compare passes through the guard's fall-through edge (the guard dominates the compare, and nothing enters (guard, scan_end] from elsewhere: goto, switch, computed goto, code behind the back edge).
2. The inner compare lies after the guard (not between loop start and the guard).
3. The guard CMP is the one that decides the exit: not behind another test in the same header window.
4. The counter holds the guard's value at the compare: no def on any path guard -> compare (vreg defs, address-taken writes via pointer or call, asm).
5. A copy (ASSIGN/STORE) feeding the compare is made after the guard, on every path, has the same width and signedness as the original, and neither it nor the original is redefined in between.
6. The compare's JUMPIF is the only consumer of its flags (nothing reads the CMP after the rewrite).
7. vrp_cmp_implies / negation are sound for the same-constant case (signed and unsigned tokens not mixed).
8. The guard's exit target lies outside the loop and bounds the region where the fact holds.

**Checked by.**
1. NOTHING (known bug: docs/bugs/redundant-loop-check-guard-does-not-dominate.md, case B hit again by out/p2.c: goto into the body, f(10,1) wants 1014, -O1/-O2/-Os give 15, esp_cleanup rewrites 19-20).
2. NOTHING (known bug, case C; line 133 starts at start_idx).
3. NOTHING (known bug, case A; lines 75-112 take the first suitable CMP).
4. Lines 25-49 for vreg defs only; address-taken counter: NOTHING (known bug, case D).
5. Lines 153-176 (copy def after guard, no redef of copy or source in between). Width/signedness: narrowing copies are SHL/SAR pairs so not followed; widening copies go through a 3-copy chain. Not proven by a line.
6. Line 181 (the compare must be followed by a JUMPIF) and one CMP per test in the IR: p9 and p11 show every `if` emits its own CMP.
7. cond_util.c: vrp_cmp_implies; lines 197-198. Same-constant, same-signedness only; p9/p10/p11 ran the rewrites and agreed with the hosts.
8. Lines 100, 120-131. Backward exit target gives scan_end below start, so nothing is scanned.

**Tried.**
- out/p2.c: goto into the loop body past the guard -> hit (known bug B).
- out/p3.c: compare before the guard in `for(;;)` (do-while shape), "same": the guard form `if (x>=10) break` is inverted by the front end, so the guard was not found (33 of 104 lines).
- out/p1.c: `signed char y = x` compared against the guard constant, "same" (SHL/SAR copy, no match).
- out/p4.c, p5.c: copy `y = x` on one path with y stale on the other, "same": the copy is `V <-- V [LOAD]`, not ASSIGN/STORE, so lines 161-193 never ran.
- out/p9.c, p10.c, p11.c: if/else-if chain, 64-bit counter, switch on the counter; the rewrites (lines 177-206) ran, "same".
- out/p12.c, p13.c: `*p` guard with a store through an alias between the compares, "same" (the guard CMP is on a temp from a load).
- out/p14.c, p15.c: counter redefined (x = 10, old = x++) between the compares, "same", refused at line 171.

**Open.**
- Only B was reproduced from the known report (A, C, D, E, F, G, H are in it and were not retried).
- The ASSIGN/STORE copy branch (lines 155-176) never ran in any program: a front-end shape that gives `V <-- V [ASSIGN]` into a VAR was not found; ASSIGN of temps (`old = x++`) was refused by line 171.
- The pass runs only when entry_store changed something (trigger, pipeline_table.c:237); every program needed a local array and an external call to cause that. Loops with a bound that is not an immediate never reach the guard code.
- Nothing was run for asm goto or SWITCH_TABLE back edges.
