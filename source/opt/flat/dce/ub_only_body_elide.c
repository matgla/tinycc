/*
 *  TCC IR - UB-only body elide pass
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
#include "opt.h"
#include "opt_engine.h"
#include "opt_xform.h"
#include "opt_alias.h"
#include "opt_utils.h"
#include "opt_du.h"
#include "opt_loop_utils.h"
#include "cfg.h"
#include "licm.h"

int tcc_ir_opt_ub_only_body_elide(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  if (n == 0)
    return 0;
  if (!tcc_state || TCC_OPT(tcc_state, optimize) < 2)
    return 0;
  /* A nested function's StackLoc reads are the PARENT's slots, reached through
   * the static chain -- initialised by the parent, not uninitialised locals of
   * this frame.  `void set(void) { *p = v; }` read p and v that way, was taken
   * for a body whose only effect is UB, and was emptied. */
  if (ir->has_static_chain)
    return 0;

  /* First pass: inventory STOREs and bail on ops that block whole-function elision. */
  int has_store = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;

    switch (q->op)
    {
    /* Externally observable / unmodellable — can't elide. */
    case TCCIR_OP_FUNCCALLVAL:
    case TCCIR_OP_FUNCCALLVOID:
    case TCCIR_OP_FUNCPARAMVAL:
    case TCCIR_OP_FUNCPARAMVOID:
    case TCCIR_OP_CALLSEQ_BEGIN:
    case TCCIR_OP_CALLARG_REG:
    case TCCIR_OP_CALLARG_STACK:
    case TCCIR_OP_CALLSEQ_END:
    case TCCIR_OP_INLINE_ASM:
    case TCCIR_OP_ASM_INPUT:
    case TCCIR_OP_ASM_OUTPUT:
    case TCCIR_OP_RETURNVALUE: /* non-void return: can't drop the return value */
    case TCCIR_OP_TRAP:
    case TCCIR_OP_IJUMP:
    case TCCIR_OP_SETJMP:
    case TCCIR_OP_LONGJMP:
    case TCCIR_OP_NL_SETJMP:
    case TCCIR_OP_NL_LONGJMP:
    case TCCIR_OP_BUILTIN_APPLY_ARGS:
    case TCCIR_OP_BUILTIN_APPLY:
    case TCCIR_OP_BUILTIN_RETURN:
    case TCCIR_OP_VLA_ALLOC:
    case TCCIR_OP_VLA_SP_SAVE:
    case TCCIR_OP_VLA_SP_RESTORE:
    case TCCIR_OP_BLOCK_COPY:
    case TCCIR_OP_INIT_CHAIN_SLOT:
    case TCCIR_OP_PREFETCH:
    case TCCIR_OP_SWITCH_TABLE:
    case TCCIR_OP_SWITCH_LOAD:
      return 0;
    case TCCIR_OP_STORE:
    case TCCIR_OP_STORE_INDEXED:
    case TCCIR_OP_STORE_POSTINC:
      has_store = 1;
      break;
    default:
      break;
    }

    if (ir_opt_instr_has_volatile_sym_or_access(ir, q))
      return 0;
  }

  /* No STOREs → nothing to elide. */
  if (!has_store)
    return 0;

#define UB_ELIDE_MAX_VAR_POS 1024
#define UB_ELIDE_MAX_TEMPS 8192
#define UB_ELIDE_MAX_STACK_OFFS 256
  uint8_t var_written[(UB_ELIDE_MAX_VAR_POS + 7) / 8] = {0};
  uint8_t var_addr_taken[(UB_ELIDE_MAX_VAR_POS + 7) / 8] = {0};
  uint8_t temp_tainted[(UB_ELIDE_MAX_TEMPS + 7) / 8] = {0};
  /* Byte ranges [lo, hi) of the frame directly written or reachable through a
   * taken address; a read overlapping none of them is uninit.  `overflow`
   * (too many ranges, or a range that cannot be bounded) turns the stack-slot
   * classification off: no read is then proven uninit. */
  int32_t stack_blocked_lo[UB_ELIDE_MAX_STACK_OFFS];
  int32_t stack_blocked_hi[UB_ELIDE_MAX_STACK_OFFS];
  int stack_blocked_count = 0;
  int stack_blocked_overflow = 0;

  /* Inventory VAR writes and address-takes. */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    for (int k = 0; k <= 2; k++)
    {
      IROperand op;
      if (!ir_opt_get_operand(ir, q, k, &op))
        continue;
      /* Bare STACKOFF operand touched other than by a pure read: treat slot as initialised. */
      if (!stack_blocked_overflow && irop_get_tag(op) == IROP_TAG_STACKOFF && irop_is_local(op) && irop_get_vreg(op) == -1)
      {
        int32_t off = irop_get_stack_offset(op);
        int lo = off, hi = off;
        if (!op.is_lval)
        {
          /* Addr[StackLoc[X]]: the pointer reaches its whole object (a 16-byte
           * array filled through `&tmp[i]` and copied out word by word). */
          if (!tcc_ir_frame_object_at(ir, off, &lo, &hi))
            stack_blocked_overflow = 1;
        }
        else if (k == 0)
        {
          /* Direct write: the bytes it covers, not just its first word. */
          int w = ir_opt_store_btype_size_bytes(irop_get_btype(op));
          if (w <= 0)
            stack_blocked_overflow = 1;
          hi = off + w;
        }
        if (hi > lo && !stack_blocked_overflow)
        {
          if (stack_blocked_count >= UB_ELIDE_MAX_STACK_OFFS)
            stack_blocked_overflow = 1;
          else
          {
            stack_blocked_lo[stack_blocked_count] = lo;
            stack_blocked_hi[stack_blocked_count++] = hi;
          }
        }
      }
      int32_t vr = irop_get_vreg(op);
      if (vr < 0)
        continue;
      if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR)
        continue;
      if (irop_is_local(op) && !op.is_lval)
      {
        int pos = TCCIR_DECODE_VREG_POSITION(vr);
        if (pos >= 0 && pos < UB_ELIDE_MAX_VAR_POS)
          var_addr_taken[pos >> 3] |= (uint8_t)(1u << (pos & 7));
      }
    }
    if (q->op == TCCIR_OP_LEA && irop_config[q->op].has_src1)
    {
      int32_t vr = tcc_ir_op_src1_vreg(ir, q);
      if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR)
      {
        int pos = TCCIR_DECODE_VREG_POSITION(vr);
        if (pos >= 0 && pos < UB_ELIDE_MAX_VAR_POS)
          var_addr_taken[pos >> 3] |= (uint8_t)(1u << (pos & 7));
      }
    }
    /* Any VAR appearing as dest is "written" at some point. */
    if (irop_config[q->op].has_dest)
    {
      int32_t dvr = tcc_ir_op_dest_vreg(ir, q);
      if (dvr >= 0 && TCCIR_DECODE_VREG_TYPE(dvr) == TCCIR_VREG_TYPE_VAR)
      {
        int pos = TCCIR_DECODE_VREG_POSITION(dvr);
        /* Out-of-range position: skip; its reads won't be classed uninit either. Safe. */
        if (pos >= 0 && pos < UB_ELIDE_MAX_VAR_POS)
          var_written[pos >> 3] |= (uint8_t)(1u << (pos & 7));
      }
    }
  }

  /* Classify a source operand as tainted (reads an uninit VAR or uninit stack slot). */
#define SRC_IS_UNINIT_READ(sop) ({                                                                                     \
    int _t = 0;                                                                                                        \
    int32_t _vr = irop_get_vreg(sop);                                                                                  \
    if (_vr >= 0 && TCCIR_DECODE_VREG_TYPE(_vr) == TCCIR_VREG_TYPE_VAR && !(irop_is_local((sop)) && !(sop).is_lval))         \
    {                                                                                                                  \
      int _p = TCCIR_DECODE_VREG_POSITION(_vr);                                                                        \
      if (_p >= 0 && _p < UB_ELIDE_MAX_VAR_POS &&                                                                      \
          !(var_written[_p >> 3] & (uint8_t)(1u << (_p & 7))) &&                                                       \
          !(var_addr_taken[_p >> 3] & (uint8_t)(1u << (_p & 7))))                                                      \
        _t = 1;                                                                                                        \
    }                                                                                                                  \
    /* Bare stack-slot read (StackLoc[X] as a value source, vreg=-1); the     \
     * incoming argument area (is_param) holds the caller's arguments. */                                              \
    if (!_t && !stack_blocked_overflow && irop_get_tag(sop) == IROP_TAG_STACKOFF &&                                    \
        irop_is_local((sop)) && (sop).is_lval && !(sop).is_param && irop_get_vreg(sop) == -1)                                \
    {                                                                                                                  \
      int32_t _off = irop_get_stack_offset(sop);                                                                       \
      int _w = ir_opt_store_btype_size_bytes(irop_get_btype(sop));                                                     \
      int _blocked = _w <= 0; /* a read of unknown width is never proven uninit */                                     \
      for (int _s = 0; _s < stack_blocked_count && !_blocked; _s++)                                                    \
        if (_off < stack_blocked_hi[_s] && _off + _w > stack_blocked_lo[_s])                                           \
        {                                                                                                              \
          _blocked = 1;                                                                                                \
          break;                                                                                                       \
        }                                                                                                              \
      if (!_blocked)                                                                                                   \
        _t = 1;                                                                                                        \
    }                                                                                                                  \
    _t;                                                                                                                \
  })

#define TEMP_IS_TAINTED(sop) ({                                                                                        \
    int _t = 0;                                                                                                        \
    int32_t _vr = irop_get_vreg(sop);                                                                                  \
    if (_vr >= 0 && TCCIR_DECODE_VREG_TYPE(_vr) == TCCIR_VREG_TYPE_TEMP)                                               \
    {                                                                                                                  \
      int _p = TCCIR_DECODE_VREG_POSITION(_vr);                                                                        \
      if (_p >= 0 && _p < UB_ELIDE_MAX_TEMPS &&                                                                        \
          (temp_tainted[_p >> 3] & (uint8_t)(1u << (_p & 7))))                                                         \
        _t = 1;                                                                                                        \
    }                                                                                                                  \
    _t;                                                                                                                \
  })

  /* Greatest fixpoint: a TEMP is tainted only when ALL of its definitions read
     an uninit value or a tainted TEMP.  After phi resolution a TEMP may have
     one definition per incoming edge, so tainting on "any def" treats a store
     that is UB on only one path as unconditional UB. */
  uint8_t temp_has_def[(UB_ELIDE_MAX_TEMPS + 7) / 8] = {0};
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    int32_t dvr = tcc_ir_op_dest_vreg(ir, q);
    if (dvr < 0 || TCCIR_DECODE_VREG_TYPE(dvr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    if (tcc_ir_op_dest_is_lval(ir, q) ||
        q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC)
      continue;
    int dpos = TCCIR_DECODE_VREG_POSITION(dvr);
    if (dpos < 0 || dpos >= UB_ELIDE_MAX_TEMPS)
      continue;
    temp_has_def[dpos >> 3] |= (uint8_t)(1u << (dpos & 7));
    temp_tainted[dpos >> 3] |= (uint8_t)(1u << (dpos & 7));
  }
  for (int iter = 0; iter < 16; iter++)
  {
    int changed = 0;
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
        continue;
      int32_t dvr = tcc_ir_op_dest_vreg(ir, q);
      if (dvr < 0 || TCCIR_DECODE_VREG_TYPE(dvr) != TCCIR_VREG_TYPE_TEMP)
        continue;
      /* dest with is_lval (or STORE-family base) is an address, not a new TEMP value — skip. */
      if (tcc_ir_op_dest_is_lval(ir, q) ||
          q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC)
        continue;
      int dpos = TCCIR_DECODE_VREG_POSITION(dvr);
      if (dpos < 0 || dpos >= UB_ELIDE_MAX_TEMPS)
        continue;
      if (!(temp_tainted[dpos >> 3] & (uint8_t)(1u << (dpos & 7))))
        continue;

      int def_tainted = 0;
      if (irop_config[q->op].has_src1)
      {
        IROperand s = tcc_ir_op_get_src1(ir, q);
        if (SRC_IS_UNINIT_READ(s) || TEMP_IS_TAINTED(s))
          def_tainted = 1;
      }
      if (!def_tainted && irop_config[q->op].has_src2)
      {
        IROperand s = tcc_ir_op_get_src2(ir, q);
        if (SRC_IS_UNINIT_READ(s) || TEMP_IS_TAINTED(s))
          def_tainted = 1;
      }

      if (!def_tainted)
      {
        temp_tainted[dpos >> 3] &= (uint8_t)~(1u << (dpos & 7));
        changed = 1;
      }
    }
    if (!changed)
      break;
  }
  (void)temp_has_def;

  /* Verify every STORE has a tainted address. */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_STORE_INDEXED && q->op != TCCIR_OP_STORE_POSTINC)
      continue;

    /* Address operand: dest for all three STORE forms (the base pointer). */
    IROperand dop = tcc_ir_op_get_dest(ir, q);
    int32_t dvr = irop_get_vreg(dop);
    int tainted = 0;

    if (dvr >= 0 && TCCIR_DECODE_VREG_TYPE(dvr) == TCCIR_VREG_TYPE_TEMP)
    {
      if (TEMP_IS_TAINTED(dop))
        tainted = 1;
    }
    else if (dvr >= 0 && TCCIR_DECODE_VREG_TYPE(dvr) == TCCIR_VREG_TYPE_VAR && dop.is_lval && !irop_is_local(dop))
    {
      /* Store-through a non-local VAR slot: uninit VAR means garbage address. */
      int p = TCCIR_DECODE_VREG_POSITION(dvr);
      if (p >= 0 && p < UB_ELIDE_MAX_VAR_POS &&
          !(var_written[p >> 3] & (uint8_t)(1u << (p & 7))) &&
          !(var_addr_taken[p >> 3] & (uint8_t)(1u << (p & 7))))
        tainted = 1;
    }

    if (!tainted)
      return 0; /* a STORE has a real, well-defined address — can't elide */
  }

#undef SRC_IS_UNINIT_READ
#undef TEMP_IS_TAINTED
#undef UB_ELIDE_MAX_VAR_POS
#undef UB_ELIDE_MAX_TEMPS
#undef UB_ELIDE_MAX_STACK_OFFS

  LOG_IR_GEN("UB-ELIDE: collapsing function body to empty "
             "(every STORE goes through uninit-pointer address — whole-function UB)");

  /* NOP everything — codegen emits a bare prologue + bx lr. */
  ir_opt_nop_body(ir, n);

  ir_opt_reset_body_regs(ir);

  return 1;
}
