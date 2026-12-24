/*
 *  TCC IR - Fold a `base + #imm` address into a displacement load/store (pre-SSA engine)
 *
 *  A LOAD/STORE (or lval-source ASSIGN) whose address is a single-use `base ± #imm`
 *  ADD/SUB collapses to LOAD_INDEXED/STORE_INDEXED[base, #imm, scale=0], NOPing the
 *  ADD/SUB, provided the displacement stays inside the Thumb-2 immediate range and the
 *  base is a genuine register value (not a local/lval whose value would be corrupted).
 *  A single-use ASSIGN copy feeding the base is forwarded through and NOP'd as well.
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
#include "opt_du.h"
#include "opt_xform.h"
#include "opt_dsl.h"
#include "opt/flat/disp.h"

static int disp_quad_mentions_vreg(TCCIRState *ir, const IRQuadCompact *q, int32_t vr)
{
  const IRRegistersConfig *rc = &irop_config[q->op];
  if (rc->has_dest && irop_has_vreg(tcc_ir_op_get_dest(ir, q)) &&
      tcc_ir_op_dest_vreg(ir, q) == vr)
    return 1;
  if (rc->has_src1 && irop_has_vreg(tcc_ir_op_get_src1(ir, q)) &&
      tcc_ir_op_src1_vreg(ir, q) == vr)
    return 1;
  if (rc->has_src2 && irop_has_vreg(tcc_ir_op_get_src2(ir, q)) &&
      tcc_ir_op_src2_vreg(ir, q) == vr)
    return 1;
  if (tcc_ir_op_is_mac(q->op) || q->op == TCCIR_OP_SELECT ||
      q->op == TCCIR_OP_LOAD_INDEXED || q->op == TCCIR_OP_STORE_INDEXED ||
      q->op == TCCIR_OP_LOAD_POSTINC || q->op == TCCIR_OP_STORE_POSTINC) {
    IROperand extra = ir->iroperand_pool[q->operand_base + (rc->has_dest + rc->has_src1 + rc->has_src2)];
    if (irop_has_vreg(extra) && irop_get_vreg(extra) == vr)
      return 1;
  }
  return 0;
}

static int disp_extract_target(TCCIRState *ir, IRQuadCompact *q, int32_t addr_vr,
                               int *out_is_store, int *out_is_load, IROperand *out_addr_op)
{
  int is_store = 0;
  int is_load = 0;
  IROperand addr_op = IROP_NONE;

  if (q->op == TCCIR_OP_LOAD) {
    is_load = 1;
    addr_op = tcc_ir_op_get_src1(ir, q);
  } else if (q->op == TCCIR_OP_STORE) {
    is_store = 1;
    addr_op = tcc_ir_op_get_dest(ir, q);
  } else if (q->op == TCCIR_OP_ASSIGN) {
    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    if (!src1.is_lval)
      return 0;
    is_load = 1;
    addr_op = src1;
  } else {
    return 0;
  }

  if (!irop_has_vreg(addr_op))
    return 0;
  if (addr_vr >= 0 && irop_get_vreg(addr_op) != addr_vr)
    return 0;

  int32_t vr = irop_get_vreg(addr_op);
  if (is_load && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR)
    return 0;
  /* An lval that is local names the vreg's own slot (`V0 <-- T1 [STORE]`), not
   * the memory V0 points to: there is no address to fold. */
  if (irop_is_local(addr_op) || irop_is_llocal(addr_op))
    return 0;

  {
    int access_btype = addr_op.btype;
    if (access_btype == IROP_BTYPE_INT64 || access_btype == IROP_BTYPE_FLOAT64 ||
        access_btype == IROP_BTYPE_STRUCT || addr_op.is_complex)
      return 0;
  }

  if (is_load) {
    IROperand dest_op = tcc_ir_op_get_dest(ir, q);
    int32_t dest_vr = irop_get_vreg(dest_op);
    if (dest_vr < 0 || TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP ||
        dest_op.is_lval || dest_vr == vr)
      return 0;
    if (q->op == TCCIR_OP_LOAD && !irop_indexed_load_dest(&dest_op, addr_op))
      return 0;
  } else {
    if (!addr_op.is_lval)
      return 0;
    IROperand src1_op = tcc_ir_op_get_src1(ir, q);
    if (irop_has_vreg(src1_op) && irop_get_vreg(src1_op) == vr)
      return 0;
  }

  *out_is_store = is_store;
  *out_is_load = is_load;
  *out_addr_op = addr_op;
  return 1;
}

static int disp_all_uses_foldable(TCCIRState *ir, int add_idx, int32_t addr_vr, int32_t base_vr)
{
  if (TCCIR_DECODE_VREG_TYPE(addr_vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  for (int j = 0; j < ir->next_instruction_index; j++) {
    if (j == add_idx)
      continue;
    IRQuadCompact *jq = &ir->compact_instructions[j];
    if (jq->op == TCCIR_OP_NOP || !disp_quad_mentions_vreg(ir, jq, addr_vr))
      continue;
    if (j <= add_idx)
      return 0;
    int unused_store = 0, unused_load = 0;
    IROperand unused_addr = IROP_NONE;
    if (!disp_extract_target(ir, jq, addr_vr, &unused_store, &unused_load, &unused_addr))
      return 0;
    if (!ir_xform_indexed_operands_hold(ir, add_idx, j, base_vr, -1))
      return 0;
  }
  return 1;
}

OPT_GEN_FLAT(disp, TCCIR_OP_LOAD)
{
  TCCIRState *ir = ctx->ir;
  const IROptDU *du = &ctx->du;

  if (!TCC_OPT(tcc_state, opt_disp_fusion))
    return 0;

  IRQuadCompact *q = &ir->compact_instructions[i];

  int is_store = 0;
  int is_load = 0;
  IROperand addr_op = IROP_NONE;
  if (!disp_extract_target(ir, q, -1, &is_store, &is_load, &addr_op))
    return 0;

  int32_t addr_vr = irop_get_vreg(addr_op);

  if (!ir_opt_du_is_single_def(du, addr_vr))
    return 0;

  int add_idx = ir_opt_du_def(du, addr_vr, i);
  if (add_idx < 0)
    return 0;

  IRQuadCompact *add_q = &ir->compact_instructions[add_idx];
  int is_sub = (add_q->op == TCCIR_OP_SUB);
  if (add_q->op != TCCIR_OP_ADD && !is_sub)
    return 0;

  int uses = ir_opt_du_uses(du, addr_vr);
  if (uses <= 0)
    return 0;

  IROperand add_src1 = tcc_ir_op_get_src1(ir, add_q);
  IROperand add_src2 = tcc_ir_op_get_src2(ir, add_q);

  IROperand base_op;
  int imm;
  /* An IMM32 with is_lval is a read of memory at that address, not a
   * constant displacement (`p + *(int *)ADDR`). */
  if (irop_get_tag(add_src2) == IROP_TAG_IMM32 && !add_src2.is_lval &&
      irop_get_tag(add_src1) == IROP_TAG_VREG && irop_has_vreg(add_src1)) {
    base_op = add_src1;
    imm = is_sub ? -(int)add_src2.u.imm32 : (int)add_src2.u.imm32;
  } else if (!is_sub && irop_get_tag(add_src1) == IROP_TAG_IMM32 && !add_src1.is_lval &&
             irop_get_tag(add_src2) == IROP_TAG_VREG && irop_has_vreg(add_src2)) {
    base_op = add_src2;
    imm = (int)add_src1.u.imm32;
  } else {
    return 0;
  }

  if (imm > 4095 || imm < -255)
    return 0;
  if (irop_is_local(base_op) || irop_is_llocal(base_op) || base_op.is_lval)
    return 0;
  if (!ir_xform_same_block(ir, add_idx, i))
    return 0;

  IROperand orig_dest = tcc_ir_op_get_dest(ir, q);
  IROperand orig_src1 = tcc_ir_op_get_src1(ir, q);
  /* LOAD_INDEXED takes its width from the dest; a LOAD's is its deref's. */
  if (q->op == TCCIR_OP_LOAD && !irop_indexed_load_dest(&orig_dest, orig_src1))
    return 0;

  int unwrap_idx = -1;
  IROperand final_base_op = base_op;
  if (uses == 1) {
    int32_t base_vr = irop_get_vreg(base_op);
    if (base_vr >= 0 && TCCIR_DECODE_VREG_TYPE(base_vr) == TCCIR_VREG_TYPE_TEMP &&
        ir_opt_du_uses(du, base_vr) == 1 && ir_opt_du_is_single_def(du, base_vr)) {
      /* The single definition matters: a ternary's join temp has one per arm
       * and ir_opt_du_def names only the last. */
      int copy_idx = ir_opt_du_def(du, base_vr, add_idx);
      if (copy_idx >= 0) {
        IRQuadCompact *copy_q = &ir->compact_instructions[copy_idx];
        if (copy_q->op == TCCIR_OP_ASSIGN) {
          IROperand copy_dest = tcc_ir_op_get_dest(ir, copy_q);
          IROperand copy_src = tcc_ir_op_get_src1(ir, copy_q);
          if (!copy_dest.is_lval && !copy_src.is_lval && irop_has_vreg(copy_src)) {
            final_base_op = copy_src;
            unwrap_idx = copy_idx;
          }
        }
      }
    }
  }

  int check_from = (unwrap_idx >= 0) ? unwrap_idx : add_idx;
  int32_t final_base_vr = irop_has_vreg(final_base_op) ? irop_get_vreg(final_base_op) : -1;
  if (!ir_xform_indexed_operands_hold(ir, check_from, i, final_base_vr, -1))
    return 0;
  if (uses > 1 && !disp_all_uses_foldable(ir, add_idx, addr_vr, final_base_vr))
    return 0;

  base_op = final_base_op;
  if (unwrap_idx >= 0)
    ir->compact_instructions[unwrap_idx].op = TCCIR_OP_NOP;

  tcc_ir_pool_ensure(ir, 4);
  int new_base_idx = ir->iroperand_pool_count;
  if (new_base_idx + 4 > ir->iroperand_pool_capacity)
    return 0;
  tcc_ir_pool_add(ir, IROP_NONE);
  tcc_ir_pool_add(ir, IROP_NONE);
  tcc_ir_pool_add(ir, IROP_NONE);
  tcc_ir_pool_add(ir, IROP_NONE);

  IROperand index_imm = irop_make_imm32(0, imm, IROP_BTYPE_INT32);
  IROperand scale_imm = irop_make_imm32(0, 0, IROP_BTYPE_INT32);

  if (is_store) {
    IROperand base_for_store = base_op;
    base_for_store.is_lval = 0;
    /* Carry the access marks from the replaced deref operand: the backend's
     * 64-bit indexed lowering assumes alignment (LDRD/STRD), and the store
     * DSE passes must still see whether the access is volatile. */
    irop_carry_access_marks(&base_for_store, orig_dest);
    irop_indexed_store_val(&orig_src1, orig_dest);
    ir->iroperand_pool[new_base_idx + 0] = base_for_store;
    ir->iroperand_pool[new_base_idx + 1] = orig_src1;
    ir->iroperand_pool[new_base_idx + 2] = index_imm;
    ir->iroperand_pool[new_base_idx + 3] = scale_imm;
    q->op = TCCIR_OP_STORE_INDEXED;
  } else {
    IROperand base_for_load = base_op;
    base_for_load.is_lval = 0;
    irop_carry_access_marks(&base_for_load, orig_src1);
    IROperand new_dest = orig_dest;
    if (q->op == TCCIR_OP_ASSIGN) {
      new_dest.btype = addr_op.btype;
      new_dest.is_unsigned = addr_op.is_unsigned;
    }
    ir->iroperand_pool[new_base_idx + 0] = new_dest;
    ir->iroperand_pool[new_base_idx + 1] = base_for_load;
    ir->iroperand_pool[new_base_idx + 2] = index_imm;
    ir->iroperand_pool[new_base_idx + 3] = scale_imm;
    q->op = TCCIR_OP_LOAD_INDEXED;
  }
  q->operand_base = new_base_idx;

  if (uses == 1) {
    add_q->op = TCCIR_OP_NOP;
  } else {
    int still_used = 0;
    for (int j = add_idx + 1; j < ir->next_instruction_index; j++) {
      IRQuadCompact *jq = &ir->compact_instructions[j];
      if (jq->op != TCCIR_OP_NOP && disp_quad_mentions_vreg(ir, jq, addr_vr)) {
        still_used = 1;
        break;
      }
    }
    if (!still_used)
      add_q->op = TCCIR_OP_NOP;
  }
  return 1;
}

int tcc_ir_opt_gens_disp_ex(IROptCtx *ctx)
{
  tcc_ir_opt_ctx_require_du(ctx);
  OPT_FLAT_SWITCH_WALK(ctx, i, op,
    case TCCIR_OP_LOAD:
    case TCCIR_OP_STORE:
    case TCCIR_OP_ASSIGN:
      _comb_changes += opt_dsl_dispatch_disp_flat(ctx, i);
      break;
  );
}
