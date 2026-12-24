/*
 *  TCC IR - Transform Primitives (shared pre-SSA optimization helpers)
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

#include "ir.h"

static inline void ir_xform_nop(TCCIRState *ir, int idx)
{
  ir->compact_instructions[idx].op = TCCIR_OP_NOP;
}

/* 1 if no JUMP/JUMPIF strictly between from_idx and to_idx; NOP is not a boundary. */
int ir_xform_same_block(TCCIRState *ir, int from_idx, int to_idx);

/* Folds `T = V OP src; V = T` into `V = V OP src; NOP`; returns number of folds. */
int tcc_ir_opt_store_inplace_arith(TCCIRState *ir);

/* is_lval/is_llocal operands are fused memory reads, evaluated when the instruction runs. */
static inline int ir_xform_operand_reads_memory(IROperand op)
{
  return op.is_lval || irop_is_llocal(op);
}

/* 1 if (lo,hi) is straight-line and writes no memory, so a memory read may move across it. */
int ir_xform_range_preserves_memory(TCCIRState *ir, int lo, int hi);

/* 1 if an instruction in (lo,hi) defines a vreg whose address is taken. Such a
 * write (`x = v`: the destination is the plain VAR vreg, the opcode reads) is
 * not a range hazard -- neither ir_range_safe nor ir_xform_range_preserves_memory
 * sees a MEM_WRITE, an lvalue or a STACKOFF destination -- but it lands in
 * memory a pointer can name: a load moved across it would read the old value
 * (docs/bugs/deref-indexed-load-moves-above-local-write.md). Callers that move
 * a read up past (lo,hi) must also ask this. */
static inline int ir_xform_range_writes_addrtaken(TCCIRState *ir, int lo, int hi)
{
  for (int j = lo + 1; j < hi; j++) {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (!irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (d.is_lval || !irop_has_vreg(d))
      continue;
    if (tcc_ir_vreg_flag_addrtaken_get(ir, irop_get_vreg(d)))
      return 1;
  }
  return 0;
}

/* 1 if straight-line (from_idx, to_idx) keeps vr1/vr2 unchanged (direct defs
 * and, when addrtaken, intervening memory writes/calls/inline-asm). */
int ir_xform_indexed_operands_hold(TCCIRState *ir, int from_idx, int to_idx,
                                   int32_t vr1, int32_t vr2);
