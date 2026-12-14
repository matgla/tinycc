# Rework of incomplete review cards 2026-12-10 19:47:12 (claude-opus-5-5)

USER 2026-12-10: the cards left incomplete, done again with the judge's new options; `unreachable` = no judge build can run the code (dead code, compiled out, by-design refusals).

| pack | outcome | card |
|---|---|---|
| arm_thumb_emit__tcc_machine_load_jmp_result_6 | 1 sections merged | complete (unreachable: tcc_machine_load_jmp_result: no caller in source/, only tcc.h:5141 and a unit test; thumb_exclude_mask_for_regs: its only caller (arm-thumb-alu.c:1225) needs a 64-bit destination half aliasing the other source half, which no allocation path produces: scratches exclude the dest/live source (alu.c:1044-1104, tccls.c:482), the linear scan keeps intervals ending at cur->start active and boundary reuse gives the exact pair (regalloc_scan.c:2181-2250), alive_share/copy_prop/retarget refuse held registers (regalloc_scan.c:1193, regalloc_post.c:716, 1129), move coalescing renames r0 only (regalloc_post.c:2010-2060), the phase-3 fixup skips 64-bit (codegen.c:1934)) |
| arm_thumb_gen__mach_release_all_15 | 1 sections merged | complete |
| arm_thumb_gen__tcc_gen_machine_mov_coalesce_reset_15 | 1 sections merged | complete |
| const_branch_fold__ra_eval_cmp_cond_4 | 2 sections merged | complete |
| const_call_fold__switch_sim_record_replay_6 | 2 sections merged | complete (unreachable: tcc_ir_simulate_switch_func: no caller in source/, dead code (the pass and irexec.c:1915 call tcc_ir_simulate_switch_func_ex)) |
| gens_fusion__rot_source_stable_5 | NEW docs/bugs/mla-fusion-long-store-back-matches-vregless-accum-and-dest.md; 1 sections merged | complete |
| load_cse__sstore_invalidate_overlap_15 | 1 sections merged | complete (unreachable: sstore_remove_base_var: load_cse.c:1967 needs a plain STORE into a non-lval VREG-tag VAR; VAR operands are STACKOFF (skipped at load_cse.c:1947), and the VREG-tag VARs of ra_promote_multidef_temps_to_vars (regalloc_entry.c:97) are renamed back to TEMPs by SSA, and no pre-SSA STORE has a non-lval TEMP dest) |
| regalloc_post__ra_count_copies_reaching_codegen_5 | 2 sections merged | complete (unreachable: ra_count_copies_reaching_codegen: called only under TCC_LOG_LS, compile-time 0 (support/log.h:37,74; regalloc_post.c:1894,2268)) |
| rmw_byte_clear__rmw_byte_clear_resolve_addr_4 | 1 sections merged | complete |
| ssa_opt_helpers__is_imm32_10 | 1 sections merged | complete |
| x86_64_asm__get_reg_shift_15 | 2 sections merged | complete |
| x86_64_gen__unsupported_15 | NEW docs/bugs/x86-64-nested-fn-captured-aggregate-not-implemented.md; 1 sections merged | complete |
| x86_64_neutral__tcc_gen_machine_reg_block_copy_15 | 2 sections merged | incomplete: tcc_gen_machine_try_ldrd_spill: not reached: rw3b.c (spilled loop-carried ints copied back to back into registers) did not run it, because x86_64 spill slots are 8 bytes (RA_GPR_SLOT, tccls.h:40), so the guard (codegen.c:6825-6861) needs two consecutive 32-bit ASSIGNs from 4-byte-apart frame operands (a StackLoc member slot, a VAR named at an offset, or a phi cycle temp), and no such ASSIGN pair was found; the body is a stub returning 0 |

## Still incomplete

- x86_64_neutral__tcc_gen_machine_reg_block_copy_15: INCOMPLETE (incomplete: tcc_gen_machine_try_ldrd_spill: not reached: rw3b.c (spilled loop-carried ints copied back to back into registers) did not run it, because x86_64 spill slots are 8 bytes (RA_GPR_SLOT, tccls.h:40), so the guard (codegen.c:6825-6861) needs two consecutive 32-bit ASSIGNs from 4-byte-apart frame operands (a StackLoc member slot, a VAR named at an offset, or a phi cycle temp), and no such ASSIGN pair was found; the body is a stub returning 0)
