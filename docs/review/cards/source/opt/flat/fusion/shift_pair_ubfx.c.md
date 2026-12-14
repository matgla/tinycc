# source/opt/flat/fusion/shift_pair_ubfx.c

## `tcc_ir_opt_shift_pair_to_ubfx`

- hash: 3d7967c814
- status: draft
- report: shift-pair-ubfx-addrtaken-source-written-between.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Rewrites a 32-bit `t = x << a; d = t >> b` (1 <= a <= b <= 31, SHR or SAR, t a single-use TEMP) into
`d = UBFX/SBFX x, lsb=b-a, width=32-b` at the right shift and NOPs the SHL.

**Needs.**
1. Both shifts are 32-bit with constant counts, 1 <= a <= b <= 31.
2. The SHL is the only definition of t that reaches the SHR.
3. t has no other reader.
4. No vreg definition of x between the two instructions.
5. No write to x through memory (call, pointer store, asm) between them, when x is address-taken.
6. x is not a memory access (lval, volatile).
7. No control-flow edge into or out of the range, hidden entries included.
8. The narrow btype of x, t or d does not change the 32 bits shifted.
9. Extending x's live range to the SHR is seen by register allocation.

**Checked by.**
1. 64-84 (INT64 dest), 66-70, 86-90
2. 78, 109-110, 124 (nearest linear def plus same block)
3. 93
4. 104-123 (115-117; ASM_OUTPUT has a dest)
5. NOTHING (bug, see report)
6. 97 (lval only)
7. 107-110, 124
8. NOTHING (only INT64 dest is refused, 64 and 84)
9. `regalloc.c: tcc_ir_backend_regalloc_pipeline` (the pass runs before `tcc_ir_ssa_regalloc`)

**Tried.**
- 8: `(short)`, `(unsigned short)`, `(signed char)` of a shift then shifted; short/char/64-bit sources (`out/w.c`): same.
- 6: `volatile` parameter rewritten between the shifts (`out/st2.c: g`): same.
- 4/7: statement expression in the shift count with if, loop, switch, computed goto (`out/s.c`, `out/u.c`): same.

**Open.**
- LOAD_POSTINC/STORE_POSTINC write their base without naming it as dest; line 117 would miss that. Whether such an
  op can exist before this pass and fall inside the range was not checked.
- setjmp/longjmp re-entry and asm goto between the shifts were not run.
- Locals are VAR vregs at this stage, so candidates are expression or inlined-argument TEMPs only.
