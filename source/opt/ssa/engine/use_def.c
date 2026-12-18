/*
 *  TCC IR - SSA use-def chain construction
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
#include "ssa_opt.h"
#include "opt_utils.h"
#include "opt_dsl_ssa.h"
#include "opt_dsl_phi.h"

IRSSAVregInfo *ssa_opt_vinfo(IRSSAOptCtx *ctx, int32_t vreg)
{
  if (vreg < 0 || TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_TEMP)
    return NULL;
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  if (pos >= ctx->vinfo_cap)
    return NULL;
  return &ctx->vinfo[pos];
}

/* Use lists start at 2: most TEMPs have one or two uses, and with a list per
 * vreg a first block of 4 left half of the use storage of an -O2 function
 * empty. */
#define SSA_USE_FIRST_CAP 2

/* Room for one more use.  The capacity is not stored (a word per vreg): a
 * list only ever grows to the power of two at or above its count, at least
 * SSA_USE_FIRST_CAP, and a removal leaves the buffer as it is, so it always
 * has that much -- full exactly when the count is such a power of two. */
static void ssa_opt_use_room(IRSSAVregInfo *vi)
{
  const int n = vi->use_count;
  if (vi->uses && (n < SSA_USE_FIRST_CAP || (n & (n - 1))))
    return;
  vi->uses = tcc_realloc(vi->uses, (n < SSA_USE_FIRST_CAP ? SSA_USE_FIRST_CAP : 2 * n) * sizeof(IRSSAUse));
}

void ssa_opt_add_use_instr(IRSSAVregInfo *vi, int instr_idx)
{
  ssa_opt_use_room(vi);
  vi->uses[vi->use_count++] = (IRSSAUse){ .idx = instr_idx, .kind = SSA_USE_INSTR };
}

void ssa_opt_add_use_phi(IRSSAVregInfo *vi, int block, int slot)
{
  ssa_opt_use_room(vi);
  vi->uses[vi->use_count++] = (IRSSAUse){ .idx = block, .slot = slot, .kind = SSA_USE_PHI };
}

void ssa_opt_remove_use_instr(IRSSAVregInfo *vi, int instr_idx)
{
  for (int i = 0; i < vi->use_count; i++) {
    if (vi->uses[i].kind == SSA_USE_INSTR && vi->uses[i].idx == instr_idx) {
      vi->uses[i] = vi->uses[--vi->use_count];
      return;
    }
  }
}

static void ssa_opt_record_use(IRSSAOptCtx *ctx, int32_t vreg, int instr_idx)
{
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vreg);
  if (vi)
    ssa_opt_add_use_instr(vi, instr_idx);
}

void ssa_opt_scan_instr_uses(IRSSAOptCtx *ctx, int i, IRQuadCompact *q)
{
  TCCIRState *ir = ctx->ir;

  if (irop_config[q->op].has_src1) {
    ssa_opt_record_use(ctx, tcc_ir_op_src1_vreg(ir, q), i);
  }
  if (irop_config[q->op].has_src2) {
    ssa_opt_record_use(ctx, tcc_ir_op_src2_vreg(ir, q), i);
  }
  if (q->op == TCCIR_OP_MLA) {
    IROperand a = tcc_ir_op_get_accum(ir, q);
    ssa_opt_record_use(ctx, irop_get_vreg(a), i);
  }
  if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
      q->op == TCCIR_OP_STORE_POSTINC) {
    IROperand d = tcc_ir_op_get_dest(ir, q);
    /* STORE with a non-lval dest is a value def, not a use of the dest. */
    int dest_is_use = 1;
    if (q->op == TCCIR_OP_STORE && !d.is_lval)
      dest_is_use = 0;
    if (dest_is_use)
      ssa_opt_record_use(ctx, irop_get_vreg(d), i);
  }
}

static int ssa_opt_is_def_op(int op)
{
  if (!irop_config[op].has_dest)
    return 0;
  if (op == TCCIR_OP_STORE_INDEXED || op == TCCIR_OP_STORE_POSTINC ||
      op == TCCIR_OP_FUNCPARAMVAL || op == TCCIR_OP_FUNCPARAMVOID)
    return 0;
  /* For STORE the caller must additionally check dest.is_lval == 0. */
  return 1;
}

static int ssa_opt_quad_defines_value(const TCCIRState *ir, const IRQuadCompact *q)
{
  if (!ssa_opt_is_def_op(q->op))
    return 0;
  if (q->op == TCCIR_OP_STORE) {
    IROperand d = tcc_ir_op_get_dest((TCCIRState *)ir, (IRQuadCompact *)q);
    if (d.is_lval)
      return 0;
  }
  return 1;
}

/* Reset and repopulate vinfo use lists from current IR instructions and phis. */
void ssa_opt_rebuild_uses(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  IRSSAState *ssa = ctx->ssa;

  for (int i = 0; i < ctx->vinfo_cap; i++)
    ctx->vinfo[i].use_count = 0;

  for (int i = 0; i < ir->next_instruction_index; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_NOP)
      ssa_opt_scan_instr_uses(ctx, i, q);
  }

  if (ssa && ssa->block_phis) {
    for (int b = 0; b < cfg->num_blocks; b++) {
      for (IRPhiNode *phi = ssa->block_phis[b]; phi; phi = phi->next) {
        for (int pi = 0; pi < phi->num_operands; pi++) {
          IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, phi->operands[pi].vreg);
          if (vi)
            ssa_opt_add_use_phi(vi, b, pi);
        }
      }
    }
  }
}

static void ssa_opt_build_chains(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  IRSSAState *ssa = ctx->ssa;

  for (int i = 0; i < ctx->vinfo_cap; i++) {
    ctx->vinfo[i].def_instr = -1;
    ctx->vinfo[i].def_phi_block = -1;
    ctx->vinfo[i].def_count = 0;
  }

  for (int b = 0; b < cfg->num_blocks; b++) {
    for (IRPhiNode *phi = ssa->block_phis[b]; phi; phi = phi->next) {
      IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, phi->dest_vreg);
      if (vi)
        vi->def_phi_block = b;
    }
  }

  for (int i = 0; i < ir->next_instruction_index; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;

    if (ssa_opt_quad_defines_value(ir, q)) {
      IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, tcc_ir_op_dest_vreg(ir, q));
      if (vi) {
        vi->def_instr = i;
        vi->def_count++;
      }
    }
  }

  ssa_opt_rebuild_uses(ctx);
}

void tcc_ir_ssa_opt_init(IRSSAOptCtx *ctx, TCCIRState *ir,
                         IRSSAState *ssa, IRCFG *cfg)
{
  memset(ctx, 0, sizeof(*ctx));
  ctx->ir = ir;
  ctx->ssa = ssa;
  ctx->cfg = cfg;
  ctx->vinfo_cap = ir->next_temporary_variable;
  if (ctx->vinfo_cap <= 0)
    ctx->vinfo_cap = 1;
  ctx->vinfo = tcc_mallocz(ctx->vinfo_cap * sizeof(IRSSAVregInfo));
  ssa_opt_build_chains(ctx);
}

/* Grow vinfo to at least `new_cap` entries.  A new entry must read as "no
 * definition": zero-filled it claimed def_instr 0, and dce_temp_worklist,
 * seeing a def with no uses, deleted instruction 0 -- whatever it defined.
 * dead_loop grew vinfo with 16 spare entries that way, and the entry block's
 * `T31 <- #-5`, a loop counter's initial value, went (test 451). */
void ssa_opt_vinfo_grow(IRSSAOptCtx *ctx, int new_cap)
{
  if (new_cap <= ctx->vinfo_cap)
    return;
  ctx->vinfo = tcc_realloc(ctx->vinfo, new_cap * sizeof(IRSSAVregInfo));
  memset(&ctx->vinfo[ctx->vinfo_cap], 0, (new_cap - ctx->vinfo_cap) * sizeof(IRSSAVregInfo));
  for (int i = ctx->vinfo_cap; i < new_cap; i++)
  {
    ctx->vinfo[i].def_instr = -1;
    ctx->vinfo[i].def_phi_block = -1;
  }
  ctx->vinfo_cap = new_cap;
}

void tcc_ir_ssa_opt_rebuild(IRSSAOptCtx *ctx)
{
  for (int i = 0; i < ctx->vinfo_cap; i++) {
    tcc_free(ctx->vinfo[i].uses);
    ctx->vinfo[i].uses = NULL;
    ctx->vinfo[i].use_count = 0;
  }

  ssa_opt_vinfo_grow(ctx, ctx->ir->next_temporary_variable);

  ssa_opt_build_chains(ctx);
}

void tcc_ir_ssa_opt_free(IRSSAOptCtx *ctx)
{
  if (!ctx->vinfo)
    return;
  for (int i = 0; i < ctx->vinfo_cap; i++)
    tcc_free(ctx->vinfo[i].uses);
  tcc_free(ctx->vinfo);
  ctx->vinfo = NULL;
}

static int ssa_vreg_ever_written(TCCIRState *ir, int32_t vr)
{
  const int n = ir->next_instruction_index;
  for (int i = 0; i < n; i++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_get_vreg(d) == vr && irop_dest_defines_vreg(d))
      return 1;
  }
  return 0;
}

int ssa_opt_vreg_is_stable(IRSSAOptCtx *ctx, int32_t vr)
{
  int ty = TCCIR_DECODE_VREG_TYPE(vr);
  if (ty == TCCIR_VREG_TYPE_TEMP)
  {
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
    return vi && vi->def_count <= 1;
  }
  if (ty == TCCIR_VREG_TYPE_PARAM)
  {
    TCCIRState *ir = ctx->ir;
    if (tcc_ir_vreg_flag_addrtaken_get(ir, vr))
      return 0;
    IRLiveInterval *vli = tcc_ir_try_get_live_interval(ir, vr);
    if (vli && (vli->addrtaken || vli->is_volatile))
      return 0;
    return !ssa_vreg_ever_written(ir, vr) &&
           !ir_opt_vreg_address_taken_between(ir, vr, -1, ir->next_instruction_index);
  }
  return 0;
}

/* Out-of-line SSA and phi DSL runtime helpers (declared in opt_dsl_ssa.h / opt_dsl_phi.h). */
IRSSAVregInfo *opt_dsl_pair_find(IRSSAOptCtx *ctx, int i, IROptPairSpec spec)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand linked = (spec.link == IR_PAIR_DEF_OF_SRC2)
                       ? tcc_ir_op_get_src2(ir, q)
                       : tcc_ir_op_get_src1(ir, q);
  int32_t vr = irop_get_vreg(linked);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return NULL;
  if (linked.is_lval || linked.tag != IROP_TAG_VREG)
    return NULL;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || vi->def_instr < 0 || vi->def_count > 1)
    return NULL;
  if (spec.single_use && vi->use_count != 1)
    return NULL;
  if (spec.op >= 0 && ir->compact_instructions[vi->def_instr].op != spec.op)
    return NULL;
  return vi;
}

int opt_dsl_pair_match(IRSSAOptCtx *ctx, int i, IROptPairSpec spec, OptDslPair *out)
{
  IRSSAVregInfo *vi = opt_dsl_pair_find(ctx, i, spec);
  if (!vi)
    return 0;
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *def = &ir->compact_instructions[vi->def_instr];
  out->idx  = vi->def_instr;
  out->op   = def->op;
  out->vi   = vi;
  out->dest = tcc_ir_op_get_dest(ir, def);
  out->src1 = tcc_ir_op_get_src1(ir, def);
  out->src2 = tcc_ir_op_get_src2(ir, def);
  return 1;
}

void opt_dsl_pair_release(IRSSAOptCtx *ctx, int i, IRSSAVregInfo *pvi, int pidx,
                          IROperand new_linked, int delete_second)
{
  IRSSAVregInfo *nvi = ssa_opt_vinfo(ctx, irop_get_vreg(new_linked));
  if (delete_second) {
    pvi->use_count = 0;
    ssa_opt_nop_instr(ctx, pidx);
  } else {
    ssa_opt_remove_use_instr(pvi, i);
  }
  if (nvi)
    ssa_opt_add_use_instr(nvi, i);
}

void opt_dsl_pair_retire(IRSSAOptCtx *ctx, int i, const OptDslPair *p,
                         IROperand new_linked, int delete_second)
{
  opt_dsl_pair_release(ctx, i, p->vi, p->idx, new_linked, delete_second);
}

void opt_dsl_drop_use(IRSSAOptCtx *ctx, const IROperand *op, int i)
{
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, irop_get_vreg(*op));
  if (vi)
    ssa_opt_remove_use_instr(vi, i);
}

void opt_dsl_add_use(IRSSAOptCtx *ctx, const IROperand *op, int i)
{
  if (op->tag != IROP_TAG_VREG || irop_is_sym(*op))
    return;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, irop_get_vreg(*op));
  if (vi)
    ssa_opt_add_use_instr(vi, i);
}

int opt_dsl_chain(IRSSAOptCtx *ctx, int i, const OptDslSSARule *rules, int count)
{
  for (int r = 0; r < count; r++) {
    int c = rules[r](ctx, i);
    if (c)
      return c;
  }
  return 0;
}

int opt_dsl_phi_count(IRSSAOptCtx *ctx, int *operand_count)
{
  int phis = 0;
  int operands = 0;

  for (int b = 0; b < ctx->cfg->num_blocks; b++) {
    for (IRPhiNode *phi = ctx->ssa->block_phis[b]; phi; phi = phi->next) {
      phis++;
      operands += phi->num_operands;
    }
  }

  if (operand_count)
    *operand_count = operands;
  return phis;
}

int opt_dsl_phi_has_use(IRSSAVregInfo *vi, int block, int slot)
{
  if (!vi)
    return 1;

  for (int i = 0; i < vi->use_count; i++) {
    IRSSAUse use = vi->uses[i];
    if (use.kind == SSA_USE_PHI && use.idx == block && use.slot == slot)
      return 1;
  }
  return 0;
}

void opt_dsl_phi_remove_use(IRSSAVregInfo *vi, int block, int slot)
{
  if (!vi)
    return;

  for (int i = 0; i < vi->use_count; i++) {
    IRSSAUse use = vi->uses[i];
    if (use.kind == SSA_USE_PHI && use.idx == block && use.slot == slot) {
      vi->uses[i] = vi->uses[--vi->use_count];
      return;
    }
  }
}

int opt_dsl_phi_metadata_valid(IRSSAOptCtx *ctx, int block, IRPhiNode *phi)
{
  for (int i = 0; i < phi->num_operands; i++) {
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, phi->operands[i].vreg);
    if (!opt_dsl_phi_has_use(vi, block, i))
      return 0;
  }
  return 1;
}

int opt_dsl_phi_remove(IRSSAOptCtx *ctx, int block, IRPhiNode **link)
{
  IRPhiNode *phi = link ? *link : NULL;
  if (!phi)
    return 0;

  if (!opt_dsl_phi_metadata_valid(ctx, block, phi))
    return 0;

  for (int i = 0; i < phi->num_operands; i++) {
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, phi->operands[i].vreg);
    opt_dsl_phi_remove_use(vi, block, i);
  }

  IRSSAVregInfo *dvi = ssa_opt_vinfo(ctx, phi->dest_vreg);
  if (dvi && dvi->def_phi_block == block)
    dvi->def_phi_block = -1;

  *link = phi->next;
  tcc_free(phi->operands);
  tcc_free(phi);
  return 1;
}

int opt_dsl_phi_match(IRPhiNode *phi, IROptPhiPatternSpec spec, int32_t *replacement)
{
  int32_t unique = -1;

  if (spec.kind != IR_PHI_PATTERN_TRIVIAL)
    return 0;

  for (int i = 0; i < phi->num_operands; i++) {
    int32_t v = phi->operands[i].vreg;
    if (v < 0 || v == phi->dest_vreg)
      continue;
    if (unique < 0)
      unique = v;
    else if (v != unique)
      return 0;
  }

  if (unique < 0)
    return 0;
  *replacement = unique;
  return 1;
}

int opt_dsl_run_phi_rules(IRSSAOptCtx *ctx, const OptDslPhiRule *rules, int count)
{
  IRSSAState *ssa = ctx->ssa;
  IRCFG *cfg = ctx->cfg;
  int changes = 0;
  int progress;

  do {
    progress = 0;
    for (int b = 0; b < cfg->num_blocks; b++) {
      IRPhiNode **pp = &ssa->block_phis[b];
      while (*pp) {
        IRPhiNode *phi = *pp;
        IROptPhiRewriteSpec rewrite;
        int matched = 0;

        for (int r = 0; r < count; r++) {
          if (rules[r](ctx, phi, &rewrite)) {
            matched = 1;
            break;
          }
        }
        if (!matched) {
          pp = &phi->next;
          continue;
        }

        if (!opt_dsl_phi_metadata_valid(ctx, b, phi)) {
          pp = &phi->next;
          continue;
        }

        ssa_opt_replace_all_uses(ctx, phi->dest_vreg, rewrite.replacement);
        IRSSAVregInfo *dvi = ssa_opt_vinfo(ctx, phi->dest_vreg);
        if (dvi && dvi->use_count > 0) {
          pp = &phi->next;
          continue;
        }

        if (!opt_dsl_phi_remove(ctx, b, pp)) {
          pp = &phi->next;
          continue;
        }
        progress++;
        changes++;
      }
    }
  } while (progress > 0);

  return changes;
}

