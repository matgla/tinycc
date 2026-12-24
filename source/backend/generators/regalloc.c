/*
 *  TCC Backend - Register-Allocation & Codegen-Prep Pipeline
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
 *
 * Split out from source/opt/function_pipeline.c: the optimization phases
 * stay in source/opt; the target-dependent RA + codegen preparation lives
 * here next to gen_function (source/backend/generators/function.c).
 */

#include "tcc.h"
#include "source/ir/cfg.h"
#include "source/ir/codegen.h"
#include "source/ir/core.h"
#include "source/opt/include/licm.h"
#include "source/opt/include/opt.h"
#include "source/opt/include/opt_utils.h"
#include "source/opt/include/opt_engine.h"
#include "source/opt/include/opt_pipeline.h"
#include "opt/flat/if_convert.h"
#include "memory/small_sequence.h"

/* Inline-first per-vreg bitset (64 B inline -> 512 vregs, heap past that). */
TCC_SMALL_SEQUENCE_DEFINE(RaLiveVregBitset, uint8_t, 64)
#include "opt/flat/narrow_store.h"
#include "source/ir/regalloc.h"
#include "source/ir/ssa.h"
#include "tccir.h"
#include "source/ir/regalloc.h"

#include "regalloc.h"

extern void compile_nested_functions(Sym *parent_sym);
extern void pop_local_syms(Sym *b, int keep);
extern void tcc_bench_log_phase(TCCState *s1, const char *operation, const char *name,
                                unsigned *total_time, unsigned *count, unsigned elapsed);
/* ================================================================== */
/*  Analyze whether the function is a leaf / tail-call-only           */
/* ================================================================== */

/* True when a hard-float value would be tail-returned.  The tail callee may be a
 * soft __aeabi_* helper (e.g. __aeabi_fneg, __aeabi_dadd) that returns the value
 * in R0 / the R0:R1 pair, but our function must return it in s0 / d0 — so the
 * call is kept non-tail and return_value_mop places the result in the VFP
 * register. */
static int ir_tail_call_returns_hard_float(TCCIRState *ir, int call_idx)
{
  if (!tcc_state || !TCC_FP_ARGS_IN_FP_REGS(tcc_state))
    return 0;
  IROperand call_dest = tcc_ir_op_get_dest(ir, &ir->compact_instructions[call_idx]);
  const int bt = irop_get_btype(call_dest);
  return bt == IROP_BTYPE_FLOAT32 || bt == IROP_BTYPE_FLOAT64;
}

/* True when the call at call_idx sits in tail position: the next non-NOP
 * instruction is RETURNVOID, or RETURNVALUE of the call's dest vreg, and only
 * NOPs follow.  Shared by the pre-SSA analysis and the post-opt re-check. */
static int ir_call_is_tail_positioned(TCCIRState *ir, int call_idx)
{
  const IRQuadCompact *cq = &ir->compact_instructions[call_idx];
  int is_tail = 0;

  /* A VFP result transfer (gen_vfp_ret_transfer) or an inline machine call
   * (tcc_is_inline_machine_call) is no call at all: there is no function to
   * branch to, so a function ending in one must still return through its
   * epilogue. */
  {
    const IROperand fn = tcc_ir_op_get_src1(ir, cq);
    Sym *fs = irop_get_tag(fn) == IROP_TAG_SYMREF ? irop_get_sym_ex(ir, fn) : NULL;
    if (fs && (!strncmp(get_tok_str(fs->v, NULL), "__tcc_vfp_ret_", 14) ||
               tcc_is_inline_machine_call(get_tok_str(fs->v, NULL))))
      return 0;
  }

  int j = call_idx + 1;
  while (j < ir->next_instruction_index && ir->compact_instructions[j].op == TCCIR_OP_NOP)
    j++;

  if (j < ir->next_instruction_index)
  {
    const IRQuadCompact *nq = &ir->compact_instructions[j];
    if (!nq->is_jump_target)
    {
      if (cq->op == TCCIR_OP_FUNCCALLVOID && nq->op == TCCIR_OP_RETURNVOID)
      {
        is_tail = 1;
      }
      else if (cq->op == TCCIR_OP_FUNCCALLVAL && nq->op == TCCIR_OP_RETURNVALUE)
      {
        IROperand call_dest = tcc_ir_op_get_dest(ir, cq);
        IROperand ret_src = tcc_ir_op_get_src1(ir, nq);
        int call_vr = irop_get_vreg(call_dest);
        int ret_vr = irop_get_vreg(ret_src);
        if (call_vr >= 0 && call_vr == ret_vr)
          is_tail = 1;
      }
      else if (cq->op == TCCIR_OP_FUNCCALLVOID && nq->op == TCCIR_OP_RETURNVALUE)
      {
        /* void call followed by value return — not a tail call */
      }
      else if (cq->op == TCCIR_OP_FUNCCALLVAL && nq->op == TCCIR_OP_RETURNVOID)
      {
        is_tail = 1;
      }
    }
  }

  if (is_tail)
  {
    for (int k = j + 1; k < ir->next_instruction_index; k++)
    {
      if (ir->compact_instructions[k].op != TCCIR_OP_NOP)
      {
        is_tail = 0;
        break;
      }
    }
  }

  return is_tail;
}

/* ABI-identical parameter or return types: an argument then lands where the
 * callee expects it exactly when it lands where this function received it. */
static int pf_abi_same(CType *a, CType *b)
{
  const int ba = a->t & VT_BTYPE, bb = b->t & VT_BTYPE;
  if ((a->t & VT_COMPLEX) != (b->t & VT_COMPLEX))
    return 0;
  if (ba == VT_STRUCT || bb == VT_STRUCT)
    return ba == bb && a->ref == b->ref;
  if (ba == VT_VOID || bb == VT_VOID)
    return ba == bb;
  if (is_float(a->t) || is_float(b->t))
    return ba == bb;
  int aa, ab;
  return type_size(a, &aa) == type_size(b, &ab);
}

/* Does FUNCPARAMVAL source `op` hand on parameter `f` exactly as received? */
static int pf_arg_is_param(IROperand op, const IRParamForm *f)
{
  switch (f->kind)
  {
  case IR_PF_REG:
    return irop_get_tag(op) == IROP_TAG_VREG && irop_get_vreg(op) == f->vreg && !op.is_lval;
  case IR_PF_MEM:
    return irop_get_tag(op) == IROP_TAG_STACKOFF && irop_get_vreg(op) == f->vreg && op.is_lval && op.is_param &&
           irop_get_stack_offset(op) == f->off;
  case IR_PF_HOME:
    return irop_get_tag(op) == IROP_TAG_STACKOFF && irop_get_vreg(op) < 0 && op.is_lval && !op.is_param &&
           irop_is_local(op) && op.btype == IROP_BTYPE_STRUCT && irop_get_stack_offset(op) == f->off;
  default:
    return 0;
  }
}

/* A function whose body only hands its parameters, untouched, to one direct
 * call of an ABI-identical signature and returns what it returns -- the Zig C
 * backend's forwarding wrappers, `f(a0) { g(a0); }` -- finds every argument
 * already where the callee expects it: r0-r3 as received, the stack arguments
 * in the caller's outgoing area.  Its parameters are dropped from the call and
 * the call becomes the whole function: a branch (tail_call_only).  The only
 * body instructions besides the parameters, the call and the return that may
 * appear are the prologue's copy of a struct into its home slot: stores from
 * the very registers the callee expects it in, and loads of its stack words
 * from where the callee finds them, stored right back into the home. */
void tcc_ir_backend_fold_pure_forward(TCCIRState *ir, Sym *sym)
{
  if (!ir || !sym || !sym->type.ref || TCC_OPT(tcc_state, optimize) <= 0 || tcc_ir_opt_pass_disabled("pure_forward"))
    return;
#ifdef TCC_TARGET_X86_64
  /* The x86_64 backend has no tail branch: the forwarded call is a CALL,
   * which must pass its stack arguments itself (test_pure_forward). */
  return;
#endif
  Sym *fref = sym->type.ref;
  if (fref->f.func_type != FUNC_NEW || ir->has_static_chain || ir->captured_count > 0 || ir->naked || ir->ssp ||
      tcc_state->do_debug || tcc_bounds_checking(tcc_state) || tcc_state->instrument_functions)
    return;
  if ((fref->type.t & VT_BTYPE) == VT_STRUCT || (fref->type.t & VT_COMPLEX))
    return; /* an sret pointer the call would get a fresh temporary for */
  const int np = ir->parameters_count;
  if (np < 0 || (np > 0 && !ir->param_forms))
    return;

  const int n = ir->next_instruction_index;
  int call = -1, ret = -1, nparams = 0, nstores = 0, nloads = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    switch (q->op)
    {
    case TCCIR_OP_NOP:
      break;
    case TCCIR_OP_FUNCPARAMVAL:
      nparams++;
      break;
    case TCCIR_OP_FUNCPARAMVOID:
      break;
    case TCCIR_OP_STORE:
      nstores++;
      break;
    case TCCIR_OP_LOAD:
      nloads++;
      break;
    case TCCIR_OP_FUNCCALLVAL:
    case TCCIR_OP_FUNCCALLVOID:
      if (call >= 0)
        return;
      call = i;
      break;
    case TCCIR_OP_RETURNVALUE:
    case TCCIR_OP_RETURNVOID:
      if (ret >= 0)
        return;
      ret = i;
      break;
    default:
      return;
    }
  }
  if (call < 0 || (ret >= 0 && ret < call) || nparams != np)
    return;
  IRQuadCompact *cq = &ir->compact_instructions[call];
  if (ret >= 0 && ir->compact_instructions[ret].op == TCCIR_OP_RETURNVALUE)
  {
    const int32_t dv = irop_get_vreg(tcc_ir_op_get_dest(ir, cq));
    IROperand rs = tcc_ir_op_get_src1(ir, &ir->compact_instructions[ret]);
    if (cq->op != TCCIR_OP_FUNCCALLVAL || dv < 0 || irop_get_tag(rs) != IROP_TAG_VREG || irop_get_vreg(rs) != dv)
      return;
  }

  /* The callee: a direct function of an ABI-identical signature. */
  IROperand fn = tcc_ir_op_get_src1(ir, cq);
  if (fn.is_lval || irop_get_vreg(fn) >= 0)
    return;
  Sym *callee = irop_get_sym_ex(ir, fn);
  if (!callee || (callee->type.t & VT_BTYPE) != VT_FUNC || !callee->type.ref)
    return;
  Sym *cref = callee->type.ref;
  if (cref->f.func_type != FUNC_NEW || cref->f.func_call != fref->f.func_call || !pf_abi_same(&fref->type, &cref->type))
    return;
  Sym *pa = sym_first(fref), *pb = sym_first(cref);
  for (; pa && pb; pa = pa->next, pb = pb->next)
    if (!pf_abi_same(&pa->type, &pb->type))
      return;
  if (pa || pb)
    return;
  /* A callee in another module is reached through a thunk that swaps in its
   * own R9 and does not restore ours: it must return here. */
  if (tcc_state->text_and_data_separation && !tcc_gen_machine_callee_in_this_module(callee))
    return;

  /* Every argument is the parameter of its position, as received. */
  const int call_id = TCCIR_DECODE_CALL_ID((uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, cq)));
  uint32_t seen = 0;
  if (np > 32)
    return;
  for (int i = 0; i < call; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_FUNCPARAMVAL)
      continue;
    uint32_t enc = (uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
    int k = TCCIR_DECODE_PARAM_IDX(enc);
    if (TCCIR_DECODE_CALL_ID(enc) != call_id || k >= np || (seen & (1u << k)) ||
        !pf_arg_is_param(tcc_ir_op_get_src1(ir, q), &ir->param_forms[k]))
      return;
    seen |= 1u << k;
  }
  /* Stores: a struct's words into its home, each from the PARAM vreg that
   * arrived in the register the callee reads it from, or from a load of the
   * stack word the callee reads it from; every home word exactly once. */
  int home_words = 0, stack_words = 0;
  uint64_t home_seen[32] = {0};
  for (int k = 0; k < np; k++)
    if (ir->param_forms[k].kind == IR_PF_HOME)
    {
      if (ir->param_forms[k].words + ir->param_forms[k].stack_words > 64)
        return;
      home_words += ir->param_forms[k].words + ir->param_forms[k].stack_words;
      stack_words += ir->param_forms[k].stack_words;
    }
  if (nstores != home_words || nloads != stack_words)
    return;
  for (int i = 0; i < call; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_STORE)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q), v = tcc_ir_op_get_src1(ir, q);
    int32_t vr = irop_get_vreg(v);
    if (irop_get_tag(d) != IROP_TAG_STACKOFF || irop_get_vreg(d) >= 0 || !d.is_lval || d.is_param ||
        d.btype != IROP_BTYPE_INT32 || irop_get_tag(v) != IROP_TAG_VREG || v.is_lval || vr < 0)
      return;
    const int from_param = TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_PARAM;
    IRLiveInterval *iv = from_param ? tcc_ir_vreg_live_interval(ir, vr) : NULL;
    /* A stored temporary: the offset of the parameter word its load read. */
    int32_t load_off = -1;
    if (!from_param)
    {
      for (int j = i - 1; j >= 0 && load_off < 0; j--)
      {
        IRQuadCompact *lq = &ir->compact_instructions[j];
        if (lq->op != TCCIR_OP_LOAD || irop_get_vreg(tcc_ir_op_get_dest(ir, lq)) != vr)
          continue;
        IROperand s = tcc_ir_op_get_src1(ir, lq);
        if (irop_get_tag(s) != IROP_TAG_STACKOFF || irop_get_vreg(s) >= 0 || !s.is_lval || !s.is_param ||
            s.btype != IROP_BTYPE_INT32 || irop_get_stack_offset(s) < 0)
          return;
        load_off = irop_get_stack_offset(s);
      }
      if (load_off < 0)
        return;
    }
    int32_t off = irop_get_stack_offset(d), ok = 0;
    for (int k = 0; k < np && !ok; k++)
    {
      const IRParamForm *f = &ir->param_forms[k];
      int w = (off - f->off) / 4;
      if (f->kind != IR_PF_HOME || off < f->off || ((off - f->off) & 3) || w >= f->words + f->stack_words ||
          (home_seen[k] >> w & 1))
        continue;
      if (from_param)
        ok = w < f->words && iv && iv->incoming_reg0 == f->reg_base + w;
      else
        ok = w >= f->words && load_off == f->stack_off + (w - f->words) * 4;
      if (ok)
        home_seen[k] |= 1ull << w;
    }
    if (!ok)
      return;
  }

  IROperand enc = tcc_ir_op_get_src2(ir, cq);
  if (irop_get_tag(enc) != IROP_TAG_IMM32)
    return;
  enc.u.imm32 = (int32_t)TCCIR_ENCODE_CALL(call_id, 0);
  tcc_ir_op_set_src2(ir, cq, enc);
  /* The call keeps one FUNCPARAMVOID, as a call without arguments has: the
   * backend builds its call sites from them. */
  int marker = 0;
  for (int i = 0; i < call; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_FUNCPARAMVAL && !marker)
    {
      q->op = TCCIR_OP_FUNCPARAMVOID;
      tcc_ir_op_set_src2(ir, q, enc);
      marker = 1;
    }
    else if (q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_LOAD)
      q->op = TCCIR_OP_NOP;
  }
  if (!marker)
  {
    /* No argument to turn into the marker: a call without parameters is
     * already one FUNCPARAMVOID and a call; nothing to rewrite. */
    ir->pure_forward = 0;
    return;
  }
  ir->push_arg_regs = 0;
  ir->pure_forward = 1;
}

/* Does an asm statement in this function clobber LR (a `bl` in its body)?
 * Then LR needs saving like a call does: asm_gen_code saves only r4-r11
 * around the statement, so a leaf function returned through the LR the asm
 * left -- into itself.  Counted as a call that is never a tail call. */
static int ir_asm_clobbers_lr(TCCIRState *ir)
{
#ifdef CONFIG_TCC_ASM
  for (int a = 0; a < ir->inline_asm_count; ++a)
    if (ir->inline_asms[a].asm_str && ir->inline_asms[a].clobber_regs[14])
      return 1;
#endif
  return 0;
}

/* A call that makes the function a non-leaf: one that clobbers LR and does not
 * save it itself. */
static int ir_call_makes_nonleaf(const TCCIRState *ir, const IRQuadCompact *q)
{
  return !tcc_ir_call_clobbers_nothing(ir, q) && !tcc_ir_call_saves_lr_itself(ir, q);
}

void tcc_ir_backend_analyze_leaf_and_tail_calls(TCCIRState *ir, int func_var)
{
  ir->leaffunc = 1;
  ir->tail_call_only = 0;
  int call_count = 0;
  int call_idx = -1;
  int has_complex_fp = 0;
  for (int i = 0; i < ir->next_instruction_index; ++i)
  {
    const IRQuadCompact *q = &ir->compact_instructions[i];
    if ((q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && !tcc_ir_call_clobbers_nothing(ir, q))
    {
      if (ir_call_makes_nonleaf(ir, q))
        ir->leaffunc = 0;
      call_count++;
      call_idx = i;
    }
    else if (q->op == TCCIR_OP_BUILTIN_APPLY)
    {
      ir->leaffunc = 0;
      call_count = 99;
    }
    if (q->op == TCCIR_OP_FADD || q->op == TCCIR_OP_FSUB || q->op == TCCIR_OP_FMUL || q->op == TCCIR_OP_FDIV)
    {
      IROperand dest = tcc_ir_op_get_dest(ir, q);
      if (dest.is_complex)
      {
        ir->leaffunc = 0;
        has_complex_fp = 1;
      }
    }
  }

  if (ir_asm_clobbers_lr(ir))
  {
    ir->leaffunc = 0;
    call_count = 99;
  }

  /* -fstack-protector: the epilogue checks the canary, so the function has
     one and calls nothing as its last act */
  if (ir->ssp)
    return;

  if (ir->pure_forward && call_count == 1)
  {
    ir->tail_call_only = 1;
    ir->leaffunc = 1;
    return;
  }

  if (call_count == 1 && !has_complex_fp && !func_var && !ir->push_arg_regs && !ir->has_static_chain && call_idx >= 0)
  {
    if (ir_call_is_tail_positioned(ir, call_idx) && !ir_tail_call_returns_hard_float(ir, call_idx))
    {
      ir->tail_call_only = 1;
      ir->leaffunc = 1;
    }
  }
}

/* ================================================================== */
/*  Compute min stack offset from instruction operands                */
/* ================================================================== */
/* Frame bytes the frontend reserved that no IR operand names, so the
 * min-offset scans below cannot see them: the variadic save area, the
 * __builtin_apply_args block and the nested-function trampolines (written by
 * INIT_CHAIN_SLOT, executed through the pointer it returns).  The block is written by the prologue and only
 * read through the pointer __builtin_apply_args returns; raising loc past it
 * left it below SP, where an exception frame stacked on the process stack
 * overwrote it (821_hazard_sandwich_apply -O2: r12/lr replayed as set_pv's
 * arguments, which stored lr into the callee's thunk). */
static int ra_reserved_frame_floor(int loc, int func_var)
{
  if (func_var && loc > -28)
    loc = -28;
  if (tcc_state->func_save_apply_args && loc > tcc_state->apply_args_offset)
    loc = tcc_state->apply_args_offset;
  if (loc > tcc_state->nested_tramp_floor)
    loc = tcc_state->nested_tramp_floor;
  return loc;
}

/* Widen a concrete frame offset to the start of its enclosing object (or the
 * preceding object when pointing one past its end) so unreferenced low bytes
 * are not cut below SP. */
static int ra_widen_frame_off(TCCIRState *ir, int off)
{
  int lo, hi;
  if (tcc_ir_frame_object_at(ir, off, &lo, &hi) && lo < off)
    return lo;
  if (off > INT32_MIN && tcc_ir_frame_object_at(ir, off - 1, &lo, &hi) && lo < off)
    return lo;
  return off;
}

static void compute_min_stack_ref(TCCIRState *ir, int func_var)
{
  int min_stack_ref = 0;
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    IROperand ops[3];
    ops[0] = tcc_ir_op_get_dest(ir, q);
    ops[1] = tcc_ir_get_src1(ir, i);
    ops[2] = tcc_ir_get_src2(ir, i);
    for (int j = 0; j < 3; j++)
    {
      if (ops[j].tag == IROP_TAG_STACKOFF)
      {
        int off = ra_widen_frame_off(ir, irop_get_stack_offset(ops[j]));
        if (off < min_stack_ref)
          min_stack_ref = off;
      }
    }
  }
  /* Inline asm names some slots only in the SValues saved with it. */
  int asm_off;
  for (int k = 0; tcc_ir_asm_frame_ref(ir, k, &asm_off); k++)
  {
    asm_off = ra_widen_frame_off(ir, asm_off);
    if (asm_off < min_stack_ref)
      min_stack_ref = asm_off;
  }
  if (min_stack_ref > loc)
  {
    loc = min_stack_ref;
  }
  loc = ra_reserved_frame_floor(loc, func_var);
}

/* ================================================================== */
/*  Setup register allocation budget: ijump cap, setjmp marking       */
/* ================================================================== */
static void setup_register_allocation(TCCIRState *ir, int func_var)
{
  compute_min_stack_ref(ir, func_var);

  {
    int has_ijmp = 0;
    for (int i = 0; i < ir->next_instruction_index; i++)
    {
      if (ir->compact_instructions[i].op == TCCIR_OP_IJUMP)
      {
        has_ijmp = 1;
        break;
      }
    }
    if (has_ijmp && tcc_state->registers_for_allocator > 12)
      tcc_state->registers_for_allocator = 12;
  }
  if (TCC_OPT(tcc_state, optimize) < 1 && tcc_state->registers_for_allocator > 12)
    tcc_state->registers_for_allocator = 12;
}

/* ================================================================== */
/*  Post-RA micro-optimizations: bitfield, barrel shift, narrow, etc. */
/* ================================================================== */
static void run_post_ra_optimizations(TCCIRState *ir)
{
  if (TCC_OPT(tcc_state, optimize) > 0)
    tcc_ir_opt_bitfield_insert_to_bfi(ir);

  if (TCC_OPT(tcc_state, optimize) > 0)
    tcc_ir_barrel_shift_fusion(ir);

  if (TCC_OPT(tcc_state, optimize) > 0)
    tcc_ir_opt_shift_pair_to_ubfx(ir);

  if (TCC_OPT(tcc_state, optimize) > 0)
    tcc_ir_opt_narrow_store_value_btype(ir);
}

/* ================================================================== */
/*  SSA register allocation + post-RA passes (phi hoist, diamond fwd, */
/*  abort tail merge)                                                 */
/* ================================================================== */
void tcc_ir_backend_prepare_ssa(TCCIRState *ir)
{
  TCCPassTimer ra_pt;
  tcc_pass_timing_begin(&ra_pt, "ra:post_ra");
  run_post_ra_optimizations(ir);
  tcc_pass_timing_end(&ra_pt, -1);
  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("ra:stack_param_promote"))
    tcc_ir_promote_loop_stack_params(ir);
}

static void run_ssa_and_post_ra_passes(TCCIRState *ir, IRCFG *cfg, IRSSAState *ssa)
{
  if (cfg && ssa)
  {
    const RegAllocTarget *ra_target = tcc_gen_machine_regalloc_target();
    dbg_scan_imm_dest(ir, "before-ssa-regalloc");
    dbg_scan_overlap(ir, "before-ssa-regalloc");
    tcc_ir_ssa_regalloc_ssa(ir, cfg, ssa, ra_target, loc);
    dbg_scan_imm_dest(ir, "after-ssa-regalloc");
  }

  /* After tcc_ir_ssa_regalloc, because the SSA engine runs inside it: sccp is
   * what folds a compare's first operand to a constant, and the whole point of
   * this pass is to put that constant back on the right where `cmp` can encode
   * it.  The operand stays an immediate in the IR past allocation -- codegen
   * materializes it into a scratch register at emit time -- so swapping here
   * still deletes the `mov`. */
  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("ra:cmp_imm_swap"))
    tcc_ir_opt_cmp_imm_swap(ir);
  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("ra:cmp_imm_adjust"))
    tcc_ir_opt_cmp_imm_adjust(ir);
  tcc_ir_dump_after_pass(ir, "ra:cmp_imm_swap");

  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("ra:backedge_phi_hoist"))
    tcc_ir_opt_backedge_phi_hoist(ir);
  tcc_ir_dump_after_pass(ir, "ra:backedge_phi_hoist");
  dbg_scan_imm_dest(ir, "after-backedge-phi-hoist");

  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("ra:fwd_diamond"))
    tcc_ir_opt_post_ra_forward_diamond(ir);
  tcc_ir_dump_after_pass(ir, "ra:fwd_diamond");
  dbg_scan_imm_dest(ir, "after-post-ra-fwd-diamond");

  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("ra:abort_tail_merge"))
    tcc_ir_opt_abort_tail_merge(ir);
}

/* ================================================================== */
/*  Iterative jump threading loop                                     */
/* ================================================================== */
static void run_jump_threading_loop(TCCIRState *ir)
{
  if (TCC_OPT(tcc_state, opt_jump_threading)) {
    for (int outer = 0; outer < 3; outer++) {
      int jt_changes;
      do {
        jt_changes = tcc_ir_opt_pass_disabled("jt:thread") ? 0 : tcc_ir_opt_jump_threading_post_ra(ir);
        jt_changes += tcc_ir_opt_pass_disabled("jt:fallthru") ? 0 : tcc_ir_opt_eliminate_fallthrough(ir);
        jt_changes += tcc_ir_opt_pass_disabled("jt:invert") ? 0 : tcc_ir_opt_jumpif_invert(ir, 1);
        jt_changes += tcc_ir_opt_pass_disabled("jt:orphan") ? 0 : tcc_ir_opt_orphan_cmp_elim(ir);
      } while (jt_changes > 0);
      if (!TCC_OPT(tcc_state, opt_dce) || tcc_ir_opt_dce(ir) == 0)
         break;
      if (tcc_ir_opt_pass_disabled("jt:dce"))
         break;
    }
  }
}

/* ================================================================== */
/*  Register coalescing: live-range swap optimization                 */
/* ================================================================== */
/* Whether interval `c` occupies core register `reg`: its only or its low
 * register, or the high register of a 64-bit pair (r2:r3 holds r3 as well as
 * r2).  Testing r0 alone let a pair's high half go unseen. */
static inline int interval_holds_reg(const LSLiveInterval *c, int reg)
{
  return c->r0 == reg || c->r1 == reg;
}

static void run_register_coalescing(TCCIRState *ir)
{
  for (int hi = 0; hi < ir->ls.next_interval_index; hi++)
  {
    LSLiveInterval *hint_li = &ir->ls.intervals[hi];
    if (hint_li->r0 < 0 || hint_li->r1 >= 0 || hint_li->crosses_call)
      continue;

    if (TCCIR_DECODE_VREG_TYPE(hint_li->vreg) != TCCIR_VREG_TYPE_VAR)
      continue;

    IRLiveInterval *hint_iri = tcc_ir_vreg_live_interval(ir, hint_li->vreg);
    if (!hint_iri || hint_iri->incoming_reg0 < 0)
      continue;
    /* An identity phi copy that was deleted because its two vregs share a
     * register leaves nothing in the IR to keep them in sync; phi_pinned says
     * so.  Swapping such an interval's register here silently un-pairs them
     * and the merge block reads a register one predecessor never wrote. */
    if (hint_iri->phi_pinned)
      continue;

    int wanted_reg = hint_iri->incoming_reg0;
    if (hint_li->r0 == wanted_reg)
      continue;

    int have_reg = hint_li->r0;
    /* Only within one register file: a VAR in an xmm/VFP register whose
     * incoming register is a GPR (a call's result hint) would hand the GPR
     * holder the VFP register and itself the GPR. */
    if (LS_IS_VFP_REG(wanted_reg) != LS_IS_VFP_REG(have_reg))
      continue;

    LSLiveInterval *blocker = NULL;
    for (int bi = 0; bi < ir->ls.next_interval_index; bi++)
    {
      LSLiveInterval *b = &ir->ls.intervals[bi];
      if (!interval_holds_reg(b, wanted_reg) || b->crosses_call)
        continue;
      if (b->start > hint_li->end || b->end < hint_li->start)
        continue;
      /* A 64-bit pair on wanted_reg (either half) cannot be swapped with a
       * single register, and the VAR cannot take wanted_reg while it is
       * there: no swap at all, rather than skipping it and picking another
       * blocker. */
      if (b->r1 >= 0)
      {
        blocker = NULL;
        break;
      }
      if (TCCIR_DECODE_VREG_TYPE(b->vreg) == TCCIR_VREG_TYPE_PARAM)
      {
        blocker = NULL;
        break;
      }
      {
        IRLiveInterval *b_iri = tcc_ir_vreg_live_interval(ir, b->vreg);
        if (b_iri && b_iri->phi_pinned)
        {
          blocker = NULL;
          break;
        }
      }
      blocker = b;
      break;
    }
    if (!blocker)
      continue;

    int safe = 1;
    for (int ci = 0; ci < ir->ls.next_interval_index; ci++)
    {
      LSLiveInterval *c = &ir->ls.intervals[ci];
      if (c == hint_li || c == blocker)
        continue;
      if (interval_holds_reg(c, have_reg) &&
          c->start < blocker->end && c->end > blocker->start)
      {
        safe = 0;
        break;
      }
      if (interval_holds_reg(c, wanted_reg) &&
          c->start < hint_li->end && c->end > hint_li->start)
      {
        safe = 0;
        break;
      }
    }
    if (!safe)
      continue;

    hint_li->r0 = wanted_reg;
    blocker->r0 = have_reg;
    ir->ls.live_sweep_valid = 0;
    /* The post-RA passes still to run before compute_stack_layout copies every
     * interval into its IRLiveInterval read the registers from there, not from
     * ls.intervals.  Left stale, ra:reload_elim saw `StackLoc <- R0(P0)` then
     * `R0(T) <- StackLoc` with T still in the R0 this swap had just taken from
     * it, deleted the reload as a no-op, and T's new register was never
     * written. */
    tcc_ir_stack_reg_assign(ir, hint_li->vreg, hint_li->stack_location, hint_li->r0, hint_li->r1);
    tcc_ir_stack_reg_assign(ir, blocker->vreg, blocker->stack_location, blocker->r0, blocker->r1);
    /* Core-register masks: a VFP pair (LS_VFP_REG_BASE + n) has no bit there,
     * and its two registers were dirty already.  Shifted by the encoded
     * number, x86 set core bit n and the YasOS-native compiler (ARM) nothing. */
    const int core_swap = wanted_reg < 32 && have_reg < 32;
    if (core_swap)
      ir->ls.dirty_registers |= (1ull << wanted_reg) | (1ull << have_reg);

    if (core_swap && ir->ls.live_regs_by_instruction)
    {
      int lim = ir->ls.live_regs_by_instruction_size;
      uint32_t have_mask = (1u << have_reg);
      uint32_t want_mask = (1u << wanted_reg);
      int lo = (int)(hint_li->start < blocker->start ? hint_li->start : blocker->start);
      int hi = (int)(hint_li->end > blocker->end ? hint_li->end : blocker->end);
      for (int k = lo; k <= hi && k < lim; k++)
      {
        int in_hint = (k >= (int)hint_li->start && k <= (int)hint_li->end);
        int in_blocker = (k >= (int)blocker->start && k <= (int)blocker->end);
        ir->ls.live_regs_by_instruction[k] &= ~(have_mask | want_mask);
        if (in_hint) ir->ls.live_regs_by_instruction[k] |= want_mask;
        if (in_blocker) ir->ls.live_regs_by_instruction[k] |= have_mask;
      }
    }
    break;
  }
}

/* A vreg's index in one array covering VARs, TEMPs and PARAMs, or -1. */
static int spill_slot_ref_index(const TCCIRState *ir, int32_t vr)
{
  if (vr < 0)
    return -1;
  const int pos = TCCIR_DECODE_VREG_POSITION(vr);
  switch (TCCIR_DECODE_VREG_TYPE(vr))
  {
  case TCCIR_VREG_TYPE_VAR:
    return pos < ir->next_local_variable ? pos : -1;
  case TCCIR_VREG_TYPE_TEMP:
    return pos < ir->next_temporary_variable ? ir->next_local_variable + pos : -1;
  case TCCIR_VREG_TYPE_PARAM:
    return pos < ir->next_parameter ? ir->next_local_variable + ir->next_temporary_variable + pos : -1;
  default:
    return -1;
  }
}

/* Static references to each linear-scan interval's vreg: every one of a
 * spilled vreg is a load or store of its slot. */
static uint32_t *spill_slot_weights(TCCIRState *ir)
{
  const int nv = ir->next_local_variable, nt = ir->next_temporary_variable, np = ir->next_parameter;
  uint32_t *refs = tcc_mallocz(sizeof(uint32_t) * (size_t)(nv + nt + np + 1));
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    IROperand ops[4];
    int n = 0;
    if (irop_config[q->op].has_dest)
      ops[n++] = tcc_ir_op_get_dest(ir, q);
    if (irop_config[q->op].has_src1)
      ops[n++] = tcc_ir_op_get_src1(ir, q);
    if (irop_config[q->op].has_src2)
      ops[n++] = tcc_ir_op_get_src2(ir, q);
    if (tcc_ir_op_is_mac(q->op))
      ops[n++] = tcc_ir_op_get_accum(ir, q);
    for (int k = 0; k < n; k++)
    {
      const int idx = spill_slot_ref_index(ir, irop_get_vreg(ops[k]));
      if (idx >= 0)
        refs[idx]++;
    }
  }
  uint32_t *weights = tcc_malloc(sizeof(uint32_t) * (size_t)(ir->ls.next_interval_index + 1));
  for (int i = 0; i < ir->ls.next_interval_index; i++)
  {
    const int idx = spill_slot_ref_index(ir, (int)ir->ls.intervals[i].vreg);
    weights[i] = idx >= 0 ? refs[idx] : 0;
  }
  tcc_free(refs);
  return weights;
}

/* ================================================================== */
/*  Compute final stack layout: min offsets, compact, move coalescing */
/* ================================================================== */
static void compute_stack_layout(TCCIRState *ir, int func_var)
{
  tcc_ls_reset_scratch_cache(&ir->ls);
  tcc_ir_mark_nested_captured_params(ir);
  tcc_ir_avoid_spilling_stack_passed_params(ir);
  /* -O0 has no use for the slot weights and move coalescing below: a shorter
   * encoding, a saved move (ra_o0_direct). */
  const int o0 = TCC_OPT(tcc_state, optimize) == 0 && !ir->inline_asm_count;

  /* Initial min-local-offset scan */
  {
    int min_local_offset = 0;
    /* Nested functions reach a parent's captured locals by their frontend
     * offsets, so there every offset counts; relayout skips those frames. */
    const int nested = ir->has_static_chain || tcc_state->nb_nested_funcs > 0;
    (void)0; /* stackoff_count removed — was diagnostic only */
    for (int i = 0; i < ir->next_instruction_index; i++)
    {
      const IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      IROperand ops[3];
      ops[0] = tcc_ir_op_get_dest(ir, q);
      ops[1] = tcc_ir_op_get_src1(ir, q);
      ops[2] = tcc_ir_op_get_src2(ir, q);
      for (int j = 0; j < 3; j++)
      {
        if (irop_is_none(ops[j]))
          continue;
        /* A vreg-backed operand's offset is the frontend's watermark, not a
         * slot the code addresses; counting it would keep the spills below
         * frame objects that relayout has moved up (frame.c). */
        if (irop_get_tag(ops[j]) == IROP_TAG_STACKOFF && (nested || irop_get_vreg(ops[j]) < 0))
        {
          int32_t off = irop_get_stack_offset(ops[j]);
          int32_t chain_off;
          if (tcc_ir_capture_lookup(ir, off, &chain_off) >= 0)
            continue;
          /* The offset may be inside a frontend object (`arr[7]`) or one past
             its end (`num + sizeof num`, the byte above num): keep the object
             holding it and the one ending at it, whole. */
          off = ra_widen_frame_off(ir, off);
          if (off < min_local_offset)
            min_local_offset = off;
        }
      }
    }
    /* A capture may be addressed by its nested functions only: the parent
     * indexing `arr[7]` names [-4], the array starts at [-32], and the frame
     * must still hold all of it. */
    int min_capture_offset = 0;
    for (int ni = 0; ni < tcc_state->nb_nested_funcs; ni++)
    {
      const NestedFunc *nf = tcc_state->nested_funcs[ni];
      for (int j = 0; j < nf->nb_captured; j++)
        if (nested_capture_owned_by(nf, j, tcc_state->current_nested_func) &&
            nf->captured_offsets[j] < min_capture_offset)
          min_capture_offset = nf->captured_offsets[j];
    }
    if (min_capture_offset < min_local_offset)
      min_local_offset = min_capture_offset;
    if (min_local_offset > loc)
    {
      loc = min_local_offset;
    }
    if (min_capture_offset < loc)
      loc = min_capture_offset;
    /* The incoming static chain is saved at frame offset -PTR_SIZE, and that
     * slot is not an IR operand — nothing in the scan above can see it.  A
     * nested function that only forwards the chain to a child of its own (no
     * locals, no spills) would otherwise have loc raised to 0 here, and its
     * prologue would store the chain below its own SP, where the child's push
     * lands on it.  gen_function already reserved the slot; keep it. */
    if (ir->has_static_chain && loc > -PTR_SIZE)
      loc = -PTR_SIZE;
    loc = ra_reserved_frame_floor(loc, func_var);
  }

  {
    uint32_t *weights = o0 ? tcc_mallocz(sizeof(uint32_t) * (size_t)(ir->next_local_variable + ir->next_temporary_variable + ir->next_parameter + 1)) : spill_slot_weights(ir);
    int *min_sizes = NULL;
    if (ir->nested_home_sizes)
    {
      const int n = ir->ls.next_interval_index;
      min_sizes = tcc_mallocz(sizeof(int) * (size_t)(n > 0 ? n : 1));
      for (int i = 0; i < n; ++i)
      {
        const LSLiveInterval *it = &ir->ls.intervals[i];
        int sz = tcc_ir_nested_home_size(ir, (int)it->vreg);
        if (sz > 0)
          min_sizes[i] = sz;
      }
    }
    tcc_ls_compact_stack_locations_weighted_ex(&ir->ls, loc, weights, min_sizes);
    tcc_free(min_sizes);
    tcc_free(weights);
  }

  /* Nested-chain detection + live vreg bitmap + min_stack_loc */
  {
    int has_nested_chain = ir->has_static_chain;
    if (!has_nested_chain) {
      for (int j = 0; j < ir->next_instruction_index; j++) {
        int op = ir->compact_instructions[j].op;
        if (op == TCCIR_OP_SET_CHAIN || op == TCCIR_OP_INIT_CHAIN_SLOT) {
          has_nested_chain = 1;
          break;
        }
      }
    }
    int max_vreg_pos = 0;
    for (int i = 0; i < ir->ls.next_interval_index; ++i) {
      int p = TCCIR_DECODE_VREG_POSITION(ir->ls.intervals[i].vreg);
      if (p > max_vreg_pos) max_vreg_pos = p;
    }
    /* One bit per (position, type): a var and a temp share positions, and a
     * dead spilled var must not stay alive because a temp has its number. */
#define RA_LIVE_BIT(vr) (TCCIR_DECODE_VREG_POSITION(vr) * 4 + (TCCIR_DECODE_VREG_TYPE(vr) & 3))
    small_sequence(RaLiveVregBitset) live_vregs_owner = {0};
    RaLiveVregBitset_init(&live_vregs_owner, (size_t)((max_vreg_pos + 2) * 4 / 8));
    uint8_t *live_vregs = RaLiveVregBitset_data(&live_vregs_owner);
    for (int j = 0; j < ir->next_instruction_index; j++) {
      const IRQuadCompact *q = &ir->compact_instructions[j];
      if (q->op == TCCIR_OP_NOP)
        continue;
      int32_t vrs[3] = { -1, -1, -1 };
      if (irop_config[q->op].has_dest)
        vrs[0] = irop_get_vreg(tcc_ir_op_get_dest(ir, q));
      if (irop_config[q->op].has_src1)
        vrs[1] = irop_get_vreg(tcc_ir_op_get_src1(ir, q));
      if (irop_config[q->op].has_src2)
        vrs[2] = irop_get_vreg(tcc_ir_op_get_src2(ir, q));
      for (int k = 0; k < 3; k++) {
        if (vrs[k] < 0)
          continue;
        if (TCCIR_DECODE_VREG_TYPE(vrs[k]) == 0)
          continue;
        int p = TCCIR_DECODE_VREG_POSITION(vrs[k]);
        if (p <= max_vreg_pos)
          live_vregs[RA_LIVE_BIT(vrs[k]) / 8] |= (1 << (RA_LIVE_BIT(vrs[k]) % 8));
      }
      if (tcc_ir_op_is_mac(q->op) || q->op == TCCIR_OP_LOAD_INDEXED ||
          q->op == TCCIR_OP_STORE_INDEXED) {
        int32_t av = irop_get_vreg(tcc_ir_op_get_accum(ir, q));
        if (av >= 0 && TCCIR_DECODE_VREG_TYPE(av) != 0) {
          int p = TCCIR_DECODE_VREG_POSITION(av);
          if (p <= max_vreg_pos)
            live_vregs[RA_LIVE_BIT(av) / 8] |= (1 << (RA_LIVE_BIT(av) % 8));
        }
      }
    }

    int min_stack_loc = 0;
    for (int i = 0; i < ir->ls.next_interval_index; ++i)
    {
      int sl = ir->ls.intervals[i].stack_location;
      if (sl >= min_stack_loc)
        continue;
      if (ir->ls.intervals[i].r0 < 0 && !has_nested_chain) {
        const int bit = RA_LIVE_BIT(ir->ls.intervals[i].vreg);
        if (!(live_vregs[bit / 8] & (1 << (bit % 8)))) {
          ir->ls.intervals[i].stack_location = 0;
          continue;
        }
      }
      min_stack_loc = sl;
    }
#undef RA_LIVE_BIT

    /* min_op_offset scan (pre-move-coalescing) */
    int min_op_offset = 0;
    if (!has_nested_chain) {
      for (int j = 0; j < ir->next_instruction_index; j++) {
        const IRQuadCompact *q = &ir->compact_instructions[j];
        if (q->op == TCCIR_OP_NOP)
          continue;
        IROperand ops[3];
        int nops = 0;
        if (irop_config[q->op].has_dest)
          ops[nops++] = tcc_ir_op_get_dest(ir, q);
        if (irop_config[q->op].has_src1)
          ops[nops++] = tcc_ir_op_get_src1(ir, q);
        if (irop_config[q->op].has_src2)
          ops[nops++] = tcc_ir_op_get_src2(ir, q);
        for (int k = 0; k < nops; k++) {
          IROperand *o = &ops[k];
          int has_stackoff = (o->tag == IROP_TAG_STACKOFF) ||
                             (irop_is_local(*o) || irop_is_llocal(*o));
          if (!has_stackoff)
            continue;
          int vr = irop_get_vreg(*o);
          if (vr >= 0) {
            IRLiveInterval *li = tcc_ir_get_live_interval(ir, vr);
            if (li) {
              if (li->allocation.r0 != PREG_NONE &&
                  !(li->allocation.r0 & PREG_SPILLED) &&
                  li->allocation.offset == 0)
                continue; /* vreg is register-only; stack slot unused */
              if (li->allocation.offset != 0) {
                int off = li->allocation.offset + (irop_get_stack_offset(*o) - li->original_offset);
                if (off < min_op_offset)
                  min_op_offset = off;
                continue;
              }
            }
            /* Without a slot the operand's offset is only the frontend's
             * creation-time watermark: machine_op_from_ir never addresses it
             * (it uses the allocation), so it must not size the frame. */
            continue;
          }
          int off = ra_widen_frame_off(ir, (int)irop_get_stack_offset(*o));
          if (off < min_op_offset)
            min_op_offset = off;
        }
      }
    } else {
      min_op_offset = loc;
    }

    if (min_op_offset < min_stack_loc)
      min_stack_loc = min_op_offset;

    if (min_stack_loc < loc)
      loc = min_stack_loc;
    else if (!has_nested_chain && min_stack_loc > loc)
      loc = min_stack_loc;
    loc = ra_reserved_frame_floor(loc, func_var);
  }

  if (!o0)
    tcc_ir_move_coalescing(ir);
  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("ra:jumpif_to_next"))
    tcc_ir_drop_jumpif_to_next(ir);

  /* Post-move-coalescing min offset scan */
  {
    int post_min_op_offset = 0;
    int post_has_nested_chain = ir->has_static_chain;
    if (!post_has_nested_chain) {
      for (int j = 0; j < ir->next_instruction_index; j++) {
        int op = ir->compact_instructions[j].op;
        if (op == TCCIR_OP_SET_CHAIN || op == TCCIR_OP_INIT_CHAIN_SLOT) {
          post_has_nested_chain = 1;
          break;
        }
      }
    }
    if (!post_has_nested_chain) {
      for (int j = 0; j < ir->next_instruction_index; j++) {
        const IRQuadCompact *q = &ir->compact_instructions[j];
        if (q->op == TCCIR_OP_NOP)
          continue;
        IROperand ops[3];
        int nops = 0;
        if (irop_config[q->op].has_dest)
          ops[nops++] = tcc_ir_op_get_dest(ir, q);
        if (irop_config[q->op].has_src1)
          ops[nops++] = tcc_ir_op_get_src1(ir, q);
        if (irop_config[q->op].has_src2)
          ops[nops++] = tcc_ir_op_get_src2(ir, q);
        for (int k = 0; k < nops; k++) {
          IROperand *o = &ops[k];
          int has_stackoff = (o->tag == IROP_TAG_STACKOFF) ||
                             (irop_is_local(*o) || irop_is_llocal(*o));
          if (!has_stackoff)
            continue;
          int vr = irop_get_vreg(*o);
          if (vr >= 0) {
            IRLiveInterval *li = tcc_ir_get_live_interval(ir, vr);
            if (li) {
              if (li->allocation.r0 != PREG_NONE &&
                  !(li->allocation.r0 & PREG_SPILLED) &&
                  li->allocation.offset == 0)
                continue; /* register-only vreg; stack slot unused */
              if (li->allocation.offset != 0) {
                int off = li->allocation.offset + (irop_get_stack_offset(*o) - li->original_offset);
                if (off < post_min_op_offset)
                  post_min_op_offset = off;
                continue;
              }
            }
            continue; /* a frontend watermark, never addressed (see above) */
          }
          int off = ra_widen_frame_off(ir, (int)irop_get_stack_offset(*o));
          if (off < post_min_op_offset)
            post_min_op_offset = off;
        }
      }
      for (int i = 0; i < ir->ls.next_interval_index; ++i) {
        int sl = ir->ls.intervals[i].stack_location;
        if (sl < post_min_op_offset)
          post_min_op_offset = sl;
      }
      if (post_min_op_offset > loc)
        loc = post_min_op_offset;
      loc = ra_reserved_frame_floor(loc, func_var);
    }
  }

  /* Assign stack registers and build final layout */
  for (int i = 0; i < ir->ls.next_interval_index; ++i)
  {
    LSLiveInterval *lsi = &ir->ls.intervals[i];
    tcc_ir_stack_reg_assign(ir, lsi->vreg, lsi->stack_location, lsi->r0, lsi->r1);
    IRLiveInterval *li = tcc_ir_vreg_live_interval(ir, lsi->vreg);
    if (li)
      li->crosses_call = lsi->crosses_call;
  }

  tcc_ir_register_allocation_params(ir);
  tcc_ir_build_stack_layout(ir);
  if (ir->captured_count > 0 && loc <= ir->captured_space_end)
    tcc_error("nested function: frame and captured variables exceed 32 KiB");
}


/* ================================================================== */
/*  Compile nested functions and update symbol info                   */
/* ================================================================== */
static void finalize_nested_functions(TCCIRState *ir, Sym *sym)
{
  if (tcc_state->nb_nested_funcs > 0)
  {
    for (int i = 0; i < tcc_state->nb_nested_funcs; i++)
    {
      NestedFunc *nf = tcc_state->nested_funcs[i];
      for (int j = 0; j < nf->nb_captured; j++)
      {
        int vreg = nf->captured_vregs[j];
        /* A sibling's or a child's child's vregs name another IR. */
        if (vreg >= 0 && nested_capture_owned_by(nf, j, tcc_state->current_nested_func))
        {
          /* nested_funcs holds every nested function of the outermost parent,
           * so inside a nested function's pipeline this also visits itself and
           * its siblings, whose captured_vregs name the PARENT's IR: such a
           * vreg can lie past this IR's interval arrays (try_get: NULL, as a
           * never-allocated slot's offset 0 was) -- a fatal lookup here broke
           * any capture of a parent var/param beyond this function's own. */
          IRLiveInterval *interval = tcc_ir_try_get_live_interval(ir, vreg);
          if (interval && interval->allocation.offset != 0)
            nf->captured_offsets[j] = interval->allocation.offset;
        }
      }
    }
    uint8_t saved_need_fp = tcc_state->need_frame_pointer;
    uint8_t saved_force_fp = tcc_state->force_frame_pointer;
    uint8_t saved_force_lr = tcc_state->force_lr_save;
    /* gen_function zeroes these for each nested function; the parent's
     * prologue and __builtin_apply_args still need them afterwards. */
    uint8_t saved_func_save_apply_args = tcc_state->func_save_apply_args;
    int saved_apply_args_offset = tcc_state->apply_args_offset;
    uint8_t saved_func_dynamic_sp = tcc_state->func_dynamic_sp;
    int can_omit_fp = (tcc_state->nb_nested_funcs > 0);
    for (int i = 0; i < tcc_state->nb_nested_funcs && can_omit_fp; i++) {
      NestedFunc *nf = tcc_state->nested_funcs[i];
      /* auto_inline is a hope: a call left a real call that passes a chain off R7 */
      if (nf->trampoline_needed || nf->nb_real_calls > 0 ||
          !nf->sym || !nf->sym->type.ref ||
          !nf->sym->type.ref->f.func_auto_inline)
        can_omit_fp = 0;
    }
    /* Inline-marked does not mean every call was inlined: one that stayed a
     * call (a recursive nested function expanded up to the inliner's cycle
     * check) passes the chain, which SET_CHAIN reads off the frame pointer. */
    int chain_needs_fp = 0;
    for (int i = 0; i < ir->next_instruction_index && !chain_needs_fp; i++)
      chain_needs_fp = ir->compact_instructions[i].op == TCCIR_OP_SET_CHAIN ||
                       ir->compact_instructions[i].op == TCCIR_OP_INIT_CHAIN_SLOT;
    int needs_fp_for_nested = !can_omit_fp;
    compile_nested_functions(sym);
    tcc_state->force_frame_pointer = saved_force_fp;
    tcc_state->force_lr_save = saved_force_lr;
    tcc_state->func_save_apply_args = saved_func_save_apply_args;
    tcc_state->apply_args_offset = saved_apply_args_offset;
    tcc_state->func_dynamic_sp = saved_func_dynamic_sp;
    tcc_state->need_frame_pointer = needs_fp_for_nested ? tcc_state->need_frame_pointer : saved_need_fp;
    if (chain_needs_fp)
      tcc_state->need_frame_pointer = 1;

    func_ind = ind;
    put_extern_sym(sym, cur_text_section, ind + TCC_FUNC_ADDR_BIAS, 0);
  }
}

/* ================================================================== */
/*  Post-allocation: summaries, DCE passes, returnvalue merge, noreturn*/
/* ================================================================== */
static void run_post_alloc_passes(TCCIRState *ir, Sym *sym,
                                   Sym *global_label_stack_start)
{
  if (TCC_OPT(tcc_state, opt_dead_store))
    tcc_ir_compute_func_write_summary(ir, sym);

  if (TCC_OPT(tcc_state, opt_dead_store) && !tcc_state->ir_late_reopt_phase)
    tcc_ir_collect_tu_func_summary(ir, sym);

  /* Reset label markers */
  {
    Sym *lbl;
    for (lbl = global_label_stack; lbl && lbl != global_label_stack_start; lbl = lbl->prev)
    {
      if (lbl->c == -3)
      {
        lbl->c = 0; /* Reset marker so put_extern_sym2 creates new symbol */
        put_extern_sym2(lbl, cur_text_section->sh_num, 0, 1, 1);
      }
    }
  }

  /* Dead-code elimination passes */
  if (TCC_OPT(tcc_state, opt_dce))
  {
    if (tcc_ir_opt_noreturn_collapse(ir))
      loc = 0;
    else if (tcc_ir_opt_infinite_self_recursion(ir, sym))
      loc = 0;
    else
      tcc_ir_opt_noreturn_call_epilogue_suppress(ir);
  }

  if (TCC_OPT(tcc_state, opt_dce)) {
    if (tcc_ir_opt_ub_only_body_elide(ir))
      loc = 0;
  }

  if (TCC_OPT(tcc_state, opt_dce)) {
    if (tcc_ir_opt_null_store_dom_return(ir))
      loc = 0;
  }

  if (TCC_OPT(tcc_state, opt_dce)) {
    if (tcc_ir_opt_trap_only_body_suppress(ir))
      loc = 0;
  }

  if (TCC_OPT(tcc_state, opt_dce)) {
    if (tcc_ir_opt_local_only_body_elide(ir))
      loc = 0;
  }

  if (TCC_OPT(tcc_state, opt_dce)) {
    if (tcc_ir_opt_const_return_uninit_elide(ir))
      loc = 0;
  }

  if (TCC_OPT(tcc_state, opt_dce)) {
    if (tcc_ir_opt_useless_function_body(ir))
      loc = 0;
  }

  dbg_scan_imm_dest(ir, "before-returnvalue-merge");
  tcc_ir_opt_returnvalue_merge(ir);
  dbg_scan_imm_dest(ir, "after-returnvalue-merge");

  if (TCC_OPT(tcc_state, opt_dce) && TCC_OPT(tcc_state, optimize) >= 2 && !tcc_state->ir_late_reopt_phase &&
      sym && sym->type.ref && !sym->type.ref->f.func_keep_tokens_for_noreturn)
  {
    int keep = 0;
    for (int i = 0; i < ir->next_instruction_index; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
        continue;
      Sym *callee = irop_get_sym_ex(ir, tcc_ir_op_get_src1(ir, q));
      if (!callee || !callee->type.ref || callee == sym)
        continue;
      /* Replayed at the end of the TU, a call to a function with no
       * prototype here is checked against one declared further down:
       * pr47428's `fn (0)` became "too few arguments" (see
       * body_calls_unprototyped in decl.c).  No replay for such a body. */
      if (callee->type.ref->f.func_type == FUNC_OLD)
      {
        keep = 0;
        break;
      }
      if (callee->type.ref->f.func_compiled && !(callee->type.t & VT_INLINE))
        continue;
      keep = 1;
    }
    if (keep)
      sym->type.ref->f.func_keep_tokens_for_noreturn = 1;
  }

  /* Re-check leaf status after all optimizations */
  if (!ir->leaffunc)
  {
    int still_has_call = ir_asm_clobbers_lr(ir);
    for (int i = 0; i < ir->next_instruction_index; ++i)
    {
      int op = ir->compact_instructions[i].op;
      if (((op == TCCIR_OP_FUNCCALLVAL || op == TCCIR_OP_FUNCCALLVOID) &&
           ir_call_makes_nonleaf(ir, &ir->compact_instructions[i])) ||
          op == TCCIR_OP_BUILTIN_APPLY)
      {
        still_has_call = 1;
        break;
      }
      /* Complex FP arithmetic lowers to __aeabi_* / __divsc3 calls in the
       * backend even when the FPU has the scalar op inline, so it keeps the
       * function non-leaf (LR must be saved). */
      if (op == TCCIR_OP_FADD || op == TCCIR_OP_FSUB || op == TCCIR_OP_FMUL || op == TCCIR_OP_FDIV)
      {
        IROperand cdest = tcc_ir_op_get_dest(ir, &ir->compact_instructions[i]);
        if (cdest.is_complex)
        {
          still_has_call = 1;
          break;
        }
      }
    }
    if (!still_has_call)
      ir->leaffunc = 1;
  }

  /* The call that made the function tail-call-only can be gone: the body
   * elision passes above drop a call to a callee with no effect (a
   * pure-forward wrapper whose callee folded empty).  Codegen emits no
   * epilogue for a tail-call-only function, so the body came out 0 bytes and
   * its symbol ran into the next function. */
  if (ir->tail_call_only)
  {
    int still_has_call = 0;
    for (int i = 0; i < ir->next_instruction_index && !still_has_call; ++i)
    {
      int op = ir->compact_instructions[i].op;
      still_has_call = op == TCCIR_OP_FUNCCALLVAL || op == TCCIR_OP_FUNCCALLVOID || op == TCCIR_OP_BUILTIN_APPLY;
    }
    if (!still_has_call)
      ir->tail_call_only = 0;
  }

  /* Re-check tail-call status after all optimizations (upgrade only; the
   * clear above is for a call that no longer exists).  Passes running after the pre-SSA analysis
   * in tcc_ir_backend_analyze_leaf_and_tail_calls can leave a lone call in
   * tail position — e.g. the ssa:narrow soft-FP demotion fold NOPs the
   * f2d/d2f conversion calls around a math libcall — which the early
   * analysis could not yet see.  The frame/stack guards in codegen still
   * veto ineligible functions afterwards. */
  if (!ir->tail_call_only && !ir->ssp && !ir->has_static_chain && !ir->push_arg_regs && !ir_asm_clobbers_lr(ir) &&
      sym && sym->type.ref &&
      sym->type.ref->f.func_type != FUNC_ELLIPSIS)
  {
    int call_count = 0, call_idx = -1, has_complex_fp = 0;
    for (int i = 0; i < ir->next_instruction_index; ++i)
    {
      const IRQuadCompact *q = &ir->compact_instructions[i];
      if ((q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && !tcc_ir_call_clobbers_nothing(ir, q))
      {
        call_count++;
        call_idx = i;
      }
      else if (q->op == TCCIR_OP_BUILTIN_APPLY)
      {
        call_count = 99;
        break;
      }
      if (q->op == TCCIR_OP_FADD || q->op == TCCIR_OP_FSUB || q->op == TCCIR_OP_FMUL || q->op == TCCIR_OP_FDIV)
      {
        IROperand dest = tcc_ir_op_get_dest(ir, q);
        if (dest.is_complex)
          has_complex_fp = 1;
      }
    }
    if (call_count == 1 && !has_complex_fp && call_idx >= 0 && ir_call_is_tail_positioned(ir, call_idx) &&
        !ir_tail_call_returns_hard_float(ir, call_idx))
    {
      ir->tail_call_only = 1;
      ir->leaffunc = 1;
    }
  }
}

/* ================================================================== */
/*  Backend entry — register allocation + codegen prep                */
/* ================================================================== */
void tcc_ir_backend_regalloc_pipeline(TCCIRState *ir, Sym *sym, int func_var,
                                      IRCFG *cfg, IRSSAState *ssa,
                                      unsigned *phase_start, const char *funcname,
                                      Sym *global_label_stack_start)
{
  pop_local_syms(NULL, 0);
  tcc_ir_mark_return_value_incoming_regs(ir);

  int saved_regs_for_alloc = tcc_state->registers_for_allocator;
  /* PASS_TIME split of the func-alloc bucket, phase by phase */
  TCCPassTimer ra_pt;
  tcc_pass_timing_begin(&ra_pt, "ra:setup_alloc");
  setup_register_allocation(ir, func_var);
  tcc_pass_timing_end(&ra_pt, -1);

  tcc_pass_timing_begin(&ra_pt, "ra:ssa_post_ra");
  run_ssa_and_post_ra_passes(ir, cfg, ssa);
  tcc_pass_timing_end(&ra_pt, -1);
  tcc_pass_timing_begin(&ra_pt, "ra:jump_thread");
  run_jump_threading_loop(ir);
  tcc_pass_timing_end(&ra_pt, -1);
  /* After threading, never before: threading retargets branches, and a branch
   * redirected into the block whose compare this deletes would arrive carrying
   * somebody else's flags.  After ra:cmp_imm_swap for the reason given there. */
  tcc_pass_timing_begin(&ra_pt, "ra:redundant_cmp");
  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("ra:redundant_cmp"))
    tcc_ir_opt_redundant_cmp(ir);
  tcc_pass_timing_end(&ra_pt, -1);
  tcc_ir_dump_after_pass(ir, "ra:redundant_cmp");
  tcc_pass_timing_begin(&ra_pt, "ra:min_stack_ref");
  compute_min_stack_ref(ir, func_var);
  tcc_pass_timing_end(&ra_pt, -1);
  tcc_state->registers_for_allocator = saved_regs_for_alloc;
  tcc_pass_timing_begin(&ra_pt, "ra:coalesce");
  run_register_coalescing(ir);
  tcc_pass_timing_end(&ra_pt, -1);
  /* Annotate dead 64-bit shift halves LAST.  The rules are gated on the
   * shift result having a single use, which only holds against the FINAL
   * instruction stream: this used to run before tcc_ir_ssa_regalloc, and a
   * later CSE that redirected a second reader onto the same shift left the
   * annotation claiming a half was dead when it had just acquired a live
   * reader.  Codegen then skipped emitting that half and read whatever the
   * register happened to hold -- silently wrong values, no crash.  Nothing
   * below this point rewrites operands. */
  tcc_pass_timing_begin(&ra_pt, "ra:shift64_dead_half");
  if (TCC_OPT(tcc_state, optimize) > 0)
    tcc_ir_opt_shift64_dead_half(ir);
  tcc_pass_timing_end(&ra_pt, -1);

  /* Same "nothing below rewrites operands" requirement, for the same reason. */
  tcc_pass_timing_begin(&ra_pt, "ra:zero_half64");
  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("zero_half64"))
    tcc_ir_opt_zero_half64(ir);
  tcc_pass_timing_end(&ra_pt, -1);

  /* After zero_half64, which clears the side table both passes write to, and
   * under the same "nothing below rewrites operands" requirement. */
  tcc_pass_timing_begin(&ra_pt, "ra:cmp_hi_only");
  if (TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("cmp_hi_only"))
    tcc_ir_opt_cmp_hi_only(ir);
  tcc_pass_timing_end(&ra_pt, -1);

  tcc_pass_timing_begin(&ra_pt, "ra:stack_layout");
  compute_stack_layout(ir, func_var);
  tcc_pass_timing_end(&ra_pt, -1);
  tcc_pass_timing_begin(&ra_pt, "ra:nested_fini");
  finalize_nested_functions(ir, sym);
  tcc_pass_timing_end(&ra_pt, -1);

  if (tcc_state->do_bench)
  {
    unsigned now = tcc_getclock_us();
    tcc_bench_log_phase(tcc_state, "func-alloc", funcname, &tcc_state->bench_function_alloc_time,
                        &tcc_state->bench_function_alloc_count, now - *phase_start);
    *phase_start = now;
  }

  run_post_alloc_passes(ir, sym, global_label_stack_start);
}
