## `tcc_ir_opt_yf_promote`

- hash: 08ef4d27fe
- status: draft
- report: pure-call-cse-ignores-direct-write-to-addrtaken-local.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  With -fyasc-facts (safe default only, -O1 up), a scalar VAR whose address goes only to no-escape (`view`) call parameters gets a register VAR X: every direct access is renamed to X, the slot is written from X before a call that may see a stale slot, and read back into X after a call whose parameter may write.  Returns the number of promoted scalars.
(The report is about `ssa:pure_call_cse`, found on the way: the fault is not in this function.)

**Needs.**
1. A candidate has no use of its address except as an argument of a no-escape parameter: every `T <-- &V` temp is defined once by the LEA, is not stored, copied or offset, and reaches a FUNCPARAMVAL only.
2. The FUNCPARAMVAL is matched to the right call and parameter index (call id, sret shift, 16-bit call-id limit).
3. All direct accesses of V have one type and the template used for the slot copies is valid for each; none is a struct, complex, llocal or partial access.
4. Before every call that gets the address: if X may differ from the slot (a direct def or a writing call reaches the call on some path), X is stored; the dataflow (`in`/`gen`) follows every CFG edge, including indirect ones.
5. After every call whose parameter may write, X is reloaded from the slot, on the path through the call only; unless the call's own result is X.
6. A read-only call (`const T *view`) does not change the slot (ro merged over all parameters of one call that get the address).
7. Nobody else sees the slot: no nested function, asm, captured variable, volatile, address in another form, setjmp-visible value.
8. The inserted instructions go in the right place relative to jump targets and to the pending PARAMs of the call and of an enclosing call.
9. Rewrites of operands (rename to X, StackOff offset) use the right pool slot for every op shape (dest, src1, src2, 4th operand).
10. More than 32 candidates: the extra ones stay untouched and consistent.

**Checked by.**
1. 764 (LEA form: has_src2, lval, !addrtaken, volatile, complex, struct), 772-781; 834-850 (every other temp use makes it bad: `call < 0`); 840 `tdefs[t] == 1` for temps with more than one def.  A temp holding two different LEAs (tvar mismatch, 773/782) rejects only the second variable and leaves the first a candidate with a use of its temp skipped at 834 (`tvar[t] < 0`): not reached, the front end uses a separate temp per `?:` arm (b1.c).
2. 840-846 (`tcc_ir_yf_param`, `yf_call_of`); lifetime.c: `tcc_ir_yf_param` (sret shift), `yf_lookup` (id limit).
3. 823-829 (tag, llocal, complex, struct, btype equal to the template).
4. 861-931: `in` over preds with `gen` per block, within-block scan 921-923; direct defs 879-889.
5. 928-931 and 973-983; `yfp_call_defines` 930.
6. 876 `ro` per call, `yfp_add_call` ands `ro` (680).
7. 734-741 (nested functions, captured, asm); volatile 773.  setjmp: NOTHING in the function (relies on the standard: a local changed after setjmp is indeterminate).
8. 847 (`call + 1 >= n`, `is_jump_target` of the call); the insertion helper `tcc_ir_insert_instruction_before` is outside this review.
9. 950-969 (`yf_ops` pool offsets, StackOff offset).
10. 787-791 (`np == YFP_MAX`), and 989 cleanup.

**Tried.**
- Weak: narrow VARs (char, short, bool) are never promoted here, so conditions 3 and the template for narrow types are not exercised (m1.c, j1.c t1-t3: no `yf_promote` line).
- a1.c, d1.c: join points right after a call (`if (c) setv(&x)`), loops, `continue`, switch with fall-through and `goto` into a case: same.
- e1.c: computed `goto *` with address-taken labels, calls in blocks reached only that way: same.
- b1.c: `setv(c ? &x : &y)`: not a candidate (temps assigned twice, tdefs).
- f1.c, k1.c: double, float, long long, pointer VARs, with writing and reading callees, loops: same with facts; (f1 without facts differs at -O2 from the pure_call_cse bug, see the report).
- h1.c: struct results (sret and small), `x = f(&x)` style, nested calls as arguments: same.
- h2.c: `both(&x, &x)` const+inout in one call, `&&`/`||` short-circuit calls, `while (rd(&x) < 30)`, calls through a function pointer: same.
- i1.c: 40 candidates (YFP_MAX 32): same.
- j1.c t4: static inline wrapper inlined twice in a loop (call ids): same.

**Open.**
- setjmp/longjmp with a promoted variable not tried (indeterminate by the standard for valid programs).
- The insertion helper (`tcc_ir_insert_instruction_before`) and how it moves jump targets onto the inserted instruction were not read; only black-box tests (a1, d1, e1).
- Temp defined by two LEAs of different variables (lines 773, 782): the first variable keeps its candidate state while its temp is ignored later (834 `tvar[t] < 0`). The front end never produced it; later passes run after this one, but another pass before it (ptr_local_fwd, CSE of LEAs) might.
- The judge cannot reach this function: it compiles with -ccompat, which turns facts off. Programs were run with out/cmp.sh (a copy of the judge's recipe with ccompat off, host gcc/clang as reference, with and without -fno-yasc-facts).

## `yf_ops`

- hash: ac7418e62e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Collects the operands of an instruction (dest, src1, src2, the 4th pool operand of MAC/indexed/SELECT) into OPS.

**Needs.**  1. OPS has room: at most 4 operands.
2. The 4th operand sits at pool[base+n].

**Checked by.**  1. MAC/indexed/select have at most dest+src1+src2+1.
2. line 472.

**Tried.**  Never reached by any program: the yf path needs ir->yf_calls, which call.c:1594 notes only with yasc_facts && strict_lifetime && -O1+; strict_lifetime is set only by tcc_safe_defaults (libtcc.c:3958), which -ccompat skips, and the judge's build (tests/ir_tests/qemu Makefile, CCOMPAT) always passes -ccompat, even for a `#pragma yasc` program (y2, y3). So yf_ops, yf_temp_pos, yf_call_of, yf_temp_ok, yf_use_ok, yfp_add_call and yfp_call_defines cannot run under the judge (verifier, 2026-12-09). y3.c's placeholder `// expect: X` lines gave a false `o0`; the verifier put in the real output (535, 456: hand-computed, tcc -O0 agrees) and it is `same`.

**Open.**  unreachable: the yf group runs only when ir->yf_calls is set, by tcc_ir_yf_note_call (call.c:1594: yasc_facts && strict_lifetime && optimize); strict_lifetime is set only by tcc_safe_defaults (libtcc.c:3958, returns at once under -ccompat) or yasc_file_enter for a .yc file (libtcc.c:2466); the judge compiles .c with -ccompat, and `#pragma yasc` (pp_yasc_file, tccpp.c:4559) does not set it.

## `yf_temp_pos`

- hash: eaa9ca76b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Position of a TEMP vreg operand, or -1.

**Needs.**  none beyond the types

**Checked by.**  Trivial.

**Tried.**  none

**Open.**  unreachable: the yf group runs only when ir->yf_calls is set, by tcc_ir_yf_note_call (call.c:1594: yasc_facts && strict_lifetime && optimize); strict_lifetime is set only by tcc_safe_defaults (libtcc.c:3958, returns at once under -ccompat) or yasc_file_enter for a .yc file (libtcc.c:2466); the judge compiles .c with -ccompat, and `#pragma yasc` (pp_yasc_file, tccpp.c:4559) does not set it.

## `yf_call_of`

- hash: 646e04785b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Finds the FUNCCALL after the FUNCPARAMVAL at P with the same call id.

**Needs.**  1. The call follows the param in program order.
2. Call ids are unique within the function.

**Checked by.**  1. loop from p+1.
2. NOTHING: ids are taken modulo the encoding (see tests/ir_tests/bug_yf_call_id_wrap.c, fixed).

**Tried.**  Not run.

**Open.**  unreachable: the yf group runs only when ir->yf_calls is set, by tcc_ir_yf_note_call (call.c:1594: yasc_facts && strict_lifetime && optimize); strict_lifetime is set only by tcc_safe_defaults (libtcc.c:3958, returns at once under -ccompat) or yasc_file_enter for a .yc file (libtcc.c:2466); the judge compiles .c with -ccompat, and `#pragma yasc` (pp_yasc_file, tccpp.c:4559) does not set it. The wrapped-id case was already fixed upstream.

## `yfp_add_call`

- hash: 256b64f89b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Records a call that receives a promoted variable, ANDing the readonly flag if the call is already there.

**Needs.**  1. A call with both a readonly and a writable argument is writable.
2. Arrays grow in step.

**Checked by.**  1. line 680 (&=).
2. lines 683-688.

**Tried.**  Not run.

**Open.**  unreachable: the yf group runs only when ir->yf_calls is set, by tcc_ir_yf_note_call (call.c:1594: yasc_facts && strict_lifetime && optimize); strict_lifetime is set only by tcc_safe_defaults (libtcc.c:3958, returns at once under -ccompat) or yasc_file_enter for a .yc file (libtcc.c:2466); the judge compiles .c with -ccompat, and `#pragma yasc` (pp_yasc_file, tccpp.c:4559) does not set it.

## `yfp_call_defines`

- hash: 62aa4f859e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when the call's destination vreg is the promoted variable itself.

**Needs.**  1. The dest vreg equals V only when the call result was coalesced into the variable.

**Checked by.**  1. line 700.

**Tried.**  Not run.

**Open.**  unreachable: the yf group runs only when ir->yf_calls is set, by tcc_ir_yf_note_call (call.c:1594: yasc_facts && strict_lifetime && optimize); strict_lifetime is set only by tcc_safe_defaults (libtcc.c:3958, returns at once under -ccompat) or yasc_file_enter for a .yc file (libtcc.c:2466); the judge compiles .c with -ccompat, and `#pragma yasc` (pp_yasc_file, tccpp.c:4559) does not set it.

## `yfp_assign`

- hash: 7a3b26c82e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds (does not insert) an ASSIGN quad `d <- s` with two fresh pool operands and a fresh orig_index.

**Needs.**  none beyond the types (the caller picks d/s and the insert position).

**Checked by.**  trivial.

**Tried.**  (verification, Opus) out/y1.c (`#pragma yasc`, scalars handed to `inout int *` parameters of noinline calls, straight line, loop, if/else). The judge cannot count it: its build always passes -ccompat (qemu_run CompileConfig ccompat=True, also for yasc programs), which turns strict lifetimes off, and yf_promote needs yasc_facts && strict_lifetime (call.c:1594); y1.c is `same` with this function "did not run". Built by hand in the safe default (ccompat=False): `-dump-ir-passes=yf_promote` shows the inserted `V0 <-- V2 [ASSIGN]` before and `V2 <-- V0 [ASSIGN]` after each call, and QEMU prints the stated output at -O0/-O1/-O2/-Os.

**Open.**  Whether d and s carry matching btype/width is the caller's job (yf_promote copies the slot's template operand).

## `yfp_ins_cmp`

- hash: 9b948a48be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  qsort comparator: descending by insertion index `at`, ties by `store` ascending (reloads before stores).

**Needs.**  1. Insertions at the same `at` end up as [store, reload, instr]-vs-[reload, store, instr] in the order the caller needs.
2. No overflow in the comparison.

**Checked by.**  1. Insertion goes "before at" from the end, so a later-inserted entry lands first: at one `at` the stores (sorted last) end up before the reloads. That order is only wrong if a reload after call c and a store before call c+1 share `at`, which needs call c+1 to be at c+1, i.e. no parameter instruction between; yf_promote only handles calls that take &x as a parameter, so params always sit between. 2. ints compared with > and -, small values.

**Tried.**  Reasoned; plus out/y1.c built by hand in the safe default (see yfp_assign): several insertions per function sorted by this comparator, right output at every level. No program places two insertions at one index.

**Open.**  Same-`at` order is not exercised. The judge cannot reach yf_promote (always -ccompat).

