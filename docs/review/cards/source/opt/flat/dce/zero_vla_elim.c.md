# source/opt/flat/dce/zero_vla_elim.c

## `tcc_ir_opt_zero_vla_elim`

- hash: 51123af650
- status: draft
- report: zero-vla-narrow-store-taken-for-zero.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  It returns 1 when it rewrote anything: it turns into `NOP` every `VLA_ALLOC` whose size
operand it takes to be 0, and every `VLA_SP_SAVE` whose slot nothing reads, and every
`VLA_SP_SAVE`/`VLA_SP_RESTORE` pair with no `VLA_ALLOC` between them.

**Needs.**

1. The function has at least one instruction, or nothing is rewritten.
2. The function has no indirect jump, no setjmp/longjmp and no inline asm, so that no control-flow edge and no memory write is invisible to the two linear scans.
3. Every `VLA_ALLOC` it drops allocates 0 bytes at run time.
4. The size operand, when an immediate, is an integer constant whose whole value is 0.
5. When the size operand is a frame slot: the store the backward scan finds is the one that fixes the slot's value at the alloc — it dominates the alloc and no other write reaches it.
6. That store writes the whole width the alloc's size operand reads.
7. No op between that store and the alloc can write the slot: calls, indexed stores and block copies stop the scan, and a plain store through a pointer must not be able to reach the slot either.
8. A `VLA_ALLOC` has no effect other than moving SP — in particular it does not itself store the base pointer, and it cannot trap or probe the stack for size 0.
9. Dropping every `VLA_ALLOC` of a function leaves the rest of it right: nothing else moves SP at run time, or the frame pointer is forced anyway.
10. A lone `VLA_SP_SAVE` it drops has no reader at all — not in this function's IR and not in any other function's (a nested function reads the parent's slots through the static chain).
11. Every read of a saved-SP slot shows up in src1, src2, dest, or the 4th operand of an op that exists when this pass runs.
12. For a pair it drops, SP does not change between the save and the restore: every SP-changing op in that window is a `VLA_ALLOC`.
13. The pair's restore is the slot's only reader and nothing else writes the slot.
14. The save precedes its restore in index order, and the index window between them is the region that runs between them.
15. Turning an op into a `NOP` changes no frame object and no later pass's assumption.

**Checked by.**

1. `zero_vla_elim.c:27-29`.
2. `zero_vla_elim.c:31-32` (`ir_opt_fn_features`).
3. Lines 46-49 for an immediate, lines 50-78 for a slot; the slot case fails — see the report.
4. NOTHING. `irop_is_immediate` accepts `IROP_TAG_F32`/`IROP_TAG_F64` and `irop_get_imm64_ex` returns their raw bits (`ir/tccir_operand.c:1817`, `:1849`); the pass does not check that the size operand is an integer.
5. NOTHING. Lines 53-77 walk back over every op, stopping at no label, no jump and no block boundary.
6. NOTHING. Line 66 tests only "the store's source is the immediate 0"; the store's width is never read. Reported.
7. Lines 74-76 stop the scan at `FUNCCALLVOID`, `FUNCCALLVAL`, `STORE_INDEXED` and `BLOCK_COPY`; a plain `STORE` through a pointer (`dest` a deref vreg) is not in that list — NOTHING for it.
8. `ir/gen/config.c:85` gives `VLA_ALLOC` no dest, and the base pointer comes from the `VLA_SP_SAVE` that follows it (`frontend/gen/init/alloc.c:1159-1174`, `frontend/gen/builtin/fp.c:68-79`).
9. NOTHING. The pass never looks at what else moves SP; it relies on the front end's `force_frame_pointer` (`alloc.c:1117`, `fp.c:57`) and on `VLA_ALLOC` being the only run-time SP mover (`ir/codegen.c:4083-4087` sets `func_dynamic_sp` from it).
10. NOTHING. Lines 141-194 scan only this function's instructions.
11. Lines 172-192 read src1, src2, dest and MLA's accumulator. `UMAAL`, `SMLABB`/`SMLABT`/`SMLATB`/`SMLATT`, `FMA`, `FMS` and `FNMS` also keep a source at pool[+3], but they are only built in the register-allocation phase (`opt/ra/{umaal,smulxy,fma}_fusion.c`), and this pass runs in the flat late cleanup, before it (`opt/engine/pipeline_table.c:183` against `:212`).
12. Lines 208-217, but only `VLA_ALLOC` is looked for; every other SP mover is unchecked — NOTHING for it.
13. Lines 149-169 and 196-197.
14. NOTHING. Nothing checks `restore_idx > i`; the window loop simply does not run when the restore comes first.
15. Nothing to check: `NOP` is not a frame object and `tcc_ir_opt_compact_nops` is the only consumer.

**Tried.**

4. Not run: a VLA size and an `alloca` size have integer type in C and tcc converts them, so an F32/F64 size operand is not reachable from a valid program. The gap stays open in the code, not in a program.
5. `out/pB_label.c` and `out/b3_loop_cont.c` put a label and a diamond between the size store and the alloc: same. For a VLA the size operand is a hidden temp written immediately before the alloc, so no label can get between; `out/d1_alloca_label.c` made the size a plain local and it stayed a VAR vreg, which the pass does not scan.
7. `out/pC_ptrstore.c` writes the size through a pointer: same. The scanned slot is a compiler hidden slot for a VLA, and for `alloca` the size is a user object whose address must escape before it is written indirectly — the operand then is a vreg.
9. Read the tree: `VLA_ALLOC` is the only op that moves SP at run time (`CALLSEQ_BEGIN`/`CALLSEQ_END` are never emitted, and `alloca` is routed to `__builtin_alloca`). `out/q4_alloca_mix.c`, `out/b4_alloca_nested.c` and `out/c5_zero_alloca.c` mix `alloca` with VLAs and show no other SP mover; not judged, because a zero-size VLA is rejected by the judge's UBSan build.
10. `out/r2_nested_only.c`: the pass does turn the VLA base `VLA_SP_SAVE` into a `NOP` although a nested function reads the slot through the static chain, and `out/r1_nested_ptr.c` keeps it once the parent itself reads the base. No judged program: clang rejects GNU nested functions (`rejected`).
12. `out/q6_label.c`, `out/b3_loop_cont.c` and `out/b5_switch.c`: the front end emits a `VLA_SP_RESTORE` at every label and every goto, so a second restore makes the pass leave the pair alone. The pairs it did drop (`out/q2_unused_vla.c`, `out/c3_zero_inner.c`) had their alloc already removed and their restore after their save.
14. Same programs as 12; no pair with a restore before its save was found, so the empty window was never taken.

**Open.**

- `out/r2_nested_only.c`: the lone-save test does not see a reader in another function. It is wrong for GNU nested functions, but no program the judge accepts can show it.
- `out/c1_zero_only.c`: the locorig pair is not removed although part 1 removed the only alloc in its window and nothing else reads or writes the slot. I did not find out why; it is conservative, so no wrong code, but the pair logic may be doing less than it thinks.
- The immediate test accepts a float immediate (need 4), and the backward scan does not stop at a plain store through a pointer (need 7) or at a label (need 5); none of the three is reachable from a program the judge accepts.
- A zero-size VLA is undefined behaviour and the judge's UBSan build rejects it, so part 1 could only be exercised through `__builtin_alloca`, whose size operand is the user's expression. The VLA path's hidden size slot is always written by a full-width store right before the alloc, which is why the width bug needs `alloca`.
- All 229 lines were reviewed; the interaction with `dead_vla_struct` and `alloca_load_fwd` was read only through the IR dumps.
