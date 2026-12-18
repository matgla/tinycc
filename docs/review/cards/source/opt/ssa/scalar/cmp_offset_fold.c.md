# source/opt/ssa/scalar/cmp_offset_fold.c

## `ssa_opt_cmp_offset_fold`

- hash: 75ed8209cf
- status: draft
- report: cmp-offset-fold-ignores-barrel-shift.md, cmp-offset-fold-keeps-unreachable-phi-operands.md, cmp-offset-fold-param-written-by-nested-function.md
- by: Antigravity, 2026-12-17
- kind: rewrites

**Says.**  Folds `CMP vr1, vr2` followed by `JUMPIF`/`SELECT`/`SETIF` when `vr1 - vr2 == delta` is a known non-zero constant, and rewrites equality `CMP (x ^ y), y` / `CMP y, (x ^ y)` to `CMP x, #0` via `co_try_xor_cancel`.

**Needs.**
1. `q` (`CMP`) has no barrel-shift annotation on `src2`, and `dq` (`ADD`/`SUB` in `co_resolve_base`) has none either.
2. `next` (`i + 1`) is `JUMPIF`/`SELECT`/`SETIF` in the same basic block as `q` (not a jump/label target) and no instruction after `i + 1` reads the flags written by `q`.
3. `src1` and `src2` of `q` (and `dq`'s base operand) are non-lval, non-local value reads of distinct vregs (`vr1 != vr2`).
4. Both offset `ADD`/`SUB` ops do not wrap (`!dest.is_unsigned`, `!opt_wrapv` for order comparisons, `k` and `delta = k1 - k2` fit in `int32_t`, `delta != 0`).
5. The common base `X` (or `vr1`/`vr2`) holds the same single value at `dq1`, `dq2`, and `q` (not a multi-def TEMP, not a written/address-taken/nested-captured/volatile `PARAM`, not a `VAR`, and `dq` dominates `q`). Uses `ssa_opt_vreg_is_stable` in `use_def.c`.
6. When `JUMPIF` folds to `JUMP`/`NOP`, phi operands are dropped for every block/edge made unreachable (not only the immediate folded edge).

**Checked by.**
1. `dq`: `cmp_offset_fold.c:31` (`co_resolve_base` checks `tcc_ir_barrel_shift_at(ir, dq)`). `q`: NOTHING (open bug `cmp-offset-fold-ignores-barrel-shift.md`).
2. `next->op` checked at `cmp_offset_fold.c:153-157`. Same block / `!is_jump_target` / no later flag reader: NOTHING.
3. `is_lval` checked at `cmp_offset_fold.c:160` and `42, 47`; `vr1 != vr2` at `164`; `!is_local`/`!is_llocal`: NOTHING.
4. `!dest.is_unsigned` at `36`; `k` range at `58`; `delta` range and `!= 0` at `114, 119, 131`; `opt_wrapv` for `is_signed_cmp` at `180`; signed/eq tokens at `174-177`.
5. `TEMP` single-def at `25, 96`; `PARAM` direct writes and `LEA` at `102-103` (`co_vreg_ever_written`, `ir_opt_vreg_address_taken_between`); `VAR` rejected at `105`. Nested-function capture (`tcc_ir_vreg_flag_addrtaken_get`), `is_local` address-taking without `LEA`, `volatile` `PARAM`, and `dq` dominance over `q`: NOTHING (new bug `cmp-offset-fold-param-written-by-nested-function.md`).
6. Immediate edge only at `194-218`: NOTHING for downstream unreachable blocks (open bug `cmp-offset-fold-keeps-unreachable-phi-operands.md`).

**Tried.**  `out/t01_co_nested_param.c` and `out/t31_co_nested_novrp.c` (`hit` at `-O1`, `-O2`, `-Os` with and without `-fno-vrp`, filed as `cmp-offset-fold-param-written-by-nested-function.md`); `out/t16_co_jumpif_cov.c` (`-fno-vrp`, `hit` reproducing open `cmp-offset-fold-keeps-unreachable-phi-operands.md`); `out/t11_co_coverage.c`, `out/t30_co_wrapv_clean.c`, `out/t33_co_limits.c` (`same` on `SELECT`/`SETIF`, `-fwrapv`, `INT_MIN` limits, `volatile int` param, `int64_t` offset, two separate compares; 45/78 lines in `t30` plus `JUMPIF` lines in `t16`).

**Open.**  Whether any pass before `ssa:cmp_offset_fold` can leave two flag consumers reading one `CMP` or place a jump target on `i + 1`, and whether `irop_is_local` can appear on a `VREG` in `CMP`/`ADD`.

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
7. The base keeps one value from the ADD to the CMP. This is not tested here (caller checks `ssa_opt_vreg_is_stable`, called at `cmp_offset_fold.c`).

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

## `co_vreg_defined_between`

- hash: c624517f8d
- status: draft
- report: none
- by: Antigravity, 2026-12-18
- kind: fact

**Says.**  Returns 1 if any non-NOP instruction in `[lo, hi]` writes register `vr`, ignoring `STORE`/`STORE_INDEXED`/`STORE_POSTINC` whose `dest` is a dereferenced base pointer.

**Needs.**
1. `STORE*` dest operands with `dest.is_lval` (and `STORE_INDEXED` base pointer reads) are reads, not register definitions of `vr`.

**Checked by.**
1. `cmp_offset_fold.c`: skips `STORE`, `STORE_INDEXED`, `STORE_POSTINC` memory writes when checking register definitions of `vr`.

**Tried.**  `test_ssa_cmp_offset_xor_cancel_lval_param_with_later_store_indexed` in `test_ssa_opt_cmp_offset_fold.c`.

**Open.**  Nothing.
