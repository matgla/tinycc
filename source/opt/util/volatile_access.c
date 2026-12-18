/*
 *  TCC IR - "does this instruction touch volatile memory" for the optimizer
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
#include "opt_utils.h"

/* Volatility of a whole instruction, for passes that delete or move one rather
 * than rewrite a single operand.  Memory ops carry the mark in two places: on
 * the deref (lvalue) operand of a LOAD/STORE, and on the BASE operand of a
 * LOAD/STORE_INDEXED, where the fusion passes put it (irop_carry_access_marks).
 * An ordinary ALU op can also embed a deref operand, so every source is
 * checked — but only lvalue ones, so a function that touches volatile memory
 * once does not turn its whole body unremovable. */
/* Does `op` name a volatile variable (a VAR/PARAM whose live interval carries
 * is_volatile)?  Its value is whatever the next read returns: two reads are
 * never provably equal and its initialiser is not its value. */
int tcc_ir_operand_names_volatile_var(const TCCIRState *ir, IROperand op)
{
  int32_t v = irop_get_vreg(op);
  if (v < 0 || !tcc_ir_vreg_is_valid((TCCIRState *)ir, v))
    return 0;
  IRLiveInterval *iv = tcc_ir_get_live_interval((TCCIRState *)ir, v);
  return iv && iv->is_volatile;
}

int tcc_ir_instr_access_is_volatile(const TCCIRState *ir, const IRQuadCompact *q)
{
  if (!ir->func_has_volatile_access)
    return 0;

  switch (q->op)
  {
  case TCCIR_OP_LOAD_INDEXED:
  case TCCIR_OP_LOAD_POSTINC:
    /* base operand: not an lvalue, carries the transferred mark */
    return irop_access_is_volatile(tcc_ir_op_get_src1(ir, q));
  case TCCIR_OP_STORE_INDEXED:
  case TCCIR_OP_STORE_POSTINC:
    return irop_access_is_volatile(tcc_ir_op_get_dest(ir, q));
  default:
    break;
  }

  if (irop_config[q->op].has_dest)
  {
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (d.is_lval && irop_access_is_volatile(d))
      return 1;
  }
  if (irop_config[q->op].has_src1)
  {
    IROperand s = tcc_ir_op_get_src1(ir, q);
    if (s.is_lval && irop_access_is_volatile(s))
      return 1;
  }
  if (irop_config[q->op].has_src2)
  {
    IROperand s = tcc_ir_op_get_src2(ir, q);
    if (s.is_lval && irop_access_is_volatile(s))
      return 1;
  }
  return 0;
}

int ir_opt_get_operand(const TCCIRState *ir, const IRQuadCompact *q, int k, IROperand *out)
{
  if (k == 0)
  {
    if (!irop_config[q->op].has_dest)
      return 0;
    *out = tcc_ir_op_get_dest(ir, q);
  }
  else if (k == 1)
  {
    if (!irop_config[q->op].has_src1)
      return 0;
    *out = tcc_ir_op_get_src1(ir, q);
  }
  else
  {
    if (!irop_config[q->op].has_src2)
      return 0;
    *out = tcc_ir_op_get_src2(ir, q);
  }
  return 1;
}

int ir_opt_instr_has_volatile_sym_or_access(const TCCIRState *ir, const IRQuadCompact *q)
{
  if (tcc_ir_instr_access_is_volatile(ir, q))
    return 1;
  for (int k = 0; k <= 2; k++)
  {
    IROperand op;
    if (!ir_opt_get_operand(ir, q, k, &op))
      continue;
    if (irop_is_sym(op))
    {
      Sym *sym = irop_get_sym_ex((TCCIRState *)ir, op);
      if (sym && (sym->type.t & VT_VOLATILE))
        return 1;
    }
  }
  return 0;
}
