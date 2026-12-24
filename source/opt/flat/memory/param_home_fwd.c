/*
 *  TCC IR - Parameter home forwarding (flat, pre-SSA)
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

#include <limits.h>

#include "ir.h"
#include "opt.h"
#include "opt_engine.h"
#include "opt_du.h"
#include "opt_xform.h"
#include "opt_utils.h"
#include "opt_alias.h"
#include "opt_loop_utils.h"
/* The entry-block LOAD before `before` that defines TEMP `vr` from a word of
 * the incoming stack arguments (a split struct's stack word copied into its
 * home, params.c), or -1. */
static int phf_stack_word_load(TCCIRState *ir, int before, int32_t vr)
{
  for (int j = before - 1; j >= 0; j--)
  {
    IRQuadCompact *lq = &ir->compact_instructions[j];
    if (lq->op == TCCIR_OP_NOP || !irop_config[lq->op].has_dest || tcc_ir_op_dest_vreg(ir, lq) != vr)
      continue;
    if (lq->op != TCCIR_OP_LOAD)
      return -1;
    IROperand a = tcc_ir_op_get_src1(ir, lq);
    if (irop_get_tag(a) != IROP_TAG_STACKOFF || !a.is_param || !a.is_lval || irop_is_llocal(a) || irop_get_vreg(a) >= 0 ||
        irop_get_btype(a) != IROP_BTYPE_INT32 || irop_is_64bit(a) || a.is_complex || irop_get_stack_offset(a) < 0 ||
        tcc_ir_access_is_volatile(ir, a))
      return -1;
    return j;
  }
  return -1;
}

// Immutable, unescaped parameter homes can use their incoming word values.
#define PHF_MAX 32
int tcc_ir_opt_param_home_fwd(TCCIRState *ir)
{
  const int n = ir->next_instruction_index;
  if (n == 0 || ir->inline_asm_count || ir->func_has_label_addr || tcc_ir_calls_returns_twice(ir) ||
      ir->has_static_chain || (tcc_state && tcc_state->nb_nested_funcs > 0))
    return 0;
  int has_call = 0;
  for (int i = 0; i < n; i++)
    if (ir->compact_instructions[i].op == TCCIR_OP_FUNCCALLVOID || ir->compact_instructions[i].op == TCCIR_OP_FUNCCALLVAL)
      has_call = 1;

  struct PhfHome
  {
    int off, idx, bad, keep;
    int def; /* the defining stack-word LOAD of a TEMP value, else -1 */
    IROperand p;
  } h[PHF_MAX];
  int nh = 0;
  for (int i = 0; i < n && nh < PHF_MAX; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->is_jump_target && i > 0)
      break;
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF || q->op == TCCIR_OP_IJUMP ||
        q->op == TCCIR_OP_SWITCH_TABLE || q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID)
      break;
    if (q->op != TCCIR_OP_STORE)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q), s = tcc_ir_op_get_src1(ir, q);
    if (irop_get_tag(d) != IROP_TAG_STACKOFF || !irop_is_local(d) || !d.is_lval || irop_is_llocal(d) ||
        irop_get_vreg(d) >= 0 || irop_get_btype(d) != IROP_BTYPE_INT32 || irop_is_64bit(d) || d.is_complex ||
        tcc_ir_access_is_volatile(ir, d))
      continue;
    int32_t pv = irop_get_vreg(s);
    if (pv < 0 || s.is_lval || irop_is_local(s) || irop_is_llocal(s) || irop_get_btype(s) != IROP_BTYPE_INT32 ||
        irop_is_64bit(s) || s.is_complex)
      continue;
    /* A PARAM vreg, or a TEMP holding an incoming stack word. */
    int def = -1;
    if (TCCIR_DECODE_VREG_TYPE(pv) == TCCIR_VREG_TYPE_TEMP)
    {
      def = phf_stack_word_load(ir, i, pv);
      if (def < 0)
        continue;
    }
    else if (TCCIR_DECODE_VREG_TYPE(pv) != TCCIR_VREG_TYPE_PARAM)
      continue;
    const int off = irop_get_stack_offset(d);
    if (off & 3)
      continue;
    int dup = 0;
    for (int k = 0; k < nh; k++)
      if (h[k].off == off)
        dup = h[k].bad = 1;
    if (!dup)
      h[nh++] = (struct PhfHome){.off = off, .idx = i, .bad = 0, .def = def, .p = s};
  }
  if (!nh)
    return 0;
  int lo = h[0].off, hi = h[0].off + 4;
  for (int k = 1; k < nh; k++)
  {
    if (h[k].off < lo)
      lo = h[k].off;
    if (h[k].off + 4 > hi)
      hi = h[k].off + 4;
  }

  /* Every other reference to the home area. */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int entry = 0;
    for (int k = 0; k < nh; k++)
      entry |= h[k].idx == i;
    if (entry)
      continue;
    const int store_class = q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
                            q->op == TCCIR_OP_STORE_POSTINC;
    for (int s = 0; s < 4; s++)
    {
      IROperand op;
      if (s == 0) { if (!irop_config[q->op].has_dest) continue; op = tcc_ir_op_get_dest(ir, q); }
      else if (s == 1) { if (!irop_config[q->op].has_src1) continue; op = tcc_ir_op_get_src1(ir, q); }
      else if (s == 2) { if (!irop_config[q->op].has_src2) continue; op = tcc_ir_op_get_src2(ir, q); }
      else { if (!ir_op_has(q->op, IROP_A_SLOT3)) continue; op = ir->iroperand_pool[q->operand_base + 3]; }
      /* A parameter vreg (or stack-word TEMP) written anywhere else is not
       * the entry value. */
      int32_t vr = irop_get_vreg(op);
      if (s == 0 && vr >= 0 &&
          (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_PARAM || TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP) &&
          q->op != TCCIR_OP_FUNCPARAMVAL && q->op != TCCIR_OP_FUNCPARAMVOID)
        for (int k = 0; k < nh; k++)
          if (irop_get_vreg(h[k].p) == vr && h[k].def != i)
            h[k].bad = 1;
      if (irop_get_tag(op) != IROP_TAG_STACKOFF || !irop_is_local(op) || irop_is_llocal(op) || vr >= 0)
        continue;
      const int o = irop_get_stack_offset(op);
      if (!op.is_lval)
      {
        /* Its address: anything in its object could be reached through it.  The
           object may start below the homes (`s.w[2] = a; return s.w[i];`). */
        int olo, ohi;
        if (!tcc_ir_frame_object_at(ir, o, &olo, &ohi))
          olo = o, ohi = hi;
        if (olo < hi && ohi > lo)
          return 0;
        continue;
      }
      int w = irop_is_64bit(op) ? 8 : ir_opt_store_btype_size_bytes(irop_get_btype(op));
      /* A complex read observes both components, including the next home. */
      if (op.is_complex)
        w *= irop_complex_mul(op);
      if (w <= 0)
        w = irop_get_btype(op) == IROP_BTYPE_STRUCT ? hi - lo : 4;
      if (o + w <= lo || o >= hi)
        continue;
      if (s == 0 && (store_class || q->op == TCCIR_OP_BLOCK_COPY))
      {
        if (q->op != TCCIR_OP_STORE)
          return 0; /* an indexed or block write into the homes */
        for (int k = 0; k < nh; k++)
          if (o < h[k].off + 4 && o + w > h[k].off)
            h[k].bad = 1;
      }
      else if (s == 0)
        return 0; /* some other write of the slot */
      else
        for (int k = 0; k < nh; k++)
          if (o < h[k].off + 4 && o + w > h[k].off &&
              (o != h[k].off || w != 4 || irop_get_btype(op) != IROP_BTYPE_INT32 ||
               op.is_complex || tcc_ir_access_is_volatile(ir, op)))
            h[k].keep = 1;
    }
  }

  if (has_call) {
    IRLoops *loops = tcc_ir_detect_loops(ir);
    int candidates = 0;
    for (int k = 0; k < nh; ++k)
      candidates += !h[k].bad;
    int budget = loops && loops->num_loops ? tcc_ir_loop_call_promotion_budget(ir, loops) : 0;
    tcc_ir_free_loops(loops);
    if (candidates > budget)
      return 0;
  }

  int changes = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int entry = 0;
    for (int k = 0; k < nh; k++)
      entry |= h[k].idx == i;
    if (entry)
      continue;
    for (int s = 1; s < 4; s++)
    {
      IROperand op;
      if (s == 1) { if (!irop_config[q->op].has_src1) continue; op = tcc_ir_op_get_src1(ir, q); }
      else if (s == 2) { if (!irop_config[q->op].has_src2) continue; op = tcc_ir_op_get_src2(ir, q); }
      else { if (!ir_op_has(q->op, IROP_A_SLOT3)) continue; op = ir->iroperand_pool[q->operand_base + 3]; }
      if (irop_get_tag(op) != IROP_TAG_STACKOFF || !irop_is_local(op) || !op.is_lval || irop_is_llocal(op) ||
          irop_get_vreg(op) >= 0 || irop_get_btype(op) != IROP_BTYPE_INT32 || irop_is_64bit(op) || op.is_complex ||
          tcc_ir_access_is_volatile(ir, op))
        continue;
      const int o = irop_get_stack_offset(op);
      for (int k = 0; k < nh; k++)
      {
        if (h[k].bad || h[k].off != o)
          continue;
        IROperand p = h[k].p;
        if (s == 1)
          tcc_ir_op_set_src1(ir, q, p);
        else if (s == 2)
          tcc_ir_op_set_src2(ir, q, p);
        else
          ir->iroperand_pool[q->operand_base + 3] = p;
        changes++;
        break;
      }
    }
  }
  for (int k = 0; k < nh; k++)
    if (!h[k].bad && !h[k].keep)
    {
      ir->compact_instructions[h[k].idx].op = TCCIR_OP_NOP;
      changes++;
    }
  return changes;
}
