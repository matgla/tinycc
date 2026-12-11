# source/opt/ssa/cfg/or_bool_diamond.c

## `ssa_opt_or_bool_diamond`

- hash: 0d6048ca56
- status: draft
- report: or-bool-diamond-slot-read-through-pointer.md, or-bool-diamond-or-reads-slot-wider-than-stores.md, or-bool-diamond-label-address-entry.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.** It rewrites the flat shape `JUMPIF→STORE slot,#0 … STORE slot,#1; JUMP; OR acc,slot` (an `acc |= (cond ? 1 : 0)` whose bool was materialised in a no-vreg stack slot) into a per-arm `acc = acc | #1` / `acc = acc`, NOPs the merge OR, and returns the number of folds.

**Needs.** Every condition that must hold for the result to be right, one per line, numbered.

1. One operand of the merge OR is a memory slot (STACKOFF, no vreg); the other is the accumulator.
2. The instruction in front of the merge OR is a STORE of an immediate into that same slot.
3. Exactly one JUMP targets the merge OR, and the instruction in front of that JUMP is a STORE of an immediate into the same slot.
4. The two immediates are 1 (true arm) and 0 (false arm).
5. A JUMPIF that lies before the true-arm STORE targets the false-arm STORE, so the two stores are the two arms of one diamond.
6. No other jump and no switch-table entry targets the false-arm STORE or the merge OR.
7. No instruction but the two STOREs and the merge OR references the slot.
8. The true-arm STORE lies after that JUMPIF.
9. The merge OR is reached only from the JUMP in front of it and by falling through from the false-arm STORE.
10. The JUMP in front of the merge OR is reached only by falling through from the true-arm STORE.
11. The merge OR reads the slot with the width the two STOREs write it.
12. The slot's bytes are read by nothing else: not through a pointer, not by a call that gets the object's address, not by a block copy of the object.
13. The two STOREs are not accesses whose removal is observable (volatile).
14. The immediate 1 of the new true-arm OR has the type and width of the accumulator's destination.
15. The operand pool has room for the three operands of the new OR.
16. `ASSIGN dst = src` means what `dst = src | 0` meant.
17. Nothing reads or writes the accumulator or the destination between the arms and the merge OR.
18. The OR the pass writes into the true arm is not matched again as a diamond of its own.

**Checked by.** For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or NOTHING.

1. 39-47.
2. 50-60 (`stackoff_same_slot` compares offset and local/llocal flags only).
3. 62-96.
4. 98-100.
5. 102-117.
6. 119-145 (JUMP/JUMPIF and switch tables).
7. 147-166.
8. 168-170.
9. 62-86 and 119-145 for JUMP, JUMPIF and switch-table edges; NOTHING for a label that only `goto *p` or `asm goto` reaches.
10. NOTHING.
11. NOTHING.
12. NOTHING — 149-163 compares the offset of direct STACKOFF operands only.
13. NOTHING.
14. 178-179 (`irop_make_imm32(-1, 1, acc_btype)`).
15. 182-187.
16. 191-194; the pass does not compare the two opcodes' conversion.
17. By layout: 50 and 88 make the two arms single instructions and leave only the JUMP between them and the merge OR.
18. NOTHING.

**Tried.** For each NOTHING without a report: what was run and did not break it.

9. `out/y2.c` (`goto *tab[1]` lands on the merge OR) is a hit: hosts and tcc -O0 print `8\n7\n`, tcc -O1/-O2/-Os print `7\n7\n`. Report `or-bool-diamond-label-address-entry.md`.
10. `out/y8.c` (`goto *tab[1]` lands on the JUMP) and `out/y5b.c` (`asm goto` lands on the JUMP) are hits, both `8\n7\n` against `7\n7\n`. Report `or-bool-diamond-label-address-entry.md`. Plain `goto` (`out/y18.c`), a switch (`out/y19.c`) and a back edge (`out/y20.c`) into that JUMP do not fire: `ssa:cfg_cleanup` threads them into jumps to the merge OR, which 62-86 rejects; no plain-C program found.
11. `out/y3.c` is a hit: the OR reads `u.i` (4 bytes) where the two STOREs write `u.b[0]` (1 byte); hosts and tcc -O0 print `257\n256\n`, tcc -O1/-O2/-Os print `1\n0\n`. Report `or-bool-diamond-or-reads-slot-wider-than-stores.md`.
12. `out/y1.c` (a `noinline` callee reads `p[1]` after the OR) and `out/y16.c` (a `memcpy` of the array after the OR) are hits: `2\n0\n` against `1\n0\n` and against uninitialised stack. Report `or-bool-diamond-slot-read-through-pointer.md`. A direct read at an overlapping offset (`out/y4.c`, `out/y7.c`, `out/y17.c`) does not fire: a union access becomes `STORE_INDEXED` or a LOAD into a temp, so the OR's slot operand is not a no-vreg STACKOFF; no program found.
13. `out/y6.c` (volatile array) fires and is `same`: the number of volatile writes is not in the output.
18. No program found.

Conditions that held in every program: `out/x1.c` (`same`, the whole rewrite ran), `out/y10.c` (`same`, the slot is the OR's first operand, 44-47), `out/y11.c` (`same`, the accumulator is a PARAM), `out/y12.c` (`same`, 64-bit slot and accumulator, so 178-179 is right for `INT64`), `out/y15.c` (the immediates are 2 and 3, 98-100 holds).

Programs that did not fire, each for the line that rejects it: `out/y13.c` (two JUMPs target the merge OR, 62-86), `out/y15.c` (the immediates are 2 and 3, 98-100), `out/y14.c` (a NOP sits between the false-arm STORE and the OR, 50-55), `out/y9.c` (a 64-bit accumulator with a 32-bit slot does not form the shape), `out/w1.c`, `out/w2.c`, `out/w3.c`, `out/x2.c`, `out/p01.c` and `out/v1.c`-`out/v5.c` (no shape).

**Open.** What was not looked at or is not clear; or nothing.

- The accumulator as a vreg-carrying STACKOFF VAR (the case 176-177 names): no program; every program had a vreg or a PARAM.
- An entry into the false-arm STORE through `goto *p` or `asm goto`: not run. By reading, `ASSIGN dst = src` equals `dst = src | 0` there, so it is harmless unless 12 fails.
- The slot read through an inline asm memory operand, or by a nested function that shares the object: not run.
- 18: not run.
- The judge's coverage figures come from a compiler built without `-fno-pic -mno-sb-relative-got` (`scripts/review_pipeline.py:275`), so its list of lines that did not run is not the list for the judged build: for `x1`, `y6`, `y10`, `y11`, `y12` it reports 91 of 126 lines and lines 55-59 and 91-95 as not run, while the IR of all five shows the pass rewriting both STOREs and the merge OR.
- The IR I read comes from `~/.cache/tinycc-review/m4c/dump`, which also omits those two flags; the hits themselves were judged with the judge's flags.
