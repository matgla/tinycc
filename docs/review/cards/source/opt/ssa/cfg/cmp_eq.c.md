# source/opt/ssa/cfg/cmp_eq.c

## `try_fold_cmp`

- hash: 617a1f4cdd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: rewrites

**Says.**  When a dominating equality fact decides a `CMP; JUMPIF ==/!=`, it NOPs the CMP, turns the JUMPIF into JUMP or NOP, drops the dead edge's phi operands and the CMP's TEMP uses.

**Needs.**
1. cmp_idx is the CMP whose flags jmp_idx reads, with no entry between them.
2. No other instruction (on either edge) reads that CMP's flags.
3. The condition is EQ or NE.
4. The fact holds on every way into this block, including hidden entries.
5. The operands have the same value here as where the fact was made (SSA TEMP, or a PARAM nothing writes).
6. The fact and the query compare the same width.
7. Distinct constants imply inequality only at full width.
8. In the taken case, the removed fall-through edge is not also the jump edge.
9. In the not-taken case, the removed jump edge is not also the fall-through edge.
10. The phi edge dropped is the edge that really dies (right pred and successor blocks, also with NOPed blocks between).
11. Use lists lose exactly the CMP's uses.

**Checked by.**
1. cmp_eq.c:253 for the opcodes; `cmp_eq.c: cmp_eq_visit` (same block, only NOPs between).
2. NOTHING. `ra:redundant_cmp`, which shares flags, runs later (regalloc.c:1429); I did not audit every earlier producer.
3. cmp_eq.c:261.
4. `cmp_eq.c: cmp_eq_enter` (one CFG pred that is the idom, not the entry block). This relies on the CFG listing hidden entries.
5. cmp_eq.c:143-149 and `ce_params_scan` (writes, addrtaken, asm).
6. cmp_eq.c:75 (btype) and 84/88/172 for constants. NOTHING for vreg-vreg facts: they record and compare no btype.
7. cmp_eq.c:81.
8. cmp_eq.c:287.
9. NOTHING. Line 303 has no `target_block != ft_block` test like line 287. It relies on earlier passes having removed any jump to the next instruction before the CFG was built.
10. cmp_eq.c:285-288, 302-303. Line 286 uses the first non-NOP block, which may not be the immediate successor; leaving that operand looks harmless, since the skipped block is dead after the JUMP.
11. cmp_eq.c:308-313.

**Tried.**  All judged "same" unless noted.
- 2: c.c (if/else-if chains on one operand pair, switch after `x!=3`, 64-bit `==` then `<`).
- 6: d.c (signed/unsigned char and int compares) was "missed"; k.c (64-bit, narrow, float) was "same", but I did not check that a narrow vreg-vreg CMP ever reached the function.
- 9: a.c, b.c (empty `if`, goto to the next label) never reached the rewrite; the IR of a.c shows the jump gone before SSA.
- 9: e1-e8.c (bodies that vanish), IR dumps only: no jump to the next instruction at ssa:switch_fold; either a body remained or the branch was gone.
- 9: g1-g4.c (self-assign, dead temp, `v+=n-n` bodies before a loop phi) ran the not-taken path, no difference.
- 4 (hidden-entry): i.c (computed goto into a folded `if`, case label inside an `if`, loop-carried parameter).
- 10, 11: j.c (TEMP operands, phis on both edges).

**Open.**
- Line 280 (NOPs between the JUMPIF and its fall-through) never ran in any judged program.
- 9 is unguarded; I found no C program that leaves a jump-to-next for SSA. A one-line test as at line 287 would close it. I did not try disabling flat passes to force the shape.
- Not tried: `asm goto` entries, setjmp, a nested function writing a PARAM (condition 5).
