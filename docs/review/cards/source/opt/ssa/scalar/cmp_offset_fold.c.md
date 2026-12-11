# source/opt/ssa/scalar/cmp_offset_fold.c

## `ssa_opt_cmp_offset_fold`

- hash: 11e61a06bf
- status: draft
- report: cmp-offset-fold-ignores-barrel-shift.md, cmp-offset-fold-keeps-unreachable-phi-operands.md, reassoc-wraps-signed-add-constant.md, add-overflow-builtin-emits-nonwrapping-signed-add.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Folds a CMP of two values differing by a known constant, together with the JUMPIF/SELECT/SETIF right after it.

**Needs.**
1. The CMP compares the two vregs' values unshifted.
2. Offsets behind a signed order do not wrap.
3. The base holds one value at both defs and at the CMP.
4. The CMP width equals the width at which the offsets were added.
5. The next instruction is the only reader of the flags.
6. The reader is reached only through this CMP (no other entry to i+1).
7. Phi operands match the CFG after the fold.
8. A not-taken fold drops no edge that fall-through still uses (target == next block).
9. The SELECT condition operand uses the same token encoding as JUMPIF/SETIF.

**Checked by.**
1. NOTHING (broken: report).
2. 36, 180 only for unsigned-marked dest and -fwrapv; NOTHING for compiler-made or builtin ADDs (broken: two reports).
3. 114/119/128 (co_stable); a PARAM written by asm output: NOTHING.
4. NOTHING.
5. NOTHING.
6. NOTHING.
7. 205-206, 216-217 for the direct edge only; no prune (broken: report).
8. 205 for the taken case; NOTHING for not-taken (216).
9. NOTHING in this function.

**Tried.**
- 3: no asm-written parameter program (hosts cannot run ARM asm).
- 4: `(int)(a64+5) > (int)a64` and `(unsigned char)(a+256) == (unsigned char)a`: same.
- 5: three compares of one pair in a row (chain.c): each had its own CMP; no shared-flags program was built.
- 6: not attacked.
- 8: empty `if` bodies (phi.c, empty.c): missed, the pass saw no CMP.
- 9: signed SELECT (chain.c) folded; its failure there is condition 7, the SELECT value itself was right in the dump.

**Open.**  With vrp on, most programs are folded before this pass, so the JUMPIF/SELECT paths ran mainly under
-fno-vrp. Conditions 5, 6 and 8 are weakly tested.

## `co_resolve_base`

- hash: ea75446fc3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 with base vreg and int32 constant K when the single-def TEMP `vr` is defined by `ADD/SUB base, #imm` (or `ADD #imm, base`), so the caller can fold a signed or equality CMP of `vr` against `base` (or a sibling `base+K2`).

**Needs.**
1. `vr` is a TEMP with exactly one def, and the def instruction is known.
2. The def is a plain ADD or SUB, not some other op that merely looks like one.
3. The def carries no barrel shift, so the second operand really is the constant or vreg it appears to be.
4. The add cannot wrap in the way the caller's `A-B = K` substitution assumes (unsigned wraps by definition), and the add is full width: a value truncated to a narrow type or to the low half of a 64-bit value must not be treated as `base+K`.
5. The base operand is a plain non-lvalue vreg, and the other operand is a true integer constant, not a symbol address or a float.
6. K, after negating for SUB, is exact: it fits int32 and the negation does not overflow.
7. The base keeps one value from the ADD to the CMP. This is not tested here (caller `co_stable`, called at cmp_offset_fold.c:114, 119, 128).

**Checked by.**
1. 22, 25 (`def_count != 1`, `def_instr < 0`).
2. 29.
3. 31.
4. unsigned: 36-37. Width: NOTHING in this function. The narrowing cast is a separate ASSIGN (T1 <-- T0 [ASSIGN]), which line 29 rejects, so the CMP never sees the ADD vreg directly. Wrap with -fwrapv is checked in the caller, not here.
5. non-lvalue: 42 and 47-48. Integer constant: only `irop_is_immediate` at 42. NOTHING tests that it is not a symbol reference. The float case is NOTHING, ADD is assumed to be integer-only.
6. 58 (range), 57 (negation done in int64, so it cannot overflow).
7. cmp_offset_fold.c: co_stable.

**Tried.**
- Truncating casts of a 64-bit ADD result to int, signed char and short, in the shapes `(int)(x+4) < (int)x` and `(short)(x+1) < (short)x`: a1.c, a2.c. They are not reached, because the cast is an ASSIGN between the ADD and the CMP. same.
- Unsigned wrap, `(int)(u+4) < (int)u` and `(int)(x+1u) < x`: a3.c, d1.c. Rejected by line 37 or never shaped like ADD. same.
- Constant forms: INT_MAX offsets, unsigned char and signed char constants, sizeof, `3+x`, `5-x`, x-INT_MAX: b1.c. Mostly folded before this pass, so lines 44-51 and 56-63 hardly ran. same.
- Base stability: param modified, param address taken, volatile write through a pointer, loop-carried param, base redefined between the two adds, conditional defs and `?:` (multi-def): c1.c, c2.c. same.
- Barrel shifts, `x+(s<<2)` and `3+(s<<2)+x`: d1.c u3, u4. same.
- 64-bit ADD/SUB with `>`, `!=`, `<`: d1.c u5, e1.c. The judge verdict is `irexec` (O1, pass ssa:cmp_offset_fold): the returned 1 is correct, and the value before the pass is reported as 0. See Open.
- Pointer +4 compared with `!=` and as long: d1.c u6. same.

**Open.**
- e1.c v1 (`long long y=x+7, z=x-7; return y>z;`): the judge's IR executor reports a difference at O1 around ssa:cmp_offset_fold ("returns 1, was 0"). The compiled code matches the hosts at every level. Verifier (2026-12-11): the IR before the pass is right (`T1 <-- P0 ADD #7; T2 <-- P0 SUB #7; CMP T2,T1; T0 <-- (cond=0x9c)`, i.e. z < y = 1) and the pass folds it to `#1`, also right; the IR executor's "was 0" (and d1.c u5's "was 0x6") is the executor mis-evaluating a 64-bit CMP, a tool defect, not a miscompile.
- A symbol-address constant on src2 (line 42), and narrow-typed ADD dests created by later passes, were not built into a program. Condition 5 (symbol, float) and the width part of 4 have no line.
- The wrap guard for ordered compares in a function with unsigned operands is not tested here, and I did not test it by itself.
- Coverage is weak. Lines 26, 30-32, 37, 50-51 and 59 mostly did not run, and few programs reached 56-63.

## `co_vreg_ever_written`

- hash: 781aff05a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if any non-NOP instruction defines `vr` as its destination.

**Needs.**
1. Every writing instruction is seen: all indices below next_instruction_index, with has_dest.
2. A PARAM dest written as itself counts as a write.

**Checked by.**
1. 69-73.
2. 77 (`irop_dest_defines_vreg`, which per the comment on line 75 covers that case).

**Tried.**  A PARAM modified in a loop (p2.c g, p1.c g): the compare was not folded and output matched.

**Open.**  Writes that are not a dest operand (calls through a pointer to the parameter, inline asm outputs) are left to the address-taken check in co_stable.

## `co_stable`

- hash: 2f0a6c331b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if the base vreg holds one value at every use: a TEMP with at most one def, or a PARAM that is never written and has no LEA of it.

**Needs.**
1. A TEMP with one def holds the same value at every use (dominance).
2. A PARAM never changes: no direct write and no write through its address.
3. VARs and other kinds are rejected.

**Checked by.**
1. 95-96 (def_count <= 1).
2. 102-103: co_vreg_ever_written plus a scan for LEA with that src1. A write behind an address that did not come from a LEA (for example a copy of an earlier LEA) is not seen; the existing LEA test would still catch any `&x` since that LEA is the only source of the address.
3. 105.

**Tried.**  `bump(&x)`, a conditional `&x` store, and a loop with `x += 10` (p1.c f, g, h): all matched the hosts, no fold applied or it was correct.

**Open.**  Whether a LEA of a PARAM can be removed by an earlier pass while the pointer remains in use.

## `co_find_delta`

- hash: ae8a2bd75b
- status: draft
- report: cmp-offset-fold-ignores-barrel-shift.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and `*delta = value(vr1) - value(vr2)` when the two vregs are known to differ by a non-zero int32 constant (direct either way, or common stable base).

**Needs.**
1. Each side resolves through co_resolve_base (no wrap).
2. The shared base is stable.
3. The delta is non-zero and fits int32.
4. The caller's CMP reads exactly vr1 and vr2 with no shift.

**Checked by.**
1. 114, 119, 127.
2. 114, 119, 128 via co_stable.
3. 114, 119 (k != 0), 131 (range).
4. NOTHING in this function: the caller never tests the CMP's barrel shift (open report cmp-offset-fold-ignores-barrel-shift.md).

**Tried.**  Ordinary signed offsets, 64-bit `a+4 > a`, offsets 2147483647 and -2147483647 (delta out of range, rejected) (n2.c): all matched. Loops where the base is redefined (p2.c) matched.

**Open.**  Nothing new.
