# source/opt/flat/fusion/shl32_or_chain.c

## `tcc_ir_opt_shl32_or_chain`

- hash: 025c85a88e
- status: draft
- report: shl32-or-chain-load-moved-past-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** For a 64-bit `SHL #32` or `AND #0xFFFFFFFF` of a single-use `OR` that has a `SHL #32` operand, it makes the consumer read the other OR operand and NOPs the OR and the inner SHL.

**Needs.**
1. The consumer's result depends only on the low 32 bits of its source.
2. The dropped OR operand has zero low 32 bits (a 64-bit shift by 32).
3. The OR and inner SHL results have no other reader and no other definition.
4. The kept operand has the same value at the consumer as at the OR (memory, VAR, PARAM).
5. Moving or deleting the operands loses or reorders no volatile access.
6. The kept operand's width and signedness give the same low 32 bits when the consumer reads it directly.
7. `du` stays valid for later iterations after a rewrite.

**Checked by.**
1. 48, 50, 61
2. 104, 106, 108
3. 65, 69, 94, 98 (TEMPs only)
4. NOTHING (broken, see report)
5. NOTHING (inner SHL's volatile load deleted, see report)
6. NOTHING
7. NOTHING (by reading: the kept operand's use moves from the OR to the consumer, so its count is unchanged)

**Tried.**
- 4: store between OR and consumer through an inlined callee: hit (`out/shl.c`, `out/c.c`).
- 4: PARAM reassigned after the OR with the result held in a named variable (`out/a.c`): same, but the rewrite did not run (the OR defines a VAR).
- 5: `out/v.c`, disassembly with the pass on and off: the loads in `v1`, `v2` disappear.
- 6: signed/unsigned int, `signed char` and `short` loads, constant kept operand, mask `-1` (`out/b.c`): same.
- 7: nested `SHL 32` / `OR` chain (`out/b.c: w7`): same.

**Open.** A VAR or PARAM kept operand redefined between the OR and the consumer was not made to reach the rewrite. `ir_opt_du_build_mode` was not read, so whether it counts every kind of use is assumed. All 104 lines of the function were reviewed.
