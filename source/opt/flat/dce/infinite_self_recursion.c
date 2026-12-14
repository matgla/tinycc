/*
 *  TCC IR - Infinite Self-Recursion Collapse
 *
 *  Copyright (c) 2025 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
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

int tcc_ir_opt_infinite_self_recursion(TCCIRState *ir, Sym *func_sym)
{
  int n = ir->next_instruction_index;
  if (n == 0 || !func_sym)
    return 0;
  if (!tcc_state || TCC_OPT(tcc_state, optimize) < 2)
    return 0;

  int self_call_idx = -1;
  for (int i = 0; i < n && self_call_idx < 0; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;

    switch (q->op)
    {
    case TCCIR_OP_FUNCCALLVAL:
    case TCCIR_OP_FUNCCALLVOID:
    {
      Sym *callee = tcc_ir_op_src1_sym(ir, q);
      if (callee == func_sym)
      {
        self_call_idx = i;
        break;
      }
      /* Non-self call may return, then fall through to a RETURN — bail. */
      return 0;
    }
    /* Early exit/branch before the self-call breaks "unconditionally reached". */
    case TCCIR_OP_RETURNVALUE:
    case TCCIR_OP_RETURNVOID:
    case TCCIR_OP_JUMP:
    case TCCIR_OP_JUMPIF:
    case TCCIR_OP_SWITCH_TABLE:
    case TCCIR_OP_SWITCH_LOAD:
    case TCCIR_OP_IJUMP:
    case TCCIR_OP_INLINE_ASM:
    case TCCIR_OP_ASM_INPUT:
    case TCCIR_OP_ASM_OUTPUT:
    case TCCIR_OP_SETJMP:
    case TCCIR_OP_LONGJMP:
    case TCCIR_OP_NL_SETJMP:
    case TCCIR_OP_NL_LONGJMP:
    case TCCIR_OP_BUILTIN_APPLY_ARGS:
    case TCCIR_OP_BUILTIN_APPLY:
    case TCCIR_OP_BUILTIN_RETURN:
    case TCCIR_OP_TRAP:
    case TCCIR_OP_VLA_ALLOC:
    case TCCIR_OP_VLA_SP_SAVE:
    case TCCIR_OP_VLA_SP_RESTORE:
      return 0;
    default:
      break;
    }

    /* Volatile sym access is observable regardless of return — preserve. */
    for (int k = 0; k <= 2; k++)
    {
      IROperand op;
      if (k == 0)
      {
        if (!irop_config[q->op].has_dest)
          continue;
        op = tcc_ir_op_get_dest(ir, q);
      }
      else if (k == 1)
      {
        if (!irop_config[q->op].has_src1)
          continue;
        op = tcc_ir_op_get_src1(ir, q);
      }
      else
      {
        if (!irop_config[q->op].has_src2)
          continue;
        op = tcc_ir_op_get_src2(ir, q);
      }
      if (irop_is_sym(op))
      {
        Sym *sym = irop_get_sym_ex(ir, op);
        if (sym && (sym->type.t & VT_VOLATILE))
          return 0;
      }
    }

      /* A volatile MEMBER of a non-volatile symbol only shows up on the access,
       * not on the symbol's type. */
      if (tcc_ir_instr_access_is_volatile(ir, q))
        return 0;
  }

  if (self_call_idx < 0)
    return 0;

  LOG_IR_GEN("INFINITE-RECURSION-COLLAPSE: function unconditionally self-calls "
             "at i=%d; collapsing body to `b .`", self_call_idx);

  ir_opt_nop_body(ir, n);

  ir_opt_set_self_jump0(ir);

  ir_opt_reset_body_regs(ir);
  ir->noreturn = 1;
  /* A weak body may be replaced by a strong one that returns. */
  if (func_sym && func_sym->type.ref && !func_sym->a.weak)
    func_sym->type.ref->f.func_noreturn = 1;

  return 1;
}

/* ---- ssa-free tail recursion, with an accumulator ----------------------
 *
 * `return self(args)` and `return A op self(args)` (op one of + * & | ^,
 * commutative and associative in two's complement) become a jump back to the
 * top: the arguments go to the parameters and, for op, `acc = acc op A`; acc
 * starts at op's identity and every other `return X` returns `acc op X`.
 * `return fib(n - 1) + fib(n - 2)` keeps one call a trip instead of two
 * (tcc's frontend expands the other one level, as before).  gcc does the same
 * at -O2.
 *
 * Shapes, on the flat IR straight from the frontend:
 *     PARAMk[call] Xk ...  CALL self --> T  [A' <- ...]  R <- A op T  RETURNVALUE R
 *     PARAMk[call] Xk ...  CALL self --> R                            RETURNVALUE R
 * A is read after the call in the original and before the jump here: an
 * immediate, a register, or a variable read in place is the same value (a
 * variable whose address is never taken cannot change in the call); a read
 * through a pointer only when the function writes no memory and calls nothing
 * but itself.
 *
 * Refused: a parameter or local whose address is taken (the next trip would
 * reuse what the call gave a fresh copy), VLAs, setjmp, inline asm, nested
 * functions, varargs, and parameters or an accumulated result wider than 32
 * bits or floating (not associative). */

typedef struct
{
  int call, op, ret; /* instruction indexes; op -1 for a plain tail call */
  int jmp;           /* an expansion's `JMP end` after its return store, -1 none */
  int a_slot;        /* 1 or 2: the op's operand that is A */
  int args[16];      /* FUNCPARAMVAL index per parameter */
} TreSite;

/* One body tail recursion can loop: the function (head 0, returns are
   RETURNVALUE) or a one-level expansion of a self-call (returns store ret_vr
   and jump to end). */
typedef struct
{
  int head, end;   /* [head, end): end is next_instruction_index for the function */
  int32_t ret_vr;  /* -1: the function itself */
  int nparams;
  int32_t pvr[16]; /* the parameters' vregs */
} TreBody;

static int tre_prev_real(TCCIRState *ir, int i)
{
  for (i--; i >= 0; i--)
    if (ir->compact_instructions[i].op != TCCIR_OP_NOP)
      return i;
  return -1;
}

static int tre_next_real(TCCIRState *ir, int i)
{
  for (i++; i < ir->next_instruction_index; i++)
    if (ir->compact_instructions[i].op != TCCIR_OP_NOP)
      return i;
  return ir->next_instruction_index;
}

static int tre_identity(int op, int32_t *id)
{
  switch (op)
  {
  case TCCIR_OP_ADD: case TCCIR_OP_OR: case TCCIR_OP_XOR: *id = 0; return 1;
  case TCCIR_OP_MUL: *id = 1; return 1;
  case TCCIR_OP_AND: *id = -1; return 1;
  default: return 0;
  }
}

/* uses of VR as a value (its defining dest not counted) */
static int tre_uses(TCCIRState *ir, int32_t vr)
{
  int n = 0;
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    const IRRegistersConfig *rc = &irop_config[q->op];
    if (rc->has_dest)
    {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      if (irop_get_vreg(d) == vr && !irop_dest_defines_vreg(d))
        n++;
    }
    if (rc->has_src1 && tcc_ir_op_src1_vreg(ir, q) == vr)
      n++;
    if (rc->has_src2 && tcc_ir_op_src2_vreg(ir, q) == vr)
      n++;
    if (tcc_ir_op_is_mac(q->op) || q->op == TCCIR_OP_SELECT || q->op == TCCIR_OP_LOAD_INDEXED ||
        q->op == TCCIR_OP_STORE_INDEXED)
      if (irop_get_vreg(ir->iroperand_pool[q->operand_base + (rc->has_dest + rc->has_src1 + rc->has_src2)]) == vr)
        n++;
  }
  return n;
}

static int tre_is_self_call(TCCIRState *ir, int i, Sym *self)
{
  IRQuadCompact *q = &ir->compact_instructions[i];
  return q->op == TCCIR_OP_FUNCCALLVAL && tcc_ir_op_src1_sym(ir, q) == self;
}

/* each parameter's IR width, from the signature (one table: the
   self-expansion bodies have the same parameters in the same order).  A
   pointer is 64-bit on LP64: written back through 32-bit temps, the swapped
   pointer arguments of `return f(gcofac, fcofac, g, f);` came out truncated
   (x86_64 20020406-1). */
static int tre_pbt[16];

static int tre_param_btype(int t)
{
#if PTR_SIZE == 8
  if ((t & VT_BTYPE) == VT_PTR)
    return IROP_BTYPE_INT64;
#endif
  (void)t;
  return IROP_BTYPE_INT32;
}

/* a plain integer type of at most 32 bits, or a pointer */
static int tre_type_ok(int t)
{
  switch (t & VT_BTYPE)
  {
  case VT_INT: case VT_SHORT: case VT_BYTE: case VT_BOOL: case VT_PTR:
    return 1;
  default:
    return 0;
  }
}

/* is instruction I a store of a value to variable V (the frontend's
   `V <-- x [STORE]` in-place form, or an ASSIGN to it) */
static int tre_writes_var(TCCIRState *ir, int i, int32_t v)
{
  IRQuadCompact *q = &ir->compact_instructions[i];
  if ((q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_ASSIGN) || !irop_config[q->op].has_dest)
    return 0;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  return irop_get_vreg(d) == v && irop_dest_defines_vreg(d);
}

/* R (a TEMP) is used once at anchor A: the call/op shape before it */
static int tre_site_core(TCCIRState *ir, Sym *self, const TreBody *b, int memwrite, int a, int32_t rvr, TreSite *s)
{
  if (rvr < 0 || TCCIR_DECODE_VREG_TYPE(rvr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  int d = tre_prev_real(ir, a);
  if (d < b->head || ir->compact_instructions[a].is_jump_target || ir->compact_instructions[d].is_jump_target ||
      tre_uses(ir, rvr) != 1)
    return 0;
  IRQuadCompact *dq = &ir->compact_instructions[d];
  int c;
  s->op = -1;
  s->a_slot = 0;
  if (tre_is_self_call(ir, d, self) && irop_get_vreg(tcc_ir_op_get_dest(ir, dq)) == rvr)
    c = d;
  else
  {
    int32_t id;
    if (!tre_identity(dq->op, &id) || irop_get_vreg(tcc_ir_op_get_dest(ir, dq)) != rvr ||
        tcc_ir_op_dest_is_lval(ir, dq) || tcc_ir_barrel_shift_at(ir, dq))
      return 0;
    c = tre_prev_real(ir, d);
    if (c < b->head || !tre_is_self_call(ir, c, self))
      return 0;
    int32_t t = irop_get_vreg(tcc_ir_op_get_dest(ir, &ir->compact_instructions[c]));
    IROperand s1 = tcc_ir_op_get_src1(ir, dq), s2 = tcc_ir_op_get_src2(ir, dq);
    IROperand av;
    if (irop_get_tag(s2) == IROP_TAG_VREG && !s2.is_lval && irop_get_vreg(s2) == t)
      s->a_slot = 1, av = s1;
    else if (irop_get_tag(s1) == IROP_TAG_VREG && !s1.is_lval && irop_get_vreg(s1) == t)
      s->a_slot = 2, av = s2;
    else
      return 0;
    if (t < 0 || tre_uses(ir, t) != 1 || irop_get_vreg(av) == t)
      return 0;
    /* A: a constant, a register, a variable read in place -- or memory, when
       nothing in the function writes any */
    if (av.is_lval && !irop_is_vreg_value(av) && memwrite)
      return 0;
    if (irop_get_btype(tcc_ir_op_get_dest(ir, dq)) != IROP_BTYPE_INT32)
      return 0;
    s->op = d;
  }
  s->call = c;
  s->ret = a;
  /* the call's arguments, one per parameter */
  for (int k = 0; k < b->nparams; k++)
    s->args[k] = -1;
  int cid = TCCIR_DECODE_CALL_ID((uint32_t)tcc_ir_op_src2_imm(ir, &ir->compact_instructions[c]));
  int found = 0;
  for (int j = c - 1; j >= b->head; j--)
  {
    IRQuadCompact *pq = &ir->compact_instructions[j];
    if ((pq->op == TCCIR_OP_FUNCCALLVAL || pq->op == TCCIR_OP_FUNCCALLVOID) &&
        TCCIR_DECODE_CALL_ID((uint32_t)tcc_ir_op_src2_imm(ir, pq)) == cid)
      break;
    if (pq->op != TCCIR_OP_FUNCPARAMVAL)
      continue;
    uint32_t enc = (uint32_t)tcc_ir_op_src2_imm(ir, pq);
    if (TCCIR_DECODE_CALL_ID(enc) != cid)
      continue;
    int k = TCCIR_DECODE_PARAM_IDX(enc);
    if (k >= b->nparams || s->args[k] >= 0)
      return 0;
    s->args[k] = j;
    found++;
  }
  return found == b->nparams;
}

/* the site anchored at instruction A of body B, or 0 */
static int tre_site_at(TCCIRState *ir, Sym *self, const TreBody *b, int memwrite, int a, TreSite *s)
{
  IRQuadCompact *q = &ir->compact_instructions[a];
  s->jmp = -1;
  if (b->ret_vr < 0)
  {
    if (q->op != TCCIR_OP_RETURNVALUE)
      return 0;
    IROperand rv = tcc_ir_op_get_src1(ir, q);
    if (irop_get_tag(rv) != IROP_TAG_VREG || rv.is_lval)
      return 0;
    return tre_site_core(ir, self, b, memwrite, a, irop_get_vreg(rv), s);
  }
  /* an expansion's return: `ret_vr <- R`, then `JMP end` or the end itself */
  if (!tre_writes_var(ir, a, b->ret_vr))
    return 0;
  IROperand rv = tcc_ir_op_get_src1(ir, q);
  if (irop_get_tag(rv) != IROP_TAG_VREG || rv.is_lval)
    return 0;
  int nx = tre_next_real(ir, a);
  if (nx < b->end)
  {
    IRQuadCompact *jq = &ir->compact_instructions[nx];
    if (jq->op != TCCIR_OP_JUMP || (int)tcc_ir_op_dest_imm(ir, jq) != b->end || jq->is_jump_target)
      return 0;
    s->jmp = nx;
  }
  else if (nx != b->end)
    return 0;
  return tre_site_core(ir, self, b, memwrite, a, irop_get_vreg(rv), s);
}

/* the operand form a write to variable or parameter V takes here: the
   in-place slot form the frontend writes them through, else a plain register */
static IROperand tre_var_dest(TCCIRState *ir, int32_t v, int *store)
{
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    const IRRegistersConfig *rc = &irop_config[q->op];
    for (int k = 0; k < 3; k++)
    {
      if (k == 0 ? !rc->has_dest : k == 1 ? !rc->has_src1 : !rc->has_src2)
        continue;
      IROperand o = tcc_ir_op_get_slot(ir, q, k);
      if (irop_get_vreg(o) == v && irop_get_tag(o) == IROP_TAG_STACKOFF && o.is_lval && irop_is_local(o))
      {
        *store = 1;
        return o;
      }
    }
  }
  *store = 0;
  return irop_make_vreg(v, IROP_BTYPE_INT32);
}

/* The argument value X of a parameter write, when X is a temp whose one
 * definition is plain arithmetic of immediates and variables/parameters: that
 * instruction, so the write can compute it in place (`n <- n - 2`, not
 * `t <- n - 2 ... n <- t`, a copy the allocator does not always fold).
 * NOTWRITTEN lists the parameters already written before this one: an operand
 * naming one of them would read the new value.  -1 when not applicable. */
static int tre_arg_def(TCCIRState *ir, IROperand x, int from, int to, const int32_t *written, int nwritten)
{
  int32_t t = irop_get_vreg(x);
  if (irop_get_tag(x) != IROP_TAG_VREG || x.is_lval || t < 0 || TCCIR_DECODE_VREG_TYPE(t) != TCCIR_VREG_TYPE_TEMP)
    return -1;
  int def = -1, ndef = 0;
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_NOP && irop_config[q->op].has_dest && irop_get_vreg(tcc_ir_op_get_dest(ir, q)) == t &&
        irop_dest_defines_vreg(tcc_ir_op_get_dest(ir, q)))
      def = i, ndef++;
  }
  if (ndef != 1 || def < from || def > to)
    return -1;
  IRQuadCompact *dq = &ir->compact_instructions[def];
  switch (dq->op)
  {
  case TCCIR_OP_ADD: case TCCIR_OP_SUB: case TCCIR_OP_AND: case TCCIR_OP_OR: case TCCIR_OP_XOR: case TCCIR_OP_SHL:
  case TCCIR_OP_SHR: case TCCIR_OP_SAR:
    break;
  default:
    return -1;
  }
  if (tcc_ir_barrel_shift_at(ir, dq) || irop_get_btype(tcc_ir_op_get_dest(ir, dq)) != IROP_BTYPE_INT32)
    return -1;
  for (int side = 1; side <= 2; side++)
  {
    IROperand o = tcc_ir_op_get_slot(ir, dq, side);
    if (irop_is_immediate(o) && !irop_is_sym(o) && !o.is_lval)
      continue;
    int32_t ov = irop_get_vreg(o);
    if (ov < 0 || !irop_is_vreg_value(o))
      return -1;
    int vt = TCCIR_DECODE_VREG_TYPE(ov);
    if (vt != TCCIR_VREG_TYPE_VAR && vt != TCCIR_VREG_TYPE_PARAM)
      return -1;
    for (int w = 0; w < nwritten; w++)
      if (written[w] == ov)
        return -1;
    /* nothing in between may write it (a call cannot: its address is not taken) */
    for (int i = def + 1; i < to; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op != TCCIR_OP_NOP && irop_config[q->op].has_dest && irop_get_vreg(tcc_ir_op_get_dest(ir, q)) == ov &&
          irop_dest_defines_vreg(tcc_ir_op_get_dest(ir, q)))
        return -1;
    }
  }
  return tre_uses(ir, t) == 1 ? def : -1;
}

/* insert a NOP at POS (fixing jumps), keeping the bodies' bounds in step */
static void tre_insert(TCCIRState *ir, int pos, TreBody *bodies, int nb)
{
  insert_instr_at(ir, pos, TCCIR_OP_NOP, IROP_NONE, IROP_NONE, IROP_NONE);
  for (int k = 0; k < nb; k++)
  {
    if (bodies[k].head > pos)
      bodies[k].head++;
    if (bodies[k].end >= pos)
      bodies[k].end++;
  }
}

static void tre_put(TCCIRState *ir, int pos, TccIrOp op, IROperand d, IROperand s1, IROperand s2, int line)
{
  write_instr_at_nop(ir, pos, op, d, s1, s2);
  ir->compact_instructions[pos].line_num = line;
}

/* the function's safety checks; *memwrite: it writes memory or calls others */
static int tre_function_ok(TCCIRState *ir, Sym *self, int *memwrite)
{
  int n = ir->next_instruction_index, self_calls = 0;
  *memwrite = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    switch (q->op)
    {
    case TCCIR_OP_INLINE_ASM: case TCCIR_OP_ASM_INPUT: case TCCIR_OP_ASM_OUTPUT: case TCCIR_OP_SETJMP:
    case TCCIR_OP_LONGJMP: case TCCIR_OP_NL_SETJMP: case TCCIR_OP_NL_LONGJMP: case TCCIR_OP_BUILTIN_APPLY_ARGS:
    case TCCIR_OP_BUILTIN_APPLY: case TCCIR_OP_VLA_ALLOC: case TCCIR_OP_SET_CHAIN: case TCCIR_OP_IJUMP:
    case TCCIR_OP_LEA:
      return 0;
    case TCCIR_OP_FUNCCALLVAL: case TCCIR_OP_FUNCCALLVOID:
      if (tcc_ir_op_src1_sym(ir, q) == self)
        self_calls++;
      else
        *memwrite = 1;
      break;
    default:
      break;
    }
    if (q->op == TCCIR_OP_NOP)
      continue;
    /* an address of a frame slot anywhere: some local's address is taken */
    const IRRegistersConfig *rc = &irop_config[q->op];
    for (int k = 0; k < 3; k++)
    {
      if (k == 0 ? !rc->has_dest : k == 1 ? !rc->has_src1 : !rc->has_src2)
        continue;
      IROperand o = tcc_ir_op_get_slot(ir, q, k);
      if (irop_get_tag(o) == IROP_TAG_STACKOFF && !o.is_lval)
        return 0;
      int32_t vr = irop_get_vreg(o);
      if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP && tcc_ir_vreg_flag_addrtaken_get(ir, vr))
        return 0;
    }
    if (ir_op_has(q->op, IR_HZ_MEM_WRITE) && q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
    {
      IROperand d = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : IROP_NONE;
      if (!(irop_get_tag(d) == IROP_TAG_STACKOFF && irop_is_local(d) && irop_get_vreg(d) >= 0))
        *memwrite = 1;
    }
  }
  return self_calls > 0;
}

/* The loop's exit after its body.  The frontend's `if (n <= 1) return n;`
 * leaves the head as
 *     CMP; JUMPIF c -> B0;  E: <exit, ending in JMP / RETURNVALUE>;  B0: <body ... JMP head>
 * so every trip takes the branch and the exit jumps out of the middle.  Swap
 * E behind the body and invert the test: the trip falls through, the exit is
 * the one taken branch.  A pure placement change, remapped like
 * loop_relayout.c: E must be straight line with no way in but the fall
 * through, and the body must end in a jump (nothing falls into E). */
static void tre_exit_last(TCCIRState *ir, int head, int end)
{
  int c = head;
  while (c < end && ir->compact_instructions[c].op == TCCIR_OP_NOP)
    c++;
  if (c >= end || ir->compact_instructions[c].op != TCCIR_OP_CMP)
    return;
  int j = tre_next_real(ir, c);
  if (j >= end || ir->compact_instructions[j].op != TCCIR_OP_JUMPIF)
    return;
  int b0 = (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[j]);
  int e0 = j + 1, e1 = b0 - 1;
  int b1 = tre_prev_real(ir, end);
  if (b0 <= e0 || b0 >= end || b1 < b0 || ir->compact_instructions[b1].op != TCCIR_OP_JUMP)
    return;
  /* E: straight line, entered only by falling through, and leaving */
  int last = -1;
  for (int i = e0; i <= e1; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->is_jump_target || q->op == TCCIR_OP_JUMPIF || q->op == TCCIR_OP_SWITCH_TABLE || q->op == TCCIR_OP_IJUMP)
      return;
    if (q->op != TCCIR_OP_NOP)
      last = i;
  }
  if (last < 0 || (ir->compact_instructions[last].op != TCCIR_OP_JUMP &&
                   ir->compact_instructions[last].op != TCCIR_OP_RETURNVALUE &&
                   ir->compact_instructions[last].op != TCCIR_OP_RETURNVOID))
    return;
  /* nothing outside [e0, b1] may fall into it: b1 is a jump */
  int le = e1 - e0 + 1, lb = b1 - b0 + 1, cond = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[j]);
  int inv = invert_condition(cond);
  if (inv < 0)
    return;
  IRQuadCompact *tmp = tcc_malloc(sizeof(IRQuadCompact) * (size_t)(le + lb));
  memcpy(tmp, &ir->compact_instructions[b0], sizeof(IRQuadCompact) * (size_t)lb);
  memcpy(tmp + lb, &ir->compact_instructions[e0], sizeof(IRQuadCompact) * (size_t)le);
  memcpy(&ir->compact_instructions[e0], tmp, sizeof(IRQuadCompact) * (size_t)(le + lb));
  tcc_free(tmp);
#define TRE_MAP(old) ((old) < e0 || (old) > b1 ? (old) : (old) >= b0 ? e0 + ((old) - b0) : e0 + lb + ((old) - e0))
  int n = ir->next_instruction_index;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
      continue;
    IROperand *dest = &ir->iroperand_pool[q->operand_base];
    dest->u.imm32 = TRE_MAP(dest->u.imm32);
  }
  for (int t = 0; t < ir->num_switch_tables; t++)
  {
    TCCIRSwitchTable *table = &ir->switch_tables[t];
    table->default_target = TRE_MAP(table->default_target);
    for (int k = 0; table->targets && k < table->num_entries; k++)
      table->targets[k] = TRE_MAP(table->targets[k]);
  }
#undef TRE_MAP
  /* the head's test now leaves for the exit */
  IRQuadCompact *jq = &ir->compact_instructions[j];
  tcc_ir_op_set_dest(ir, jq, irop_make_imm32(-1, e0 + lb, IROP_BTYPE_INT32));
  tcc_ir_op_set_src1(ir, jq, irop_make_imm32(-1, inv, IROP_BTYPE_INT32));
  tcc_ir_frame_scope_widen(ir, e0, b1);
  for (int i = e0; i <= b1; i++)
    ir->compact_instructions[i].is_jump_target = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
      continue;
    int t = ir->iroperand_pool[q->operand_base].u.imm32;
    if (t >= e0 && t <= b1)
      ir->compact_instructions[t].is_jump_target = 1;
  }
  for (int t = 0; t < ir->num_switch_tables; t++)
  {
    TCCIRSwitchTable *table = &ir->switch_tables[t];
    if (table->default_target >= e0 && table->default_target <= b1)
      ir->compact_instructions[table->default_target].is_jump_target = 1;
    for (int k = 0; table->targets && k < table->num_entries; k++)
      if (table->targets[k] >= e0 && table->targets[k] <= b1)
        ir->compact_instructions[table->targets[k]].is_jump_target = 1;
  }
}

/* Loop body B (bodies[bi]); returns the number of sites turned into jumps. */
static int tre_body(TCCIRState *ir, Sym *self, TreBody *bodies, int nb, int bi, int memwrite, int acc_ok)
{
  TreBody *b = &bodies[bi];
  TreSite s;
  /* one op for every site */
  int acc_op = -1, nsites = 0;
  for (int a = b->head; a < b->end; a++)
  {
    if (!tre_site_at(ir, self, b, memwrite, a, &s))
      continue;
    nsites++;
    if (s.op >= 0)
    {
      int op = ir->compact_instructions[s.op].op;
      if (acc_op >= 0 && acc_op != op)
        return 0;
      acc_op = op;
    }
  }
  if (!nsites || (acc_op >= 0 && !acc_ok))
    return 0;
  int32_t acc = -1, ident = 0;
  int loop_head = b->head;
  int line0 = ir->compact_instructions[b->head < ir->next_instruction_index ? b->head : 0].line_num;
  if (acc_op >= 0)
  {
    tre_identity(acc_op, &ident);
    acc = tcc_ir_vreg_alloc_var(ir);
    int at = b->head;
    tre_insert(ir, at, bodies, nb); /* the body's own head stays, its end moves */
    tre_put(ir, at, TCCIR_OP_ASSIGN, irop_make_vreg(acc, IROP_BTYPE_INT32), irop_make_imm32(-1, ident, IROP_BTYPE_INT32),
            IROP_NONE, line0);
    loop_head = at + 1;
    b->head = loop_head;
  }
  IROperand acc_v = acc >= 0 ? irop_make_vreg(acc, IROP_BTYPE_INT32) : IROP_NONE;
  int done = 0;
  for (int guard = 0; guard < 64; guard++)
  {
    int found = -1;
    for (int a = b->head; a < b->end && found < 0; a++)
      if (tre_site_at(ir, self, b, memwrite, a, &s))
        found = a;
    if (found < 0)
      break;
    int line = ir->compact_instructions[s.call].line_num;
    /* the arguments into temps where they are computed */
    int32_t tk[16];
    int argdef[16];
    int32_t written[16];
    for (int k = 0; k < b->nparams; k++)
    {
      IROperand x = tcc_ir_op_get_src1(ir, &ir->compact_instructions[s.args[k]]);
      /* an argument the write can compute in place, given the parameters
         written before it: parameter k is written k-th */
      argdef[k] = tre_arg_def(ir, x, b->head, s.call, written, k);
      written[k] = b->pvr[k];
      if (argdef[k] >= 0)
      {
        ir->compact_instructions[s.args[k]].op = TCCIR_OP_NOP;
        tk[k] = -1;
        continue;
      }
      tk[k] = tcc_ir_vreg_alloc_temp(ir);
      if (tre_pbt[k] == IROP_BTYPE_INT64)
        tcc_ir_set_llong_type(ir, tk[k]);
      write_instr_at_nop(ir, s.args[k], TCCIR_OP_ASSIGN, irop_make_vreg(tk[k], tre_pbt[k]), x, IROP_NONE);
    }
    /* the recomputed definitions' operands, before their slots go */
    TccIrOp aop[16];
    IROperand aa[16], ab[16];
    for (int k = 0; k < b->nparams; k++)
      if (argdef[k] >= 0)
      {
        IRQuadCompact *dq = &ir->compact_instructions[argdef[k]];
        aop[k] = (TccIrOp)dq->op;
        aa[k] = tcc_ir_op_get_src1(ir, dq);
        ab[k] = tcc_ir_op_get_src2(ir, dq);
        dq->op = TCCIR_OP_NOP;
      }
    IROperand av = s.op >= 0 ? tcc_ir_op_get_slot(ir, &ir->compact_instructions[s.op], s.a_slot) : IROP_NONE;
    /* the old op, return and jump go first: their slots are dead */
    if (s.op >= 0)
      ir->compact_instructions[s.op].op = TCCIR_OP_NOP;
    ir->compact_instructions[s.ret].op = TCCIR_OP_NOP;
    if (s.jmp >= 0)
      ir->compact_instructions[s.jmp].op = TCCIR_OP_NOP;
    /* call slot: acc op= A; params = temps; JMP loop_head */
    int pos = s.call, first = 1;
    if (s.op >= 0)
    {
      tre_put(ir, pos, (TccIrOp)acc_op, acc_v, acc_v, av, line);
      first = 0;
      pos++;
    }
    for (int k = 0; k < b->nparams; k++)
    {
      int store;
      IROperand pd = tre_var_dest(ir, b->pvr[k], &store);
      if (!store)
        pd = irop_make_vreg(b->pvr[k], tre_pbt[k]);
      if (!first)
        tre_insert(ir, pos, bodies, nb);
      if (argdef[k] >= 0)
      {
        /* compute it straight into the parameter: a register-form dest */
        IROperand rd = irop_make_vreg(b->pvr[k], tre_pbt[k]);
        (void)store;
        tre_put(ir, pos, aop[k], rd, aa[k], ab[k], line);
      }
      else
        tre_put(ir, pos, store ? TCCIR_OP_STORE : TCCIR_OP_ASSIGN, pd, irop_make_vreg(tk[k], tre_pbt[k]),
                IROP_NONE, line);
      first = 0;
      pos++;
    }
    if (!first)
      tre_insert(ir, pos, bodies, nb);
    tre_put(ir, pos, TCCIR_OP_JUMP, irop_make_imm32(-1, loop_head, IROP_BTYPE_INT32), IROP_NONE, IROP_NONE, line);
    ir->compact_instructions[loop_head].is_jump_target = 1;
    done++;
  }
  /* every remaining return gives acc op X */
  if (acc >= 0)
    for (int a = b->head; a < b->end; a++)
    {
      IRQuadCompact *q = &ir->compact_instructions[a];
      int line = q->line_num;
      if (b->ret_vr < 0 ? q->op != TCCIR_OP_RETURNVALUE : !tre_writes_var(ir, a, b->ret_vr))
        continue;
      IROperand x = tcc_ir_op_get_src1(ir, q);
      int32_t t = tcc_ir_vreg_alloc_temp(ir);
      IROperand tv = irop_make_vreg(t, IROP_BTYPE_INT32);
      if (b->ret_vr < 0)
      {
        tre_put(ir, a, (TccIrOp)acc_op, tv, acc_v, x, line);
        tre_insert(ir, a + 1, bodies, nb);
        tre_put(ir, a + 1, TCCIR_OP_RETURNVALUE, IROP_NONE, tv, IROP_NONE, line);
      }
      else
      {
        IRQuadCompact *sq = &ir->compact_instructions[a];
        TccIrOp sop = sq->op;
        IROperand dst = tcc_ir_op_get_dest(ir, sq);
        tre_put(ir, a, (TccIrOp)acc_op, tv, acc_v, x, line);
        tre_insert(ir, a + 1, bodies, nb);
        tre_put(ir, a + 1, sop, dst, tv, IROP_NONE, line);
      }
      a++;
    }
  if (done && !tcc_ir_opt_pass_disabled("tail_recursion_exit_last"))
    tre_exit_last(ir, b->head, b->end);
  return done;
}

int tcc_ir_opt_tail_recursion(TCCIRState *ir, Sym *self)
{
  int n = ir->next_instruction_index;
  if (!self || !self->type.ref || n == 0 || TCC_OPT(tcc_state, optimize) < 2 || self->a.nested_func ||
      self->type.ref->f.func_type == FUNC_ELLIPSIS || tcc_ir_opt_pass_disabled("tail_recursion"))
    return 0;
  if (!tre_type_ok(self->type.ref->type.t))
    return 0;
  TreBody bodies[5];
  int nb = 0;
  /* the expansions, then the function */
  for (int k = 0; k < ir->nb_self_exp; k++)
  {
    TreBody *b = &bodies[nb];
    b->head = ir->self_exp[k].head;
    b->end = ir->self_exp[k].end;
    b->ret_vr = ir->self_exp[k].ret_vr;
    b->nparams = ir->self_exp[k].nparams;
    if (b->head < 0 || b->end > n || b->head >= b->end || b->nparams > 16)
      continue;
    for (int p = 0; p < b->nparams; p++)
      b->pvr[p] = ir->self_exp[k].pvr[p];
    nb++;
  }
  TreBody *fb = &bodies[nb];
  fb->head = 0;
  fb->end = n;
  fb->ret_vr = -1;
  fb->nparams = 0;
  for (Sym *p = sym_first(self->type.ref); p; p = p->next)
  {
    if ((p->type.t & VT_BTYPE) == VT_VOID && !p->next && fb->nparams == 0)
      break;
    if (fb->nparams == 16 || !tre_type_ok(p->type.t))
      return 0;
    fb->pvr[fb->nparams] = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_PARAM, fb->nparams);
    tre_pbt[fb->nparams] = tre_param_btype(p->type.t);
    fb->nparams++;
  }
  if (fb->nparams != ir->next_parameter)
    return 0;
  for (int k = 0; k < nb; k++)
    if (bodies[k].nparams != fb->nparams)
      return 0;
  int nbodies = nb + 1;
  int memwrite;
  if (!tre_function_ok(ir, self, &memwrite))
    return 0;
  const int acc_ok = (self->type.ref->type.t & VT_BTYPE) == VT_INT;
  int done = 0;
  /* the expansions from the last: an insertion moves only what follows it */
  for (int pass = 0; pass < nb; pass++)
  {
    int pick = -1;
    for (int k = 0; k < nb; k++)
      if (bodies[k].ret_vr >= 0 && (pick < 0 || bodies[k].head > bodies[pick].head))
        pick = k;
    if (pick < 0)
      break;
    done += tre_body(ir, self, bodies, nbodies, pick, memwrite, acc_ok);
    bodies[pick].ret_vr = -2; /* done */
  }
  fb->end = ir->next_instruction_index;
  done += tre_body(ir, self, bodies, nbodies, nb, memwrite, acc_ok);
  return done;
}
