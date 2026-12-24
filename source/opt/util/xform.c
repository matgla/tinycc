/*
 *  TCC IR - Transform legality range checks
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
#include "opt_range.h"
#include "opt_utils.h"

int ir_xform_same_block(TCCIRState *ir, int from_idx, int to_idx)
{
  /* Control flow only: what the instructions do is the caller's business. */
  const uint32_t not_control = IR_HZ_CALL | IR_HZ_CALL_PARAM | IR_HZ_CALL_SEQ | IR_HZ_MEM_READ | IR_HZ_MEM_WRITE |
                               IR_HZ_UPDATES_SRC | IR_HZ_VLA | IR_HZ_CHAIN | IR_HZ_HINT | IR_HZ_FLAGS_SET |
                               IR_HZ_FLAGS_READ | IR_HZ_VOLATILE | IR_HZ_DEST_LVAL | IR_HZ_DEST_STACKOFF |
                               IR_HZ_SRC_LVAL;
  if (to_idx < from_idx)
    return 1; /* IR_LEGACY_GAP: an inverted range counts as one block */
  return ir_range_safe_except(ir, from_idx, to_idx,
                              IR_HZ_ALL & ~(not_control | IR_LEGACY_GAP_HZ(IR_HZ_JOIN | IR_HZ_JOIN_END | IR_HZ_RETURN |
                                                                           IR_HZ_TRAP | IR_HZ_NONLOCAL | IR_HZ_ASM)),
                              IR_LEGACY_GAP_OPS(TCCIR_OP_IJUMP, TCCIR_OP_SWITCH_TABLE));
}

int ir_xform_range_preserves_memory(TCCIRState *ir, int lo, int hi)
{
  /* Reads, the flags and register-only call setup leave memory alone.  A jump
   * target lets another path's stores execute between the operand's old and
   * new read points (IR_HZ_JOIN, NOP ones included) -- `hi` itself too
   * (IR_HZ_JOIN_END: a back edge entering there).  A store through a
   * destination operand is a write, a volatile access in between would be
   * reordered with the moved read, and a TRAP ends the path. */
  return ir_range_safe(ir, lo, hi,
                       IR_HZ_ALL & ~(IR_HZ_MEM_READ | IR_HZ_SRC_LVAL | IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ |
                                     IR_HZ_CALL_PARAM | IR_HZ_CALL_SEQ | IR_HZ_UPDATES_SRC | IR_HZ_HINT));
}

int ir_xform_indexed_operands_hold(TCCIRState *ir, int from_idx, int to_idx,
                                   int32_t vr1, int32_t vr2)
{
  if (!ir_xform_same_block(ir, from_idx, to_idx))
    return 0;
  int check_mem = ((vr1 >= 0 && tcc_ir_vreg_flag_addrtaken_get(ir, vr1)) ||
                   (vr2 >= 0 && tcc_ir_vreg_flag_addrtaken_get(ir, vr2)));
  for (int j = from_idx + 1; j < to_idx; j++) {
    IRQuadCompact *bq = &ir->compact_instructions[j];
    if (bq->op == TCCIR_OP_NOP)
      continue;
    if (bq->op != TCCIR_OP_STORE_INDEXED && bq->op != TCCIR_OP_STORE_POSTINC &&
        !(bq->op == TCCIR_OP_STORE && tcc_ir_op_dest_is_lval(ir, bq) && !tcc_ir_op_dest_is_local(ir, bq)) &&
        tcc_ir_op_dest_has_vreg(ir, bq)) {
      int32_t dvr = tcc_ir_op_dest_vreg(ir, bq);
      if ((vr1 >= 0 && dvr == vr1) || (vr2 >= 0 && dvr == vr2))
        return 0;
    }
    if (check_mem &&
        (ir_op_has(bq->op, IR_HZ_CALL | IR_HZ_ASM | IR_HZ_MEM_WRITE | IR_HZ_CHAIN | IR_HZ_NONLOCAL) ||
         bq->op == TCCIR_OP_STORE_INDEXED || bq->op == TCCIR_OP_STORE_POSTINC ||
         (bq->op == TCCIR_OP_STORE && !tcc_ir_op_dest_is_local(ir, bq))))
      return 0;
  }
  return 1;
}