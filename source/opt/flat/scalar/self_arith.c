/*
 *  TCC IR - Self-expression arithmetic identity fold (pre-SSA engine)
 *
 *  Folds x/x -> 1, x%x -> 0 for matching register reads and non-volatile
 *  global symbolrefs. Safe because x/x is UB when x==0.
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
#include "opt_engine.h"
#include "opt_dsl.h"
#include "opt/flat/self_arith.h"

/* Both operands must be same is_sym+is_lval global read (same sym+addend),
 * non-volatile and non-FP. fold_val is the identity result (div->1, mod->0).
 * src2 is cleared to NONE before the opcode changes. */
static int self_arith(IROptCtx *ctx, int i, int fold_val)
{
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);

  /* Same register on both sides: x/x==1, x%x==0 for x!=0 (div-by-zero UB).
   * Both read at this quad, so equal vregs = identical value. Registers only
   * — exclude memory derefs (is_lval, may be volatile), symrefs, and immediates. */
  if (vreg(src1) >= 0 && vreg(src1) == vreg(src2) &&
      !src1.is_lval && !src2.is_lval && !irop_is_sym(src1) && !irop_is_sym(src2) &&
      !irop_is_immediate(src1) && !irop_is_immediate(src2)) {
    tcc_ir_set_src2(ir, i, IROP_NONE);
    REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1(irop_make_imm32(-1, fold_val, irop_get_btype(dest))));
  }

  GUARD(when(irop_is_sym(src1) && src1.is_lval && irop_is_sym(src2) && src2.is_lval));

  IRPoolSymref *a_ref = irop_get_symref_ex(ir, src1);
  IRPoolSymref *b_ref = irop_get_symref_ex(ir, src2);
  if (!a_ref || !b_ref || a_ref->sym != b_ref->sym || a_ref->addend != b_ref->addend)
    return 0;

  int ttype = a_ref->sym->type.t;
  int btype = ttype & VT_BTYPE;
  if ((ttype & VT_VOLATILE) ||
      btype == VT_FLOAT || btype == VT_DOUBLE || btype == VT_LDOUBLE)
    return 0;

  tcc_ir_set_src2(ir, i, IROP_NONE);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1(irop_make_imm32(-1, fold_val, irop_get_btype(dest))));
}

OPT_GEN_FLAT(self_arith_div, TCCIR_OP_DIV) {
  return self_arith(ctx, i, 1);
}

OPT_GEN_FLAT(self_arith_udiv, TCCIR_OP_UDIV) {
  return self_arith(ctx, i, 1);
}

OPT_GEN_FLAT(self_arith_imod, TCCIR_OP_IMOD) {
  return self_arith(ctx, i, 0);
}

OPT_GEN_FLAT(self_arith_umod, TCCIR_OP_UMOD) {
  return self_arith(ctx, i, 0);
}

int tcc_ir_opt_self_arith_fold_ex(IROptCtx *ctx)
{
  OPT_FLAT_SWITCH_WALK(ctx, i, op,
    case TCCIR_OP_DIV:  _comb_changes += opt_dsl_dispatch_self_arith_div_flat(ctx, i); break;
    case TCCIR_OP_UDIV: _comb_changes += opt_dsl_dispatch_self_arith_udiv_flat(ctx, i); break;
    case TCCIR_OP_IMOD: _comb_changes += opt_dsl_dispatch_self_arith_imod_flat(ctx, i); break;
    case TCCIR_OP_UMOD: _comb_changes += opt_dsl_dispatch_self_arith_umod_flat(ctx, i); break;
  );
}

int tcc_ir_opt_self_arith_fold(TCCIRState *ir)
{
  IROptCtx ctx;
  tcc_ir_opt_ctx_init(&ctx, ir);
  int changes = tcc_ir_opt_self_arith_fold_ex(&ctx);
  tcc_ir_opt_ctx_free(&ctx);
  return changes;
}
