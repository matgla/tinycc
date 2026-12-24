/*
 *  TCC IR - Decrement-to-carry loop rewrite
 *
 *  Copyright (c) 2026 Mateusz Stadnik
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
#include "licm.h"
#include "opt.h"
#include "opt_du.h"
#include "opt_xform.h"
#include "opt_utils.h"
#include "opt_loop_utils.h"

/* V read as a value operand, a MAC's accumulator included. */
static int dtc_op_reads_counter(TCCIRState *ir, IRQuadCompact *q, int32_t v)
{
  return (irop_config[q->op].has_src1 && tcc_ir_op_src1_vreg(ir, q) == v) ||
         (irop_config[q->op].has_src2 && tcc_ir_op_src2_vreg(ir, q) == v) ||
         (tcc_ir_op_has_value_slot3(q->op) && tcc_ir_op_accum_vreg(ir, q) == v);
}

/* Ops allowed in the latch reschedule window between the counter SUB and the
 * latch CMP: no control flow (the window ops keep their relative order, and a
 * branch target inside it would let a path reach the CMP without running the
 * SUB), and nothing that mentions the counter vreg. */
static int dtc_window_op_ok(TCCIRState *ir, IRQuadCompact *q, int32_t v)
{
  switch (q->op)
  {
  case TCCIR_OP_JUMP:
  case TCCIR_OP_JUMPIF:
  case TCCIR_OP_IJUMP:
  case TCCIR_OP_SWITCH_TABLE:
  case TCCIR_OP_SWITCH_LOAD:
  case TCCIR_OP_RETURNVALUE:
  case TCCIR_OP_RETURNVOID:
  case TCCIR_OP_INLINE_ASM:
  case TCCIR_OP_FUNCCALLVAL:
  case TCCIR_OP_FUNCCALLVOID:
  case TCCIR_OP_FUNCPARAMVAL:
  case TCCIR_OP_FUNCPARAMVOID:
    return 0;
  default:
    break;
  }
  if (q->is_jump_target)
    return 0;
  if (irop_config[q->op].has_dest && tcc_ir_op_dest_vreg(ir, q) == v)
    return 0;
  return !dtc_op_reads_counter(ir, q, v);
}

/* The counter operand as the pattern requires it: a plain (non-deref)
 * 32-bit non-volatile vreg. */
static int dtc_counter_operand_ok(TCCIRState *ir, IROperand op)
{
  return irop_has_vreg(op) && !irop_op_is_lval(op) && op.btype != IROP_BTYPE_INT64 &&
         !tcc_ir_access_is_volatile(ir, op);
}

/* A CFG block whose instructions are all NOPs: the layout padding between a
 * guard/latch and the following block, which the CFG may keep as its own block
 * on the fall-through path. */
static int dtc_block_is_nop_pad(TCCIRState *ir, IRCFG *cfg, int b)
{
  if (b < 0 || b >= cfg->num_blocks)
    return 0;
  for (int i = cfg->blocks[b].start_idx; i < cfg->blocks[b].end_idx; i++)
    if (ir->compact_instructions[i].op != TCCIR_OP_NOP)
      return 0;
  return 1;
}

/* The block `b`, resolved up through NOP-only fall-through padding to the
 * first real block that reaches it; -1 when the chain is not a simple
 * single-predecessor padding chain. */
static int dtc_resolve_through_nop_pad(TCCIRState *ir, IRCFG *cfg, int b)
{
  int hops = 0;
  while (dtc_block_is_nop_pad(ir, cfg, b))
  {
    if (++hops > 4 || cfg->blocks[b].num_preds != 1)
      return -1;
    b = cfg->blocks[b].preds[0];
  }
  return b;
}

/* A write of V whose value does not come from V, so it replaces what the loop
 * left in it.  `V <-- V op #K` is not such a write: what it stores still
 * carries the loop's value (and it reads V, which the scan below sees). */
static int dtc_op_redefines_counter(TCCIRState *ir, IRQuadCompact *q, int32_t v)
{
  if (!irop_config[q->op].has_dest || tcc_ir_op_dest_vreg(ir, q) != v)
    return 0;
  if (tcc_ir_op_dest_is_lval(ir, q))
    return 0; /* a store through an lval home, not a write to V */
  return !dtc_op_reads_counter(ir, q, v);
}

/* What the counter audit answers: whether a read of V can still see the value
 * the loop left in it, and whether one block stands on every way out of the
 * loop, where a fixup could undo the shift for all of them at once. */
typedef struct DtcAudit
{
  int live_after;   /* some read after the loop sees the loop's value */
  int single_exit;  /* the loop leaves through one block reached from no other */
  int exit_idx;     /* that block's first instruction, -1 unless single_exit */
} DtcAudit;

/* Whether some read of V can still see the value the loop left in it, and where
 * a fixup would reach it.  Both questions are answered on the CFG, not on the
 * layout: only the blocks an edge out of the loop reaches run after it — which
 * includes code laid out before the loop that a `goto` back to it enters — and a
 * redefinition hides the value from a read only where it sits on every path from
 * an exit to that read.  A redefinition standing on one path out of the loop, an
 * arm of an if or the body of a later loop, leaves the reads on the other paths
 * seeing it, which is what a scan of the instructions after the loop that stops
 * at the first redefinition gets wrong. */
static DtcAudit dtc_audit_counter(TCCIRState *ir, IRCFG *cfg, const uint8_t *member,
                                  int guard_jmpif, int latch_jmpif, int32_t v)
{
  DtcAudit a;
  a.live_after = 0;
  a.single_exit = 0;
  a.exit_idx = -1;

  int n = ir->next_instruction_index;
  int nb = cfg->num_blocks;
  /* Two allocations hold the whole audit: after / root / killed as per-block
   * flags, redef_at / the walk order / the exit roots as per-block ints. */
  uint8_t *flags = tcc_mallocz((size_t)nb * 3);
  int *ints = tcc_malloc(sizeof(int) * (size_t)nb * 3);
  uint8_t *after = flags, *root = flags + nb, *killed = flags + 2 * nb;
  int *redef_at = ints, *order = ints + nb, *roots = ints + 2 * nb;
  int n_roots = 0, n_order = 0;

  int exit_idx = (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[guard_jmpif]);
  int ft = latch_jmpif + 1;
  while (ft < n && ir->compact_instructions[ft].op == TCCIR_OP_NOP)
    ft++;

  /* An edge out of the loop enters a block that runs after the loop; so does
   * every edge out of one of those blocks.  `order` doubles as the queue. */
  for (int b = 0; b < nb; b++)
  {
    if (!member[b])
      continue;
    IRBasicBlock *bb = &cfg->blocks[b];
    for (int s = 0; s < bb->num_succs; s++)
    {
      int t = bb->succs[s];
      if (t >= 0 && t < nb && !member[t] && !after[t])
      {
        after[t] = root[t] = 1;
        roots[n_roots++] = t;
        order[n_order++] = t;
      }
    }
  }
  /* The zero-trip guard is no member, yet its exit edge carries the shifted
   * counter too.  Its target is a root of its own unless the latch falls
   * through to the same code. */
  int gt = exit_idx >= 0 && exit_idx < n ? cfg->instr_to_block[exit_idx] : -1;
  if (gt >= 0 && gt < nb && !member[gt])
  {
    if (!root[gt] && ft != exit_idx)
      roots[n_roots++] = gt;
    root[gt] = 1;
    if (!after[gt])
    {
      after[gt] = 1;
      order[n_order++] = gt;
    }
  }
  for (int k = 0; k < n_order; k++)
  {
    IRBasicBlock *bb = &cfg->blocks[order[k]];
    for (int s = 0; s < bb->num_succs; s++)
    {
      int t = bb->succs[s];
      if (t >= 0 && t < nb && !after[t])
      {
        after[t] = 1;
        order[n_order++] = t;
      }
    }
  }

  for (int b = 0; b < nb; b++)
    redef_at[b] = -1; /* the first write of V in the block, if it has one */
  for (int i = 0; i < n; i++)
  {
    int b = cfg->instr_to_block[i];
    if (b < 0 || b >= nb || !after[b])
      continue;
    if (!dtc_op_redefines_counter(ir, &ir->compact_instructions[i], v))
      continue;
    if (redef_at[b] < 0 || i < redef_at[b])
      redef_at[b] = i;
  }

  /* killed[b]: every path from an exit to the entry of b writes V.  An exit edge
   * itself carries the loop's value, so the roots stay clear; a path into b ends
   * at one of b's predecessors, and a straight-line block passes a write on
   * every path through it.  Monotone, so sweeping until nothing changes is the
   * least fixed point; a block reachable from an exit always has a predecessor
   * that is, so `every` is never vacuous. */
  for (int round = 0; round < n_order; round++)
  {
    int changed = 0;
    for (int k = 0; k < n_order; k++)
    {
      int b = order[k];
      if (root[b] || killed[b])
        continue;
      IRBasicBlock *bb = &cfg->blocks[b];
      int every = 1;
      for (int p = 0; p < bb->num_preds; p++)
      {
        int pr = bb->preds[p];
        if (pr < 0 || pr >= nb || !after[pr])
          continue; /* not a way an exit reaches this block */
        if (!killed[pr] && redef_at[pr] < 0)
        {
          every = 0;
          break;
        }
      }
      if (every)
      {
        killed[b] = 1;
        changed = 1;
      }
    }
    if (!changed)
      break;
  }

  /* Reads after the loop.  Inside the loop the counter feeds only its own two
   * tests, which the audit below holds; outside it, a read the loop's value
   * reaches is live unless something on every path to it replaced V first. */
  for (int i = 0; i < n && !a.live_after; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int b = cfg->instr_to_block[i];
    if (b < 0 || b >= nb || !after[b] || member[b])
      continue;
    if (!dtc_op_reads_counter(ir, q, v))
      continue;
    if (killed[b] || (redef_at[b] >= 0 && redef_at[b] < i))
      continue;
    a.live_after = 1;
  }

  /* The common exit: the guard's jump target, which must also be where the latch
   * falls through, reached from no other block, and the only block the loop
   * reaches at all (a break, a computed jump or an asm goto out of the body is a
   * second exit that leaves the shifted value and runs no fixup).  A guard that
   * jumps past the last instruction leaves the function itself: no block owns
   * that position, so the audit has no block to name and reports no common exit
   * (the rewrite still holds when nothing after the loop reads V). */
  if (n_roots == 1 && ft == exit_idx && exit_idx >= 0 && exit_idx < n)
  {
    int eb = cfg->instr_to_block[exit_idx];
    IRBasicBlock *ebb = &cfg->blocks[eb];
    int guard_b = cfg->instr_to_block[guard_jmpif];
    int latch_b = cfg->instr_to_block[latch_jmpif];
    if (ebb->num_preds == 2)
    {
      a.single_exit = 1;
      for (int q = 0; q < ebb->num_preds; q++)
      {
        int pred = dtc_resolve_through_nop_pad(ir, cfg, ebb->preds[q]);
        if (pred != guard_b && pred != latch_b)
          a.single_exit = 0;
      }
    }
    if (a.single_exit)
      a.exit_idx = exit_idx;
  }

  tcc_free(flags);
  tcc_free(ints);
  return a;
}

/* Counted-down `for (; n >= K; n -= K)` loop -> guard-predecremented form whose
 * latch CMP reads the value the body just used, so the SUBS that computes the
 * next value re-derives identical flags and the codegen CMP skip applies:
 *
 *   CMP V,#K ; JMP exit if "<K"      ->   CMP V,#K ; V <-- V SUB #K ; JMP exit if "<K"
 *   body... ; V <-- V SUB #K ;            body... ; <window ops> ;
 *   CMP V,#K ; JMP body if ">=K"          CMP V,#K ; V <-- V SUB #K ; JMP body if ">=K"
 *
 * Both CMPs now compare the pre-decrement value against K -- exactly the
 * subtraction the flag-setting SUBS performs -- and each guards its JUMPIF.
 * The restructure is iteration-count preserving: the guard tests V0, iteration
 * i's latch tests the counter value the body saw, in both forms the body runs
 * while every test so far held (for any predicate, since the counter only
 * feeds the tests).  The body sees the counter shifted one K lower and every
 * exit leaves it one SUB lower, so the rewrite demands the counter be defined
 * nowhere inside the loop, and be read after the loop only where a
 * `V <-- V ADD #K` at a block every way out passes through can undo the shift
 * (dtc_audit_counter, dtc_try_region's counter audit).
 * Returns 1 if rewritten. */
int dtc_try_region_cfg(TCCIRState *ir, IRCFG *cfg, const uint8_t *member,
                       int start, int end, int header_idx, int update_cfg)
{
  int n = ir->next_instruction_index;

  /* Latch tail: [NOPs] JUMPIF <loop-cond> back to the header. */
  int j = end;
  while (j >= start && ir->compact_instructions[j].op == TCCIR_OP_NOP)
    j--;
  if (j < start || ir->compact_instructions[j].op != TCCIR_OP_JUMPIF)
    return 0;
  int latch_jmpif = j;

  int guard_cond;
  switch ((int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[latch_jmpif]))
  {
  case TOK_UGE:
    guard_cond = TOK_ULT;
    break;
  case TOK_UGT:
    guard_cond = TOK_ULE;
    break;
  case TOK_GE:
    guard_cond = TOK_LT;
    break;
  case TOK_GT:
    guard_cond = TOK_LE;
    break;
  default:
    return 0;
  }
  if ((int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[latch_jmpif]) != header_idx)
    return 0;

  /* Latch CMP: [NOP/ASSIGN moves] CMP V,#K feeding the back-edge. */
  int c = latch_jmpif - 1;
  while (c > start && (ir->compact_instructions[c].op == TCCIR_OP_NOP ||
                       ir->compact_instructions[c].op == TCCIR_OP_ASSIGN))
    c--;
  if (c < start || ir->compact_instructions[c].op != TCCIR_OP_CMP)
    return 0;
  IRQuadCompact *latch_cmp = &ir->compact_instructions[c];
  IROperand cmp_s1 = tcc_ir_op_get_src1(ir, latch_cmp);
  if (!dtc_counter_operand_ok(ir, cmp_s1) || !irop_is_immediate(tcc_ir_op_get_src2(ir, latch_cmp)))
    return 0;
  int32_t v = irop_get_vreg(cmp_s1);
  int64_t k = irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, latch_cmp));
  if (k == 0)
    return 0;

  /* Latch SUB: above the CMP, separated only by ops that neither branch,
 * mention V, nor are branched to. */
  int s = -1;
  for (int i = c - 1; i >= start && i >= c - 8; i--)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (q->op == TCCIR_OP_SUB && tcc_ir_op_dest_vreg(ir, q) == v &&
        tcc_ir_op_src1_vreg(ir, q) == v && tcc_ir_op_src2_is_imm(ir, q) &&
        tcc_ir_op_src2_imm(ir, q) == k)
    {
      s = i;
      break;
    }
    if (!dtc_window_op_ok(ir, q, v))
      return 0;
  }
  if (s < 0)
    return 0;
  IRQuadCompact *latch_sub = &ir->compact_instructions[s];
  if (tcc_ir_op_get_dest(ir, latch_sub).btype == IROP_BTYPE_INT64)
    return 0;

  /* Zero-trip guard: [NOPs] JUMPIF <exit-cond> past the loop, fed by
   * CMP V,#K.  The whole pair sits right before the loop body. */
  int g = start - 1;
  while (g >= 0 && ir->compact_instructions[g].op == TCCIR_OP_NOP)
    g--;
  if (g < 0 || ir->compact_instructions[g].op != TCCIR_OP_JUMPIF)
    return 0;
  int guard_jmpif = g;
  if ((int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[guard_jmpif]) != guard_cond)
    return 0;
  if ((int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[guard_jmpif]) <= end)
    return 0;

  g--;
  while (g >= 0 && ir->compact_instructions[g].op == TCCIR_OP_NOP)
    g--;
  if (g < 0 || ir->compact_instructions[g].op != TCCIR_OP_CMP)
    return 0;
  IRQuadCompact *guard_cmp = &ir->compact_instructions[g];
  if (tcc_ir_op_src1_vreg(ir, guard_cmp) != v || !tcc_ir_op_src2_is_imm(ir, guard_cmp) ||
      tcc_ir_op_src2_imm(ir, guard_cmp) != k)
    return 0;
  if (!dtc_counter_operand_ok(ir, tcc_ir_op_get_src1(ir, guard_cmp)))
    return 0;

  /* Single entry: the header's predecessors are exactly the guard's block and
   * the latch's block (NOP padding between blocks resolves to one of them), so
   * every entry runs the guard. */
  {
    int hb = cfg->instr_to_block[header_idx];
    IRBasicBlock *hbb = &cfg->blocks[hb];
    int latch_b = cfg->instr_to_block[latch_jmpif];
    int guard_b = cfg->instr_to_block[guard_jmpif];
    if (hbb->num_preds != 2)
      return 0;
    int latch_seen = 0, entry_pred = -1;
    for (int p = 0; p < hbb->num_preds; p++)
    {
      int pred = hbb->preds[p];
      if (pred == latch_b && !latch_seen)
        latch_seen = 1;
      else
        entry_pred = pred;
    }
    entry_pred = dtc_resolve_through_nop_pad(ir, cfg, entry_pred);
    if (!latch_seen || entry_pred != guard_b || member[entry_pred])
      return 0;
  }

  /* Counter audit.  Both exits (guard and latch) leave V exactly one K below the
   * source loop's exit value, so when no read after the loop can still see it the
   * rewrite is finished as-is, whatever other exits the loop has.  When one can,
   * one `V <-- V ADD #K` at the block every way out passes through restores the
   * source value on every path — and only there: the audit says whether such a
   * block exists at all, since a fixup in a block another path enters without
   * the loop would raise that path's counter for no reason. */
  DtcAudit au = dtc_audit_counter(ir, cfg, member, guard_jmpif, latch_jmpif, v);
  if (au.live_after && !au.single_exit)
    return 0;
  int exit_idx = au.live_after ? au.exit_idx : -1; /* fixup point, -1 = none needed */

  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (irop_config[q->op].has_src1 && tcc_ir_op_src1_vreg(ir, q) == v &&
        !(i == c || i == g || i == s || i > end || i < g))
      return 0;
    if (irop_config[q->op].has_src2 && tcc_ir_op_src2_vreg(ir, q) == v && i <= end)
      return 0;
    if (tcc_ir_op_has_value_slot3(q->op) && tcc_ir_op_accum_vreg(ir, q) == v && i >= g && i <= end)
      return 0;
    if (irop_config[q->op].has_dest && tcc_ir_op_dest_vreg(ir, q) == v &&
        !(i == s || i < g || i > end))
      return 0;
  }

  /* Apply: the old latch SUB is NOPed FIRST (an insert at the guard would
   * shift its index), and the pool is pre-ensured so no insert fails halfway. */
  IROperand sub_dest = tcc_ir_op_get_dest(ir, latch_sub);
  IROperand sub_src1 = tcc_ir_op_get_src1(ir, latch_sub);
  IROperand sub_src2 = tcc_ir_op_get_src2(ir, latch_sub);
  int c_blk = (update_cfg && cfg) ? cfg->instr_to_block[c] : -1;
  int g_blk = (update_cfg && cfg) ? cfg->instr_to_block[guard_jmpif] : -1;
  ir->compact_instructions[s].op = TCCIR_OP_NOP;
  tcc_ir_pool_ensure(ir, exit_idx >= 0 ? 9 : 6);
  /* Latch SUB moves after the latch CMP. */
  if (insert_instr_at(ir, c + 1, TCCIR_OP_SUB, sub_dest, sub_src1, sub_src2) < 0)
    return 0;
  if (c_blk >= 0)
    tcc_ir_cfg_note_insert_in_block(cfg, c + 1, c_blk);
  /* Guard gains the same pre-decrement between its CMP and JUMPIF. */
  if (insert_instr_at(ir, guard_jmpif, TCCIR_OP_SUB, sub_dest, sub_src1, sub_src2) < 0)
    return 0;
  if (g_blk >= 0)
  {
    if (guard_jmpif == cfg->blocks[g_blk].start_idx)
      tcc_ir_cfg_note_insert(cfg, guard_jmpif);
    else
      tcc_ir_cfg_note_insert_in_block(cfg, guard_jmpif, g_blk);
  }
  /* Counter read after the loop: restore the source exit value (+K) at the
   * common exit, before the first reader.  The guard JUMPIF sits one below its
   * SUB insert; its target was kept current by the inserts above, so the fixup
   * goes exactly there — and insert_instr_at's automatic retarget pushed the
   * guard's edge past the new instruction, so repoint it at the fixup to make
   * both exits run it. */
  if (exit_idx >= 0)
  {
    IRQuadCompact *gq = &ir->compact_instructions[guard_jmpif + 1];
    if (gq->op != TCCIR_OP_JUMPIF)
      return 0;
    int fixup_pos = (int)tcc_ir_op_dest_imm(ir, gq);
    int eb = (update_cfg && cfg && fixup_pos >= 0 && fixup_pos < cfg->num_instrs)
                 ? cfg->instr_to_block[fixup_pos]
                 : -1;
    if (insert_instr_at(ir, fixup_pos, TCCIR_OP_ADD, sub_dest, sub_src1, sub_src2) < 0)
      return 0;
    if (eb >= 0)
    {
      tcc_ir_cfg_note_insert_in_block(cfg, fixup_pos, eb);
      ir->compact_instructions[fixup_pos + 1].is_jump_target = 0;
    }
    gq = &ir->compact_instructions[guard_jmpif + 1]; /* the insert may realloc */
    ir->compact_instructions[fixup_pos].is_jump_target = 1;
    IROperand tgt;
    memset(&tgt, 0, sizeof(tgt));
    tgt.tag = IROP_TAG_IMM32;
    tgt.u.imm32 = fixup_pos;
    tcc_ir_op_set_dest(ir, gq, tgt);
  }
  return 1;
}

int dtc_try_region(TCCIRState *ir, IRCFG *cfg, const uint8_t *member,
                   int start, int end, int header_idx)
{
  return dtc_try_region_cfg(ir, cfg, member, start, end, header_idx, 0);
}
