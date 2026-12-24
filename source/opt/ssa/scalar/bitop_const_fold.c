/*
 *  TCC SSA opt - constant-fold runtime helper calls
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

#include "ir.h"
#include "ssa_opt.h"
#include "opt_utils.h"
#include "opt_dsl.h"
#include "opt_walk.h"
#include "bitop_const_fold.h"
#include <string.h>

typedef enum { BOP_NONE, BOP_CLZ, BOP_CTZ, BOP_POPCOUNT, BOP_PARITY, BOP_FFS, BOP_CLRSB, BOP_BSWAP } BitOpKind;

typedef struct {
  BitOpKind kind;
  int       is64;
} BitOp;

/* Map a __builtin_* helper name to its op + operand width; `l` variants are
 * long's width: 32-bit on ARM, 64-bit on LP64. */
#define BOP_LONG_WIDE (PTR_SIZE == 8)
static BitOp bitop_classify(const char *name)
{
  if (name) {
    if (!strcmp(name, "__clzsi2"))          return (BitOp){ BOP_CLZ, 0 };
    if (!strcmp(name, "__clzdi2"))          return (BitOp){ BOP_CLZ, 1 };
    if (!strcmp(name, "__ctzsi2"))          return (BitOp){ BOP_CTZ, 0 };
    if (!strcmp(name, "__ctzdi2"))          return (BitOp){ BOP_CTZ, 1 };
    if (!strcmp(name, "__popcountsi2"))     return (BitOp){ BOP_POPCOUNT, 0 };
    if (!strcmp(name, "__popcountdi2"))     return (BitOp){ BOP_POPCOUNT, 1 };
    if (!strcmp(name, "__paritysi2"))       return (BitOp){ BOP_PARITY, 0 };
    if (!strcmp(name, "__paritydi2"))       return (BitOp){ BOP_PARITY, 1 };
    if (!strcmp(name, "ffs"))               return (BitOp){ BOP_FFS, 0 };
    if (!strcmp(name, "ffsl"))              return (BitOp){ BOP_FFS, BOP_LONG_WIDE };
    if (!strcmp(name, "ffsll"))             return (BitOp){ BOP_FFS, 1 };
    if (!strcmp(name, "__builtin_clrsb"))   return (BitOp){ BOP_CLRSB, 0 };
    if (!strcmp(name, "__builtin_clrsbl"))  return (BitOp){ BOP_CLRSB, BOP_LONG_WIDE };
    if (!strcmp(name, "__builtin_clrsbll")) return (BitOp){ BOP_CLRSB, 1 };
    /* bswap16/32 both lower through __bswapsi2; the 64-bit __bswapdi3 needs a
     * 64-bit immediate the int-result fold path cannot materialize, so skip it. */
    if (!strcmp(name, "__bswapsi2"))        return (BitOp){ BOP_BSWAP, 0 };
  }
  return (BitOp){ BOP_NONE, 0 };
}

/* Returns 0 (do not fold) for clz/ctz of 0 (undefined); callers guard x != 0. */
static int bitop_eval(BitOp op, uint64_t v, int *out)
{
  if (op.is64) {
    switch (op.kind) {
    case BOP_CLZ:      if (!v) return 0; *out = __builtin_clzll(v); return 1;
    case BOP_CTZ:      if (!v) return 0; *out = __builtin_ctzll(v); return 1;
    case BOP_POPCOUNT: *out = __builtin_popcountll(v); return 1;
    case BOP_PARITY:   *out = __builtin_popcountll(v) & 1; return 1;
    case BOP_FFS:      *out = v ? __builtin_ctzll(v) + 1 : 0; return 1;
    case BOP_CLRSB:    *out = __builtin_clrsbll((long long)v); return 1;
    default:           return 0;
    }
  }
  uint32_t x = (uint32_t)v;
  switch (op.kind) {
  case BOP_CLZ:      if (!x) return 0; *out = __builtin_clz(x); return 1;
  case BOP_CTZ:      if (!x) return 0; *out = __builtin_ctz(x); return 1;
  case BOP_POPCOUNT: *out = __builtin_popcount(x); return 1;
  case BOP_PARITY:   *out = __builtin_popcount(x) & 1; return 1;
  case BOP_FFS:      *out = x ? __builtin_ctz(x) + 1 : 0; return 1;
  case BOP_CLRSB:    *out = __builtin_clrsb((int)x); return 1;
  case BOP_BSWAP:    *out = (int)__builtin_bswap32(x); return 1;
  default:           return 0;
  }
}

/* Classify `name` and evaluate the op on `val`; returns 1 and writes *out when
 * foldable, 0 otherwise (unknown op, or clz/ctz of 0).  Split out so unit tests
 * can exercise the fold math directly — the SSA driver path resolves the op by
 * callee name, which the UT harness's get_tok_str stub cannot provide. */
int tcc_ir_bitop_const_eval(const char *name, int64_t val, int *out)
{
  BitOp op = bitop_classify(name);
  if (op.kind == BOP_NONE)
    return 0;
  return bitop_eval(op, (uint64_t)val, out);
}

/* Classify FUNCCALLVAL i's callee and fold its single immediate argument; fills
 * *out and returns 1 when foldable.  Pulled out so the GUARD reads as one when(). */
static int bitop_call_fold(TCCIRState *ir, int i, IROperand callee_op, int *out)
{
  Sym *callee = irop_get_sym_ex(ir, callee_op);
  if (!callee)
    return 0;
  BitOp op = bitop_classify(ir_opt_helper_table_name(callee));
  if (op.kind == BOP_NONE)
    return 0;

  IROperand arg0;
  if (!ir_opt_get_call_param_operand(ir, i, 0, &arg0))
    return 0;
  int tag = irop_get_tag(arg0);
  if (tag != IROP_TAG_IMM32 && tag != IROP_TAG_I64)
    return 0;

  return bitop_eval(op, (uint64_t)irop_get_imm64_ex(ir, arg0), out);
}

/* The constant behind an argument: an immediate, or a temp whose only def is one. */
static int helper_arg_const(IRSSAOptCtx *ctx, int call, int arg, int64_t *value)
{
  TCCIRState *ir = ctx->ir;
  IROperand o;
  if (!ir_opt_get_call_param_operand(ir, call, arg, &o))
    return 0;
  if (!irop_is_immediate(o)) {
    if (irop_get_tag(o) != IROP_TAG_VREG || o.is_lval || irop_is_llocal(o) || irop_get_vreg(o) < 0)
      return 0;
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, irop_get_vreg(o));
    if (!vi || ssa_opt_def_total(vi) != 1 || vi->def_instr < 0)
      return 0;
    IRQuadCompact *dq = &ir->compact_instructions[vi->def_instr];
    int btype = irop_get_btype(o);
    if (dq->op != TCCIR_OP_ASSIGN)
      return 0;
    IROperand d = tcc_ir_op_get_dest(ir, dq);
    if (d.is_lval || irop_get_btype(d) != btype)
      return 0;
    o = tcc_ir_op_get_src1(ir, dq);
    if (!irop_is_immediate(o))
      return 0;
  }
  if (o.is_lval || o.is_complex)
    return 0;
  *value = irop_get_imm64_ex(ir, o);
  return 1;
}

/* Evaluates call i; *op_out stays NULL unless the call is foldable. */
static int helper_call_eval(IRSSAOptCtx *ctx, int i, const struct HelperOp **op_out, int64_t *value)
{
  TCCIRState *ir = ctx->ir;
  const struct HelperOp *op =
      ir_opt_helper_op(ir_opt_helper_table_name(tcc_ir_op_src1_sym(ir, &ir->compact_instructions[i])));
  int64_t a[2] = {0, 0};
  if (!op)
    return 0;
  for (int k = 0; k < ir_opt_helper_op_nargs(op); k++)
    if (!helper_arg_const(ctx, i, k, &a[k]))
      return 0;
  *op_out = op;
  return ir_opt_helper_op_eval(op, a[0], a[1], value);
}

OPT_GEN_SSA(bitop_fold, TCCIR_OP_FUNCCALLVAL) {
  int result = 0;
  const struct HelperOp *op;
  int64_t value;
  IROperand imm;
  MATCH();
  BIND(src1);
  if (bitop_call_fold(ir, i, src1, &result))
    imm = irop_make_imm32(-1, result, VT_INT);
  else if (helper_call_eval(ctx, i, &op, &value))
    imm = ir_opt_helper_op_imm(ir, op, value);
  else
    return 0;

  ir_opt_nop_call_params(ir, i);
  tcc_ir_set_src2(ir, i, IROP_NONE);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1(imm));
}

/* A soft-float compare leaves its result in the flags for the next instruction.
 * With constant arguments the condition is known: a SETIF becomes the constant,
 * a JUMPIF tests `CMP #result, #0`, which ssa:branch folds together with the edge. */
static int flag_compare_fold(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  if (i + 1 >= ir->next_instruction_index)
    return 0;
  IRQuadCompact *q = &ir->compact_instructions[i], *use = q + 1;
  if (use->op != TCCIR_OP_JUMPIF && use->op != TCCIR_OP_SETIF)
    return 0;
  const char *name = ir_opt_helper_table_name(tcc_ir_op_src1_sym(ir, q));
  if (!name)
    return 0;
  int dbl = !strcmp(name, "__aeabi_cdcmple") || !strcmp(name, "__aeabi_cdcmpeq");
  if (!dbl && strcmp(name, "__aeabi_cfcmple") && strcmp(name, "__aeabi_cfcmpeq"))
    return 0;
  int64_t a0, a1;
  if (!helper_arg_const(ctx, i, 0, &a0) || !helper_arg_const(ctx, i, 1, &a1))
    return 0;
  int is_nan, cmp3 = ir_softfp_cmp3(dbl, a0, a1, &is_nan);
  IROperand cond = tcc_ir_op_get_src1(ir, use);
  int tok = (int)irop_get_imm64_ex(ir, cond);
  int result = is_nan ? nan_compare_branch_result(tok) : evaluate_compare_condition(cmp3, 0, tok);
  if (result < 0)
    return 0;

  ir_opt_nop_call_params(ir, i);
  if (use->op == TCCIR_OP_SETIF) {
    q->op = TCCIR_OP_NOP;
    use->op = TCCIR_OP_ASSIGN;
    tcc_ir_set_src1_imm32(ir, i + 1, result, irop_get_btype(cond));
    tcc_ir_set_src2_none(ir, i + 1);
  } else {
    q->op = TCCIR_OP_CMP;
    tcc_ir_set_src1_imm32(ir, i, result, IROP_BTYPE_INT32);
    tcc_ir_set_src2_imm32(ir, i, 0, IROP_BTYPE_INT32);
    tcc_ir_set_src1_imm32(ir, i + 1, TOK_NE, irop_get_btype(cond));
  }
  return 1;
}

static int bitop_const_walk(IRSSAOptCtx *ctx)
{
  OPT_IR_SWITCH_WALK(ctx->ir, i, op,
    case TCCIR_OP_FUNCCALLVAL: _comb_changes += opt_dsl_dispatch_bitop_fold(ctx, i); break;
    case TCCIR_OP_FUNCCALLVOID: _comb_changes += flag_compare_fold(ctx, i); break;
  );
}

int tcc_ir_ssa_opt_bitop_const_fold(IRSSAOptCtx *ctx)
{
  int changes = bitop_const_walk(ctx);
  if (changes)
    tcc_ir_ssa_opt_rebuild(ctx);

  return changes;
}
