/*
 *  ARMvX-m assembly generator for TCC
 *  Uses thumb instruction set
 *
 * Based on
 *  ARM specific functions for TCC assembler

 *  Copyright (c) 2001, 2002 Fabrice Bellard
 *  Copyright (c) 2020 Danny Milosavljevic
 *  Copyright (c) 2025-2026 Mateusz Stadnik (modified for YasCC)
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
#include <ctype.h>
#include <string.h>

#include "source/backend/arch/arm/thumb/thop_adr.h"
#include "source/backend/arch/arm/thumb/thop_alu_imm.h"
#include "source/backend/arch/arm/thumb/thop_alu_reg.h"
#include "source/backend/arch/arm/thumb/thop_bitfield.h"
#include "source/backend/arch/arm/thumb/thop_block.h"
#include "source/backend/arch/arm/thumb/thop_branch.h"
#include "source/backend/arch/arm/thumb/thop_cmp.h"
#include "source/backend/arch/arm/thumb/thop_dsp.h"
#include "source/backend/arch/arm/thumb/thop_extend.h"
#include "source/backend/arch/arm/thumb/thop_ldaex.h"
#include "source/backend/arch/arm/thumb/thop_ldrd.h"
#include "source/backend/arch/arm/thumb/thop_ldrex.h"
#include "source/backend/arch/arm/thumb/thop_mem_exclusive.h"
#include "source/backend/arch/arm/thumb/thop_mem_imm.h"
#include "source/backend/arch/arm/thumb/thop_mem_reg.h"
#include "source/backend/arch/arm/thumb/thop_mem_unpriv.h"
#include "source/backend/arch/arm/thumb/thop_mov.h"
#include "source/backend/arch/arm/thumb/thop_mrs.h"
#include "source/backend/arch/arm/thumb/thop_mul.h"
#include "source/backend/arch/arm/thumb/thop_mvn.h"
#include "source/backend/arch/arm/thumb/thop_pld.h"
#include "source/backend/arch/arm/thumb/thop_rev.h"
#include "source/backend/arch/arm/thumb/thop_system.h"
#include "source/backend/arch/arm/thumb/thop_tbb.h"
#include "source/backend/arch/arm/thumb/thop_coproc.h"
#include "source/backend/arch/arm/thumb/thop_vfp.h"
#include "source/backend/arch/arm/thumb/thumb.h"
#include "tcc.h"
#include "tccir.h"
#include "source/backend/arch/arm/thumb/arm-thumb-gen.h"
#include "source/backend/arch/arm/thumb/thop_bitfield.h"

/* Frame offsets as the IR backend computes them (arm-thumb-gen.c). */
int fp_adjust_local_offset(int frame_offset, int is_param);
int param_frame_offset(int param_off);

/* Bytes asm_gen_code's prolog pushed (the clobbered callee-saved registers)
 * below the frame, from that push to the matching pop.  A term of
 * scratch_push_sp_bias(), so every SP-based frame offset taken meanwhile --
 * the operand loads, an "m" operand substituted into the body, the output
 * stores -- reaches over them (arm-thumb-gen.c). */
extern int asm_save_sp_bias;

/* Forward declarations for MOP-based load/store from arm-thumb-gen.c */
extern uint32_t scratch_global_exclude; /* arm-thumb-gen.h; the operand-load
                                         * sequence excludes its registers */
void tcc_gen_mach_load_to_reg(int dest_reg, const MachineOperand *op);
void tcc_gen_mach_store_from_reg(int src_reg, const MachineOperand *op);
MachineOperand mach_make_lo_half(const MachineOperand *op);
MachineOperand mach_make_hi_half(const MachineOperand *op);

enum
{
  OPT_REG32,
  OPT_REGSET32,
  OPT_IM8,
  OPT_IM8N,
  OPT_IM32,
  OPT_VREG32,
  OPT_VREG64,
  OPT_COPROC,  /* p0..p15   */
  OPT_CREG,    /* c0..c15   */
  OPT_IM32SYM, /* half of a symbol: MOVW/MOVT only */
};
#define OP_REG32 (1 << OPT_REG32)
#define OP_VREG32 (1 << OPT_VREG32)
#define OP_VREG64 (1 << OPT_VREG64)
#define OP_REG (OP_REG32 | OP_VREG32 | OP_VREG64)
#define OP_IM32 (1 << OPT_IM32)
#define OP_IM8 (1 << OPT_IM8)
#define OP_IM8N (1 << OPT_IM8N)
#define OP_REGSET32 (1 << OPT_REGSET32)
#define OP_VREGSETS32 (OP_VREG32 | OP_REGSET32)
#define OP_VREGSETD32 (OP_VREG64 | OP_REGSET32)
#define OP_COPROC (1 << OPT_COPROC)
#define OP_CREG (1 << OPT_CREG)
#define OP_IM32SYM (1 << OPT_IM32SYM)

/* Is ESYM's distance from here known while assembling?  It is in this section,
 * and -- in an object whose .text is split by function when written
 * (split_text_by_function) -- in this function: an earlier one gets a section
 * of its own, so a branch to it needs its relocation, as between real function
 * sections. */
static int asm_sym_here(const ElfSym *esym)
{
  if (!esym || esym->st_shndx != cur_text_section->sh_num)
    return 0;
  if (tcc_state->text_split_pending && cur_text_section == text_section)
    return tcc_state->split_func_start >= 0 && (esym->st_value & ~(addr_t)1) >= (addr_t)tcc_state->split_func_start;
  return 1;
}

static bool thumb_operand_is_immediate(int type)
{
  if (type != OP_IM32 && type != OP_IM8 && type != OP_IM8N)
  {
    return false;
  }
  return true;
}

static bool thumb_operand_is_register(int type)
{
  if (type != OP_REG && type != OP_REG32)
  {
    return false;
  }
  return true;
}

static bool thumb_operand_is_registerset(int type)
{
  if (type != OP_REGSET32)
  {
    return false;
  }
  return true;
}

typedef struct Operand
{
  uint32_t type;
  union
  {
    uint8_t reg;
    uint32_t regset;
    ExprValue e;
  };
  /* OP_IM32SYM only: the half the `:lower16:` / `:upper16:` modifier named
   * (0 = low, 1 = high).  The encoder picks the relocation from it
   * (R_ARM_THM_MOVW_ABS_NC / R_ARM_THM_MOVT_ABS), so movw with :upper16:
   * and movt with :lower16: carry the half they name (LLVM's behaviour). */
  uint8_t sym_half;
} Operand;

ST_FUNC void g(int c)
{
  int ind1;
  if (nocode_wanted)
    return;
  /* During dry-run, don't write to section data, just track position */
  if (tcc_gen_machine_dry_run_is_active())
  {
    ind++;
    return;
  }
  ind1 = ind + 1;
  if (ind1 > cur_text_section->data_allocated)
    section_realloc(cur_text_section, ind1);
  cur_text_section->data[ind] = c;
  ind = ind1;
}

ST_FUNC void gen_le16(int i)
{
  g(i);
  g(i >> 8);
}

ST_FUNC void gen_le32(int i)
{
  int ind1;
  if (nocode_wanted)
    return;
  /* During dry-run, don't write to section data, just track position */
  if (tcc_gen_machine_dry_run_is_active())
  {
    ind += 4;
    return;
  }
  ind1 = ind + 4;
  if (ind1 > cur_text_section->data_allocated)
    section_realloc(cur_text_section, ind1);
  cur_text_section->data[ind++] = i & 0xFF;
  cur_text_section->data[ind++] = (i >> 8) & 0xFF;
  cur_text_section->data[ind++] = (i >> 16) & 0xFF;
  cur_text_section->data[ind++] = (i >> 24) & 0xFF;
}

ST_FUNC void gen_expr32(ExprValue *pe)
{
  if (pe->sym && pe->pcrel)
  {
    /* `sym - <label in the current section>` (asm_expr_sum): the word must
       end up as sym - ., not sym.  As for R_ARM_ABS32 below, ARM's ELF is
       REL: the addend lives in the section word itself and the relocation
       entry must carry 0.  The linker's R_ARM_REL32 adds (S - P) to the word
       already there, so the constant part of the expression relative to this
       word (pe->v + ind) goes into the word: the result is sym + pe->v - .,
       which is what the expression computed.  This is what the x86_64
       gen_expr32 does with gen_addrpc32. */
    greloca(cur_text_section, pe->sym, ind, R_ARM_REL32, 0);
    gen_le32(pe->v + ind);
  }
  else if (pe->sym)
  {
    /* ARM's ELF is REL: the addend lives in the section word itself and the
       relocation entry must carry 0 (put_elf_reloca refuses a non-zero addend
       on REL).  So the constant part of the expression goes into the word and
       the relocation to the symbol is emitted with addend 0; the linker's
       R_ARM_ABS32 adds the symbol value to the word already there (add32le
       in relocate()), and the YAFF writer carries the word as the entry's
       `from` addend. */
    greloca(cur_text_section, pe->sym, ind, R_ARM_ABS32, 0);
    gen_le32(pe->v);
  }
  else
  {
    gen_le32(pe->v);
  }
}

/* ELF32 has no 64-bit relocation: a symbol cannot be emitted here, and neither
   can a PC-relative expression (sym - .): refuse both. */
ST_FUNC void gen_expr64(ExprValue *pe)
{
  if (pe->sym || pe->pcrel)
    expect("constant");
  gen_le32((int) pe->v);
  gen_le32((int) (pe->v >> 32));
}

int is_valid_opcode(thumb_opcode op);
/* Emit an already-encoded instruction through ot(), so the register-content
 * caches see what it writes (arm-thumb-gen.c). */
int ot_check(thumb_opcode op);

static void thumb_emit_opcode(thumb_opcode op)
{
  /* Every encoder answers "no encoding" with an invalid opcode -- in the
   * assembler that is the USER's instruction (`cmp r0, #12345`: the immediate
   * is not a Thumb-2 modified constant), not an internal error. */
  if (!is_valid_opcode(op))
    tcc_error("instruction cannot be encoded: immediate out of range or invalid operand combination");
  if (op.size == 4)
  {
    gen_le16(op.opcode >> 16);
  }
  gen_le16(op.opcode & 0xffff);
}

ST_FUNC void subst_asm_operand(CString *add_str, SValue *sv, int modifier)
{
  int r, reg, size, val;

  r = sv->r;
  if ((r & VT_VALMASK) == VT_CONST)
  {
    if (!(r & VT_LVAL) && modifier != 'c' && modifier != 'P')
      cstr_ccat(add_str, '#');
    if (r & VT_SYM)
    {
      /* An r0/r1 function is reached from asm as from a pointer: through its
       * AAPCS adapter, entered into the asm labels like an anonymous one. */
      Sym *sym = gfunc_regpair_address_sym(sv->sym);
      const char *name = get_tok_str(sym->v, NULL);
      if (sym->v >= SYM_FIRST_ANOM || sym != sv->sym)
      {
        /* In case of anonymous symbols ("L.42", used
           for static data labels) we can't find them
           in the C symbol table when later looking up
           this name.  So enter them now into the asm label
           list when we still know the symbol.  */
        get_asm_sym(tok_alloc(name, strlen(name))->tok, sym);
      }
      if (tcc_state->leading_underscore)
        cstr_ccat(add_str, '_');
      cstr_cat(add_str, name, -1);
      if ((uint32_t)sv->c.i == 0)
        goto no_offset;
    }
    val = sv->c.i;
    if (modifier == 'n')
      val = -val;
    /* Separate a symbol from a positive offset with '+'; a negative offset
       already carries its own '-' from the %d formatting, so emitting '+'
       unconditionally would wrongly produce "sym+-5". */
    if ((r & VT_SYM) && val >= 0)
      cstr_ccat(add_str, '+');
    cstr_printf(add_str, "%d", val);
  no_offset:;
  }
  else if ((r & VT_VALMASK) == VT_LOCAL)
  {
    /* A frame slot (an "m" operand naming a local, or a stack parameter).
     * Address it the way the IR backend does: off SP -- or the frame pointer,
     * r7, when the function has one -- at its offset in the final frame.  It
     * used to print the parser's offset off `fp`, i.e. r11, which IR functions
     * never set up: the store landed wherever r11 pointed, and a slot more than
     * 255 bytes down did not even encode.  Frame relayout pins a slot an asm
     * operand names (tcc_ir_asm_frame_ref), so the offset is final here. */
    const int base = tcc_state->need_frame_pointer ? R_FP : R_SP;
    int off = (r & VT_PARAM) ? param_frame_offset((int)sv->c.i) : fp_adjust_local_offset((int)sv->c.i, 0);
    if (off < 0 || off > 4095)
      tcc_error("inline asm memory operand at frame offset %d is out of reach of [%s, #imm12]", off,
                base == R_SP ? "sp" : "r7");
    cstr_printf(add_str, "[%s,#%d]", base == R_SP ? "sp" : "r7", off);
  }
  else if (r & VT_LVAL)
  {
    reg = r & VT_VALMASK;
    if (reg >= VT_CONST)
      tcc_internal_error("");
    cstr_printf(add_str, "[%s]", get_tok_str(TOK_ASM_r0 + reg, NULL));
  }
  else
  {
    /* register case */
    reg = r & VT_VALMASK;
    if (reg >= VT_CONST)
      tcc_internal_error("");

    /* choose register operand size */
    if ((sv->type.t & VT_BTYPE) == VT_BYTE || (sv->type.t & VT_BTYPE) == VT_BOOL)
      size = 1;
    else if ((sv->type.t & VT_BTYPE) == VT_SHORT)
      size = 2;
    else
      size = 4;

    if (modifier == 'b')
    {
      size = 1;
    }
    else if (modifier == 'w')
    {
      size = 2;
    }
    else if (modifier == 'k')
    {
      size = 4;
    }

    switch (size)
    {
    default:
      reg = TOK_ASM_r0 + reg;
      break;
    }
    cstr_printf(add_str, "%s", get_tok_str(reg, NULL));
  }
}

/* generate prolog and epilog code for asm statement */
/* The IR operand that loads or stores an asm operand's value.
 *
 * op->vt went through tcc_ir_fill_registers, so it is already resolved: a
 * spilled variable's c.i is its final frame home.  But it keeps its vreg, and
 * machine_op_from_ir, handed a STACKOFF with a vreg, resolves it again -- it
 * reads the offset as the front end's (original_offset plus a sub-component
 * delta) and adds `offset - original_offset` to the allocation.  Applied to an
 * already-final offset that moves the access by the spill slot's distance
 * from the variable's original one: Zig's HardFault handler stored
 * `mrs %[out], psp` to [sp, #-488] and built the exit frame from a stale PSP.
 * Restating the offset as the original one leaves the allocation exactly as
 * fill_registers found it. */
static IROperand asm_operand_irop(const SValue *sv)
{
  TCCIRState *ir = tcc_state->ir;
  IROperand src = svalue_to_iroperand(ir, sv);
  const int vr = irop_get_vreg(src);
  if (irop_get_tag(src) == IROP_TAG_STACKOFF && src.btype != IROP_BTYPE_STRUCT && vr >= 0)
  {
    IRLiveInterval *interval = tcc_ir_try_get_live_interval(ir, vr);
    if (interval)
      src.u.imm32 = interval->original_offset;
  }
  return src;
}

/* A 64-bit constant that reaches a register constraint as an immediate holds
 * its value in the register pair (reg, reg+1): the prolog must load both
 * words.  Loading only the low word left the high half whatever the register
 * next to the operand happened to hold
 * (docs/bugs/asm-input-int64-immediate-loses-high-word.md).
 * Only a plain constant value: a register or spilled operand names its own home,
 * and a memory constraint keeps the value in memory. */
static int asm_operand_is_64bit_const(const ASMOperand *op)
{
  const SValue *sv = op->vt;
  if (!sv)
    return 0;
  if ((sv->r & (VT_VALMASK | VT_LVAL | VT_SYM)) != VT_CONST)
    return 0;
  if (strpbrk(op->constraint, "mQoV<>"))
    return 0;
  return (sv->type.t & VT_BTYPE) == VT_LLONG;
}

/* Is the operand's own value 64-bit?  An output's epilogue store then moves
 * 64 bits through (op->reg, op->reg+1): both words of the pair are read. */
static int operand_is_64bit(const ASMOperand *op)
{
  return op->vt && (op->vt->type.t & VT_BTYPE) == VT_LLONG;
}

/* Must the register operand `i` be given the pair (reg, reg+1)?  A 64-bit
 * output whose register a matching 64-bit constant input shares: the prolog
 * loads the constant into the pair and the epilogue stores the pair back, so
 * the pair belongs to the register, not to the operand that happened to name
 * the constant.  Taking a single register for it would load only the low word
 * and leave the high half as the neighbour's value -- the very miscompile the
 * pair reservation exists to prevent -- so when no pair is free this operand
 * must not fall back to one register: the constraint is not satisfiable. */
static int operand_needs_reg_pair(ASMOperand *operands, int i)
{
  const int ref = operands[i].input_index;
  return ref >= 0 && operand_is_64bit(&operands[i]) && asm_operand_is_64bit_const(&operands[ref]);
}

/* Does the operand itself name a 64-bit constant?  Best given a pair (that is
 * what the operand names), but a single register still satisfies it: the body
 * can only reference %N -- the low register -- and no store of this operand
 * reads its high half. */
static int operand_prefers_reg_pair(ASMOperand *operands, int i)
{
  return asm_operand_is_64bit_const(&operands[i]);
}

/* Must a read/write bit-field operand wider than 32 bits be given a register
 * pair?  A single register cannot hold the whole field, so the prolog would
 * extract only the low word and the epilogue would insert only that back,
 * losing the high bits (docs/bugs/asm-plus-r-bitfield-over-32-bits.md).  A
 * pair holds the two halves separately, mirroring asm_bfx_extract's size>32
 * path.  Only a value operand: a memory constraint hands the asm the object,
 * and a write-only output has no value to extract. */
static const char *skip_constraint_modifiers(const char *p);
static int asm_bitfield_info(const SValue *sv, int *pos, int *size, int *container_bits);

static int operand_needs_bf_pair(ASMOperand *operands, int i)
{
  int pos, size, bits;
  if (!operands[i].is_rw || !operands[i].vt)
    return 0;
  if (strpbrk(operands[i].constraint, "mQoV<>"))
    return 0;
  {
    const char *cs = skip_constraint_modifiers(operands[i].constraint);
    if (*cs == 'p')
      return 0;
  }
  if (!asm_bitfield_info(operands[i].vt, &pos, &size, &bits))
    return 0;
  return bits == 64 && size > 32;
}

/* Bit-field info of an asm operand's lvalue, from its SValue type (the IR
 * operand built from it keeps only the container's btype).  *container_bits
 * is the container width; 0 when the operand is not a bit-field.  The
 * container is the field's storage unit, not necessarily its declared
 * type: struct_layout rewrites BIT_POS to the absolute position in that
 * unit and records a wider unit (e.g. VT_LLONG for a 10-bit field
 * crossing the 32-bit boundary) in type.ref->auxtype, so use it when
 * present; without it a cross-boundary field looks wider than its
 * declared 32-bit type and is rejected below. */
static int asm_bitfield_info(const SValue *sv, int *pos, int *size, int *container_bits)
{
  if (!sv || !(sv->type.t & VT_BITFIELD))
    return 0;
  int container = sv->type.t & VT_BTYPE;
  if (sv->type.ref)
  {
    const int aux = sv->type.ref->auxtype;
    if (aux == VT_BYTE || aux == VT_SHORT || aux == VT_INT || aux == VT_LLONG)
      container = aux;
  }
  int bits;
  switch (container)
  {
  case VT_BYTE:
    bits = 8;
    break;
  case VT_SHORT:
    bits = 16;
    break;
  case VT_INT:
    bits = 32;
    break;
  case VT_LLONG:
    bits = 64;
    break;
  default:
    return 0;
  }
  *pos = BIT_POS(sv->type.t);
  *size = BIT_SIZE(sv->type.t);
  if (*size < 1 || *pos < 0 || *pos + *size > bits)
  {
    *pos = -1;
    *size = 0;
    *container_bits = 0;
    return 0;
  }
  *container_bits = bits;
  return 1;
}

/* Store a register value to a memory home at the home's own width.
 * tcc_gen_mach_store_from_reg stores a word for every memory kind except a
 * narrow local spill slot, so a char/short output through a pointer, to a
 * global, a parameter or a struct member overwrote its neighbours.  The
 * STORE path (tcc_gen_machine_store_mop) stores by dest.btype -- narrow
 * for INT8/INT16, word-extended for a private spill slot -- so use it for
 * narrow homes.  VFP homes keep the old path (assign_mop there is not the
 * deref store this is replacing). */
static void asm_store_reg_mop(int src_reg, const MachineOperand *home)
{
  if ((home->btype == IROP_BTYPE_INT8 || home->btype == IROP_BTYPE_INT16) && home->kind != MACH_OP_VFP_REG)
  {
    MachineOperand src;
    memset(&src, 0, sizeof(src));
    src.kind = MACH_OP_REG;
    src.btype = home->btype;
    src.is_unsigned = home->is_unsigned;
    src.u.reg.r0 = src_reg;
    src.u.reg.r1 = -1;
    tcc_gen_machine_store_mop(*home, src, TCCIR_OP_STORE);
  }
  else
    tcc_gen_mach_store_from_reg(src_reg, home);
}

/* Insert the low `size` bits of src into the container held in lo (and hi,
 * for a 64-bit container) at bit `pos`: BFI clears the field first, so the
 * other fields survive.  A field crossing the 32-bit boundary is inserted
 * in two halves, shifting src after the low half has read it. */
static void asm_bfi_insert(int lo, int hi, int src, int pos, int size, int container_bits)
{
  if (container_bits <= 32)
  {
    ot_check(th_bfi((uint32_t)lo, (uint32_t)src, (uint32_t)pos, (uint32_t)size));
    return;
  }
  if (pos + size <= 32)
    ot_check(th_bfi((uint32_t)lo, (uint32_t)src, (uint32_t)pos, (uint32_t)size));
  else if (pos >= 32)
    ot_check(th_bfi((uint32_t)hi, (uint32_t)src, (uint32_t)(pos - 32), (uint32_t)size));
  else
  {
    ot_check(th_bfi((uint32_t)lo, (uint32_t)src, (uint32_t)pos, (uint32_t)(32 - pos)));
    ot_check(th_mov_reg((uint32_t)src, (uint32_t)src, FLAGS_BEHAVIOUR_NOT_IMPORTANT,
                        (thumb_shift){THUMB_SHIFT_LSR, (uint32_t)(32 - pos), THUMB_SHIFT_IMMEDIATE},
                        ENFORCE_ENCODING_NONE, false));
    ot_check(th_bfi((uint32_t)hi, (uint32_t)src, 0, (uint32_t)(size - (32 - pos))));
  }
}

/* Insert one 32-bit half of a >32-bit bit-field held in a register pair:
 * the low half (bits [pos, 32) of the field) from `src` into `lo`, and the
 * high half (field bits [32, pos+size), shifted down to bit 0) from `src_hi`
 * into `hi`.  The two halves are inserted independently: the asm body sees
 * only the low register, so the high half is preserved, not shifted. */
static void asm_bfi_insert_low_half(int lo, int src, int pos)
{
  ot_check(th_bfi((uint32_t)lo, (uint32_t)src, (uint32_t)pos, (uint32_t)(32 - pos)));
}

static void asm_bfi_insert_high_half(int hi, int src_hi, int pos, int size)
{
  ot_check(th_bfi((uint32_t)hi, (uint32_t)src_hi, 0, (uint32_t)(size - (32 - pos))));
}

/* Insert `src`'s field bits into the copy of callee-saved register
 * `home_reg` in its asm save slot, which the epilogue's LDMIA then restores. */
static void asm_bfi_store_save_slot(int src, int home_reg, int bf_pos, int bf_size,
                                    uint32_t saved_regset)
{
  const int slot = 4 * __builtin_popcount(saved_regset & ((1u << home_reg) - 1));
  const int bias0 = scratch_push_sp_bias();
  ScratchRegAlloc cont = get_scratch_reg_with_save(1u << (uint32_t)src);
  const int adj_slot = slot + (scratch_push_sp_bias() - bias0);
  ot_check(th_ldr_imm((uint32_t)cont.reg, R_SP, (uint32_t)adj_slot, 6, ENFORCE_ENCODING_NONE));
  ot_check(th_bfi((uint32_t)cont.reg, (uint32_t)src, (uint32_t)bf_pos, (uint32_t)bf_size));
  gen_le16(0xf8cd);
  gen_le16((uint16_t)((cont.reg << 12) | adj_slot));
  restore_scratch_reg(&cont);
}

/* Extract one 32-bit piece of a bit-field: `dest` gets bits [pos, pos+size)
 * of `src`, sign-extended when `is_unsigned` is false (SBFX), else
 * zero-extended (UBFX). */
static void asm_bfx_one(int dest, int src, int pos, int size, int is_unsigned)
{
  if (is_unsigned)
    ot_check(th_ubfx((uint32_t)dest, (uint32_t)src, (uint32_t)pos, (uint32_t)size));
  else
    ot_check(th_sbfx((uint32_t)dest, (uint32_t)src, (uint32_t)pos, (uint32_t)size));
}

/* Sign-extend a value in `dest` that occupies its low `size` bits
 * (size < 32) from bit size-1, as SBFX would have. */
static void asm_bfx_sign_extend(int dest, int size)
{
  const uint32_t shift = (uint32_t)(32 - size);
  ot_check(th_mov_reg((uint32_t)dest, (uint32_t)dest, FLAGS_BEHAVIOUR_NOT_IMPORTANT,
                      (thumb_shift){THUMB_SHIFT_LSL, shift, THUMB_SHIFT_IMMEDIATE},
                      ENFORCE_ENCODING_NONE, false));
  ot_check(th_mov_reg((uint32_t)dest, (uint32_t)dest, FLAGS_BEHAVIOUR_NOT_IMPORTANT,
                      (thumb_shift){THUMB_SHIFT_ASR, shift, THUMB_SHIFT_IMMEDIATE},
                      ENFORCE_ENCODING_NONE, false));
}

/* Extract a bit-field from the container held in `dest` (and `dest_hi`,
 * for a 64-bit container) into `dest`.  A field of at most 32 bits fits
 * in one register, so a 64-bit field crossing the word boundary is
 * combined into `dest` (unsigned halves, then sign-extended); a wider
 * field keeps its low half in `dest` and its high half in `dest_hi`,
 * mirroring asm_bfi_insert.  When `dest_hi` is -1 only the low word was
 * loaded, so a field wholly in the high word cannot be recovered here;
 * the caller handles that case by reloading the high half first. */
static void asm_bfx_extract(int dest, int dest_hi, int pos, int size, int container_bits,
                            int is_unsigned)
{
  if (container_bits <= 32 || size <= 32)
  {
    if (pos + size <= 32)
    {
      asm_bfx_one(dest, dest, pos, size, is_unsigned);
      return;
    }
    if (pos >= 32)
    {
      asm_bfx_one(dest, dest_hi, pos - 32, size, is_unsigned);
      return;
    }
    /* Crossing the 32-bit boundary: combine the unsigned halves, then
     * sign-extend from the field's top bit. */
    const int low_bits = 32 - pos;
    asm_bfx_one(dest, dest, pos, low_bits, 1);
    asm_bfx_one(dest_hi, dest_hi, 0, size - low_bits, 1);
    ot_check(th_orr_reg((uint32_t)dest, (uint32_t)dest, (uint32_t)dest_hi,
                        FLAGS_BEHAVIOUR_NOT_IMPORTANT,
                        (thumb_shift){THUMB_SHIFT_LSL, (uint32_t)low_bits, THUMB_SHIFT_IMMEDIATE},
                        ENFORCE_ENCODING_NONE));
    if (!is_unsigned && size < 32)
      asm_bfx_sign_extend(dest, size);
    return;
  }
  /* size > 32 in a 64-bit container: keep the halves separate. */
  asm_bfx_one(dest, dest, pos, 32 - pos, 1);
  asm_bfx_one(dest_hi, dest_hi, 0, size - (32 - pos), 1);
}

/* Emit a VPUSH/VPOP for each contiguous run of callee-saved VFP registers
 * (s16-s31) in `mask` (bit s = s-register s).  The VSTMDB/VLDMIA encoding
 * packs one starting register and a count, so a non-contiguous set (s16 and
 * s31) needs one transfer per run; a single transfer would save the registers
 * after the first instead of the ones named.  A "d" clobber sets both of its
 * s halves, so it falls out as one run of two. */
static void asm_emit_vfp_save(uint32_t mask, int load)
{
  uint32_t runs[16];
  int nruns = 0;
  int s;
  for (s = 16; s <= 31; s++)
  {
    if (!(mask & (1u << s)))
      continue;
    uint32_t run = 0;
    while (s <= 31 && (mask & (1u << s)))
    {
      run |= 1u << s;
      s++;
    }
    s--;
    runs[nruns++] = run;
  }
  /* Push in ascending order; pop in reverse: each VPUSH lands below the
   * previous one, so the last-pushed run is at the lowest address and the
   * first VLDMIA must take it. */
  for (int r = 0; r < nruns; r++)
    ot_check(load ? th_vpop(runs[nruns - 1 - r], 0) : th_vpush(runs[r], 0));
}

ST_FUNC void asm_gen_code(ASMOperand *operands, int nb_operands, int nb_outputs, int is_output, uint8_t *clobber_regs,
                          int out_reg)
{
  uint8_t regs_allocated[NB_ASM_REGS];
  ASMOperand *op;
  int i, reg;
  uint32_t saved_regset = 0;
  /* Callee-saved VFP registers (s16-s31) the statement clobbers, bit s =
   * s-register s.  asm_clobber records them in clobber_regs[16+s] (a "d"
   * clobber sets both halves).  s0-s15 are caller-saved and need no save.
   * Asked of the encodings, not of the unit the file started with: an option
   * pragma or .fpu lets the body use s16-s31 later (arm_fpu_option_changed). */
  uint32_t vfp_saved = 0;
  if (tcc_target_has(TCC_CAP_HW_FP_SP) && !(tcc_state && TCC_FP_ABI_SOFT(tcc_state)))
  {
    for (i = 16; i <= 31; i++)
      if (clobber_regs[16 + i])
        vfp_saved |= 1u << i;
  }

  // TODO: Check non-E ABI.
  // Note: Technically, r13 (sp) is also callee-saved--but that does not matter
  // yet
  static const uint8_t reg_saved[] = {4, 5, 6, 7, 8, 9 /* Note: sometimes special reg "sb" */, 10, 11};

  /* mark all used registers */
  memcpy(regs_allocated, clobber_regs, sizeof(regs_allocated));
  for (i = 0; i < nb_operands; i++)
  {
    op = &operands[i];
    if (op->reg >= 0)
    {
      regs_allocated[op->reg] = 1;
      if (op->reg_pair && op->reg + 1 < 16)
        regs_allocated[op->reg + 1] = 1;
    }
  }
  for (i = 0; i < sizeof(reg_saved) / sizeof(reg_saved[0]); i++)
  {
    reg = reg_saved[i];
    if (regs_allocated[reg])
      saved_regset |= 1 << reg;
  }

  if (!is_output)
  { // prolog
    /* Save clobbered callee-saved VFP registers first, above the GPR save
     * below, so the GPR save-slot offsets (measured from the SP at the
     * bottom of the GPR area) are unchanged. */
    if (vfp_saved)
      asm_emit_vfp_save(vfp_saved, 0);
    /* generate reg save code */
    if (saved_regset)
    {
      gen_le16(0xe92d);       /* STMDB SP!, first halfword */
      gen_le16(saved_regset); /* register list second halfword */
    }
    asm_save_sp_bias = 4 * __builtin_popcount(saved_regset) + 4 * __builtin_popcount(vfp_saved);

    /* Sequence the operand loads.  Emitting them in declaration order is wrong
     * as soon as one operand's destination register still holds another
     * operand's source value: the first load clobbers it and the second reads
     * garbage.  With register-allocated values that permutation is ordinary
     * rather than exotic -- two float parameters ended up in r2 and r0 while
     * the constraints asked for r0 and r1, so `"r"(a), "r"(b)` loaded a into
     * both registers and every __asm__ over two same-typed operands silently
     * computed f(a, a).  So treat the loads as the parallel move they are:
     * emit one only once no pending load still reads its destination, and
     * break a cycle through the stack.
     *
     * A cycle unwinds completely once broken (the chain empties from the
     * pushed edge), so at most one value is parked at a time and the push/pop
     * pair stays properly nested. */
    struct
    {
      int dest;         /* register being written */
      int dest_hi;      /* second register of a 64-bit operand's pair, or -1 */
      int src;          /* register read, or -1 if this load reads none */
      int src2;         /* second register read (64-bit GPR pair), or -1 */
      int done;         /* already emitted */
      int from_stack;   /* stack push sequence if low half was parked, 0 otherwise */
      int from_stack2;  /* stack push sequence if high half was parked, 0 otherwise */
      int vfp_dest;     /* 't'/'w' operand: VFP register moved into after load, or -1 */
      uint8_t vfp_double;
      int bf_pos;       /* bit-field position in its container, or -1 */
      int bf_size;      /* bit-field width in bits, or 0 when not a bit-field */
      int bf_bits;      /* container width in bits (8/16/32/64) */
      uint8_t bf_unsigned;
      IROperand ir_src; /* what to load, when not from_stack */
    } loads[MAX_ASM_OPERANDS];
    int nb_loads = 0;
    int stack_seq = 0;

    for (i = 0; i < nb_operands; i++)
    {
      op = &operands[i];
      if (op->reg < 0)
        continue;

      IROperand src;
      if ((op->vt->r & VT_VALMASK) == VT_LLOCAL && op->is_memory)
      {
        /* memory reference case (for both input and
           output cases) */
        /* The pointer lives in the operand's spill slot and c.i is final:
         * load that slot's word -- the pointer itself -- into op->reg and the
         * template's [rN] dereferences it.  svalue_to_iroperand rejects
         * VT_LLOCAL (the frontend lowers those before the IR), so the slot is
         * named directly, as x86_64's asm_llocal_slot does
         * (docs/bugs/asm-input-memory-source-rejects-spilled-pointer.md). */
        src = irop_make_stackoff(-1, (int32_t)op->vt->c.i, /*is_lval*/ 1, /*is_param*/ 0, IROP_BTYPE_INT32);
      }
      else if (op->is_memory)
      {
        /* `[rN]` moved off a clobbered rN: the address itself */
        src = asm_operand_irop(op->vt);
        src.is_lval = 0;
        src.btype = IROP_BTYPE_INT32;
      }
      else if (i >= nb_outputs || op->is_rw)
      { // not write-only
        src = asm_operand_irop(op->vt);
        if (op->is_llong)
          tcc_error("long long not implemented");
      }
      else
      {
        continue; /* write-only output: nothing to load */
      }

      /* A non-memory bit-field operand (a "+r" output, or an input whose
       * frontend extraction did not run) loads its whole container; the
       * extraction is emitted after the load below.  Memory operands hand
       * the asm the object address and stay unextracted. */
      int bf_pos = -1, bf_size = 0, bf_bits = 0;
      const int bf_unsigned = op->vt && (op->vt->type.t & VT_UNSIGNED) != 0;
      if (!op->is_memory && op->vt)
        asm_bitfield_info(op->vt, &bf_pos, &bf_size, &bf_bits);

      /* Only a plain register source can be destroyed by another load: the
       * other kinds read sp/fp/r10 or an immediate, and the constraint solver
       * hands out r0-r8 only, so they cannot collide with a destination. */
      MachineOperand probe = machine_op_from_ir(tcc_state->ir, &src);
      const int src_reg = (probe.kind == MACH_OP_REG && !probe.needs_deref) ? probe.u.reg.r0 : -1;
      const int src_reg2 = (probe.kind == MACH_OP_REG && !probe.needs_deref && probe.u.reg.r1 >= 0) ? probe.u.reg.r1 : -1;

      /* A 64-bit operand ('w' double or int64 const) holds its value in (reg, reg+1);
       * the solver reserved the pair for it, so both words are loaded. */
      const int dest_hi = op->reg_pair ? op->reg + 1 : -1;

      loads[nb_loads].dest = op->reg;
      loads[nb_loads].dest_hi = dest_hi;
      loads[nb_loads].src = src_reg;
      loads[nb_loads].src2 = src_reg2;
      loads[nb_loads].done = 0;
      loads[nb_loads].from_stack = 0;
      loads[nb_loads].from_stack2 = 0;
      loads[nb_loads].vfp_dest = op->vfp_reg;
      loads[nb_loads].vfp_double = op->vfp_double;
      loads[nb_loads].bf_pos = bf_pos;
      loads[nb_loads].bf_size = bf_size;
      loads[nb_loads].bf_bits = bf_bits;
      loads[nb_loads].bf_unsigned = bf_unsigned;
      loads[nb_loads].ir_src = src;
      nb_loads++;
    }

    /* The operand registers are physical registers the constraint solver
     * handed out; IR liveness does not know about them, so the scratch
     * allocator would otherwise hand one out while materializing an address,
     * a chain base or a large stack offset for a later operand — clobbering
     * an input the asm body still reads, or one an earlier load already
     * wrote.  Exclude every loaded destination (and pair high) and every
     * pending source register for the whole load sequence. */
    uint32_t load_regs = 0;
    for (int m = 0; m < nb_loads; m++)
    {
      if (loads[m].dest >= 0)
        load_regs |= 1u << (uint32_t)loads[m].dest;
      if (loads[m].dest_hi >= 0)
        load_regs |= 1u << (uint32_t)loads[m].dest_hi;
      if (loads[m].src >= 0)
        load_regs |= 1u << (uint32_t)loads[m].src;
      if (loads[m].src2 >= 0)
        load_regs |= 1u << (uint32_t)loads[m].src2;
    }
    scratch_global_exclude |= load_regs;

    int remaining = nb_loads;
    while (remaining > 0)
    {
      int progress = 0;
      for (int l = 0; l < nb_loads; l++)
      {
        if (loads[l].done)
          continue;

        int blocked = 0;
        for (int m = 0; m < nb_loads && !blocked; m++)
        {
          if (m == l || loads[m].done)
            continue;
          /* A pair load writes two registers: whoever still reads either of
           * them goes first. */
          blocked = (loads[m].src >= 0 &&
                     (loads[m].src == loads[l].dest || loads[m].src == loads[l].dest_hi)) ||
                    (loads[m].src2 >= 0 &&
                     (loads[m].src2 == loads[l].dest || loads[m].src2 == loads[l].dest_hi));
        }
        if (blocked)
          continue;

        if (loads[l].dest_hi >= 0)
        {
          MachineOperand mop = machine_op_from_ir(tcc_state->ir, &loads[l].ir_src);
          if ((mop.kind == MACH_OP_REG || mop.kind == MACH_OP_VFP_REG) && mop.needs_deref)
          {
            /* Pointer in GPR or VFP to 64-bit value (e.g. "w"(*p)): load [base, #0] and [base, #4]. */
            uint32_t base;
            if (mop.kind == MACH_OP_VFP_REG)
            {
              ot_check(th_vmov_gp_sp((uint16_t)loads[l].dest_hi, (uint16_t)mop.u.reg.r0, 1));
              base = (uint32_t)loads[l].dest_hi;
              ot_check(th_ldr_imm((uint32_t)loads[l].dest, base, 0, 0x6, ENFORCE_ENCODING_NONE));
              ot_check(th_ldr_imm((uint32_t)loads[l].dest_hi, base, 4, 0x6, ENFORCE_ENCODING_NONE));
            }
            else
            {
              base = (uint32_t)mop.u.reg.r0;
              MachineOperand lo = mop;
              lo.is_64bit = false;
              lo.btype = IROP_BTYPE_INT32;
              tcc_gen_mach_load_to_reg(loads[l].dest, &lo);
              ot_check(th_ldr_imm((uint32_t)loads[l].dest_hi, base, 4, 0x6, ENFORCE_ENCODING_NONE));
            }
          }
          else
          {
            MachineOperand lo = mach_make_lo_half(&mop);
            MachineOperand hi = mach_make_hi_half(&mop);
            if (loads[l].from_stack || loads[l].from_stack2)
            {
              /* Pop in reverse push order to maintain stack LIFO across both halves. */
              if (loads[l].from_stack > loads[l].from_stack2)
              {
                gen_le16(0xe8bd);
                gen_le16((1u << (uint32_t)loads[l].dest) | (1u << R_LR));
                if (loads[l].from_stack2)
                {
                  gen_le16(0xe8bd);
                  gen_le16((1u << (uint32_t)loads[l].dest_hi) | (1u << R_LR));
                }
                else
                  tcc_gen_mach_load_to_reg(loads[l].dest_hi, &hi);
              }
              else
              {
                gen_le16(0xe8bd);
                gen_le16((1u << (uint32_t)loads[l].dest_hi) | (1u << R_LR));
                if (loads[l].from_stack)
                {
                  gen_le16(0xe8bd);
                  gen_le16((1u << (uint32_t)loads[l].dest) | (1u << R_LR));
                }
                else
                  tcc_gen_mach_load_to_reg(loads[l].dest, &lo);
              }
            }
            else if (hi.kind == MACH_OP_REG && !hi.needs_deref && loads[l].dest == hi.u.reg.r0)
            {
              tcc_gen_mach_load_to_reg(loads[l].dest_hi, &hi);
              tcc_gen_mach_load_to_reg(loads[l].dest, &lo);
            }
            else
            {
              tcc_gen_mach_load_to_reg(loads[l].dest, &lo);
              tcc_gen_mach_load_to_reg(loads[l].dest_hi, &hi);
            }
          }
        }
        else if (loads[l].from_stack)
        {
          /* LDMIA SP!, {dest, lr} -- same raw encoding idiom as the register
           * save/restore above.  lr rides along purely to keep the transfer two
           * registers wide: a single-register STMDB/LDMIA SP! is UNPREDICTABLE,
           * and operand registers reach r8, past what the 16-bit push/pop
           * encodes.  lr comes back with the value it was pushed with, and
           * dest < lr always, so the register-number-to-address order pairs
           * them correctly. */
          gen_le16(0xe8bd);
          gen_le16((1u << (uint32_t)loads[l].dest) | (1u << R_LR));
        }
        else
        {
          MachineOperand mop = machine_op_from_ir(tcc_state->ir, &loads[l].ir_src);
          tcc_gen_mach_load_to_reg(loads[l].dest, &mop);
        }
        if (loads[l].bf_size)
        {
          /* The load above brought in the whole container (or, for a
           * parked load, the pop just did): extract the field into the
           * destination before the asm body sees it. */
          if (loads[l].bf_bits <= 32 || loads[l].dest_hi >= 0)
            asm_bfx_extract(loads[l].dest, loads[l].dest_hi, loads[l].bf_pos, loads[l].bf_size,
                            loads[l].bf_bits, loads[l].bf_unsigned);
          else if (loads[l].bf_pos + loads[l].bf_size <= 32)
            asm_bfx_one(loads[l].dest, loads[l].dest, loads[l].bf_pos, loads[l].bf_size,
                        loads[l].bf_unsigned);
          else
          {
            /* 64-bit container with a single destination: only the low
             * word was loaded.  Reload the high half when its encoding
             * can be formed safely, and extract / combine from it. */
            MachineOperand mop = machine_op_from_ir(tcc_state->ir, &loads[l].ir_src);
            /* The high half is at +4 for every kind except a bare register
             * (whose high half is r1) and a VFP register. */
            const int hi_ok = (mop.kind != MACH_OP_REG && mop.kind != MACH_OP_VFP_REG) ||
                              (mop.kind == MACH_OP_REG && mop.needs_deref) ||
                              (mop.kind == MACH_OP_REG && thumb_is_hw_reg(mop.u.reg.r1));
            if (hi_ok && loads[l].bf_size <= 32)
            {
              if (loads[l].bf_pos >= 32)
              {
                if (mop.kind == MACH_OP_REG && mop.needs_deref)
                  load_from_base(loads[l].dest, PREG_REG_NONE, IROP_BTYPE_INT32, 0, 4, 0,
                                 (uint32_t)mop.u.reg.r0);
                else
                {
                  MachineOperand hi = mach_make_hi_half(&mop);
                  hi.btype = IROP_BTYPE_INT32;
                  tcc_gen_mach_load_to_reg(loads[l].dest, &hi);
                }
                asm_bfx_one(loads[l].dest, loads[l].dest, loads[l].bf_pos - 32, loads[l].bf_size,
                            loads[l].bf_unsigned);
              }
              else
              {
                const int low_bits = 32 - loads[l].bf_pos;
                /* Load the high half before extracting from dest: dest may
                 * be the address base the high half is read through. */
                ScratchRegAlloc hi_reg = get_scratch_reg_with_save(1u << (uint32_t)loads[l].dest);
                if (mop.kind == MACH_OP_REG && mop.needs_deref)
                  load_from_base(hi_reg.reg, PREG_REG_NONE, IROP_BTYPE_INT32, 0, 4, 0,
                                 (uint32_t)mop.u.reg.r0);
                else
                {
                  MachineOperand hi = mach_make_hi_half(&mop);
                  hi.btype = IROP_BTYPE_INT32;
                  tcc_gen_mach_load_to_reg(hi_reg.reg, &hi);
                }
                asm_bfx_one(loads[l].dest, loads[l].dest, loads[l].bf_pos, low_bits, 1);
                asm_bfx_one(hi_reg.reg, hi_reg.reg, 0, loads[l].bf_size - low_bits, 1);
                ot_check(th_orr_reg((uint32_t)loads[l].dest, (uint32_t)loads[l].dest,
                                    (uint32_t)hi_reg.reg, FLAGS_BEHAVIOUR_NOT_IMPORTANT,
                                    (thumb_shift){THUMB_SHIFT_LSL, (uint32_t)low_bits,
                                                  THUMB_SHIFT_IMMEDIATE},
                                    ENFORCE_ENCODING_NONE));
                restore_scratch_reg(&hi_reg);
                if (!loads[l].bf_unsigned && loads[l].bf_size < 32)
                  asm_bfx_sign_extend(loads[l].dest, loads[l].bf_size);
              }
            }
            else if (loads[l].bf_pos < 32)
              asm_bfx_one(loads[l].dest, loads[l].dest, loads[l].bf_pos,
                          loads[l].bf_size < 32 - loads[l].bf_pos ? loads[l].bf_size
                                                                   : 32 - loads[l].bf_pos,
                          1);
            /* else: field wholly in the unloaded high word; leave dest as loaded. */
          }
        }
        if (loads[l].vfp_dest >= 0)
        {
          if (loads[l].vfp_double)
            ot_check(th_vmov_2gp_dp((uint16_t)loads[l].dest, (uint16_t)loads[l].dest_hi,
                                    (uint16_t)loads[l].vfp_dest, 0));
          else
            ot_check(th_vmov_gp_sp((uint16_t)loads[l].dest, (uint16_t)loads[l].vfp_dest, 0));
        }
        loads[l].done = 1;
        remaining--;
        progress = 1;
      }

      if (progress)
        continue;

      /* Nothing is emittable: the remaining loads form one or more permutation
       * cycles.  Park the source of one of them on the stack.  That load then
       * reads no register, which unblocks whoever wanted to write it, and the
       * cycle unwinds; the parked value comes back with a pop into its
       * destination as the last step of that cycle. */
      int broke = 0;
      for (int l = 0; l < nb_loads && !broke; l++)
      {
        if (loads[l].done)
          continue;
        if (loads[l].src >= 0)
        {
          /* STMDB SP!, {src, lr}; see the pop above for why lr is paired in. */
          gen_le16(0xe92d);
          gen_le16((1u << (uint32_t)loads[l].src) | (1u << R_LR));
          loads[l].src = -1;
          loads[l].from_stack = ++stack_seq;
          broke = 1;
        }
        else if (loads[l].src2 >= 0)
        {
          gen_le16(0xe92d);
          gen_le16((1u << (uint32_t)loads[l].src2) | (1u << R_LR));
          loads[l].src2 = -1;
          loads[l].from_stack2 = ++stack_seq;
          broke = 1;
        }
      }
      if (!broke)
        tcc_ice("cannot sequence inline asm operand loads");
    }
    scratch_global_exclude &= ~load_regs;
  }
  else
  { // epilog
    /* The asm body was emitted without passing through ot(), so no register-
     * content cache saw what it wrote.  Forget them before storing outputs:
     * with a stale `mov` equivalence the store of a "+r" operand back to its
     * variable (`mov r4, r0` after the body incremented r0) is elided as a
     * copy between registers the cache still believes equal. */
    tcc_gen_machine_imm_cache_reset();
    tcc_gen_machine_mov_equiv_reset();
    tcc_gen_machine_strldr_cache_reset();

    /* Unpack VFP outputs into their disjoint GP transfer register(s) before
     * sequencing stores, so the parallel-move solver handles VFP outputs just
     * like GPR outputs (including cycle-breaking across registers). */
    for (i = 0; i < nb_outputs; i++)
    {
      op = &operands[i];
      if (op->reg < 0 || op->vfp_reg < 0 || op->is_memory)
        continue;
      if (op->vfp_double)
        ot_check(th_vmov_2gp_dp((uint16_t)op->reg, (uint16_t)(op->reg + 1), (uint16_t)op->vfp_reg, 1));
      else
        ot_check(th_vmov_gp_sp((uint16_t)op->reg, (uint16_t)op->vfp_reg, 1));
    }

    /* generate save code
     *
     * The write-backs are a parallel move, exactly like the loads above, and
     * need the same sequencing.  Each store moves the value the asm left in
     * op->reg to that operand's home, and a home is an ordinary allocated
     * register: with a call right after the asm the homes are its argument
     * registers, in the order the *call* names them rather than the order of the
     * constraints.  Storing in operand order is wrong as soon as one output's
     * home is a register the asm used for a later output -- `mov r1, r0` (t's
     * home) erases u, which the body wrote in r1, before u's own store reads it.
     * So emit a store only once no pending store still reads its destination,
     * and break a cycle through the stack.
     *
     * A store that writes no register -- a spilled or stack home, a global, a
     * store through a pointer, the save-slot case, an "m" operand the asm wrote
     * itself -- is never a destination anyone reads, so it is never blocked and
     * goes first.  It reads only its own asm register plus the address register
     * of an lvalue operand, which is the home of a value live across the
     * statement and so never another output's home. */
    enum
    {
      ST_LLOCAL, /* the pointer is in a frame slot: load it, store through it */
      ST_MEM,    /* the asm wrote the memory itself, through op->reg */
      ST_SLOT,   /* the home is a callee-saved register the asm saved: its save slot */
      ST_MOVE,   /* the home is a register: a mov */
      ST_HOME,   /* a frame slot, a stack slot or a global: reads the source, writes no register */
      ST_PTR64   /* pointer in GPR to 64-bit home: store (src, src_hi) at [base, #0/#4] */
    };
    struct
    {
      int op_index;    /* the operand whose value is stored back */
      int src;         /* the register the asm left it in; -1 once parked */
      int src_hi;      /* high register for 64-bit ST_LLOCAL/ST_PTR64, or -1 */
      int dst;         /* the register the store writes, -1 when it writes memory */
      int kind;        /* ST_... above */
      int done;        /* already emitted */
      int from_stack;  /* the source was parked; satisfy the store with a pop */
      uint8_t is_64bit;/* true for ST_LLOCAL/ST_PTR64 storing 2 words */
      int bf_pos;      /* bit-field position in its container, or -1 */
      int bf_size;     /* bit-field width in bits, or 0 when not a bit-field */
      int bf_bits;     /* container width in bits (8/16/32/64) */
      MachineOperand home; /* the destination, for ST_SLOT / ST_MOVE / ST_HOME / ST_PTR64 */
    } stores[MAX_ASM_OPERANDS * 2];
    int nb_stores = 0;

    for (i = 0; i < nb_outputs; i++)
    {
      op = &operands[i];
      if (op->reg < 0)
        continue;
      int bf_pos = -1, bf_size = 0, bf_bits = 0;
      asm_bitfield_info(op->vt, &bf_pos, &bf_size, &bf_bits);

      if ((op->vt->r & VT_VALMASK) == VT_LLOCAL)
      {
        if (op->is_memory)
        {
          /* the pointer lives in a frame slot and the asm wrote through it */
          continue;
        }
        /* out_reg is picked outside every output register, so this store writes
         * a register no pending store reads. */
        stores[nb_stores].op_index = i;
        stores[nb_stores].src = op->reg;
        stores[nb_stores].src_hi = op->vfp_double ? op->reg + 1 : -1;
        stores[nb_stores].dst = out_reg;
        stores[nb_stores].kind = ST_LLOCAL;
        stores[nb_stores].done = 0;
        stores[nb_stores].from_stack = 0;
        stores[nb_stores].is_64bit = op->vfp_double;
        stores[nb_stores].bf_pos = bf_pos;
        stores[nb_stores].bf_size = bf_size;
        stores[nb_stores].bf_bits = bf_bits;
        memset(&stores[nb_stores].home, 0, sizeof(stores[nb_stores].home));
        nb_stores++;
        continue;
      }
      if (op->is_memory)
      {
        stores[nb_stores].op_index = i;
        stores[nb_stores].src = op->reg;
        stores[nb_stores].src_hi = -1;
        stores[nb_stores].dst = -1;
        stores[nb_stores].kind = ST_MEM;
        stores[nb_stores].done = 0;
        stores[nb_stores].from_stack = 0;
        stores[nb_stores].is_64bit = 0;
        stores[nb_stores].bf_pos = bf_pos;
        stores[nb_stores].bf_size = bf_size;
        stores[nb_stores].bf_bits = bf_bits;
        memset(&stores[nb_stores].home, 0, sizeof(stores[nb_stores].home));
        nb_stores++;
        continue;
      }

      IROperand ir_op = asm_operand_irop(op->vt);
      MachineOperand mop = machine_op_from_ir(tcc_state->ir, &ir_op);
      if (op->is_llong)
        tcc_error("long long not implemented");
      if (op->vfp_double && (mop.kind == MACH_OP_REG || mop.kind == MACH_OP_VFP_REG) && mop.needs_deref)
      {
        stores[nb_stores].op_index = i;
        stores[nb_stores].src = op->reg;
        stores[nb_stores].src_hi = op->reg + 1;
        stores[nb_stores].dst = -1;
        stores[nb_stores].kind = ST_PTR64;
        stores[nb_stores].done = 0;
        stores[nb_stores].from_stack = 0;
        stores[nb_stores].is_64bit = 1;
        stores[nb_stores].bf_pos = -1;
        stores[nb_stores].bf_size = 0;
        stores[nb_stores].bf_bits = 0;
        stores[nb_stores].home = mop;
        nb_stores++;
        continue;
      }

      const int n_halves = op->vfp_double ? 2 : 1;
      for (int h = 0; h < n_halves; h++)
      {
        MachineOperand half = op->vfp_double ? (h == 0 ? mach_make_lo_half(&mop) : mach_make_hi_half(&mop)) : mop;
        stores[nb_stores].op_index = i;
        stores[nb_stores].src = op->reg + h;
        /* A register pair holding a >32-bit bit-field: the high half lives in
         * op->reg + 1 and is inserted separately, not shifted out of src. */
        stores[nb_stores].src_hi =
            (!op->vfp_double && op->reg_pair && bf_bits == 64 && bf_size > 32) ? op->reg + 1 : -1;
        stores[nb_stores].dst = -1;
        stores[nb_stores].done = 0;
        stores[nb_stores].from_stack = 0;
        stores[nb_stores].is_64bit = 0;
        stores[nb_stores].bf_pos = (h == 0 && !op->vfp_double) ? bf_pos : -1;
        stores[nb_stores].bf_size = (h == 0 && !op->vfp_double) ? bf_size : 0;
        stores[nb_stores].bf_bits = (h == 0 && !op->vfp_double) ? bf_bits : 0;
        stores[nb_stores].home = half;
        const int is_reg_home =
            half.kind == MACH_OP_REG && !half.needs_deref && half.u.reg.r1 < 0 && half.u.reg.r0 >= 0 &&
            half.u.reg.r0 < 16;
        if (is_reg_home && (saved_regset & (1u << half.u.reg.r0)))
        {
          /* The home is a register the asm saved: the restore below would throw
             the value away, so it goes into the save slot, which
             the restore then loads.  STR.W op->reg, [sp, #slot] */
          stores[nb_stores].kind = ST_SLOT;
        }
        else if (is_reg_home)
        {
          stores[nb_stores].kind = ST_MOVE;
          stores[nb_stores].dst = half.u.reg.r0;
        }
        else
        {
          stores[nb_stores].kind = ST_HOME;
        }
        nb_stores++;
      }
    }

    /* The asm output registers are physical registers the constraint solver
     * handed out; IR liveness does not know about them, so a scratch register
     * taken while emitting a store below -- an address, a far stack offset --
     * would otherwise land on one a pending store still reads: the store to a
     * global clobbered the register holding a later output's value.  Exclude
     * every source register (and pair high) of every store for the whole
     * write-back sequence, the same reservation the operand loads above make.
     * A parked store reads no register, and over-excluding one that is already
     * done only costs scratch availability, so the full set is safe. */
    uint32_t store_regs = 0;
    for (int m = 0; m < nb_stores; m++)
    {
      if (stores[m].src >= 0)
        store_regs |= 1u << (uint32_t)stores[m].src;
      if (stores[m].src_hi >= 0)
        store_regs |= 1u << (uint32_t)stores[m].src_hi;
    }
    scratch_global_exclude |= store_regs;

    /* An asm body that declares "r7" in a frame-pointer function may write the
     * frame pointer itself, and the output stores below address frame slots
     * through [r7, #off] (ST_HOME, and the ST_LLOCAL pointer load): emitted
     * before the epilogue's LDMIA restores r7 they would store through the
     * clobbered value -- a wild store (docs/bugs/
     * asm-r7-clobber-output-store-before-restore.md).  So restore r7 early,
     * from its save slot, before the stores.  The LDR does not write back sp,
     * so the save area stays intact for the ST_SLOT stores and the LDMIA
     * below, and asm_save_sp_bias for SP-relative accesses stays valid.  The
     * stores still run before that LDMIA, so an output the solver left in a
     * saved callee-saved register (r4-r8) is still read before its restore;
     * the LDMIA then reloads r7 with the same value.  A body that does not
     * really write r7 gets the same value back -- harmless.  Plain ot_check,
     * not ot_check_ldr_imm: the reload must always be emitted, never dropped
     * as a redundant one. */
    if (tcc_state->need_frame_pointer && (saved_regset & (1u << R_FP)))
    {
      const int fp_slot = 4 * __builtin_popcount(saved_regset & ((1u << R_FP) - 1));
      ot_check(th_ldr_imm(R_FP, R_SP, fp_slot, 6, ENFORCE_ENCODING_NONE));
    }

    int remaining = nb_stores;
    while (remaining > 0)
    {
      int progress = 0;
      for (int s = 0; s < nb_stores; s++)
      {
        if (stores[s].done)
          continue;

        int blocked = 0;
        for (int m = 0; m < nb_stores && !blocked; m++)
        {
          if (m == s || stores[m].done)
            continue;
          blocked = (stores[s].dst >= 0 && (stores[m].src == stores[s].dst || stores[m].src_hi == stores[s].dst));
        }
        if (blocked)
          continue;

        switch (stores[s].kind)
        {
        case ST_MEM:
          /* the asm wrote the memory itself, through op->reg */
          break;

        case ST_LLOCAL: {
          const ASMOperand *so = &operands[stores[s].op_index];
          IROperand ir_op = asm_operand_irop(so->vt);

          /* Load pointer from LOCAL stack slot into out_reg.
             Change LLOCAL->LOCAL and set btype to PTR (INT32). */
          IROperand addr = ir_op;
          addr.btype = IROP_BTYPE_INT32;
          MachineOperand addr_mop = machine_op_from_ir(tcc_state->ir, &addr);
          tcc_gen_mach_load_to_reg(out_reg, &addr_mop);

          if (stores[s].bf_size && !stores[s].is_64bit)
          {
            /* Bit-field through the pointer: read-modify-write the container. */
            const int cbtype = irop_get_btype(ir_op);
            ScratchRegAlloc cont = get_scratch_reg_with_save((1u << (uint32_t)stores[s].src) | (1u << (uint32_t)out_reg));
            if (stores[s].bf_bits <= 32)
            {
              load_from_base(cont.reg, PREG_REG_NONE, cbtype, (int)ir_op.is_unsigned, 0, 0, (uint32_t)out_reg);
              asm_bfi_insert(cont.reg, cont.reg, stores[s].src, stores[s].bf_pos, stores[s].bf_size, stores[s].bf_bits);
              if (cbtype == IROP_BTYPE_INT8)
                th_store8_imm_or_reg(cont.reg, (uint32_t)out_reg, 0, 0);
              else if (cbtype == IROP_BTYPE_INT16)
                th_store16_imm_or_reg(cont.reg, (uint32_t)out_reg, 0, 0);
              else
                th_store32_imm_or_reg_ex(cont.reg, (uint32_t)out_reg, 0, 0, (1u << (uint32_t)cont.reg));
            }
            else
            {
              ScratchRegAlloc hi = get_scratch_reg_with_save(
                  (1u << (uint32_t)stores[s].src) | (1u << (uint32_t)out_reg) | (1u << (uint32_t)cont.reg));
              load_from_base(cont.reg, PREG_REG_NONE, IROP_BTYPE_INT32, 0, 0, 0, (uint32_t)out_reg);
              load_from_base(hi.reg, PREG_REG_NONE, IROP_BTYPE_INT32, 0, 4, 0, (uint32_t)out_reg);
              asm_bfi_insert(cont.reg, hi.reg, stores[s].src, stores[s].bf_pos, stores[s].bf_size, 64);
              th_store32_imm_or_reg_ex(cont.reg, (uint32_t)out_reg, 0, 0, (1u << (uint32_t)cont.reg));
              th_store32_imm_or_reg_ex(hi.reg, (uint32_t)out_reg, 4, 0, (1u << (uint32_t)hi.reg));
              restore_scratch_reg(&hi);
            }
            restore_scratch_reg(&cont);
            break;
          }
          /* Store the source register(s) through the pointer now in out_reg */
          MachineOperand store_mop;
          memset(&store_mop, 0, sizeof(store_mop));
          store_mop.kind = MACH_OP_REG;
          store_mop.btype = stores[s].is_64bit ? IROP_BTYPE_INT32 : irop_get_btype(ir_op);
          store_mop.is_unsigned = ir_op.is_unsigned;
          store_mop.u.reg.r0 = out_reg;
          store_mop.u.reg.r1 = -1;
          store_mop.needs_deref = true;
          asm_store_reg_mop(stores[s].src, &store_mop);
          if (stores[s].is_64bit)
            ot_check(th_str_imm((uint32_t)stores[s].src_hi, (uint32_t)out_reg, 4, 0x6, ENFORCE_ENCODING_NONE));
          break;
        }

        case ST_PTR64: {
          uint32_t base;
          if (stores[s].home.kind == MACH_OP_VFP_REG)
          {
            ot_check(th_vmov_gp_sp(R_IP, (uint16_t)stores[s].home.u.reg.r0, 1));
            base = R_IP;
          }
          else
            base = (uint32_t)stores[s].home.u.reg.r0;
          ot_check(th_str_imm((uint32_t)stores[s].src, base, 0, 0x6, ENFORCE_ENCODING_NONE));
          ot_check(th_str_imm((uint32_t)stores[s].src_hi, base, 4, 0x6, ENFORCE_ENCODING_NONE));
          break;
        }

        case ST_SLOT: {
          const int home_reg = stores[s].home.u.reg.r0;
          const int slot = 4 * __builtin_popcount(saved_regset & ((1u << home_reg) - 1));
          if (stores[s].bf_size && stores[s].bf_bits == 64 && stores[s].src_hi >= 0)
          {
            /* Register pair holding a >32-bit bit-field: insert each half
             * into its own save slot. */
            const int hi_reg = stores[s].home.u.reg.r1;
            asm_bfi_store_save_slot(stores[s].src, home_reg, stores[s].bf_pos, 32 - stores[s].bf_pos,
                                    saved_regset);
            if (hi_reg >= 0 && (saved_regset & (1u << hi_reg)))
              asm_bfi_store_save_slot(stores[s].src_hi, hi_reg, 0,
                                      stores[s].bf_size - (32 - stores[s].bf_pos), saved_regset);
            else if (hi_reg >= 0)
              asm_bfi_insert_high_half(hi_reg, stores[s].src_hi, stores[s].bf_pos, stores[s].bf_size);
          }
          else if (stores[s].bf_size && stores[s].bf_bits <= 32)
          {
            /* Bit-field whose container lives in a saved register: insert
             * into the copy in its save slot, which the restore loads. */
            const int bias0 = scratch_push_sp_bias();
            ScratchRegAlloc cont = get_scratch_reg_with_save(1u << (uint32_t)stores[s].src);
            const int adj_slot = slot + (scratch_push_sp_bias() - bias0);
            ot_check(th_ldr_imm((uint32_t)cont.reg, R_SP, (uint32_t)adj_slot, 6, ENFORCE_ENCODING_NONE));
            asm_bfi_insert(cont.reg, cont.reg, stores[s].src, stores[s].bf_pos, stores[s].bf_size, stores[s].bf_bits);
            gen_le16(0xf8cd);
            gen_le16((uint16_t)((cont.reg << 12) | adj_slot));
            restore_scratch_reg(&cont);
          }
          else
          {
            gen_le16(0xf8cd);
            gen_le16((uint16_t)((stores[s].src << 12) | slot));
          }
          break;
        }

        case ST_MOVE:
          if (stores[s].from_stack)
            ot_check(th_pop((uint16_t)((1u << (uint32_t)stores[s].dst) | (1u << R_LR))));
          else if (stores[s].bf_size && stores[s].bf_bits <= 32)
            asm_bfi_insert(stores[s].dst, stores[s].dst, stores[s].src, stores[s].bf_pos, stores[s].bf_size, stores[s].bf_bits);
          else if (stores[s].bf_size && stores[s].bf_bits == 64)
          {
            /* Register pair holding a 64-bit container. */
            const int hi_reg = stores[s].home.u.reg.r1;
            if (hi_reg >= 0)
            {
              if (stores[s].src_hi >= 0)
              {
                asm_bfi_insert_low_half(stores[s].dst, stores[s].src, stores[s].bf_pos);
                asm_bfi_insert_high_half(hi_reg, stores[s].src_hi, stores[s].bf_pos, stores[s].bf_size);
              }
              else
                asm_bfi_insert(stores[s].dst, hi_reg, stores[s].src, stores[s].bf_pos, stores[s].bf_size, 64);
            }
            else
              tcc_gen_mach_store_from_reg(stores[s].src, &stores[s].home);
          }
          else
            tcc_gen_mach_store_from_reg(stores[s].src, &stores[s].home);
          break;

        case ST_HOME:
          if (stores[s].bf_size && stores[s].home.kind != MACH_OP_VFP_REG)
          {
            if (stores[s].bf_bits <= 32)
            {
              uint32_t excl = 1u << (uint32_t)stores[s].src;
              if ((stores[s].home.kind == MACH_OP_REG || stores[s].home.kind == MACH_OP_VFP_REG) &&
                  stores[s].home.needs_deref && stores[s].home.u.reg.r0 >= 0 && stores[s].home.u.reg.r0 < 16)
                excl |= 1u << (uint32_t)stores[s].home.u.reg.r0;
              ScratchRegAlloc cont = get_scratch_reg_with_save(excl);
              tcc_gen_mach_load_to_reg(cont.reg, &stores[s].home);
              asm_bfi_insert(cont.reg, cont.reg, stores[s].src, stores[s].bf_pos, stores[s].bf_size, stores[s].bf_bits);
              MachineOperand src_mop;
              memset(&src_mop, 0, sizeof(src_mop));
              src_mop.kind = MACH_OP_REG;
              src_mop.btype = stores[s].home.btype;
              src_mop.is_unsigned = stores[s].home.is_unsigned;
              src_mop.u.reg.r0 = cont.reg;
              src_mop.u.reg.r1 = -1;
              tcc_gen_machine_store_mop(stores[s].home, src_mop, TCCIR_OP_STORE);
              restore_scratch_reg(&cont);
            }
            else if (stores[s].bf_bits == 64)
            {
              uint32_t base_excl = 0;
              if ((stores[s].home.kind == MACH_OP_REG || stores[s].home.kind == MACH_OP_VFP_REG) &&
                  stores[s].home.needs_deref && stores[s].home.u.reg.r0 >= 0 && stores[s].home.u.reg.r0 < 16)
                base_excl = 1u << (uint32_t)stores[s].home.u.reg.r0;
              ScratchRegAlloc lo = get_scratch_reg_with_save((1u << (uint32_t)stores[s].src) | base_excl);
              ScratchRegAlloc hi = get_scratch_reg_with_save(
                  (1u << (uint32_t)stores[s].src) | (1u << (uint32_t)lo.reg) | base_excl);
              if (stores[s].home.kind == MACH_OP_REG && stores[s].home.needs_deref &&
                  stores[s].home.u.reg.r0 >= 0 && stores[s].home.u.reg.r0 < 16)
              {
                /* The container is behind a register: its halves are at
                 * [base, #0] and [base, #4].  mach_make_hi_half would read
                 * the (unset) r1 of a deref operand as the high register. */
                const uint32_t base = (uint32_t)stores[s].home.u.reg.r0;
                load_from_base(lo.reg, PREG_REG_NONE, IROP_BTYPE_INT32, 0, 0, 0, base);
                load_from_base(hi.reg, PREG_REG_NONE, IROP_BTYPE_INT32, 0, 4, 0, base);
                if (stores[s].src_hi >= 0)
                {
                  asm_bfi_insert_low_half(lo.reg, stores[s].src, stores[s].bf_pos);
                  asm_bfi_insert_high_half(hi.reg, stores[s].src_hi, stores[s].bf_pos, stores[s].bf_size);
                }
                else
                  asm_bfi_insert(lo.reg, hi.reg, stores[s].src, stores[s].bf_pos, stores[s].bf_size, 64);
                th_store32_imm_or_reg_ex(lo.reg, base, 0, 0, (1u << (uint32_t)lo.reg) | (1u << base));
                th_store32_imm_or_reg_ex(hi.reg, base, 4, 0, (1u << (uint32_t)hi.reg) | (1u << base));
              }
              else
              {
                MachineOperand lo_mop = mach_make_lo_half(&stores[s].home);
                MachineOperand hi_mop = mach_make_hi_half(&stores[s].home);
                tcc_gen_mach_load_to_reg(lo.reg, &lo_mop);
                tcc_gen_mach_load_to_reg(hi.reg, &hi_mop);
                if (stores[s].src_hi >= 0)
                {
                  asm_bfi_insert_low_half(lo.reg, stores[s].src, stores[s].bf_pos);
                  asm_bfi_insert_high_half(hi.reg, stores[s].src_hi, stores[s].bf_pos, stores[s].bf_size);
                }
                else
                  asm_bfi_insert(lo.reg, hi.reg, stores[s].src, stores[s].bf_pos, stores[s].bf_size, 64);
                MachineOperand lo_src;
                memset(&lo_src, 0, sizeof(lo_src));
                lo_src.kind = MACH_OP_REG;
                lo_src.btype = IROP_BTYPE_INT32;
                lo_src.u.reg.r0 = lo.reg;
                lo_src.u.reg.r1 = -1;
                MachineOperand hi_src = lo_src;
                hi_src.u.reg.r0 = hi.reg;
                tcc_gen_machine_store_mop(lo_mop, lo_src, TCCIR_OP_STORE);
                tcc_gen_machine_store_mop(hi_mop, hi_src, TCCIR_OP_STORE);
              }
              restore_scratch_reg(&hi);
              restore_scratch_reg(&lo);
            }
            else
              tcc_gen_mach_store_from_reg(stores[s].src, &stores[s].home);
          }
          else
            asm_store_reg_mop(stores[s].src, &stores[s].home);
          break;
        }

        stores[s].done = 1;
        remaining--;
        progress = 1;
      }

      if (progress)
        continue;

      /* Nothing is emittable: what is left permutes its registers among itself
       * (a store that writes no register is never blocked, and only a
       * register-home store can be).  Park the source of one of them on the
       * stack.  That store then reads no register, which unblocks whoever
       * wanted to write it, and the cycle unwinds; the parked value comes back
       * with a pop into its home as the last step of that cycle.  A cycle
       * unwinds completely before another is broken, so at most one value is
       * parked at a time and the push/pop pair stays properly nested.
       *
       * The pair goes through ot(), not raw halfwords as the register save
       * above does: the pop writes a register, and the register-content caches
       * the stores above filled must not go on believing it holds what they left
       * there. */
      int broke = 0;
      for (int s = 0; s < nb_stores && !broke; s++)
      {
        if (stores[s].done || stores[s].from_stack || stores[s].kind != ST_MOVE)
          continue;
        /* PUSH {src, lr}: lr rides along to keep the transfer two registers
         * wide, as in the prolog; it comes back with the value it was pushed
         * with. */
        ot_check(th_push((1u << (uint32_t)stores[s].src) | (1u << R_LR)));
        stores[s].src = -1;
        stores[s].from_stack = 1;
        broke = 1;
      }
      if (!broke)
        tcc_ice("cannot sequence inline asm output stores");
    }
    scratch_global_exclude &= ~store_regs;

    /* generate reg restore code: GPRs first (the VFP save sits above the
     * GPR save area), then the VFP registers, in reverse prolog order. */
    if (saved_regset)
    {
      gen_le16(0xe8bd);       /* LDMIA SP!, first halfword */
      gen_le16(saved_regset); /* register list second halfword */
    }
    if (vfp_saved)
      asm_emit_vfp_save(vfp_saved, 1);
    asm_save_sp_bias = 0;
  }
}

/* return the constraint priority (we allocate first the lowest
   numbered constraints) */
static inline int constraint_priority(const char *str)
{
  int priority, c, pr;

  /* we take the lowest priority */
  priority = 0;
  for (;;)
  {
    c = *str;
    if (c == '\0')
      break;
    str++;
    switch (c)
    {
    case ',':
      continue;
    case '*':
      /* GCC register-preference hint: ignore the next letter for costing. */
      if (*str)
        str++;
      continue;
    case '#':
      /* GCC reload-preference hint: ignore the rest of this alternative. */
      while (*str && *str != ',')
        str++;
      continue;
    case 'l': // in ARM mode, that's  an alias for 'r' [ARM].
    case 'r': // register [general]
    case 'p': // valid memory address for load,store [general]
    case 't': // single-precision VFP register [ARM]
    case 'w': // double-precision VFP register [ARM]
      pr = 3;
      break;
    case 'M': // integer constant for shifts [ARM]
    case 'I': // integer valid for data processing instruction immediate
    case 'J': // integer in range -4095...4095
    case 'K': // integer valid for data processing instruction immediate when
              // inverted (one's complement) [ARM Thumb-2]
    case 'L': // integer valid for data processing instruction immediate when
              // inverted (two's complement) [ARM Thumb-2]
    case 'n': // immediate integer operand with a known numeric value

    case 'i': // immediate integer operand, including symbolic constants
    case 's': // immediate integer operand whose value is not an explicit integer
              // [general]
    case 'Q': // memory reference with a single base register [ARM]
    case 'o': // offsettable memory [general]
    case 'V': // non-offsettable memory [general]
    case 'm': // memory operand [general]
    case 'g': // general-purpose-register, memory, immediate integer [general]
    case 'X': // any operand whatsoever [general]
      pr = 4;
      break;
    default:
      tcc_error("unknown constraint '%c'", c);
    }
    if (pr > priority)
      priority = pr;
  }
  return priority;
}

static const char *skip_constraint_modifiers(const char *p)
{
  /* Constraint modifier:
      =   Operand is written to by this instruction
      +   Operand is both read and written to by this instruction
      %   Instruction is commutative for this operand and the following operand.

     Per-alternative constraint modifier:
      &   Operand is clobbered before the instruction is done using the input
     operands
  */
  while (*p == '=' || *p == '&' || *p == '+' || *p == '%')
    p++;
  return p;
}

/* What asm_compute_constraints would say that needs no register: said at
   the asm statement (the parse drops it and goes on, as gcc), not when its
   function is generated. */
ST_FUNC void asm_check_constraints(ASMOperand *operands, int nb_operands, int nb_outputs)
{
  uint32_t referenced[MAX_ASM_OPERANDS] = {0};
  for (int i = 0; i < nb_operands; i++)
  {
    const char *str = operands[i].constraint, *p;
    for (p = str; *p; p++)
      if ((*p == '+' || *p == '&') && i >= nb_outputs)
        tcc_error("'%c' modifier can only be applied to outputs", *p);
    str = skip_constraint_modifiers(str);
    int alt_idx = 0;
    for (p = str; *p; alt_idx++)
    {
      const char *end = strchr(p, ',');
      char abuf[64];
      size_t alen = end ? (size_t)(end - p) : strlen(p);
      if (alen >= sizeof(abuf))
        alen = sizeof(abuf) - 1;
      memcpy(abuf, p, alen);
      abuf[alen] = '\0';
      const char *ap = skip_constraint_modifiers(abuf);
      if (isnum(*ap) || *ap == '[')
      {
        int k = find_constraint(operands, nb_operands, ap, NULL);
        if ((unsigned)k >= (unsigned)i || i < nb_outputs)
          tcc_error("invalid reference in constraint %d ('%s')", i, ap);
        if (alt_idx < 32)
        {
          if (referenced[k] & (1u << alt_idx))
            tcc_error("cannot reference twice the same operand");
          referenced[k] |= 1u << alt_idx;
        }
      }
      else if (!operands[i].regvar)
      {
        /* gcc's register-preference hints: '*' ignores the next letter, '#'
           the rest of the alternative */
        char buf[64];
        int n = 0;
        for (const char *q = ap; *q && n < (int)sizeof buf - 1; q++)
        {
          if (*q == '*' && q[1])
            q++;
          else if (*q == '#')
            while (q[1] && q[1] != ',')
              q++;
          else
            buf[n++] = *q;
        }
        buf[n] = 0;
        constraint_priority(buf);
      }
      if (!end)
        break;
      p = end + 1;
    }
  }
}

#define REG_OUT_MASK 0x01
#define REG_IN_MASK 0x02

#define is_reg_allocated(reg) (regs_allocated[reg] & reg_mask)

ST_FUNC void asm_compute_constraints(ASMOperand *operands, int nb_operands, int nb_outputs, const uint8_t *clobber_regs,
                                     const uint8_t *reserved_regs, int *pout_reg)
{
  /* overall format: modifier, then ,-seperated list of alternatives; all
   * operands for a single instruction must have the same number of alternatives
   */
  /* TODO: Simple constraints
      whitespace  ignored
      o  memory operand that is offsetable
      V  memory but not offsetable
      <  memory operand with autodecrement addressing is allowed.  Restrictions
     apply. >  memory operand with autoincrement addressing is allowed.
     Restrictions apply. n  immediate integer operand with a known numeric value
      E  immediate floating operand (const_double) is allowed, but only if
     target=host F  immediate floating operand (const_double or const_vector) is
     allowed s  immediate integer operand whose value is not an explicit integer
      X  any operand whatsoever
      0...9 (postfix); (can also be more than 1 digit number);  an operand that
     matches the specified operand number is allowed
  */

  /* TODO: ARM constraints:
      k the stack pointer register
      G the floating-point constant 0.0
      Q memory reference where the exact address is in a single register ("m" is
preferable for asm statements) R an item in the constant pool S symbol in the
text segment of the current file [       Uv memory reference suitable for VFP
load/store insns (reg+constant offset)] [       Uy memory reference suitable for
iWMMXt load/store instructions] Uq memory reference suitable for the ARMv4 ldrsb
instruction
  */
  ASMOperand *op;
  int sorted_op[MAX_ASM_OPERANDS];
  int i, j, k, p1, p2, tmp, reg, c, reg_mask;
  const char *str;
  uint8_t regs_allocated[NB_ASM_REGS];

  /* init fields */
  for (i = 0; i < nb_operands; i++)
  {
    op = &operands[i];
    op->input_index = -1;
    op->ref_index = -1;
    op->reg = -1;
    op->is_memory = 0;
    op->is_rw = 0;
    op->reg_pair = 0;
    op->is_llong = 0;
    op->vfp_reg = -1;
    op->vfp_double = 0;
  }
  /* compute constraint priority and evaluate references to output
     constraints if input constraints */
  for (i = 0; i < nb_operands; i++)
  {
    op = &operands[i];
    str = op->constraint;
    str = skip_constraint_modifiers(str);
    if (isnum(*str) || *str == '[')
    {
      /* this is a reference to another constraint */
      k = find_constraint(operands, nb_operands, str, NULL);
      if ((unsigned)k >= i || i < nb_outputs)
        tcc_error("invalid reference in constraint %d ('%s')", i, str);
      op->ref_index = k;
      if (operands[k].input_index >= 0)
        tcc_error("cannot reference twice the same operand");
      operands[k].input_index = i;
      op->priority = 5;
    }
    else if (op->regvar)
    {
      op->priority = 1;
      op->reg = op->regvar - 1;
    }
    else
    {
      const char *end = strchr(str, ',');
      if (end)
      {
        char abuf[64];
        size_t alen = (size_t)(end - str);
        if (alen >= sizeof(abuf))
          alen = sizeof(abuf) - 1;
        memcpy(abuf, str, alen);
        abuf[alen] = '\0';
        op->priority = constraint_priority(abuf);
      }
      else
      {
        op->priority = constraint_priority(str);
      }
    }
  }

  /* sort operands according to their priority */
  for (i = 0; i < nb_operands; i++)
    sorted_op[i] = i;
  for (i = 0; i < nb_operands - 1; i++)
  {
    for (j = i + 1; j < nb_operands; j++)
    {
      p1 = operands[sorted_op[i]].priority;
      p2 = operands[sorted_op[j]].priority;
      if (p2 < p1)
      {
        tmp = sorted_op[i];
        sorted_op[i] = sorted_op[j];
        sorted_op[j] = tmp;
      }
    }
  }

  for (i = 0; i < NB_ASM_REGS; i++)
  {
    if (clobber_regs[i])
      regs_allocated[i] = REG_IN_MASK | REG_OUT_MASK;
    else
      regs_allocated[i] = 0;
  }
  /* Also mark registers reserved by the IR register allocator (live variables).
   * These are NOT clobbered (no save/restore in asm_gen_code), but should not be
   * picked by the constraint solver for "r" operand allocation. */
  if (reserved_regs)
  {
    for (i = 0; i < NB_ASM_REGS; i++)
    {
      if (reserved_regs[i])
        regs_allocated[i] |= REG_IN_MASK | REG_OUT_MASK;
    }
  }
  /* sp cannot be used */
  regs_allocated[13] = REG_IN_MASK | REG_OUT_MASK;
  /* fp cannot be used yet */
  regs_allocated[11] = REG_IN_MASK | REG_OUT_MASK;
  /* r7 is the frame pointer in a function that uses one (alloca, varargs,
   * soft-float ops, static chain): an operand allocated to it would be
   * loaded over the frame base, and this asm's output stores and
   * frame-relative memory operands address through [r7, #off] before the
   * prologue's save of r7 is restored (docs/bugs/
   * asm-r-operand-allocated-to-frame-pointer-r7.md).  need_frame_pointer
   * is final here: the codegen pre-scan and the prologue run before inline
   * asm is lowered, as they do for the "m" operand substitution above. */
  if (tcc_state->need_frame_pointer)
    regs_allocated[R_FP] = REG_IN_MASK | REG_OUT_MASK;

  /* allocate registers and generate corresponding asm moves */
  for (i = 0; i < nb_operands; i++)
  {
    j = sorted_op[i];
    op = &operands[j];
    str = op->constraint;
    /* no need to allocate references */
    if (op->ref_index >= 0)
      continue;
    /* select if register is used for output, input or both */
    if (op->input_index >= 0)
    {
      reg_mask = REG_IN_MASK | REG_OUT_MASK;
    }
    else if (j < nb_outputs)
    {
      reg_mask = REG_OUT_MASK;
    }
    else
    {
      reg_mask = REG_IN_MASK;
    }
    if (op->reg >= 0)
    {
      if (is_reg_allocated(op->reg))
        tcc_error("asm regvar requests register that's taken already");
      reg = op->reg;
    }
  try_next:
    c = *str++;
    switch (c)
    {
    case ',':
      goto try_next;
    case '*':
      goto try_next;
    case '#':
      while (*str && *str != ',')
        str++;
      goto try_next;
    case '=': // Operand is written-to
      goto try_next;
    case '+': // Operand is both READ and written-to
      op->is_rw = 1;
      /* FALL THRU */
    case '&': // Operand is clobbered before the instruction is done using the
              // input operands
      if (j >= nb_outputs)
        tcc_error("'%c' modifier can only be applied to outputs", c);
      reg_mask = REG_IN_MASK | REG_OUT_MASK;
      goto try_next;
    case 'l': // In non-thumb mode, alias for 'r'--otherwise r0-r7 [ARM]
    case 'r': // general-purpose register
    case 'p': // loadable/storable address
      /* any general register */
      if ((reg = op->reg) >= 0)
      {
        /* A register variable's register is already chosen.  A 64-bit output
         * sharing it with a 64-bit constant input still needs the neighbour
         * of that register: the user's register cannot move, so without a
         * free neighbour the constraint is not satisfiable -- taking the
         * single register would load only the low word and leave the high
         * half as the neighbour's value. */
        if (operand_needs_reg_pair(operands, j) || operand_needs_bf_pair(operands, j))
        {
          if (reg + 1 <= 8 && !is_reg_allocated(reg + 1))
            goto reg_found_pair;
          goto try_next;
        }
        goto reg_found;
      }
      else if (operand_needs_reg_pair(operands, j) || operand_needs_bf_pair(operands, j))
      {
        /* A 64-bit constant operand holds its value in (reg, reg+1) and the
         * 64-bit output stores that pair back: take a pair whose second
         * register is free too.  With no pair free the constraint cannot be
         * satisfied -- a single register would leave the high half as the
         * neighbour's value, the exact miscompile this reserves against. */
        for (reg = 0; reg + 1 <= 8; reg++)
        {
          if (!is_reg_allocated(reg) && !is_reg_allocated(reg + 1))
            goto reg_found_pair;
        }
        goto try_next;
      }
      else if (operand_prefers_reg_pair(operands, j))
      {
        /* A 64-bit constant input: take a pair when one is free, that is
         * what the operand names.  With none free a single register still
         * satisfies it -- nothing reads this operand's high half. */
        for (reg = 0; reg + 1 <= 8; reg++)
        {
          if (!is_reg_allocated(reg) && !is_reg_allocated(reg + 1))
            goto reg_found_pair;
        }
        for (reg = 0; reg <= 8; reg++)
        {
          if (!is_reg_allocated(reg))
            goto reg_found;
        }
        goto try_next;
      }
      else
        for (reg = 0; reg <= 8; reg++)
        {
          if (!is_reg_allocated(reg))
            goto reg_found;
        }
      /* r0-r8 are all taken or reserved -- the frame pointer r7 in a
       * frame-pointer function, the registers of live values, clobbers,
       * earlier operands: r12 is the last general register left.  It is as
       * safe an operand register as any other here: the load and store
       * sequences exclude every operand register from the scratch allocator
       * for their whole duration (load_regs / store_regs), and r12 is
       * caller-saved, so the prologue's STMDB does not save it, as for
       * r0-r3.  No 64-bit pair reaches it: its neighbour would be sp. */
      if (!is_reg_allocated(R_IP))
      {
        reg = R_IP;
        goto reg_found;
      }
      goto try_next;
    reg_found_pair:
      /* the pair (reg, reg+1) is this operand's: the prolog loads both words */
      op->reg_pair = 1;
    reg_found:
      /* now we can reload in the register */
      op->is_llong = 0;
      op->reg = reg;
      regs_allocated[reg] |= reg_mask;
      if (op->reg_pair)
        regs_allocated[reg + 1] |= reg_mask;
      break;
    case 't': // single-precision VFP register [ARM]
      if ((op->vt->type.t & VT_BTYPE) != VT_FLOAT)
        tcc_error("asm constraint %d ('%s') requires a float operand", j, op->constraint);
      if (tcc_target_fp_reg_count() == 0 || (tcc_state && TCC_FP_ABI_SOFT(tcc_state)))
        tcc_error("asm constraint %d ('%s'): 't' needs a target with a VFP unit (-mfpu=...)", j, op->constraint);
      if ((reg = op->reg) < 0)
      {
        for (reg = 0; reg <= 8; reg++)
        {
          if (!is_reg_allocated(reg))
            break;
        }
        if (reg > 8)
          goto try_next;
      }
      for (k = 0; k < 32; k++)
      {
        /* Keep s14/s15 free: VFP_SCRATCH0/1 in hard-float emitters. */
        if (k == 14 || k == 15 || is_reg_allocated(16 + k))
          continue;
        regs_allocated[16 + k] |= reg_mask;
        op->vfp_reg = k;
        op->vfp_double = 0;
        break;
      }
      if (op->vfp_reg < 0)
        goto try_next;
      op->reg = reg;
      regs_allocated[reg] |= reg_mask;
      break;
    case 'w': // double-precision VFP register [ARM]
    {
      const int bt = op->vt->type.t & VT_BTYPE;
      if (bt != VT_DOUBLE && bt != VT_LDOUBLE)
        tcc_error("asm constraint %d ('%s') requires a double operand", j, op->constraint);
      if (tcc_target_fp_reg_count() == 0 || (tcc_state && TCC_FP_ABI_SOFT(tcc_state)))
        tcc_error("asm constraint %d ('%s'): 'w' needs a target with a VFP unit (-mfpu=...)", j, op->constraint);
      if ((reg = op->reg) >= 0)
      {
        if (reg + 1 > 8 || is_reg_allocated(reg + 1))
          goto try_next;
      }
      else
      {
        for (reg = 0; reg + 1 <= 8; reg++)
        {
          if (!is_reg_allocated(reg) && !is_reg_allocated(reg + 1))
            break;
        }
        if (reg + 1 > 8)
          goto try_next;
      }
      /* Double registers d0..d15 overlay VFP singles s(2*k), s(2*k+1); d7 is s14/s15 scratch. */
      for (k = 0; k < 16; k++)
      {
        if (k == 7 || is_reg_allocated(16 + 2 * k) || is_reg_allocated(16 + 2 * k + 1))
          continue;
        regs_allocated[16 + 2 * k] |= reg_mask;
        regs_allocated[16 + 2 * k + 1] |= reg_mask;
        op->vfp_reg = k;
        op->vfp_double = 1;
        break;
      }
      if (op->vfp_reg < 0)
        goto try_next;
      op->reg_pair = 1;
      op->reg = reg;
      regs_allocated[reg] |= reg_mask;
      regs_allocated[reg + 1] |= reg_mask;
      break;
    }
    case 'I': // integer that is valid as an data processing instruction
              // immediate (0...255, rotated by a multiple of two)
    case 'J': // integer in the range -4095 to 4095 [ARM]
    case 'K': // integer that satisfies constraint I when inverted (one's
              // complement)
    case 'L': // integer that satisfies constraint I when inverted (two's
              // complement)
    case 'n': // immediate integer operand with a known numeric value
    case 'i': // immediate integer operand, including symbolic constants
    case 's': // immediate integer operand whose value is not an explicit integer
      if (!((op->vt->r & (VT_VALMASK | VT_LVAL)) == VT_CONST))
        goto try_next;
      if ((c == 'I' || c == 'J' || c == 'K' || c == 'L') && !(op->vt->r & VT_SYM))
      {
        int32_t imm = (int32_t)op->vt->c.i;
        int ok = 1;
        if (c == 'I')
          ok = (imm == 0 || th_pack_const((uint32_t)imm) != 0);
        else if (c == 'J')
          ok = (imm >= -4095 && imm <= 4095);
        else if (c == 'K')
          ok = (imm == -1 || th_pack_const(~(uint32_t)imm) != 0);
        else if (c == 'L')
          ok = (imm == 0 || th_pack_const((uint32_t)(-imm)) != 0);
        if (!ok)
          goto try_next;
      }
      break;
    case 'M': // integer in the range 0 to 32
      if (!((op->vt->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST))
        goto try_next;
      break;
    case 'Q': // simple memory operand [ARM]
    case 'o':
    case 'V':
    case 'm': // memory operand
    case 'g':
    case 'X':
      /* nothing special to do because the operand is already in
         memory, except if the pointer itself is stored in a
         memory variable (VT_LLOCAL case) */
      /* XXX: fix constant case */
      /* if it is a reference to a memory zone, it must lie
         in a register, so we reserve the register in the
         input registers and a load will be generated
         later */
      if (j < nb_outputs || c == 'm' || c == 'Q' || c == 'o' || c == 'V')
      {
        /* `[rN]` where the asm clobbers rN: the body would overwrite the
           address before using it.  The address goes to a free register,
           loaded with the inputs, like a pointer held in memory below. */
        const int base = op->vt->r & VT_VALMASK;
        if ((op->vt->r & VT_LVAL) && base < NB_ASM_REGS && clobber_regs[base])
        {
          for (reg = 0; reg <= 8; reg++)
          {
            if (!(regs_allocated[reg] & REG_IN_MASK))
              goto reg_found1;
          }
          tcc_error("asm memory operand %d: no register for its address outside the clobbers", j);
        }
        const int is_symbol_memory = (op->vt->r & VT_VALMASK) == VT_CONST && (op->vt->r & VT_LVAL) &&
                                     (op->vt->r & VT_SYM);
        if ((op->vt->r & VT_VALMASK) == VT_LLOCAL || (c == 'm' && is_symbol_memory))
        {
          /* A spilled pointer or a direct global symbol needs its address in
           * a register.  The symbol form otherwise prints as a PC-relative
           * literal of the object itself, which cannot reach a distant global. */
          for (reg = 0; reg <= 8; reg++)
          {
            if (!(regs_allocated[reg] & REG_IN_MASK))
              goto reg_found1;
          }
          goto try_next;
        reg_found1:
          /* now we can reload in the register */
          regs_allocated[reg] |= REG_IN_MASK;
          op->reg = reg;
          op->is_memory = 1;
        }
      }
      break;
    default:
      if (operand_needs_reg_pair(operands, j) || operand_needs_bf_pair(operands, j))
        tcc_error("asm constraint %d ('%s'): no register pair free for its 64-bit operand", j, op->constraint);
      tcc_error("asm constraint %d ('%s') could not be satisfied", j, op->constraint);
      break;
    }
    /* if a reference is present for that operand, we assign it too */
    if (op->input_index >= 0)
    {
      operands[op->input_index].reg = op->reg;
      operands[op->input_index].is_llong = op->is_llong;
      operands[op->input_index].reg_pair = op->reg_pair;
      operands[op->input_index].vfp_reg = op->vfp_reg;
      operands[op->input_index].vfp_double = op->vfp_double;
    }
  }

  /* compute out_reg. It is used to store outputs registers to memory
     locations references by pointers (VT_LLOCAL case) */
  *pout_reg = -1;
  for (i = 0; i < nb_operands; i++)
  {
    op = &operands[i];
    if (op->reg >= 0 && (op->vt->r & VT_VALMASK) == VT_LLOCAL && !op->is_memory)
    {
      for (reg = 0; reg <= 8; reg++)
      {
        if (!(regs_allocated[reg] & REG_OUT_MASK))
          goto reg_found2;
      }
      tcc_error("could not find free output register for reloading");
    reg_found2:
      *pout_reg = reg;
      break;
    }
  }

  /* print sorted constraints */
#ifdef ASM_DEBUG
  for (i = 0; i < nb_operands; i++)
  {
    j = sorted_op[i];
    op = &operands[j];
    printf("%%%d [%s]: \"%s\" r=0x%04x reg=%d\n", j, op->id ? get_tok_str(op->id, NULL) : "", op->constraint, op->vt->r,
           op->reg);
  }
  if (*pout_reg >= 0)
    printf("out_reg=%d\n", *pout_reg);
#endif
}

/* Case-insensitive string equality (YasOS's libc has no strcasecmp). */
static int mc_ieq(const char *a, const char *b)
{
  for (; *a && tolower((unsigned char)*a) == tolower((unsigned char)*b); a++, b++)
    ;
  return !*a && !*b;
}

/* An inline asm statement that is nothing but system instructions -- the
 * interrupt masking and event hints a kernel wraps in tiny accessors, Zig's
 * `asm volatile ("mrs %[ret], PRIMASK\n cpsid i" : [ret] "=r" (-> u32) ::
 * "memory")` (Zig has no intrinsics for them) -- as the name of a call,
 * __tcc_mc_<insn>_<insn>..., that the backend emits as those instructions
 * (thumb_machine_insn_call).  An INLINE_ASM statement keeps every helper
 * holding one out of line, and inlined it turns whole passes off in the
 * caller and reserves its frame pointer; a call is what every pass already
 * understands -- one that may read and write any memory, as the asm may.
 * At most one "=r" output, written by an mrs, comes back in R0; at most one
 * "r" input, read by an msr, goes in R0; never both.  No register clobbers.
 * Writes NAME (SIZE bytes) and returns 1, or returns 0 to keep the asm. */
ST_FUNC int asm_machine_call_name(const char *str, ASMOperand *operands, int nb_operands, int nb_outputs,
                                  const uint8_t *clobber_regs, char *name, int size)
{
  static const struct
  {
    const char *reg;
    int sysm;
  } sysregs[] = {{"primask", 0x10}, {"basepri", 0x11}, {"basepri_max", 0x12}, {"faultmask", 0x13}, {"control", 0x14}};
  static const char *const plain[] = {"wfe", "wfi", "sev", "nop", "yield"};
  static const char *const barriers[] = {"isb", "dsb", "dmb"};
  const int nb_inputs = nb_operands - nb_outputs;
  int reads = 0, writes = 0, insns = 0;

  if (nb_outputs > 1 || nb_inputs > 1 || (nb_outputs && nb_inputs))
    return 0;
  for (int r = 0; r < NB_ASM_REGS; r++)
    if (clobber_regs[r])
      return 0;
  for (int i = 0; i < nb_operands; i++)
  {
    /* No value yet when inline_body_asm_is_machine asks of a token stream. */
    const int bt = operands[i].vt ? operands[i].vt->type.t & VT_BTYPE : VT_INT;
    if (strcmp(operands[i].constraint, i < nb_outputs ? "=r" : "r") || operands[i].regvar ||
        !(bt == VT_INT || bt == VT_PTR || bt == VT_SHORT || bt == VT_BYTE || bt == VT_BOOL))
      return 0;
  }
  int len = snprintf(name, size, "__tcc_mc");
  for (const char *p = str; *p;)
  {
    /* One instruction: up to a newline or ';', its words split at blanks and
     * commas.  Operand names keep their case. */
    char line[64], *word[4];
    int n = 0, nw = 0;
    for (; *p && *p != '\n' && *p != ';'; p++)
      if (n < (int)sizeof(line) - 1)
        line[n++] = *p;
      else
        return 0;
    if (*p)
      p++;
    line[n] = 0;
    for (char *s = line; *s;)
    {
      while (*s == ' ' || *s == '\t' || *s == ',')
        *s++ = 0;
      if (!*s)
        break;
      if (nw == 4)
        return 0;
      word[nw++] = s;
      while (*s && *s != ' ' && *s != '\t' && *s != ',')
        s++;
    }
    if (!nw)
      continue;
    char code[16] = "";
    for (int i = 0; i < (int)(sizeof(plain) / sizeof(plain[0])); i++)
      if (nw == 1 && mc_ieq(word[0], plain[i]))
        snprintf(code, sizeof(code), "%s", plain[i]);
    for (int i = 0; i < (int)(sizeof(barriers) / sizeof(barriers[0])); i++)
      if (mc_ieq(word[0], barriers[i]) && (nw == 1 || (nw == 2 && mc_ieq(word[1], "sy"))))
        snprintf(code, sizeof(code), "%s", barriers[i]);
    if (nw == 2 && (mc_ieq(word[0], "cpsid") || mc_ieq(word[0], "cpsie")) &&
        (mc_ieq(word[1], "i") || mc_ieq(word[1], "f") || mc_ieq(word[1], "if")))
      snprintf(code, sizeof(code), "cpsi%c%s", tolower((unsigned char)word[0][4]), word[1][1] ? "if" : (tolower((unsigned char)word[1][0]) == 'i' ? "i" : "f"));
    if (nw == 3 && (mc_ieq(word[0], "mrs") || mc_ieq(word[0], "msr")))
    {
      const int mrs = mc_ieq(word[0], "mrs");
      const char *opnd = word[mrs ? 1 : 2], *reg = word[mrs ? 2 : 1], *end;
      int sysm = -1;
      for (int i = 0; i < (int)(sizeof(sysregs) / sizeof(sysregs[0])); i++)
        if (mc_ieq(reg, sysregs[i].reg))
          sysm = sysregs[i].sysm;
      if (sysm < 0 || opnd[0] != '%' || find_constraint(operands, nb_operands, opnd + 1, &end) != (mrs ? 0 : nb_outputs) ||
          *end || (mrs ? !nb_outputs : !nb_inputs))
        return 0;
      if (mrs)
        writes++;
      else
        reads++;
      snprintf(code, sizeof(code), "%s%02x", mrs ? "mrs" : "msr", sysm);
    }
    if (!code[0])
      return 0;
    len += snprintf(name + len, len < size ? size - len : 0, "_%s", code);
    if (len >= size)
      return 0;
    insns++;
  }
  return insns && writes == nb_outputs && reads == nb_inputs;
}

ST_FUNC void asm_clobber(uint8_t *clobber_regs, const char *str)
{
  int reg;
  TokenSym *ts;

  if (!strcmp(str, "memory") || !strcmp(str, "cc") || !strcmp(str, "flags"))
    return;
  ts = tok_alloc(str, strlen(str));
  /* Track VFP registers in slots 16..47 (s0..s31) so they never alias GPRs
   * 0..15 or overflow the 16-entry GPR prefix of clobber_regs. */
  if (ts->tok >= TOK_ASM_s0 && ts->tok <= TOK_ASM_s31)
  {
    clobber_regs[16 + (ts->tok - TOK_ASM_s0)] = 1;
    return;
  }
  if (ts->tok >= TOK_ASM_d0 && ts->tok <= TOK_ASM_d15)
  {
    int d = ts->tok - TOK_ASM_d0;
    clobber_regs[16 + 2 * d] = 1;
    clobber_regs[16 + 2 * d + 1] = 1;
    return;
  }
  reg = asm_parse_regvar(ts->tok);
  if (reg < 0 || reg >= 16)
  {
    tcc_error("invalid clobber register '%s'", str);
  }
  clobber_regs[reg] = 1;
}

/* Handle the `.fpu <name>` assembler directive.  Like GNU as, this enables
   the FP-unit instruction encodings (vpush/vldr/…) for the remainder of the
   translation unit, independent of the -mfpu used to build the object.  This
   lets FPU-agnostic assembly (e.g. a context-switch routine that saves the FP
   register file only when CONTROL.FPCA is set) still assemble the FP opcodes.
   The features are OR'd into the live target set so the core profile from
   -march/-mcpu is preserved.  Errors on an unknown FPU name. */
ST_FUNC void tcc_asm_set_fpu(const char *name)
{
  thop_feat fpu = thumb_resolve_fpu(name);
  arm_target_dependent.feat = thop_feat_or(arm_target_dependent.feat, fpu);
}

static int asm_parse_vfp_regvar(int t, int double_precision)
{
  if (double_precision)
  {
    if (t >= TOK_ASM_d0 && t <= TOK_ASM_d15)
      return t - TOK_ASM_d0;
  }
  else
  {
    if (t >= TOK_ASM_s0 && t <= TOK_ASM_s31)
      return t - TOK_ASM_s0;
  }
  return -1;
}

/* If T refers to a register then return the register number and type.
   Otherwise return -1.  */
ST_FUNC int asm_parse_regvar(int t)
{
  if (t >= TOK_ASM_r0 && t <= TOK_ASM_pc)
  { /* register name */
    switch (t)
    {
    case TOK_ASM_fp:
      return TOK_ASM_r11 - TOK_ASM_r0;
    case TOK_ASM_ip:
      return TOK_ASM_r12 - TOK_ASM_r0;
    case TOK_ASM_sp:
      return TOK_ASM_r13 - TOK_ASM_r0;
    case TOK_ASM_lr:
      return TOK_ASM_r14 - TOK_ASM_r0;
    case TOK_ASM_pc:
      return TOK_ASM_r15 - TOK_ASM_r0;
    default:
      return t - TOK_ASM_r0;
    }
  }
  else if (t >= TOK_ASM_s0 && t <= TOK_ASM_s31)
  {
    return t - TOK_ASM_s0;
  }
  else if (t >= TOK_ASM_d0 && t <= TOK_ASM_d15)
  {
    return t - TOK_ASM_d0;
  }
  return -1;
}

/* The mnemonic being assembled: asm_opcode() sets it before that instruction's
 * operands are parsed.  An operand modifier selects an encoding, not only a
 * value -- `#:lower16:` / `#:upper16:` on a symbol can only be carried by the
 * MOVW and MOVT encodings -- so parse_operand() needs to know whether the
 * instruction it is reading an operand for is one of them. */
static int asm_instr_token;

/* Symbolic immediate deferral state (docs/bugs/asm-symbolic-immediate-dropped-operand.md). */
enum
{
  ASM_FIXUP_DATA,
  ASM_FIXUP_MEM,
  ASM_FIXUP_SVC,
};

typedef struct AsmImmFixup
{
  struct AsmImmFixup *next;
  int sym_tok;
  int64_t addend;
  Section *sec;
  int offset;
  int kind;
  int token;
  thumb_shift shift;
  Operand ops[3];
  uint32_t rt, rt2, rn;
  unsigned char op2_minus, closed_bracket, excalm;
} AsmImmFixup;

static AsmImmFixup *asm_imm_fixups;
static int asm_sym_imm_ok;
static thumb_enforce_encoding asm_imm_fixup_enc;

/* Parse a text containing operand and store the result in OP */
static bool parse_operand(TCCState *s1, Operand *op)
{
  ExprValue e;
  int reg;
  uint64_t regset = 0;
  int reg_start = -1;

  op->type = 0;
  op->sym_half = 0;

  if (tok == TOK_ASM_rrx || tok == TOK_ASM_asl || tok == TOK_ASM_lsl || tok == TOK_ASM_asr || tok == TOK_ASM_lsr ||
      tok == TOK_ASM_ror)
  {
    return false;
  }

  if (tok == '{')
  { // regset literal
    int regset_type = 0;
    next(); // skip '{'
    while (tok != '}' && tok != TOK_EOF)
    {
      int new_regset = 0;

      if (tok >= TOK_ASM_s0 && tok <= TOK_ASM_s31)
      {
        new_regset = OP_VREGSETS32;
      }
      else if (tok >= TOK_ASM_d0 && tok <= TOK_ASM_d15)
      {
        new_regset = OP_VREGSETD32;
      }
      else
      {
        new_regset = OP_REGSET32;
      }

      reg = asm_parse_regvar(tok);
      if (reg == -1)
      {
        expect("register");
      }
      else
        next(); // skip register name

      if (regset_type == 0)
      {
        regset_type = new_regset;
      }
      else if (regset_type != new_regset)
      {
        tcc_error("mixed register types in register set");
      }

      if ((1 << reg) < regset)
        tcc_warning("registers will be processed in ascending order by "
                    "hardware--but are not specified in ascending order here");

      if (reg_start != -1)
      {
        for (int r = reg_start; r <= reg; r++)
        {
          regset |= 1 << r;
        }
        reg_start = -1;
      }
      else
      {
        regset |= 1 << reg;
      }

      if (tok == '-')
      {
        reg_start = reg;
        next();
      }
      if (tok == ',')
        next(); // skip ','
    }
    skip('}');
    if (regset == 0)
    {
      // ARM instructions don't support empty regset.
      tcc_error("empty register list is not supported");
    }
    else
    {
      op->type = regset_type;
      op->regset = regset;
    }
    return true;
  }
  else if (tok >= TOK_ASM_p0 && tok <= TOK_ASM_p15)
  {
    op->type = OP_COPROC;
    op->reg = (uint8_t)(tok - TOK_ASM_p0);
    next(); // skip coprocessor number
    return true;
  }
  else if (tok >= TOK_ASM_c0 && tok <= TOK_ASM_c15)
  {
    op->type = OP_CREG;
    op->reg = (uint8_t)(tok - TOK_ASM_c0);
    next(); // skip coprocessor register
    return true;
  }
  else if (tok >= TOK_ASM_cr0 && tok <= TOK_ASM_cr15)
  {
    op->type = OP_CREG;
    op->reg = (uint8_t)(tok - TOK_ASM_cr0);
    next(); // skip coprocessor register
    return true;
  }
  else if (tok == TOK_ASM_apsr_nzcv)
  {
    /* MRC/MRC2 with Rt == PC writes the condition flags rather than a
       general register; GNU as spells that destination `apsr_nzcv`. */
    op->type = OP_REG32;
    op->reg = R_PC;
    next();
    return true;
  }
  else if ((reg = asm_parse_vfp_regvar(tok, 0)) != -1)
  {
    next(); // skip register name
    op->type = OP_VREG32;
    op->reg = (uint8_t)reg;
    return true;
  }
  else if ((reg = asm_parse_vfp_regvar(tok, 1)) != -1)
  {
    next(); // skip register name
    op->type = OP_VREG64;
    op->reg = (uint8_t)reg;
    return true;
  }
  else if ((reg = asm_parse_regvar(tok)) != -1)
  {
    next(); // skip register name
    op->type = OP_REG32;
    op->reg = (uint8_t)reg;
    return true;
  }
  else if (tok == '#' || tok == '$')
  {
    /* constant value */
    next(); // skip '#' or '$'
  }

  /* GNU as's ARM operand modifiers `#:lower16:` and `#:upper16:`: the half of a
   * 32-bit value, the two halves a movw/movt pair is built from.  A constant is
   * folded to the half it asks for here, so any instruction taking an immediate
   * can use it.  The half of a symbol is only known at link time: the operand is
   * returned as OP_IM32SYM for the MOVW / MOVT encoding that carries it as a REL
   * addend (thumb_generate_opcode_for_data_processing, thumb_movt_opcode), the
   * half it asked for kept in sym_half so those encoders pick the matching
   * relocation, and what this instruction contributes to that is the constant
   * part of the expression -- the offset from the symbol, which the linker adds
   * to the symbol before taking the half (arm-link.c, R_ARM_THM_MOVW_ABS_NC /
   * _MOVT_ABS). */
  int half = -1; /* 0 = :lower16:, 1 = :upper16:, -1 = none */
  if (tok == ':')
  {
    const char *name;
    next(); // skip ':'
    name = tok >= TOK_IDENT && !TOK_HAS_VALUE(tok) ? get_tok_str(tok, NULL) : NULL;
    if (name && strcmp(name, "lower16") == 0)
      half = 0;
    else if (name && strcmp(name, "upper16") == 0)
      half = 1;
    else
      tcc_error("unknown operand modifier: expected ':lower16:' or ':upper16:'");
    next(); // skip the modifier name
    skip(':');
  }

  asm_expr(s1, &e);
  if (half >= 0 && e.sym)
  {
    if (asm_instr_token != TOK_ASM_movw && asm_instr_token != TOK_ASM_mov && asm_instr_token != TOK_ASM_movt)
      tcc_error("the half of a symbol is an operand only for movw and movt");
    if ((int64_t)e.v < -0x8000 || (int64_t)e.v > 0x7fff)
      tcc_error("the offset of a symbol in a ':lower16:' or ':upper16:' operand must fit in 16 bits");
    op->type = OP_IM32SYM;
    op->e = e;
    op->sym_half = (uint8_t)half;
    return true;
  }
  if (half >= 0)
    e.v = (e.v >> (half ? 16 : 0)) & 0xffffu;
  op->type = OP_IM32;
  op->e = e;
  if (!op->e.sym)
  {
    if ((int)op->e.v < 0 && (int)op->e.v >= -255)
      op->type = OP_IM8N;
    else if (op->e.v == (uint8_t)op->e.v)
      op->type = OP_IM8;
  }
  else
  {
    if (!asm_sym_imm_ok)
      tcc_error("immediate operand must be a constant, not a symbol");
  }
  return true;
}

static uint8_t thumb_build_it_mask(const char *pattern, uint16_t condition)
{
  uint8_t mask = 0x0;
  for (size_t i = 2; i < 6; ++i)
  {
    if (pattern[i] == 0)
    {
      mask |= (1 << (5 - i));
      return mask;
    }

    if (tolower(pattern[i]) == 't')
    {
      mask |= (condition << (5 - i));
    }
    else
    {
      mask |= ((!condition) << (5 - i));
    }
  }
  return mask;
}

static int thumb_conditional_scope = 0;
/* the instruction being assembled is inside an IT block (the scope count is
   already stepped past it when its handler runs) */
static int thumb_in_it_block = 0;

/* ========================================================================
 * Assembly Suffix Parsing - Global state for runtime suffix parsing
 * ======================================================================== */

/* Condition code name to enum mapping table - global definition */
/* Note: Must match extern declaration in arm-thumb-defs.h */
const cond_name_entry_t cond_names[] = {
    {"eq", 0},  /* COND_EQ */
    {"ne", 1},  /* COND_NE */
    {"cs", 2},  /* COND_CS */
    {"hs", 2},  /* Alias for carry set */
    {"cc", 3},  /* COND_CC */
    {"lo", 3},  /* Alias for carry clear */
    {"mi", 4},  /* COND_MI */
    {"pl", 5},  /* COND_PL */
    {"vs", 6},  /* COND_VS */
    {"vc", 7},  /* COND_VC */
    {"hi", 8},  /* COND_HI */
    {"ls", 9},  /* COND_LS */
    {"ge", 10}, /* COND_GE */
    {"lt", 11}, /* COND_LT */
    {"gt", 12}, /* COND_GT */
    {"le", 13}, /* COND_LE */
    {"al", 14}, /* COND_AL */
    {NULL, 14}, /* Default/unconditional terminator */
};

/* Global state for current assembly instruction suffix */
static thumb_asm_suffix current_asm_suffix __attribute__((unused)) = {
    .condition = COND_AL,
    .width = WIDTH_NONE,
    .has_suffix = 0,
};

/* ========================================================================
 * Helper macros to maintain compatibility during transition
 * ======================================================================== */
#define THUMB_GET_CONDITION_FROM_STATE() (current_asm_suffix.condition)
#define THUMB_HAS_WIDE_QUALIFIER_FROM_STATE() (current_asm_suffix.width == WIDTH_WIDE)
#define THUMB_HAS_NARROW_QUALIFIER_FROM_STATE() (current_asm_suffix.width == WIDTH_NARROW)

/* ========================================================================
 * Parse ARM assembly instruction suffix
 * Input:  token_str - full token string (e.g., "addeq.w")
 * Output: suffix - parsed condition and width qualifier
 * Returns: Length of suffix portion (0 if no suffix)
 * ======================================================================== */
static int __attribute__((unused)) parse_asm_suffix(const char *token_str, thumb_asm_suffix *suffix)
{
  const char *p = token_str;
  int suffix_len = 0;

  suffix->condition = COND_AL; /* Default: always */
  suffix->width = WIDTH_NONE;
  suffix->has_suffix = 0;

  /* Skip base instruction name (it's all letters until we hit something else) */
  while (*p && isalpha(*p))
    p++;

  /* Check for condition code suffix */
  if (*p == '\0')
  {
    /* No suffix at all */
    return 0;
  }

  /* Try to match condition code */
  for (int i = 0; i < COND_NAMES_COUNT; i++)
  {
    size_t cond_len = strlen(cond_names[i].name);
    if (strncmp(p, cond_names[i].name, cond_len) == 0)
    {
      suffix->condition = cond_names[i].code;
      suffix->has_suffix = 1;
      p += cond_len;
      suffix_len += cond_len;
      break;
    }
  }

  /* Check for width qualifier (.w, .n, ._) */
  if (*p == '.')
  {
    suffix->has_suffix = 1;
    p++; /* Skip dot */
    suffix_len++;

    if (strncmp(p, "w", 1) == 0 || strncmp(p, "W", 1) == 0)
    {
      suffix->width = WIDTH_WIDE;
      p++;
      suffix_len++;
    }
    else if (strncmp(p, "n", 1) == 0 || strncmp(p, "N", 1) == 0)
    {
      suffix->width = WIDTH_NARROW;
      p++;
      suffix_len++;
    }
    else if (*p == '_')
    {
      suffix->width = WIDTH_RESERVED;
      p++;
      suffix_len++;
    }
  }

  return suffix_len;
}

/* ========================================================================
 * Extract base instruction name from token
 * Input:  token_str - full token string (e.g., "addeq.w")
 * Output: base_buf - buffer to store base name
 *         base_buf_size - size of base_buf
 * Returns: Length of base name
 * ======================================================================== */
static int __attribute__((unused)) get_base_instruction_name(const char *token_str, char *base_buf, int base_buf_size)
{
  const char *p = token_str;
  int len = 0;
  int token_len = strlen(token_str);

  /* Check for width qualifier first (.w, .n, ._) */
  int width_pos = token_len;
  for (int i = 0; i < token_len; i++)
  {
    if (token_str[i] == '.')
    {
      width_pos = i;
      break;
    }
  }

  /* Check for condition code before width qualifier */
  /* Condition codes are always 2 characters (eq, ne, cs, etc.) */
  /* Important: Only strip condition codes if the base is long enough to be valid */
  /* Most ARM base instructions are at least 3 characters (add, mov, sub, etc.) */
  /* Valid 1-char bases: "b" (branch) */
  /* Valid 2-char bases: "bx" (branch and exchange), "cbz", "cbnz" */
  static const char *valid_2char_bases[] = {"bx", "bl", NULL};
  int condition_pos = width_pos;
  if (width_pos >= 3)
  { /* Need at least 1 char for base + 2 for condition code */
    /* Check if the last 2 alphabetic chars before width qualifier form a condition code */
    for (int i = 0; i < COND_NAMES_COUNT; i++)
    {
      size_t cond_len = strlen(cond_names[i].name);
      if (width_pos >= (int)cond_len && strncmp(token_str + width_pos - cond_len, cond_names[i].name, cond_len) == 0)
      {
        /* Found a condition code - check if stripping it leaves a valid base instruction */
        int candidate_len = width_pos - cond_len;
        /* Check if candidate base is valid */
        int valid_base = 0;
        if (candidate_len == 1 && token_str[0] == 'b')
        {
          valid_base = 1; /* "b" is the only valid 1-char base */
        }
        else if (candidate_len == 2)
        {
          /* Check if it's one of the known valid 2-char bases */
          for (int j = 0; valid_2char_bases[j] != NULL; j++)
          {
            if (strncmp(token_str, valid_2char_bases[j], 2) == 0)
            {
              valid_base = 1;
              break;
            }
          }
        }
        else if (candidate_len >= 3)
        {
          valid_base = 1; /* 3+ chars is valid (add, mov, etc.) */
        }
        if (valid_base)
        {
          condition_pos = candidate_len;
          break;
        }
      }
    }
  }

  /* Copy base instruction name (before condition code and width qualifier) */
  int max_len = condition_pos;

  while (*p && isalnum(*p) && len < max_len && len < base_buf_size - 1)
  {
    base_buf[len++] = *p++;
  }
  base_buf[len] = '\0';

  return len;
}

/* ========================================================================
 * Return 1 if `token` is one of the predefined ARM Thumb instruction mnemonic
 * tokens (allocated by the DEF_ASM_BASE macros in thumb-tok.h at init time).
 *
 * The thumb mnemonic tokens are the last block of builtin token ids: they run
 * contiguously from TOK_ASM_nop (the first DEF_ASM_BASE) up to the sentinel
 * TOK_BUILTIN_END, so a simple range test identifies them and is robust to
 * appending new mnemonics at the end of thumb-tok.h. Written-out conditional
 * forms like "addal" are never predefined -- they are freshly tok_alloc'd
 * identifiers with ids at/above TOK_BUILTIN_END -- so they fall outside this
 * range and still get their condition suffix stripped by the caller.
 * ======================================================================== */
static int thumb_token_is_known_mnemonic(int token)
{
  return token >= TOK_ASM_nop && token < TOK_BUILTIN_END;
}

/* ========================================================================
 * Parse assembly instruction token to extract base token and condition code
 * Input:  token - the token ID to parse
 * Output: base_token - receives the base instruction token ID (e.g., TOK_ASM_add)
 * Returns: The condition code (0-14 for eq/al, or -1 for AL/no suffix)
 * ======================================================================== */
ST_FUNC int thumb_parse_token_suffix(int token, int *base_token)
{
  char base_buf[32];
  int base_len;
  int condition = COND_AL; /* Default: always (no suffix) */

  /* Reset width qualifier */
  current_asm_suffix.width = WIDTH_NONE;

  /* Table-aware condition stripping: if the token is itself a predefined
     mnemonic, never strip a trailing "al"/other condition code from it.
     Otherwise real bases like smlal/umlal would be mis-split into sml/uml
     once COND_NAMES_COUNT is large enough to search the "al" entry. */
  if (thumb_token_is_known_mnemonic(token))
  {
    *base_token = token;
    return COND_AL;
  }

  const char *token_str = get_tok_str(token, NULL);

  if (!token_str)
  {
    *base_token = token;
    return COND_AL;
  }

  /* A width-qualified token whose base name is itself a predefined thumb
     mnemonic ("umlal.w", "smlal.w", "lsls.w", "adcs.w") keeps its trailing
     letters: they belong to the mnemonic, not to a condition code.  Without
     this, get_base_instruction_name() splits "umlal" as "uml" + AL (any
     3+ character candidate counts as a valid base), and the asm is rejected
     with "known instruction expected" because "uml" is no instruction.
     Conditional forms ("addne.w") are never predefined, so their real
     condition suffixes still reach the stripping logic below. */
  {
    const char *dot = strchr(token_str, '.');
    if (dot && dot != token_str && dot - token_str < (ptrdiff_t)sizeof(base_buf))
    {
      int prefix_len = dot - token_str;
      memcpy(base_buf, token_str, prefix_len);
      base_buf[prefix_len] = '\0';
      int prefix_token = tok_alloc_const(base_buf);
      if (thumb_token_is_known_mnemonic(prefix_token))
      {
        *base_token = prefix_token;
        /* Parse the width qualifier after the dot; no condition code. */
        if (dot[1] == 'w' || dot[1] == 'W')
          current_asm_suffix.width = WIDTH_WIDE;
        else if (dot[1] == 'n' || dot[1] == 'N')
          current_asm_suffix.width = WIDTH_NARROW;
        return COND_AL;
      }
    }
  }

  /* Extract base instruction name */
  base_len = get_base_instruction_name(token_str, base_buf, sizeof(base_buf));

  /* Look for condition code suffix */
  const char *p = token_str + base_len;

  /* Try to match condition code */
  for (int i = 0; i < COND_NAMES_COUNT; i++)
  {
    size_t cond_len = strlen(cond_names[i].name);
    if (strncmp(p, cond_names[i].name, cond_len) == 0)
    {
      condition = cond_names[i].code;
      p += cond_len;
      break;
    }
  }

  /* Parse width qualifier (.w, .n) after condition code */
  if (*p == '.')
  {
    p++;
    if (*p == 'w' || *p == 'W')
    {
      current_asm_suffix.width = WIDTH_WIDE;
    }
    else if (*p == 'n' || *p == 'N')
    {
      current_asm_suffix.width = WIDTH_NARROW;
    }
  }

  /* Find base token by looking up the base instruction name */
  *base_token = tok_alloc_const(base_buf);

  return condition;
}

/* Map a condition-code mnemonic to its 4-bit encoding, using the same
 * cond_names table the instruction-suffix parser uses so the two can never
 * drift.  That drift is exactly what this replaced: the hand-rolled chain
 * here knew "cs"/"cc" but not their "hs"/"lo" aliases, and an unknown name
 * fell through to 0xe (AL).  `ite hs` therefore assembled as `ite al`, whose
 * else-branch condition is UNPREDICTABLE -- on the M33 both halves execute,
 * so __aeabi_dcmple/__aeabi_dcmpge in lib/fp/arm/rp2350/dcp_aeabi.S always
 * returned 0.  An unrecognized name is now an error rather than a silent AL. */
static int thumb_parse_condition_str(const char *condition_str)
{
  for (const cond_name_entry_t *e = cond_names; e->name; e++)
  {
    /* the two letters, in either case (YasOS's libc has no strncasecmp) */
    if (tolower((unsigned char)condition_str[0]) == (unsigned char)e->name[0] && condition_str[0] &&
        tolower((unsigned char)condition_str[1]) == (unsigned char)e->name[1])
    {
      return e->code;
    }
  }
  tcc_error("unknown condition code '%s'", condition_str);
  return 0xe;
}

/* reg_ok: the instruction is a MOV, the only one that shifts by a register. */
static thumb_shift asm_parse_optional_shift(TCCState *s1, int reg_ok)
{
  Operand op;
  thumb_shift shift = {0, 0};
  if (tok == TOK_ASM_rrx)
  {
    next();
    return (thumb_shift){
        .type = THUMB_SHIFT_RRX,
        .value = 0,
    };
  }

  switch (tok)
  {
  case TOK_ASM_asl:
  case TOK_ASM_lsl:
    shift.type = THUMB_SHIFT_LSL;
    break;
  case TOK_ASM_asr:
    shift.type = THUMB_SHIFT_ASR;
    break;
  case TOK_ASM_lsr:
    shift.type = THUMB_SHIFT_LSR;
    break;
  case TOK_ASM_ror:
    shift.type = THUMB_SHIFT_ROR;
    break;
  default:
    return shift;
  }

  next();
  parse_operand(s1, &op);
  if (thumb_operand_is_immediate(op.type))
  {
    if (op.e.sym)
      tcc_error("shift amount must be a constant, not a symbol");
    shift.mode = THUMB_SHIFT_IMMEDIATE;
    shift.value = op.e.v;
  }
  else if (thumb_operand_is_register(op.type))
  {
    if (!reg_ok)
      tcc_error("a shift by a register is only for mov");
    shift.mode = THUMB_SHIFT_REGISTER;
    shift.value = op.reg;
  }
  return shift;
}

static void thumb_conditional_opcode(TCCState *s1, int token)
{
  int condition = 0;
  int mask = 0;
  const char *token_str = get_tok_str(token, NULL);
  char it_str[6] = {0};
  thumb_conditional_scope = strlen(token_str);
  strcpy(it_str, token_str);

  if (tok < TOK_IDENT)
    tcc_error("%s: condition expected", it_str);
  token_str = get_tok_str(tok, NULL);
  if (strlen(token_str) < 2)
  {
    tcc_error("thumb_conditional_opcode: condition too short: %s\n", token_str);
  }

  condition = thumb_parse_condition_str(token_str);
  mask = thumb_build_it_mask(it_str, condition & 1);
  thumb_emit_opcode(th_it(condition, mask));
  next();
}

static int process_operands(TCCState *s1, int max_operands, Operand *ops)
{
  int nb_ops = 0;
  for (nb_ops = 0; nb_ops < max_operands;)
  {
    if (!parse_operand(s1, &ops[nb_ops]))
    {
      break;
    }
    ++nb_ops;
    if (tok != ',')
      break;
    next(); // skip ','
  }
  if (tok == ',')
    next();
  return nb_ops;
}

static thumb_flags_behaviour thumb_determine_flags_behaviour(int token, int token_svariant, bool allow_in_it)
{
  if (token == token_svariant)
  {
    if (thumb_conditional_scope > 0 && !allow_in_it)
    {
      tcc_error("cannot use '%s' in IT block", get_tok_str(token, NULL));
    }
    return FLAGS_BEHAVIOUR_SET;
  }
  if (thumb_conditional_scope > 0)
  {
    return FLAGS_BEHAVIOUR_NOT_IMPORTANT;
  }
  return FLAGS_BEHAVIOUR_BLOCK;
}

typedef thumb_opcode (*thumb_generate_generic_imm_opcode)(uint32_t rd, uint32_t rn, uint32_t imm,
                                                          thumb_flags_behaviour flags, thumb_enforce_encoding encoding);

typedef thumb_opcode (*thumb_generate_generic_reg_opcode)(uint32_t rd, uint32_t rn, uint32_t rm,
                                                          thumb_flags_behaviour flags, thumb_shift shift,
                                                          thumb_enforce_encoding encoding);

typedef struct th_generic_op_data
{
  thumb_generate_generic_imm_opcode generate_imm_opcode;
  thumb_generate_generic_reg_opcode generate_reg_opcode;
  int regular_variant_token;
  int flags_variant_token;
  /* The immediate alias pair: the encoder of the complementary mnemonic and the
     immediate transform that makes it compute the same value.  Null when the
     mnemonic has no pair (rsb, eor).  See thumb_data_proc_imm(). */
  thumb_generate_generic_imm_opcode generate_imm_alias_opcode;
  bool generate_imm_alias_complement;
} th_generic_op_data;

/* GNU as encodes an immediate the written mnemonic cannot hold with its
 * complementary instruction: `add r0, r1, #-4` is `sub r0, r1, #4`, `mov r0,
 * #-2` is `mvn r0, #1`, `and r0, r1, #0xffffff00` is `bic r0, r1, #0xff`
 * (docs/bugs/asm-negated-immediate-alias-rejected.md).  The transform is the one
 * that makes the pair compute the same value and leave the same flags: negation
 * for the arithmetic pairs (add/sub, cmp/cmn) and bitwise complement for
 * adc/sbc -- SBC Rd, Rn, #imm is Rn - imm + C - 1 = Rn + ~imm + C, so ADC #V
 * is SBC #~V -- and for the bitwise pairs, whose second instruction's immediate
 * operand the encoding itself complements (MVN #imm is ~imm, BIC #imm is
 * Rn & ~imm, ORN #imm is Rn | ~imm).  The flags behaviour stays the one the
 * written mnemonic asked for, so `adds` still sets flags and `add` still does
 * not.  Without a pair the primary's invalid opcode is returned as it was, and
 * the caller reports it the same way. */
static thumb_opcode thumb_data_proc_imm(thumb_generate_generic_imm_opcode primary, thumb_generate_generic_imm_opcode pair,
                                        bool pair_complement, uint32_t rd, uint32_t rn, uint32_t imm,
                                        thumb_flags_behaviour flags, thumb_enforce_encoding encoding)
{
  thumb_opcode op = primary(rd, rn, imm, flags, encoding);
  if (is_valid_opcode(op) || !pair)
    return op;
  return pair(rd, rn, pair_complement ? ~imm : -imm, flags, encoding);
}

/* th_mov_imm takes no source register; wrapped so that MVN can name it as its
 * pair through the same signature as every other immediate encoder. */
static thumb_opcode th_mov_imm_pair(uint32_t rd, uint32_t rn, uint32_t imm, thumb_flags_behaviour flags,
                                    thumb_enforce_encoding encoding)
{
  (void)rn;
  return th_mov_imm((uint16_t)rd, imm, flags, encoding);
}

/* th_addw/th_subw take (rd, rn, imm) only and never set flags; wrapped so the
 * wide-only spellings can take the same complementary retry as add/sub:
 * `addw r0, r1, #-8` is subw r0, r1, #8 and `subw r0, r1, #-8` is addw r0,
 * r1, #8 (gas -mcpu=cortex-m33), including the SP forms. */
static thumb_opcode th_addw_pair(uint32_t rd, uint32_t rn, uint32_t imm, thumb_flags_behaviour flags,
                                 thumb_enforce_encoding encoding)
{
  (void)flags;
  (void)encoding;
  return th_addw(rd, rn, imm);
}

static thumb_opcode th_subw_pair(uint32_t rd, uint32_t rn, uint32_t imm, thumb_flags_behaviour flags,
                                 thumb_enforce_encoding encoding)
{
  (void)flags;
  (void)encoding;
  return th_subw(rd, rn, imm);
}

thumb_opcode thumb_process_generic_data_op(th_generic_op_data data, int token, thumb_shift shift, Operand *ops)
{
  thumb_flags_behaviour setflags = thumb_determine_flags_behaviour(token, data.flags_variant_token, true);
  thumb_enforce_encoding encoding = asm_imm_fixup_enc;
  if (thumb_operand_is_immediate(ops[2].type))
    return thumb_data_proc_imm(data.generate_imm_opcode, data.generate_imm_alias_opcode,
                               data.generate_imm_alias_complement, ops[0].reg, ops[1].reg, (uint32_t)ops[2].e.v, setflags,
                               encoding);

  if (thumb_operand_is_register(ops[2].type))
  {
    /* The 16-bit ALU register encodings only set flags outside an IT block, so an S-suffixed op inside one
       must use the 32-bit encoding with S=1. */
    if ((token == data.regular_variant_token && thumb_conditional_scope == 0) || THUMB_HAS_WIDE_QUALIFIER_FROM_STATE() ||
        (setflags == FLAGS_BEHAVIOUR_SET && thumb_conditional_scope > 0))
    {
      encoding = ENFORCE_ENCODING_32BIT;
    }
    return data.generate_reg_opcode(ops[0].reg, ops[1].reg, ops[2].reg, setflags, shift, encoding);
  }
  return (thumb_opcode){0, 0};
}

static void thumb_cps_opcode(int enable)
{
  int faultmask = 0;
  int interruptmask = 0;
  /* The operand is the name i/f/if; a value token must not reach
     get_tok_str(tok, NULL), which reads the value through the NULL CValue
     (docs/bugs/asm-barrier-numeric-option-segfault.md), and GNU as rejects
     it too ("cpsid 1"). */
  if (TOK_HAS_VALUE(tok))
  {
    tcc_error("cpsid/cpsie: operand must be 'i', 'f' or 'if'");
  }
  if (tok < TOK_IDENT)
    tcc_error("cpsid/cpsie: missing flags (i, f or if)");
  const char *target = get_tok_str(tok, NULL);
  /* every letter is a flag, in either case: `cpsid foo` is no `cpsid f` */
  for (const char *c = target; *c; c++)
  {
    if (*c == 'i' || *c == 'I')
      interruptmask = 1;
    else if (*c == 'f' || *c == 'F')
      faultmask = 1;
    else
      tcc_error("cpsid/cpsie: unrecognized flag '%c' in '%s'", *c, target);
  }
  next();
  thumb_emit_opcode(th_cps(!enable, interruptmask, faultmask));
}

/* The barrier options GNU as accepts for dmb/dsb/isb, by name (matched
   case-insensitively) and encoding; the st variants order stores only.
   Values verified against arm-none-eabi-as (dmb ish -> f3bf 8f5b,
   dsb ishst -> f3bf 8f4a, dmb sy -> f3bf 8f5f, ...). */
static const struct
{
  const char *name;
  uint32_t option;
} thumb_barrier_options[] = {
    {"sy", 0xf},    /* full system */
    {"st", 0xe},    /* full system, stores only */
    {"ish", 0xb},   /* inner shareable */
    {"ishst", 0xa}, /* inner shareable, stores only */
    {"nsh", 0x7},   /* non-shareable */
    {"nshst", 0x6}, /* non-shareable, stores only */
    {"osh", 0x3},   /* outer shareable */
    {"oshst", 0x2}, /* outer shareable, stores only */
};

/* Parse the optional option operand of dmb/dsb/isb. Absent it is the
   full-system option 0xf; an option name in any case is taken from the table
   above; a numeric constant is parsed and range-checked 0..15 (GNU as accepts
   the option as a number, docs/bugs/asm-barrier-numeric-option-segfault.md).
   A value token must not reach get_tok_str(tok, NULL): that reads the value
   through the NULL CValue. Any other token is left in the token stream for
   the end-of-line check. */
static uint32_t thumb_barrier_option(TCCState *s1, int token)
{
  uint32_t option = 0xf; /* sy */
  const char *target;
  size_t i;

  if (TOK_HAS_VALUE(tok))
  {
    Operand op = {};
    parse_operand(s1, &op);
    if (!thumb_operand_is_immediate(op.type) || op.e.sym || op.e.v < 0 || op.e.v > 15)
      tcc_error("%s: option must be a constant in range 0..15", get_tok_str(token, NULL));
    return (uint32_t)op.e.v;
  }
  if (tok >= TOK_IDENT)
  {
    target = get_tok_str(tok, NULL);
    for (i = 0; i < sizeof(thumb_barrier_options) / sizeof(thumb_barrier_options[0]); i++)
    {
      if (mc_ieq(target, thumb_barrier_options[i].name))
      {
        option = thumb_barrier_options[i].option;
        next();
        break;
      }
    }
  }
  return option;
}

static void thumb_synchronization_barrier_opcode(TCCState *s1, int token)
{
  uint32_t option = thumb_barrier_option(s1, token);
  thumb_opcode op;
  switch (token)
  {
  case TOK_ASM_dmb:
    op = th_dmb(option);
    break;
  case TOK_ASM_isb:
    op = th_isb(option);
    break;
  }
  thumb_emit_opcode(op);
}

static void thumb_dsb_opcode(TCCState *s1)
{
  thumb_emit_opcode(th_dsb(thumb_barrier_option(s1, TOK_ASM_dsb)));
}

static void thumb_adr_opcode(TCCState *s1, int token)
{
  int jump_addr = 0;
  Operand op;
  ExprValue e;
  ElfSym *esym;
  thumb_enforce_encoding encoding = ENFORCE_ENCODING_NONE;
  if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
  {
    encoding = ENFORCE_ENCODING_32BIT;
  }

  process_operands(s1, 1, &op);
  if (!thumb_operand_is_register(op.type))
  {
    expect("first operand must be a register");
  }
  if (op.reg == R_SP || op.reg == R_PC)
    tcc_error("adr cannot write sp or pc");

  asm_expr(s1, &e);
  if (!e.sym)
    tcc_error("adr needs a label");
  {
    esym = elfsym(e.sym);
    if (asm_sym_here(esym))
    {
      int aligned_ind = ind & -4;
      jump_addr = e.v + esym->st_value - aligned_ind - 4;
    }
    else
    {
      greloca(cur_text_section, e.sym, ind, R_ARM_THM_ALU_PREL_11_0, 0);
      jump_addr = e.v;
      encoding = ENFORCE_ENCODING_32BIT;
    }
  }

  return thumb_emit_opcode(th_adr_imm(op.reg, jump_addr, encoding));
}

/* Operand.kind checks for the register-only data-processing cases.  Reading
 * `op.reg` for an immediate or a VFP register yields the low byte of the
 * immediate's ExprValue (the union), so `sdiv r0, r1, #4` assembled as
 * `sdiv r0, r1, r4`; GNU as rejects such operands.  SP/PC are not general
 * registers for these instructions either. */
static void dp_require_register(int token, Operand op)
{
  if (!thumb_operand_is_register(op.type))
    tcc_error("%s: operand must be a register", get_tok_str(token, NULL));
}

static void dp_require_register_no_sp_pc(int token, Operand op)
{
  dp_require_register(token, op);
  if (op.reg == R_SP || op.reg == R_PC)
    tcc_error("%s: register operand must not be sp or pc", get_tok_str(token, NULL));
}

thumb_opcode thumb_generate_opcode_for_data_processing(int token, thumb_shift shift, Operand *ops)
{
  thumb_enforce_encoding encoding = ENFORCE_ENCODING_NONE;
  if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
  {
    encoding = ENFORCE_ENCODING_32BIT;
  }

  switch (token)
  {
  case TOK_ASM_adcs:
  case TOK_ASM_adc:
  {
    return thumb_process_generic_data_op(
        (th_generic_op_data){
            .generate_imm_opcode = th_adc_imm,
            .generate_reg_opcode = th_adc_reg,
            .regular_variant_token = TOK_ASM_adc,
            .flags_variant_token = TOK_ASM_adcs,
            .generate_imm_alias_opcode = th_sbc_imm,
            .generate_imm_alias_complement = true,
        },
        token, shift, ops);
  }
  case TOK_ASM_ands:
  case TOK_ASM_and:
    return thumb_process_generic_data_op(
        (th_generic_op_data){
            .generate_imm_opcode = th_and_imm,
            .generate_reg_opcode = th_and_reg,
            .regular_variant_token = TOK_ASM_and,
            .flags_variant_token = TOK_ASM_ands,
            .generate_imm_alias_opcode = th_bic_imm,
            .generate_imm_alias_complement = true,
        },
        token, shift, ops);
  case TOK_ASM_orns:
  case TOK_ASM_orn:
    return thumb_process_generic_data_op(
        (th_generic_op_data){
            .generate_imm_opcode = th_orn_imm,
            .generate_reg_opcode = th_orn_reg,
            .regular_variant_token = TOK_ASM_orn,
            .flags_variant_token = TOK_ASM_orns,
            .generate_imm_alias_opcode = th_orr_imm,
            .generate_imm_alias_complement = true,
        },
        token, shift, ops);
  case TOK_ASM_orrs:
  case TOK_ASM_orr:
    return thumb_process_generic_data_op(
        (th_generic_op_data){
            .generate_imm_opcode = th_orr_imm,
            .generate_reg_opcode = th_orr_reg,
            .regular_variant_token = TOK_ASM_orr,
            .flags_variant_token = TOK_ASM_orrs,
            .generate_imm_alias_opcode = th_orn_imm,
            .generate_imm_alias_complement = true,
        },
        token, shift, ops);
  case TOK_ASM_adds:
  case TOK_ASM_add:
  case TOK_ASM_addw:
  {
    thumb_flags_behaviour setflags = thumb_determine_flags_behaviour(token, TOK_ASM_adds, true);

    dp_require_register(token, ops[1]);

    if (thumb_operand_is_immediate(ops[2].type))
    {
      const uint32_t imm = (uint32_t)ops[2].e.v;
      if (ops[1].reg == R_SP)
      {
        if (token == TOK_ASM_addw)
        {
          return thumb_data_proc_imm(th_addw_pair, th_subw_pair, false, ops[0].reg, R_SP, imm, setflags, encoding);
        }
        return thumb_data_proc_imm(th_add_imm, th_sub_imm, false, ops[0].reg, R_SP, imm, setflags, encoding);
      }
      if (token == TOK_ASM_addw)
      {
        return thumb_data_proc_imm(th_addw_pair, th_subw_pair, false, ops[0].reg, ops[1].reg, imm, setflags, encoding);
      }

      if (token == TOK_ASM_add && thumb_conditional_scope == 0)
      {
        encoding = ENFORCE_ENCODING_32BIT;
      }
      if (token == TOK_ASM_adds && thumb_conditional_scope > 0)
        encoding = ENFORCE_ENCODING_32BIT;
      return thumb_data_proc_imm(th_add_imm, th_sub_imm, false, ops[0].reg, ops[1].reg, imm, setflags, encoding);
      break;
    }

    if (thumb_operand_is_register(ops[2].type))
    {
      if (setflags == FLAGS_BEHAVIOUR_SET && thumb_conditional_scope > 0)
        encoding = ENFORCE_ENCODING_32BIT;
      return th_add_reg(ops[0].reg, ops[1].reg, ops[2].reg, setflags, shift, encoding);
    }
    /* Neither immediate nor register: do not fall through into bic, which
     * would read ops[2] as a register of another operand kind. */
    return (thumb_opcode){0, 0};
  }
  case TOK_ASM_bics:
  case TOK_ASM_bic:
  {
    return thumb_process_generic_data_op(
        (th_generic_op_data){
            .generate_imm_opcode = th_bic_imm,
            .generate_reg_opcode = th_bic_reg,
            .regular_variant_token = TOK_ASM_bic,
            .flags_variant_token = TOK_ASM_bics,
            .generate_imm_alias_opcode = th_and_imm,
            .generate_imm_alias_complement = true,
        },
        token, shift, ops);
  }
  case TOK_ASM_clz:
  {
    /* The instruction encodes ops[1] (Rd) and ops[2] (Rm); checking only
     * ops[0] and ops[1] let `clz r0, #4` through as `clz r0, r4`. */
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_clz(ops[1].reg, ops[2].reg);
  }
  case TOK_ASM_cmp:
  {
    if (thumb_operand_is_immediate(ops[2].type))
    {
      /* cmp #V is cmn #-V: a negative compare value only fits CMN. */
      const uint32_t imm = (uint32_t)ops[2].e.v;
      thumb_opcode op = th_cmp_imm(ops[1].reg, imm, FLAGS_BEHAVIOUR_SET, encoding);
      if (is_valid_opcode(op))
        return op;
      return th_cmn_imm(ops[1].reg, -imm, FLAGS_BEHAVIOUR_SET, encoding);
    }
    return th_cmp_reg(0, ops[1].reg, ops[2].reg, FLAGS_BEHAVIOUR_SET, shift, encoding);
  }
  case TOK_ASM_cmn:
  {
    thumb_enforce_encoding encoding = ENFORCE_ENCODING_NONE;

    dp_require_register(token, ops[1]);

    if (thumb_operand_is_immediate(ops[2].type))
    {
      /* cmn #V is cmp #-V. */
      const uint32_t imm = (uint32_t)ops[2].e.v;
      thumb_opcode op = th_cmn_imm(ops[1].reg, imm, FLAGS_BEHAVIOUR_SET, encoding);
      if (is_valid_opcode(op))
        return op;
      return th_cmp_imm(ops[1].reg, -imm, FLAGS_BEHAVIOUR_SET, encoding);
    }

    if (thumb_operand_is_register(ops[2].type))
    {
      if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
      {
        encoding = ENFORCE_ENCODING_32BIT;
      }
      return th_cmn_reg(ops[1].reg, ops[2].reg, FLAGS_BEHAVIOUR_SET, shift, encoding);
    }
    /* Neither immediate nor register: do not fall through into eor. */
    return (thumb_opcode){0, 0};
  }
  case TOK_ASM_eors:
  case TOK_ASM_eor:
  {
    return thumb_process_generic_data_op(
        (th_generic_op_data){
            .generate_imm_opcode = th_eor_imm,
            .generate_reg_opcode = th_eor_reg,
            .regular_variant_token = TOK_ASM_eor,
            .flags_variant_token = TOK_ASM_eors,
        },
        token, shift, ops);
  }
  case TOK_ASM_rsbs:
  case TOK_ASM_rsb:
  {
    return thumb_process_generic_data_op(
        (th_generic_op_data){
            .generate_imm_opcode = th_rsb_imm,
            .generate_reg_opcode = th_rsb_reg,
            .regular_variant_token = TOK_ASM_rsb,
            .flags_variant_token = TOK_ASM_rsbs,
        },
        token, shift, ops);
  }
  case TOK_ASM_negs:
  case TOK_ASM_neg:
  {
    /* neg{s} Rd, Rm is the GNU as alias of rsb{s} Rd, Rm, #0.  With two
       operands the parser copies the source into ops[2], so rd is ops[0] and
       rm is ops[2]; a third operand is refused in thumb_data_processing_opcode.
       GAS rejects a shift on neg ("garbage following instruction"). */
    if (!thumb_operand_is_register(ops[0].type) || !thumb_operand_is_register(ops[2].type))
    {
      expect("operands must be registers");
    }
    if (shift.type != THUMB_SHIFT_NONE)
    {
      expect("neg takes no shift operand");
    }
    thumb_flags_behaviour setflags = thumb_determine_flags_behaviour(token, TOK_ASM_negs, true);
    return th_rsb_imm(ops[0].reg, ops[2].reg, 0, setflags, encoding);
  }
  case TOK_ASM_mvns:
  case TOK_ASM_mvn:
  {
    return thumb_process_generic_data_op(
        (th_generic_op_data){
            .generate_imm_opcode = th_mvn_imm,
            .generate_reg_opcode = th_mvn_reg,
            .regular_variant_token = TOK_ASM_mvn,
            .flags_variant_token = TOK_ASM_mvns,
            .generate_imm_alias_opcode = th_mov_imm_pair,
            .generate_imm_alias_complement = true,
        },
        token, shift, ops);
  }
  case TOK_ASM_movs:
  case TOK_ASM_movw:
  case TOK_ASM_mov:
  case TOK_ASM_cpy:
  {
    thumb_flags_behaviour setflags = thumb_determine_flags_behaviour(token, TOK_ASM_movs, true);
    if (token == TOK_ASM_movw)
      encoding = ENFORCE_ENCODING_32BIT;
    /* MOVS T1 forms do not set flags inside an IT block: use MOVS.W. */
    if (setflags == FLAGS_BEHAVIOUR_SET && thumb_conditional_scope > 0)
      encoding = ENFORCE_ENCODING_32BIT;

    /* cpy is the GNU as alias of mov Rd, Rm: registers only (GAS: "ARM
       register expected" for an immediate, and no shift operand either), and
       two operands only -- a third is refused in thumb_data_processing_opcode,
       where it would otherwise be mov's implicit-destination form. */
    if (thumb_operand_is_immediate(ops[2].type))
    {
      if (token == TOK_ASM_cpy)
        expect("cpy operands must be registers");
      /* mov #V is mvn #~V.  movw has no pair: its 16-bit field is not a
         complemented one and gas refuses `movw r0, #-2` too. */
      const uint32_t imm = (uint32_t)ops[2].e.v;
      if (token == TOK_ASM_movw)
        return th_mov_imm(ops[1].reg, imm, setflags, encoding);
      thumb_opcode op = th_mov_imm(ops[1].reg, imm, setflags, encoding);
      if (is_valid_opcode(op))
        return op;
      return th_mvn_imm(ops[1].reg, 0, ~imm, setflags, encoding);
    }
    if (token == TOK_ASM_cpy && shift.type != THUMB_SHIFT_NONE)
      expect("cpy operands must be registers");
    /* `movw rD, #:lower16:sym(+off)` (and, as LLVM assembles it,
     * `movw rD, #:upper16:sym(+off)`): the symbol is reached by the
     * relocation, this instruction's immediate fields hold the offset it adds
     * (the REL addend arm-link.c decodes).  Those fields only exist in the
     * MOVW T4 encoding, so this goes through th_movw() and not th_mov_imm(),
     * which would answer a value that also fits a modified immediate with a
     * MOV.W T3 the relocation could not rewrite.  The modifier's half picks
     * the relocation: :upper16: takes the high half (R_ARM_THM_MOVT_ABS). */
    if (ops[2].type == OP_IM32SYM)
    {
      uint32_t reloc = ops[2].sym_half ? R_ARM_THM_MOVT_ABS : R_ARM_THM_MOVW_ABS_NC;
      greloca(cur_text_section, ops[2].e.sym, ind, reloc, 0);
      return th_movw(ops[1].reg, (uint32_t)ops[2].e.v & 0xffffu);
    }
    /* `mov pc, Rm` is a branch, and only the 16-bit high-register form may
     * write PC: MOV.W with Rd = PC is UNPREDICTABLE and the Cortex-M33 takes
     * UNDEFINSTR on it.  The register table's T1 refuses Rd = PC (codegen
     * never means to branch through it), so emit it here, as GAS does --
     * RP2350's external_memory.S returns from RAM code with `mov pc, lr`. */
    if (ops[1].reg == 15 && (token == TOK_ASM_mov || token == TOK_ASM_cpy) &&
        shift.type == THUMB_SHIFT_NONE && encoding != ENFORCE_ENCODING_32BIT)
      return (thumb_opcode){.size = 2, .opcode = 0x4687 | (ops[2].reg << 3)};
    return th_mov_reg(ops[1].reg, ops[2].reg, setflags, shift, encoding, thumb_conditional_scope > 0);
  }
  case TOK_ASM_bfc:
  {
    /* Both immediates are required: with `&&` a single immediate was enough
     * and the other operand was read as an immediate through the union. */
    if (!thumb_operand_is_immediate(ops[1].type) || !thumb_operand_is_immediate(ops[2].type))
      tcc_error("bfc: second and third operands must be immediates");
    {
      const int64_t lsb = (int64_t)ops[1].e.v;
      const int64_t width = (int64_t)ops[2].e.v;
      if (lsb < 0 || lsb > 31 || width < 1 || width > 32 || lsb + width > 32)
        tcc_error("bfc: bit-field out of range: lsb 0..31, width 1..32, lsb + width <= 32");
    }
    return th_bfc(ops[0].reg, ops[1].e.v, ops[2].e.v);
  }
  case TOK_ASM_muls:
  case TOK_ASM_mul:
  {
    thumb_flags_behaviour setflags = thumb_determine_flags_behaviour(token, TOK_ASM_muls, false);
    dp_require_register_no_sp_pc(token, ops[0]);
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    if (shift.type != THUMB_SHIFT_NONE)
      tcc_error("%s: takes no shift operand", get_tok_str(token, NULL));
    uint32_t rm = ops[2].reg;
    uint32_t rn = ops[1].reg;
    if (ops[0].reg == ops[1].reg)
    {
      rm = ops[0].reg;
      rn = ops[2].reg;
    }
    return th_mul(ops[0].reg, rn, rm, setflags, encoding);
  }
  case TOK_ASM_sdiv:
    dp_require_register_no_sp_pc(token, ops[0]);
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    if (shift.type != THUMB_SHIFT_NONE)
      tcc_error("%s: takes no shift operand", get_tok_str(token, NULL));
    return th_sdiv(ops[0].reg, ops[1].reg, ops[2].reg);
  case TOK_ASM_rbit:
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_rbit(ops[1].reg, ops[2].reg);
  case TOK_ASM_rev:
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_rev(ops[1].reg, ops[2].reg, encoding);
  case TOK_ASM_rev16:
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_rev16(ops[1].reg, ops[2].reg, encoding);
  case TOK_ASM_revsh:
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_revsh(ops[1].reg, ops[2].reg, encoding);
  case TOK_ASM_sbcs:
  case TOK_ASM_sbc:
  {
    return thumb_process_generic_data_op(
        (th_generic_op_data){
            .generate_imm_opcode = th_sbc_imm,
            .generate_reg_opcode = th_sbc_reg,
            .regular_variant_token = TOK_ASM_sbc,
            .flags_variant_token = TOK_ASM_sbcs,
            .generate_imm_alias_opcode = th_adc_imm,
            .generate_imm_alias_complement = true,
        },
        token, shift, ops);
  }
  case TOK_ASM_subs:
  case TOK_ASM_sub:
  case TOK_ASM_subw:
  {
    thumb_flags_behaviour setflags = thumb_determine_flags_behaviour(token, TOK_ASM_subs, true);

    dp_require_register(token, ops[1]);

    if (thumb_operand_is_immediate(ops[2].type))
    {
      const uint32_t imm = (uint32_t)ops[2].e.v;
      if (ops[1].reg == R_SP)
      {
        if (token == TOK_ASM_subw)
        {
          return thumb_data_proc_imm(th_subw_pair, th_addw_pair, false, ops[0].reg, R_SP, imm, setflags, encoding);
        }
        return thumb_data_proc_imm(th_sub_imm, th_add_imm, false, ops[0].reg, R_SP, imm, setflags, encoding);
      }
      if (token == TOK_ASM_subw)
      {
        return thumb_data_proc_imm(th_subw_pair, th_addw_pair, false, ops[0].reg, ops[1].reg, imm, setflags, encoding);
      }

      if (token == TOK_ASM_sub && thumb_conditional_scope == 0)
      {
        encoding = ENFORCE_ENCODING_32BIT;
      }
      if (token == TOK_ASM_subs && thumb_conditional_scope > 0)
        encoding = ENFORCE_ENCODING_32BIT;
      return thumb_data_proc_imm(th_sub_imm, th_add_imm, false, ops[0].reg, ops[1].reg, imm, setflags, encoding);
      break;
    }

    if (thumb_operand_is_register(ops[2].type))
    {
      if (ops[1].reg == R_SP)
      {
        return th_sub_reg(ops[0].reg, R_SP, ops[2].reg, setflags, shift, encoding);
      }
      if (setflags == FLAGS_BEHAVIOUR_SET && thumb_conditional_scope > 0)
        encoding = ENFORCE_ENCODING_32BIT;
      return th_sub_reg(ops[0].reg, ops[1].reg, ops[2].reg, setflags, shift, encoding);
    }
    /* Neither immediate nor register: do not fall through into sxtb, which
     * would encode ops[1]/ops[2] as a sign-extension. */
    return (thumb_opcode){0, 0};
  }
  case TOK_ASM_sxtb:
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_sxtb(ops[1].reg, ops[2].reg, shift, encoding);
  case TOK_ASM_sxth:
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_sxth(ops[1].reg, ops[2].reg, shift, encoding);
  case TOK_ASM_teq:
    if (thumb_operand_is_register(ops[2].type))
      return th_teq_reg(ops[1].reg, ops[2].reg, FLAGS_BEHAVIOUR_SET, shift, encoding);
    return th_teq_imm(ops[1].reg, ops[2].e.v, FLAGS_BEHAVIOUR_SET, encoding);
  case TOK_ASM_tst:
    if (thumb_operand_is_register(ops[2].type))
      return th_tst_reg(ops[1].reg, ops[2].reg, FLAGS_BEHAVIOUR_SET, shift, encoding);
    return th_tst_imm(ops[1].reg, ops[2].e.v, FLAGS_BEHAVIOUR_SET, encoding);
  case TOK_ASM_udiv:
    dp_require_register_no_sp_pc(token, ops[0]);
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    if (shift.type != THUMB_SHIFT_NONE)
      tcc_error("%s: takes no shift operand", get_tok_str(token, NULL));
    return th_udiv(ops[0].reg, ops[1].reg, ops[2].reg);
  case TOK_ASM_uadd8:
    dp_require_register_no_sp_pc(token, ops[0]);
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_uadd8(ops[0].reg, ops[1].reg, ops[2].reg);
  case TOK_ASM_usub8:
    dp_require_register_no_sp_pc(token, ops[0]);
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_usub8(ops[0].reg, ops[1].reg, ops[2].reg);
  case TOK_ASM_sel:
    dp_require_register_no_sp_pc(token, ops[0]);
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_sel(ops[0].reg, ops[1].reg, ops[2].reg);
  case TOK_ASM_uxtb:
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_uxtb(ops[1].reg, ops[2].reg, shift, encoding);
  case TOK_ASM_uxth:
    dp_require_register_no_sp_pc(token, ops[1]);
    dp_require_register_no_sp_pc(token, ops[2]);
    return th_uxth(ops[1].reg, ops[2].reg, shift, encoding);
  }
  return (thumb_opcode){0, 0};
}

static thumb_opcode thumb_single_memory_transfer_literal_opcode(TCCState *s1, int token, Operand op0, Operand op1)
{
  ExprValue e;
  ElfSym *esym;
  int jump_addr = 0;
  int puw = 0x6;
  thumb_enforce_encoding encoding = ENFORCE_ENCODING_NONE;
  if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
  {
    encoding = ENFORCE_ENCODING_32BIT;
  }

  if (token == TOK_ASM_strd)
    tcc_error("strd has no pc-relative form");
  if (token == TOK_ASM_ldrd &&
      (!thumb_operand_is_register(op1.type) || op1.reg == R_SP || op1.reg == R_PC || op1.reg == op0.reg))
    tcc_error("ldrd needs two different core registers");

  asm_expr(s1, &e);
  if (!e.sym)
    tcc_error("a pc-relative load needs a label");
  {
    esym = elfsym(e.sym);
    if (asm_sym_here(esym))
    {
      int aligned_ind = ind & -4;
      jump_addr = e.v + esym->st_value - aligned_ind - 4;
    }
    else
    {
      if (token == TOK_ASM_ldrd)
      {
        greloca(cur_text_section, e.sym, ind, R_ARM_THM_PC8, 0);
      }
      else
      {
        greloca(cur_text_section, e.sym, ind, R_ARM_THM_PC12, 0);
      }
      jump_addr = e.v;
      encoding = ENFORCE_ENCODING_32BIT;
    }
  }
  if (jump_addr < 0)
  {
    puw &= ~(0x2);
    jump_addr = -jump_addr;
  }
  switch (token)
  {
  case TOK_ASM_ldr:
    return th_ldr_imm(op0.reg, R_PC, jump_addr, puw, encoding);

  case TOK_ASM_ldrb:
    return th_ldrb_imm(op0.reg, R_PC, jump_addr, puw, encoding);
  case TOK_ASM_ldrd:
    return th_ldrd_imm(op0.reg, op1.reg, R_PC, jump_addr, puw);
  case TOK_ASM_ldrh:
    return th_ldrh_imm(op0.reg, R_PC, jump_addr, puw, encoding);
  case TOK_ASM_ldrsb:
    return th_ldrsb_imm(op0.reg, R_PC, jump_addr, puw, encoding);
  case TOK_ASM_ldrsh:
    return th_ldrsh_imm(op0.reg, R_PC, jump_addr, puw, encoding);
  case TOK_ASM_strd:
    return th_strd_imm(op0.reg, op1.reg, R_PC, jump_addr, puw);
  };
  return (thumb_opcode){0, 0};
}

static thumb_opcode thumb_cache_preload_opcode(TCCState *s1, int token)
{
  ExprValue e;
  ElfSym *esym;
  bool is_literal = true;
  thumb_shift shift = {0, 0};
  Operand ops[2] = {};
  int jump_addr = 0;
  uint32_t h = 0;

  if (tok == '[')
  {
    is_literal = false;
    skip('[');
    parse_operand(s1, &ops[0]);
    if (tok == ',')
    {
      skip(',');
      parse_operand(s1, &ops[1]);
    }
    if (tok == ',')
    {
      skip(',');
      if (thumb_operand_is_register(ops[1].type))
      {
        shift = asm_parse_optional_shift(s1, 0);
      }
    }
    skip(']');
  }
  else
  {
    asm_expr(s1, &e);
    if (e.sym)
    {
      esym = elfsym(e.sym);
      if (asm_sym_here(esym))
      {
        int aligned_ind = ind & -4;
        jump_addr = e.v + esym->st_value - aligned_ind - 4;
      }
      else
      {
        greloca(cur_text_section, e.sym, ind, R_ARM_THM_PC12, 0);
        jump_addr = e.v;
      }
    }
  }
  h = 0;
  switch (token)
  {
  case TOK_ASM_pld:
  {
    if (is_literal)
      return th_pld_literal(jump_addr);
    if (thumb_operand_is_register(ops[1].type))
    {
      return th_pld_reg(ops[0].reg, ops[1].reg, 0, shift);
    }
    return th_pld_imm(ops[0].reg, 0, ops[1].e.v);
  }
  case TOK_ASM_pli:
  {
    if (is_literal)
      return th_pli_literal(jump_addr);
    if (thumb_operand_is_register(ops[1].type))
    {
      return th_pli_reg(ops[0].reg, ops[1].reg, 0, shift);
    }
    return th_pli_imm(ops[0].reg, 0, ops[1].e.v);
  }
  case TOK_ASM_tbh:
    h = 1;
  case TOK_ASM_tbb:
    return th_tbb(ops[0].reg, ops[1].reg, h);
  }
  return (thumb_opcode){0, 0};
}

static bool thumb_single_memory_transfer_imm_supported(int token)
{
  switch (token)
  {
  case TOK_ASM_ldr:
  case TOK_ASM_ldrb:
  case TOK_ASM_ldrd:
  case TOK_ASM_ldrex:
  case TOK_ASM_ldrh:
  case TOK_ASM_ldrsb:
  case TOK_ASM_ldrsh:
  case TOK_ASM_str:
  case TOK_ASM_strb:
  case TOK_ASM_strd:
  case TOK_ASM_strex:
  case TOK_ASM_strh:
    return true;
  default:
    return false;
  }
}

static thumb_opcode thumb_single_memory_transfer_imm_opcode(int token, uint32_t rt, uint32_t rt2, uint32_t rn, int imm,
                                                            bool op2_minus, bool closed_bracket, int excalm,
                                                            thumb_enforce_encoding encoding)
{
  uint32_t puw = 0x6;
  if (excalm)
    puw = 0x7;
  if (closed_bracket && imm != 0)
    puw = 0x3;
  if (op2_minus || imm < 0)
  {
    puw &= ~(0x2);
    imm = -imm;
  }

  switch (token)
  {
  case TOK_ASM_ldr:
    return th_ldr_imm(rt, rn, imm, puw, encoding);
  case TOK_ASM_ldrb:
    return th_ldrb_imm(rt, rn, imm, puw, encoding);
  case TOK_ASM_ldrd:
    return th_ldrd_imm(rt, rt2, rn, imm, puw);
  case TOK_ASM_ldrex:
    return th_ldrex(rt, rn, imm);
  case TOK_ASM_ldrexb:
    return th_ldrexb(rt, rn);
  case TOK_ASM_ldrexh:
    return th_ldrexh(rt, rn);
  case TOK_ASM_ldrh:
    return th_ldrh_imm(rt, rn, imm, puw, encoding);
  case TOK_ASM_ldrsb:
    return th_ldrsb_imm(rt, rn, imm, puw, encoding);
  case TOK_ASM_ldrsh:
    return th_ldrsh_imm(rt, rn, imm, puw, encoding);
  case TOK_ASM_str:
    return th_str_imm(rt, rn, imm, puw, encoding);
  case TOK_ASM_strb:
    return th_strb_imm(rt, rn, imm, puw, encoding);
  case TOK_ASM_strd:
    return th_strd_imm(rt, rt2, rn, imm, puw);
  case TOK_ASM_strex:
    return th_strex(rt, rt2, rn, imm);
  case TOK_ASM_strexb:
    return th_strexb(rt, rt2, rn);
  case TOK_ASM_strexh:
    return th_strexh(rt, rt2, rn);
  case TOK_ASM_strh:
    return th_strh_imm(rt, rn, imm, puw, encoding);
  }
  return (thumb_opcode){0, 0};
}

static void thumb_single_memory_transfer_opcode(TCCState *s1, int token)
{
  Operand ops[3];
  Operand op2reg = {0};
  bool closed_bracket = false;
  bool op2_minus = false;
  int excalm = 0;
  thumb_shift shift = {0, 0};
  thumb_enforce_encoding encoding = ENFORCE_ENCODING_NONE;

  ops[2] = (Operand){
      .type = OP_IM32,
      .e =
          {
              .v = 0,
              .sym = NULL,
          },
  };
  if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
  {
    encoding = ENFORCE_ENCODING_32BIT;
  }
  parse_operand(s1, &ops[0]);
  if (!thumb_operand_is_register(ops[0].type))
  {
    expect("destination operand must be a register");
  }
  if (tok != ',')
  {
    expect("at least two operands");
  }
  next();
  if (token == TOK_ASM_ldrd || token == TOK_ASM_stlex || token == TOK_ASM_stlexb || token == TOK_ASM_stlexh ||
      token == TOK_ASM_strd || token == TOK_ASM_strex || token == TOK_ASM_strexb || token == TOK_ASM_strexh)
  {
    parse_operand(s1, &op2reg);
    if (!thumb_operand_is_register(op2reg.type))
      expect("second operand must be a register");
    next();
  }
  if (tok != '[')
  {
    /* Literal addressing mode.
       Also support GAS-style: ldr Rt, =expr
       which loads the *value* of expr via an inline literal word.
       This differs from `ldr Rt, label` which loads from memory at `label`.
    */
    if (tok == '=' && token == TOK_ASM_ldr)
    {
      ExprValue e;
      int insn_pos = ind;
      int literal_pos;
      int aligned_insn_pos;
      int jump_addr;
      int branch_pos;
      int literal_end;
      int branch_offset;
      int puw = 0x6;

      next();
      asm_expr(s1, &e);

      /* Emit a 32-bit LDR (literal) so it works for any Rt.
         Place the literal immediately after, aligned to 4 bytes.
       */
      aligned_insn_pos = insn_pos & ~3;
      branch_pos = insn_pos + 4;
      literal_pos = (branch_pos + 4 + 3) & ~3;
      jump_addr = literal_pos - aligned_insn_pos - 4;

      thumb_emit_opcode(th_ldr_imm(ops[0].reg, R_PC, jump_addr, puw, ENFORCE_ENCODING_32BIT));

      /* Emit branch to skip over the inline literal data. */
      literal_end = literal_pos + 4;
      branch_offset = literal_end - (branch_pos + 4);
      thumb_emit_opcode(th_b_t4(branch_offset));

      /* Pad to 4-byte alignment if needed. */
      while (ind < literal_pos)
        gen_le16(0);

      /* Inline literal (with relocation if e.sym is set). */
      gen_expr32(&e);
      return;
    }

    thumb_emit_opcode(thumb_single_memory_transfer_literal_opcode(s1, token, ops[0], op2reg));
    return;
  }
  skip('[');
  parse_operand(s1, &ops[1]);
  if (!thumb_operand_is_register(ops[1].type))
  {
    expect("first source operand must be a register");
  }

  if (tok == ']')
  {
    next();
    closed_bracket = true;
  }

  if (tok == ',')
  {
    next();
    if (tok == '-')
    {
      op2_minus = true;
      next();
    }
    asm_sym_imm_ok = 1;
    parse_operand(s1, &ops[2]);
    asm_sym_imm_ok = 0;
    if (thumb_operand_is_register(ops[2].type))
    {
      if (ops[2].reg == R_PC)
      {
        expect("PC cannot be used as offset register");
      }
      if (tok == ',')
      {
        next();
        shift = asm_parse_optional_shift(s1, 0);
      }
    }
  }
  if (!closed_bracket)
  {
    skip(']');
    if (tok == '!')
    {
      excalm = 1;
      next();
    }
  }

  if (token == TOK_ASM_ldrd)
  {
    if (tok == '!')
    {
      excalm = 1;
      next();
    }
  }
  if (ops[2].e.sym && !thumb_single_memory_transfer_imm_supported(token))
    tcc_error("immediate operand must be a constant, not a symbol");
  switch (token)
  {
  case TOK_ASM_lda:
    thumb_emit_opcode(th_lda(ops[0].reg, ops[1].reg));
    return;
  case TOK_ASM_ldab:
    thumb_emit_opcode(th_ldab(ops[0].reg, ops[1].reg));
    return;
  case TOK_ASM_ldaex:
    thumb_emit_opcode(th_ldaex(ops[0].reg, ops[1].reg));
    return;
  case TOK_ASM_ldaexb:
    thumb_emit_opcode(th_ldaexb(ops[0].reg, ops[1].reg));
    return;
  case TOK_ASM_ldaexh:
    thumb_emit_opcode(th_ldaexh(ops[0].reg, ops[1].reg));
    return;
  case TOK_ASM_ldah:
    thumb_emit_opcode(th_ldah(ops[0].reg, ops[1].reg));
    return;
  case TOK_ASM_ldr:
  case TOK_ASM_ldrb:
  case TOK_ASM_ldrd:
  case TOK_ASM_ldrex:
  case TOK_ASM_ldrexb:
  case TOK_ASM_ldrexh:
  case TOK_ASM_ldrh:
  case TOK_ASM_ldrsb:
  case TOK_ASM_ldrsh:
  case TOK_ASM_str:
  case TOK_ASM_strb:
  case TOK_ASM_strd:
  case TOK_ASM_strex:
  case TOK_ASM_strexb:
  case TOK_ASM_strexh:
  case TOK_ASM_strh:
    if (thumb_operand_is_immediate(ops[2].type))
    {
      if (ops[2].e.sym)
      {
        if (!nocode_wanted)
        {
          AsmImmFixup *f = tcc_malloc(sizeof(AsmImmFixup));
          memset(f, 0, sizeof(*f));
          f->next = asm_imm_fixups;
          asm_imm_fixups = f;
          f->kind = ASM_FIXUP_MEM;
          f->sym_tok = ops[2].e.sym->v;
          f->addend = ops[2].e.v;
          f->sec = cur_text_section;
          f->offset = ind;
          f->token = token;
          f->rt = ops[0].reg;
          f->rt2 = op2reg.reg;
          f->rn = ops[1].reg;
          f->op2_minus = op2_minus;
          f->closed_bracket = closed_bracket;
          f->excalm = excalm;
        }
        thumb_opcode op = thumb_single_memory_transfer_imm_opcode(token, ops[0].reg, op2reg.reg, ops[1].reg,
                                                                  (int)ops[2].e.v, op2_minus, closed_bracket, excalm,
                                                                  ENFORCE_ENCODING_32BIT);
        if (!is_valid_opcode(op))
          tcc_error("instruction cannot be encoded: immediate out of range or invalid operand combination");
        thumb_emit_opcode(op);
        return;
      }
      thumb_emit_opcode(thumb_single_memory_transfer_imm_opcode(token, ops[0].reg, op2reg.reg, ops[1].reg, ops[2].e.v,
                                                                op2_minus, closed_bracket, excalm, encoding));
      return;
    }
    else
    {
      switch (token)
      {
      case TOK_ASM_ldr:
        thumb_emit_opcode(th_ldr_reg(ops[0].reg, ops[1].reg, ops[2].reg, shift, encoding));
        return;
      case TOK_ASM_ldrb:
        thumb_emit_opcode(th_ldrb_reg(ops[0].reg, ops[1].reg, ops[2].reg, shift, encoding));
        return;
      case TOK_ASM_ldrh:
        thumb_emit_opcode(th_ldrh_reg(ops[0].reg, ops[1].reg, ops[2].reg, shift, encoding));
        return;
      case TOK_ASM_ldrsb:
        thumb_emit_opcode(th_ldrsb_reg(ops[0].reg, ops[1].reg, ops[2].reg, shift, encoding));
        return;
      case TOK_ASM_ldrsh:
        thumb_emit_opcode(th_ldrsh_reg(ops[0].reg, ops[1].reg, ops[2].reg, shift, encoding));
        return;
      case TOK_ASM_str:
        thumb_emit_opcode(th_str_reg(ops[0].reg, ops[1].reg, ops[2].reg, shift, encoding));
        return;
      case TOK_ASM_strb:
        thumb_emit_opcode(th_strb_reg(ops[0].reg, ops[1].reg, ops[2].reg, shift, encoding));
        return;
      case TOK_ASM_strh:
        thumb_emit_opcode(th_strh_reg(ops[0].reg, ops[1].reg, ops[2].reg, shift, encoding));
        return;
      }
    }
  case TOK_ASM_ldrbt:
    if (!thumb_operand_is_immediate(ops[2].type))
    {
      expect("third operand must be an immediate");
    }
    thumb_emit_opcode(th_ldrbt(ops[0].reg, ops[1].reg, ops[2].e.v));
    return;
  case TOK_ASM_ldrht:
    if (!thumb_operand_is_immediate(ops[2].type))
    {
      expect("third operand must be an immediate");
    }
    thumb_emit_opcode(th_ldrht(ops[0].reg, ops[1].reg, ops[2].e.v));
    return;
  case TOK_ASM_ldrsbt:
    if (!thumb_operand_is_immediate(ops[2].type))
    {
      expect("third operand must be an immediate");
    }
    thumb_emit_opcode(th_ldrsbt(ops[0].reg, ops[1].reg, ops[2].e.v));
    return;
  case TOK_ASM_ldrsht:
    if (!thumb_operand_is_immediate(ops[2].type))
    {
      expect("third operand must be an immediate");
    }
    thumb_emit_opcode(th_ldrsht(ops[0].reg, ops[1].reg, ops[2].e.v));
    return;
  case TOK_ASM_ldrt:
    if (!thumb_operand_is_immediate(ops[2].type))
    {
      expect("third operand must be an immediate");
    }
    thumb_emit_opcode(th_ldrt(ops[0].reg, ops[1].reg, ops[2].e.v));
    return;
  case TOK_ASM_stl:
    thumb_emit_opcode(th_stl(ops[0].reg, ops[1].reg));
    return;
  case TOK_ASM_stlb:
    thumb_emit_opcode(th_stlb(ops[0].reg, ops[1].reg));
    return;
  case TOK_ASM_stlex:
    thumb_emit_opcode(th_stlex(ops[0].reg, op2reg.reg, ops[1].reg));
    return;
  case TOK_ASM_stlexb:
    thumb_emit_opcode(th_stlexb(ops[0].reg, op2reg.reg, ops[1].reg));
    return;
  case TOK_ASM_stlexh:
    thumb_emit_opcode(th_stlexh(ops[0].reg, op2reg.reg, ops[1].reg));
    return;
  case TOK_ASM_stlh:
    thumb_emit_opcode(th_stlh(ops[0].reg, ops[1].reg));
    return;
  case TOK_ASM_strbt:
    if (!thumb_operand_is_immediate(ops[2].type))
    {
      expect("third operand must be an immediate");
    }
    thumb_emit_opcode(th_strbt(ops[0].reg, ops[1].reg, ops[2].e.v));
    return;
  case TOK_ASM_strht:
    if (!thumb_operand_is_immediate(ops[2].type))
    {
      expect("third operand must be an immediate");
    }
    thumb_emit_opcode(th_strht(ops[0].reg, ops[1].reg, ops[2].e.v));
    return;
  case TOK_ASM_strt:
    if (!thumb_operand_is_immediate(ops[2].type))
    {
      expect("third operand must be an immediate");
    }
    thumb_emit_opcode(th_strt(ops[0].reg, ops[1].reg, ops[2].e.v));
    return;
  };
  return;
}

static void thumb_block_memory_transfer_opcode(TCCState *s1, int token)
{
  bool op0_exclam = false;
  Operand ops[2];
  thumb_enforce_encoding encoding = ENFORCE_ENCODING_NONE;
  parse_operand(s1, &ops[0]);

  if (tok == '!')
  {
    op0_exclam = 1;
    next();
  }

  if (tok == ',')
  {
    next();
    parse_operand(s1, &ops[1]);
  }

  if (!thumb_operand_is_register(ops[0].type))
  {
    expect("destination must be registers");
  }

  if (!thumb_operand_is_registerset(ops[1].type))
  {
    expect("second operand must be a register set");
  }

  if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
  {
    encoding = ENFORCE_ENCODING_32BIT;
  }

  switch (token)
  {
  case TOK_ASM_ldm:
  case TOK_ASM_ldmfd:
  case TOK_ASM_ldmia:
    thumb_emit_opcode(th_ldm(ops[0].reg, ops[1].regset, op0_exclam, encoding));
    break;
  case TOK_ASM_ldmdb:
  case TOK_ASM_ldmea:
    thumb_emit_opcode(th_ldmdb(ops[0].reg, ops[1].regset, op0_exclam));
    break;
  case TOK_ASM_stm:
  case TOK_ASM_stmia:
  case TOK_ASM_stmea:
    thumb_emit_opcode(th_stm(ops[0].reg, ops[1].regset, op0_exclam, encoding));
    break;
  case TOK_ASM_stmdb:
  case TOK_ASM_stmfd:
    thumb_emit_opcode(th_stmdb(ops[0].reg, ops[1].regset, op0_exclam, encoding));
  };
}

static thumb_opcode thumb_pushpop_opcode(TCCState *s1, int token)
{
  Operand op = {};
  parse_operand(s1, &op);

  /* Explicit .w with exactly one register: the T2 register-list form is
   * CONSTRAINED UNPREDICTABLE, gas emits the T3 STR/LDR writeback form. */
  const uint32_t single = op.regset & (op.regset - 1) ? 0 : op.regset;
  const int wide = THUMB_HAS_WIDE_QUALIFIER_FROM_STATE();
  switch (token)
  {
  case TOK_ASM_pop:
    if (wide && single && !(single & (1u << R_PC)))
      return th_ldr_imm((uint32_t)__builtin_ctz(single), R_SP, 4, 3, ENFORCE_ENCODING_32BIT);
    if (wide)
      return th_ldm(R_SP, op.regset, 1, ENFORCE_ENCODING_32BIT);
    return th_pop(op.regset);
  case TOK_ASM_push:
    if (wide && single && !(single & (1u << R_PC)))
      return th_str_imm((uint32_t)__builtin_ctz(single), R_SP, 4, 5, ENFORCE_ENCODING_32BIT);
    if (wide)
      return th_stmdb(R_SP, op.regset, 1, ENFORCE_ENCODING_32BIT);
    return th_push(op.regset);
  }
  return (thumb_opcode){0, 0};
}

static thumb_opcode thumb_vpushvpop_opcode(TCCState *s1, int token)
{
  int is_doubleword = 0;
  Operand op = {};
  parse_operand(s1, &op);
  is_doubleword = op.type == OP_VREGSETD32;

  switch (token)
  {
  case TOK_ASM_vpop:
    return th_vpop(op.regset, is_doubleword);
  case TOK_ASM_vpush:
    return th_vpush(op.regset, is_doubleword);
  }
  return (thumb_opcode){0, 0};
}

/* vldm/vstm{ia,db} Rn{!}, {s../d..} -- context switches save s16-s31 this way. */
static thumb_opcode thumb_vldmstm_opcode(TCCState *s1, int token)
{
  Operand ops[2] = {};
  int writeback = 0;
  parse_operand(s1, &ops[0]);
  if (tok == '!')
  {
    writeback = 1;
    next();
  }
  skip(',');
  parse_operand(s1, &ops[1]);
  if (!thumb_operand_is_register(ops[0].type))
    expect("base register");
  if (ops[1].type != OP_VREGSETS32 && ops[1].type != OP_VREGSETD32)
    expect("floating-point register list");
  int load = token == TOK_ASM_vldm || token == TOK_ASM_vldmia || token == TOK_ASM_vldmdb;
  int db = token == TOK_ASM_vldmdb || token == TOK_ASM_vstmdb;
  if (db && !writeback)
    expect("'!' (decrement-before needs writeback)");
  return th_vldmstm(load, db, ops[0].reg, writeback, ops[1].regset, ops[1].type == OP_VREGSETD32);
}

/* vldr / vstr Sd|Dd, [Rn{, #±imm}] -- the immediate is a multiple of 4 and
 * |imm| <= 1020 (th_vldr / th_vstr pre-scale it into imm8).  Size comes from
 * the register: s -> single (f32), d -> double (f64); an explicit .f32/.f64
 * suffix is accepted and ignored.  The "=label" / PC-relative forms of GNU as
 * are not implemented (the report lists them as optional). */
static thumb_opcode thumb_vldr_vstr_opcode(TCCState *s1, int is_load)
{
  // Skip suffix tokens if present (e.g., "vldr.f32" splits into "vldr", ".", "f32")
  if (tok == '.')
  {
    next(); // skip the dot
    next(); // skip the suffix
  }

  Operand vd_op = {}, rn_op = {}, imm_op = {};
  parse_operand(s1, &vd_op);
  if (vd_op.type != OP_VREG32 && vd_op.type != OP_VREG64)
    expect("VFP s or d register");
  if (tok != ',')
    expect("comma after the VFP register");
  next();
  if (tok != '[')
    expect("'[' (vldr/vstr take [Rn{, #imm}])");
  skip('[');
  parse_operand(s1, &rn_op);
  if (!thumb_operand_is_register(rn_op.type) || rn_op.reg == R_PC)
    expect("base register");

  int32_t offset = 0;
  if (tok == ',')
  {
    next();
    int neg = 0;
    if (tok == '-')
    {
      neg = 1;
      next();
    }
    else if (tok == '+')
      next();
    parse_operand(s1, &imm_op);
    if (!thumb_operand_is_immediate(imm_op.type) || imm_op.e.sym != NULL)
      expect("constant offset");
    offset = neg ? -(int32_t)imm_op.e.v : (int32_t)imm_op.e.v;
    if (offset % 4 != 0 || offset < -1020 || offset > 1020)
      tcc_error("vldr/vstr offset %d is not a multiple of 4 in [-1020, 1020]", offset);
  }
  skip(']');

  uint32_t is_double = vd_op.type == OP_VREG64;
  return is_load ? th_vldr(vd_op.reg, rn_op.reg, offset, is_double)
                 : th_vstr(vd_op.reg, rn_op.reg, offset, is_double);
}

static uint32_t thumb_vfp_size_from_token_str(const char *token_str)
{
  return (token_str && strstr(token_str, ".f64")) ? 1 : 0;
}

static void thumb_vfp_expect_operand(const Operand *op, uint32_t sz, const char *what)
{
  const bool is_double = sz != 0;
  const bool matches = (is_double && op->type == OP_VREG64) || (!is_double && op->type == OP_VREG32);
  if (!matches)
  {
    tcc_error("expected %s VFP %s register", what, is_double ? "d" : "s");
  }
}

static thumb_opcode thumb_vfp_arith_opcode(TCCState *s1, int token, const char *orig_token_str)
{
  // Skip suffix tokens if present (e.g., "vadd.f32" splits into "vadd", ".", "f32")
  if (tok == '.')
  {
    next(); // skip the dot
    next(); // skip the suffix (f32 or f64)
  }

  Operand ops[3] = {};
  const int nb_ops = process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops);
  const uint32_t sz = thumb_vfp_size_from_token_str(orig_token_str);
  const bool is_unary = (orig_token_str && (strncmp(orig_token_str, "vneg", 4) == 0 || strncmp(orig_token_str, "vabs", 4) == 0 ||
                                            strncmp(orig_token_str, "vsqrt", 4) == 0));
  const int needed = is_unary ? 2 : 3;

  if (nb_ops != needed)
  {
    expect(is_unary ? "two operands" : "three operands");
  }

  thumb_vfp_expect_operand(&ops[0], sz, "destination");
  thumb_vfp_expect_operand(&ops[1], sz, is_unary ? "source" : "operand");
  if (!is_unary)
  {
    thumb_vfp_expect_operand(&ops[2], sz, "operand");
  }

  if (orig_token_str && strncmp(orig_token_str, "vadd", 4) == 0)
    return th_vadd_f(ops[0].reg, ops[1].reg, ops[2].reg, sz);
  if (orig_token_str && strncmp(orig_token_str, "vsub", 4) == 0)
    return th_vsub_f(ops[0].reg, ops[1].reg, ops[2].reg, sz);
  if (orig_token_str && strncmp(orig_token_str, "vmul", 4) == 0)
    return th_vmul_f(ops[0].reg, ops[1].reg, ops[2].reg, sz);
  if (orig_token_str && strncmp(orig_token_str, "vdiv", 4) == 0)
    return th_vdiv_f(ops[0].reg, ops[1].reg, ops[2].reg, sz);
  if (orig_token_str && strncmp(orig_token_str, "vneg", 4) == 0)
    return th_vneg_f(ops[0].reg, ops[1].reg, sz);
  if (orig_token_str && strncmp(orig_token_str, "vabs", 4) == 0)
    return th_vabs_f(ops[0].reg, ops[1].reg, sz);
  if (orig_token_str && strncmp(orig_token_str, "vsqrt", 4) == 0)
    return th_vsqrt_f(ops[0].reg, ops[1].reg, sz);

  tcc_error("unsupported VFP instruction '%s'", orig_token_str ? orig_token_str : "(null)");
  return (thumb_opcode){0, 0};
}

/* Encode a floating-point constant as an 8-bit VFPExpandImm value:
 * +/- (16..31) / 16 * 2^(-3..4).  Returns 1 on success. */
static int vfp_encode_imm(double val, uint8_t *out_imm8)
{
  uint64_t bits;
  memcpy(&bits, &val, sizeof(bits));
  uint32_t sign = (uint32_t)(bits >> 63);
  int exp = (int)((bits >> 52) & 0x7ffu) - 1023;
  uint64_t mant = bits & ((1ULL << 52) - 1);
  if (exp < -3 || exp > 4)
    return 0;
  if ((mant & ((1ULL << 48) - 1)) != 0)
    return 0;
  uint32_t exp_bits = (exp >= 1) ? (uint32_t)(exp - 1) : (uint32_t)(4 | (exp + 3));
  uint32_t mant4 = (uint32_t)(mant >> 48);
  *out_imm8 = (uint8_t)((sign << 7) | (exp_bits << 4) | mant4);
  return 1;
}

static thumb_opcode thumb_vmov_opcode(TCCState *s1, int token, const char *orig_token_str)
{
  /* The suffix is part of the mnemonic token ("vmov.f32"), or follows it. */
  char suffix[8] = "";
  const char *dot = strchr(orig_token_str, '.');
  if (dot)
    pstrcpy(suffix, sizeof(suffix), dot + 1);
  if (tok == '.')
  {
    next(); // skip the dot
    pstrcpy(suffix, sizeof(suffix), tok == TOK_PPNUM ? tokc.str.data : get_tok_str(tok, &tokc));
    next(); // skip the suffix
  }
  if (suffix[0] && strcmp(suffix, "f32") && strcmp(suffix, "f64") && strcmp(suffix, "32"))
    tcc_error("vmov: unsupported suffix '.%s'", suffix);

  Operand ops[4] = {};
  int nb_ops = 0;

  if (!parse_operand(s1, &ops[0]))
    expect("two to four operands");
  nb_ops = 1;

  if (tok != ',')
    expect("two to four operands");
  next(); // skip ','

  /* Immediate form: vmov.f32 sN, #imm or vmov.f64 dN, #imm.  Must be read
   * before parse_operand/asm_expr, which rejects floating literals. */
  if (tok == '#')
  {
    int neg = 0;
    next(); // skip '#'
    if (tok == '-')
    {
      neg = 1;
      next();
    }
    else if (tok == '+')
    {
      next();
    }
    if (tok != TOK_PPNUM)
      tcc_error("vmov: expected floating-point immediate");
    char *endp = NULL;
    double val = strtod(tokc.str.data, &endp);
    if (!endp || endp == tokc.str.data || *endp != '\0')
      tcc_error("vmov: invalid floating-point immediate '%s'", tokc.str.data);
    if (neg)
      val = -val;
    next();

    if (ops[0].type != OP_VREG32 && ops[0].type != OP_VREG64)
      tcc_error("vmov: immediate form requires a VFP destination register");
    if ((!strcmp(suffix, "f64") && ops[0].type != OP_VREG64) ||
        (!strcmp(suffix, "f32") && ops[0].type != OP_VREG32))
      tcc_error("vmov: suffix '.%s' does not match the register", suffix);

    uint8_t imm8 = 0;
    if (!vfp_encode_imm(val, &imm8))
      tcc_error("vmov: immediate constant cannot be encoded");
    return th_vmov_imm(ops[0].reg, imm8, ops[0].type == OP_VREG64);
  }

  while (nb_ops < 4)
  {
    if (!parse_operand(s1, &ops[nb_ops]))
      expect("operand");
    nb_ops++;
    if (tok != ',')
      break;
    next(); // skip ','
  }

  if (nb_ops < 2 || nb_ops > 4)
  {
    expect("two to four operands");
  }

  /* As GAS: .f64 takes no S register, .f32 does not move D to D. */
  if ((!strcmp(suffix, "f64") && (ops[0].type == OP_VREG32 || ops[1].type == OP_VREG32)) ||
      (!strcmp(suffix, "f32") && ops[0].type == OP_VREG64 && ops[1].type == OP_VREG64))
    tcc_error("vmov: suffix '.%s' does not match the registers", suffix);

  // Four operands: vmov s0, s1, r0, r1 or vmov r0, r1, s0, s1
  if (nb_ops == 4)
  {
    if (ops[0].type == OP_VREG32 && ops[1].type == OP_VREG32 &&
        thumb_operand_is_register(ops[2].type) && thumb_operand_is_register(ops[3].type))
    {
      if (ops[1].reg != ops[0].reg + 1 || ops[0].reg >= 31)
        tcc_error("vmov: single-precision register pair must be consecutive");
      return th_vmov_2gp_2sp(ops[2].reg, ops[3].reg, ops[0].reg, 0 /* to VFP registers */);
    }
    if (thumb_operand_is_register(ops[0].type) && thumb_operand_is_register(ops[1].type) &&
        ops[2].type == OP_VREG32 && ops[3].type == OP_VREG32)
    {
      if (ops[3].reg != ops[2].reg + 1 || ops[2].reg >= 31)
        tcc_error("vmov: single-precision register pair must be consecutive");
      return th_vmov_2gp_2sp(ops[0].reg, ops[1].reg, ops[2].reg, 1 /* to ARM registers */);
    }
    tcc_error("unsupported four-operand combination for vmov");
    return (thumb_opcode){0, 0};
  }

  // Three operands: vmov d0, r0, r1 or vmov r0, r1, d0
  if (nb_ops == 3)
  {
    // vmov d0, r0, r1 - Move two GP registers to double-precision register
    if (ops[0].type == OP_VREG64 && thumb_operand_is_register(ops[1].type) && thumb_operand_is_register(ops[2].type))
    {
      return th_vmov_2gp_dp(ops[1].reg, ops[2].reg, ops[0].reg, 0 /* to VFP register */);
    }
    // vmov r0, r1, d0 - Move double-precision register to two GP registers
    if (thumb_operand_is_register(ops[0].type) && thumb_operand_is_register(ops[1].type) && ops[2].type == OP_VREG64)
    {
      return th_vmov_2gp_dp(ops[0].reg, ops[1].reg, ops[2].reg, 1 /* to ARM registers */);
    }
    tcc_error("unsupported three-operand combination for vmov");
    return (thumb_opcode){0, 0};
  }

  // VFP register to VFP register moves
  if (ops[0].type == OP_VREG32 && ops[1].type == OP_VREG32)
  {
    return th_vmov_register(ops[0].reg, ops[1].reg, 0);
  }
  if (ops[0].type == OP_VREG64 && ops[1].type == OP_VREG64)
  {
    return th_vmov_register(ops[0].reg, ops[1].reg, 1);
  }

  // General-purpose register <-> single-precision register moves
  if (thumb_operand_is_register(ops[0].type) && ops[1].type == OP_VREG32)
  {
    return th_vmov_gp_sp(ops[0].reg, ops[1].reg, 1 /* to ARM register */);
  }
  if (ops[0].type == OP_VREG32 && thumb_operand_is_register(ops[1].type))
  {
    return th_vmov_gp_sp(ops[1].reg, ops[0].reg, 0 /* to VFP register */);
  }

  tcc_error("unsupported operand combination for vmov");
  return (thumb_opcode){0, 0};
}

static thumb_opcode thumb_vcmp_opcode(TCCState *s1, int token, const char *orig_token_str)
{
  /* vcmpe is the signalling form of vcmp (E bit in the encoding).  Test the
     mnemonic with the condition code removed, the way thumb_parse_token_suffix
     splits it: vcmpeq is vcmp + eq, vcmpeeq is vcmpe + eq. */
  char base_buf[32];
  const int is_signalling = orig_token_str &&
      get_base_instruction_name(orig_token_str, base_buf, sizeof(base_buf)) == 5 &&
      strncmp(base_buf, "vcmpe", 5) == 0;

  // Skip suffix tokens if present (e.g., "vcmp.f32" splits into "vcmp", ".", "f32")
  if (tok == '.')
  {
    next(); // skip the dot
    next(); // skip the suffix (f32 or f64)
  }

  Operand ops[2] = {};
  const uint32_t sz = thumb_vfp_size_from_token_str(orig_token_str);

  if (!parse_operand(s1, &ops[0]) || tok != ',')
  {
    expect("two operands");
  }
  next(); // skip ','

  /* Compare-with-zero form: "vcmp{.f32|.f64} Sd, #0" / "#0.0" selects the
   * opcode2 = 0101 encoding (GNU as assembles both to eeb5 0a40).  The float
   * literal "#0.0" must be recognised before asm_expr, which rejects it as
   * "invalid number syntax", and "#0" before the VFP register check below,
   * which would reject any immediate. */
  if (tok == '#')
  {
    next(); // skip '#'
    if (tok != TOK_PPNUM || (strcmp(tokc.str.data, "0") != 0 && strcmp(tokc.str.data, "0.0") != 0))
    {
      tcc_error("vcmp: immediate operand must be #0 or #0.0");
    }
    next();
    thumb_vfp_expect_operand(&ops[0], sz, "destination");
    return th_vcmp_zero_f(ops[0].reg, sz);
  }

  if (!parse_operand(s1, &ops[1]))
  {
    expect("two operands");
  }

  thumb_vfp_expect_operand(&ops[0], sz, "destination");
  thumb_vfp_expect_operand(&ops[1], sz, "source");

  return th_vcmp_f(ops[0].reg, ops[1].reg, sz, is_signalling);
}

static thumb_opcode thumb_vmrs_opcode(TCCState *s1, int token)
{
  // Skip suffix tokens if present
  if (tok == '.')
  {
    next(); // skip the dot
    next(); // skip the suffix
  }

  /* APSR_nzcv, in either case: Rt = 15, the flags of the last vcmp */
  int to_flags = 0;
  if (tok >= TOK_IDENT && !TOK_HAS_VALUE(tok))
  {
    const char *first = get_tok_str(tok, NULL);
    to_flags = !strcmp(first, "APSR_nzcv") || !strcmp(first, "apsr_nzcv");
  }
  Operand op1 = {};
  if (to_flags)
    next();
  else
    parse_operand(s1, &op1);

  if (tok != ',')
  {
    expect("comma");
  }
  next(); // skip ','

  // VMRS rt, fpscr: move FP status register to ARM register
  if (!to_flags && (!thumb_operand_is_register(op1.type) || op1.reg == 13 || op1.reg > 14))
  {
    tcc_error("vmrs: first operand must be APSR_nzcv or a general-purpose register (not sp or pc)");
  }

  // Check for fpscr as second operand
  const char *second_operand = tok >= TOK_IDENT && !TOK_HAS_VALUE(tok) ? get_tok_str(tok, NULL) : "";
  if (strcmp(second_operand, "fpscr") != 0)
  {
    tcc_error("vmrs: second operand must be fpscr");
  }
  next(); // skip 'fpscr'

  // Use the opcode helper function
  const uint32_t rt = to_flags ? 15 : op1.reg;
  return th_vmrs(rt);
}

/* VMSR fpscr, rt: an ARM register to the FP status register */
static thumb_opcode thumb_vmsr_opcode(TCCState *s1)
{
  Operand op = {};
  if (tok < TOK_IDENT || TOK_HAS_VALUE(tok) || strcmp(get_tok_str(tok, NULL), "fpscr") != 0)
    tcc_error("vmsr: first operand must be fpscr");
  next();
  if (tok != ',')
    expect("comma");
  next();
  parse_operand(s1, &op);
  if (!thumb_operand_is_register(op.type) || op.reg > 14 || op.reg == 13)
    tcc_error("vmsr: second operand must be a general-purpose register (not sp or pc)");
  return th_vmsr(op.reg);
}

/* ═══════════════════════════════════════════════════════════════════
 *  Coprocessor access: cdp/cdp2, mcr/mcr2, mrc/mrc2, mcrr/mcrr2, mrrc/mrrc2
 *
 *    cdp{2}  pN, #opc1, CRd, CRn, CRm, #opc2
 *    mcr{2}  pN, #opc1, Rt,  CRn, CRm, #opc2
 *    mrc{2}  pN, #opc1, Rt,  CRn, CRm, #opc2
 *    mcrr{2} pN, #opc1, Rt,  Rt2, CRm
 *    mrrc{2} pN, #opc1, Rt,  Rt2, CRm
 *
 *  GNU as accepts the opc1/opc2 fields with or without a leading '#', and
 *  writes opc2 as `{N}` when disassembling; parse_operand already treats a
 *  bare integer and a '#'-prefixed one identically.
 * ═══════════════════════════════════════════════════════════════════ */

static uint32_t thumb_coproc_operand_imm(TCCState *s1, const char *mnemonic, const char *what, uint32_t max)
{
  Operand op = {};
  parse_operand(s1, &op);
  if (!thumb_operand_is_immediate(op.type) || op.e.sym)
    tcc_error("%s: %s must be an immediate", mnemonic, what);
  if (op.e.v > max)
    tcc_error("%s: %s must be in range 0..%u", mnemonic, what, max);
  return op.e.v;
}

static uint32_t thumb_coproc_operand_reg(TCCState *s1, const char *mnemonic, const char *what, uint32_t want_type)
{
  Operand op = {};
  parse_operand(s1, &op);
  if (op.type != want_type)
    tcc_error("%s: %s has the wrong operand kind", mnemonic, what);
  return op.reg;
}

static void thumb_coproc_comma(const char *mnemonic)
{
  if (tok != ',')
    tcc_error("%s: expected ','", mnemonic);
  next();
}

static thumb_opcode thumb_coproc_opcode(TCCState *s1, int token)
{
  const char *mnemonic = get_tok_str(token, NULL);
  const int two = (token == TOK_ASM_cdp2 || token == TOK_ASM_mcr2 || token == TOK_ASM_mrc2 ||
                   token == TOK_ASM_mcrr2 || token == TOK_ASM_mrrc2);
  const int is_cdp = (token == TOK_ASM_cdp || token == TOK_ASM_cdp2);
  const int is_pair = (token == TOK_ASM_mcrr || token == TOK_ASM_mcrr2 || token == TOK_ASM_mrrc ||
                       token == TOK_ASM_mrrc2);

  /* opc1 is 4 bits on CDP/MCRR/MRRC but only 3 on MCR/MRC. */
  const uint32_t opc1_max = (is_cdp || is_pair) ? 15 : 7;

  uint32_t coproc = thumb_coproc_operand_reg(s1, mnemonic, "coprocessor number", OP_COPROC);
  thumb_coproc_comma(mnemonic);
  uint32_t opc1 = thumb_coproc_operand_imm(s1, mnemonic, "opc1", opc1_max);
  thumb_coproc_comma(mnemonic);

  if (is_pair)
  {
    uint32_t rt = thumb_coproc_operand_reg(s1, mnemonic, "Rt", OP_REG32);
    thumb_coproc_comma(mnemonic);
    uint32_t rt2 = thumb_coproc_operand_reg(s1, mnemonic, "Rt2", OP_REG32);
    thumb_coproc_comma(mnemonic);
    uint32_t crm = thumb_coproc_operand_reg(s1, mnemonic, "CRm", OP_CREG);

    if (token == TOK_ASM_mcrr || token == TOK_ASM_mcrr2)
      return th_mcrr(coproc, opc1, rt, rt2, crm, two);
    return th_mrrc(coproc, opc1, rt, rt2, crm, two);
  }

  /* CDP takes a coprocessor register as its destination, MCR/MRC a core one. */
  uint32_t rd = thumb_coproc_operand_reg(s1, mnemonic, is_cdp ? "CRd" : "Rt", is_cdp ? OP_CREG : OP_REG32);
  thumb_coproc_comma(mnemonic);
  uint32_t crn = thumb_coproc_operand_reg(s1, mnemonic, "CRn", OP_CREG);
  thumb_coproc_comma(mnemonic);
  uint32_t crm = thumb_coproc_operand_reg(s1, mnemonic, "CRm", OP_CREG);

  /* opc2 defaults to 0 when omitted, matching GNU as. */
  uint32_t opc2 = 0;
  if (tok == ',')
  {
    next();
    opc2 = thumb_coproc_operand_imm(s1, mnemonic, "opc2", 7);
  }

  if (is_cdp)
    return th_cdp(coproc, opc1, rd, crn, crm, opc2, two);
  if (token == TOK_ASM_mcr || token == TOK_ASM_mcr2)
    return th_mcr(coproc, opc1, rd, crn, crm, opc2, two);
  return th_mrc(coproc, opc1, rd, crn, crm, opc2, two);
}

/* The parts of a vcvt mnemonic: "vcvt", an optional mode letter, an optional
 * condition code, then the two conversion types -- "vcvt.f32.s32",
 * "vcvtb.f32.f16", "vcvtreq.s32.f32".  The mode letter is an ARMv8
 * directed-rounding letter (r,a,n,p,m) or the half-precision direction letter
 * (b,t).  A condition code is not part of the encoding: a T32 VFP instruction
 * carries no condition field -- inside an IT block it executes per the IT
 * condition (docs/bugs/asm-conditional-vcvt-rejected.md). */
typedef struct
{
  char mode; /* 0 = none, else one of "ranpm" or "bt" */
  char dest_type[16];
  char src_type[16];
} vcvt_form;

static void thumb_parse_vcvt_mnemonic(const char *token_str, vcvt_form *form)
{
  const char *dot1 = strchr(token_str, '.');
  const char *dot2 = dot1 ? strchr(dot1 + 1, '.') : NULL;
  if (!dot2 || (dot1 - token_str) < 4)
    tcc_error("unsupported VFP instruction '%s'", token_str);

  /* "vcvt" + cond, or "vcvt" + mode + cond: the condition code is the last two
   * letters before the '.'.  Only the FPSCR rounding mode 'r' and the
   * half-precision directions 'b'/'t' may carry a condition; the ARMv8
   * directed-rounding modes may not. */
  size_t len = (size_t)((dot1 - token_str) - 4);
  if (len == 2 || len == 3)
  {
    for (const cond_name_entry_t *e = cond_names; e->name; e++)
    {
      if (strncmp(token_str + 4 + len - 2, e->name, 2) == 0)
      {
        if (len == 3 && !strchr("rbt", token_str[4]))
          tcc_error("unsupported VFP instruction '%s'", token_str);
        len -= 2;
        break;
      }
    }
  }
  if (len == 1)
    form->mode = token_str[4];
  else if (len != 0)
    tcc_error("unsupported VFP instruction '%s'", token_str);

  const int dlen = (int)(dot2 - dot1 - 1);
  if (dlen <= 0 || dlen >= (int)sizeof(form->dest_type))
    tcc_error("unsupported VFP instruction '%s'", token_str);
  memcpy(form->dest_type, dot1 + 1, (size_t)dlen);
  form->dest_type[dlen] = '\0';

  strncpy(form->src_type, dot2 + 1, sizeof(form->src_type) - 1);
  form->src_type[sizeof(form->src_type) - 1] = '\0';
}

/* The fixed-point vcvt forms, and the direction opcode each one's encoding
 * carries in bits 19-16. */
static const struct
{
  const char *dest_type;
  const char *src_type;
  uint32_t opc;
} vcvt_fixed_forms[] = {
    {"f32", "s32", 0xa},
    {"f32", "u32", 0xb},
    {"s32", "f32", 0xe},
    {"u32", "f32", 0xf},
};

static thumb_opcode thumb_vcvt_opcode(TCCState *s1, int token, const char *orig_token_str)
{
  // VCVT instruction for floating-point conversions
  // Syntax: vcvt.<dest_type>.<src_type> dest, src
  //         vcvt{b,t}.<dest_type>.<src_type> Sd, Sm        (half precision)
  //         vcvt.<dest_type>.<src_type> Sd, Sd, #imm       (fixed point)
  // Examples: vcvt.s32.f32 (float to signed int), vcvt.f32.s32 (signed int to
  // float), vcvtb.f32.f16 (binary16 to float), vcvt.f32.s32 s0, s0, #2 (fixed
  // point: 10 becomes 10 * 2^-2).

  vcvt_form form = {0};
  if (orig_token_str)
    thumb_parse_vcvt_mnemonic(orig_token_str, &form);

  Operand ops[3] = {};
  const int nb_ops = process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops);

  if (nb_ops < 2 || nb_ops > 3)
  {
    expect("two or three operands");
  }

  // Extract source and destination register numbers
  const uint32_t vd = ops[0].reg; // destination
  const uint32_t vm = ops[1].reg; // source

  /* Half precision (FPv5-SP): a binary16 value lives in either the low ('b')
   * or high ('t') 16 bits of an S register, so both operands are S registers
   * and both directions support both 'b' and 't'. */
  if (strcmp(form.src_type, "f16") == 0 || strcmp(form.dest_type, "f16") == 0)
  {
    const bool to_half = strcmp(form.dest_type, "f16") == 0;
    if (nb_ops != 2 || (form.mode != 'b' && form.mode != 't') ||
        strcmp(to_half ? form.src_type : form.dest_type, "f32") != 0)
    {
      tcc_error("unsupported VFP instruction '%s'", orig_token_str);
    }
    thumb_vfp_expect_operand(&ops[0], 0, "destination");
    thumb_vfp_expect_operand(&ops[1], 0, "source");
    const uint32_t top = (form.mode == 't') ? 1u : 0u;
    return to_half ? th_vcvt_single_to_half(vd, vm, top) : th_vcvt_half_to_single(vd, vm, top);
  }

  /* Fixed point: the encoding has no room for a second register -- the one S
   * register is both the source and the destination -- and no rounding-mode
   * variant, so the plain mnemonic is the only one that takes the immediate. */
  if (nb_ops == 3)
  {
    uint32_t opc = 0;
    bool fixed = false;
    for (size_t i = 0; i < sizeof(vcvt_fixed_forms) / sizeof(vcvt_fixed_forms[0]); i++)
    {
      if (strcmp(form.dest_type, vcvt_fixed_forms[i].dest_type) == 0 &&
          strcmp(form.src_type, vcvt_fixed_forms[i].src_type) == 0)
      {
        opc = vcvt_fixed_forms[i].opc;
        fixed = true;
        break;
      }
    }
    if (!fixed || form.mode)
    {
      tcc_error("unsupported VFP instruction '%s'", orig_token_str);
    }
    thumb_vfp_expect_operand(&ops[0], 0, "destination");
    thumb_vfp_expect_operand(&ops[1], 0, "source");
    if (vd != vm)
    {
      tcc_error("vcvt: the fixed-point form uses one register as both source and destination");
    }
    if (!thumb_operand_is_immediate(ops[2].type) || ops[2].e.sym)
    {
      tcc_error("vcvt: the binary point must be an immediate");
    }
    if (ops[2].e.v < 1 || ops[2].e.v > 32)
    {
      tcc_error("vcvt: the binary point must be in range 1..32");
    }
    return th_vcvt_fixed(vd, opc, (uint32_t)ops[2].e.v);
  }

  // Use the centralized helper function for vcvt conversions
  thumb_opcode result = th_vcvt_convert(vd, vm, form.dest_type, form.src_type);

  if (result.size == 0)
  {
    tcc_error("vcvt: unsupported conversion from %s to %s", form.src_type, form.dest_type);
  }

  /* Rounding-mode variants: vcvt{r,a,n,p,m}{cond}.{s32,u32}.{f32,f64}. */
  if (form.mode)
  {
    const int to_int = (strcmp(form.dest_type, "s32") == 0 || strcmp(form.dest_type, "u32") == 0);
    const int is_signed = (strcmp(form.dest_type, "s32") == 0);
    if (!to_int || !strchr("ranpm", form.mode))
    {
      tcc_error("unsupported VFP instruction '%s'", orig_token_str);
    }
    if (form.mode == 'r')
    {
      /* use FPSCR rounding mode: op bit (7) cleared */
      result.opcode &= ~(1u << 7);
    }
    else
    {
      /* ARMv8 directed rounding: 1111 1110 1111 1 D 11 RM Vd 101 sz op 1 M 0 Vm; op = signed.
       * The rewrite replaces the fixed upper bits and the RM field but must keep the D bit
       * (bit 22, the LSB of the destination S register) that th_vcvt_convert already encoded:
       * clearing it would send every odd destination to the preceding even register
       * (docs/bugs/asm-vcvt-directed-rounding-drops-d-bit.md). */
      const uint32_t rm = (form.mode == 'a') ? 0 : (form.mode == 'n') ? 1 : (form.mode == 'p') ? 2 : 3;
      result.opcode = (result.opcode & 0x0040ff7fu) | 0xfebc0000u | (rm << 16) |
                      (is_signed ? (1u << 7) : 0u);
    }
  }

  return result;
}

static thumb_opcode thumb_ssat_opcode(TCCState *s1, int token)
{
  Operand ops[3];
  thumb_shift shift = {0, 0};
  if (process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops) < 3)
    expect("three operands");

  shift = asm_parse_optional_shift(s1, 0);
  if (shift.type == THUMB_SHIFT_NONE)
  {
    shift.type = THUMB_SHIFT_LSL;
    shift.value = 0;
  }
  /* GNU as assembles `ssat Rd, #imm, Rn, asr #0` as plain `ssat Rd, #imm,
     Rn`: sh=1 with a zero shift field is the SSAT16/USAT16 encoding, not an
     arithmetic shift by zero, so fold asr #0 into lsl #0 as GNU as does. */
  if (shift.type == THUMB_SHIFT_ASR && shift.mode == THUMB_SHIFT_IMMEDIATE && shift.value == 0)
  {
    shift.type = THUMB_SHIFT_LSL;
    shift.value = 0;
  }
  /* The encoder masks the saturation immediate and the shift amount into
     their encoding fields with no range check, so out-of-range operands wrap
     into another valid instruction (ssat #0 -> ssat #32, usat #32 -> usat #0,
     lsl/asr #32 -> lsl/asr #0, ...).  GNU as rejects them. */
  if (shift.mode == THUMB_SHIFT_IMMEDIATE && shift.value > 31 &&
      (shift.type == THUMB_SHIFT_LSL || shift.type == THUMB_SHIFT_ASR))
    tcc_error("%s: shift amount out of range: lsl takes #0..#31, asr takes #1..#31",
              get_tok_str(token, NULL));
  if (thumb_operand_is_immediate(ops[1].type))
  {
    int64_t sat = (int64_t)ops[1].e.v;
    if (token == TOK_ASM_ssat && (sat < 1 || sat > 32))
      tcc_error("%s: saturation immediate out of range: #1..#32", get_tok_str(token, NULL));
    if (token == TOK_ASM_usat && (sat < 0 || sat > 31))
      tcc_error("%s: saturation immediate out of range: #0..#31", get_tok_str(token, NULL));
  }
  /* GNU as rejects SP and PC in either register operand of ssat/usat. */
  if ((thumb_operand_is_register(ops[0].type) && (ops[0].reg == R_SP || ops[0].reg == R_PC)) ||
      (thumb_operand_is_register(ops[2].type) && (ops[2].reg == R_SP || ops[2].reg == R_PC)))
    tcc_error("%s: register operand must not be sp or pc", get_tok_str(token, NULL));

  switch (token)
  {
  case TOK_ASM_ssat:
    return th_ssat(ops[0].reg, ops[1].e.v, ops[2].reg, shift);
  case TOK_ASM_usat:
    return th_usat(ops[0].reg, ops[1].e.v, ops[2].reg, shift);
  }
  return (thumb_opcode){0, 0};
}

static thumb_opcode thumb_tt(TCCState *s1, int token)
{
  Operand ops[2];
  int nb_ops;
  uint32_t a = 0;
  uint32_t t = 0;

  nb_ops = process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops);

  if (nb_ops < 2)
  {
    expect("two operands");
    return (thumb_opcode){0, 0};
  }

  switch (token)
  {
  case TOK_ASM_tta:
    a = 1;
    break;
  case TOK_ASM_ttat:
    a = 1;
    t = 1;
    break;
  case TOK_ASM_ttt:
    t = 1;
    break;
  }
  return th_tt(ops[0].reg, ops[1].reg, a, t);
}

static thumb_opcode thumb_bitmanipulation_opcode(TCCState *s1, int token)
{
  Operand ops[4];
  int nb_ops;
  nb_ops = process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops);

  if (nb_ops < 4)
  {
    expect("four operands");
    return (thumb_opcode){0, 0};
  }

  if (!thumb_operand_is_register(ops[0].type) || !thumb_operand_is_register(ops[1].type))
  {
    expect("first two operands must be registers");
  }

  if (!thumb_operand_is_immediate(ops[2].type) || !thumb_operand_is_immediate(ops[3].type))
  {
    expect("last two operands must be immediates");
  }

  /* the bit-field must lie in the register: 0 <= lsb <= 31, 1 <= width, lsb + width <= 32
     (the encoder masks them into 5-bit fields, so #33 became #1) */
  if (ops[2].e.v < 0 || ops[2].e.v > 31 || ops[3].e.v < 1 || ops[2].e.v + ops[3].e.v > 32)
    tcc_error("bit-field extends past the end of the register (lsb %lld, width %lld)", (long long)ops[2].e.v,
              (long long)ops[3].e.v);

  switch (token)
  {
  case TOK_ASM_bfi:
    return th_bfi(ops[0].reg, ops[1].reg, ops[2].e.v, ops[3].e.v);
  case TOK_ASM_sbfx:
    return th_sbfx(ops[0].reg, ops[1].reg, ops[2].e.v, ops[3].e.v);
  case TOK_ASM_ubfx:
    return th_ubfx(ops[0].reg, ops[1].reg, ops[2].e.v, ops[3].e.v);
  }
  return (thumb_opcode){0, 0};
}

static thumb_opcode thumb_pkhbt_opcode(TCCState *s1, int token)
{
  Operand ops[3];
  thumb_shift shift = {0, 0};
  if (process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops) < 3)
    expect("three operands");
  shift = asm_parse_optional_shift(s1, 0);
  switch (token)
  {
  case TOK_ASM_pkhbt:
    if (shift.type == THUMB_SHIFT_NONE)
    {
      shift.type = THUMB_SHIFT_LSL;
      shift.value = 0;
      break;
    }
    if (shift.type != THUMB_SHIFT_LSL)
    {
      expect("shift must be LSL");
    }
    break;
  case TOK_ASM_pkhtb:
    if (shift.type == THUMB_SHIFT_NONE)
    {
      /* PKHTB with no shift is PKHBT with the sources swapped (what GNU as
       * emits): an ASR #0 field would mean ASR #32. */
      shift.type = THUMB_SHIFT_LSL;
      shift.value = 0;
      return th_pkhbt(ops[0].reg, ops[2].reg, ops[1].reg, shift);
    }
    if (shift.type != THUMB_SHIFT_ASR)
    {
      expect("shift must be ASR");
    }
    break;
  };
  return th_pkhbt(ops[0].reg, ops[1].reg, ops[2].reg, shift);
}

static thumb_opcode thumb_math_opcode(TCCState *s1, int token)
{
  Operand ops[4];
  int nb_ops;
  nb_ops = process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops);

  if (nb_ops < 4)
  {
    expect("four operands");
    return (thumb_opcode){0, 0};
  }
  /* `reg` shares storage with an immediate's value */
  for (int i = 0; i < 4; i++)
    if (!thumb_operand_is_register(ops[i].type))
      expect("register");

  switch (token)
  {
  case TOK_ASM_mla:
    return th_mla(ops[0].reg, ops[1].reg, ops[2].reg, ops[3].reg);
  case TOK_ASM_mls:
    return th_mls(ops[0].reg, ops[1].reg, ops[2].reg, ops[3].reg);
  case TOK_ASM_smlal:
    return th_smlal(ops[0].reg, ops[1].reg, ops[2].reg, ops[3].reg);
  case TOK_ASM_smull:
    return th_smull(ops[0].reg, ops[1].reg, ops[2].reg, ops[3].reg);
  case TOK_ASM_umlal:
    return th_umlal(ops[0].reg, ops[1].reg, ops[2].reg, ops[3].reg);
  case TOK_ASM_umaal:
    return th_umaal(ops[0].reg, ops[1].reg, ops[2].reg, ops[3].reg);
  case TOK_ASM_umull:
    return th_umull(ops[0].reg, ops[1].reg, ops[2].reg, ops[3].reg);
  }
  return (thumb_opcode){0, 0};
}

static thumb_opcode thumb_movt_opcode(TCCState *s1, int token)
{
  Operand ops[2];
  int nb_ops;
  nb_ops = process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops);

  if (nb_ops < 2)
  {
    expect("two operands");
    return (thumb_opcode){0, 0};
  }
  if (!thumb_operand_is_register(ops[0].type))
    expect("register");
  if (ops[1].type != OP_IM32SYM && !thumb_operand_is_immediate(ops[1].type))
    expect("immediate");

  /* `movt rD, #:upper16:sym(+off)` (and, as LLVM assembles it,
   * `movt rD, #:lower16:sym(+off)`): as in the MOVW case, the immediate
   * fields carry the offset the linker adds to the symbol before taking the
   * half the modifier named: :lower16: takes the low half
   * (R_ARM_THM_MOVW_ABS_NC). */
  if (ops[1].type == OP_IM32SYM)
  {
    uint32_t reloc = ops[1].sym_half ? R_ARM_THM_MOVT_ABS : R_ARM_THM_MOVW_ABS_NC;
    greloca(cur_text_section, ops[1].e.sym, ind, reloc, 0);
    return th_movt(ops[0].reg, (uint32_t)ops[1].e.v & 0xffffu);
  }

  return th_movt(ops[0].reg, ops[1].e.v);
}

/* Exact special-register names and their SYSm values.  The PSR entries
 * (psr != 0) may also be followed by a field suffix: _nzcvq, _nzcvqg or
 * _g.  Matching is whole-name: a name merely containing a register name
 * (mspx, foo_control_bar, xpsr_junk) is not that register. */
typedef struct
{
  const char *name;
  uint32_t sysm;
  int psr;
} special_register_entry;

static const special_register_entry special_registers[] = {
    {"apsr", 0x00, 1},       {"iapsr", 0x01, 1},     {"eapsr", 0x02, 1},
    {"xpsr", 0x03, 1},       {"ipsr", 0x05, 1},      {"iepsr", 0x07, 1},
    {"epsr", 0x06, 1},       {"msp", 0x08, 0},       {"psp", 0x09, 0},
    {"msplim", 0x0a, 0},     {"psplim", 0x0b, 0},    {"primask", 0x10, 0},
    {"basepri", 0x11, 0},    {"basepri_max", 0x12, 0}, {"faultmask", 0x13, 0},
    {"control", 0x14, 0},    {"msp_ns", 0x88, 0},    {"psp_ns", 0x89, 0},
    {"msplim_ns", 0x8a, 0},  {"psplim_ns", 0x8b, 0}, {"primask_ns", 0x90, 0},
    {"basepri_ns", 0x91, 0}, {"faultmask_ns", 0x93, 0},
    {"control_ns", 0x94, 0}, {"sp_ns", 0x98, 0},     {NULL, 0, 0}};

uint32_t thumb_parse_special_register(int token)
{
  char buffer[64] = {0};
  const char *regstr = get_tok_str(token, NULL);
  const uint32_t reglen = strlen(regstr);
  for (int i = 0; i < reglen && i < sizeof(buffer) - 1; i++)
  {
    buffer[i] = tolower(regstr[i]);
  }
  for (const special_register_entry *entry = special_registers; entry->name != NULL; entry++)
  {
    size_t namelen = strlen(entry->name);
    if (strcmp(buffer, entry->name) == 0)
    {
      return entry->sysm;
    }
    if (entry->psr && strlen(buffer) > namelen && strncmp(buffer, entry->name, namelen) == 0)
    {
      const char *suffix = buffer + namelen;
      if (strcmp(suffix, "_nzcvq") == 0 || strcmp(suffix, "_nzcvqg") == 0 || strcmp(suffix, "_g") == 0)
      {
        return entry->sysm;
      }
    }
  }
  return 0xff;
}

uint32_t thumb_parse_special_register_mask(int token)
{
  char buffer[64] = {0};
  const char *regstr = get_tok_str(token, NULL);
  const uint32_t reglen = strlen(regstr);
  for (int i = 0; i < reglen && i < sizeof(buffer) - 1; i++)
  {
    buffer[i] = tolower(regstr[i]);
  }

  if (strstr(buffer, "_nzcvqg") != NULL)
  {
    return 0x3;
  }
  else if (strstr(buffer, "_nzcvq") != NULL)
  {
    return 0x2;
  }
  else if (strstr(buffer, "_g") != NULL)
  {
    return 0x1;
  }
  return 0x2;
}
static thumb_opcode thumb_mrs_opcode(TCCState *s1, int token)
{
  Operand op;
  uint32_t specreg = 0;
  parse_operand(s1, &op);
  skip(',');
  specreg = thumb_parse_special_register(tok);
  if (specreg == 0xff)
  {
    tcc_error("unknown special register '%s'", get_tok_str(tok, NULL));
  }
  next();

  return th_mrs(op.reg, specreg);
}

static thumb_opcode thumb_msr_opcode(TCCState *s1, int token)
{
  Operand op;
  uint32_t specreg = 0;
  uint32_t mask = 0;
  specreg = thumb_parse_special_register(tok);
  if (specreg == 0xff)
  {
    tcc_error("unknown special register '%s'", get_tok_str(tok, NULL));
  }
  mask = thumb_parse_special_register_mask(tok);
  next();
  skip(',');
  parse_operand(s1, &op);
  return th_msr(specreg, op.reg, mask);
}

static thumb_opcode thumb_control_opcode(TCCState *s1, int token)
{
  thumb_enforce_encoding encoding = ENFORCE_ENCODING_NONE;
  if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
  {
    encoding = ENFORCE_ENCODING_32BIT;
  }
  switch (token)
  {
  case TOK_ASM_nop:
    return th_nop(encoding);
  case TOK_ASM_sev:
    return th_sev(encoding);
  case TOK_ASM_wfe:
    return th_wfe(encoding);
  case TOK_ASM_wfi:
    return th_wfi(encoding);
  case TOK_ASM_yield:
    return th_yield(encoding);
  };
  return (thumb_opcode){0, 0};
}

static bool thumb_data_processing_imm_token(int token)
{
  switch (token)
  {
  case TOK_ASM_add:
  case TOK_ASM_adds:
  case TOK_ASM_addw:
  case TOK_ASM_sub:
  case TOK_ASM_subs:
  case TOK_ASM_subw:
  case TOK_ASM_adc:
  case TOK_ASM_adcs:
  case TOK_ASM_and:
  case TOK_ASM_ands:
  case TOK_ASM_bic:
  case TOK_ASM_bics:
  case TOK_ASM_eor:
  case TOK_ASM_eors:
  case TOK_ASM_mvn:
  case TOK_ASM_mvns:
  case TOK_ASM_mov:
  case TOK_ASM_movs:
  case TOK_ASM_movw:
  case TOK_ASM_orn:
  case TOK_ASM_orns:
  case TOK_ASM_orr:
  case TOK_ASM_orrs:
  case TOK_ASM_rsb:
  case TOK_ASM_rsbs:
  case TOK_ASM_sbc:
  case TOK_ASM_sbcs:
  case TOK_ASM_cmp:
  case TOK_ASM_cmn:
  case TOK_ASM_tst:
  case TOK_ASM_teq:
    return true;
  default:
    return false;
  }
}

static thumb_opcode thumb_data_processing_encode(int token, thumb_shift shift, Operand *ops)
{
  // alias for adr: only the immediate form (add rd, pc, #imm) is ADR.
  // add pc, rm (the 16-bit T2 register branch, used in jump tables) must fall
  // through to th_add_reg, whose T2 variant (ADD <Rdn>, <Rm>) accepts Rd = PC;
  // add r0, pc, rm (Rd != Rn with Rn = PC) matches no variant and stays an
  // error.
  if (token == TOK_ASM_add && thumb_operand_is_register(ops[0].type) && thumb_operand_is_register(ops[1].type) &&
      ops[1].reg == R_PC && thumb_operand_is_immediate(ops[2].type))
  {
    thumb_enforce_encoding encoding = asm_imm_fixup_enc;
    if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
    {
      encoding = ENFORCE_ENCODING_32BIT;
    }
    return th_adr_imm(ops[0].reg, (int)ops[2].e.v, encoding);
  }
  return thumb_generate_opcode_for_data_processing(token, shift, ops);
}

static void thumb_data_processing_opcode(TCCState *s1, int token)
{
  Operand ops[3];
  int nb_ops;
  thumb_shift shift = {0, 0};
  thumb_opcode opcode;

  asm_sym_imm_ok = 1;
  nb_ops = process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops);
  asm_sym_imm_ok = 0;
  if (nb_ops < 2)
  {
    expect("at least two operands");
    return;
  }
  /* The duplication below is what lets `adds Rd, #imm` and friends name an
     implicit destination.  It also hands a third operand to the encoder as the
     source register, which is wrong for a mnemonic with a fixed operand list:
     neg{,s}, cpy, and mov{,s,w} are spelled `Rd, Rm` (or `Rd, #imm`) and
     nothing else, so `neg r0, r1, r2` would assemble `rsb r0, r2, #0` and
     `cpy r0, r1, r2` / `mov r0, r1, r2` would emit `mov r1, r2` -- silently
     another instruction, with the destination never written.  GAS refuses
     them ("garbage following instruction"). */
  if (nb_ops > 2 &&
      (token == TOK_ASM_neg || token == TOK_ASM_negs || token == TOK_ASM_cpy ||
       token == TOK_ASM_mov || token == TOK_ASM_movs || token == TOK_ASM_movw))
    tcc_error("'%s' takes two operands", get_tok_str(token, NULL));
  else if (nb_ops == 2)
  {
    memcpy(&ops[2], &ops[1], sizeof(ops[1]));
    memcpy(&ops[1], &ops[0],
           sizeof(ops[0])); // most instructions may have implicit destination
                            // register
    nb_ops = 3;
  }
  shift = asm_parse_optional_shift(s1, token == TOK_ASM_mov || token == TOK_ASM_movs);

  if (ops[0].type != OP_REG32)
  {
    expect("first operand must be a register");
  }
  if ((thumb_operand_is_immediate(ops[1].type) || ops[1].type == OP_IM32SYM) && ops[1].e.sym)
  {
    tcc_error("immediate operand must be a constant, not a symbol");
  }

  if (thumb_operand_is_immediate(ops[2].type) && ops[2].e.sym)
  {
    if (!thumb_data_processing_imm_token(token))
      tcc_error("immediate operand must be a constant, not a symbol");
    thumb_asm_suffix saved_suffix = current_asm_suffix;
    thumb_enforce_encoding saved_enc = asm_imm_fixup_enc;
    current_asm_suffix.width = WIDTH_WIDE;
    asm_imm_fixup_enc = ENFORCE_ENCODING_32BIT;
    opcode = thumb_data_processing_encode(token, shift, ops);
    current_asm_suffix = saved_suffix;
    asm_imm_fixup_enc = saved_enc;
    if (!is_valid_opcode(opcode))
      tcc_error("instruction cannot be encoded: immediate out of range or invalid operand combination");
    if (!nocode_wanted)
    {
      AsmImmFixup *f = tcc_malloc(sizeof(AsmImmFixup));
      memset(f, 0, sizeof(*f));
      f->next = asm_imm_fixups;
      asm_imm_fixups = f;
      f->kind = ASM_FIXUP_DATA;
      f->sym_tok = ops[2].e.sym->v;
      f->addend = ops[2].e.v;
      f->sec = cur_text_section;
      f->offset = ind;
      f->token = token;
      f->shift = shift;
      f->ops[0] = ops[0];
      f->ops[1] = ops[1];
      f->ops[2] = ops[2];
    }
    thumb_emit_opcode(opcode);
    return;
  }

  opcode = thumb_data_processing_encode(token, shift, ops);
  thumb_emit_opcode(opcode);
}

static thumb_opcode thumb_data_shift_opcode(TCCState *s1, int token)
{
  Operand ops[3];
  int nb_ops;
  thumb_flags_behaviour flags = FLAGS_BEHAVIOUR_BLOCK;
  thumb_enforce_encoding encoding = ENFORCE_ENCODING_NONE;
  const bool in_it_block = thumb_conditional_scope > 0;
  thumb_shift shift = {0, 0, 0};
  bool token_svariant = false;

  nb_ops = process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops);

  if (nb_ops == 1)
  {
    memcpy(&ops[2], &ops[0], sizeof(ops[1]));
    memcpy(&ops[1], &ops[0],
           sizeof(ops[0])); // most instructions may have implicit destination
                            // register
    nb_ops = 3;
  }
  else if (nb_ops == 2)
  {
    memcpy(&ops[2], &ops[1], sizeof(ops[1]));
    memcpy(&ops[1], &ops[0],
           sizeof(ops[0])); // most instructions may have implicit destination
                            // register
    nb_ops = 3;
  }

  if (!thumb_operand_is_register(ops[0].type) || !thumb_operand_is_register(ops[1].type))
  {
    expect("First two operands must be registers for shift instructions");
  }

  if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
  {
    encoding = ENFORCE_ENCODING_32BIT;
  }

  switch (token)
  {
  case TOK_ASM_asrs:
  case TOK_ASM_rors:
  case TOK_ASM_lsls:
  case TOK_ASM_lsrs:
  case TOK_ASM_rrxs:
    token_svariant = true;
  };

  switch (token)
  {
  case TOK_ASM_asrs:
  case TOK_ASM_asr:
  {
    shift.type = THUMB_SHIFT_ASR;
  }
  break;
  case TOK_ASM_lsls:
  case TOK_ASM_lsl:
  {
    shift.type = THUMB_SHIFT_LSL;
  }
  break;
  case TOK_ASM_lsrs:
  case TOK_ASM_lsr:
  {
    shift.type = THUMB_SHIFT_LSR;
  }
  break;
  case TOK_ASM_rors:
  case TOK_ASM_ror:
  {
    shift.type = THUMB_SHIFT_ROR;
  }
  break;
  case TOK_ASM_rrxs:
  case TOK_ASM_rrx:
  {
    shift.type = THUMB_SHIFT_RRX;
    shift.value = 0;
  }
  break;
  }

  if (token_svariant)
  {
    /* The 16-bit shifts set flags only outside an IT block, so a
     * flag-setting shift inside one needs the 32-bit S=1 encoding. */
    if (thumb_conditional_scope > 0)
      encoding = ENFORCE_ENCODING_32BIT;
    flags = FLAGS_BEHAVIOUR_SET;
  }
  else if (thumb_conditional_scope > 0)
  {
    flags = FLAGS_BEHAVIOUR_NOT_IMPORTANT;
  }

  if (shift.type == THUMB_SHIFT_RRX)
  {
    shift.value = 0;
    shift.mode = THUMB_SHIFT_IMMEDIATE;
    ops[1].reg = ops[2].reg;
  }
  else if (thumb_operand_is_immediate(ops[2].type))
  {
    shift.value = ops[2].e.v;
    shift.mode = THUMB_SHIFT_IMMEDIATE;
  }
  else
  {
    shift.value = ops[2].reg;
    shift.mode = THUMB_SHIFT_REGISTER;
  }

  if (!token_svariant && thumb_conditional_scope == 0)
  {
    encoding = ENFORCE_ENCODING_32BIT;
  }

  return th_mov_reg(ops[0].reg, ops[1].reg, flags, shift, encoding, in_it_block);
}

static void thumb_process_control(TCCState *s1, int token)
{
  Operand op;
  thumb_opcode opcode;
  thumb_enforce_encoding encoding = ENFORCE_ENCODING_NONE;
  asm_sym_imm_ok = (token == TOK_ASM_svc);
  int nb_ops = process_operands(s1, 1, &op);
  asm_sym_imm_ok = 0;
  if (nb_ops > 1 || nb_ops == 0)
  {
    expect("one operand");
    return;
  }
  if (op.type != OP_IM8 && op.type != OP_IM32 && op.type != OP_IM8N)
  {
    expect("operand must be an immediate");
    return;
  }
  if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
  {
    encoding = ENFORCE_ENCODING_32BIT;
  }

  switch (token)
  {
  case TOK_ASM_svc:
    if (op.e.sym)
    {
      if (!nocode_wanted)
      {
        AsmImmFixup *f = tcc_malloc(sizeof(AsmImmFixup));
        memset(f, 0, sizeof(*f));
        f->next = asm_imm_fixups;
        asm_imm_fixups = f;
        f->kind = ASM_FIXUP_SVC;
        f->sym_tok = op.e.sym->v;
        f->addend = op.e.v;
        f->sec = cur_text_section;
        f->offset = ind;
        f->token = token;
      }
      thumb_emit_opcode(th_svc(0));
      return;
    }
    opcode = th_svc(op.e.v);
    break;
  case TOK_ASM_bkpt:
    opcode = th_bkpt(op.e.v);
    break;
  case TOK_ASM_udf:
    if (op.e.v < 0 || op.e.v > 0xffff)
      tcc_error("udf: immediate must be in range 0..65535");
    opcode = th_udf(op.e.v, encoding);
    break;
  }

  thumb_emit_opcode(opcode);
}

static void thumb_branch(TCCState *s1, int token)
{
  int jump_addr = 0;
  Operand op;
  ExprValue e;
  ElfSym *esym;
  int condition = 0xe;
  bool must_use_t4 = false;
  bool must_use_t3 = false;
  bool must_use_32bit = false;
  int sign = 0;
  /* Forward cbz/cbnz to a symbol: the addend (e.g. `7f + 2`) is a REL
     relocation, so it must be carried in the instruction's i:imm5 field
     for R_ARM_THM_JUMP6 to pick up (see relocate()). */
  bool cbz_forward_reloc = false;
  uint32_t cbz_addend = 0;
  if (THUMB_HAS_WIDE_QUALIFIER_FROM_STATE())
  {
    must_use_32bit = true;
  }

  /* Read condition early so we can choose the right relocation type */
  condition = THUMB_GET_CONDITION_FROM_STATE();

  if (token == TOK_ASM_cbz || token == TOK_ASM_cbnz)
  {
    process_operands(s1, 1, &op);
  }

  if (token == TOK_ASM_b || token == TOK_ASM_bl || token == TOK_ASM_cbz || token == TOK_ASM_cbnz)
  {
    asm_expr(s1, &e);
    if (e.sym)
    {
      esym = elfsym(e.sym);
      if (asm_sym_here(esym))
      {
        /* Strip thumb bit from the fully computed target (GAS does this for B/BL).
           Otherwise we can end up with an odd offset and the short encoding rejects it. */
        int target = (e.v + esym->st_value) & ~1;
        if (token == TOK_ASM_cbz || token == TOK_ASM_cbnz)
          tcc_error("cbz/cbnz can only branch forward (0..126 bytes); backward target is out of range");
        jump_addr = th_encbranch(ind, target);
      }
      else
      {
        if (token == TOK_ASM_cbz || token == TOK_ASM_cbnz)
        {
          if ((int64_t)e.v < 0 || (int64_t)e.v > 126 || ((int64_t)e.v & 1))
            tcc_error("cbz/cbnz addend must be an even value in 0..126: %lld", (long long)(int64_t)e.v);
          cbz_forward_reloc = true;
          cbz_addend = (uint32_t)(int64_t)e.v;
          greloca(cur_text_section, e.sym, ind, R_ARM_THM_JUMP6, 0);
        }
        else if (token == TOK_ASM_b && condition != 0xe && thumb_conditional_scope == 0)
        {
          /* Conditional branch forward reference: use T3 encoding with R_ARM_THM_JUMP19 */
          greloca(cur_text_section, e.sym, ind, R_ARM_THM_JUMP19, 0);
          must_use_t3 = true;
        }
        else
        {
          greloca(cur_text_section, e.sym, ind, R_ARM_THM_PC22, 0);
          must_use_t4 = true;
        }
        jump_addr = th_encbranch(ind, (ind + e.v) & ~1);
      }
    }
  }
  else
  {
    process_operands(s1, 1, &op);
  }

  /* Thumb has no conditional bl / bx / blx: only `b` does.  A condition outside an
     IT block was dropped, the call or return taken whatever the flags said. */
  if ((token == TOK_ASM_bx || token == TOK_ASM_blx || token == TOK_ASM_bl) && condition != 0xe && !thumb_in_it_block)
    tcc_error("conditional bl/bx/blx must be in an IT block");

  switch (token)
  {
  case TOK_ASM_bx:
  {
    if (!thumb_operand_is_register(op.type))
    {
      expect("first operand must be a register");
    }
    return thumb_emit_opcode(th_bx_reg(op.reg));
  }
  case TOK_ASM_blx:
  {
    if (!thumb_operand_is_register(op.type))
    {
      expect("first operand must be a register");
    }
    return thumb_emit_opcode(th_blx_reg(op.reg));
  }
  case TOK_ASM_bl:
    return thumb_emit_opcode(th_bl_t1(jump_addr));
  case TOK_ASM_b:
  {
    if (must_use_t3)
    {
      /* Conditional forward reference: emit T3 (32-bit conditional) */
      return thumb_emit_opcode(th_b_t3(condition, jump_addr >> 1));
    }
    if (must_use_t4)
    {
      return thumb_emit_opcode(th_b_t4(jump_addr));
    }

    if (jump_addr >= -2048 && jump_addr <= 2046 && !(jump_addr & 1) && !must_use_32bit &&
        (condition == 0xe || thumb_conditional_scope > 0))
    {
      thumb_opcode opcode = th_b_t2(jump_addr);
      if (opcode.size)
        return thumb_emit_opcode(opcode);
      /* If the short encoding can't be formed (e.g. odd offset), fall back. */
      return thumb_emit_opcode(th_b_t4(jump_addr & ~1));
    }
    else if (jump_addr >= -256 && jump_addr <= 254 && !(jump_addr & 1) && thumb_conditional_scope == 0 &&
             !must_use_32bit)
    {
      return thumb_emit_opcode(th_b_t1(condition, jump_addr >> 1));
    }
    else if (jump_addr >= -16777216 && jump_addr <= 16777214 && (condition == 0xe || thumb_conditional_scope > 0))
    {
      return thumb_emit_opcode(th_b_t4(jump_addr));
    }
    else if (jump_addr >= -1048576 && jump_addr <= 1048574 && thumb_conditional_scope == 0)
    {
      return thumb_emit_opcode(th_b_t3(condition, jump_addr >> 1));
    }
    else
    {
      tcc_error("branch target out of range: %d", jump_addr);
    }
  }
  case TOK_ASM_cbnz:
    sign = 1;
  case TOK_ASM_cbz:
  {
    if (!thumb_operand_is_register(op.type))
    {
      expect("first operand must be a register");
    }
    if (cbz_forward_reloc && cbz_addend)
    {
      /* Encode the addend in i:imm5 (bit 9 and bits 7:3; bit 8 is part
         of the opcode) of the zero-offset skeleton, leaving relocate()
         to add the symbol distance.  th_cbz() is used only for the
         skeleton: its imm encoding is wrong for offsets >= 32, and the
         addend here must be exact. */
      thumb_opcode cbzop = th_cbz(op.reg, 0, sign);
      uint32_t imm6 = cbz_addend >> 1;
      cbzop.opcode = (cbzop.opcode & ~0x2f8u) | ((((imm6 >> 5) & 1) << 9) | ((imm6 & 0x1f) << 3));
      return thumb_emit_opcode(cbzop);
    }
    return thumb_emit_opcode(th_cbz(op.reg, 0, sign));
  }
  default:
    tcc_error("unknown branch instruction: %s", get_tok_str(token, NULL));
  }
}

/* The DSP-extension instructions of thop_dsp_def.h (parallel add/subtract,
 * Q arithmetic, halfword / dual / word multiplies, USAD8, SSAT16/USAT16,
 * dual-byte extends), operands as GNU as takes them. */
static thumb_opcode thumb_dsp_opcode(TCCState *s1, th_dsp_op op)
{
  Operand ops[4];
  const th_dsp_form form = th_dsp_form_of(op);
  int nb_ops = process_operands(s1, 4, ops);
  thumb_opcode r = {0, 0};
  int want = 3;

  switch (form)
  {
  case TH_DSP_FORM_REG4:
  case TH_DSP_FORM_LONG:
    want = 4;
    break;
  case TH_DSP_FORM_EXTEND16:
    want = 2;
    break;
  default:
    break;
  }
  if (nb_ops != want)
  {
    tcc_error("'%s' takes %d operands", th_dsp_name(op), want);
    return r;
  }
  for (int i = 0; i < nb_ops; i++)
  {
    if (form == TH_DSP_FORM_SAT16 && i == 1)
    {
      if (!thumb_operand_is_immediate(ops[i].type))
        expect("saturation immediate");
    }
    else if (!thumb_operand_is_register(ops[i].type))
      expect("register");
    /* 0b1111 in Rn/Ra selects another instruction (SXTAB16 -> SXTB16, ...) */
    else if (ops[i].reg == 13 || ops[i].reg == 15)
      expect("register other than sp or pc");
  }

  switch (form)
  {
  case TH_DSP_FORM_REG3:
    r = th_dsp_reg3(op, ops[0].reg, ops[1].reg, ops[2].reg);
    break;
  case TH_DSP_FORM_QARITH:
    /* QADD Rd, Rm, Rn: the first source goes in bits [3:0] */
    r = th_dsp_reg3(op, ops[0].reg, ops[2].reg, ops[1].reg);
    break;
  case TH_DSP_FORM_REG4:
    r = th_dsp_reg4(op, ops[0].reg, ops[1].reg, ops[2].reg, ops[3].reg);
    break;
  case TH_DSP_FORM_LONG:
    r = th_dsp_long(op, ops[0].reg, ops[1].reg, ops[2].reg, ops[3].reg);
    break;
  case TH_DSP_FORM_SAT16:
    r = th_dsp_sat16(op, ops[0].reg, ops[1].e.v, ops[2].reg);
    break;
  case TH_DSP_FORM_EXTEND16:
  case TH_DSP_FORM_EXTADD16:
  {
    thumb_shift shift = asm_parse_optional_shift(s1, 0);
    if (shift.type != THUMB_SHIFT_NONE &&
        (shift.type != THUMB_SHIFT_ROR || shift.mode == THUMB_SHIFT_REGISTER))
      expect("ROR #0, #8, #16 or #24");
    if (form == TH_DSP_FORM_EXTEND16)
      r = th_dsp_extend16(op, ops[0].reg, 15, ops[1].reg, shift.value);
    else
      r = th_dsp_extend16(op, ops[0].reg, ops[1].reg, ops[2].reg, shift.value);
    break;
  }
  }
  if (r.size == 0)
    tcc_error("invalid operands for '%s'", th_dsp_name(op));
  return r;
}

ST_FUNC void asm_opcode(TCCState *s1, int token)
{
  while (token == TOK_LINEFEED)
  {
    next();
    token = tok;
  }
  if (token == TOK_EOF)
    return;

  /* GNU as reads mnemonics in either case (`ADD`, `IT HI`, `ADDHI`): look the
     lower-case spelling up, the tables are in it */
  {
    const char *ts = get_tok_str(token, NULL);
    char lower[48];
    size_t n = 0;
    int upper = 0;
    for (; ts && ts[n] && n < sizeof lower - 1; n++)
    {
      upper |= ts[n] >= 'A' && ts[n] <= 'Z';
      lower[n] = (ts[n] >= 'A' && ts[n] <= 'Z') ? ts[n] + ('a' - 'A') : ts[n];
    }
    lower[n] = '\0';
    if (upper && ts[n] == '\0')
      token = tok_alloc_const(lower);
  }

  const char *orig_token_str = get_tok_str(token, NULL);

  /* Parse token suffix to extract base token and condition code */
  int base_token;
  int condition = thumb_parse_token_suffix(token, &base_token);
  /* Use the base token for dispatch, but remember the condition code */
  token = base_token;
  current_asm_suffix.condition = condition;

  /* GAS-compatible aliases for conditional branches.
     (hs == cs, lo == cc)
     These mnemonics are common in upstream CMSIS startup code.
   */
  {
    const char *alias = get_tok_str(token, NULL);
    if (alias)
    {
      if (strcmp(alias, "bhs") == 0)
        token = TOK_ASM_b;
      else if (strcmp(alias, "blo") == 0)
        token = TOK_ASM_b;
      /* Note: Width qualifiers (.w, .n) are now parsed at runtime */
      else if (strcmp(alias, "bhs.w") == 0)
        token = TOK_ASM_b;
      else if (strcmp(alias, "blo.w") == 0)
        token = TOK_ASM_b;
    }
  }

  asm_instr_token = token; /* what parse_operand() is reading operands for */
  asm_sym_imm_ok = 0;      /* only deferring handlers enable symbolic immediates */

  if (token >= TOK_ASM_it && token <= TOK_ASM_iteee)
  {
    thumb_conditional_opcode(s1, token);
    return;
  }

  thumb_in_it_block = thumb_conditional_scope > 0;
  if (thumb_conditional_scope > 0)
    --thumb_conditional_scope;

  const char *token_str = get_tok_str(token, NULL);
  if (strncmp(token_str, "vmov", 4) == 0)
  {
    thumb_emit_opcode(thumb_vmov_opcode(s1, token, orig_token_str));
    return;
  }
  if (strncmp(orig_token_str, "vadd", 4) == 0 || strncmp(orig_token_str, "vsub", 4) == 0 ||
      strncmp(orig_token_str, "vmul", 4) == 0 || strncmp(orig_token_str, "vdiv", 4) == 0 ||
      strncmp(orig_token_str, "vneg", 4) == 0 || strncmp(orig_token_str, "vabs", 4) == 0 ||
      strncmp(orig_token_str, "vsqrt", 4) == 0)
  {
    thumb_emit_opcode(thumb_vfp_arith_opcode(s1, token, orig_token_str));
    return;
  }
  if (strncmp(orig_token_str, "vldr", 4) == 0 || strncmp(orig_token_str, "vstr", 4) == 0)
  {
    thumb_emit_opcode(thumb_vldr_vstr_opcode(s1, strncmp(orig_token_str, "vldr", 4) == 0));
    return;
  }
  if (strncmp(orig_token_str, "vcmp", 4) == 0)
  {
    thumb_emit_opcode(thumb_vcmp_opcode(s1, token, orig_token_str));
    return;
  }
  if (strncmp(token_str, "vmrs", 4) == 0)
  {
    thumb_emit_opcode(thumb_vmrs_opcode(s1, token));
    return;
  }
  if (strncmp(token_str, "vmsr", 4) == 0)
  {
    thumb_emit_opcode(thumb_vmsr_opcode(s1));
    return;
  }
  if (strncmp(orig_token_str, "vcvt", 4) == 0)
  {
    thumb_emit_opcode(thumb_vcvt_opcode(s1, token, orig_token_str));
    return;
  }
  switch (token)
  {
  case TOK_ASM_bx:
  case TOK_ASM_bl:
  case TOK_ASM_blx:
  case TOK_ASM_b:
  case TOK_ASM_cbz:
  case TOK_ASM_cbnz:
    return thumb_branch(s1, token);
  case TOK_ASM_adc:
  case TOK_ASM_adcs:
  case TOK_ASM_add:
  case TOK_ASM_adds:
  case TOK_ASM_addw:
  case TOK_ASM_and:
  case TOK_ASM_ands:
  case TOK_ASM_movs:
  case TOK_ASM_movw:
  case TOK_ASM_mov:
  case TOK_ASM_cpy:
  case TOK_ASM_neg:
  case TOK_ASM_negs:
  case TOK_ASM_cmp:
  case TOK_ASM_bfc:
  case TOK_ASM_bic:
  case TOK_ASM_bics:
  case TOK_ASM_clz:
  case TOK_ASM_cmn:
  case TOK_ASM_eor:
  case TOK_ASM_eors:
  case TOK_ASM_mul:
  case TOK_ASM_muls:
  case TOK_ASM_mvn:
  case TOK_ASM_mvns:
  case TOK_ASM_orn:
  case TOK_ASM_orns:
  case TOK_ASM_orr:
  case TOK_ASM_orrs:
  case TOK_ASM_rbit:
  case TOK_ASM_rev:
  case TOK_ASM_rev16:
  case TOK_ASM_revsh:
  case TOK_ASM_rsb:
  case TOK_ASM_rsbs:
  case TOK_ASM_sbc:
  case TOK_ASM_sbcs:
  case TOK_ASM_sdiv:
  case TOK_ASM_sub:
  case TOK_ASM_subs:
  case TOK_ASM_subw:
  case TOK_ASM_sxtb:
  case TOK_ASM_sxth:
  case TOK_ASM_teq:
  case TOK_ASM_tst:
  case TOK_ASM_udiv:
  case TOK_ASM_uadd8:
  case TOK_ASM_usub8:
  case TOK_ASM_sel:
  case TOK_ASM_uxtb:
  case TOK_ASM_uxth:
    return thumb_data_processing_opcode(s1, token);
  case TOK_ASM_adr:
    return thumb_adr_opcode(s1, token);
  case TOK_ASM_svc:
  case TOK_ASM_bkpt:
  case TOK_ASM_udf:
    return thumb_process_control(s1, token);
  case TOK_ASM_asr:
  case TOK_ASM_asrs:
  case TOK_ASM_lsl:
  case TOK_ASM_lsls:
  case TOK_ASM_lsr:
  case TOK_ASM_lsrs:
  case TOK_ASM_ror:
  case TOK_ASM_rors:
  case TOK_ASM_rrx:
  case TOK_ASM_rrxs:
    return thumb_emit_opcode(thumb_data_shift_opcode(s1, token));
  case TOK_ASM_bfi:
  case TOK_ASM_sbfx:
  case TOK_ASM_ubfx:
    return thumb_emit_opcode(thumb_bitmanipulation_opcode(s1, token));
  case TOK_ASM_clrex:
    return thumb_emit_opcode(th_clrex());
  case TOK_ASM_cpsid:
    return thumb_cps_opcode(0);
  case TOK_ASM_cpsie:
    return thumb_cps_opcode(1);
  case TOK_ASM_csdb:
    return thumb_emit_opcode(th_csdb());
  case TOK_ASM_dmb:
  case TOK_ASM_isb:
    return thumb_synchronization_barrier_opcode(s1, token);
  case TOK_ASM_dsb:
    return thumb_dsb_opcode(s1);
  case TOK_ASM_lda:
  case TOK_ASM_ldab:
  case TOK_ASM_ldaex:
  case TOK_ASM_ldaexb:
  case TOK_ASM_ldaexh:
  case TOK_ASM_ldah:
  case TOK_ASM_ldr:
  case TOK_ASM_ldrb:
  case TOK_ASM_ldrbt:
  case TOK_ASM_ldrd:
  case TOK_ASM_ldrex:
  case TOK_ASM_ldrexb:
  case TOK_ASM_ldrexh:
  case TOK_ASM_ldrh:
  case TOK_ASM_ldrht:
  case TOK_ASM_ldrsb:
  case TOK_ASM_ldrsbt:
  case TOK_ASM_ldrsh:
  case TOK_ASM_ldrsht:
  case TOK_ASM_ldrt:
  case TOK_ASM_stl:
  case TOK_ASM_stlb:
  case TOK_ASM_stlex:
  case TOK_ASM_stlexb:
  case TOK_ASM_stlexh:
  case TOK_ASM_stlh:
  case TOK_ASM_str:
  case TOK_ASM_strb:
  case TOK_ASM_strbt:
  case TOK_ASM_strd:
  case TOK_ASM_strex:
  case TOK_ASM_strexb:
  case TOK_ASM_strexh:
  case TOK_ASM_strh:
  case TOK_ASM_strht:
  case TOK_ASM_strt:
    return thumb_single_memory_transfer_opcode(s1, token);
  case TOK_ASM_pld:
  case TOK_ASM_pldw:
  case TOK_ASM_pli:
  case TOK_ASM_pliw:
  case TOK_ASM_tbb:
  case TOK_ASM_tbh:
    return thumb_emit_opcode(thumb_cache_preload_opcode(s1, token));
  case TOK_ASM_ldm:
  case TOK_ASM_ldmfd:
  case TOK_ASM_ldmia:
  case TOK_ASM_ldmdb:
  case TOK_ASM_ldmea:
  case TOK_ASM_stm:
  case TOK_ASM_stmia:
  case TOK_ASM_stmea:
  case TOK_ASM_stmdb:
  case TOK_ASM_stmfd:
    return thumb_block_memory_transfer_opcode(s1, token);
  case TOK_ASM_mla:
  case TOK_ASM_smlal:
  case TOK_ASM_smull:
  case TOK_ASM_umlal:
  case TOK_ASM_umaal:
  case TOK_ASM_mls:
  case TOK_ASM_umull:
    return thumb_emit_opcode(thumb_math_opcode(s1, token));
  case TOK_ASM_movt:
    return thumb_emit_opcode(thumb_movt_opcode(s1, token));
  case TOK_ASM_mrs:
    return thumb_emit_opcode(thumb_mrs_opcode(s1, token));
  case TOK_ASM_msr:
    return thumb_emit_opcode(thumb_msr_opcode(s1, token));
  case TOK_ASM_nop:
  case TOK_ASM_sev:
  case TOK_ASM_wfe:
  case TOK_ASM_wfi:
  case TOK_ASM_yield:
    return thumb_emit_opcode(thumb_control_opcode(s1, token));
  case TOK_ASM_pkhbt:
  case TOK_ASM_pkhtb:
    return thumb_emit_opcode(thumb_pkhbt_opcode(s1, token));
  case TOK_ASM_pop:
  case TOK_ASM_push:
    return thumb_emit_opcode(thumb_pushpop_opcode(s1, token));
  case TOK_ASM_ssat:
  case TOK_ASM_usat:
    return thumb_emit_opcode(thumb_ssat_opcode(s1, token));
  case TOK_ASM_ssbb:
    return thumb_emit_opcode(th_ssbb());
  case TOK_ASM_tt:
  case TOK_ASM_ttt:
  case TOK_ASM_tta:
  case TOK_ASM_ttat:
    return thumb_emit_opcode(thumb_tt(s1, token));
  case TOK_ASM_vpush:
  case TOK_ASM_vpop:
    return thumb_emit_opcode(thumb_vpushvpop_opcode(s1, token));
  case TOK_ASM_vldm:
  case TOK_ASM_vldmia:
  case TOK_ASM_vldmdb:
  case TOK_ASM_vstm:
  case TOK_ASM_vstmia:
  case TOK_ASM_vstmdb:
    return thumb_emit_opcode(thumb_vldmstm_opcode(s1, token));
  case TOK_ASM_cdp:
  case TOK_ASM_cdp2:
  case TOK_ASM_mcr:
  case TOK_ASM_mcr2:
  case TOK_ASM_mrc:
  case TOK_ASM_mrc2:
  case TOK_ASM_mcrr:
  case TOK_ASM_mcrr2:
  case TOK_ASM_mrrc:
  case TOK_ASM_mrrc2:
    return thumb_emit_opcode(thumb_coproc_opcode(s1, token));
  default:
  {
    const int dsp = th_dsp_lookup(get_tok_str(token, NULL));
    if (dsp >= 0)
      return thumb_emit_opcode(thumb_dsp_opcode(s1, (th_dsp_op)dsp));
    printf("asm_opcode: unknown token %s\n", get_tok_str(token, NULL));
    expect("known instruction");
  }
  }
}

/* Re-encode a deferred symbolic immediate once its symbol value is known. */
static thumb_opcode asm_imm_fixup_reencode(AsmImmFixup *f, int64_t value)
{
  if (f->kind == ASM_FIXUP_DATA)
  {
    Operand ops[3];
    ops[0] = f->ops[0];
    ops[1] = f->ops[1];
    ops[2] = f->ops[2];
    ops[2].e.sym = NULL;
    ops[2].e.v = value;
    thumb_asm_suffix saved_suffix = current_asm_suffix;
    thumb_enforce_encoding saved_enc = asm_imm_fixup_enc;
    current_asm_suffix.width = WIDTH_WIDE;
    asm_imm_fixup_enc = ENFORCE_ENCODING_32BIT;
    thumb_opcode op = thumb_data_processing_encode(f->token, f->shift, ops);
    current_asm_suffix = saved_suffix;
    asm_imm_fixup_enc = saved_enc;
    return op;
  }
  if (f->kind == ASM_FIXUP_SVC)
  {
    if (value < 0 || value > 255)
      return (thumb_opcode){0, 0};
    return th_svc((uint32_t)value);
  }
  return thumb_single_memory_transfer_imm_opcode(f->token, f->rt, f->rt2, f->rn, (int)value, f->op2_minus,
                                                 f->closed_bracket, f->excalm, ENFORCE_ENCODING_32BIT);
}

static void asm_imm_fixup_patch(AsmImmFixup *f, thumb_opcode op)
{
  uint8_t *d = f->sec->data + f->offset;
  if (op.size == 4)
  {
    d[0] = (op.opcode >> 16) & 0xff;
    d[1] = (op.opcode >> 24) & 0xff;
    d[2] = op.opcode & 0xff;
    d[3] = (op.opcode >> 8) & 0xff;
  }
  else
  {
    d[0] = op.opcode & 0xff;
    d[1] = (op.opcode >> 8) & 0xff;
  }
}

static void asm_imm_fixups_discard(void)
{
  AsmImmFixup *f = asm_imm_fixups, *next;
  for (; f; f = next)
  {
    next = f->next;
    tcc_free(f);
  }
  asm_imm_fixups = NULL;
}

ST_FUNC void tcc_asm_free_symbolic_immediates(void)
{
  asm_imm_fixups_discard();
}

ST_FUNC void tcc_asm_resolve_symbolic_immediates(void)
{
  while (asm_imm_fixups)
  {
    AsmImmFixup *f = asm_imm_fixups;
    Sym *sym;
    ElfSym *esym;
    thumb_opcode op;
    int64_t value;
    const char *name;
    asm_imm_fixups = f->next;
    name = get_tok_str(f->sym_tok, NULL);
    sym = sym_find(f->sym_tok);
    esym = sym ? elfsym(sym) : NULL;
    if (!esym || esym->st_shndx == SHN_UNDEF)
    {
      tcc_free(f);
      asm_imm_fixups_discard();
      tcc_error("immediate operand symbol '%s' is not defined", name);
    }
    value = esym->st_value + f->addend;
    op = asm_imm_fixup_reencode(f, value);
    if (!is_valid_opcode(op))
    {
      tcc_free(f);
      asm_imm_fixups_discard();
      tcc_error("immediate operand '%s' cannot be encoded: value out of range or invalid operand combination", name);
    }
    asm_imm_fixup_patch(f, op);
    tcc_free(f);
  }
}

/*************************************************************/
