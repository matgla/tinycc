# source/opt/flat/memory/stack_addr_cse.c

## `tcc_ir_opt_stack_addr_cse`

- hash: 0bde36dcda
- status: draft
- report: stack-addr-cse-ignores-control-flow.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Folds `V <- &stack[off]; V += c` into one ASSIGN with the combined offset (NOP the ADD), then removes later such pairs with the same offset by rewriting every src use of their vreg to the first pair's vreg.

**Needs.**
1. The ADD directly after the ASSIGN adds an integer constant to the same vreg, so merging offsets keeps the value (and the offset fits the stack operand).
2. The earlier pair's definition dominates the duplicate (is executed on every path to it).
3. The earlier result vreg is not redefined on any path between its def and any use that gets rewritten, including paths after the duplicate and loop back edges.
4. The later vreg has no other definition than the removed pair (all its uses are reached by that def alone); dests are not rewritten.
5. Dead pair removal is safe: nothing reads the NOPed ADD/ASSIGN's result other than the rewritten uses (operand kinds besides src1/src2, e.g. call args, are covered).

**Checked by.**
1. lines 62-67 (same vreg, src2 imm); offset-range of combined: NOTHING (not tried beyond sizes seen)
2. NOTHING
3. lines 135-151 check only index range between the two defs, not later or via back edge: NOTHING (insufficient)
4. NOTHING (only the pair at i+1 is a def of old_vr that is NOPed; other defs are ignored)
5. lines 173-192 rewrite src1/src2 of every instruction; other operand slots: not checked

**Tried.**
2. out/b3.c: HIT (else-arm reads then-arm vreg).
3. out/a2.c: HIT (reassignment after duplicate in a loop).
4. covered by the same programs; no separate program.
5. Only src1/src2 ops used; not tried calls with stack-address args.

**Open.**  Combined offset overflow of the imm field (condition 1); condition 5 with calls; a1.c "p redefined after j" variant (b2) gave "same", the redefinition there is not an ADD pair.
