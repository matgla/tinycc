/*
 *  TCC IR - SSA DCE: dead overwrite stores (stack slots)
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
#include "dce_common.h"
#include "dce_passes.h"
#include <limits.h>


#define DOS_PEND_MAX 32
typedef struct { int idx; int32_t base; int off; int width; } DosPending;

static void dos_evict_overlapping(DosPending *pending, int *npending,
                                  int off, int width)
{
  for (int k = 0; k < *npending;) {
    int po = pending[k].off, pw = pending[k].width;
    if (off < po + pw && off + width > po)
      pending[k] = pending[--(*npending)];
    else
      k++;
  }
}

static int sl_resolve_direct_op(IRSSAOptCtx *ctx, IROperand op,
                                int temp_width_btype, int32_t *out_base,
                                int *out_off, int *out_width, int *out_unknown)
{
  if (op.tag == IROP_TAG_STACKOFF && op.is_lval && irop_is_local(op) &&
      !irop_is_llocal(op)) {
    int32_t vr = irop_get_vreg(op);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR) {
      int w = sl_store_byte_width(irop_get_btype(op));
      if (w == 0) {
        *out_unknown = 1;
        return 0;
      }
      *out_off = irop_get_stack_offset(op);
      *out_width = w;
      return 1;
    }
  }

  if (op.tag == IROP_TAG_VREG && op.is_lval) {
    int32_t vr = irop_get_vreg(op);
    if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP) {
      int32_t bv = -1;
      int eff = ssa_opt_resolve_lea_stackloc_ex(ctx, vr, &bv);
      if (eff != INT_MIN) {
        int w = sl_store_byte_width(temp_width_btype);
        if (w == 0) {
          *out_unknown = 1;
          return 0;
        }
        if (out_base)
          *out_base = bv;
        *out_off = eff;
        *out_width = w;
        return 1;
      }
    }
    *out_unknown = 1;
    return 0;
  }

  *out_unknown = 1;
  return 0;
}

/* Distinct `&VAR` objects all share offset 0, so aliasing needs (out_base, off) to match. */
static int sl_resolve_store_offset(IRSSAOptCtx *ctx, int instr_idx,
                                   int32_t *out_base, int *out_off, int *out_width,
                                   int *out_unknown)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[instr_idx];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  *out_unknown = 0;
  *out_base = -1;

  if (q->op == TCCIR_OP_STORE_INDEXED) {
    int32_t bv = -1;
    int eff = ssa_opt_indirect_stack_offset_ex(ctx, q, SSA_OPT_INDIRECT_DEST, &bv);
    if (eff == INT_MIN) {
      *out_unknown = 1;
      return 0;
    }
    /* Width comes from the stored value: the dest btype is the pointer's, not the access. */
    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    int w = sl_store_byte_width(irop_get_btype(src1));
    if (w == 0) {
      *out_unknown = 1;
      return 0;
    }
    *out_base = bv;
    *out_off = eff;
    *out_width = w;
    return 1;
  }

  if (q->op != TCCIR_OP_STORE)
    return 0;

  return sl_resolve_direct_op(ctx, dest, irop_get_btype(dest),
                              out_base, out_off, out_width, out_unknown);
}

static int sl_resolve_load_offset(IRSSAOptCtx *ctx, int instr_idx,
                                  int *out_off, int *out_width, int *out_unknown)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[instr_idx];
  IROperand src1 = tcc_ir_op_get_src1(ir, q);
  *out_unknown = 0;

  if (q->op == TCCIR_OP_LOAD_INDEXED) {
    int eff = ssa_opt_indirect_stack_offset(ctx, q, SSA_OPT_INDIRECT_SRC1);
    if (eff == INT_MIN) {
      *out_unknown = 1;
      return 0;
    }
    int w = sl_store_byte_width(tcc_ir_op_dest_btype(ir, q));
    if (w == 0) {
      *out_unknown = 1;
      return 0;
    }
    *out_off = eff;
    *out_width = w;
    return 1;
  }

  if (q->op != TCCIR_OP_LOAD &&
      !(q->op == TCCIR_OP_ASSIGN && src1.is_lval))
    return 0;

  return sl_resolve_direct_op(ctx, src1, tcc_ir_op_dest_btype(ir, q),
                              NULL, out_off, out_width, out_unknown);
}

int dce_dead_overwrite_stores(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  int n = ir->next_instruction_index;
  int changes = 0;

  if (!cfg || cfg->num_blocks == 0 || n == 0)
    return 0;

  for (int b = 0; b < cfg->num_blocks; b++) {
    IRBasicBlock *bb = &cfg->blocks[b];
    DosPending pending[DOS_PEND_MAX];
    int npending = 0;

    for (int i = bb->start_idx; i < bb->end_idx; i++) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;

      /* Calls and terminators may touch arbitrary memory through escaped pointers. */
      if (q->op == TCCIR_OP_FUNCCALLVOID || q->op == TCCIR_OP_FUNCCALLVAL ||
          q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF ||
          q->op == TCCIR_OP_IJUMP || q->op == TCCIR_OP_SWITCH_TABLE ||
          q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID) {
        npending = 0;
        continue;
      }

      /* Deny by default: every other op with a hazard of its own (inline asm and its
       * ASM_INPUT/ASM_OUTPUT markers, __builtin_apply, setjmp/longjmp, VLA, chain and
       * call-sequence ops) may read a slot through an address it was handed or stored
       * earlier.  Only the load/store forms modelled below are exempt. */
      if (q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_STORE_INDEXED && q->op != TCCIR_OP_LOAD &&
          q->op != TCCIR_OP_LOAD_INDEXED && q->op != TCCIR_OP_LOAD_POSTINC &&
          ir_op_has(q->op, IR_HZ_FROM_OP & ~(IR_HZ_MEM_READ | IR_HZ_MEM_WRITE | IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ))) {
        npending = 0;
        continue;
      }

      /* Any is_lval source is a memory read; an unresolvable one may alias any store. */
      IROperand src_ops[3];
      int nops = dce_collect_src_ops(ir, q, src_ops);
      int saw_unresolved_deref = 0;
      for (int oi = 0; oi < nops; oi++) {
        IROperand s = src_ops[oi];
        if (!s.is_lval) {
          /* A plain PARAM/VAR vreg read of an address-taken variable reads
           * its home slot: a pending store through &var (base == sv, at
           * offset 0) may have written it.  Pending stores to other bases
           * write other variables; direct stack slots (base -1) are not
           * reached through a named home in this form. */
          if (s.tag == IROP_TAG_VREG) {
            int32_t sv = irop_get_vreg(s);
            if (sv >= 0 &&
                (TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_PARAM ||
                 TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_VAR) &&
                tcc_ir_vreg_flag_addrtaken_get(ir, sv)) {
              int w = sl_store_byte_width(irop_get_btype(s));
              if (w == 0)
                npending = 0;
              else
                for (int k = 0; k < npending;) {
                  if (pending[k].base == sv &&
                      0 < pending[k].off + pending[k].width && pending[k].off < w)
                    pending[k] = pending[--npending];
                  else
                    k++;
                }
            }
          }
          continue;
        }
        int eff = INT_MIN;
        int width = sl_store_byte_width(irop_get_btype(s));
        if (s.tag == IROP_TAG_STACKOFF && irop_is_local(s) && !irop_is_llocal(s)) {
          int32_t sv = irop_get_vreg(s);
          if (sv < 0 || TCCIR_DECODE_VREG_TYPE(sv) != TCCIR_VREG_TYPE_VAR)
            eff = irop_get_stack_offset(s);
        } else if (s.tag == IROP_TAG_VREG) {
          int32_t sv = irop_get_vreg(s);
          if (sv >= 0 && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP)
            eff = ssa_opt_resolve_lea_stackloc(ctx, sv);
        }
        if (eff == INT_MIN || width == 0) {
          saw_unresolved_deref = 1;
          break;
        }
        dos_evict_overlapping(pending, &npending, eff, width);
      }
      if (saw_unresolved_deref) {
        npending = 0;
        continue;
      }

      /* Pointer+index form: src1 is a non-lval base, so the sweep above misses it. */
      if (q->op == TCCIR_OP_LOAD_INDEXED || q->op == TCCIR_OP_LOAD_POSTINC) {
        int lo = 0, lw = 0, lu = 0;
        if (sl_resolve_load_offset(ctx, i, &lo, &lw, &lu)) {
          dos_evict_overlapping(pending, &npending, lo, lw);
        } else if (lu) {
          npending = 0;
        }
        continue;
      }

      /* Plain LOAD was already handled by the source-side sweep. */
      if (q->op == TCCIR_OP_LOAD)
        continue;

      if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED) {
        int so = 0, sw = 0, su = 0;
        int32_t sbase = -1;
        (void)su;
        int resolved = sl_resolve_store_offset(ctx, i, &sbase, &so, &sw, &su);
        if (!resolved) {
          /* An unresolved store goes through an external pointer: never a local slot. */
          continue;
        }

        for (int k = 0; k < npending;) {
          if (pending[k].base != sbase) {
            k++;
            continue;
          }
          int po = pending[k].off, pw = pending[k].width;
          if (po == so && pw == sw) {
            /* The overwritten store's value may be a volatile read. */
            if (!dce_instr_reads_volatile(ir, &ir->compact_instructions[pending[k].idx])) {
              ssa_opt_nop_instr(ctx, pending[k].idx);
              changes++;
            }
            pending[k] = pending[--npending];
          } else if (so < po + pw && so + sw > po) {
            pending[k] = pending[--npending];
          } else {
            k++;
          }
        }

        if (npending < DOS_PEND_MAX) {
          pending[npending].idx = i;
          pending[npending].base = sbase;
          pending[npending].off = so;
          pending[npending].width = sw;
          npending++;
        }
        continue;
      }

      /* STORE_POSTINC updates its base, so tracked offsets become unreliable. */
      if (q->op == TCCIR_OP_STORE_POSTINC) {
        npending = 0;
        continue;
      }

      /* Other ops may take a stack address as a value (BLOCK_COPY) — treat as a read. */
      for (int oi = 0; oi < nops; oi++) {
        IROperand s = src_ops[oi];
        if (s.is_lval)
          continue;
        /* A direct frame address (`Addr[StackLoc[N]]`) handed to a memory reader. */
        if (s.tag == IROP_TAG_STACKOFF && ir_op_has(q->op, IR_HZ_MEM_READ)) {
          npending = 0;
          break;
        }
        if (s.tag != IROP_TAG_VREG)
          continue;
        int32_t sv = irop_get_vreg(s);
        if (sv < 0 || TCCIR_DECODE_VREG_TYPE(sv) != TCCIR_VREG_TYPE_TEMP)
          continue;
        int eff = ssa_opt_resolve_lea_stackloc(ctx, sv);
        if (eff == INT_MIN)
          continue;
        /* Access size is unknown: a memory reader (BLOCK_COPY) may span the whole frame. */
        if (ir_op_has(q->op, IR_HZ_MEM_READ)) {
          npending = 0;
          break;
        }
        /* Otherwise it is address arithmetic: evict everything within a conservative window. */
        dos_evict_overlapping(pending, &npending, eff, 256);
      }
    }
  }

#undef DOS_PEND_MAX
  return changes;
}
