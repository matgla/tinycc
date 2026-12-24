/*
 *  TCC IR - Constant and constant-string operand evaluation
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
#include "opt_utils.h"

int ir_opt_const_binop(TccIrOp op, int is_64, int64_t v1, int64_t v2, int64_t *out)
{
  const int width = is_64 ? 64 : 32;
  int64_t res;
  switch (op)
  {
  case TCCIR_OP_ADD: res = (int64_t)((uint64_t)v1 + (uint64_t)v2); break;
  case TCCIR_OP_SUB: res = (int64_t)((uint64_t)v1 - (uint64_t)v2); break;
  case TCCIR_OP_AND: res = v1 & v2; break;
  case TCCIR_OP_OR: res = v1 | v2; break;
  case TCCIR_OP_XOR: res = v1 ^ v2; break;
  case TCCIR_OP_MUL: res = (int64_t)((uint64_t)v1 * (uint64_t)v2); break;
  case TCCIR_OP_SHL:
  case TCCIR_OP_SHR:
  case TCCIR_OP_SAR:
    if (v2 < 0 || v2 >= width)
      return 0;
    if (op == TCCIR_OP_SHL)
      res = (int64_t)((uint64_t)v1 << v2);
    else if (op == TCCIR_OP_SHR)
      res = is_64 ? (int64_t)((uint64_t)v1 >> v2) : (int64_t)((uint32_t)v1 >> v2);
    else
      res = is_64 ? (v1 >> v2) : (int64_t)((int32_t)v1 >> v2);
    break;
  case TCCIR_OP_ROR:
  {
    uint32_t v = (uint32_t)v1, sh = (uint32_t)v2 & 31;
    res = (int64_t)(int32_t)(sh ? (v >> sh) | (v << (32 - sh)) : v); /* v << 32 is undefined */
    break;
  }
  case TCCIR_OP_UMULL: res = (int64_t)((uint64_t)(uint32_t)v1 * (uint64_t)(uint32_t)v2); break;
  case TCCIR_OP_SMULL: res = (int64_t)(int32_t)v1 * (int64_t)(int32_t)v2; break;
  case TCCIR_OP_UBFX:
  {
    int lsb = (int)v2 & 0x1F, w = ((int)v2 >> 5) & 0x1F;
    if (w <= 0 || w > 32)
      return 0;
    res = ((uint32_t)v1 >> lsb) & ((1u << w) - 1);
    break;
  }
  case TCCIR_OP_DIV:
  case TCCIR_OP_PDIV:
  case TCCIR_OP_IMOD:
    /* INT_MIN / -1 traps; width-specific since a 32-bit v1 arrives sign-extended. */
    if (v2 == 0 || (v2 == -1 && (is_64 ? v1 == INT64_MIN : (int32_t)v1 == INT32_MIN)))
      return 0;
    if (op == TCCIR_OP_IMOD)
      res = is_64 ? v1 % v2 : (int64_t)((int32_t)v1 % (int32_t)v2);
    else
      res = is_64 ? v1 / v2 : (int64_t)((int32_t)v1 / (int32_t)v2);
    break;
  case TCCIR_OP_UDIV:
  case TCCIR_OP_UMOD:
    if (v2 == 0)
      return 0;
    if (op == TCCIR_OP_UDIV)
      res = is_64 ? (int64_t)((uint64_t)v1 / (uint64_t)v2) : (int64_t)((uint32_t)v1 / (uint32_t)v2);
    else
      res = is_64 ? (int64_t)((uint64_t)v1 % (uint64_t)v2) : (int64_t)((uint32_t)v1 % (uint32_t)v2);
    break;
  default:
    return 0;
  }
  *out = res;
  return 1;
}

int is_power_of_2(int64_t n)
{
  if (n <= 0)
    return -1;
  if ((n & (n - 1)) != 0)
    return -1;
  int log = 0;
  while (n > 1)
  {
    n >>= 1;
    log++;
  }
  return log;
}

int ir_opt_eval_const_u64(TCCIRState *ir, IROperand op, int use_idx, uint64_t *out, int depth)
{
  int32_t vr;
  int def_idx;
  IRQuadCompact *q;

  if (!ir || !out || depth > 12)
    return 0;

  if (irop_is_immediate(op))
  {
    *out = (uint64_t)irop_get_imm64_ex(ir, op);
    return 1;
  }

  vr = irop_get_vreg(op);
  if (vr < 0)
    return 0;

  /* A volatile variable's initialiser is not the value a later read sees. */
  if (tcc_ir_operand_names_volatile_var(ir, op))
    return 0;

  /* anywhere: round a loop, an address taken further down has been used */
  if (ir_opt_vreg_address_taken_between(ir, vr, -1, ir->next_instruction_index))
    return 0;

  /* Multi-def vregs are unsound to trace: a back-edge def the linear scan never sees may be the one reaching use_idx. */
  if (!tcc_ir_vreg_has_single_def(ir, vr))
    return 0;

  def_idx = tcc_ir_find_defining_instruction(ir, vr, use_idx);
  if (def_idx < 0)
    return 0;

  q = &ir->compact_instructions[def_idx];
  if (tcc_ir_barrel_shift_at(ir, q))
    return 0;
  switch (q->op)
  {
  case TCCIR_OP_ASSIGN:
  case TCCIR_OP_LOAD:
    return ir_opt_eval_const_u64(ir, tcc_ir_op_get_src1(ir, q), def_idx, out, depth + 1);
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  case TCCIR_OP_MUL:
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  case TCCIR_OP_SHL:
  case TCCIR_OP_SHR:
  case TCCIR_OP_SAR:
  case TCCIR_OP_ROR:
  {
    uint64_t v1, v2;
    if (!ir_opt_eval_const_u64(ir, tcc_ir_op_get_src1(ir, q), def_idx, &v1, depth + 1))
      return 0;
    if (!ir_opt_eval_const_u64(ir, tcc_ir_op_get_src2(ir, q), def_idx, &v2, depth + 1))
      return 0;
    /* Shifts must be evaluated at the operand width: a 64-bit shift of a sign-extended 32-bit value gives a different result than the runtime op. */
    int shift_btype = tcc_ir_op_src1_btype(ir, q);
    int shift_is_64 = (shift_btype == IROP_BTYPE_INT64 || shift_btype == IROP_BTYPE_FLOAT64);
    switch (q->op)
    {
    case TCCIR_OP_ADD:
      *out = v1 + v2;
      break;
    case TCCIR_OP_SUB:
      *out = v1 - v2;
      break;
    case TCCIR_OP_MUL:
      *out = v1 * v2;
      break;
    case TCCIR_OP_AND:
      *out = v1 & v2;
      break;
    case TCCIR_OP_OR:
      *out = v1 | v2;
      break;
    case TCCIR_OP_XOR:
      *out = v1 ^ v2;
      break;
    case TCCIR_OP_SHL:
      *out = v1 << v2;
      break;
    case TCCIR_OP_SHR:
      if (shift_is_64)
        *out = v1 >> v2;
      else
        *out = (uint64_t)((uint32_t)v1 >> (v2 & 31));
      break;
    case TCCIR_OP_SAR:
      if (shift_is_64)
        *out = (uint64_t)((int64_t)v1 >> v2);
      else
        *out = (uint64_t)((int64_t)(int32_t)(uint32_t)v1 >> (v2 & 31));
      break;
    case TCCIR_OP_ROR:
    {
      uint32_t v = (uint32_t)v1;
      uint32_t n = (uint32_t)v2 & 31;
      *out = (v >> n) | (v << (32 - n));
      break;
    }
    default:
      return 0;
    }
    return 1;
  }
  case TCCIR_OP_ZEXT:
  {
    uint64_t v;
    if (!ir_opt_eval_const_u64(ir, tcc_ir_op_get_src1(ir, q), def_idx, &v, depth + 1))
      return 0;
    int sb = tcc_ir_op_src1_btype(ir, q);
    uint64_t mask;
    switch (sb)
    {
    case IROP_BTYPE_INT8:  mask = 0xFFULL; break;
    case IROP_BTYPE_INT16: mask = 0xFFFFULL; break;
    case IROP_BTYPE_INT32: mask = 0xFFFFFFFFULL; break;
    default:               mask = ~0ULL; break;
    }
    *out = v & mask;
    return 1;
  }
  case TCCIR_OP_REV64:
  {
    uint64_t v;
    if (!ir_opt_eval_const_u64(ir, tcc_ir_op_get_src1(ir, q), def_idx, &v, depth + 1))
      return 0;
    *out = __builtin_bswap64(v);
    return 1;
  }
  case TCCIR_OP_CLZ:
  case TCCIR_OP_RBIT:
  case TCCIR_OP_REV:
  case TCCIR_OP_REV16:
  {
    uint64_t v;
    if (!ir_opt_eval_const_u64(ir, tcc_ir_op_get_src1(ir, q), def_idx, &v, depth + 1))
      return 0;
    uint32_t x = (uint32_t)v;
    switch (q->op)
    {
    case TCCIR_OP_CLZ:
      /* The hardware defines clz(0) == 32, so this needs no zero guard. */
      *out = x ? (uint64_t)__builtin_clz(x) : 32ULL;
      break;
    case TCCIR_OP_RBIT:
    {
      uint32_t r = 0;
      for (int b = 0; b < 32; b++)
        r |= ((x >> b) & 1u) << (31 - b);
      *out = r;
      break;
    }
    case TCCIR_OP_REV:
      *out = (uint64_t)__builtin_bswap32(x);
      break;
    case TCCIR_OP_REV16:
      *out = (uint64_t)(((x & 0x00FF00FFu) << 8) | ((x >> 8) & 0x00FF00FFu));
      break;
    default:
      return 0;
    }
    return 1;
  }
  default:
    return 0;
  }
}

int ir_opt_eval_const_string(TCCIRState *ir, IROperand op, int use_idx, const char **out, int depth)
{
  const char *base;
  int32_t vr;
  int def_idx;
  IRQuadCompact *q;

  if (!ir || !out || depth > 16)
    return 0;

  /* An lval operand is the value loaded from the address, never the address of
   * a string: `GlobalSym(tab)+4***DEREF***` is a pointer out of a rodata table,
   * and the table slot's own bytes are not the string it points at. */
  if (op.is_lval)
    return 0;

  base = ir_opt_get_constant_string_from_symref(ir, op);
  if (base)
  {
    *out = base;
    return 1;
  }

  vr = irop_get_vreg(op);
  if (vr < 0)
    return 0;

  /* A volatile variable's initialiser is not the value a later read sees. */
  if (tcc_ir_operand_names_volatile_var(ir, op))
    return 0;

  /* anywhere: round a loop, an address taken further down has been used */
  if (ir_opt_vreg_address_taken_between(ir, vr, -1, ir->next_instruction_index))
    return 0;

  if (!tcc_ir_vreg_has_single_def(ir, vr))
    return 0;

  def_idx = tcc_ir_find_defining_instruction(ir, vr, use_idx);
  if (def_idx < 0)
    return 0;

  q = &ir->compact_instructions[def_idx];
  if (tcc_ir_barrel_shift_at(ir, q))
    return 0;
  switch (q->op)
  {
  case TCCIR_OP_ASSIGN:
    return ir_opt_eval_const_string(ir, tcc_ir_op_get_src1(ir, q), def_idx, out, depth + 1);
  case TCCIR_OP_ADD:
  {
    uint64_t addend;
    if (ir_opt_eval_const_string(ir, tcc_ir_op_get_src1(ir, q), def_idx, out, depth + 1) &&
        ir_opt_eval_const_u64(ir, tcc_ir_op_get_src2(ir, q), def_idx, &addend, depth + 1))
    {
      *out += addend;
      return 1;
    }
    if (ir_opt_eval_const_string(ir, tcc_ir_op_get_src2(ir, q), def_idx, out, depth + 1) &&
        ir_opt_eval_const_u64(ir, tcc_ir_op_get_src1(ir, q), def_idx, &addend, depth + 1))
    {
      *out += addend;
      return 1;
    }
    return 0;
  }
  default:
    return 0;
  }
}

const char *ir_opt_get_constant_string_from_symref(TCCIRState *ir, IROperand op)
{
  IRPoolSymref *symref;
  Sym *sym;
  ElfSym *esym;
  Section *sec;
  const char *str;
  const char *nul;
  addr_t offset;
  size_t remaining;

  if (!ir || irop_get_tag(op) != IROP_TAG_SYMREF || op.is_lval)
    return NULL; /* DEREF of the symbol: the bytes there are a pointer, not the string */

  symref = irop_get_symref_ex(ir, op);
  if (!symref || symref->addend < 0)
    return NULL;
  if (symref->flags & IRPOOL_SYMREF_LVAL)
    return NULL;

  sym = symref->sym;
  if (!sym || sym->a.tentative)
    return NULL; /* a tentative definition's bytes are not its value yet */

  esym = elfsym(sym);
  if (!esym)
    return NULL;
  if (esym->st_shndx == SHN_UNDEF || esym->st_shndx >= (unsigned)tcc_state->nb_sections)
    return NULL;

  sec = tcc_state->sections[esym->st_shndx];
  if (!sec || !sec->data)
    return NULL;
  if (sec->sh_flags & SHF_WRITE)
    return NULL;
  if (esym->st_size == 0 || (addr_t)symref->addend >= esym->st_size)
    return NULL;

  offset = esym->st_value + (addr_t)symref->addend;
  if (offset >= sec->data_offset)
    return NULL;

  str = (const char *)(sec->data + offset);
  remaining = (size_t)(esym->st_size - (addr_t)symref->addend);
  if (section_range_relocated(sec, offset, remaining))
    return NULL;
  nul = memchr(str, '\0', remaining);
  if (!nul)
    return NULL;

  return str;
}

int ir_softfp_cmp3(int is_double, int64_t a0, int64_t a1, int *is_nan)
{
  if (is_double)
  {
    double a = ir_bits_to_d(a0), b = ir_bits_to_d(a1);
    *is_nan = (a != a) || (b != b);
    return (a > b) - (a < b);
  }
  float a = ir_bits_to_f(a0), b = ir_bits_to_f(a1);
  *is_nan = (a != a) || (b != b);
  return (a > b) - (a < b);
}

int ir_opt_symref_word_aligned(const IRPoolSymref *sr)
{
  const ElfSym *es = sr->sym ? elfsym(sr->sym) : NULL;
  if (!es || es->st_shndx == SHN_UNDEF || es->st_shndx >= SHN_LORESERVE || ELFW(ST_BIND)(es->st_info) == STB_WEAK)
    return 0; /* another definition's alignment is not known */
  return tcc_state->sections[es->st_shndx]->sh_addralign >= 4 && !((es->st_value + sr->addend) & 3);
}
