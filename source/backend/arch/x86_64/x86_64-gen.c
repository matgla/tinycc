/* x86_64 code generator (docs/plans/x86_64_target.md, step 4).
 *
 * First cut, -O0 shaped: every operand is brought into a scratch register
 * (r11, r10; both kept out of the allocator), operated on there and written
 * back.  Frame: rbp-based always.
 *
 *   [rbp+16 ...]            stack-passed arguments
 *   [rbp+8]                 return address
 *   [rbp]                   caller's rbp
 *   [rbp-1 .. -locals]      locals and spill slots (the IR's FP offsets, as is)
 *   below                   callee-saved registers, then the six incoming
 *                           argument GPRs (the prologue's parameter shuffle)
 *
 * Calls: each FUNCPARAMVAL pushes its value at its own IR position (nested
 * calls stay LIFO); the call loads the register arguments from those slots,
 * copies the stack arguments into order below them, keeps rsp 16-aligned
 * (outstanding pushes included), sets %al, calls and pops everything.
 *
 * Copyright (c) 2026 Mateusz Stadnik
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
#include "tcc.h"
#include "source/ir/regalloc.h"
#include "source/machine/tccls.h"
#include "x86_64-vloop.h"
#include "source/opt/include/opt_utils.h"

#define SCR0 TREG_R11
#define SCR1 TREG_R10
#define XS0 15 /* xmm15-xmm12: FP scratch, kept out of the allocator (x86_64.c) */
#define XS1 14
#define XS2 13
#define XS3 12

/* ---- emission ------------------------------------------------------------- */

static int x86_dry;        /* inside a size rehearsal: count bytes only */
static int x86_push_depth; /* bytes pushed by pending FUNCPARAMVALs */
static int x86_locals;     /* the prologue's stack_size (IR locals/spills) */
static uint32_t x86_saved; /* callee-saved registers the prologue stored */
static int x86_fcmp_flags; /* the flags come from ucomis[sd]: conditions read them unordered-aware */

ST_FUNC int tcc_gen_machine_dry_run_is_active(void)
{
  return x86_dry;
}

ST_FUNC void tcc_gen_machine_dry_run_init(void)
{
  x86_dry = 0;
}

ST_FUNC void tcc_gen_machine_dry_run_start(void)
{
  x86_dry = 1;
  x86_push_depth = 0;
}

ST_FUNC void tcc_gen_machine_dry_run_end(void)
{
  x86_dry = 0;
  x86_push_depth = 0;
}

static void ob(int c)
{
  if (nocode_wanted)
    return;
  if (!x86_dry)
  {
    if (ind + 1 > cur_text_section->data_allocated)
      section_realloc(cur_text_section, ind + 1);
    cur_text_section->data[ind] = (unsigned char)c;
  }
  ind++;
}

static void o32(uint32_t v)
{
  ob(v);
  ob(v >> 8);
  ob(v >> 16);
  ob(v >> 24);
}

static void o64(uint64_t v)
{
  o32((uint32_t)v);
  o32((uint32_t)(v >> 32));
}

static int flags_guard_begin(void);
static void flags_guard_end(int g);
static void x86_data_processing_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op,
                                         uint32_t barrel_shift);

/* The assembler's emitters (tccasm.c, x86_64-asm.c). */
ST_FUNC void g(int c)
{
  ob(c);
}

ST_FUNC void gen_le16(int v)
{
  ob(v);
  ob(v >> 8);
}

ST_FUNC void gen_le32(int c)
{
  o32((uint32_t)c);
}

/* a 32-bit absolute field, sign-extended (R_X86_64_32S) when it names a symbol */
ST_FUNC void gen_addr32(int r, Sym *sym, int c)
{
  if ((r & VT_SYM) && !x86_dry && !nocode_wanted)
    greloca(cur_text_section, sym, ind, R_X86_64_32S, c), c = 0;
  gen_le32(c);
}

ST_FUNC void gen_addr64(int r, Sym *sym, int64_t c)
{
  if ((r & VT_SYM) && !x86_dry && !nocode_wanted)
    greloca(cur_text_section, sym, ind, R_X86_64_64, c), c = 0;
  o64((uint64_t)c);
}

/* a rip-relative field ending the instruction */
ST_FUNC void gen_addrpc32(int r, Sym *sym, int c)
{
  if (r & VT_SYM)
  {
    if (!x86_dry && !nocode_wanted)
      greloca(cur_text_section, sym, ind, R_X86_64_PC32, c - 4);
    c = 4;
  }
  gen_le32(c - 4);
}

/* A 4-byte PC-relative field referring to sym+addend, relative to the end of
 * the field (the instruction ends with it). */
static void o_pcrel(Sym *sym, int addend, int type)
{
  if (!x86_dry && !nocode_wanted)
    greloca(cur_text_section, sym, ind, type, addend - 4);
  o32(0);
}

/* REX prefix; emitted only when needed (w, an extended register, or a byte
 * access to sil/dil/spl/bpl). */
static void rex(int w, int reg, int index, int base, int byte_regs)
{
  int r = 0x40 | (w ? 8 : 0) | ((reg & 8) ? 4 : 0) | ((index & 8) ? 2 : 0) | ((base & 8) ? 1 : 0);
  if (r != 0x40 || (byte_regs && ((reg >= 4 && reg <= 7) || (base >= 4 && base <= 7))))
    ob(r);
}

/* ModRM (+ SIB) + displacement for [base + idx << scale + disp]; idx -1:
 * none (never rsp).  The shortest form: no displacement when it is 0 (not
 * for rbp / r13, whose mod 00 means something else), else disp8 when it
 * fits. */
static void modrm_sib(int reg, int base, int idx, int scale, int32_t disp)
{
  const int need_sib = idx >= 0 || (base & 7) == 4; /* rsp / r12 need a SIB */
  const int mod = disp == 0 && (base & 7) != 5 ? 0 : disp == (int8_t)disp ? 1 : 2;
  ob((mod << 6) | ((reg & 7) << 3) | (need_sib ? 4 : (base & 7)));
  if (need_sib)
    ob((scale << 6) | (((idx >= 0 ? idx : 4) & 7) << 3) | (base & 7));
  if (mod == 1)
    ob(disp & 0xFF);
  else if (mod == 2)
    o32((uint32_t)disp);
}

/* ModRM + displacement for [base + disp]. */
static void modrm_mem(int reg, int base, int32_t disp)
{
  modrm_sib(reg, base, -1, 0, disp);
}

static void modrm_rr(int reg, int rm)
{
  ob(0xC0 | ((reg & 7) << 3) | (rm & 7));
}

/* opcode bytes for a ModRM instruction: prefix 0x66 for 16-bit, REX, opcode. */
typedef struct
{
  int w, prefix66, byte;
} OpSize;

static OpSize opsize(int size)
{
  OpSize s = {size == 8, size == 2, size == 1};
  return s;
}

/* reg <- [base + idx << scale + disp], zero/sign-extended to 32/64 bits by
 * size/sign. */
static void emit_load_sib(int reg, int base, int idx, int scale, int32_t disp, int size, int is_signed, int w64)
{
  const int x = idx >= 0 ? idx : 0;
  switch (size)
  {
  case 1:
  case 2:
    rex(w64, reg, x, base, 0);
    ob(0x0F);
    ob((is_signed ? 0xBE : 0xB6) | (size == 2));
    break;
  case 4:
    if (is_signed && w64)
    {
      rex(1, reg, x, base, 0);
      ob(0x63); /* movsxd */
    }
    else
    {
      rex(0, reg, x, base, 0);
      ob(0x8B);
    }
    break;
  default:
    rex(1, reg, x, base, 0);
    ob(0x8B);
    break;
  }
  modrm_sib(reg, base, idx, scale, disp);
}

static void emit_load_mem(int reg, int base, int32_t disp, int size, int is_signed, int w64)
{
  emit_load_sib(reg, base, -1, 0, disp, size, is_signed, w64);
}

static void emit_store_sib(int reg, int base, int idx, int scale, int32_t disp, int size)
{
  OpSize s = opsize(size);
  if (s.prefix66)
    ob(0x66);
  rex(s.w, reg, idx >= 0 ? idx : 0, base, s.byte);
  ob(s.byte ? 0x88 : 0x89);
  modrm_sib(reg, base, idx, scale, disp);
}

static void emit_store_mem(int reg, int base, int32_t disp, int size)
{
  emit_store_sib(reg, base, -1, 0, disp, size);
}

/* Data defined elsewhere -- a shared library's stdout, an extern -- is
 * reached through its GOT entry: the executables are PIE, and this linker
 * gives library objects no copy relocation (upstream tinycc did the same).
 * Static data, data already defined in this file and functions (PLT) keep
 * the direct rip-relative form. */
static int x86_needs_got(Sym *sym)
{
  if (!sym || (sym->type.t & VT_STATIC))
    return 0;
  ElfSym *es = elfsym(sym);
  /* A function's address is PC-relative (its PLT entry when it is in
   * another object), except a weak one nothing here defines: it may stay
   * undefined, address 0, which only its GOT entry can hold -- a
   * PC-relative reference to it is the distance to 0. */
  if ((sym->type.t & VT_BTYPE) == VT_FUNC)
    return sym->a.weak && (!es || es->st_shndx == SHN_UNDEF);
  return !es || es->st_shndx == SHN_UNDEF;
}

/* reg <- the address of sym, from its GOT entry (mov sym@GOTPCREL(%rip)) */
static void emit_got_load(int reg, Sym *sym)
{
  rex(1, reg, 0, 0, 0);
  ob(0x8B);
  ob(0x05 | ((reg & 7) << 3));
  if (!x86_dry && !nocode_wanted)
    greloca(cur_text_section, sym, ind, R_X86_64_GOTPCREL, -4);
  o32(0);
}

/* rip-relative forms: [rip + sym + addend] */
static void emit_load_rip(int reg, Sym *sym, int addend, int size, int is_signed, int w64)
{
  if (x86_needs_got(sym))
  {
    emit_got_load(reg, sym);
    emit_load_mem(reg, reg, addend, size, is_signed, w64);
    return;
  }
  switch (size)
  {
  case 1:
  case 2:
    rex(w64, reg, 0, 0, 0);
    ob(0x0F);
    ob((is_signed ? 0xBE : 0xB6) | (size == 2));
    break;
  case 4:
    rex(is_signed && w64, reg, 0, 0, 0);
    ob(is_signed && w64 ? 0x63 : 0x8B);
    break;
  default:
    rex(1, reg, 0, 0, 0);
    ob(0x8B);
    break;
  }
  ob(0x05 | ((reg & 7) << 3));
  o_pcrel(sym, addend, R_X86_64_PC32);
}

static void emit_store_rip(int reg, Sym *sym, int addend, int size)
{
  if (x86_needs_got(sym))
  {
    const int tmp = reg == SCR1 ? SCR0 : SCR1;
    emit_got_load(tmp, sym);
    emit_store_mem(reg, tmp, addend, size);
    return;
  }
  OpSize s = opsize(size);
  if (s.prefix66)
    ob(0x66);
  rex(s.w, reg, 0, 0, s.byte);
  ob(s.byte ? 0x88 : 0x89);
  ob(0x05 | ((reg & 7) << 3));
  o_pcrel(sym, addend, R_X86_64_PC32);
}

static void emit_lea_mem(int reg, int base, int32_t disp)
{
  rex(1, reg, 0, base, 0);
  ob(0x8D);
  modrm_mem(reg, base, disp);
}

/* A run of `nwords` 4-byte copies between two spill slots (codegen.c's
 * LOAD/STORE pair peephole; ARM does it with LDM/STM): 8 bytes at a time
 * through the scratch register, a 4-byte tail.  The ranges do not overlap. */
ST_FUNC void tcc_gen_machine_spill_block_copy(int32_t src_spill_off, int32_t dst_spill_off, int nwords)
{
  int k = 0;
  for (; k + 2 <= nwords; k += 2)
  {
    emit_load_mem(SCR0, TREG_RBP, src_spill_off + 4 * k, 8, 0, 1);
    emit_store_mem(SCR0, TREG_RBP, dst_spill_off + 4 * k, 8);
  }
  if (k < nwords)
  {
    emit_load_mem(SCR0, TREG_RBP, src_spill_off + 4 * k, 4, 0, 1);
    emit_store_mem(SCR0, TREG_RBP, dst_spill_off + 4 * k, 4);
  }
}

static void emit_lea_rip(int reg, Sym *sym, int addend)
{
  if (x86_needs_got(sym))
  {
    emit_got_load(reg, sym);
    if (addend)
      emit_lea_mem(reg, reg, addend);
    return;
  }
  rex(1, reg, 0, 0, 0);
  ob(0x8D);
  ob(0x05 | ((reg & 7) << 3));
  o_pcrel(sym, addend, R_X86_64_PC32);
}

static void emit_mov_rr(int dst, int src, int w64)
{
  if (dst == src && w64)
    return;
  rex(w64, src, 0, dst, 0);
  ob(0x89);
  modrm_rr(src, dst);
}

static void emit_mov_ri(int dst, int64_t v, int w64)
{
  if (!w64 || v == (int64_t)(uint32_t)v)
  {
    rex(0, 0, 0, dst, 0); /* mov r32, imm32 zero-extends */
    ob(0xB8 | (dst & 7));
    o32((uint32_t)v);
  }
  else if (v == (int64_t)(int32_t)v)
  {
    rex(1, 0, 0, dst, 0);
    ob(0xC7);
    modrm_rr(0, dst);
    o32((uint32_t)v);
  }
  else
  {
    rex(1, 0, 0, dst, 0);
    ob(0xB8 | (dst & 7));
    o64((uint64_t)v);
  }
}

/* two-register ALU op: dst = dst OP src; opcode is the "r/m, reg" form */
static void emit_alu_rr(int opc, int dst, int src, int w64)
{
  rex(w64, src, 0, dst, 0);
  ob(opc);
  modrm_rr(src, dst);
}

static void emit_push(int r)
{
  rex(0, 0, 0, r, 0);
  ob(0x50 | (r & 7));
}

static void emit_pop(int r)
{
  rex(0, 0, 0, r, 0);
  ob(0x58 | (r & 7));
}

/* add/sub rsp, imm32 */
static void emit_rsp_adjust(int bytes)
{
  if (bytes == 0)
    return;
  rex(1, 0, 0, TREG_RSP, 0);
  ob(0x81);
  modrm_rr(bytes > 0 ? 0 : 5, TREG_RSP);
  o32((uint32_t)(bytes > 0 ? bytes : -bytes));
}

/* movq xmm, r64 / movq r64, xmm */
static void emit_movq_xr(int xmm, int r)
{
  ob(0x66);
  rex(1, xmm, 0, r, 0);
  ob(0x0F);
  ob(0x6E);
  modrm_rr(xmm, r);
}

static void emit_movq_rx(int r, int xmm)
{
  ob(0x66);
  rex(1, xmm, 0, r, 0);
  ob(0x0F);
  ob(0x7E);
  modrm_rr(xmm, r);
}

/* r <- an xmm register's value of `size` bytes: a float by movd, which
 * clears the upper half (the xmm's next lane is whatever an op left there) */
static void emit_xmm_to_gpr(int r, int xmm, int size)
{
  if (size >= 8)
  {
    emit_movq_rx(r, xmm);
    return;
  }
  ob(0x66);
  rex(0, xmm, 0, r, 0);
  ob(0x0F);
  ob(0x7E);
  modrm_rr(xmm, r);
}

static void emit_shift_imm(int n, int r, int amount, int w64);

/* movdqu xmm, [base+disp] / movdqu [base+disp], xmm */
static void emit_movdqu(int xmm, int base, int32_t disp, int store)
{
  ob(0xF3);
  rex(0, xmm, 0, base, 0);
  ob(0x0F);
  ob(store ? 0x7F : 0x6F);
  modrm_mem(xmm, base, disp);
}

/* movq [base+disp], xmm */
static void emit_movq_store(int xmm, int base, int32_t disp)
{
  ob(0x66);
  rex(0, xmm, 0, base, 0);
  ob(0x0F);
  ob(0xD6);
  modrm_mem(xmm, base, disp);
}

/* ---- operands --------------------------------------------------------------- */

static int btype_size(int btype)
{
  switch (btype)
  {
  case IROP_BTYPE_INT8:
    return 1;
  case IROP_BTYPE_INT16:
    return 2;
  case IROP_BTYPE_INT64:
  case IROP_BTYPE_FLOAT64:
  case IROP_BTYPE_FUNC: /* a function value is its address */
    return 8;
  default:
    return 4;
  }
}

static int mop_size(const MachineOperand *m)
{
  return m->is_64bit ? 8 : btype_size(m->btype);
}

static int is_fp(const MachineOperand *m)
{
  return m->btype == IROP_BTYPE_FLOAT32 || m->btype == IROP_BTYPE_FLOAT64;
}

static int x86_reg_ok(int r)
{
  return r >= 0 && r < 16 && r != TREG_RSP && r != TREG_RBP;
}

static void unsupported(const char *what, const MachineOperand *m)
{
  tcc_error("x86_64 backend: %s not implemented yet (operand kind %d, btype %d, reg %d, vreg %#x)", what,
            m ? m->kind : -1, m ? m->btype : -1, m && m->kind == MACH_OP_REG ? m->u.reg.r0 : -1, m ? m->vreg : -1);
}

static void emit_chain_level(int reg, int level);
static int chain_depth(const MachineOperand *m);

/* The memory an operand names when it is used as a LOAD source / STORE
 * destination: base register + displacement, or a symbol. */
typedef struct
{
  int base; /* -1: rip-relative symbol */
  int32_t disp;
  Sym *sym;
} MemRef;

/* For a LOAD/STORE address operand: SPILL/FRAME_ADDR/PARAM_STACK name their
 * slot, SYMBOL its object, REG+deref the register's target, SPILL+deref the
 * slot's pointer (LLOCAL; loaded into `tmp`). */
static MemRef mem_of(const MachineOperand *m, int tmp)
{
  MemRef r = {TREG_RBP, 0, NULL};
  switch (m->kind)
  {
  case MACH_OP_SPILL:
    if (m->needs_deref)
    {
      emit_load_mem(tmp, TREG_RBP, m->u.spill.offset, 8, 0, 1);
      r.base = tmp;
      return r;
    }
    r.disp = m->u.spill.offset;
    return r;
  case MACH_OP_FRAME_ADDR:
    r.disp = m->u.frame.offset;
    return r;
  case MACH_OP_PARAM_STACK:
    r.disp = 16 + m->u.param.offset;
    return r;
  case MACH_OP_SYMBOL:
    r.base = -1;
    r.sym = m->u.sym.sym;
    r.disp = m->u.sym.addend;
    return r;
  case MACH_OP_CHAIN_REL: /* a capture: the parent's slot, through the chain */
    emit_chain_level(tmp, chain_depth(m));
    r.base = tmp;
    r.disp = m->u.chain.offset;
    return r;
  case MACH_OP_REG:
    if (m->needs_deref && x86_reg_ok(m->u.reg.r0))
    {
      r.base = m->u.reg.r0;
      return r;
    }
    break;
  case MACH_OP_IMM: /* an absolute address: *(volatile unsigned *)8000 */
    if (m->needs_deref)
    {
      emit_mov_ri(tmp, m->u.imm.val, 1);
      r.base = tmp;
      return r;
    }
    break;
  default:
    break;
  }
  unsupported("memory operand", m);
  return r;
}

static void load_from(int reg, MemRef mr, int size, int is_signed, int w64)
{
  if (mr.base < 0)
    emit_load_rip(reg, mr.sym, mr.disp, size, is_signed, w64);
  else
    emit_load_mem(reg, mr.base, mr.disp, size, is_signed, w64);
}

static void store_to(int reg, MemRef mr, int size)
{
  if (mr.base < 0)
    emit_store_rip(reg, mr.sym, mr.disp, size);
  else
    emit_store_mem(reg, mr.base, mr.disp, size);
}

static int param_is_struct(int vreg)
{
  IRLiveInterval *iv = tcc_state->ir ? tcc_ir_get_live_interval(tcc_state->ir, vreg) : NULL;
  return iv && iv->is_struct;
}

/* reg <- the operand's VALUE (64-bit register; narrower values extended by
 * their signedness). */
static void emit_extend_rr(int dst, int src, int size, int is_signed);

static void load_value(int reg, const MachineOperand *m)
{
  const int size = mop_size(m);
  const int sgn = !m->is_unsigned && !is_fp(m);
  switch (m->kind)
  {
  case MACH_OP_REG:
    if (!x86_reg_ok(m->u.reg.r0))
      break;
    if (m->needs_deref)
      emit_load_mem(reg, m->u.reg.r0, 0, size, sgn, 1);
    else if (size >= 8 || is_fp(m))
      emit_mov_rr(reg, m->u.reg.r0, 1);
    else if (size < 4 && m->vreg >= 0 && TCCIR_DECODE_VREG_TYPE(m->vreg) == TCCIR_VREG_TYPE_TEMP)
      emit_extend_rr(reg, m->u.reg.r0, 4, 0); /* a TEMP's word image, as its slot is read */
    else
      /* A register home is read as its slot would be: the value's low bytes
       * extended by this operand's type (the upper half of the register is
       * whatever the last write left: a 64-bit value narrowed by a copy) */
      emit_extend_rr(reg, m->u.reg.r0, size, sgn);
    return;
  case MACH_OP_VFP_REG:
    emit_xmm_to_gpr(reg, m->u.reg.r0, size);
    /* an int read out of an xmm home (a word loaded as float bits, then used as int): movd zero-extends */
    if (size == 4 && sgn)
      emit_extend_rr(reg, reg, 4, 1);
    return;
  case MACH_OP_IMM:
    if (m->needs_deref)
    {
      load_from(reg, mem_of(m, reg), size, sgn, 1);
      return;
    }
    emit_mov_ri(reg, size == 8 ? m->u.imm.val : (sgn ? (int64_t)(int32_t)m->u.imm.val : (int64_t)(uint32_t)m->u.imm.val),
                1);
    return;
  case MACH_OP_PARAM_STACK:
    /* A bare offset into the incoming argument area, not an lvalue, is the
     * slot's address (&param of a MEMORY-class struct, which stays in the
     * caller's area), and so is a struct parameter's vreg (a struct value is
     * its address; ARM copies such structs into a frame home instead); a
     * scalar parameter vreg living there is its value. */
    if (!m->needs_deref && (m->vreg < 0 || param_is_struct(m->vreg)))
    {
      emit_lea_mem(reg, TREG_RBP, 16 + m->u.param.offset);
      return;
    }
    load_from(reg, mem_of(m, reg), size, sgn, 1);
    return;
  case MACH_OP_SPILL:
    /* A vreg's own slot holds its register image as a word (store_value
     * writes a narrow TEMP extended): read the word, not the narrow type
     * re-extended by this operand's signedness -- an unsigned char read as
     * signed became 0xffffff81 (ra:known_ext turns `AND #255` into a copy
     * of such a value). */
    /* Only a TEMP's: a variable or parameter may be written through memory
     * at its own width (an address-taken int16_t a library call stores to),
     * so it is read by its type. */
    if (!m->needs_deref && size < 4 && !is_fp(m) && m->vreg >= 0 &&
        TCCIR_DECODE_VREG_TYPE(m->vreg) == TCCIR_VREG_TYPE_TEMP)
    {
      load_from(reg, mem_of(m, reg), 4, 0, 1);
      return;
    }
    load_from(reg, mem_of(m, reg), size, sgn, 1);
    return;
  case MACH_OP_CHAIN_REL:
    if (m->is_addr)
    {
      MemRef r = mem_of(m, reg);
      emit_lea_mem(reg, r.base, r.disp);
      return;
    }
    load_from(reg, mem_of(m, reg), size, sgn, 1);
    return;
  case MACH_OP_FRAME_ADDR:
    if (m->needs_deref)
      emit_load_mem(reg, TREG_RBP, m->u.frame.offset, size, sgn, 1);
    else
      emit_lea_mem(reg, TREG_RBP, m->u.frame.offset);
    return;
  case MACH_OP_SYMBOL:
    if (m->needs_deref)
      emit_load_rip(reg, m->u.sym.sym, m->u.sym.addend, size, sgn, 1);
    else
      emit_lea_rip(reg, m->u.sym.sym, m->u.sym.addend);
    return;
  default:
    break;
  }
  unsupported("operand", m);
}


/* dest <- reg (a value; dest says where it lives and how wide it is). */
/* reg <- reg's low `size` bytes, sign- or zero-extended to 64 bits */
/* dst <- src's low `size` bytes, sign- or zero-extended to 64 bits (one
 * movsxd / mov r32 / movsx / movzx) */
static void emit_extend_rr(int dst, int src, int size, int is_signed)
{
  if (size == 4)
  {
    rex(is_signed, dst, 0, src, 0);
    ob(is_signed ? 0x63 : 0x8B); /* movsxd dst, src32 / mov dst32, src32 */
    modrm_rr(dst, src);
    return;
  }
  rex(1, dst, 0, src, size == 1);
  ob(0x0F);
  ob((is_signed ? 0xBE : 0xB6) | (size == 2));
  modrm_rr(dst, src);
}

static void emit_extend(int reg, int size, int is_signed)
{
  if (size == 4)
  {
    if (is_signed)
    {
      rex(1, reg, 0, reg, 0); /* movsxd */
      ob(0x63);
    }
    else
    {
      rex(0, reg, 0, reg, 0); /* mov r32, r32 */
      ob(0x89);
    }
    modrm_rr(reg, reg);
    return;
  }
  rex(1, reg, 0, reg, size == 1);
  ob(0x0F);
  ob((is_signed ? 0xBE : 0xB6) | (size == 2));
  modrm_rr(reg, reg);
}

static void store_value(const MachineOperand *d, int reg)
{
  int size = mop_size(d);
  /* A vreg's own home -- its register or spill slot -- holds the register
   * image as a word, as ARM's: a copy passes the bits through, and only a
   * narrow load or an explicit extension sets the upper ones (what
   * ra:known_ext's masks assume; re-extending by the destination's type
   * turned an unsigned byte copied into a signed-typed TEMP into 0xffffff81).
   * Reads of the slot load the word.  Only a real vreg's: the allocator
   * gives those at least 4 bytes, while a SPILL with no vreg names a
   * byte-sized local (the halves of a _Complex char). */
  const int vt = d->vreg >= 0 ? TCCIR_DECODE_VREG_TYPE(d->vreg) : 0;
  if (size < 4 && !d->needs_deref && (d->kind == MACH_OP_REG || d->kind == MACH_OP_SPILL) && !is_fp(d) &&
      (vt == TCCIR_VREG_TYPE_VAR || vt == TCCIR_VREG_TYPE_TEMP || vt == TCCIR_VREG_TYPE_PARAM))
    size = 4;
  switch (d->kind)
  {
  case MACH_OP_REG:
    if (!x86_reg_ok(d->u.reg.r0))
      break;
    if (d->needs_deref)
      emit_store_mem(reg, d->u.reg.r0, 0, size);
    else
      emit_mov_rr(d->u.reg.r0, reg, 1);
    return;
  case MACH_OP_VFP_REG:
    emit_movq_xr(d->u.reg.r0, reg);
    return;
  case MACH_OP_SPILL:
    if (!d->needs_deref)
    {
      emit_store_mem(reg, TREG_RBP, d->u.spill.offset, size);
      return;
    }
    store_to(reg, mem_of(d, reg == SCR1 ? SCR0 : SCR1), mop_size(d));
    return;
  case MACH_OP_PARAM_STACK:
  case MACH_OP_FRAME_ADDR:
  case MACH_OP_SYMBOL:
  case MACH_OP_CHAIN_REL:
    store_to(reg, mem_of(d, reg == SCR1 ? SCR0 : SCR1), size);
    return;
  default:
    break;
  }
  unsupported("destination", d);
}

/* Inline asm operand moves (x86_64-asm.c asm_gen_code). */
void tcc_gen_mach_load_to_reg(int dest_reg, const MachineOperand *op)
{
  load_value(dest_reg, op);
}

void tcc_gen_mach_store_from_reg(int src_reg, const MachineOperand *op)
{
  store_value(op, src_reg);
}

/* ---- static chain (nested functions) ------------------------------------------ */

/* The chain a nested function receives is its parent's frame top -- rbp,
 * since IR frame offsets are rbp-relative -- in r10 at the call (gcc's
 * register).  The callee's prologue parks it at X86_CHAIN_SLOT (frame offset
 * -8, reserved by ir/gen/params.c); captures (MACH_OP_CHAIN_REL) and further
 * calls read it from there, so it never occupies a register in the body and
 * r10 stays the scratch it is everywhere else. */
#define X86_CHAIN_SLOT (-8)

static int x86_pending_chain = -1; /* SET_CHAIN level for the next call, -1: none */

/* reg = the static chain at `level`: this frame's top for 0, else the
 * incoming chain walked up level - 1 frames through each one's chain slot. */
static void emit_chain_level(int reg, int level)
{
  if (level <= 0)
  {
    emit_mov_rr(reg, TREG_RBP, 1);
    return;
  }
  emit_load_mem(reg, TREG_RBP, X86_CHAIN_SLOT, 8, 0, 1);
  for (int h = 1; h < level; h++)
    emit_load_mem(reg, reg, X86_CHAIN_SLOT, 8, 0, 1);
}

static int chain_depth(const MachineOperand *m)
{
  return tcc_state->ir->captures[m->u.chain.chain_index].chain_depth;
}

ST_FUNC void tcc_gen_machine_set_chain(int level)
{
  x86_pending_chain = level;
}

ST_FUNC void tcc_gen_machine_chain_reset(void)
{
  x86_pending_chain = -1;
}

/* The chain lives in its frame slot, which no call clobbers. */
ST_FUNC void tcc_gen_machine_restore_chain(void)
{
}

/* ARM-only instruction forms the generic code asks about: none here (their
 * mop hooks are stubs, never reached). */
ST_FUNC int tcc_machine_has_ffma(void)
{
  return 0;
}

ST_FUNC int tcc_machine_has_smulxy(void)
{
  return 0;
}

ST_FUNC int tcc_gen_machine_can_or_flag(MachineOperand x, MachineOperand dest)
{
  (void)x;
  (void)dest;
  return 0;
}

/* The address of a nested function: a trampoline in this activation's
 * 24-byte frame block at `packed >> 8` (nested.c) --
 *   49 BA <chain:8>   movabs r10, chain
 *   49 BB <fn:8>      movabs r11, fn
 *   41 FF E3          jmp    *r11
 * -- written with plain stores; dest gets the block's address.  It runs from
 * the stack, as gcc's nested-function trampolines do. */
ST_FUNC void tcc_gen_machine_init_trampoline_mop(MachineOperand dest, IROperand target, int64_t packed)
{
  Sym *fn = irop_get_sym(target);
  if (!fn)
    tcc_error("internal error: INIT_CHAIN_SLOT without a nested function symbol");
  const int level = (int)(packed & 0xff);
  const int off = (int)(packed >> 8);
  /* code on the stack: this unit asks for an executable one (the linker's
     PT_GNU_STACK, tccelf_layout.c), as gcc marks .note.GNU-stack "x" */
  Section *gs = find_section(tcc_state, ".note.GNU-stack"); /* a marker: never loaded */
  gs->sh_flags = (gs->sh_flags & ~SHF_ALLOC) | SHF_EXECINSTR;
  emit_mov_ri(SCR0, 0xBA49, 0);
  emit_store_mem(SCR0, TREG_RBP, off + 0, 2);
  emit_chain_level(SCR0, level);
  emit_store_mem(SCR0, TREG_RBP, off + 2, 8);
  emit_mov_ri(SCR0, 0xBB49, 0);
  emit_store_mem(SCR0, TREG_RBP, off + 10, 2);
  emit_lea_rip(SCR0, fn, 0);
  emit_store_mem(SCR0, TREG_RBP, off + 12, 8);
  emit_mov_ri(SCR0, 0x00E3FF41, 0);
  emit_store_mem(SCR0, TREG_RBP, off + 20, 4);
  emit_lea_mem(SCR0, TREG_RBP, off);
  dest.is_64bit = 1;
  store_value(&dest, SCR0);
}

/* The chain slot in .data a nested function's trampoline reads. */
ST_FUNC void tcc_gen_machine_init_chain_slot(IROperand src1, int level)
{
  Sym *chain_sym = irop_get_sym(src1);
  if (!chain_sym)
    tcc_error("internal error: INIT_CHAIN_SLOT without chain slot symbol");
  emit_chain_level(SCR0, level);
  emit_store_rip(SCR0, chain_sym, 0, 8);
}

/* A nested function's address: a trampoline in .text that loads the chain
 * from its .data slot (INIT_CHAIN_SLOT) -- no executable stack, one live
 * activation per nested function, as on ARM.
 *     mov r10, [rip + chain_slot]
 *     jmp func */
ST_FUNC addr_t gen_nested_func_trampoline(Sym *chain_slot_sym, Sym *func_sym)
{
  const int save_dry = x86_dry, save_nocode = nocode_wanted;
  x86_dry = 0;
  nocode_wanted = 0;
  const addr_t start = ind;
  rex(1, TREG_R10, 0, 0, 0);
  ob(0x8B);
  ob(0x05 | ((TREG_R10 & 7) << 3));
  o_pcrel(chain_slot_sym, 0, R_X86_64_PC32);
  ob(0xE9);
  o_pcrel(func_sym, 0, R_X86_64_PLT32);
  cur_text_section->data_offset = ind;
  x86_dry = save_dry;
  nocode_wanted = save_nocode;
  return start;
}

/* ---- non-local goto (a nested function's goto to its parent's __label__) ---- */

/* The jmp_buf's address: a frame address in the parent, a capture (the
 * parent's buffer through the chain) in the nested function. */
static void nl_buf_address(int reg, const MachineOperand *buf)
{
  if (buf->kind == MACH_OP_CHAIN_REL)
  {
    emit_chain_level(reg, chain_depth(buf));
    emit_lea_mem(reg, reg, buf->u.chain.offset);
  }
  else if (buf->kind == MACH_OP_FRAME_ADDR && !buf->needs_deref)
    emit_lea_mem(reg, TREG_RBP, buf->u.frame.offset);
  else
    load_value(reg, buf);
}

/* buf: rbx rbp r12 r13 r14 r15 rsp resume (8 bytes each); dest = 0, or 1
 * when NL_LONGJMP lands on the resume address. */
ST_FUNC void tcc_gen_machine_nl_setjmp_mop(MachineOperand buf, MachineOperand dest)
{
  static const int saved[7] = {TREG_RBX, TREG_RBP, TREG_R12, TREG_R13, TREG_R14, TREG_R15, TREG_RSP};
  nl_buf_address(SCR1, &buf);
  for (int k = 0; k < 7; k++)
    emit_store_mem(saved[k], SCR1, 8 * k, 8);
  rex(1, SCR0, 0, 0, 0); /* lea r11, [rip + resume] */
  ob(0x8D);
  ob(0x05 | ((SCR0 & 7) << 3));
  o32(0);
  const int lea_field = ind - 4;
  emit_store_mem(SCR0, SCR1, 56, 8);
  emit_mov_ri(SCR0, 0, 0);
  ob(0xEB); /* jmp end */
  ob(0);
  const int jmp_field = ind - 1;
  const int resume = ind;
  emit_mov_ri(SCR0, 1, 0);
  if (!x86_dry && !nocode_wanted)
  {
    write32le(cur_text_section->data + lea_field, (uint32_t)(resume - (lea_field + 4)));
    cur_text_section->data[jmp_field] = (unsigned char)(ind - (jmp_field + 1));
  }
  store_value(&dest, SCR0);
}
static int reg_in_place(const MachineOperand *m, int w64);
static int x86_widen_feeds_pair(TCCIRState *ir, int a_idx);
static int x86_prev_insn(TCCIRState *ir, int i);
static int x86_ext_pair_direct(TCCIRState *ir, int second_idx);
static int x86_ubfx_feeds_zext(TCCIRState *ir, int u_idx);
static int x86_load_feeds_ubfx(TCCIRState *ir, int l_idx);
static int x86_load_ubfx_reg(TCCIRState *ir, int u);

ST_FUNC void tcc_gen_machine_nl_longjmp_mop(MachineOperand buf)
{
  static const int saved[7] = {TREG_RBX, TREG_RBP, TREG_R12, TREG_R13, TREG_R14, TREG_R15, TREG_RSP};
  nl_buf_address(SCR1, &buf);
  for (int k = 0; k < 7; k++)
    emit_load_mem(saved[k], SCR1, 8 * k, 8, 0, 1);
  rex(0, 0, 0, SCR1, 0); /* jmp [r10 + 56] */
  ob(0xFF);
  modrm_mem(4, SCR1, 56);
}

/* ---- __builtin_prefetch, __builtin_apply_args / __builtin_apply ------------- */

static const int x86_arg_gpr[6];
static void load_xmm_mem(int x, int base, int32_t off, int n);
static void load_xmm(int x, const MachineOperand *m);
static void store_xmm(const MachineOperand *d, int x);

/* A hint, never a fault: prefetcht0 for reads and writes alike (prefetchw is
 * not on every x86_64). */
ST_FUNC void tcc_gen_machine_prefetch_mop(MachineOperand addr, int rw)
{
  (void)rw;
  load_value(SCR0, &addr);
  rex(0, 0, 0, SCR0, 0);
  ob(0x0F);
  ob(0x18);
  ob(0x08 | (SCR0 & 7)); /* prefetcht0 (%r11) */
}

/* The apply_args block (frontend: 120 bytes at apply_args_offset): the
 * incoming stack arguments' address, rdi rsi rdx rcx r8 r9, the low halves of
 * xmm0-7.  The prologue fills it (func_save_apply_args). */
static void apply_args_save(void)
{
  const int off = tcc_state->apply_args_offset;
  emit_lea_mem(SCR0, TREG_RBP, 16);
  emit_store_mem(SCR0, TREG_RBP, off, 8);
  for (int k = 0; k < 6; k++)
    emit_store_mem(x86_arg_gpr[k], TREG_RBP, off + 8 + 8 * k, 8);
  for (int x = 0; x < 8; x++)
    emit_movq_store(x, TREG_RBP, off + 56 + 8 * x);
}

ST_FUNC void tcc_gen_machine_builtin_apply_args_mop(MachineOperand dest)
{
  emit_lea_mem(SCR0, TREG_RBP, tcc_state->apply_args_offset);
  dest.is_64bit = 1;
  store_value(&dest, SCR0);
}

/* Call fn with the registers of an apply_args block (register arguments
 * only, as on ARM); dest = rax. */
ST_FUNC void tcc_gen_machine_builtin_apply_mop(MachineOperand fn, MachineOperand args, MachineOperand size, MachineOperand dest)
{
  (void)size;
  load_value(SCR1, &fn);
  load_value(SCR0, &args);
  for (int k = 0; k < 6; k++)
    emit_load_mem(x86_arg_gpr[k], SCR0, 8 + 8 * k, 8, 0, 1);
  for (int x = 0; x < 8; x++)
    load_xmm_mem(x, SCR0, 56 + 8 * x, 8);
  emit_mov_ri(TREG_RAX, 8, 0); /* %al: vector registers (a variadic callee) */
  if (x86_push_depth & 8)
    emit_rsp_adjust(-8);
  rex(0, 0, 0, SCR1, 0); /* call *%r10 */
  ob(0xFF);
  modrm_rr(2, SCR1);
  if (x86_push_depth & 8)
    emit_rsp_adjust(8);
  emit_mov_rr(SCR0, TREG_RAX, 1);
  store_value(&dest, SCR0);
}

/* ---- __builtin_setjmp / __builtin_longjmp ---------------------------------- */

/* GCC's 5-word buffer (callers pass `void *buf[5]`):
 *   buf[0] rbp, buf[1] resume address, buf[2] rsp, buf[3] the hidden save area
 * The area (frontend: 8 words in this function's frame, alive as long as a
 * longjmp to the buffer is legal) holds rbx r12 r13 r14 r15: the allocator
 * keeps values in them across the setjmp.  dest = 0, or 1 after a longjmp. */
static const int x86_sj_saved[5] = {TREG_RBX, TREG_R12, TREG_R13, TREG_R14, TREG_R15};

ST_FUNC void tcc_gen_machine_setjmp_mop(MachineOperand buf, MachineOperand area, MachineOperand dest)
{
  if (buf.kind == MACH_OP_NONE)
    emit_mov_ri(SCR1, 0, 1);
  else
    load_value(SCR1, &buf);
  if (area.kind == MACH_OP_FRAME_ADDR)
    emit_lea_mem(SCR0, TREG_RBP, area.u.frame.offset);
  else
    load_value(SCR0, &area);
  for (int k = 0; k < 5; k++)
    emit_store_mem(x86_sj_saved[k], SCR0, 8 * k, 8);
  emit_store_mem(SCR0, SCR1, 24, 8);
  emit_store_mem(TREG_RBP, SCR1, 0, 8);
  emit_store_mem(TREG_RSP, SCR1, 16, 8);
  rex(1, SCR0, 0, 0, 0); /* lea r11, [rip + resume] */
  ob(0x8D);
  ob(0x05 | ((SCR0 & 7) << 3));
  o32(0);
  const int lea_field = ind - 4;
  emit_store_mem(SCR0, SCR1, 8, 8);
  emit_mov_ri(SCR0, 0, 0);
  ob(0xEB); /* jmp end */
  ob(0);
  const int jmp_field = ind - 1;
  const int resume = ind;
  emit_mov_ri(SCR0, 1, 0);
  if (!x86_dry && !nocode_wanted)
  {
    write32le(cur_text_section->data + lea_field, (uint32_t)(resume - (lea_field + 4)));
    cur_text_section->data[jmp_field] = (unsigned char)(ind - (jmp_field + 1));
  }
  store_value(&dest, SCR0);
}

ST_FUNC void tcc_gen_machine_longjmp_mop(MachineOperand buf)
{
  load_value(SCR1, &buf);
  emit_load_mem(SCR0, SCR1, 24, 8, 0, 1);
  for (int k = 0; k < 5; k++)
    emit_load_mem(x86_sj_saved[k], SCR0, 8 * k, 8, 0, 1);
  emit_load_mem(TREG_RBP, SCR1, 0, 8, 0, 1);
  emit_load_mem(TREG_RSP, SCR1, 16, 8, 0, 1);
  rex(0, 0, 0, SCR1, 0); /* jmp [r10 + 8] */
  ob(0xFF);
  modrm_mem(4, SCR1, 8);
}

/* A loop head (IRQuadCompact.align_target: backward-branch targets and the
 * forward ones inside a loop) starts on a 16-byte boundary, as gcc's
 * `.p2align 4,,10`: the pad, multi-byte NOPs executed once on entry, is
 * skipped when it would take more than 10 bytes.  ARM's word size (`align`)
 * does not apply. */
ST_FUNC void tcc_gen_machine_align_branch_target(int align, int widen_from)
{
  static const unsigned char nops[9][9] = {
      {0x90},
      {0x66, 0x90},
      {0x0F, 0x1F, 0x00},
      {0x0F, 0x1F, 0x40, 0x00},
      {0x0F, 0x1F, 0x44, 0x00, 0x00},
      {0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00},
      {0x0F, 0x1F, 0x80, 0x00, 0x00, 0x00, 0x00},
      {0x0F, 0x1F, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00},
      {0x66, 0x0F, 0x1F, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00},
  };
  (void)align;
  (void)widen_from;
  int pad = (32 - (int)(ind & 31)) & 31;
  if (pad > 15)
    pad = (16 - (int)(ind & 15)) & 15;
  if (pad > 10)
    return;
  while (pad > 0)
  {
    const int n = pad > 9 ? 9 : pad;
    for (int k = 0; k < n; k++)
      ob(nops[n - 1][k]);
    pad -= n;
  }
}

/* ---- frame ------------------------------------------------------------------ */

static const int x86_arg_gpr[6] = {TREG_RDI, TREG_RSI, TREG_RDX, TREG_RCX, TREG_R8, TREG_R9};
static const int x86_callee_saved[5] = {TREG_RBX, TREG_R12, TREG_R13, TREG_R14, TREG_R15};

static int saved_slot(int k)
{
  return -x86_locals - 8 * (k + 1);
}

/* The incoming argument registers are parked below the callee-saved slots in
 * the SysV register save area's layout -- rdi rsi rdx rcx r8 r9 at +0..47,
 * xmm0-7 at +48 + 16*n (low 8 bytes) -- so va_list.reg_save_area can point at
 * it (__tcc_va_start below). */
#define X86_RSA_SIZE 176
static int rsa_base(void)
{
  return -x86_locals - 8 * 5 - X86_RSA_SIZE;
}

static int argsave_slot(int gpr)
{
  int k;
  for (k = 0; k < 6; k++)
    if (x86_arg_gpr[k] == gpr)
      break;
  return rsa_base() + 8 * k;
}

static int xmmsave_slot(int x)
{
  return rsa_base() + 48 + 16 * x;
}

/* One parameter's way in: a register-to-register move of the prologue's
 * parallel copy. */
typedef struct
{
  int dst, src;
} X86ParamMove;

/* Copy every incoming argument register (GPRs, or xmm with `xmm`) to its
 * parameter's register home at once: a move runs when no other pending move still reads its destination;
 * a cycle is broken by saving one destination in SCR0 first. */
static void emit_movq_xx(int dst, int src);

static void x86_parallel_moves(X86ParamMove *mv, int n, int xmm)
{
  while (n > 0)
  {
    int k, done = 0;
    for (k = 0; k < n; k++)
    {
      int j, blocked = 0;
      for (j = 0; j < n && !blocked; j++)
        blocked = j != k && mv[j].src == mv[k].dst;
      if (blocked)
        continue;
      if (xmm)
        emit_movq_xx(mv[k].dst, mv[k].src);
      else
        emit_mov_rr(mv[k].dst, mv[k].src, 1);
      mv[k] = mv[--n];
      done = 1;
      break;
    }
    if (done)
      continue;
    /* every destination is still a source: a cycle */
    const int d = mv[0].dst, t = xmm ? XS0 : SCR0;
    if (xmm)
      emit_movq_xx(t, d);
    else
      emit_mov_rr(t, d, 1);
    for (k = 0; k < n; k++)
      if (mv[k].src == d)
        mv[k].src = t;
  }
}

ST_FUNC void tcc_gen_machine_prolog(int leaffunc, uint64_t used_registers, int stack_size,
                                    uint32_t extra_prologue_regs)
{
  TCCIRState *ir = tcc_state->ir;
  (void)leaffunc;
  (void)extra_prologue_regs;
  x86_locals = (stack_size + 7) & ~7;
  x86_push_depth = 0;
  x86_saved = 0;
  x86_fcmp_flags = 0;

  /* The register save area only for va_start. */
  const int park = ir && ir->is_variadic;

  /* locals, five callee-saved slots, the register save area; 16-aligned */
  const int frame = (x86_locals + 8 * 5 + (park ? X86_RSA_SIZE : 0) + 15) & ~15;

  emit_push(TREG_RBP);
  emit_mov_rr(TREG_RBP, TREG_RSP, 1);
  emit_rsp_adjust(-frame);
  if (ir && ir->has_static_chain)
    emit_store_mem(TREG_R10, TREG_RBP, X86_CHAIN_SLOT, 8);
  if (ir && tcc_state->func_save_apply_args)
    apply_args_save();

  for (int k = 0; k < 5; k++)
    if (used_registers & (1ull << x86_callee_saved[k]))
    {
      x86_saved |= 1u << k;
      emit_store_mem(x86_callee_saved[k], TREG_RBP, saved_slot(k), 8);
    }

  if (!ir)
    return;

  if (park)
  {
    /* Park every incoming argument register; each home loads its copy. */
    for (int k = 0; k < 6; k++)
      emit_store_mem(x86_arg_gpr[k], TREG_RBP, argsave_slot(x86_arg_gpr[k]), 8);
    for (int x = 0; x < 8; x++)
      emit_movq_store(x, TREG_RBP, xmmsave_slot(x));
  }

  /* Without the park, three rounds: frame homes first (every incoming
   * register still intact), then the GPR-to-GPR parallel copy, then the homes
   * loaded from elsewhere (an xmm, the caller's argument area), whose
   * destinations no pending move reads any more. */
  X86ParamMove moves[6], xmoves[8];
  int nmoves = 0, nxmoves = 0;
  for (int round = 0; round < 2; round++)
  {
    for (int vreg = 0; vreg < ir->next_parameter; ++vreg)
    {
      IRLiveInterval *iv = tcc_ir_get_live_interval(ir, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_PARAM, vreg));
      if (!iv)
        continue;
      const int in = iv->incoming_reg0;
      const int r0 = iv->allocation.r0;
      const int size = (iv->is_llong || iv->is_double) ? 8 : 4;
      const int in_frame = iv->allocation.offset != 0;
      if (in < 0)
      {
        /* Stack-passed: a register home is loaded now; otherwise it stays in
         * the caller's argument area and is read as a PARAM_STACK operand. */
        if (round == 0 && in_frame)
        {
          /* A frame home (a nested function's capture): copy it in. */
          emit_load_mem(SCR0, TREG_RBP, 16 + iv->original_offset, 8, 0, 1);
          emit_store_mem(SCR0, TREG_RBP, iv->allocation.offset, size);
        }
        else if (round == 1 && !in_frame && x86_reg_ok(r0))
          emit_load_mem(r0, TREG_RBP, 16 + iv->original_offset, 8, 0, 1);
        else if (round == 1 && !in_frame && LS_IS_VFP_REG(r0) && !park)
          continue; /* loaded after the xmm copy below */
        else if (round == 1 && !in_frame)
        {
          iv->allocation.r0 = PREG_NONE;
          iv->allocation.r1 = PREG_NONE;
        }
        continue;
      }
      const int in_xmm = LS_IS_VFP_REG(in);
      if (park)
      {
        if (round == 1)
          continue;
        const int slot = in_xmm ? xmmsave_slot(LS_VFP_REG_NUM(in)) : argsave_slot(in);
        if (in_frame)
        {
          emit_load_mem(SCR0, TREG_RBP, slot, 8, 0, 1);
          emit_store_mem(SCR0, TREG_RBP, iv->allocation.offset, size);
        }
        else if (LS_IS_VFP_REG(r0))
        {
          emit_load_mem(SCR0, TREG_RBP, slot, 8, 0, 1);
          emit_movq_xr(LS_VFP_REG_NUM(r0), SCR0);
        }
        else if (x86_reg_ok(r0))
          emit_load_mem(r0, TREG_RBP, slot, 8, 0, 1);
        continue;
      }
      if (round == 0 && in_frame)
      {
        if (in_xmm)
        {
          emit_movq_rx(SCR0, LS_VFP_REG_NUM(in));
          emit_store_mem(SCR0, TREG_RBP, iv->allocation.offset, size);
        }
        else
          emit_store_mem(in, TREG_RBP, iv->allocation.offset, size);
      }
      else if (round == 0 && !in_frame && !in_xmm && x86_reg_ok(r0) && r0 != in)
      {
        moves[nmoves].dst = r0;
        moves[nmoves].src = in;
        nmoves++;
      }
      else if (round == 1 && !in_frame && in_xmm && x86_reg_ok(r0))
        emit_movq_rx(r0, LS_VFP_REG_NUM(in));
      else if (round == 1 && !in_frame && in_xmm && LS_IS_VFP_REG(r0) && LS_VFP_REG_NUM(r0) != LS_VFP_REG_NUM(in) &&
               nxmoves < 8)
      {
        xmoves[nxmoves].dst = LS_VFP_REG_NUM(r0);
        xmoves[nxmoves].src = LS_VFP_REG_NUM(in);
        nxmoves++;
      }
    }
    if (round == 0)
      x86_parallel_moves(moves, nmoves, 0);
  }
  /* xmm homes last: the copies to GPR homes above read their xmm first;
   * then the stack-passed ones (their xmm may have been a source above) */
  x86_parallel_moves(xmoves, nxmoves, 1);
  if (!park)
    for (int vreg = 0; vreg < ir->next_parameter; ++vreg)
    {
      IRLiveInterval *iv = tcc_ir_get_live_interval(ir, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_PARAM, vreg));
      if (iv && iv->incoming_reg0 < 0 && iv->allocation.offset == 0 && LS_IS_VFP_REG(iv->allocation.r0))
        load_xmm_mem(LS_VFP_REG_NUM(iv->allocation.r0), TREG_RBP, 16 + iv->original_offset,
                     (iv->is_llong || iv->is_double) ? 8 : 4);
    }
}

ST_FUNC void tcc_gen_machine_epilog(int leaffunc)
{
  (void)leaffunc;
  for (int k = 0; k < 5; k++)
    if (x86_saved & (1u << k))
      emit_load_mem(x86_callee_saved[k], TREG_RBP, saved_slot(k), 8, 0, 1);
  ob(0xC9); /* leave */
  ob(0xC3); /* ret */
}

ST_FUNC void tcc_gen_machine_finish_noreturn(void)
{
  ob(0x0F); /* ud2 */
  ob(0x0B);
}

ST_FUNC void tcc_gen_machine_trap_mop(void)
{
  tcc_gen_machine_finish_noreturn();
}

static void load_address(int reg, const MachineOperand *m);
static void x87_mem(int opc, int ext, int base, int32_t disp);

ST_FUNC void tcc_gen_machine_return_value_mop(MachineOperand src, TccIrOp op)
{
  (void)op;
  if (src.is_ldouble)
  {
    /* st(0) (a _Complex long double: st(0) real, st(1) imaginary) */
    load_address(SCR1, &src);
    if (src.is_complex)
      x87_mem(0xDB, 5, SCR1, 16); /* fldt imag */
    x87_mem(0xDB, 5, SCR1, 0);   /* fldt */
    return;
  }
  if (is_fp(&src))
  {
    load_xmm(0, &src); /* xmm0 */
    return;
  }
  /* rax; a 4- or 8-byte register value as it is (a char/short extended) */
  if (reg_in_place(&src, 0))
  {
    if (src.u.reg.r0 != TREG_RAX)
      emit_mov_rr(TREG_RAX, src.u.reg.r0, 1);
    return;
  }
  load_value(TREG_RAX, &src);
}

/* ---- branches ---------------------------------------------------------------- */

ST_FUNC int tcc_gen_machine_jump_mop(TccIrOp op, int32_t target_ir, int ir_idx)
{
  (void)op;
  (void)target_ir;
  (void)ir_idx;
  ob(0xE9);
  o32(0);
  return 5;
}

/* address: start of a jmp rel32 (E9) or jcc rel32 (0F 8x); offset: target. */
/* address: start of a jmp rel32 (E9), a jcc rel32 (0F 8x), the float-compare
 * forms `jp +6; jcc rel32` (7A 06 0F 8x) and `jp rel32; jcc rel32` (0F 8A ..);
 * offset: target. */
ST_FUNC void tcc_gen_machine_backpatch_jump(int address, int offset)
{
  unsigned char *p = cur_text_section->data + address;
  int field;
  if (p[0] == 0x7A)
    field = address + 4;
  else if (p[0] == 0x0F && p[1] == 0x8A)
  {
    write32le(p + 2, (uint32_t)(offset - (address + 6)));
    field = address + 8;
  }
  else
    field = p[0] == 0x0F ? address + 2 : address + 1;
  write32le(cur_text_section->data + field, (uint32_t)(offset - (field + 4)));
}

/* ---- data movement ------------------------------------------------------------- */

static void load_address(int reg, const MachineOperand *m);

/* The bytes of a value that lives in memory and is copied word by word: a
 * _Complex double (16), an x87 long double (16), a _Complex long double
 * (32); 0 for anything else. */
static int mem_value_bytes(const MachineOperand *m)
{
  if (m->is_ldouble)
    return m->is_complex ? 32 : 16;
  return m->is_complex && m->btype == IROP_BTYPE_FLOAT64 ? 16 : 0;
}

static int is_cx16(const MachineOperand *m)
{
  return mem_value_bytes(m) != 0;
}

/* A value that lives in memory (mem_value_bytes): copy its words.  A side
 * named as memory (a LOAD's source, a STORE's destination) is reached
 * through mem_of; a vreg's own home through load_address. */
static void copy_cx16(const MachineOperand *dest, int dest_mem, const MachineOperand *src, int src_mem)
{
  int bytes = mem_value_bytes(src);
  if (mem_value_bytes(dest) > bytes)
    bytes = mem_value_bytes(dest);
  for (int k = 0; k < bytes / 8; k++)
  {
    if (src_mem)
    {
      MemRef ms = mem_of(src, SCR1);
      ms.disp += 8 * k;
      load_from(SCR1, ms, 8, 0, 1);
    }
    else
    {
      load_address(SCR1, src);
      emit_load_mem(SCR1, SCR1, 8 * k, 8, 0, 1);
    }
    if (dest_mem)
    {
      MemRef md = mem_of(dest, SCR0);
      md.disp += 8 * k;
      store_to(SCR1, md, 8);
    }
    else
    {
      load_address(SCR0, dest);
      emit_store_mem(SCR1, SCR0, 8 * k, 8);
    }
  }
}

ST_FUNC void tcc_gen_machine_assign_mop_ex(MachineOperand src, MachineOperand dest, TccIrOp op, uint32_t zh)
{
  (void)zh;
  if (is_cx16(&src) || is_cx16(&dest))
  {
    copy_cx16(&dest, 0, &src, 0);
    return;
  }
  /* codegen lowers ZEXT through here as an ASSIGN; it zero-extends whatever the source's type */
  {
    TCCIRState *ir = tcc_state->ir;
    const int idx = ir ? ir->codegen_instruction_idx : -1;
    if (idx >= 0 && idx < ir->next_instruction_index && ir->compact_instructions[idx].op == TCCIR_OP_ZEXT)
      op = TCCIR_OP_ZEXT;
  }
  /* int -> long's widening copy that the extension pair after it reads in
   * its place (x86_widen_feeds_pair) */
  {
    TCCIRState *ir = tcc_state->ir;
    const int idx = ir ? ir->codegen_instruction_idx : -1;
    if (idx >= 0 && idx < ir->next_instruction_index &&
        x86_widen_feeds_pair(ir, idx))
    {
      const IROperand ad = tcc_ir_get_dest(ir, idx);
      if (dest.vreg == irop_get_vreg(ad))
        return;
    }
    /* a ZEXT whose UBFX wrote its register already */
    int u;
    if (idx >= 0 && idx < ir->next_instruction_index && ir->compact_instructions[idx].op == TCCIR_OP_ZEXT &&
        (u = x86_prev_insn(ir, idx)) >= 0 && x86_ubfx_feeds_zext(ir, u) == idx)
    {
      const int r = x86_ext_pair_direct(ir, idx);
      if (dest.kind == MACH_OP_REG && !dest.needs_deref && dest.u.reg.r0 == r)
        return;
      if (dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0))
        emit_mov_rr(dest.u.reg.r0, r, 1);
      else
        store_value(&dest, r);
      return;
    }
  }
  if (op == TCCIR_OP_ZEXT)
    src.is_unsigned = 1;
  /* a spill slot onto itself, no narrower than the destination: nothing (the
   * slot already holds the word a read extends) */
  if (op != TCCIR_OP_ZEXT && src.kind == MACH_OP_SPILL && dest.kind == MACH_OP_SPILL && !src.needs_deref &&
      !dest.needs_deref && src.u.spill.offset == dest.u.spill.offset && mop_size(&src) >= 4 &&
      mop_size(&dest) <= mop_size(&src))
    return;
  /* an xmm home: copied straight in or out */
  if (dest.kind == MACH_OP_VFP_REG && !dest.needs_deref)
  {
    load_xmm(dest.u.reg.r0, &src);
    return;
  }
  if (src.kind == MACH_OP_VFP_REG && !src.needs_deref && is_fp(&dest))
  {
    store_xmm(&dest, src.u.reg.r0);
    return;
  }
  if (dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0))
  {
    /* A register home is written with a plain mov (store_value): load the
     * value straight into it.  A copy into the same register of a value at
     * least as wide as the destination is nothing at all (its reads extend
     * it by their type, as before). */
    if (op != TCCIR_OP_ZEXT && src.kind == MACH_OP_REG && !src.needs_deref && src.u.reg.r0 == dest.u.reg.r0 &&
        mop_size(&src) >= 4 && mop_size(&dest) <= mop_size(&src))
      return;
    load_value(dest.u.reg.r0, &src);
    return;
  }
  load_value(SCR0, &src);
  store_value(&dest, SCR0);
}

/* LOAD: the source operand's value, as load_value reads it (a SYMBOL or
 * FRAME_ADDR without needs_deref is its address, a SPILL/PARAM_STACK slot its
 * contents); a dereference reads dest's width and signedness. */
ST_FUNC void tcc_gen_machine_load_mop(MachineOperand src, MachineOperand dest, TccIrOp op)
{
  (void)op;
  if (is_cx16(&src) || is_cx16(&dest))
  {
    copy_cx16(&dest, 0, &src, 1);
    return;
  }
  /* The access width of a memory LOAD: the destination's, except that a
   * narrow source type wins -- ARM's emitter takes width and signedness from
   * the source operand, and ra:known_ext narrows a word load whose only
   * reader cuts it to a byte by retyping the source (pr19005: a 4-byte load
   * kept, the dropped UBFX was the only truncation). */
  if ((src.needs_deref || src.kind == MACH_OP_SPILL || src.kind == MACH_OP_PARAM_STACK) &&
      !((src.btype == IROP_BTYPE_INT8 || src.btype == IROP_BTYPE_INT16) && mop_size(&src) < mop_size(&dest)))
  {
    src.btype = dest.btype;
    src.is_unsigned = dest.is_unsigned;
    src.is_64bit = dest.is_64bit;
  }
  /* a byte/halfword load whose zero-extending UBFX alone reads it:
   * movzx straight into the UBFX's (or its ZEXT's) register */
  {
    TCCIRState *ir = tcc_state->ir;
    const int idx = ir ? ir->codegen_instruction_idx : -1;
    const int u = idx >= 0 ? x86_load_feeds_ubfx(ir, idx) : -1;
    const int rr = u >= 0 ? x86_load_ubfx_reg(ir, u) : -1;
    if (rr >= 0) /* (exactly when the UBFX skips itself: IR facts only) */
    {
      src.is_unsigned = 1;
      load_value(rr, &src);
      return;
    }
  }
  /* into the destination register directly when there is one (store_value
   * would only mov it there) */
  const int r = dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0) ? dest.u.reg.r0 : SCR0;
  load_value(r, &src);
  /* A narrow LOAD is ARM's LDRB/LDRSB (from memory) or MOV + UXTB/SXTB (from
   * a register): the image is extended by the access type -- from memory
   * load_value did it already.  Copies (ASSIGN, store_value) pass the bits
   * through. */
  {
    const int size = mop_size(&src);
    if (size < 4 && !is_fp(&src) && src.kind == MACH_OP_REG && !src.needs_deref)
      emit_extend(r, size, !src.is_unsigned);
  }
  if (r == SCR0)
    store_value(&dest, SCR0);
}

/* dest = (hi << 32) | (uint32_t)lo */
ST_FUNC void tcc_gen_machine_pack64_mop(MachineOperand src_lo, MachineOperand src_hi, MachineOperand dest)
{
  load_value(SCR0, &src_hi);
  emit_shift_imm(4, SCR0, 32, 1);
  src_lo.is_unsigned = 1;
  src_lo.is_64bit = 0;
  load_value(SCR1, &src_lo);
  emit_mov_rr(SCR1, SCR1, 0); /* zero-extend the low word */
  emit_alu_rr(0x09, SCR0, SCR1, 1);
  dest.is_64bit = 1;
  store_value(&dest, SCR0);
}

ST_FUNC void tcc_gen_machine_store_mop(MachineOperand dest, MachineOperand src, TccIrOp op)
{
  (void)op;
  if (is_cx16(&src) || is_cx16(&dest))
  {
    copy_cx16(&dest, 1, &src, 0);
    return;
  }
  if (dest.kind == MACH_OP_VFP_REG && !dest.needs_deref)
  {
    load_xmm(dest.u.reg.r0, &src); /* an xmm home */
    return;
  }
  if (dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0) && !is_fp(&src))
  {
    /* a register home: the value straight into it, as below */
    const int d = dest.u.reg.r0, size = mop_size(&dest);
    load_value(d, &src);
    if (size < 4 && !is_fp(&dest))
      emit_extend(d, size, !dest.is_unsigned);
    return;
  }
  load_value(SCR1, &src);
  /* A vreg's home -- its register or spill slot -- gets the value as
   * store_value writes it: a narrow TEMP extended to a word, which every
   * later read loads whole (ARM: "a STORE into a narrow TEMP extends to a
   * word", what ra:known_ext counts on).  A byte store left the slot's upper
   * bytes stale. */
  if ((dest.kind == MACH_OP_REG || (dest.kind == MACH_OP_SPILL && dest.vreg >= 0)) && !dest.needs_deref)
  {
    const int size = mop_size(&dest);
    if (size < 4 && !is_fp(&dest))
      emit_extend(SCR1, size, !dest.is_unsigned);
    store_value(&dest, SCR1);
    return;
  }
  store_to(SCR1, mem_of(&dest, SCR0), mop_size(&dest));
}

ST_FUNC void tcc_gen_machine_lea_mop(MachineOperand dest, MachineOperand src)
{
  switch (src.kind)
  {
  case MACH_OP_FRAME_ADDR:
    emit_lea_mem(SCR0, TREG_RBP, src.u.frame.offset);
    break;
  /* A SPILL is a vreg's home: LEA of a vreg is its value (an address a pass
   * put there -- global_addr_hoist replaces LEA's symbol with the vreg that
   * holds it), as on ARM; only FRAME_ADDR names a local's slot. */
  case MACH_OP_PARAM_STACK:
    emit_lea_mem(SCR0, TREG_RBP, 16 + src.u.param.offset);
    break;
  case MACH_OP_SYMBOL:
    emit_lea_rip(SCR0, src.u.sym.sym, src.u.sym.addend);
    break;
  case MACH_OP_CHAIN_REL:
    emit_chain_level(SCR0, chain_depth(&src));
    emit_lea_mem(SCR0, SCR0, src.u.chain.offset);
    break;
  default:
    load_value(SCR0, &src);
    break;
  }
  dest.is_64bit = 1;
  store_value(&dest, SCR0);
}

/* ---- arithmetic ------------------------------------------------------------------ */

/* shift `r` by an immediate (C1 /n ib) or by cl (D3 /n); n: 4 shl, 5 shr, 7 sar, 1 ror */
static void emit_shift_imm(int n, int r, int amount, int w64)
{
  rex(w64, 0, 0, r, 0);
  ob(0xC1);
  modrm_rr(n, r);
  ob(amount);
}

static void emit_shift_cl(int n, int r, int w64)
{
  rex(w64, 0, 0, r, 0);
  ob(0xD3);
  modrm_rr(n, r);
}

static int shift_ext(TccIrOp op)
{
  switch (op)
  {
  case TCCIR_OP_SHL:
    return 4;
  case TCCIR_OP_SHR:
    return 5;
  case TCCIR_OP_SAR:
    return 7;
  case TCCIR_OP_ROR:
    return 1;
  default:
    return -1;
  }
}

/* r <<= / >>= by the amount in `cnt` (any register but rcx), rcx kept */
static void emit_shift_by_reg(int n, int r, int cnt, int w64)
{
  emit_push(TREG_RCX);
  emit_mov_rr(TREG_RCX, cnt, 1);
  emit_shift_cl(n, r, w64);
  rex(0, 0, 0, TREG_RCX, 0); /* pop rcx: flags untouched */
  ob(0x58 | TREG_RCX);
}

/* setcc r8 (the low byte of r) + movzx r32, r8 */
static void emit_setcc_zx(int cc_tok, int r)
{
  rex(0, 0, 0, r, 1);
  ob(0x0F);
  ob(cc_tok);
  modrm_rr(0, r);
  rex(0, r, 0, r, 1);
  ob(0x0F);
  ob(0xB6);
  modrm_rr(r, r);
}

/* A condition (TOK_EQ ... TOK_GT, TOK_Nset/Nclear -- x86's setcc opcodes, as in
 * upstream TinyCC -- or a raw ARM condition code 0-13) as a setcc opcode byte. */
static int x86_cc(int cond)
{
  static const unsigned char arm[14] = {0x94, 0x95, 0x93, 0x92, 0x98, 0x99, 0x90,
                                        0x91, 0x97, 0x96, 0x9d, 0x9c, 0x9f, 0x9e};
  if (cond >= 0x90 && cond <= 0x9f)
    return cond;
  if (cond >= 0 && cond < 14)
    return arm[cond];
  tcc_error("x86_64 backend: condition %d not implemented yet", cond);
  return 0x94;
}

static int is_imm8(const MachineOperand *m)
{
  return m->kind == MACH_OP_IMM && !m->needs_deref;
}

/* SCR1 <- src2, with an ARM barrel shift ((type << 5) | amount) applied */
static int reg_in_place(const MachineOperand *m, int w64);

static void load_src2(const MachineOperand *src2, uint32_t barrel_shift, int w64)
{
  /* a 32-bit op reads the low word: a register is copied, not extended */
  if (!w64 && reg_in_place(src2, 0))
    emit_mov_rr(SCR1, src2->u.reg.r0, 0);
  else
    load_value(SCR1, src2);
  barrel_shift &= 0xFF; /* bits 16-23: register-pair annotations (ARM only) */
  if (barrel_shift)
  {
    static const int ext[5] = {0, 4, 5, 7, 1};
    const int type = (barrel_shift >> 5) & 7, amount = barrel_shift & 31;
    if (type < 1 || type > 4)
      tcc_error("x86_64 backend: barrel shift type %d", type);
    if (amount)
      emit_shift_imm(ext[type], SCR1, amount, w64);
  }
}

static void emit_alu_imm(int ext, int r, int32_t imm, int w64);

/* ---- operands used in place ------------------------------------------------
 * A register operand can be an instruction's operand as it is when the bits
 * the instruction reads are its value: a 32-bit op reads the low half, so a
 * 4- or 8-byte value will do; a 64-bit op needs an 8-byte one (a 32-bit
 * value's register may hold anything above it -- load_value extends it).
 * Narrow (char/short) values are always extended by load_value. */
static int reg_in_place(const MachineOperand *m, int w64)
{
  if (m->kind != MACH_OP_REG || m->needs_deref || !x86_reg_ok(m->u.reg.r0) || is_fp(m))
    return 0;
  const int size = mop_size(m);
  return w64 ? size == 8 : size >= 4;
}

/* The value load_value would give an immediate operand, when an instruction
 * of width w64 can take it as an imm32 (sign-extended for 64-bit ops). */
static int imm_in_place(const MachineOperand *m, int w64, int32_t *out)
{
  if (m->kind != MACH_OP_IMM || m->needs_deref)
    return 0;
  const int size = mop_size(m);
  const int sgn = !m->is_unsigned;
  const int64_t v = size >= 8 ? m->u.imm.val : (sgn ? (int64_t)(int32_t)m->u.imm.val : (int64_t)(uint32_t)m->u.imm.val);
  if (w64 ? v != (int64_t)(int32_t)v : 0)
    return 0;
  *out = (int32_t)v;
  return 1;
}

static void emit_cmp(const MachineOperand *src1, const MachineOperand *src2, uint32_t barrel_shift, int w64)
{
  x86_fcmp_flags = 0;
  int32_t imm;
  if (!(barrel_shift & 0xFF) && reg_in_place(src1, w64))
  {
    if (imm_in_place(src2, w64, &imm))
    {
      emit_alu_imm(7, src1->u.reg.r0, imm, w64); /* cmp reg, imm */
      return;
    }
    if (reg_in_place(src2, w64))
    {
      emit_alu_rr(0x39, src1->u.reg.r0, src2->u.reg.r0, w64); /* cmp reg, reg */
      return;
    }
  }
  load_value(SCR0, src1);
  load_src2(src2, barrel_shift, w64);
  emit_alu_rr(0x39, SCR0, SCR1, w64); /* cmp r11, r10 */
}

/* An ALU op's operand that can be its memory operand as it is: a pointer's
 * target or a spill slot of exactly the op's width (no extension), not based
 * on `avoid` (a register written before the op reads it). */
static int x86_alu_mem(const MachineOperand *m, int w64, int avoid, int *base, int32_t *disp)
{
  if (is_fp(m) || m->is_complex || m->is_ldouble || mop_size(m) != (w64 ? 8 : 4))
    return 0;
  if (m->kind == MACH_OP_REG && m->needs_deref && x86_reg_ok(m->u.reg.r0) && m->u.reg.r0 != avoid)
  {
    *base = m->u.reg.r0, *disp = 0;
    return 1;
  }
  if (m->kind == MACH_OP_SPILL && !m->needs_deref)
  {
    *base = TREG_RBP, *disp = m->u.spill.offset;
    return 1;
  }
  return 0;
}

/* op d, [base + disp] (the r, r/m form of add/or/and/sub/xor) */
static void emit_alu_mem(int opc_rm_r, int d, int base, int32_t disp, int w64)
{
  rex(w64, d, 0, base, 0);
  ob(opc_rm_r + 2);
  modrm_mem(d, base, disp);
}

static int x86_dp_flags; /* inside tcc_gen_machine_data_processing_mop_flags */


/* `t = x SHL n; y = t SAR/SHR n` keeps x's low W-n bits, sign- or zero-
 * extended: the frontend's signed int -> long (cast.c, n = 32) and ARM-style
 * char/short truncations (n = 24/16 on a word, 56/48 on a long).  When the
 * SHL at shl_idx feeds only the shift right after it, the pair is one
 * movsx/movzx: returns the second shift's index (with the kept width in
 * bytes and its signedness), else -1. */
static int x86_ext_pair(TCCIRState *ir, int shl_idx, int *bytes, int *sgn)
{
  if (!ir || shl_idx < 0 || shl_idx >= ir->next_instruction_index ||
      ir->compact_instructions[shl_idx].op != TCCIR_OP_SHL)
    return -1;
  int j = shl_idx + 1;
  while (j < ir->next_instruction_index && ir->compact_instructions[j].op == TCCIR_OP_NOP &&
         !ir->compact_instructions[j].is_jump_target)
    j++;
  const TccIrOp op2 = j < ir->next_instruction_index ? ir->compact_instructions[j].op : TCCIR_OP_NOP;
  if ((op2 != TCCIR_OP_SAR && op2 != TCCIR_OP_SHR) || ir->compact_instructions[j].is_jump_target)
    return -1;
  const IROperand d = tcc_ir_get_dest(ir, shl_idx), a = tcc_ir_get_src2(ir, shl_idx);
  const IROperand s = tcc_ir_get_src1(ir, j), b = tcc_ir_get_src2(ir, j);
  if ((d.btype != IROP_BTYPE_INT64 && d.btype != IROP_BTYPE_INT32) || d.is_lval || s.is_lval ||
      !irop_is_immediate(a) || !irop_is_immediate(b) || irop_get_imm32(a) != irop_get_imm32(b))
    return -1;
  const int width = d.btype == IROP_BTYPE_INT64 ? 64 : 32, n = (int)irop_get_imm32(a);
  if (n <= 0 || n >= width || (width - n) % 8)
    return -1;
  const int kept = (width - n) / 8;
  if (kept != 1 && kept != 2 && kept != 4)
    return -1;
  const int vr = irop_get_vreg(d);
  if (vr < 0 || irop_get_vreg(s) != vr)
    return -1;
  IRLiveInterval *iv = tcc_ir_get_live_interval(ir, vr);
  if (!iv || (int)iv->end != j)
    return -1;
  *bytes = kept;
  *sgn = op2 == TCCIR_OP_SAR;
  return j;
}

/* The second shift fused by x86_ext_pair: the instruction before it, NOPs
 * skipped. */
static int x86_ext_pair_second(TCCIRState *ir, int idx)
{
  int p = idx - 1, bytes, sgn;
  while (p >= 0 && ir->compact_instructions[p].op == TCCIR_OP_NOP)
    p--;
  return p >= 0 && x86_ext_pair(ir, p, &bytes, &sgn) == idx;
}

/* The instruction after i, NOPs skipped; -1 at the end or at a jump target
 * (another path reaches it). */
static int x86_next_insn(TCCIRState *ir, int i)
{
  int j = i + 1;
  while (j < ir->next_instruction_index && ir->compact_instructions[j].op == TCCIR_OP_NOP &&
         !ir->compact_instructions[j].is_jump_target)
    j++;
  if (j >= ir->next_instruction_index || ir->compact_instructions[j].is_jump_target)
    return -1;
  return j;
}

static int x86_prev_insn(TCCIRState *ir, int i)
{
  if (ir->compact_instructions[i].is_jump_target)
    return -1;
  int p = i - 1;
  while (p >= 0 && ir->compact_instructions[p].op == TCCIR_OP_NOP && !ir->compact_instructions[p].is_jump_target)
    p--;
  return p >= 0 && ir->compact_instructions[p].op != TCCIR_OP_NOP ? p : -1;
}

/* The register the second shift of a pair (at second_idx) writes, when it is
 * one: the SHL puts the extension there itself and the second shift is
 * nothing (operands as codegen decodes them, machine_op_from_ir). */
static int x86_ext_pair_direct(TCCIRState *ir, int second_idx)
{
  IROperand d = tcc_ir_get_dest(ir, second_idx);
  MachineOperand m = machine_op_from_ir(ir, &d);
  return m.kind == MACH_OP_REG && !m.needs_deref && x86_reg_ok(m.u.reg.r0) && !is_fp(&m) ? m.u.reg.r0 : -1;
}

/* A ZEXT/ASSIGN at a_idx widening a 32- or 64-bit integer into the vreg that
 * only the SHL 32 of an extension pair right after it reads (cast.c's int ->
 * long: ZEXT, SHL 32, SAR 32): it is nothing, and the SHL reads its source --
 * the pair keeps the low word alone. */
static int x86_widen_feeds_pair(TCCIRState *ir, int a_idx)
{
  const TccIrOp op = ir->compact_instructions[a_idx].op;
  int b, bytes, sgn;
  if ((op != TCCIR_OP_ZEXT && op != TCCIR_OP_ASSIGN) || (b = x86_next_insn(ir, a_idx)) < 0 ||
      x86_ext_pair(ir, b, &bytes, &sgn) < 0 || bytes != 4)
    return 0;
  const IROperand ad = tcc_ir_get_dest(ir, a_idx), as = tcc_ir_get_src1(ir, a_idx), bs = tcc_ir_get_src1(ir, b);
  if (ad.btype != IROP_BTYPE_INT64 || ad.is_lval || as.is_lval || as.is_complex ||
      (as.btype != IROP_BTYPE_INT32 && as.btype != IROP_BTYPE_INT64) || irop_is_none(as))
    return 0;
  const int vr = irop_get_vreg(ad);
  if (vr < 0 || irop_get_vreg(bs) != vr || bs.is_lval)
    return 0;
  IRLiveInterval *iv = tcc_ir_get_live_interval(ir, vr);
  return iv && (int)iv->end == b;
}

/* A UBFX at u_idx read only by the ZEXT right after it: the extract is
 * zero-extended to 64 bits already, so it is written straight into the
 * ZEXT's register and the ZEXT is nothing.  Returns the ZEXT's index. */
static int x86_ubfx_feeds_zext(TCCIRState *ir, int u_idx)
{
  int z;
  if (ir->compact_instructions[u_idx].op != TCCIR_OP_UBFX || (z = x86_next_insn(ir, u_idx)) < 0 ||
      ir->compact_instructions[z].op != TCCIR_OP_ZEXT)
    return -1;
  const IROperand ud = tcc_ir_get_dest(ir, u_idx), zs = tcc_ir_get_src1(ir, z);
  const int vr = irop_get_vreg(ud);
  if (vr < 0 || ud.is_lval || zs.is_lval || irop_get_vreg(zs) != vr)
    return -1;
  IRLiveInterval *iv = tcc_ir_get_live_interval(ir, vr);
  if (!iv || (int)iv->end != z || x86_ext_pair_direct(ir, z) < 0)
    return -1;
  /* The before-return peephole may retarget ZEXT's dest to RAX after UBFX. */
  int r = x86_next_insn(ir, z);
  if (r >= 0 && ir->compact_instructions[r].op == TCCIR_OP_RETURNVALUE)
  {
    const IROperand zd = tcc_ir_get_dest(ir, z), rs = tcc_ir_get_src1(ir, r);
    if (irop_get_vreg(zd) >= 0 && irop_get_vreg(rs) == irop_get_vreg(zd))
      return -1;
  }
  return z;
}

/* A byte/halfword LOAD from memory read only by the zero-extending UBFX of
 * the same width right after it: the load zero-extends itself.  Returns the
 * UBFX's index. */
static int x86_load_feeds_ubfx(TCCIRState *ir, int l_idx)
{
  int u;
  if (l_idx < 0 || ir->compact_instructions[l_idx].op != TCCIR_OP_LOAD || (u = x86_next_insn(ir, l_idx)) < 0 ||
      ir->compact_instructions[u].op != TCCIR_OP_UBFX)
    return -1;
  const IROperand ld = tcc_ir_get_dest(ir, l_idx), ls = tcc_ir_get_src1(ir, l_idx);
  const IROperand us = tcc_ir_get_src1(ir, u), up = tcc_ir_get_src2(ir, u);
  const int vr = irop_get_vreg(ld);
  if (vr < 0 || ld.is_lval || !ls.is_lval || us.is_lval || irop_get_vreg(us) != vr || !irop_is_immediate(up))
    return -1;
  const int param = (int)irop_get_imm32(up), lsb = param & 0x1F;
  int width = (param >> 5) & 0x1F;
  if (width == 0)
    width = 8;
  const int size = ls.btype == IROP_BTYPE_INT8 ? 1 : ls.btype == IROP_BTYPE_INT16 ? 2 : 0;
  if ((param & UBFX_HI_HALF) || lsb || !size || width != 8 * size)
    return -1;
  IRLiveInterval *iv = tcc_ir_get_live_interval(ir, vr);
  return iv && (int)iv->end == u ? u : -1;
}

/* The register a load fused into its UBFX (and the UBFX's ZEXT) writes: the
 * ZEXT's when the UBFX feeds one, else the UBFX's; -1: no fusion. */
static int x86_load_ubfx_reg(TCCIRState *ir, int u)
{
  const int z = x86_ubfx_feeds_zext(ir, u);
  return z >= 0 ? x86_ext_pair_direct(ir, z) : x86_ext_pair_direct(ir, u);
}

static void x86_data_processing_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest,
                                                 TccIrOp op, uint32_t barrel_shift)
{
  TCCIRState *const ir = tcc_state->ir;
  int ext_bytes, ext_sgn;
  if (ir && dest.kind != MACH_OP_NONE && (op == TCCIR_OP_SHL || op == TCCIR_OP_SAR || op == TCCIR_OP_SHR))
  {
    const int idx = ir->codegen_instruction_idx;
    if (op == TCCIR_OP_SHL && x86_ext_pair(ir, idx, &ext_bytes, &ext_sgn) >= 0)
    {
      /* dest = the low bytes of src1, extended (only the second shift reads
       * it) -- straight into the second shift's register when it has one,
       * and from the widening copy's source when that copy is skipped */
      const int a = x86_prev_insn(ir, idx);
      MachineOperand s = src1;
      if (a >= 0 && x86_widen_feeds_pair(ir, a))
      {
        IROperand as = tcc_ir_get_src1(ir, a);
        s = machine_op_from_ir(ir, &as);
      }
      const int direct = x86_ext_pair_direct(ir, x86_next_insn(ir, idx));
      const int d = direct >= 0 ? direct
                    : dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0) ? dest.u.reg.r0
                                                                                                  : SCR0;
      if (s.kind == MACH_OP_REG && !s.needs_deref && x86_reg_ok(s.u.reg.r0) && !is_fp(&s))
        emit_extend_rr(d, s.u.reg.r0, ext_bytes, ext_sgn);
      else
      {
        load_value(SCR0, &s);
        emit_extend_rr(d, SCR0, ext_bytes, ext_sgn);
      }
      if (d == SCR0)
        store_value(&dest, SCR0);
      return;
    }
    if (op != TCCIR_OP_SHL && x86_ext_pair_second(ir, idx))
    {
      const int direct = x86_ext_pair_direct(ir, idx);
      if (direct >= 0)
      {
        /* the SHL wrote the result into `direct` (dest's register as decoded) */
        if (dest.kind == MACH_OP_REG && !dest.needs_deref && dest.u.reg.r0 == direct)
          ;
        else if (dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0))
          emit_mov_rr(dest.u.reg.r0, direct, 1);
        else
          store_value(&dest, direct);
        if (x86_dp_flags)
          emit_alu_rr(0x85, direct, direct, 1);
        return;
      }
      /* the movsxd above did it: a copy (and the flags of the result, for a
       * reader of the SAR's flags) */
      if (reg_in_place(&src1, 1) && dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0))
      {
        if (dest.u.reg.r0 != src1.u.reg.r0)
          emit_mov_rr(dest.u.reg.r0, src1.u.reg.r0, 1);
        if (x86_dp_flags)
          emit_alu_rr(0x85, dest.u.reg.r0, dest.u.reg.r0, 1);
        return;
      }
      load_value(SCR0, &src1);
      if (x86_dp_flags)
        emit_alu_rr(0x85, SCR0, SCR0, 1);
      store_value(&dest, SCR0);
      return;
    }
  }
  const int w = dest.is_64bit || src1.is_64bit;
  int n;
  if (op == TCCIR_OP_CMP)
  {
    emit_cmp(&src1, &src2, barrel_shift, src1.is_64bit || src2.is_64bit);
    return;
  }
  if (op == TCCIR_OP_TEST_ZERO)
  {
    x86_fcmp_flags = 0;
    if (reg_in_place(&src1, src1.is_64bit))
    {
      emit_alu_rr(0x85, src1.u.reg.r0, src1.u.reg.r0, src1.is_64bit); /* test reg, reg */
      return;
    }
    load_value(SCR0, &src1);
    emit_alu_rr(0x85, SCR0, SCR0, src1.is_64bit); /* test r11, r11 */
    return;
  }
  /* Computed in the destination register: dest = src1; dest op= src2. */
  if (dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0) && !is_fp(&dest))
  {
    static const int alu_ext[] = {[TCCIR_OP_ADD] = 0, [TCCIR_OP_OR] = 1, [TCCIR_OP_AND] = 4, [TCCIR_OP_SUB] = 5,
                                  [TCCIR_OP_XOR] = 6};
    static const int alu_opc[] = {[TCCIR_OP_ADD] = 0x01, [TCCIR_OP_OR] = 0x09, [TCCIR_OP_AND] = 0x21,
                                  [TCCIR_OP_SUB] = 0x29, [TCCIR_OP_XOR] = 0x31};
    const int d = dest.u.reg.r0;
    const int is_alu = op == TCCIR_OP_ADD || op == TCCIR_OP_SUB || op == TCCIR_OP_AND || op == TCCIR_OP_OR ||
                       op == TCCIR_OP_XOR;
    const int sh = shift_ext(op);
    const int commutative = op != TCCIR_OP_SUB && is_alu;
    int32_t i1 = 0;
    const int s1r = reg_in_place(&src1, w);
    const int s1i = !s1r && imm_in_place(&src1, w, &i1);
    /* a frame address plus a register or a constant: one lea */
    if (op == TCCIR_OP_ADD && w && !barrel_shift)
    {
      const MachineOperand *fa = src1.kind == MACH_OP_FRAME_ADDR && !src1.needs_deref   ? &src1
                                 : src2.kind == MACH_OP_FRAME_ADDR && !src2.needs_deref ? &src2
                                                                                         : NULL;
      const MachineOperand *other = fa == &src1 ? &src2 : &src1;
      int32_t k;
      if (fa && reg_in_place(other, 1))
      {
        rex(1, d, other->u.reg.r0, TREG_RBP, 0);
        ob(0x8D); /* lea d, [rbp + other + off] */
        modrm_sib(d, TREG_RBP, other->u.reg.r0, 0, fa->u.frame.offset);
        return;
      }
      if (fa && imm_in_place(other, 1, &k) && (int64_t)fa->u.frame.offset + k == (int32_t)((int64_t)fa->u.frame.offset + k))
      {
        emit_lea_mem(d, TREG_RBP, fa->u.frame.offset + k);
        return;
      }
    }
    if (!is_alu && sh < 0)
      goto slow;
    /* The second operand: a register or an immediate as it is, else into r10
     * first (shifted there for ARM's barrel shifter) -- before dest is
     * written.  A shift by a variable count needs cl: the slow path. */
    int b2 = -1, bimm = 0, bmem = 0, mbase = 0;
    int32_t bv = 0, mdisp = 0;
    if (barrel_shift & 0xFF)
    {
      if (!is_alu)
        goto slow;
      load_src2(&src2, barrel_shift, w);
      b2 = SCR1;
    }
    else if (reg_in_place(&src2, w))
      b2 = src2.u.reg.r0;
    else if (imm_in_place(&src2, w, &bv))
      bimm = 1;
    else if (is_alu && x86_alu_mem(&src2, w, d, &mbase, &mdisp))
      bmem = 1; /* op d, [mem] */
    else if (is_alu)
    {
      load_value(SCR1, &src2);
      b2 = SCR1;
    }
    else
      goto slow;
    if (sh >= 0 && !bimm)
      goto slow; /* a variable count: cl */
    /* dest is src2's register: the other way round for a commutative op,
     * else src2 is kept in r10 */
    if (b2 == d && !(s1r && src1.u.reg.r0 == d))
    {
      if (commutative)
      {
        if (s1i)
          emit_alu_imm(alu_ext[op], d, i1, w);
        else if (s1r)
          emit_alu_rr(alu_opc[op], d, src1.u.reg.r0, w);
        else if (x86_alu_mem(&src1, w, -1, &mbase, &mdisp))
          emit_alu_mem(alu_opc[op], d, mbase, mdisp, w); /* d keeps src2 */
        else
        {
          /* src1 narrow or elsewhere: into r10, d keeps src2 */
          load_value(SCR1, &src1);
          emit_alu_rr(alu_opc[op], d, SCR1, w);
        }
        return;
      }
      emit_mov_rr(SCR1, d, 1);
      b2 = SCR1;
    }
    /* d = a + b / a +- imm with d apart from both and no flags wanted: one
     * lea instead of mov + add */
    if (!x86_dp_flags && s1r && src1.u.reg.r0 != d && (op == TCCIR_OP_ADD || (op == TCCIR_OP_SUB && bimm)) &&
        (bimm ? (op == TCCIR_OP_ADD || bv != INT32_MIN) : (op == TCCIR_OP_ADD && b2 >= 0 && b2 != d)))
    {
      rex(w, d, bimm ? 0 : b2, src1.u.reg.r0, 0);
      ob(0x8D);
      if (bimm)
        modrm_sib(d, src1.u.reg.r0, -1, 0, op == TCCIR_OP_SUB ? -bv : bv);
      else
        modrm_sib(d, src1.u.reg.r0, b2, 0, 0);
      return;
    }
    /* dest = src1: a register or an immediate moved, anything else loaded
     * straight into it (extended by its type, as the slow path does) */
    if (s1i)
      emit_mov_ri(d, i1, w);
    else if (s1r)
    {
      if (src1.u.reg.r0 != d)
        emit_mov_rr(d, src1.u.reg.r0, w);
    }
    else
      load_value(d, &src1);
    if (sh >= 0)
      emit_shift_imm(sh, d, bv & (w ? 63 : 31), w);
    else if (bimm)
      emit_alu_imm(alu_ext[op], d, bv, w);
    else if (bmem)
      emit_alu_mem(alu_opc[op], d, mbase, mdisp, w);
    else
      emit_alu_rr(alu_opc[op], d, b2, w);
    return;
  }
slow:
  /* A destination in memory (a spill slot, a pointer's target) of the op's
   * width: the same memory as src1 is one read-modify-write (op [m], r/imm,
   * which reads and writes it once, as a volatile access needs); otherwise
   * computed in r11 with src2 in place. */
  if ((op == TCCIR_OP_ADD || op == TCCIR_OP_SUB || op == TCCIR_OP_AND || op == TCCIR_OP_OR ||
       op == TCCIR_OP_XOR) &&
      !(barrel_shift & 0xFF) && !is_fp(&dest) && mop_size(&dest) == (w ? 8 : 4))
  {
    static const int ext_of[] = {[TCCIR_OP_ADD] = 0, [TCCIR_OP_OR] = 1, [TCCIR_OP_AND] = 4, [TCCIR_OP_SUB] = 5,
                                 [TCCIR_OP_XOR] = 6};
    static const int opc_of[] = {[TCCIR_OP_ADD] = 0x01, [TCCIR_OP_OR] = 0x09, [TCCIR_OP_AND] = 0x21,
                                 [TCCIR_OP_SUB] = 0x29, [TCCIR_OP_XOR] = 0x31};
    int db = -1, sb = -2;
    int32_t dd = 0, sd = 0, k;
    if (dest.kind == MACH_OP_SPILL && !dest.needs_deref)
      db = TREG_RBP, dd = dest.u.spill.offset;
    else if (dest.kind == MACH_OP_REG && dest.needs_deref && x86_reg_ok(dest.u.reg.r0))
      db = dest.u.reg.r0;
    if (src1.kind == MACH_OP_SPILL && !src1.needs_deref)
      sb = TREG_RBP, sd = src1.u.spill.offset;
    else if (src1.kind == MACH_OP_REG && src1.needs_deref && x86_reg_ok(src1.u.reg.r0))
      sb = src1.u.reg.r0;
    if (db >= 0 && sb == db && sd == dd && mop_size(&src1) == mop_size(&dest))
    {
      if (imm_in_place(&src2, w, &k))
      {
        rex(w, 0, 0, db, 0); /* op [m], imm */
        ob(k == (int8_t)k ? 0x83 : 0x81);
        modrm_mem(ext_of[op], db, dd);
        if (k == (int8_t)k)
          ob(k & 0xFF);
        else
          o32((uint32_t)k);
        return;
      }
      if (reg_in_place(&src2, w))
      {
        rex(w, src2.u.reg.r0, 0, db, 0); /* op [m], r */
        ob(opc_of[op]);
        modrm_mem(src2.u.reg.r0, db, dd);
        return;
      }
    }
    if (dest.kind != MACH_OP_NONE && (imm_in_place(&src2, w, &k) || reg_in_place(&src2, w)))
    {
      const int ki = imm_in_place(&src2, w, &k);
      if (!x86_dp_flags && reg_in_place(&src1, w) && (op == TCCIR_OP_ADD || (op == TCCIR_OP_SUB && ki && k != INT32_MIN)))
      {
        /* r11 = a + b / a +- imm: one lea */
        rex(w, SCR0, ki ? 0 : src2.u.reg.r0, src1.u.reg.r0, 0);
        ob(0x8D);
        if (ki)
          modrm_sib(SCR0, src1.u.reg.r0, -1, 0, op == TCCIR_OP_SUB ? -k : k);
        else
          modrm_sib(SCR0, src1.u.reg.r0, src2.u.reg.r0, 0, 0);
        store_value(&dest, SCR0);
        return;
      }
      if (reg_in_place(&src1, w))
        emit_mov_rr(SCR0, src1.u.reg.r0, w);
      else
        load_value(SCR0, &src1);
      if (ki)
        emit_alu_imm(ext_of[op], SCR0, k, w);
      else
        emit_alu_rr(opc_of[op], SCR0, src2.u.reg.r0, w);
      store_value(&dest, SCR0);
      return;
    }
  }
  load_value(SCR0, &src1);
  if ((n = shift_ext(op)) >= 0)
  {
    if (is_imm8(&src2))
      emit_shift_imm(n, SCR0, (int)(src2.u.imm.val & (w ? 63 : 31)), w);
    else
    {
      load_src2(&src2, barrel_shift, w);
      emit_shift_by_reg(n, SCR0, SCR1, w);
    }
    if (dest.kind != MACH_OP_NONE)
      store_value(&dest, SCR0);
    return;
  }
  load_src2(&src2, barrel_shift, w);
  switch (op)
  {
  case TCCIR_OP_ADD:
    emit_alu_rr(0x01, SCR0, SCR1, w);
    break;
  case TCCIR_OP_SUB:
    emit_alu_rr(0x29, SCR0, SCR1, w);
    break;
  case TCCIR_OP_AND:
    emit_alu_rr(0x21, SCR0, SCR1, w);
    break;
  case TCCIR_OP_OR:
    emit_alu_rr(0x09, SCR0, SCR1, w);
    break;
  case TCCIR_OP_XOR:
    emit_alu_rr(0x31, SCR0, SCR1, w);
    break;
  default:
    tcc_error("x86_64 backend: data processing op %d not implemented yet", (int)op);
  }
  if (dest.kind != MACH_OP_NONE)
    store_value(&dest, SCR0);
}

/* The ALU ops set the flags a following JUMPIF/SETIF reads; the write-back
 * (mov) leaves them alone. */
ST_FUNC void tcc_gen_machine_data_processing_mop_flags(MachineOperand src1, MachineOperand src2,
                                                       MachineOperand dest, TccIrOp op, uint32_t barrel_shift)
{
  /* a producer: its flags are the ones the reader wants, no guard */
  x86_fcmp_flags = 0;
  x86_dp_flags = 1;
  x86_data_processing_mop_impl(src1, src2, dest, op, barrel_shift);
  x86_dp_flags = 0;
}

ST_FUNC void tcc_gen_machine_cmp_eq64_mop(MachineOperand src1, MachineOperand src2)
{
  emit_cmp(&src1, &src2, 0, 1);
}

/* After ucomis[sd] a, b: CF = a<b, ZF = a==b, and unordered sets ZF=PF=CF.  The
 * frontend has already turned > / >= into < / <= with swapped operands. */
typedef enum { FC_PLAIN, FC_AND_ORDERED, FC_OR_UNORDERED } FcmpKind;

static int fcmp_cc(int cond, FcmpKind *kind)
{
  *kind = FC_PLAIN;
  switch (cond)
  {
  case TOK_LT:
    *kind = FC_AND_ORDERED;
    return 0x92; /* b */
  case TOK_LE:
    *kind = FC_AND_ORDERED;
    return 0x96; /* be */
  case TOK_EQ:
    *kind = FC_AND_ORDERED;
    return 0x94;
  case TOK_NE:
    *kind = FC_OR_UNORDERED;
    return 0x95;
  /* GE / GT reach the backend only as the negation of LT / LE (a branch
   * inverts its condition token as for integers), so they include unordered. */
  case TOK_GE:
  case TOK_UGE:
    *kind = FC_OR_UNORDERED;
    return 0x93; /* ae */
  case TOK_GT:
  case TOK_UGT:
    *kind = FC_OR_UNORDERED;
    return 0x97; /* a */
  case TOK_ULT:
    *kind = FC_AND_ORDERED;
    return 0x92;
  case TOK_ULE:
    *kind = FC_AND_ORDERED;
    return 0x96;
  default:
    return x86_cc(cond);
  }
}

ST_FUNC int tcc_gen_machine_conditional_jump_mop(int32_t condition, TccIrOp op, int32_t target_ir, int ir_idx)
{
  (void)op;
  (void)target_ir;
  (void)ir_idx;
  if (x86_fcmp_flags)
  {
    FcmpKind kind;
    const int cc = fcmp_cc(condition, &kind);
    if (kind == FC_AND_ORDERED)
    {
      ob(0x7A); /* jp +6: unordered falls through */
      ob(0x06);
      ob(0x0F);
      ob(0x80 | (cc & 0x0F));
      o32(0);
      return 8;
    }
    if (kind == FC_OR_UNORDERED)
    {
      ob(0x0F); /* jp target; jne target */
      ob(0x8A);
      o32(0);
      ob(0x0F);
      ob(0x80 | (cc & 0x0F));
      o32(0);
      return 12;
    }
    ob(0x0F);
    ob(0x80 | (cc & 0x0F));
    o32(0);
    return 6;
  }
  ob(0x0F);
  ob(0x80 | (x86_cc(condition) & 0x0F)); /* jcc rel32 */
  o32(0);
  return 6;
}

ST_FUNC void tcc_gen_machine_setif_mop(MachineOperand src, MachineOperand dest, TccIrOp op)
{
  (void)op;
  if (x86_fcmp_flags)
  {
    FcmpKind kind;
    const int cc = fcmp_cc((int)src.u.imm.val, &kind);
    emit_setcc_zx(cc, SCR0);
    if (kind != FC_PLAIN)
    {
      emit_setcc_zx(kind == FC_AND_ORDERED ? 0x9B : 0x9A, SCR1); /* setnp / setp */
      emit_alu_rr(kind == FC_AND_ORDERED ? 0x21 : 0x09, SCR0, SCR1, 0);
    }
    store_value(&dest, SCR0);
    return;
  }
  emit_setcc_zx(x86_cc((int)src.u.imm.val), SCR0); /* flags from the CMP before */
  store_value(&dest, SCR0);
}

static void x86_bool_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op)
{
  load_value(SCR0, &src1);
  load_value(SCR1, &src2);
  if (op == TCCIR_OP_BOOL_OR)
  {
    emit_alu_rr(0x09, SCR0, SCR1, 1); /* or (both extended to 64 bits) */
    emit_setcc_zx(TOK_NE, SCR0);
  }
  else
  {
    emit_alu_rr(0x85, SCR0, SCR0, 1);
    emit_setcc_zx(TOK_NE, SCR0);
    emit_alu_rr(0x85, SCR1, SCR1, 1);
    emit_setcc_zx(TOK_NE, SCR1);
    emit_alu_rr(0x21, SCR0, SCR1, 0);
  }
  store_value(&dest, SCR0);
}

/* cmovcc r11, r10 (64-bit) */
static void emit_cmov(int cc_tok)
{
  rex(1, SCR0, 0, SCR1, 0);
  ob(0x0F);
  ob(0x40 | (cc_tok & 0x0F));
  modrm_rr(SCR0, SCR1);
}

/* dest = cond ? then_val : else_val, on the flags of the CMP / FCMP before
 * (loads are movs: they leave the flags alone). */
ST_FUNC void tcc_gen_machine_select_mop(MachineOperand then_val, MachineOperand else_val, MachineOperand dest,
                                        int cond_code)
{
  load_value(SCR0, &else_val);
  load_value(SCR1, &then_val);
  if (x86_fcmp_flags)
  {
    FcmpKind kind;
    const int cc = fcmp_cc(cond_code, &kind);
    emit_cmov(cc);
    if (kind == FC_AND_ORDERED)
    {
      load_value(SCR1, &else_val);
      emit_cmov(0x9A); /* cmovp: unordered keeps else */
    }
    else if (kind == FC_OR_UNORDERED)
      emit_cmov(0x9A); /* cmovp: unordered takes then */
  }
  else
    emit_cmov(x86_cc(cond_code));
  store_value(&dest, SCR0);
}

/* imul r11, r10 */
static void emit_imul(int w64)
{
  rex(w64, SCR0, 0, SCR1, 0);
  ob(0x0F);
  ob(0xAF);
  modrm_rr(SCR0, SCR1);
}

static void x86_muldiv_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op)
{
  const int w = dest.is_64bit || src1.is_64bit || src2.is_64bit;
  if (op == TCCIR_OP_TEST_ZERO) /* the ARM dispatch routes it here too */
  {
    tcc_gen_machine_data_processing_mop(src1, src2, dest, op, 0);
    return;
  }
  /* a multiply in the destination register: imul d, r, imm / imul d, r */
  if (op == TCCIR_OP_MUL && dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0) &&
      !is_fp(&dest))
  {
    const int d = dest.u.reg.r0;
    int32_t k;
    const MachineOperand *r = reg_in_place(&src1, w) ? &src1 : reg_in_place(&src2, w) ? &src2 : NULL;
    const MachineOperand *o = r == &src1 ? &src2 : &src1;
    if (r && imm_in_place(o, w, &k))
    {
      rex(w, d, 0, r->u.reg.r0, 0);
      ob(k == (int8_t)k ? 0x6B : 0x69);
      modrm_rr(d, r->u.reg.r0);
      if (k == (int8_t)k)
        ob(k & 0xFF);
      else
        o32((uint32_t)k);
      return;
    }
    if (r && reg_in_place(o, w))
    {
      const int a = r->u.reg.r0, b = o->u.reg.r0;
      const int other = a == d ? b : b == d ? a : -1;
      if (other < 0)
        emit_mov_rr(d, a, w);
      rex(w, d, 0, other < 0 ? b : other, 0);
      ob(0x0F);
      ob(0xAF);
      modrm_rr(d, other < 0 ? b : other);
      return;
    }
  }
  load_value(SCR0, &src1);
  load_value(SCR1, &src2);
  if (op == TCCIR_OP_MUL)
  {
    emit_imul(w);
    store_value(&dest, SCR0);
    return;
  }
  const int sgn = op == TCCIR_OP_DIV || op == TCCIR_OP_IMOD || op == TCCIR_OP_PDIV;
  const int rem = op == TCCIR_OP_IMOD || op == TCCIR_OP_UMOD;
  if (!sgn && op != TCCIR_OP_UDIV && op != TCCIR_OP_UMOD)
    tcc_error("x86_64 backend: mul/div op %d not implemented yet", (int)op);
  emit_push(TREG_RAX);
  emit_push(TREG_RDX);
  emit_mov_rr(TREG_RAX, SCR0, 1);
  if (sgn)
  {
    rex(w, 0, 0, 0, 0);
    ob(0x99); /* cdq / cqo */
  }
  else
    emit_alu_rr(0x31, TREG_RDX, TREG_RDX, 0); /* xor edx, edx */
  rex(w, 0, 0, SCR1, 0);
  ob(0xF7);
  modrm_rr(sgn ? 7 : 6, SCR1); /* idiv / div r10 */
  emit_mov_rr(SCR0, rem ? TREG_RDX : TREG_RAX, 1);
  rex(0, 0, 0, TREG_RDX, 0);
  ob(0x58 | TREG_RDX);
  rex(0, 0, 0, TREG_RAX, 0);
  ob(0x58 | TREG_RAX);
  store_value(&dest, SCR0);
}

/* 32x32 -> 64 multiplies: extend both, one 64-bit imul */
static void x86_umull_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest)
{
  src1.is_unsigned = src2.is_unsigned = 1;
  load_value(SCR0, &src1);
  load_value(SCR1, &src2);
  emit_imul(1);
  dest.is_64bit = 1;
  store_value(&dest, SCR0);
}

static void x86_smull_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest)
{
  src1.is_unsigned = src2.is_unsigned = 0;
  load_value(SCR0, &src1);
  load_value(SCR1, &src2);
  emit_imul(1);
  dest.is_64bit = 1;
  store_value(&dest, SCR0);
}

/* dest = src1 * src2 + accum */
static void x86_mla_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest,
                                     MachineOperand accum)
{
  const int w = dest.is_64bit;
  load_value(SCR0, &src1);
  load_value(SCR1, &src2);
  emit_imul(w);
  load_value(SCR1, &accum);
  emit_alu_rr(0x01, SCR0, SCR1, w);
  store_value(&dest, SCR0);
}

/* 64-bit dest = src1 * src2 + accum: a 64-bit MLA (the fusion of a 64-bit
 * MUL and ADD), or ARM's SMLAL/UMLAL shape with 32-bit factors, widened by
 * the MLA's signedness first (20001108-1 at -O2). */
int tcc_gen_machine_mlal_accum_mop(MachineOperand src1, MachineOperand src2, MachineOperand accum, MachineOperand dest,
                                   int is_signed)
{
  load_value(SCR0, &src1);
  if (!src1.is_64bit && !is_fp(&src1))
    emit_extend(SCR0, 4, is_signed);
  load_value(SCR1, &src2);
  if (!src2.is_64bit && !is_fp(&src2))
    emit_extend(SCR1, 4, is_signed);
  emit_imul(1);
  load_value(SCR1, &accum);
  if (!accum.is_64bit && !is_fp(&accum))
    emit_extend(SCR1, 4, is_signed);
  emit_alu_rr(0x01, SCR0, SCR1, 1);
  dest.is_64bit = 1;
  store_value(&dest, SCR0);
  return 1;
}

/* ---- bitfields ------------------------------------------------------------------- */

/* and/or/... r, imm32 (81 /ext id) */
static void emit_alu_imm(int ext, int r, int32_t imm, int w64)
{
  rex(w64, 0, 0, r, 0);
  if (imm == (int8_t)imm)
  {
    ob(0x83); /* sign-extended imm8 */
    modrm_rr(ext, r);
    ob(imm & 0xFF);
    return;
  }
  ob(0x81);
  modrm_rr(ext, r);
  o32((uint32_t)imm);
}

/* src2 packs lsb (bits 0-4) and width (bits 5-9; 0 = 8); UBFX_HI_HALF: the
 * field is in the high word of a 64-bit source. */
static void x86_ubfx_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest)
{
  const int param = src2.kind == MACH_OP_IMM ? (int)src2.u.imm.val : 0;
  int lsb = param & 0x1F, width = (param >> 5) & 0x1F;
  if (width == 0)
    width = 8;
  if ((param & UBFX_HI_HALF) && src1.is_64bit && !src1.needs_deref)
    lsb += 32;
  /* in dest's register when it has one -- or in the register of the ZEXT
   * that alone reads it (x86_ubfx_feeds_zext) */
  TCCIRState *ir = tcc_state->ir;
  /* the LOAD before it zero-extended into that register already */
  if (ir)
  {
    const int l = x86_prev_insn(ir, ir->codegen_instruction_idx);
    if (l >= 0 && x86_load_feeds_ubfx(ir, l) == ir->codegen_instruction_idx &&
        x86_load_ubfx_reg(ir, ir->codegen_instruction_idx) >= 0)
    {
      return;
    }
  }
  const int z = ir ? x86_ubfx_feeds_zext(ir, ir->codegen_instruction_idx) : -1;
  const int r = z >= 0 ? x86_ext_pair_direct(ir, z)
                : dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0) ? dest.u.reg.r0
                                                                                              : SCR0;
  if (!lsb && (width == 8 || width == 16) && src1.kind == MACH_OP_REG && !src1.needs_deref &&
      x86_reg_ok(src1.u.reg.r0) && !is_fp(&src1))
    emit_extend_rr(r, src1.u.reg.r0, width / 8, 0); /* movzx */
  else
  {
    load_value(r, &src1);
    if (lsb)
      emit_shift_imm(5, r, lsb, 1); /* shr */
    emit_alu_imm(4, r, (int32_t)((1u << width) - 1), 0); /* and r32: zero-extends */
  }
  if (r == SCR0)
    store_value(&dest, SCR0);
}

static void x86_sbfx_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest)
{
  const int param = src2.kind == MACH_OP_IMM ? (int)src2.u.imm.val : 0;
  int lsb = param & 0x1F, width = (param >> 5) & 0x1F;
  if (width == 0)
    width = 8;
  const int r = dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0) ? dest.u.reg.r0 : SCR0;
  load_value(r, &src1);
  if (32 - lsb - width)
    emit_shift_imm(4, r, 32 - lsb - width, 0); /* shl r32 */
  if (32 - width)
    emit_shift_imm(7, r, 32 - width, 0); /* sar r32 */
  rex(1, r, 0, r, 0); /* movsxd r, r32 */
  ob(0x63);
  modrm_rr(r, r);
  if (r == SCR0)
    store_value(&dest, SCR0);
}

/* dest = src1 with bits [lsb, lsb+width) replaced by src2's low bits;
 * params packs lsb (bits 0-7) and width (bits 8-15). */
static void x86_bfi_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest, uint32_t params)
{
  const int lsb = (int)(params & 0xFF);
  int width = (int)((params >> 8) & 0xFF);
  if (width < 1)
    width = 1;
  if (lsb + width > 32)
    width = 32 - lsb;
  const uint32_t mask = width >= 32 ? 0xFFFFFFFFu : (1u << width) - 1;
  load_value(SCR1, &src2);
  emit_alu_imm(4, SCR1, (int32_t)mask, 0);
  if (lsb)
    emit_shift_imm(4, SCR1, lsb, 0);
  load_value(SCR0, &src1);
  emit_alu_imm(4, SCR0, (int32_t)~(mask << lsb), 0);
  emit_alu_rr(0x09, SCR0, SCR1, 0);
  store_value(&dest, SCR0);
}

/* ---- indexed memory: *(base + (index << scale)) -------------------------------------- */

/* lea dst, [base + idx * (1 << scale_log2)]: no flags touched (shl/add would
 * clobber the flags a fused compare left for a branch after the access) */
static void emit_lea_sib(int dst, int base, int idx, int scale_log2)
{
  rex(1, dst, idx, base, 0);
  ob(0x8D);
  if ((base & 7) == 5) /* rbp / r13: no disp-less form */
  {
    ob(0x44 | ((dst & 7) << 3));
    ob((scale_log2 << 6) | ((idx & 7) << 3) | (base & 7));
    ob(0);
  }
  else
  {
    ob(0x04 | ((dst & 7) << 3));
    ob((scale_log2 << 6) | ((idx & 7) << 3) | (base & 7));
  }
}

static void indexed_address(const MachineOperand *base, const MachineOperand *index, const MachineOperand *scale)
{
  /* no scale operand: shift 2 (word elements), as the ARM emitter assumes */
  const int shift = scale->kind == MACH_OP_IMM ? (int)scale->u.imm.val : 2;
  /* The base is an address, whatever btype the pass that made the indexed
   * access gave it (INT32, ARM's pointer: a 4-byte read of the slot). */
  MachineOperand b = *base;
  if (b.btype != IROP_BTYPE_INT64 && !b.needs_deref && (b.kind == MACH_OP_REG || b.kind == MACH_OP_SPILL ||
                                                        b.kind == MACH_OP_PARAM_STACK || b.kind == MACH_OP_CHAIN_REL))
    b.btype = IROP_BTYPE_INT64;
  load_value(SCR0, &b);
  if (index->kind == MACH_OP_IMM && !index->needs_deref)
  {
    const int64_t off = (int64_t)index->u.imm.val * ((int64_t)1 << shift);
    if (off == (int32_t)off)
    {
      if (off)
        emit_lea_mem(SCR0, SCR0, (int32_t)off);
      return;
    }
  }
  load_value(SCR1, index);
  int sh = shift;
  for (; sh > 3; sh--)
    emit_lea_sib(SCR1, SCR1, SCR1, 0); /* index * 2 */
  emit_lea_sib(SCR0, SCR0, SCR1, sh);
}

/* An indexed access's memory operand: base and index straight from their
 * registers when they hold 64-bit values and the scale fits a SIB, an
 * immediate index as the displacement; otherwise the address in SCR0. */
typedef struct
{
  int base, idx, scale;
  int32_t disp;
} X86Mem;

static X86Mem indexed_mem(const MachineOperand *base, const MachineOperand *index, const MachineOperand *scale,
                          int keep_scr1)
{
  const int shift = scale->kind == MACH_OP_IMM ? (int)scale->u.imm.val : 2;
  MachineOperand b = *base;
  if (b.kind == MACH_OP_REG && !b.needs_deref)
    b.btype = IROP_BTYPE_INT64;
  X86Mem m = {SCR0, -1, 0, 0};
  if (reg_in_place(&b, 1))
  {
    if (index->kind == MACH_OP_IMM && !index->needs_deref)
    {
      const int64_t off = (int64_t)index->u.imm.val * ((int64_t)1 << shift);
      if (off == (int32_t)off)
      {
        m.base = b.u.reg.r0, m.disp = (int32_t)off;
        return m;
      }
    }
    else if (shift <= 3 && reg_in_place(index, 1) && index->u.reg.r0 != TREG_RSP)
    {
      m.base = b.u.reg.r0, m.idx = index->u.reg.r0, m.scale = shift;
      return m;
    }
  }
  /* one of them elsewhere (a spilled base, a narrow index): only that one
   * into a scratch register, the other used where it is */
  if (shift <= 3 && !(index->kind == MACH_OP_IMM && !index->needs_deref))
  {
    const int bi = reg_in_place(&b, 1), ii = reg_in_place(index, 1) && index->u.reg.r0 != TREG_RSP;
    if (bi || ii)
    {
      if (!ii && keep_scr1)
        goto full;
      m.base = bi ? b.u.reg.r0 : SCR0;
      m.idx = ii ? index->u.reg.r0 : SCR1;
      m.scale = shift;
      if (!bi)
        load_value(SCR0, &b);
      if (!ii)
        load_value(SCR1, index);
      return m;
    }
  }
full:
  indexed_address(base, index, scale);
  return m;
}

static void x87_push(const MachineOperand *m);
static void x87_pop_to(const MachineOperand *d);
static void x87_mem(int opc, int ext, int base, int32_t disp);

static void x86_load_indexed_mop_impl(MachineOperand dest, MachineOperand base, MachineOperand index,
                                              MachineOperand scale, TccIrOp op)
{
  (void)op;
  if (dest.is_ldouble)
  {
    /* a long double through the x87 stack: fldt [address], fstpt dest */
    indexed_address(&base, &index, &scale);
    x87_mem(0xDB, 5, SCR0, 0);
    x87_pop_to(&dest);
    return;
  }
  const X86Mem am = indexed_mem(&base, &index, &scale, 0);
  const int r = dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0) ? dest.u.reg.r0 : SCR0;
  emit_load_sib(r, am.base, am.idx, am.scale, am.disp, mop_size(&dest), !dest.is_unsigned && !is_fp(&dest), 1);
  if (r == SCR0)
    store_value(&dest, SCR0);
}

static void x86_store_indexed_mop_impl(MachineOperand base, MachineOperand index, MachineOperand scale,
                                               MachineOperand value, TccIrOp op)
{
  (void)op;
  if (value.is_ldouble)
  {
    x87_push(&value);
    indexed_address(&base, &index, &scale);
    x87_mem(0xDB, 7, SCR0, 0); /* fstpt */
    return;
  }
  const int value_in_reg = value.kind == MACH_OP_REG && !value.needs_deref && x86_reg_ok(value.u.reg.r0);
  const X86Mem am = indexed_mem(&base, &index, &scale, !value_in_reg);
  int v = SCR1;
  if (value.kind == MACH_OP_REG && !value.needs_deref && x86_reg_ok(value.u.reg.r0))
    v = value.u.reg.r0; /* the store takes the low bytes as they are */
  else
    load_value(SCR1, &value);
  emit_store_sib(v, am.base, am.idx, am.scale, am.disp, mop_size(&value));
}

/* ---- computed goto, VLAs ---------------------------------------------------------- */

ST_FUNC void tcc_gen_machine_indirect_jump_mop(MachineOperand src, TccIrOp op)
{
  (void)op;
  load_value(SCR0, &src);
  ob(0x41), ob(0xFF), ob(0xE3); /* jmp r11 */
}

/* VLA_ALLOC: src1 = size in bytes, src2 = alignment;  VLA_SP_SAVE: dest = the
 * stack top (the block just allocated);  VLA_SP_RESTORE: src1 = a saved top.
 * Arguments are pushed at the call, so nothing sits below the logical top;
 * the epilogue addresses everything from rbp and leaves with `leave`.  rsp
 * stays 16-aligned for calls (SysV). */
static void x86_vla_mop_impl(MachineOperand dest, MachineOperand src1, MachineOperand src2, TccIrOp op)
{
  switch (op)
  {
  case TCCIR_OP_VLA_ALLOC:
  {
    int align = src2.kind == MACH_OP_IMM ? (int)src2.u.imm.val : 16;
    if (align < 16)
      align = 16;
    if (align & (align - 1))
      tcc_error("alignment is not a power of 2: %i", align);
    load_value(SCR0, &src1);
    emit_alu_rr(0x29, TREG_RSP, SCR0, 1); /* sub rsp, r11 */
    emit_alu_imm(4, TREG_RSP, -align, 1); /* and rsp, -align */
    break;
  }
  case TCCIR_OP_VLA_SP_SAVE:
    emit_mov_rr(SCR0, TREG_RSP, 1);
    store_value(&dest, SCR0);
    break;
  case TCCIR_OP_VLA_SP_RESTORE:
    load_value(SCR0, &src1);
    emit_mov_rr(TREG_RSP, SCR0, 1);
    break;
  default:
    tcc_error("internal error: x86_64 VLA op %d", op);
  }
}

/* ---- switch dispatch ------------------------------------------------------------- */

/* SWITCH_TABLE: the jump table follows the dispatch in .text, one 32-bit
 * offset per entry relative to the table's start (ir/codegen.c fills them in
 * once every target has an address):
 *
 *     <index -> r11, extended>
 *     lea    r10, [rip + table]
 *     movsxd r11, dword [r10 + r11*4]
 *     add    r10, r11
 *     jmp    r10
 *     int3 ...                       padding: the dispatch is X86_SWITCH_DISPATCH bytes
 *   table:
 *
 * The index load varies with where the index lives; padding to a fixed size
 * keeps the size the dry run assumed (tcc_gen_machine_switch_table_dry_run_size). */
#define X86_SWITCH_DISPATCH 32

ST_FUNC int tcc_gen_machine_switch_table_dry_run_size(int num_entries)
{
  return X86_SWITCH_DISPATCH + 4 * num_entries;
}

ST_FUNC void tcc_gen_machine_switch_table_mop(MachineOperand src, TCCIRSwitchTable *table, TCCIRState *ir, int ir_idx)
{
  (void)ir;
  (void)ir_idx;
  const int start = ind;
  load_value(SCR0, &src);
  const int lea = ind;
  ob(0x4C), ob(0x8D), ob(0x15); /* lea r10, [rip + disp32] */
  o32((uint32_t)(start + X86_SWITCH_DISPATCH - (lea + 7)));
  ob(0x4F), ob(0x63), ob(0x1C), ob(0x9A); /* movsxd r11, [r10 + r11*4] */
  emit_alu_rr(0x01, SCR1, SCR0, 1);       /* add r10, r11 */
  ob(0x41), ob(0xFF), ob(0xE2);           /* jmp r10 */
  if (ind - start > X86_SWITCH_DISPATCH)
    tcc_error("internal error: x86_64 switch dispatch is %d bytes (room for %d)", ind - start, X86_SWITCH_DISPATCH);
  while (ind < start + X86_SWITCH_DISPATCH)
    ob(0xCC);
  table->table_code_addr = ind;
  for (int i = 0; i < table->num_entries; i++)
    o32(0);
}

/* SWITCH_LOAD: dest = values[index] from the table switch_to_data put in
 * .rodata (32-bit words; that pass keeps 64-bit values and symbol addresses
 * out of it on LP64). */
ST_FUNC int tcc_gen_machine_switch_load_dry_run_size(int num_entries)
{
  (void)num_entries;
  return 24;
}

ST_FUNC void tcc_gen_machine_switch_load_mop(MachineOperand src, MachineOperand dest, TCCIRSwitchValueTable *vtab,
                                             TCCIRState *ir, int ir_idx)
{
  (void)ir;
  (void)ir_idx;
  if (!vtab->rodata_sym)
    tcc_error("internal error: SWITCH_LOAD table has no rodata symbol");
  load_value(SCR0, &src);
  emit_lea_rip(SCR1, vtab->rodata_sym, 0);
  /* movsxd r11, [r10 + r11*4]  /  mov r11d, [r10 + r11*4] (zero-extends) */
  if (dest.is_unsigned)
    ob(0x47), ob(0x8B);
  else
    ob(0x4F), ob(0x63);
  ob(0x1C), ob(0x9A);
  store_value(&dest, SCR0);
}

ST_FUNC void gen_fill_nops(int bytes)
{
  while (bytes-- > 0)
    ob(0x90);
}

/* ---- floating point (SSE2) ------------------------------------------------------- */

/* op xmm_dst, xmm_src with the scalar prefix (F3 single, F2 double) */
static void emit_sse(int prefix, int opc, int dst, int src)
{
  if (prefix)
    ob(prefix);
  rex(0, dst, 0, src, 0);
  ob(0x0F);
  ob(opc);
  modrm_rr(dst, src);
}

static void store_xmm_mem(int x, int base, int32_t off, int n);

/* FP immediates live in .rodata, read rip-relative: one 8-byte slot per
 * distinct value and output file.  The dry run only records a value, the real
 * run allocates it: the real run sees every value the dry run did, so the
 * two decide alike when the table is full (the reference's size is fixed). */
#define X86_FPC_MAX 1024
static struct
{
  uint64_t bits;
  Sym *sym;
} x86_fpc[X86_FPC_MAX];
static int x86_fpc_n;
static Section *x86_fpc_sec;
static int x86_fpc_unit; /* the symbols are the unit's (tcc_unit_seq) */

/* The symbol of the constant `bits`; NULL in the dry run or with the table
 * full (the caller then materializes it through r11). */
static Sym *x86_fpc_sym(uint64_t bits, int *ok)
{
  *ok = 1;
  if (x86_fpc_sec != rodata_section || x86_fpc_unit != tcc_unit_seq)
  {
    x86_fpc_sec = rodata_section; /* another output file, or unit */
    x86_fpc_unit = tcc_unit_seq;
    x86_fpc_n = 0;
  }
  for (int k = 0; k < x86_fpc_n; k++)
    if (x86_fpc[k].bits == bits)
    {
      if (!x86_fpc[k].sym && !x86_dry && !nocode_wanted)
        break; /* recorded by the dry run: allocate it now */
      return x86_fpc[k].sym;
    }
  int k = 0;
  while (k < x86_fpc_n && x86_fpc[k].bits != bits)
    k++;
  if (k == X86_FPC_MAX)
  {
    *ok = 0;
    return NULL;
  }
  Sym *sym = NULL;
  /* the dry run only records the value, so the table fills up alike */
  if (!x86_dry && !nocode_wanted)
  {
    static CType u64_type = {VT_LLONG | VT_UNSIGNED};
    const size_t off = section_add(rodata_section, 8, 8);
    write64le(rodata_section->data + off, bits);
    sym = get_sym_ref(&u64_type, rodata_section, off, 8);
  }
  x86_fpc[k].bits = bits;
  x86_fpc[k].sym = sym;
  if (k == x86_fpc_n)
    x86_fpc_n++;
  return sym;
}

/* Whether an FP immediate can be read from the pool: always, except with the
 * table full (decided identically in the dry and the real run: the table
 * fills the same way, only the slots are not allocated in the dry run). */
static int x86_fpc_bits(const MachineOperand *m, uint64_t *bits)
{
  if (m->kind != MACH_OP_IMM || m->needs_deref || !is_fp(m) || m->is_complex || m->is_ldouble)
    return 0;
  *bits = mop_size(m) == 8 ? (uint64_t)m->u.imm.val : (uint64_t)(uint32_t)m->u.imm.val;
  return 1;
}

/* prefix 0F opc  reg, [rip + const] */
static int emit_rip_const_op(int prefix, int opc, int reg, uint64_t bits)
{
  int ok;
  Sym *sym = x86_fpc_sym(bits, &ok);
  if (!ok)
    return 0;
  if (prefix)
    ob(prefix);
  rex(0, reg, 0, 0, 0);
  ob(0x0F);
  ob(opc);
  ob(0x05 | ((reg & 7) << 3));
  if (sym)
    o_pcrel(sym, 0, R_X86_64_PC32);
  else
    o32(0);
  return 1;
}

/* the operand's bits into xmm x: straight from its GPR or memory, else
 * through r11 */
static void load_xmm(int x, const MachineOperand *m)
{
  if (m->kind == MACH_OP_VFP_REG && !m->needs_deref)
  {
    if (m->u.reg.r0 != x)
      emit_movq_xx(x, m->u.reg.r0);
    return;
  }
  if (is_fp(m) && !m->is_complex && !m->is_ldouble)
  {
    const int size = mop_size(m);
    if (m->kind == MACH_OP_REG && x86_reg_ok(m->u.reg.r0))
    {
      if (m->needs_deref)
        load_xmm_mem(x, m->u.reg.r0, 0, size);
      else
        emit_movq_xr(x, m->u.reg.r0);
      return;
    }
    if (m->kind == MACH_OP_SPILL && !m->needs_deref)
    {
      load_xmm_mem(x, TREG_RBP, m->u.spill.offset, size);
      return;
    }
    if (m->kind == MACH_OP_IMM && !m->needs_deref && (size == 8 ? m->u.imm.val : (uint32_t)m->u.imm.val) == 0)
    {
      emit_sse(0x66, 0xEF, x, x); /* pxor: +0.0 */
      return;
    }
    uint64_t bits;
    /* movq / movd xmm, [rip + const] */
    if (x86_fpc_bits(m, &bits) && emit_rip_const_op(size == 8 ? 0xF3 : 0x66, size == 8 ? 0x7E : 0x6E, x, bits))
      return;
  }
  load_value(SCR0, m);
  emit_movq_xr(x, SCR0);
}

/* dest <- the low 4/8 bytes of xmm x (as store_value would from a GPR) */
static void store_xmm(const MachineOperand *d, int x)
{
  if (d->kind == MACH_OP_VFP_REG && !d->needs_deref)
  {
    if (d->u.reg.r0 != x)
      emit_movq_xx(d->u.reg.r0, x);
    return;
  }
  if (is_fp(d) && !d->is_complex && !d->is_ldouble)
  {
    if (d->kind == MACH_OP_REG && !d->needs_deref && x86_reg_ok(d->u.reg.r0))
    {
      emit_xmm_to_gpr(d->u.reg.r0, x, mop_size(d));
      return;
    }
    if (d->kind == MACH_OP_SPILL && !d->needs_deref)
    {
      store_xmm_mem(x, TREG_RBP, d->u.spill.offset, mop_size(d));
      return;
    }
  }
  emit_xmm_to_gpr(SCR0, x, mop_size(d));
  store_value(d, SCR0);
}

/* a short forward jump (opcode rel8) whose target is patched by jmp8_here */
static int jmp8(int opc)
{
  ob(opc);
  ob(0);
  return ind;
}

static void jmp8_here(int after)
{
  if (!x86_dry && !nocode_wanted)
    cur_text_section->data[after - 1] = (unsigned char)(ind - after);
}

/* cvtsi2s[sd] xmm, r64 / cvtts[sd]2si r64, xmm */
static void emit_cvtsi2f(int dd, int x, int r)
{
  ob(dd ? 0xF2 : 0xF3);
  rex(1, x, 0, r, 0);
  ob(0x0F);
  ob(0x2A);
  modrm_rr(x, r);
}

static void emit_cvtf2si(int dd, int r, int x)
{
  ob(dd ? 0xF2 : 0xF3);
  rex(1, r, 0, x, 0);
  ob(0x0F);
  ob(0x2C);
  modrm_rr(r, x);
}

static int fp_is_double(const MachineOperand *m)
{
  return m->btype == IROP_BTYPE_FLOAT64;
}

static void load_address(int reg, const MachineOperand *m);
static void emit_alu_imm(int ext, int r, int32_t imm, int w64);

/* ---- x87 long double -------------------------------------------------------
 * A long double lives in memory (16 bytes, the low 10 the x87 extended
 * value); each operation loads its operands onto the x87 stack, computes,
 * and stores the result back, leaving the stack empty between operations. */

/* opc /ext with [base + disp] (an x87 memory form) */
static void x87_mem(int opc, int ext, int base, int32_t disp)
{
  rex(0, 0, 0, base, 0);
  ob(opc);
  modrm_mem(ext, base, disp);
}

/* push m onto the x87 stack: a long double through its address, a double or
 * float through a stack temporary */
static void x87_push(const MachineOperand *m)
{
  if (m->is_ldouble)
  {
    load_address(SCR1, m);
    x87_mem(0xDB, 5, SCR1, 0); /* fldt */
    return;
  }
  load_value(SCR0, m);
  emit_rsp_adjust(-16);
  emit_store_mem(SCR0, TREG_RSP, 0, 8);
  if (m->btype == IROP_BTYPE_FLOAT32)
    x87_mem(0xD9, 0, TREG_RSP, 0); /* flds */
  else
    x87_mem(0xDD, 0, TREG_RSP, 0); /* fldl */
  emit_rsp_adjust(16);
}

/* pop st(0) into long double d */
static void x87_pop_to(const MachineOperand *d)
{
  load_address(SCR1, d);
  x87_mem(0xDB, 7, SCR1, 0); /* fstpt */
}

static void x87_drop(void)
{
  ob(0xDD), ob(0xD8); /* fstp %st(0) */
}

/* pop st(0) into d of any floating type: a long double as is, a double or
 * float rounded through a stack temporary */
static void x87_pop_any(const MachineOperand *d)
{
  if (d->is_ldouble)
  {
    x87_pop_to(d);
    return;
  }
  if (d->btype != IROP_BTYPE_FLOAT32 && d->btype != IROP_BTYPE_FLOAT64)
    tcc_error("x86_64: an x87 asm operand (\"t\", \"u\") must be a floating-point value");
  const int f32 = d->btype == IROP_BTYPE_FLOAT32;
  emit_rsp_adjust(-16);
  x87_mem(f32 ? 0xD9 : 0xDD, 3, TREG_RSP, 0); /* fstps / fstpl */
  emit_load_mem(SCR0, TREG_RSP, 0, f32 ? 4 : 8, 0, 1);
  emit_rsp_adjust(16);
  store_value(d, SCR0);
}

void tcc_gen_x87_asm_push(const MachineOperand *op)
{
  if (!op->is_ldouble && op->btype != IROP_BTYPE_FLOAT32 && op->btype != IROP_BTYPE_FLOAT64)
    tcc_error("x86_64: an x87 asm operand (\"t\", \"u\") must be a floating-point value");
  x87_push(op);
}

void tcc_gen_x87_asm_pop(const MachineOperand *op)
{
  if (op)
    x87_pop_any(op);
  else
    x87_drop();
}

void tcc_gen_xmm_asm_load(int xmm, const MachineOperand *op)
{
  load_xmm(xmm, op);
}

void tcc_gen_xmm_asm_store(int xmm, const MachineOperand *op)
{
  store_xmm(op, xmm);
}

static void x87_fp_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op)
{
  switch (op)
  {
  case TCCIR_OP_FADD:
  case TCCIR_OP_FSUB:
  case TCCIR_OP_FMUL:
  case TCCIR_OP_FDIV:
  {
    /* st(0) = a, st(1) = b; the ...p forms leave st(1) op= and pop */
    static const unsigned char ops[4] = {0xC1, 0xE1, 0xC9, 0xF1}; /* faddp fsubrp fmulp fdivrp st(1) */
    x87_push(&src2);
    x87_push(&src1);
    ob(0xDE), ob(ops[op - TCCIR_OP_FADD]);
    x87_pop_to(&dest);
    break;
  }
  case TCCIR_OP_FNEG:
    x87_push(&src1);
    ob(0xD9), ob(0xE0); /* fchs */
    x87_pop_to(&dest);
    break;
  case TCCIR_OP_FCMP:
    /* fucomip sets ZF/PF/CF as ucomis does for (st(0), st(1)) = (a, b) */
    x87_push(&src2);
    x87_push(&src1);
    ob(0xDF), ob(0xE9); /* fucomip %st(1) */
    x87_drop();
    x86_fcmp_flags = 1;
    break;
  case TCCIR_OP_CVT_FTOF:
    x87_push(&src1);
    if (dest.is_ldouble)
      x87_pop_to(&dest);
    else
    {
      const int f32 = dest.btype == IROP_BTYPE_FLOAT32;
      emit_rsp_adjust(-16);
      x87_mem(f32 ? 0xD9 : 0xDD, 3, TREG_RSP, 0); /* fstps / fstpl */
      emit_load_mem(SCR0, TREG_RSP, 0, f32 ? 4 : 8, 0, 1);
      emit_rsp_adjust(16);
      store_value(&dest, SCR0);
    }
    break;
  case TCCIR_OP_CVT_ITOF:
  {
    const int size = mop_size(&src1);
    load_value(SCR0, &src1);
    if (size < 8)
      emit_extend(SCR0, size, !src1.is_unsigned);
    emit_rsp_adjust(-16);
    emit_store_mem(SCR0, TREG_RSP, 0, 8);
    x87_mem(0xDF, 5, TREG_RSP, 0); /* fildll */
    if (src1.is_unsigned && size == 8)
    {
      /* top bit set: fild read it as negative, add 2^64 */
      emit_alu_rr(0x85, SCR0, SCR0, 1); /* test */
      const int pos = jmp8(0x79);        /* jns */
      emit_mov_ri(SCR1, 0x5F800000, 0);  /* 2^64 as a float */
      emit_store_mem(SCR1, TREG_RSP, 8, 4);
      x87_mem(0xD8, 0, TREG_RSP, 8); /* fadds */
      jmp8_here(pos);
    }
    emit_rsp_adjust(16);
    x87_pop_to(&dest);
    break;
  }
  case TCCIR_OP_CVT_FTOI:
  {
    x87_push(&src1);
    emit_rsp_adjust(-16);
    if (dest.is_unsigned && mop_size(&dest) == 8)
    {
      /* at or above 2^63: convert x - 2^63 and set the top bit */
      emit_mov_ri(SCR1, 0x5F000000, 0); /* 2^63 as a float */
      emit_store_mem(SCR1, TREG_RSP, 8, 4);
      x87_mem(0xD9, 0, TREG_RSP, 8); /* flds 2^63: st(0) = 2^63, st(1) = x */
      ob(0xDF), ob(0xE9);           /* fucomip %st(1): CF = 2^63 < x, ZF = equal */
      const int small = jmp8(0x77); /* ja: 2^63 > x */
      x87_mem(0xD8, 4, TREG_RSP, 8); /* fsubs 2^63 */
      x87_mem(0xDD, 1, TREG_RSP, 0); /* fisttpll */
      emit_load_mem(SCR0, TREG_RSP, 0, 8, 0, 1);
      emit_mov_ri(SCR1, (int64_t)0x8000000000000000ull, 1);
      emit_alu_rr(0x31, SCR0, SCR1, 1); /* xor */
      const int done = jmp8(0xEB);
      jmp8_here(small);
      x87_mem(0xDD, 1, TREG_RSP, 0); /* fisttpll */
      emit_load_mem(SCR0, TREG_RSP, 0, 8, 0, 1);
      jmp8_here(done);
    }
    else
    {
      x87_mem(0xDD, 1, TREG_RSP, 0); /* fisttpll: truncates, whatever the control word says */
      emit_load_mem(SCR0, TREG_RSP, 0, 8, 0, 1);
    }
    emit_rsp_adjust(16);
    store_value(&dest, SCR0);
    break;
  }
  default:
    unsupported("long double operation", &src1);
  }
}

/* ---- _Complex arithmetic -------------------------------------------------------
 * A complex float is 8 bytes, real in the low half: one GPR (the register
 * image, as a 64-bit value) or an 8-byte slot.  A complex double is 16 bytes
 * in memory, reached through load_address.  An operand without is_complex is
 * a real scalar (real * complex): its imaginary part is 0. */

/* gpr <- the bits of part `part` (0 real, 1 imaginary) of m */
static void cx_load_part(int gpr, const MachineOperand *m, int part, int dbl)
{
  if (!m->is_complex)
  {
    if (part)
      emit_mov_ri(gpr, 0, 1);
    else
      load_value(gpr, m);
    return;
  }
  const int sz = dbl ? 8 : 4;
  if (!dbl && m->kind == MACH_OP_REG && !m->needs_deref && x86_reg_ok(m->u.reg.r0))
  {
    emit_mov_rr(gpr, m->u.reg.r0, 1);
    if (part)
      emit_shift_imm(5, gpr, 32, 1); /* shr */
    return;
  }
  if (!dbl && m->kind == MACH_OP_IMM && !m->needs_deref)
  {
    const uint64_t v = (uint64_t)m->u.imm.val;
    emit_mov_ri(gpr, (int64_t)(part ? v >> 32 : v & 0xFFFFFFFFu), 1);
    return;
  }
  load_address(gpr, m);
  emit_load_mem(gpr, gpr, part * sz, sz, 0, 1);
}

static void cx_load_xmm(int x, const MachineOperand *m, int part, int dbl)
{
  cx_load_part(SCR0, m, part, dbl);
  emit_movq_xr(x, SCR0);
}

/* dest <- XS0 (real) + XS1 (imaginary) */
static void cx_store(const MachineOperand *d, int dbl)
{
  if (!dbl && d->kind == MACH_OP_REG && !d->needs_deref && x86_reg_ok(d->u.reg.r0))
  {
    emit_movq_rx(SCR0, XS1);
    emit_shift_imm(4, SCR0, 32, 1); /* shl */
    emit_movq_rx(SCR1, XS0);
    emit_extend(SCR1, 4, 0);
    emit_alu_rr(0x09, SCR0, SCR1, 1);
    emit_mov_rr(d->u.reg.r0, SCR0, 1);
    return;
  }
  const int sz = dbl ? 8 : 4;
  load_address(SCR1, d);
  emit_movq_rx(SCR0, XS0);
  emit_store_mem(SCR0, SCR1, 0, sz);
  emit_movq_rx(SCR0, XS1);
  emit_store_mem(SCR0, SCR1, sz, sz);
}

/* movq xmm, xmm */
/* xmm <- xmm: movaps, which register renaming eliminates (movq xmm, xmm costs
 * a cycle); the upper lanes hold nothing a scalar op reads */
static void emit_movq_xx(int dst, int src)
{
  emit_sse(0, 0x28, dst, src);
}

/* (a+bi) / (c+di) through __divsc3 / __divdc3 (lib/x86_64_complex.c), C99
 * Annex G.  The register allocator does not see this call (it models calls
 * per opcode), so every caller-saved register is kept around it: rax rcx rdx
 * rsi rdi r8 r9 and the low halves of xmm0-xmm11; rsp is aligned for the
 * call whatever arguments are being pushed. */
/* Around a helper call inside one IR op: every allocatable register is
 * saved (the call clobbers them), rsp realigned to 16. */
static const int cx_call_gprs[] = {TREG_RAX, TREG_RCX, TREG_RDX, TREG_RSI, TREG_RDI, TREG_R8, TREG_R9};

static void cx_call_save(void)
{
  emit_mov_rr(SCR1, TREG_RSP, 1);
  emit_alu_imm(4, TREG_RSP, -16, 1); /* and rsp, -16 */
  emit_rsp_adjust(-8);
  emit_push(SCR1);
  for (int k = 0; k < 7; k++)
    emit_push(cx_call_gprs[k]);
  emit_rsp_adjust(-(12 * 8 + 8));
  for (int x = 0; x < 12; x++)
    emit_movq_store(x, TREG_RSP, 8 * x);
}

static void cx_call_restore(void)
{
  for (int x = 0; x < 12; x++)
  {
    ob(0xF3); /* movq xmm, [rsp+disp] */
    rex(0, x, 0, TREG_RSP, 0);
    ob(0x0F);
    ob(0x7E);
    modrm_mem(x, TREG_RSP, 8 * x);
  }
  emit_rsp_adjust(12 * 8 + 8);
  for (int k = 6; k >= 0; k--)
    emit_pop(cx_call_gprs[k]);
  ob(0x5C); /* pop rsp */
}

static void cx_div_call(const MachineOperand *s1, const MachineOperand *s2, int dbl)
{
  cx_call_save();
  cx_load_xmm(XS0, s1, 0, dbl);
  cx_load_xmm(XS1, s1, 1, dbl);
  cx_load_xmm(XS2, s2, 0, dbl);
  cx_load_xmm(XS3, s2, 1, dbl);
  emit_movq_xx(0, XS0);
  emit_movq_xx(1, XS1);
  emit_movq_xx(2, XS2);
  emit_movq_xx(3, XS3);
  ob(0xE8);
  o_pcrel(external_helper_sym(tok_alloc_const(dbl ? "__divdc3" : "__divsc3")), 0, R_X86_64_PLT32);
  if (dbl)
  {
    emit_movq_xx(XS0, 0);
    emit_movq_xx(XS1, 1);
  }
  else
  {
    /* float _Complex comes back packed in xmm0 */
    emit_movq_rx(SCR0, 0);
    emit_movq_xr(XS0, SCR0);
    emit_shift_imm(5, SCR0, 32, 1);
    emit_movq_xr(XS1, SCR0);
  }
  cx_call_restore();
}

/* push part (0 real, 1 imaginary) of a _Complex long double operand; a real
 * operand is its own real part and has a zero imaginary one */
static void x87_cx_push(const MachineOperand *m, int part)
{
  if (!m->is_complex)
  {
    if (part)
      ob(0xD9), ob(0xEE); /* fldz */
    else
      x87_push(m);
    return;
  }
  load_address(SCR1, m);
  x87_mem(0xDB, 5, SCR1, 16 * part); /* fldt */
}

/* _Complex long double arithmetic on the x87 stack.  Both parts are computed
 * before either is stored: the destination may be an operand. */
static void x87_complex_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op)
{
  const int c1 = src1.is_complex, c2 = src2.is_complex;
  switch (op)
  {
  case TCCIR_OP_FADD:
  case TCCIR_OP_FSUB:
    for (int p = 0; p < 2; p++)
    {
      x87_cx_push(&src2, p);
      x87_cx_push(&src1, p);
      ob(0xDE), ob(op == TCCIR_OP_FADD ? 0xC1 : 0xE1); /* st(1) = st(0) op st(1), pop */
    }
    break;
  case TCCIR_OP_FMUL:
    if (!c1 || !c2)
    {
      /* a real factor scales each part (no 0 * inf from a made-up 0i) */
      const MachineOperand *r = c1 ? &src2 : &src1, *z = c1 ? &src1 : &src2;
      for (int p = 0; p < 2; p++)
      {
        x87_push(r);
        x87_cx_push(z, p);
        ob(0xDE), ob(0xC9); /* fmulp */
      }
      break;
    }
    /* (a+bi)(c+di) = (ac-bd) + (ad+bc)i */
    x87_cx_push(&src1, 0), x87_cx_push(&src2, 0), ob(0xDE), ob(0xC9); /* ac */
    x87_cx_push(&src1, 1), x87_cx_push(&src2, 1), ob(0xDE), ob(0xC9); /* bd */
    ob(0xDE), ob(0xE9);                                               /* ac - bd */
    x87_cx_push(&src1, 0), x87_cx_push(&src2, 1), ob(0xDE), ob(0xC9); /* ad */
    x87_cx_push(&src1, 1), x87_cx_push(&src2, 0), ob(0xDE), ob(0xC9); /* bc */
    ob(0xDE), ob(0xC1);                                               /* ad + bc */
    break;
  case TCCIR_OP_FDIV:
    if (!c2)
    {
      for (int p = 0; p < 2; p++)
      {
        x87_push(&src2);
        x87_cx_push(&src1, p);
        ob(0xDE), ob(0xF1); /* st(1) = st(0) / st(1), pop */
      }
      break;
    }
    /* __divxc3(a, b, c, d): the four in memory, the quotient back in st(0)
     * (real) and st(1) */
    cx_call_save();
    emit_rsp_adjust(-64);
    for (int k = 0; k < 4; k++)
    {
      x87_cx_push(k < 2 ? &src1 : &src2, k & 1);
      x87_mem(0xDB, 7, TREG_RSP, 16 * k); /* fstpt */
    }
    ob(0xE8);
    o_pcrel(external_helper_sym(tok_alloc_const("__divxc3")), 0, R_X86_64_PLT32);
    emit_rsp_adjust(64);
    cx_call_restore();
    ob(0xD9), ob(0xC9); /* fxch: imaginary on top, as the other ops leave it */
    break;
  default:
    unsupported("complex floating point", &src1);
  }
  /* st(0) imaginary, st(1) real */
  load_address(SCR1, &dest);
  x87_mem(0xDB, 7, SCR1, 16); /* fstpt imag */
  x87_mem(0xDB, 7, SCR1, 0);  /* fstpt real */
}

static void x86_complex_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op)
{
  const int dbl = src1.btype == IROP_BTYPE_FLOAT64 || src2.btype == IROP_BTYPE_FLOAT64 ||
                  dest.btype == IROP_BTYPE_FLOAT64;
  const int pfx = dbl ? 0xF2 : 0xF3;
  const int c1 = src1.is_complex, c2 = src2.is_complex;
  switch (op)
  {
  case TCCIR_OP_FADD:
  case TCCIR_OP_FSUB:
  {
    const int opc = op == TCCIR_OP_FADD ? 0x58 : 0x5C;
    cx_load_xmm(XS0, &src1, 0, dbl);
    cx_load_xmm(XS1, &src1, 1, dbl);
    cx_load_xmm(XS2, &src2, 0, dbl);
    cx_load_xmm(XS3, &src2, 1, dbl);
    emit_sse(pfx, opc, XS0, XS2);
    emit_sse(pfx, opc, XS1, XS3);
    break;
  }
  case TCCIR_OP_FMUL:
    if (!c1 || !c2)
    {
      /* a real factor scales each part (no 0 * inf from a made-up 0i) */
      const MachineOperand *r = c1 ? &src2 : &src1, *z = c1 ? &src1 : &src2;
      cx_load_xmm(XS2, r, 0, dbl);
      cx_load_xmm(XS0, z, 0, dbl);
      cx_load_xmm(XS1, z, 1, dbl);
      emit_sse(pfx, 0x59, XS0, XS2);
      emit_sse(pfx, 0x59, XS1, XS2);
      break;
    }
    /* (a+bi)(c+di) = (ac-bd) + (ad+bc)i */
    cx_load_xmm(XS0, &src1, 0, dbl); /* a */
    cx_load_xmm(XS1, &src1, 1, dbl); /* b */
    cx_load_xmm(XS2, &src2, 0, dbl); /* c */
    cx_load_xmm(XS3, &src2, 1, dbl); /* d */
    emit_movq_rx(SCR1, XS0);         /* r10 = a */
    emit_movq_rx(SCR0, XS1);         /* r11 = b */
    emit_sse(pfx, 0x59, XS0, XS2);   /* ac */
    emit_sse(pfx, 0x59, XS1, XS3);   /* bd */
    emit_sse(pfx, 0x5C, XS0, XS1);   /* real */
    emit_movq_xr(XS1, SCR0);
    emit_sse(pfx, 0x59, XS1, XS2);   /* bc */
    emit_movq_xr(XS2, SCR1);
    emit_sse(pfx, 0x59, XS2, XS3);   /* ad */
    emit_sse(pfx, 0x58, XS1, XS2);   /* imaginary */
    break;
  case TCCIR_OP_FDIV:
    if (!c2)
    {
      cx_load_xmm(XS2, &src2, 0, dbl);
      cx_load_xmm(XS0, &src1, 0, dbl);
      cx_load_xmm(XS1, &src1, 1, dbl);
      emit_sse(pfx, 0x5E, XS0, XS2);
      emit_sse(pfx, 0x5E, XS1, XS2);
      break;
    }
    cx_div_call(&src1, &src2, dbl);
    break;
  default:
    unsupported("complex floating point", &src1);
  }
  cx_store(&dest, dbl);
}

static void x86_fp_mop_impl(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op,
                                    int is_complex)
{
  /* As on ARM, only the arithmetic ops have complex forms; FCMP, FNEG and the
   * conversions are scalar whatever the flag says. */
  /* The IR's is_complex also marks an x87 long double (irop_is_ldouble):
   * what is really complex is what the MachineOperands say. */
  is_complex = src1.is_complex || src2.is_complex || dest.is_complex;
  if (src1.is_ldouble || src2.is_ldouble || dest.is_ldouble)
  {
    if (is_complex && op >= TCCIR_OP_FADD && op <= TCCIR_OP_FDIV)
      x87_complex_mop(src1, src2, dest, op);
    else
      x87_fp_mop(src1, src2, dest, op);
    return;
  }
  if (is_complex && op >= TCCIR_OP_FADD && op <= TCCIR_OP_FDIV)
  {
    x86_complex_mop(src1, src2, dest, op);
    return;
  }
  const int dbl = fp_is_double(&src1) || (op != TCCIR_OP_CVT_FTOF && fp_is_double(&dest));
  const int pfx = dbl ? 0xF2 : 0xF3;
  switch (op)
  {
  case TCCIR_OP_FADD:
  case TCCIR_OP_FSUB:
  case TCCIR_OP_FMUL:
  case TCCIR_OP_FDIV:
  {
    static const unsigned char opc[4] = {0x58, 0x5C, 0x59, 0x5E};
    /* computed in dest's xmm when it has one: dest = src1; dest op= src2,
     * src2 read from its own xmm in place */
    const int dx = dest.kind == MACH_OP_VFP_REG && !dest.needs_deref ? dest.u.reg.r0 : XS0;
    int s2x = XS1;
    uint64_t c2;
    const int c2ok = x86_fpc_bits(&src2, &c2) && c2 != 0;
    if (src2.kind == MACH_OP_VFP_REG && !src2.needs_deref && src2.u.reg.r0 != dx)
      s2x = src2.u.reg.r0;
    else if (!c2ok)
      load_xmm(XS1, &src2);
    load_xmm(dx, &src1);
    /* a constant second operand straight from the pool:  op dx, [rip+c] */
    if (!c2ok || !emit_rip_const_op(pfx, opc[op - TCCIR_OP_FADD], dx, c2))
    {
      if (c2ok)
        load_xmm(XS1, &src2);
      emit_sse(pfx, opc[op - TCCIR_OP_FADD], dx, s2x);
    }
    if (dx == XS0)
      store_xmm(&dest, XS0);
    return;
  }
  case TCCIR_OP_FNEG:
    load_value(SCR0, &src1);
    rex(dbl, 0, 0, SCR0, 0); /* btc r11, 63 / 31 */
    ob(0x0F);
    ob(0xBA);
    modrm_rr(7, SCR0);
    ob(dbl ? 63 : 31);
    break;
  case TCCIR_OP_FCMP:
  {
    /* ucomis[sd] a, b with the operands where they are: an xmm home, a pool
     * constant as the memory operand, else through xmm15/xmm14 */
    const int a = src1.kind == MACH_OP_VFP_REG && !src1.needs_deref ? src1.u.reg.r0 : XS0;
    uint64_t c2;
    if (a == XS0)
      load_xmm(XS0, &src1);
    if (x86_fpc_bits(&src2, &c2) && emit_rip_const_op(dbl ? 0x66 : 0, 0x2E, a, c2))
    {
      x86_fcmp_flags = 1;
      return;
    }
    const int b = src2.kind == MACH_OP_VFP_REG && !src2.needs_deref ? src2.u.reg.r0 : XS1;
    if (b == XS1)
      load_xmm(XS1, &src2);
    if (dbl)
      ob(0x66);
    rex(0, a, 0, b, 0);
    ob(0x0F);
    ob(0x2E);
    modrm_rr(a, b);
    x86_fcmp_flags = 1;
    return;
  }
  case TCCIR_OP_CVT_FTOF:
    load_xmm(XS0, &src1);
    emit_sse(fp_is_double(&src1) ? 0xF2 : 0xF3, 0x5A, XS0, XS0); /* cvtsd2ss / cvtss2sd */
    store_xmm(&dest, XS0);
    return;
  case TCCIR_OP_CVT_ITOF:
  {
    const int dd = fp_is_double(&dest);
    load_value(SCR0, &src1);
    /* The 64-bit convert reads the whole register: extend a narrower source
     * by its own width and signedness (a TEMP's slot is read as a zero-
     * extended word, so a short -2 converted as 4294967294). */
    /* (load_value zero-extends a 4-byte int read from an XMM register via movd) */
    if (mop_size(&src1) < 8)
      emit_extend(SCR0, mop_size(&src1), !src1.is_unsigned);
    if (src1.is_unsigned && mop_size(&src1) == 8)
    {
      /* top bit set: halve keeping the low bit, convert, double */
      emit_alu_rr(0x85, SCR0, SCR0, 1); /* test */
      const int neg = jmp8(0x78);        /* js */
      emit_cvtsi2f(dd, XS0, SCR0);
      const int done = jmp8(0xEB);
      jmp8_here(neg);
      emit_mov_rr(SCR1, SCR0, 1);
      emit_alu_imm(4, SCR1, 1, 1);       /* and r10, 1 */
      emit_shift_imm(5, SCR0, 1, 1);     /* shr r11, 1 */
      emit_alu_rr(0x09, SCR0, SCR1, 1);  /* or */
      emit_cvtsi2f(dd, XS0, SCR0);
      emit_sse(dd ? 0xF2 : 0xF3, 0x58, XS0, XS0);
      jmp8_here(done);
      store_xmm(&dest, XS0);
      return;
    }
    {
      /* into dest's xmm when it has one (cvtsi2s[sd] keeps the rest of it) */
      const int x = dest.kind == MACH_OP_VFP_REG && !dest.needs_deref ? dest.u.reg.r0 : XS0;
      ob(dd ? 0xF2 : 0xF3);
      rex(1, x, 0, SCR0, 0);
      ob(0x0F);
      ob(0x2A);
      modrm_rr(x, SCR0);
      store_xmm(&dest, x);
    }
    return;
  }
  case TCCIR_OP_CVT_FTOI:
    load_xmm(XS0, &src1);
    if (dest.is_unsigned && mop_size(&dest) == 8)
    {
      /* >= 2^63: subtract it, convert, set the top bit */
      const int sd = fp_is_double(&src1);
      emit_mov_ri(SCR1, sd ? 0x43E0000000000000ll : 0x5F000000ll, 1);
      emit_movq_xr(XS1, SCR1);
      if (sd)
        ob(0x66);
      rex(0, XS0, 0, XS1, 0); /* ucomis xmm15, xmm14 */
      ob(0x0F);
      ob(0x2E);
      modrm_rr(XS0, XS1);
      const int big = jmp8(0x73); /* jae */
      emit_cvtf2si(sd, SCR0, XS0);
      const int done = jmp8(0xEB);
      jmp8_here(big);
      emit_sse(sd ? 0xF2 : 0xF3, 0x5C, XS0, XS1);
      emit_cvtf2si(sd, SCR0, XS0);
      rex(1, 0, 0, SCR0, 0); /* btc r11, 63 */
      ob(0x0F);
      ob(0xBA);
      modrm_rr(7, SCR0);
      ob(63);
      jmp8_here(done);
      break;
    }
    ob(fp_is_double(&src1) ? 0xF2 : 0xF3); /* cvtts[sd]2si r11, xmm15 (64-bit) */
    rex(1, SCR0, 0, XS0, 0);
    ob(0x0F);
    ob(0x2C);
    modrm_rr(SCR0, XS0);
    break;
  default:
    tcc_error("x86_64 backend: floating-point op %d not implemented yet", (int)op);
  }
  store_value(&dest, SCR0);
}

/* ---- calls ------------------------------------------------------------------------- */

/* reg <- the ADDRESS of the object an aggregate operand names (a struct or
 * _Complex value lives in memory: its local slot, a global, or behind a
 * pointer). */
static void load_address(int reg, const MachineOperand *m)
{
  switch (m->kind)
  {
  case MACH_OP_SPILL:
    if (m->needs_deref)
      emit_load_mem(reg, TREG_RBP, m->u.spill.offset, 8, 0, 1);
    else
      emit_lea_mem(reg, TREG_RBP, m->u.spill.offset);
    return;
  case MACH_OP_FRAME_ADDR:
    emit_lea_mem(reg, TREG_RBP, m->u.frame.offset);
    return;
  case MACH_OP_PARAM_STACK:
    emit_lea_mem(reg, TREG_RBP, 16 + m->u.param.offset);
    return;
  case MACH_OP_CHAIN_REL:
    emit_chain_level(reg, chain_depth(m));
    if (m->needs_deref)
      emit_load_mem(reg, reg, m->u.chain.offset, 8, 0, 1);
    else
      emit_lea_mem(reg, reg, m->u.chain.offset);
    return;
  case MACH_OP_SYMBOL:
    emit_lea_rip(reg, m->u.sym.sym, m->u.sym.addend);
    return;
  case MACH_OP_REG:
    if (x86_reg_ok(m->u.reg.r0))
    {
      emit_mov_rr(reg, m->u.reg.r0, 1);
      return;
    }
    break;
  case MACH_OP_IMM: /* an aggregate at an absolute address */
    if (m->needs_deref)
    {
      emit_mov_ri(reg, m->u.imm.val, 1);
      return;
    }
    break;
  default:
    break;
  }
  unsupported("aggregate operand", m);
}

/* An aggregate argument's address is pushed at its own FUNCPARAMVAL (nested
 * calls stay LIFO) and the call copies it.  A scalar is read at the call from
 * its IR operand: the allocator keeps a FUNCPARAMVAL source live up to its
 * CALL, as on ARM. */
static int arg_pushed(IROperand a)
{
  return a.btype == IROP_BTYPE_STRUCT || a.is_complex || irop_is_ldouble(a);
}

ST_FUNC void tcc_gen_machine_func_parameter_mop(MachineOperand src1, MachineOperand src2_enc, TccIrOp op)
{
  (void)src2_enc;
  if (op != TCCIR_OP_FUNCPARAMVAL)
    return;
  if (!(src1.btype == IROP_BTYPE_STRUCT || src1.is_complex || src1.is_ldouble))
    return;
  load_address(SCR0, &src1);
  emit_push(SCR0);
  x86_push_depth += 8;
}

/* The IR position of each argument's FUNCPARAMVAL (call_args), for
 * push_slot: -freverse-funcargs pushes the last argument first. */
static int x86_arg_irpos[64];

/* The arguments of call `call_id` (whose CALL is at call_idx), by index. */
static int call_args(TCCIRState *ir, int call_idx, int call_id, int argc, IROperand *args)
{
  int found = 0;
  for (int j = call_idx - 1; j >= 0 && found < argc; --j)
  {
    const IRQuadCompact *p = &ir->compact_instructions[j];
    if (p->op != TCCIR_OP_FUNCPARAMVAL)
      continue;
    const IROperand src2 = tcc_ir_get_src2(ir, j);
    if (irop_is_none(src2) || TCCIR_DECODE_CALL_ID((uint32_t)src2.u.imm32) != call_id)
      continue;
    const int idx = TCCIR_DECODE_PARAM_IDX((uint32_t)src2.u.imm32);
    if (idx >= 0 && idx < argc)
    {
      args[idx] = tcc_ir_get_src1(ir, j);
      if (idx < 64)
        x86_arg_irpos[idx] = j;
      found++;
    }
  }
  return found;
}

/* [rsp + push_slot(a)] holds what aggregate argument a's FUNCPARAMVAL
 * pushed, before the call's own adjustment: the first pushed is the deepest. */
static int push_slot(const IROperand *args, int argc, int a)
{
  int later = 0;
  for (int b = 0; b < argc; b++)
    if (b != a && arg_pushed(args[b]))
      later += argc > 64 ? b > a : x86_arg_irpos[b] > x86_arg_irpos[a];
  return 8 * later;
}

/* The ABI description of an argument operand, as params.c describes the
 * callee's parameters -- both sides classify with tcc_abi_classify_argument. */
static TCCAbiArgDesc arg_desc(IROperand a)
{
  TCCAbiArgDesc d = {0};
  if (a.btype == IROP_BTYPE_STRUCT)
  {
    int align = 1;
    CType *ct = tcc_ir_pool_get_ctype_ptr(tcc_state->ir, a.u.s.ctype_idx);
    d.kind = TCC_ABI_ARG_STRUCT_BYVAL;
    d.size = (uint32_t)irop_type_size_align(a, &align);
    d.alignment = (uint32_t)(align < 1 ? 1 : align);
    if (ct)
    {
      int sse_mask;
      d.hfa_count = (uint8_t)x86_64_struct_eightbytes(ct, &sse_mask);
      d.hfa_base = (uint8_t)sse_mask;
    }
  }
  else if (irop_is_ldouble(a))
  {
    /* SysV X87 (and COMPLEX_X87 as an argument): memory, 16-aligned */
    d.kind = TCC_ABI_ARG_STRUCT_BYVAL;
    d.size = irop_is_true_complex(a) ? 32 : 16;
    d.alignment = 16;
  }
  else if (a.is_complex)
  {
    const int elem = btype_size(a.btype);
    const int fp = a.btype == IROP_BTYPE_FLOAT32 || a.btype == IROP_BTYPE_FLOAT64;
    d.kind = TCC_ABI_ARG_STRUCT_BYVAL;
    d.size = (uint32_t)(2 * elem);
    d.alignment = (uint32_t)elem;
    /* eightbytes, SSE for a floating complex, as params.c says */
    d.hfa_count = (uint8_t)((2 * elem + 7) / 8);
    d.hfa_base = (uint8_t)(fp ? 3 : 0);
  }
  else
  {
    const int wide = irop_needs_pair(a);
    d.kind = wide ? TCC_ABI_ARG_SCALAR64 : TCC_ABI_ARG_SCALAR32;
    d.size = wide ? 8 : 4;
    d.alignment = d.size;
    d.is_float = a.btype == IROP_BTYPE_FLOAT32 || a.btype == IROP_BTYPE_FLOAT64;
  }
  return d;
}

/* r10 <- the address of struct argument `a`: a frame slot or a symbol straight
 * from the IR operand (its MachineOperand can name the variable vreg's spill
 * slot instead); through a pointer, what its FUNCPARAMVAL pushed, now at
 * [rsp+pushed]. */
static void struct_arg_address(TCCIRState *ir, IROperand a, int pushed)
{
  const int tag = irop_get_tag(a);
  if (tag == IROP_TAG_STACKOFF)
    emit_lea_mem(SCR1, TREG_RBP, (a.is_param ? 16 : 0) + irop_get_stack_offset(a));
  else if (tag == IROP_TAG_SYMREF)
  {
    IRPoolSymref *sr = irop_get_symref_ex(ir, a);
    if (!sr)
      tcc_error("internal: x86_64 struct argument without its symbol");
    emit_lea_rip(SCR1, sr->sym, sr->addend);
  }
  else
    emit_load_mem(SCR1, TREG_RSP, pushed, 8, 0, 1);
}

/* reg <- the n (1..8) bytes at [base+off], zero-extended, reading none past
 * them (an eightbyte at the end of a struct).  Uses r11 unless n is 1/2/4/8. */
static void load_partial(int reg, int base, int32_t off, int n)
{
  for (int k = 0; k < n;)
  {
    const int c = n - k >= 8 ? 8 : n - k >= 4 ? 4 : n - k >= 2 ? 2 : 1;
    if (k == 0)
      emit_load_mem(reg, base, off, c, 0, 1);
    else
    {
      emit_load_mem(SCR0, base, off + k, c, 0, 1);
      emit_shift_imm(4, SCR0, 8 * k, 1); /* shl */
      emit_alu_rr(0x09, reg, SCR0, 1);   /* or */
    }
    k += c;
  }
}

/* 16-bit lane K of xmm <- [base+off] */
static void emit_pinsrw_mem(int x, int base, int32_t off, int k)
{
  ob(0x66);
  rex(0, x, 0, base, 0);
  ob(0x0F);
  ob(0xC4);
  modrm_mem(x, base, off);
  ob(k);
}

/* xmm <- the 4 or 8 bytes at [base+off] (movd / movq); 2 or 6 are halves */
static void load_xmm_mem(int x, int base, int32_t off, int n)
{
  if (n == 2)
  {
    emit_pinsrw_mem(x, base, off, 0);
    return;
  }
  if (n >= 8)
  {
    ob(0xF3);
    rex(0, x, 0, base, 0);
    ob(0x0F);
    ob(0x7E);
  }
  else
  {
    ob(0x66);
    rex(0, x, 0, base, 0);
    ob(0x0F);
    ob(0x6E);
  }
  modrm_mem(x, base, off);
  if (n == 6)
    emit_pinsrw_mem(x, base, off + 4, 2);
}

/* [base+off ..] <- the low n (1..8) bytes of reg, writing none past them
 * (via r11 unless n is 1/2/4/8). */
static void store_partial(int reg, int base, int32_t off, int n)
{
  if (n == 8 || n == 4 || n == 2 || n == 1)
  {
    emit_store_mem(reg, base, off, n);
    return;
  }
  emit_mov_rr(SCR0, reg, 1);
  for (int k = 0; k < n;)
  {
    const int c = n - k >= 4 ? 4 : n - k >= 2 ? 2 : 1;
    emit_store_mem(SCR0, base, off + k, c);
    k += c;
    if (k < n)
      emit_shift_imm(5, SCR0, 8 * c, 1); /* shr */
  }
}

/* [base+off] <- the low 4 or 8 bytes of xmm (movd / movq) */
static void store_xmm_mem(int x, int base, int32_t off, int n)
{
  ob(0x66);
  rex(0, x, 0, base, 0);
  ob(0x0F);
  ob(n >= 8 ? 0xD6 : 0x7E);
  modrm_mem(x, base, off);
}

/* [rsp+dst_off ..] <- size bytes at [r10] (8/4/2/1 at a time: no read past the
 * object's end) */
static void copy_from_r10(int32_t dst_off, int size)
{
  int k = 0;
  while (k < size)
  {
    const int c = size - k >= 8 ? 8 : size - k >= 4 ? 4 : size - k >= 2 ? 2 : 1;
    emit_load_mem(SCR0, SCR1, k, c, 0, 1);
    emit_store_mem(SCR0, TREG_RSP, dst_off + k, c);
    k += c;
  }
}

/* ---- __tcc_vloop: the vectorizer's SSE2 loops (opt/flat/loop/vectorize.c) -- */

#define VX_T0 13 /* xmm13-15: the vector ops' temporaries */
#define VX_T1 14
#define VX_T2 15

/* [pfx] 0F opc  xmm d, xmm s */
static void vx_rr(int pfx, int opc, int d, int s)
{
  if (pfx)
    ob(pfx);
  rex(0, d, 0, s, 0);
  ob(0x0F);
  ob(opc);
  modrm_rr(d, s);
}

static void vx_rri(int pfx, int opc, int d, int s, int imm)
{
  vx_rr(pfx, opc, d, s);
  ob(imm & 0xFF);
}

/* [pfx] 0F opc  reg, [base + idx << scale + disp] */
static void vx_mem(int pfx, int opc, int reg, int base, int idx, int scale, int32_t disp)
{
  if (pfx)
    ob(pfx);
  rex(0, reg, idx >= 0 ? idx : 0, base, 0);
  ob(0x0F);
  ob(opc);
  modrm_sib(reg, base, idx, scale, disp);
}

static void vx_movaps(int d, int s)
{
  if (d != s)
    vx_rr(0, 0x28, d, s);
}

/* lea r64, [base + idx << scale + disp] */
static void vx_lea(int d, int base, int idx, int scale, int32_t disp)
{
  rex(1, d, idx >= 0 ? idx : 0, base, 0);
  ob(0x8D);
  modrm_sib(d, base, idx, scale, disp);
}

/* xmm x <- r (movd, 32 bits; movq with w) */
static void vx_from_gpr(int x, int r, int w)
{
  ob(0x66);
  rex(w, x, 0, r, 0);
  ob(0x0F);
  ob(0x6E);
  modrm_rr(x, r);
}

/* a jcc / jmp rel32 to be patched: the position of its field */
static int vx_jump(int cc)
{
  if (cc < 0)
    ob(0xE9);
  else
    ob(0x0F), ob(0x80 | cc);
  const int at = ind;
  o32(0);
  return at;
}

static void vx_patch(int at, int target)
{
  if (!x86_dry && !nocode_wanted)
    write32le(cur_text_section->data + at, (uint32_t)(target - (at + 4)));
}

/* every lane of x: a copy of its first (type: VL_*) */
static void vx_broadcast(int x, int type)
{
  if (type == VL_F64)
  {
    vx_rr(0, 0x16, x, x); /* movlhps */
    return;
  }
  if (type == VL_I8)
    vx_rr(0x66, 0x60, x, x); /* punpcklbw: the byte in the low word */
  if (type == VL_I8 || type == VL_I16)
    vx_rri(0xF2, 0x70, x, x, 0); /* pshuflw 0: the word in the low dword */
  vx_rri(0x66, 0x70, x, x, 0); /* pshufd 0 */
}

static int vx_size_log2(int type)
{
  return type == VL_F64 ? 3 : type == VL_I8 ? 0 : type == VL_I16 ? 1 : 2;
}

/* 16-byte constants in .rodata, as x86_fpc_sym keeps the scalar ones: the
 * dry run records, the real run allocates, both fill the table alike. */
#define X86_VPC_MAX 256
static struct
{
  uint64_t lo, hi;
  Sym *sym;
} x86_vpc[X86_VPC_MAX];
static int x86_vpc_n;
static Section *x86_vpc_sec;
static int x86_vpc_unit;

static Sym *x86_vpc_sym(uint64_t lo, uint64_t hi, int *ok)
{
  *ok = 1;
  if (x86_vpc_sec != rodata_section || x86_vpc_unit != tcc_unit_seq)
  {
    x86_vpc_sec = rodata_section;
    x86_vpc_unit = tcc_unit_seq;
    x86_vpc_n = 0;
  }
  int k = 0;
  while (k < x86_vpc_n && (x86_vpc[k].lo != lo || x86_vpc[k].hi != hi))
    k++;
  if (k < x86_vpc_n && (x86_vpc[k].sym || x86_dry || nocode_wanted))
    return x86_vpc[k].sym;
  if (k == X86_VPC_MAX)
  {
    *ok = 0;
    return NULL;
  }
  Sym *sym = NULL;
  if (!x86_dry && !nocode_wanted)
  {
    static CType v_type = {VT_LLONG | VT_UNSIGNED};
    const size_t off = section_add(rodata_section, 16, 16);
    write64le(rodata_section->data + off, lo);
    write64le(rodata_section->data + off + 8, hi);
    sym = get_sym_ref(&v_type, rodata_section, off, 16);
  }
  x86_vpc[k].lo = lo;
  x86_vpc[k].hi = hi;
  x86_vpc[k].sym = sym;
  if (k == x86_vpc_n)
    x86_vpc_n++;
  return sym;
}

/* xmm x <- the 16 bytes hi:lo: movdqa from the pool (with it full, built
 * through r10 and xmm15 / xmm14) */
static void vx_const128(int x, uint64_t lo, uint64_t hi)
{
  int ok;
  Sym *sym = x86_vpc_sym(lo, hi, &ok);
  if (ok)
  {
    ob(0x66);
    rex(0, x, 0, 0, 0);
    ob(0x0F);
    ob(0x6F);
    ob(0x05 | ((x & 7) << 3));
    if (sym)
      o_pcrel(sym, 0, R_X86_64_PC32);
    else
      o32(0);
    return;
  }
  const int t = x == VX_T2 ? VX_T1 : VX_T2;
  emit_mov_ri(SCR1, (int64_t)lo, 1);
  vx_from_gpr(x, SCR1, 1);
  emit_mov_ri(SCR1, (int64_t)hi, 1);
  vx_from_gpr(t, SCR1, 1);
  vx_rr(0x66, 0x6C, x, t); /* punpcklqdq */
}

/* every lane: bits (an int's low bits in char/short lanes) */
static void vx_const(int x, int type, int64_t bits)
{
  uint64_t q;
  if (type == VL_F64)
    q = (uint64_t)bits;
  else if (type == VL_I8)
    q = 0x0101010101010101ull * (uint8_t)bits;
  else if (type == VL_I16)
    q = 0x0001000100010001ull * (uint16_t)bits;
  else
    q = ((uint64_t)(uint32_t)bits << 32) | (uint32_t)bits;
  vx_const128(x, q, q);
}

/* d = a * b, 32-bit lanes: pmuludq on the even and the odd lanes (b_uni:
 * b's lanes are all equal, so it serves the odd ones as it is) */
static void vx_mul32(int d, int a, int b, int b_uni)
{
  vx_movaps(VX_T0, a);
  vx_rr(0x66, 0xF4, VX_T0, b);        /* pmuludq: p0, p2 */
  vx_rri(0x66, 0x70, VX_T1, a, 0xF5); /* pshufd: a1 a1 a3 a3 */
  if (!b_uni)
  {
    vx_rri(0x66, 0x70, VX_T2, b, 0xF5);
    b = VX_T2;
  }
  vx_rr(0x66, 0xF4, VX_T1, b);         /* p1, p3 */
  vx_rri(0x66, 0x70, d, VX_T0, 8);     /* p0 p2 . . */
  vx_rri(0x66, 0x70, VX_T1, VX_T1, 8); /* p1 p3 . . */
  vx_rr(0x66, 0x62, d, VX_T1);         /* punpckldq: p0 p1 p2 p3 */
}

/* the SSE opcode (and prefix) of a lane-wise op */
static int vx_opcode(int op, int type, int *pfx, int *comm)
{
  *comm = op == TCCIR_OP_ADD || op == TCCIR_OP_AND || op == TCCIR_OP_OR || op == TCCIR_OP_XOR ||
          op == TCCIR_OP_FADD || op == TCCIR_OP_FMUL;
  /* (the bitwise ops as pand/por/pxor whatever the lanes hold) */
  *pfx = type == VL_F32 && op != TCCIR_OP_AND && op != TCCIR_OP_OR && op != TCCIR_OP_XOR ? 0 : 0x66;
  switch (op)
  {
  case TCCIR_OP_ADD: return type == VL_I8 ? 0xFC : type == VL_I16 ? 0xFD : 0xFE; /* paddb/w/d */
  case TCCIR_OP_SUB: return type == VL_I8 ? 0xF8 : type == VL_I16 ? 0xF9 : 0xFA; /* psubb/w/d */
  case TCCIR_OP_AND: return 0xDB;  /* pand */
  case TCCIR_OP_OR: return 0xEB;   /* por */
  case TCCIR_OP_XOR: return 0xEF;  /* pxor */
  case TCCIR_OP_FADD: return 0x58; /* addps / addpd */
  case TCCIR_OP_FSUB: return 0x5C;
  case TCCIR_OP_FMUL: return 0x59;
  case TCCIR_OP_FDIV: return 0x5E;
  default: return -1;
  }
}

/* d = a * b, char lanes: the low byte of a word product depends only on
 * the low bytes -- the even bytes from one pmullw, the odd ones moved down,
 * multiplied and moved back */
static void vx_mul8(int d, int a, int b)
{
  vx_movaps(VX_T0, a);
  vx_rr(0x66, 0xD5, VX_T0, b);      /* pmullw */
  vx_movaps(VX_T1, a);
  vx_rri(0x66, 0x71, 2, VX_T1, 8);  /* psrlw 8 */
  vx_movaps(VX_T2, b);
  vx_rri(0x66, 0x71, 2, VX_T2, 8);
  vx_rr(0x66, 0xD5, VX_T1, VX_T2);
  vx_rri(0x66, 0x71, 6, VX_T1, 8);  /* psllw 8 */
  vx_rri(0x66, 0x71, 6, VX_T0, 8);  /* psllw 8 */
  vx_rri(0x66, 0x71, 2, VX_T0, 8);  /* psrlw 8: clear high bytes without clobbering VX_T1 */
  vx_rr(0x66, 0xEB, VX_T0, VX_T1);  /* por */
  vx_movaps(d, VX_T0);
}

/* d = a op b, two-address (a_uni / b_uni: all lanes equal) */
static void vx_bin(int op, int type, int d, int a, int b, int a_uni, int b_uni)
{
  if (op == TCCIR_OP_MUL && type == VL_I8)
  {
    vx_mul8(d, a, b);
    return;
  }
  if (op == TCCIR_OP_MUL && type == VL_I16)
    op = -1; /* pmullw, below */
  else if (op == TCCIR_OP_MUL)
  {
    if (a_uni && !b_uni)
      vx_mul32(d, b, a, 1);
    else
      vx_mul32(d, a, b, b_uni);
    return;
  }
  int pfx = 0x66, comm = 1;
  const int opc = op < 0 ? 0xD5 : vx_opcode(op, type, &pfx, &comm);
  if (opc < 0)
    tcc_error("internal: x86_64 vector op %d", op);
  if (d == b && d != a)
  {
    if (comm)
    {
      vx_rr(pfx, opc, d, a);
      return;
    }
    vx_movaps(VX_T0, b);
    b = VX_T0;
  }
  vx_movaps(d, a);
  vx_rr(pfx, opc, d, b);
}

/* the element(s) at [base + idx << scale + disp] into x / from x */
static void vx_load(int x, int type, int base, int idx, int scale, int32_t disp)
{
  if (type != VL_F32 && type != VL_F64)
    vx_mem(0xF3, 0x6F, x, base, idx, scale, disp); /* movdqu */
  else
    vx_mem(type == VL_F64 ? 0x66 : 0, 0x10, x, base, idx, scale, disp); /* movupd / movups */
}

static void vx_node(const TCCVLoop *L, const TCCVNode *n)
{
  const int x = n->reg;
  switch (n->kind)
  {
  case VN_SPLAT:
    if (L->arg_reg[n->arg] < 0)
    {
      /* a stack argument: movd / movss / movsd */
      if (n->type != VL_F32 && n->type != VL_F64)
      {
        ob(0x66);
        rex(0, x, 0, TREG_RSP, 0);
        ob(0x0F);
        ob(0x6E);
        modrm_sib(x, TREG_RSP, -1, 0, L->arg_stk[n->arg]);
      }
      else
        vx_mem(n->type == VL_F64 ? 0xF2 : 0xF3, 0x10, x, TREG_RSP, -1, 0, L->arg_stk[n->arg]);
    }
    else if (!L->arg_kind[n->arg])
      vx_from_gpr(x, L->arg_reg[n->arg], 0);
    vx_broadcast(x, n->type); /* an FP one in its argument register */
    break;
  case VN_CONST:
    vx_const(x, n->type, n->imm);
    break;
  case VN_LOAD_UNI:
    if (n->op && n->type == VL_I32)
    {
      /* a char/short element in int lanes: movzx / movsx through r10 */
      emit_load_mem(SCR1, L->arg_reg[n->arg], (int32_t)n->imm, n->op, n->b == 1, 0);
      vx_from_gpr(x, SCR1, 0);
    }
    else if (n->type == VL_I8 || n->type == VL_I16)
    {
      /* through r10: no read past the element */
      emit_load_mem(SCR1, L->arg_reg[n->arg], (int32_t)n->imm, n->type == VL_I8 ? 1 : 2, 0, 0);
      vx_from_gpr(x, SCR1, 0);
    }
    else if (n->type == VL_I32)
    {
      ob(0x66);
      rex(0, x, 0, L->arg_reg[n->arg], 0);
      ob(0x0F);
      ob(0x6E); /* movd */
      modrm_sib(x, L->arg_reg[n->arg], -1, 0, (int32_t)n->imm);
    }
    else
      vx_mem(n->type == VL_F64 ? 0xF2 : 0xF3, 0x10, x, L->arg_reg[n->arg], -1, 0, (int32_t)n->imm); /* movsd/ss */
    vx_broadcast(x, n->type);
    break;
  case VN_IOTA:
  {
    /* i + imm + {0, 1, 2, ...} in the lanes' width */
    const uint32_t c = (uint32_t)n->imm;
    const int w = n->type == VL_I8 ? 8 : n->type == VL_I16 ? 16 : 32;
    uint64_t q[2] = {0, 0};
    for (int l = 0; l < 128 / w; l++)
      q[l * w / 64] |= ((uint64_t)((c + l) & (w == 32 ? 0xFFFFFFFFu : (1u << w) - 1))) << (l * w % 64);
    vx_from_gpr(x, TREG_RAX, 0);
    vx_broadcast(x, n->type);
    vx_const128(VX_T0, q[0], q[1]);
    vx_rr(0x66, w == 8 ? 0xFC : w == 16 ? 0xFD : 0xFE, x, VX_T0);
    break;
  }
  case VN_LOAD:
    if (n->op && n->type == VL_I32)
    {
      /* 4 chars (movd) / shorts (movq) widened to int lanes: unpacked with
       * zeros, or with themselves and shifted back (sign) */
      const int base = L->arg_reg[n->arg], sc = n->op == 1 ? 0 : 1;
      if (n->op == 1)
        vx_mem(0x66, 0x6E, x, base, TREG_RAX, sc, (int32_t)n->imm); /* movd */
      else
        vx_mem(0xF3, 0x7E, x, base, TREG_RAX, sc, (int32_t)n->imm); /* movq */
      if (n->b == 1)
      {
        if (n->op == 1)
          vx_rr(0x66, 0x60, x, x);   /* punpcklbw */
        vx_rr(0x66, 0x61, x, x);     /* punpcklwd */
        vx_rri(0x66, 0x72, 4, x, n->op == 1 ? 24 : 16); /* psrad */
      }
      else
      {
        vx_rr(0x66, 0xEF, VX_T0, VX_T0);
        if (n->op == 1)
          vx_rr(0x66, 0x60, x, VX_T0);
        vx_rr(0x66, 0x61, x, VX_T0);
      }
      break;
    }
    vx_load(x, n->type, L->arg_reg[n->arg], TREG_RAX, vx_size_log2(n->type), (int32_t)n->imm);
    break;
  case VN_STORE:
  {
    const int v = L->n[n->a].reg;
    if (n->op && n->type == VL_I32)
    {
      /* int lanes truncated to 4 chars / shorts: the low bits made to fit
       * the saturating packs exactly, then movd / movq */
      const int base = L->arg_reg[n->arg], sc = n->op == 1 ? 0 : 1;
      vx_movaps(VX_T0, v);
      if (n->op == 1)
      {
        vx_const(VX_T1, VL_I32, 0xFF);
        vx_rr(0x66, 0xDB, VX_T0, VX_T1);       /* pand: 0..255 */
        vx_rr(0x66, 0x6B, VX_T0, VX_T0);       /* packssdw */
        vx_rr(0x66, 0x67, VX_T0, VX_T0);       /* packuswb */
        vx_mem(0x66, 0x7E, VX_T0, base, TREG_RAX, sc, (int32_t)n->imm); /* movd */
      }
      else
      {
        vx_rri(0x66, 0x72, 6, VX_T0, 16);      /* pslld */
        vx_rri(0x66, 0x72, 4, VX_T0, 16);      /* psrad: -32768..32767 */
        vx_rr(0x66, 0x6B, VX_T0, VX_T0);       /* packssdw */
        vx_mem(0x66, 0xD6, VX_T0, base, TREG_RAX, sc, (int32_t)n->imm); /* movq */
      }
      break;
    }
    if (n->type != VL_F32 && n->type != VL_F64)
      vx_mem(0xF3, 0x7F, v, L->arg_reg[n->arg], TREG_RAX, vx_size_log2(n->type), (int32_t)n->imm);
    else
      vx_mem(n->type == VL_F64 ? 0x66 : 0, 0x11, v, L->arg_reg[n->arg], TREG_RAX, vx_size_log2(n->type),
             (int32_t)n->imm);
    break;
  }
  case VN_BIN:
  {
    const int a = L->n[n->a].reg;
    if (n->b < 0)
    {
      /* a shift by a constant: pslld /6, psrld /2, psrad /4 (psllw: 71) */
      const int ext = n->op == TCCIR_OP_SHL ? 6 : n->op == TCCIR_OP_SHR ? 2 : 4;
      vx_movaps(x, a);
      vx_rri(0x66, n->type == VL_I16 || n->type == VL_I8 ? 0x71 : 0x72, ext, x, (int)n->imm);
      if (n->type == VL_I8)
      {
        /* bytes: psllw, then each byte without what its neighbour shifted in */
        vx_const(VX_T0, VL_I8, (0xFF << n->imm) & 0xFF);
        vx_rr(0x66, 0xDB, x, VX_T0);
      }
      break;
    }
    vx_bin(n->op, n->type, x, a, L->n[n->b].reg, L->n[n->a].uni, L->n[n->b].uni);
    break;
  }
  case VN_NEG:
  {
    const int a = L->n[n->a].reg;
    if (n->type != VL_F32 && n->type != VL_F64)
    {
      vx_rr(0x66, 0xEF, VX_T0, VX_T0);                                               /* pxor */
      vx_rr(0x66, n->type == VL_I8 ? 0xF8 : n->type == VL_I16 ? 0xF9 : 0xFA, VX_T0, a); /* psub */
      vx_movaps(x, VX_T0);
    }
    else
    {
      vx_const(VX_T0, n->type, n->type == VL_F64 ? (int64_t)1 << 63 : 0x80000000);
      vx_movaps(x, a);
      vx_rr(n->type == VL_F64 ? 0x66 : 0, 0x57, x, VX_T0); /* xorps / xorpd */
    }
    break;
  }
  case VN_CVT:
    /* cvtdq2ps / cvttps2dq */
    vx_rr(n->type == VL_F32 ? 0 : 0xF3, 0x5B, x, L->n[n->a].reg);
    break;
  case VN_CMP:
  {
    /* pcmpgtd / pcmpeqd; unsigned: both biased by 0x80000000 first; FP:
     * cmpps / cmppd */
    const int a = L->n[n->a].reg, b = L->n[n->b].reg;
    vx_movaps(VX_T0, a);
    if (n->imm & 8)
    {
      vx_rri(n->type == VL_F64 ? 0x66 : 0, 0xC2, VX_T0, b, (int)(n->imm >> 4) & 7);
      vx_movaps(x, VX_T0);
      break;
    }
    if (n->imm & 2)
    {
      vx_const(VX_T1, VL_I32, (int64_t)0x80000000u);
      vx_rr(0x66, 0xEF, VX_T0, VX_T1);
      vx_movaps(VX_T2, b);
      vx_rr(0x66, 0xEF, VX_T2, VX_T1);
      vx_rr(0x66, 0x66, VX_T0, VX_T2);
    }
    else
      vx_rr(0x66, n->imm & 4 ? 0x76 : 0x66, VX_T0, b);
    if (n->imm & 1)
    {
      vx_rr(0x66, 0x76, VX_T1, VX_T1); /* all ones */
      vx_rr(0x66, 0xEF, VX_T0, VX_T1);
    }
    vx_movaps(x, VX_T0);
    break;
  }
  case VN_ANDN:
    vx_movaps(VX_T0, L->n[n->a].reg);
    vx_rr(0x66, 0xDF, VX_T0, L->n[n->b].reg); /* pandn */
    vx_movaps(x, VX_T0);
    break;
  case VN_SEL:
  {
    /* (m & a) | (~m & b) */
    const int m = L->n[n->m].reg;
    vx_movaps(VX_T0, m);
    vx_rr(0x66, 0xDB, VX_T0, L->n[n->a].reg); /* pand */
    vx_movaps(VX_T1, m);
    vx_rr(0x66, 0xDF, VX_T1, L->n[n->b].reg); /* pandn */
    vx_rr(0x66, 0xEB, VX_T0, VX_T1);          /* por */
    vx_movaps(x, VX_T0);
    break;
  }
  default:
    tcc_error("internal: x86_64 vector node %d", n->kind);
  }
}

/* one lane group of the loop: the body, the reduction, the iotas' and the
 * index's step */
static void vx_group(const TCCVLoop *L)
{
  for (int k = 0; k < L->nnodes; k++)
    if (!L->n[k].uni && L->n[k].kind != VN_IOTA)
      vx_node(L, &L->n[k]);
  if (L->red >= 0)
    vx_bin(L->red_op, VL_I32, L->red_reg, L->red_reg, L->n[L->red].reg, 0, L->n[L->red].uni);
  for (int k = 0; k < L->nnodes; k++)
    if (L->n[k].kind == VN_IOTA)
      vx_rr(0x66, L->n[k].type == VL_I8 ? 0xFC : L->n[k].type == VL_I16 ? 0xFD : 0xFE, L->n[k].reg,
            L->n[L->iota_step].reg);
  emit_alu_imm(0, TREG_RAX, L->lanes, 1); /* add */
}

/* the loop of descriptor L, the arguments in their ABI registers.  rax ends
 * as the new i, with the reduction (if any) in the low word and i above. */
static void x86_emit_vloop(const TCCVLoop *L)
{
  const int lanes = L->lanes;
  if (L->trip == VL_TRIP_LT)
  {
    /* rax = i, r11 = bound */
    rex(1, TREG_RAX, 0, TREG_RDI, 0), ob(0x63), modrm_rr(TREG_RAX, TREG_RDI); /* movsxd */
    rex(1, SCR0, 0, TREG_RSI, 0), ob(0x63), modrm_rr(SCR0, TREG_RSI);
  }
  else
  {
    /* from index 0: r11 = the count (COUNT: zero-extended unless 64-bit;
     * PTR: (end - p) >> shift, negative when end < p), at most 0x7ffffff0 so
     * the elements done fit the packed result's high word */
    if (L->trip == VL_TRIP_COUNT && L->trip_signed && !L->trip_w64)
    {
      rex(1, SCR0, 0, TREG_RDI, 0), ob(0x63), modrm_rr(SCR0, TREG_RDI); /* movsxd */
    }
    else if (L->trip == VL_TRIP_COUNT)
      emit_mov_rr(SCR0, TREG_RDI, L->trip_w64);
    else
    {
      emit_mov_rr(SCR0, TREG_RSI, 1);
      emit_alu_rr(0x29, SCR0, TREG_RDI, 1); /* sub */
      if (L->trip_shift)
        emit_shift_imm(7, SCR0, L->trip_shift, 1); /* sar */
    }
    emit_mov_ri(SCR1, 0x7ffffff0, 1);
    emit_alu_rr(0x39, SCR0, SCR1, 1); /* cmp r11, r10 */
    ob(0x0F), ob(L->trip == VL_TRIP_COUNT && !L->trip_signed ? 0x86 : 0x8E); /* jbe / jle: within */
    o32(3);
    emit_mov_rr(SCR0, SCR1, 1); /* (3 bytes: mov r11, r10) */
    emit_alu_rr(0x31, TREG_RAX, TREG_RAX, 0); /* xor eax, eax */
  }
  /* r10 = whole vectors' elements; r11 = their end */
  emit_mov_rr(SCR1, SCR0, 1);
  emit_alu_rr(0x29, SCR1, TREG_RAX, 1); /* sub */
  emit_alu_imm(7, SCR1, lanes, 1);      /* cmp */
  int skips[1 + 2 * TCC_VL_MAX_CHECKS], nskip = 0;
  skips[nskip++] = vx_jump(0xC); /* jl */
  emit_alu_imm(4, SCR1, -lanes, 1); /* and */
  vx_lea(SCR0, TREG_RAX, SCR1, 0, 0);
  /* the stores' ranges against the other accesses' */
  for (int k = 0; k < L->nchecks; k++)
  {
    const TCCVCheck *c = &L->checks[k];
    const int sb = L->arg_reg[c->sarg], ab = L->arg_reg[c->aarg];
    const int ss = c->ssize == 8 ? 3 : c->ssize == 4 ? 2 : c->ssize == 2,
              as = c->asize == 8 ? 3 : c->asize == 4 ? 2 : c->asize == 2;
    vx_lea(TREG_RDI, sb, TREG_RAX, ss, c->soff); /* store's low */
    if (c->astride)
      vx_lea(TREG_RSI, ab, SCR0, as, c->aoff); /* access's high */
    else
      vx_lea(TREG_RSI, ab, -1, 0, c->aoff + c->asize);
    emit_alu_rr(0x39, TREG_RDI, TREG_RSI, 1); /* cmp rdi, rsi */
    const int ok = vx_jump(0x3);                /* jae: apart */
    if (c->astride)
      vx_lea(TREG_RDI, ab, TREG_RAX, as, c->aoff);
    else
      vx_lea(TREG_RDI, ab, -1, 0, c->aoff);
    vx_lea(TREG_RSI, sb, SCR0, ss, c->soff);
    emit_alu_rr(0x39, TREG_RDI, TREG_RSI, 1);
    skips[nskip++] = vx_jump(0x2); /* jb: they meet */
    vx_patch(ok, ind);
  }
  /* the values that do not change, the reduction's identity */
  for (int k = 0; k < L->nnodes; k++)
    if (L->n[k].uni || L->n[k].kind == VN_IOTA)
      vx_node(L, &L->n[k]);
  if (L->red >= 0)
  {
    const int r = L->red_reg;
    if (L->red_op == TCCIR_OP_AND)
      vx_rr(0x66, 0x76, r, r); /* pcmpeqd: all ones */
    else if (L->red_op == TCCIR_OP_MUL)
      vx_const(r, VL_I32, 1);
    else
      vx_rr(0x66, 0xEF, r, r);
  }
  /* A small body runs twice per turn (the same registers: the core renames
   * them, so the two groups still overlap), with one more group when an odd
   * number of them is left: half the index updates, compares and branches.
   * rdi = end - lanes (free after the checks). */
  int body = 0;
  for (int k = 0; k < L->nnodes; k++)
    body += !L->n[k].uni && L->n[k].kind != VN_IOTA;
  if (body <= 12)
  {
    vx_lea(TREG_RDI, SCR0, -1, 0, -lanes);
    const int to_check = vx_jump(-1);
    const int top = ind;
    vx_group(L);
    vx_group(L);
    vx_patch(to_check, ind);
    emit_alu_rr(0x39, TREG_RAX, TREG_RDI, 1); /* cmp rax, rdi */
    ob(0x0F), ob(0x8C);                       /* jl top: two groups left */
    o32((uint32_t)(top - (ind + 4)));
    emit_alu_rr(0x39, TREG_RAX, SCR0, 1); /* cmp rax, r11 */
    const int no_tail = vx_jump(0xD);     /* jge */
    vx_group(L);
    vx_patch(no_tail, ind);
  }
  else
  {
    const int top = ind;
    vx_group(L);
    emit_alu_rr(0x39, TREG_RAX, SCR0, 1); /* cmp rax, r11 */
    ob(0x0F), ob(0x8C);                   /* jl top */
    o32((uint32_t)(top - (ind + 4)));
  }
  if (L->red < 0)
  {
    for (int k = 0; k < nskip; k++)
      vx_patch(skips[k], ind);
    return;
  }
  /* the lanes' reduction into ecx */
  {
    /* (the loop's values are dead: any other register is free, and the
     * multiply needs all three temporaries) */
    const int r = L->red_reg, t = r ? 0 : 1;
    vx_rri(0x66, 0x70, t, r, 0x4E);
    vx_bin(L->red_op, VL_I32, r, r, t, 0, 0);
    vx_rri(0x66, 0x70, t, r, 0xB1);
    vx_bin(L->red_op, VL_I32, r, r, t, 0, 0);
    ob(0x66), rex(0, r, 0, TREG_RCX, 0), ob(0x0F), ob(0x7E), modrm_rr(r, TREG_RCX); /* movd ecx, r */
  }
  const int done = vx_jump(-1);
  for (int k = 0; k < nskip; k++)
    vx_patch(skips[k], ind);
  emit_mov_ri(TREG_RCX, L->red_op == TCCIR_OP_AND ? -1 : L->red_op == TCCIR_OP_MUL ? 1 : 0, 0);
  vx_patch(done, ind);
  emit_shift_imm(4, TREG_RAX, 32, 1); /* shl rax, 32 */
  emit_alu_rr(0x09, TREG_RAX, TREG_RCX, 1); /* or */
}

ST_FUNC void tcc_gen_machine_func_call_mop(MachineOperand func_mop, IROperand call_id_op, MachineOperand dest,
                                           int drop_value, TCCIRState *ir, int call_idx)
{
  const int call_id = TCCIR_DECODE_CALL_ID((uint32_t)call_id_op.u.imm32);
  const int argc = irop_is_none(call_id_op) ? 0 : TCCIR_DECODE_CALL_ARGC((uint32_t)call_id_op.u.imm32);
  IROperand args_inline[16], *args = argc <= 16 ? args_inline : tcc_malloc(sizeof(IROperand) * argc);
  TCCAbiArgLoc locs_inline[16], *locs = argc <= 16 ? locs_inline : tcc_malloc(sizeof(TCCAbiArgLoc) * argc);
  TCCAbiCallLayout layout;
  int nxmm = 0;
  /* A long double result comes back in st(0) (a _Complex one in st(0) and
   * st(1)), which must be stored or popped even when the value is dropped:
   * known from the destination, or from a direct callee's type. */
  int call_returns_x87 = 0;
  if (dest.kind != MACH_OP_NONE && dest.is_ldouble)
    call_returns_x87 = dest.is_complex ? 2 : 1;
  else if (func_mop.kind == MACH_OP_SYMBOL && func_mop.u.sym.sym &&
           (func_mop.u.sym.sym->type.t & VT_BTYPE) == VT_FUNC && func_mop.u.sym.sym->type.ref &&
           TYPE_IS_X87_LDOUBLE(func_mop.u.sym.sym->type.ref->type.t))
    /* (a _Complex long double comes back through its result buffer:
     * __tcc_vfp_ret_st with X86_RET_X87 stores both) */
    call_returns_x87 = (func_mop.u.sym.sym->type.ref->type.t & VT_COMPLEX) ? 0 : 1;

  if (argc && call_args(ir, call_idx, call_id, argc, args) != argc)
    tcc_error("internal: x86_64 call %d: missing arguments", call_id);

  /* A two-register struct result (gfunc_sret_vfp_words, x86_64.c) moved
   * between rax/rdx/xmm0/xmm1 and the buffer whose address is argument 0:
   * __tcc_vfp_ret_ld at the callee's exit, __tcc_vfp_ret_st right after the
   * caller's call.  The arguments were pushed: argument 0 at [rsp+8]. */
  if (func_mop.kind == MACH_OP_SYMBOL && func_mop.u.sym.sym && argc == 2 &&
      (func_mop.u.sym.sym->v == tok_alloc_const("__tcc_vfp_ret_ld") ||
       func_mop.u.sym.sym->v == tok_alloc_const("__tcc_vfp_ret_st")))
  {
    const int load = func_mop.u.sym.sym->v == tok_alloc_const("__tcc_vfp_ret_ld");
    const int w = irop_is_immediate(args[1]) ? (int)irop_get_imm32(args[1]) : 0;
    if (!(w & X86_RET2_FLAG))
      tcc_error("internal: x86_64 two-register result without its layout");
    const int size = X86_RET2_SIZE(w), sse = X86_RET2_SSE(w);
    int ngp = 0, nx = 0;
    {
      const MachineOperand buf = machine_op_from_ir(ir, &args[0]);
      load_value(SCR1, &buf);
    }
    if (w & X86_RET_X87)
    {
      if (load)
      {
        x87_mem(0xDB, 5, SCR1, 16); /* fldt imag: st(1) */
        x87_mem(0xDB, 5, SCR1, 0);  /* fldt real: st(0) */
      }
      else
      {
        x87_mem(0xDB, 7, SCR1, 0);  /* fstpt real */
        x87_mem(0xDB, 7, SCR1, 16); /* fstpt imag */
      }
    }
    for (int e = 0; e < 2 && !(w & X86_RET_X87); e++)
    {
      const int n = e ? size - 8 : 8;
      if ((sse >> e) & 1)
      {
        const int x = nx++;
        if (load)
          load_xmm_mem(x, SCR1, 8 * e, n);
        else
          store_xmm_mem(x, SCR1, 8 * e, n);
      }
      else
      {
        const int r = ngp++ ? TREG_RDX : TREG_RAX;
        if (load)
          load_partial(r, SCR1, 8 * e, n);
        else
          store_partial(r, SCR1, 8 * e, n);
      }
    }
    if (args != args_inline)
      tcc_free(args);
    if (locs != locs_inline)
      tcc_free(locs);
    return;
  }

  /* va_start(ap) (frontend/gen/expr/primary.c): fill *ap in place.  The
   * pointer was pushed by the FUNCPARAMVAL. */
  if (func_mop.kind == MACH_OP_SYMBOL && func_mop.u.sym.sym && func_mop.u.sym.sym->v == TOK___tcc_va_start)
  {
    if (argc != 1)
      tcc_error("internal: __tcc_va_start takes one argument");
    {
      const MachineOperand ap = machine_op_from_ir(ir, &args[0]);
      load_value(SCR1, &ap);
    }
    emit_mov_ri(SCR0, ir->named_arg_reg_bytes, 0); /* gp_offset */
    emit_store_mem(SCR0, SCR1, 0, 4);
    emit_mov_ri(SCR0, 48 + 16 * ir->named_arg_fp_regs, 0); /* fp_offset */
    emit_store_mem(SCR0, SCR1, 4, 4);
    emit_lea_mem(SCR0, TREG_RBP, 16 + ir->named_arg_stack_bytes); /* overflow_arg_area */
    emit_store_mem(SCR0, SCR1, 8, 8);
    emit_lea_mem(SCR0, TREG_RBP, rsa_base()); /* reg_save_area */
    emit_store_mem(SCR0, SCR1, 16, 8);
    if (args != args_inline)
      tcc_free(args);
    if (locs != locs_inline)
      tcc_free(locs);
    return;
  }
  /* memcpy(d, s, n) with n a constant from 16 to 512: unrolled movdqu
   * through xmm12-15 and an overlapping last 16 bytes, as gcc inlines it.
   * The call clobbers every caller-saved register, so nothing lives in the
   * scratch ones here; memcpy's operands do not overlap, so the order of
   * the stores does not matter.  Only the C library's memcpy: a function of
   * this unit with the name is its own body. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && func_mop.kind == MACH_OP_SYMBOL && !func_mop.needs_deref &&
      func_mop.u.sym.sym && argc == 3 && func_mop.u.sym.sym->v == tok_alloc_const("memcpy") &&
      ir_opt_sym_is_library_helper(func_mop.u.sym.sym) && /* not a memcpy of this unit */
      irop_is_immediate(args[2]) && !irop_is_immediate(args[0]) && irop_get_imm32(args[2]) >= 16 &&
      irop_get_imm32(args[2]) <= 512 && !arg_pushed(args[0]) && !arg_pushed(args[1]))
  {
    const int n = (int)irop_get_imm32(args[2]);
    const MachineOperand md = machine_op_from_ir(ir, &args[0]), ms = machine_op_from_ir(ir, &args[1]);
    load_value(SCR0, &md);
    load_value(SCR1, &ms);
    for (int k = 0; k + 16 <= n; k += 64)
    {
      int c = 0;
      for (; c < 4 && k + 16 * c + 16 <= n; c++)
        emit_movdqu(XS0 - c, SCR1, k + 16 * c, 0);
      for (int m = 0; m < c; m++)
        emit_movdqu(XS0 - m, SCR0, k + 16 * m, 1);
    }
    if (n & 15)
    {
      emit_movdqu(XS0, SCR1, n - 16, 0);
      emit_movdqu(XS0, SCR0, n - 16, 1);
    }
    if (!drop_value && dest.kind != MACH_OP_NONE)
      store_value(&dest, SCR0); /* memcpy returns d */
    if (args != args_inline)
      tcc_free(args);
    if (locs != locs_inline)
      tcc_free(locs);
    return;
  }
  memset(&layout, 0, sizeof(layout));
  for (int a = 0; a < argc; a++)
  {
    const TCCAbiArgDesc d = arg_desc(args[a]);
    locs[a] = tcc_abi_classify_argument(&layout, a, &d);
    nxmm += locs[a].kind == TCC_ABI_LOC_VFP_REG;
  }
  nxmm = layout.vfp_used; /* scalars and SSE eightbytes alike */

  /* The scalars' operands at the call, and how each GPR argument gets there:
   * a register (no load) joins one parallel copy; a load through a register
   * is done first, into a temporary below the stack arguments, while every
   * register still holds its value; anything else reads no allocatable
   * register and loads straight into its argument register at the end. */
  MachineOperand mops_inline[16], *mops = argc <= 16 ? mops_inline : tcc_malloc(sizeof(MachineOperand) * argc);
  signed char tmp_inline[16], *tmp = argc <= 16 ? tmp_inline : tcc_malloc(argc);
  int npushed = 0, ntmp = 0;
  for (int a = 0; a < argc; a++)
  {
    tmp[a] = -1;
    if (arg_pushed(args[a]))
    {
      npushed++;
      continue;
    }
    mops[a] = machine_op_from_ir(ir, &args[a]);
    if (locs[a].kind == TCC_ABI_LOC_REG && mops[a].kind == MACH_OP_REG && mops[a].needs_deref)
      tmp[a] = (signed char)ntmp++;
  }
  /* An indirect callee goes to r11 last; one held in a register (possibly
   * an argument register, or rax) is kept in a temporary first. */
  const int direct = func_mop.kind == MACH_OP_SYMBOL && !func_mop.needs_deref;
  const int callee_tmp = !direct && func_mop.kind == MACH_OP_REG ? ntmp++ : -1;

  /* Aggregate argument a was pushed at [rsp + push_slot(a)] before this
   * adjustment; below it go the stack arguments and the temporaries,
   * 16-aligned with the pushes counted. */
  const int area = layout.stack_size;
  /* A stack argument aligned past 16 (`struct __attribute__((aligned(32)))`)
   * needs its slot aligned in memory, and rsp is only known 16-aligned: the
   * area is realigned at run time.  The pushed values are copied above it,
   * at a fixed distance from the new rsp, so they are addressed as before,
   * and the old rsp is kept after them for the return. */
  uint32_t over_align = 0;
  for (int a = 0; a < argc; a++)
    if (locs[a].kind == TCC_ABI_LOC_STACK)
    {
      const uint32_t align = arg_desc(args[a]).alignment;
      if (align > 16 && align > over_align)
        over_align = align;
    }
  int below, tmp_base;
  if (over_align)
  {
    below = area;
    tmp_base = below + 8 * npushed + 8;
    emit_mov_rr(SCR0, TREG_RSP, 1);
    emit_rsp_adjust(-(tmp_base + 8 * ntmp + (int)(over_align - 1)));
    emit_alu_imm(4, TREG_RSP, -(int32_t)over_align, 1); /* and rsp, -over_align */
    for (int k = 0; k < npushed; k++)
    {
      emit_load_mem(SCR1, SCR0, 8 * k, 8, 0, 1);
      emit_store_mem(SCR1, TREG_RSP, below + 8 * k, 8);
    }
    emit_store_mem(SCR0, TREG_RSP, below + 8 * npushed, 8);
  }
  else
  {
    tmp_base = area;
    const int pad = (16 - ((x86_push_depth + area + 8 * ntmp) & 15)) & 15;
    below = area + 8 * ntmp + pad;
    emit_rsp_adjust(-below);
  }
  for (int a = 0; a < argc; a++)
  {
    if (locs[a].kind != TCC_ABI_LOC_STACK)
      continue;
    const TCCAbiArgDesc d = arg_desc(args[a]);
    if (d.kind == TCC_ABI_ARG_STRUCT_BYVAL)
    {
      struct_arg_address(ir, args[a], below + push_slot(args, argc, a));
      copy_from_r10(locs[a].stack_off, (int)d.size);
    }
    else
    {
      load_value(SCR0, &mops[a]);
      emit_store_mem(SCR0, TREG_RSP, locs[a].stack_off, 8);
    }
  }
  /* xmm arguments: those held in xmm registers by one parallel copy (they
   * may sit in other argument registers), then the rest */
  {
    X86ParamMove xm[8];
    int nxm = 0;
    for (int a = 0; a < argc; a++)
      if (locs[a].kind == TCC_ABI_LOC_VFP_REG && mops[a].kind == MACH_OP_VFP_REG && !mops[a].needs_deref &&
          mops[a].u.reg.r0 != locs[a].reg_base && nxm < 8)
      {
        xm[nxm].dst = locs[a].reg_base;
        xm[nxm].src = mops[a].u.reg.r0;
        nxm++;
      }
    x86_parallel_moves(xm, nxm, 1);
  }
  for (int a = 0; a < argc; a++)
    if (locs[a].kind == TCC_ABI_LOC_VFP_REG)
    {
      if (mops[a].kind == MACH_OP_VFP_REG && !mops[a].needs_deref)
        continue;
      load_xmm(locs[a].reg_base, &mops[a]);
    }
    else if (tmp[a] >= 0)
    {
      load_value(SCR0, &mops[a]);
      emit_store_mem(SCR0, TREG_RSP, tmp_base + 8 * tmp[a], 8);
    }

  if (callee_tmp >= 0)
  {
    load_value(SCR0, &func_mop);
    emit_store_mem(SCR0, TREG_RSP, tmp_base + 8 * callee_tmp, 8);
  }

  X86ParamMove moves[6];
  int nmoves = 0;
  for (int a = 0; a < argc; a++)
    if (locs[a].kind == TCC_ABI_LOC_REG && !arg_pushed(args[a]) && tmp[a] < 0 && mops[a].kind == MACH_OP_REG &&
        x86_reg_ok(mops[a].u.reg.r0) && mops[a].u.reg.r0 != locs[a].reg_base && nmoves < 6)
    {
      moves[nmoves].dst = locs[a].reg_base;
      moves[nmoves].src = mops[a].u.reg.r0;
      nmoves++;
    }
  x86_parallel_moves(moves, nmoves, 0);

  for (int a = 0; a < argc; a++)
  {
    if (locs[a].kind != TCC_ABI_LOC_REG)
      continue;
    const int r = locs[a].reg_base;
    if (locs[a].reg_count && arg_desc(args[a]).kind == TCC_ABI_ARG_STRUCT_BYVAL)
    {
      /* A small struct: each eightbyte into its GPR or xmm (x86_64.c) */
      const int size = (int)arg_desc(args[a]).size;
      struct_arg_address(ir, args[a], below + push_slot(args, argc, a));
      for (int e = 0; e < locs[a].reg_count; e++)
      {
        const int eb = X86_LOC_EB(locs[a], e);
        const int n = size - 8 * e < 8 ? size - 8 * e : 8;
        if (eb & X86_LOC_EB_SSE)
          load_xmm_mem(eb & X86_LOC_EB_REG, SCR1, 8 * e, n);
        else
          load_partial(eb & X86_LOC_EB_REG, SCR1, 8 * e, n);
      }
    }
    else if (tmp[a] >= 0)
      emit_load_mem(r, TREG_RSP, tmp_base + 8 * tmp[a], 8, 0, 1);
    else if (mops[a].kind == MACH_OP_REG && x86_reg_ok(mops[a].u.reg.r0))
    {
      /* moved: a char/short is extended in place as the register home is
       * read (SysV: to 32 bits at least); an int's upper half is the
       * callee's business */
      MachineOperand m = mops[a];
      m.u.reg.r0 = r;
      if (mop_size(&m) < 4 && !is_fp(&m))
        load_value(r, &m);
    }
    else
      load_value(r, &mops[a]);
  }
  if (mops != mops_inline)
    tcc_free(mops);
  if (tmp != tmp_inline)
    tcc_free(tmp);

  if (callee_tmp >= 0)
    emit_load_mem(SCR0, TREG_RSP, tmp_base + 8 * callee_tmp, 8, 0, 1);
  else if (!direct)
    load_value(SCR0, &func_mop);
  /* The static chain for a nested callee (SET_CHAIN), last: nothing after
   * this touches r10.  With none pending, a function with a chain passes its
   * own -- on ARM R10 holds it throughout the body, so the frontend emits no
   * SET_CHAIN for a sibling sharing it. */
  if (x86_pending_chain >= 0)
    emit_chain_level(TREG_R10, x86_pending_chain);
  else if (ir->has_static_chain)
    emit_chain_level(TREG_R10, 1);
  x86_pending_chain = -1;
  /* %al: vector registers used -- read only by a variadic callee; a direct
   * call to a prototyped one without `...` skips it */
  {
    Sym *fs = direct ? func_mop.u.sym.sym : NULL;
    const int prototyped = fs && (fs->type.t & VT_BTYPE) == VT_FUNC && fs->type.ref &&
                           fs->type.ref->f.func_type != FUNC_ELLIPSIS && fs->type.ref->f.func_type != FUNC_OLD;
    if (!prototyped)
      emit_mov_ri(TREG_RAX, nxmm, 0);
  }
  if (direct && func_mop.u.sym.sym->v == tok_alloc_const("__tcc_vloop"))
  {
    const TCCVLoop *vl = tcc_vloop_get(func_mop.u.sym.addend);
    if (!vl)
      tcc_error("internal: x86_64 __tcc_vloop without its loop");
    x86_emit_vloop(vl);
  }
  else if (direct)
  {
    ob(0xE8);
    o_pcrel(func_mop.u.sym.sym, func_mop.u.sym.addend, R_X86_64_PLT32);
  }
  else
  {
    rex(0, 0, 0, SCR0, 0); /* call *%r11 */
    ob(0xFF);
    modrm_rr(2, SCR0);
  }
  if (over_align)
  {
    emit_load_mem(TREG_RSP, TREG_RSP, below + 8 * npushed, 8, 0, 1); /* the rsp of the pushes */
    emit_rsp_adjust(8 * npushed);
  }
  else
    emit_rsp_adjust(below + 8 * npushed);
  x86_push_depth -= 8 * npushed;

  if (call_returns_x87)
  {
    /* st(0) (and st(1) for a _Complex long double): stored, or popped */
    if (!drop_value && dest.kind != MACH_OP_NONE)
    {
      x87_pop_to(&dest);
      if (dest.is_complex)
      {
        load_address(SCR1, &dest);
        x87_mem(0xDB, 7, SCR1, 16); /* fstpt imag */
      }
    }
    else
    {
      x87_drop();
      if (call_returns_x87 > 1)
        x87_drop();
    }
  }
  else if (!drop_value && dest.kind != MACH_OP_NONE)
  {
    if (is_fp(&dest))
      store_xmm(&dest, 0);
    else if (dest.kind == MACH_OP_REG && !dest.needs_deref && x86_reg_ok(dest.u.reg.r0))
    {
      if (dest.u.reg.r0 != TREG_RAX)
        emit_mov_rr(dest.u.reg.r0, TREG_RAX, 1);
    }
    else
      store_value(&dest, TREG_RAX);
  }
  if (args != args_inline)
    tcc_free(args);
  if (locs != locs_inline)
    tcc_free(locs);
}

/* The frame pre-pass's view of a call: no outgoing area -- the call emitter
 * above manages rsp itself. */
ST_FUNC void tcc_gen_machine_call_layout_abi_flags(TCCAbiCallLayout *layout, struct Sym *sym)
{
  layout->hard_float = 1;
  layout->is_variadic = sym && sym->type.ref && sym->type.ref->f.func_type == FUNC_ELLIPSIS;
}

ST_FUNC int tcc_gen_machine_call_layout_from_ir(TCCIRState *ir, int call_idx, int call_id, int argc_hint,
                                                TCCAbiCallLayout *layout)
{
  (void)ir;
  (void)call_idx;
  (void)call_id;
  (void)argc_hint;
  layout->argc = 0;
  layout->stack_size = 0;
  return 0;
}

ST_FUNC int tcc_gen_machine_abi_assign_call_args(const TCCAbiArgDesc *args, int argc, TCCAbiCallLayout *out_layout)
{
  for (int i = 0; i < argc; i++)
    out_layout->locs[i] = tcc_abi_classify_argument(out_layout, i, &args[i]);
  out_layout->argc = argc;
  return 0;
}

/* BLOCK_COPY: a local initialised from its .rodata image (dest = STACKOFF,
 * src = SYMREF).  From TCCIR_BLOCK_COPY_MEMCPY_MIN_BYTES the allocator treats
 * the copy as a call (caller-saved registers free), so `rep movsb` may use
 * rdi/rsi/rcx; below it only the scratch registers r10/r11 are touched, 8/4/2/1
 * bytes at a time (a strcpy fold must not write past the NUL). */
ST_FUNC void tcc_gen_machine_block_copy_mop(TCCIRState *ir, IROperand dest, IROperand src, int size)
{
  IRPoolSymref *symref = irop_get_symref_ex(ir, src);
  if (size <= 0)
    tcc_ice("block_copy size must be positive, got %d", size);
  if (!symref || !symref->sym)
    tcc_ice("block_copy source is not a valid symbol reference");
  const int32_t off = (dest.is_param ? 16 : 0) + irop_get_stack_offset(dest);
  if (size >= TCCIR_BLOCK_COPY_MEMCPY_MIN_BYTES)
  {
    emit_lea_mem(TREG_RDI, TREG_RBP, off);
    emit_lea_rip(TREG_RSI, symref->sym, symref->addend);
    emit_mov_ri(TREG_RCX, size, 0);
    ob(0xf3);
    ob(0xa4); /* rep movsb */
    return;
  }
  emit_lea_rip(SCR1, symref->sym, symref->addend);
  for (int k = 0; k < size;)
  {
    const int c = size - k >= 8 ? 8 : size - k >= 4 ? 4 : size - k >= 2 ? 2 : 1;
    emit_load_mem(SCR0, SCR1, k, c, 0, 1);
    emit_store_mem(SCR0, TREG_RBP, off + k, c);
    k += c;
  }
}

/* ---- condition flags kept across a clobbering op -----------------------------
 *
 * The IR may put work between a compare and its reader (SELECT, SETIF,
 * JUMPIF): on ARM a plain ADD leaves the flags alone, on x86 almost every ALU
 * instruction rewrites them.  While codegen_flags_live says the flags are
 * pending, an op that clobbers them runs inside pushfq/popfq (the compares
 * themselves, CMP/TEST_ZERO/FCMP, are the producers and are left alone). */
/* Does a flag reader follow the current op before anything that ends the
 * flags' life -- a producer, a label, control flow? */
static int flags_read_ahead(TCCIRState *ir)
{
  const int n = ir->next_instruction_index;
  for (int j = ir->codegen_instruction_idx + 1, steps = 0; j < n && steps < 64; j++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[j];
    if (q->op == TCCIR_OP_NOP)
      continue;
    steps++;
    if (q->is_jump_target)
      return 0;
    switch (q->op)
    {
    case TCCIR_OP_JUMPIF:
    case TCCIR_OP_SETIF:
    case TCCIR_OP_SELECT:
      return 1;
    case TCCIR_OP_CMP:
    case TCCIR_OP_TEST_ZERO:
    case TCCIR_OP_FCMP:
    case TCCIR_OP_JUMP:
    case TCCIR_OP_IJUMP:
    case TCCIR_OP_SWITCH_TABLE:
    case TCCIR_OP_RETURNVALUE:
    case TCCIR_OP_RETURNVOID:
    case TCCIR_OP_FUNCCALLVAL:
    case TCCIR_OP_FUNCCALLVOID:
      return 0;
    default:
      break;
    }
  }
  return 1; /* scan limit: assume a reader */
}

static int flags_guard_begin(void)
{
  if (!tcc_state->ir || !tcc_state->ir->codegen_flags_live || !flags_read_ahead(tcc_state->ir))
    return 0;
  ob(0x9C); /* pushfq */
  return 1;
}

static void flags_guard_end(int g)
{
  if (g)
    ob(0x9D); /* popfq */
}

ST_FUNC void tcc_gen_machine_data_processing_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op, uint32_t barrel_shift)
{
  const int g = (op != TCCIR_OP_CMP && op != TCCIR_OP_TEST_ZERO) && flags_guard_begin();
  x86_data_processing_mop_impl(src1, src2, dest, op, barrel_shift);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_muldiv_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op)
{
  /* codegen routes TEST_ZERO here: a producer */
  const int g = op != TCCIR_OP_TEST_ZERO && flags_guard_begin();
  x86_muldiv_mop_impl(src1, src2, dest, op);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_umull_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest)
{
  const int g = (1) && flags_guard_begin();
  x86_umull_mop_impl(src1, src2, dest);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_smull_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest)
{
  const int g = (1) && flags_guard_begin();
  x86_smull_mop_impl(src1, src2, dest);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_mla_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest, MachineOperand accum)
{
  const int g = (1) && flags_guard_begin();
  x86_mla_mop_impl(src1, src2, dest, accum);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_ubfx_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest)
{
  const int g = (1) && flags_guard_begin();
  x86_ubfx_mop_impl(src1, src2, dest);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_sbfx_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest)
{
  const int g = (1) && flags_guard_begin();
  x86_sbfx_mop_impl(src1, src2, dest);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_bfi_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest, uint32_t params)
{
  const int g = (1) && flags_guard_begin();
  x86_bfi_mop_impl(src1, src2, dest, params);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_bool_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op)
{
  const int g = (1) && flags_guard_begin();
  x86_bool_mop_impl(src1, src2, dest, op);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_load_indexed_mop(MachineOperand dest, MachineOperand base, MachineOperand index, MachineOperand scale, TccIrOp op)
{
  const int g = (1) && flags_guard_begin();
  x86_load_indexed_mop_impl(dest, base, index, scale, op);
  flags_guard_end(g);
}

ST_FUNC void tcc_gen_machine_store_indexed_mop(MachineOperand base, MachineOperand index, MachineOperand scale, MachineOperand value, TccIrOp op)
{
  const int g = (1) && flags_guard_begin();
  x86_store_indexed_mop_impl(base, index, scale, value, op);
  flags_guard_end(g);
}

/* VLA_SP_SAVE / VLA_SP_RESTORE are movs.  VLA_ALLOC moves rsp, so the flags
 * cannot stay pushed across it: they are parked below the old top (the red
 * zone), and pushed back from there through r10, which holds the old top. */
ST_FUNC void tcc_gen_machine_vla_mop(MachineOperand dest, MachineOperand src1, MachineOperand src2, TccIrOp op)
{
  if (op != TCCIR_OP_VLA_ALLOC || !tcc_state->ir || !tcc_state->ir->codegen_flags_live ||
      !flags_read_ahead(tcc_state->ir))
  {
    x86_vla_mop_impl(dest, src1, src2, op);
    return;
  }
  ob(0x9C);                                     /* pushfq */
  ob(0x4C), ob(0x8D), ob(0x54), ob(0x24), ob(8); /* lea 8(%rsp), %r10 */
  emit_mov_rr(TREG_RSP, SCR1, 1);
  x86_vla_mop_impl(dest, src1, src2, op);       /* r11 and rsp only */
  ob(0x41), ob(0xFF), ob(0x72), ob(0xF8);       /* push -8(%r10) */
  ob(0x9D);                                     /* popfq */
}

ST_FUNC void tcc_gen_machine_fp_mop(MachineOperand src1, MachineOperand src2, MachineOperand dest, TccIrOp op, int is_complex)
{
  const int g = (op != TCCIR_OP_FCMP) && flags_guard_begin();
  x86_fp_mop_impl(src1, src2, dest, op, is_complex);
  flags_guard_end(g);
}

/* __builtin_return_address(0): every function has an rbp frame, so the
 * return address is the word above the saved rbp. */
ST_FUNC void tcc_gen_machine_return_address_mop(MachineOperand dest)
{
  emit_load_mem(SCR0, TREG_RBP, 8, 8, 0, 1);
  dest.is_64bit = 1;
  store_value(&dest, SCR0);
}
