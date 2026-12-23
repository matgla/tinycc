/*
 *  TCC IR - SSA loop: count-up to decrement-to-zero rewrite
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

#include "ir.h"
#include "ssa_opt.h"
#include "loop_cand.h"
#include "opt_utils.h"

static int dtz_try_ssa_loop(IRSSAOptCtx *ctx, IRCFG *cfg, int header_b,
                            uint8_t *member, uint8_t *scratch)
{
  TCCIRState *ir = ctx->ir;
  IRSSAState *ssa = ctx->ssa;
  IRBasicBlock *hb = &cfg->blocks[header_b];

  LcsSpan sp;
  if (!lcs_cand_span(ir, cfg, header_b, member, scratch, 0, &sp))
    return 0;

  if (hb->num_preds != 2)
    return 0;
  int p0 = hb->preds[0], p1 = hb->preds[1];
  int latch_b = member[p0] ? p0 : (member[p1] ? p1 : -1);
  int entry_b = member[p0] ? p1 : p0;
  if (latch_b < 0 || entry_b < 0 || member[entry_b])
    return 0;

  int latch_start = cfg->blocks[latch_b].start_idx;
  int iv_def_idx = -1;
  int32_t t_next = -1, t_phi = -1;
  for (int i = sp.end; i >= sp.start && i >= latch_start; i--) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || q->op == TCCIR_OP_JUMP ||
        q->op == TCCIR_OP_CMP || q->op == TCCIR_OP_JUMPIF)
      continue;
    if (q->op != TCCIR_OP_ADD)
      break;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    int32_t dvr = irop_get_vreg(d);
    int32_t s1vr = irop_get_vreg(s1);
    if (dvr >= 0 && s1vr >= 0 && !d.is_lval && !s1.is_lval &&
        TCCIR_DECODE_VREG_TYPE(dvr) == TCCIR_VREG_TYPE_TEMP &&
        TCCIR_DECODE_VREG_TYPE(s1vr) == TCCIR_VREG_TYPE_TEMP &&
        tcc_ir_op_src2_is_imm(ir, q) && tcc_ir_op_src2_imm(ir, q) == 1) {
      iv_def_idx = i;
      t_next = dvr;
      t_phi = s1vr;
    }
    break;
  }
  if (iv_def_idx < 0)
    return 0;

  IRSSAVregInfo *phi_vi = ssa_opt_vinfo(ctx, t_phi);
  IRSSAVregInfo *next_vi = ssa_opt_vinfo(ctx, t_next);
  if (!phi_vi || phi_vi->def_phi_block != header_b || phi_vi->def_count != 0 ||
      phi_vi->use_count != 1)
    return 0;
  if (!next_vi || next_vi->def_count != 1 || next_vi->use_count != 2)
    return 0;

  IRPhiNode *iv_phi = NULL;
  for (IRPhiNode *p = ssa->block_phis[header_b]; p; p = p->next) {
    if (p->dest_vreg == t_phi) {
      iv_phi = p;
      break;
    }
  }
  if (!iv_phi || iv_phi->num_operands != 2)
    return 0;

  int32_t t_init = -1;
  int found_latch = 0, found_entry = 0;
  for (int k = 0; k < 2; k++) {
    if (iv_phi->operands[k].pred_block == latch_b && iv_phi->operands[k].vreg == t_next)
      found_latch = 1;
    else if (iv_phi->operands[k].pred_block == entry_b) {
      t_init = iv_phi->operands[k].vreg;
      found_entry = 1;
    }
  }
  if (!found_latch || !found_entry || t_init < 0 ||
      TCCIR_DECODE_VREG_TYPE(t_init) != TCCIR_VREG_TYPE_TEMP)
    return 0;

  IRSSAVregInfo *init_vi = ssa_opt_vinfo(ctx, t_init);
  if (!init_vi || init_vi->def_count != 1 || init_vi->def_instr < 0)
    return 0;
  int init_idx = init_vi->def_instr;
  int init_b = cfg->instr_to_block[init_idx];
  if (init_b < 0 || member[init_b] || !tcc_ir_cfg_dominates(cfg, init_b, header_b))
    return 0;
  IRQuadCompact *init_q = &ir->compact_instructions[init_idx];
  if (init_q->op != TCCIR_OP_ASSIGN)
    return 0;
  IROperand init_src = tcc_ir_op_get_src1(ir, init_q);
  if (init_src.is_lval || !tcc_ir_op_src1_is_imm(ir, init_q) ||
      tcc_ir_op_src1_imm(ir, init_q) != 0)
    return 0;

  /* Find the back-edge CMP T_next, #limit; JUMPIF <S -> header. */
  int be_cmp_idx = -1, be_jmpif_idx = -1;
  int32_t limit_val = 0;
  int n = ir->next_instruction_index;
  for (int i = sp.end; i >= sp.end - 5 && i >= latch_start; i--) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_CMP)
      continue;
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    if (s1.is_lval || irop_get_vreg(s1) != t_next || !tcc_ir_op_src2_is_imm(ir, q))
      continue;
    int jq_idx = i + 1;
    while (jq_idx < n && ir->compact_instructions[jq_idx].op == TCCIR_OP_NOP)
      jq_idx++;
    if (jq_idx >= n || jq_idx > sp.end ||
        ir->compact_instructions[jq_idx].op != TCCIR_OP_JUMPIF)
      continue;
    IRQuadCompact *jq = &ir->compact_instructions[jq_idx];
    if ((int)tcc_ir_op_src1_imm(ir, jq) != 0x9c) /* TOK_LT (<S) */
      continue;
    if ((int)tcc_ir_op_dest_imm(ir, jq) != sp.header)
      continue;
    int64_t limit64 = tcc_ir_op_src2_imm(ir, q);
    if (limit64 <= 0 || limit64 > INT32_MAX)
      continue;
    limit_val = (int32_t)limit64;
    be_cmp_idx = i;
    be_jmpif_idx = jq_idx;
    break;
  }
  if (be_cmp_idx < 0)
    return 0;

  /* Verify no other uses of t_init exist (only the phi, plus optional pre-test guard). */
  int hdr_cmp_idx = -1, hdr_jmpif_idx = -1, hdr_exit_b = -1;
  if (init_vi->use_count > 2)
    return 0;
  if (init_vi->use_count == 2) {
    for (int u = 0; u < init_vi->use_count; u++) {
      if (init_vi->uses[u].kind == SSA_USE_PHI)
        continue;
      int ui = init_vi->uses[u].idx;
      IRQuadCompact *uq = &ir->compact_instructions[ui];
      if (cfg->instr_to_block[ui] != entry_b || uq->op != TCCIR_OP_CMP ||
          tcc_ir_op_src1_vreg(ir, uq) != t_init)
        return 0;
      int jq_idx = ui + 1;
      while (jq_idx < cfg->blocks[entry_b].end_idx &&
             (ir->compact_instructions[jq_idx].op == TCCIR_OP_NOP ||
              ir->compact_instructions[jq_idx].op == TCCIR_OP_ASSIGN))
        jq_idx++;
      if (jq_idx >= cfg->blocks[entry_b].end_idx ||
          ir->compact_instructions[jq_idx].op != TCCIR_OP_JUMPIF)
        return 0;
      int tgt = (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[jq_idx]);
      int eb = (tgt >= 0 && tgt < n) ? cfg->instr_to_block[tgt] : -1;
      if (eb < 0 || member[eb])
        return 0;
      /* The rewrite drops the guard, so it must be known to enter the loop:
       * its bound may be another one than the back edge's. */
      IROperand bound = tcc_ir_op_get_src2(ir, uq);
      if (!irop_is_immediate(bound) || bound.is_lval ||
          evaluate_compare_condition(0, irop_get_imm64_ex(ir, bound),
                                     (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[jq_idx])) != 0)
        return 0;
      hdr_cmp_idx = ui;
      hdr_jmpif_idx = jq_idx;
      hdr_exit_b = eb;
    }
    if (hdr_cmp_idx < 0)
      return 0;
  }

  /* Apply in-place countdown rewrite. */
  tcc_ir_op_set_src1(ir, init_q, irop_make_imm32(-1, limit_val, IROP_BTYPE_INT32));

  IRQuadCompact *add_q = &ir->compact_instructions[iv_def_idx];
  add_q->op = TCCIR_OP_SUB;
  tcc_ir_op_set_src2(ir, add_q, irop_make_imm32(-1, 1, IROP_BTYPE_INT32));

  tcc_ir_op_set_src2(ir, &ir->compact_instructions[be_cmp_idx],
                     irop_make_imm32(-1, 0, IROP_BTYPE_INT32));
  tcc_ir_op_set_src1(ir, &ir->compact_instructions[be_jmpif_idx],
                     irop_make_imm32(-1, 0x95, IROP_BTYPE_INT32)); /* TOK_NE */

  if (hdr_cmp_idx >= 0) {
    ssa_opt_nop_instr(ctx, hdr_cmp_idx);
    ssa_opt_nop_instr(ctx, hdr_jmpif_idx);
    ssa_drop_phi_edge(ctx, entry_b, hdr_exit_b);
  }
  return 1;
}

int ssa_opt_decrement_to_zero_ssa(IRSSAOptCtx *ctx)
{
  if (!ctx || !ctx->ir || !ctx->cfg || !ctx->ssa || !ctx->ssa->block_phis)
    return 0;
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  if (ir->next_instruction_index == 0 || cfg->num_blocks <= 1)
    return 0;
  if (!tcc_ir_cfg_flat_has_backedge(ir))
    return 0;

  int nb = cfg->num_blocks;
  uint8_t *is_header = tcc_mallocz((size_t)nb);
  lcs_mark_headers(cfg, is_header);

  uint8_t *member = tcc_malloc((size_t)nb);
  uint8_t *scratch = tcc_malloc((size_t)nb);
  uint8_t *inner = tcc_mallocz((size_t)nb);
  int changes = 0;

  lcs_mark_inner_headers(cfg, is_header, member, scratch, inner);

  for (int h = 0; h < nb; h++) {
    if (is_header[h] != 1 || inner[h])
      continue;
    if (dtz_try_ssa_loop(ctx, cfg, h, member, scratch))
      changes++;
  }

  tcc_free(inner);
  tcc_free(scratch);
  tcc_free(member);
  tcc_free(is_header);
  return changes;
}
