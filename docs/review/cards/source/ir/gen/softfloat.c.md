# source/ir/gen/softfloat.c

## `ir_put_soft_call_fpu_if_needed`

- hash: 0f90917637
- status: draft
- report: fcmp-softcall-name-from-operand-bits.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Returns 0 if the FP op stays in the IR (inline FPU/DCP, same-size FTOF, non-FP op); otherwise emits a library call (params + FUNCCALL) in its place and returns 1.

**Needs.**
1. The precision tested against `has_*` is the precision the backend emits (arithmetic, compare).
2. A conversion is gated on the bit for its exact source/destination pair (including 64-bit integers).
3. Every op left in the IR has an inline emitter, and the register allocator's clobber model agrees.
4. The front end's compare condition uses the same inline/call decision and the same flag convention.
5. The helper for FCMP sets NZCV.
6. The helper name matches operand width and signedness (ITOF/FTOI/FTOF), and narrow integer arguments arrive extended.
7. Same-size FTOF is a bit-exact copy in every pass and in codegen.
8. The helper symbol resolves to the library function, not to a user object visible at that point.
9. Complex operands never need this rewrite (they are lowered elsewhere).
10. Nothing relies on the replaced op being the last instruction emitted.

**Checked by.**
1. softfloat.c:68, 73-115
2. NOTHING (116-127 choose by "any operand 64-bit": `long long -> float` reads has_itod, `float -> long long` reads has_dtoi; harmless only because every table has all conversion bits 0)
3. arm-thumb-gen.c: arm_determine_fpu_config (table choice); regalloc.c: ir_op_is_implicit_call_ra 55-72 (conservative: a call unless both precisions are inline)
4. float.c: tcc_ir_gen_f (dcp_cmp)
5. NOTHING (report fcmp-softcall-name-from-operand-bits.md)
6. arm-thumb-call.c: tcc_get_abi_softcall_name; cast.c: gen_cast
7. softfloat.c:135; const_prop_tmp.c:514, value_tracking.c:1475 test btype
8. NOTHING (softfloat.c:46 uses external_global_sym, which returns any visible symbol of that name)
9. put.c: tcc_ir_put (skips complex)
10. float.c: tcc_ir_gen_f (checks `.op == ir_op` before setting fp_contract)

**Tried.**
- 2: b_itof.c (narrow, bitfield and 64-bit conversions): same. Soft-float only.
- 8: g_min2.yc (yasc, `static double fmin` in a function using `@min` on doubles, -mfloat-abi=soft): `nm` shows `d fmin`, and the `bl` relocates to that data object. Wrong by reading the object; not run and not judgeable (no host compiler for yasc), so no report file. g_min.yc (non-static local `fmin`, default FPU): `bl` relocates to the name `fmin`.
- 6/7: a_ld.c (missed), d_half.c, c_arith.c, h_flags.c: same.
- 9: i_m2.c, j_mix.c, k_1.c: same; j_neg.c, j_div.c, j_cmp.c: missed.

**Open.**
- Weak for inline FPU: the judge ran soft-float only. f_fpv5-sp-d16.c and f_rp2350.c tried to select an FPU by `#pragma comment(option)`, and the same lines stayed unrun, so lines 75-95 (return 0 paths), 99-103, 107-109, 112-114 and 137-138 are not tested.
- FMIN/FMAX come only from yasc `@min`/`@max`, so no C program reaches lines 103-109.
- k_3.c (`c = a + b * r - b`, complex float): irexec reports a difference after sl_forward at -O1 in the printed imaginary part; the judge saw no run difference. Not investigated; outside this function.
- e_cplx.c, i_m1.c, k_2.c (judge `o0`): HardFault at -O0 and -O1, BFAR 0x3F19999E = the bits of 0.6f (real part of `r / b`) + 4,
  i.e. the complex division's result is used as the address of its imaginary half: docs/bugs/complex-div-result-used-as-address.md
  (float form). Splitting `d = r / b; c = a - d;` runs right. Not this function's fault.
- The comment at 130-131 says ASSIGN is emitted; the code keeps CVT_FTOF.

## `tcc_ir_put_soft_call`

- hash: fc1de4c1b2
- status: draft
- report: fcmp-softcall-name-from-operand-bits.md, softcall-helper-binds-to-user-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites+reports

**Says.**  Replaces an FP op the FPU cannot do with FUNCPARAMVAL(s) and a FUNCCALLVAL/VOID to the ABI helper.

**Needs.**
1. The helper chosen matches the op, operand widths and signedness, and delivers the result the way it is consumed (FCMP: in flags).
2. The symbol called is the library helper.
3. Parameter count and order match the op (src1 = arg 0, src2 = arg 1).
4. The call id is unique and shared by the params and the call.
5. The call has a destination exactly when the op has one.
6. The calling convention used for the call is the helper's (base AAPCS for `__aeabi_*`, VFP for `fmin` under hard ABI).
7. Operand preprocessing done by `tcc_ir_put` (SSO load, far struct, bounds check) holds for the params and is not applied twice.
8. Nothing is emitted under nocode_wanted.
9. A caller that looks at "the instruction just put" does not take the call for the FP op.

**Checked by.**
1. NOTHING for FCMP: arm-thumb-call.c: tcc_get_abi_softcall_name reads `src2->c.i` (known report). Other ops: the same function, by width and signedness.
2. NOTHING (line 46, `sym_find` by name) — new report.
3. lines 34-45 with config.c: irop_config.
4. lines 22, 36, 42, 53/58.
5. lines 51-60.
6. NOTHING in this function (line 46 uses `func_old_type`).
7. NOTHING in this function.
8. put.c: tcc_ir_put returns before reaching the soft-call path.
9. float.c: tcc_ir_gen_f compares the op before setting fp_contract.

**Tried.**
1. Non-compare ops: arithmetic, negation, int/uint/u64 <-> float/double, fmin/fmax (h.c, also with UBSan in j.c): same.
6. `-mfloat-abi=hard` (i.c, l.c): differs, but a plain prototyped `fmin` call differs too; the judge builds its runtime soft-float, so this proves nothing either way. `__aeabi_*` results in i.c matched.
7. fmin/fmax with `*p` operands, volatile operand, loop, `if (0)` (k.c, mm in h.c): same. SSO, packed/far struct and `-b` operands not run.

**Open.**  Hard-float ABI calls to `fmin`/`fmax` need a matching runtime to test. Condition 7 for SSO, far struct and `-b`. Line 28 was never reached. x86_64's name table not looked at.
