# source/opt/flat/memory/store_inplace_arith.c

## `tcc_ir_opt_store_inplace_arith`

- hash: 0ecebdacab
- status: draft
- report: inplace-arith-ignores-mla-accum.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Rewrites `T <- a OP b; V <- T [STORE]` (OP is add, sub, logic or shift; V a 32-bit VAR or PARAM) into `V <- a OP b` and NOPs the STORE.

**Needs.**
1. No instruction other than the STORE reads T, in any operand slot.
2. Every path that reaches the STORE runs the OP at i (the STORE is not a jump target, also not through the skipped NOPs).
3. No instruction between the OP and the STORE does anything (reads or writes V, leaves the block).
4. V's value is only observed through its vreg: its address is not taken (pointer, call, asm, nested function).
5. T and V have the same 32-bit width, and the STORE neither narrows nor converts.
6. The STORE writes V itself, not memory through V, and reads T itself, not memory through T.
7. OP has no other effect that depends on its dest (flags, second result).

**Checked by.**
1. Lines 86-105 for dest, src1 and src2 only. The MAC accumulator: NOTHING (miscompile, see report).
2. NOTHING. Line 59 calls `ir_xform_same_block`, which leaves IR_HZ_JOIN and IR_HZ_JOIN_END out of its mask (`xform.c:27`, legacy gap).
3. Lines 55-56 (only NOPs are skipped).
4. Line 80. Nested-function capture was not tested.
5. Lines 81, 109-112.
6. Lines 52, 67, 72.
7. Lines 34-45 (op list).

**Tried.**
- 1: `(p = a << 3) + x * y` hit; `x*y + (p = a+7)` alone same (T is src2 of an ADD); 16x16 product `(p = a-5) + (short)x*(short)y` same, rewrite not reached.
- 2: ternaries into a parameter (nested, `?:`, goto inside an arm, calls in arms, `+0`/`|0` arms, loop), switch, statement expressions: all same. In the dumps read, the instruction falling into the joined STORE was an ASSIGN copy, not an OP. Attacked, not guarded.
- 4: `&p` taken, then `p = c + 3`: same.
- 5: signed char, unsigned short and long long parameters: same.

**Open.**
- Condition 2 has no guard. It breaks if any earlier pass leaves `T <- x OP y` as the fall-through into a STORE that another definition of T jumps to.
- Line 78 (V of another vreg type) never ran.
- The UMAAL accumulator was not tried; FMA accumulators are floating and probably cannot meet line 112.
