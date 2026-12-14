# source/opt/util/vreg_query.c

## `ir_opt_vreg_address_taken_between`

- hash: c3caabdcaa
- status: draft
- report: eval-const-u64-address-taken-after-use.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if some LEA with src1 == vreg sits strictly between start_idx and end_idx.

**Needs.**
1. Every way of taking the vreg's address is a TCCIR_OP_LEA whose src1 vreg is it.
2. The caller's range covers every instruction it means (both ends are exclusive).
3. Position in the range is enough: a LEA outside it cannot matter (loops, back-edges).

**Checked by.**
1. line 24 (op == LEA); other forms are the caller's problem (addrtaken flag, iv_analysis.c:332 for VARs only).
2. NOTHING in this function. (Corrected by claude-opus-5-5: there are about 14 callers, not two. iv_analysis.c:231/333, loop_unroll_partial.c:199 pass (0, n-1) and const_eval.c:121/301, const_string_eval.c:46 pass (0, use_idx), which skip instruction 0; load_sink.c:147, bool_norm.c:66, cmp_offset_fold.c:103, setif_or_taut.c:100, fold.c:1149/1454 pass (-1, n) and scan everything.)
3. NOTHING: the function is linear; the open report eval-const-u64-address-taken-after-use covers it.

**Tried.**  Two programs (out/a.c, out/b.c): an IV whose address is taken before the loop; the judge said same and the function did not run (the IV path is not reached). out/c.c (claude-opus-5-5: strncmp/memchr with a constant-valued local, a _Bool local, u32->u64 products, an address-taken local): same, 6 of 8 lines ran. Instruction 0 / n-1 exclusion not shown to matter (a local whose `&n` is the function's first instruction, then `n = 2; set(&n, 5); strncmp(s, t, n)`: right at -O0/-O1/-O2).

**Open.**  Whether an address-taking LEA can be instruction 0 of a function for a VAR used as IV at iv_analysis.c:231, where the flag is not consulted. Not shown.

## `tcc_ir_vreg_has_single_def`

- hash: 65c4134e3d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if exactly one non-NOP instruction defines vreg (index count when available, else a scan).

**Needs.**
1. Every def, including writes through a pointer or a nested function, is a dest slot.
2. The index count and the scan agree.
3. A single def does not mean the def dominates/reaches the use.

**Checked by.**
1. NOTHING for pointer writes (callers check addrtaken: cmp_narrow_64.c:63 scan).
2. line 33-35 vs 47: IR_SLOT_HOLDS; not compared with has_multi_def's dest_vreg == test.
3. caller's job.

**Tried.**  out/c.c (claude-opus-5-5): same, 14 of 18 lines ran (the scan path; line 35, the index count, did not run).

**Open.**  has_single_def uses IR_SLOT_HOLDS (real vregs: is_vreg) while has_multi_def compares dest_vreg; the two can differ for dests with extra flags; not tried.

## `tcc_ir_vreg_has_multi_def`

- hash: a3326e7948
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if at least two non-NOP instructions define vreg; zero defs and one def give 0.

**Needs.**
1. Counts every def the same way has_single_def does.
2. Callers treat 0 as single or zero-def only.

**Checked by.**
1. NOTHING: it uses tcc_ir_op_dest_vreg == vreg, not IR_SLOT_HOLDS as has_single_def does.
2. callers' job.

**Tried.**  Not reached by any program: the function has no caller in source/ (only its declaration in opt_utils.h), so no program can run it (claude-opus-5-5).

**Open.**  The inconsistency with has_single_def (not !single for 0 defs is intended, per comment at line 57).

## `ir_opt_mla_accum_vreg`

- hash: 7def915bbc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the accumulator vreg of a MAC op, else -1.

**Needs.**
none beyond the types

**Checked by.**
trivial: line 86 tests tcc_ir_op_is_mac, line 88 reads the 4th operand.

**Tried.**  nothing; ran in the judge programs.

**Open.**  Callers (const_var_prop.c) handle only VAR; other uses are theirs.
