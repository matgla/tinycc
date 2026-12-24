# source/opt/flat/fusion/assign_fuse.c

## `tcc_ir_opt_assign_fuse`

- hash: 253b873b75
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For `d <- T [ASSIGN]` where TEMP `T` has one def and one use and only NOPs separate them, it makes the producer write `d` directly, NOPs the ASSIGN, and returns the number of such rewrites.

**Needs.**
1. `T` is read nowhere but by this ASSIGN, counting every operand slot and address use.
2. `T` has exactly one def, and it is the instruction found.
3. The ASSIGN reads the value of `T`, not memory through it.
4. Control cannot reach the ASSIGN without running the producer (label, computed goto, asm goto, switch, setjmp).
5. Nothing between producer and ASSIGN reads or writes `d`, `T` or memory.
6. The producer's dest is a pure result: not an address it writes through, not also an input, not a fixed register.
7. The ASSIGN is a bit-for-bit copy: the width and class it reads from `T` match what the producer writes and what `d` holds.
8. Signedness and complex-ness of `d` match the producer's dest, where codegen takes either from the dest operand.
9. `d` is not written through (not an lvalue).
10. The producer's codegen can write every kind of `d` (VAR in memory, address-taken, PARAM, register pair).
11. The producer may write `d` while it still reads its operands, when one of them is `d` or memory overlapping `d`.

**Checked by.**
1. assign_fuse.c:52; du_chains.c: ir_opt_du_build_mode counts src1, src2, MAC accumulator and lvalue/STORE dest.
2. assign_fuse.c:52, 57-58.
3. assign_fuse.c:54.
4. assign_fuse.c:45, 68 (is_jump_target); otherwise only the single def of a TEMP (52). No explicit test for hidden entries.
5. assign_fuse.c:64-69.
6. assign_fuse.c:75-96 (a list of exclusions, not of allowed ops); du_chains.c treats an lvalue dest as a use.
7. assign_fuse.c:102 compares only `d`'s btype with the producer dest's btype. The btype of the ASSIGN's source operand: NOTHING.
8. NOTHING.
9. assign_fuse.c:104.
10. NOTHING.
11. NOTHING.

**Tried.**  All judged "same", so attacked and not guarded.
- 7: inlined and cast narrowing then widening (u64 from (unsigned) of mul/shift/and, int to long long, short/char/_Bool, double to float) (a.c, c.c).
- 8: signed/unsigned short and char reinterpretation, complex float/int/double arithmetic and __real__ (a.c, c.c, g.c).
- 10: address-taken `x = expr` for compare, select, indexed load, bit extract, mul/div/mod, 64-bit mul/shift/MAC, float and double ops (e.c, b.c).
- 11: `x = *q + b`, `x = *q * x`, global written from loads that may alias it, pointer-chasing and post-increment loops (b.c, d.c, f.c).
- 4: computed goto, label in a statement expression, setjmp/longjmp (b.c, d.c).

**Open.**
- The IR dump prints no operand types, so I did not confirm that any program produced an ASSIGN whose source btype, signedness or complex flag differs from the producer's dest. Conditions 7 and 8 are effectively untested.
- Line 105 (lvalue `d`) never ran. Line 68 (jump-target NOP) ran in none of the programs.
- d.c, f.c and g.c ran under half of the function's lines; they say little about the rewrite.
- I did not check whether every 4-operand op besides the MAC family is free of vreg uses, or whether any pass leaves is_jump_target stale.
- I did not read the codegen of the producers for conditions 10 and 11.
