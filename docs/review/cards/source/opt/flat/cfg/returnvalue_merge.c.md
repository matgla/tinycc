# source/opt/flat/cfg/returnvalue_merge.c

## `tcc_ir_opt_returnvalue_merge`

- hash: 9158e1c11c
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites every RETURNVALUE of an integer-sized immediate whose value equals that of an earlier RETURNVALUE (first 32 distinct values) into a JUMP to the first one.

**Needs.**
1. The rewritten instruction is a plain integer constant, not a symbol address, not a load (symbol + offset 0 must not compare equal to a different symbol or to 0).
2. The two returns return the same value in the same width (same function return type, so btype need not be compared).
3. 64-bit and float constants are left alone (their materialisation is not one instruction).
4. The canonical RETURNVALUE still exists, at that index, and still returns when the JUMP lands (not removed or moved by the later DCE / NOP compaction).
5. The JUMP dest encodes the right target (an instruction index, valid at this point of the pipeline).
6. The canonical instruction is not predicated or part of an IT block / delay region that the jump would enter in the middle.

**Checked by.**
1. line 33 (is_imm and not lval) -- does not exclude symbols itself; e.c shows symbol returns are not merged, so irop_is_immediate evidently excludes them. No line of its own: attacked, not guarded.
2. NOTHING (line 45 compares value only); fine only through the single return type of a function.
3. lines 37-39.
4. NOTHING in this function (caller: regalloc.c line 1281 DCE runs after it).
5. line 54 (writes canonical as the dest imm; no check that it is the instruction index form later passes expect).
6. NOTHING.

**Tried.**
- 2,4,5,6: k2.c, l2.c, m.c (returns of -1/255, signed char, unsigned short, _Bool, switch, loops, 80 returns with 40 distinct values, dead returns before and after): same, 27 of 28 lines ran.
- 1: e.c, h.c, i.c, c.c (distinct and equal symbol returns, with side effects): same, merge did not fire for symbols (lines 53-57 never ran).
- b.c: constants in if chains, switch, loop: same.

**Open.**  Weak on 6 and 4 (no program found where the canonical is predicated or removed). Unrelated to this function: out/g.c, out/d.c (`return &g1; return &g2; return &g2;` called from main) is judged "hit" with empty output at -O1/-O2/-Os, and out/j.c is "o0" (tcc -O0 gives 0 for `b==&g2`); the f2 code is the same shape as the passing h.c, merge does not fire, so it is some other pass (FDPIC GOT load of the same global twice). Not investigated further; no report written.
