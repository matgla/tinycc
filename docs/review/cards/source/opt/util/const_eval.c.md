# source/opt/util/const_eval.c

## `ir_opt_eval_const_u64`

- hash: 190aaf61ca
- status: draft
- report: eval-const-u64-address-taken-after-use.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Tries to evaluate an operand to a constant 64-bit value by following single-def vreg chains (ASSIGN/LOAD/ALU/ZEXT/bswap/clz/rbit) back to immediates; returns 0 if not provable.

**Needs.**
1. Result is the value the operand holds at `use_idx` on every execution (nothing writes the vreg other than the one traced def).
2. Vreg is not modified through a pointer (address not taken, or not before use on any path including back edges).
3. Volatile variables are never traced.
4. Vreg has exactly one def, and it is the one found; the def reaches use_idx.
5. LOAD/ASSIGN sources are values, not lvalue derefs (is_lval operands are not read as their pointer).
6. Per-op width semantics: 32-bit results only matter in their low 32 bits (callers use the value as size_t/char/64-bit-after-ZEXT).
7. Shift counts / ROR / CLZ0 edge cases match the target (counts masked, ROR 0).
8. Narrowing ASSIGN (to int8/int16/int32 dest) truncates, or callers tolerate a wider value.
9. Recursion terminates (depth <= 12).

**Checked by.**
1. 125-126 (single def) plus 2 and 4; weakly: sources are recursively single-def.
2. 121, but only for LEA in [0, use_idx): NOT guarded across back edges (bug).
3. 118.
4. 125, 128-131 (def must lie before use_idx).
5. NOTHING for vreg operands with is_lval (line 107 rejects only lval immediates); LOAD recurses on src1 as a value. Not constructible without an absolute constant address.
6. Callers: const_string_calls.c:88 (n==1), str_strcmp.c:44 (n==0), str_memchr/str_strchr (low byte, n bound), const_string_eval.c:420 (n bound, (uint8_t)fill), value_tracking.c:285 (64-bit lcmp operands, ZEXT masks at 218). Eval keeps >=32-bit junk only above real bits.
7. Shift count `v1 << v2` / `>> v2` for 64-bit not bounded (host UB for v2>=64, C-invalid at source) ; ROR masks 197; CLZ 244.
8. NOTHING in the function (ASSIGN returns the untruncated 64-bit source value); safe in practice because eval >= real value and callers only test ==0, ==1 or upper bounds.
9. 104.

**Tried.**
- 5 (lval deref of constant vreg): not tried, needs a constant absolute address; same family as docs/bugs deref-indexed-takes-dereferenced-constant-for-offset.md (not this function).
- 6: 32-bit wrap n = 0xFFFFFFFF+2 for memcmp/memchr/strncmp, sub/mul/shl/bswap/clz chains, 64-bit lcmp from truncated/zero-extended chains: same (a1, a2, b1, b2; most never reached the arithmetic cases because const_prop_tmp/const_var_prop fold first; with TCC_DISABLE_PASS=const_prop_tmp,const_var_prop the chain was evaluated correctly in a small probe c1.c).
- 8: narrow truncation (uchar/ushort n, fill 0x141, needle 0x16C): same.
- 7: not reachable by valid programs.
- strchr(s, 0x16C) at -O0: tcc -O0 itself differs (a3.c s4), not this function.

**Open.**  Arithmetic cases (lines 154-266) were barely reached by judged programs (the earlier const passes fold first); only ASSIGN path hit. Whether LOAD with an lvalue vreg operand (cond 5) is reachable was not settled. Another code path may share the address-taken-between pattern (grep other callers of ir_opt_vreg_address_taken_between).

## `ir_opt_const_binop`

- hash: 76adb2c6ad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Folds one integer binary IR op on two constants into `*out` at 32 or 64 bits, returning 0 when it refuses (unknown op, shift count out of range, division by zero or overflow).

**Needs.**
1. `is_64` is the width the operation really runs at (the value operand, not the shift count or a narrowed destination).
2. At 32 bits, only the low 32 bits of v1 and v2 influence the result.
3. A caller keeps only the low `width` bits of `*out` (extension of 32-bit results is not normalised here), and stores UMULL/SMULL as 64-bit.
4. A shift count outside [0, width) is not folded.
5. Division by zero and signed MIN / -1 are not evaluated on the host, judged on the values actually divided (the 32-bit truncations).
6. SHR is logical and SAR arithmetic at the operation width.
7. ROR and UBFX are 32-bit ops; UBFX's src2 encoding matches codegen (width 1..31).
8. Neither operand carries an unapplied modifier (barrel-shift annotation, lval, symbol).

**Checked by.**
1. NOTHING here. const_prop_tmp.c: cpt_try_fold_binop uses src1; sccp.c:1445 and known_bits.c: kb_const_compute use dest; value_tracking.c: vt_handle_arithmetic uses src1 when src2 is an immediate, but src2 (the count, for a shift) in the VAR-src2 path.
2. Lines 36, 38, 46, 47, 63, 65, 72, 74 cast to 32 bits; ADD/SUB/MUL/bitwise rely on 3. For the divisor, line 69 (and line 60's zero test) look at all 64 bits: NOTHING for a v2 that is not a sign- or zero-extension of 32 bits.
3. const_prop_tmp.c:330-349, sccp.c:1296, known_bits.c: kb_const_compute mask. value_tracking.c skips the truncation for SHR/SAR, so SHR by 0 keeps a zero-extended value with an INT32 btype.
4. Line 31.
5. Lines 60 and 69 for properly extended inputs. NOTHING for v2 = 0xFFFFFFFF zero-extended at 32 bits (line 60 compares `v2 == -1`, line 65 divides by `(int32_t)v2`).
6. Lines 36, 38.
7. Lines 42, 51 (51 ran in l.c; 42 not exercised); no `is_64` test: NOTHING.
8. const_prop_tmp.c: cpt_try_fold_binop (barrel shift), sccp.c:1475 (lval/local). Other callers not read for this.

**Tried.**
- 1: 64-bit shifts with int VAR counts and 32-bit shifts with long long counts (a.c, d.c, m.c): same; the a.c IR shows the count in a temporary.
- 1: `(unsigned)(u64 >> n)` narrowing (d.c f1-f3): same.
- 2/3: SHR by 0 of 0x80000000 / 0xffffffff, then signed compare, widen, divide, modulo, convert to double (b.c, e.c): same.
- 5: INT_MIN / b and INT_MIN % b in a dead branch with b = (int)(0xffffffffu >> 0) (h.c, i.c): same; line 61 refused it.
- 2/3: char and short operands (l.c); signed/unsigned divide, modulo and multiply (c.c, g.c, e.c): same.
- 7: rotate and bitfield idioms with constants, direct, through phi and through static helpers (c.c, j.c, k.c): lines 40-44 (ROR) never ran. The judge re-run (2026-12-07) shows l.c (narrow char/short arithmetic) ran the UBFX fold, lines 48-51 and 53-54: same; line 46 (UMULL) ran in several programs.

**Open.**  Weak for ROR (lines 40-44 never ran) and SMULL (line 47 never ran); UBFX ran only in l.c, with an in-range width (line 52 never ran). Whether value_tracking's VAR-src2 path can see a shift whose count is a VAR of different width from the value was not established. ssa tmp_block_const reaches this through sccp_eval_binary at 32 bits and was only read at the call.

## `is_power_of_2`

- hash: 3b6865d516
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns log2(n) when n is a positive power of two, else -1 (deciding: sdiv_pow2 relies on it).

**Needs.**  1. n > 0 (INT64_MIN and negatives give no shift)
2. n has exactly one bit set
3. the returned shift equals the bit index

**Checked by.**  1. const_eval.c:85. 2. const_eval.c:87 (n-1 cannot overflow after line 85). 3. loop 90-94.

**Tried.**  Nothing is NOTHING. Judged sdiv by +-2, 2^29, 2^30 over INT_MIN..INT_MAX (out/b.c): same. Caller sdiv_pow2.c:112 passes a magnitude through an int parameter (mag<2 filtered first); a divisor of 2^32+ would truncate to int, but divisors there are 32-bit ops, not examined further.

**Open.**  Narrowing of int64 mag to int at sdiv_pow2.c:112 for 64-bit divides; the caller's, not this function's.

## `ir_opt_get_constant_string_from_symref`

- hash: 404734bebc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a pointer to the bytes of a read-only, defined, non-tentative symbol at its addend if a NUL occurs inside the symbol's size, else NULL (deciding: callers fold strlen/strcmp on it).

**Needs.**  1. operand is the address (not a load) of a symref
2. the symbol is defined here and its definition is the final one (not weak/overridable, not tentative)
3. the section is read-only and its bytes are final (no relocations pending over them)
4. addend within symbol size, bytes within section data
5. a NUL exists inside the remaining size

**Checked by.**  1. 351-352, 357-358. 2. 361-368 for tentative and undefined; weak is NOTHING. 3. 373-374 (SHF_WRITE); relocation-covered bytes NOTHING. 4. 355, 375, 379. 5. 384-386.

**Tried.**  Weak: a `weak const char s[]` defined in this TU can be overridden at link time, and the code never tests STB_WEAK; the judge links one file, so no differing program can show it (not run). Relocated bytes (const pointer tables read as chars) give a value the hosts do not agree on, so no valid program. Ran out/a.c (offsets, embedded NUL, oversized array, alias, struct members, strcmp/strncmp): same, 22 of 32 lines.

**Open.**  Weak override and pointer-table bytes are untested for lack of a witness; alias to a non-const symbol in a section flagged read-only not examined.

## `ir_softfp_cmp3`

- hash: 03f4907d38
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns (a>b)-(a<b) of two float or double bit patterns and sets *is_nan if either is NaN (trivial apart from the NaN flag callers must honour).

**Needs.**  1. is_double selects the width the bits really have
2. callers treat is_nan as unordered, since the result 0 is then wrong

**Checked by.**  1. callers const_prop_tmp.c:452 and value_tracking.c:431 pass the call's own width. 2. const_prop_tmp.c:455 (nan_compare_branch_result) and value_tracking.c:433-434 (skip).

**Tried.**  Judged 0.0 vs -0.0, ordered floats, NaN compares (out/b.c): same, 8 of 8 lines.

**Open.**  nothing

## `ir_opt_eval_const_string`

- hash: 5557944124
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 and a host pointer into the object's section data when the operand is the address of a read-only, NUL-terminated symbol, or a single-def vreg ASSIGNed from one or ADDed with a constant offset; otherwise 0.

**Needs.**
1. The operand is an address value, not a load (lval) of memory.
2. The symbol is defined (not undef, tentative, common) and its bytes are final (rodata, not SHF_WRITE).
3. A NUL lies inside the symbol, from the offset on, so the host `strlen`/`memchr` on the pointer stays in bounds.
4. The vreg holds the same value at the use as at its def: not volatile, address not taken, one def.
5. The def reaches the use: it precedes the use and every path to the use goes through it.
6. The ADD addend is a true constant, evaluated with the right sign and width; the resulting pointer stays inside the object.
7. The symbol cannot be replaced at link time (weak) or changed by other means.
8. The def's op really is ASSIGN/ADD of those operands (no barrel shift on it).
9. Recursion terminates (depth).

**Checked by.**
1. 283 (is_lval), 351.
2. 357-368 (LVAL flag, tentative, SHN_UNDEF, section index), 373-374 (SHF_WRITE).
3. 375 (addend < size), 379 (offset < data_offset), 383-386 (memchr in the remaining size). NB: the memchr window is not checked against data_offset (only the start is, 379).
4. 298 (volatile), 301 (LEA between 0 and use_idx only; the LEA-after-use-in-loop case is the one in eval-const-u64-address-taken-after-use.md, and the address-taken pointer lives on the stack, not in a vreg, in what I tried), 304 (single def).
5. 307-309 (tcc_ir_find_defining_instruction returns only def < use; a param assigned in an `if` is a STORE op, which falls to `default`, 335).
6. NOTHING for the sign/width of addend on this path beyond ir_opt_eval_const_u64; what ran gave the right pointer. Nothing bounds the pointer to the object after `*out += addend` (324, 330): out of range is UB in the source.
7. NOTHING (a weak definition is taken as the final value).
8. 312 (barrel shift), 314-337 (only ASSIGN and ADD).
9. 277 (depth > 16).

**Tried.**
- 6: out/c1.c (negative addend via int, signed char, short, long long, `e - k`, loop-built pointer): same, ADD path ran (321-327, 332-333).
- 6: out/b3.c, a3.c (negative offsets, `u+3` after an embedded NUL, `t[16]="ab"` with `strlen(t+1)`, `t+2`): same, but the offsets fold into the symref addend before this function sees them, so the ADD path hardly ran.
- 5: out/a1.c, b1.c (param conditionally reassigned from a string, `if`/`while`, strlen/strcmp/strstr): same; the def is a STORE op, so line 335 stops it. Not a guard on purpose.
- 3: out/b2.c (`w[8]={'a','b'}`, `z[8]` zero-initialised, `s+6`): same.
- 2: out/d1.c (non-const `char a[]` in custom sections `.foo`, `.foo.bar`, `.rodata.mine`, written through a noinline call): missed, lines 298-318 not reached, so the SHF_WRITE check (373) was not shown to be needed or not.
- 4: out/a2.c (pointer in a loop, `&p` passed after the use): missed, the variable is on the stack: the operand is a load (lval) and the function returns at 284 (verifier: 284 ran, 286-295 did not).

**Open.**
- Condition 7 (weak symbols) was not tried: it needs a second translation unit that overrides the symbol.
- Condition 3: the memchr at 384 may read past `sec->data_offset` when the symbol's size runs past the written bytes; not shown to happen.
- The loop-carried address-taken case (301 range 0..use_idx) is only covered through the known report; no pointer vreg reached it.
- The ADD path (321-333) is hardly reached from C source, because most offsets fold into the symref addend earlier.
- Weak: the code hardly ran in the interesting paths; most of the 8 programs stopped at the SYMREF branch or line 335.
