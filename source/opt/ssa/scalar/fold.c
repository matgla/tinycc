/*
 *  TCC SSA opt - constant folding (ALU ops with constant operands)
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
#include "ssa_opt.h"
#include "opt_dsl.h"
#include "opt_dsl_ssa.h"
#include "opt/ssa/fold.h"
#include "opt/ssa/ssa_opt_helpers.h"
#include "opt_xform.h"
#include "opt_utils.h"
#include "opt_range.h"
#include "opt_inst_combine.h"

/* 32-bit immediate, inline (IMM32) or pooled (I64 tag on a non-64-bit operand);
 * pool constants keep only their low 32 bits — exact for 32-bit arithmetic. */
static int fold_read_imm32(const TCCIRState *ir, IROperand op, int32_t *out)
{
  if (op.is_lval)
    return 0;
  if (op.tag == IROP_TAG_IMM32) {
    *out = op.u.imm32;
    return 1;
  }
  if (op.tag == IROP_TAG_I64 && irop_get_btype(op) != IROP_BTYPE_INT64) {
    int64_t v = irop_get_imm64_ex(ir, op);
    if (v != (int64_t)(int32_t)v && v != (int64_t)(uint32_t)v)
      return 0;
    *out = (int32_t)v;
    return 1;
  }
  return 0;
}

/* Single dominating def of a TEMP operand — a non-dominating join can lose
 * information (the bug_switch_goto_or pattern; see cprop_imm in ssa_opt_cprop.c). */
static IRQuadCompact *fold_single_dom_def(IRSSAOptCtx *ctx, IROperand op, int use_idx)
{
  if (op.is_lval || irop_is_local(op) || irop_is_llocal(op) || irop_is_sym(op))
    return NULL;
  if (op.tag != IROP_TAG_VREG)
    return NULL;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return NULL;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || vi->def_count != 1 || vi->def_instr < 0)
    return NULL;
  IRCFG *cfg = ctx->cfg;
  if (!cfg)
    return NULL;
  int def_blk = cfg->instr_to_block[vi->def_instr];
  int use_blk = cfg->instr_to_block[use_idx];
  if (def_blk != use_blk) {
    int b = use_blk, steps = 0;
    while (b >= 0 && b != def_blk && steps++ < cfg->num_blocks) {
      int id = cfg->blocks[b].idom;
      if (id == b)
        break;
      b = id;
    }
    if (b != def_blk)
      return NULL;
  }
  return &ctx->ir->compact_instructions[vi->def_instr];
}

/* Resolve a vreg to its constant `ASSIGN #imm` (or non-lval `LOAD #imm`)
 * single dominating def. */
static int try_resolve_const_vreg(IRSSAOptCtx *ctx, IROperand op, int use_idx, int32_t *out_val)
{
  IRQuadCompact *dq = fold_single_dom_def(ctx, op, use_idx);
  if (!dq)
    return 0;
  if (dq->op != TCCIR_OP_ASSIGN &&
      !(dq->op == TCCIR_OP_LOAD && !tcc_ir_op_src1_is_lval(ctx->ir, dq)))
    return 0;
  return fold_read_imm32(ctx->ir, tcc_ir_op_get_src1(ctx->ir, dq), out_val);
}

static void fold_clear_barrel(TCCIRState *ir, const IRQuadCompact *q)
{
  if (ir->barrel_shifts && q->orig_index >= 0 && q->orig_index < ir->barrel_shifts_len)
    ir->barrel_shifts[q->orig_index] = 0;
}

/* Materialise src operands whose single dominating ASSIGN def carries a
 * constant as real immediates; DCE later removes the dead def. */
static void fold_materialize_consts(IRSSAOptCtx *ctx, int idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[idx];
  IROperand src1 = tcc_ir_op_get_src1(ir, q);
  IROperand src2 = tcc_ir_op_get_src2(ir, q);
  int32_t v;
  if (!fold_read_imm32(ir, src1, &v) && try_resolve_const_vreg(ctx, src1, idx, &v)) {
    tcc_ir_op_set_src1(ir, q, mk_imm_bt(v, irop_get_btype(src1)));
    opt_dsl_drop_use(ctx, &src1, idx);
  }
  if (!fold_read_imm32(ir, src2, &v) && try_resolve_const_vreg(ctx, src2, idx, &v)) {
    tcc_ir_op_set_src2(ir, q, mk_imm_bt(v, irop_get_btype(src2)));
    opt_dsl_drop_use(ctx, &src2, idx);
  }
}

typedef struct {
  uint32_t kz;
  uint32_t ko;
} FoldKB32;

#define FOLD_KB32_NONE ((FoldKB32){0u, 0u})

/* Apply a barrel-shift annotation ((stype<<5)|amount) to 32-bit known bits. */
static FoldKB32 fold_apply_barrel_kb(FoldKB32 kb, uint8_t bs)
{
  int stype = bs >> 5;
  int amount = bs & 0x1F;
  uint32_t hi_fill;
  if (stype == 0)
    return kb;
  if (amount == 0)
    return (stype == 1) ? kb : FOLD_KB32_NONE;
  switch (stype) {
  case 1:
    return (FoldKB32){(kb.kz << amount) | ((1u << amount) - 1u), kb.ko << amount};
  case 2:
    return (FoldKB32){(kb.kz >> amount) | ~(0xFFFFFFFFu >> amount), kb.ko >> amount};
  case 3:
    hi_fill = ~(0xFFFFFFFFu >> amount);
    return (FoldKB32){(kb.kz >> amount) | ((kb.kz & 0x80000000u) ? hi_fill : 0u),
                      (kb.ko >> amount) | ((kb.ko & 0x80000000u) ? hi_fill : 0u)};
  case 4:
    return (FoldKB32){(kb.kz >> amount) | (kb.kz << (32 - amount)),
                      (kb.ko >> amount) | (kb.ko << (32 - amount))};
  default:
    return kb;
  }
}

/* Apply a barrel-shift annotation ((stype<<5)|amount) to a maybe-set-bits mask. */
static uint32_t fold_apply_barrel(uint32_t m, uint8_t bs)
{
  return ~fold_apply_barrel_kb((FoldKB32){~m, 0u}, bs).kz;
}

/* Backward known-zero (kz) and known-one (ko) bits for a 32-bit value, walking
 * single-dom-def chains (barrel-annotation-aware, runs post-fusion); *budget
 * caps node visits. */
static FoldKB32 fold_known_bits(IRSSAOptCtx *ctx, IROperand op, int at_idx,
                                int depth, int *budget)
{
  TCCIRState *ir = ctx->ir;
  int32_t v;
  IRQuadCompact *dq;
  int d_idx;
  IROperand dd, s1, s2;
  uint8_t bs;
  FoldKB32 a, b;

  if (fold_read_imm32(ir, op, &v)) {
    uint32_t u = (uint32_t)v;
    return (FoldKB32){~u, u};
  }
  if (depth <= 0 || --*budget <= 0 || irop_is_64bit(op))
    return FOLD_KB32_NONE;
  dq = fold_single_dom_def(ctx, op, at_idx);
  if (!dq)
    return FOLD_KB32_NONE;
  d_idx = (int)(dq - ir->compact_instructions);
  dd = tcc_ir_op_get_dest(ir, dq);
  if (irop_is_64bit(dd) || dd.is_lval)
    return FOLD_KB32_NONE;
  bs = tcc_ir_barrel_shift_at(ir, dq);
  s1 = irop_config[dq->op].has_src1 ? tcc_ir_op_get_src1(ir, dq) : IROP_NONE;
  s2 = irop_config[dq->op].has_src2 ? tcc_ir_op_get_src2(ir, dq) : IROP_NONE;

  switch (dq->op) {
  case TCCIR_OP_AND:
    a = fold_known_bits(ctx, s1, d_idx, depth - 1, budget);
    b = fold_apply_barrel_kb(fold_known_bits(ctx, s2, d_idx, depth - 1, budget), bs);
    return (FoldKB32){a.kz | b.kz, a.ko & b.ko};
  case TCCIR_OP_OR:
    a = fold_known_bits(ctx, s1, d_idx, depth - 1, budget);
    b = fold_apply_barrel_kb(fold_known_bits(ctx, s2, d_idx, depth - 1, budget), bs);
    return (FoldKB32){a.kz & b.kz, a.ko | b.ko};
  case TCCIR_OP_XOR:
    a = fold_known_bits(ctx, s1, d_idx, depth - 1, budget);
    b = fold_apply_barrel_kb(fold_known_bits(ctx, s2, d_idx, depth - 1, budget), bs);
    return (FoldKB32){(a.kz & b.kz) | (a.ko & b.ko),
                      (a.kz & b.ko) | (a.ko & b.kz)};
  case TCCIR_OP_SHL:
  case TCCIR_OP_SHR:
  case TCCIR_OP_SAR: {
    int32_t sh;
    uint32_t hi;
    if (bs || !fold_read_imm32(ir, s2, &sh) || sh < 0 || sh >= 32)
      return FOLD_KB32_NONE;
    a = fold_known_bits(ctx, s1, d_idx, depth - 1, budget);
    if (dq->op == TCCIR_OP_SHL) {
      uint32_t lo_z = sh ? ((1u << sh) - 1u) : 0u;
      return (FoldKB32){(a.kz << sh) | lo_z, a.ko << sh};
    }
    if (dq->op == TCCIR_OP_SHR) {
      uint32_t hi_z = sh ? ~(0xFFFFFFFFu >> sh) : 0u;
      return (FoldKB32){(a.kz >> sh) | hi_z, a.ko >> sh};
    }
    hi = sh ? ~(0xFFFFFFFFu >> sh) : 0u;
    return (FoldKB32){(a.kz >> sh) | ((a.kz & 0x80000000u) ? hi : 0u),
                      (a.ko >> sh) | ((a.ko & 0x80000000u) ? hi : 0u)};
  }
  case TCCIR_OP_ASSIGN:
    if (irop_get_btype(dd) == IROP_BTYPE_INT32 && !s1.is_lval)
      return fold_known_bits(ctx, s1, d_idx, depth - 1, budget);
    return FOLD_KB32_NONE;
  case TCCIR_OP_SETIF:
    /* Materialises its condition as 0 or 1. */
    return (FoldKB32){0xFFFFFFFEu, 0u};
  case TCCIR_OP_LOAD:
    /* Non-lval LOAD of an immediate (created by const forwarding) moves that
     * immediate directly into dest; non-lval 32-bit LOAD copies src1. */
    if (!s1.is_lval && (fold_read_imm32(ir, s1, &v) ||
                        (irop_get_btype(dd) == IROP_BTYPE_INT32 && irop_get_btype(s1) == IROP_BTYPE_INT32)))
      return fold_known_bits(ctx, s1, d_idx, depth - 1, budget);
    /* The emitter picks LDRB/LDRH from the source's type and signedness: an
     * unsigned narrow load zero-extends. */
    if (s1.is_lval && s1.is_unsigned) {
      if (irop_get_btype(s1) == IROP_BTYPE_INT8)
        return (FoldKB32){~0xFFu, 0u};
      if (irop_get_btype(s1) == IROP_BTYPE_INT16)
        return (FoldKB32){~0xFFFFu, 0u};
    }
    return FOLD_KB32_NONE;
  case TCCIR_OP_UBFX:
  case TCCIR_OP_SBFX: {
    int32_t f;
    int lsb, width;
    uint32_t mask, fkz, fko;
    if (bs || !fold_read_imm32(ir, s2, &f) || (f & UBFX_HI_HALF))
      return FOLD_KB32_NONE;
    lsb = f & 0x1F;
    width = (f >> 5) & 0x1F;
    if (width == 0)
      width = 8;
    mask = (width >= 32) ? 0xFFFFFFFFu : ((1u << width) - 1u);
    a = fold_known_bits(ctx, s1, d_idx, depth - 1, budget);
    fkz = (a.kz >> lsb) & mask;
    fko = (a.ko >> lsb) & mask;
    if (dq->op == TCCIR_OP_UBFX)
      return (FoldKB32){fkz | ~mask, fko};
    if (width < 32) {
      uint32_t sbit = 1u << (width - 1);
      return (FoldKB32){fkz | ((fkz & sbit) ? ~mask : 0u),
                        fko | ((fko & sbit) ? ~mask : 0u)};
    }
    return (FoldKB32){fkz, fko};
  }
  case TCCIR_OP_BFI: {
    uint16_t params = tcc_ir_bfi_params_at(ir, dq);
    int lsb = params & 0xFF;
    int width = params >> 8;
    uint32_t mask;
    if (bs || lsb < 0 || width <= 0 || lsb + width > 32)
      return FOLD_KB32_NONE;
    mask = (width >= 32) ? 0xFFFFFFFFu : (((1u << width) - 1u) << lsb);
    a = fold_known_bits(ctx, s1, d_idx, depth - 1, budget);
    b = fold_known_bits(ctx, s2, d_idx, depth - 1, budget);
    return (FoldKB32){(a.kz & ~mask) | ((b.kz << lsb) & mask),
                      (a.ko & ~mask) | ((b.ko << lsb) & mask)};
  }
  case TCCIR_OP_STORE:
    /* A non-lval STORE into a TEMP is a register copy of the source (MOV, or
     * a word store of the extended value when spilled): the same bits. */
    if (TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dd)) == TCCIR_VREG_TYPE_TEMP && !irop_is_local(dd) &&
        !s1.is_lval && !irop_is_64bit(s1))
      return fold_known_bits(ctx, s1, d_idx, depth - 1, budget);
    return FOLD_KB32_NONE;
  default:
    return FOLD_KB32_NONE;
  }
}

/* Upper bound on the possibly-set bits of a 32-bit value. */
static uint32_t fold_maybe_set_bits(IRSSAOptCtx *ctx, IROperand op, int at_idx,
                                    int depth, int *budget)
{
  return ~fold_known_bits(ctx, op, at_idx, depth, budget).kz;
}

/* `X AND M` / `UBFX X,#0,#w` is a copy of X when X cannot have a bit outside
 * the mask.  A TEMP read at the dest's width: its register (or spill slot) is
 * always a whole word, so a narrow-typed TEMP read as a word is the same
 * value.  A VAR may live in a narrow home slot, so it keeps its own width. */
static int fold_mask_is_copy(IRSSAOptCtx *ctx, IROperand dest, IROperand src, int i, uint32_t mask,
                             IROperand *out)
{
  if (src.tag != IROP_TAG_VREG || src.is_lval || irop_is_64bit(src) || irop_is_64bit(dest))
    return 0;
  int budget = 4096;
  if (fold_maybe_set_bits(ctx, src, i, 24, &budget) & ~mask)
    return 0;
  *out = src;
  if (irop_get_btype(src) == irop_get_btype(dest))
    return 1;
  if (TCCIR_DECODE_VREG_TYPE(irop_get_vreg(src)) != TCCIR_VREG_TYPE_TEMP ||
      irop_get_btype(dest) != IROP_BTYPE_INT32)
    return 0;
  out->btype = IROP_BTYPE_INT32;
  return 1;
}

/* Barrel-shift-annotated op: peek-only -- materialising the constant into
 * an annotated src2 as it is would drop the shift (the var_to_param_forward
 * LSL-drop bug class).  All constant: the result.  Only the shifted src2
 * constant: the shift applied to it, an immediate with no annotation left
 * (`x + (0 >> 2)` -> `x + #0`), which the plain rules then fold on. */
OPT_GEN_SSA(fold_barrel, -1) {
  int32_t v1 = 0, v2 = 0;
  int c1;
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  GUARD(
    when(!irop_is_64bit(dest) && !irop_is_64bit(src1) && !irop_is_64bit(src2));
    and(fold_read_imm32(ir, src2, &v2) || try_resolve_const_vreg(ctx, src2, i, &v2)));
  c1 = fold_read_imm32(ir, src1, &v1) || try_resolve_const_vreg(ctx, src1, i, &v1);
  uint8_t bs = tcc_ir_barrel_shift_at(ir, q);
  uint32_t stype = (bs >> 5) & 7;
  uint32_t samt = bs & 31;
  uint32_t u2 = (uint32_t)v2;
  switch (stype) {
  case 1: u2 <<= samt; break;
  case 2: u2 = (samt == 0) ? 0 : u2 >> samt; break;
  case 3: u2 = (uint32_t)((int32_t)u2 >> (samt == 0 ? 31 : samt)); break;
  case 4:
    if (samt == 0)
      return 0;
    u2 = (u2 >> samt) | (u2 << (32 - samt));
    break;
  default:
    return 0;
  }
  if (!c1)
  {
    switch (q->op) {
    case TCCIR_OP_ADD: case TCCIR_OP_SUB: case TCCIR_OP_AND: case TCCIR_OP_OR: case TCCIR_OP_XOR:
      break;
    default:
      return 0;
    }
    if (src2.tag == IROP_TAG_VREG)
      opt_dsl_drop_use(ctx, &src2, i);
    fold_clear_barrel(ir, q);
    REWRITE(set_src2_imm((int32_t)u2, irop_get_btype(src2)));
  }
  uint32_t u1 = (uint32_t)v1;
  uint32_t bres;
  switch (q->op) {
  case TCCIR_OP_ADD: bres = u1 + u2; break;
  case TCCIR_OP_SUB: bres = u1 - u2; break;
  case TCCIR_OP_AND: bres = u1 & u2; break;
  case TCCIR_OP_OR:  bres = u1 | u2; break;
  case TCCIR_OP_XOR: bres = u1 ^ u2; break;
  default:
    return 0;
  }
  if (src1.tag == IROP_TAG_VREG)
    opt_dsl_drop_use(ctx, &src1, i);
  if (src2.tag == IROP_TAG_VREG)
    opt_dsl_drop_use(ctx, &src2, i);
  fold_clear_barrel(ir, q);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm((int32_t)bres, irop_get_btype(dest)));
}

/* symref+addend ± #imm -> ASSIGN symref+(addend±imm), so address consumers
 * (ssa:const_string_fold in particular) see a constant symbol address. */
OPT_GEN_SSA(fold_symref_addend, -1) {
  int32_t off = 0;
  MATCH();
  BIND(src1);
  BIND(src2);
  GUARD(
    when(q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB);
    and(irop_get_tag(src1) == IROP_TAG_SYMREF && !src1.is_lval);
    and(fold_read_imm32(ir, src2, &off)));
  IRPoolSymref *sr = irop_get_symref_ex(ir, src1);
  if (!sr || !sr->sym)
    return 0;
  int64_t na = (q->op == TCCIR_OP_ADD) ? (int64_t)sr->addend + off : (int64_t)sr->addend - off;
  if (na != (int32_t)na || ssa_opt_symref_defer_to_indexed_deref(ctx, q, sr, na))
    return 0;
  uint32_t nidx = tcc_ir_pool_add_symref(ir, sr->sym, (int32_t)na, sr->flags);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1(irop_make_symref(0, nidx, 0, irop_get_btype(src1))));
}

/* Division/modulo by constant 0 is UB (C11 6.5.5p5): rewrite to TRAP and NOP
 * the block tail so TRAP becomes the terminator (mirrors div_by_zero_trap). */
OPT_GEN_SSA(fold_div_zero_trap, -1) {
  int32_t v2 = 0;
  MATCH();
  BIND(src1);
  BIND(src2);
  GUARD(
    when(q->op == TCCIR_OP_DIV || q->op == TCCIR_OP_UDIV ||
         q->op == TCCIR_OP_IMOD || q->op == TCCIR_OP_UMOD);
    and(fold_read_imm32(ir, src2, &v2) && v2 == 0);
    and(ctx->cfg && i >= 0 && i < ctx->cfg->num_instrs));
  opt_dsl_drop_use(ctx, &src1, i);
  opt_dsl_drop_use(ctx, &src2, i);
  int end = ctx->cfg->blocks[ctx->cfg->instr_to_block[i]].end_idx;
  for (int j = i + 1; j < end && j < ir->next_instruction_index; j++)
    ssa_opt_nop_instr(ctx, j);
  REWRITE(set_op(TCCIR_OP_TRAP));
}

/* dest = A SELECT A [cond]  ->  dest = A.  Identical immediate arms make the
 * result independent of the condition, whose value then becomes dead (DCE'd).
 * Cleans up const diamonds that vrp / if-conversion leave as `#k SELECT #k`
 * (sccp propagates through instruction defs, not phi/select-fed merges). */
OPT_GEN_SSA(fold_select_equal, TCCIR_OP_SELECT) {
  MATCH();
  BIND(src1);
  BIND(src2);
  GUARD(
    when(irop_get_vreg(src1) < 0 && irop_get_vreg(src2) < 0);
    and(irop_is_immediate(src1) && irop_is_immediate(src2) &&
        !irop_is_sym(src1) && !irop_is_sym(src2) &&
        irop_get_btype(src1) == irop_get_btype(src2) &&
        irop_get_imm64_ex(ir, src1) == irop_get_imm64_ex(ir, src2)));
  IROperand cond = tcc_ir_op_get_cond(ir, q);
  opt_dsl_drop_use(ctx, &cond, i);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(src1));
}

/* Same, for identical register arms: `dest = X SELECT X [cond]` -> `dest = X`.
 * This is the if-converted form of a trivial phi (`if (c) r = y; else r = y;`),
 * which reaches fold as a SELECT rather than a PHI, so ssa:phi_simplify never
 * sees it; without this the backend emits a pointless ITE with both arms equal.
 * Bare vregs only — an lval operand is a memory read whose two occurrences the
 * SELECT does not necessarily perform at the same program point. */
OPT_GEN_SSA(fold_select_equal_vreg, TCCIR_OP_SELECT) {
  MATCH();
  BIND(src1);
  BIND(src2);
  GUARD(
    when(src1.tag == IROP_TAG_VREG && src2.tag == IROP_TAG_VREG);
    and(!src1.is_lval && !src2.is_lval);
    and(irop_get_vreg(src1) >= 0 && irop_get_vreg(src1) == irop_get_vreg(src2));
    and(irop_get_btype(src1) == irop_get_btype(src2)));
  opt_dsl_drop_use(ctx, &src2, i);
  IROperand cond = tcc_ir_op_get_cond(ir, q);
  opt_dsl_drop_use(ctx, &cond, i);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(src1));
}

/* Both operands immediate: full constant fold.  An IMM32 operand of a 64-bit
 * op is a sign-extended 64-bit constant; 32-bit evaluation would lose the high
 * word (fuzz longlong seed 3161: `#imm SHR #32`). */
OPT_GEN_SSA(fold_const_eval, -1) {
  int32_t val1 = 0, val2 = 0;
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  GUARD(
    when(fold_read_imm32(ir, src1, &val1));
    and(fold_read_imm32(ir, src2, &val2)));
  int is_64 = irop_is_64bit(dest);
  if (!is_64 && (irop_is_64bit(src1) || irop_is_64bit(src2)))
    return 0;
  int64_t result;
  if (is_64) {
    int64_t v1 = (int64_t)val1;
    int64_t v2 = (int64_t)val2;
    switch (q->op) {
    case TCCIR_OP_ADD: result = (int64_t)((uint64_t)v1 + (uint64_t)v2); break;
    case TCCIR_OP_SUB: result = (int64_t)((uint64_t)v1 - (uint64_t)v2); break;
    case TCCIR_OP_MUL: result = (int64_t)((uint64_t)v1 * (uint64_t)v2); break;
    /* Widening multiplies read only the low word of each operand. */
    case TCCIR_OP_UMULL: result = (int64_t)((uint64_t)(uint32_t)val1 * (uint32_t)val2); break;
    case TCCIR_OP_SMULL: result = (int64_t)val1 * val2; break;
    case TCCIR_OP_AND: result = v1 & v2; break;
    case TCCIR_OP_OR:  result = v1 | v2; break;
    case TCCIR_OP_XOR: result = v1 ^ v2; break;
    case TCCIR_OP_SHL:
      v2 = TARGET_SHIFT_COUNT(v2, 64);
      if ((uint64_t)v2 >= 64) result = 0;
      else result = (int64_t)((uint64_t)v1 << v2);
      break;
    case TCCIR_OP_SHR:
      v2 = TARGET_SHIFT_COUNT(v2, 64);
      if ((uint64_t)v2 >= 64) result = 0;
      else result = (int64_t)((uint64_t)v1 >> v2);
      break;
    case TCCIR_OP_SAR:
      v2 = TARGET_SHIFT_COUNT(v2, 64);
      if ((uint64_t)v2 >= 64) result = v1 >> 63;
      else result = v1 >> v2;
      break;
    case TCCIR_OP_DIV:
      if (v2 == 0) return 0;
      if (v2 == -1 && v1 == INT64_MIN) return 0;
      result = v1 / v2;
      break;
    case TCCIR_OP_UDIV:
      if (v2 == 0) return 0;
      result = (int64_t)((uint64_t)v1 / (uint64_t)v2);
      break;
    case TCCIR_OP_IMOD:
      if (v2 == 0) return 0;
      if (v2 == -1 && v1 == INT64_MIN) return 0;
      result = v1 % v2;
      break;
    case TCCIR_OP_UMOD:
      if (v2 == 0) return 0;
      result = (int64_t)((uint64_t)v1 % (uint64_t)v2);
      break;
    default:
      /* ROR has no 64-bit form */
      return 0;
    }
  } else {
    switch (q->op) {
    case TCCIR_OP_ADD: result = (int64_t)((uint64_t)(uint32_t)val1 + (uint64_t)(uint32_t)val2); break;
    case TCCIR_OP_SUB: result = (int64_t)((uint64_t)(uint32_t)val1 - (uint64_t)(uint32_t)val2); break;
    case TCCIR_OP_MUL: result = (int64_t)((uint64_t)(uint32_t)val1 * (uint64_t)(uint32_t)val2); break;
    case TCCIR_OP_AND: result = val1 & val2; break;
    case TCCIR_OP_OR:  result = val1 | val2; break;
    case TCCIR_OP_XOR: result = val1 ^ val2; break;
    case TCCIR_OP_SHL:
      val2 = TARGET_SHIFT_COUNT(val2, 32);
      if ((uint32_t)val2 >= 32) result = 0;
      else result = (int64_t)((uint32_t)val1 << (uint32_t)val2);
      break;
    case TCCIR_OP_SHR:
      val2 = TARGET_SHIFT_COUNT(val2, 32);
      if ((uint32_t)val2 >= 32) result = 0;
      else result = (uint32_t)val1 >> (uint32_t)val2;
      break;
    case TCCIR_OP_ROR:
    {
      uint32_t v = (uint32_t)val1;
      uint32_t n = (uint32_t)val2 & 31;
      result = (int64_t)(int32_t)((v >> n) | (v << (32 - n)));
      break;
    }
    case TCCIR_OP_SAR:
      val2 = TARGET_SHIFT_COUNT(val2, 32);
      if ((uint32_t)val2 >= 32) result = val1 >> 31;
      else result = val1 >> val2;
      break;
    case TCCIR_OP_DIV:
      if (val2 == 0) return 0;
      /* INT_MIN / -1 overflows and traps on hardware divide. */
      if (val2 == -1 && (int32_t)val1 == INT32_MIN) return 0;
      result = val1 / val2;
      break;
    case TCCIR_OP_UDIV:
      if (val2 == 0) return 0;
      result = (uint32_t)val1 / (uint32_t)val2;
      break;
    case TCCIR_OP_IMOD:
      if (val2 == 0) return 0;
      if (val2 == -1 && (int32_t)val1 == INT32_MIN) return 0;
      result = val1 % val2;
      break;
    case TCCIR_OP_UMOD:
      if (val2 == 0) return 0;
      result = (uint32_t)val1 % (uint32_t)val2;
      break;
    default:
      return 0;
    }
  }
  IROperand imm = (is_64 && result != (int64_t)(int32_t)result)
                      ? irop_make_i64(0, tcc_ir_pool_add_i64(ir, result), dest.btype)
                      : mk_imm_bt((int32_t)result, dest.btype);
  opt_dsl_drop_use(ctx, &src1, i);
  opt_dsl_drop_use(ctx, &src2, i);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(imm));
}

/* x - x, x ^ x, x % x -> 0;  x / x -> 1;  x & x, x | x -> x.  x/x and x%x
 * assume x != 0 (division by zero is UB, so the zero case never reaches here);
 * src1 == src2 rules out the INT_MIN/-1 overflow trap. */
OPT_GEN_SSA(fold_x_op_x, -1) {
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  GUARD(
    when(src1.tag == IROP_TAG_VREG && src2.tag == IROP_TAG_VREG);
    and(!src1.is_lval && !src2.is_lval);
    and(irop_get_vreg(src1) >= 0 && irop_get_vreg(src1) == irop_get_vreg(src2)));
  switch (q->op) {
  case TCCIR_OP_SUB:
  case TCCIR_OP_XOR:
  case TCCIR_OP_IMOD:
  case TCCIR_OP_UMOD:
    opt_dsl_drop_use(ctx, &src1, i);
    opt_dsl_drop_use(ctx, &src1, i);
    REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(0, dest.btype));
  case TCCIR_OP_DIV:
  case TCCIR_OP_UDIV:
    opt_dsl_drop_use(ctx, &src1, i);
    opt_dsl_drop_use(ctx, &src1, i);
    REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(1, dest.btype));
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
    opt_dsl_drop_use(ctx, &src1, i);
    REWRITE(set_op(TCCIR_OP_ASSIGN));
  default:
    return 0;
  }
}

/* *g / *g -> 1, *g % *g -> 0 for the same non-volatile, non-FP global symref
 * read (matching sym + addend) on both sides.  Both operands are read by this
 * one quad, so the value is identical; x/x and x%x assume x != 0 (UB otherwise).
 * The register form is handled by fold_x_op_x; this covers the direct symref-lval
 * operands (`a / a` on a global) that never get a vreg. */
OPT_GEN_SSA(fold_divmod_self_symref, -1) {
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  GUARD(
    when(q->op == TCCIR_OP_DIV || q->op == TCCIR_OP_UDIV ||
         q->op == TCCIR_OP_IMOD || q->op == TCCIR_OP_UMOD);
    and(irop_is_sym(src1) && src1.is_lval && irop_is_sym(src2) && src2.is_lval));
  IRPoolSymref *a_ref = irop_get_symref_ex(ir, src1);
  IRPoolSymref *b_ref = irop_get_symref_ex(ir, src2);
  if (!a_ref || !b_ref || a_ref->sym != b_ref->sym ||
      a_ref->addend != b_ref->addend)
    return 0;
  int ttype = a_ref->sym->type.t;
  int btype = ttype & VT_BTYPE;
  if ((ttype & VT_VOLATILE) ||
      btype == VT_FLOAT || btype == VT_DOUBLE || btype == VT_LDOUBLE)
    return 0;
  int fold_val = (q->op == TCCIR_OP_IMOD || q->op == TCCIR_OP_UMOD) ? 0 : 1;
  tcc_ir_set_src2(ir, i, IROP_NONE);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(fold_val, dest.btype));
}

/* One XOR arm is #-1, the other is `a` itself (common after LOAD-CSE folds
 * duplicate reads of the same address — pr60502.c). */
static int fold_bitcomp_inner_matches(IROperand xs1, IROperand xs2, IROperand a)
{
  int s1_neg1 = is_imm32(xs1) && xs1.u.imm32 == -1;
  int s2_neg1 = is_imm32(xs2) && xs2.u.imm32 == -1;
  if (!s1_neg1 && !s2_neg1)
    return 0;
  IROperand x_inner = s1_neg1 ? xs2 : xs1;
  return !x_inner.is_lval && x_inner.tag == IROP_TAG_VREG &&
         irop_get_vreg(x_inner) == irop_get_vreg(a);
}

static int fold_bitcomp_arm(IRSSAOptCtx *ctx, int i, uint8_t link,
                            IROperand pair_src, IROperand other_src)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (other_src.tag != IROP_TAG_VREG || other_src.is_lval || irop_get_vreg(other_src) < 0)
    return 0;
  IRSSAVregInfo *pvi = opt_dsl_pair_find(ctx, i, (IROptPairSpec){ .link = link, .op = TCCIR_OP_XOR });
  if (!pvi || pvi->def_count != 1)
    return 0;
  int pidx = pvi->def_instr;
  IRQuadCompact *pq = &ir->compact_instructions[pidx];
  if (tcc_ir_barrel_shift_at(ir, q) || tcc_ir_barrel_shift_at(ir, pq))
    return 0;
  if (!ctx->cfg || ctx->cfg->instr_to_block[pidx] != ctx->cfg->instr_to_block[i])
    return 0;
  IROperand psrc1 = tcc_ir_op_get_src1(ir, pq);
  IROperand psrc2 = tcc_ir_op_get_src2(ir, pq);
  if (!fold_bitcomp_inner_matches(psrc1, psrc2, other_src))
    return 0;
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  opt_dsl_drop_use(ctx, &other_src, i);
  opt_dsl_drop_use(ctx, &pair_src, i);
  int32_t v = (q->op == TCCIR_OP_OR) ? -1 : 0;
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(v, dest.btype));
}

/* a | (a ^ -1) = -1;  a & (a ^ -1) = 0 (either arm order).  Same-block defs
 * only — keeps the fold safe under control-flow joins.  A fused barrel shift
 * on either instruction breaks the identity. */
OPT_GEN_SSA(fold_bitcomp, -1) {
  MATCH();
  if (q->op != TCCIR_OP_OR && q->op != TCCIR_OP_AND)
    return 0;
  BIND(src1);
  BIND(src2);
  return fold_bitcomp_arm(ctx, i, IR_PAIR_DEF_OF_SRC2, src2, src1) ||
         fold_bitcomp_arm(ctx, i, IR_PAIR_DEF_OF_SRC1, src1, src2);
}

/* Non-lval single-def TEMP vreg — value-stable at any dominated use site.
 * Multi-def TEMPs exist (the ?: merge-temp class), so def_count matters. */
static int fold_single_def_temp(IRSSAOptCtx *ctx, IROperand op)
{
  if (op.tag != IROP_TAG_VREG || op.is_lval || !is_temp_vreg(op))
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, irop_get_vreg(op));
  return vi && vi->def_count == 1;
}

/* Same runtime value at both sites: matching single-def TEMP vregs or equal
 * inline immediates (multi-def vregs can be redefined in between). */
static int fold_same_value(IRSSAOptCtx *ctx, IROperand a, IROperand b)
{
  if (a.is_lval || b.is_lval)
    return 0;
  if (a.tag == IROP_TAG_VREG && b.tag == IROP_TAG_VREG)
    return irop_get_vreg(a) == irop_get_vreg(b) && fold_single_def_temp(ctx, a);
  if (a.tag == IROP_TAG_IMM32 && b.tag == IROP_TAG_IMM32)
    return a.u.imm32 == b.u.imm32;
  return 0;
}

static int fold_xor_cancel_arm(IRSSAOptCtx *ctx, int i, uint8_t link,
                               IROperand dest, IROperand other_src)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IRSSAVregInfo *pvi = opt_dsl_pair_find(ctx, i, (IROptPairSpec){ .link = link, .op = TCCIR_OP_XOR });
  if (!pvi || pvi->def_count != 1)
    return 0;
  int pidx = pvi->def_instr;
  IRQuadCompact *pq = &ir->compact_instructions[pidx];
  if (tcc_ir_barrel_shift_at(ir, pq))
    return 0;
  IROperand pdest = tcc_ir_op_get_dest(ir, pq);
  if (irop_get_btype(pdest) != irop_get_btype(dest))
    return 0;
  IROperand psrc1 = tcc_ir_op_get_src1(ir, pq);
  IROperand psrc2 = tcc_ir_op_get_src2(ir, pq);
  IROperand kept;
  if (fold_same_value(ctx, psrc1, other_src))
    kept = psrc2;
  else if (fold_same_value(ctx, psrc2, other_src))
    kept = psrc1;
  else
    return 0;
  if (!(is_imm32(kept) || fold_single_def_temp(ctx, kept)))
    return 0;
  if (irop_get_btype(dest) != irop_get_btype(kept))
    return 0;
  opt_dsl_drop_use(ctx, &other_src, i);
  RETIRE_PAIR(kept, 0);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(kept));
}

/* (x ^ y) ^ y -> x, either arm order (swap/checksum cancellation; y = -1
 * covers double complement).  The kept operand must be value-stable at this
 * site (imm or TEMP) and widths must match end-to-end. */
OPT_GEN_SSA(fold_xor_cancel, TCCIR_OP_XOR) {
  MATCH();
  if (q->op != TCCIR_OP_XOR)
    return 0;
  BIND(dest);
  BIND(src1);
  BIND(src2);
  return fold_xor_cancel_arm(ctx, i, IR_PAIR_DEF_OF_SRC1, dest, src2) ||
         fold_xor_cancel_arm(ctx, i, IR_PAIR_DEF_OF_SRC2, dest, src1);
}

static int fold_absorb_arm(IRSSAOptCtx *ctx, int i, uint8_t link,
                           IROperand dest, IROperand pair_src, IROperand keep_src)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IRSSAVregInfo *pvi = opt_dsl_pair_find(ctx, i, (IROptPairSpec){ .link = link, .op = -1 });
  if (!pvi || pvi->def_count != 1)
    return 0;
  int pidx = pvi->def_instr;
  IRQuadCompact *pq = &ir->compact_instructions[pidx];
  int pop = pq->op;
  if (!((q->op == TCCIR_OP_AND && pop == TCCIR_OP_OR) ||
        (q->op == TCCIR_OP_OR && pop == TCCIR_OP_AND)))
    return 0;
  if (tcc_ir_barrel_shift_at(ir, pq))
    return 0;
  IROperand pdest = tcc_ir_op_get_dest(ir, pq);
  if (irop_get_btype(pdest) != irop_get_btype(dest))
    return 0;
  IROperand psrc1 = tcc_ir_op_get_src1(ir, pq);
  IROperand psrc2 = tcc_ir_op_get_src2(ir, pq);
  if (!fold_same_value(ctx, psrc1, keep_src) && !fold_same_value(ctx, psrc2, keep_src))
    return 0;
  opt_dsl_drop_use(ctx, &pair_src, i);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(keep_src));
}

/* Absorption: x & (x | y) -> x;  x | (x & y) -> x (either arm order).
 * The shared x must be value-stable across both sites (fold_same_value). */
OPT_GEN_SSA(fold_absorb, -1) {
  MATCH();
  if (q->op != TCCIR_OP_AND && q->op != TCCIR_OP_OR)
    return 0;
  BIND(dest);
  BIND(src1);
  BIND(src2);
  return fold_absorb_arm(ctx, i, IR_PAIR_DEF_OF_SRC2, dest, src2, src1) ||
         fold_absorb_arm(ctx, i, IR_PAIR_DEF_OF_SRC1, dest, src1, src2);
}

/* Same-direction shift chains: (x shl a) shl b -> x shl (a+b) or 0 when
 * a+b >= 32; shr likewise; (x sar a) sar b -> x sar min(a+b, 31). */
OPT_GEN_SSA(fold_shift_chain, -1) {
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = -1);
  PBIND(dest);
  PBIND(src1);
  PBIND(src2);
  GUARD(
    when(q->op == TCCIR_OP_SHL || q->op == TCCIR_OP_SHR || q->op == TCCIR_OP_SAR);
    and(pop == q->op);
    and(pvi->def_count == 1);
    and_not(tcc_ir_barrel_shift_at(ir, &ir->compact_instructions[pidx]));
    and_not(is_i64f64(dest) || is_i64f64(src1) || is_i64f64(pdest) || is_i64f64(psrc1));
    and(is_imm32(src2) && is_imm32(psrc2));
    and(imm(src2) >= 0 && imm(src2) < 32);
    and(imm(psrc2) >= 0 && imm(psrc2) < 32);
    and(is_imm32(psrc1) || fold_single_def_temp(ctx, psrc1)));
  int total = (int)imm(src2) + (int)imm(psrc2);
  if (q->op == TCCIR_OP_SAR && total > 31)
    total = 31;
  if (total >= 32) {
    opt_dsl_drop_use(ctx, &src1, i);
    REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(0, dest.btype));
  }
  RETIRE_PAIR(psrc1, 0);
  REWRITE(set_src1_ref(psrc1), set_src2_imm(total, IROP_BTYPE_INT32));
}

/* Only NOPs between instructions a and b (a < b): a rewrite that moves a
 * memory-reading deref operand from a down to b must not cross any other op. */
static int fold_gap_is_nops(TCCIRState *ir, int a, int b)
{
  for (int k = a + 1; k < b; k++)
    if (ir->compact_instructions[k].op != TCCIR_OP_NOP)
      return 0;
  return 1;
}

/* Unsigned 64-bit bitfield extract: `(x SHL c) SHR c` -> `x AND (~0ULL >> c)`.
 * Pair codegen lowers an AND-with-constant half by half and elides an all-ones
 * low-word mask (any c <= 32), so the two 4-instruction 64-bit shift sequences
 * collapse to a single `and hi, hi, #m`.  The SHL's operand is typically the
 * memory-reading deref of the bitfield storage unit, and the rewrite moves
 * that read from the SHL down to the SHR: the single-use + NOP-only-gap gates
 * keep exactly one read in unchanged memory order. */
OPT_GEN_SSA(fold_shl_shr_mask64, -1) {
  MATCH();
  BIND(dest);
  BIND(src2);
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = TCCIR_OP_SHL, .single_use = 1);
  PBIND(dest);
  PBIND(src1);
  PBIND(src2);
  GUARD(
    when(q->op == TCCIR_OP_SHR);
    and(irop_get_btype(dest) == IROP_BTYPE_INT64);
    and(irop_get_btype(pdest) == IROP_BTYPE_INT64);
    and(irop_get_btype(psrc1) == IROP_BTYPE_INT64);
    and_not(tcc_ir_barrel_shift_at(ir, &ir->compact_instructions[pidx]));
    and(is_imm32(src2) && is_imm32(psrc2));
    and(imm(src2) == imm(psrc2));
    and(imm(src2) >= 1 && imm(src2) <= 63);
    and(pidx < i && fold_gap_is_nops(ir, pidx, i)));
  uint64_t mask = ~(uint64_t)0 >> (int)imm(src2);
  IROperand m = ((int64_t)mask != (int64_t)(int32_t)mask)
                    ? irop_make_i64(0, tcc_ir_pool_add_i64(ir, (int64_t)mask), dest.btype)
                    : mk_imm_bt((int32_t)mask, dest.btype);
  RETIRE_PAIR(psrc1, 1);
  REWRITE(set_op(TCCIR_OP_AND), set_src1_ref(psrc1), set_src2_ref(m));
}

/* Identity & absorbing constant rules (either operand position):
 *   x+0, x-0, x|0, x^0, x<<0, x>>0, x sar 0, x ror 0, x*1, x&~0, x/1 -> x;
 *   0+x, 0|x, 0^x, 1*x, ~0&x -> x;
 *   x*0, x&0, x%1, x%-1, 0*x, 0&x, 0<<x, 0>>x, 0 sar x, 0 ror x -> 0;
 *   x|-1, -1|x -> -1;  x/-1 -> 0-x (32-bit).
 * Both-imm belongs to fold_const_eval exclusively. */
OPT_GEN_SSA(fold_identity, -1) {
  int32_t imm = 0, dummy = 0;
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  int imm_in_src2 = fold_read_imm32(ir, src2, &imm);
  IROperand kept;
  if (imm_in_src2)
  {
    if (src1.is_lval || fold_read_imm32(ir, src1, &dummy))
      return 0;
    kept = src1;
  }
  else
  {
    if (!fold_read_imm32(ir, src1, &imm) || src2.is_lval || src2.tag != IROP_TAG_VREG)
      return 0;
    kept = src2;
  }
  int is_identity = 0;
  int is_absorb = 0;
  int32_t absorb_val = 0;
  switch (q->op) {
  case TCCIR_OP_ADD:
  case TCCIR_OP_XOR: is_identity = (imm == 0); break;
  case TCCIR_OP_OR:  is_identity = (imm == 0); is_absorb = (imm == -1); absorb_val = -1; break;
  case TCCIR_OP_MUL: is_identity = (imm == 1); is_absorb = (imm == 0); break;
  /* A widening multiply by 0 is a 64-bit 0 (a u64 widened to u128 has a
   * constant-zero high half, so zig.h's cross terms are these). */
  case TCCIR_OP_UMULL:
  case TCCIR_OP_SMULL: is_absorb = (imm == 0); break;
  case TCCIR_OP_AND: is_identity = (imm == -1); is_absorb = (imm == 0); break;
  case TCCIR_OP_SUB: is_identity = (imm_in_src2 && imm == 0); break;
  case TCCIR_OP_SHL:
  case TCCIR_OP_SHR:
  case TCCIR_OP_SAR:
  case TCCIR_OP_ROR:
    if (imm_in_src2)
      is_identity = (imm == 0);
    else
      is_absorb = (imm == 0);
    break;
  case TCCIR_OP_DIV:
  case TCCIR_OP_UDIV: is_identity = (imm_in_src2 && imm == 1); break;
  case TCCIR_OP_IMOD: is_absorb = (imm_in_src2 && (imm == 1 || imm == -1)); break;
  case TCCIR_OP_UMOD: is_absorb = (imm_in_src2 && imm == 1); break;
  default: break;
  }
  if (is_identity)
    REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(kept));
  if (is_absorb) {
    opt_dsl_drop_use(ctx, &kept, i);
    REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(absorb_val, dest.btype));
  }
  /* x/-1: RSB #0 beats MVN+SDIV; on ARM both wrap INT_MIN/-1 to INT_MIN. */
  if (imm_in_src2 && q->op == TCCIR_OP_DIV && imm == -1 &&
      !irop_is_64bit(dest) && !irop_is_64bit(src1))
    REWRITE(set_op(TCCIR_OP_SUB), set_src1_imm(0, irop_get_btype(src1)), set_src2_ref(src1));
  return 0;
}

/* `#0 SUB (#0 SUB z)` -> ASSIGN z; same width only — a differing dest btype
 * means the inner SUB enforces an implicit narrowing the fold would skip.
 * Iterated with cprop+GVN this collapses goto-chain `i = -i` idioms (961126-1.c).
 * Both SUBs must be annotation-free: a fused barrel shift makes the real
 * operand `(src2 SHIFT #n)`, so `#0 SUB (#0 SUB (z LSL #20))` is `z LSL #20`,
 * not `z` — lifting psrc2 out silently drops the shift (fuzz seed 39409,
 * test 396; the same trap the neighbouring folds already guard against). */
OPT_GEN_SSA(fold_double_neg, TCCIR_OP_SUB) {
  int32_t v1 = 0;
  MATCH();
  BIND(dest);
  BIND(src1);
  PAIR(.link = IR_PAIR_DEF_OF_SRC2, .op = TCCIR_OP_SUB);
  PBIND(src1);
  PBIND(src2);
  GUARD(
    when(q->op == TCCIR_OP_SUB);
    and(fold_read_imm32(ir, src1, &v1) && v1 == 0);
    and(pvi->def_count == 1);
    and_not(tcc_ir_barrel_shift_at(ir, q));
    and_not(tcc_ir_barrel_shift_at(ir, &ir->compact_instructions[pidx]));
    and(is_imm32(psrc1) && psrc1.u.imm32 == 0);
    and(is_imm32(psrc2) ||
        (psrc2.tag == IROP_TAG_VREG && !psrc2.is_lval && fold_single_def_temp(ctx, psrc2)));
    and(irop_get_btype(dest) == irop_get_btype(psrc2)));
  IROperand new_src = psrc2;
  new_src.is_lval = 0;
  RETIRE_PAIR(new_src, 0);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(new_src));
}

/* A value whose bits in DEMANDED are those of OP, found by walking up copies,
 * masks and extracts that keep them and ORs whose other arm has none of them:
 * reading a bit-field back from the word it was just inserted in.  With SHL,
 * also up shifts, fused into an OR or not: bit N of OP is bit N - *SHL of *OUT,
 * *SHL negative after a right shift.  1 when *OUT is another value than OP. */
static int fold_demanded_source(IRSSAOptCtx *ctx, IROperand op, uint32_t demanded, int at, IROperand *out, int *shl)
{
  TCCIRState *ir = ctx->ir;
  int found = 0;
  for (int hops = 0; hops < 8; hops++) {
    IRQuadCompact *dq = op.is_lval ? NULL : fold_single_dom_def(ctx, op, at);
    IROperand next = IROP_NONE;
    int32_t k;
    int sh = 0;
    const uint8_t bs = dq ? tcc_ir_barrel_shift_at(ir, dq) : 0;
    if (!dq || (bs && dq->op != TCCIR_OP_OR) || tcc_ir_op_get_dest(ir, dq).is_lval ||
        tcc_ir_op_dest_btype(ir, dq) != IROP_BTYPE_INT32)
      break;
    const int d = (int)(dq - ir->compact_instructions);
    if (dq->op == TCCIR_OP_ASSIGN) {
      next = tcc_ir_op_get_src1(ir, dq);
    } else if (dq->op == TCCIR_OP_AND) {
      if (fold_read_imm32(ir, tcc_ir_op_get_src2(ir, dq), &k) && !(demanded & ~(uint32_t)k))
        next = tcc_ir_op_get_src1(ir, dq);
    } else if (dq->op == TCCIR_OP_UBFX) {
      /* from bit 0; width 0 encodes 8 */
      if (fold_read_imm32(ir, tcc_ir_op_get_src2(ir, dq), &k) && !(k & UBFX_HI_HALF) && !(k & 0x1F)) {
        const int width = (k >> 5) & 0x1F ? (k >> 5) & 0x1F : 8;
        if (!(demanded >> width))
          next = tcc_ir_op_get_src1(ir, dq);
      }
    } else if ((dq->op == TCCIR_OP_SHL || dq->op == TCCIR_OP_SHR) && shl) {
      if (fold_read_imm32(ir, tcc_ir_op_get_src2(ir, dq), &k) && k > 0 && k < 32) {
        next = tcc_ir_op_get_src1(ir, dq);
        sh = dq->op == TCCIR_OP_SHL ? k : -k;
      }
    } else if (dq->op == TCCIR_OP_OR) {
      IROperand a = tcc_ir_op_get_src1(ir, dq), b = tcc_ir_op_get_src2(ir, dq);
      int budget = 1024;
      if (!b.is_lval && !(~fold_apply_barrel_kb(fold_known_bits(ctx, b, d, 12, &budget), bs).kz & demanded)) {
        next = a;
      } else if (!a.is_lval && !(fold_maybe_set_bits(ctx, a, d, 12, &budget) & demanded)) {
        const int kind = bs >> 5, amount = bs & 31; /* 1 is LSL, 2 is LSR */
        if (!bs || (shl && amount && (kind == 1 || kind == 2))) {
          next = b;
          sh = kind == 1 ? amount : -amount;
        }
      }
    }
    /* only a value that is the same here: a TEMP defined once */
    if (next.is_lval || irop_get_btype(next) != IROP_BTYPE_INT32 || !fold_single_dom_def(ctx, next, at))
      break;
    /* the shift must have filled none of them with zeros */
    if (sh > 0 ? demanded & ((1u << sh) - 1u) : sh < 0 && demanded >> (32 + sh))
      break;
    op = next;
    demanded = sh < 0 ? demanded << -sh : demanded >> sh;
    if (shl)
      *shl += sh;
    found = 1;
  }
  *out = op;
  return found;
}

/* `(X << a) >> b` or, for the top field, `X >> b`: a field read before the target fuses it into an extract:
 * when the field is all of a value that was inserted there, mask that value. */
static int fold_shl_shr_field(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand src1 = tcc_ir_op_get_src1(ir, q), w;
  int32_t a, b;
  int shl = 0;
  if (src1.is_lval || tcc_ir_barrel_shift_at(ir, q) || tcc_ir_op_dest_btype(ir, q) != IROP_BTYPE_INT32 ||
      irop_get_btype(src1) != IROP_BTYPE_INT32 || !fold_read_imm32(ir, tcc_ir_op_get_src2(ir, q), &b) || b < 1 || b > 31)
    return 0;
  IRQuadCompact *dq = fold_single_dom_def(ctx, src1, i);
  if (!dq)
    return 0;
  IROperand x = src1;
  if (dq->op == TCCIR_OP_SHL && !tcc_ir_barrel_shift_at(ir, dq) && tcc_ir_op_dest_btype(ir, dq) == IROP_BTYPE_INT32 &&
      fold_read_imm32(ir, tcc_ir_op_get_src2(ir, dq), &a) && a >= 1 && a <= b)
    x = tcc_ir_op_get_src1(ir, dq);
  else
    a = 0;
  const uint32_t mask = 0xFFFFFFFFu >> b;
  if (x.is_lval || irop_get_btype(x) != IROP_BTYPE_INT32 || !fold_single_dom_def(ctx, x, i) ||
      !fold_demanded_source(ctx, x, mask << (b - a), i, &w, &shl) || shl != b - a)
    return 0;
  opt_dsl_drop_use(ctx, &src1, i);
  opt_dsl_add_use(ctx, &w, i);
  q->op = TCCIR_OP_AND;
  tcc_ir_set_src1(ir, i, w);
  tcc_ir_set_src2(ir, i, irop_make_imm32(-1, (int32_t)mask, IROP_BTYPE_INT32));
  return 1;
}

/* Known-zero folds for `d = s AND #M`: s provably clear of M -> #0; drop an OR
 * arm masked to nothing; `(x AND K) AND M` -> copy (K subset) or `x AND (K&M)`.
 * Kills the bitfield insert+re-extract left by the retme round-trip (20040709-2). */
OPT_GEN_SSA(fold_and_masked, TCCIR_OP_AND) {
  int32_t M = 0;
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  GUARD(
    when(is_value_dest(dest));
    and_not(irop_is_64bit(dest) || irop_is_64bit(src1) || irop_is_64bit(src2));
    and_not(tcc_ir_barrel_shift_at(ir, q));
    and(fold_read_imm32(ir, src2, &M)));
  if (src1.tag == IROP_TAG_VREG && !src1.is_lval) {
    int budget = 4096;
    FoldKB32 kb = fold_known_bits(ctx, src1, i, 24, &budget);
    uint32_t um = (uint32_t)M;
    uint32_t maybe = ~kb.kz;
    if (((kb.kz | kb.ko) & um) == um) {
      opt_dsl_drop_use(ctx, &src1, i);
      REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm((int32_t)(kb.ko & um), irop_get_btype(dest)));
    }
    /* Mirror image: the mask covers every bit X can have set, so `X & M` is a
     * copy.  Stripping it is what lets setif_branch_fuse see through the `& 1u`
     * a source-level boolean carries (CMP+SETIF+TEST_ZERO+JUMPIF -> branch);
     * SSA const-prop forms this shape after the flat known_bits pass is done. */
    if ((maybe & ~(uint32_t)M) == 0 &&
        irop_get_btype(src1) == irop_get_btype(dest))
      REWRITE(set_op(TCCIR_OP_ASSIGN));
    IROperand w;
    if (fold_mask_is_copy(ctx, dest, src1, i, (uint32_t)M, &w))
      REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(w));
  }
  {
    IROperand w;
    if (fold_demanded_source(ctx, src1, (uint32_t)M, i, &w, NULL)) {
      opt_dsl_drop_use(ctx, &src1, i);
      opt_dsl_add_use(ctx, &w, i);
      REWRITE(set_src1(w));
    }
  }
  IRQuadCompact *dq = fold_single_dom_def(ctx, src1, i);
  if (!dq || tcc_ir_barrel_shift_at(ir, dq))
    return 0;
  if (dq->op == TCCIR_OP_AND) {
    int32_t K;
    if (irop_is_64bit(tcc_ir_op_get_src1(ir, dq)) ||
        !fold_read_imm32(ir, tcc_ir_op_get_src2(ir, dq), &K))
      return 0;
    if ((K & ~M) == 0)
      REWRITE(set_op(TCCIR_OP_ASSIGN));
    /* X moves from dq's site here: imm / dominating single-def TEMP is stable,
     * an lval read only when no store/call/control transfer lies between. */
    IROperand X = tcc_ir_op_get_src1(ir, dq);
    int d_idx = (int)(dq - ir->compact_instructions);
    int32_t xtmp;
    if (X.is_lval) {
      if (!ir_xform_range_preserves_memory(ir, d_idx, i))
        return 0;
    } else if (!fold_read_imm32(ir, X, &xtmp) && !fold_single_dom_def(ctx, X, i)) {
      return 0;
    }
    opt_dsl_drop_use(ctx, &src1, i);
    opt_dsl_add_use(ctx, &X, i);
    REWRITE(set_src1(X), set_src2_imm(K & M, irop_get_btype(src2)));
  }
  if (dq->op != TCCIR_OP_OR)
    return 0;
  IROperand arms[2];
  arms[0] = tcc_ir_op_get_src1(ir, dq);
  arms[1] = tcc_ir_op_get_src2(ir, dq);
  if (irop_is_64bit(arms[0]) || irop_is_64bit(arms[1]))
    return 0;
  for (int a = 0; a < 2; a++) {
    IROperand arm = arms[a], other = arms[1 - a];
    int32_t K;
    int arm_dead = 0;
    if (fold_read_imm32(ir, arm, &K)) {
      arm_dead = ((K & M) == 0);
    } else {
      IRQuadCompact *aq = fold_single_dom_def(ctx, arm, i);
      if (aq && !tcc_ir_barrel_shift_at(ir, aq) && aq->op == TCCIR_OP_AND &&
          !irop_is_64bit(tcc_ir_op_get_src1(ir, aq)) &&
          fold_read_imm32(ir, tcc_ir_op_get_src2(ir, aq), &K))
        arm_dead = ((K & M) == 0);
    }
    if (!arm_dead || other.is_lval)
      continue;
    /* `other` must be value-stable from the OR's site to here: an immediate
     * or a single-def TEMP whose def dominates this use. */
    int32_t ov;
    if (!fold_read_imm32(ir, other, &ov) && !fold_single_dom_def(ctx, other, i))
      continue;
    opt_dsl_drop_use(ctx, &src1, i);
    opt_dsl_add_use(ctx, &other, i);
    REWRITE(set_src1_ref(other));
  }
  return 0;
}

/* The condition a flag reader tests: JUMPIF/SETIF carry it in src1, SELECT in
 * its fourth operand.  -1 for anything else that reads flags. */
static int fbt_flag_cond(TCCIRState *ir, const IRQuadCompact *q)
{
  if (q->op == TCCIR_OP_JUMPIF || q->op == TCCIR_OP_SETIF)
    return (int)tcc_ir_op_src1_imm(ir, q);
  if (q->op == TCCIR_OP_SELECT)
    return (int)irop_get_imm64_ex(ir, ir->iroperand_pool[q->operand_base + 3]);
  return -1;
}

/* First real instruction at a jump target does not read flags. */
static int fbt_target_flag_free(TCCIRState *ir, const IRQuadCompact *jq)
{
  IROperand dest = tcc_ir_op_get_dest(ir, jq);
  if (irop_is_none(dest))
    return 0;
  int n = ir->next_instruction_index;
  for (int k = (int)dest.u.imm32; k >= 0 && k < n; k++) {
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op != TCCIR_OP_NOP)
      return !ir_op_has(q->op, IR_HZ_FLAGS_READ);
  }
  return 1;
}

/* See fold.h. */
int ssa_opt_flags_sole_reader(TCCIRState *ir, int c)
{
  int n = ir->next_instruction_index;
  int reader = -1;
  int k;
  for (k = c + 1; k < n && k < c + 64; k++) {
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (reader < 0) {
      if (fbt_flag_cond(ir, q) < 0 || (q->op == TCCIR_OP_JUMPIF && !fbt_target_flag_free(ir, q)))
        return -1;
      reader = k;
      continue;
    }
    if (ir_op_has(q->op, IR_HZ_FLAGS_READ))
      return -1;
    if (ir_op_has(q->op, IR_HZ_FLAGS_SET | IR_HZ_CALL) ||
        q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID)
      return reader;
    if (q->op == TCCIR_OP_JUMP)
      return fbt_target_flag_free(ir, q) ? reader : -1;
    if (ir_op_has(q->op, IROP_ENDS_BLOCK) || ir_op_has(q->op, IR_HZ_ASM))
      return -1;
  }
  return k == n ? reader : -1;
}

/* See fold.h. */
int ssa_opt_flags_test_zero_only(TCCIRState *ir, int c, int unsigned_ok)
{
  int n = ir->next_instruction_index;
  int seen = 0;
  int k;
  for (k = c + 1; k < n && k < c + 64; k++) {
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (ir_op_has(q->op, IR_HZ_FLAGS_READ)) {
      int t = fbt_flag_cond(ir, q);
      if (!(t == TOK_EQ || t == TOK_NE || (unsigned_ok && (t == TOK_UGT || t == TOK_ULE))))
        return 0;
      if (q->op == TCCIR_OP_JUMPIF && !fbt_target_flag_free(ir, q))
        return 0;
      seen = 1;
      continue;
    }
    if (ir_op_has(q->op, IR_HZ_FLAGS_SET | IR_HZ_CALL) ||
        q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID)
      return seen;
    if (q->op == TCCIR_OP_JUMP)
      return seen && fbt_target_flag_free(ir, q);
    if (ir_op_has(q->op, IROP_ENDS_BLOCK) || ir_op_has(q->op, IR_HZ_ASM))
      return 0;
  }
  return (k == n) ? seen : 0;
}

void ssa_opt_flags_invert_zero_test(TCCIRState *ir, int c)
{
  int n = ir->next_instruction_index;
  for (int k = c + 1; k < n && k < c + 64; k++) {
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (q->op == TCCIR_OP_JUMPIF || q->op == TCCIR_OP_SETIF || q->op == TCCIR_OP_SELECT) {
      IROperand inv = irop_make_imm32(-1, fbt_flag_cond(ir, q) == TOK_EQ ? TOK_NE : TOK_EQ, VT_INT);
      if (q->op == TCCIR_OP_SELECT)
        ir->iroperand_pool[q->operand_base + 3] = inv;
      else
        tcc_ir_set_src1(ir, k, inv);
      continue;
    }
    if (ir_op_has(q->op, IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ | IR_HZ_CALL) ||
        ir_op_has(q->op, IROP_ENDS_BLOCK) ||
        q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID)
      return;
  }
}

/* `def` dominates instruction `at` (same block: comes first). */
static int fbt_def_dominates(IRSSAOptCtx *ctx, int def, int at)
{
  IRCFG *cfg = ctx->cfg;
  if (!cfg || def < 0 || at < 0)
    return 0;
  int def_blk = cfg->instr_to_block[def];
  int b = cfg->instr_to_block[at];
  if (def_blk == b)
    return def < at;
  for (int steps = 0; b >= 0 && b != def_blk && steps < cfg->num_blocks; steps++) {
    int id = cfg->blocks[b].idom;
    if (id == b)
      break;
    b = id;
  }
  return b == def_blk;
}

/* X holds the same value at instruction `at` as at its use further down: a
 * single-def TEMP whose def dominates `at`, or a PARAM nothing writes and whose
 * address is never taken. */
static int fbt_value_available(IRSSAOptCtx *ctx, IROperand x, int at)
{
  if (x.is_lval || irop_is_local(x) || irop_is_llocal(x) || irop_is_sym(x) || x.tag != IROP_TAG_VREG)
    return 0;
  int32_t vr = irop_get_vreg(x);
  if (vr < 0)
    return 0;
  int ty = TCCIR_DECODE_VREG_TYPE(vr);
  if (ty == TCCIR_VREG_TYPE_TEMP) {
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
    return vi && vi->def_count == 1 && vi->def_phi_block < 0 && fbt_def_dominates(ctx, vi->def_instr, at);
  }
  return ty == TCCIR_VREG_TYPE_PARAM && ssa_opt_vreg_is_stable(ctx, vr);
}

/* X is a word read through an address at `use` (`AND m, *p`): the read can
 * move up to `at` with the shift when the address is available there, the
 * read is not volatile and nothing between the two writes memory or joins. */
static int fbt_load_movable(IRSSAOptCtx *ctx, IROperand x, int at, int use)
{
  TCCIRState *ir = ctx->ir;
  if (!x.is_lval || irop_is_local(x) || irop_is_llocal(x) || irop_is_sym(x) || x.tag != IROP_TAG_VREG)
    return 0;
  if (tcc_ir_instr_access_is_volatile(ir, &ir->compact_instructions[use]))
    return 0;
  IROperand addr = x;
  addr.is_lval = 0;
  return fbt_value_available(ctx, addr, at) &&
         ir_range_safe(ir, at, use, IR_HZ_ALL & ~(IR_HZ_MEM_READ | IR_HZ_SRC_LVAL)) &&
         !ir_xform_range_writes_addrtaken(ir, at, use);
}

/* `d = X AND (1 << n)` read only by zero tests is `d = (X >> n) AND 1`: the
 * mask's `1` is a constant the backend materialises at every evaluation (once
 * per probe of a bitmap scan), the shifted word needs none.  Exact for every n
 * the hardware shifts by, since LSL and LSR both clear a word for n >= 32.
 * The shift reuses the mask's instruction, so X must already hold its value
 * there, or be a load that can move up to it (fbt_load_movable). */
static int fold_single_bit_test(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  if (!is_value_dest(dest) || irop_get_btype(dest) != IROP_BTYPE_INT32 || tcc_ir_barrel_shift_at(ir, q))
    return 0;
  int32_t dvr = irop_get_vreg(dest);
  if (TCCIR_DECODE_VREG_TYPE(dvr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *dvi = ssa_opt_vinfo(ctx, dvr);
  if (!dvi || dvi->def_count != 1 || dvi->def_phi_block >= 0 || dvi->use_count < 1)
    return 0;

  IROperand srcs[2] = { tcc_ir_op_get_src1(ir, q), tcc_ir_op_get_src2(ir, q) };
  for (int side = 0; side < 2; side++) {
    IROperand s = srcs[side], x = srcs[!side];
    if (s.is_lval || s.tag != IROP_TAG_VREG || irop_get_btype(s) != IROP_BTYPE_INT32 ||
        irop_get_btype(x) != IROP_BTYPE_INT32)
      continue;
    int32_t svr = irop_get_vreg(s);
    if (svr < 0 || TCCIR_DECODE_VREG_TYPE(svr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    IRSSAVregInfo *svi = ssa_opt_vinfo(ctx, svr);
    if (!svi || svi->def_count != 1 || svi->def_phi_block >= 0 || svi->use_count != 1 || svi->def_instr < 0)
      continue;
    int pidx = svi->def_instr;
    IRQuadCompact *pq = &ir->compact_instructions[pidx];
    if (pq->op != TCCIR_OP_SHL || tcc_ir_barrel_shift_at(ir, pq))
      continue;
    IROperand one = tcc_ir_op_get_src1(ir, pq), amount = tcc_ir_op_get_src2(ir, pq);
    int32_t v;
    if (!fold_read_imm32(ir, one, &v) || v != 1 || irop_is_64bit(amount) || amount.is_lval ||
        fold_read_imm32(ir, amount, &v))
      continue;
    if (!(x.is_lval ? fbt_load_movable(ctx, x, pidx, i) : fbt_value_available(ctx, x, pidx)))
      continue;

    int ok = 1;
    for (int u = 0; u < dvi->use_count && ok; u++) {
      const IRSSAUse *use = &dvi->uses[u];
      if (use->kind != SSA_USE_INSTR) {
        ok = 0;
        break;
      }
      const IRQuadCompact *cq = &ir->compact_instructions[use->idx];
      IROperand c1 = tcc_ir_op_get_src1(ir, cq);
      if (irop_get_vreg(c1) != dvr || c1.is_lval || tcc_ir_barrel_shift_at(ir, cq))
        ok = 0;
      else if (cq->op == TCCIR_OP_CMP)
        ok = fold_read_imm32(ir, tcc_ir_op_get_src2(ir, cq), &v) && v == 0 &&
             ssa_opt_flags_test_zero_only(ir, use->idx, 1);
      else if (cq->op == TCCIR_OP_TEST_ZERO)
        ok = ssa_opt_flags_test_zero_only(ir, use->idx, 0);
      else
        ok = 0;
    }
    if (!ok)
      continue;

    pq->op = TCCIR_OP_SHR;
    tcc_ir_op_set_src1(ir, pq, x);
    opt_dsl_add_use(ctx, &x, pidx);
    opt_dsl_drop_use(ctx, &x, i);
    tcc_ir_set_src1(ir, i, s);
    tcc_ir_set_src2(ir, i, mk_imm_bt(1, IROP_BTYPE_INT32));
    return 1;
  }
  return 0;
}

/* `d = s1 OR s2` with one arm provably all-zero (barrel-shift-aware) collapses
 * to a copy — kills the bitfield-insert OR whose inserted field folded to #0. */
OPT_GEN_SSA(fold_or_zero_arm, TCCIR_OP_OR) {
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  GUARD(
    when(is_value_dest(dest) && !irop_is_64bit(dest));
    and_not(irop_is_64bit(src1) || irop_is_64bit(src2)));
  uint8_t bs = tcc_ir_barrel_shift_at(ir, q);
  int budget = 4096;
  uint32_t m2 = fold_apply_barrel(fold_maybe_set_bits(ctx, src2, i, 24, &budget), bs);
  int keep_src1;
  if (m2 == 0) {
    keep_src1 = 1;
  } else if (!bs) {
    budget = 4096;
    if (fold_maybe_set_bits(ctx, src1, i, 24, &budget) != 0)
      return 0;
    keep_src1 = 0;
  } else {
    return 0;
  }
  IROperand keep = keep_src1 ? src1 : src2;
  IROperand drop = keep_src1 ? src2 : src1;
  if (keep.is_lval)
    return 0;
  opt_dsl_drop_use(ctx, &drop, i);
  fold_clear_barrel(ir, q);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(keep));
}

OPT_GEN_SSA(fold_bfi, TCCIR_OP_BFI) {
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  GUARD(
    when(is_temp_vreg(dest));
    and_not(irop_is_64bit(dest) || irop_is_64bit(src1) || irop_is_64bit(src2)));
  uint16_t params = tcc_ir_bfi_params_at(ir, q);
  int lsb = params & 0xFF;
  int width = params >> 8;
  if (width <= 0 || lsb + width > 32)
    return 0;
  fold_materialize_consts(ctx, i);
  int32_t val1 = 0, val2 = 0;
  if (!fold_read_imm32(ir, tcc_ir_op_get_src1(ir, q), &val1) ||
      !fold_read_imm32(ir, tcc_ir_op_get_src2(ir, q), &val2))
    return 0;
  uint32_t mask = (width == 32) ? 0xFFFFFFFFu : ((1u << width) - 1u);
  uint32_t result = ((uint32_t)val1 & ~(mask << lsb)) | (((uint32_t)val2 & mask) << lsb);
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm((int32_t)result, irop_get_btype(dest)));
}

/* Constant U/SBFX extract: src2 encodes lsb (bits 0-4) | width<<5 (0 means 8),
 * same decode as tcc_gen_machine_ubfx_mop; SBFX sign-extends from the top
 * field bit so a cast chain over a constant (e.g. `(int8_t)0`) collapses. */
static int fold_bfx_value(IRSSAOptCtx *ctx, int i, int is_signed, int32_t *out)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  IROperand src1 = tcc_ir_op_get_src1(ir, q);
  IROperand src2 = tcc_ir_op_get_src2(ir, q);
  int32_t val1 = 0;
  int lsb, width;
  uint32_t mask, field;
  if (!is_temp_vreg(dest))
    return 0;
  if (irop_is_64bit(dest) || irop_is_64bit(src1) || !is_imm32(src2))
    return 0;
  if (tcc_ir_barrel_shift_at(ir, q) || ((int32_t)src2.u.imm32 & UBFX_HI_HALF))
    return 0;
  lsb = src2.u.imm32 & 0x1F;
  width = (src2.u.imm32 >> 5) & 0x1F;
  if (width == 0)
    width = 8;
  mask = (width >= 32) ? 0xFFFFFFFFu : ((1u << width) - 1u);
  if (fold_read_imm32(ir, src1, &val1)) {
    field = ((uint32_t)val1 >> lsb) & mask;
  } else if (try_resolve_const_vreg(ctx, src1, i, &val1)) {
    opt_dsl_drop_use(ctx, &src1, i);
    field = ((uint32_t)val1 >> lsb) & mask;
  } else {
    int budget = 4096;
    FoldKB32 kb;
    if (src1.is_lval)
      return 0;
    kb = fold_known_bits(ctx, src1, i, 24, &budget);
    if ((((kb.kz | kb.ko) >> lsb) & mask) != mask)
      return 0;
    opt_dsl_drop_use(ctx, &src1, i);
    field = (kb.ko >> lsb) & mask;
  }
  *out = (is_signed && width < 32 && (field & (1u << (width - 1))))
             ? (int32_t)(field | ~mask)
             : (int32_t)field;
  return 1;
}

OPT_GEN_SSA(fold_ubfx, TCCIR_OP_UBFX) {
  int32_t result = 0;
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND_IMM(src2);
  /* fold_bfx_value extracts from the source's LOW word; UBFX_HI_HALF does not
   * name that word.  See source/opt/flat/fusion/shift64_extract_ubfx.c. */
  GUARD(when(!(is_imm32(src2) && ((int32_t)imm(src2) & UBFX_HI_HALF))));
  /* A field starting at bit 0 that covers every bit the source can hold. */
  {
    int32_t f = (int32_t)imm(src2);
    int width = (f >> 5) & 0x1F;
    IROperand w;
    if ((f & 0x1F) == 0 && width > 0 && width < 32 && !tcc_ir_barrel_shift_at(ir, q) &&
        fold_mask_is_copy(ctx, dest, src1, i, (1u << width) - 1u, &w))
      REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(w));
  }
  if (fold_bfx_value(ctx, i, 0, &result))
    REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(result, irop_get_btype(dest)));
  {
    const int32_t f = (int32_t)imm(src2);
    const int width = (f >> 5) & 0x1F;
    IROperand w;
    const int lsb = f & 0x1F, bits = width ? width : 8;
    int shl = 0;
    if (!tcc_ir_barrel_shift_at(ir, q) && !irop_is_64bit(dest) && !irop_is_64bit(src1) && lsb + bits <= 32 &&
        fold_demanded_source(ctx, src1, ((1u << bits) - 1u) << lsb, i, &w, &shl)) {
      opt_dsl_drop_use(ctx, &src1, i);
      opt_dsl_add_use(ctx, &w, i);
      REWRITE(set_src1(w), set_src2_imm(f - shl, irop_get_btype(src2)));
    }
  }
  return 0;
}

OPT_GEN_SSA(fold_load_nonlval_imm, TCCIR_OP_LOAD) {
  int32_t v = 0;
  MATCH();
  BIND(dest);
  BIND(src1);
  GUARD(
    when(is_value_dest(dest) && !irop_is_64bit(dest) && !src1.is_lval);
    and_not(tcc_ir_barrel_shift_at(ir, q));
    and(fold_read_imm32(ir, src1, &v)));
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(v, irop_get_btype(dest)));
}

OPT_GEN_SSA(fold_sbfx, TCCIR_OP_SBFX) {
  int32_t result = 0;
  MATCH();
  BIND(dest);
  GUARD(when(fold_bfx_value(ctx, i, 1, &result)));
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(result, irop_get_btype(dest)));
}

/* clz/rbit/rev/rev16 of a compile-time constant.  tccgen lowers the matching
 * builtins to real opcodes rather than helper calls, so the fold that
 * bitop_const_fold performs on __clzsi2/__ctzsi2/__bswapsi2 calls has to exist
 * here too or a constant argument stays a runtime instruction. */
OPT_GEN_SSA(fold_bitop1, -1) {
  int32_t v = 0;
  MATCH();
  BIND(dest);
  BIND(src1);
  GUARD(when(fold_read_imm32(ir, src1, &v)));
  uint32_t x = (uint32_t)v;
  int32_t result;
  switch (q->op) {
  case TCCIR_OP_CLZ:
    /* Matches the hardware: clz(0) == 32. */
    result = x ? (int32_t)__builtin_clz(x) : 32;
    break;
  case TCCIR_OP_RBIT: {
    uint32_t r = 0;
    for (int b = 0; b < 32; b++)
      r |= ((x >> b) & 1u) << (31 - b);
    result = (int32_t)r;
    break;
  }
  case TCCIR_OP_REV:
    result = (int32_t)__builtin_bswap32(x);
    break;
  case TCCIR_OP_REV16:
    result = (int32_t)(((x & 0x00FF00FFu) << 8) | ((x >> 8) & 0x00FF00FFu));
    break;
  default:
    return 0;
  }
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_imm(result, irop_get_btype(dest)));
}

/* rev64 of a 64-bit constant: the constant swapped (the frontend folds a
 * literal operand; this is the one cprop turns into a constant). */
OPT_GEN_SSA(fold_rev64, TCCIR_OP_REV64) {
  MATCH();
  BIND(dest);
  BIND(src1);
  GUARD(when(!src1.is_lval && (src1.tag == IROP_TAG_I64 || src1.tag == IROP_TAG_IMM32)));
  const uint64_t v = src1.tag == IROP_TAG_I64
                         ? (uint64_t)irop_get_imm64_ex(ir, src1)
                         : (src1.is_unsigned ? (uint64_t)(uint32_t)src1.u.imm32
                                             : (uint64_t)(int64_t)src1.u.imm32);
  const uint64_t r = __builtin_bswap64(v);
  IROperand c = irop_make_i64(-1, tcc_ir_pool_add_i64(ir, (int64_t)r), irop_get_btype(dest));
  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1_ref(c));
}

/* ---- A 64-bit value taken apart and put back together ----------------------
 *
 * A 64-bit value the frontend or SRA keeps as two words is joined by PACK64
 * (dest_lo = src1, dest_hi = src2) and taken apart by an ASSIGN to a word --
 * which keeps the low word, like the backend's copy -- and by `SHR #32`.  The
 * Zig C backend's zig_u128 is a struct of two uint64_t, so every one of its
 * helpers repacks, and SRA splits each such doubleword into word VARs
 * (source/opt/flat/memory/sra.c): the chains below are all that is left once
 * SSA has renamed them, and they cancel. */

/* The single dominating def of `op` at instruction `at` if it is `op_want`. */
static IRQuadCompact *fold_def_if(IRSSAOptCtx *ctx, IROperand op, int at, int op_want)
{
  IRQuadCompact *dq = fold_single_dom_def(ctx, op, at);
  if (!dq || dq->op != op_want || tcc_ir_barrel_shift_at(ctx->ir, dq))
    return NULL;
  return dq;
}

static int fold_def_index(IRSSAOptCtx *ctx, IRQuadCompact *dq)
{
  return (int)(dq - ctx->ir->compact_instructions);
}

/* A PARAM no instruction writes and whose address is never taken holds its
 * entry value everywhere: `(int64_t)param` packs the parameter itself. */
static int fold_param_unwritten(IRSSAOptCtx *ctx, IROperand w)
{
  int32_t vr = irop_get_vreg(w);
  if (w.tag != IROP_TAG_VREG || vr < 0 ||
      TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_PARAM ||
      !ssa_opt_vreg_is_stable(ctx, vr))
    return 0;
  /* A nested function can write a captured parameter through the static chain
   * with no direct def or LEA in the parent. */
  TCCIRState *ir = ctx->ir;
  for (int k = 0; k < ir->next_instruction_index; k++) {
    int op = ir->compact_instructions[k].op;
    if (op == TCCIR_OP_SET_CHAIN || op == TCCIR_OP_INIT_CHAIN_SLOT)
      return 0;
  }
  return 1;
}

/* A word operand that means the same thing wherever the PACK64 it came from
 * is visible: a single-def TEMP, an unwritten PARAM or an inline constant. */
static int fold_word_stable(IRSSAOptCtx *ctx, IROperand w)
{
  if (w.is_lval || irop_is_local(w) || irop_is_llocal(w) || irop_is_sym(w) || irop_is_64bit(w))
    return 0;
  return w.tag == IROP_TAG_IMM32 || fold_single_def_temp(ctx, w) || fold_param_unwritten(ctx, w);
}

/* `x SHR #32` of a 64-bit x: the immediate test the rules below share. */
static int fold_is_hi_shift(TCCIRState *ir, IRQuadCompact *q)
{
  if (q->op != TCCIR_OP_SHR)
    return 0;
  IROperand d = tcc_ir_op_get_dest(ir, q), c = tcc_ir_op_get_src2(ir, q);
  return irop_get_btype(d) == IROP_BTYPE_INT64 && is_imm32(c) && !c.is_lval && c.u.imm32 == 32;
}

/* Replace src1 of instruction i by `w`, keeping the use lists right. */
static void fold_retarget_src1(IRSSAOptCtx *ctx, int i, IROperand old, IROperand w)
{
  opt_dsl_drop_use(ctx, &old, i);
  tcc_ir_set_src1(ctx->ir, i, w);
  opt_dsl_add_use(ctx, &w, i);
}

/* `d <- (PACK64 a b) [ASSIGN]` into a word is `d <- a`. */
static int fold_assign_lo_word(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  IROperand src = tcc_ir_op_get_src1(ir, q);
  if (!is_value_dest(dest) || irop_get_btype(dest) != IROP_BTYPE_INT32 || src.is_lval ||
      irop_get_btype(src) != IROP_BTYPE_INT64)
    return 0;
  IRQuadCompact *pq = fold_def_if(ctx, src, i, TCCIR_OP_PACK64);
  if (!pq)
    return 0;
  IROperand lo = tcc_ir_op_get_src1(ir, pq);
  if (!fold_word_stable(ctx, lo))
    return 0;
  fold_retarget_src1(ctx, i, src, lo);
  return 1;
}

/* `(PACK64 a b) SHR #32` is `PACK64 b #0`. */
static int fold_shr_pack64(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (!fold_is_hi_shift(ir, q))
    return 0;
  IROperand src = tcc_ir_op_get_src1(ir, q);
  if (src.is_lval)
    return 0;
  IRQuadCompact *pq = fold_def_if(ctx, src, i, TCCIR_OP_PACK64);
  if (!pq)
    return 0;
  IROperand hi = tcc_ir_op_get_src2(ir, pq);
  if (!fold_word_stable(ctx, hi))
    return 0;
  q->op = TCCIR_OP_PACK64;
  fold_retarget_src1(ctx, i, src, hi);
  tcc_ir_set_src2(ir, i, irop_make_imm32(-1, 0, IROP_BTYPE_INT32));
  return 1;
}

/* `PACK64 (x [ASSIGN] to a word) ((x SHR #32) [ASSIGN] to a word)` is x, and
 * a PACK64 of two constants -- which cprop can leave behind after ssa:sccp has
 * run -- is their doubleword. */
static int fold_pack64_of_halves(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  IROperand a = tcc_ir_op_get_src1(ir, q), b = tcc_ir_op_get_src2(ir, q);
  if (!is_value_dest(dest) || irop_get_btype(dest) != IROP_BTYPE_INT64 || a.is_lval || b.is_lval)
    return 0;
  int32_t ca, cb;
  if (fold_read_imm32(ir, a, &ca) && fold_read_imm32(ir, b, &cb))
  {
    int64_t v = (int64_t)(((uint64_t)(uint32_t)cb << 32) | (uint32_t)ca);
    IROperand imm = v == (int64_t)(int32_t)v ? irop_make_imm32(-1, (int32_t)v, IROP_BTYPE_INT64)
                                             : irop_make_i64(-1, tcc_ir_pool_add_i64(ir, v), IROP_BTYPE_INT64);
    imm.is_unsigned = dest.is_unsigned;
    q->op = TCCIR_OP_ASSIGN;
    tcc_ir_set_src1(ir, i, imm);
    tcc_ir_set_src2(ir, i, IROP_NONE);
    return 1;
  }
  IRQuadCompact *da = fold_def_if(ctx, a, i, TCCIR_OP_ASSIGN);
  IRQuadCompact *db = fold_def_if(ctx, b, i, TCCIR_OP_ASSIGN);
  if (!da || !db || irop_get_btype(tcc_ir_op_get_dest(ir, da)) != IROP_BTYPE_INT32 ||
      irop_get_btype(tcc_ir_op_get_dest(ir, db)) != IROP_BTYPE_INT32)
    return 0;
  IROperand x = tcc_ir_op_get_src1(ir, da), y = tcc_ir_op_get_src1(ir, db);
  if (x.is_lval || y.is_lval || irop_get_btype(x) != IROP_BTYPE_INT64 || !fold_single_def_temp(ctx, x))
    return 0;
  IRQuadCompact *sq = fold_def_if(ctx, y, fold_def_index(ctx, db), TCCIR_OP_SHR);
  if (!sq || !fold_is_hi_shift(ir, sq))
    return 0;
  IROperand sx = tcc_ir_op_get_src1(ir, sq);
  if (sx.is_lval || irop_get_vreg(sx) != irop_get_vreg(x))
    return 0;
  opt_dsl_drop_use(ctx, &b, i);
  q->op = TCCIR_OP_ASSIGN;
  fold_retarget_src1(ctx, i, a, x);
  return 1;
}

/* ---- 64-bit known bits ------------------------------------------------------
 * `((uint64_t)k ^ C) >> 32` is C.hi: the widening's high word is zero, so the
 * XOR's is C's.  Wyhash's mum reads that word as the high multiplicand of a
 * 64x64 product; folded, its partial products by the constant multiplier are
 * constants too (fold_const_eval) and two of the four UMULL/UMAALs go.
 *
 * A demand-driven walk over single dominating defs, as fold_maybe_set_bits is
 * for words: per bit, known zero (kz) or known one (ko). */
typedef struct
{
  uint64_t kz, ko;
} FoldKB64;

#define FOLD_KB64_NONE ((FoldKB64){0, 0})

/* A word operand of a 64-bit op, its bits under `width_mask` (`zext`: a ZEXT
 * from that width, whose high bits are zero by definition).  A register word
 * is zero-extended by the emitter (zero_half64's zh_mask); that is claimed
 * only when a sign extension would agree -- unsigned or a clear bit 31 -- so
 * no pass reading it either way can disagree.  An immediate word with bit 31
 * set is left unknown above it: a 64-bit ALU op sign-extends it
 * (irop_get_imm64_ex, unsigned or not), a widening ASSIGN zero-fills. */
static FoldKB64 fold_kb64_word(IRSSAOptCtx *ctx, IROperand op, int at, uint32_t width_mask, int zext, int depth,
                               int *budget)
{
  if (op.is_lval)
    return FOLD_KB64_NONE;
  int32_t v;
  if (fold_read_imm32(ctx->ir, op, &v))
  {
    uint32_t w = (uint32_t)v & width_mask;
    FoldKB64 r = {(uint64_t)(uint32_t)~w, w};
    if (zext || !(w & 0x80000000u))
      r.kz |= 0xFFFFFFFF00000000ull;
    return r;
  }
  if (op.tag != IROP_TAG_VREG)
    return FOLD_KB64_NONE;
  uint32_t m = fold_maybe_set_bits(ctx, op, at, depth, budget) & width_mask;
  FoldKB64 r = {(uint64_t)(uint32_t)~m, 0};
  if (zext || !(m & 0x80000000u) || op.is_unsigned)
    r.kz |= 0xFFFFFFFF00000000ull;
  return r;
}

static FoldKB64 fold_kb64(IRSSAOptCtx *ctx, IROperand op, int at, int depth, int *budget);

/* The known bits of `q`'s 64-bit result, from its operands at `at`. */
static FoldKB64 fold_kb64_result(IRSSAOptCtx *ctx, IRQuadCompact *q, int at, int depth, int *budget)
{
  TCCIRState *ir = ctx->ir;
  IROperand s1 = irop_config[q->op].has_src1 ? tcc_ir_op_get_src1(ir, q) : IROP_NONE;
  IROperand s2 = irop_config[q->op].has_src2 ? tcc_ir_op_get_src2(ir, q) : IROP_NONE;
  switch (q->op)
  {
  case TCCIR_OP_ASSIGN:
    return fold_kb64(ctx, s1, at, depth, budget);
  case TCCIR_OP_ZEXT:
  {
    /* Zero-extends from the source width, whatever its signedness. */
    if (s1.is_lval)
      return FOLD_KB64_NONE;
    if (irop_is_64bit(s1))
      return fold_kb64(ctx, s1, at, depth, budget);
    int bt = irop_get_btype(s1);
    uint32_t wm = bt == IROP_BTYPE_INT8 ? 0xFFu : bt == IROP_BTYPE_INT16 ? 0xFFFFu : 0xFFFFFFFFu;
    return fold_kb64_word(ctx, s1, at, wm, 1, depth, budget);
  }
  case TCCIR_OP_PACK64:
  {
    FoldKB64 lo = fold_kb64_word(ctx, s1, at, 0xFFFFFFFFu, 1, depth, budget);
    FoldKB64 hi = fold_kb64_word(ctx, s2, at, 0xFFFFFFFFu, 1, depth, budget);
    return (FoldKB64){(lo.kz & 0xFFFFFFFFu) | (hi.kz << 32), (lo.ko & 0xFFFFFFFFu) | (hi.ko << 32)};
  }
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  {
    FoldKB64 a = fold_kb64(ctx, s1, at, depth, budget);
    FoldKB64 b = fold_kb64(ctx, s2, at, depth, budget);
    if (q->op == TCCIR_OP_AND)
      return (FoldKB64){a.kz | b.kz, a.ko & b.ko};
    if (q->op == TCCIR_OP_OR)
      return (FoldKB64){a.kz & b.kz, a.ko | b.ko};
    return (FoldKB64){(a.kz & b.kz) | (a.ko & b.ko), (a.kz & b.ko) | (a.ko & b.kz)};
  }
  case TCCIR_OP_SHL:
  case TCCIR_OP_SHR:
  case TCCIR_OP_SAR:
  {
    int32_t k;
    if (!fold_read_imm32(ir, s2, &k) || k < 0 || k >= 64)
      return FOLD_KB64_NONE;
    FoldKB64 a = fold_kb64(ctx, s1, at, depth, budget);
    if (q->op == TCCIR_OP_SHL)
      return (FoldKB64){(a.kz << k) | ((1ull << k) - 1), a.ko << k};
    if (q->op == TCCIR_OP_SHR)
      return (FoldKB64){(a.kz >> k) | ~(~0ull >> k), a.ko >> k};
    /* The fill is the sign bit, known exactly when the sign is. */
    return (FoldKB64){(uint64_t)((int64_t)a.kz >> k), (uint64_t)((int64_t)a.ko >> k)};
  }
  default:
    return FOLD_KB64_NONE;
  }
}

/* Known bits of `op` read as a 64-bit operand at instruction `at`. */
static FoldKB64 fold_kb64(IRSSAOptCtx *ctx, IROperand op, int at, int depth, int *budget)
{
  TCCIRState *ir = ctx->ir;
  if (op.is_lval || irop_is_sym(op))
    return FOLD_KB64_NONE;
  if (!irop_is_64bit(op))
    return fold_kb64_word(ctx, op, at, 0xFFFFFFFFu, 0, depth, budget);
  if (irop_is_immediate(op))
  {
    if (irop_get_btype(op) != IROP_BTYPE_INT64)
      return FOLD_KB64_NONE;
    uint64_t v = (uint64_t)irop_get_imm64_ex(ir, op);
    return (FoldKB64){~v, v};
  }
  if (depth <= 0 || --*budget <= 0)
    return FOLD_KB64_NONE;
  IRQuadCompact *dq = fold_single_dom_def(ctx, op, at);
  if (!dq || tcc_ir_barrel_shift_at(ir, dq))
    return FOLD_KB64_NONE;
  IROperand dd = tcc_ir_op_get_dest(ir, dq);
  if (dd.is_lval || irop_get_btype(dd) != IROP_BTYPE_INT64)
    return FOLD_KB64_NONE;
  return fold_kb64_result(ctx, dq, fold_def_index(ctx, dq), depth - 1, budget);
}

/* A 64-bit AND/OR/XOR/shift whose every result bit is known is that constant. */
static int fold_known_bits64(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  if (irop_get_btype(dest) != IROP_BTYPE_INT64)
    return 0;
  switch (q->op)
  {
  case TCCIR_OP_AND: case TCCIR_OP_OR: case TCCIR_OP_XOR:
  case TCCIR_OP_SHL: case TCCIR_OP_SHR: case TCCIR_OP_SAR:
    break;
  default:
    return 0;
  }
  IROperand s1 = tcc_ir_op_get_src1(ir, q), s2 = tcc_ir_op_get_src2(ir, q);
  if (s1.is_lval || s2.is_lval)
    return 0;
  int budget = 48;
  FoldKB64 r = fold_kb64_result(ctx, q, i, 8, &budget);
  if ((r.kz | r.ko) != ~0ull)
    return 0;
  int64_t v = (int64_t)r.ko;
  IROperand imm = v == (int64_t)(int32_t)v ? irop_make_imm32(-1, (int32_t)v, IROP_BTYPE_INT64)
                                           : irop_make_i64(-1, tcc_ir_pool_add_i64(ir, v), IROP_BTYPE_INT64);
  imm.is_unsigned = dest.is_unsigned;
  opt_dsl_drop_use(ctx, &s1, i);
  opt_dsl_drop_use(ctx, &s2, i);
  q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1(ir, i, imm);
  tcc_ir_set_src2(ir, i, IROP_NONE);
  return 1;
}

/* Direct switch dispatch over binary fold rules — preserves fold_binary_rules
 * precedence while skipping rules whose opcode cannot match `q->op` and
 * avoiding indirect function calls. */
static int fold_binary_by_op(IRSSAOptCtx *ctx, const IRQuadCompact *q, int i)
{
  switch (q->op)
  {
  case TCCIR_OP_ADD:
    return opt_dsl_dispatch_fold_symref_addend(ctx, i) ||
           opt_dsl_dispatch_fold_const_eval(ctx, i) ||
           opt_dsl_dispatch_fold_identity(ctx, i);
  case TCCIR_OP_SUB:
    return opt_dsl_dispatch_fold_symref_addend(ctx, i) ||
           opt_dsl_dispatch_fold_const_eval(ctx, i) ||
           opt_dsl_dispatch_fold_x_op_x(ctx, i) ||
           opt_dsl_dispatch_fold_double_neg(ctx, i) ||
           opt_dsl_dispatch_fold_identity(ctx, i);
  case TCCIR_OP_DIV:
  case TCCIR_OP_UDIV:
  case TCCIR_OP_IMOD:
  case TCCIR_OP_UMOD:
    return opt_dsl_dispatch_fold_div_zero_trap(ctx, i) ||
           opt_dsl_dispatch_fold_const_eval(ctx, i) ||
           opt_dsl_dispatch_fold_x_op_x(ctx, i) ||
           opt_dsl_dispatch_fold_divmod_self_symref(ctx, i) ||
           opt_dsl_dispatch_fold_identity(ctx, i);
  case TCCIR_OP_AND:
    return opt_dsl_dispatch_fold_const_eval(ctx, i) ||
           opt_dsl_dispatch_fold_x_op_x(ctx, i) ||
           opt_dsl_dispatch_fold_bitcomp(ctx, i) ||
           opt_dsl_dispatch_fold_absorb(ctx, i) ||
           opt_dsl_dispatch_fold_identity(ctx, i) ||
           fold_known_bits64(ctx, i);
  case TCCIR_OP_OR:
    return opt_dsl_dispatch_fold_const_eval(ctx, i) ||
           opt_dsl_dispatch_fold_x_op_x(ctx, i) ||
           opt_dsl_dispatch_fold_bitcomp(ctx, i) ||
           opt_dsl_dispatch_fold_absorb(ctx, i) ||
           opt_dsl_dispatch_fold_identity(ctx, i) ||
           fold_known_bits64(ctx, i);
  case TCCIR_OP_XOR:
    return opt_dsl_dispatch_fold_const_eval(ctx, i) ||
           opt_dsl_dispatch_fold_x_op_x(ctx, i) ||
           opt_dsl_dispatch_fold_xor_cancel(ctx, i) ||
           opt_dsl_dispatch_fold_identity(ctx, i) ||
           fold_known_bits64(ctx, i);
  case TCCIR_OP_SHL:
  case TCCIR_OP_SAR:
    return opt_dsl_dispatch_fold_const_eval(ctx, i) ||
           opt_dsl_dispatch_fold_shift_chain(ctx, i) ||
           opt_dsl_dispatch_fold_identity(ctx, i) ||
           fold_known_bits64(ctx, i);
  case TCCIR_OP_SHR:
    return opt_dsl_dispatch_fold_const_eval(ctx, i) ||
           opt_dsl_dispatch_fold_shift_chain(ctx, i) ||
           opt_dsl_dispatch_fold_shl_shr_mask64(ctx, i) ||
           opt_dsl_dispatch_fold_identity(ctx, i) ||
           fold_shr_pack64(ctx, i) ||
           fold_known_bits64(ctx, i);
  default:
    return opt_dsl_dispatch_fold_const_eval(ctx, i) ||
           opt_dsl_dispatch_fold_identity(ctx, i);
  }
}

/* A barrel-annotated op folds only all-constant (or nothing at all). */
static int fold_binary(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (!is_value_dest(tcc_ir_op_get_dest(ir, q)))
    return 0;
  if (tcc_ir_barrel_shift_at(ir, q))
  {
    /* the shift gone (src2 was constant): on to the plain rules */
    int c = opt_dsl_dispatch_fold_barrel(ctx, i);
    if (!c || tcc_ir_barrel_shift_at(ir, q) || q->op == TCCIR_OP_ASSIGN)
      return c;
    return c + fold_binary_by_op(ctx, q, i);
  }
  fold_materialize_consts(ctx, i);
  return fold_binary_by_op(ctx, q, i);
}

int ssa_opt_fold(IRSSAOptCtx *ctx)
{
  OPT_SSA_SWITCH_WALK(ctx, i, op,
    case TCCIR_OP_BFI:    _comb_changes += opt_dsl_dispatch_fold_bfi(ctx, i); break;
    case TCCIR_OP_UBFX:   _comb_changes += opt_dsl_dispatch_fold_ubfx(ctx, i); break;
    case TCCIR_OP_SBFX:   _comb_changes += opt_dsl_dispatch_fold_sbfx(ctx, i); break;
    case TCCIR_OP_SELECT: {
      int c = opt_dsl_dispatch_fold_select_equal(ctx, i);
      _comb_changes += c ? c : opt_dsl_dispatch_fold_select_equal_vreg(ctx, i);
      break;
    }
    case TCCIR_OP_LOAD:   _comb_changes += opt_dsl_dispatch_fold_load_nonlval_imm(ctx, i); break;
    case TCCIR_OP_ASSIGN: _comb_changes += fold_assign_lo_word(ctx, i); break;
    case TCCIR_OP_PACK64: _comb_changes += fold_pack64_of_halves(ctx, i); break;
    case TCCIR_OP_AND: {
      int c = fold_binary(ctx, i);
      if (!c)
        c = opt_dsl_dispatch_fold_and_masked(ctx, i);
      _comb_changes += c ? c : fold_single_bit_test(ctx, i);
      break;
    }
    case TCCIR_OP_OR: {
      int c = fold_binary(ctx, i);
      _comb_changes += c ? c : opt_dsl_dispatch_fold_or_zero_arm(ctx, i);
      break;
    }
    case TCCIR_OP_ADD: case TCCIR_OP_SUB:
    case TCCIR_OP_MUL: case TCCIR_OP_UMULL: case TCCIR_OP_SMULL:
    case TCCIR_OP_DIV: case TCCIR_OP_UDIV: case TCCIR_OP_IMOD: case TCCIR_OP_UMOD:
    case TCCIR_OP_XOR:
    case TCCIR_OP_SHL: case TCCIR_OP_SAR: case TCCIR_OP_ROR:
      _comb_changes += fold_binary(ctx, i);
      break;
    case TCCIR_OP_SHR: {
      int c = fold_binary(ctx, i);
      _comb_changes += c ? c : fold_shl_shr_field(ctx, i);
      break;
    }
    case TCCIR_OP_CLZ: case TCCIR_OP_RBIT: case TCCIR_OP_REV: case TCCIR_OP_REV16:
      _comb_changes += opt_dsl_dispatch_fold_bitop1(ctx, i);
      break;
    case TCCIR_OP_REV64:
      _comb_changes += opt_dsl_dispatch_fold_rev64(ctx, i);
      break;
  );
}
