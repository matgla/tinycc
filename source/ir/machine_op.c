/*
 *  TCC IR - Machine Operand Representation Implementation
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
#include <stdbool.h>

static IRLiveInterval *machine_op_interval_for_vreg(TCCIRState *ir, int vreg)
{
  const int type = TCCIR_DECODE_VREG_TYPE(vreg);
  const int position = TCCIR_DECODE_VREG_POSITION(vreg);

  switch (type)
  {
  case TCCIR_VREG_TYPE_VAR:
    if ((unsigned)position < (unsigned)ir->variables_live_intervals_size)
      return &ir->variables_live_intervals[position];
    break;
  case TCCIR_VREG_TYPE_TEMP:
    if ((unsigned)position < (unsigned)ir->temporary_variables_live_intervals_size)
      return &ir->temporary_variables_live_intervals[position];
    break;
  case TCCIR_VREG_TYPE_PARAM:
    if ((unsigned)position < (unsigned)ir->parameters_live_intervals_size)
      return &ir->parameters_live_intervals[position];
    break;
  default:
    break;
  }
  return NULL;
}

/* The capture whose offset range (gen_function: [vbase, vbase + size], one
 * past the end included) holds frame offset `off`, with the parent-frame
 * offset it stands for in *chain_off; -1 when `off` is no capture's. */
int tcc_ir_capture_lookup(const TCCIRState *ir, int32_t off, int32_t *chain_off)
{
  if (!ir->has_static_chain)
    return -1;
  for (int ci = 0; ci < ir->captured_count; ci++)
  {
    const int32_t rel = off - ir->captures[ci].vbase;
    if (rel >= 0 && rel <= ir->captures[ci].size)
    {
      *chain_off = ir->captures[ci].chain_off + rel;
      return ci;
    }
  }
  return -1;
}

/* ============================================================================
 * machine_op_from_ir: Convert an IROperand to a MachineOperand
 * ============================================================================
 *
 * Reads the raw (unfilled) IROperand and the register-allocation interval
 * table to produce a MachineOperand directly.  Does NOT call
 * tcc_ir_fill_registers_ir — the IROperand is not mutated.
 *
 * Decision order:
 *
 *   1. Immediate constants (tag = IMM32 / F32 / I64 / F64, is_const=1)
 *      → MACH_OP_IMM: literal value in u.imm.val
 *
 *   2. Symbol references (tag = SYMREF)
 *      → MACH_OP_SYMBOL
 *
 *   3. Concrete stack slots (tag = STACKOFF, vreg < 0)
 *      → MACH_OP_CHAIN_REL (captured var via static chain)
 *      → MACH_OP_PARAM_STACK (stack-passed parameter)
 *      → MACH_OP_FRAME_ADDR  (address-of local, no is_lval)
 *      → MACH_OP_SPILL       (load from slot)
 *
 *   4. Allocated operands (valid vreg, look up interval):
 *      → MACH_OP_PARAM_STACK (stack-passed param, not register-allocated)
 *      → MACH_OP_SPILL / MACH_OP_FRAME_ADDR (spilled)
 *      → MACH_OP_REG (register-allocated)
 *
 *   5. Fallback → MACH_OP_NONE
 */
MachineOperand machine_op_from_ir(TCCIRState *ir, const IROperand *op)
{
  MachineOperand m = {0};
  m.kind = MACH_OP_NONE;

  if (!op || irop_is_none(*op))
    return m;

  m.btype = irop_get_btype(*op);
  m.is_unsigned = (bool)op->is_unsigned;
  m.is_64bit = (bool)irop_needs_pair(*op);
  m.is_complex = (bool)irop_is_true_complex(*op);
  m.is_ldouble = (bool)irop_is_ldouble(*op);
  m.align4 = (op->aux & (IROP_AUX_ALIGN4_OK | IROP_AUX_UNDERALIGN)) == IROP_AUX_ALIGN4_OK;
  m.underalign_hint = (op->aux & IROP_AUX_UNDERALIGN) != 0;
  const int tag = irop_get_tag(*op);
  const int vreg = irop_get_vreg(*op);
  m.vreg = vreg;

  /* ------------------------------------------------------------------ */
  /* 1. Immediate constants & symbol references — jump table dispatch    */
  /* ------------------------------------------------------------------ */
  switch (tag)
  {
  case IROP_TAG_IMM32:
    m.kind = MACH_OP_IMM;
    m.u.imm.val = (int64_t)irop_get_imm32(*op);
    /* An lvalue immediate is an absolute ADDRESS (`*(volatile T *)0x40000000`),
     * not a value: the consumers deref it exactly like a MACH_OP_SYMBOL. */
    m.needs_deref = (bool)op->is_lval;
    return m;
  case IROP_TAG_F32:
    /* Store raw IEEE-754 bits; the backend decides how to encode them. */
    m.kind = MACH_OP_IMM;
    m.u.imm.val = (int64_t)(uint64_t)op->u.f32_bits;
    m.needs_deref = (bool)op->is_lval;
    return m;
  case IROP_TAG_I64:
  case IROP_TAG_F64:
    m.kind = MACH_OP_IMM;
    m.u.imm.val = irop_get_imm64_ex(ir, *op);
    /* Same as IMM32: `*(volatile long long *)0x40000000` reaches here as an
     * lvalue whose payload is the ADDRESS, not the 64-bit value. */
    m.needs_deref = (bool)op->is_lval;
    return m;
  case IROP_TAG_SYMREF:
  {
    m.kind = MACH_OP_SYMBOL;
    IRPoolSymref *symref = irop_get_symref_ex(ir, *op);
    if (symref)
    {
      m.u.sym.sym = symref->sym;
      m.u.sym.addend = symref->addend;
    }
    m.needs_deref = (bool)op->is_lval;
    return m;
  }
  default:
    break;
  }

  /* ------------------------------------------------------------------ */
  /* 3. Concrete stack slots (vreg < 0): locals, temp locals, and raw    */
  /*    stack-offset operands not assigned to a register.                */
  /*    fill_registers_ir returns early for these.                       */
  /* ------------------------------------------------------------------ */

  if (vreg < 0 && (irop_is_local(*op) || irop_is_llocal(*op) || tag == IROP_TAG_STACKOFF))
  {
    const int32_t stack_off = irop_get_stack_offset(*op);

    /* Captured variable: an offset in a capture's range belongs to a parent
     * frame and must be reached via the static chain (R10). */
    int32_t chain_off;
    const int ci = tcc_ir_capture_lookup(ir, stack_off, &chain_off);
    if (ci >= 0)
    {
      m.kind = MACH_OP_CHAIN_REL;
      m.u.chain.offset = chain_off;
      m.u.chain.chain_index = ci;
      m.needs_deref = (bool)op->is_lval;
      m.is_addr = !op->is_lval && !m.is_64bit;
      return m;
    }

    if (op->is_param && irop_is_local(*op))
    {
      m.kind = MACH_OP_PARAM_STACK;
      m.u.param.offset = stack_off;
      m.needs_deref = (bool)op->is_lval;
      m.is_addr = !op->is_lval && !m.is_64bit;
      return m;
    }

    if (!op->is_lval)
    {
      m.kind = MACH_OP_FRAME_ADDR;
      m.u.frame.offset = stack_off;
      return m;
    }

    m.kind = MACH_OP_SPILL;
    m.u.spill.offset = stack_off;
    m.needs_deref = (bool)irop_is_llocal(*op);
    return m;
  }

  /* ------------------------------------------------------------------ */
  /* 4. Allocated operands: look up interval for register/spill info     */
  /* ------------------------------------------------------------------ */

  /* IROP_TAG_VREG with vreg=-1 ("no vreg"): value lives in a pinned physical
   * register, not tracked by the vreg system.  svalue_to_iroperand() Case 1b
   * encodes the register in u.imm32 with IROP_VREG_PHYS_VALID as a flag,
   * bypassing the pr0_reg bitfield (which tcc_ir_put() clears, but
   * svalue_to_iroperand would re-derive from sv->r & VT_VALMASK). */
  if (vreg == -1 && tag == IROP_TAG_VREG)
  {
    uint32_t phys = (uint32_t)op->u.imm32;
    if (phys & IROP_VREG_PHYS_VALID)
    {
      m.kind = MACH_OP_REG;
      m.u.reg.r0 = (int)(phys & IROP_VREG_PHYS_MASK);
      m.u.reg.r1 = -1; /* pr1 is always PREG_REG_NONE for pool-stored vreg=-1 */
      m.needs_deref = (bool)op->is_lval;
      return m;
    }
    m.kind = MACH_OP_NONE;
    return m;
  }

  IRLiveInterval *interval = machine_op_interval_for_vreg(ir, vreg);
  if (!interval)
  {
    m.kind = MACH_OP_NONE;
    return m;
  }

  /* Cache vreg type — used twice below. */
  const int vreg_type = TCCIR_DECODE_VREG_TYPE(vreg);

  /* Stack-passed parameters: if not allocated to a register, treat them as
   * residing in the incoming argument area. */
  if (vreg_type == TCCIR_VREG_TYPE_PARAM && interval->incoming_reg0 < 0 &&
      interval->allocation.r0 == PREG_NONE && interval->allocation.offset == 0)
  {
    m.kind = MACH_OP_PARAM_STACK;
    /* Use actual operand offset when available (tag == STACKOFF).
     * Sub-component access (e.g. __imag__ on a complex double param)
     * adjusts the stack offset via c.i += elem_size, producing a
     * different offset than the param's original_offset.  Without
     * this, __imag__ of a stack-passed complex double would read the
     * real part instead of the imaginary part. */
    if (tag == IROP_TAG_STACKOFF)
      m.u.param.offset = irop_get_stack_offset(*op);
    else
      m.u.param.offset = interval->original_offset;
    int need_lval = op->is_lval;
    if (!irop_is_const(*op) && !irop_is_local(*op) && !irop_is_llocal(*op) && interval->is_lvalue)
      need_lval = 1;
    m.needs_deref = (bool)need_lval;
    return m;
  }

  /* Compute the final stack offset, applying the delta for locals that
   * had a sub-component offset in the original operand.
   * Only apply the delta when the variable actually needs stack access
   * (spilled or unallocated).  For register-allocated variables, the value
   * lives in a register and the stack offset is irrelevant.  Applying the
   * delta unconditionally can produce a spurious non-zero alloc_offset
   * (e.g. when an inlined variable's IROperand carries a stale u.imm32)
   * that makes a register-resident variable look spilled. */
  int32_t alloc_offset = interval->allocation.offset;
  bool needs_stack = (interval->allocation.r0 & PREG_SPILLED) ||
                     interval->allocation.r0 == PREG_NONE ||
                     alloc_offset != 0;
  if (needs_stack && op->btype != IROP_BTYPE_STRUCT &&
      (irop_is_local(*op) || irop_is_llocal(*op)) && !op->is_param && tag == IROP_TAG_STACKOFF)
  {
    int32_t delta = op->u.imm32 - interval->original_offset;
    alloc_offset += delta;
  }

  bool is_spilled = (interval->allocation.r0 & PREG_SPILLED) || alloc_offset != 0;
  /* Unallocated vreg (PREG_NONE, offset = 0): the operand is effectively still
   * on the stack at alloc_offset (which may be 0 for unresolved cases).  Treat
   * the same as a spill so we produce MACH_OP_SPILL / MACH_OP_FRAME_ADDR. */
  bool is_unallocated = (interval->allocation.r0 == PREG_NONE);

  if (is_spilled || is_unallocated)
  {
    /* Determine need_lval and double-indirection (llocal). */
    int need_lval;
    if (irop_is_local(*op) || irop_is_llocal(*op))
    {
      /* Local variable: preserve original is_lval (load vs address-of). */
      need_lval = op->is_lval;
    }
    else
    {
      /* Computed value (was in register): always need lval to load from spill. */
      need_lval = 1;
    }

    int use_llocal = 0;
    if (op->is_lval && !irop_is_local(*op) && !irop_is_llocal(*op))
    {
      /* The original use wants to dereference the value in this vreg.
       * Since the value is spilled, we need double indirection:
       * load pointer from spill slot, then dereference it. */
      use_llocal = 1;
    }

    /* Only preserve is_param for stack-passed parameters (incoming_reg0 < 0)
     * that still live in the caller's argument area.  One a nested function
     * captures was given a home in THIS frame (nested_home, see
     * tcc_ir_mark_nested_captured_params) and the prologue copied the incoming
     * value into it: reading it as a param would add offset_to_args to an
     * offset that is already frame-relative. */
    int spilled_param = 0;
    if (op->is_param && interval->incoming_reg0 < 0 && !interval->nested_home)
    {
      spilled_param = 1;
    }


    if (spilled_param && irop_is_local(*op))
    {
      /* Stack-passed parameter that stayed on stack. */
      m.kind = MACH_OP_PARAM_STACK;
      m.u.param.offset = alloc_offset;
      m.needs_deref = (bool)need_lval;
      return m;
    }

    if (!need_lval)
    {
      /* Address-of expression: compute FP + offset rather than load. */
      m.kind = MACH_OP_FRAME_ADDR;
      m.u.frame.offset = alloc_offset;
      return m;
    }

    /* Rematerialize a spilled int32 constant: emit `mov reg, #imm` instead of a
     * stack reload (cheaper, and removes a load).  Only for a plain value read —
     * not a pointer deref (use_llocal) or a stack-passed parameter. */
    if (interval->remat_kind == 1 && !use_llocal && !spilled_param)
    {
      m.kind = MACH_OP_IMM;
      m.u.imm.val = (int64_t)tcc_ir_remat_imm(ir, vreg);
      return m;
    }

    m.kind = MACH_OP_SPILL;
    m.u.spill.offset = alloc_offset;
    m.needs_deref = (bool)use_llocal;
    return m;
  }

  /* ------------------------------------------------------------------ */
  /* Register-resident operand                                            */
  /* ------------------------------------------------------------------ */
  if (interval->allocation.r0 != PREG_NONE)
  {
    /* Single-precision float in a VFP register (hard-float): a distinct operand
     * kind so no GPR-path consumer can mask the register number back onto a GPR
     * (the VFP=GPR aliasing).  u.reg.r0 carries the s-register number 0-31. */
    if (LS_IS_VFP_REG(interval->allocation.r0))
    {
      m.kind = MACH_OP_VFP_REG;
      m.u.reg.r0 = (int)LS_VFP_REG_NUM(interval->allocation.r0);
      m.u.reg.r1 = -1;
      m.needs_deref = (bool)(op->is_lval && !irop_is_const(*op) && !irop_is_local(*op) && !irop_is_llocal(*op));
      return m;
    }
    m.kind = MACH_OP_REG;
    m.u.reg.r0 = (int)(interval->allocation.r0 & PREG_REG_NONE);
    m.u.reg.r1 = m.is_64bit ? (int)(interval->allocation.r1 & PREG_REG_NONE) : -1;

    /* VAR vregs can be recycled across scopes for variables of different
     * types.  If the operand needs a register pair (is_64bit) but the
     * interval was allocated as a single register, the allocation belongs
     * to an earlier, narrower use.  Fall back to the STACKOFF path so the
     * codegen loads from the stack instead of using a stale single-reg. */
#ifdef TCC_TARGET_X86_64
    /* one 64-bit register holds a 64-bit value: no pair to miss */
    if (0)
#else
    if (m.is_64bit && m.u.reg.r1 == PREG_REG_NONE && tag == IROP_TAG_STACKOFF)
#endif
    {
      int32_t stack_off = irop_get_stack_offset(*op);
      if (!op->is_lval)
      {
        m.kind = MACH_OP_FRAME_ADDR;
        m.u.frame.offset = stack_off;
      }
      else
      {
        m.kind = MACH_OP_SPILL;
        m.u.spill.offset = stack_off;
        m.needs_deref = (bool)irop_is_llocal(*op);
      }
      return m;
    }

    /* Preserve is_lval only for pointer derefs, not for locals promoted to reg. */
    int preserve_lval = 0;
    if (op->is_lval && !irop_is_const(*op) && !irop_is_local(*op) && !irop_is_llocal(*op))
    {
      preserve_lval = 1;
    }
    m.needs_deref = (bool)preserve_lval;
    return m;
  }

  /* ------------------------------------------------------------------ */
  /* 5. Fallback — unallocated / IROP_TAG_NONE                           */
  /* ------------------------------------------------------------------ */
  m.kind = MACH_OP_NONE;
  return m;
}
