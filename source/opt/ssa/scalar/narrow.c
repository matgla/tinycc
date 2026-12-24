/*
 *  TCC SSA opt - narrowing / extension folding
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
#include "opt/ssa/narrow.h"
#include "opt/ssa/ssa_opt_helpers.h"
#include "opt_utils.h"
#include "opt_xform.h"
#include "opt_loop_utils.h"
#include "opt_inst_combine.h"
#include <string.h>

static IROperand narrow_copy_src(IROperand dest, int32_t vr)
{
  IROperand s = dest;
  irop_set_word(s, vr);
  s.tag = IROP_TAG_VREG;
  s.is_lval = 0;
  s.u.imm32 = 0;
  return s;
}

/* (x SHL #n) SHR #n  ->  x AND #((1 << (32-n)) - 1)   [SHL #24/SHR #24 -> AND #0xFF].
 * The mask is 32-bit-only: at INT64 (x << 24) >> 24 masks 40 bits, not 8. */
/* A source operand that holds the same value at a later instruction where a
 * rewritten op re-reads it: a plain immediate or a single-def TEMP vreg. */
static int narrow_src_stable(IRSSAOptCtx *ctx, IROperand op)
{
  if (is_imm32(op) && !op.is_lval)
    return 1;
  if (op.tag == IROP_TAG_VREG && !op.is_lval) {
    int32_t vr = irop_get_vreg(op);
    if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP) {
      IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
      return vi && vi->def_count == 1 && vi->def_phi_block < 0 &&
             !tcc_ir_vreg_flag_addrtaken_get(ctx->ir, vr);
    }
  }
  return 0;
}

static int narrow_src_unchanged(IRSSAOptCtx *ctx, IROperand op, int from, int to)
{
  if (from < 0 || to < 0 || from >= to)
    return 0;
  TCCIRState *ir = ctx->ir;
  if (op.is_lval || op.tag != IROP_TAG_VREG)
    return 0;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0)
    return 0;
  int addr = tcc_ir_vreg_flag_addrtaken_get(ir, vr);
  for (int k = from + 1; k < to; k++) {
    IRQuadCompact *kq = &ir->compact_instructions[k];
    if (kq->op == TCCIR_OP_NOP)
      continue;
    if (kq->is_jump_target || kq->op == TCCIR_OP_JUMP || kq->op == TCCIR_OP_JUMPIF ||
        kq->op == TCCIR_OP_IJUMP || kq->op == TCCIR_OP_SWITCH_TABLE)
      return 0;
    if (addr && (kq->op == TCCIR_OP_FUNCCALLVAL || kq->op == TCCIR_OP_FUNCCALLVOID ||
                 kq->op == TCCIR_OP_INLINE_ASM || kq->op == TCCIR_OP_STORE ||
                 kq->op == TCCIR_OP_STORE_INDEXED || kq->op == TCCIR_OP_STORE_POSTINC))
      return 0;
    if (irop_config[kq->op].has_dest && tcc_ir_op_dest_vreg(ir, kq) == vr)
      return 0;
  }
  return 1;
}

OPT_GEN_SSA(narrow_shr, TCCIR_OP_SHR) {
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = TCCIR_OP_SHL);
  PBIND(dest);
  PBIND(src1);
  PBIND(src2);
  GUARD(
    when(is_imm32(src2) && is_imm32(psrc2));
    and(imm(src2) > 0 && imm(src2) < 32);
    and(imm(psrc2) == imm(src2));
    and_not(is_i64f64(psrc1) || is_i64f64(pdest) || is_i64f64(dest) || is_i64f64(src1));
    and_not(psrc1.is_lval || irop_is_local(psrc1) || irop_is_llocal(psrc1)));

  uint32_t mask = (1u << (32 - imm(src2))) - 1;
  RETIRE_PAIR(psrc1, 0);
  REWRITE(set_op(TCCIR_OP_AND), set_src1_ref(psrc1), set_src2(irop_make_imm32(0, (int32_t)mask, dest.btype)));
}

/* (x AND #a) AND #b -> x  when b keeps every a-bit;  (x SHR #n) AND #m -> x when
 * m covers all live bits, else (x SHR #n) AND #((1<<w)-1) -> UBFX(x,#n,#w). */
OPT_GEN_SSA(narrow_and, TCCIR_OP_AND) {
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = -1);
  PBIND(dest);
  PBIND(src1);
  PBIND(src2);
  GUARD(when(is_imm32(src2)));

  uint32_t outer = (uint32_t)imm(src2);
  int32_t src1_vr = vreg(src1);

  /* Compose an AND-mask with a masking predecessor, where a `UBFX(v, 0, w)`
   * counts as `AND(v, (1<<w)-1)` (lsb 0 only):
   *   AND(AND(v, m1),      m2) -> AND(v, m1 & m2)
   *   AND(UBFX(v, 0, w),   m2) -> AND(v, ((1<<w)-1) & m2)
   * When the outer mask already covers the inner one (m1 ⊆ m2), the outer AND
   * is a no-op and folds to a copy of the inner result.  Otherwise, when the
   * inner def is single-use, drop it and mask v directly — this is the
   * backward-redundant "truncate to storage width, then mask to field width"
   * that bitfield reads emit (a `UBFX #0,#16` feeding `& 0x7ff`), which no
   * forward known-bits pass can see. */
  if (pop == TCCIR_OP_AND || pop == TCCIR_OP_UBFX) {
    if (!is_imm32(psrc2))
      return 0;
    /* 32-bit masks only: a 32-bit AND over a 64-bit value clears its high half. */
    if (irop_is_64bit(dest) || irop_is_64bit(src1) ||
        irop_is_64bit(pdest) || irop_is_64bit(psrc1))
      return 0;
    uint32_t inner;
    if (pop == TCCIR_OP_AND) {
      inner = (uint32_t)imm(psrc2);
    } else {
      int32_t param = (int32_t)imm(psrc2);
      int lsb = param & 31, width = (param >> 5) & 63;
      if (lsb != 0 || width <= 0 || width >= 32)
        return 0;
      inner = (1u << width) - 1;
    }
    /* outer covers inner: the outer AND changes nothing */
    if ((inner & outer) == inner)
      REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1(narrow_copy_src(dest, src1_vr)));
    /* inner dies: compose the two masks and read v directly.  A contiguous
     * low-bits result becomes a UBFX (the canonical form this pass emits for
     * the SHR case, and the shape the bitfield store→load forward matches);
     * anything else stays a plain AND. */
    if (pvi->use_count == 1 && narrow_src_stable(ctx, psrc1)) {
      uint32_t m = inner & outer;
      int w = (m != 0 && (m & (m + 1)) == 0) ? __builtin_popcount(m) : 0;
      RETIRE_PAIR(psrc1, 1);
      if (w >= 1 && w < 32)
        REWRITE(set_op(TCCIR_OP_UBFX), set_src1_ref(psrc1), set_src2(irop_make_imm32(-1, 0 | (w << 5), IROP_BTYPE_INT32)));
      REWRITE(set_op(TCCIR_OP_AND), set_src1_ref(psrc1), set_src2(irop_make_imm32(-1, (int32_t)m, dest.btype)));
    }
    return 0;
  }

  if (pop == TCCIR_OP_SHR) {
    if (!is_imm32(psrc2))
      return 0;
    /* 32-bit shifts only, for the same reason narrow_shr states above: `max_bits`
     * below counts the bits a shift can leave live, and at INT64 a `>> 28`
     * leaves 36 of them, not 4.  Without this the mask was dropped outright --
     * `(u64 >> 28) & 0xFF` returned the whole 36-bit shift result.  The 64-bit
     * form with a count of 32 or more is a high-word field and belongs to
     * source/opt/flat/fusion/shift64_extract_ubfx.c. */
    if (irop_is_64bit(pdest) || irop_is_64bit(psrc1) || irop_is_64bit(dest) || irop_is_64bit(src1))
      return 0;
    int32_t shift = (int32_t)imm(psrc2);
    if (shift <= 0 || shift >= 32)
      return 0;

    uint32_t max_bits = (1u << (32 - shift)) - 1;
    if ((outer & max_bits) == max_bits)
      REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1(narrow_copy_src(dest, src1_vr)));

    int width = (outer != 0 && (outer & (outer + 1)) == 0)
                    ? __builtin_popcount(outer)
                    : 0;
    if (width >= 1 && width < 32 && shift + width <= 32 && pvi->use_count == 1 &&
        narrow_src_stable(ctx, psrc1)) {
      RETIRE_PAIR(psrc1, 1);
      REWRITE(set_op(TCCIR_OP_UBFX), set_src1_ref(psrc1), set_src2(irop_make_imm32(-1, shift | (width << 5), IROP_BTYPE_INT32)));
    }
  }

  return 0;
}

/* UBFX(x, #0, #w) of an x that already fits in w bits is a copy: a narrower
 * or equal UBFX, an AND with a mask below 1<<w, an unsigned byte or halfword
 * load, a 0/1 truth value, or the result of a call returning an unsigned
 * narrow type.  The C backend's casts extend what a load or a previous cast
 * just extended (`ldrh; ubfx #0,#16; ubfx #0,#16`). */
OPT_GEN_SSA(narrow_ubfx_noop, TCCIR_OP_UBFX) {
  MATCH();
  BIND(dest);
  BIND(src1);
  BIND(src2);
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = -1);
  PBIND(dest);
  PBIND(src1);
  PBIND(src2);
  GUARD(when(is_imm32(src2)));

  int32_t param = (int32_t)imm(src2);
  int lsb = param & 31, width = (param >> 5) & 63;
  GUARD(
    when(!(param & UBFX_HI_HALF));
    and(lsb == 0 && width > 0 && width < 32);
    and_not(irop_is_64bit(dest) || irop_is_64bit(src1) || irop_is_64bit(pdest)));

  int fits = 0;
  if (pop == TCCIR_OP_UBFX && is_imm32(psrc2)) {
    int32_t pparam = (int32_t)imm(psrc2);
    int pwidth = (pparam >> 5) & 63;
    fits = !(pparam & UBFX_HI_HALF) && pwidth > 0 && pwidth <= width;
  } else if (pop == TCCIR_OP_AND && is_imm32(psrc2) && !irop_is_64bit(psrc1)) {
    fits = (uint32_t)imm(psrc2) < (1u << width);
  } else if ((pop == TCCIR_OP_LOAD || pop == TCCIR_OP_ASSIGN) && psrc1.is_lval && !irop_is_llocal(psrc1) &&
             psrc1.is_unsigned) {
    int bt = irop_get_btype(psrc1);
    fits = (bt == IROP_BTYPE_INT8 && width >= 8) || (bt == IROP_BTYPE_INT16 && width >= 16);
  } else if (pop == TCCIR_OP_SETIF || pop == TCCIR_OP_BOOL_OR || pop == TCCIR_OP_BOOL_AND) {
    fits = 1;
  } else if (pop == TCCIR_OP_FUNCCALLVAL && irop_get_tag(psrc1) == IROP_TAG_SYMREF) {
    /* The AAPCS has the callee extend a narrow result to a word -- tcc's
     * return path does, and gcc and LLVM callers rely on it -- so a direct
     * call declared to return bool or an unsigned byte or halfword already
     * fits.  (A narrow local that receives the result re-extends it on every
     * read otherwise.) */
    Sym *fs = irop_get_sym_ex(ir, psrc1);
    if (fs && (fs->type.t & VT_BTYPE) == VT_FUNC && fs->type.ref) {
      int rt = fs->type.ref->type.t, rbt = rt & VT_BTYPE;
      int rw = rbt == VT_BOOL ? 1 : rbt == VT_BYTE ? 8 : rbt == VT_SHORT ? 16 : 0;
      /* a _Complex/vector of narrow elements is packed, not one narrow value */
      if (rt & (VT_COMPLEX | VT_VECTOR))
        rw = 0;
      fits = rw && (rbt == VT_BOOL || (rt & VT_UNSIGNED)) && rw <= width;
    }
  }
  GUARD(when(fits));

  REWRITE(set_op(TCCIR_OP_ASSIGN), set_src1(narrow_copy_src(dest, vreg(src1))));
}

/* A field extract of a shifted value reads the field straight from the
 * unshifted one when the shift dies:
 *
 *   UBFX(x SHR/SAR #n, #lsb, #w) -> UBFX(x, #(lsb+n), #w)
 *   SBFX(x SHR/SAR #n, #lsb, #w) -> SBFX(x, #(lsb+n), #w)
 *
 * while lsb+n+w <= 32: the field's bits are then bits of x either way, the
 * shift's fill never reaches it.  gsm's `(word)SASR(a * b + 16384, 15)` is
 * `asr #15; sxth`, one `sbfx #15, #16` for gcc. */
static int narrow_bfx_shift(IRSSAOptCtx *ctx, int i, int bfx_op)
{
#ifdef TCC_TARGET_X86_64
  /* x86_64 has no field extract: UBFX(x, #8, #8) lowers to a sign-extending
   * copy, a shift and an AND, and the separate shift + movzbq it replaces
   * measured cheaper (MiBench rijndael +1.3% instructions). */
  (void)bfx_op;
  return 0;
#endif
  MATCH();
  BIND(src1);
  BIND(src2);
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = -1, .single_use = 1);
  PBIND(src1);
  PBIND(src2);
  GUARD(when((pop == TCCIR_OP_SHR || pop == TCCIR_OP_SAR) && is_imm32(src2) && is_imm32(psrc2)));

  int32_t param = (int32_t)imm(src2);
  int lsb = param & 31, width = (param >> 5) & 63, n = (int)imm(psrc2);
  /* UBFX_HI_HALF reads the high word of a 64-bit source, so its lsb is an
   * offset within that word and adding a shift count to it names a different
   * field.  See source/opt/flat/fusion/shift64_extract_ubfx.c. */
  GUARD(
    when(!(param & UBFX_HI_HALF));
    and(width > 0);
    and(n > 0 && n < 32);
    and(lsb + n + width <= 32);
    and_not(irop_is_64bit(psrc1) || irop_is_64bit(src1));
    and(narrow_src_stable(ctx, psrc1)));

  RETIRE_PAIR(psrc1, 1);
  REWRITE(set_op(bfx_op), set_src1_ref(psrc1), set_src2(irop_make_imm32(-1, (lsb + n) | (width << 5), IROP_BTYPE_INT32)));
}

/* Every UBFX rule: the generator table runs one entry per opcode. */
OPT_GEN_SSA(narrow_ubfx, TCCIR_OP_UBFX) {
  int c = opt_dsl_dispatch_narrow_ubfx_noop(ctx, i);
  return c ? c : narrow_bfx_shift(ctx, i, TCCIR_OP_UBFX);
}

OPT_GEN_SSA(narrow_sbfx, TCCIR_OP_SBFX) {
  return narrow_bfx_shift(ctx, i, TCCIR_OP_SBFX);
}

/* T(i32) <- (a UMULL b) truncated, the product read nowhere else -> T <- a MUL b:
 * the low word of a widening multiply is the 32-bit product.  Without it the
 * pair dest pins `umull` to a register pair and the low word moves out of it. */
OPT_GEN_SSA(narrow_mull_lo, TCCIR_OP_ASSIGN) {
  MATCH();
  BIND(dest);
  BIND(src1);
  GUARD(
    when(!dest.is_lval && !src1.is_lval);
    and(irop_get_btype(dest) == IROP_BTYPE_INT32 && irop_get_btype(src1) == IROP_BTYPE_INT64));
  PAIR(.link = IR_PAIR_DEF_OF_SRC1, .op = -1, .single_use = 1);
  PBIND(dest);
  PBIND(src1);
  PBIND(src2);
  GUARD(
    when(pop == TCCIR_OP_UMULL || pop == TCCIR_OP_SMULL);
    and(!pdest.is_lval && !psrc1.is_lval && !psrc2.is_lval);
    and_not(irop_is_64bit(psrc1) || irop_is_64bit(psrc2) || tcc_ir_barrel_shift_at(ir, _opt_dsl_pq)));

  /* The MUL is emitted at the truncation, so it reads its factors there.  A
   * constant or a TEMP (one definition) reads the same as at the product.  A
   * VAR or PARAM factor may be redefined on some path from the product to the
   * truncation -- in between, or later in a loop and back round its edge -- and
   * the MUL would read the new value.  Only when both sit in one block is that
   * path the instructions between them: no definition there, or no rewrite. */
  {
    int32_t v1 = irop_get_vreg(psrc1), v2 = irop_get_vreg(psrc2);
    int v1_var = v1 >= 0 && TCCIR_DECODE_VREG_TYPE(v1) != TCCIR_VREG_TYPE_TEMP;
    int v2_var = v2 >= 0 && TCCIR_DECODE_VREG_TYPE(v2) != TCCIR_VREG_TYPE_TEMP;
    if (v1_var || v2_var)
    {
      IRCFG *cfg = ctx->cfg;
      if (!cfg || !cfg->instr_to_block || cfg->instr_to_block[pidx] != cfg->instr_to_block[i])
        return 0;
      /* An address-taken factor also changes through a store or a call that
       * writes the storage a pointer to it names -- no definition under its
       * name: nothing in between may write memory. */
      if (((v1_var && tcc_ir_vreg_flag_addrtaken_get(ir, v1)) || (v2_var && tcc_ir_vreg_flag_addrtaken_get(ir, v2))) &&
          !ir_xform_range_preserves_memory(ir, pidx, i))
        return 0;
      for (int j = pidx + 1; j < i; j++)
      {
        IRQuadCompact *rq = &ir->compact_instructions[j];
        if (rq->op == TCCIR_OP_NOP || !irop_config[rq->op].has_dest)
          continue;
        IROperand rd = tcc_ir_op_get_dest(ir, rq);
        int32_t dv = irop_get_vreg(rd);
        if (dv >= 0 && ((v1_var && dv == v1) || (v2_var && dv == v2)) && irop_dest_defines_vreg(rd))
          return 0;
      }
    }
  }

  /* an ASSIGN owns no src2 slot: the MUL gets operands of its own */
  int nb = tcc_ir_pool_add(ir, dest);
  tcc_ir_pool_add(ir, psrc1);
  tcc_ir_pool_add(ir, psrc2);
  psrc1.btype = IROP_BTYPE_INT32;
  psrc2.btype = IROP_BTYPE_INT32;
  RETIRE_PAIR(psrc1, 1);
  opt_dsl_add_use(ctx, &psrc2, i);
  q->operand_base = nb;
  REWRITE(set_op(TCCIR_OP_MUL), set_src1_ref(psrc1), set_src2_ref(psrc2));
}

static int narrow_walk(IRSSAOptCtx *ctx)
{
  OPT_SSA_SWITCH_WALK(ctx, i, op,
    case TCCIR_OP_ASSIGN: _comb_changes += opt_dsl_dispatch_narrow_mull_lo(ctx, i); break;
    case TCCIR_OP_SHR:    _comb_changes += opt_dsl_dispatch_narrow_shr(ctx, i); break;
    case TCCIR_OP_AND:    _comb_changes += opt_dsl_dispatch_narrow_and(ctx, i); break;
    case TCCIR_OP_UBFX:   _comb_changes += opt_dsl_dispatch_narrow_ubfx(ctx, i); break;
    case TCCIR_OP_SBFX:   _comb_changes += opt_dsl_dispatch_narrow_sbfx(ctx, i); break;
  );
}

/* ========================================================================
 * Soft-FP double->float demotion fold (SSA analog of the retired flat
 * float_narrow pass): f2d(f) -> floor(double) [-> d2f] narrows to floorf(f).
 * ======================================================================== */

typedef struct
{
  const char *TCC_RODATA_REL double_name;
  const char *TCC_RODATA_REL float_name;
} NarrowFloatEntry;

static const NarrowFloatEntry narrow_float_table[] = {
    {"floor", "floorf"}, {"ceil", "ceilf"},           {"trunc", "truncf"}, {"round", "roundf"},
    {"fabs", "fabsf"},   {"nearbyint", "nearbyintf"}, {"rint", "rintf"},
};
#define NARROW_FLOAT_TABLE_COUNT (sizeof(narrow_float_table) / sizeof(narrow_float_table[0]))

/* Callee name of the FUNCCALLVAL at call_idx, NULL when not a valued call or
 * the callee is not a direct symbol. */
static const char *narrow_callee_name(TCCIRState *ir, int call_idx)
{
  IRQuadCompact *q = &ir->compact_instructions[call_idx];
  if (q->op != TCCIR_OP_FUNCCALLVAL)
    return NULL;
  Sym *callee = irop_get_sym_ex(ir, tcc_ir_op_get_src1(ir, q));
  return ir_opt_helper_table_name(callee);
}

/* Find the FUNCCALLVAL/FUNCCALLVOID owning the FUNCPARAMVAL at param_idx by
 * scanning forward for the first call and matching its call_id (params sit
 * immediately before their call).  Returns -1 when not found/mismatched. */
static int narrow_param_owner_call(TCCIRState *ir, int param_idx)
{
  IRQuadCompact *pq = &ir->compact_instructions[param_idx];
  if (pq->op != TCCIR_OP_FUNCPARAMVAL && pq->op != TCCIR_OP_FUNCPARAMVOID)
    return -1;
  uint32_t encoded = (uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, pq));
  int call_id = TCCIR_DECODE_CALL_ID(encoded);

  for (int i = param_idx + 1; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_FUNCPARAMVOID)
      continue;
    if (q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
      return -1; /* something else between param and its call: bail */
    int id = TCCIR_DECODE_CALL_ID((uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q)));
    return (id == call_id) ? i : -1;
  }
  return -1;
}

/* Single-def TEMP vreg defined by an __aeabi_f2d call; returns the defining
 * call's instruction index or -1. */
static int narrow_f2d_def(IRSSAOptCtx *ctx, IROperand op)
{
  if (op.tag != IROP_TAG_VREG || op.is_lval)
    return -1;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, irop_get_vreg(op));
  if (!vi || vi->def_count != 1 || vi->def_instr < 0 || vi->use_count != 1)
    return -1;
  const char *name = narrow_callee_name(ctx->ir, vi->def_instr);
  return (name && !strcmp(name, "__aeabi_f2d")) ? vi->def_instr : -1;
}

/* Double immediate exactly representable as a float -> build the F32 immediate.
 * Arises when f2d(c_f) is const-folded into a double immediate before the SSA
 * stage.  Three encodings:
 *   - IMM32 + FLOAT64: integer-valued double shorthand, value (double)imm32.
 *     Always sound to narrow: for an integer-valued d, d2f(floor(d)) and
 *     floorf((float)d) are both (float)d (float-rounding an integer stays an
 *     integer, so floor is the identity on both paths).
 *   - F64 pool / I64-pool + FLOAT64: raw double bits; accepted only when the
 *     double is exactly a float value (float->double widening is exact, so
 *     such constants are precisely the f2d-folded ones).  Narrowing a
 *     non-exact double ahead of the math call would change rounding
 *     (e.g. (float)0.999...9 == 1.0f while floor(0.999...9) == 0.0). */
int tcc_ir_ssa_narrow_f64_imm_exact_f32(TCCIRState *ir, IROperand op, IROperand *out)
{
  if (op.is_lval)
    return 0;

  double d;
  if (op.tag == IROP_TAG_IMM32 && op.btype == IROP_BTYPE_FLOAT64)
  {
    d = (double)(int64_t)op.u.imm32;
  }
  else if (op.tag == IROP_TAG_F64 || (op.tag == IROP_TAG_I64 && op.btype == IROP_BTYPE_FLOAT64))
  {
    uint64_t dbits;
    if (op.tag == IROP_TAG_F64)
    {
      uint64_t *p = tcc_ir_pool_get_f64_ptr(ir, op.u.pool_idx);
      if (!p)
        return 0;
      dbits = *p;
    }
    else
    {
      int64_t *p = tcc_ir_pool_get_i64_ptr(ir, op.u.pool_idx);
      if (!p)
        return 0;
      dbits = (uint64_t)*p;
    }
    memcpy(&d, &dbits, sizeof(d));
    double back = (double)(float)d;
    uint64_t back_bits;
    memcpy(&back_bits, &back, sizeof(back_bits));
    if (back_bits != dbits)
      return 0; /* not an exact float value */
  }
  else
  {
    return 0;
  }

  float f = (float)d;
  uint32_t fbits;
  memcpy(&fbits, &f, sizeof(fbits));
  *out = irop_make_f32(0, fbits);
  return 1;
}

/* The lone use of vreg `v2` is param 0 of an __aeabi_d2f call; returns that
 * call's instruction index or -1. */
static int narrow_d2f_use(IRSSAOptCtx *ctx, int32_t v2)
{
  TCCIRState *ir = ctx->ir;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, v2);
  if (!vi || vi->use_count != 1 || vi->uses[0].kind != SSA_USE_INSTR)
    return -1;
  int pi = vi->uses[0].idx;
  IRQuadCompact *pq = &ir->compact_instructions[pi];
  if (pq->op != TCCIR_OP_FUNCPARAMVAL)
    return -1;
  uint32_t encoded = (uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, pq));
  if (TCCIR_DECODE_PARAM_IDX(encoded) != 0)
    return -1;
  int owner = narrow_param_owner_call(ir, pi);
  if (owner < 0)
    return -1;
  const char *name = narrow_callee_name(ir, owner);
  if (!name || strcmp(name, "__aeabi_d2f"))
    return -1;
  /* The d2f must produce a TEMP we can redirect the math call to. */
  IROperand d2f_dest = tcc_ir_op_get_dest(ir, &ir->compact_instructions[owner]);
  if (d2f_dest.tag != IROP_TAG_VREG || !ssa_opt_vinfo(ctx, irop_get_vreg(d2f_dest)))
    return -1;
  return owner;
}

/* Hard-float conversions: a single-def, single-use TEMP defined by a
 * CVT_FTOF float -> double (the f2d of a soft-float build); returns the
 * CVT's index or -1. */
static int narrow_cvt_f2d_def(IRSSAOptCtx *ctx, IROperand op)
{
  if (op.tag != IROP_TAG_VREG || op.is_lval)
    return -1;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, irop_get_vreg(op));
  if (!vi || vi->def_count != 1 || vi->def_instr < 0 || vi->use_count != 1)
    return -1;
  IRQuadCompact *dq = &ctx->ir->compact_instructions[vi->def_instr];
  if (dq->op != TCCIR_OP_CVT_FTOF)
    return -1;
  IROperand d = tcc_ir_op_get_dest(ctx->ir, dq), s = tcc_ir_op_get_src1(ctx->ir, dq);
  if (d.is_lval || s.is_lval || irop_get_btype(d) != IROP_BTYPE_FLOAT64 || irop_get_btype(s) != IROP_BTYPE_FLOAT32)
    return -1;
  return vi->def_instr;
}

/* The lone use of vreg `v2` is a CVT_FTOF double -> float into a TEMP;
 * returns the CVT's index or -1. */
static int narrow_cvt_d2f_use(IRSSAOptCtx *ctx, int32_t v2)
{
  TCCIRState *ir = ctx->ir;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, v2);
  if (!vi || vi->use_count != 1 || vi->uses[0].kind != SSA_USE_INSTR)
    return -1;
  int ci = vi->uses[0].idx;
  IRQuadCompact *cq = &ir->compact_instructions[ci];
  if (cq->op != TCCIR_OP_CVT_FTOF)
    return -1;
  IROperand d = tcc_ir_op_get_dest(ir, cq), s = tcc_ir_op_get_src1(ir, cq);
  if (d.is_lval || s.is_lval || d.tag != IROP_TAG_VREG || irop_get_btype(s) != IROP_BTYPE_FLOAT64 ||
      irop_get_btype(d) != IROP_BTYPE_FLOAT32 || irop_get_vreg(s) != v2 || !ssa_opt_vinfo(ctx, irop_get_vreg(d)))
    return -1;
  return ci;
}


/* A call whose argument is an exactly-float immediate (no f2d to reuse) may
 * still narrow when its double result is converted back by a CVT the
 * rewrite can insert: hard-float targets whose double is a register type. */
static int narrow_imm_cvt_ok(int f2d_idx)
{
#ifdef TCC_TARGET_X86_64
  return f2d_idx < 0;
#else
  (void)f2d_idx;
  return 0;
#endif
}
static int narrow_float_demote(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  int n = ir->next_instruction_index;
  int changes = 0;

  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_FUNCCALLVAL)
      continue;

    const char *name = narrow_callee_name(ir, i);
    if (!name)
      continue;
    const char *float_name = NULL;
    for (size_t j = 0; j < NARROW_FLOAT_TABLE_COUNT; j++)
    {
      if (!strcmp(name, narrow_float_table[j].double_name))
      {
        float_name = narrow_float_table[j].float_name;
        break;
      }
    }
    if (!float_name)
      continue;

    /* Never narrow into a self-call: inside float_name's OWN definition
     * (libm's `float ceilf(float x) { return (float)ceil((double)x); }`)
     * the rewrite creates infinite recursion, which
     * infinite_self_recursion then collapses to a `b .` self-loop. */
    if (funcname && !strcmp(funcname, float_name))
      continue;

    /* Param 0 must be a TEMP whose single def / single use is an f2d call,
     * or a double immediate that is exactly a float value (an f2d-folded
     * constant).  `orig` is the operand the float variant will take. */
    IROperand arg0;
    if (!ir_opt_get_call_param_operand(ir, i, 0, &arg0))
      continue;
    IROperand orig;
    int f2d_idx = narrow_f2d_def(ctx, arg0);
    int f2d_cvt = f2d_idx < 0 ? narrow_cvt_f2d_def(ctx, arg0) : -1;
    if (f2d_idx >= 0)
    {
      int f2d_param_idx = ir_opt_get_call_param_index(ir, f2d_idx, 0);
      if (f2d_param_idx < 0)
        continue;
      orig = tcc_ir_op_get_src1(ir, &ir->compact_instructions[f2d_param_idx]);
    }
    else if (f2d_cvt >= 0)
    {
      orig = tcc_ir_op_get_src1(ir, &ir->compact_instructions[f2d_cvt]);
    }
    else if (!tcc_ir_ssa_narrow_f64_imm_exact_f32(ir, arg0, &orig))
    {
      continue;
    }

    IROperand dest = tcc_ir_op_get_dest(ir, q);
    int d2f_idx = (dest.tag == IROP_TAG_VREG) ? narrow_d2f_use(ctx, irop_get_vreg(dest)) : -1;
    int d2f_cvt = (d2f_idx < 0 && dest.tag == IROP_TAG_VREG) ? narrow_cvt_d2f_use(ctx, irop_get_vreg(dest)) : -1;
    int orig_stable = (orig.tag == IROP_TAG_VREG && !orig.is_lval)
                          ? narrow_src_stable(ctx, orig)
                          : (irop_is_immediate(orig) && !orig.is_lval);
    int orig_param_idx = ir_opt_get_call_param_index(ir, i, 0);
    int orig_from = f2d_cvt >= 0 ? f2d_cvt : f2d_idx;
    if (!orig_stable && orig_from >= 0 && orig_param_idx >= 0)
      orig_stable = narrow_src_unchanged(ctx, orig, orig_from, orig_param_idx);

    if (orig_stable && d2f_cvt >= 0)
    {
      /* Hard float, case 1: CVT f->d -> func -> CVT d->f  ==>
       * func_f(orig_float) into the second CVT's dest; both CVTs go. */
      int func_param_idx = ir_opt_get_call_param_index(ir, i, 0);
      if (func_param_idx < 0)
        continue;
      if (!change_callee_sym(ir, i, float_name, VT_FLOAT))
        continue;
      tcc_ir_set_src1(ir, func_param_idx, orig);
      tcc_ir_set_dest(ir, i, tcc_ir_op_get_dest(ir, &ir->compact_instructions[d2f_cvt]));
      if (f2d_cvt >= 0)
        ir->compact_instructions[f2d_cvt].op = TCCIR_OP_NOP;
      else if (f2d_idx >= 0)
      {
        ir_opt_nop_call_params(ir, f2d_idx);
        ir->compact_instructions[f2d_idx].op = TCCIR_OP_NOP;
      }
      ir->compact_instructions[d2f_cvt].op = TCCIR_OP_NOP;
      changes++;
    }
    else if (orig_stable && (f2d_cvt >= 0 || narrow_imm_cvt_ok(f2d_idx)))
    {
      /* Hard float, case 2: CVT f->d -> func, result stays double  ==>
       * func_f(orig_float) -> Tf, then CVT Tf -> the call's old dest.  An
       * exactly-float immediate takes the same form where a CVT converts
       * (x86_64): `double q1(float a) { return floor(a); }` inlined with a
       * constant argument is floor(0.0), still floorf's (20030125-1). */
      int func_param_idx = ir_opt_get_call_param_index(ir, i, 0);
      if (func_param_idx < 0 || dest.tag != IROP_TAG_VREG || dest.is_lval)
        continue;
      IROperand none_op = irop_make_none();
      if (insert_instr_at(ir, i + 1, TCCIR_OP_NOP, none_op, none_op, none_op) < 0)
        continue;
      if (!change_callee_sym(ir, i, float_name, VT_FLOAT))
        continue; /* the NOP slot is harmless */
      int32_t tf = tcc_ir_vreg_alloc_temp(ir);
      tcc_ir_set_float_type(ir, tf, 1, 0);
      IROperand tf_op = irop_make_vreg(tf, IROP_BTYPE_FLOAT32);
      tcc_ir_set_src1(ir, func_param_idx, orig);
      tcc_ir_set_dest(ir, i, tf_op);
      if (f2d_cvt >= 0)
        ir->compact_instructions[f2d_cvt].op = TCCIR_OP_NOP;
      write_instr_at_nop(ir, i + 1, TCCIR_OP_CVT_FTOF, dest, tf_op, none_op);
      ir->compact_instructions[i + 1].line_num = ir->compact_instructions[i].line_num;
      /* The insertion moved every later instruction: the CFG follows it
       * here (a stale one put the next block's first instruction in the
       * call's block -- ssa:branch then deleted a jump and phi_opt moved a
       * phi's def into the join: `a + fabs(float)` on x86_64, MiBench lame,
       * typeset, ghostscript), the use-def chains in the caller's rebuild. */
      tcc_ir_cfg_note_insert(ctx->cfg, i + 1);
      return changes + 1;
    }
    else if (orig_stable && d2f_idx >= 0)
    {
      /* Case 1: f2d -> func -> d2f  ==>  func_f(orig_float) -> d2f's dest;
       * NOP the f2d (if any) and d2f conversion calls (params included).
       * Apply the only fallible step (callee rename) before any operand
       * mutation. */
      int func_param_idx = ir_opt_get_call_param_index(ir, i, 0);
      if (func_param_idx < 0)
        continue;
      if (!change_callee_sym(ir, i, float_name, VT_FLOAT))
        continue;

      tcc_ir_set_src1(ir, func_param_idx, orig);
      IROperand d2f_dest = tcc_ir_op_get_dest(ir, &ir->compact_instructions[d2f_idx]);
      tcc_ir_set_dest(ir, i, d2f_dest);

      if (f2d_idx >= 0)
      {
        ir_opt_nop_call_params(ir, f2d_idx);
        ir->compact_instructions[f2d_idx].op = TCCIR_OP_NOP;
      }
      ir_opt_nop_call_params(ir, d2f_idx);
      ir->compact_instructions[d2f_idx].op = TCCIR_OP_NOP;
      changes++;
    }
    else if (f2d_idx >= 0)
    {
      /* Case 2: f2d -> func, result stays double  ==>  swap callees:
       * floorf(orig_float) -> T, then f2d(T) -> dest.  The renames are only
       * fallible on symbol-table OOM (both symbols already exist).  (The
       * immediate form has no f2d instruction to repurpose, so it is
       * Case-1-only.) */
      if (!change_callee_sym(ir, f2d_idx, float_name, VT_FLOAT))
        continue;
      change_callee_sym(ir, i, "__aeabi_f2d", VT_INT);
      changes++;
    }
  }

  return changes;
}

int ssa_opt_narrow(IRSSAOptCtx *ctx)
{
  int changes = narrow_walk(ctx);
  int demote = narrow_float_demote(ctx);
  if (demote)
    tcc_ir_ssa_opt_rebuild(ctx);
  return changes + demote;
}
