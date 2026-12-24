/*
 *  TCC IR - Boolean simplification generator table (pre-SSA engine)
 *
 *  Generators for idempotent boolean simplifications:
 *    a && a → a,  a || a → a
 *    a && 1 → a,  a || 0 → a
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
#include "opt_dsl.h"
#include "opt/flat/bool.h"

/* BOOL_AND/OR operands are boolean (0/1), so with a constant operand:
 *   neutral element     (AND:1, OR:0): `a OP n → a`     → ASSIGN src1
 *   annihilator element (AND:0, OR:1): `a OP z → z`     → ASSIGN #z
 * Idempotent `a OP a → a` also collapses to ASSIGN src1.
 * src2 is cleared to NONE before the opcode changes. */
static int bool_idempotent(IROptCtx *ctx, int i, int neutral)
{
  MATCH();
  BIND(src1);
  BIND(src2);
  if (irop_is_immediate(src2) && imm(src2) == !neutral) {
    tcc_ir_set_src2(ir, i, IROP_NONE);
    REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1(mk_imm(!neutral)));
  }
  GUARD(
    when((vreg(src1) >= 0 && vreg(src1) == vreg(src2)) ||
         (irop_is_immediate(src2) && imm(src2) == neutral)));
  tcc_ir_set_src2(ir, i, IROP_NONE);
  REWRITE(set_op(TCCIR_OP_ASSIGN));
}

OPT_GEN_FLAT(bool_idempotent_and, TCCIR_OP_BOOL_AND) {
  return bool_idempotent(ctx, i, 1);
}

OPT_GEN_FLAT(bool_idempotent_or, TCCIR_OP_BOOL_OR) {
  return bool_idempotent(ctx, i, 0);
}

int tcc_ir_opt_bool_fold_ex(IROptCtx *ctx)
{
  OPT_FLAT_SWITCH_WALK(ctx, i, op,
    case TCCIR_OP_BOOL_AND: _comb_changes += opt_dsl_dispatch_bool_idempotent_and_flat(ctx, i); break;
    case TCCIR_OP_BOOL_OR:  _comb_changes += opt_dsl_dispatch_bool_idempotent_or_flat(ctx, i); break;
  );
}
