/* x86_64 backend: neutral answers to the ARM-only hooks (docs/plans/x86_64_target.md).
 *
 * The generic code asks the backend about optimisations that exist only on
 * Thumb (outlining, literal pools, cbz, predication, ldrd/strd pairing, the
 * rodata anchor, the size rehearsal "dry run", per-instruction caches).  Here
 * every one answers "not done" / does nothing.  Plan: move these defaults into
 * generic code so a backend implements only what it has.
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */
#include "tcc.h"

int tcc_gen_machine_ands_is_direct(MachineOperand src2)
{
  (void)src2;
  return 0;
}

void tcc_gen_machine_branch_opt_analyze(uint32_t *ir_to_code_mapping, int mapping_size)
{
  (void)ir_to_code_mapping;
  (void)mapping_size;
}

void tcc_gen_machine_branch_opt_init(void)
{
}

int tcc_gen_machine_calls_reload_r9(struct TCCIRState *ir)
{
  (void)ir;
  return 0;
}

int tcc_gen_machine_can_predicate_alu(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op)
{
  (void)src1;
  (void)src2;
  (void)dest;
  (void)op;
  return 0;
}

void tcc_gen_machine_cas_branch_offer(MachineOperand lhs, MachineOperand rhs, int cond, int target_ir, int cmp_ir)
{
  (void)lhs;
  (void)rhs;
  (void)cond;
  (void)target_ir;
  (void)cmp_ir;
}

int tcc_gen_machine_cas_branch_taken(int *branch_addr)
{
  (void)branch_addr;
  return 0;
}

int tcc_gen_machine_cbz_forward_ok(int32_t target_ir, int current_ir_idx)
{
  (void)target_ir;
  (void)current_ir_idx;
  return 0;
}

int tcc_gen_machine_cbz_jump_mop(int rn, int nonzero, int32_t target_ir, int ir_idx)
{
  (void)rn;
  (void)nonzero;
  (void)target_ir;
  (void)ir_idx;
  return 0;
}

int tcc_gen_machine_const_needs_pool(int32_t value)
{
  (void)value;
  return 0;
}

int tcc_gen_machine_alu_takes_imm(int op, int32_t value)
{
  (void)op;
  (void)value;
  return 0;
}


int tcc_gen_machine_dry_run_get_lr_push_count(void)
{
  return 0;
}

int tcc_gen_machine_dry_run_get_max_nested_saves(void)
{
  return 0;
}

uint32_t tcc_gen_machine_dry_run_get_prolog_pushes_used(void)
{
  return 0;
}

int tcc_gen_machine_dry_run_get_scratch_push_count(void)
{
  return 0;
}

uint32_t tcc_gen_machine_dry_run_get_scratch_regs_pushed(void)
{
  return 0;
}


void tcc_gen_machine_dry_run_set_prolog_pushes(uint32_t regs)
{
  (void)regs;
}

void tcc_gen_machine_dry_run_set_rehearsal(int on)
{
  (void)on;
}


void tcc_gen_machine_end_instruction(void)
{
}

void tcc_gen_machine_frame_word_pair_set_enabled(int enabled)
{
  (void)enabled;
}

void tcc_gen_machine_imm_cache_invalidate_live(uint32_t live_mask)
{
  (void)live_mask;
}

void tcc_gen_machine_imm_cache_reset(void)
{
}

int tcc_gen_machine_insn_scratch_count(void)
{
  return 0;
}

uint32_t tcc_gen_machine_insn_scratch_exclude(void)
{
  return 0;
}

void tcc_gen_machine_insn_scratch_reset(void)
{
}

int tcc_gen_machine_insn_scratch_save_count(void)
{
  return 0;
}

uint16_t tcc_gen_machine_insn_scratch_saves_mask(void)
{
  return 0;
}

int tcc_gen_machine_interleaved_word_copy(int base, int32_t src_off, int32_t dst_off, int nwords, uint32_t word_regs, int start_idx, int end_idx)
{
  (void)base;
  (void)src_off;
  (void)dst_off;
  (void)nwords;
  (void)word_regs;
  (void)start_idx;
  (void)end_idx;
  return 0;
}

void tcc_gen_machine_mov_coalesce_reset(void)
{
}

void tcc_gen_machine_mov_equiv_reset(void)
{
}

int tcc_gen_machine_mul_const_add_fused_mop(MachineOperand mul_var, int64_t mul_const, MachineOperand mul_dest, MachineOperand add_base, MachineOperand add_dest)
{
  (void)mul_var;
  (void)mul_const;
  (void)mul_dest;
  (void)add_base;
  (void)add_dest;
  return 0;
}

int tcc_gen_machine_outline_analyze(struct TCCIRState *ir, const uint32_t *map, int end)
{
  (void)ir;
  (void)map;
  (void)end;
  return 0;
}

void tcc_gen_machine_outline_capture_begin(void)
{
}

void tcc_gen_machine_outline_capture_end(void)
{
}

int tcc_gen_machine_outline_enabled(void)
{
  return 0;
}

void tcc_gen_machine_outline_function_end(void)
{
}

void tcc_gen_machine_outline_op_end(int i)
{
  (void)i;
}

void tcc_gen_machine_outline_op_start(int i)
{
  (void)i;
}

void tcc_gen_machine_outline_reset(void)
{
}

int tcc_gen_machine_outline_suppressing(void)
{
  return 0;
}

int tcc_gen_machine_pad_could_widen(void)
{
  return 0;
}

void tcc_gen_machine_peepholes_set_enabled(int enabled)
{
  (void)enabled;
}

int tcc_gen_machine_pool_entries_total(void)
{
  return 0;
}

int tcc_gen_machine_pool_flushes_total(void)
{
  return 0;
}

int tcc_gen_machine_prolog_saved_lr(void)
{
  return 0;
}

int tcc_gen_machine_reg_block_copy(int src_base, int32_t src_off, int dst_base, int32_t dst_off, const int *regs, int nwords, int end_idx)
{
  (void)src_base;
  (void)src_off;
  (void)dst_base;
  (void)dst_off;
  (void)regs;
  (void)nwords;
  (void)end_idx;
  return 0;
}

void tcc_gen_machine_reserve_pool_bytes(int upcoming_bytes)
{
  (void)upcoming_bytes;
}

void tcc_gen_machine_reset_scratch_state(void)
{
}

uint32_t tcc_gen_machine_rodata_anchor_claim(uint64_t used_registers)
{
  (void)used_registers;
  return 0;
}

int tcc_gen_machine_rodata_anchor_get(void)
{
  return 0;
}

void tcc_gen_machine_rodata_anchor_reset(void)
{
}

void tcc_gen_machine_slot_self_copy_set_enabled(int enabled)
{
  (void)enabled;
}

int tcc_gen_machine_spill_block_copy_free(int32_t src_spill_off, int32_t dst_spill_off, int nwords, uint32_t also_free)
{
  (void)src_spill_off;
  (void)dst_spill_off;
  (void)nwords;
  (void)also_free;
  return 0;
}

void tcc_gen_machine_str_elide_set_enabled(int enabled)
{
  (void)enabled;
}

void tcc_gen_machine_strldr_cache_reset(void)
{
}

void tcc_gen_machine_strldr_cache_set_enabled(int enabled)
{
  (void)enabled;
}

int tcc_gen_machine_subs_eq_select_01(MachineOperand src1, MachineOperand src2, MachineOperand dest)
{
  (void)src1;
  (void)src2;
  (void)dest;
  return 0;
}

int tcc_gen_machine_try_ldrd_base(int reg1, int reg2, int base_reg, int32_t off)
{
  (void)reg1;
  (void)reg2;
  (void)base_reg;
  (void)off;
  return 0;
}

int tcc_gen_machine_try_ldrd_spill(int reg1, int32_t off1, int reg2, int32_t off2)
{
  (void)reg1;
  (void)off1;
  (void)reg2;
  (void)off2;
  return 0;
}

int tcc_gen_machine_try_strd_base(int reg1, int reg2, int base_reg, int32_t off)
{
  (void)reg1;
  (void)reg2;
  (void)base_reg;
  (void)off;
  return 0;
}

int tcc_gen_machine_try_strd_imm_base(int64_t val1, int64_t val2, int base_reg, int32_t off)
{
  (void)val1;
  (void)val2;
  (void)base_reg;
  (void)off;
  return 0;
}

int tcc_gen_machine_try_strd_imm_spill(int64_t val1, int64_t val2, int32_t off1, int32_t off2)
{
  (void)val1;
  (void)val2;
  (void)off1;
  (void)off2;
  return 0;
}

int tcc_gen_machine_try_strd_spill(int reg1, int32_t off1, int reg2, int32_t off2)
{
  (void)reg1;
  (void)off1;
  (void)reg2;
  (void)off2;
  return 0;
}

void tcc_gen_machine_widen_next_op(void)
{
}

int tcc_gen_machine_widen_next_op_done(void)
{
  return 0;
}

void tcc_ir_spill_cache_clear(SpillCache *cache)
{
  (void)cache;
}

void tcc_ir_spill_cache_invalidate_offset(SpillCache *cache, int offset)
{
  (void)cache;
  (void)offset;
}

void tcc_ir_spill_cache_invalidate_reg(SpillCache *cache, int reg)
{
  (void)cache;
  (void)reg;
}

int tcc_ir_spill_cache_lookup(SpillCache *cache, int offset)
{
  (void)cache;
  (void)offset;
  return -1;
}

void tcc_ir_spill_cache_record(SpillCache *cache, int reg, int offset)
{
  (void)cache;
  (void)reg;
  (void)offset;
}
