/* x86_64 backend (docs/plans/x86_64_target.md).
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

/* SSE2: every float/double operation is inline (cvtsi2sd, cvttsd2si, ...,
 * 64-bit integer conversions included).  FP_DOUBLE_IMPL_VFP is the "doubles in
 * FP registers" lowering; the name is ARM's.  fminmax stays off (minss/maxss
 * are not IEEE fmin/fmax on NaN and -0). */
static const FloatingPointConfig x86_64_sse2_fpu_config = {
    .reg_size = 8,
    .reg_count = 16,
    .stack_align = 16,
    .has_fadd = 1, .has_fsub = 1, .has_fmul = 1, .has_fdiv = 1, .has_fcmp = 1,
    .has_ftof = 1, .has_itof = 1, .has_ftod = 1, .has_ftoi = 1,
    .has_dadd = 1, .has_dsub = 1, .has_dmul = 1, .has_ddiv = 1, .has_dcmp = 1,
    .has_dtof = 1, .has_itod = 1, .has_dtoi = 1,
    .has_ltod = 1, .has_ltof = 1, .has_dtol = 1, .has_ftol = 1,
    .has_fneg = 1, .has_dneg = 1,
    .double_impl = FP_DOUBLE_IMPL_VFP,
};

ArchitectureConfig architecture_config = {
    .fpu = &x86_64_sse2_fpu_config,
    .pointer_size = 8,
    .stack_align = 16,
    .reg_size = 8,
    .parameter_registers = 6, /* rdi rsi rdx rcx r8 r9 */
    .static_chain_reg = TREG_R10,
    .int_reg_count = 16,
    .fp_reg_count = 16,
    .has_fpu = 1,
    .default_align = 8,
    .march_name = "x86-64",
};

/* Predefined macros of the target (NUL-separated, as the ARM table). */
ST_DATA const char *const target_machine_defs = "__x86_64__\0"
                                                "__x86_64\0"
                                                "__amd64__\0"
                                                "__amd64\0";

ST_DATA const int reg_classes[NB_REGS] = {
    [TREG_RAX] = RC_INT | RC_RAX, [TREG_RCX] = RC_INT, [TREG_RDX] = RC_INT | RC_RDX,
    [TREG_RSP] = RC_FLOAT | RC_XMM0, /* REG_FRET's tag */
    [TREG_RSI] = RC_INT,          [TREG_RDI] = RC_INT, [TREG_R8] = RC_INT,
    [TREG_R9] = RC_INT,           [TREG_R10] = RC_INT, [TREG_R11] = RC_INT,
};

int g_debug_current_op = -1;

/* Size of the per-register tables the IR keeps (indexed by TREG_*): every GPR
 * number, rsp/rbp included -- RegAllocTarget says which are allocatable. */
ST_FUNC int tcc_gen_machine_number_of_registers(void)
{
  return 16;
}

/* ---- SysV aggregate classification ------------------------------------- */

enum
{
  X86C_NONE,
  X86C_INT,
  X86C_SSE,
  X86C_MEM
};

static int x86c_merge(int a, int b)
{
  if (a == b || b == X86C_NONE)
    return a;
  if (a == X86C_NONE)
    return b;
  if (a == X86C_MEM || b == X86C_MEM)
    return X86C_MEM;
  return (a == X86C_INT || b == X86C_INT) ? X86C_INT : X86C_SSE;
}

/* Class SSE: a half's or bf16's 16 bits too */
int x86_64_type_is_sse(int t)
{
  const int bt = t & VT_BTYPE;
  return is_float(t) || bt == VT_HALF || bt == VT_BF16;
}

static void x86c_mark(int *cls, int start, int len, int c, int limit)
{
  for (int e = start / 8; e < 2 && e * 8 < start + len && e * 8 < limit; e++)
    cls[e] = x86c_merge(cls[e], c);
}

/* Classes of the eightbytes that `t` at byte `off` covers (psABI 3.2.3). */
static void x86c_classify(CType *t, int off, int *cls, int limit)
{
  int align;
  const int size = type_size(t, &align);
  if (size <= 0)
    return;
  if ((t->t & VT_BTYPE) == VT_STRUCT)
  {
    for (Sym *f = sym_first(t->ref); f; f = f->next) /* a member list may be spilled */
    {
      if (f->type.t & VT_BITFIELD)
      {
        int falign;
        CType unit = f->type;
        unit.t &= ~VT_STRUCT_MASK;
        x86c_mark(cls, off + f->c, type_size(&unit, &falign), X86C_INT, limit);
        continue;
      }
      x86c_classify(&f->type, off + f->c, cls, limit);
    }
    return;
  }
  if (t->t & VT_ARRAY)
  {
    int ealign;
    CType *elem = &t->ref->type;
    const int esize = type_size(elem, &ealign);
    for (int k = 0; esize > 0 && k < size / esize; k++)
      x86c_classify(elem, off + k * esize, cls, limit);
    return;
  }
  if (align > 0 && off % align)
  {
    x86c_mark(cls, off, size, X86C_MEM, limit);
    return;
  }
  x86c_mark(cls, off, size, x86_64_type_is_sse(t->t) ? X86C_SSE : X86C_INT, limit);
}

/* A struct or union of at most 16 bytes that SysV passes in registers: the
 * number of its eightbytes (1 or 2), *sse_mask bit e set when eightbyte e is
 * SSE (an xmm register), clear when INTEGER (a GPR).  0: it goes to memory. */
int x86_64_struct_eightbytes(CType *t, int *sse_mask)
{
  int align, cls[2] = {X86C_NONE, X86C_NONE};
  const int size = type_size(t, &align);
  *sse_mask = 0;
  if (size <= 0 || size > 16)
    return 0;
  x86c_classify(t, 0, cls, size);
  const int n = (size + 7) / 8;
  for (int e = 0; e < n; e++)
  {
    if (cls[e] == X86C_MEM)
      return 0;
    if (cls[e] == X86C_SSE)
      *sse_mask |= 1 << e;
  }
  return n;
}

/* SysV argument classification: INTEGER scalars take the next of the six
 * argument GPRs (reg_base = the register: rdi rsi rdx rcx r8 r9), float/double
 * the next of xmm0-7 (TCC_ABI_LOC_VFP_REG, reg_base = xmm#), the rest an
 * 8-byte-aligned stack slot.
 *
 * A struct of at most 16 bytes the desc says is register class (hfa_count =
 * eightbytes, hfa_base = SSE mask: x86_64_struct_eightbytes) takes one
 * register per eightbyte when they are all free, else goes whole to the
 * stack: TCC_ABI_LOC_REG, reg_count = eightbytes, and eightbyte e's register
 * in byte e of stack_size (X86_LOC_EB_*). */
TCCAbiArgLoc tcc_abi_classify_argument(TCCAbiCallLayout *layout, int arg_index, const TCCAbiArgDesc *arg_desc)
{
  static const uint8_t gpr[6] = {TREG_RDI, TREG_RSI, TREG_RDX, TREG_RCX, TREG_R8, TREG_R9};
  TCCAbiArgLoc loc = {0};
  (void)arg_index;
  loc.size = arg_desc->size;
  if (arg_desc->kind == TCC_ABI_ARG_STRUCT_BYVAL && arg_desc->hfa_count > 0)
  {
    const int n = arg_desc->hfa_count;
    const int nsse = (arg_desc->hfa_base & 1) + (n > 1 && (arg_desc->hfa_base & 2));
    if (layout->next_reg + (n - nsse) <= 6 && layout->vfp_used + nsse <= 8)
    {
      loc.kind = TCC_ABI_LOC_REG;
      loc.reg_count = (uint8_t)n;
      for (int e = 0; e < n; e++)
      {
        const int sse = (arg_desc->hfa_base >> e) & 1;
        const int r = sse ? layout->vfp_used++ : gpr[layout->next_reg++];
        loc.stack_size |= (uint32_t)((sse ? X86_LOC_EB_SSE : 0) | r) << (8 * e);
      }
      loc.reg_base = (uint8_t)(loc.stack_size & X86_LOC_EB_REG);
      layout->stack_size = tcc_abi_align_up_int(layout->next_stack_off, 16);
      return loc;
    }
  }
  if (arg_desc->kind != TCC_ABI_ARG_STRUCT_BYVAL && arg_desc->is_float && layout->vfp_used < 8)
  {
    loc.kind = TCC_ABI_LOC_VFP_REG;
    loc.reg_base = (uint8_t)layout->vfp_used++;
    loc.reg_count = 1;
  }
  else if (arg_desc->kind != TCC_ABI_ARG_STRUCT_BYVAL && !arg_desc->is_float && layout->next_reg < 6)
  {
    loc.kind = TCC_ABI_LOC_REG;
    loc.reg_base = gpr[layout->next_reg++]; /* the physical register: params.c homes it from there */
    loc.reg_count = 1;
  }
  else
  {
    int align = arg_desc->alignment > 8 ? arg_desc->alignment : 8;
    layout->next_stack_off = tcc_abi_align_up_int(layout->next_stack_off, align);
    loc.kind = TCC_ABI_LOC_STACK;
    loc.stack_off = layout->next_stack_off;
    loc.stack_size = (uint32_t)tcc_abi_align_up_int((int)arg_desc->size, 8);
    layout->next_stack_off += (int32_t)loc.stack_size;
  }
  layout->stack_size = tcc_abi_align_up_int(layout->next_stack_off, 16);
  return loc;
}

/* ---- ABI queries (SysV) ------------------------------------------------- */

/* No homogeneous-FP-aggregate rule in SysV (that is AAPCS-VFP). */
ST_FUNC int gfunc_hfa(CType *type, int *base_size)
{
  (void)type;
  *base_size = 8;
  return 0;
}

/* A 9-16 byte struct SysV returns in two registers (rax/rdx for INTEGER
 * eightbytes, xmm0/xmm1 for SSE ones, in order).  The IR keeps a result
 * buffer, as for ARM's hard-float s0-s7 results: the callee's exit loads the
 * registers from it (__tcc_vfp_ret_ld), the caller stores them into its
 * buffer right after the call (__tcc_vfp_ret_st); x86_64-gen.c expands both.
 * The "word count" carries what they need: X86_RET2_* below. */
ST_FUNC int gfunc_sret_vfp_words(CType *vt, int variadic)
{
  int align, sse_mask;
  const int size = type_size(vt, &align);
  (void)variadic;
  if ((vt->t & VT_COMPLEX) && TYPE_IS_X87_LDOUBLE(vt->t))
    return X86_RET2_FLAG | X86_RET_X87;
  if ((vt->t & VT_COMPLEX) && (vt->t & VT_BTYPE) != VT_STRUCT && size == 16)
    /* _Complex double: xmm0, xmm1; an integer complex: rax, rdx */
    return X86_RET2_FLAG | ((is_float(vt->t) ? 3 : 0) << X86_RET2_SSE_SHIFT) | (size - 1);
  if ((vt->t & VT_BTYPE) != VT_STRUCT || size <= 8 || size > 16 || x86_64_struct_eightbytes(vt, &sse_mask) != 2)
    return 0;
  return X86_RET2_FLAG | (sse_mask << X86_RET2_SSE_SHIFT) | (size - 1);
}

/* Struct/complex return.  Up to 8 bytes in one register: xmm0 when SysV
 * classes the eightbyte SSE (moved as a float / double: its raw bits), rax
 * otherwise; the rest through the hidden pointer (rdi).  TODO (plan step 4):
 * 9-16 bytes per eightbyte in rax/rdx/xmm0/xmm1. */
ST_FUNC int gfunc_sret(CType *vt, int variadic, CType *ret, int *ret_align, int *regsize)
{
  int align, sse_mask = 0;
  const int size = type_size(vt, &align);
  (void)variadic;
  if (size > 0 && size <= 8)
  {
    if ((vt->t & VT_BTYPE) == VT_STRUCT && !x86_64_struct_eightbytes(vt, &sse_mask))
      return 0; /* MEMORY class (an unaligned field) */
    if ((vt->t & VT_COMPLEX) && x86_64_type_is_sse(vt->t))
      sse_mask = 1; /* _Complex float, _Complex _Float16: xmm0 (an integer complex: rax) */
    *ret_align = 8;
    *regsize = 8;
    ret->ref = NULL;
    ret->t = !(sse_mask & 1) ? VT_LLONG : size <= 4 ? VT_FLOAT : VT_DOUBLE;
    /* A _Complex char/short stays packed in its register (call.c), read as
     * an int, as ARM's gfunc_sret has it. */
    if ((vt->t & VT_COMPLEX) && !(sse_mask & 1) && size <= 4)
      ret->t = VT_INT;
    return 1;
  }
  return 0;
}

ST_FUNC int gfunc_sret_fn(Sym *fsym, CType *vt, int variadic, CType *ret, int *ret_align, int *regsize)
{
  (void)fsym;
  return gfunc_sret(vt, variadic, ret, ret_align, regsize);
}

/* The ARM r0:r1 register-pair return of small structs; SysV has its own rule
 * (gfunc_sret). */
ST_FUNC int gfunc_regpair_ret(Sym *fsym)
{
  (void)fsym;
  return 0;
}

/* clz/rbit/rev: rbit has no x86 counterpart; helpers until the backend picks
 * lzcnt/bswap. */
ST_FUNC int tcc_machine_has_bit_ops(void)
{
  return 0;
}

ST_FUNC int tcc_machine_has_unaligned_words(void)
{
  return 1;
}

ST_FUNC int tcc_machine_has_umaal(void)
{
  return 0;
}

bool tcc_target_has(tcc_target_cap cap)
{
  switch (cap)
  {
  case TCC_CAP_HW_DIVIDE:
  case TCC_CAP_HW_FP_SP:
  case TCC_CAP_HW_FP_DP:
  case TCC_CAP_MOVE_IMM_WIDE:
    return true;
  default:
    return false;
  }
}

/* ---- frontend entry points that only emit IR ---------------------------- */

/* Computed goto: `goto *p` (the same IR as the ARM backend's ggoto). */
void ggoto(void)
{
  SValue target = *vtop;
  tcc_ir_put(tcc_state->ir, TCCIR_OP_IJUMP, &target, NULL, NULL);
  vtop--;
}

/* Library calls for the FP operations x86_64_sse2_fpu_config does not inline:
 * only fmin/fmax (minss/maxss differ from IEEE on NaN and -0). */
ST_FUNC const char *tcc_get_abi_softcall_name(SValue *src1, SValue *src2, SValue *dest, TccIrOp op)
{
  const int bt = src1->type.t & VT_BTYPE;
  (void)src2;
  (void)dest;
  switch (op)
  {
  case TCCIR_OP_FMIN:
    return bt == VT_LDOUBLE ? "fminl" : bt == VT_DOUBLE ? "fmin" : "fminf";
  case TCCIR_OP_FMAX:
    return bt == VT_LDOUBLE ? "fmaxl" : bt == VT_DOUBLE ? "fmax" : "fmaxf";
  default:
    tcc_error("internal: x86_64 has no soft-float call for IR op %d", (int)op);
    return NULL;
  }
}

/* ---- register allocation -------------------------------------------------- */

/* SysV: rax rcx rdx rsi rdi r8-r11 caller-saved; rbx r12-r15 callee-saved; rbp
 * the frame pointer (allocatable where no frame is needed); rsp never.  All
 * sixteen xmm registers are caller-saved. */
/* r10 and r11 are the code generator's scratch registers (x86_64-gen.c). */
static const int x86_64_caller_saved[] = {TREG_RAX, TREG_RCX, TREG_RDX, TREG_RSI, TREG_RDI, TREG_R8, TREG_R9};
static const int x86_64_callee_saved[] = {TREG_RBX, TREG_R12, TREG_R13, TREG_R14, TREG_R15};
/* xmm12-xmm15: the code generator's FP scratch (x86_64-gen.c; complex
 * multiplication holds all four components) */
static const int x86_64_fp_caller_saved[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};

static const RegAllocTarget x86_64_target = {
    .int_class =
        {
            .num_regs = 16,
            .caller_saved = x86_64_caller_saved,
            .num_caller_saved = 7,
            .callee_saved = x86_64_callee_saved,
            .num_callee_saved = 5,
            .pair_align = 0, /* 64-bit values take one register */
        },
    .fp_class =
        {
            .num_regs = 16,
            .caller_saved = x86_64_fp_caller_saved,
            .num_caller_saved = 12,
            .callee_saved = NULL,
            .num_callee_saved = 0,
            .pair_align = 0,
        },
    .param_regs = 6,
    .static_chain_reg = TREG_R10,
    .frame_pointer_reg = -1, /* rbp: always the frame pointer, never allocated */
    .rodata_anchor_reg = -1,
};

const RegAllocTarget *tcc_gen_machine_regalloc_target(void)
{
  return &x86_64_target;
}

/* The registers the allocator may hand out (the ARM backend sets its own in
 * arm_init): the GPRs above, never rsp, rbp or the r10/r11 scratch.  Left
 * at 0 the allocator had no register at all and every value lived in its
 * frame slot.  Floats and doubles get xmm registers (the FLOAT class). */
ST_FUNC void x86_64_init(TCCState *s)
{
  uint64_t map = 0;
  for (int i = 0; i < x86_64_target.int_class.num_caller_saved; i++)
    map |= 1ull << x86_64_target.int_class.caller_saved[i];
  for (int i = 0; i < x86_64_target.int_class.num_callee_saved; i++)
    map |= 1ull << x86_64_target.int_class.callee_saved[i];
  s->registers_map_for_allocator = map;
  s->registers_for_allocator = 16; /* register numbers below 16 */
  /* xmm0-11 (all caller-saved: an FP value live across a call is spilled);
   * xmm12-15 are the backend's FP scratch */
  s->float_registers_map_for_allocator = 0xFFF;
  s->float_registers_for_allocator = 12;
  s->parameters_registers = 6;
}
