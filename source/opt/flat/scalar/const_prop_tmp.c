/*
 *  TCC IR - Block-local constant propagation (shared flat + SSA core)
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

/* Shared core for const_prop_tmp (flat + SSA wrappers); Branch A, see docs/plan_legacy_flat_ir_ssa_retire.md */

#define USING_GLOBALS

#include "ir.h"
#include "opt.h"
#include "opt_engine.h"
#include "opt_utils.h"
#include "memory/small_sequence.h"

/* The value in two words: with an int64_t member the entry was 16 bytes, one
 * per temp of the function at the compile's memory peak (RA-time SSA). */
typedef struct
{
  int gen;
  uint32_t lo;
  int32_t hi;
} TmpConstInfo;

static inline int64_t tci_value(const TmpConstInfo *e)
{
  return (int64_t)(((uint64_t)(uint32_t)e->hi << 32) | e->lo);
}

static inline void tci_set(TmpConstInfo *e, int gen, int64_t v)
{
  e->gen = gen;
  e->lo = (uint32_t)v;
  e->hi = (int32_t)((uint64_t)v >> 32);
}

/* Inline-first scratch (caps match the old hand-rolled stack-then-heap split). */
TCC_SMALL_SEQUENCE_DEFINE(TmpInfoSeq, TmpConstInfo, 64)
TCC_SMALL_SEQUENCE_DEFINE(CptIntSeq, int, 256)
TCC_SMALL_SEQUENCE_DEFINE(CptByteSeq, uint8_t, 64)

typedef struct
{
  TCCIRState *ir;
  TmpConstInfo *tmp_info;
  TmpConstInfo *var_info;
  uint8_t *var_addrtaken;
  int max_tmp_pos;
  int max_var_pos;
  int current_gen;
  int n;
} CPTCtx;

static int64_t ir_opt_fit_const_to_operand(int64_t val, IROperand op)
{
  switch (irop_get_btype(op))
  {
  case IROP_BTYPE_INT8:
    return op.is_unsigned ? (int64_t)(uint8_t)val : (int64_t)(int8_t)val;
  case IROP_BTYPE_INT16:
    return op.is_unsigned ? (int64_t)(uint16_t)val : (int64_t)(int16_t)val;
  case IROP_BTYPE_INT32:
    return op.is_unsigned ? (int64_t)(uint32_t)val : (int64_t)(int32_t)val;
  default:
    return val;
  }
}

/* Whether substituting `val` through `op` keeps its value.
 *
 * Fitting the constant to the operand's declared width is right when that width
 * describes the access -- a char slot really does hold 8 bits.  It is wrong when
 * the width is merely inherited: a `?:` whose arms are a wide constant and a
 * narrow variable produces ONE merge temp, and it can pick up the narrow arm's
 * btype while carrying the wide arm's value.  Folding through that operand
 * truncated 1767579187 to 51 (agg_deep fuzz seed 2343, and its short/16-bit
 * variant).  A mismatch means the operand's width is not describing this value,
 * so leave the instruction alone rather than substitute a different number.
 *
 * The INT32 width needs splitting apart, because the fit does two unrelated
 * jobs there -- see the comment on that branch.  Treating it as one and
 * rejecting every INT32 mismatch made 57 longlong/combo_num seeds diverge. */
static int cpt_const_survives_operand(int64_t val, IROperand op)
{
  int bt = irop_get_btype(op);
  if (bt == IROP_BTYPE_INT8 || bt == IROP_BTYPE_INT16)
    return ir_opt_fit_const_to_operand(val, op) == val;
  if (bt == IROP_BTYPE_INT32) {
    /* Two different things wear the INT32 fit.  Dropping bits above 32 is the
     * intended 64->32 lowering and the longlong paths depend on it, so a value
     * that genuinely needs more than 32 bits is left alone.  Re-reading the
     * SAME 32 bits under the other signedness is not a lowering, it is a
     * different number, and recording that is what the sub-word case above
     * does wrong one width up. */
    int fits32 = (val == (int64_t)(int32_t)val || val == (int64_t)(uint32_t)val);
    if (!fits32)
      return 1;
    return ir_opt_fit_const_to_operand(val, op) == val;
  }
  return 1;
}

static IROperand cpt_make_const(TCCIRState *ir, int64_t val, int btype)
{
  if (val == (int32_t)val)
    return irop_make_imm32(-1, (int32_t)val, btype);
  uint32_t pool_idx = tcc_ir_pool_add_i64(ir, val);
  return irop_make_i64(-1, pool_idx, btype);
}

static int cpt_operand_const(CPTCtx *c, IROperand op, int64_t *out)
{
  int32_t vr = irop_get_vreg(op);
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
  {
    int pos = TCCIR_DECODE_VREG_POSITION(vr);
    if (pos <= c->max_tmp_pos && c->tmp_info[pos].gen == c->current_gen)
    {
      *out = tci_value(&c->tmp_info[pos]);
      return 1;
    }
    return 0;
  }
  if (c->max_var_pos >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR)
  {
    int pos = TCCIR_DECODE_VREG_POSITION(vr);
    if (pos <= c->max_var_pos && c->var_info[pos].gen == c->current_gen)
    {
      *out = tci_value(&c->var_info[pos]);
      return 1;
    }
  }
  return 0;
}

static void cpt_scan_max_positions(TCCIRState *ir, int n, int *max_tmp, int *max_var)
{
  int mt = 0, mv = -1;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (!irop_config[q->op].has_dest)
      continue;
    int32_t dest_vr = tcc_ir_op_dest_vreg(ir, q);
    int pos = TCCIR_DECODE_VREG_POSITION(dest_vr);
    if (TCCIR_DECODE_VREG_TYPE(dest_vr) == TCCIR_VREG_TYPE_TEMP)
    {
      if (pos > mt)
        mt = pos;
    }
    else if (TCCIR_DECODE_VREG_TYPE(dest_vr) == TCCIR_VREG_TYPE_VAR)
    {
      if (pos > mv)
        mv = pos;
    }
  }
  *max_tmp = mt;
  *max_var = mv;
}

static void cpt_mark_addrtaken(TCCIRState *ir, int n, int max_var, uint8_t *var_addrtaken)
{
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_LEA)
      continue;
    int32_t sv = tcc_ir_op_src1_vreg(ir, q);
    if (sv >= 0 && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_VAR)
    {
      int vp = TCCIR_DECODE_VREG_POSITION(sv);
      if (vp <= max_var)
        var_addrtaken[vp / 8] |= (1 << (vp % 8));
    }
  }
  /* Volatile VARs must never be tracked as holding a constant: exclude them
   * the same way as address-taken VARs so their loads stay real. */
  for (int vp = 0; vp <= max_var && vp < ir->variables_live_intervals_size; vp++)
    if (ir->variables_live_intervals[vp].is_volatile)
      var_addrtaken[vp / 8] |= (1 << (vp % 8));
}

static int cpt_is_block_boundary(int op)
{
  /* Every control transfer (IJUMP, SWITCH_TABLE, TRAP, an asm goto), every
   * setjmp landing and every op that may change a tracked VAR behind the
   * pass's back (asm, __builtin_apply, VLA, the static chain) ends a region. */
  return ir_op_has(op, IR_HZ_FROM_OP & ~(IR_HZ_MEM_READ | IR_HZ_MEM_WRITE | IR_HZ_UPDATES_SRC | IR_HZ_FLAGS_SET |
                                          IR_HZ_FLAGS_READ | IR_HZ_HINT | IR_HZ_CALL_PARAM)) ||
         ir_op_has(op, IROP_ENDS_BLOCK);
}

static int cpt_try_switch_table_fold(CPTCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  int32_t src1_vr = tcc_ir_op_src1_vreg(ir, q);
  if (TCCIR_DECODE_VREG_TYPE(src1_vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  int pos = TCCIR_DECODE_VREG_POSITION(src1_vr);
  if (pos > c->max_tmp_pos || c->tmp_info[pos].gen != c->current_gen)
    return 0;
  int64_t index_val = tci_value(&c->tmp_info[pos]);
  int table_id = (int)tcc_ir_op_src2_imm(ir, q);
  if (table_id < 0 || table_id >= ir->num_switch_tables)
    return 0;
  TCCIRSwitchTable *table = &ir->switch_tables[table_id];
  int target;
  if (index_val >= 0 && index_val < table->num_entries)
    target = table->targets[(int)index_val];
  else
    target = table->default_target;
  LOG_IR_GEN("OPTIMIZE: Constant SWITCH_TABLE index=%lld -> JUMP to %d", (long long)index_val, target);
  q->op = TCCIR_OP_JUMP;
  tcc_ir_set_dest_imm32(ir, i, target, 0);
  tcc_ir_set_src1_none(ir, i);
  tcc_ir_set_src2_none(ir, i);
  c->current_gen++;
  return 1;
}

/* An operand that reads THROUGH its vreg -- a TEMP lvalue (`T***DEREF***`), or
 * a VAR's is_llocal (the pointer the variable holds) -- names the memory at
 * that value.  Substituting the constant for it turns the load into the
 * address: pico-sdk's `while (~resets_hw->reset_done & bits)` spun on
 * ~0x40020008 once sccp had made the pointer temp a constant (the RP2350
 * kernel hung in crt_init). */
static int cpt_operand_reads_through(IROperand op)
{
  if (TCCIR_DECODE_VREG_TYPE(irop_get_vreg(op)) == TCCIR_VREG_TYPE_VAR)
    return irop_is_llocal(op);
  return op.is_lval;
}

static int cpt_propagate_src1(CPTCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (!irop_config[q->op].has_src1 || q->op == TCCIR_OP_SWITCH_TABLE || q->op == TCCIR_OP_IJUMP)
    return 0;
  IROperand src1 = tcc_ir_op_get_src1(ir, q);
  if (TCCIR_DECODE_VREG_TYPE(irop_get_vreg(src1)) == TCCIR_VREG_TYPE_VAR && irop_is_local(src1) && !src1.is_lval)
    return 0;
  if (cpt_operand_reads_through(src1))
    return 0;
  int64_t prop_val;
  if (!cpt_operand_const(c, src1, &prop_val))
    return 0;
  /* CMP src1<-const inverts (const - src2); only fold when src2 is const too (order becomes irrelevant) */
  if (q->op == TCCIR_OP_CMP)
  {
    IROperand cmp_s2 = tcc_ir_op_get_src2(ir, q);
    int64_t s2v;
    if (!irop_is_immediate(cmp_s2))
    {
      int32_t s2_vr = irop_get_vreg(cmp_s2);
      if (s2_vr < 0 || cpt_operand_reads_through(cmp_s2) || !cpt_operand_const(c, cmp_s2, &s2v))
        return 0;
    }
  }
  int btype = irop_get_btype(src1);
  /* A float constant widened into an x87 long double: the x86_64 backend loads x87 values from a
   * register or memory, never from an immediate/pool operand (gcc ieee/20011123-1). */
  if ((btype == IROP_BTYPE_FLOAT32 || btype == IROP_BTYPE_FLOAT64) && irop_config[q->op].has_dest &&
      irop_is_ldouble(tcc_ir_op_get_dest(ir, q)) && !irop_is_ldouble(src1))
    return 0;
  if (!cpt_const_survives_operand(prop_val, src1))
    return 0;
  prop_val = ir_opt_fit_const_to_operand(prop_val, src1);
  IROperand new_src1 = cpt_make_const(ir, prop_val, btype);
  new_src1.is_unsigned = src1.is_unsigned;
  tcc_ir_set_src1(ir, i, new_src1);
  return 1;
}

static int cpt_propagate_src2(CPTCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (!irop_config[q->op].has_src2)
    return 0;
  /* src2 may carry a fused barrel shift (dest = src1 OP (src2 SHIFT #n)).
   * Substituting a constant folds the UN-shifted value — codegen has no
   * imm-with-shift encoding, and downstream binop folds ignore the
   * annotation entirely (269/281 fuzz checksums). */
  if (tcc_ir_barrel_shift_at(ir, q))
    return 0;
  IROperand src2 = tcc_ir_op_get_src2(ir, q);
  if (cpt_operand_reads_through(src2))
    return 0;
  int64_t prop_val;
  if (!cpt_operand_const(c, src2, &prop_val))
    return 0;
  LOG_IR_GEN("OPTIMIZE: const propagate vreg %d = %lld to src2 at i=%d", irop_get_vreg(src2), (long long)prop_val, i);
  int btype = irop_get_btype(src2);
  if (!cpt_const_survives_operand(prop_val, src2))
    return 0;
  int64_t val = ir_opt_fit_const_to_operand(prop_val, src2);
  /* widen narrow const to zero-extended INT64 for INT64 bitwise ops so codegen doesn't sign-extend into the high reg */
  if (tcc_ir_op_src1_btype(ir, q) == IROP_BTYPE_INT64 && btype != IROP_BTYPE_INT64 &&
      (q->op == TCCIR_OP_OR || q->op == TCCIR_OP_AND || q->op == TCCIR_OP_XOR))
  {
    val = (int64_t)(uint32_t)val;
    btype = IROP_BTYPE_INT64;
  }
  IROperand new_src2 = cpt_make_const(ir, val, btype);
  new_src2.is_unsigned = src2.is_unsigned;
  tcc_ir_set_src2(ir, i, new_src2);
  return 1;
}

static int cpt_try_fold_binop(CPTCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (!irop_config[q->op].has_src1 || !irop_config[q->op].has_src2)
    return 0;
  IROperand fs1 = tcc_ir_op_get_src1(ir, q);
  IROperand fs2 = tcc_ir_op_get_src2(ir, q);
  if (!irop_is_immediate(fs1) || !irop_is_immediate(fs2))
    return 0;
  /* A barrel-shift annotation means the real RHS is (src2 SHIFT #n). */
  if (tcc_ir_barrel_shift_at(ir, q))
    return 0;
  int64_t v1 = irop_get_imm64_ex(ir, fs1);
  int64_t v2 = irop_get_imm64_ex(ir, fs2);
  int btype = irop_get_btype(fs1);
  int64_t res = 0;
  int ok = ir_opt_const_binop(q->op, btype == IROP_BTYPE_INT64, v1, v2, &res);
  if (ok && (q->op == TCCIR_OP_UMULL || q->op == TCCIR_OP_SMULL))
    btype = IROP_BTYPE_INT64;
  if (ok && btype != IROP_BTYPE_INT64 && btype != IROP_BTYPE_FLOAT64)
  {
    if (q->op == TCCIR_OP_SHL && v2 >= 32)
    {
      if (tcc_ir_op_dest_btype(ir, q) == IROP_BTYPE_INT64)
        btype = IROP_BTYPE_INT64;
      else
        ok = 0;
    }
    else
      res = (int64_t)(int32_t)(uint32_t)res;
  }
  if (!ok)
    return 0;
  q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1(ir, i, cpt_make_const(ir, res, btype));
  tcc_ir_set_src2_none(ir, i);
  return 1;
}

/* `#0 OR x`, `x ADD #0`, `x SHL #0`, ...: a 32-bit identity becomes a copy of
 * the register operand.  The late loop unroller leaves these where an
 * accumulator's #0 start value meets the first iteration (`x = 0 | a ^ b`). */
static int cpt_try_fold_identity(CPTCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  int op = q->op;
  if (op != TCCIR_OP_OR && op != TCCIR_OP_XOR && op != TCCIR_OP_ADD && op != TCCIR_OP_SUB &&
      op != TCCIR_OP_SHL && op != TCCIR_OP_SHR && op != TCCIR_OP_SAR)
    return 0;
  if (tcc_ir_barrel_shift_at(ir, q))
    return 0;
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  IROperand s1 = tcc_ir_op_get_src1(ir, q);
  IROperand s2 = tcc_ir_op_get_src2(ir, q);
  IROperand keep;
  if (irop_is_immediate(s2) && !irop_is_sym(s2) && irop_get_imm64_ex(ir, s2) == 0)
    keep = s1;
  else if (irop_is_immediate(s1) && !irop_is_sym(s1) && irop_get_imm64_ex(ir, s1) == 0 &&
           (op == TCCIR_OP_OR || op == TCCIR_OP_XOR || op == TCCIR_OP_ADD))
    keep = s2;
  else
    return 0;
  /* A plain register read of the result's own width: no memory operand, no
   * extension or truncation hiding in the copy. */
  if (irop_is_immediate(keep) || keep.is_lval || irop_is_sym(keep) || irop_is_local(keep) || irop_is_llocal(keep) ||
      irop_get_vreg(keep) < 0 || dest.is_lval || irop_get_btype(keep) != IROP_BTYPE_INT32 ||
      irop_get_btype(dest) != IROP_BTYPE_INT32)
    return 0;
  q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1(ir, i, keep);
  tcc_ir_set_src2_none(ir, i);
  return 1;
}

static int cpt_try_cmp_setif_fold(CPTCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (q->op != TCCIR_OP_CMP)
    return 0;
  /* The folded SETIF is the only instruction that may read these flags: a second
   * consecutive reader would read the flags of whatever compare came before this
   * one, once this CMP is gone. */
  int use_idx = ir_opt_flag_consumer(ir, i);
  if (use_idx < 0)
    return 0;
  IRQuadCompact *next_q = &ir->compact_instructions[use_idx];
  if (next_q->op != TCCIR_OP_SETIF)
    return 0;
  IROperand cs1 = tcc_ir_op_get_src1(ir, q);
  IROperand cs2 = tcc_ir_op_get_src2(ir, q);
  if (!irop_is_immediate(cs1) || !irop_is_immediate(cs2))
    return 0;
  int64_t cv1 = irop_get_imm64_ex(ir, cs1);
  int64_t cv2 = irop_get_imm64_ex(ir, cs2);
  IROperand setif_src1 = tcc_ir_op_get_src1(ir, next_q);
  int cond = (int)irop_get_imm64_ex(ir, setif_src1);
  int result = evaluate_compare_condition_cmp_annotated(ir, q, cv1, cv2, cond, cs1, cs2);
  if (result < 0)
    return 0;
  q->op = TCCIR_OP_NOP;
  next_q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1_imm32(ir, use_idx, result, irop_get_btype(setif_src1));
  tcc_ir_set_src2_none(ir, use_idx);
  return 1;
}

/* Fold __aeabi_c[df]cmp[le|eq] VOID call + following JUMPIF/SETIF when both PARAM args are immediate. */
static int cpt_try_softfp_cmp_fold(CPTCtx *c, int i, int *out_continue)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  *out_continue = 0;
  if (q->op != TCCIR_OP_FUNCCALLVOID)
    return 0;
  /* The call is what sets the flags here; the same second-reader rule applies. */
  int use_idx = ir_opt_flag_consumer(ir, i);
  if (use_idx < 0)
    return 0;
  IRQuadCompact *next_q = &ir->compact_instructions[use_idx];
  if (next_q->op != TCCIR_OP_JUMPIF && next_q->op != TCCIR_OP_SETIF)
    return 0;
  Sym *callee = tcc_ir_op_src1_sym(ir, q);
  if (!callee)
    return 0;
  const char *fn = ir_opt_helper_table_name(callee);
  int is_fcmp = fn && ir_opt_name_in(fn, "__aeabi_cfcmple\0__aeabi_cfcmpeq\0");
  int is_dcmp = fn && ir_opt_name_in(fn, "__aeabi_cdcmple\0__aeabi_cdcmpeq\0");
  if (!is_fcmp && !is_dcmp)
    return 0;
  IROperand arg0, arg1;
  if (!ir_opt_get_call_param_operand(ir, i, 0, &arg0) || !ir_opt_get_call_param_operand(ir, i, 1, &arg1))
    return 0;
  if (!irop_is_immediate(arg0) || !irop_is_immediate(arg1))
    return 0;
  int64_t a0 = irop_get_imm64_ex(ir, arg0);
  int64_t a1 = irop_get_imm64_ex(ir, arg1);
  int is_nan;
  int cmp_result = ir_softfp_cmp3(is_dcmp, a0, a1, &is_nan);
  IROperand cond = tcc_ir_op_get_src1(ir, next_q);
  int tok = (int)irop_get_imm64_ex(ir, cond);
  int result = is_nan ? nan_compare_branch_result(tok) : evaluate_compare_condition(cmp_result, 0, tok);
  if (result < 0)
    return 0;
  ir_opt_nop_call_params(ir, i);
  q->op = TCCIR_OP_NOP;
  *out_continue = 1;
  if (next_q->op == TCCIR_OP_JUMPIF)
  {
    if (result)
    {
      IROperand jmp_dest = tcc_ir_op_get_dest(ir, next_q);
      next_q->op = TCCIR_OP_JUMP;
      tcc_ir_set_dest(ir, use_idx, jmp_dest);
    }
    else
      next_q->op = TCCIR_OP_NOP;
    c->current_gen++;
    return 1;
  }
  next_q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1_imm32(ir, use_idx, result, irop_get_btype(cond));
  tcc_ir_set_src2_none(ir, use_idx);
  /* bump gen before recording so the new const survives this call's block boundary */
  c->current_gen++;
  int32_t dv = tcc_ir_op_dest_vreg(ir, next_q);
  if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP)
  {
    int dp = TCCIR_DECODE_VREG_POSITION(dv);
    if (dp <= c->max_tmp_pos)
    {
      tci_set(&c->tmp_info[dp], c->current_gen, result);
    }
  }
  return 1;
}

/* A redefined TEMP drops its const: loop-unrolled body-local temps are multi-def (volatile fuzz seed 8310).
 * STORE/STORE_INDEXED lvalue dests and FUNCPARAM dests are uses, not defs, and leave the entry alone. */
static void cpt_track_tmp_def(CPTCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  int32_t dest_vr = irop_get_vreg(dest);
  if (!irop_config[q->op].has_dest || TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP ||
      q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_FUNCPARAMVOID ||
      ((q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED) && dest.is_lval))
    return;
  int pos = TCCIR_DECODE_VREG_POSITION(dest_vr);
  if (pos > c->max_tmp_pos)
    return;
  IROperand cur_src1 = tcc_ir_op_get_src1(ir, q);
  /* An x87 long double has no immediate form: `(long double)1.5f` is not 1.5's
   * double bits. */
  if (irop_is_ldouble(dest))
  {
    c->tmp_info[pos].gen = 0;
    return;
  }
  if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_CVT_FTOF ||
       (q->op == TCCIR_OP_STORE && !dest.is_lval)) &&
      irop_is_immediate(cur_src1) &&
      cpt_const_survives_operand(irop_get_imm64_ex(ir, cur_src1), dest))
  {
    int64_t v = irop_get_imm64_ex(ir, cur_src1);
    /* A float<->double CVT_FTOF changes the bits: record the converted
     * constant, not the source's (x86_64 converts inline, so a
     * float argument to printf reached the call as raw float bits). */
    if (q->op == TCCIR_OP_CVT_FTOF && irop_get_btype(cur_src1) != irop_get_btype(dest))
    {
      if (irop_get_btype(cur_src1) == IROP_BTYPE_FLOAT32 && irop_get_btype(dest) == IROP_BTYPE_FLOAT64)
      {
        union { uint32_t u; float f; } a = {(uint32_t)v};
        union { uint64_t u; double d; } b;
        b.d = (double)a.f;
        v = (int64_t)b.u;
      }
      else if (irop_get_btype(cur_src1) == IROP_BTYPE_FLOAT64 && irop_get_btype(dest) == IROP_BTYPE_FLOAT32)
      {
        union { uint64_t u; double d; } a = {(uint64_t)v};
        union { uint32_t u; float f; } b;
        b.f = (float)a.d;
        v = (int64_t)b.u;
      }
      else
      {
        c->tmp_info[pos].gen = 0;
        return;
      }
    }
    tci_set(&c->tmp_info[pos], c->current_gen, ir_opt_fit_const_to_operand(v, dest));
  }
  else
    c->tmp_info[pos].gen = 0;
}

/* Multi-def VAR tracking: keep the most recent constant, invalidate on non-const redefinition. */
static void cpt_track_var_def(CPTCtx *c, int i)
{
  if (c->max_var_pos < 0)
    return;
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  int32_t dest_vr = irop_get_vreg(dest);
  if (!irop_config[q->op].has_dest || TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_VAR)
    return;
  int pos = TCCIR_DECODE_VREG_POSITION(dest_vr);
  if (pos > c->max_var_pos || (c->var_addrtaken[pos / 8] & (1 << (pos % 8))))
    return;
  if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE) && !dest.is_lval)
  {
    IROperand cur_src1 = tcc_ir_op_get_src1(ir, q);
    if (irop_is_immediate(cur_src1) && !irop_is_sym(cur_src1) &&
        cpt_const_survives_operand(irop_get_imm64_ex(ir, cur_src1), dest))
    {
      tci_set(&c->var_info[pos], c->current_gen, ir_opt_fit_const_to_operand(irop_get_imm64_ex(ir, cur_src1), dest));
    }
    else
      c->var_info[pos].gen = 0;
  }
  else
    c->var_info[pos].gen = 0;
}

int tcc_ir_opt_const_prop_tmp_core(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  if (n == 0)
    return 0;

  int max_tmp_pos, max_var_pos;
  cpt_scan_max_positions(ir, n, &max_tmp_pos, &max_var_pos);
  if (max_tmp_pos == 0 && max_var_pos < 0)
    return 0;

  small_sequence(TmpInfoSeq) tmp_info_owner = {0};
  small_sequence(CptIntSeq) block_start_owner = {0};
  if (TmpInfoSeq_init(&tmp_info_owner, (size_t)(max_tmp_pos + 1)) != 0 ||
      CptIntSeq_init(&block_start_owner, (size_t)n) != 0)
    return 0;
  TmpConstInfo *tmp_info = TmpInfoSeq_data(&tmp_info_owner);
  int *block_start_seen = CptIntSeq_data(&block_start_owner);

  small_sequence(TmpInfoSeq) var_info_owner = {0};
  small_sequence(CptByteSeq) var_addrtaken_owner = {0};
  TmpConstInfo *var_info = NULL;
  uint8_t *var_addrtaken = NULL;
  if (max_var_pos >= 0)
  {
    TmpInfoSeq_init(&var_info_owner, (size_t)(max_var_pos + 1));
    CptByteSeq_init(&var_addrtaken_owner, (size_t)((max_var_pos + 8) / 8));
    var_info = TmpInfoSeq_data(&var_info_owner);
    var_addrtaken = CptByteSeq_data(&var_addrtaken_owner);
    cpt_mark_addrtaken(ir, n, max_var_pos, var_addrtaken);
  }

  int block_start_gen = 1;
  ir_opt_mark_block_starts(ir, block_start_seen, block_start_gen, n);
  /* A computed goto enters at a label that no JUMP/JUMPIF names, so a
   * constant tracked on the fall-through path must not survive into it:
   * the IJUMP path may reach the label with a different value (the skip
   * label of a `goto *` past a definition, or a loop label jumped back to
   * after a redefinition).  Mark every label a block start, so the main
   * loop bumps the generation at it.  The IR does not record which labels
   * had their address taken, so all of them are marked; functions without
   * an IJUMP are unchanged. */
  if (ir_opt_fn_features(ir) & IR_FN_IJUMP)
  {
    tcc_ir_label_sync(ir);
    for (int k = 0; k < ir->label_count; k++)
    {
      int p = ir->label_pos[IR_LABEL_WORDS * k + 1];
      if (p >= 0 && p < n)
        block_start_seen[p] = block_start_gen;
    }
  }

  CPTCtx ctx;
  ctx.ir = ir;
  ctx.tmp_info = tmp_info;
  ctx.var_info = var_info;
  ctx.var_addrtaken = var_addrtaken;
  ctx.max_tmp_pos = max_tmp_pos;
  ctx.max_var_pos = max_var_pos;
  ctx.current_gen = 1;
  ctx.n = n;

  int changes = 0;

  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];

    if (i != 0 && block_start_seen[i] == block_start_gen)
      ctx.current_gen++;

    if (q->op == TCCIR_OP_NOP)
      continue;

    if (q->op == TCCIR_OP_SWITCH_TABLE && cpt_try_switch_table_fold(&ctx, i))
    {
      changes++;
      continue;
    }

    changes += cpt_propagate_src1(&ctx, i);
    changes += cpt_propagate_src2(&ctx, i);
    changes += cpt_try_fold_binop(&ctx, i);
    changes += cpt_try_fold_identity(&ctx, i);
    changes += cpt_try_cmp_setif_fold(&ctx, i);

    int did_continue = 0;
    changes += cpt_try_softfp_cmp_fold(&ctx, i, &did_continue);
    if (did_continue)
      continue;

    if (cpt_is_block_boundary(q->op))
    {
      ctx.current_gen++;
      continue;
    }

    cpt_track_tmp_def(&ctx, i);
    cpt_track_var_def(&ctx, i);
  }

  return changes;
}

int tcc_ir_opt_const_prop_tmp(TCCIRState *ir)
{
  if (tcc_ir_opt_pass_disabled("const_prop_tmp")) return 0;
  int r;
  TCC_PASS_TIMED(r, "const_prop_tmp", tcc_ir_opt_const_prop_tmp_core(ir));
  return r;
}
