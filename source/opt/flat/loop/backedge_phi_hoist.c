/*
 *  TCC IR - Back-edge phi-copy hoisting into an inverted latch branch
 *
 *  Copyright (c) 2025 Mateusz Stadnik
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

#define USING_GLOBALS

#include "ir.h"
#include "opt_engine.h"
#include "opt_du.h"
#include "opt_utils.h"
#include "opt_loop_utils.h"

/* Whether instruction Q reads VR. */
static int instr_reads_vreg(TCCIRState *ir, IRQuadCompact *q, int32_t vr)
{
  if (irop_config[q->op].has_src1 && tcc_ir_op_src1_vreg(ir, q) == vr)
    return 1;
  if (irop_config[q->op].has_src2 && tcc_ir_op_src2_vreg(ir, q) == vr)
    return 1;
  if (tcc_ir_op_is_mac(q->op) && tcc_ir_op_accum_vreg(ir, q) == vr)
    return 1;
  /* STORE-family and is_lval dests hold the address: a use, not a def */
  return irop_config[q->op].has_dest && tcc_ir_op_dest_vreg(ir, q) == vr &&
         (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC ||
          tcc_ir_op_dest_is_lval(ir, q));
}

/* Whether some path from instruction FROM reads VR before redefining it.  A
 * redefinition ends the value on its own path only: in a chain of `else if`
 * arms the next arm still reads it.  Control flow the walk does not follow
 * counts as a read. */
static int value_read_from(TCCIRState *ir, int from, int32_t vr)
{
  const int n = ir->next_instruction_index;
  uint8_t *seen = tcc_mallocz(n);
  int *work = tcc_malloc(sizeof(int) * n); /* one entry per instruction seen */
  int nwork = 0, found = 0;

  if (from < n)
    seen[from] = 1, work[nwork++] = from;
  while (nwork && !found) {
    const int k = work[--nwork];
    IRQuadCompact *q = &ir->compact_instructions[k];
    int next[2], nnext = 0;
    if (q->op == TCCIR_OP_JUMP)
      next[nnext++] = (int)tcc_ir_op_dest_imm32(ir, q);
    else if (q->op == TCCIR_OP_JUMPIF) {
      next[nnext++] = (int)tcc_ir_op_dest_imm32(ir, q);
      next[nnext++] = k + 1;
    } else {
      if (q->op != TCCIR_OP_NOP && instr_reads_vreg(ir, q, vr)) {
        found = 1;
        break;
      }
      if (q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID || q->op == TCCIR_OP_TRAP)
        continue;
      if (q->op == TCCIR_OP_SWITCH_LOAD || ir_op_has(q->op, IROP_ENDS_BLOCK)) {
        found = 1;
        break;
      }
      if (q->op != TCCIR_OP_NOP && irop_config[q->op].has_dest && tcc_ir_op_dest_vreg(ir, q) == vr)
        continue;
      next[nnext++] = k + 1;
    }
    for (int s = 0; s < nnext; s++)
      if (next[s] >= 0 && next[s] < n && !seen[next[s]])
        seen[next[s]] = 1, work[nwork++] = next[s];
  }
  tcc_free(work);
  tcc_free(seen);
  return found;
}

int tcc_ir_opt_backedge_phi_hoist(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  if (n < 4) return 0;

  int changes = 0;

  for (int i = 0; i < n - 2; i++) {
    IRQuadCompact *jif = &ir->compact_instructions[i];
    if (jif->op != TCCIR_OP_JUMPIF)
      continue;

    int exit_target = (int)tcc_ir_op_dest_imm32(ir, jif);
    int cond = (int)tcc_ir_op_get_src1(ir, jif).u.imm32;

    if (exit_target <= i)
      continue;

    int num_assigns = 0;
    for (int j = i + 1; j < n; j++) {
      IRQuadCompact *q = &ir->compact_instructions[j];
      if (q->op == TCCIR_OP_ASSIGN)
        num_assigns++;
      else
        break;
    }
    if (num_assigns == 0 || num_assigns > 8)
      continue;

    int jump_idx = i + 1 + num_assigns;
    if (jump_idx >= n)
      continue;
    IRQuadCompact *jmp = &ir->compact_instructions[jump_idx];
    if (jmp->op != TCCIR_OP_JUMP)
      continue;

    int body_target = (int)tcc_ir_op_dest_imm32(ir, jmp);
    if (body_target >= i)
      continue;

    /* The rewritten JUMPIF falls through to whatever follows the (NOPed)
     * JUMP, so exit_target must BE that fall-through: only NOPs may sit
     * between them.  Live code there (a switch's `case 2: JUMPIF -> X` over
     * the case-1 body, with the default arm looping back through these
     * copies) would run on the exit path and X's own path would be lost. */
    if (exit_target <= jump_idx)
      continue;
    {
      int fallthrough = 1;
      for (int k = jump_idx + 1; k < exit_target; k++) {
        if (ir->compact_instructions[k].op != TCCIR_OP_NOP) {
          fallthrough = 0;
          break;
        }
      }
      if (!fallthrough)
        continue;
    }

    if (i == 0)
      continue;
    IRQuadCompact *cmp_q = &ir->compact_instructions[i - 1];
    int32_t latch_v = -1; /* decrement_to_carry latch: CMP V,#K; SUB V,#K; JUMPIF */
    if (cmp_q->op == TCCIR_OP_SUB)
    {
      /* The fused latch's flag producer is the SUBS, with its CMP one op
       * further up; the hoisted copies land between the SUB and the JUMPIF,
       * where an ASSIGN's mov/ldr/str lowering preserves the SUBS' flags. */
      if (i < 2)
        continue;
      IRQuadCompact *sub_q = cmp_q;
      cmp_q = &ir->compact_instructions[i - 2];
      latch_v = tcc_ir_op_dest_vreg(ir, sub_q);
      if (cmp_q->op != TCCIR_OP_CMP || latch_v < 0 ||
          tcc_ir_op_src1_vreg(ir, cmp_q) != latch_v ||
          tcc_ir_op_src1_vreg(ir, sub_q) != latch_v ||
          !tcc_ir_op_src2_is_imm(ir, cmp_q) || !tcc_ir_op_src2_is_imm(ir, sub_q) ||
          tcc_ir_op_src2_imm(ir, cmp_q) != tcc_ir_op_src2_imm(ir, sub_q))
        continue;
    }
    else if (cmp_q->op != TCCIR_OP_CMP)
      continue;

    /* spilled operands lower to load/store sequences that disturb pending flags */
    int safe = 1;
    for (int j = 0; j < num_assigns && safe; j++) {
      IRQuadCompact *aq = &ir->compact_instructions[i + 1 + j];
      int32_t adst_vr = tcc_ir_op_dest_vreg(ir, aq);
      int32_t asrc_vr = tcc_ir_op_src1_vreg(ir, aq);

      if (adst_vr >= 0) {
        int spilled = 0;
        for (int k = 0; k < ir->ls.next_interval_index; k++) {
          if (ir->ls.intervals[k].vreg == (uint32_t)adst_vr) {
            if (ir->ls.intervals[k].stack_location != 0 || ir->ls.intervals[k].r0 < 0)
              spilled = 1;
            break;
          }
        }
        if (spilled) safe = 0;
      }
      if (safe && asrc_vr >= 0) {
        int spilled = 0;
        for (int k = 0; k < ir->ls.next_interval_index; k++) {
          if (ir->ls.intervals[k].vreg == (uint32_t)asrc_vr) {
            if (ir->ls.intervals[k].stack_location != 0 || ir->ls.intervals[k].r0 < 0)
              spilled = 1;
            break;
          }
        }
        if (spilled) safe = 0;
      }
    }

    /* an ASSIGN dest feeding the CMP would change the flags it already set */
    int32_t cmp_vr1 = tcc_ir_op_src1_vreg(ir, cmp_q);
    int32_t cmp_vr2 = tcc_ir_op_src2_vreg(ir, cmp_q);
    for (int j = 0; j < num_assigns && safe; j++) {
      IRQuadCompact *aq = &ir->compact_instructions[i + 1 + j];
      int32_t adst_vr = tcc_ir_op_dest_vreg(ir, aq);
      if (adst_vr >= 0 && (adst_vr == cmp_vr1 || adst_vr == cmp_vr2))
        safe = 0;
    }

    /* a dest used on a path from exit_target before redefinition still needs its pre-ASSIGN value */
    for (int j = 0; j < num_assigns && safe; j++) {
      int32_t adst_vr = tcc_ir_op_dest_vreg(ir, &ir->compact_instructions[i + 1 + j]);
      if (adst_vr >= 0 && value_read_from(ir, exit_target, adst_vr))
        safe = 0;
    }

    /* This pass runs POST-RA: two different vregs can share one physical
     * register (the latch copy `var <- next_tmp` is routinely coalesced into
     * a single register).  The vreg-identity scan above is blind to that: the
     * exit path may read the OTHER vreg living in the ASSIGN dest's register
     * (ir/cfg.c compute_dominators: `next<-pred` hoisted above the
     * `new_idom==-1` branch overwrote r6, and the else arm passed r6 — the
     * coalesced new_idom — to cfg_intersect, corrupting every idom; the
     * device tcc built from it died with "invalid opcode" on -O2).  A copy
     * that is a physical no-op (dest and src assigned the same registers)
     * cannot clobber anything; any other copy whose dest register is claimed
     * by another interval still live at the branch is unsafe. */
    for (int j = 0; j < num_assigns && safe; j++) {
      IRQuadCompact *aq = &ir->compact_instructions[i + 1 + j];
      int32_t adst_vr = tcc_ir_op_dest_vreg(ir, aq);
      int32_t asrc_vr = tcc_ir_op_src1_vreg(ir, aq);
      LSLiveInterval *di = NULL, *si = NULL;
      if (adst_vr < 0)
        continue;
      for (int k = 0; k < ir->ls.next_interval_index; k++) {
        LSLiveInterval *li = &ir->ls.intervals[k];
        if (!di && li->vreg == (uint32_t)adst_vr)
          di = li;
        if (!si && asrc_vr >= 0 && li->vreg == (uint32_t)asrc_vr)
          si = li;
      }
      if (!di || di->r0 < 0) {
        safe = 0; /* no allocation info: cannot prove the clobber is confined */
        break;
      }
      if (si && si->r0 == di->r0 && si->r1 == di->r1)
        continue; /* physical no-op copy */
      if (tcc_ls_reg_held_by_other(&ir->ls, di->r0, i, di))
        safe = 0;
      if (safe && di->r1 >= 0 && di->r1 < 16 &&
          tcc_ls_reg_held_by_other(&ir->ls, di->r1, i, di))
        safe = 0;
    }

    if (!safe)
      continue;

    /* Side entries into the ASSIGN run (a shared latch reached by several
     * `continue` edges) are retargeted to body_target below, which SKIPS the
     * copies.  That is only sound when every copy is a physical no-op
     * (register allocation gave dest and src the same register — the common
     * graph-coalesced case).  A surviving real `mov` skipped on those edges
     * leaves the loop phi un-updated (20050502-1: `i` never incremented on
     * the y/z break-check continue paths).  Switch-table entries can't be
     * retargeted here at all, so any of those force a bail regardless. */
    {
      int side_entry = 0;
      for (int k = 0; k < n && !side_entry; k++) {
        if (k >= i && k <= jump_idx)
          continue;
        IRQuadCompact *kq = &ir->compact_instructions[k];
        if (kq->op != TCCIR_OP_JUMP && kq->op != TCCIR_OP_JUMPIF)
          continue;
        int kt = (int)tcc_ir_op_dest_imm32(ir, kq);
        if (kt >= i + 1 && kt < jump_idx)
          side_entry = 1;
      }
      int switch_entry = 0;
      for (int t = 0; t < ir->num_switch_tables && !switch_entry; t++) {
        TCCIRSwitchTable *tbl = &ir->switch_tables[t];
        if (tbl->default_target >= i + 1 && tbl->default_target <= jump_idx)
          switch_entry = 1;
        for (int j = 0; j < tbl->num_entries && !switch_entry; j++)
          if (tbl->targets[j] >= i + 1 && tbl->targets[j] <= jump_idx)
            switch_entry = 1;
      }
      if (switch_entry)
        continue;
      if (side_entry) {
        int all_noop = 1;
        for (int j = 0; j < num_assigns && all_noop; j++) {
          IRQuadCompact *aq = &ir->compact_instructions[i + 1 + j];
          int32_t adst_vr = tcc_ir_op_dest_vreg(ir, aq);
          int32_t asrc_vr = tcc_ir_op_src1_vreg(ir, aq);
          if (adst_vr < 0 || asrc_vr < 0) { all_noop = 0; break; }
          int dst_reg = -2, dst_reg1 = -2, src_reg = -3, src_reg1 = -3;
          for (int k = 0; k < ir->ls.next_interval_index; k++) {
            LSLiveInterval *li = &ir->ls.intervals[k];
            if (li->vreg == (uint32_t)adst_vr) {
              if (li->stack_location != 0 || li->r0 < 0) { all_noop = 0; break; }
              dst_reg = li->r0; dst_reg1 = li->r1;
            }
            if (li->vreg == (uint32_t)asrc_vr) {
              if (li->stack_location != 0 || li->r0 < 0) { all_noop = 0; break; }
              src_reg = li->r0; src_reg1 = li->r1;
            }
          }
          if (dst_reg != src_reg || dst_reg1 != src_reg1)
            all_noop = 0;
        }
        if (!all_noop)
          continue;
      }
    }

    int inv_cond = invert_condition(cond);
    if (inv_cond < 0)
      continue;

    uint32_t jif_opbase = jif->operand_base;

    uint32_t assign_opbases[8];
    for (int j = 0; j < num_assigns; j++)
      assign_opbases[j] = ir->compact_instructions[i + 1 + j].operand_base;

    for (int j = 0; j < num_assigns; j++) {
      IRQuadCompact *q = &ir->compact_instructions[i + j];
      q->op = TCCIR_OP_ASSIGN;
      q->operand_base = assign_opbases[j];
      q->is_jump_target = (j == 0) ? jif->is_jump_target : 0;
    }

    /* reuse the original JUMPIF's operand pool slot */
    {
      int jif_pos = i + num_assigns;
      IRQuadCompact *q = &ir->compact_instructions[jif_pos];
      q->op = TCCIR_OP_JUMPIF;
      q->operand_base = jif_opbase;
      q->is_jump_target = 0;
      IROperand dest_op = {0};
      dest_op.tag = IROP_TAG_IMM32;
      dest_op.u.imm32 = body_target;
      tcc_ir_op_set_dest(ir, q, dest_op);
      IROperand cond_op = {0};
      cond_op.tag = IROP_TAG_IMM32;
      cond_op.u.imm32 = inv_cond;
      tcc_ir_op_set_src1(ir, q, cond_op);
    }

    /* stale targets into [i+1..jump_idx] meant body_target; left alone they land on the relocated JUMPIF and re-use its flags */
    for (int k = 0; k < n; k++) {
      if (k >= i && k <= jump_idx)
        continue;
      IRQuadCompact *kq = &ir->compact_instructions[k];
      if (kq->op != TCCIR_OP_JUMP && kq->op != TCCIR_OP_JUMPIF)
        continue;
      int kt = (int)tcc_ir_op_dest_imm32(ir, kq);
      if (kt < i + 1 || kt > jump_idx)
        continue;
      IROperand kd = {0};
      kd.tag = IROP_TAG_IMM32;
      kd.u.imm32 = body_target;
      tcc_ir_op_set_dest(ir, kq, kd);
    }

    ir->compact_instructions[jump_idx].op = TCCIR_OP_NOP;

    if (body_target >= 0 && body_target < n)
      ir->compact_instructions[body_target].is_jump_target = 1;

    changes++;
  }

  return changes;
}
