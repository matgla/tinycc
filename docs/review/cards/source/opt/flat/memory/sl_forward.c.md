## `tcc_ir_opt_global_sl_fwd__timed`

- hash: 296f111b35
- status: draft
- report: global-sl-fwd-misses-switch-table-targets.md, global-sl-fwd-ignores-alias-symbol.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  A read of a global is replaced by the constant or temporary that the same straight-line code stored there last.

**Needs.**
1. No path enters between the store and the read.
2. Nothing between them writes any byte of the location, under this name or another.
3. The stored temporary still has the stored value at the read.
4. Same bytes, width and extension.
5. Neither access is volatile.
6. The rewritten operand is a read of the value, not a use of the address.

**Checked by.**
1. JUMP/JUMPIF targets: lines 4189-4207; IJUMP: line 4173. SWITCH_TABLE targets: NOTHING (report). `asm goto` labels:
   `is_jump_target`, set by `tcc_ir_asm_mark_targets` at the end of `compact_nops`, and by the sibling `sl_forward`, which
   recomputes the flag. Non-local goto labels: where it is set was not traced.
2. Calls: 4223-4228 (`sl_fwd_callee_is_pure`), which is wrong for a name in `pure_func_table` (report); STORE: 4284-4394; indexed, postinc, block copy: 4396; `ir_op_has`: 4407.
   An ALU or call result put straight into a global or through a pointer: NOTHING. A block-scope `extern` of the same
   name: `canonical_global_sym` (attr_merge.c). An `alias` symbol: NOTHING (report).
3. Lines 4410-4424, and only TEMPs are forwarded (4257). The `continue` paths skip this: NOTHING.
4. Only INT32/INT64 stores are tracked (4329), the read must match sym, addend and btype (4250); overlap kill 4300-4310 with
   `gsl_btype_bytes`, which ignores `is_complex` and the real size of a struct.
5. Lines 4242 and 4311.
6. `is_lval` test, line 4239.

**Tried.**
- 2: a `const` call stored through `&g` and into `g`; `*p = x`, `*p += x` through a parameter: right.
- 2: `extern int b __asm__("g"); g = 1; b = x; return g;` gives 1 at -O1 up (4 at -O0, clang -O0/-O2, gcc -O0), and the dump shows
  this pass forwarding the 1. gcc -O2 also gives 1, so no report: whether such a program is to be supported is not decided.
- 1: computed goto, non-local goto from a nested function, `asm goto` into a fall-through label: right.
- 4: `_Complex int`/`short`/`char` and struct assignment over a tracked element: these probes gave right results (in the dumps
  looked at, the large and 8-byte copies are calls, which clear the table). Bitfields, half of a `long long`, `memset`: right.

- 2: block-scope `extern int g;` written inside a block; a store through `**pp`, through a pointer kept in a local array; `s = t` of a
  struct: right.
- 2: `setjmp`, with the write before `longjmp`: right, the call clears the table.
- 1: `asm goto` over a store to the label, and into a label after an `if`: right at all levels.
- 3, 4: `unsigned` constants and values stored in a `long long`, `char`/`short` casts stored in an `int`, a pointer kept in a global: right,
  and the dumps show forwards in these files.

**Open.**  ALU result with a global destination at the second run (`ZZ_gslfwd`, after the memory group) was not produced.
Of the purity inference, `tcc_ir_infer_func_purity` was read but only the table was attacked. A memory operand of `asm` (`"m"(g)`) was
not settled: the probes did not assemble or were not run. The limit of 16 entries only drops facts (line 4366).
With `int g;` without initializer an `alias` is a second object at -O0 too: alias-of-tentative-variable-is-a-new-object.md, not this pass.

- verified: claude-opus-5-5, 2026-12-03: two wrong-code bugs were missing, both under condition 2: a write through an `alias` symbol, and a
  call that the purity table wrongly calls pure (a static function named like a library function; `modf`). The guards of `asm goto` and
  of block-scope `extern` were missing too.
- 2026-12-04 (Claude Opus 5.5): `purity-table-overrides-the-body-and-lists-modf.md` closed: fixed by ed35e0e094; its test bug_helper_name_own_function.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `tcc_ir_opt_sl_forward__timed`

- hash: 5f17cc2924
- status: draft
- report: sl-forward-test-zero-forwards-unmasked-store.md, sl-forward-lea-map-temp-defined-twice.md, sccp-indexed-store-width-taken-from-base-register.md, lea-fold-ternary-second-arm-use-reached-from-first.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites+reports

**Says.**  Forwards the value of a tracked store to stack slots into later reads of the same bytes (LOAD, ASSIGN-deref, FUNCPARAMVAL, TEST_ZERO, ALU/CMP
operands, STORE sources, LOAD_INDEXED) within a basic block and across a two-predecessor diamond, then turns the stores that no reader needs into NOPs.

**Needs.**
1. The entry still describes memory: no write to any of its bytes since the store (own-slot stores, narrower/wider overlaps, STORE_INDEXED, BLOCK_COPY, asm, pointer stores, calls for escaped slots, complex/call results written into the slot).
2. The address of a read or store through a TEMP is the one recorded for that TEMP at this point: the TEMP has a single definition and the LEA map entry is that definition.
3. The stored VALUE is unchanged: no redefinition of the stored vreg between store and read (also by ops that write a vreg other than their dest).
4. The forwarded value equals what the read makes of the bytes: width, narrowing, extension, 64-bit halves, int/float pun, merged constants.
5. The state at a block start is the state of all its predecessors: pred_count and is_jump_target count every way in (JUMP, JUMPIF, switch, asm goto, IJUMP); a join keeps only entries common to both.
6. The slot is not reachable by an escaped address at the read (addrtaken, earliest_lea_idx, loops, frame object extent, yasc facts).
7. A store is NOPed only when nothing else reads its bytes (direct, overlapping, through an alias), and no runtime-indexed access exists.
8. Volatile accesses are never answered from a store.
9. Entry table and snapshot sizes are bounded (nstores, SL_FWD_MAX_INSNS).

**Checked by.**
1. 3519-3657 (exact, lower, higher overlap, complex), 3253-3298 (STORE_INDEXED), 3460-3469 (unknown pointer store), 1820-1841 and 1961-1982 (slot written by op or call), 1850-1857, 1889-1957 (calls). Partial merges 3542-3554 and 3595-3612 mutate the entry and stamp the new store index.
2. NOTHING for a TEMP (line 1238 only checks `tmp_pos <= max_tmp`; a VAR is checked by `var_def_count == 1`): hit, sl-forward-lea-map-temp-defined-twice.md.
3. 3933-3963 (dest of any op, also a LOAD into a VAR, a call result 1996-2006); trackers 2540, 2693, 2771, 2870, 3008, 3395. NOTHING for a vreg written as a side effect of an op without it as dest (LOAD_POSTINC, STORE_POSTINC base): the pass never saw such an op before it (see Tried).
4. LOAD path: 2173-2526 (width table, FORWARD-MASK, NARROW-VAL, NARROW-MASK, SAME-WIDTH-MASK, HI, COMBINE64, SUBBYTE). TEST_ZERO 2994-3015: NOTHING for the width of the value (hit, sl-forward-test-zero-forwards-unmasked-store.md). ALU/CMP vreg forward 3115-3128: compares btypes only, never ran in my programs (open). STORE source 3381-3403: btype equality only; the new entry's value is cut at the next read by the LOAD path.
5. 1048-1118 (jump/asm goto/switch counted, fall-through 1100-1106), 1716-1814 (join, reset), 1683-1696 (snapshot). IJUMP targets: NOTHING, known: docs/bugs/sl-forward-computed-goto-label.md (not tried again).
6. 1544-1573 (loop pull-back of earliest_lea_idx), 1889-1941, 1582-1599.
7. 4000-4100 (readers by offset, overlap, alias, MLA accumulator, STORE dest), 3987-3999 (runtime-indexed access disables the DSE).
8. 2053, 3038 (not for TEST_ZERO: a volatile TEST_ZERO operand is read from the slot, not tested here: not tried).
9. 1041-1042, 1129-1142, 3300, 3660.

**Tried.**
- Condition 4, narrow struct fields stored from `x + i` and read as signed/unsigned char/short in ALU, CMP, AND, `<`: `out/p1.c` same (ALU lines 3109-3128 did not run).
- Condition 4, TEST_ZERO of signed/unsigned char/short fields, `&&`, `while`: `out/q1.c`: only the signed char `if (s.a)` hit (reported); unsigned and short same.
- Condition 4, 64-bit and sub-word views of unions with constant stores and byte/half overwrites (merge, cross-merge, HI, COMBINE64, SUBBYTE): `out/p2.c`, `out/v1.c`, `out/u1.c` same in this pass; p2 g2 and u1 a1/a3 hit in other passes (reported).
- Condition 4, int<->float and long long<->double puns, partial constant overwrites of float and double slots: `out/s1.c`, `out/v1.c` same.
- Condition 3, vreg written by a post-increment (`*p++` after `t.q = p`): `out/q4.c` same (no POSTINC op reached the pass; condition stays unattacked).
- Condition 2 for VARs and single-definition TEMPs in `p = c ? &x[0] : &y[0]` (`out/q3.c` m3, m5, m6): same.
- Condition 5: diamond, loop with forward and back edges, snapshot overwrite by a second jump: read only, no program (all paths reset or keep a conservative state by the code read).

**Open.**
- The code ran 540-750 of 1815 lines per program; not run in any: LOAD_INDEXED forwarding 2823-2946, ALU forward 3022-3232, STORE-source forward 3340-3419, FORWARD-PUN 2216-2279, snapshot/join intersection 1722-1779, yasc facts 1575-1600, DSE by alias.
- ALU/CMP vreg forward (3115-3128) is the TEST_ZERO bug's twin (no narrowing of the stored vreg); no program reached it.
- A narrow stored vreg through the STORE-source forward (3381-3403) or the LOAD_INDEXED forward is not shown wrong or right.
- out/r_m4.c is wrong before sl_forward (suspected lea_fold, not isolated); out/p2c.c is wrong in ssa:load_cse and a second pass not isolated.
- Computed-goto labels: known bug, not re-attacked.
- 2026-12-04 (Claude Opus 5.5): body changed (6ed31110f8 -> 5f17cc2924) by ed35e0e094: the `__name` helper test also asks `ir_opt_sym_is_library_helper`; conditions above unaffected.
- 2026-12-04 (Claude Opus 5.5): `load-cse-wide-load-after-byte-store.md` closed: fixed by 2bb900ba01; its test bug_load_cse_wide_after_byte_store.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition. Left over: line 1847 (STORE_INDEXED onto a StackLoc base with a constant index) still invalidates with dest's width, a word: more than needed for a byte/halfword store (safe), less for an 8-byte store; no 8-byte STORE_INDEXED onto a StackLoc reached it (mem_inline's copies were word stores through a TEMP base).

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

## `sl_fwd_callee_is_pure`

- hash: 80ba021289
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when a direct callee is PURE or CONST, so sl_forward keeps its tracked stores valid across the call.

**Needs.**  1. The callee writes no memory the caller tracks (globals, addr-taken locals, memory behind pointers).
2. The Sym is the callee that actually runs (weak, alias, redeclaration).
3. The verdict (attribute, library table, inferred, cached) is sound.

**Checked by.**  1. func_purity.c: tcc_ir_infer_func_purity (any STORE/STORE_INDEXED/STORE_POSTINC whose dest is not STACKOFF makes it IMPURE; asm, BLOCK_COPY, indirect call, volatile -> IMPURE); sl_forward.c:38-39.
2. NOTHING here: only a.weak is checked in inference; alias is not looked at. A `pure` attribute is trusted as written.
3. func_purity.c: tcc_ir_get_func_purity.

**Tried.**  2/3: p3-p6 (writer callee: bitfield, __atomic_store_n, struct member, plain), p1/p2 (reader callee, store before and after) all agree at every level. __sync_fetch_and_add is undefined at -O0 in this runtime (judge error).

**Open.**  Alias of an impure function declared pure; an inferred-PURE function that writes through a STACKOFF dest which is not the callee's own frame; an sret writer.

## `sl_fwd_value_within_bits`

- hash: fa1eb2cc00
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the bits of a 32-bit value at or above BITS are provably zero (constant, AND with a small mask, or a narrower unsigned LOAD/ASSIGN), judged from its single definition.

**Needs.**  1. BITS in 1..31 and the value is 32-bit.
2. The vreg has exactly one definition and it is the value stored.
3. An AND mask operand is a real constant.
4. For ASSIGN/LOAD, the source's unsigned narrow btype means the register really holds the zero-extended value.

**Checked by.**  1. line 187.
2. lines 196-206 count defs that have a dest and are not lval stores; ops that define a vreg through a second output (LOAD_POSTINC base, UMULL high half) are not counted.
3. lines 212-216: irop_is_immediate and !irop_is_sym are tested, is_lval of the mask operand is not.
4. lines 221-224 test is_unsigned and btype of the source operand.

**Tried.**  n1 (AND-free narrow stores to struct fields from casts and from a char-returning call), n2 (narrow array elements), n3 (AND masks, in a loop, both signs) all agree. The ASSIGN path ran (lines 218-224), the AND path ran in n3 (lines 211-213), the second-def and immediate paths did not.

**Open.**  A vreg with a hidden second definition through a second-output op; an AND whose mask operand is a lval immediate (absolute address); an ASSIGN from an operand typed u8 that was never truncated.

## `sl_fwd_narrow_read_keeps`

- hash: e3937d1c75
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 when a BITS-wide read, signed unless IS_UNSIGNED, of a store of OP gives OP back (zero high bits, or a narrow load whose extension the read repeats).

**Needs.**  1. Same single-definition requirement as sl_fwd_value_within_bits.
2. For a LOAD/LOAD_INDEXED definition the access width and signedness are those of the operand read (the dest for LOAD_INDEXED).
3. Signed narrow into unsigned read is rejected, unsigned equal-width into signed read is rejected.

**Checked by.**  1. lines 240-251.
2. line 255.
3. lines 259-261 (ab<bits, or ab==bits and unsigned read; signed load only into signed read).

**Tried.**  Before the rework did not reach it: n1/n2/n3 and o1.c (verifier: narrow local arrays filled and summed by 4-trip loops, short/signed char/unsigned char, from casts and from narrow loads) never ran the LOAD_INDEXED forward path (judge: narrow_read_keeps did not run); the dumps of two more drafts showed no LOAD_INDEXED off a LEA temp with a constant index before sl_forward. The rules were read by hand for the u8/s8/u16/s16 combinations and match the stated comment. Rework 2026-12-10 (claude-opus-5-5): lea_fold (function_pipeline.c:105) turns every `T <- Addr[slot]; LOAD_INDEXED T,#k` into a direct slot LOAD before the pre-RA sl_forward, so the branch needs `// flags: -fno-lea-fold`: rw5.c (memcpy of 1/2 bytes from a struct field, mem_inline.c:570 emits LOAD_INDEXED off the `&s.f` temp; stored values an ADD, a MUL, narrow u8/u16/s8 loads) ran 20 of 25 lines (not 236, 239, 245, 249, 258), rw6.c (small struct copies of short / signed char / unsigned char fields) ran 15 of 25; both same at every level. Without the flag (memcpy, struct copy, constant-trip loops over narrow local arrays) it did not run.

**Open.**  The early `return 1` for a value within bits (236), the non-vreg/64-bit exit (239) and the multiple-definition exit (249) did not run; a LOAD_INDEXED definition of the stored vreg (255) was read, not shown to differ. Under default flags the branch is only reached when lea_fold leaves the LEA temp (or from the post-unroll sl_forward, regalloc_entry.c:2770); not found.

## `sl_fwd_width_overlap`

- hash: 922e56f695
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when an operand reads a byte range that includes a byte of the tracked store, used to keep the store alive in the post-pass DSE.

**Needs.**  1. Every operand width is known: scalar 4, 64-bit and double 8, struct 1024, complex twice that.
2. A reader starting inside the store counts.
3. Reader and store belong to the same frame object (sym).

**Checked by.**  1. lines 359-366.
2. lines 355-356.
3. line 352 compares sym.

**Tried.**  a1/a2 (a 64-bit store with a byte read via pointer, a read at a lower address, container_of pattern) reach only the head of the function; lines 354-368 not run in any of the 13 programs.

**Open.**  A vector/long double/16-byte btype not in the width list; reads at a lower offset through a computed pointer (only sl_fwd_addr_alias covers those, and only when the LEA base is at or below the store).

## `sl_fwd_addr_alias`

- hash: 0a3fc195fb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when an operand is a non-lval local address at or below the store offset within 1024 bytes, so the store may be read through that pointer.

**Needs.**  1. Any address-of operand at a higher offset cannot reach the store.
2. 1024 bytes is the largest object reached from a base.
3. Same sym.

**Checked by.**  1. NOTHING: a pointer to &s.c that is indexed negatively (container_of) reaches below its base_off, and base_off > d->off returns 0. Not shown to break: tried a1/a2.
2. line 381 (hard limit).
3. line 378.

**Tried.**  1: a1 (back(&s.c), pb[-1]) and a2 (rd(&s.c,-4)) agree at all levels; the sym compare ran but lines 380-382 never did, so the store may not have been deleted at all.

**Open.**  Objects larger than 1024 bytes; the DSE case where the forwarded store is deleted and the only reader holds the address of a later member.

## `ir_has_stack_arg_variadic_call`

- hash: cde01928f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the function has a direct variadic call with more than 4 args, in which case sl_forward bails.

**Needs.**  1. A call to a variadic function through a pointer or an unknown callee is also unsafe.

**Checked by.**  1. NOTHING: an indirect variadic call (callee sym NULL) is skipped at line 397.

**Tried.**  Not tried: indirect variadic call with >4 args through a function pointer while a store is tracked. The function is a predicate whose 'no' is unsafe, so this is the one open condition.

**Open.**  Indirect variadic call with stack args; the sl_forward call-handling clears addr-taken entries anyway (calls invalidate), so the effect may be nil.

## `sl_snap_slot`

- hash: 27d682585a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Binary search of T in a sorted int array; -1 if absent.

**Needs.**  none beyond the types

**Checked by.**  Trivial.

**Tried.**  none

**Open.**  The caller at line 1686 indexes snaps[slot] without a -1 check; every jtarget there is in the array by construction (not verified).

## `tcc_ir_opt_sl_forward`

- hash: d401a5c9d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pass wrapper: skips when the pass is disabled, otherwise runs the timed body.

**Needs.**  none beyond the types

**Checked by.**  Trivial.

**Tried.**  none

**Open.**  nothing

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

## `yf_temp_ok`

- hash: 1879d1536e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when every use of temp T keeps the address inside the object (depth <= 4).

**Needs.**  1. Every use is classified by yf_use_ok.
2. Depth limit is conservative (0).
3. Use lists are complete.

**Checked by.**  1. line 513.
2. line 505.
3. yf_classify counting sort (not in this group).

**Tried.**  Not run.

**Open.**  unreachable: the yf group runs only when ir->yf_calls is set, by tcc_ir_yf_note_call (call.c:1594: yasc_facts && strict_lifetime && optimize); strict_lifetime is set only by tcc_safe_defaults (libtcc.c:3958, returns at once under -ccompat) or yasc_file_enter for a .yc file (libtcc.c:2466); the judge compiles .c with -ccompat, and `#pragma yasc` (pp_yasc_file, tccpp.c:4559) does not set it.

## `yf_use_ok`

- hash: 72a8741610
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when operand K of instruction J keeps the object's address inside: lval deref, indexed base, compare, a no-escape call argument (recording writes), or a copy/constant-offset into another OK temp.

**Needs.**  1. An address used as a value in any other way (stored, returned, passed to an escaping parameter, added with a non-constant) returns 0.
2. A non-readonly call argument records a write range of the whole object.
3. A constant offset stays in the object.

**Checked by.**  1. line 564 default 0; line 559 requires an immediate non-sym other operand.
2. lines 543-548.
3. NOTHING: offsets are not compared with the object's size (UB to go outside).

**Tried.**  Not run.

**Open.**  unreachable: the yf group runs only when ir->yf_calls is set, by tcc_ir_yf_note_call (call.c:1594: yasc_facts && strict_lifetime && optimize); strict_lifetime is set only by tcc_safe_defaults (libtcc.c:3958, returns at once under -ccompat) or yasc_file_enter for a .yc file (libtcc.c:2466); the judge compiles .c with -ccompat, and `#pragma yasc` (pp_yasc_file, tccpp.c:4559) does not set it.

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

## `gsl_btype_bytes`

- hash: 4c0d0d52e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Byte width of a global access by btype; 16 for anything unknown (STRUCT, etc.).

**Needs.**  1. The result is >= the real bytes touched, since it bounds the overlap kill at 4301/4305.

**Checked by.**  1. Scalar cases exact; default 16 covers INT128-like/vector shapes. A STRUCT-btype STORE to a global larger than 16 bytes would be under-counted (NOTHING for that shape), but struct assignment lowers to a memcpy call / BLOCK_COPY, which clear all entries (a1.c).

**Tried.**  a1.c (G.a[9]=v; G=H; struct of 40 bytes): same. e1.c: same.

**Open.**  Whether any path emits a plain STORE with STRUCT btype to a global with size > 16.

## `tcc_ir_opt_global_sl_fwd`

- hash: efc3049d21
- status: draft
- report: global-sl-fwd-ignores-alias-symbol.md, global-sl-fwd-misses-switch-table-targets.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Thin wrapper (pass switch + timing) around the BB-local global store-to-load forwarder `..._timed`, which replaces lval GlobalSym reads by the stored TEMP vreg or constant (the real deciding body; reviewed here).

**Needs.**  1. A tracked entry is dropped at every join, after JUMP/return, and at anything that may write the global: calls (unless pure), pointer stores, indexed/postinc stores, BLOCK_COPY, asm, other MEM_WRITE ops.
2. A store kills every overlapping entry whatever width/offset.
3. Entry dropped when its value vreg is redefined.
4. Volatile accesses are neither tracked nor forwarded.
5. Forwarded value has the load's btype and equals the stored bytes (btype equal, INT32/INT64 only).
6. Other names of the same object (alias) are the same entry.
7. Every label is a join (jump, switch table, computed goto).

**Checked by.**  1. lines 4206-4227, 4284-4308, 4390-4408. 2. 4298-4310 (gsl_btype_bytes). 3. 4411-4424 (but a FUNCCALLVAL to a pure callee `continue`s at 4227 before this scan: NOTHING, only matters if a TEMP is defined twice in straight line, not constructed). 4. 4242, 4311-4322. 5. 4250-4251, 4329-4331, 4357-4360. 6. NOTHING: known report global-sl-fwd-ignores-alias-symbol.md. 7. 4189-4199 and is_jump_target for JUMP/JUMPIF; switch tables: NOTHING (known report global-sl-fwd-misses-switch-table-targets.md); IJUMP functions skipped at 4173.

**Tried.**  b1.c, b2.c: static callees that write globals/arrays/through a maybe-pointer, conditional call: same. e1.c: >16 entries, pointer stores overlapping, partial-word stores through casts: same. a3.c: 64-bit unsigned/signed immediates: same. c1.c: RMW forms; no non-STORE op carries an lval global dest. a2.c (asm-label alias): unclean (hosts disagree), not retried since it is the known alias report.

**Open.**  Double definition of a stored TEMP by a pure call (4227 skips the redefinition scan); STRUCT-btype store >16 bytes; the 16-entry table full path only lightly exercised.

## `sl_fwd_narrow_demand_only`

- hash: c9ffb1488f
- status: draft
- report: sl-fwd-narrow-demand-ignores-jumpif.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if every reachable use of `target_vr` (and of `AND`/`OR`/`XOR`/`ASSIGN` destinations it feeds) from `start_idx` needs only the low `load_bits` bits.

**Needs.**
1. Every instruction reading `target_vr` (including as a `STORE_INDEXED` index or `STORE` pointer dest) is handled and checked for narrow demand.
2. Control cannot leave the straight-line scan to another block where `target_vr` (or a derived `dst_vr`) is read wider than `load_bits` (`JUMPIF`, `JUMP`, `RETURNVALUE`, `SWITCH_TABLE`, `IJUMP`, `is_jump_target`).
3. At least one narrow use is seen before any redefinition or exit (returning 0 when unused).
4. Recursive chains (`AND`, `OR`, `XOR`, `ASSIGN`) terminate and only accept non-lvalue vreg destinations whose uses are likewise narrow.
5. `AND` masks fit within `mask_lim` (`(1u << load_bits) - 1`).

**Checked by.**
1. Lines 62-77 check `src1`, `src2`, `MLA` accum; lines 126-127 check `src1 == target_vr` for `STORE*` — NOTHING checks `STORE_INDEXED` `src2` (index) or `STORE` `dest` lval when `src1 == target_vr` too, nor other `tcc_ir_op_is_mac` accumulators.
2. Line 57 stops at `i > start_idx && q->is_jump_target`; lines 88-93 stop at `JUMP`/`RETURNVOID` — NOTHING stops at `JUMPIF` (when `!reads_target`), `RETURNVALUE`, `SWITCH_TABLE`, or `IJUMP`, and `JUMP`/`RETURNVOID` return 1 on `found_use` without checking liveness at the jump target (`sl-fwd-narrow-demand-ignores-jumpif.md`).
3. Lines 51, 92, 98, 133 (`found_use ? 1 : 0`), line 57 (`return 0` at `is_jump_target`).
4. Line 47 (`depth > 6`); lines 140-144, 151-155, 160-164 — NOTHING checks `!tcc_ir_op_dest_is_lval` or `!irop_is_64bit` on `AND`/`OR`/`XOR`/`ASSIGN` `dst_vr`.
5. Lines 134-138 (`src2_is_imm`, `(imm & ~mask_lim) == 0`).

**Tried.**
- `out/t13_sl_narrow_hit.c`: `hit` at -O1/-O2/-Os (`test_or_jump_out`: `sl_fwd_narrow_demand_only` skipped `JUMPIF` and returned 1 at `JUMP`, forwarding `0x12345` unmasked while taken `JUMPIF` returned `0x12345` instead of `0x2345`; `sl-fwd-narrow-demand-ignores-jumpif.md`).
- `out/t01_sl_narrow_jumpif.c`: `hit` at -O1/-O2/-Os in `entry_store` (`entry-store-narrow-const-untruncated.md`); `same` with `TCC_DISABLE_PASS=entry_store`.
- `out/t02_sl_narrow_idx_store.c`, `out/t05_sl_narrow_not_entry.c`, `out/t09_sl_narrow_direct.c`: `same` (42/85 lines covered in `t02`, 40/85 in `t09`; `VAR` loads/stores emitted `SHL`/`SHR` or `LOAD` before `STORE_INDEXED`, hitting `default: return 0`).

**Open.**
`STORE_INDEXED` with `src1 == src2 == target_vr` and non-lval `dst_vr` checks in `AND`/`OR`/`XOR`/`ASSIGN` were not reached because frontend expressions emitted `LOAD`/`SHL`/`SHR` into `VAR`s ahead of the index/dest; needs an IR pattern where a single `TEMP` feeds both `src1` and `src2` of `STORE_INDEXED`.

## `sl_fwd_all_uses_self_narrowing`

- hash: e99aed04d1
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `value_vr` has at least one read and every read of `value_vr` anywhere in the function is an `AND` with an immediate mask fitting in `load_bits` or a 32-bit `SHL` by at least `32 - load_bits`.

**Needs.**
1. `value_vr >= 0`, `0 < load_bits < 32`, and caller (`sl_forward.c:2337`) only uses it for a single-definition `TEMP` from a `<= 32`-bit integer store to a `<= 16`-bit load.
2. Every instruction reading `value_vr` (including `src1`, `src2`, `tcc_ir_op_is_mac` accum, and `dest` lval pointers) is visited.
3. For `AND`, it is 32-bit, the other operand is a plain non-symbol immediate fitting in `(1u << load_bits) - 1`, and `value_vr` is read as a value (not dereferenced via `is_lval`/`llocal`).
4. For `SHL`, `value_vr` is `src1` (not `src2`), read as a value (not dereferenced), 32-bit, and shift amount is a plain immediate `>= 32 - load_bits`.
5. At least one read exists (`found == 1`).

**Checked by.**
1. Line 275 (`value_vr < 0 || load_bits <= 0 || load_bits >= 32`); `sl_forward.c:2330-2337`.
2. Lines 287-292 check `has_src1`, `has_src2`, `TCCIR_OP_MLA` accum — NOTHING checks `dest` lval (`*value_vr = ...`) or non-`MLA` `tcc_ir_op_is_mac` accumulators (`UMAAL`).
3. Lines 300-313 check `!irop_is_64bit(dest)`, `irop_is_immediate && !irop_is_sym`, `(m & ~mask_lim) == 0` — NOTHING checks `!a.is_lval && !irop_is_llocal(a)` (or `b`).
4. Lines 319-327 check `src1 == value_vr`, `src2_is_imm && !src2_is_sym`, `!irop_is_64bit(dest/src1)`, `sh >= 32 - load_bits` — NOTHING checks `!src1_is_lval && !src1_is_llocal`.
5. Line 334 (`return found`).

**Tried.**
- `out/t03_sl_self_narrow.c` (31/45 lines), `out/t24_sl_self_narrow_all.c`, `out/t30_sl_self_narrow_attack.c`: `same`; `*(volatile uint8_t *)(base + (uintptr_t)v) = 1` + `v & 0xff`, `SHL #24/#31`, negative masks, 64-bit `AND`, and unused `v` all produced identical outputs because casting `uint8_t` to pointer/`uint64_t` emitted an extending `ZEXT`/`ADD` that failed the self-narrowing check.

**Open.**
`sl_forward.c:2338` breaks before the `addr_vr` stale-tracker check (`sl_forward.c:2529`), though `load_via_lea` / `addr_vr` is already constrained for non-local loads; `dest` lval and `is_lval` in `AND`/`SHL` remain latent on raw IR without an intervening `ZEXT`/`ASSIGN`.
