/*
 *  TCC IR - SSA straight-line global store DSE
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
#include "ssa_opt.h"
#include "opt_utils.h"
#include "global_store_dse.h"


/* Jump targets are recomputed from live JUMP/JUMPIFs: the is_jump_target flags persist on folded guards' merge points. */
typedef struct GSDPend { Sym *sym; int64_t addend; int idx; } GSDPend;

/* A symref read kills only that symbol's pending stores, a stack read kills none, any other deref kills all. */
static void gsd_read_reset(TCCIRState *ir, IROperand op, GSDPend *pend, int *np)
{
  if (!op.is_lval)
    return;
  if (irop_is_sym(op)) {
    IRPoolSymref *ref = irop_get_symref_ex(ir, op);
    if (ref && ref->sym) {
      for (int k = 0; k < *np;) {
        if (pend[k].sym == ref->sym)
          pend[k] = pend[--(*np)];
        else
          k++;
      }
      return;
    }
    *np = 0;
    return;
  }
  if (op.tag == IROP_TAG_STACKOFF || irop_is_local(op) || irop_is_llocal(op))
    return;
  *np = 0;
}

int ssa_opt_global_store_dse(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  int n = ir->next_instruction_index;
  if (n <= 0)
    return 0;
  enum { GSD_CAP = 16 };
  GSDPend pend[GSD_CAP];
  int np = 0;
  int changes = 0;

  uint8_t *is_target = tcc_mallocz((size_t)(n + 7) / 8);
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_IJUMP || q->op == TCCIR_OP_SWITCH_TABLE ||
        q->op == TCCIR_OP_INLINE_ASM) {
      /* Targets we can't enumerate — a kill across one could be observed. */
      tcc_free(is_target);
      return 0;
    }
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) {
      int t = (int)tcc_ir_op_dest_imm(ir, q);
      if (t >= 0 && t < n)
        is_target[t / 8] |= (uint8_t)(1 << (t % 8));
    }
  }

  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (is_target[i / 8] & (1 << (i % 8)))
      np = 0;
    if (q->op == TCCIR_OP_NOP)
      continue;

    if (q->op == TCCIR_OP_STORE) {
      IROperand dest = tcc_ir_op_get_dest(ir, q);
      if (irop_is_sym(dest) && dest.is_lval && !tcc_ir_op_src1_is_lval(ir, q) &&
          irop_get_btype(dest) == IROP_BTYPE_INT32) {
        IRPoolSymref *ref = irop_get_symref_ex(ir, dest);
        if (ref && ref->sym && !(ref->sym->type.t & VT_VOLATILE) && !tcc_ir_instr_access_is_volatile(ir, q)) {
          for (int k = 0; k < np; k++) {
            if (pend[k].sym == ref->sym && pend[k].addend == ref->addend) {
              ssa_opt_nop_instr(ctx, pend[k].idx);
              changes++;
              pend[k] = pend[--np];
              break;
            }
          }
          if (np < GSD_CAP) {
            pend[np].sym = ref->sym;
            pend[np].addend = ref->addend;
            pend[np].idx = i;
            np++;
          }
          continue;
        }
      }
      np = 0;
      continue;
    }

    /* Deny by default: every op with a hazard of its own (calls, branches, asm,
     * __builtin_apply, setjmp/longjmp, pointer-based loads and stores, VLA, chain and
     * call-sequence ops) may read the global.  A plain LOAD is resolved below against
     * the symbol it names; flag traffic and prefetch hints are harmless. */
    if ((q->op != TCCIR_OP_LOAD &&
         ir_op_has(q->op, IR_HZ_FROM_OP & ~(IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ | IR_HZ_HINT))) ||
        tcc_ir_instr_access_is_volatile(ir, q)) {
      np = 0;
      continue;
    }
    if (irop_config[q->op].has_src1)
      gsd_read_reset(ir, tcc_ir_op_get_src1(ir, q), pend, &np);
    if (irop_config[q->op].has_src2)
      gsd_read_reset(ir, tcc_ir_op_get_src2(ir, q), pend, &np);
    if (q->op == TCCIR_OP_MLA)
      gsd_read_reset(ir, tcc_ir_op_get_accum(ir, q), pend, &np);
  }
  tcc_free(is_target);
  return changes;
}
