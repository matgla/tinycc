/*
 *  TCC IR - Dead temp-local elimination (flat, pre-SSA)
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

#include <limits.h>

#include "ir.h"
#include "opt.h"
#include "opt_engine.h"
#include "opt_du.h"
#include "opt_xform.h"
#include "opt_utils.h"
#include "opt_alias.h"
#include "opt_loop_utils.h"


/* Eliminate non-call writes to anonymous TEMP_LOCAL slots (vreg [-9,-2]) with no later reader. */

static int dtl_read_operand(TCCIRState *ir, IRQuadCompact *p, int k, IROperand *out)
{
  if (k == 0) { if (!irop_config[p->op].has_dest) return 0; *out = tcc_ir_op_get_dest(ir, p); return 1; }
  if (k == 1) { if (!irop_config[p->op].has_src1) return 0; *out = tcc_ir_op_get_src1(ir, p); return 1; }
  if (!irop_config[p->op].has_src2) return 0;
  *out = tcc_ir_op_get_src2(ir, p);
  return 1;
}

int tcc_ir_opt_dead_temp_local_elim(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  if (n == 0)
    return 0;
  int changes = 0;
  /* Reverse order: NOP'ing the last write clears the forward window for earlier writes. */
  IR_FOR_EACH_INSTR_RANGE_REV(ir, i, n - 1, 0) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    /* Calls (and their PARAMs) are eliminated by a separate pass; skip here. */
    if (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID)
      continue;
    if (!irop_config[q->op].has_dest)
      continue;
    IROperand dest = tcc_ir_op_get_dest(ir, q);
    if (irop_get_tag(dest) != IROP_TAG_STACKOFF || !irop_is_local(dest))
      continue;
    int32_t dest_vr = irop_get_vreg(dest);
    if (dest_vr > -2 || dest_vr < -9)
      continue;
    /* A struct operand does not carry its width (dead_local_slot poisons such
     * a slot for the same reason); the 4 bytes assumed below could drop a
     * write whose tail is read. */
    if (irop_get_btype(dest) == IROP_BTYPE_STRUCT)
      continue;
    int my_off = irop_get_stack_offset(dest);
    int my_w = ir_opt_store_btype_size_bytes(irop_get_btype(dest));
    if (my_w <= 0) my_w = irop_is_64bit(dest) ? 8 : 4;
    if (dest.is_complex) my_w *= irop_complex_mul(dest);
    if (my_w <= 0 || my_w > 64) continue;
    /* Byte-precise forward scan: live_mask bit b = byte (my_off+b) still holds our value. */
    uint64_t live_mask = (my_w >= 64) ? ~(uint64_t)0 : ((uint64_t)1 << my_w) - 1;
    int alive = 0;
    int dead = 0;
    /* This walks the listing, not the flow.  A later write proves this store dead
     * only while every path from it must reach that write, so not past a branch:
     * the next arm of `c ? a : b` also writes the result, and never runs after
     * this one.  A branch back means a reader above the store runs later, too. */
    int past_branch = 0;
    for (int j = i + 1; j < n && !alive && !dead; j++) {
      IRQuadCompact *p = &ir->compact_instructions[j];
      if (p->op == TCCIR_OP_NOP)
        continue;
      if (p->op == TCCIR_OP_JUMP || p->op == TCCIR_OP_JUMPIF) {
        if (tcc_ir_op_get_dest(ir, p).u.imm32 <= i)
          alive = 1;
        past_branch = 1;
        continue;
      }
      if (ir_op_has(p->op, IR_HZ_BRANCH)) {
        alive = 1; /* IJUMP, SWITCH_TABLE: could go anywhere */
        continue;
      }
      if (ir_op_has(p->op, IROP_A_NO_FALLTHROUGH))
        past_branch = 1;
      /* An instruction's sources read before its destination is written:
       * `slot <- slot FADD x` keeps the earlier store of slot alive (the
       * real part of a complex sum, accumulated in place). */
      static const int k_order[3] = {1, 2, 0};
      for (int ki = 0; ki < 3 && !alive && !dead; ki++) {
        const int k = k_order[ki];
        IROperand po;
        if (!dtl_read_operand(ir, p, k, &po)) continue;
        if (irop_get_vreg(po) != dest_vr) continue;
        /* A struct-typed read of the slot -- a by-value struct argument, `PARAM
         * ?slot` -- covers the whole struct, but its width is not in the
         * operand, and taking it as 4 bytes dropped the store of every later
         * word: `f(c ? g() : h())` with an 8-byte struct passed only its first
         * word (the self-hosted tcc emitted 0x0000 for `cond ? th_uxtb(..) :
         * th_sxtb(..)`).  Count it as a read of all of it. */
        if (k != 0 && irop_get_btype(po) == IROP_BTYPE_STRUCT) {
          alive = 1;
          continue;
        }
        int po_off = irop_get_stack_offset(po);
        int po_w = ir_opt_store_btype_size_bytes(irop_get_btype(po));
        if (po_w <= 0) po_w = irop_is_64bit(po) ? 8 : 4;
        if (po.is_complex) po_w *= irop_complex_mul(po);
        /* Clamp [po_off,po_off+po_w) to byte range [lo,hi) within our slot. */
        int lo = po_off - my_off;
        int hi = lo + po_w;
        if (lo < 0) lo = 0;
        if (hi > my_w) hi = my_w;

        if (k == 0 && irop_config[p->op].has_dest) {
          /* Subsequent write to our vreg — clobber overlapping bytes. */
          if (lo < hi && !past_branch) {
            uint64_t mask = (hi - lo >= 64) ? ~(uint64_t)0 : ((uint64_t)1 << (hi - lo)) - 1;
            live_mask &= ~(mask << lo);
            if (live_mask == 0) dead = 1;
          }
          continue;
        }
        if (po.is_lval) {
          /* LVAL source — direct memory read of our slot. */
          if (lo < hi) {
            uint64_t mask = (hi - lo >= 64) ? ~(uint64_t)0 : ((uint64_t)1 << (hi - lo)) - 1;
            if (live_mask & (mask << lo)) alive = 1;
          }
          continue;
        }
        /* Non-LVAL addr-of: resolve one LEA/ASSIGN hop to a PARAM whose call has a constant size. */
        int param_idx = -1;
        int pidx = -1;
        int sz = -1;
        if ((p->op == TCCIR_OP_FUNCPARAMVAL || p->op == TCCIR_OP_FUNCPARAMVOID) && k == 1) {
          param_idx = j;
        } else if ((p->op == TCCIR_OP_ASSIGN || p->op == TCCIR_OP_LEA) && k == 1) {
          int32_t pd_vr = tcc_ir_op_dest_vreg(ir, p);
          if (pd_vr >= 0 && TCCIR_DECODE_VREG_TYPE(pd_vr) == TCCIR_VREG_TYPE_TEMP) {
            int hit = -1;
            int multi = 0;
            for (int m = j + 1; m < n && !multi; m++) {
              IRQuadCompact *mq = &ir->compact_instructions[m];
              if (mq->op == TCCIR_OP_NOP) continue;
              for (int mk = 0; mk < 3 && !multi; mk++) {
                IROperand mo;
                if (!dtl_read_operand(ir, mq, mk, &mo)) continue;
                if (irop_get_vreg(mo) != pd_vr) continue;
                if ((mq->op == TCCIR_OP_FUNCPARAMVAL || mq->op == TCCIR_OP_FUNCPARAMVOID) &&
                    mk == 1 && hit < 0) {
                  hit = m;
                } else {
                  multi = 1;
                }
              }
            }
            if (!multi && hit >= 0) param_idx = hit;
          }
        }
        if (param_idx >= 0) {
          IRQuadCompact *pp = &ir->compact_instructions[param_idx];
          uint32_t enc = (uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, pp));
          int cid = TCCIR_DECODE_CALL_ID(enc);
          pidx = TCCIR_DECODE_PARAM_IDX(enc);
          for (int m = param_idx + 1; m < n; m++) {
            IRQuadCompact *cq = &ir->compact_instructions[m];
            if (cq->op != TCCIR_OP_FUNCCALLVOID && cq->op != TCCIR_OP_FUNCCALLVAL) continue;
            if (TCCIR_DECODE_CALL_ID((uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, cq))) != cid)
              continue;
            Sym *callee = irop_get_sym_ex(ir, tcc_ir_op_get_src1(ir, cq));
            if (!callee) break;
            const char *nm = ir_opt_helper_table_name(callee);
            if (!nm) break;
            int sz_pidx = -1;
            int ms_fill_idx;
            if (ir_opt_memset_params(nm, &sz_pidx, &ms_fill_idx))
            {
              /* sz_pidx set */
            }
            else if (!strcmp(nm, "__aeabi_memmove") || !strcmp(nm, "__aeabi_memcpy") ||
                     !strcmp(nm, "memmove") || !strcmp(nm, "memcpy"))
              sz_pidx = 2;
            else if (!strcmp(nm, "__aeabi_memmove4") || !strcmp(nm, "__aeabi_memmove8") ||
                     !strcmp(nm, "__aeabi_memcpy4") || !strcmp(nm, "__aeabi_memcpy8"))
              sz_pidx = 1;
            if (sz_pidx < 0 || (pidx != 0 && pidx != 1)) break;
            IROperand sz_op;
            if (!ir_opt_get_call_param_operand(ir, m, sz_pidx, &sz_op)) break;
            if (irop_get_tag(sz_op) != IROP_TAG_IMM32) break;
            sz = (int)irop_get_imm64_ex(ir, sz_op);
            break;
          }
        }
        if (sz <= 0) {
          /* Couldn't bound the access — pessimistically alive. */
          alive = 1;
          continue;
        }
        int rlo = po_off - my_off;
        int rhi = rlo + sz;
        if (rlo < 0) rlo = 0;
        if (rhi > my_w) rhi = my_w;
        if (rlo >= rhi) continue; /* range disjoint from our live bytes */
        uint64_t mask = (rhi - rlo >= 64) ? ~(uint64_t)0 : ((uint64_t)1 << (rhi - rlo)) - 1;
        mask <<= rlo;
        if (pidx == 0) {
          /* Write through addr-of-our-slot. */
          if (!past_branch) {
            live_mask &= ~mask;
            if (live_mask == 0) dead = 1;
          }
        } else if (live_mask & mask) {
          alive = 1;
        }
      }
    }
    if (alive)
      continue;
    LOG_IR_GEN("DEAD TEMP_LOCAL: nop op=%d at i=%d (vr=%d off=%d w=%d %s)",
               q->op, i, dest_vr, my_off, my_w, dead ? "overwritten" : "no-reader");
    q->op = TCCIR_OP_NOP;
    changes++;
  }
  return changes;
}
