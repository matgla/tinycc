# source/opt/flat/dce/orphan_cmp_elim.c

## `tcc_ir_opt_orphan_cmp_elim_ex`

- hash: ebe89932a7
- status: draft
- report: orphan-cmp-elim-drops-volatile-flag-compare-argument.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  NOPs each CMP / TEST_ZERO (and, in the flat form, each soft-float flag-compare call with its PARAMs) whose
flags no instruction reads, and returns the number removed.

**Needs.**
1. Every instruction that can read the compare's flags stops the removal.
2. The scan follows every control-flow path on which the flags stay live.
3. An instruction that ends the scan as "orphan" really overwrites the flags or leaves no reader behind it.
4. The scan terminates, and `visited` is clean for the next candidate.
5. Removing the compare removes no mandatory access (volatile operand).
6. Removing a flag-compare call removes no mandatory access made by its PARAMs (volatile argument).
7. Removing a call and its PARAMs leaves no path with half a call sequence.
8. The callee matched by name is the library helper.
9. In SSA form the use lists follow the removal.

**Checked by.**
1. Lines 46-48 (SETIF, JUMPIF, SELECT). ADC_USE / SUBC_USE also read flags (source/ir/op_props.c) and are not listed:
   NOTHING here; they rely on their ADC_GEN / SUBC_GEN, not a CMP, being the flag source.
2. Lines 50-58; IJUMP and SWITCH_TABLE end the scan (65-66). Hidden entries (asm goto, computed goto, setjmp):
   NOTHING; they rely on flags never living across a source-level label.
3. Lines 60-69 and 75.
4. Lines 31-35 and 116-117.
5. Line 109 (source/opt/util/volatile_access.c: tcc_ir_instr_access_is_volatile).
6. NOTHING. FALSE: line 109 looks at the CALL quad only, and line 122 NOPs PARAMs that name volatile memory.
7. Line 122 (all PARAMs of the call id), line 105.
8. Line 96 (ir_opt_helper_table_name).
9. source/opt/ssa/engine/driver.c: ssa_orphan_cmp_nop (calls are skipped in that form, line 97).

**Tried.**
- 1, 2: out/a.c (empty float/double compares in branches and loops, 64-bit add/sub between compares): same.
- 2: out/b.c (computed goto, switch with fall-through, setjmp/longjmp, empty ifs in loops): same.
- 5: out/v.c disassembly, e0, e1, e2, e6: volatile int / long long reads are kept at -O1 and -O2.
- 6: out/v.c e3, e4, e7, e8 and out/vol_flagcmp.c: the volatile float reads are GONE at -O1 and -O2.

**Open.**
- Condition 6 is a real defect, shown by disassembly only (the judge compares output and cannot see a lost read);
  reported at verification as orphan-cmp-elim-drops-volatile-flag-compare-argument.md. Program out/vol_flagcmp.c:
  `volatile float vf; int g; void e(int a){ g = a; if(vf<1.0f){} g = a+1; }`
  -O0 loads `vf` and calls `__aeabi_cfcmple`; -O1 emits only the store of `g`. gdb on armv8m-tcc shows
  ir_opt_nop_call_params called from this function, from ra_cfg_cleanup. The -dump-ir-passes output shows the
  call vanishing under the label `dse`, which is misleading: this call site has no dump of its own.
  Missing condition: no PARAM of the removed call is a volatile access. Likely fix: before line 112, for a flag-compare
  call, skip it if tcc_ir_instr_access_is_volatile holds for any PARAM with its call id. Fix complexity: S.
  Same kind of fault as docs/bugs/const-call-replace-drops-volatile-argument-read.md, in a different function.
- A volatile double compare (out/v.c e5) is an inline DCP compare here and keeps its read; soft-double targets not tried.
- Line 106 never ran in out/a.c or out/b.c (jump-target flag call, or the disabled-pass switch).
- Whether any pass can leave a CMP as the flag source of ADC_USE / SUBC_USE was only searched by grep for direct
  `op = TCCIR_OP_CMP` assignments.

## `orphan_cmp_scan`

- hash: 5f46d549f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  From the instruction after a CMP/TEST_ZERO (or a soft-float flag-compare call) it follows straight-line code
and unconditional jumps and returns 1 when the flags are rewritten or dead before any reader (the compare may go), 0 when
a reader, a cycle or an unknown jump target is met.

**Needs.**
1. Every IR op that reads the flags ends the scan with 0.
2. Every op that writes the flags (or leaves the function) ends it with 1 only when nothing read the flags before.
3. A conditional branch is a reader (its not-taken path is not followed).
4. A JUMP's target is followed, the end of the IR is a real exit, a cycle stops the walk.
5. The visited bitmap is clean for the next compare (dirty list).
6. Removing a compare whose operands are volatile or that is a jump target with helper params is refused (caller).

**Checked by.**
1. 46-49 for SETIF/JUMPIF/SELECT. NOTHING for ADC_USE/SUBC_USE (op_props.c:24,27 IR_HZ_FLAGS_READ): they only follow an
   ADC_GEN/SUBC_GEN, never a CMP, so not reachable from a compare's scan.
2. 60-69 (CMP, TEST_ZERO, returns, TRAP, IJUMP, SWITCH_TABLE, calls). ADC_GEN/SUBC_GEN fall to default: scanned past,
   conservative.
3. 47.
4. 50-58 (a target >= n is the function end), 31-32 cycle.
5. 33-34 and orphan_cmp_elim.c:116-117.
6. orphan_cmp_elim.c: tcc_ir_opt_orphan_cmp_elim_ex 104-109 (open report orphan-cmp-elim-drops-volatile-flag-compare-argument.md).

**Tried.**  a1.c (64-bit compares, goto, while, switch) and a2.c (computed goto, float compare, volatile compare):
same; 16 and 13 of 31 lines ran.

**Open.**  No program ran the JUMP-follow case (50-60), the NOP skip (40-41) or a cycle (32). Inline asm reading the
flags of a C compare is not modelled (not a C guarantee).

## `tcc_ir_opt_orphan_cmp_elim`

- hash: 2c48b3436f
- status: draft
- report: orphan-cmp-elim-drops-volatile-flag-compare-argument.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Trivial forwarding wrapper: invokes `tcc_ir_opt_orphan_cmp_elim_ex(ir, NULL, NULL)` to eliminate orphan flag-setting `CMP`/`TEST_ZERO`/flag-compare calls.

**Needs.**  None beyond the types (delegates all preconditions to `tcc_ir_opt_orphan_cmp_elim_ex`, which carries open report `orphan-cmp-elim-drops-volatile-flag-compare-argument.md`).

**Checked by.**  `orphan_cmp_elim.c:137`.

**Tried.**  `out/p01_rcmp_cgoto.c` (2/2 lines covered).

**Open.**  See `orphan-cmp-elim-drops-volatile-flag-compare-argument.md` on `tcc_ir_opt_orphan_cmp_elim_ex`.
