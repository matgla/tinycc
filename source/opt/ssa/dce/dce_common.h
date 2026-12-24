/*
 *  TCC IR - SSA DCE: helpers shared by more than one sub-pass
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

#pragma once

#include <stdint.h>

struct IRSSAOptCtx;

/* Every dead-store killer: does deleting this instruction delete a volatile
 * access?  A memory operand marked volatile, or a source naming a volatile
 * variable -- a fused `STORE dead <- lval(V)` embodies the read of V, and C
 * requires that read even when the stored-to slot is never read. */
struct TCCIRState;
struct IRQuadCompact;
int dce_instr_reads_volatile(struct TCCIRState *ir, struct IRQuadCompact *q);

/* dead_var_stores + stackloc_stores */
int sl_temp_has_live_uses(struct IRSSAOptCtx *ctx, int32_t vreg);

/* dead_overwrite_stores + dead_global_stores + stackloc_stores */
int sl_store_byte_width(int btype);

/* Non-zero if ir contains nested-function static chain setup instructions. */
int dce_has_chain_op(const struct TCCIRState *ir);

/* Collect up to 3 read-side source operands (src1, src2, and MAC accum) into
 * ops[3]; returns the count (0..3). Requires ir.h to be included first. */
static inline int dce_collect_src_ops(const struct TCCIRState *ir,
                                      const struct IRQuadCompact *q,
                                      IROperand ops[3])
{
  int n = 0;
  if (irop_config[q->op].has_src1)
    ops[n++] = tcc_ir_op_get_src1(ir, q);
  if (irop_config[q->op].has_src2)
    ops[n++] = tcc_ir_op_get_src2(ir, q);
  if (tcc_ir_op_has_value_slot3(q->op))
    ops[n++] = tcc_ir_op_get_accum(ir, q);
  return n;
}
