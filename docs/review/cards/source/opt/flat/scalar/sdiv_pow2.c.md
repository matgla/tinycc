# source/opt/flat/scalar/sdiv_pow2.c

## `tcc_ir_opt_sdiv_pow2`

- hash: fb98eaae83
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Rewrites each signed `DIV` / `IMOD` of a plain register value by an immediate +-2^n (n = 1..30; 64-bit up to 62) into a shift/add sequence in place: `sign = x >> 31; bias = sign >>u (32-n); sum = x + bias; q = sum >> n` (negated for a negative divisor), or `x - (sum & -2^n)` for the remainder. Returns the number of divides lowered.

**Needs.**
1. The op is a signed division or remainder of one width: DIV or IMOD, dest and src1 both 32-bit or both 64-bit, neither flagged unsigned (an unsigned flag would make `>> 31` a test of a value without a sign).
2. The dividend is a plain vreg that can be read three times with one value: no lval (no deref, no volatile), not a stack slot, not an `llocal`, and the instruction has no barrel shift attached.
3. The divisor is an immediate, not an lval, equal to +-2^n with 1 <= n <= 30 (<= 62 for 64-bit). The type minimum and +-1 stay a divide. The immediate is read at the width of the division (sign-extended 32-bit word, `(int32_t)` cut for 32-bit).
4. The arithmetic is exact for every x including INT_MIN: bias is 2^n-1 for negative x and 0 otherwise, `x + bias` cannot overflow, shift counts are valid (n==1: `>>u 31`; n >= 2: `>> 31`, `>>u 32-n`, `>> n`), the mask is -2^n, a negative divisor negates the quotient and leaves the remainder alone.
5. Between the first and the last instruction of the sequence nothing writes x: the new instructions define only fresh temps, and `dest` (which may be the same vreg as x) is written by the last instruction only.
6. The temps are fresh vregs of the right width and type (pair type for 64-bit), and operands carry the dest's btype.
7. Control flow: a branch, switch-table entry, `&&label` or `asm goto` label that landed on the DIV lands on the first instruction of the sequence; one that landed on the next instruction lands after the sequence; frame-scope ends move too.
8. The inserted instructions get fresh `orig_index` (side tables keyed by it: barrel shifts, dead halves, bfi, fma), and the surviving slot keeps its own, which has no annotation.
9. If an insert fails half way, the IR is not left with a half-built sequence (the DIV slot is already an `SAR` into a temp, `dest` unwritten).
10. Every other table keyed by instruction index (lifetime-check tables, inline ranges, call/return side tables) follows the insertion.

**Checked by.**
1. sdiv_pow2.c lines 74-75 (op), 83-86 (widths), 89-90 (unsigned flags).
2. Line 94 (vreg, not lval / local / llocal), line 96 (`tcc_ir_barrel_shift_at`).
3. Lines 98-114: `irop_is_immediate`, `is_lval`, `(int32_t)` cut (104-105), INT_MIN skip (107), `mag < 2` (110), `is_power_of_2` and the n range (112-114). `irop_get_imm64_ex` returns the IMM32 word sign-extended, with no btype dependence (tccir_operand.c:1849). Line 114's bound `n > bits-2` cannot fire for 32-bit (2^31 is not a positive int).
4. Lines 150-168 (n==1 vs n>=2 shift counts), 170 (ADD), 177-183 (mask, SUB), 187-190 (SAR, negate). Worked through by hand and by the e1.c sweep: all n = 1..30, both signs, div and mod, 620 inputs each including 2^k+-1, INT_MAX, INT_MIN.
5. Lines 149-191: the DIV slot is rewritten first, every later op is appended after it, `dest` appears only in the last op (155 uses `bias` / `sign`, 139 `res`, 182/187/189).
6. Lines 121-139 (`tcc_ir_vreg_alloc_temp`, `irop_make_vreg(t, btype)`); the 64-bit `tcc_ir_set_llong_type` calls at 127-135 are never reached (see Open).
7. Line 149 and 166-189 (rewrite in place, `++at`), and loop_ir_mutate.c: insert_instr_at (JUMP/JUMPIF targets >= pos, `switch_tables`, `tcc_ir_frame_scope_insert` -> `label_pos`, frame scopes).
8. loop_ir_mutate.c: insert_instr_at (`tcc_ir_fresh_orig_index`); sdiv_pow2.c line 96.
9. NOTHING. Lines 167, 171, 181, 183, 188, 190 `continue` after the slot was already rewritten. In practice insert_instr_at returns -1 only if `tcc_ir_pool_ensure` cannot grow the pool, and `tcc_ir_pool_capacity_for` calls `tcc_error` first, so the branch looks dead.
10. NOTHING. insert_instr_at updates jumps, switch tables, labels and frame scopes only.

**Tried.**
- 9: not tried; no program can reach it (the branch looks dead, see above).
- 10: label-on-DIV and label-after-DIV with `goto *t[k]` (g1.c k1-k3), `asm goto` into the DIV and after it, also inside a loop (g1.c k4-k6): same. The remaining tables (`lt_*`, `lt_inl`) are diagnostics (lifetime check, regaccess); not read in full.
- 1/2/3 broad sweeps, all `same`: a1.c (14 divisors, 31 values), e1.c (n = 1..30, both signs, 620 values, div and mod, as function pointers), a3.c / b1.c (dest and dividend as short / signed char / unsigned, casts of the result to narrow types, bitfields, stores through pointers, struct fields, `x = x / 4`, `x /= 8`), c1.c (variable divisors, x/1, x/-1, INT_MIN divisor, volatile and global and address-taken dividends, stack-passed 5th..7th params), c2.c (loads from arrays and structs, loops, comparisons of x/4), d1.c (divisors from `unsigned char` 128, `signed char` -128, `unsigned short` 32768, enum, bitfield, inlined `dv(x,d)` with constant d), f1.c (division as call argument, nested calls, struct return, ternary / select, switch on x/4 and x%4, loops, chained x/2/2/2/2), h1.c (dividends that come from unsigned values through casts, bitfields, copies), v1.c (GCC vectors `/ 4`).
- a4.c: division as the first instruction of an `else` arm, loop head, switch case, `goto` target, computed-goto target: same.

**Open.**
- **Weak for 64-bit:** the `w64` path (lines 83-86, 107, 127-135, 177-179) never ran. At -O1/-O2 the frontend lowers a 64-bit divide by a constant itself (`try_emit_const_sdiv64_pow2`, frontend/gen/value/longlong.c:625), and at -Os / for a variable divisor it emits a `__divdi3` call, so no 64-bit DIV/IMOD reaches the pass (a2.c: "missed"; dump of t6.c at -O1, -O2, -Os has no DIV). The frontend copy (not part of this card) printed the right values in a2.c for n = 1, 2, 31, 32, 33, 62 and negative divisors.
- Lines 90 (unsigned flag), 97 (barrel shift present), 126 (temp allocation failure) and 114 (n out of range, 32-bit) never ran. I could not make a DIV with an unsigned-flagged operand: the frontend retypes the value on a cast.
- Line 94 asks `irop_has_vreg(src1)`, which is also true for an immediate that carries a vreg number: such a dividend would pass and give `SAR #imm, #31`. Every pass I found folds a DIV of two immediates earlier (checked with a plain constant dividend only), so I did not reach it; the comment at line 38 of the file ("a constant dividend is left alone") is a claim only.
- The sequence's later life (barrel-shift fusion of the `>>u` into the ADD, `AND` with an encoded mask, `select` / IT blocks, register allocation) is covered only by output comparison on QEMU for the programs above, not read.
- No new bug and no known bug from docs/bugs/README.md was met.
