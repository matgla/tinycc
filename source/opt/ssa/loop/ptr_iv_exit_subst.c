/*
 *  TCC IR - SSA loop: pointer-IV exit-value substitution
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
#include "opt_loop_utils.h"
#include "opt_utils.h"
#include "loop_cand.h"

typedef struct PtrIV
{
  int32_t vreg;       /* the pointer VAR */
  int32_t init_off;   /* StackLoc offset at preheader */
  int     step;       /* increment per iteration */
  int     init_idx;   /* index of the init ASSIGN */
  int     def_idx;    /* index of the in-loop self-add */
  int     is_llocal;  /* preserve llocal flag from init */
  int     is_param;   /* preserve param flag from init */
  int     btype;
} PtrIV;

#define PTRIV_MAX 8

static int ptr_iv_find_loop_step(TCCIRState *ir, IRLoop *loop, int instr_idx,
                                 int32_t *out_vreg, int *out_step)
{
  IRQuadCompact *q = &ir->compact_instructions[instr_idx];
  if (q->op != TCCIR_OP_ADD)
    return 0;
  int32_t d_vr = tcc_ir_op_dest_vreg(ir, q);
  int32_t s1_vr = tcc_ir_op_src1_vreg(ir, q);
  if (d_vr < 0 || TCCIR_DECODE_VREG_TYPE(d_vr) != TCCIR_VREG_TYPE_VAR)
    return 0;
  if (!tcc_ir_op_src2_is_imm(ir, q))
    return 0;
  int step = (int)tcc_ir_op_src2_imm(ir, q);
  if (step == 0)
    return 0;

  if (s1_vr == d_vr) {
    *out_vreg = d_vr;
    *out_step = step;
    return 1;
  }

  /* Copy-through form: `T = V; V = T + #step`. */
  for (int k = instr_idx - 1; k >= loop->start_idx && k >= instr_idx - 3; k--) {
    IRQuadCompact *aq = &ir->compact_instructions[k];
    if (aq->op == TCCIR_OP_NOP)
      continue;
    if (aq->op != TCCIR_OP_ASSIGN)
      return 0;
    int32_t adest_vr = tcc_ir_op_dest_vreg(ir, aq);
    int32_t asrc_vr = tcc_ir_op_src1_vreg(ir, aq);
    if (adest_vr == s1_vr && asrc_vr == d_vr) {
      *out_vreg = d_vr;
      *out_step = step;
      return 1;
    }
    return 0;
  }
  return 0;
}

/* q defines vreg vr (a STORE through vr's deref does not); *out_lval receives the dest's lval flag. */
static int piv_is_def_of(TCCIRState *ir, IRQuadCompact *q, int32_t vr, int *out_lval)
{
  if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
    return 0;
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  if (irop_get_vreg(dest) != vr)
    return 0;
  if (q->op == TCCIR_OP_STORE && dest.is_lval && !irop_is_local(dest))
    return 0;
  *out_lval = dest.is_lval;
  return 1;
}

static int ptr_iv_find_init(TCCIRState *ir, int vreg, int preheader_idx,
                            int *out_off, int *out_is_llocal, int *out_is_param,
                            int *out_init_idx, int *out_btype)
{
  for (int j = preheader_idx; j >= 0; j--) {
    IRQuadCompact *q = &ir->compact_instructions[j];
    int lval;
    if (!piv_is_def_of(ir, q, vreg, &lval))
    {
      if (q->is_jump_target) /* another way in; a NOP can be the join */
        return 0;
      continue;
    }
    if (q->op != TCCIR_OP_ASSIGN)
      return 0;
    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    if (irop_get_tag(src1) != IROP_TAG_STACKOFF || src1.is_lval || !irop_is_local(src1))
      return 0;
    *out_off = (int)irop_get_imm64_ex(ir, src1);
    *out_is_llocal = irop_is_llocal(src1);
    *out_is_param = src1.is_param;
    *out_init_idx = j;
    *out_btype = irop_get_btype(src1);
    return 1;
  }
  return 0;
}

static int ptr_iv_unique_loop_def(TCCIRState *ir, IRLoop *loop, int vreg, int def_idx)
{
  for (int j = loop->start_idx; j <= loop->end_idx; j++) {
    IRQuadCompact *q = &ir->compact_instructions[j];
    int lval;
    if (piv_is_def_of(ir, q, vreg, &lval) && j != def_idx)
      return 0;
  }
  return 1;
}

/* Only the STACKOFF-tagged form is a value-read; a VREG tag means a deref. */
static int ptr_iv_subst_uses_in_instr(TCCIRState *ir, int idx, int vreg, IROperand repl)
{
  IRQuadCompact *q = &ir->compact_instructions[idx];
  int subs = 0;
  if (irop_config[q->op].has_src1) {
    IROperand s = tcc_ir_op_get_src1(ir, q);
    if (irop_get_vreg(s) == vreg && irop_get_tag(s) == IROP_TAG_STACKOFF) {
      tcc_ir_op_set_src1(ir, q, repl);
      subs++;
    }
  }
  if (irop_config[q->op].has_src2) {
    if (tcc_ir_op_src2_vreg(ir, q) == vreg && tcc_ir_op_src2_tag(ir, q) == IROP_TAG_STACKOFF) {
      tcc_ir_op_set_src2(ir, q, repl);
      subs++;
    }
  }
  return subs;
}

/* Chase reaching defs only within [exit_target, at): defs below exit_target may be loop-carried. */
static int piv_resolve_frame_addr(TCCIRState *ir, IROperand op, int exit_target,
                                  int at, int depth,
                                  int32_t *out_off, int *out_is_param)
{
  if (depth > 8)
    return 0;

  if (irop_get_tag(op) == IROP_TAG_STACKOFF && irop_get_vreg(op) == -1 &&
      !op.is_lval && irop_is_local(op)) {
    *out_off = (int32_t)irop_get_imm64_ex(ir, op);
    *out_is_param = op.is_param;
    return 1;
  }

  int32_t vr = irop_get_vreg(op);
  if (vr < 0 || op.is_lval)
    return 0;

  for (int j = at - 1; j >= exit_target; j--) {
    IRQuadCompact *q = &ir->compact_instructions[j];
    int lval;
    if (!piv_is_def_of(ir, q, vr, &lval))
      continue;
    if (lval)
      return 0; /* memory-form write — not a modeled vreg def */
    if (q->op == TCCIR_OP_LEA) {
      IROperand src = tcc_ir_op_get_src1(ir, q);
      if (irop_get_tag(src) != IROP_TAG_STACKOFF || irop_get_vreg(src) != -1 ||
          src.is_lval || !irop_is_local(src))
        return 0;
      *out_off = (int32_t)irop_get_imm64_ex(ir, src);
      *out_is_param = src.is_param;
      return 1;
    }
    if (q->op == TCCIR_OP_ASSIGN)
      return piv_resolve_frame_addr(ir, tcc_ir_op_get_src1(ir, q), exit_target,
                                    j, depth + 1, out_off, out_is_param);
    if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) {
      IROperand s2 = tcc_ir_op_get_src2(ir, q);
      int32_t base_off;
      int base_is_param;
      if (!irop_is_immediate(s2))
        return 0;
      if (!piv_resolve_frame_addr(ir, tcc_ir_op_get_src1(ir, q), exit_target,
                                  j, depth + 1, &base_off, &base_is_param))
        return 0;
      int64_t c = irop_get_imm64_ex(ir, s2);
      if (q->op == TCCIR_OP_SUB)
        c = -c;
      c += base_off;
      if (c != (int32_t)c)
        return 0;
      *out_off = (int32_t)c;
      *out_is_param = base_is_param;
      return 1;
    }
    return 0;
  }
  return 0;
}

static int piv_fold_substituted_cmp(TCCIRState *ir, int cmp_idx, int exit_target,
                                    int *out_cfg_changed)
{
  IRQuadCompact *q = &ir->compact_instructions[cmp_idx];
  if (cmp_idx + 1 >= ir->next_instruction_index)
    return 0;
  IRQuadCompact *next = &ir->compact_instructions[cmp_idx + 1];
  if (next->op != TCCIR_OP_JUMPIF)
    return 0;

  int32_t off1, off2;
  int p1, p2;
  if (!piv_resolve_frame_addr(ir, tcc_ir_op_get_src1(ir, q), exit_target,
                              cmp_idx, 0, &off1, &p1))
    return 0;
  if (!piv_resolve_frame_addr(ir, tcc_ir_op_get_src2(ir, q), exit_target,
                              cmp_idx, 0, &off2, &p2))
    return 0;
  if (off1 != off2 || p1 != p2)
    return 0; /* proven-unequal is foldable too, but left alone */

  int64_t cond_imm = tcc_ir_op_src1_imm(ir, next);
  int tok = (int)cond_imm;
  int result = evaluate_compare_condition(0, 0, tok); /* equal-equal */
  if (result < 0)
    return 0;
  IROperand jmp_dest = tcc_ir_op_get_dest(ir, next);
  LOG_LOOP_OPT("ptr_iv_exit_subst: CMP fold at %d (off=%d, %s)",
               cmp_idx, off1, result ? "taken" : "not taken");
  q->op = TCCIR_OP_NOP;
  if (result) {
    next->op = TCCIR_OP_JUMP;
    tcc_ir_set_dest(ir, cmp_idx + 1, jmp_dest);
  } else {
    next->op = TCCIR_OP_NOP;
  }
  *out_cfg_changed = 1;
  return 1;
}

/* exit_target is reached only by the loop's counted exit: from nowhere else
 * does a pointer hold init + step * trips there.  The zero-trip guard (its CMP
 * at GUARD) and a compare of constants that never branches are no way in. */
static int piv_exit_only_from_loop(TCCIRState *ir, int jmpif_idx, int guard, int exit_target)
{
  int lo = exit_target;
  while (lo > 0 && ir->compact_instructions[lo - 1].op == TCCIR_OP_NOP)
    lo--;
  if (tcc_ir_hidden_entry(ir, lo, exit_target))
    return 0;
  if (lo > 0 && lo - 1 != jmpif_idx)
  {
    int op = ir->compact_instructions[lo - 1].op;
    if (op != TCCIR_OP_JUMP && op != TCCIR_OP_RETURNVALUE && op != TCCIR_OP_RETURNVOID && op != TCCIR_OP_TRAP)
      return 0;
  }
  for (int k = 0; k < ir->next_instruction_index; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if ((q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF) || k == jmpif_idx || (guard >= 0 && k == guard + 1))
      continue;
    int t = (int)tcc_ir_op_dest_imm(ir, q);
    if (t < lo || t > exit_target)
      continue;
    if (q->op == TCCIR_OP_JUMPIF && k > 0 && ir->compact_instructions[k - 1].op == TCCIR_OP_CMP)
    {
      IRQuadCompact *cq = &ir->compact_instructions[k - 1];
      if (!tcc_ir_barrel_shift_at(ir, cq) && irop_is_immediate(tcc_ir_op_get_src1(ir, cq)) &&
          tcc_ir_op_src2_is_imm(ir, cq) &&
          evaluate_compare_condition(tcc_ir_op_src1_imm(ir, cq), tcc_ir_op_src2_imm(ir, cq),
                                     (int)tcc_ir_op_src1_imm(ir, q)) == 0)
        continue;
    }
    return 0;
  }
  return 1;
}

/* Must confirm the matched IV self-add executes exactly once per iteration. */
typedef int (*ptr_iv_instr_check_fn)(void *ctx, int instr_idx);
/* Must confirm a pointer step and the counter's def run the same number of
 * times before the exit branch: the pointer is stepped once per body
 * traversal, the counter trip_count times, and the two only agree when the
 * exit traversal executes both or neither (both steps on the same side of the
 * exit branch). */
typedef int (*ptr_iv_side_check_fn)(void *ctx, int jmpif_idx, int instr_a, int instr_b);
static int ptr_iv_exit_subst_loop(TCCIRState *ir, IRLoop *loop,
                                  ptr_iv_instr_check_fn step_ok, void *step_ok_ctx,
                                  ptr_iv_side_check_fn side_ok, void *side_ok_ctx,
                                  int *out_cfg_changes)
{
  if (out_cfg_changes)
    *out_cfg_changes = 0;
  if (loop->start_idx < 0)
    return 0;

  InductionVar ivs[MAX_IV];
  int num_ivs = find_induction_vars_ex(ir, loop, ivs, MAX_IV, 1);
  int cmp_idx, jmpif_idx, limit, cond, exit_target;
  InductionVar *primary = NULL;
  for (int k = 0; k < num_ivs; k++) {
    if (step_ok && !step_ok(step_ok_ctx, ivs[k].def_idx))
      continue;
    if (find_loop_exit_condition(ir, loop, ivs[k].vreg, &cmp_idx, &jmpif_idx,
                                 &limit, &cond, &exit_target)) {
      primary = &ivs[k];
      break;
    }
  }
  if (!primary)
    return 0;
  int trip_count = compute_trip_count(primary->init_val, limit, primary->step, cond);
  if (trip_count <= 0)
    return 0;

  /* init + step * trip_count is the pointer's value on the counted exit only.
   * A break/goto (any other branch leaving the loop) can land
   * on the same exit_target, or in the range walked below, with a smaller
   * pointer, so the counted exit must be the loop's only way out. */
  for (int j = loop->start_idx; j <= loop->end_idx; j++) {
    IRQuadCompact *lq = &ir->compact_instructions[j];
    if (lq->op == TCCIR_OP_IJUMP || lq->op == TCCIR_OP_SWITCH_TABLE || lq->op == TCCIR_OP_INLINE_ASM)
      return 0; /* an asm goto leaves the loop too */
    if ((lq->op != TCCIR_OP_JUMP && lq->op != TCCIR_OP_JUMPIF) || j == jmpif_idx)
      continue;
    int lt = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_dest(ir, lq));
    if (lt < loop->start_idx || lt > loop->end_idx)
      return 0;
  }

  PtrIV pivs[PTRIV_MAX];
  int n_pivs = 0;
  for (int j = loop->start_idx; j <= loop->end_idx && n_pivs < PTRIV_MAX; j++) {
    int32_t v_vr;
    int v_step;
    if (!ptr_iv_find_loop_step(ir, loop, j, &v_vr, &v_step))
      continue;
    int is_counter = 0;
    for (int k = 0; k < num_ivs; k++) {
      if (ivs[k].vreg == v_vr) { is_counter = 1; break; }
    }
    if (is_counter)
      continue;

    /* The exit test can sit mid-loop: when the pointer step is before it and
     * the counter step after it, the exit traversal steps the pointer but not
     * the counter, so the pointer runs trip_count + 1 times and the
     * init + step * trip_count substitution is off by one step. */
    if (side_ok && !side_ok(side_ok_ctx, jmpif_idx, j, primary->def_idx))
      continue;

    if (step_ok && !step_ok(step_ok_ctx, j))
      continue;

    /* A call or a store through &p writes it unseen. */
    if (tcc_ir_vreg_flag_addrtaken_get(ir, v_vr) || !ptr_iv_unique_loop_def(ir, loop, v_vr, j))
      continue;

    int init_off, is_llocal, is_param, init_idx, btype;
    if (!ptr_iv_find_init(ir, v_vr, loop->preheader_idx,
                          &init_off, &is_llocal, &is_param, &init_idx, &btype))
      continue;

    int64_t final_off64 = (int64_t)init_off + (int64_t)v_step * (int64_t)trip_count;
    if (final_off64 != (int32_t)final_off64)
      continue;

    pivs[n_pivs].vreg      = v_vr;
    pivs[n_pivs].init_off  = init_off;
    pivs[n_pivs].step      = v_step;
    pivs[n_pivs].init_idx  = init_idx;
    pivs[n_pivs].def_idx   = j;
    pivs[n_pivs].is_llocal = is_llocal;
    pivs[n_pivs].is_param  = is_param;
    pivs[n_pivs].btype     = btype;
    n_pivs++;
  }

  if (n_pivs == 0)
    return 0;

  int guard = -1;
  for (int g = primary->init_idx + 1; g + 1 < loop->start_idx && guard < 0; g++)
    if (loop_is_zero_trip_guard(ir, g, primary->vreg, limit, cond, exit_target))
      guard = g;
  if (!piv_exit_only_from_loop(ir, jmpif_idx, guard, exit_target))
    return 0;

  /* Trip count > 0 proves the rotated loop's zero-trip guard never fires. */
  if (guard >= 0)
  {
    int gjt = (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[guard + 1]);
    ir->compact_instructions[guard].op = TCCIR_OP_NOP;
    ir->compact_instructions[guard + 1].op = TCCIR_OP_NOP;
    if (out_cfg_changes)
      (*out_cfg_changes)++;
    if (gjt >= 0 && gjt < ir->next_instruction_index)
    {
      int has_other_in_edge = 0;
      for (int s = 0; s < ir->next_instruction_index && !has_other_in_edge; s++)
      {
        IRQuadCompact *sq = &ir->compact_instructions[s];
        if ((sq->op == TCCIR_OP_JUMP || sq->op == TCCIR_OP_JUMPIF) && (int)tcc_ir_op_dest_imm(ir, sq) == gjt)
          has_other_in_edge = 1;
      }
      if (!has_other_in_edge)
        ir->compact_instructions[gjt].is_jump_target = 0;
    }
  }

  /* A merge or backward jump after exit_target may carry a different V: retire all. */
  int live[PTRIV_MAX];
  for (int p = 0; p < n_pivs; p++) live[p] = 1;

  int total = 0;
  int n = ir->next_instruction_index;
  for (int j = exit_target; j < n; j++) {
    IRQuadCompact *q = &ir->compact_instructions[j];
    /* Before the NOP skip: a NOP can be the merge. */
    if (j > exit_target && q->is_jump_target) {
      for (int p = 0; p < n_pivs; p++) live[p] = 0;
    }
    if (q->op == TCCIR_OP_NOP)
      continue;

    int any_live = 0;
    for (int p = 0; p < n_pivs; p++) if (live[p]) { any_live = 1; break; }
    if (!any_live)
      break;

    /* Reads must be substituted before the redef check below. */
    int subs_here = 0;
    for (int p = 0; p < n_pivs; p++) {
      if (!live[p]) continue;
      int32_t final_off = (int32_t)((int64_t)pivs[p].init_off +
                                    (int64_t)pivs[p].step * (int64_t)trip_count);
      IROperand repl = irop_make_stackoff(-1, final_off, /*is_lval*/ 0, pivs[p].is_param,
                                          pivs[p].btype);
      subs_here += ptr_iv_subst_uses_in_instr(ir, j, pivs[p].vreg, repl);
    }
    total += subs_here;

    if (subs_here > 0 && q->op == TCCIR_OP_CMP) {
      int folded_cfg = 0;
      piv_fold_substituted_cmp(ir, j, exit_target, &folded_cfg);
      if (folded_cfg && out_cfg_changes)
        (*out_cfg_changes)++;
    }

    /* A STORE through a vreg-deref does not redefine it. */
    if (irop_config[q->op].has_dest) {
      IROperand dest = tcc_ir_op_get_dest(ir, q);
      if (!(q->op == TCCIR_OP_STORE && dest.is_lval && !irop_is_local(dest))) {
        int32_t dvr = irop_get_vreg(dest);
        if (dvr >= 0) {
          for (int p = 0; p < n_pivs; p++) {
            if (live[p] && pivs[p].vreg == dvr)
              live[p] = 0;
          }
        }
      }
    }

    if (q->op == TCCIR_OP_JUMP) {
      int64_t jd_imm = tcc_ir_op_dest_imm(ir, q);
      int t = (int)jd_imm;
      if (t <= j) {
        for (int p = 0; p < n_pivs; p++) live[p] = 0;
      }
    }
  }

  return total;
}

/* The sweep stops at any CFG-invalidating change and rebuilds; this caps the retries. */
#define SSA_PTR_IV_EXIT_SUBST_MAX_PASSES 4

typedef struct {
  IRCFG *cfg;
  const uint8_t *member;
  int header_b;
  int latch_b;
} PivStepCtx;

/* Is block B on a cycle that does not pass through HEADER, i.e. inside a loop
 * nested in the candidate? */
static int piv_on_inner_cycle(const IRCFG *cfg, const uint8_t *member, int header_b, int b)
{
  uint8_t *seen = tcc_mallocz(cfg->num_blocks);
  int *stack = tcc_malloc(sizeof(int) * cfg->num_blocks);
  int top = 0, found = 0;
  stack[top++] = b;
  while (top && !found)
  {
    const IRBasicBlock *bb = &cfg->blocks[stack[--top]];
    for (int i = 0; i < bb->num_succs; i++)
    {
      int n = bb->succs[i];
      if (n == b)
        found = 1;
      else if (n >= 0 && n < cfg->num_blocks && n != header_b && member[n] && !seen[n])
      {
        seen[n] = 1;
        stack[top++] = n;
      }
    }
  }
  tcc_free(seen);
  tcc_free(stack);
  return found;
}

static int piv_step_dominates_latch(void *vctx, int instr_idx)
{
  PivStepCtx *ctx = vctx;
  if (instr_idx < 0 || instr_idx >= ctx->cfg->num_instrs)
    return 0;
  int b = ctx->cfg->instr_to_block[instr_idx];
  if (b < 0 || b >= ctx->cfg->num_blocks || !ctx->member[b])
    return 0;
  if (b != ctx->header_b && piv_on_inner_cycle(ctx->cfg, ctx->member, ctx->header_b, b))
    return 0;
  return tcc_ir_cfg_dominates(ctx->cfg, b, ctx->latch_b);
}

/* A step runs on the exit traversal exactly when its block dominates the exit
 * branch's block (the loop is single-entry with the exit branch as its only
 * way out, so the traversal ends there).  Two steps run the same number of
 * times before the exit iff both dominate it or neither does. */
static int piv_same_exit_side(void *vctx, int jmpif_idx, int instr_a, int instr_b)
{
  PivStepCtx *ctx = vctx;
  int b_exit = ctx->cfg->instr_to_block[jmpif_idx];
  int b_a = ctx->cfg->instr_to_block[instr_a];
  int b_b = ctx->cfg->instr_to_block[instr_b];
  if (b_exit < 0 || b_a < 0 || b_b < 0)
    return 0;
  return tcc_ir_cfg_dominates(ctx->cfg, b_a, b_exit) ==
         tcc_ir_cfg_dominates(ctx->cfg, b_b, b_exit);
}

/* `member` must be num_blocks bytes of caller-owned scratch. */
static int piv_try_candidate(TCCIRState *ir, IRCFG *cfg, int header_b,
                             int latch_b, uint8_t *member, int *out_cfg_changes)
{
  IRBasicBlock *hb = &cfg->blocks[header_b];

  *out_cfg_changes = 0;
  fie_collect_members(cfg, header_b, latch_b, member);

  /* Single-entry: header preds must be exactly {out-of-loop pred, latch}. */
  int entry_pred = fie_entry_pred(hb, latch_b, member);
  if (entry_pred < 0)
    return 0;

  for (int b = 0; b < cfg->num_blocks; b++) {
    if (!member[b] || b == header_b)
      continue;
    IRBasicBlock *bb = &cfg->blocks[b];
    for (int i = 0; i < bb->num_preds; i++)
      if (!member[bb->preds[i]])
        return 0;
  }

  /* The preheader must lie in the entry pred so inits come from the entering path. */
  int preheader = hb->start_idx - 1;
  while (preheader >= 0) {
    IRQuadCompact *ph = &ir->compact_instructions[preheader];
    if (ph->op != TCCIR_OP_JUMP && ph->op != TCCIR_OP_JUMPIF)
      break;
    preheader--;
  }
  if (preheader < 0)
    return 0;
  if (cfg->instr_to_block[preheader] != entry_pred)
    return 0;

  /* end_idx spans all members: bodies may be laid out beyond the latch in flat order. */
  IRLoop loop;
  memset(&loop, 0, sizeof(loop));
  loop.header_idx = hb->start_idx;
  loop.start_idx = hb->start_idx;
  loop.end_idx = cfg->blocks[latch_b].end_idx - 1;
  for (int b = 0; b < cfg->num_blocks; b++) {
    if (member[b] && cfg->blocks[b].end_idx - 1 > loop.end_idx)
      loop.end_idx = cfg->blocks[b].end_idx - 1;
  }
  loop.preheader_idx = preheader;

  PivStepCtx sctx = {cfg, member, header_b, latch_b};
  return ptr_iv_exit_subst_loop(ir, &loop, piv_step_dominates_latch, &sctx,
                                piv_same_exit_side, &sctx,
                                out_cfg_changes);
}

static int piv_cand_step(TCCIRState *ir, IRCFG *cfg, const FieCand *cand,
                         uint8_t *member, int *out_stop_pass, int *out_repeat)
{
  int cfg_changes = 0;
  int subs = piv_try_candidate(ir, cfg, cand->header_b, cand->latch_b, member,
                               &cfg_changes);
  if (subs > 0 || cfg_changes > 0)
    LOG_LOOP_OPT("ssa:ptr_iv_exit_subst: header_b=%d latch_b=%d "
                 "subs=%d cfg_changes=%d",
                 cand->header_b, cand->latch_b, subs, cfg_changes);
  if (cfg_changes > 0) {
    *out_stop_pass = 1;
    *out_repeat = 1;
  }
  return subs + cfg_changes;
}

int ssa_opt_ptr_iv_exit_subst(TCCIRState *ir)
{
  return fie_run_cands(ir, SSA_PTR_IV_EXIT_SUBST_MAX_PASSES, piv_cand_step,
                       NULL);
}
