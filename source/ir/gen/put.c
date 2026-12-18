/*
 *  TCC IR - Main Instruction Insertion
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

/* Ensure anonymous symbols in operands are registered for ELF output */
static void ir_ensure_sym_registered(SValue *sv)
{
  if (sv && (sv->r & VT_SYM) && sv->sym)
  {
    Sym *sym = sv->sym;
    /* Check if this is an anonymous symbol that hasn't been registered yet */
    if ((sym->v & ~0x0FFFFFFF) == SYM_FIRST_ANOM && sym->c == 0 && !tcc_state->check_only)
    {
      /* Use put_extern_sym2 directly to bypass nocode_wanted check.
       * We need the symbol registered in ELF even if we're in a "nocode" section
       * because the IR instruction we're about to create will reference it later. */
      put_extern_sym2(sym, SHN_UNDEF, 0, 0, 1);
    }
  }
}

/* Check if operand is a stack address (not a value loaded from stack) */
static int ir_operand_is_stack_addr(const SValue *sv)
{
  if (!sv)
    return 0;
  int val_kind = sv->r & VT_VALMASK;
  if ((val_kind == VT_LOCAL || val_kind == VT_LLOCAL) && !(sv->r & VT_LVAL) && sv->vr == -1)
    return 1;
  return 0;
}

/* A STRUCT-typed stack operand keeps its frame offset in the int16_t
 * u.s.aux_data half of the split encoding (tccir_operand.c), so a struct more
 * than 32 KiB from the frame base -- a local behind a big array, a by-value
 * parameter behind a big one -- cannot be named directly: the offset would be
 * truncated (pr28982b: a 256 KiB local at FP-0x40004 became FP-4).  Name it
 * through its address instead.  An address-of (no VT_LVAL) only needs a
 * scalar type, whose STACKOFF carries a full imm32; a struct value gets that
 * address LEA'd into a TEMP and is read through the pointer. */
static SValue *ir_put_far_struct(TCCIRState *ir, SValue *sv, SValue *tmp)
{
  if (!sv || (sv->type.t & VT_BTYPE) != VT_STRUCT || (sv->r & VT_SYM) || (sv->r & VT_VALMASK) != VT_LOCAL ||
      ((int32_t)sv->c.i >= -32768 && (int32_t)sv->c.i <= 32767))
    return sv;
  *tmp = *sv;
  if (!(sv->r & VT_LVAL))
  {
    tmp->type.t = VT_PTR;
    tmp->type.ref = NULL;
    return tmp;
  }
  SValue src = *sv;
  src.r &= ~VT_LVAL;
  src.type.t = VT_PTR;
  src.type.ref = NULL;
  SValue addr;
  memset(&addr, 0, sizeof(addr));
  addr.type.t = VT_PTR;
  addr.vr = tcc_ir_get_vreg_temp(ir);
  tcc_ir_put(ir, TCCIR_OP_LEA, &src, NULL, &addr);
  tmp->r = VT_LVAL;
  tmp->vr = addr.vr;
  tmp->c.i = 0;
  return tmp;
}

/* A byte-reversed (big-endian scalar_storage_order) lvalue is loaded and
 * swapped by gv(); one that reaches the IR directly as a source operand is
 * loaded here first, or it would be read in native byte order. */
static SValue *ir_put_sso_load(SValue *sv, SValue *tmp)
{
  if (!sv || !(sv->r & VT_LVAL) || !sv->sso_reversed)
    return sv;
  sso_load_operand(sv, tmp);
  return tmp;
}

/* Defined in ir/gen/softfloat.c */
int ir_put_soft_call_fpu_if_needed(TCCIRState *ir, TccIrOp op, SValue *src1, SValue *src2, SValue *dest);

/* C11 6.5p7 alias-class marking, consumed by LICM's invariant field-pointer
 * hoist (licm.c) and ssa:load_cse (load_cse.c); -fno-strict-aliasing sets
 * none.  An lvalue operand whose access provably reads a POINTER
 * object, or writes a NON-pointer scalar object, carries IROP_AUX_ALIAS_PTR so
 * the hoist can reason that such a write can never legally modify such a read
 * (an int store over a pointer-typed member is a strict-aliasing violation).
 * The marks are set only here, where the frontend's C type is still in hand:
 *
 *  - reads:  a deref SOURCE consumed as a value (plain loads and the deref
 *    sources of arithmetic) is marked when the object's type is exactly a
 *    pointer.  LEA is excluded — its source names an address, no access
 *    happens.
 *  - writes: a memory-write DEST lvalue is marked when the stored object's
 *    type is a scalar that is neither a pointer nor char (char may alias
 *    anything), and not a bitfield (its storage unit is shared).
 *
 * Union-member accesses are never marked — reading a union member other than
 * the one last written is legal, so type-based disambiguation must not cross
 * them.  Every refusal or missed site merely leaves the bit clear, which only
 * declines the hoist. */
static int ir_put_lvalue_reads_pointer(const SValue *sv)
{
  return !tcc_state->no_strict_aliasing && (sv->r & VT_LVAL) && !sv->union_member && (sv->type.t & VT_BTYPE) == VT_PTR &&
         !(sv->type.t & (VT_BITFIELD | VT_ARRAY));
}

static int ir_put_lvalue_writes_nonpointer(const SValue *sv)
{
  if (tcc_state->no_strict_aliasing || !(sv->r & VT_LVAL) || sv->union_member)
    return 0;
  int bt = sv->type.t & VT_BTYPE;
  return (sv->type.t & VT_BITFIELD) == 0 &&
         (bt == VT_INT || bt == VT_SHORT || bt == VT_LLONG || bt == VT_FLOAT || bt == VT_DOUBLE ||
          bt == VT_LDOUBLE || bt == VT_BOOL || bt == VT_QLONG);
}

static IROperand ir_put_alias_mark_src(TCCIRState *ir, TccIrOp op, IROperand opnd, const SValue *sv)
{
  (void)ir;
  if (op != TCCIR_OP_LEA && ir_put_lvalue_reads_pointer(sv))
    opnd.aux |= IROP_AUX_ALIAS_PTR;
  return opnd;
}

static IROperand ir_put_alias_mark_dest(TCCIRState *ir, TccIrOp op, IROperand opnd, const SValue *sv)
{
  (void)ir;
  if (irop_config[op].has_dest && opnd.is_lval && ir_put_lvalue_writes_nonpointer(sv))
    opnd.aux |= IROP_AUX_ALIAS_PTR;
  return opnd;
}

static void tcc_ir_function_too_large(void)
{
  tcc_error("function too large: more than %d IR instructions", TCC_IR_ORIG_INDEX_MAX);
}

int tcc_ir_fresh_orig_index(TCCIRState *ir)
{
  if (ir->max_orig_index >= TCC_IR_ORIG_INDEX_MAX)
    tcc_ir_function_too_large();
  return ++ir->max_orig_index;
}

int tcc_ir_put(TCCIRState *ir, TccIrOp op, SValue *src1, SValue *src2, SValue *dest)
{
  {
    /* Suppress IR emission when nocode_wanted is set, but NOT
     * when only CODE_OFF_BIT is set.  CODE_OFF_BIT indicates dead code
     * after unconditional jumps (return/break/goto).  Unlike if(0) dead
     * branches, these paths may still contain case labels and other
     * jump targets that need IR instructions to exist for backpatching.
     * The data/code suppression for if(0) style dead branches is handled
     * by the string-literal DATA_ONLY_WANTED guard in tccgen.c and
     * the CODE_OFF in tcc_ir_codegen_test_gen. */
    if (nocode_wanted & ~0x20000000)
      return -1;
  }
  /* -Wuninitialized: an operand read from the local whose initializer is
     being parsed (frontend/gen/init/initializer.c) */
  if (init_self_on)
    init_self_ir(op, irop_config[op].has_src1 ? src1 : NULL, irop_config[op].has_src2 ? src2 : NULL,
                 irop_config[op].has_dest ? dest : NULL);
  /* yasc register fields: a call handed a pointer to volatile memory may
     read a register through it (ir/regaccess.c) -- only in a unit with
     register types (not gated on the warning: unsafe turns it off for a
     region, and what such a call reads may be stored past it) */
  if (op == TCCIR_OP_FUNCPARAMVAL && tcc_state->yasc && yasc_nreg && src1 && src2 &&
      (src1->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && src1->type.ref && (src1->type.ref->type.t & VT_VOLATILE))
    tcc_ir_note_vcall(ir, TCCIR_DECODE_CALL_ID(src2->c.i));
#ifdef CONFIG_TCC_BCHECK
  /* -b: an access the frontend marked is checked first (frontend/gen/op/bcheck.c) */
  if (tcc_state->do_bounds_check)
  {
    if (src1 && (src1->r & VT_MUSTBOUND))
      bcheck_ir_operand(src1);
    if (src2 && (src2->r & VT_MUSTBOUND))
      bcheck_ir_operand(src2);
    if (dest && (dest->r & VT_MUSTBOUND))
      bcheck_ir_operand(dest);
  }
#endif

  /* Ensure any anonymous symbols in the operands are registered before
   * storing them in the IR instruction. This prevents use-after-free when
   * local scopes are popped before the IR is processed. */
  ir_ensure_sym_registered(src1);
  ir_ensure_sym_registered(src2);
  ir_ensure_sym_registered(dest);
  /* -Wlifetime: which loaded values are pointers */
  if ((op == TCCIR_OP_LOAD || op == TCCIR_OP_ASSIGN || op == TCCIR_OP_ADD || op == TCCIR_OP_SUB) && dest && ir->lt_on &&
      (dest->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR)
    tcc_ir_lt_note_pointer(ir, dest->vr);

  SValue far_src1, far_src2, sso_src1, sso_src2;
  if (irop_config[op].has_src1 == 1)
    src1 = ir_put_far_struct(ir, ir_put_sso_load(src1, &sso_src1), &far_src1);
  if (irop_config[op].has_src2 == 1)
    src2 = ir_put_far_struct(ir, ir_put_sso_load(src2, &sso_src2), &far_src2);

  /* Check if we need to use soft-float call instead of native FPU instruction.
   * Skip this for complex operations - they need special handling in the code generator. */
  if (tcc_ir_type_op_needs_fpu(op) && !((dest && (dest->type.t & VT_COMPLEX)) ||
                                        (src1 && (src1->type.t & VT_COMPLEX)) || (src2 && (src2->type.t & VT_COMPLEX))))
  {
    if (ir_put_soft_call_fpu_if_needed(ir, op, src1, src2, dest))
    {
      return ir->next_instruction_index;
    }
  }

  /* Resize array if needed */
  const int pos = ir->next_instruction_index;
  if (ir->next_instruction_index >= ir->compact_instructions_size)
  {
    ir->compact_instructions_size <<= 1;
    ir->compact_instructions =
        (IRQuadCompact *)tcc_hot_realloc(ir->compact_instructions, sizeof(IRQuadCompact) * ir->compact_instructions_size);
    if (!ir->compact_instructions)
    {
      fprintf(stderr, "tcc_ir_put: out of memory (compact)\n");
      exit(1);
    }
  }

  IRQuadCompact *cq = &ir->compact_instructions[pos];
  memset(cq, 0, sizeof(IRQuadCompact));
  cq->op = (uint8_t)op;
  if (pos > TCC_IR_ORIG_INDEX_MAX)
    tcc_ir_function_too_large();
  cq->orig_index = pos;
  if (pos > ir->max_orig_index)
    ir->max_orig_index = pos;
  if (ir->next_insn_is_jump_target)
  {
    cq->is_jump_target = 1;
    ir->next_insn_is_jump_target = 0;
  }
  cq->operand_base = ir->iroperand_pool_count;

  /* Handle destination operand */
  if (irop_config[op].has_dest == 1)
  {
    IRLiveInterval *dest_interval = NULL;
    if (dest == NULL)
    {
      fprintf(stderr, "tcc_ir_put: dest is NULL for op %s\n", tcc_ir_dump_op_name(op));
      exit(1);
    }

    if (tcc_ir_vreg_is_valid(ir, dest->vr))
    {
      if (dest->type.t == 0)
      {
        if (src1 && tcc_ir_type_is_float(src1->type.t))
        {
          dest->type = src1->type;
        }
        else if (src2 && tcc_ir_type_is_float(src2->type.t))
        {
          dest->type = src2->type;
        }
        else if (src1 && tcc_ir_type_is_64bit(src1->type.t))
        {
          dest->type = src1->type;
        }
        else if (src2 && tcc_ir_type_is_64bit(src2->type.t))
        {
          dest->type = src2->type;
        }
      }

      /* For ASSIGN (simple copy), the destination must match the source's
       * float nature.  When the caller provides a non-float dest type
       * (e.g. VT_INT for a double value), inherit the source type so that
       * the backend generates a correctly-sized load/move.
       * Note: we do NOT do this for 64-bit integer (LLONG) sources because
       * TCC can emit ASSIGN for intentional LLONG-to-INT truncation. */
      if (op == TCCIR_OP_ASSIGN && src1)
      {
        if (tcc_ir_type_is_float(src1->type.t) && !tcc_ir_type_is_float(dest->type.t))
          dest->type = src1->type;
      }

      if ((op == TCCIR_OP_SHL || op == TCCIR_OP_SHR || op == TCCIR_OP_SAR) && src1 &&
          tcc_ir_type_is_64bit(src1->type.t))
      {
        dest->type = src1->type;
      }

      /* For STORE ops (and pointer-deref ASM_OUTPUT ops) the dest vreg holds a
       * pointer address; dest->type describes the stored value, not the pointer.
       * Don't promote the address vreg to float/64-bit/complex. */
      int dest_is_store = (op == TCCIR_OP_STORE || op == TCCIR_OP_STORE_INDEXED ||
                           op == TCCIR_OP_STORE_POSTINC ||
                           (op == TCCIR_OP_ASM_OUTPUT && (dest->r & VT_LVAL) &&
                            (dest->r & VT_VALMASK) != VT_LOCAL));
      if (!dest_is_store) {
        if (tcc_ir_type_is_float(dest->type.t))
        {
          tcc_ir_vreg_type_set_fp(ir, dest->vr, 1, tcc_ir_type_is_double(dest->type.t));
        }
        else if ((dest->type.t & VT_BTYPE) == VT_LLONG || (PTR_SIZE == 8 && (dest->type.t & VT_BTYPE) == VT_PTR))
        {
          tcc_ir_vreg_type_set_64bit(ir, dest->vr);
        }
        /* Phase 3: Set complex flag for complex types (and x87 long double:
         * 16 bytes in memory, the same storage) */
        if ((dest->type.t & VT_COMPLEX) || TYPE_IS_X87_LDOUBLE(dest->type.t))
        {
          tcc_ir_vreg_type_set_complex(ir, dest->vr);
        }
      }
      dest_interval = tcc_ir_vreg_live_interval(ir, dest->vr);
      int new_is_lvalue;
      int src_is_stack_addr = ir_operand_is_stack_addr(src1);
      if (op == TCCIR_OP_ASSIGN && src1 && !(src1->r & VT_LVAL) && !src_is_stack_addr)
      {
        new_is_lvalue = 1;
      }
      else
      {
        new_is_lvalue = 0;
      }
      dest_interval->is_lvalue = new_is_lvalue;
    }

      IROperand dest_irop = ir_put_alias_mark_dest(ir, op, svalue_to_iroperand(ir, dest), dest);
      tcc_ir_pool_add(ir, dest_irop);
    }

    /* Handle source 1 operand */
    if (irop_config[op].has_src1 == 1)
    {
      if (src1 == NULL)
      {
        fprintf(stderr, "tcc_ir_put: src1 is NULL for op %s\n", tcc_ir_dump_op_name(op));
        exit(1);
      }
      IROperand src1_irop = ir_put_alias_mark_src(ir, op, svalue_to_iroperand(ir, src1), src1);
      tcc_ir_pool_add(ir, src1_irop);
    }

    /* Handle source 2 operand */
    if (irop_config[op].has_src2 == 1)
    {
      if (src2 == NULL)
      {
        fprintf(stderr, "tcc_ir_put: src2 is NULL for op %s\n", tcc_ir_dump_op_name(op));
        exit(1);
      }
      IROperand src2_irop = ir_put_alias_mark_src(ir, op, svalue_to_iroperand(ir, src2), src2);
      tcc_ir_pool_add(ir, src2_irop);
    }

  /* Mark function as non-leaf if it makes a call */
  if ((op == TCCIR_OP_FUNCCALLVOID) || (op == TCCIR_OP_FUNCCALLVAL))
  {
    ir->leaffunc = 0;
  }

  /* LEA takes the address of src1, so mark it as address-taken */
  if (op == TCCIR_OP_LEA && src1 && tcc_ir_vreg_is_valid(ir, src1->vr))
  {
    tcc_ir_vreg_flag_addrtaken_set(ir, src1->vr);
  }

  /* Store current source line number for debug info */
  cq->line_num = !file ? 0 : file->line_num > TCC_IR_LINE_MAX ? TCC_IR_LINE_MAX : file->line_num;

  if (ir->basic_block_start)
  {
    ir->basic_block_start = 0;
  }
  else if (op == TCCIR_OP_ASSIGN && pos > 0)
  {
    /* Try to coalesce: if assigning from a TEMP that was the dest of the previous instruction,
     * redirect that instruction's dest to our dest and skip this ASSIGN. */
    IROperand prev_dest_irop = tcc_ir_op_get_dest(ir, &ir->compact_instructions[pos - 1]);
    IROperand src1_irop = tcc_ir_op_get_src1(ir, &ir->compact_instructions[pos]);
    IROperand dest_irop = tcc_ir_op_get_dest(ir, &ir->compact_instructions[pos]);

    const int prev_dest_vr = irop_get_vreg(prev_dest_irop);
    const int prev_is_64bit = irop_is_64bit(prev_dest_irop);
    const int new_is_64bit = irop_is_64bit(dest_irop);
    const int width_match = (prev_is_64bit == new_is_64bit);
    /* A vreg-backed slot written at a sub-offset (`__imag__ x = ...` on a
     * complex parameter or local: StackLoc[orig + 8] backed by x's vreg) keeps
     * that offset only in the STACKOFF operand.  Renaming the previous
     * instruction's TEMP dest to the bare vreg would write the real half. */
    const int dest_vr = irop_get_vreg(dest_irop);
    IRLiveInterval *dest_iv = (irop_get_tag(dest_irop) == IROP_TAG_STACKOFF && tcc_ir_vreg_is_valid(ir, dest_vr))
                                  ? tcc_ir_vreg_live_interval(ir, dest_vr)
                                  : NULL;
    const int dest_subslot = dest_iv && irop_get_stack_offset(dest_irop) != dest_iv->original_offset;
    const int can_coalesce = (!ir->prevent_coalescing) && width_match && !dest_subslot &&
                             (TCCIR_DECODE_VREG_TYPE(irop_get_vreg(src1_irop)) == TCCIR_VREG_TYPE_TEMP) &&
                             !src1_irop.is_lval && (irop_get_vreg(src1_irop) == prev_dest_vr);
    if (can_coalesce)
    {
      /* When coalescing, copy type information from old dest to new dest */
      const int new_dest_vr = irop_get_vreg(dest_irop);

      if (tcc_ir_vreg_is_valid(ir, prev_dest_vr) && tcc_ir_vreg_is_valid(ir, new_dest_vr))
      {
        IRLiveInterval *old_interval = tcc_ir_vreg_live_interval(ir, prev_dest_vr);
        IRLiveInterval *new_interval = tcc_ir_vreg_live_interval(ir, new_dest_vr);
        /* Only propagate is_llong if BOTH source and dest are 64-bit */
        if (old_interval && new_interval && old_interval->is_llong && new_is_64bit)
          new_interval->is_llong = 1;
      }

      /* Build the new previous destination IROperand */
      IROperand new_prev_dest;
      if (width_match)
      {
        new_prev_dest = prev_dest_irop;
        irop_set_vreg(&new_prev_dest, new_dest_vr);
        /* Temp locals and concrete stack slots (negative vregs) are not
         * tracked by the register allocator.  Their destinations need
         * the STACKOFF tag and frame offset from the ASSIGN's dest so
         * that fill_registers_ir recognises them as stack-relative and
         * materialize_dest_ir can compute the correct storeback offset.
         * Without this the coalesced dest keeps VREG / is_local=0 and
         * the storeback writes to frame offset 0 instead of the real
         * stack location. */
        if (new_dest_vr < 0 && irop_get_tag(dest_irop) == IROP_TAG_STACKOFF)
        {
          new_prev_dest.tag = dest_irop.tag;
          new_prev_dest.is_lval = dest_irop.is_lval;
          new_prev_dest.u = dest_irop.u;
          /* ... and the slot's width: the instruction now stores into it,
           * and a byte slot written as a word clobbers its neighbours. */
          new_prev_dest.btype = dest_irop.btype;
        }
      }
      else
      {
        int prev_btype = irop_get_btype(dest_irop);
        new_prev_dest = irop_make_vreg(new_dest_vr, prev_btype);
        new_prev_dest.is_lval = prev_dest_irop.is_lval;
        new_prev_dest.is_unsigned = prev_dest_irop.is_unsigned;
        new_prev_dest.is_param = prev_dest_irop.is_param;
        new_prev_dest.is_complex = prev_dest_irop.is_complex; /* Phase 3: preserve complex flag */
        new_prev_dest.u = prev_dest_irop.u;
      }

      /* Update the pool entry for the coalesced instruction's dest */
      IRQuadCompact *prev_cq = &ir->compact_instructions[pos - 1];
      if (irop_config[prev_cq->op].has_dest)
      {
        tcc_ir_set_dest(ir, pos - 1, new_prev_dest);
      }

      /* Don't increment - the ASSIGN at pos should be overwritten */
      return pos - 1;
    }
  }

  ir->next_instruction_index++;
  return pos;
}

int tcc_ir_put_op(TCCIRState *ir, TccIrOp op, IROperand src1, IROperand src2, IROperand dest)
{
  /* TODO: Full implementation using IROperand directly */
  (void)ir;
  (void)op;
  (void)src1;
  (void)src2;
  (void)dest;
  return 0;
}

int tcc_ir_put_no_op(TCCIRState *ir, TccIrOp op)
{
  return tcc_ir_put(ir, op, NULL, NULL, NULL);
}
