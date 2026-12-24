/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2001-2004 Fabrice Bellard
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

/* call.c -- Function-call expression lowering.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"
#include "memory/vector.h"

/* A small_leaf body longer than this many token ints is not expanded into a
 * caller longer than INLINE_GIANT_CALLER_TOKENS: zig.c's register-bound giants
 * (Sema.analyzeBodyInner, 43k ints) fell off a frame cliff -- 26 KB to 70 KB --
 * from ~80 extra tiny expansions.  A cost rule, gcc's large-function growth
 * limit; the cliff itself is open (C_inlining.md F4).  zig.c -O2: -10M, -73 KB
 * against the leaf rescue alone. */
#define INLINE_GIANT_CALLER_TOKENS 32000
#define INLINE_GIANT_CALLER_CALLEE_TOKENS 60
/* A wrapper (gen_function: acyclic, one call) expands at most this many times
 * into one function: uncapped, zig.c grew 505 KB and one Sema giant's frame
 * passed 99 KB. */
#define INLINE_WRAPPER_PER_CALLER 2
/* Aggregate-return loops share this bound, including expansions inside wrappers. */

static int inline_into_giant_caller(Sym *fs, InlineFunc *fn)
{
  return fs->type.ref->f.func_small_leaf && tcc_state->inline_caller_len > INLINE_GIANT_CALLER_TOKENS &&
         fn->func_str->len > INLINE_GIANT_CALLER_CALLEE_TOKENS && !tcc_ir_opt_pass_disabled("inline:giant_caller");
}

static int inline_inside_wrapper(void)
{
  if (tcc_ir_opt_pass_disabled("inline:wrapper_dependencies"))
    return 0;
  for (int depth = 0; depth < tcc_state->inline_expansion_depth && depth < INLINE_NEST_MAX; depth++)
  {
    Sym *parent = tcc_state->inline_expansion_syms[depth];
    if (parent && parent->type.ref && parent->type.ref->f.func_inl_wrapper)
      return 1;
  }
  return 0;
}

/* A body the nested-inline budget does not count: one of at most
 * TINY_INLINE_TOKENS, or a small straight-line or small-loop leaf, whose
 * optimized body of a few ops -- not its tokens -- is what an expansion
 * duplicates; it inlines at every first-level site already.  Counted by
 * tokens, a 99-token bit_set.isSet stayed a call in the kernel's mremap page
 * scan once the scan's other expansions had spent the budget.  A wrapper
 * brings its callee along and still counts.  An aggregate-return loop
 * (inline:sret_loop) is bounded per caller instead: charged by its tokens as
 * well, ComponentIterator.init spent the budget peekNext needed inside the
 * kernel's get_file_header. */
static int inline_body_budget_free(Sym *fs, InlineFunc *fn)
{
  if (fn->func_str->len <= TINY_INLINE_TOKENS)
    return 1;
  return fs->type.ref->f.func_small_leaf && !fs->type.ref->f.func_inl_wrapper &&
         !tcc_ir_opt_pass_disabled("inline:small_leaf_budget");
}

/* Inside the expansion of a called-once or few-callers body: what it expands
 * again was counted where that body was first generated, and moves with it. */
static int inline_inside_moved_body(void)
{
  for (int depth = 0; depth < tcc_state->inline_expansion_depth && depth < INLINE_NEST_MAX; depth++)
  {
    Sym *parent = tcc_state->inline_expansion_syms[depth];
    if (parent && parent->type.ref &&
        (parent->type.ref->f.func_inl_few_callers || parent->type.ref->f.func_called_once))
      return 1;
  }
  return 0;
}

static int inline_wrapper_cap_hit(Sym *fs, InlineFunc *fn)
{
  if (!fs->type.ref->f.func_inl_sret_loop &&
      (!fs->type.ref->f.func_inl_wrapper || inline_inside_wrapper()))
    return 0;
  if (fn->caller_gen != tcc_state->inline_caller_gen)
  {
    fn->caller_gen = tcc_state->inline_caller_gen;
    fn->caller_count = 0;
  }
  return fn->caller_count >= INLINE_WRAPPER_PER_CALLER;
}

/* Emit an IR void function call with arguments from an SValue array.
 * args[0..argc-1] are the arguments. Does not push a result. */
void gen_ir_void_call_args(SValue *args, int argc, int func_tok)
{
  const int new_call_id = tcc_state->ir->next_call_id++;
  SValue param_num;
  svalue_init(&param_num);
  param_num.vr = -1;
  param_num.r = VT_CONST;

  for (int i = 0; i < argc; i++)
  {
    param_num.c.i = TCCIR_ENCODE_PARAM(new_call_id, i);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &args[i], &param_num, NULL);
  }

  vpush_helper_func(func_tok);

  SValue call_id_sv = tcc_ir_svalue_call_id_argc(new_call_id, argc);
  tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &vtop[0], &call_id_sv, NULL);
  --vtop;
}

/* Move a VFP-returned value (gfunc_sret_vfp_words) between s0..s(words-1)
 * and the buffer at *ptr: a call to __tcc_vfp_ret_ld (callee exit: buffer to
 * registers) or __tcc_vfp_ret_st (caller, right after the call: registers to
 * buffer), which the ARM backend emits as one VLDM/VSTM.  As calls, every
 * pass sees them read or write the buffer.  Returns the call id. */
ST_FUNC int gen_vfp_ret_transfer(const SValue *ptr, int words, int load)
{
  SValue args[2] = {*ptr};
  svalue_init(&args[1]);
  args[1].type.t = VT_INT;
  args[1].r = VT_CONST;
  args[1].vr = -1;
  args[1].c.i = words;
  const int call_id = tcc_state->ir->next_call_id;
  gen_ir_void_call_args(args, 2, tok_alloc_const(load ? "__tcc_vfp_ret_ld" : "__tcc_vfp_ret_st"));
  return call_id;
}

/* Extracted from unary_funcall() to reduce its stack frame size.
 * String/memory builtin optimizations (strlen, strcmp, strcpy, memcpy, etc.).
 * Keeping this in a separate noinline function prevents TCC from allocating
 * all these locals in unary_funcall()'s frame (TCC does not reuse stack
 * slots across scopes), saving ~2KB on the constrained RP2350 target.
 * Returns 1 if optimization was applied, 0 otherwise. */

/* NOP all FUNCPARAMVAL instructions belonging to call_id, or roll back the IR
 * stream to ir_idx_before_args if no params were emitted yet. */
void nop_or_rollback_call_params(int call_id, int ir_idx_before_first_param, int ir_idx_before_args)
{
  if (!tcc_state->ir)
    return;
  if (ir_idx_before_first_param >= 0)
  {
    int current_end = tcc_state->ir->next_instruction_index;
    for (int i = ir_idx_before_first_param; i < current_end; i++)
    {
      if (tcc_state->ir->compact_instructions[i].op == TCCIR_OP_FUNCPARAMVAL)
      {
        IROperand src2 = tcc_ir_get_src2(tcc_state->ir, i);
        int encoded_call_id = TCCIR_DECODE_CALL_ID((uint32_t)irop_get_imm64_ex(tcc_state->ir, src2));
        if (encoded_call_id == call_id)
          tcc_state->ir->compact_instructions[i].op = TCCIR_OP_NOP;
      }
    }
  }
  else
  {
    tcc_state->ir->next_instruction_index = ir_idx_before_args;
  }
}

/* A call folded or evaluated at compile time keeps the code that computed its
 * arguments -- `(n++, 4.0)` leaves a constant behind -- and loses its PARAMs,
 * the sret pointer emitted ahead of them included. */
static __attribute__((noinline)) void funcall_drop_folded_call(int call_id, int ir_idx_before_first_param,
                                                              int ir_idx_before_args, int sret_param_idx)
{
  if (!tcc_state->ir)
    return;
  if (sret_param_idx >= 0 && sret_param_idx < tcc_state->ir->next_instruction_index &&
      tcc_state->ir->compact_instructions[sret_param_idx].op == TCCIR_OP_FUNCPARAMVAL)
    tcc_state->ir->compact_instructions[sret_param_idx].op = TCCIR_OP_NOP;
  nop_or_rollback_call_params(call_id, ir_idx_before_first_param, ir_idx_before_args);
}

/* ---- __multi3: the 128-bit multiply, expanded at the call -------------------
 * zig.h without __int128 (tcc) multiplies zig_u128/zig_i128 -- two 64-bit
 * halves, low first -- through compiler-rt's __multi3: 32 bytes of arguments,
 * a 16-byte sret buffer and ~130 instructions a call, where Wyhash's mum needs
 * a 64x64->128 product of two zero-extended words.  The kernel loader made 105
 * such calls per launch (18% of its stack traffic).  The low 128 bits of the
 * product do not depend on signedness, so the call becomes the schoolbook
 * product of 32-bit words (UMULL after the backend's fusions); the zero high
 * halves of a widened operand fold away.
 *
 * Intermediate values are anonymous locals reloaded at each use, which SSA
 * promotes to registers: duplicating a lazily-extended 64-bit pair on the
 * value stack can reference halves defined for one copy only (overflow.c),
 * and value numbering runs before the UMULL fusion, so a recomputed product
 * stays duplicated.  (The temp-local pool's slots are not promoted.) */
static void m3_load(const SValue *agg, int ofs, int t)
{
  vpushv((SValue *)agg);
  gaddrof();
  vtop->type = char_pointer_type;
  vpushi(ofs);
  gen_op('+');
  vtop->type.t = t;
  vtop->type.ref = NULL;
  vtop->r |= VT_LVAL;
}

/* (u64)a.word[i] * (u64)b.word[j] */
static void m3_prod(const SValue *a, int i, const SValue *b, int j)
{
  m3_load(a, 4 * i, VT_INT | VT_UNSIGNED);
  gen_cast_s(VT_LLONG | VT_UNSIGNED);
  m3_load(b, 4 * j, VT_INT | VT_UNSIGNED);
  gen_cast_s(VT_LLONG | VT_UNSIGNED);
  gen_op('*');
}

static void m3_hi32(void)
{
  vpushi(32);
  gen_op(TOK_SHR);
}

/* Pops the value on top of the stack into the temporary `t`. */
static void m3_set(const SValue *t)
{
  vpushv((SValue *)t);
  vswap();
  vstore();
  vpop();
}

/* The result lvalue of the call, as the post-call path pushes it. */
static void m3_push_result(const SValue *ret, int nrvo_vreg, int nrvo_ptr_vreg)
{
  vsetc((CType *)&ret->type, ret->r, (CValue *)&ret->c);
  if (nrvo_vreg != -1)
    vtop->vr = nrvo_vreg;
  else if (nrvo_ptr_vreg != -1)
    vtop->vr = nrvo_ptr_vreg;
  if (nrvo_vreg != -1 || nrvo_ptr_vreg != -1)
    vtop->underaligned = 1;
}

/* Turns the struct lvalue on top of the stack into its u64 half at `ofs`. */
static void m3_half_of_top(int ofs)
{
  const int under = vtop->underaligned;
  gaddrof();
  vtop->type = char_pointer_type;
  if (ofs)
  {
    vpushi(ofs);
    gen_op('+');
  }
  vtop->type.t = VT_LLONG | VT_UNSIGNED;
  vtop->type.ref = NULL;
  vtop->r |= VT_LVAL;
  vtop->underaligned = under;
}

static int m3_is_ti(const CType *t)
{
  int align;
  return (t->t & VT_BTYPE) == VT_STRUCT && type_size((CType *)t, &align) == 16;
}

/* An anonymous local of type `t`, declared as a C local would be (SSA promotes it). */
static int m3_local(SValue *sv, int t)
{
  const int size = ((t & VT_BTYPE) == VT_LLONG || (PTR_SIZE == 8 && (t & VT_BTYPE) == VT_PTR)) ? 8 : 4;
  int vr = tcc_ir_get_vreg_var(tcc_state->ir);
  if (vr < 0)
    return 0;
  loc = tcc_ir_frame_alloc(loc, size, -size);
  tcc_ir_assign_physical_register(tcc_state->ir, vr, loc, -1, -1);
  tcc_ir_set_original_offset(tcc_state->ir, vr, loc);
  if (size == 8)
    tcc_ir_set_llong_type(tcc_state->ir, vr);
  svalue_init(sv);
  sv->type.t = t;
  sv->type.ref = NULL;
  sv->r = VT_LOCAL | VT_LVAL;
  sv->vr = vr;
  sv->c.i = loc;
  return 1;
}

/* Pushes local `v` widened to u64. */
static void m3_get64(const SValue *v)
{
  vpushv((SValue *)v);
  gen_cast_s(VT_LLONG | VT_UNSIGNED);
}

/* Pops the u64 on top of the stack into u32 local `v`, keeping bits sh..sh+31. */
static void m3_set32(const SValue *v, int sh)
{
  if (sh)
  {
    vpushi(sh);
    gen_op(TOK_SHR);
  }
  gen_cast_s(VT_INT | VT_UNSIGNED);
  m3_set(v);
}

int __attribute__((noinline)) try_inline_multi3(const char *func_name, Sym *call_func_sym, SValue *saved_args,
                                                int nargs, const SValue *ret, int ret_nregs, int vfp_ret_words,
                                                int nrvo_vreg, int nrvo_ptr_vreg, int call_id)
{
  const int u32 = VT_INT | VT_UNSIGNED, u64 = VT_LLONG | VT_UNSIGNED;
  SValue T, L0, W1, W2, L1;

  if (nargs != 2 || strcmp(func_name, "__multi3") || ret_nregs != 0 || vfp_ret_words || !call_func_sym ||
      !call_func_sym->type.ref || TCC_OPT(tcc_state, optimize) < 1 || tcc_ir_opt_pass_disabled("inline:multi3"))
    return 0;
  if (!m3_is_ti(&call_func_sym->type.ref->type) || !m3_is_ti(&ret->type) || !m3_is_ti(&saved_args[0].type) ||
      !m3_is_ti(&saved_args[1].type) || !(saved_args[0].r & VT_LVAL) || !(saved_args[1].r & VT_LVAL))
    return 0;
  if (!m3_local(&T, u64) || !m3_local(&L0, u32) || !m3_local(&W1, u32) || !m3_local(&W2, u32) ||
      !m3_local(&L1, u32))
    return 0;
  const SValue *a = &saved_args[0], *b = &saved_args[1];

  /* The call is gone: its parameters too, the sret pointer emitted before the
   * argument span included. */
  for (int i = 0; i < tcc_state->ir->next_instruction_index; i++)
  {
    if (tcc_state->ir->compact_instructions[i].op != TCCIR_OP_FUNCPARAMVAL)
      continue;
    IROperand src2 = tcc_ir_get_src2(tcc_state->ir, i);
    if (TCCIR_DECODE_CALL_ID((uint32_t)irop_get_imm64_ex(tcc_state->ir, src2)) == call_id)
      tcc_state->ir->compact_instructions[i].op = TCCIR_OP_NOP;
  }

  /* The schoolbook carry chain gcc emits, in shapes the UMULL/UMAAL fusions
   * take (a word product plus a word):
   *   T = a0*b0;              L0 = lo32(T)
   *   T = a1*b0 + hi32(T);    W1 = lo32(T); W2 = hi32(T)
   *   T = a0*b1 + W1;         L1 = lo32(T)
   *   lo = L1:L0
   *   hi = a1*b1 + W2 + hi32(T) + a.lo*b.hi + a.hi*b.lo */
  m3_prod(a, 0, b, 0);
  m3_set(&T);
  vpushv(&T);
  m3_set32(&L0, 0);
  m3_prod(a, 1, b, 0);
  vpushv(&T);
  m3_hi32();
  gen_op('+');
  m3_set(&T);
  vpushv(&T);
  m3_set32(&W1, 0);
  vpushv(&T);
  m3_set32(&W2, 32);
  m3_prod(a, 0, b, 1);
  m3_get64(&W1);
  gen_op('+');
  m3_set(&T);
  vpushv(&T);
  m3_set32(&L1, 0);
  /* lo */
  m3_get64(&L1);
  vpushi(32);
  gen_op(TOK_SHL);
  m3_get64(&L0);
  gen_op('|');
  /* hi */
  m3_prod(a, 1, b, 1);
  m3_get64(&W2);
  gen_op('+');
  vpushv(&T);
  m3_hi32();
  gen_op('+');
  m3_load(a, 0, u64);
  m3_load(b, 8, u64);
  gen_op('*');
  gen_op('+');
  m3_load(a, 8, u64);
  m3_load(b, 0, u64);
  gen_op('*');
  gen_op('+');
  /* Both halves are computed before either store: the result buffer may be
   * an operand's own storage (NRVO of `t8 = mulw(t7, t8)`). */
  m3_push_result(ret, nrvo_vreg, nrvo_ptr_vreg);
  m3_half_of_top(8);
  vswap();
  vstore();
  vpop();
  m3_push_result(ret, nrvo_vreg, nrvo_ptr_vreg);
  m3_half_of_top(0);
  vswap();
  vstore();
  vpop();
  /* the call's value: the result buffer */
  m3_push_result(ret, nrvo_vreg, nrvo_ptr_vreg);
  return 1;
}

/* yasc: a view result whose sources are parameters only (borrows(s), or the
   elision) is as writable as the arguments passed for them, level by level
   -- C23's strchr: `strchr(buf, c)` of a char buf is a char *, of a const
   one a const char *.  The parameters it borrows (a mask), 0 when the
   declared result stands (static memory among its sources, not a view). */
static uint32_t yasc_result_arg_mask(CType *rt)
{
  int q = type_yasc(rt), code;
  if ((rt->t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !rt->ref || !(q & YASC_VIEW) || (q & (YASC_OWNED | YASC_UNCHECKED)))
    return 0;
  code = rt->ref->vreg;
  if (code & YASC_BORROWS_STATIC)
    return 0;
  return (uint32_t)(code & YASC_BORROWS_ARGS);
}

/* level T of the result and the same level of each source argument
   (SRC[i], NULL: the argument's chain ended there): const if any says so */
static void yasc_result_level(CType *t, CType **src, int nsrc)
{
  CType *next[YASC_BORROWS_MAX_PARAMS];
  int cst = 0;
  for (int i = 0; i < nsrc; i++)
  {
    next[i] = NULL;
    if (!src[i])
    {
      cst = 1;
      continue;
    }
    cst |= (src[i]->t & VT_CONSTANT) != 0;
    if (((src[i]->t & VT_BTYPE) == VT_PTR) && src[i]->ref)
      next[i] = &src[i]->ref->type;
  }
  if ((t->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && t->ref && (t->ref->type.t & VT_BTYPE) != VT_FUNC)
  {
    CType target = t->ref->type;
    yasc_result_level(&target, next, nsrc);
    if (target.t != t->ref->type.t || target.ref != t->ref->type.ref)
      t->ref = sym_pointer_node_b(&target, t->ref->yasc | ((t->ref->ymod & YASC_PMOD_RESTRICT) ? YASC_RESTRICT : 0),
                                  t->ref->vreg);
  }
  if (cst)
    t->t |= VT_CONSTANT;
  else
    t->t &= ~VT_CONSTANT;
}

/* the call's result type RT from the arguments ARGS[k] of the parameters in
   MASK (SEEN: those the call passed; one missing, or not a pointer: the
   declared result stands) */
static void yasc_call_result_access(CType *rt, const CType *args, uint32_t mask, uint32_t seen)
{
  CType *src[YASC_BORROWS_MAX_PARAMS];
  int n = 0;
  if ((seen & mask) != mask)
    return;
  for (int k = 0; k < YASC_BORROWS_MAX_PARAMS; k++)
    if ((mask >> k) & 1)
    {
      /* a pointer or an array: its level 1; anything else (a slice, a
         nullptr constant's int) leaves the declared result */
      if (!(args[k].t & VT_ARRAY) && (args[k].t & VT_BTYPE) != VT_PTR)
        return;
      if (!args[k].ref || type_is_slice((CType *)&args[k]))
        return;
      src[n++] = &args[k].ref->type;
    }
  if (!n)
    return;
  CType target = rt->ref->type;
  yasc_result_level(&target, src, n);
  if (target.t != rt->ref->type.t || target.ref != rt->ref->type.ref)
    rt->ref = sym_pointer_node_b(&target, rt->ref->yasc | ((rt->ref->ymod & YASC_PMOD_RESTRICT) ? YASC_RESTRICT : 0),
                                 rt->ref->vreg);
}

/* yasc: a parameter that chooses the result (YASC_PARAM_SEL, `getcwd(char
   buf[?n], ...)` with `buf ? borrows(buf) : owned(free)`).  The call keeps
   its argument's type in ra_args[k] and what that argument is in
   ra_args[YASC_BORROWS_MAX_PARAMS] (.t: YASC_SEL_*, .ref: its variable). */
#define YASC_RA_SEL 0x80000000u
#define YASC_SEL_NULL 1     /* nullptr written: the declared (owned) result */
#define YASC_SEL_PROVEN 2   /* never null by its type: an array, &x, a pointer without '?' */
#define YASC_SEL_FLOW 3     /* a '?' pointer: -Wlifetime proves it tested (selnn) */
#define YASC_SEL_UNPROVEN 4 /* nothing says it: regular C, a value that is no yasc pointer */
#define YASC_SEL_FWD 5      /* the calling function's own choosing parameter: handed on, returned as it is */

/* VAR is the parameter that chooses the result of the function being compiled */
static int yasc_sel_own_param(Sym *var)
{
  Sym *f = tcc_state->cur_func_sym;
  if (!var || !(var->yasc & YASC_BODY_PARAM) || tcc_state->in_inline_expansion || !f || !f->type.ref)
    return 0;
  for (Sym *pa = sym_first(f->type.ref); pa; pa = pa->next)
    if (pa->yasc & YASC_PARAM_SEL)
      return (pa->v & ~SYM_FIELD) == var->v;
  return 0;
}

static uint32_t yasc_sel_mask(Sym *f)
{
  int k = 0;
  for (Sym *pa = sym_first(f); pa && k < YASC_BORROWS_MAX_PARAMS; pa = pa->next, k++)
    if (pa->yasc & YASC_PARAM_SEL)
      return YASC_RA_SEL | (1u << k);
  return 0;
}

/* the argument at vtop, for the parameter that chooses the result */
static void yasc_sel_arg(CType *slot)
{
  int q, cls;
  Sym *var = NULL;
  if (is_null_pointer(vtop))
    cls = YASC_SEL_NULL;
  else if (vtop->type.t & VT_ARRAY)
    cls = YASC_SEL_PROVEN;
  else if ((vtop->type.t & VT_BTYPE) != VT_PTR)
    cls = YASC_SEL_UNPROVEN;
  else if (!(vtop->r & VT_LVAL) && ((vtop->r & VT_VALMASK) == VT_LOCAL || (vtop->r & (VT_VALMASK | VT_SYM)) == (VT_CONST | VT_SYM)))
    cls = YASC_SEL_PROVEN; /* &x, a global array's address */
  else
  {
    q = type_yasc(&vtop->type);
    if (vtop->r & VT_LVAL)
      var = yasc_vtop_var();
    if ((q & YASC_UNCHECKED) || !(q & (YASC_OWNED | YASC_VIEW)))
      cls = YASC_SEL_UNPROVEN;
    else if ((q & YASC_MAYBE) && yasc_sel_own_param(var))
      cls = YASC_SEL_FWD;
    else
      cls = (q & YASC_MAYBE) ? YASC_SEL_FLOW : YASC_SEL_PROVEN;
  }
  slot->t = cls;
  slot->ref = var;
}

/* the call's result RT: the declared one for nullptr, a borrow of argument k
   for anything else (as writable as it, yasc_call_result_access); -Wlifetime
   follows that borrow and proves a '?' argument tested */
static void yasc_call_select(CType *rt, const CType *args, uint32_t mask, uint32_t seen, int call_id, Sym *callee)
{
  int k = 0, cls = args[YASC_BORROWS_MAX_PARAMS].t;
  while (k < YASC_BORROWS_MAX_PARAMS && !((mask >> k) & 1))
    k++;
  if (k >= YASC_BORROWS_MAX_PARAMS || !((seen >> k) & 1) || cls == YASC_SEL_NULL || !rt->ref)
    return;
  if (cls == YASC_SEL_FWD)
  {
    /* the same choice as the caller's: the same answer for a null one */
    if ((type_yasc(rt) & YASC_OWNED) != (type_yasc(&func_vt) & YASC_OWNED) ||
        ((type_yasc(rt) & YASC_OWNED) && type_dealloc(rt) && type_dealloc(&func_vt) &&
         type_dealloc(rt) != type_dealloc(&func_vt)))
      tcc_yasc_rule("'%s' hands on '%s', which chooses its own result, but '%s' answers a null one with another "
                    "result: test '%s' first",
                    funcname, get_tok_str(args[YASC_BORROWS_MAX_PARAMS].ref->v, NULL),
                    callee ? get_tok_str(callee->v, NULL) : "the function",
                    get_tok_str(args[YASC_BORROWS_MAX_PARAMS].ref->v, NULL));
    else if (tcc_state->ir && tcc_state->ir->lt_on && call_id >= 0)
      tcc_ir_lt_call_select(tcc_state->ir, call_id, k, 2);
    return;
  }
  if (cls == YASC_SEL_UNPROVEN)
  {
    Sym *v = args[YASC_BORROWS_MAX_PARAMS].ref;
    const char *fn = callee ? get_tok_str(callee->v, NULL) : "the function";
    if (v)
      tcc_yasc_rule("cannot prove argument %d of '%s' ('%s') is not null: '%s' allocates its result for a null one and "
                    "borrows any other; pass a buffer the compiler proves non-null (an array, a tested yasc pointer), "
                    "or write nullptr for argument %d to get an owned result to free",
                    k + 1, fn, get_tok_str(v->v, NULL), fn, k + 1);
    else
      tcc_yasc_rule("cannot prove argument %d of '%s' is not null: '%s' allocates its result for a null one and borrows "
                    "any other; pass a buffer the compiler proves non-null (an array, a tested yasc pointer), or write "
                    "nullptr for argument %d to get an owned result to free",
                    k + 1, fn, fn, k + 1);
  }
  rt->ref = sym_pointer_node_b(&rt->ref->type,
                               (rt->ref->yasc & ~(YASC_OWNED | YASC_FRESH | YASC_DROP | YASC_TAKEN)) | YASC_VIEW |
                                   ((rt->ref->ymod & YASC_PMOD_RESTRICT) ? YASC_RESTRICT : 0),
                               1 << k);
  yasc_call_result_access(rt, args, 1u << k, seen);
  if (tcc_state->ir && tcc_state->ir->lt_on && call_id >= 0)
    tcc_ir_lt_call_select(tcc_state->ir, call_id, k, cls == YASC_SEL_FLOW);
}

/* Redirect a call to a __tcc_* helper: NOP old params, emit new call via
 * gen_ir_call_args.  RESULT_TYPE is the declared one, yasc qualifiers and all,
 * and -Wlifetime reads the helper call as the declared function's. */
int redirect_call_to_tcc_helper(SValue *saved_args, int nargs, const char *helper_name, CType *result_type,
                                       int call_id, int ir_idx_before_first_param, int ir_idx_before_args)
{
  int new_call_id;
  nop_or_rollback_call_params(call_id, ir_idx_before_first_param, ir_idx_before_args);
  new_call_id = gen_ir_call_args(saved_args, nargs, tok_alloc_const(helper_name), result_type);
  tcc_ir_lt_copy_call(tcc_state->ir, call_id, new_call_id);
  vtop[-1] = vtop[0];
  --vtop;
  return 1;
}
/* Extracted from unary() to reduce its stack frame size.
 * When TCC compiles itself with -O0, all locals in a function are
 * allocated at entry — even locals from unreachable case-arms.
 * By extracting the ~2300-line function-call handler into its own
 * function, those locals only exist on the stack when actually processing
 * a call expression, not during every recursive unary() invocation.
 * This saves ~3000+ bytes per unary() stack frame. */
/* Whether SYM's body is already being expanded further out: expanding it
 * again is recursion, which token replay would unroll without end. */
static int inline_expansion_in_progress(Sym *sym)
{
  int depth = tcc_state->inline_expansion_depth < INLINE_NEST_MAX ? tcc_state->inline_expansion_depth : INLINE_NEST_MAX;
  for (int i = 0; i < depth; i++)
    if (tcc_state->inline_expansion_syms[i] == sym)
      return 1;
  return 0;
}

/* Whether a function type has a _Complex or vector return or parameter: the
 * always_inline token replay binds those through the scalar store path, which
 * writes only the real part / first element -- the parameter's remaining slots
 * are never written and the body reads frame garbage there.  The auto-inliner
 * and the called-once route refuse such signatures (auto_inline_sig_ok,
 * called_once_body_ok); the attribute-driven force path refused nothing, so an
 * always_inline callee taking _Complex lost its imaginary part (the report
 * always-inline-complex-param-loses-imaginary-part). */
static int inline_sig_has_unbindable_type(Sym *ref)
{
  if (ref->type.t & (VT_COMPLEX | VT_VECTOR))
    return 1;
  for (Sym *p = sym_first(ref); p; p = p->next)
    if (p->type.t & (VT_COMPLEX | VT_VECTOR))
      return 1;
  return 0;
}

/* Whether a promoted argument (K&R call) differs from the arithmetic
 * parameter it binds to, so binding it needs a conversion. */
static int inline_knr_arg_needs_conversion(const CType *arg, const CType *param)
{
  int pbt = param->t & VT_BTYPE;
  if ((param->t & (VT_ARRAY | VT_VLA | VT_VECTOR | VT_COMPLEX)) ||
      !(pbt == VT_BOOL || pbt == VT_BYTE || pbt == VT_SHORT || pbt == VT_INT || pbt == VT_LLONG || pbt == VT_FLOAT ||
        pbt == VT_DOUBLE || pbt == VT_LDOUBLE))
    return 0;
  return (arg->t & (VT_BTYPE | VT_UNSIGNED | VT_COMPLEX | VT_VECTOR)) != (param->t & (VT_BTYPE | VT_UNSIGNED));
}

/* Whether the call whose callee sits at vtop is a whole expression statement,
 * so nothing reads its value.  `;` after the call is not enough: `x = f();` and
 * `int r = f();` end the same way.  The callee must sit directly on the
 * statement's base; an assignment's lvalue would be between them. */
static int call_result_discarded(void)
{
  return tok == ';' && discarded_call_vtop != NULL && vtop - 1 == discarded_call_vtop;
}

/* ---------------------------------------------------------------------
 * -Wsizeof-array-argument and -Wsizeof-pointer-memaccess: what a sizeof
 * was applied to (fe_note_sizeof, from primary.c), and the memory and
 * string functions whose length argument is sizeof of a pointer argument
 * itself -- memset(p, 0, sizeof p) -- matched by name, as gcc does.
 * --------------------------------------------------------------------- */
static int fe_sizeof_seq;     /* sizeof operators parsed so far */
static Sym *fe_sizeof_sym;    /* the last one's operand when it was a whole variable */
static CType fe_sizeof_type;  /* ... and its type */
static FeSpan fe_sizeof_span; /* ... and its tokens (fe_tokfp_on) */

/* the variable SV is as a whole (not a member, element or deref of it) */
static Sym *fe_whole_var(const SValue *sv)
{
  Sym *s = sv->sym;
  if (!(sv->r & VT_LVAL) || !s || (s->v & ~SYM_FIELD) >= SYM_FIRST_ANOM || (s->v & SYM_STRUCT) ||
      (s->type.t & (VT_BTYPE | VT_ARRAY)) != (sv->type.t & (VT_BTYPE | VT_ARRAY)) || s->type.ref != sv->type.ref)
    return NULL;
  return s;
}

void fe_note_sizeof(const SValue *op, const CType *type, const FeSpan *span)
{
  Sym *s = fe_whole_var(op);
  fe_sizeof_seq++;
  fe_sizeof_sym = s;
  fe_sizeof_type = *type;
  fe_sizeof_span = *span;
  if (s && s->a.param_array && (type->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && !pp_expr)
  {
    char tn[64];
    CType ct = *type;
    ct.t &= ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE);
    type_yasc_strip(&ct); /* the view a yasc array parameter is: not written, not the size */
    type_to_str(tn, sizeof tn, &ct, NULL);
    tcc_fe_warning_c(warn_sizeof_array_argument, "'sizeof' on array function parameter '%s' will return size of '%s'",
                     get_tok_str(s->v & ~SYM_FIELD, NULL), tn);
  }
}

typedef struct MemAccessFn
{
  const char *name;
  signed char a, b, n; /* the pointer arguments (b: -1 none) and the length */
  unsigned char str;   /* a string function: "provide an explicit length" */
  unsigned char cmp;   /* the pointers are the first and second source */
} MemAccessFn;

static const MemAccessFn memaccess_fns[] = {
    {"memset", 0, -1, 2, 0, 0},  {"memcpy", 0, 1, 2, 0, 0},      {"memmove", 0, 1, 2, 0, 0},
    {"mempcpy", 0, 1, 2, 0, 0},  {"memcmp", 0, 1, 2, 0, 1},      {"bcmp", 0, 1, 2, 0, 1},
    {"bzero", 0, -1, 1, 0, 0},   {"bcopy", 1, 0, 2, 0, 0},       {"strncpy", 0, 1, 2, 1, 0},
    {"stpncpy", 0, 1, 2, 1, 0},  {"strncat", 0, 1, 2, 1, 0},     {"strncmp", 0, 1, 2, 1, 1},
    {"strncasecmp", 0, 1, 2, 1, 1}, {"snprintf", 0, -1, 1, 1, 0}, {"vsnprintf", 0, -1, 1, 1, 0},
};

typedef struct FeMemAccess
{
  const MemAccessFn *fn;
  Sym *arg_sym[3];
  CType arg_type[3];
  FeSpan arg_span[3]; /* the pointer arguments' tokens */
  int have_size;
  Sym *size_sym;
  CType size_type;
  FeSpan size_span;
} FeMemAccess;

static void fe_memaccess_begin(FeMemAccess *m, Sym *callee)
{
  const char *name;
  m->fn = NULL;
  m->have_size = 0;
  if (!tcc_state->warn_sizeof_pointer_memaccess || !callee || (callee->type.t & VT_BTYPE) != VT_FUNC ||
      !fe_eval_checks_wanted())
    return;
  name = get_tok_str(callee->v & ~SYM_FIELD, NULL);
  if (!strncmp(name, "__builtin_", 10))
    name += 10;
  for (size_t i = 0; i < countof(memaccess_fns); i++)
    if (!strcmp(name, memaccess_fns[i].name))
    {
      m->fn = &memaccess_fns[i];
      memset(m->arg_sym, 0, sizeof m->arg_sym);
      memset(m->arg_span, 0, sizeof m->arg_span);
      break;
    }
}

/* argument I is on vtop, as written; it started with a sizeof (and SEQ0 sizeofs before);
   SPAN: its tokens (fe_span_end done) */
static void fe_memaccess_arg(FeMemAccess *m, int i, int started_sizeof, int seq0, const FeSpan *span)
{
  if (i >= 3)
    return;
  if (i == m->fn->n)
  {
    /* the argument is the sizeof alone: its tokens are the operator and its operand (`sizeof p + 1` and
       `sizeof p * n` start with one, and are not the size of p) */
    m->have_size = started_sizeof && fe_sizeof_seq == seq0 + 1 && (tok == ',' || tok == ')') &&
                   (!fe_tokfp_on || span->n == fe_sizeof_span.n + 1);
    m->size_sym = fe_sizeof_sym;
    m->size_type = fe_sizeof_type;
    m->size_span = fe_sizeof_span;
  }
  else
  {
    m->arg_sym[i] = fe_whole_var(vtop);
    m->arg_type[i] = vtop->type;
    m->arg_span[i] = *span;
  }
}

static void fe_memaccess_end(FeMemAccess *m)
{
  const MemAccessFn *fn = m->fn;
  if (!m->have_size)
    return;
  for (int k = 0; k < 2; k++)
  {
    int i = k ? fn->b : fn->a;
    const char *role = fn->cmp ? (k ? "second source" : "first source") : k ? "source" : "destination";
    CType *at = &m->arg_type[i];
    if (i < 0 || (at->t & (VT_BTYPE | VT_ARRAY)) != VT_PTR)
      continue;
    int align, pointee = type_size(pointed_type(at), &align);
    int str = fn->str || pointee == 1;
    /* the same variable, or `sizeof s->p` with s->p passed (the same tokens) */
    if ((m->size_sym && m->size_sym == m->arg_sym[i]) || (fe_tokfp_on && fe_span_same(&m->size_span, &m->arg_span[i])))
    {
      tcc_fe_warning_c(warn_sizeof_pointer_memaccess,
                       "argument to 'sizeof' in '%s' call is the same expression as the %s; did you mean to %s?",
                       fn->name, role, str ? "provide an explicit length" : "dereference it");
      return;
    }
    if (!str && (m->size_type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && is_compatible_unqualified_types(&m->size_type, at))
    {
      char pt[64], tt[64];
      CType ct = *at;
      ct.t &= ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE);
      type_to_str(pt, sizeof pt, &ct, NULL);
      ct = *pointed_type(at);
      ct.t &= ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE);
      type_to_str(tt, sizeof tt, &ct, NULL);
      tcc_fe_warning_c(warn_sizeof_pointer_memaccess,
                       "argument to 'sizeof' in '%s' call is the same pointer type '%s' as the %s; expected '%s' or an "
                       "explicit length",
                       fn->name, pt, role, tt);
      return;
    }
  }
}

/* The printf family, by name: where the format, the FILE and the variadic
   arguments are among the call's arguments (99: in a va_list), and the
   fewest arguments a call can have */
typedef struct PrintfFamily
{
  const char *name;
  signed char file_idx, fmt_idx, vararg_idx, min_args;
} PrintfFamily;

static const PrintfFamily printf_family[] = {
    /* printf family (stdout, variadic) */
    {"printf", -1, 0, 1, 1},
    {"printf_unlocked", -1, 0, 1, 1},
    {"__builtin_printf", -1, 0, 1, 1},
    {"__builtin_printf_unlocked", -1, 0, 1, 1},
    {"__printf_chk", -1, 1, 2, 2}, /* [0]=flag */
    /* fprintf family (FILE*, variadic) */
    {"fprintf", 0, 1, 2, 2},
    {"fprintf_unlocked", 0, 1, 2, 2},
    {"__builtin_fprintf_unlocked", 0, 1, 2, 2},
    {"__fprintf_chk", 0, 2, 3, 3}, /* [1]=flag */
    /* vprintf family (stdout, va_list -- no vararg access) */
    {"vprintf", -1, 0, 99, 2},       /* fmt + va_list */
    {"__vprintf_chk", -1, 1, 99, 3}, /* flag + fmt + va_list */
    /* vfprintf family (FILE*, va_list -- no vararg access) */
    {"vfprintf", 0, 1, 99, 3},       /* file + fmt + va_list */
    {"__vfprintf_chk", 0, 2, 99, 4}, /* file + flag + fmt + va_list */
};

static const PrintfFamily *printf_family_lookup(const char *func_name)
{
  for (size_t i = 0; i < countof(printf_family); i++)
    if (strcmp(func_name, printf_family[i].name) == 0)
      return &printf_family[i];
  return NULL;
}

/* A printf-family call whose result is dropped, as a cheaper call (or none):
   1 when it was replaced -- its arguments' FUNCPARAMVALs are gone and vtop
   holds the result.  Out of line: unary_funcall_body is on the parser's
   recursive path (arguments that are calls, inline expansions). */
static __attribute__((noinline)) int funcall_printf_family(const PrintfFamily *pf, SValue *saved_args, int nb_args,
                                                           int call_id, int ir_idx_before_first_param,
                                                           int ir_idx_before_args)
{
  int optimized = 0;
  int fmt_len = 0;
  const char *fmt = try_get_constant_string(&saved_args[pf->fmt_idx], &fmt_len);
  if (fmt)
  {
    int has_file = (pf->file_idx >= 0); /* fprintf-family vs printf-family */
    int has_varargs = (nb_args > pf->vararg_idx);

    /* Classify the format pattern:
     *  PF_OPT_NOP           = empty output
     *  PF_OPT_PUTCHAR_CONST = putchar/fputc with a constant char
     *  PF_OPT_FWRITE        = fwrite (fprintf-family) or puts (printf-family, trailing \n)
     *  PF_OPT_PUTCHAR_ARG   = putchar/fputc from %c vararg
     *  PF_OPT_FPUTS_ARG     = fputs from %s vararg
     *  PF_OPT_PUTS_ARG      = puts from %s\n vararg */
    enum
    {
      PF_OPT_NONE = 0,
      PF_OPT_NOP,
      PF_OPT_PUTCHAR_CONST,
      PF_OPT_FWRITE,
      PF_OPT_PUTS_CHOPPED,
      PF_OPT_PUTCHAR_ARG,
      PF_OPT_FPUTS_ARG,
      PF_OPT_PUTS_ARG
    };
    int opt_kind = PF_OPT_NONE;
    int putchar_val = 0;
    /* For fwrite: which SValue to write and its known length */
    SValue *write_str_sv = NULL;
    int write_len = 0;
    /* For puts with trailing-\n chopped: the string to analyze */
    const char *puts_src = NULL;
    int puts_src_len = 0;

    if (strchr(fmt, '%') == NULL)
    {
      /* No format specifiers — output is the format string itself */
      if (fmt_len == 0)
      {
        opt_kind = PF_OPT_NOP;
      }
      else if (has_file)
      {
        opt_kind = PF_OPT_FWRITE;
        write_str_sv = &saved_args[pf->fmt_idx];
        write_len = fmt_len;
      }
      else if (fmt_len == 1)
      {
        opt_kind = PF_OPT_PUTCHAR_CONST;
        putchar_val = (unsigned char)fmt[0];
      }
      else if (fmt[fmt_len - 1] == '\n')
      {
        opt_kind = PF_OPT_PUTS_CHOPPED;
        puts_src = fmt;
        puts_src_len = fmt_len;
      }
      /* else: multi-char without trailing \n to stdout → not optimized */
    }
    else if (strcmp(fmt, "%s") == 0 && has_varargs)
    {
      int slen = 0;
      const char *sval = try_get_constant_string(&saved_args[pf->vararg_idx], &slen);
      if (sval)
      {
        if (slen == 0)
        {
          opt_kind = PF_OPT_NOP;
        }
        else if (has_file)
        {
          opt_kind = PF_OPT_FWRITE;
          write_str_sv = &saved_args[pf->vararg_idx];
          write_len = slen;
        }
        else if (slen == 1)
        {
          opt_kind = PF_OPT_PUTCHAR_CONST;
          putchar_val = (unsigned char)sval[0];
        }
        else if (sval[slen - 1] == '\n')
        {
          opt_kind = PF_OPT_PUTS_CHOPPED;
          puts_src = sval;
          puts_src_len = slen;
        }
      }
      else if (has_file)
      {
        opt_kind = PF_OPT_FPUTS_ARG;
      }
      /* non-constant string to stdout → skip */
    }
    else if (strcmp(fmt, "%c") == 0 && has_varargs)
    {
      opt_kind = PF_OPT_PUTCHAR_ARG;
    }
    else if (!has_file && strcmp(fmt, "%s\n") == 0 && has_varargs)
    {
      opt_kind = PF_OPT_PUTS_ARG; /* puts appends \n automatically */
    }

    if (opt_kind != PF_OPT_NONE)
    {
      /* Remove FUNCPARAMVAL ops while preserving argument-evaluation IR.
       * With forward args, arg-evaluation IR for args 1+ is interleaved
       * with FUNCPARAMVALs.  A blanket rollback of next_instruction_index
       * would also erase those definitions (e.g. LEA for &a[1]), leaving
       * dangling vreg references.  Instead, NOP out only the FUNCPARAMVAL
       * instructions for the original call. */
      if (ir_idx_before_first_param >= 0)
      {
        int current_end = tcc_state->ir->next_instruction_index;
        for (int i = ir_idx_before_first_param; i < current_end; i++)
        {
          if (tcc_state->ir->compact_instructions[i].op == TCCIR_OP_FUNCPARAMVAL)
          {
            /* Only NOP FUNCPARAMVALs belonging to the original call_id,
             * not those from nested calls (e.g., memcmp inside printf). */
            IROperand src2 = tcc_ir_get_src2(tcc_state->ir, i);
            int encoded_call_id = TCCIR_DECODE_CALL_ID((uint32_t)irop_get_imm64_ex(tcc_state->ir, src2));
            if (encoded_call_id == call_id)
              tcc_state->ir->compact_instructions[i].op = TCCIR_OP_NOP;
          }
        }
      }
      else
      {
        tcc_state->ir->next_instruction_index = ir_idx_before_args;
      }

      if (opt_kind == PF_OPT_NOP)
      {
        /* Empty output — no call needed, result is 0 chars written. */
        vpushi(0);
        vtop[-1] = vtop[0];
        --vtop;
      }
      else if (opt_kind == PF_OPT_PUTCHAR_CONST)
      {
        /* putchar(constant_char) or fputc(constant_char, f) */
        SValue ch_sv;
        svalue_init(&ch_sv);
        ch_sv.r = VT_CONST;
        ch_sv.c.i = putchar_val;
        ch_sv.type.t = VT_INT;
        ch_sv.vr = -1;

        if (has_file)
        {
          SValue pf_args[2];
          pf_args[0] = ch_sv;
          pf_args[1] = saved_args[pf->file_idx];
          gen_ir_void_call_args(pf_args, 2, tok_alloc_const("fputc"));
        }
        else
        {
          gen_ir_void_call_args(&ch_sv, 1, tok_alloc_const("putchar"));
        }
        vpushi(1);
        vtop[-1] = vtop[0];
        --vtop;
      }
      else if (opt_kind == PF_OPT_FWRITE)
      {
        /* fwrite(str, 1, len, f) — always goes to a FILE* */
        SValue fw_args[4];
        fw_args[0] = *write_str_sv;
        svalue_init(&fw_args[1]);
        fw_args[1].r = VT_CONST;
        fw_args[1].c.i = 1;
        fw_args[1].type.t = VT_INT;
        fw_args[1].vr = -1;
        svalue_init(&fw_args[2]);
        fw_args[2].r = VT_CONST;
        fw_args[2].c.i = write_len;
        fw_args[2].type.t = VT_INT;
        fw_args[2].vr = -1;
        fw_args[3] = saved_args[pf->file_idx];
        gen_ir_void_call_args(fw_args, 4, tok_alloc_const("fwrite"));
        vpushi(write_len);
        vtop[-1] = vtop[0];
        --vtop;
      }
      else if (opt_kind == PF_OPT_PUTS_CHOPPED)
      {
        /* puts(string_without_trailing_newline)
         * Create a new string constant in rodata with the trailing \n removed.
         * Copy puts_src first because it may point into rodata_section->data
         * and section_ptr_add can reallocate that buffer. */
        int new_len = puts_src_len - 1;
        char *puts_copy = tcc_malloc(new_len);
        memcpy(puts_copy, puts_src, new_len);
        addr_t new_off = rodata_section->data_offset;
        char *new_ptr = section_ptr_add(rodata_section, new_len + 1);
        memcpy(new_ptr, puts_copy, new_len);
        tcc_free(puts_copy);
        new_ptr[new_len] = '\0';

        SValue new_str_sv;
        svalue_init(&new_str_sv);
        new_str_sv.type = char_pointer_type;
        new_str_sv.r = VT_CONST | VT_SYM;
        new_str_sv.sym = get_sym_ref(&char_type, rodata_section, new_off, new_len + 1);
        new_str_sv.c.i = 0;
        new_str_sv.vr = -1;

        gen_ir_void_call_args(&new_str_sv, 1, tok_alloc_const("puts"));
        vpushi(puts_src_len);
        vtop[-1] = vtop[0];
        --vtop;
      }
      else if (opt_kind == PF_OPT_PUTCHAR_ARG)
      {
        /* putchar(arg) or fputc(arg, f) — for "%c" format */
        if (has_file)
        {
          SValue pf_args[2];
          pf_args[0] = saved_args[pf->vararg_idx];
          pf_args[1] = saved_args[pf->file_idx];
          gen_ir_void_call_args(pf_args, 2, tok_alloc_const("fputc"));
        }
        else
        {
          gen_ir_void_call_args(&saved_args[pf->vararg_idx], 1, tok_alloc_const("putchar"));
        }
        vpushi(1);
        vtop[-1] = vtop[0];
        --vtop;
      }
      else if (opt_kind == PF_OPT_FPUTS_ARG)
      {
        /* fputs(arg, f) — for fprintf-family "%s" format. */
        SValue pf_args[2];
        pf_args[0] = saved_args[pf->vararg_idx];
        pf_args[1] = saved_args[pf->file_idx];
        gen_ir_void_call_args(pf_args, 2, tok_alloc_const("fputs"));
        vpushi(0);
        vtop[-1] = vtop[0];
        --vtop;
      }
      else if (opt_kind == PF_OPT_PUTS_ARG)
      {
        /* puts(arg) — for "%s\n" format. puts() appends \n automatically. */
        gen_ir_void_call_args(&saved_args[pf->vararg_idx], 1, tok_alloc_const("puts"));
        vpushi(0);
        vtop[-1] = vtop[0];
        --vtop;
      }
      optimized = 1;
    }
  }
  return optimized;
}

/* A call of a variadic inline function using __builtin_va_arg_pack(): its
   clone with the variadic arguments as parameters becomes the callee (the
   steps are at the call, in unary_funcall_body).  Out of line: the clone's
   bookkeeping is cold, and unary_funcall_body is on the parser's recursive
   path (arguments that are calls, inline expansions). */
static __attribute__((noinline)) void funcall_va_pack_clone(Sym **pcall_func_sym, Sym **ps, Sym **psa)
{
  Sym *call_func_sym = *pcall_func_sym, *s = *ps, *sa = *psa;
  {
    /* Find the InlineFunc for this symbol */
    struct InlineFunc *orig_fn = NULL;
    for (int fi = 0; fi < tcc_state->nb_inline_fns; fi++)
    {
      if (tcc_state->inline_fns[fi]->sym == call_func_sym)
      {
        orig_fn = tcc_state->inline_fns[fi];
        break;
      }
    }

    if (orig_fn && orig_fn->func_str)
    {
      /* Count named params */
      int n_named = 0;
      Sym *param;
      for (param = sym_first(call_func_sym->type.ref); param; param = param->next)
        n_named++;

      /* Save all argument tokens (everything until matching ')') */
      TokenString *all_args = tok_str_alloc();
      int paren_depth = 0;
      while (tok != ')' || paren_depth > 0)
      {
        if (tok == '(')
          paren_depth++;
        else if (tok == ')')
          paren_depth--;
        if (tok == TOK_EOF)
          tcc_error("unexpected end of file in function call");
        tok_str_add_tok(all_args);
        next();
      }
      tok_str_add(all_args, TOK_EOF);
      /* tok is now ')' - don't consume it; file position is past ')' */

      /* Find the variadic args: they follow the n_named-th comma at
       * depth 0 (a compound literal's braces nest too). */
      const int *ap = tok_str_buf(all_args);
      TokenString *va_args = tok_str_alloc();

      int arg_idx = 0;
      int depth = 0;

      if (n_named == 0)
      {
        /* All args are variadic, no fixed args */
        const int *cp = tok_str_buf(all_args);
        while (1)
        {
          int t;
          CValue cv;
          tok_get(&t, &cp, &cv);
          if (t == TOK_EOF || t == 0)
            break;
          tok_str_add2(va_args, t, &cv);
        }
      }
      else
      {
        while (1)
        {
          int t;
          CValue cv;
          tok_get(&t, &ap, &cv);

          if (t == TOK_EOF || t == 0)
            break;

          if (t == '(' || t == '[' || t == '{')
            depth++;
          else if (t == ')' || t == ']' || t == '}')
            depth--;

          if (t == ',' && depth == 0)
          {
            arg_idx++;
            if (arg_idx == n_named)
            {
              /* Everything after this comma is variadic args */
              while (1)
              {
                tok_get(&t, &ap, &cv);
                if (t == TOK_EOF || t == 0)
                  break;
                tok_str_add2(va_args, t, &cv);
              }
              break;
            }
          }
        }
      }

      tok_str_add(va_args, TOK_EOF);

      /* The variadic args' types, parsed without code in the caller's scope:
       * each becomes a parameter of the clone. */
      static int va_pack_clone_id = 0;
      int clone_id = va_pack_clone_id++;
      int nb_va = 0;
      CType *va_types = NULL;
      int *va_toks = NULL;
      {
        const int *vcheck = tok_str_buf(va_args);
        int vt;
        CValue vcv;
        tok_get(&vt, &vcheck, &vcv);
        if (vt != TOK_EOF && vt != 0)
        {
          TokenString *scan = tok_str_alloc();
          const int *vp = tok_str_buf(va_args);
          while (1)
          {
            tok_get(&vt, &vp, &vcv);
            if (vt == TOK_EOF || vt == 0)
              break;
            tok_str_add2(scan, vt, &vcv);
          }
          tok_str_add(scan, TOK_EOF);
          tok_str_add(scan, 0);
          begin_macro(scan, 1);
          next();
          while (1)
          {
            CType ty;
            char pname[64];
            expr_type(&ty, expr_eq);
            if (ty.t & VT_BITFIELD)
              ty.t &= VT_BTYPE | VT_UNSIGNED;
            ty.t &= ~(VT_STORAGE | VT_INLINE);
            convert_parameter_type(&ty);
            va_types = tcc_realloc(va_types, sizeof *va_types * (nb_va + 1));
            va_toks = tcc_realloc(va_toks, sizeof *va_toks * (nb_va + 1));
            va_types[nb_va] = ty;
            snprintf(pname, sizeof pname, "__va_pack_%d_arg%d", clone_id, nb_va);
            va_toks[nb_va] = tok_alloc(pname, strlen(pname))->tok;
            nb_va++;
            if (tok != ',')
              break;
            next();
          }
          if (tok != TOK_EOF)
            expect(",");
          end_macro();
        }
      }
      int va_args_empty = nb_va == 0;

      /* Create clone body: copy orig_fn->func_str, replacing
       * __builtin_va_arg_pack ( ) with variadic arg tokens.
       * When variadic args are empty, also remove the preceding comma. */
      TokenString *clone_body = tok_str_alloc();
      const int *bp = tok_str_buf(orig_fn->func_str);
      int last_comma_len = -1; /* clone_body->len before last ',' was added */
      int ident_ord = 0;       /* names so far, numbered as inline_body_free_names_unsafe walks them */
      scoped_vector(int) spliced = {0};
      while (1)
      {
        int t;
        CValue cv;
        tok_get(&t, &bp, &cv);
        if (t == TOK_EOF || t == 0)
          break;

        if (t == TOK_builtin_va_arg_pack)
        {
          /* Skip the following '(' and ')' tokens */
          int t2;
          CValue cv2;
          tok_get(&t2, &bp, &cv2); /* skip '(' */
          tok_get(&t2, &bp, &cv2); /* skip ')' */

          if (va_args_empty)
          {
            /* Remove preceding comma if present */
            if (last_comma_len >= 0)
              clone_body->len = last_comma_len;
          }
          else
          {
            /* Insert the clone's variadic parameters (its own names: the
             * free-name walk skips them as spliced). */
            vector_push_back(&spliced, ident_ord);
            for (int vi = 0; vi < nb_va; vi++)
            {
              if (vi)
                tok_str_add(clone_body, ',');
              tok_str_add(clone_body, va_toks[vi]);
              ident_ord++;
            }
            vector_push_back(&spliced, ident_ord);
          }
          last_comma_len = -1;
          continue;
        }

        if (t == ',')
          last_comma_len = clone_body->len;
        else
          last_comma_len = -1;

        ident_ord += t >= TOK_UIDENT;
        tok_str_add2(clone_body, t, &cv);
      }
      tok_str_add(clone_body, TOK_EOF);

      /* Create a unique symbol for the clone */
      char *clone_name = tcc_malloc(256);
      snprintf(clone_name, 256, "__va_pack_%s_%d", get_tok_str(call_func_sym->v, NULL), clone_id);
      int clone_tok_id = tok_alloc(clone_name, strlen(clone_name))->tok;
      tcc_free(clone_name);

      /* Create clone function type: same as original but non-variadic */
      CType clone_type;
      clone_type = call_func_sym->type;

      /* Create a new type ref with FUNC_NEW (non-variadic) */
      Sym *orig_ref = call_func_sym->type.ref;
      Sym *clone_ref = sym_push2(&global_stack, SYM_FIELD, orig_ref->type.t, 0);
      clone_ref->type = orig_ref->type;
      clone_ref->f = orig_ref->f;
      clone_ref->f.func_type = FUNC_NEW; /* non-variadic */
      clone_ref->f.func_va_arg_pack = 0;

      /* Copy named parameters */
      Sym **pparam = &clone_ref->next;
      for (param = sym_first(orig_ref); param; param = param->next)
      {
        Sym *new_param = sym_push2(&global_stack, param->v, param->type.t, param->c);
        new_param->type = param->type;
        *pparam = new_param;
        pparam = &new_param->next;
      }
      for (int vi = 0; vi < nb_va; vi++)
      {
        int align;
        Sym *new_param = sym_push2(&global_stack, va_toks[vi] | SYM_FIELD, va_types[vi].t, 0);
        new_param->type = va_types[vi];
        *pparam = new_param;
        pparam = &new_param->next;
        clone_ref->f.func_args += (type_size(&va_types[vi], &align) + PTR_SIZE - 1) / PTR_SIZE;
      }
      *pparam = NULL;
      tcc_free(va_types);
      tcc_free(va_toks);

      clone_type.ref = clone_ref;
      clone_type.t &= ~VT_EXTERN;
      clone_type.t |= VT_STATIC;

      /* Create clone symbol */
      AttributeDef clone_ad;
      memset(&clone_ad, 0, sizeof(clone_ad));
      Sym *clone_sym = external_sym(clone_tok_id, &clone_type, 0, &clone_ad);
      clone_sym->type.t |= VT_INLINE;

      /* Register clone as inline function */
      struct InlineFunc *clone_fn;
      clone_fn = tcc_mallocz(sizeof *clone_fn);
      clone_fn->filename = orig_fn->filename;
      clone_fn->anchor = orig_fn->anchor;
      clone_fn->sym = clone_sym;
      clone_fn->func_str = clone_body;
      /* the caller's arguments bind at the call site: [count, start, end, ...] */
      int *sp = inline_func_rare(clone_fn)->spliced = tcc_malloc(sizeof(int) * (spliced.size + 1));
      sp[0] = (int)spliced.size / 2;
      if (spliced.size)
        memcpy(sp + 1, spliced.data, sizeof(int) * spliced.size);
      /* the clone replays the original's body: same #pragma pack state,
       * and the same option state at its definition */
      clone_fn->opts = orig_fn->opts;
      if (orig_fn->pack)
      {
        size_t pack_size = sizeof(int) * (orig_fn->pack[0] + 2);
        clone_fn->pack = tcc_malloc(pack_size);
        memcpy(clone_fn->pack, orig_fn->pack, pack_size);
      }
      dynarray_add(&tcc_state->inline_fns, &tcc_state->nb_inline_fns, clone_fn);

      /* Mark the clone as used so gen_inline_functions compiles it */
      if (!clone_sym->c)
        put_extern_sym(clone_sym, cur_text_section ? cur_text_section : text_section, 0, 0);

      /* Switch call target: replace vtop (function pointer) with clone */
      vtop->type = clone_type;
      vtop->sym = clone_sym;
      vtop->r = VT_CONST | VT_SYM;
      vtop->c.i = 0;

      /* Update s (callee type ref) for argument parsing */
      s = clone_ref;
      sa = sym_first(s);
      call_func_sym = clone_sym;

      /* Replay all the args + ')' via macro so normal call parsing handles
       * them, the variadic ones as the clone's extra parameters.  When the
       * macro ends (0 marker), next() restores file-level reading at the
       * position just past the original ')'. */
      TokenString *replay_args = tok_str_alloc();
      const int *rp = tok_str_buf(all_args);
      while (1)
      {
        int t;
        CValue cv;
        tok_get(&t, &rp, &cv);
        if (t == TOK_EOF || t == 0)
          break;
        tok_str_add2(replay_args, t, &cv);
      }
      tok_str_add(replay_args, ')');
      tok_str_add(replay_args, 0);
      begin_macro(replay_args, 1);
      next(); /* prime first token from replay_args */

      tok_str_free(all_args);
      tok_str_free(va_args);
    }
  }
  *pcall_func_sym = call_func_sym;
  *ps = s;
  *psa = sa;
}

/* The argument checks of a call (-Wformat, -Wsizeof-pointer-memaccess): on
   the heap and only for a callee they apply to.  unary_funcall_body's frame
   is on the parser's recursive path twice -- arguments that are calls, and
   inline expansions, which replay a body inside it -- and the two states
   (168 bytes on the device) were live across both.  The -Wformat record
   itself is attr_checks.c's (fmt_calls); the live ones are chained, so an
   error's recovery frees those its longjmp left (call_arg_checks_unwind). */
typedef struct CallArgChecks
{
  FmtCheck *fc;
  struct CallArgChecks *outer;
  FeMemAccess ma;
} CallArgChecks;

static CallArgChecks *call_checks_live;

static __attribute__((noinline)) CallArgChecks *call_arg_checks_begin(Sym *fsym, Sym *memsym)
{
  CallArgChecks *p;
  FmtCheck *fc = attr_format_begin(fsym);
  FeMemAccess ma;
  fe_memaccess_begin(&ma, memsym);
  if (!(fc->state | fc->fa_idx | fc->kind) && !ma.fn)
    return NULL;
  p = tcc_malloc(sizeof *p);
  p->fc = fc;
  p->ma = ma;
  p->outer = call_checks_live;
  call_checks_live = p;
  return p;
}

/* argument NB_ARGS of a call whose sizeof-memaccess check is on */
static __attribute__((noinline)) void call_arg_memaccess(CallArgChecks *ck, int nb_args)
{
  const int started_sizeof = tok == TOK_SIZEOF, seq0 = fe_sizeof_seq;
  FeSpan arg_span = {0, 0};
  if (fe_tokfp_on)
    fe_span_begin(&arg_span);
  expr_eq();
  if (fe_tokfp_on)
    fe_span_end(&arg_span);
  fe_memaccess_arg(&ck->ma, nb_args, started_sizeof, seq0, &arg_span);
}

static __attribute__((noinline)) void call_arg_checks_end(CallArgChecks *ck, int nb_args)
{
  if (ck->fc->kind | ck->fc->fa_idx)
    attr_format_end(ck->fc, nb_args);
  if (ck->ma.fn)
    fe_memaccess_end(&ck->ma);
  call_checks_live = ck->outer;
  tcc_free(ck);
}

/* The calls whose arguments were being parsed when an error went to a
   recovery point armed with MARK live (call_arg_checks_mark), or out of the
   compile (NULL): their checks end unsaid (attr_checks_recover drops their
   -Wformat records). */
void *call_arg_checks_mark(void)
{
  return call_checks_live;
}

void call_arg_checks_unwind(void *mark)
{
  while (call_checks_live && call_checks_live != mark)
  {
    CallArgChecks *ck = call_checks_live;
    call_checks_live = ck->outer;
    tcc_free(ck);
  }
}

/* Out-of-line so `unary_funcall_body()` stays under the inline-recursion frame budget. */
static __attribute__((noinline)) void funcall_materialize_const_cplx_arg(void)
{
  int cbt = vtop->type.t & VT_BTYPE;
  int elem_size = CPLX_FP_ELEM_SIZE(cbt);
  int complex_size = elem_size * 2;
  CType elem_type;
  elem_type.t = elem_size == 16 ? VT_LDOUBLE : VT_DOUBLE;
  elem_type.ref = NULL;

  long double src_real, src_imag;
  cplx_const_get(&vtop->c, cbt, &src_real, &src_imag);
  CType orig_type = vtop->type;
  vpop();

  int mat_vr;
  int mat_loc = get_temp_local_var(complex_size, elem_size == 16 ? 16 : 8, &mat_vr);

  /* Store real part */
  {
    SValue dst;
    memset(&dst, 0, sizeof(dst));
    dst.type = elem_type;
    dst.r = VT_LOCAL | VT_LVAL;
    dst.vr = mat_vr;
    dst.c.i = mat_loc;
    vpushv(&dst);
    CValue cv;
    memset(&cv, 0, sizeof(cv));
    if (elem_size == 16)
      cv.ld = src_real;
    else
      cv.d = (double)src_real;
    vsetc(&elem_type, VT_CONST, &cv);
    vstore();
    vpop();
  }
  /* Store imag part */
  {
    SValue dst;
    memset(&dst, 0, sizeof(dst));
    dst.type = elem_type;
    dst.r = VT_LOCAL | VT_LVAL;
    dst.vr = mat_vr;
    dst.c.i = mat_loc + elem_size;
    vpushv(&dst);
    CValue cv;
    memset(&cv, 0, sizeof(cv));
    if (elem_size == 16)
      cv.ld = src_imag;
    else
      cv.d = (double)src_imag;
    vsetc(&elem_type, VT_CONST, &cv);
    vstore();
    vpop();
  }

  /* Push materialized local as the complex value */
  SValue mat_sv;
  memset(&mat_sv, 0, sizeof(mat_sv));
  mat_sv.type = orig_type;
  mat_sv.r = VT_LOCAL | VT_LVAL;
  mat_sv.vr = mat_vr;
  mat_sv.c.i = mat_loc;
  vpushv(&mat_sv);
}

/* Out-of-line sprintf/fputs lowerings so `unary_funcall_body()` keeps its
 * stack frame well under the inline/inline_decl recursion budgets. */
static __attribute__((noinline)) void funcall_nop_or_rollback_params(
    int call_id, int ir_idx_before_first_param, int ir_idx_before_args)
{
  if (ir_idx_before_first_param >= 0)
  {
    int current_end = tcc_state->ir->next_instruction_index;
    for (int i = ir_idx_before_first_param; i < current_end; i++)
    {
      if (tcc_state->ir->compact_instructions[i].op == TCCIR_OP_FUNCPARAMVAL)
      {
        IROperand src2 = tcc_ir_get_src2(tcc_state->ir, i);
        int encoded_call_id = TCCIR_DECODE_CALL_ID((uint32_t)irop_get_imm64_ex(tcc_state->ir, src2));
        if (encoded_call_id == call_id)
          tcc_state->ir->compact_instructions[i].op = TCCIR_OP_NOP;
      }
    }
  }
  else
  {
    tcc_state->ir->next_instruction_index = ir_idx_before_args;
  }
}

static __attribute__((noinline)) int funcall_sprintf_family(
    SValue *saved_args, int nb_real_args, int call_id,
    int ir_idx_before_first_param, int ir_idx_before_args)
{
  int fmt_len = 0;
  const char *fmt = try_get_constant_string(&saved_args[1], &fmt_len);
  SValue *copy_src_sv = NULL;

  if (fmt)
  {
    if (strchr(fmt, '%') == NULL)
      copy_src_sv = &saved_args[1];
    else if (nb_real_args == 3 && strcmp(fmt, "%s") == 0)
      copy_src_sv = &saved_args[2];
  }
  if (!copy_src_sv)
    return 0;

  funcall_nop_or_rollback_params(call_id, ir_idx_before_first_param, ir_idx_before_args);

  SValue sc_args[2];
  sc_args[0] = saved_args[0];
  sc_args[1] = *copy_src_sv;
  CType rt = {VT_INT, NULL};
  gen_ir_call_args(sc_args, 2, tok_alloc_const("__tcc_strcpy_count"), &rt);
  vtop[-1] = vtop[0];
  --vtop;
  return 1;
}

static __attribute__((noinline)) int funcall_fputs_family(
    SValue *saved_args, int call_id,
    int ir_idx_before_first_param, int ir_idx_before_args)
{
  funcall_nop_or_rollback_params(call_id, ir_idx_before_first_param, ir_idx_before_args);

  SValue param_num;
  SValue strlen_dest;
  const int strlen_call_id = tcc_state->ir->next_call_id++;
  const int fwrite_call_id = tcc_state->ir->next_call_id++;

  svalue_init(&param_num);
  param_num.vr = -1;
  param_num.r = VT_CONST;

  param_num.c.i = TCCIR_ENCODE_PARAM(strlen_call_id, 0);
  tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &saved_args[0], &param_num, NULL);

  vpush_typed_helper_func(tok_alloc_const("strlen"), &func_old_size_t_type);

  svalue_init(&strlen_dest);
  strlen_dest.type.t = VT_SIZE_T;
  strlen_dest.type.ref = NULL;
  strlen_dest.r = 0;
  strlen_dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
  {
    SValue call_id_sv = tcc_ir_svalue_call_id_argc(strlen_call_id, 1);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVAL, &vtop[0], &call_id_sv, &strlen_dest);
  }
  --vtop;

  param_num.c.i = TCCIR_ENCODE_PARAM(fwrite_call_id, 0);
  tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &saved_args[0], &param_num, NULL);

  {
    SValue one_sv;
    svalue_init(&one_sv);
    one_sv.r = VT_CONST;
    one_sv.c.i = 1;
    one_sv.type.t = VT_INT;
    one_sv.type.ref = NULL;
    one_sv.vr = -1;
    param_num.c.i = TCCIR_ENCODE_PARAM(fwrite_call_id, 1);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &one_sv, &param_num, NULL);
  }

  param_num.c.i = TCCIR_ENCODE_PARAM(fwrite_call_id, 2);
  tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &strlen_dest, &param_num, NULL);

  param_num.c.i = TCCIR_ENCODE_PARAM(fwrite_call_id, 3);
  tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &saved_args[1], &param_num, NULL);

  vpush_helper_func(tok_alloc_const("fwrite"));
  {
    SValue call_id_sv = tcc_ir_svalue_call_id_argc(fwrite_call_id, 4);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &vtop[0], &call_id_sv, NULL);
  }
  --vtop;
  vpushi(0);
  vtop[-1] = vtop[0];
  --vtop;
  return 1;
}

static void unary_funcall_body(void)
{
  int n, t, r, size, align;
  Sym *s;
  /* yasc `obj.method(...)`: the object is the first argument, kept aside in
     funcall_self_arg (decl/method.c) */
  int self_pending = funcall_self_pending;
  funcall_self_pending = 0;
  /* builtin/objsize.c: the call unary_funcall began for this body */
  ObjCall *oc = objsize_cur_call;
  objsize_cur_call = NULL;
  /* builtin/fortify.c: the same call's -ffortify checks */
  FortifyCall *fc = fortify_cur_call;
  fortify_cur_call = NULL;

  Sym *sa;
  int nb_args, ret_nregs, ret_align, regsize, variadic;
  TokenString *p, *p2;

  /* function call  */
  if ((vtop->type.t & VT_BTYPE) != VT_FUNC)
  {
    /* pointer test (no array accepted) */
    if ((vtop->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR)
    {
      /* a byte-reversed pointer member (big-endian scalar_storage_order) is
         loaded and swapped while it is still typed as a pointer */
      if ((vtop->r & VT_LVAL) && vtop->sso_reversed)
        gv(RC_INT);
      vtop->type = *pointed_type(&vtop->type);
      if ((vtop->type.t & VT_BTYPE) != VT_FUNC)
        goto error_func;
    }
    else
    {
    error_func:
      expect("function pointer");
    }
  }
  else
  {
    vtop->r &= ~VT_LVAL; /* no lvalue */
  }
#ifdef CONFIG_TCC_BCHECK
  /* -b: memcpy, strcpy, longjmp, ... call the runtime's checking wrappers */
  if (tcc_state->do_bounds_check)
    bcheck_redirect_call();
#endif
  /* get return type */
  /* Save function symbol before switching to type ref - needed for nested_func check */
  Sym *call_func_sym = vtop->sym;
  s = vtop->type.ref;
  if (self_pending && (tcc_state->reverse_funcargs || (call_func_sym && call_func_sym->type.ref &&
                                                       call_func_sym->type.ref->f.func_va_arg_pack)))
    tcc_error("a method call cannot use this calling convention");
  /* A direct call (BL to the function itself) of an internal function takes
   * its 8-byte aggregate in r0/r1 (gfunc_regpair_ret); through a pointer, the
   * address is the AAPCS adapter's. */
  Sym *regpair_callee =
      (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_CONST | VT_SYM) && vtop->c.i == 0 && call_func_sym &&
              (call_func_sym->type.t & VT_BTYPE) == VT_FUNC && call_func_sym->type.ref == s
          ? call_func_sym
          : NULL;
  /* yasc default arguments: a direct call only (decl/default_arg.c) */
  Sym *dflt_fn = (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_CONST | VT_SYM) && vtop->c.i == 0 &&
                         call_func_sym && (call_func_sym->type.t & VT_BTYPE) == VT_FUNC
                     ? call_func_sym
                     : NULL;
  const int call_line = file->line_num; /* &@src() in a default: this call */
  next();

  /* A call of a nested function passes its static chain, the frame of the
   * function that defines the callee (nested_chain_level).  SET_CHAIN is
   * emitted right before the FUNCCALL and takes effect at the branch, so the
   * argument code still sees our own chain.  Level 1 (a sibling, our own
   * incoming chain) is already in R10.
   * The nested function this call targets, if any.  Its nb_real_calls counts
   * the call sites that actually emitted a call: incremented here, decremented
   * again below wherever the body is inlined instead.  gen_function needs the
   * exact count — "the callee is marked auto_inline" is not the same thing as
   * "every call site inlined it", and clearing a capture's addrtaken on that
   * guess leaves the surviving call reading chain offset 0. */
  NestedFunc *call_nf = NULL;
  const int set_chain_level = nested_call_begin(call_func_sym, &call_nf);

  /* Each IR-level call gets a unique call_id so FUNCPARAM* can be bound
   * without fragile nested-depth scanning.
   */
  int call_id = 0;
  /* If we claim an NRVO target as the sret buffer, remember its vreg so
   * the post-call result push can use the same vreg as the destination —
   * lets the IR see the call's effect and the later use as a single
   * variable (otherwise DCE may misanalyse the dependency). */
  int nrvo_call_vreg = -1;
  /* When NRVO claims a register-deref destination, this holds the address
     vreg so the post-call result is pushed as a deref through it. */
  int nrvo_call_ptr_vreg = -1;
  if (!NOEVAL_WANTED && tcc_state->ir)
  {
    call_id = tcc_state->ir->next_call_id++;
    /* -Wlifetime: which arguments move into the callee */
    if (tcc_state->ir->lt_on)
      tcc_ir_lt_note_call(tcc_state->ir, call_id, s, regpair_callee);
    /* -fyasc-facts: what the callee's checked parameter types promise */
    if (tcc_state->yasc_facts && tcc_state->strict_lifetime && tcc_state->optimize)
      tcc_ir_yf_note_call(tcc_state->ir, call_id, s);
    /* -Wtainted-format: the sources and the format arguments */
    if (tcc_state->ir->taint_on)
      tcc_ir_taint_note_call(tcc_state->ir, call_id, call_func_sym && call_func_sym->type.ref == s ? call_func_sym : NULL,
                             s);
    /* -Wyasc-c-api: what a yasc function hands back read-only, who may write */
    if (tcc_state->ir->capi_on)
      tcc_ir_capi_note_call(tcc_state->ir, call_id, call_func_sym && call_func_sym->type.ref == s ? call_func_sym->v : 0,
                            s);
    /* -fcallgraph-info: the type an indirect call is resolved by */
    if (tcc_state->callgraph_info)
      tcc_stack_usage_note_call(tcc_state, call_id, s);
  }

  /* An NRVO hint (expr_eq, a declaration's initializer) is for the first call
   * of the right-hand side, the outermost one: taken now, so that no call
   * among the arguments -- whose result is not the value assigned -- can
   * claim the destination as its buffer. */
  const int nrvo_hint = tcc_state->nrvo_target_active;
  tcc_state->nrvo_target_active = 0;

  sa = sym_first(s); /* first parameter */
  nb_args = regsize = 0;
  int nb_implicit_args = 0; /* sret pointer counted in nb_args but not saved_arg_count */
  int sret_param_idx = -1;  /* IR index of the sret pointer's FUNCPARAMVAL */
  /* Hard-float result in s0..s(n-1) (gfunc_sret_vfp_words): the buffer gets
   * no hidden argument; the registers are stored into it after the call. */
  int vfp_ret_words = 0;
  /* Heap-allocated scratch to keep unary_funcall_body()'s frame within budget. */
  FuncallScratch *saved_scratch = tcc_mallocz(sizeof(*saved_scratch));
  saved_scratch->next = funcall_scratch_stack;
  funcall_scratch_stack = saved_scratch;
  /* compute first implicit argument if a composite type is returned */
  if ((s->type.t & VT_BTYPE) == VT_STRUCT || (s->type.t & VT_COMPLEX))
  {
    variadic = (s->f.func_type == FUNC_ELLIPSIS);
    ret_nregs = gfunc_sret_fn(regpair_callee, &s->type, variadic, &saved_scratch->ret.type, &ret_align, &regsize);
    if (!gfunc_regpair_ret(regpair_callee))
      regpair_callee = NULL;
    if (ret_nregs == 0)
      vfp_ret_words = gfunc_sret_vfp_words(&s->type, variadic);
    if (ret_nregs <= 0)
    {
      /* get some space for the returned structure */
      size = type_size(&s->type, &align);
#ifdef TCC_TARGET_ARM64
      /* On arm64, a small struct is return in registers.
         It is much easier to write it to memory if we know
         that we are allowed to write some extra bytes, so
         round the allocated space up to a power of 2: */
      if (size < 16)
        while (size & (size - 1))
          size = (size | (size - 1)) + 1;
#endif
      /* NRVO: if the caller has hinted a destination slot for this
       * call's return, use it as the sret buffer.  Saves the temp +
       * the temp→dst copy in the caller.  Conditions: size and
       * alignment must match exactly so we don't write past the dst.
       *
       * Important: do NOT mutate `loc` here.  The destination slot was
       * already allocated by the surrounding declaration, and `loc`
       * already points past it.  Overwriting `loc` would let later
       * allocations in this function overlap the destination.
       *
       * Skip NRVO for nested-function callees: the callee accesses outer
       * locals via static link, and an existing IR-fold can collapse a
       * `LEA(local_a) + 4` into a `StackLoc[N]` reference whose pool
       * entry was originally tagged as a static-link access — emitting
       * the wrong base register at codegen.  Triggers when the callee's
       * local struct field offset coincides with the caller's other
       * locals (much more likely once NRVO eliminates the temp). */
      int nrvo_claimed = 0;
      int nrvo_ptr_claimed = 0;
      int nrvo_vreg = -1;
      int nrvo_ptr_vreg = -1;
      int sret_loc = 0;
      int callee_is_nested = (call_func_sym && call_func_sym->a.nested_func);
      if (ret_nregs == 0 && nrvo_hint &&
          tcc_state->nrvo_target_size == size &&
          tcc_state->nrvo_target_align == align &&
          !callee_is_nested)
      {
        if (tcc_state->nrvo_target_ptr_vreg >= 0)
        {
          /* Register-deref destination: write the sret directly through the
           * destination's address vreg. */
          nrvo_ptr_vreg = tcc_state->nrvo_target_ptr_vreg;
          nrvo_ptr_claimed = 1;
        }
        else
        {
          sret_loc = tcc_state->nrvo_target_loc;
          nrvo_vreg = tcc_state->nrvo_target_vreg;
        }
        nrvo_claimed = 1;
        /* the result is the variable being initialized, written by the
           callee: the initializer (this call, nothing else) reads nothing */
        init_self_on = 0;
      }
      else
      {
        /* At least word-aligned: tcc_ir_sret_dealias keeps a buffer only at
         * a word-aligned address (an optimized callee may LDM/LDRD through
         * it), so a char-array struct's temporary would get a second one --
         * 256 KB more frame for tests2/119's big_struct. */
        loc = tcc_ir_frame_alloc_ret_temp(loc, size, -(align < 4 ? 4 : align));
        tcc_ir_frame_note_type(loc, &s->type);
        sret_loc = loc;
      }
      saved_scratch->ret.type = s->type;
      if (nrvo_ptr_claimed)
      {
        /* Push the destination address (held in nrvo_ptr_vreg) as the sret
         * pointer param.  The post-call result is a deref through it. */
        SValue ptr;
        svalue_init(&ptr);
        ptr.type.t = VT_PTR;
        ptr.type.ref = s->type.ref;
        ptr.r = 0; /* value in vreg */
        ptr.vr = nrvo_ptr_vreg;
        vpushv(&ptr);
        saved_scratch->ret.r = VT_LVAL; /* register-deref lvalue (valmask 0) */
        nrvo_call_ptr_vreg = nrvo_ptr_vreg;
      }
      else
      {
        saved_scratch->ret.r = VT_LOCAL | VT_LVAL;
        /* pass it as 'int' to avoid structure arg passing
           problems */
        vseti(VT_LOCAL, sret_loc);
        if (nrvo_claimed)
        {
          vtop->vr = nrvo_vreg;
          nrvo_call_vreg = nrvo_vreg;
        }
      }
#ifdef CONFIG_TCC_BCHECK
      /* Skip bcheck padding when NRVO reused a caller-owned slot — that
       * slot already has whatever bcheck guards the caller installed. */
      if (tcc_state->do_bounds_check && !nrvo_claimed)
        --loc;
#endif
      saved_scratch->ret.c = vtop->c;
      if (ret_nregs < 0)
      {
        vtop--;
        print_vstack("unary, function call");
      }
      else if (vfp_ret_words)
      {
        saved_scratch->vfp_ret_ptr = *vtop;
        pin_call_arg_temp_slot(vtop);
        vtop--;
      }
      else
      {
        /* ret_nregs == 0: struct is returned via an implicit first argument
         * (sret pointer). In IR mode we must actually emit the parameter and
         * pop it, otherwise it stays on the value stack and triggers
         * check_vstack() failures (vstack leak).
         *
         * Keep parameter indices 0-based: this implicit argument is param #0.
         */
        if (!NOEVAL_WANTED)
        {
          SValue num;
          svalue_init(&num);
          num.vr = -1;
          num.r = VT_CONST;
          num.c.i = TCCIR_ENCODE_PARAM(call_id, 0);
          LOG_CODEGEN("FUNCPARAMVAL push: site=sret_param0 call_id=%d param_idx=%d vtop_r=0x%x vtop_vr=%d", call_id,
                      TCCIR_DECODE_PARAM_IDX((uint32_t)num.c.i), vtop->r, vtop->vr);
          sret_param_idx = tcc_ir_count(tcc_state->ir);
          tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, vtop, &num, NULL);
          pin_call_arg_temp_slot(vtop);
          tcc_ir_frame_note_sret_call(call_id, size);
        }
        vtop--;
        nb_args++;
        nb_implicit_args++;
        if (!NOEVAL_WANTED && tcc_state->ir && tcc_state->ir->lt_on)
          tcc_ir_lt_note_implicit(tcc_state->ir, call_id);
      }
    }
  }
  else
  {
    ret_nregs = 1;
    saved_scratch->ret.type = s->type;
#ifdef TCC_TARGET_X86_64
    if (type_is_half(&s->type))
      saved_scratch->ret.type = (CType){VT_FLOAT, NULL}; /* its bits, in xmm0 */
#endif
  }

  if (ret_nregs > 0)
  {
    /* return in register */
    saved_scratch->ret.c.i = 0;
    PUT_R_RET(&saved_scratch->ret, saved_scratch->ret.type.t);
  }
  /* yasc: a view result borrowing parameters only is as writable as the
     arguments passed for them (yasc_call_result_access) */
  uint32_t ra_mask = yasc_result_arg_mask(&s->type) | (tcc_state->yasc && !pp_in_c() ? yasc_sel_mask(s) : 0), ra_seen = 0;
  CType *ra_args = ra_mask ? tcc_mallocz((YASC_BORROWS_MAX_PARAMS + 1) * sizeof(CType)) : NULL;

  /* Storage for arguments in case we need to constant-fold.
   * Heap-allocated to reduce unary()'s stack frame.
   * Size based on parameter count so we can inline functions with >8 params. */
  int saved_args_cap = 8;
  if (call_func_sym && call_func_sym->type.ref)
  {
    int pc = auto_inline_param_count(call_func_sym);
    if (pc > saved_args_cap)
      saved_args_cap = pc;
  }
  saved_scratch->saved_args = tcc_mallocz(saved_args_cap * sizeof(SValue));
  saved_scratch->saved_args_cid = tcc_mallocz(saved_args_cap * sizeof(unsigned char *));
  saved_scratch->saved_args_cid_size = tcc_mallocz(saved_args_cap * sizeof(int));
  SValue *saved_args = saved_scratch->saved_args;
  unsigned char **saved_args_cid = saved_scratch->saved_args_cid;
  int *saved_args_cid_size = saved_scratch->saved_args_cid_size;
  int saved_arg_count = 0;
  int can_try_fold = 0;
  int can_inline_builtin = 0;
  int can_inline_eval = 0;
  int can_optimize_string_builtin = 0;
  int strbi_id = STRBI_UNKNOWN;
  int can_optimize_fputs_family = 0;
  /* Folding/rewriting a call by its NAME is only valid when the callee is the
   * library function: not a static function of this TU that reuses the name,
   * and not under plain -fno-builtin.  The __builtin_ spellings always fold. */
  int libcall_by_name_ok = 1;
  const char *func_name = NULL;
  /* The callee's name, as far as any library name it is screened against
   * reaches (the longest is 26 bytes): a longer one is cut, which keeps every
   * comparison's answer, and a spilled name is not read back for good. */
  int inl_first_obj = 0; /* frame objects of an inline expansion start here (tcc_ir_frame_scope_end) */
#if defined(CONFIG_TCC_DEBUG) && CONFIG_TCC_DEBUG_ENV
  int inl_first_var = 0, inl_first_insn = 0; /* ... and its variables (tcc_ir_exec_var_scope) */
#endif

  /* The callee's name token for the by-name screens.  A declaration imported
   * from a yasc module is spelled M.name inside the compiler, but its C symbol
   * -- the library function a by-name rewrite stands for -- is `name`:
   * `import string: strlen;` calls strlen as much as `#include` of a C
   * header does. */
  int call_name_tok = 0;
  /* a direct call of a function: a pointer variable or parameter that happens to be called `sqrt` is no library call */
  if (call_func_sym && call_func_sym->v >= TOK_IDENT && (call_func_sym->type.t & VT_BTYPE) == VT_FUNC)
  {
    call_name_tok = yasc_ns_plain_tok(call_func_sym->v);
    if (!call_name_tok)
      call_name_tok = call_func_sym->v;
  }

  /* Check if we have a named function that might be foldable */
  if (call_name_tok)
  {
    /* in the heap scratch, not this frame: the frame recurses with inline
       expansions (tests/selfhost/test_parser_stack_frames.py) */
    pstrcpy(saved_scratch->func_name_buf, sizeof saved_scratch->func_name_buf, tok_name_tmp(call_name_tok));
    func_name = saved_scratch->func_name_buf;
    /* an asm label naming another symbol: the call goes there */
    if (func_name && strncmp(func_name, "__builtin_", 10) != 0 &&
        ((call_func_sym->type.t & VT_STATIC) || (tcc_state->no_builtin_funcs & NO_BUILTIN_ALL) ||
         (call_func_sym->asm_label && strcmp(get_tok_str(call_func_sym->asm_label, NULL), func_name) != 0)))
      libcall_by_name_ok = 0;

    /* Calling alloca() (library version) modifies SP; the caller
     * needs a frame pointer so the epilogue can restore SP. */
    if (func_name && strcmp(func_name, "alloca") == 0 && tcc_state->ir)
      tcc_state->force_frame_pointer = 1;

    /* Quick check if this could be a foldable math function */
    if (func_name && (func_name[0] == 's' || func_name[0] == 'c' || func_name[0] == 't' || func_name[0] == 'a' ||
                      func_name[0] == 'e' || func_name[0] == 'l' || func_name[0] == 'p' || func_name[0] == 'f' ||
                      func_name[0] == 'r' || func_name[0] == 't'))
    {
      can_try_fold = 1;
    }

    {
      int is_unsigned;
      can_inline_builtin =
          (get_builtin_abs_info(func_name, &is_unsigned) && builtin_abs_decl_matches(call_func_sym, func_name)) ||
          !strcmp(func_name, "__multi3"); /* try_inline_multi3 */
    }

    strbi_id = resolve_str_builtin_id(call_name_tok, func_name);
    can_optimize_string_builtin = strbi_id != STRBI_UNKNOWN;

    /* The fputs lowering below needs the arguments saved.  can_try_fold's
     * first-letter screen passes fputs and fputs_unlocked but not
     * __builtin_fputs_unlocked, which is a lazily declared prototype that
     * keeps its own name -- so that one was never lowered, and with a
     * user-supplied fputs that aborts inside main (gcc_execute
     * builtins/fputs) the call reached it. */
    can_optimize_fputs_family = func_name && (strcmp(func_name, "fputs") == 0 || strcmp(func_name, "fputs_unlocked") == 0 ||
                                              strcmp(func_name, "__builtin_fputs_unlocked") == 0);
  }

  /* Check if the callee is a small inline function we might evaluate.
   * Also enter this path for non-static auto-inline candidates: they don't
   * have VT_INLINE (needed for correct ELF linkage) but should still be
   * inlined at call sites within this translation unit. */
  if (call_func_sym && TCC_OPT(tcc_state, optimize) &&
      ((call_func_sym->type.t & VT_INLINE) || call_func_sym->a.guard_head ||
       (call_func_sym->type.ref &&
        (call_func_sym->type.ref->f.func_auto_inline || call_func_sym->type.ref->f.func_eval_only_inline))))
    can_inline_eval = 1;

  /* ---- One level of direct self-recursion ----
   * A recursive callee cannot be inlined away, but expanding its body ONCE
   * into itself halves the dynamic call count: every second level of the
   * recursion tree is then handled inline, and each removed call is a
   * PUSH/POP/BL/return the M-profile core no longer executes.  (gcc does the
   * same thing at -O2, several levels deep -- it is the whole of its 2x lead
   * on recursive fib.)
   *
   * Exactly one level, and only from the standalone body: inside the
   * expansion `in_inline_expansion` is set, so the inner self-calls fail this
   * test and are emitted as ordinary calls.  That refusal happens at the gate
   * below, before any of the callee's IR is emitted -- the partial-expansion
   * leftover the old unconditional refusal was written against. */
  /* counted for the tail-recursion gate below: parsed self-calls of this
     body (an expansion's own calls belong to the expanded body) */
  const int self_call_here = call_func_sym == tcc_state->cur_func_sym && !tcc_state->in_inline_expansion;
  int self_inline_ok = 0;
  if (can_inline_eval && call_func_sym == tcc_state->cur_func_sym &&
      !tcc_state->in_inline_expansion && TCC_OPT(tcc_state, opt_inline_functions) &&
      call_func_sym->type.ref && call_func_sym->type.ref->f.func_auto_inline &&
      !call_func_sym->a.nested_func)
  {
    int rbt = call_func_sym->type.ref->type.t & VT_BTYPE;
    /* Struct and floating returns go through the sret/multi-register paths
     * the expansion does not model for a self-call. */
    if (rbt == VT_VOID || rbt == VT_BOOL || rbt == VT_BYTE || rbt == VT_SHORT ||
        rbt == VT_INT || rbt == VT_LLONG || rbt == VT_PTR)
      self_inline_ok = 1;
  }

  /* Detect printf-family functions that can be optimized.
   * We recognize standard (printf, fprintf), unlocked stdio variants,
   * v-variants (vprintf, vfprintf), and fortified (_chk) variants.
   * For each, we track the index of key arguments in saved_args[].
   * For v-variants, varargs are in a va_list (opaque), so its vararg_idx is
   * set past the arg count to prevent %s/%c optimization — only constant
   * format strings without specifiers can be optimized. */
  const PrintfFamily *pf = func_name && TCC_OPT(tcc_state, optimize) > 0 ? printf_family_lookup(func_name) : NULL;

  /* Save IR instruction index before argument emission.
   * If constant folding succeeds we roll back to discard orphaned
   * FUNCPARAMVAL ops that were already emitted for the arguments. */
  int ir_idx_before_args = tcc_ir_count(tcc_state->ir);
  /* Tracks IR position just before the first FUNCPARAMVAL emission.
   * Used by try_inline_builtin_call to roll back only FUNCPARAMVAL ops
   * while preserving argument evaluation IR. */
  int ir_idx_before_first_param = -1;

  /* __builtin_va_arg_pack() expansion: if the callee is an always_inline
   * function that uses __builtin_va_arg_pack(), we must create a specialized
   * clone for this call site with the variadic args baked in.
   *
   * Strategy:
   * 1. Save all argument tokens from the call site
   * 2. Count named (fixed) parameters of the callee
   * 3. Split into fixed arg tokens and variadic arg tokens
   * 4. Parse the variadic args once for their types only
   * 5. Create a clone of the inline function's token stream with
   *    __builtin_va_arg_pack() replaced by extra parameters, one per
   *    variadic arg, so the args are evaluated at the call in the caller's
   *    scope (pasting their tokens re-resolved names in the callee's)
   * 6. Register the clone as a new inline function
   * 7. Change the call target to the clone
   * 8. Replay all the arg tokens for normal call parsing
   * Without code (sizeof, dead code) nothing is emitted: no clone needed.
   */
  if (call_func_sym && call_func_sym->type.ref && call_func_sym->type.ref->f.func_va_arg_pack &&
      (call_func_sym->type.t & VT_INLINE) && !tcc_state->check_only && !nocode_wanted)
    funcall_va_pack_clone(&call_func_sym, &s, &sa);

  /* -Wformat: format(printf|scanf) checks the arguments as they come */
  p = NULL;
  CallArgChecks *ck = call_arg_checks_begin(
      call_func_sym,
      call_func_sym && (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_CONST | VT_SYM) ? call_func_sym : NULL);
  /* the arguments written are all there: the rest are defaults */
#define DFLT_NEXT() (sa && !tcc_state->reverse_funcargs && yasc_default_have(dflt_fn, nb_args - nb_implicit_args))
  int dflt_fill = tok == ')' && !self_pending && DFLT_NEXT();
  if (tok != ')' || self_pending || dflt_fill)
  {
    r = tcc_state->reverse_funcargs;
    SValue num;
    svalue_init(&num);
    num.vr = -1;
    for (;;)
    {
      if (r)
      {
        skip_or_save_block(&p2);
        p2->prev = p, p = p2;
      }
      else
      {
        /* IR expects 0-based parameter indices.
         * Keep FUNCPARAMVAL numbering consistent across all call sites. */
        if (ck && (ck->fc->state | ck->fc->fa_idx))
          attr_format_before(ck->fc, nb_args - nb_implicit_args);
        if (oc)
          objsize_call_arg_before(oc, nb_args);
        if (fc)
          fortify_arg_before(fc, nb_args);
        if (self_pending)
          vpushv(&funcall_self_arg);
        else if (dflt_fill)
          yasc_default_push(dflt_fn, nb_args - nb_implicit_args, call_line);
        else if (ck && ck->ma.fn)
          call_arg_memaccess(ck, nb_args);
        else
          expr_eq();
        if (ra_mask && nb_args < YASC_BORROWS_MAX_PARAMS && ((ra_mask >> nb_args) & 1))
        {
          ra_args[nb_args] = vtop->type, ra_seen |= 1u << nb_args;
          if (ra_mask & YASC_RA_SEL)
            yasc_sel_arg(&ra_args[YASC_BORROWS_MAX_PARAMS]);
        }
        if (yasc_pp_live)
          yasc_pp_arg(vtop, call_func_sym, sa, nb_args); /* plain_param.c */
        if (fc)
          fortify_arg(fc, nb_args);
        if (oc)
          objsize_call_arg(oc, nb_args);
        if (ck && (ck->fc->state | ck->fc->fa_idx))
          attr_format_arg(ck->fc, nb_args - nb_implicit_args);
        /* Materialize comparisons before applying the parameter conversion. */
        if (!NOEVAL_WANTED)
          tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
        gfunc_param_typed(s, sa, call_func_sym);
        /* Conversion to _Bool can leave a new VT_CMP on the value stack. */
        if (!NOEVAL_WANTED)
          tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
        if (fc)
          fortify_arg_emit(fc, nb_args);

        /* Save argument for potential constant folding or inline evaluation.
         * This must happen BEFORE the double-complex materialization below,
         * which converts VT_CONST to VT_LOCAL. */
        if ((can_try_fold || can_inline_builtin || can_inline_eval || pf ||
             can_optimize_string_builtin || can_optimize_fputs_family) &&
            saved_arg_count < saved_args_cap && !NOEVAL_WANTED)
        {
          saved_args[saved_arg_count] = *vtop;
          saved_arg_count++;
          saved_scratch->saved_arg_count = saved_arg_count;
        }

        /* Materialize constant complex double/ldouble to a temp local.
         * These are 128-bit values that cannot be represented as a single
         * MachineOperand immediate.  The callsite's struct-byval copy path
         * handles memory operands transparently. */
        if (!NOEVAL_WANTED && (vtop->type.t & VT_COMPLEX) &&
            ((vtop->type.t & VT_BTYPE) == VT_DOUBLE || (vtop->type.t & VT_BTYPE) == VT_LDOUBLE) &&
            (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
          funcall_materialize_const_cplx_arg();
#ifdef TCC_TARGET_X86_64
        if (!NOEVAL_WANTED && type_is_half(&vtop->type))
          x86_half_to_xmm();
#endif

        if (!NOEVAL_WANTED)
        {
          if (ir_idx_before_first_param < 0)
            ir_idx_before_first_param = tcc_ir_count(tcc_state->ir);
          num.r = VT_CONST;
          num.c.i = TCCIR_ENCODE_PARAM(call_id, nb_args);
          LOG_CODEGEN("FUNCPARAMVAL push: site=forward_arg call_id=%d param_idx=%d nb_args=%d vtop_r=0x%x "
                      "vtop_vr=%d",
                      call_id, TCCIR_DECODE_PARAM_IDX((uint32_t)num.c.i), nb_args, vtop->r, vtop->vr);
          tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, vtop, &num, NULL);
          pin_call_arg_temp_slot(vtop);
        }
        vtop--; /* consumed */
      }
      nb_args++;
      if (sa)
        sa = sa->next;
      if (dflt_fill)
      {
        if (DFLT_NEXT())
          continue;
        break;
      }
      if (self_pending)
      {
        self_pending = 0;
        if (tok == ')')
        {
          if ((dflt_fill = DFLT_NEXT()))
            continue;
          break;
        }
        continue;
      }
      if (tok == ')')
      {
        if ((dflt_fill = DFLT_NEXT()))
          continue;
        break;
      }
      skip(',');
    }
  }
#undef DFLT_NEXT
  if (sa && s->f.func_type != FUNC_OLD)
    tcc_error("too few arguments to function");
  if (ck)
    call_arg_checks_end(ck, nb_args - nb_implicit_args);
  if (oc && fc && fortify_call_warned(fc))
    objsize_call_overflow_said(oc); /* one warning, the one that says it traps */
  if (oc)
    objsize_call_args_end(oc);

  if (p)
  { /* with reverse_funcargs */
    for (n = 0; p; p = p2, ++n)
    {
      p2 = p, sa = s;
      do
      {
        sa = sa->next, p2 = p2->prev;
      } while (p2 && sa);
      p2 = p->prev;
      begin_macro(p, 1), next();
      expr_eq();
      if (ra_mask && nb_args - 1 - n < YASC_BORROWS_MAX_PARAMS && ((ra_mask >> (nb_args - 1 - n)) & 1))
      {
        ra_args[nb_args - 1 - n] = vtop->type, ra_seen |= 1u << (nb_args - 1 - n);
        if (ra_mask & YASC_RA_SEL)
          yasc_sel_arg(&ra_args[YASC_BORROWS_MAX_PARAMS]);
      }
      if (!NOEVAL_WANTED)
        tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
      gfunc_param_typed(s, sa, call_func_sym);
      if (!NOEVAL_WANTED)
        tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);

      /* Save argument for potential constant folding or inline evaluation (in reverse order for reverse_funcargs)
       */
      if ((can_try_fold || can_inline_builtin || can_inline_eval || pf ||
           can_optimize_string_builtin) && n < saved_args_cap &&
          (nb_args - 1 - n) < saved_args_cap && !NOEVAL_WANTED)
      {
        saved_args[nb_args - 1 - n] = *vtop;
        if (n == 0)
        {
          saved_arg_count = nb_args;
          saved_scratch->saved_arg_count = saved_arg_count;
        }
      }

      /* Materialize constant complex double/ldouble to a temp local (as in the forward loop). */
      if (!NOEVAL_WANTED && (vtop->type.t & VT_COMPLEX) &&
          ((vtop->type.t & VT_BTYPE) == VT_DOUBLE || (vtop->type.t & VT_BTYPE) == VT_LDOUBLE) &&
          (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
        funcall_materialize_const_cplx_arg();
#ifdef TCC_TARGET_X86_64
      if (!NOEVAL_WANTED && type_is_half(&vtop->type))
        x86_half_to_xmm();
#endif

      /* We evaluate right-to-left; assign 0-based parameter indices
       * corresponding to original left-to-right argument positions.
       */
      if (!NOEVAL_WANTED)
      {
        if (ir_idx_before_first_param < 0)
          ir_idx_before_first_param = tcc_ir_count(tcc_state->ir);
        SValue num;
        svalue_init(&num);
        num.vr = -1;
        num.r = VT_CONST;
        num.c.i = TCCIR_ENCODE_PARAM(call_id, nb_args - 1 - n);
        LOG_CODEGEN("FUNCPARAMVAL push: site=reverse_arg call_id=%d param_idx=%d n=%d nb_args=%d vtop_r=0x%x "
                    "vtop_vr=%d",
                    call_id, TCCIR_DECODE_PARAM_IDX((uint32_t)num.c.i), n, nb_args, vtop->r, vtop->vr);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, vtop, &num, NULL);
          pin_call_arg_temp_slot(vtop);
      }
      vtop--; /* consumed */
      end_macro();
    }
  }

  next();
  // gfunc_call(nb_args);
  if (ra_mask)
  {
    if (ra_mask & YASC_RA_SEL)
      yasc_call_select(&saved_scratch->ret.type, ra_args, ra_mask & ~YASC_RA_SEL, ra_seen, NOEVAL_WANTED ? -1 : call_id,
                       call_func_sym);
    else
      yasc_call_result_access(&saved_scratch->ret.type, ra_args, ra_mask, ra_seen);
    tcc_free(ra_args);
  }

  /* Try constant folding for math functions */
  int folded = 0;
  int nb_real_args = nb_args - nb_implicit_args;
  if (can_try_fold && libcall_by_name_ok && func_name && saved_arg_count == nb_real_args && !NOEVAL_WANTED)
  {
    if (fold_math_callee_ok(func_name, call_func_sym))
      folded = try_fold_math_call(func_name, saved_args, saved_arg_count);
    if (!folded)
      folded = try_fold_complex_call(func_name, saved_args, saved_arg_count);
  }

  /* Try inlining builtin integer functions (signed and unsigned abs family).
   * Must roll back FUNCPARAMVAL ops BEFORE generating inline IR,
   * otherwise the rollback would discard the newly generated code. */
  int inlined = 0;
  if (!folded && func_name && saved_arg_count == nb_real_args && !NOEVAL_WANTED)
  {
    int builtin_ok = 0;
    if (saved_arg_count == 1)
    {
      if (strcmp(func_name, "abs") == 0 && !(tcc_state->no_builtin_funcs & NO_BUILTIN_ABS))
        builtin_ok = 1;
      else if (strcmp(func_name, "labs") == 0 && !(tcc_state->no_builtin_funcs & NO_BUILTIN_LABS))
        builtin_ok = 1;
      else if (strcmp(func_name, "llabs") == 0 && !(tcc_state->no_builtin_funcs & NO_BUILTIN_LLABS))
        builtin_ok = 1;
      else if (strcmp(func_name, "imaxabs") == 0)
        builtin_ok = 1;
      else if (strcmp(func_name, "uabs") == 0 && !(tcc_state->no_builtin_funcs & NO_BUILTIN_UABS))
        builtin_ok = 1;
      else if (strcmp(func_name, "ulabs") == 0 && !(tcc_state->no_builtin_funcs & NO_BUILTIN_ULABS))
        builtin_ok = 1;
      else if (strcmp(func_name, "ullabs") == 0 && !(tcc_state->no_builtin_funcs & NO_BUILTIN_ULLABS))
        builtin_ok = 1;
      else if (strcmp(func_name, "umaxabs") == 0 && !(tcc_state->no_builtin_funcs & NO_BUILTIN_UMAXABS))
        builtin_ok = 1;
    }
    if (builtin_ok && builtin_abs_decl_matches(call_func_sym, func_name))
    {
      /* Roll back FUNCPARAMVAL ops first, preserving argument eval IR */
      int rollback_idx = (ir_idx_before_first_param >= 0) ? ir_idx_before_first_param : ir_idx_before_args;
      tcc_state->ir->next_instruction_index = rollback_idx;
      /* Generate inline abs code */
      try_inline_builtin_call(func_name, saved_args, saved_arg_count);
      /* Move result over function pointer */
      vtop[-1] = vtop[0];
      --vtop;
      inlined = 1;
    }
  }

  if (!folded && !inlined && func_name && saved_arg_count == nb_real_args && !NOEVAL_WANTED &&
      try_inline_multi3(func_name, call_func_sym, saved_args, saved_arg_count, &saved_scratch->ret, ret_nregs,
                        vfp_ret_words,
                        nrvo_call_vreg, nrvo_call_ptr_vreg, call_id))
  {
    /* Move result over function pointer */
    vtop[-1] = vtop[0];
    --vtop;
    inlined = 1;
  }

  /* Try compile-time evaluation of small inline functions called with
   * constant arguments.  This enables patterns like:
   *   inline int f(int x) { return __builtin_constant_p(x); }
   *   int g(void) { return f(1); }  // returns 1 at -O1
   */
  int inline_evaled = 0;
  if (!folded && !inlined && call_func_sym && saved_arg_count == nb_real_args && !NOEVAL_WANTED &&
      !tcc_state->check_only)
  {
    if (try_inline_const_eval(call_func_sym, saved_args, saved_arg_count))
    {
      /* Result is on vtop; move over function pointer and roll back IR */
      vtop[-1] = vtop[0];
      --vtop;
      if (call_nf && call_nf->nb_real_calls > 0)
        call_nf->nb_real_calls--;
      inline_evaled = 1;
    }
  }

  /* Optimize simple sprintf patterns regardless of whether the return value
   * is used:
   *   sprintf(dst, "literal")
   *   sprintf(dst, "%s", src)
   * These can be lowered to a helper that copies the final string and
   * returns the number of bytes written (excluding the trailing '\0'). */
  int sprintf_family_optimized = 0;
  if (!folded && !inlined && !inline_evaled && libcall_by_name_ok && func_name && saved_arg_count == nb_real_args &&
      !NOEVAL_WANTED && strcmp(func_name, "sprintf") == 0 && nb_real_args >= 2)
    sprintf_family_optimized =
        funcall_sprintf_family(saved_args, nb_real_args, call_id, ir_idx_before_first_param, ir_idx_before_args);

  /* Try optimizing printf-family calls with simple constant format strings.
   * GCC optimizes these patterns when the return value is not used:
   *   printf/fprintf("literal")      → puts/fwrite (no specifiers)
   *   printf/fprintf("%s", str)      → puts/fwrite (constant string)
   *   printf/fprintf("%c", ch)       → putchar/fputc
   *   printf("%s\n", str)            → puts(str)
   * Also handles __printf_chk/__fprintf_chk (extra flag argument).
   * Only optimize when the call is a whole expression statement. */
  int printf_family_optimized = 0;
  if (!folded && !inlined && !inline_evaled && !sprintf_family_optimized && libcall_by_name_ok && pf &&
      saved_arg_count == nb_real_args && nb_args >= pf->min_args && !nocode_wanted && call_result_discarded())
    printf_family_optimized =
        funcall_printf_family(pf, saved_args, nb_args, call_id, ir_idx_before_first_param, ir_idx_before_args);

  /* Optimize fputs-family calls in void context.
   * When the result is unused, lowering to strlen+fwrite preserves side
   * effects while avoiding the aborting builtin-override helpers used by
   * GCC torture tests.  Constant strings could be reduced further to NOP
   * or fputc, but the generic lowering is sufficient and correct here. */
  int fputs_family_optimized = 0;
  if (!folded && !inlined && !inline_evaled && !sprintf_family_optimized && !printf_family_optimized &&
      libcall_by_name_ok && func_name && saved_arg_count == nb_real_args && nb_args >= 2 && !nocode_wanted &&
      call_result_discarded() && can_optimize_fputs_family)
    fputs_family_optimized =
        funcall_fputs_family(saved_args, call_id, ir_idx_before_first_param, ir_idx_before_args);

  int string_builtin_optimized = 0;
  if (!folded && !inlined && !inline_evaled && !sprintf_family_optimized && !printf_family_optimized &&
      !fputs_family_optimized && libcall_by_name_ok && func_name && saved_arg_count == nb_real_args && !NOEVAL_WANTED &&
      str_builtin_decl_matches(call_func_sym, strbi_id)) /* a program may define its own bcopy, index, stpncpy, ... */
  {
    string_builtin_optimized =
        unary_funcall_opt_string_builtins(call_name_tok, func_name, saved_args, nb_real_args,
                                          call_id, ir_idx_before_first_param, ir_idx_before_args, &saved_scratch->ret.type);
  }
  if (folded || inline_evaled) /* the call itself goes, its arguments' code stays */
    funcall_drop_folded_call(call_id, ir_idx_before_first_param, ir_idx_before_args, sret_param_idx);
  if (folded)
  {
    /* Constant folding succeeded – skip IR emission.
     * try_fold_math_call() pushed the folded result on top of the
     * function pointer: stack is  [...] [func_ptr] [result].
     * Move the result over the function pointer and pop the dup. */
    vtop[-1] = vtop[0];
    --vtop;
  }
  else if (inlined || inline_evaled || sprintf_family_optimized || printf_family_optimized || fputs_family_optimized ||
           string_builtin_optimized)
  {
    /* Already handled above */
  }
  else if (can_inline_eval && !NOEVAL_WANTED && call_func_sym && saved_arg_count == nb_real_args && tcc_state->ir &&
           /* Never expand a call to the function being compiled, EXCEPT for the
            * single self-recursive level `self_inline_ok` allows (see above).
            * Without that exception the attempt is not free: the expansion
            * re-parses the body and gets as far as emitting its first
            * declaration before the depth cap stops it, leaving that IR behind.
            * For `void f(void) { int t = g; f(); }` the leftover was a second
            * load of g -- invisible for a plain global (CSE folds it), a
            * duplicated access when g is volatile.  self_inline_ok is false at
            * every depth but 0, so the nested attempt never starts. */
           /* ...but not the self-call a return's expression ends with: it stays a
            * call, and tcc_ir_opt_tail_recursion makes a loop of it.  The other
            * self-call of `f(n - 1) + f(n - 2)` still expands one level, and the
            * pass loops that copy's own tail call too (ir->self_exp). */
           (call_func_sym != tcc_state->cur_func_sym ||
            (self_inline_ok && !(tcc_state->tre_return_expr && tok == ';' && TCC_OPT(tcc_state, optimize) >= 2 &&
                                 !tcc_ir_opt_pass_disabled("tail_recursion")))) &&
           /* Allow nested inlining under controlled conditions:
            * - Void/struct/integer return (bool too: zig.h's overflow
            *   helpers), never a function already being expanded (mutual
            *   recursion, pr22379), up to INLINE_NEST_MAX
            *   deep: zig.h's integer helpers nest five deep (saturating sub ->
            *   overflow sub -> truncate -> shift), under called-once bodies
            *   that nest as deep as zig's call chains, and a cap of 3 left the
            *   innermost helpers as calls in every caller.
            * - Pointer returns too: the depth<1 gate once kept out the
            *   store-then-load-through-return-slot phi pattern of 930725-1,
            *   which no longer reproduces nested (test 512), and it left
            *   every Zig CBE accessor (`header()`, `acquire()`) called from
            *   `view()`/`itemPtr()` expansions as a real call. */
           /* A nested callee skips only the return-type list: l1 -> l2 -> l1
            * is a cycle like any other. */
           (!tcc_state->in_inline_expansion ||
            (tcc_state->inline_expansion_depth < INLINE_NEST_MAX &&
             !inline_expansion_in_progress(call_func_sym) &&
             call_func_sym->type.ref &&
             (call_func_sym->a.nested_func ||
              (call_func_sym->type.ref->type.t & VT_BTYPE) == VT_VOID ||
              (call_func_sym->type.ref->type.t & VT_BTYPE) == VT_STRUCT ||
              (call_func_sym->type.ref->type.t & VT_BTYPE) == VT_PTR ||
              (call_func_sym->type.ref->type.t & VT_BTYPE) == VT_BOOL ||
              ((call_func_sym->type.ref->type.t & VT_BTYPE) <= VT_LLONG)))))
  {
    /* ---- Token-level inline expansion ----
     * Expand inline functions at the call site in these cases:
     *  1. Body contains address-of-label (&&label) — required for correctness.
     *  2. always_inline attribute — user-requested inlining.
     *  3. Auto-inline candidate (small static/inline function) at -O1/-O2. */
    struct InlineFunc *inline_fn = NULL;
    int force_always_inline = 0;
    int has_addr_of_label = 0;
    int has_inline_asm = 0;
    /* A body parsed for its diagnostics only expands nothing: the call is
     * enough to check, and an expansion could consume a body a live call
     * site still owes. */
    /* An expansion has no closing `}` to give main its `return 0`. */
    inline_fn = tcc_state->check_only || call_func_sym->v == tok_alloc_const("main")
                    ? NULL
                    : inline_fn_lookup(tcc_state, call_func_sym);
    if (inline_fn && inline_fn->func_str)
      inline_scan_body_features(inline_fn->func_str, &has_addr_of_label, &has_inline_asm);
    if (call_func_sym->type.ref && call_func_sym->type.ref->f.func_alwinl &&
        !(inline_fn && inline_fn->func_str && inline_body_has_loops(inline_fn->func_str)))
      force_always_inline = 1;
    /* A _Complex or vector parameter/return cannot be bound by the expansion's
     * scalar store: keep such an always_inline function a normal call, as the
     * auto-inline and called-once routes already do (see
     * inline_sig_has_unbindable_type). */
    if (force_always_inline && call_func_sym->type.ref && inline_sig_has_unbindable_type(call_func_sym->type.ref))
      force_always_inline = 0;
    /* Token replay binds the body's names in the caller's scope and gives a
     * `static` local per site, so such an always_inline body stays a call. */
    if (force_always_inline && inline_fn && inline_fn->func_str &&
        (inline_body_has_static_local(inline_fn->func_str) ||
         inline_body_has_unsafe_shadowed_ident(inline_fn->func_str, call_func_sym)))
      force_always_inline = 0;
    /* A body that uses __builtin_return / __builtin_apply / __builtin_apply_args
     * returns from, or captures the frame of, the function that contains it:
     * expanded into a caller, those return from / capture the caller.  The
     * auto-inline, called-once and nested routes decline such bodies through
     * inline_body_has_apply_args; this route must decline them too
     * (docs/bugs/builtin-return-in-inlined-body-returns-from-caller.md). */
    if (force_always_inline && inline_fn && inline_fn->func_str &&
        (inline_body_has_apply_args(inline_fn->func_str) || body_uses_frame_builtins(inline_fn->func_str)))
      force_always_inline = 0;
    /* Note: has_inline_asm no longer blocks always_inline expansion.
     * tccasm.c's maybe_substitute_inline_const_arg() substitutes constant
     * arguments for 'n'/'i' asm constraints during inline replay, so
     * always_inline+asm functions with constant call-site arguments work
     * correctly (e.g. pr27528: insn1(2), insn1(400), insn1(__LINE__)).
     * For non-constant arguments, the constraint check still reports an error
     * at the call site — the same behaviour as GCC always_inline. */
    if (force_always_inline && inline_fn && ((call_func_sym->type.ref->type.t & VT_BTYPE) != VT_VOID) &&
        !inline_body_has_return_stmt(inline_fn->func_str))
    {
      /* A non-void always_inline body that falls through without any
       * explicit return cannot currently be replayed safely at the call
       * site. Keep it as a normal inline call so we warn but don't crash. */
      force_always_inline = 0;
    }
    /* Eval-only candidates (func_eval_only_inline=1): body is larger than
     * the inline-expansion threshold but small enough to keep for constant
     * evaluation.  At a call site where every argument is a compile-time
     * constant, post-inline const-prop + DCE will collapse the body to
     * roughly the same code that try_inline_const_eval would have produced
     * — and without struct-return CTFE support, this is the only way to
     * fold struct-returning helpers like `Opcode make_opcode(...)`.
     * Reuse the existing inline-expansion machinery by treating eval-only
     * functions as auto-inlineable when all real args are VT_CONST. */
    /* Eval-only callees (body > auto-inline threshold but within the eval-
     * only cap) can still be inline-expanded at a given call site when every
     * argument is a compile-time constant: post-inline const-prop + DCE
     * collapses the body the same way CTFE would, and covers struct-return
     * helpers that CTFE currently skips (no composite-return support).
     *
     * saved_args[0..saved_arg_count-1] holds the user-visible args only —
     * sret-implicit args are consumed before the arg-parsing loop. */
    int eval_only_all_const = 0;
    /* When every call-site argument is a compile-time constant, allow
     * inlining larger bodies: post-inline const-prop + DCE will collapse
     * the expanded code.  This applies to any function whose token stream
     * was saved (func_auto_inline, func_eval_only_inline, or post-opt
     * retained), not just eval-only candidates.  Zero-arg callees also
     * qualify, but only if cached purity says CONST — i.e. no reads of
     * non-stack memory.  Without this purity guard, inlining a 0-arg
     * function that reads a global would let post-inline const-prop fold
     * the load to its initializer value, missing modifications by
     * other (also inlined) functions in the same caller. */
    if (!force_always_inline && call_func_sym && call_func_sym->type.ref &&
        !call_func_sym->type.ref->f.func_auto_inline &&
        saved_arg_count == nb_real_args &&
        inline_fn && inline_fn->func_str &&
        (saved_arg_count > 0 ||
         (tcc_ir_lookup_func_purity(tcc_state, func_cache_token(call_func_sym)) == TCC_FUNC_PURITY_CONST &&
          !inline_body_has_loops(inline_fn->func_str))))
    {
      int all_const = 1;
      for (int ai = 0; ai < saved_arg_count; ai++)
      {
        if ((saved_args[ai].r & (VT_VALMASK | VT_LVAL)) != VT_CONST)
        {
          all_const = 0;
          break;
        }
      }
      eval_only_all_const = all_const;

      /* Budget the *loop* bodies only, per calling function.
       *
       * "const-prop + DCE will collapse it" holds only if the optimizer can
       * fully unroll the loop.  A handful of such expansions do fold and are
       * worth it; a macro that emits hundreds does not -- it multiplies.
       * gcc-torture's builtin-bitops-1 is the case that matters: TEST(x, sfx)
       * makes ~220 const-arg calls into 32/64-iteration bit-loop helpers, which
       * cost 423 MB / 0.48 s on the host and killed the device tcc outright
       * with "memory full" at -O2.
       *
       * The budget is deliberately high and per-caller, not per-callee: below
       * it nothing changes at all, so ordinary code -- tcc's own sources
       * included -- compiles byte-identically, and only a caller that is
       * clearly abusing the path is cut off.  A flat ban here was tried first
       * and is NOT equivalent: it perturbed the self-host build and produced a
       * wild branch (92 gcc-torture HardFaults, all at the same PC).
       *
       * The has-loops scan runs only for a call that already qualifies, which
       * is a small set. */
#define CONST_LOOP_INLINE_BUDGET 16
      if (eval_only_all_const && saved_arg_count > 0 &&
          inline_body_has_loops(inline_fn->func_str))
      {
        if (tcc_state->const_loop_inline_used >= CONST_LOOP_INLINE_BUDGET)
          eval_only_all_const = 0;
        else
          tcc_state->const_loop_inline_used++;
      }
    }

    /* Skip inline expansion for eval-only functions whose constant result
     * is already cached by IPC — the original body creates merge points
     * that hurt value tracking in the caller.  Let IPC replace the call. */
    int skip_ipc_cached = 0;
    if (call_func_sym && call_func_sym->type.ref &&
        call_func_sym->type.ref->f.func_eval_only_inline && TCC_OPT(tcc_state, opt_ipc))
    {
      int64_t _v; int _b;
      if (tcc_ir_lookup_const_result(tcc_state, func_cache_token(call_func_sym), &_v, &_b))
        skip_ipc_cached = 1;
    }

    /* TCC_CALLED_ONCE_DBG: a called-once callee the site declines (budget, depth, asm...). */
    {
      static int dbg = -1;
      if (dbg < 0)
        dbg = getenv("TCC_CALLED_ONCE_DBG") != NULL;
      if (dbg && inline_fn && inline_fn->func_str && call_func_sym->type.ref && call_func_sym->type.ref->f.func_called_once &&
          !(tcc_state->inline_expansion_depth < 32 && inline_fn->func_str->len <= tcc_state->called_once_budget &&
            !has_addr_of_label && !has_inline_asm && !func_has_label_addr && !skip_ipc_cached))
      {
        extern const char *funcname;
        fprintf(stderr, "[ONCE] %s len=%d decline=%s budget=%d depth=%d caller=%s\n", func_name, inline_fn->func_str->len,
                inline_fn->func_str->len > tcc_state->called_once_budget ? "budget"
                : tcc_state->inline_expansion_depth >= 32                  ? "depth"
                                                                           : "site",
                tcc_state->called_once_budget, tcc_state->inline_expansion_depth, funcname ? funcname : "?");
      }
    }
    /* Auto-inline: expand small static/inline functions at -O1/-O2 when safe.
     * Don't auto-inline into functions that use computed gotos (&&label):
     * inlining increases register pressure which can force the IJMP codegen
     * to spill via push/bx without a matching pop, corrupting the stack.
     * Don't auto-inline functions that the IR optimizer would redirect to
     * __tcc_* helpers (mempcpy, memcpy, strcpy, etc.) — inlining them
     * prevents the redirect and preserves test-harness abort checks that
     * should be bypassed. */
    if (!force_always_inline && !has_addr_of_label && inline_fn && inline_fn->func_str &&
        (!has_inline_asm || (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("asm:machine_call") &&
                             inline_body_asm_is_machine(inline_fn->func_str))) &&
        !func_has_label_addr && call_func_sym->type.ref && !skip_ipc_cached &&
        (call_func_sym->type.ref->f.func_auto_inline || eval_only_all_const) &&
        /* Nothing runs after a call that does not return, so there is no call cost
         * to save: the expansion only adds its arguments to the caller, at every
         * site. always_inline does not come through here. */
        !sym_func_noreturn(call_func_sym) &&
        !call_func_sym->type.ref->f.func_noinline && (TCC_OPT(tcc_state, opt_inline_functions) || TCC_OPT(tcc_state, opt_inline_small)) &&
        !strbi_is_redirect_target(resolve_str_builtin_id(0, func_name)) &&
        /* Don't inline a nested function with parent-scope captures unless
         * those captures are reachable from the current scope.  Reachable
         * means the callee's lexical parent is either the current function
         * or one of its ancestors; in both cases the inlined body's chain-
         * or local-reads land on slots the current frame can still address.
         * Sibling/cousin calls would need a different chain pointer. */
        !(call_func_sym->a.nested_func &&
          nested_callee_has_genuine_capture(tcc_state, call_func_sym) &&
          !nested_callee_captures_reachable(tcc_state, call_func_sym,
                                            tcc_state->current_nested_func)) &&
        /* Only inline functions whose signature is safe: scalar/pointer params
         * that fit in 32-bit registers, and scalar or struct return types.
         * 64-bit types and struct *parameters* are not handled.  A called-once
         * function was already vetted by called_once_body_ok and binds any
         * parameter type the expansion supports; nesting is bounded so a deep
         * chain of them cannot exhaust the parser's stack, and the caller's
         * growth by the called_once_budget. */
        (call_func_sym->type.ref->f.func_called_once
             ? tcc_state->inline_expansion_depth < 32 && inline_fn->func_str->len <= tcc_state->called_once_budget
             : auto_inline_sig_ok(call_func_sym) && !inline_into_giant_caller(call_func_sym, inline_fn) &&
                   !inline_wrapper_cap_hit(call_func_sym, inline_fn) &&
                   /* a few-callers leaf: within its TU expansion count */
                   (!call_func_sym->type.ref->f.func_inl_few_callers || inline_fn->few_callers_left > 0 ||
                    inline_inside_moved_body()) &&
                   /* below the first level, within the caller's budget */
                   (!tcc_state->in_inline_expansion || inline_body_budget_free(call_func_sym, inline_fn) ||
                    inline_fn->func_str->len <= tcc_state->nested_inline_budget)) &&
        /* Don't inline if call-site argument count doesn't match the function's
         * actual parameter count.  This can happen when calling through a cast
         * to an incompatible function pointer type (e.g. ((int(*)(int))bar)(x)
         * where bar takes void).  Use nb_real_args to exclude the implicit sret
         * pointer that struct-returning calls add to nb_args. */
        auto_inline_param_count(call_func_sym) == (nb_args - nb_implicit_args) &&
        /* Non-wrapper call-heavy bodies retain the translation-unit expansion cap. */
        !(call_func_sym->type.ref->f.func_inline_call_heavy &&
          (!call_func_sym->type.ref->f.func_inl_wrapper ||
           tcc_ir_opt_pass_disabled("inline:wrapper_local_budget")) && inline_fn->inline_count >= 8) &&
        ((call_func_sym->type.ref->type.t & VT_BTYPE) == VT_VOID || inline_body_has_return_stmt(inline_fn->func_str)))
    {
      /* Safety: if the current outer macro stream is already reading from this
       * function's own func_str buffer, inlining would corrupt the stream after
       * end_macro() restores macro_ptr to a position inside func_str.  This can
       * happen when the call site is inside the standalone compile_ts replay of
       * the same function.  Fall back to a normal call in that case. */
      int *_fsb = tok_str_buf(inline_fn->func_str);
      int _fsl = inline_fn->func_str->len;
      if ((!macro_ptr || macro_ptr < _fsb || macro_ptr >= _fsb + _fsl ||
           tok_reading_compile_replay()) &&
          !inline_body_has_unsafe_shadowed_ident(inline_fn->func_str, call_func_sym) &&
          !inline_body_has_static_local(inline_fn->func_str) &&
          !inline_body_has_apply_args(inline_fn->func_str) &&
          !body_uses_frame_builtins(inline_fn->func_str) &&
          auto_inline_nonstatic_struct_body_ok(call_func_sym, inline_fn->func_str))
      {
        {
          static int dbg = -1;
          if (dbg < 0)
            dbg = getenv("TCC_INL_DBG") != NULL;
          if (dbg)
          {
            extern const char *funcname;
            fprintf(stderr, "[INLSITE] %s into %s depth=%d len=%d\n", get_tok_str(call_func_sym->v & ~SYM_FIELD, NULL),
                    funcname ? funcname : "?", tcc_state->inline_expansion_depth, inline_fn->func_str->len);
          }
        }
        if (TCC_LOG_INLINE_STRUCT)
          fprintf(stderr, "[auto-inline] callsite: inlining %s\n", get_tok_str(call_func_sym->v & ~SYM_FIELD, NULL));
        LOG_INLINE_STRUCT("[auto-inline] callsite: INLINING %s (ret_btype=%d nb_args=%d nb_implicit=%d)",
                          get_tok_str(call_func_sym->v & ~SYM_FIELD, NULL),
                          call_func_sym->type.ref ? (call_func_sym->type.ref->type.t & VT_BTYPE) : -1, nb_args,
                          nb_implicit_args);
        force_always_inline = 1;
        if (!tcc_state->in_inline_expansion && !nocode_wanted && inline_fn->leaf_ops > 0)
        {
          tcc_state->inline_leaf_sites++;
          tcc_state->inline_leaf_ops += inline_fn->leaf_ops;
          tcc_state->inline_leaf_backedges += inline_fn->leaf_backedges;
          tcc_state->inline_leaf_bounded += inline_fn->leaf_bounded;
        }
        if (call_func_sym->type.ref->f.func_inl_sret_loop ||
            !call_func_sym->type.ref->f.func_inl_wrapper || !inline_inside_wrapper())
          inline_fn->caller_count += inline_fn->caller_count < 3;
        if (call_func_sym->type.ref->f.func_inline_call_heavy)
          inline_fn->inline_count += inline_fn->inline_count < 15;
        if (call_func_sym->type.ref->f.func_inl_few_callers && !inline_inside_moved_body())
          inline_fn->few_callers_left--;
        if (call_func_sym->type.ref->f.func_called_once)
          tcc_state->called_once_budget -= inline_fn->func_str->len;
        else if (tcc_state->in_inline_expansion && !inline_body_budget_free(call_func_sym, inline_fn))
          tcc_state->nested_inline_budget -= inline_fn->func_str->len;
      }
      else if (TCC_LOG_INLINE_STRUCT)
      {
        int macro_in = !(!macro_ptr || macro_ptr < _fsb || macro_ptr >= _fsb + _fsl);
        int sh = inline_body_has_unsafe_shadowed_ident(inline_fn->func_str, call_func_sym);
        int sl = inline_body_has_static_local(inline_fn->func_str);
        int aa = inline_body_has_apply_args(inline_fn->func_str) ||
                 body_uses_frame_builtins(inline_fn->func_str);
        fprintf(stderr,
                "[auto-inline] callsite: skipping inline of %s "
                "(macro_in=%d shadow=%d static_local=%d apply_args=%d)\n",
                get_tok_str(call_func_sym->v & ~SYM_FIELD, NULL), macro_in, sh, sl, aa);
      }
    }
    else if (!force_always_inline && !has_addr_of_label && call_func_sym->type.ref &&
             call_func_sym->type.ref->f.func_auto_inline)
    {
      if (TCC_LOG_INLINE_STRUCT)
        fprintf(stderr,
                "[auto-inline] callsite: NOT inlining %s: inline_fn=%p func_str=%p opt=%d/%d sig_ok=%d void=%d "
                "has_ret=%d\n",
                get_tok_str(call_func_sym->v & ~SYM_FIELD, NULL), (void *)inline_fn,
                inline_fn ? (void *)inline_fn->func_str : NULL, TCC_OPT(tcc_state, opt_inline_functions),
                TCC_OPT(tcc_state, opt_inline_small), auto_inline_sig_ok(call_func_sym),
                (call_func_sym->type.ref->type.t & VT_BTYPE) == VT_VOID,
                inline_fn && inline_fn->func_str ? inline_body_has_return_stmt(inline_fn->func_str) : -1);
      LOG_INLINE_STRUCT("[auto-inline] callsite: NOT inlining %s: inline_fn=%p func_str=%p opt=%d/%d sig_ok=%d "
                        "void=%d has_ret=%d auto_inline=%d",
                        get_tok_str(call_func_sym->v & ~SYM_FIELD, NULL), (void *)inline_fn,
                        inline_fn ? (void *)inline_fn->func_str : NULL, TCC_OPT(tcc_state, opt_inline_functions),
                        TCC_OPT(tcc_state, opt_inline_small), auto_inline_sig_ok(call_func_sym),
                        (call_func_sym->type.ref->type.t & VT_BTYPE) == VT_VOID,
                        inline_fn && inline_fn->func_str ? inline_body_has_return_stmt(inline_fn->func_str) : -1,
                        call_func_sym->type.ref->f.func_auto_inline);
    }
    else if (!force_always_inline && call_func_sym && call_func_sym->type.ref)
    {
      LOG_INLINE_STRUCT("[auto-inline] callsite: SKIP %s: has_addr_of_label=%d func_auto_inline=%d",
                        get_tok_str(call_func_sym->v & ~SYM_FIELD, NULL), has_addr_of_label,
                        call_func_sym->type.ref->f.func_auto_inline);
    }
    if (self_call_here && tcc_state->self_calls_seen < 0xFFFF)
      tcc_state->self_calls_seen++; /* the next self-call is no longer the body's first */
    /* Guard head (docs/inline_guard_heads.md): its own call stays a call, being in progress. */
    if (!force_always_inline && !has_addr_of_label && !func_has_label_addr && call_func_sym->a.guard_head &&
        !tcc_state->check_only && !nocode_wanted && TCC_OPT(tcc_state, optimize) >= 2 &&
        !TCC_OPT(tcc_state, optimize_size) && !tcc_ir_opt_pass_disabled("inline:guard_head") &&
        call_func_sym->type.ref && !sym_func_noreturn(call_func_sym) &&
        !call_func_sym->type.ref->f.func_noinline &&
        tcc_state->inline_expansion_depth < INLINE_NEST_MAX && !inline_expansion_in_progress(call_func_sym) &&
        auto_inline_param_count(call_func_sym) == (nb_args - nb_implicit_args))
    {
      InlineFunc *guard = guard_head_lookup(tcc_state, call_func_sym);
      if (guard && !inline_body_has_unsafe_shadowed_ident(guard->func_str, call_func_sym) &&
          !guard_head_captures_local(INLINE_RARE(guard, guard_free)))
      {
        inline_fn = guard;
        force_always_inline = 1;
      }
    }
    /* (the address-of-label route binds as the always_inline one does: not a
     * _Complex or vector signature) */
    if (inline_fn && inline_fn->func_str &&
        ((has_addr_of_label && !inline_sig_has_unbindable_type(call_func_sym->type.ref)) || force_always_inline))
    {
      /* The frame objects this expansion allocates, its parameter copies
       * first, die with it (tcc_ir_frame_scope_end). Taken here, where every
       * route into the expansion meets: set only on the auto-inline route it
       * stayed 0 for an always_inline or `inline` callee, and the scope end
       * then cut the lifetime of every object of the caller -- GNU make's
       * target_environment laid its locals over its live hash table and
       * corrupted the heap. */
      inl_first_obj = tcc_state->ir ? tcc_state->ir->frame_obj_count : 0;
#if defined(CONFIG_TCC_DEBUG) && CONFIG_TCC_DEBUG_ENV
      inl_first_var = tcc_state->ir ? tcc_state->ir->next_local_variable : 0;
      inl_first_insn = tcc_state->ir ? tcc_state->ir->next_instruction_index : 0;
#endif
      /* --- 1. NOP out FUNCPARAMVALs for this call --- */
      if (ir_idx_before_first_param >= 0)
      {
        int current_end = tcc_state->ir->next_instruction_index;
        for (int ii = ir_idx_before_first_param; ii < current_end; ii++)
        {
          if (tcc_state->ir->compact_instructions[ii].op == TCCIR_OP_FUNCPARAMVAL)
          {
            IROperand src2 = tcc_ir_get_src2(tcc_state->ir, ii);
            if (TCCIR_DECODE_CALL_ID(src2.u.imm32) == call_id)
              tcc_state->ir->compact_instructions[ii].op = TCCIR_OP_NOP;
          }
        }
      }
      else
      {
        /* No args — just roll back any FUNCPARAMVOID */
        tcc_state->ir->next_instruction_index = ir_idx_before_args;
      }
      /* The sret pointer went out ahead of the argument span: with no call
       * left to take it, it kept the return buffer's address escaping and
       * its frame slot reserved. */
      if (sret_param_idx >= 0 && sret_param_idx < tcc_state->ir->next_instruction_index &&
          tcc_state->ir->compact_instructions[sret_param_idx].op == TCCIR_OP_FUNCPARAMVAL)
        tcc_state->ir->compact_instructions[sret_param_idx].op = TCCIR_OP_NOP;

      /* An inlined nested function call is not a real call (and emits no
       * SET_CHAIN): the inlined body accesses parent variables directly. */
      if (call_nf && call_nf->nb_real_calls > 0)
        call_nf->nb_real_calls--;

      /* --- 2. Create parameter locals and store arguments --- */
      Sym *saved_local = local_stack;
      int saved_local_scope = local_scope;
      int saved_inline_const_arg_count = tcc_state->inline_const_arg_count;
      tcc_state->inline_const_arg_count = 0;
      ++local_scope;            /* shadow caller's same-named variables */
      /* The body binds its definition's parameters: an old-style one keeps
       * them when a prototype (the call's type, s) is in scope. */
      Sym *def_ref = call_func_sym && (call_func_sym->type.t & VT_BTYPE) == VT_FUNC && call_func_sym->type.ref &&
                             call_func_sym->type.ref->f.func_type == FUNC_OLD
                         ? call_func_sym->type.ref
                         : s;
      const int saved_param_bounds = ubsan_param_bounds_mark(); /* -fsanitize=bounds */
      Sym *param_sym = sym_first(def_ref); /* first parameter from function type */
      /* a self-call expanded one level: its parameters, for tail recursion inside it.
         They go straight to the record the expansion claims below (nothing in
         the replay claims one: a self-call expands at depth 0 only), not into
         an array in this frame, which is on the parser's recursive path. */
      int self_exp_np = 0;
      for (int pi = 0; pi < nb_args && param_sym; pi++, param_sym = param_sym->next)
      {
        int psize, palign;
        psize = type_size(&param_sym->type, &palign);
        if (psize < 4)
          psize = 4;
        if (palign < 4)
          palign = 4;
        loc = tcc_ir_frame_alloc(loc, psize, -palign);

        /* Push parameter symbol FIRST so it gets a vreg assigned.
         * Unnamed parameters (v == 0) would crash sym_push because
         * table_ident[0 - TOK_IDENT] is out of bounds.  Use an
         * anonymous symbol index so they bypass the token table. */
        int pv = param_sym->v & ~SYM_FIELD;
        if (pv == 0)
          pv = anon_sym++;
        /* The prototype's type drops `volatile`; the body's parameter keeps it. */
        CType bind_type = param_sym->type;
        if (param_sym->a.param_volatile)
          bind_type.t |= VT_VOLATILE;
        Sym *psym = sym_push(pv, &bind_type, VT_LOCAL | VT_LVAL, loc);
        if (self_call_here && self_exp_np < 16 && tcc_state->ir && tcc_state->ir->nb_self_exp < 4)
          tcc_state->ir->self_exp[tcc_state->ir->nb_self_exp].pvr[self_exp_np] = psym->vreg;
        self_exp_np++;
        psym->a.param_array = param_sym->a.param_array; /* -Wsizeof-array-argument */
        psym->yasc = YASC_BODY_PARAM;
        /* -Wlifetime: the callee's parameter, its compile reports what the
           body does with it; binding the argument is the call's */
        if (tcc_state->ir->lt_on)
          tcc_ir_lt_inline_param(tcc_state->ir, psym->vreg, call_func_sym, pi);
        /* -Wtainted-format: the expansion is a call for the summaries */
        if (tcc_state->ir->taint_on && !tcc_state->in_inline_expansion)
          tcc_ir_taint_inline_param(tcc_state->ir, pi, psym);
        SValue arg_val = saved_args[pi];
        inline_eval_cast_arg_to_param(&arg_val, &param_sym->type);
        /* A K&R definition's caller passes the promoted argument and the
         * callee converts it to the parameter's type on entry (C11 6.9.1p10):
         * so must the expansion.  Bound unconverted, `if (c < 0)` with a
         * `signed char c` tested the int 200 and skipped the work. */
        if (def_ref->f.func_type == FUNC_OLD && inline_knr_arg_needs_conversion(&arg_val.type, &param_sym->type))
        {
          vpushv(&arg_val);
          gen_cast(&param_sym->type);
          tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
          arg_val = *vtop;
          vtop--;
        }

        /* Only record the constant when the body never writes/addresses the
         * parameter: tccasm.c's maybe_substitute_inline_const_arg() feeds it to
         * inline-asm operands, and if the body assigns to the parameter first,
         * the asm must see the new value, not the argument. */
        if (force_always_inline && inline_arg_is_constant_like(&saved_args[pi]) &&
            !inline_body_writes_ident(inline_fn ? inline_fn->func_str : NULL, pv) &&
            tcc_state->inline_const_arg_count < countof(tcc_state->inline_const_args))
        {
          int map_idx = tcc_state->inline_const_arg_count++;
          tcc_state->inline_const_args[map_idx].vreg = psym->vreg;
          tcc_state->inline_const_args[map_idx].stack_offset = loc;
          tcc_state->inline_const_args[map_idx].value = arg_val;
        }

        /* Store argument to local via IR.  If the argument is a 64-bit
         * lval (a dereferenced long long* or double*, a double member),
         * emit an explicit LOAD into a temp first.  The 64-bit STORE
         * backend cannot split a DEREF source via mach_make_hi_half
         * (it needs a register pair, not a pointer). */
        if ((arg_val.r & VT_LVAL) && tcc_is_64bit_type(arg_val.type.t))
        {
          SValue load_dst;
          svalue_init(&load_dst);
          load_dst.type = arg_val.type;
          load_dst.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
          load_dst.r = 0;
          load_dst.c.i = 0;
          tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, &arg_val, NULL, &load_dst);
          arg_val.vr = load_dst.vr;
          arg_val.r = 0;
        }
        SValue store_dst;
        svalue_init(&store_dst);
        store_dst.type = bind_type;
        store_dst.r = VT_LOCAL | VT_LVAL;
        store_dst.vr = psym->vreg;
        store_dst.c.i = loc;
        if ((param_sym->type.t & VT_BTYPE) == VT_STRUCT && !(param_sym->type.t & VT_VECTOR))
        {
          /* A struct argument of any size is the struct itself (AAPCS32 by
           * value): copy it into the parameter's slot. */
          vset(&store_dst.type, store_dst.r, store_dst.c.i);
          vtop->vr = store_dst.vr;
          vpushv(&arg_val);
          vstore();
          vtop--;
        }
        else
        {
          tcc_ir_put(tcc_state->ir, TCCIR_OP_STORE, &arg_val, NULL, &store_dst);
        }
        /* -fsanitize=bounds: `char s[16]` keeps its end in the inlined body
           (a parameter `p[n]` makes the function not inlinable) */
        if (ubsan_param_bound_wanted(param_sym, 0))
        {
          vset(&psym->type, VT_LOCAL | VT_LVAL, loc);
          vtop->sym = psym;
          vtop->vr = psym->vreg;
          ubsan_param_bound(param_sym, 0);
        }
        /* Propagate const_init_data from the call-site argument to the
         * inlined parameter's Sym so compile-time vector folding can
         * cascade through the inlined body. */
        if ((param_sym->type.t & VT_VECTOR) && psize <= 256)
        {
          unsigned char *arg_data = find_sv_const_init(&saved_args[pi], psize);
          if (!arg_data && pi < saved_arg_count && saved_args_cid[pi] &&
              saved_args_cid_size[pi] >= psize)
            arg_data = saved_args_cid[pi];
          if (arg_data)
          {
            SymLocalFacts *f = sym_facts(psym);
            f->const_init_data = tcc_malloc(psize);
            memcpy(f->const_init_data, arg_data, psize);
            f->const_init_size = psize;
            f->const_init_valid = 1;
          }
        }
      }
      /* -Wlifetime: the arguments are bound; an inout one's members are
         forgotten from here, as at a call after its arguments */
      if (tcc_state->ir->lt_on)
        tcc_ir_lt_inline_bound(tcc_state->ir);

      /* --- 3. Save parser/codegen state --- */
      CType saved_func_vt = func_vt;
      int saved_func_var = func_var;
      int saved_func_has_label_addr = func_has_label_addr;
      int saved_rsym = rsym;
      const char *saved_funcname = funcname;
      struct scope *saved_root_scope = root_scope;
      /* Save inline-expansion state so nested inline expansions (e.g. a
       * nested function inlined inside the body of another inlined function)
       * can restore the outer expansion's state.  Without this, the inner
       * expansion's exit clears in_inline_expansion to 0, and the outer
       * body's `return` then emits a real RETURNVALUE instead of the
       * store-to-inline_return_loc + jump-to-rsym pattern. */
      uint8_t saved_in_inline_expansion = tcc_state->in_inline_expansion;
      /* the body is parsed in its own file's dialect, not the caller's */
      uint8_t saved_yasc = tcc_state->yasc;
      tcc_state->yasc = tcc_state->nb_yasc_files && inline_fn->filename && tcc_yasc_file(tcc_state, inline_fn->filename);
      /* its diagnostics name its own file, and are quiet when that is a
         system header */
      const char *saved_diag_replay_file = tcc_state->diag_replay_file;
      if (inline_fn->filename)
        tcc_state->diag_replay_file = inline_fn->filename;
      const unsigned saved_diag_parse = tcc_diag_parse_enter(tcc_state);
      int saved_inline_return_loc = tcc_state->inline_return_loc;
      int saved_inline_return_vr = tcc_state->inline_return_vr;
      uint8_t saved_inline_return_redirected = tcc_state->inline_return_redirected;
      uint8_t saved_inline_return_copied = tcc_state->inline_return_copied;

      /* Set up inline function context */
      func_vt = s->type; /* return type */
      func_var = (s->f.func_type == FUNC_ELLIPSIS);
      rsym = -1; /* fresh return-jump chain */

      /* Allocate return value local for non-void functions */
      int is_void_inline = ((func_vt.t & VT_BTYPE) == VT_VOID);
      int inline_ret_loc = 0;
      int inline_ret_vr = -1;
      if (!is_void_inline)
      {
        /* `ret.c.i != 0` is the "an sret buffer really was allocated" test.
         * Local slots are carved out of `loc`, which starts at 0 and only
         * decrements, so a genuine slot offset is always negative and 0 can
         * only mean the sret setup never ran -- which is exactly the case
         * when the call is being inlined instead of emitted.  Trusting the 0
         * put the return temporary at frame offset 0 while nothing reserved
         * space for it, so a struct return wrote straight over the saved
         * registers and the caller's frame: gcc.c-torture builtins/pr22237
         * memmove'd 256 bytes to [sp] under a `push {r4, lr}` and returned
         * through a clobbered lr. */
        if (ret_nregs == 0 && saved_scratch->ret.c.i != 0)
        {
          /* Struct return via sret: reuse the sret buffer that was already
           * allocated (at ret.c.i) instead of allocating a separate slot.
           * This avoids a redundant memmove from inline_ret_loc → sret. */
          inline_ret_loc = saved_scratch->ret.c.i;
          LOG_INLINE_STRUCT("[inline-struct] reusing sret buffer at %d as inline_ret_loc",
                            (int)saved_scratch->ret.c.i);
        }
        else
        {
          int rsize, ralign;
          rsize = type_size(&func_vt, &ralign);
          if (rsize < 4)
            rsize = 4;
          if (ralign < 4)
            ralign = 4;
          loc = tcc_ir_frame_alloc(loc, rsize, -ralign);
          inline_ret_loc = loc;
        }

        /* Bind a variable vreg to that slot for single-word integer and
         * pointer returns, exactly as sym_push() does for a scalar local.  The
         * slot stays reserved -- the allocator may still spill to it -- but
         * with a vreg the value can live in a register instead of paying a
         * store on every `return` path and a load at the join.  That round trip
         * is the whole cost difference between an inlined body and the same
         * code written out by hand.
         *
         * A VAR, not a TEMP: a body with several `return`s defines the value
         * more than once, and the passes that assume a temp has a single def
         * miscompile that (an inlined three-way `return` in lib/fp/soft turned
         * subnormal d2f results into the smallest normal).  A VAR is the
         * representation those passes already expect to be assigned twice.
         *
         * Word-size integers and pointers only: 64-bit and floating returns
         * need the pair/FP marking the allocator keys off, and a struct
         * return's slot is the sret buffer the callee stores through. */
        int rbt = func_vt.t & VT_BTYPE;
        if (ret_nregs > 0 &&
            (rbt == VT_BOOL || rbt == VT_BYTE || rbt == VT_SHORT || rbt == VT_INT || rbt == VT_PTR) &&
            !(func_vt.t & (VT_ARRAY | VT_VLA | VT_COMPLEX | VT_VECTOR | VT_VOLATILE)))
        {
          inline_ret_vr = tcc_ir_get_vreg_var(tcc_state->ir);
          if (inline_ret_vr >= 0)
          {
            tcc_ir_assign_physical_register(tcc_state->ir, inline_ret_vr, inline_ret_loc, -1, -1);
            tcc_ir_set_original_offset(tcc_state->ir, inline_ret_vr, inline_ret_loc);
            /* LP64: a pointer result is 64-bit -- untyped, the vreg got a
               4-byte home the 8-byte value overran (mibench_stringsearch: an
               inlined `char *run_search()` overwrote the checksum beside it) */
            if (PTR_SIZE == 8 && rbt == VT_PTR)
              tcc_ir_set_llong_type(tcc_state->ir, inline_ret_vr);
          }
        }
      }

      /* Set inline expansion flags.
       * Store the current local_scope level (= saved_local_scope + 1 after the
       * ++local_scope above).  The compound-block '}' handler uses this to
       * suppress next() ONLY for the outermost function-body '}' of the inline
       * expansion and NOT for nested '{...}' blocks inside the inline body. */
      tcc_state->in_inline_expansion = local_scope;
      if (!saved_in_inline_expansion && tcc_state->ir && (tcc_state->ir->lt_on || tcc_state->ir->ab_on))
        tcc_ir_lt_inline_mark(tcc_state->ir, 1);
      if (!saved_in_inline_expansion && tcc_state->ir && tcc_state->ir->taint_on)
        tcc_ir_taint_inline_mark(tcc_state->ir, 1, call_func_sym, -1);
      inline_fn->expanded = 1;
      tcc_state->inline_return_loc = inline_ret_loc;
      tcc_state->inline_return_vr = inline_ret_vr;
      tcc_state->inline_return_redirected = 0;
      tcc_state->inline_return_copied = 0;
      if (tcc_state->inline_expansion_depth < INLINE_NEST_MAX)
      {
        tcc_state->inline_expansion_syms[tcc_state->inline_expansion_depth] = call_func_sym;
        tcc_state->inline_src_funcs[tcc_state->inline_expansion_depth] = call_func_sym->v & ~SYM_FIELD;
        tcc_state->inline_src_files[tcc_state->inline_expansion_depth] = inline_fn->filename;
      }
      tcc_state->inline_expansion_depth++;
      root_scope = cur_scope;

      /* --- 4. Replay inline function body --- */
      const int self_exp_head = tcc_state->ir ? tcc_state->ir->next_instruction_index : -1;
      int saved_tok = tok;
      CValue saved_tokc = tokc;
      int *inline_label_tokens = NULL;
      int nb_inline_label_tokens = 0;
      Sym **saved_inline_labels =
          inline_hide_label_bindings(inline_fn->func_str, &inline_label_tokens, &nb_inline_label_tokens);

      TokenString *inline_ts = tok_str_alloc();
      inline_ts->data.str = tok_str_buf(inline_fn->func_str);
      inline_ts->allocated_len = 1;
      inline_ts->len = inline_fn->func_str->len;
      inline_ts->src = inline_fn->func_str; /* its warnings' quiet ranges */
      int saved_pack[PACK_STACK_SIZE + 1];
      pp_pack_enter(tcc_state, inline_fn->pack, saved_pack);
      OptSnap saved_snap;
      opt_snap_enter(tcc_state, &inline_fn->opts, &saved_snap);
      const int saved_anchor = tcc_diag_anchor_enter(tcc_state, inline_fn->anchor); /* the callee speaks */
      replay_body_recovering(inline_ts, call_func_sym); /* begin_macro, block(0), end_macro */
      opt_snap_leave(tcc_state, &saved_snap);
      tcc_state->diag_anchor = saved_anchor;
      pp_pack_leave(tcc_state, saved_pack);
      inline_restore_label_bindings(inline_label_tokens, saved_inline_labels, nb_inline_label_tokens);

      tok = saved_tok;
      tokc = saved_tokc;

      /* --- 5. Backpatch return jumps --- */
      tcc_ir_backpatch_to_here(tcc_state->ir, rsym);
      /* the one level of a self-call: where its body and returns are */
      if (call_func_sym == tcc_state->cur_func_sym && !saved_in_inline_expansion && inline_ret_vr >= 0 &&
          tcc_state->ir && tcc_state->ir->nb_self_exp < 4 && self_exp_np == nb_args && self_exp_np <= 16 &&
          self_exp_head >= 0 && TCC_OPT(tcc_state, optimize) >= 2)
      {
        TCCIRState *xir = tcc_state->ir;
        int k = xir->nb_self_exp++;
        xir->self_exp[k].head = self_exp_head;
        xir->self_exp[k].end = xir->next_instruction_index;
        xir->self_exp[k].ret_vr = inline_ret_vr;
        xir->self_exp[k].nparams = self_exp_np;
      }
      /* -Wlifetime: the result is as maybe as the call's type says */
      if (!saved_in_inline_expansion && inline_ret_vr >= 0 && tcc_state->ir && tcc_state->ir->lt_on)
        tcc_ir_lt_inline_result(tcc_state->ir, inline_ret_vr, s);
      if (!saved_in_inline_expansion && tcc_state->ir && tcc_state->ir->taint_on)
        tcc_ir_taint_inline_mark(tcc_state->ir, 0, NULL, inline_ret_vr);

      /* --- 6. Restore state --- */
      /* Read back inline_return_loc: the struct return handler may have
       * redirected it to point at the source local (skipping a memmove). */
      inline_ret_loc = tcc_state->inline_return_loc;
      /* -Wlifetime: a borrowing struct's result borrows what the call's type says */
      if (!saved_in_inline_expansion && !is_void_inline && tcc_state->ir && tcc_state->ir->lt_on)
        tcc_ir_lt_inline_sresult(tcc_state->ir, inline_ret_loc, s, call_func_sym);
      /* The callee's objects die here; the local its return was redirected
       * into (inline_return_redirected) is the caller's value and lives on. */
      if (tcc_state->ir)
        tcc_ir_frame_scope_end(tcc_state->ir, inl_first_obj, tcc_state->ir->next_instruction_index,
                               tcc_state->inline_return_redirected ? inline_ret_loc : 1);
      if (tcc_state->ir)
        tcc_ir_exec_var_scope(tcc_state->ir, inl_first_var, inl_first_insn);
      if (!saved_in_inline_expansion && tcc_state->in_inline_expansion && tcc_state->ir && (tcc_state->ir->lt_on || tcc_state->ir->ab_on))
        tcc_ir_lt_inline_mark(tcc_state->ir, 0);
      tcc_state->in_inline_expansion = saved_in_inline_expansion;
      ubsan_param_bounds_release(saved_param_bounds); /* the callee's parameters are gone */
      tcc_state->yasc = saved_yasc;
      tcc_state->diag_replay_file = saved_diag_replay_file;
      tcc_diag_parse_leave(tcc_state, saved_diag_parse);
      tcc_state->inline_return_loc = saved_inline_return_loc;
      tcc_state->inline_return_vr = saved_inline_return_vr;
      tcc_state->inline_return_redirected = saved_inline_return_redirected;
      tcc_state->inline_return_copied = saved_inline_return_copied;
      tcc_state->inline_expansion_depth--;
      func_vt = saved_func_vt;
      func_var = saved_func_var;
      func_has_label_addr = saved_func_has_label_addr;
      rsym = saved_rsym;
      funcname = saved_funcname;
      root_scope = saved_root_scope;
      tcc_state->inline_const_arg_count = saved_inline_const_arg_count;
      sym_pop(&local_stack, saved_local, 0);
      local_scope = saved_local_scope;

      /* --- 7. Handle result on vstack --- */
      if (is_void_inline)
      {
        /* Replace function pointer with void placeholder */
        vtop->type.t = VT_VOID;
        vtop->type.ref = NULL;
        vtop->r = VT_CONST;
        vtop->vr = -1;
        vtop->c.i = 0;
      }
      else
      {
        /* Replace function pointer with return value lvalue.
         * Clear sym: the original entry had sym=call_func_sym (the inlined
         * function).  If left non-NULL it would be visible to downstream
         * call processing (e.g. (*foo())->bar(0) would see sym=foo when
         * processing the bar call), triggering a spurious second inline.
         * A view result borrowing parameters: as writable as the arguments
         * (yasc_call_result_access), as a real call's. */
        vtop->type = ra_mask ? saved_scratch->ret.type : s->type;
        vtop->r = VT_LOCAL | VT_LVAL;
        vtop->vr = inline_ret_vr;
        vtop->c.i = inline_ret_loc;
        vtop->sym = NULL;
      }
      inlined = 1;
    }
    else
    {
      /* No special call-site inline requirement found, or InlineFunc not found - normal call */
      goto normal_call;
    }
  }
  else
  {
  normal_call:;
    if (call_func_sym && call_func_sym->type.ref && call_func_sym->type.ref->f.func_alwinl)
    {
      call_func_sym->type.ref->f.func_outofline_needed = 1;
    }
    if (TCC_LOG_INLINE_STRUCT && call_func_sym && call_func_sym->type.ref &&
        call_func_sym->type.ref->f.func_auto_inline)
      fprintf(stderr, "[auto-inline] normal_call: NOT inlined %s\n", get_tok_str(call_func_sym->v & ~SYM_FIELD, NULL));

    int return_vreg = -1;
    if (NOEVAL_WANTED)
    {
      /* When in sizeof/typeof context, skip IR emission but still handle stack */
      --vtop;
    }
    else if ((s->type.t & VT_BTYPE) == VT_VOID || vfp_ret_words)
    {
      /* In IR mode, make sure the call target is a VALUE (register/temp),
       * not an lvalue. Indirect calls like tabl1[i]() produce an lvalue
       * (memory reference) for tabl1[i]; we must LOAD it to get the actual
       * function pointer value before emitting FUNCCALL.
       * NOTE: We check s->type.t (the function's return type), not vtop->type.t
       * (which is VT_FUNC for function pointers). */
      SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, nb_args);
      /* Emit FUNCPARAMVOID for 0-arg calls so backend creates a call site */
      if (nb_args == 0)
      {
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVOID, NULL, &call_id_sv, NULL);
      }
      /* For indirect calls (VT_LVAL set), emit a LOAD to get the function pointer value */
      SValue call_target = *vtop;
      if (vtop->r & VT_LVAL)
      {
        SValue load_dest;
        svalue_init(&load_dest);
        load_dest.type = vtop->type;
        load_dest.r = 0;
        load_dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, vtop, NULL, &load_dest);
        call_target = load_dest;
        call_target.r &= ~VT_LVAL; /* Clear VT_LVAL since we now have the value */
      }
      nested_emit_set_chain(set_chain_level);
      tcc_state->regpair_direct_call = regpair_callee;
      tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &call_target, &call_id_sv, NULL);
      tcc_state->regpair_direct_call = NULL;
      if (s && s->f.func_type == FUNC_ELLIPSIS && tcc_state->ir && tcc_state->ir->next_instruction_index > 0)
        tcc_state->ir->compact_instructions[tcc_state->ir->next_instruction_index - 1].is_variadic_call = 1;
      --vtop;
    }
    else
    {
      SValue dest;
      svalue_init(&dest);
      if (nb_args == 0)
      {
        SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, 0);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVOID, NULL, &call_id_sv, NULL);
      }
      /* Use the actual return type so 64-bit/float returns are modeled correctly
       * (e.g., __aeabi_f2d returns a double in R0:R1). */
      dest.type = saved_scratch->ret.type;
      dest.r = 0;
      dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
      return_vreg = dest.vr;

      /* For indirect calls (VT_LVAL set), emit a LOAD to get the function pointer value */
      SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, nb_args);
      SValue call_target = *vtop;
      if (vtop->r & VT_LVAL)
      {
        SValue load_dest;
        svalue_init(&load_dest);
        load_dest.type = vtop->type;
        load_dest.r = 0;
        load_dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, vtop, NULL, &load_dest);
        call_target = load_dest;
        call_target.r &= ~VT_LVAL; /* Clear VT_LVAL since we now have the value */
      }
      nested_emit_set_chain(set_chain_level);
      tcc_state->regpair_direct_call = regpair_callee;
      tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVAL, &call_target, &call_id_sv, &dest);
      tcc_state->regpair_direct_call = NULL;
      if (s && s->f.func_type == FUNC_ELLIPSIS && tcc_state->ir && tcc_state->ir->next_instruction_index > 0)
        tcc_state->ir->compact_instructions[tcc_state->ir->next_instruction_index - 1].is_variadic_call = 1;
      --vtop;
    }

    if (ret_nregs < 0)
    {
      vsetc(&saved_scratch->ret.type, saved_scratch->ret.r, &saved_scratch->ret.c);
#ifdef TCC_TARGET_RISCV64
      arch_transfer_ret_regs(1);
#endif
    }
    else if (ret_nregs == 0)
    {
      /* Returned in s0..s(n-1): store them into the buffer before anything
       * else can run (the store must follow the call directly). */
      if (vfp_ret_words && !NOEVAL_WANTED)
      {
        const int cid = gen_vfp_ret_transfer(&saved_scratch->vfp_ret_ptr, vfp_ret_words, 0);
        tcc_ir_frame_note_sret_call(cid, type_size(&s->type, &align));
      }
      /* Struct returned via sret pointer: the callee already wrote to the
       * sret buffer. Just push the buffer location as an lvalue. */
      vsetc(&saved_scratch->ret.type, saved_scratch->ret.r, &saved_scratch->ret.c);
      /* Do NOT set vtop->vr = return_vreg - there's no return register for sret.
       * If NRVO redirected the sret buffer to a named local, tag the result
       * with that local's vreg so IR analyses see writes (via the call) and
       * later reads as belonging to the same variable. */
      if (nrvo_call_vreg != -1)
        vtop->vr = nrvo_call_vreg;
      /* Register-deref NRVO: the result is a deref through the destination
       * address vreg.  ret.r was set to VT_LVAL (valmask 0); tag the vreg so
       * the following vstore sees src and dst sharing the same address vreg
       * and elides the copy. */
      else if (nrvo_call_ptr_vreg != -1)
        vtop->vr = nrvo_call_ptr_vreg;
    }
    else
    {
      /* return value */
      n = ret_nregs;
      while (n > 1)
      {
        int rc = RC_RET(saved_scratch->ret.type.t);
        /* We assume that when a structure is returned in multiple
           registers, their classes are consecutive values of the
           suite s(n) = 2^n */
        rc <<= --n;
        for (r = 0; r < NB_REGS; ++r)
          if (reg_classes[r] & rc)
            break;
        vsetc(&saved_scratch->ret.type, r, &saved_scratch->ret.c);
        vtop->vr = return_vreg;
      }
      vsetc(&saved_scratch->ret.type, saved_scratch->ret.r, &saved_scratch->ret.c);
      vtop->vr = return_vreg;

#ifdef TCC_TARGET_X86_64
      if (type_is_half(&s->type) && !(s->type.t & VT_COMPLEX))
      {
        CType half = {s->type.t & ~(VT_CONSTANT | VT_VOLATILE), NULL};
        if (NOEVAL_WANTED)
          vtop->type = half;
        else
          gen_reinterpret(&half);
      }
#endif
      /* handle packed struct return */
      /* A _Complex returned in a register is parked in a frame temporary like
       * a small struct and then used as an lvalue; complex arithmetic,
       * __real__/__imag__ and stores address the value in memory.  A packed
       * _Complex char/short left in its register was stored as if the value
       * were the address of one (`_Complex short r = f();` copied from the
       * address 0x00100007). */
      if ((((s->type.t & VT_BTYPE) == VT_STRUCT) || (s->type.t & VT_COMPLEX)) && ret_nregs)
      {
        int addr, offset;

        size = type_size(&s->type, &align);
        /* We're writing whole regs often, make sure there's enough
           space.  Assume register size is power of 2.  */
        size = (size + regsize - 1) & -regsize;
        if (ret_align > align)
          align = ret_align;
        loc = tcc_ir_frame_alloc_ret_temp(loc, size, -align);
        tcc_ir_frame_note_type(loc, &s->type);
        addr = loc;
        offset = 0;
        if (regpair_callee)
        {
          regpair_store_call_result(&s->type, addr);
          ret_nregs = 0;
        }
        while (ret_nregs)
        {
          vset(&saved_scratch->ret.type, VT_LOCAL | VT_LVAL, addr + offset);
          vswap();
          vstore();
          vtop--;
          print_vstack("unary, function call(2)");
          if (--ret_nregs == 0)
            break;
          offset += regsize;
        }
        vset(&s->type, VT_LOCAL | VT_LVAL, addr);
      }

      /* A char/short/_Bool call has the function's return type.  Where the
         callee may leave the register's upper bits dirty (PROMOTE_RET) the
         value is also cast again before use; elsewhere it arrives extended. */
      t = s->type.t & VT_BTYPE;
      if (t == VT_BYTE || t == VT_SHORT || t == VT_BOOL)
      {
        vtop->type = s->type;
        vtop->type.t &= ~(VT_CONSTANT | VT_VOLATILE);
#ifdef PROMOTE_RET
        vtop->r |= BFVAL(VT_MUSTCAST, 1);
#endif
      }

      /* Restore VT_COMPLEX for complex types returned in registers.
       * gfunc_sret() sets ret.type to VT_INT for small types (size <= 4),
       * but the caller needs VT_COMPLEX to properly handle __real__/__imag__
       * extraction.  The value in the register is packed:
       *   _Complex char:  byte 0 = real, byte 1 = imag  (total 2 bytes in r0)
       *   _Complex short: low 16 = real, high 16 = imag  (total 4 bytes in r0)
       */
      if (s->type.t & VT_COMPLEX)
      {
        vtop->type = s->type;
      }
    }
  } /* end of else block for non-folded function calls */
  saved_scratch->saved_arg_count = saved_arg_count;
  funcall_scratch_pop_free(saved_scratch);
  if (s->f.func_noreturn ||
      (call_func_sym && (call_func_sym->type.t & VT_BTYPE) == VT_FUNC && sym_flag(call_func_sym, SYMF_NORETURN_FOUND)))
  {
    if (debug_modes)
      tcc_tcov_block_end(tcc_state, -1);
    CODE_OFF();
  }
}

/* Temp slots pinned by this call's arguments are free again once it is lowered. */
void unary_funcall(void)
{
  unsigned saved_pending = pending_call_temp_slots;
  /* a direct call: the callee's name (a borrowing struct result's binding) */
  int callee = (vtop->type.t & VT_BTYPE) == VT_FUNC && vtop->sym ? vtop->sym->v : 0;
  Sym *fsym = vtop->sym; /* the function, or the pointer variable called through */
  const int direct = (vtop->type.t & VT_BTYPE) == VT_FUNC &&
                     (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_CONST | VT_SYM);
  /* -ffortify: sprintf / vsprintf, checked against the destination's size
     (builtin/chk.c) */
  if (direct && chk_implicit_call(fsym))
  {
    pending_call_temp_slots = saved_pending;
    attr_call_result(fsym);
    return;
  }
  /* object sizes: allocations, and the checks at memcpy, free, ... */
  ObjCall *oc = direct ? objsize_call_begin(fsym) : NULL;
  /* -ffortify: the checks its declaration's attributes ask for */
  FortifyCall *fc = direct ? fortify_call_begin(fsym) : NULL;
  if (!oc)
    attr_dep_call_flush(); /* a deprecated sprintf called through a cast */
  /* -Wconversion: the declared return type (a narrow one is promoted below) */
  const CType *callee_ft = (vtop->type.t & VT_BTYPE) == VT_PTR ? pointed_type(&vtop->type) : &vtop->type;
  const int ret_t = (callee_ft->t & VT_BTYPE) == VT_FUNC && callee_ft->ref ? callee_ft->ref->type.t : VT_VOID;
  objsize_cur_call = oc;
  fortify_cur_call = fc;
  unary_funcall_body();
  if (fc)
    fortify_call_end(fc);
  if (oc) /* the result is the statement's, dropped at the ';' */
    objsize_call_end(oc, tok == ';' && discarded_call_vtop != NULL && vtop - 1 == discarded_call_vtop);
  if (tcc_state->warn_conversion || tcc_state->warn_sign_conversion)
    fe_narrow_note_type(ret_t);
  /* yasc: a borrowing struct result bound to static storage, for vstore */
  if (tcc_state->yasc && callee && yasc_borrowing_struct(&vtop->type) &&
      yasc_struct_result_code(callee) == YASC_BORROWS_STATIC)
    vtop->sym = &yasc_static_bound;
  pending_call_temp_slots = saved_pending;
  /* yasc: a call's owned result is a temporary until something takes it;
     what stores it gets the declared type, an assignment the target's */
  if (tcc_state->yasc && (type_yasc(&vtop->type) & YASC_OWNED))
    yasc_requalify(&vtop->type, vtop->type.ref->yasc | YASC_FRESH);
  /* -Wunused-result: this value, if the statement drops it */
  attr_call_result(fsym);
}
