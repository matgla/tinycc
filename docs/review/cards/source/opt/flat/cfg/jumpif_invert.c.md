# source/opt/flat/cfg/jumpif_invert.c

## `tcc_ir_opt_jumpif_invert`

- hash: ca4554d0a9
- status: draft
- report: jumpif-invert-ignores-label-address.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Turns `JUMPIF c a; [NOP] JUMP b; [NOP] a:` into `JUMPIF !c b` (the JUMP becomes a NOP); returns the number of rewrites.

**Needs.**
1. The JUMPIF's target is the first non-NOP instruction after the JUMP (a), and the JUMP is the next non-NOP after the JUMPIF.
2. No other control edge lands on the JUMP or a NOP between the JUMPIF and it (JUMP/JUMPIF targets, switch tables, label addresses for `goto *p`, asm goto).
3. The condition has an exact inverse (integer and unsigned relations; floating compares must invert to a predicate that is true on NaN where the original is false).
4. With allow_backward=0 a backward JUMP is left alone (loop shape for rotation), only a performance matter.
5. The flags the JUMPIF reads stay the same for both successors (nothing between JUMPIF and a; the JUMP does not set flags).
6. The new JUMPIF has the JUMP's target, whatever its direction, and nothing else depended on the JUMP's own operands.

**Checked by.**
1. lines 29-46.
2. JUMP/JUMPIF targets and switch tables: lines 57-78. Label addresses (IJUMP) and asm goto: NOTHING.
3. integer: invert_condition (cond_util.c:206) returns -1 for others (line 53). Floating: no line in this function; the frontend picks the unsigned/AEABI spelling (cond_util.c, arm-thumb-fp.c:833 comment), not verified here.
4. line 48-50.
5. lines 33-46 (only NOPs between).
6. lines 80-83.

**Tried.**
- 2, label address (IJUMP) on the JUMP: HIT, c8.c, report jumpif-invert-ignores-label-address.md.
- 2, asm goto label on the JUMP: a1.c "missed" (pass never fired); open.
- 2, switch table entry on the JUMP (case label inside the if): a3.c same, the table scan ran (lines 70-75).
- 3, float/double compares in goto shapes (g1.c, s3.c f4): same, but soft float (AEABI) only; the pass never reached line 52 in g1.c, other passes invert first.
- 1, 5, 6, loops, continue/break, state machines, long long, unsigned char, nested gotos (s1, s2, s3, c2): same.

**Open.**  Floating compares with inline hardware compares (RP2350 DCP, VFP): the judge builds soft-float, so NaN
behaviour of the inversion there is untested (comments say the frontend records TOK_UGT/UGE so the inverse is exact).
asm goto never reached the pass in my program. Coverage of the function stayed weak: jump_thread and cross_jump invert most
shapes first, so lines 48-54 ran in few programs. A -O0 bug found on the way: a label that is address-taken and sits directly on
`goto` (`B: goto D;`, `&&B`) goes to the wrong place at -O0 (out/c4.c, c5.c, c7.c); not in this function, not in docs/bugs.
A related bug: out/c3.c at -O1+ loses the JUMP at an address-taken label B that is only reached by `goto *p`
(not caused by this function: still wrong with jt:invert and ssa:cfg_cleanup disabled).
