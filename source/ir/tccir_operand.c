/*
 *  TCC - Tiny C Compiler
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

#include "tccir_operand.h"
#define USING_GLOBALS
#include "tcc.h"
#include "tccir.h"
#include "opt.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef UINT32_MAX
#define UINT32_MAX 0xffffffffU
#endif
#ifndef INT32_MAX
#define INT32_MAX 0x7fffffff
#endif
#ifndef INT32_MIN
#define INT32_MIN (-INT32_MAX - 1)
#endif

/* ============================================================================
 * IROperand pool management - separate pools for cache efficiency
 * ============================================================================
 */
#define IRPOOL_INIT_SIZE 64

void tcc_ir_pools_init(TCCIRState *ir)
{
  /* I64 pool */
  ir->pool_i64_capacity = IRPOOL_INIT_SIZE;
  ir->pool_i64_count = 0;
  ir->pool_i64 = (int64_t *)tcc_mallocz(sizeof(int64_t) * ir->pool_i64_capacity);

  /* F64 pool */
  ir->pool_f64_capacity = IRPOOL_INIT_SIZE;
  ir->pool_f64_count = 0;
  ir->pool_f64 = (uint64_t *)tcc_mallocz(sizeof(uint64_t) * ir->pool_f64_capacity);

  /* Symref pool */
  ir->pool_symref_capacity = IRPOOL_INIT_SIZE;
  ir->pool_symref_count = 0;
  ir->pool_symref = (IRPoolSymref *)tcc_mallocz(sizeof(IRPoolSymref) * ir->pool_symref_capacity);

  /* CType pool for struct/array types */
  ir->pool_ctype_capacity = IRPOOL_INIT_SIZE;
  ir->pool_ctype_count = 0;
  ir->pool_ctype = (CType *)tcc_mallocz(sizeof(CType) * ir->pool_ctype_capacity);

  /* IROperand pool - parallel to svalue_pool */
  ir->iroperand_pool_capacity = IRPOOL_INIT_SIZE;
  ir->iroperand_pool_count = 0;
  ir->iroperand_pool = (IROperand *)tcc_hot_mallocz(sizeof(IROperand) * ir->iroperand_pool_capacity);

  if (!ir->pool_i64 || !ir->pool_f64 || !ir->pool_symref || !ir->pool_ctype || !ir->iroperand_pool)
  {
    fprintf(stderr, "tcc_ir_pools_init: out of memory\n");
    exit(1);
  }
}

void tcc_ir_pools_free(TCCIRState *ir)
{
  if (ir->pool_i64)
  {
    tcc_free(ir->pool_i64);
    ir->pool_i64 = NULL;
  }
  ir->pool_i64_count = 0;
  ir->pool_i64_capacity = 0;

  if (ir->pool_f64)
  {
    tcc_free(ir->pool_f64);
    ir->pool_f64 = NULL;
  }
  ir->pool_f64_count = 0;
  ir->pool_f64_capacity = 0;

  if (ir->pool_symref)
  {
    tcc_free(ir->pool_symref);
    ir->pool_symref = NULL;
  }
  ir->pool_symref_count = 0;
  ir->pool_symref_capacity = 0;

  if (ir->pool_ctype)
  {
    tcc_free(ir->pool_ctype);
    ir->pool_ctype = NULL;
  }
  ir->pool_ctype_count = 0;
  ir->pool_ctype_capacity = 0;

  if (ir->iroperand_pool)
  {
    tcc_hot_free(ir->iroperand_pool);
    ir->iroperand_pool = NULL;
  }
  ir->iroperand_pool_count = 0;
  ir->iroperand_pool_capacity = 0;
}

uint32_t tcc_ir_pool_add_i64(TCCIRState *ir, int64_t val)
{
  /* Intern: slots are never mutated in place, so equal values can share one.
   * Value-numbering keys I64 operands by pool_idx (gvn_src_class), so without
   * this, two instructions folding the same 64-bit constant are never CSE'd. */
  for (uint32_t k = 0; k < ir->pool_i64_count; k++)
    if (ir->pool_i64[k] == val)
      return k;
  if (ir->pool_i64_count >= ir->pool_i64_capacity)
  {
    ir->pool_i64_capacity *= 2;
    ir->pool_i64 = (int64_t *)tcc_realloc(ir->pool_i64, sizeof(int64_t) * ir->pool_i64_capacity);
    if (!ir->pool_i64)
    {
      fprintf(stderr, "tcc_ir_pool_add_i64: out of memory\n");
      exit(1);
    }
  }
  ir->pool_i64[ir->pool_i64_count] = val;
  return (uint32_t)ir->pool_i64_count++;
}

uint32_t tcc_ir_pool_add_f64(TCCIRState *ir, uint64_t bits)
{
  if (ir->pool_f64_count >= ir->pool_f64_capacity)
  {
    ir->pool_f64_capacity *= 2;
    ir->pool_f64 = (uint64_t *)tcc_realloc(ir->pool_f64, sizeof(uint64_t) * ir->pool_f64_capacity);
    if (!ir->pool_f64)
    {
      fprintf(stderr, "tcc_ir_pool_add_f64: out of memory\n");
      exit(1);
    }
  }
  ir->pool_f64[ir->pool_f64_count] = bits;
  return (uint32_t)ir->pool_f64_count++;
}

/* Set by the frontend: maps a Sym to the one that outlives its scope (see
 * canonical_global_sym in frontend/gen/sym/attr_merge.c).  The IR layer links
 * on its own in the unit tests, hence the hook rather than a call. */
Sym *(*tcc_ir_sym_canonicalizer)(Sym *sym);

uint32_t tcc_ir_pool_add_symref(TCCIRState *ir, Sym *sym, int32_t addend, uint32_t flags)
{
  if (tcc_ir_sym_canonicalizer)
    sym = tcc_ir_sym_canonicalizer(sym);
  for (int i = ir->pool_symref_count - 1; i >= 0 && i >= ir->pool_symref_count - 64; i--)
  {
    const IRPoolSymref *e = &ir->pool_symref[i];
    if (e->sym == sym && e->addend == addend && e->flags == flags)
      return (uint32_t)i;
  }
  if (ir->pool_symref_count >= ir->pool_symref_capacity)
  {
    ir->pool_symref_capacity *= 2;
    ir->pool_symref = (IRPoolSymref *)tcc_realloc(ir->pool_symref, sizeof(IRPoolSymref) * ir->pool_symref_capacity);
    if (!ir->pool_symref)
    {
      fprintf(stderr, "tcc_ir_pool_add_symref: out of memory\n");
      exit(1);
    }
  }
  IRPoolSymref *entry = &ir->pool_symref[ir->pool_symref_count];
  entry->sym = sym;
  entry->addend = addend;
  entry->flags = flags;
  return (uint32_t)ir->pool_symref_count++;
}

/* Pool read accessors */
int64_t *tcc_ir_pool_get_i64_ptr(const TCCIRState *ir, uint32_t idx)
{
  if (!ir || idx >= (uint32_t)ir->pool_i64_count)
    return NULL;
  return &ir->pool_i64[idx];
}

uint64_t *tcc_ir_pool_get_f64_ptr(const TCCIRState *ir, uint32_t idx)
{
  if (!ir || idx >= (uint32_t)ir->pool_f64_count)
    return NULL;
  return &ir->pool_f64[idx];
}

IRPoolSymref *tcc_ir_pool_get_symref_ptr(const TCCIRState *ir, uint32_t idx)
{
  if (!ir || idx >= (uint32_t)ir->pool_symref_count)
    return NULL;
  return &ir->pool_symref[idx];
}

uint32_t tcc_ir_pool_add_ctype(TCCIRState *ir, const CType *ctype)
{
  for (int i = ir->pool_ctype_count - 1; i >= 0 && i >= ir->pool_ctype_count - 64; i--)
  {
    const CType *e = &ir->pool_ctype[i];
    if (e->t == ctype->t && e->ref == ctype->ref)
      return (uint32_t)i;
  }
  if (ir->pool_ctype_count >= ir->pool_ctype_capacity)
  {
    ir->pool_ctype_capacity *= 2;
    ir->pool_ctype = (CType *)tcc_realloc(ir->pool_ctype, sizeof(CType) * ir->pool_ctype_capacity);
    if (!ir->pool_ctype)
    {
      fprintf(stderr, "tcc_ir_pool_add_ctype: out of memory\n");
      exit(1);
    }
  }
  ir->pool_ctype[ir->pool_ctype_count] = *ctype;
  return (uint32_t)ir->pool_ctype_count++;
}

CType *tcc_ir_pool_get_ctype_ptr(const TCCIRState *ir, uint32_t idx)
{
  if (!ir || idx >= (uint32_t)ir->pool_ctype_count)
    return NULL;
  return &ir->pool_ctype[idx];
}

/* Public wrapper: get symbol from IROperand using the global tcc_state->ir. */
ST_FUNC struct Sym *irop_get_sym(IROperand op)
{
  return irop_get_sym_ex(tcc_state->ir, op);
}

/* Get CType for struct operands using global tcc_state->ir */
CType *irop_get_ctype(IROperand op)
{
  if (op.btype != IROP_BTYPE_STRUCT)
    return NULL;
  return tcc_ir_pool_get_ctype_ptr(tcc_state->ir, op.u.s.ctype_idx);
}

/* ============================================================================
 * IROperand <-> SValue conversion functions
 * ============================================================================
 * These form the synchronization layer between the old SValue-based system
 * and the new IROperand-based system during the migration period.
 */

/* Convert VT_BTYPE to compressed IROP_BTYPE for storage in vr field */
static int vt_btype_to_irop_btype(int vt_btype)
{
  switch (vt_btype)
  {
  case VT_BOOL:
  case VT_BYTE:
    return IROP_BTYPE_INT8;
  case VT_SHORT:
    return IROP_BTYPE_INT16;
  case VT_HALF:
    /* binary16 is a 16-bit storage type: the IR sees the same width as a short
       (its is_unsigned is forced in irop_copy_svalue_info, so a load of a half
       zero-extends the bit image, never sign-extends it) */
    return IROP_BTYPE_INT16;
  case VT_BF16:
    /* bfloat16: the same 16-bit storage image as a half */
    return IROP_BTYPE_INT16;
  case VT_LLONG:
    return IROP_BTYPE_INT64;
  case VT_FLOAT:
    return IROP_BTYPE_FLOAT32;
  case VT_DOUBLE:
  case VT_LDOUBLE:
    return IROP_BTYPE_FLOAT64;
  case VT_STRUCT:
    return IROP_BTYPE_STRUCT;
  case VT_FUNC:
    return IROP_BTYPE_FUNC;
#if PTR_SIZE == 8
  case VT_PTR: /* LP64: a pointer is a 64-bit value */
    return IROP_BTYPE_INT64;
#endif
  default:
    /* VT_VOID, VT_INT, VT_PTR -> INT32 */
    return IROP_BTYPE_INT32;
  }
}

/* Convert compressed IROP_BTYPE back to VT_BTYPE for SValue reconstruction */
int irop_btype_to_vt_btype(int irop_btype)
{
  switch (irop_btype)
  {
  case IROP_BTYPE_INT8:
    return VT_BYTE;
  case IROP_BTYPE_INT16:
    return VT_SHORT;
  case IROP_BTYPE_INT64:
    return VT_LLONG;
  case IROP_BTYPE_FLOAT32:
    return VT_FLOAT;
  case IROP_BTYPE_FLOAT64:
    return VT_DOUBLE;
  case IROP_BTYPE_STRUCT:
    return VT_STRUCT;
  case IROP_BTYPE_FUNC:
    return VT_FUNC;
  default:
    return VT_INT; /* Default for INT32 */
  }
}

/* Helper to copy physical register info and type flags from SValue to IROperand.
 * NOTE: This does NOT set is_const, is_sym, or is_param - those are semantic flags that
 * should be set by the irop_make_* functions based on the operand type.
 */
static inline void irop_copy_svalue_info(IROperand *op, const SValue *sv)
{
  op->is_unsigned = (sv->type.t & VT_UNSIGNED) ? 1 : 0;
  /* _Bool is always unsigned (0 or 1) */
  if ((sv->type.t & VT_BTYPE) == VT_BOOL)
    op->is_unsigned = 1;
  /* A half is its 16-bit IEEE 754 bit image: reading one is never a signed
     16-bit integer read.  A bf16 is the same kind of image. */
  if ((sv->type.t & VT_BTYPE) == VT_HALF || (sv->type.t & VT_BTYPE) == VT_BF16)
    op->is_unsigned = 1;
#if LDOUBLE_SIZE == 16 && !TCC_IR_SMALL_QUAD
  op->ldbl = (sv->type.t & VT_BTYPE) == VT_LDOUBLE ? ((sv->type.t & VT_COMPLEX) ? 2 : 1) : 0;
#endif
  /* Don't overwrite is_sym, is_const, or is_param - those are set by irop_make_* */
}

/* Convert SValue to IROperand, adding to appropriate pool if needed.
 * The vreg field is ALWAYS preserved from sv->vr.
 * Physical register allocation and type flags are also preserved.
 */
/* Does this type contain a volatile member anywhere?  A struct copy lowers to
 * word loads typed by the WORD, not by the member they land on, so
 * `struct S { volatile int a; } t = g;` reaches the marking in
 * svalue_to_iroperand with a plain int SValue and a struct-typed Sym, and was
 * marked provably-non-volatile -- global_init_prop then replaced the load with
 * the initialiser.  Conservative for a struct mixing volatile and ordinary
 * members: every access to it is then treated as volatile, which costs
 * optimization, not correctness.  Scalars exit on the first test. */
static int ctype_has_volatile_member(const CType *t, int depth)
{
  if (!t || depth > 8)
    return 0;
  if (t->t & VT_VOLATILE)
    return 1;
  if (t->t & VT_ARRAY)
    return t->ref ? ctype_has_volatile_member(&t->ref->type, depth + 1) : 0;
  if ((t->t & VT_BTYPE) != VT_STRUCT || !t->ref)
    return 0;
  for (Sym *f = sym_first(t->ref); f; f = f->next)
    if (ctype_has_volatile_member(&f->type, depth + 1))
      return 1;
  return 0;
}

static int svalue_access_is_aggregate_volatile(const SValue *sv)
{
  if (!sv->sym)
    return 0;
  if (!(sv->sym->type.t & VT_ARRAY) && (sv->sym->type.t & VT_BTYPE) != VT_STRUCT)
    return 0;
  return ctype_has_volatile_member(&sv->sym->type, 0);
}

/* The symbol an operand names: an internal function returning in r0/r1 is
 * reached through its AAPCS adapter, except as the target of the direct call
 * being put (gfunc_regpair_ret). */
static Sym *irop_sym_as_address(const SValue *sv)
{
  Sym *sym = sv->sym;
  if (sym && sym == tcc_state->regpair_direct_call && !(sv->r & VT_LVAL) && sv->c.i == 0)
    return sym;
  return gfunc_regpair_address_sym(sym);
}

IROperand svalue_to_iroperand(TCCIRState *ir, const SValue *sv)
{
  if (!sv)
    return irop_make_none();

  int32_t vr = sv->vr; /* Always preserve vreg */
  int val_kind = sv->r & VT_VALMASK;
  int is_lval = (sv->r & VT_LVAL) ? 1 : 0;
  /* gv()/vstore() swap a byte-reversed (big-endian scalar_storage_order)
   * member; as a plain memory operand it would be accessed little-endian. */
  if (is_lval && sv->sso_reversed)
    tcc_error("internal: byte-reversed scalar_storage_order operand reached the IR unswapped");
  /* The frontend turns VT_LLOCAL into a load before it gets here. */
  if (val_kind == VT_LLOCAL)
    tcc_error("internal: VT_LLOCAL operand reached the IR");
  int is_local = val_kind == VT_LOCAL;
  int has_sym = (sv->r & VT_SYM) ? 1 : 0;
  int vt_btype = sv->type.t & VT_BTYPE;
  int irop_bt = vt_btype_to_irop_btype(vt_btype);
  int is_complex = (sv->type.t & VT_COMPLEX) ? 1 : 0; /* DONE: Phase 2 */

  IROperand result;

  /* Case 1: vreg (possibly with lval for register-indirect access)
   * Handles both pure vregs and register-indirect lvalues.
   * val_kind being a physical register (< VT_CONST) means the value is in/through that register. */
  if (vr >= 0 && val_kind != VT_CONST && val_kind != VT_LOCAL && !has_sym)
  {
    int is_reg_param = (sv->r & VT_PARAM) && !is_local;
    result = irop_make_vreg(vr, irop_bt);
    /* For register parameters, the value is directly in the register - no dereferencing needed.
     * Clear is_lval for register params since they're already values, not addresses. */
    result.is_lval = is_reg_param ? 0 : is_lval;
    result.is_param = (sv->r & VT_PARAM) ? 1 : 0; /* Preserve VT_PARAM for register params */
    irop_copy_svalue_info(&result, sv);
    /* Capture physical register from VT_VALMASK if it's a register number */
    if (val_kind < VT_CONST && val_kind < 32) /* Physical register in VT_VALMASK */
    {
      /* Do NOT set u.imm32 here — u.imm32 is used by load_to_dest_ir for
       * sub-component access (complex imaginary part).  Only vreg=-1 (Case 1b)
       * needs the IROP_VREG_PHYS encoding in u.imm32.
       * For vreg >= 0, the physical register comes from the interval table. */
    }
    goto done;
  }

  /* Case 1b: Physical register with no vreg (vr < 0)
   * Value is purely in a physical register, not tracked by IR vreg system. */
  if (vr < 0 && val_kind < VT_CONST && val_kind < 32 && !has_sym)
  {
    int is_reg_param = (sv->r & VT_PARAM) && !is_local;
    result = irop_make_vreg(vr, irop_bt);
    /* For register parameters, the value is directly in the register - no dereferencing needed.
     * Clear is_lval for register params since they're already values, not addresses. */
    result.is_lval = is_reg_param ? 0 : is_lval;
    result.is_param = (sv->r & VT_PARAM) ? 1 : 0; /* Preserve VT_PARAM for register params */
    irop_copy_svalue_info(&result, sv);
    result.u.imm32 = IROP_VREG_PHYS_VALID | (val_kind & IROP_VREG_PHYS_MASK);
    goto done;
  }

  /* Case 2: Symbol reference - always goes to symref pool */
  if (has_sym)
  {
    uint32_t pool_flags = 0;
    if (is_lval)
      pool_flags |= IRPOOL_SYMREF_LVAL;
    if (is_local)
      pool_flags |= IRPOOL_SYMREF_LOCAL;
    uint32_t idx = tcc_ir_pool_add_symref(ir, irop_sym_as_address(sv), (int32_t)sv->c.i, pool_flags);
    result = irop_make_symref(vr, idx, is_lval, irop_bt);
    irop_copy_svalue_info(&result, sv);
    goto done;
  }

  /* Case 3: VT_LOCAL stack offset (no symbol) */
  if (val_kind == VT_LOCAL)
  {
    int is_param = (sv->r & VT_PARAM) ? 1 : 0;
    int offset_val = (int32_t)sv->c.i;
    result = irop_make_stackoff(vr, offset_val, is_lval, is_param, irop_bt);
    irop_copy_svalue_info(&result, sv);
    goto done;
  }

  /* Case 3b: Complex constant — pack full value before scalar float/double cases.
   * Complex float (VT_FLOAT + VT_COMPLEX): 64-bit packed {real_u32, imag_u32} in CValue.i.
   * Complex double/ldouble (VT_DOUBLE/VT_LDOUBLE + VT_COMPLEX): 128-bit packed
   *   {real_f64, imag_f64} in CValue bytes [0:15].  We store each half in two
   *   I64 pool slots and link them together via the primary pool entry.
   *
   * For float complex: stored as single I64 pool entry.
   * For double complex: stored as I64 for the real part; the imag part is
   *   materialized at the use site (callsite/vstore) from the second pool entry.
   *   TODO: for now, complex double constants should already be materialized to
   *   a stack local before reaching function calls (tccgen.c handles this). */
#ifdef TCC_TARGET_X86_64
  if (TYPE_IS_X87_LDOUBLE(sv->type.t) && !is_complex && val_kind == VT_CONST && !is_lval)
  {
    /* An x87 long double constant: its 10 bytes (and 6 of padding) in
     * .rodata, named as memory -- an immediate holds 8. */
    Section *sec = rodata_section ? rodata_section : data_section;
    const size_t off = section_add(sec, 16, 16);
    if (sec->data)
    {
      memset(sec->data + off, 0, 16);
      memcpy(sec->data + off, &sv->c.ld, 10);
    }
    CType ctype = sv->type;
    Sym *csym = get_sym_ref(&ctype, sec, off, 16);
    uint32_t idx = tcc_ir_pool_add_symref(ir, csym, 0, IRPOOL_SYMREF_LVAL);
    result = irop_make_symref(vr, idx, 1, irop_bt);
    irop_copy_svalue_info(&result, sv);
    result.is_lval = 1;
    goto done;
  }
  if (is_complex && val_kind == VT_CONST && !is_float(vt_btype) && !is_lval)
  {
    /* An integer complex constant too (packed little-endian in CValue, as
     * the frontend's complex.c builds it): memory, like the floating ones. */
    int align;
    const int size = type_size(&sv->type, &align);
    Section *sec = rodata_section ? rodata_section : data_section;
    const size_t off = section_add(sec, size, align < 8 ? 8 : align);
    if (sec->data)
      memcpy(sec->data + off, &sv->c, size);
    CType ctype = sv->type;
    Sym *csym = get_sym_ref(&ctype, sec, off, size);
    uint32_t idx = tcc_ir_pool_add_symref(ir, csym, 0, IRPOOL_SYMREF_LVAL);
    result = irop_make_symref(vr, idx, 1, irop_bt);
    irop_copy_svalue_info(&result, sv);
    result.is_lval = 1;
    goto done;
  }
#endif
  if (is_complex && val_kind == VT_CONST && is_float(vt_btype))
  {
#ifdef TCC_TARGET_X86_64
    /* x86_64 keeps a _Complex constant in .rodata and names it as memory: a
     * MachineOperand immediate holds one value, so a complex double's
     * imaginary half (the second pool entry) never reached the code
     * generator, and neither loads nor calls have a register pair to put
     * either kind in. */
    if (!is_lval)
    {
      int align;
      const int size = type_size(&sv->type, &align);
      Section *sec = rodata_section ? rodata_section : data_section;
      const size_t off = section_add(sec, size, align < 8 ? 8 : align);
      if (sec->data)
        memcpy(sec->data + off, &sv->c, size);
      CType ctype = sv->type;
      Sym *csym = get_sym_ref(&ctype, sec, off, size);
      uint32_t idx = tcc_ir_pool_add_symref(ir, csym, 0, IRPOOL_SYMREF_LVAL);
      result = irop_make_symref(vr, idx, 1, irop_bt);
      irop_copy_svalue_info(&result, sv);
      result.is_lval = 1;
      goto done;
    }
#endif
    if (vt_btype == VT_FLOAT)
    {
      /* Float complex: the two 32-bit floats are packed into CValue.i */
      uint64_t packed = (uint64_t)sv->c.i;
      uint32_t idx = tcc_ir_pool_add_i64(ir, (int64_t)packed);
      result = irop_make_i64(vr, idx, irop_bt);
      result.is_lval = is_lval;
      irop_copy_svalue_info(&result, sv);
      goto done;
    }
    /* Double/LDouble complex: 128-bit value.
     * The real part is in bytes [0:7], imaginary in [8:15].
     * Store the full 128-bit value as two I64 pool entries.
     * We use the real part as the primary pooled value and store
     * the imaginary part in a second pool entry whose index is
     * communicated via the linked-pair convention. */
    {
      double real_d, imag_d;
      memcpy(&real_d, &sv->c, 8);
      memcpy(&imag_d, (char *)&sv->c + 8, 8);
      union
      {
        double d;
        uint64_t bits;
      } ur, ui;
      ur.d = real_d;
      ui.d = imag_d;
      /* Store both halves: primary = real, secondary = imag.
       * The caller (callsite / conjugate / etc.) will retrieve both
       * via irop_get_imm64_ex on the primary, and the secondary is at idx+1. */
      uint32_t idx_real = tcc_ir_pool_add_f64(ir, ur.bits);
      tcc_ir_pool_add_f64(ir, ui.bits); /* idx_real + 1 */
      result = irop_make_f64(vr, idx_real);
      result.is_lval = is_lval;
      irop_copy_svalue_info(&result, sv);
      goto done;
    }
  }

  /* Case 4: Float constant - inline F32 */
  if (vt_btype == VT_FLOAT && val_kind == VT_CONST)
  {
    union
    {
      float f;
      uint32_t bits;
    } u;
    u.f = sv->c.f;
    result = irop_make_f32(vr, u.bits);
    result.is_lval = is_lval;
    irop_copy_svalue_info(&result, sv);
    goto done;
  }

  /* Case 5: Double/Long Double constant - pool F64 */
  if ((vt_btype == VT_DOUBLE || vt_btype == VT_LDOUBLE) && val_kind == VT_CONST)
  {
    union
    {
      double d;
      uint64_t bits;
    } u;
    /* Handle cross-compilation where host and target have different long double sizes.
     * If host's long double is larger than target's, cast to double first. */
    if (vt_btype == VT_LDOUBLE && sizeof(long double) != LDOUBLE_SIZE)
      u.d = (double)sv->c.ld;
    else if (vt_btype == VT_LDOUBLE)
      u.d = (double)sv->c.ld; /* Same size, but access through double for bit extraction */
    else
      u.d = sv->c.d;
    uint32_t idx = tcc_ir_pool_add_f64(ir, u.bits);
    result = irop_make_f64(vr, idx);
    result.is_lval = is_lval;
    irop_copy_svalue_info(&result, sv);
    goto done;
  }

  /* Case 6: 64-bit integer constant - pool I64.  LP64: every long and pointer
   * offset is a 64-bit constant, and the passes read small constants through
   * .u.imm32 (shift counts, scales, displacements), so one that fits a signed
   * 32-bit immediate stays inline (IMM32 sign-extends to the INT64 btype). */
  if (vt_btype == VT_LLONG && val_kind == VT_CONST &&
      !(PTR_SIZE == 8 && (int64_t)sv->c.i >= INT32_MIN && (int64_t)sv->c.i <= INT32_MAX))
  {
    uint32_t idx = tcc_ir_pool_add_i64(ir, (int64_t)sv->c.i);
    result = irop_make_i64(vr, idx, irop_bt);
    result.is_lval = is_lval;
    irop_copy_svalue_info(&result, sv);
    goto done;
  }

  /* Case 7: 32-bit integer constant - inline IMM32 */
  if (val_kind == VT_CONST)
  {
    /* Check if value fits in 32-bit (signed or unsigned depending on type) */
    int64_t val = (int64_t)sv->c.i;
    int is_unsigned = (sv->type.t & VT_UNSIGNED) ? 1 : 0;
    int fits_32bit = is_unsigned ? (val >= 0 && val <= (int64_t)UINT32_MAX) : (val >= INT32_MIN && val <= INT32_MAX);
    if (fits_32bit)
    {
      result = irop_make_imm32(vr, (int32_t)val, irop_bt);
      result.is_lval = is_lval;
      irop_copy_svalue_info(&result, sv);
      goto done;
    }
    /* Doesn't fit - use I64 pool */
    uint32_t idx = tcc_ir_pool_add_i64(ir, val);
    result = irop_make_i64(vr, idx, irop_bt);
    result.is_lval = is_lval;
    irop_copy_svalue_info(&result, sv);
    goto done;
  }

  /* Fallback: use symref pool for complex cases */
  {
    uint32_t pool_flags = 0;
    if (is_lval)
      pool_flags |= IRPOOL_SYMREF_LVAL;
    if (is_local)
      pool_flags |= IRPOOL_SYMREF_LOCAL;
    /* Only store sv->sym if VT_SYM is actually set; otherwise the pointer may be stale garbage.
     * SValues that reach this fallback (e.g. VT_CMP results) may have an uninitialized
     * sym field from a previous vstack operation. */
    Sym *fallback_sym = has_sym ? irop_sym_as_address(sv) : NULL;
    uint32_t idx = tcc_ir_pool_add_symref(ir, fallback_sym, (int32_t)sv->c.i, pool_flags);
    result = irop_make_symref(vr, idx, is_lval, irop_bt);
    irop_copy_svalue_info(&result, sv);
  }

done:
  /* DONE: Phase 2 - Set complex type flag in IROperand */
  result.is_complex = is_complex || TYPE_IS_X87_LDOUBLE(sv->type.t);

  /* For STRUCT types, encode CType pool index + preserve original data in split format */
  if (irop_bt == IROP_BTYPE_STRUCT)
  {
    uint32_t ctype_idx = tcc_ir_pool_add_ctype(ir, &sv->type);
    int tag = irop_get_tag(result);
    if (ctype_idx > 0xffffu)
      tcc_error("internal: struct operand ctype pool index %u exceeds 16-bit encoding range", ctype_idx);

    if (tag == IROP_TAG_STACKOFF)
    {
      /* Stack offset: store directly in aux_data (±32KB range) */
      int32_t offset = result.u.imm32;
      /* tcc_ir_put names far struct sources through a pointer; anything
       * still out of range here would be silently truncated. */
      if (offset < -32768 || offset > 32767)
        tcc_error("internal: struct stack operand at offset %d is out of the 16-bit encoding range", offset);
      result.u.s.ctype_idx = (uint16_t)ctype_idx;
      result.u.s.aux_data = (int16_t)offset; /* store offset directly, no alignment assumption */
    }
    else if (tag == IROP_TAG_SYMREF)
    {
      /* Symbol ref: store symref pool index in aux_data (max 64K symbols) */
      uint32_t symref_idx = result.u.pool_idx;
      if (symref_idx > 0xffffu)
        tcc_error("internal: struct operand symref pool index %u exceeds 16-bit encoding range", symref_idx);
      result.u.s.ctype_idx = (uint16_t)ctype_idx;
      result.u.s.aux_data = (int16_t)symref_idx;
    }
    else if (tag == IROP_TAG_VREG)
    {
      /* Pure vreg: u is unused, just store ctype_idx */
      result.u.s.ctype_idx = (uint16_t)ctype_idx;
      result.u.s.aux_data = 0;
    }
    else if (tag == IROP_TAG_IMM32)
    {
      /* Immediate constant (e.g. GCC union cast): store imm32 in aux_data (±32K range) */
      int32_t imm_val = result.u.imm32;
      if (imm_val < -32768 || imm_val > 32767)
        tcc_error("internal: struct immediate operand %d is out of the 16-bit encoding range", imm_val);
      result.u.s.ctype_idx = (uint16_t)ctype_idx;
      result.u.s.aux_data = (int16_t)imm_val;
    }
    else if (tag == IROP_TAG_I64)
    {
      /* 64-bit integer constant: store pool index in aux_data */
      uint32_t i64_idx = result.u.pool_idx;
      if (i64_idx > 0xffffu)
        tcc_error("internal: struct operand i64 pool index %u exceeds 16-bit encoding range", i64_idx);
      result.u.s.ctype_idx = (uint16_t)ctype_idx;
      result.u.s.aux_data = (int16_t)i64_idx;
    }
    else
    {
      tcc_error("UNHANDLED TAG=%d! u.imm32=%d u.pool_idx=%u\n", tag, result.u.imm32, result.u.pool_idx);
    }
    /* Other tags (IMM32, etc.) - shouldn't happen for structs, leave as-is */
  }

  /* DONE: Phase 2 - Set complex flag for all paths */
  result.is_complex = is_complex || TYPE_IS_X87_LDOUBLE(sv->type.t);

  /* Only a proven word-aligned access may use LDRD/STRD or LDM/STM. */
  if (result.is_lval && !is_complex)
  {
    int access_align;
    type_size(&sv->type, &access_align);
    if (!sv->underaligned && access_align >= 4 &&
        (!(irop_is_local(result) || irop_is_sym(result)) || !(sv->c.i & 3)))
      result.aux |= IROP_AUX_ALIGN4_OK;
    else if (sv->underaligned || access_align < 4)
      result.aux |= IROP_AUX_UNDERALIGN;
  }
  /* A complex lvalue gets the underalign mark only: a packed member's halves
   * must never be read or written as one LDRD/STRD/LDM pair. */
  else if (result.is_lval && sv->underaligned)
    result.aux |= IROP_AUX_UNDERALIGN;

  /* Volatility, recorded in the same proven-or-clear polarity: an lvalue
   * operand is marked only when the SValue it came from is non-volatile.
   * This is the single point where the C type is still in hand — a
   * `T***DEREF***` read reaches the optimizer with no Sym to ask, so without
   * the mark a deref-operand CSE could not tell `*p` on a plain pointer from
   * `*p` on a volatile one, which must be re-read at every use. */
  if (result.is_lval && !(sv->type.t & VT_VOLATILE) && !sv->volatile_access &&
      !(sv->sym && (sv->sym->type.t & VT_VOLATILE)) &&
      !svalue_access_is_aggregate_volatile(sv))
    result.aux |= IROP_AUX_NONVOLATILE;
  else if (result.is_lval && ir)
    /* One volatile access anywhere in the body arms the per-operand checks for
     * the whole function; see func_has_volatile_access. */
    ir->func_has_volatile_access = 1;

  /* Debug: verify round-trip conversion preserves data */
  // irop_compare_svalue(ir, sv, result, "svalue_to_iroperand");
  return result;
}

/* Expand IROperand back to SValue (for backward compatibility).
 * The vreg field is always restored from op (with tag/flags stripped).
 */
void iroperand_to_svalue(const TCCIRState *ir, IROperand op, SValue *out)
{
  svalue_init(out);

  /* Always restore vreg from IROperand (strip embedded tag/flags/btype) */
  out->vr = irop_get_vreg(op);

  int tag = irop_get_tag(op);
  int irop_bt = irop_get_btype(op);

  /* Restore type.t from compressed btype (unless overridden below) */
  out->type.t = irop_btype_to_vt_btype(irop_bt);

  /* DONE: Phase 2 - Restore complex type flag from IROperand to SValue */
  if (irop_is_true_complex(op))
    out->type.t |= VT_COMPLEX;
  if (irop_is_ldouble(op))
    out->type.t = (out->type.t & ~VT_BTYPE) | VT_LDOUBLE;

  /* Keep round-trips conservative: a 64-bit lvalue that was NOT proven
   * 4-byte aligned must come back marked underaligned, or a later
   * svalue_to_iroperand would re-derive align4_ok=1 from the bare type and
   * unlock LDRD/STRD on a possibly-packed address. */
  if (op.is_lval && (irop_bt == IROP_BTYPE_INT32 || irop_bt == IROP_BTYPE_FLOAT32 ||
                     irop_bt == IROP_BTYPE_INT64 || irop_bt == IROP_BTYPE_FLOAT64) &&
      !(op.aux & IROP_AUX_ALIGN4_OK))
    out->underaligned = 1;
  if (op.aux & IROP_AUX_UNDERALIGN)
    out->underaligned = 1;
  /* Same conservative direction for volatility: an lvalue that was not PROVEN
   * non-volatile must come back marked, or a later svalue_to_iroperand would
   * re-derive the proven bit from a bare type and license CSE of a volatile
   * access. */
  if (op.is_lval && !(op.aux & IROP_AUX_NONVOLATILE))
    out->volatile_access = 1;

  switch (tag)
  {
  case IROP_TAG_NONE:
    /* Already initialized by svalue_init */
    break;

  case IROP_TAG_VREG:
    /* vreg - value is in a register, or register-indirect if lval set */
    /* Physical register info is no longer stored in IROperand (removed in Phase 5p).
     * For vreg=-1, read from IROP_VREG_PHYS encoding; for vreg>=0, set 0 (unknown). */
    if (irop_get_vreg(op) < 0 && (op.u.imm32 & IROP_VREG_PHYS_VALID))
      out->r = op.u.imm32 & IROP_VREG_PHYS_MASK;
    else
      out->r = 0;
    if (op.is_lval)
      out->r |= VT_LVAL;
    break;

  case IROP_TAG_IMM32:
    out->r = irop_is_const(op) ? VT_CONST : 0;
    if (op.is_lval)
      out->r |= VT_LVAL;
    /* For STRUCT types, imm32 is stored in aux_data (split encoding) */
    if (irop_bt == IROP_BTYPE_STRUCT)
    {
      if (op.is_unsigned)
        out->c.i = (int64_t)(uint16_t)op.u.s.aux_data;
      else
        out->c.i = (int64_t)op.u.s.aux_data;
    }
    else
    {
      /* Zero-extend for unsigned types, sign-extend for signed */
      if (op.is_unsigned)
        out->c.i = (int64_t)(uint32_t)op.u.imm32;
      else
        out->c.i = (int64_t)op.u.imm32;
    }
    break;

  case IROP_TAG_STACKOFF:
  {
    /* VT_LOCAL or VT_LLOCAL based on bitfields */
    if (irop_is_llocal(op))
      out->r = VT_LLOCAL;
    else
      out->r = VT_LOCAL;
    if (op.is_lval)
      out->r |= VT_LVAL;
    /* Restore VT_PARAM from explicit is_param flag */
    if (op.is_param)
      out->r |= VT_PARAM;
    /* For STRUCT types, offset is stored directly in aux_data */
    if (irop_bt == IROP_BTYPE_STRUCT)
      out->c.i = (int64_t)op.u.s.aux_data; /* offset stored directly */
    else
      out->c.i = (int64_t)op.u.imm32; /* stack offset stored in imm32 */
    break;
  }

  case IROP_TAG_F32:
  {
    union
    {
      uint32_t bits;
      float f;
    } u;
    u.bits = op.u.f32_bits;
    out->r = VT_CONST;
    if (op.is_lval)
      out->r |= VT_LVAL;
    out->c.f = u.f;
    out->type.t = VT_FLOAT; /* Override btype */
    break;
  }

  case IROP_TAG_I64:
  {
    /* For STRUCT types, pool_idx is stored in aux_data (split encoding) */
    uint32_t idx = (irop_bt == IROP_BTYPE_STRUCT) ? (uint32_t)(uint16_t)op.u.s.aux_data : op.u.pool_idx;
    out->r = VT_CONST;
    if (op.is_lval)
      out->r |= VT_LVAL;
    out->c.i = (int64_t)ir->pool_i64[idx];
    /* Use stored btype - don't override to VT_LLONG, could be VT_INT with large value */
    break;
  }

  case IROP_TAG_F64:
  {
    uint32_t idx = op.u.pool_idx;
    union
    {
      uint64_t bits;
      double d;
    } u;
    u.bits = ir->pool_f64[idx];
    out->r = VT_CONST;
    if (op.is_lval)
      out->r |= VT_LVAL;
    out->c.d = u.d;
    /* Use stored btype - don't override to VT_DOUBLE, could be VT_LDOUBLE */
    break;
  }

  case IROP_TAG_SYMREF:
  {
    /* For STRUCT types, symref index is stored in aux_data */
    uint32_t idx = (irop_bt == IROP_BTYPE_STRUCT) ? (uint32_t)(uint16_t)op.u.s.aux_data : op.u.pool_idx;
    IRPoolSymref *ref = &ir->pool_symref[idx];
    out->sym = ref->sym;
    out->c.i = (int64_t)ref->addend;

    /* Use bitfields from op to restore r value */
    if (irop_is_local(op))
      out->r = VT_LOCAL;
    else if (irop_is_const(op))
      out->r = VT_CONST;
    else
      out->r = 0; /* Register */

    if (op.is_lval)
      out->r |= VT_LVAL;

    if (irop_is_sym(op))
      out->r |= VT_SYM;

    break;
  }

  default:
    /* Unknown tag - already initialized by svalue_init */
    break;
  }

  /* Physical register info is no longer stored in IROperand (removed in Phase 5p).
   * Set defaults on SValue; during codegen, registers come from the interval table. */
  out->pr0_reg = PREG_REG_NONE;
  out->pr0_spilled = 0;
  out->pr1_reg = PREG_REG_NONE;
  out->pr1_spilled = 0;

  /* Restore type flags */
  if (op.is_unsigned)
    out->type.t |= VT_UNSIGNED;

  /* For STRUCT types, restore full CType from pool (including type.ref) */
  if (irop_bt == IROP_BTYPE_STRUCT)
  {
    CType *ct = tcc_ir_pool_get_ctype_ptr(ir, op.u.s.ctype_idx);
    if (ct)
    {
      out->type = *ct; /* Restore full CType including ref pointer */
      /* Re-apply any type flags that were set above */
      if (op.is_unsigned)
        out->type.t |= VT_UNSIGNED;
    }
  }
}

/* Debug: compare SValue with IROperand by converting IROperand back to SValue
 * and comparing critical fields. Returns 1 if mismatch found, 0 if OK.
 */
int irop_compare_svalue(const TCCIRState *ir, const SValue *sv, IROperand op, const char *context)
{
  SValue reconstructed;
  iroperand_to_svalue(ir, op, &reconstructed);

  int mismatch = 0;

  /* Compare individual fields and report differences.
   * NOTE: pr0_reg/pr1_reg removed from IROperand in Phase 5p — no longer compared. */

  if (reconstructed.r != sv->r)
  {
    fprintf(stderr, "%s: r mismatch: reconstructed=0x%04x, expected=0x%04x\n", context, reconstructed.r, sv->r);
    mismatch = 1;
  }

  if (reconstructed.vr != sv->vr)
  {
    fprintf(stderr, "%s: vr mismatch: reconstructed=%d, expected=%d\n", context, reconstructed.vr, sv->vr);
    mismatch = 1;
  }

  if (reconstructed.type.t != sv->type.t)
  {
    fprintf(stderr, "%s: type.t mismatch: reconstructed=0x%08x, expected=0x%08x\n", context, reconstructed.type.t,
            sv->type.t);
    mismatch = 1;
  }

  if (reconstructed.type.ref != sv->type.ref)
  {
    fprintf(stderr, "%s: type.ref mismatch: reconstructed=%p, expected=%p\n", context, (void *)reconstructed.type.ref,
            (void *)sv->type.ref);
    mismatch = 1;
  }

  /* Compare CValue (c union).  Only compare c.i: union padding bytes in the
   * unused portions of CValue can differ between two semantically-equal
   * values, so a full memcmp would report false mismatches. */
  if (reconstructed.c.i != sv->c.i)
  {
    fprintf(stderr, "%s: c.i mismatch: reconstructed=0x%016llx, expected=0x%016llx\n", context,
            (unsigned long long)reconstructed.c.i, (unsigned long long)sv->c.i);
    mismatch = 1;
  }

  /* Compare sym pointer */
  if (reconstructed.sym != sv->sym)
  {
    fprintf(stderr, "%s: sym mismatch: reconstructed=%p, expected=%p\n", context, (void *)reconstructed.sym,
            (void *)sv->sym);
    mismatch = 1;
  }

  return mismatch;
}

int irop_type_size(IROperand op)
{
  if (irop_is_ldouble(op))
    return irop_is_true_complex(op) ? 32 : 16;
  switch (op.btype)
  {
  case IROP_BTYPE_INT8:
    return 1;
  case IROP_BTYPE_INT16:
    return 2;
  case IROP_BTYPE_INT32:
  case IROP_BTYPE_FLOAT32:
    return 4;
  case IROP_BTYPE_INT64:
  case IROP_BTYPE_FLOAT64:
    return 8;
  case IROP_BTYPE_STRUCT:
    /* For structs, get CType from pool using split ctype_idx field */
    {
      CType *ct = tcc_ir_pool_get_ctype_ptr(tcc_state->ir, op.u.s.ctype_idx);
      if (ct)
      {
        int align;
        return type_size(ct, &align);
      }
    }
    break;
  default:
    break;
  }
  return 0; // Unknown size
}

/* Get type size and alignment from IROperand.
 * For structs, uses the CType pool to compute actual size/alignment.
 * Returns size in bytes, writes alignment to *align_out if non-NULL. */
int irop_type_size_align(IROperand op, int *align_out)
{
  int align = 4; /* default alignment */

  if (irop_is_ldouble(op))
  {
    if (align_out)
      *align_out = 16;
    return irop_is_true_complex(op) ? 32 : 16;
  }

  switch (op.btype)
  {
  case IROP_BTYPE_INT8:
    align = 1;
    if (align_out)
      *align_out = align;
    return 1;
  case IROP_BTYPE_INT16:
    align = 2;
    if (align_out)
      *align_out = align;
    return 2;
  case IROP_BTYPE_INT32:
  case IROP_BTYPE_FLOAT32:
    align = 4;
    if (align_out)
      *align_out = align;
    return 4;
  case IROP_BTYPE_INT64:
  case IROP_BTYPE_FLOAT64:
    align = 8;
    if (align_out)
      *align_out = align;
    return 8;
  case IROP_BTYPE_STRUCT:
    /* For structs, get CType from pool using split ctype_idx field */
    {
      CType *ct = tcc_ir_pool_get_ctype_ptr(tcc_state->ir, op.u.s.ctype_idx);
      if (ct)
      {
        int size = type_size(ct, &align);
        if (align_out)
          *align_out = align;
        return size;
      }
    }
    break;
  default:
    break;
  }
  if (align_out)
    *align_out = align;
  return 0; // Unknown size
}

/* Compute the AAPCS "natural alignment" of a struct for parameter passing.
 * AAPCS defines composite alignment as the max alignment of fundamental
 * data type members.  This differs from the struct's storage alignment
 * because __attribute__((aligned)) on the struct itself does NOT affect
 * parameter passing, and __attribute__((packed)) DOES reduce it.
 * Returns the natural alignment (minimum 1). */
static int compute_aapcs_member_alignment(CType *ct);

static int is_plausible_sym_ptr(const Sym *s)
{
  uintptr_t p = (uintptr_t)s;

  if (!p)
    return 0;
  if (p & (sizeof(void *) - 1))
    return 0;
#if UINTPTR_MAX > 0xffffffffU
  /* User-space pointers on supported hosts should stay in the canonical
   * lower address range.  Garbage-packed values seen from stale CType refs
   * in old-style struct-by-value calls trip this check. */
  if (p >= (1ULL << 47))
    return 0;
#endif
  return 1;
}

int ctype_aapcs_alignment(CType *ct)
{
  return compute_aapcs_member_alignment(ct);
}

static int compute_aapcs_member_alignment(CType *ct)
{
  if (!ct)
    return 4;
  int bt = ct->t & VT_BTYPE;
  if (bt != VT_STRUCT)
  {
    /* Fundamental type — use its natural alignment */
    int align;
    type_size(ct, &align);
    return align > 0 ? align : 1;
  }
  /* Walk struct/union members and find max alignment recursively */
  Sym *s = ct->ref;
  if (!is_plausible_sym_ptr(s))
    return 4;
  int max_align = 1;
  for (Sym *f = sym_first(s); f;)
  {
    int member_align;
    Sym *next = NULL;

    if (!is_plausible_sym_ptr(f))
      return 4;

    next = is_plausible_sym_ptr(f->next) ? f->next : NULL;
    if ((f->type.t & VT_BTYPE) == VT_STRUCT)
    {
      /* Recurse into nested structs */
      member_align = compute_aapcs_member_alignment(&f->type);
      /* The nested struct's own alignment counts too: an aligned(N) on the
       * member's type (a typedef's, or on the struct definition) is in its
       * storage alignment, not in f->a.aligned, and the recursion above
       * ignores the top-level struct's attribute by design.  The packed
       * override below still reduces it to 1. */
      if (f->type.ref && is_plausible_sym_ptr(f->type.ref) && !(f->type.t & VT_ARRAY))
      {
        int type_align;
        type_size(&f->type, &type_align);
        if (type_align > member_align)
          member_align = type_align;
      }
    }
    else if (f->type.t & VT_BITFIELD)
    {
      /* Bitfields: use underlying type alignment.  A long long bitfield
       * demoted to int by struct_layout keeps its declared type in
       * SYMF_LLONG_BF, and counts as doubleword-aligned. */
      CType base_type = f->type;
      base_type.t &= ~VT_BITFIELD;
      if (sym_flag(f, SYMF_LLONG_BF))
        base_type.t = (base_type.t & ~VT_BTYPE) | VT_LLONG;
      type_size(&base_type, &member_align);
    }
    else
    {
      type_size(&f->type, &member_align);
    }
    /* If the member or the struct is packed, the member's effective
     * alignment is 1 (packed overrides natural alignment). */
    if (f->a.packed || s->a.packed)
      member_align = 1;
    /* An alignment given on the member itself counts, packed or not -- see
     * compute_aapcs_natural_alignment, which this mirrors. */
    if (f->a.aligned && (1 << (f->a.aligned - 1)) > member_align)
      member_align = 1 << (f->a.aligned - 1);
    if (member_align > max_align)
      max_align = member_align;
    f = next;
  }
  return max_align;
}

/* Get the AAPCS parameter-passing alignment for an IROperand.
 * For structs, walks members to compute natural alignment (ignoring
 * __attribute__((aligned)) on the struct itself).
 * For scalars, returns the type's natural alignment. */
int irop_aapcs_alignment(IROperand op)
{
  if (op.btype == IROP_BTYPE_STRUCT)
  {
    CType *ct = tcc_ir_pool_get_ctype_ptr(tcc_state->ir, op.u.s.ctype_idx);
    return compute_aapcs_member_alignment(ct);
  }
  int align;
  irop_type_size_align(op, &align);
  return align;
}

/* ---------------------------------------------------------------------
 * Out-of-line definitions for the helpers declared in tccir.h.
 *
 * These were `static inline` in the header.  tcc does not inline them --
 * every call site in the linked image is a `bl` -- so each including TU
 * was getting its own identical out-of-line copy: 179 copies of
 * tcc_ir_op_get_src1 alone.  One definition here costs nothing at the
 * call sites and removes the duplication.
 * ------------------------------------------------------------------- */

int ir_op_slot_count(TccIrOp op)
{
  return irop_config[op].has_dest + irop_config[op].has_src1 + irop_config[op].has_src2;
}

/* inlined in the header for non-tcc builds; see TCC_IROP_INLINE_ACCESSORS */
#ifndef TCC_IROP_INLINE_ACCESSORS
/* An operand slot as a pointer: the readers below want one field of it, which
 * is one load this way and a struct built on the stack by value.  These
 * accessors are the hottest code of a compile on the board. */
static const IROperand ir_op_none = {.vr = IROP_NONE_WORD, .u = {.imm32 = 0}};

/* irop_config[op] as the byte it is: has_dest, has_src1, has_src2 from bit 0.  Each
 * field read separately is a load of its own, and these run hundreds of millions
 * of times in a compile.  The bound on the pool is a contract check, and the device
 * compiler goes without. */
#define IROP_CFG(op) (((const uint8_t *)irop_config)[op])
#if CONFIG_TCC_CHECKS
#define IROP_SLOT(ir, at) ((at) >= (uint32_t)(ir)->iroperand_pool_count ? &ir_op_none : &(ir)->iroperand_pool[at])
#else
#define IROP_SLOT(ir, at) (&(ir)->iroperand_pool[at])
#endif

static inline const IROperand *ir_op_dest_ptr(const TCCIRState *ir, const IRQuadCompact *q)
{
  if (!(IROP_CFG(q->op) & 1))
    return &ir_op_none;
  const uint32_t at = q->operand_base;
  return IROP_SLOT(ir, at);
}

static inline const IROperand *ir_op_src1_ptr(const TCCIRState *ir, const IRQuadCompact *q)
{
  const unsigned cfg = IROP_CFG(q->op);
  if (!(cfg & 2))
    return &ir_op_none;
  const uint32_t at = q->operand_base + (cfg & 1);
  return IROP_SLOT(ir, at);
}

static inline const IROperand *ir_op_src2_ptr(const TCCIRState *ir, const IRQuadCompact *q)
{
  const unsigned cfg = IROP_CFG(q->op);
  if (!(cfg & 4))
    return &ir_op_none;
  const uint32_t at = q->operand_base + (cfg & 1) + ((cfg >> 1) & 1);
  return IROP_SLOT(ir, at);
}

const IROperand *tcc_ir_op_dest_ref(const TCCIRState *ir, const IRQuadCompact *q)
{
  return ir_op_dest_ptr(ir, q);
}
#endif

IROperand tcc_ir_get_dest(const TCCIRState *ir, int index)
{
  IRQuadCompact *q = &ir->compact_instructions[index];
  if (!irop_config[q->op].has_dest)
    return IROP_NONE;
  if (q->operand_base >= (uint32_t)ir->iroperand_pool_count)
    return IROP_NONE;
  return ir->iroperand_pool[q->operand_base];
}

uint8_t tcc_ir_barrel_shift_at(const TCCIRState *ir, const IRQuadCompact *q)
{
  if (!ir->barrel_shifts || q->orig_index < 0 || q->orig_index >= ir->barrel_shifts_len)
    return 0;
  return ir->barrel_shifts[q->orig_index];
}

int tcc_ir_fp_contract_at(const TCCIRState *ir, const IRQuadCompact *q)
{
  int i = q->orig_index;
  if (!ir->fp_contract_bits || i < 0 || (i >> 3) >= ir->fp_contract_len)
    return 0;
  return (ir->fp_contract_bits[i >> 3] >> (i & 7)) & 1;
}

void tcc_ir_set_fp_contract(TCCIRState *ir, int orig_index)
{
  if (orig_index < 0)
    return;
  int need = (orig_index >> 3) + 1;
  if (need > ir->fp_contract_len)
  {
    int len = ir->fp_contract_len ? ir->fp_contract_len : 32;
    while (len < need)
      len <<= 1;
    ir->fp_contract_bits = tcc_realloc(ir->fp_contract_bits, (size_t)len);
    memset(ir->fp_contract_bits + ir->fp_contract_len, 0, (size_t)(len - ir->fp_contract_len));
    ir->fp_contract_len = len;
  }
  ir->fp_contract_bits[orig_index >> 3] |= (uint8_t)(1u << (orig_index & 7));
}

uint8_t tcc_ir_zero_half64_at(const TCCIRState *ir, const IRQuadCompact *q)
{
  if (!ir->zero_half64 || q->orig_index < 0 || q->orig_index >= ir->zero_half64_len)
    return 0;
  return ir->zero_half64[q->orig_index];
}

uint8_t tcc_ir_shift64_dead_half_at(const TCCIRState *ir, const IRQuadCompact *q)
{
  if (!ir->shift64_dead_half || q->orig_index < 0 || q->orig_index >= ir->shift64_dead_half_len)
    return 0;
  return ir->shift64_dead_half[q->orig_index];
}

uint16_t tcc_ir_bfi_params_at(const TCCIRState *ir, const IRQuadCompact *q)
{
  if (!ir->bfi_params || q->orig_index < 0 || q->orig_index >= ir->bfi_params_len)
    return 0;
  return ir->bfi_params[q->orig_index];
}

/* inlined in the header for non-tcc builds; see TCC_IROP_INLINE_ACCESSORS */
#ifndef TCC_IROP_INLINE_ACCESSORS
const IROperand *tcc_ir_op_src1_ref(const TCCIRState *ir, const IRQuadCompact *q)
{
  return ir_op_src1_ptr(ir, q);
}
#endif

IROperand tcc_ir_get_src1(const TCCIRState *ir, int index)
{
  IRQuadCompact *q = &ir->compact_instructions[index];
  if (!irop_config[q->op].has_src1)
    return IROP_NONE;
  int off = irop_config[q->op].has_dest;
  if (q->operand_base + off >= (uint32_t)ir->iroperand_pool_count)
    return IROP_NONE;
  return ir->iroperand_pool[q->operand_base + off];
}

/* inlined in the header for non-tcc builds; see TCC_IROP_INLINE_ACCESSORS */
#ifndef TCC_IROP_INLINE_ACCESSORS
const IROperand *tcc_ir_op_src2_ref(const TCCIRState *ir, const IRQuadCompact *q)
{
  return ir_op_src2_ptr(ir, q);
}
#endif

#ifndef TCC_IROP_INLINE_ACCESSORS
/* Most of these calls ask about a slot the operation does not have, or one with no
 * vreg: they get their answer here, without a call. */
#define IROP_VREG_OF(p)                                                                 \
  do                                                                                    \
  {                                                                                     \
    const int32_t w_ = (p)->vr;                                                         \
    return ((uint32_t)w_ >> TCCIR_VREG_TYPE_SHIFT) == 0 ? -1 : irop_get_vreg_w(w_);     \
  } while (0)

/* The slot test is here rather than in the ir_op_*_ptr these would call: tcc does not
 * merge the two, and that was five more instructions per call. */
int32_t tcc_ir_op_dest_vreg(const TCCIRState *ir, const IRQuadCompact *q)
{
  const unsigned cfg = IROP_CFG(q->op);
  if (!(cfg & 1))
    return -1;
  const uint32_t at = q->operand_base;
  IROP_VREG_OF(IROP_SLOT(ir, at));
}

int32_t tcc_ir_op_src1_vreg(const TCCIRState *ir, const IRQuadCompact *q)
{
  const unsigned cfg = IROP_CFG(q->op);
  if (!(cfg & 2))
    return -1;
  const uint32_t at = q->operand_base + (cfg & 1);
  IROP_VREG_OF(IROP_SLOT(ir, at));
}

int32_t tcc_ir_op_src2_vreg(const TCCIRState *ir, const IRQuadCompact *q)
{
  const unsigned cfg = IROP_CFG(q->op);
  if (!(cfg & 4))
    return -1;
  const uint32_t at = q->operand_base + (cfg & 1) + ((cfg >> 1) & 1);
  IROP_VREG_OF(IROP_SLOT(ir, at));
}

int tcc_ir_op_dest_has_vreg(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_has_vreg((*ir_op_dest_ptr(ir, q)));
}

int tcc_ir_op_src1_has_vreg(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_has_vreg((*ir_op_src1_ptr(ir, q)));
}

int tcc_ir_op_src2_has_vreg(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_has_vreg((*ir_op_src2_ptr(ir, q)));
}

int tcc_ir_op_dest_btype(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_get_btype((*ir_op_dest_ptr(ir, q)));
}

int tcc_ir_op_src1_btype(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_get_btype((*ir_op_src1_ptr(ir, q)));
}

int tcc_ir_op_src2_btype(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_get_btype((*ir_op_src2_ptr(ir, q)));
}

int32_t tcc_ir_op_dest_imm32(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_get_imm32((*ir_op_dest_ptr(ir, q)));
}

int32_t tcc_ir_op_src2_imm32(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_get_imm32((*ir_op_src2_ptr(ir, q)));
}

int tcc_ir_op_src2_is_none(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_is_none((*ir_op_src2_ptr(ir, q)));
}

int tcc_ir_op_dest_needs_pair(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_needs_pair((*ir_op_dest_ptr(ir, q)));
}

int tcc_ir_op_src2_tag(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_get_tag((*ir_op_src2_ptr(ir, q)));
}

int tcc_ir_op_dest_is_lval(const TCCIRState *ir, const IRQuadCompact *q)
{
  return (*ir_op_dest_ptr(ir, q)).is_lval;
}

int tcc_ir_op_src1_is_lval(const TCCIRState *ir, const IRQuadCompact *q)
{
  return (*ir_op_src1_ptr(ir, q)).is_lval;
}

int tcc_ir_op_src2_is_lval(const TCCIRState *ir, const IRQuadCompact *q)
{
  return (*ir_op_src2_ptr(ir, q)).is_lval;
}

int tcc_ir_op_src1_is_sym(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_is_sym(*ir_op_src1_ptr(ir, q));
}

int tcc_ir_op_src2_is_sym(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_is_sym(*ir_op_src2_ptr(ir, q));
}

int tcc_ir_op_dest_is_local(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_is_local(*ir_op_dest_ptr(ir, q));
}

int tcc_ir_op_src1_is_local(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_is_local(*ir_op_src1_ptr(ir, q));
}

int32_t tcc_ir_op_dest_u_imm32(const TCCIRState *ir, const IRQuadCompact *q)
{
  return (*ir_op_dest_ptr(ir, q)).u.imm32;
}

int tcc_ir_op_src1_is_imm(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_is_immediate((*ir_op_src1_ptr(ir, q)));
}

int tcc_ir_op_src2_is_imm(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_is_immediate((*ir_op_src2_ptr(ir, q)));
}

IROperand tcc_ir_op_get_src1_or_2(const TCCIRState *ir, const IRQuadCompact *q, int pick_src2)
{
  return pick_src2 ? tcc_ir_op_get_src2(ir, q) : tcc_ir_op_get_src1(ir, q);
}

IROperand tcc_ir_op_get_dest_or_src1(const TCCIRState *ir, const IRQuadCompact *q, int pick_src1)
{
  return pick_src1 ? tcc_ir_op_get_src1(ir, q) : tcc_ir_op_get_dest(ir, q);
}

IROperand tcc_ir_op_get_slot(const TCCIRState *ir, const IRQuadCompact *q, int slot)
{
  return slot == 0 ? tcc_ir_op_get_dest(ir, q) : slot == 1 ? tcc_ir_op_get_src1(ir, q) : tcc_ir_op_get_src2(ir, q);
}
#endif

/* Nearly always a plain immediate: a branch target, a call's encoded id.  Twelve
 * million of these in eight units, each two calls and a struct by value before. */
static inline int64_t ir_op_imm(const TCCIRState *ir, const IRQuadCompact *q, int slot, int present)
{
  if (present && q->operand_base + slot < (uint32_t)ir->iroperand_pool_count)
  {
    const IROperand *o = &ir->iroperand_pool[q->operand_base + slot];
    if (IROP_RAW_TAG_W(o->vr) == IROP_TAG_IMM32)
      return (int64_t)o->u.imm32;
    return irop_get_imm64_ex(ir, *o);
  }
  return irop_get_imm64_ex(ir, IROP_NONE);
}

int64_t tcc_ir_op_dest_imm(const TCCIRState *ir, const IRQuadCompact *q)
{
  return ir_op_imm(ir, q, 0, irop_config[q->op].has_dest);
}

int64_t tcc_ir_op_src1_imm(const TCCIRState *ir, const IRQuadCompact *q)
{
  return ir_op_imm(ir, q, irop_config[q->op].has_dest, irop_config[q->op].has_src1);
}

int64_t tcc_ir_op_src2_imm(const TCCIRState *ir, const IRQuadCompact *q)
{
  return ir_op_imm(ir, q, irop_config[q->op].has_dest + irop_config[q->op].has_src1, irop_config[q->op].has_src2);
}

struct Sym *tcc_ir_op_src1_sym(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_get_sym_ex(ir, tcc_ir_op_get_src1(ir, q));
}

int tcc_ir_call_clobbers_nothing(const TCCIRState *ir, const IRQuadCompact *q)
{
  if ((q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID) ||
      irop_get_tag(tcc_ir_op_get_src1(ir, q)) != IROP_TAG_SYMREF)
    return 0;
  struct Sym *s = tcc_ir_op_src1_sym(ir, q);
  if (!s)
    return 0;
  const char *name = get_tok_str(s->v, NULL);
  return !strcmp(name, "__tcc_dmb") || tcc_is_inline_machine_call(name);
}

int tcc_ir_call_saves_lr_itself(const TCCIRState *ir, const IRQuadCompact *q)
{
  return (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && TCC_OPT(tcc_state, optimize) >= 1 &&
         !TCC_OPT(tcc_state, optimize_size) && !tcc_ir_opt_pass_disabled("codegen:noreturn_lr_push") && tcc_ir_callee_is_noreturn(tcc_ir_op_src1_sym(ir, q));
}

IROperand tcc_ir_get_src2(const TCCIRState *ir, int index)
{
  IRQuadCompact *q = &ir->compact_instructions[index];
  if (!irop_config[q->op].has_src2)
    return IROP_NONE;
  int off = irop_config[q->op].has_dest + irop_config[q->op].has_src1;
  if (q->operand_base + off >= (uint32_t)ir->iroperand_pool_count)
    return IROP_NONE;
  return ir->iroperand_pool[q->operand_base + off];
}

IROperand tcc_ir_op_get_scale(const TCCIRState *ir, const IRQuadCompact *q)
{
  /* Scale is at operand_base + 3 (after dest, base/src1, index/src2) */
  int scale_idx = q->operand_base + 3;
  if (scale_idx >= 0 && scale_idx < ir->iroperand_pool_count)
    return ir->iroperand_pool[scale_idx];
  return IROP_NONE;
}

IROperand tcc_ir_op_get_accum(const TCCIRState *ir, const IRQuadCompact *q)
{
  /* Accumulator is at operand_base + 3 (after dest, src1, src2) */
  int accum_idx = q->operand_base + 3;
  if (accum_idx >= 0 && accum_idx < ir->iroperand_pool_count)
    return ir->iroperand_pool[accum_idx];
  return IROP_NONE;
}

int32_t tcc_ir_op_accum_vreg(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_get_vreg(tcc_ir_op_get_accum(ir, q));
}

void tcc_ir_op_set_accum(TCCIRState *ir, IRQuadCompact *q, IROperand op)
{
  int accum_idx = q->operand_base + 3;
  if (accum_idx >= 0 && accum_idx < ir->iroperand_pool_count)
    ir->iroperand_pool[accum_idx] = op;
}

IROperand tcc_ir_op_get_cond(const TCCIRState *ir, const IRQuadCompact *q)
{
  int cond_idx = q->operand_base + 3;
  if (cond_idx >= 0 && cond_idx < ir->iroperand_pool_count)
    return ir->iroperand_pool[cond_idx];
  return IROP_NONE;
}

int64_t tcc_ir_op_cond_imm(const TCCIRState *ir, const IRQuadCompact *q)
{
  return irop_get_imm64_ex(ir, tcc_ir_op_get_cond(ir, q));
}

void tcc_ir_op_set_dest(TCCIRState *ir, const IRQuadCompact *q, IROperand irop)
{
  if (!irop_config[q->op].has_dest)
    return;
  ir->iroperand_pool[q->operand_base] = irop;
}

void tcc_ir_set_dest(TCCIRState *ir, int index, IROperand irop)
{
  IRQuadCompact *q = &ir->compact_instructions[index];
  if (!irop_config[q->op].has_dest)
    return;
  ir->iroperand_pool[q->operand_base] = irop;
}

void tcc_ir_op_set_src1(TCCIRState *ir, const IRQuadCompact *q, IROperand irop)
{
  if (!irop_config[q->op].has_src1)
    return;
  int off = irop_config[q->op].has_dest;
  ir->iroperand_pool[q->operand_base + off] = irop;
}

void tcc_ir_set_src1(TCCIRState *ir, int index, IROperand irop)
{
  IRQuadCompact *q = &ir->compact_instructions[index];
  if (!irop_config[q->op].has_src1)
    return;
  int off = irop_config[q->op].has_dest;
  /* A STORE_INDEXED / STORE_POSTINC derives its store width from the VALUE
   * (src1) operand's btype.  A value rewrite (e.g. copy-propagation forwarding
   * a wider temp into a char/short bitfield store) must not widen it — that
   * would turn a byte/half store into a word store and clobber adjacent memory.
   * Preserve the existing narrow access width. */
  if (q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC) {
    uint8_t old_bt = ir->iroperand_pool[q->operand_base + off].btype;
    if ((old_bt == IROP_BTYPE_INT8 || old_bt == IROP_BTYPE_INT16) &&
        irop.btype == IROP_BTYPE_INT32)
      irop.btype = old_bt;
  }
  ir->iroperand_pool[q->operand_base + off] = irop;
}

void tcc_ir_op_set_src2(TCCIRState *ir, const IRQuadCompact *q, IROperand irop)
{
  if (!irop_config[q->op].has_src2)
    return;
  int off = irop_config[q->op].has_dest + irop_config[q->op].has_src1;
  ir->iroperand_pool[q->operand_base + off] = irop;
}

void tcc_ir_set_src2(TCCIRState *ir, int index, IROperand irop)
{
  IRQuadCompact *q = &ir->compact_instructions[index];
  if (!irop_config[q->op].has_src2)
    return;
  int off = irop_config[q->op].has_dest + irop_config[q->op].has_src1;
#ifdef CONFIG_TCC_DEBUG
  /* Tripwire: src2 with a barrel-shift annotation means the real RHS is
   * (src2 SHIFT #n).  Substituting an immediate folds the UN-shifted value
   * (no imm-with-shift encoding exists, and binop folds ignore the side
   * table).  A pass that wants this must clear the annotation first. */
  {
    IROperand old = ir->iroperand_pool[q->operand_base + off];
    if (tcc_ir_barrel_shift_at(ir, q) && irop_is_immediate(irop) &&
        !irop_is_immediate(old)) {
      fprintf(stderr, "compiler_error: immediate substituted into "
                      "barrel-shift-annotated src2 (instr %d)\n", index);
      abort();
    }
  }
#endif
  ir->iroperand_pool[q->operand_base + off] = irop;
}

void tcc_ir_set_dest_none(TCCIRState *ir, int index)
{
  tcc_ir_set_dest(ir, index, IROP_NONE);
}

void tcc_ir_set_src1_none(TCCIRState *ir, int index)
{
  tcc_ir_set_src1(ir, index, IROP_NONE);
}

void tcc_ir_set_src2_none(TCCIRState *ir, int index)
{
  tcc_ir_set_src2(ir, index, IROP_NONE);
}

void tcc_ir_op_set_src1_none(TCCIRState *ir, const IRQuadCompact *q)
{
  tcc_ir_op_set_src1(ir, q, IROP_NONE);
}

void tcc_ir_op_set_src2_none(TCCIRState *ir, const IRQuadCompact *q)
{
  tcc_ir_op_set_src2(ir, q, IROP_NONE);
}

void tcc_ir_set_dest_imm32(TCCIRState *ir, int index, int32_t val, int btype)
{
  tcc_ir_set_dest(ir, index, irop_make_imm32(-1, val, btype));
}

void tcc_ir_set_src1_imm32(TCCIRState *ir, int index, int32_t val, int btype)
{
  tcc_ir_set_src1(ir, index, irop_make_imm32(-1, val, btype));
}

void tcc_ir_set_src2_imm32(TCCIRState *ir, int index, int32_t val, int btype)
{
  tcc_ir_set_src2(ir, index, irop_make_imm32(-1, val, btype));
}

void tcc_ir_op_set_dest_imm32(TCCIRState *ir, const IRQuadCompact *q, int32_t val, int btype)
{
  tcc_ir_op_set_dest(ir, q, irop_make_imm32(-1, val, btype));
}

/* ---------------------------------------------------------------------
 * Out-of-line definitions for the helpers declared in tccir_operand.h.
 *
 * These were `static inline` in the header.  tcc does not inline them --
 * every call site in the linked image is a `bl` -- so each including TU
 * was getting its own identical out-of-line copy: 179 copies of
 * tcc_ir_op_get_src1 alone.  One definition here costs nothing at the
 * call sites and removes the duplication.
 * ------------------------------------------------------------------- */

int irop_is_neg_vreg(const IROperand op)
{
  if (IROP_W_IS_NONE(op.vr))
    return 0; /* IROP_NONE, not a negative vreg */
  return op.vreg_type == TCCIR_VREG_TYPE_NEG && (op.position & IROP_NEG_VREG_SENTINEL) == IROP_NEG_VREG_SENTINEL;
}

int irop_has_no_vreg(const IROperand op)
{
  return irop_get_vreg(op) == -1;
}

int (irop_get_tag)(const IROperand op)
{
  return irop_get_tag_w(op.vr);
}

int (irop_get_btype)(const IROperand op)
{
  return irop_get_btype_w(op.vr);
}

int irop_btype_select_lowerable(int btype)
{
  return btype == IROP_BTYPE_INT32 || btype == IROP_BTYPE_INT8 ||
         btype == IROP_BTYPE_INT16;
}

int irop_is_64bit_w(int32_t w)
{
  IROperand op = {.vr = w};
  int btype = irop_get_btype(op);
  return btype == IROP_BTYPE_INT64 || btype == IROP_BTYPE_FLOAT64;
}

int (irop_is_64bit)(const IROperand op)
{
  return irop_is_64bit_w(op.vr);
}

int irop_needs_pair_w(int32_t w)
{
  IROperand op = {.vr = w};
  if (op.is_complex)
    return 1;
  int btype = irop_get_btype(op);
  return btype == IROP_BTYPE_INT64 || btype == IROP_BTYPE_FLOAT64;
}

int (irop_needs_pair)(const IROperand op)
{
  return irop_needs_pair_w(op.vr);
}

int irop_is_immediate_w(int32_t w)
{
  IROperand op = {.vr = w};
  int tag = irop_get_tag(op);
  /* An LVALUE immediate is an absolute ADDRESS to read through, never a
   * constant value: `*(volatile unsigned *)0x40000000` reaches the optimizer
   * as an IMM32 operand with is_lval set, exactly the way a global deref
   * reaches it as an lvalue SYMREF.  Answering "yes, a constant" for it let
   * every folder substitute the address for the loaded word (`REG & 1` folded
   * to `0x40000000 & 1`), which is the MMIO register idiom mis-compiled. */
  if (op.is_lval)
    return 0;
  return tag == IROP_TAG_IMM32 || tag == IROP_TAG_F32 || tag == IROP_TAG_I64 || tag == IROP_TAG_F64;
}

int (irop_is_immediate)(const IROperand op)
{
  return irop_is_immediate_w(op.vr);
}

int irop_is_lval_imm_addr(const IROperand op)
{
  int tag = irop_get_tag(op);
  return op.is_lval && !irop_is_sym(op) &&
         (tag == IROP_TAG_IMM32 || tag == IROP_TAG_I64);
}

int irop_is_plain_imm(const IROperand op)
{
  return irop_is_immediate(op) && !irop_is_sym(op) && !op.is_lval;
}

int64_t irop_get_imm64_ex(const struct TCCIRState *ir, IROperand op)
{
  int tag = irop_get_tag(op);
  switch (tag)
  {
  case IROP_TAG_IMM32:
    /* Sign-extend 32-bit immediate to 64-bit */
    return (int64_t)op.u.imm32;
  case IROP_TAG_STACKOFF:
    /* For STRUCT types, offset is stored directly in aux_data; otherwise in imm32 */
    if (op.btype == IROP_BTYPE_STRUCT)
      return (int64_t)((int32_t)op.u.s.aux_data);
    return (int64_t)op.u.imm32;
  case IROP_TAG_I64:
    /* Look up in pool */
    if (ir)
    {
      int64_t *p = tcc_ir_pool_get_i64_ptr(ir, op.u.pool_idx);
      if (p)
        return *p;
    }
    return 0;
  case IROP_TAG_F32:
    /* Treat float bits as unsigned 32-bit */
    return (int64_t)(uint32_t)op.u.f32_bits;
  case IROP_TAG_F64:
    /* Look up in pool and return raw bits */
    if (ir)
    {
      uint64_t *p = tcc_ir_pool_get_f64_ptr(ir, op.u.pool_idx);
      if (p)
        return (int64_t)*p;
    }
    return 0;
  default:
    return 0;
  }
}

struct Sym *irop_get_sym_ex(const struct TCCIRState *ir, IROperand op)
{
  if (irop_get_tag(op) != IROP_TAG_SYMREF)
    return NULL;
  if (!ir)
    return NULL;
  /* For STRUCT types, symref index is in aux_data */
  uint32_t idx = (op.btype == IROP_BTYPE_STRUCT) ? (uint32_t)(uint16_t)op.u.s.aux_data : op.u.pool_idx;
  IRPoolSymref *entry = tcc_ir_pool_get_symref_ptr(ir, idx);
  return entry ? entry->sym : NULL;
}

IRPoolSymref *irop_get_symref_ex(const struct TCCIRState *ir, IROperand op)
{
  if (irop_get_tag(op) != IROP_TAG_SYMREF)
    return NULL;
  if (!ir)
    return NULL;
  /* For STRUCT types, symref index is in aux_data */
  uint32_t idx = (op.btype == IROP_BTYPE_STRUCT) ? (uint32_t)(uint16_t)op.u.s.aux_data : op.u.pool_idx;
  return tcc_ir_pool_get_symref_ptr(ir, idx);
}

/* inlined in the header for non-tcc builds; see TCC_IROP_INLINE_ACCESSORS */
#ifndef TCC_IROP_INLINE_ACCESSORS
int32_t irop_get_vreg_w(int32_t w)
{
  /* Masks, not the bit-fields: this is one instruction in nine of a compile on the
   * device.  Type 0 (bits 28-31) is an operand with no vreg.  Type 0xF is IROP_NONE
   * (-1), or a negative vreg when the position bits hold the sentinel: idx 0 -> -1,
   * idx 1 -> -2, as irop_set_vreg encodes neg_idx = (-vreg) - 1. */
  const uint32_t type = (uint32_t)w >> TCCIR_VREG_TYPE_SHIFT, position = (uint32_t)w & TCCIR_VREG_POSITION_MASK;
  if (type == 0)
    return -1;
  if (type == TCCIR_VREG_TYPE_NEG)
  {
    if (IROP_W_IS_NONE(w))
      return -1;
    if ((position & IROP_NEG_VREG_SENTINEL) == IROP_NEG_VREG_SENTINEL)
      return ~(int32_t)(position & 0xF);
  }
  return (int32_t)((type << TCCIR_VREG_TYPE_SHIFT) | position);
}

int32_t (irop_get_vreg)(const IROperand op)
{
  return irop_get_vreg_w(op.vr);
}
#endif

void irop_init_phys_regs(IROperand *op)
{
  op->is_unsigned = 0;
  op->is_param = 0;
  op->aux = 0;
#if !TCC_IR_SMALL_QUAD
  /* The constructors start from an uninitialised IROperand and zero only the
   * word, so the two spare bits of the cross's flag byte (where is_static and
   * is_sym lived until the 8-byte layout) were stack garbage: two equal `#0`
   * immediates compared unequal byte for byte in dup_diamond, and the second
   * capacity guard of bug_hash_map_capacity_guard survived or not with the
   * include path.  Every operand reads alike in both layouts only if these
   * bits are clear. */
  op->ldbl = 0;
#endif
}

void irop_set_vreg(IROperand *op, int32_t vreg)
{
  if (vreg < 0)
  {
    /* Encode small negative: -1 -> idx 0, -2 -> idx 1, etc. */
    int neg_idx = (int)(-vreg - 1);
    if (neg_idx > 15)
      neg_idx = 15; /* Clamp to 4 bits */
    /* Sentinel in upper bits, neg index in lower 4 bits */
    op->position = IROP_NEG_VREG_SENTINEL | (neg_idx & 0xF);
    op->vreg_type = TCCIR_VREG_TYPE_NEG;
  }
  else
  {
    op->position = vreg & TCCIR_VREG_POSITION_MASK;
    op->vreg_type = (uint32_t)vreg >> TCCIR_VREG_TYPE_SHIFT;
  }
}

IROperand irop_make_none(void)
{
  IROperand op;
  op.vr = IROP_NONE_WORD;
  op.u.imm32 = 0;
  irop_init_phys_regs(&op);
  return op;
}

IROperand irop_make_vreg(int32_t vreg, int btype)
{
  IROperand op;
  op.vr = 0; /* clear all bits first */
  irop_set_vreg(&op, vreg);
  op.tag = IROP_TAG_VREG;
  op.is_lval = 0;
  op.btype = btype;
  op.u.imm32 = 0;
  irop_init_phys_regs(&op);
  return op;
}

IROperand irop_make_imm32(int32_t vreg, int32_t val, int btype)
{
  IROperand op;
  op.vr = 0;
  irop_set_vreg(&op, vreg);
  op.tag = IROP_TAG_IMM32;
  op.is_lval = 0;
  op.btype = btype;
  op.u.imm32 = val;
  irop_init_phys_regs(&op);
  return op;
}

IROperand irop_make_stackoff(int32_t vreg, int32_t offset, int is_lval, int is_param_flag, int btype)
{
  IROperand op;
  op.vr = 0;
  irop_set_vreg(&op, vreg);
  op.tag = IROP_TAG_STACKOFF;
  op.is_lval = is_lval;
  op.btype = btype;
  op.u.imm32 = offset;
  irop_init_phys_regs(&op);
  op.is_param = is_param_flag; /* Set AFTER irop_init_phys_regs to avoid being overwritten */
  return op;
}

IROperand irop_make_f32(int32_t vreg, uint32_t bits)
{
  IROperand op;
  op.vr = 0;
  irop_set_vreg(&op, vreg);
  op.tag = IROP_TAG_F32;
  op.is_lval = 0;
  op.btype = IROP_BTYPE_FLOAT32;
  op.u.f32_bits = bits;
  irop_init_phys_regs(&op);
  return op;
}

IROperand irop_make_i64(int32_t vreg, uint32_t pool_idx, int btype)
{
  IROperand op;
  op.vr = 0;
  irop_set_vreg(&op, vreg);
  op.tag = IROP_TAG_I64;
  op.is_lval = 0;
  op.btype = btype;
  op.u.pool_idx = pool_idx;
  irop_init_phys_regs(&op);
  return op;
}

IROperand irop_make_f64(int32_t vreg, uint32_t pool_idx)
{
  IROperand op;
  op.vr = 0;
  irop_set_vreg(&op, vreg);
  op.tag = IROP_TAG_F64;
  op.is_lval = 0;
  op.btype = IROP_BTYPE_FLOAT64;
  op.u.pool_idx = pool_idx;
  irop_init_phys_regs(&op);
  return op;
}

IROperand irop_make_symref(int32_t vreg, uint32_t pool_idx, int is_lval, int btype)
{
  IROperand op;
  op.vr = 0;
  irop_set_vreg(&op, vreg);
  op.tag = IROP_TAG_SYMREF;
  op.is_lval = is_lval;
  op.btype = btype;
  op.u.pool_idx = pool_idx;
  irop_init_phys_regs(&op);
  return op;
}

int (irop_is_none)(const IROperand op)
{
  return irop_is_none_w(op.vr);
}

int irop_has_vreg_w(int32_t w)
{
  IROperand op = {.vr = w};
  /* Has vreg if not IROP_NONE and not the negative vreg sentinel returning -1 specifically for "no vreg" */
  int vreg = irop_get_vreg(op);
  return vreg >= 0 || (vreg < -1); /* -2, -3, etc. are temp locals - they DO have a vreg */
}

int (irop_has_vreg)(const IROperand op)
{
  return irop_has_vreg_w(op.vr);
}

int32_t irop_get_stack_offset(const IROperand op)
{
  if (op.btype == IROP_BTYPE_STRUCT)
    return (int32_t)op.u.s.aux_data; /* Stored directly */
  return op.u.imm32;
}

IROperand irop_retype_scalar(IROperand op, int btype)
{
  int tag;
  if (op.btype != IROP_BTYPE_STRUCT || btype == IROP_BTYPE_STRUCT)
  {
    op.btype = btype;
    return op;
  }
  tag = irop_get_tag(op);
  if (tag == IROP_TAG_STACKOFF || tag == IROP_TAG_IMM32)
    op.u.imm32 = (int32_t)op.u.s.aux_data; /* signed payload */
  else if (tag == IROP_TAG_SYMREF || tag == IROP_TAG_I64)
    op.u.pool_idx = (uint16_t)op.u.s.aux_data; /* unsigned pool index */
  else
    op.u.imm32 = 0; /* pure vreg: the CType index was the only payload */
  op.btype = btype;
  return op;
}

int32_t irop_get_imm32(const IROperand op)
{
#if PTR_SIZE == 8
  /* LP64: long and pointer constants are I64 operands (pooled), which the
   * passes read through here as a small immediate (an address offset, a
   * shift count) -- the pool index they used to get was a wrong value. */
  if (irop_get_tag(op) == IROP_TAG_I64 && tcc_state && tcc_state->ir)
  {
    int64_t *p = tcc_ir_pool_get_i64_ptr(tcc_state->ir, op.u.pool_idx);
    if (p)
      return (int32_t)*p;
  }
#endif
  return op.u.imm32;
}

uint32_t irop_get_pool_idx(const IROperand op)
{
  return op.u.pool_idx;
}

int irop_op_is_lval_w(int32_t w)
{
  IROperand op = {.vr = w};
  if (irop_get_tag(op) == IROP_TAG_NONE)
    return 0;
  return op.is_lval;
}

int (irop_op_is_lval)(const IROperand op)
{
  return irop_op_is_lval_w(op.vr);
}

int irop_op_is_local(const IROperand op)
{
  if (irop_get_tag(op) == IROP_TAG_NONE)
    return 0;
  return irop_is_local(op);
}

int irop_op_is_llocal(const IROperand op)
{
  if (irop_get_tag(op) == IROP_TAG_NONE)
    return 0;
  return irop_is_llocal(op);
}

int irop_op_is_const(const IROperand op)
{
  if (irop_get_tag(op) == IROP_TAG_NONE)
    return 0;
  return irop_is_const(op);
}

#ifndef TCC_IROP_INLINE_ACCESSORS
int irop_is_vreg_value_w(int32_t w)
{
  IROperand op = {.vr = w};
  if (irop_get_vreg(op) < 0 || irop_is_llocal(op))
    return 0;
  int tag = irop_get_tag(op);
  if (tag == IROP_TAG_VREG)
    return !op.is_lval;
  return tag == IROP_TAG_STACKOFF && irop_is_local(op) && op.is_lval;
}

int irop_dest_defines_vreg_w(int32_t w)
{
  IROperand d = {.vr = w};
  if (irop_get_vreg(d) < 0)
    return 0;
  int tag = irop_get_tag(d);
  if (tag == IROP_TAG_VREG)
    return !d.is_lval;
  if (tag == IROP_TAG_STACKOFF)
    return d.is_lval && !irop_is_llocal(d);
  return 0;
}
#endif
