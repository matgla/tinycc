/*
 *  TCC IR - SSA constant frame slots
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
 */

/* ssa:slot_const -- load_cse forgets a frame slot at every call, every store
 * through an unknown pointer and every join.  For a slot nothing unseen can
 * write, none of that matters: a read R takes the constant W stored when
 *
 *   - no address of the slot's object escapes, and every store through one
 *     that stays has a constant offset, so the writes listed are all there are;
 *   - W dominates R;
 *   - every other write X overlapping the bytes R reads strictly dominates W,
 *     or comes after R in the code with no jump from there back over R, or W
 *     is in R's block with no such X between them.
 *
 * Then W is the last write on every path to R.  A path from X to R avoiding W
 * would, after a path from the entry to X avoiding W (one exists: W does not
 * dominate X), reach R without W.  Loops need no special case.
 *
 * The same holds for a register W stored, if it has a single definition.
 *
 * A slot something unseen can write still keeps what W stored up to the next
 * call or store through a pointer that names no slot, in W's own block. */

#define USING_GLOBALS
#include "ir.h"
#include "opt.h"
#include "ssa_opt.h"
#include "opt_alias.h"
#include "op_props.h"
#include <limits.h>

#define SC_NONE INT_MAX       /* no frame address */
#define SC_MANY (INT_MAX - 1) /* an address of some frame object */
#define SC_MAX_WRITES 1024
#define SC_MAX_RUN 16

typedef struct
{
  int lo, hi; /* frame bytes written */
  int instr;
  int known;  /* VAL is what was stored, and its type that of the access */
  int btype;
  IROperand val;
} ScWrite;

typedef struct
{
  IRSSAOptCtx *ctx;
  TCCIRState *ir;
  int32_t *base[4]; /* by vreg type: the start of the object its value points into, SC_NONE, SC_MANY */
  int nbase[4];
  int *bad; /* starts of the objects with writes not listed */
  int nbad, badcap;
  int all_bad;  /* an address of some object, not known which, is out of sight */
  int overflow; /* too many writes to list */
  int *barrier; /* by instruction: the last one before it that may write any object out of sight, -1 */
  int *call;    /* ... and the last call */
  int *crossed; /* by instruction: > 0 when a jump from it or below goes back to it or above */
  uint8_t *param_set; /* by position: the parameter is assigned somewhere */
  ScWrite *w;
  int nw, wcap;
  int yf_writes; /* -fyasc-facts: calls listed as writes of what they are handed */
} ScState;

static int sc_is_float(int btype)
{
  return btype == IROP_BTYPE_FLOAT32 || btype == IROP_BTYPE_FLOAT64;
}

static int sc_is_frame_addr(IROperand op)
{
  return irop_get_tag(op) == IROP_TAG_STACKOFF && irop_get_vreg(op) < 0 && irop_is_local(op) && !op.is_lval &&
         !irop_is_llocal(op);
}

static int sc_is_frame_slot(IROperand op)
{
  return irop_get_tag(op) == IROP_TAG_STACKOFF && irop_get_vreg(op) < 0 && irop_is_local(op) && op.is_lval &&
         !irop_is_llocal(op) && !op.is_param;
}

static int32_t *sc_base(ScState *s, int32_t vr)
{
  if (vr < 0)
    return NULL;
  int t = TCCIR_DECODE_VREG_TYPE(vr), p = TCCIR_DECODE_VREG_POSITION(vr);
  return t >= 1 && t <= 3 && p < s->nbase[t] ? &s->base[t][p] : NULL;
}

/* Without a guard byte above each object (-g) a pointer one past the end of an
 * array is the next object's address: `f(t + 4)` may write t[3].  The object
 * below the one at BASE when the two can be confused, else BASE. */
static int sc_object_below(ScState *s, int base)
{
  int lo, hi;
  if (!tcc_ir_frame_object_at(s->ir, base - 1, &lo, &hi) || hi != base)
    return base;
  int size = tcc_ir_frame_object_size_at(s->ir, lo);
  return size >= 0 && lo + size < hi ? base : lo;
}

static void sc_poison(ScState *s, int base)
{
  if (base == SC_NONE)
    return;
  if (base == SC_MANY)
  {
    s->all_bad = 1;
    return;
  }
  for (int k = 0; k < s->nbad; k++)
    if (s->bad[k] == base)
      return;
  if (s->nbad == s->badcap)
  {
    s->badcap = s->badcap ? 2 * s->badcap : 8;
    s->bad = tcc_realloc(s->bad, sizeof *s->bad * s->badcap);
  }
  s->bad[s->nbad++] = base;
  int below = sc_object_below(s, base);
  if (below != base)
    sc_poison(s, below);
}

/* The object an address at OFF points into; SC_MANY when no object is known there. */
static int sc_object(ScState *s, int off)
{
  int lo, hi;
  if (tcc_ir_frame_object_at(s->ir, off, &lo, &hi))
    return lo;
  if (tcc_ir_frame_object_at(s->ir, off - 1, &lo, &hi))
    return lo;
  return SC_MANY;
}

/* What the value (not a deref) of OP points into. */
static int sc_value_base(ScState *s, IROperand op)
{
  if (sc_is_frame_addr(op))
    return op.is_param ? SC_MANY : sc_object(s, irop_get_stack_offset(op));
  int tag = irop_get_tag(op);
  if (irop_get_vreg(op) < 0 || irop_is_sym(op) || (tag == IROP_TAG_VREG && op.is_lval) ||
      (tag == IROP_TAG_STACKOFF && irop_is_llocal(op)) || (tag != IROP_TAG_VREG && tag != IROP_TAG_STACKOFF))
    return SC_NONE;
  int32_t *b = sc_base(s, irop_get_vreg(op));
  return b ? *b : SC_NONE;
}

static int sc_merge(int32_t *into, int b)
{
  if (b == SC_NONE || *into == SC_MANY || *into == b)
    return 0;
  *into = *into == SC_NONE ? b : SC_MANY;
  return 1;
}

/* The result is an address into the object its address operand points into. */
static int sc_derives(int op)
{
  return op == TCCIR_OP_ASSIGN || op == TCCIR_OP_LEA || op == TCCIR_OP_ADD || op == TCCIR_OP_SUB ||
         op == TCCIR_OP_SELECT || op == TCCIR_OP_LOAD || op == TCCIR_OP_STORE;
}

/* A variable read back through its own address would hand out what it holds. */
static int sc_var_is_private(ScState *s, int32_t vr)
{
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
    return 1;
  IRLiveInterval *li = tcc_ir_vreg_live_interval(s->ir, vr);
  return li && !li->addrtaken;
}

/* Fills base[] to a fixpoint; 0 when a vreg is out of range or it did not settle. */
static int sc_build_bases(ScState *s)
{
  TCCIRState *ir = s->ir;
  IRSSAState *ssa = s->ctx->ssa;
  IRCFG *cfg = s->ctx->cfg;
  s->nbase[TCCIR_VREG_TYPE_VAR] = ir->next_local_variable;
  s->nbase[TCCIR_VREG_TYPE_TEMP] = ir->next_temporary_variable;
  s->nbase[TCCIR_VREG_TYPE_PARAM] = ir->next_parameter;
  for (int t = 1; t <= 3; t++)
  {
    s->base[t] = tcc_malloc(sizeof(int32_t) * (s->nbase[t] + 1));
    for (int p = 0; p <= s->nbase[t]; p++)
      s->base[t][p] = SC_NONE;
  }
  for (int round = 0; round < 32; round++)
  {
    int changed = 0;
    for (int i = 0; i < ir->next_instruction_index; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (!sc_derives(q->op))
        continue;
      IROperand d = tcc_ir_op_get_dest(ir, q);
      if (!irop_dest_defines_vreg(d))
        continue;
      int b = irop_config[q->op].has_src1 ? sc_value_base(s, tcc_ir_op_get_src1(ir, q)) : SC_NONE;
      int b2 = irop_config[q->op].has_src2 ? sc_value_base(s, tcc_ir_op_get_src2(ir, q)) : SC_NONE;
      if (b == SC_NONE && b2 == SC_NONE)
        continue;
      int32_t *db = sc_base(s, irop_get_vreg(d));
      if (!db)
        return 0;
      changed |= sc_merge(db, b);
      changed |= sc_merge(db, b2);
    }
    for (int b = 0; ssa && ssa->block_phis && b < cfg->num_blocks; b++)
      for (IRPhiNode *phi = ssa->block_phis[b]; phi; phi = phi->next)
        for (int k = 0; k < phi->num_operands; k++)
        {
          int32_t *from = sc_base(s, phi->operands[k].vreg);
          if (!from || *from == SC_NONE)
            continue;
          int32_t *db = sc_base(s, phi->dest_vreg);
          if (!db)
            return 0;
          changed |= sc_merge(db, *from);
        }
    if (!changed)
      return 1;
  }
  return 0;
}

static int sc_width(IROperand op)
{
  int bt = irop_get_btype(op);
  if (op.is_complex || irop_is_ldouble(op) || bt == IROP_BTYPE_STRUCT)
    return 0;
  return ir_opt_store_btype_size_bytes(bt);
}

/* base + (index << scale), both constant, as a frame offset. */
static int sc_indexed_off(ScState *s, IRQuadCompact *q, IROperand base, int *off)
{
  IROperand scale = tcc_ir_op_get_scale(s->ir, q);
  int32_t slot;
  if (sc_is_frame_addr(base) && !base.is_param)
    *off = irop_get_stack_offset(base);
  else if (irop_get_tag(base) != IROP_TAG_VREG || base.is_lval ||
           !ssa_opt_resolve_frame_addr(s->ctx, irop_get_vreg(base), off, &slot))
    return 0;
  if (!irop_is_none(scale) && (irop_get_tag(scale) != IROP_TAG_IMM32 || (unsigned)irop_get_imm32(scale) > 3))
    return 0;
  if (tcc_ir_op_src2_tag(s->ir, q) != IROP_TAG_IMM32 || tcc_ir_op_src2_is_lval(s->ir, q))
    return 0;
  *off += (int)((uint32_t)tcc_ir_op_src2_imm32(s->ir, q) << (irop_is_none(scale) ? 0 : irop_get_imm32(scale)));
  return 1;
}

/* The frame offset lvalue OP names: the slot itself, or a resolved pointer's target. */
static int sc_lval_off(ScState *s, IROperand op, int *off)
{
  int32_t slot;
  if (sc_is_frame_slot(op))
  {
    *off = irop_get_stack_offset(op);
    return 1;
  }
  return irop_get_tag(op) == IROP_TAG_VREG && op.is_lval && !irop_is_local(op) && !irop_is_llocal(op) &&
         ssa_opt_resolve_frame_addr(s->ctx, irop_get_vreg(op), off, &slot);
}

static void sc_add_write(ScState *s, int i, int off, int size, int btype, const IROperand *val)
{
  if (s->nw == SC_MAX_WRITES)
  {
    s->overflow = 1;
    return;
  }
  if (s->nw == s->wcap)
  {
    s->wcap = s->wcap ? 2 * s->wcap : 32;
    s->w = tcc_realloc(s->w, sizeof *s->w * s->wcap);
  }
  ScWrite *w = &s->w[s->nw++];
  w->lo = off;
  w->hi = off + size;
  w->instr = i;
  w->known = val != NULL;
  w->btype = btype;
  if (val)
    w->val = *val;
}

/* Instruction I writes somewhere into the object at BASE, and into any object
 * out of sight when the pointer it goes through came back from memory. */
static void sc_unknown_write(ScState *s, int i, int base)
{
  int lo, hi;
  s->barrier[i] = i;
  if (base == SC_NONE)
    return;
  if (base == SC_MANY || !tcc_ir_frame_object_at(s->ir, base, &lo, &hi))
    lo = INT_MIN / 2, hi = INT_MAX / 2; /* all of the frame */
  else
    lo = sc_object_below(s, lo);
  sc_add_write(s, i, lo, hi - lo, 0, NULL);
}

/* A constant, or an address fixed for the life of the frame. */
static int sc_is_const_value(IROperand v)
{
  if (v.is_lval || v.is_complex || irop_is_ldouble(v))
    return 0;
  return irop_is_immediate(v) || (sc_is_frame_addr(v) && !v.is_param) || (irop_is_sym(v) && irop_get_vreg(v) < 0);
}

/* A register that holds one value from its definition on.  That definition
 * dominates the write, so by the argument above no path from a later run of it
 * reaches the read without the write. */
static int sc_is_reg_value(ScState *s, IROperand v)
{
  int32_t vr = irop_get_vreg(v);
  int bt = irop_get_btype(v);
  const int narrow = bt == IROP_BTYPE_INT8 || bt == IROP_BTYPE_INT16;
  if (vr < 0 || irop_get_tag(v) != IROP_TAG_VREG || v.is_lval || v.is_complex || irop_is_ldouble(v) ||
      (bt != IROP_BTYPE_INT32 && bt != IROP_BTYPE_INT64 && !sc_is_float(bt) && !narrow))
    return 0;
  if (narrow && TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
    return ssa_opt_def_total(ssa_opt_vinfo(s->ctx, vr)) == 1;
  /* The use lists know no parameters. */
  return TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_PARAM && TCCIR_DECODE_VREG_POSITION(vr) < s->ir->next_parameter &&
         !s->param_set[TCCIR_DECODE_VREG_POSITION(vr)] && sc_var_is_private(s, vr);
}

/* V, or the constant V is a copy of: one wider than a word stays in a register. */
static IROperand sc_stored_value(ScState *s, IROperand v)
{
  int32_t vr = irop_get_vreg(v);
  if (!sc_is_reg_value(s, v) || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return v;
  const IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
  if (vi->def_instr < 0 || s->ir->compact_instructions[vi->def_instr].op != TCCIR_OP_ASSIGN)
    return v;
  IROperand c = tcc_ir_op_get_src1(s->ir, &s->ir->compact_instructions[vi->def_instr]);
  return irop_is_immediate(c) && irop_get_vreg(c) < 0 && irop_get_btype(c) == irop_get_btype(v) ? c : v;
}

/* Lists what instruction I writes to the frame, or poisons the object. */
static void sc_note_write(ScState *s, int i, IRQuadCompact *q)
{
  TCCIRState *ir = s->ir;
  if (!irop_config[q->op].has_dest)
    return;
  IROperand d = tcc_ir_op_get_dest(ir, q), acc = d;
  int indexed = q->op == TCCIR_OP_STORE_INDEXED, off, size, resolved;
  int vreg_base = irop_get_tag(d) == IROP_TAG_VREG;
  if (q->op == TCCIR_OP_STORE_POSTINC || q->op == TCCIR_OP_BLOCK_COPY)
  {
    if (q->op == TCCIR_OP_BLOCK_COPY && irop_get_tag(d) == IROP_TAG_STACKOFF && irop_get_vreg(d) < 0 && !d.is_param &&
        !irop_is_llocal(d) && tcc_ir_op_src2_is_imm(ir, q))
    {
      sc_add_write(s, i, irop_get_stack_offset(d), (int)tcc_ir_op_src2_imm(ir, q), 0, NULL);
      return;
    }
    d.is_lval = 0;
    sc_unknown_write(s, i, sc_value_base(s, d));
    return;
  }
  if (indexed)
  {
    if (!sc_is_frame_addr(d) && !(vreg_base && sc_value_base(s, d) != SC_NONE))
    {
      s->barrier[i] = i;
      return;
    }
    acc = tcc_ir_op_get_src1(ir, q);
    resolved = sc_indexed_off(s, q, d, &off);
  }
  else
  {
    if (irop_is_llocal(d))
      s->barrier[i] = i;
    if (!d.is_lval || irop_is_llocal(d))
      return;
    if (vreg_base)
    {
      IROperand p = d;
      p.is_lval = 0;
      if (sc_value_base(s, p) == SC_NONE)
      {
        s->barrier[i] = i;
        return;
      }
    }
    else if (irop_get_tag(d) != IROP_TAG_STACKOFF || irop_get_vreg(d) >= 0 || d.is_param)
      return;
    resolved = sc_lval_off(s, d, &off);
  }
  size = sc_width(acc);
  if (!resolved || !size)
  {
    d.is_lval = 0;
    sc_unknown_write(s, i, sc_value_base(s, d));
    return;
  }
  IROperand v = (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_ASSIGN || indexed)
                    ? sc_stored_value(s, tcc_ir_op_get_src1(ir, q))
                    : IROP_NONE;
  int known = !irop_is_none(v) && !tcc_ir_access_is_volatile(ir, d) &&
              sc_is_float(irop_get_btype(v)) == sc_is_float(irop_get_btype(acc)) &&
              (sc_is_const_value(v) || (sc_is_reg_value(s, v) && (irop_get_btype(v) == irop_get_btype(acc) ||
                                                                  (irop_get_btype(v) == IROP_BTYPE_INT32 && size < 4))));
  sc_add_write(s, i, off, size, irop_get_btype(acc), known ? &v : NULL);
}

/* Poisons every object whose address instruction I lets out of sight. */
static void sc_note_escapes(ScState *s, IRQuadCompact *q)
{
  TCCIRState *ir = s->ir;
  int op = q->op, ro = 0;
  IROperand o[4];
  int n = 0;
  if (op == TCCIR_OP_CMP || op == TCCIR_OP_TEST_ZERO)
    return;
  if (sc_derives(op))
  {
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_dest_defines_vreg(d) && sc_var_is_private(s, irop_get_vreg(d)))
      return;
  }
  if (op == TCCIR_OP_FUNCPARAMVAL && ir->yf_calls)
  {
    uint32_t enc = (uint32_t)tcc_ir_op_src2_imm(ir, q);
    if (tcc_ir_yf_param(ir, TCCIR_DECODE_CALL_ID(enc), TCCIR_DECODE_PARAM_IDX(enc), &ro))
      return; /* not kept; what the call writes through it is listed there */
  }
  /* The base of an access is not handed on by it. */
  if (irop_config[op].has_src1 && op != TCCIR_OP_LOAD_INDEXED && op != TCCIR_OP_BLOCK_COPY && op != TCCIR_OP_PREFETCH)
    o[n++] = tcc_ir_op_get_src1(ir, q);
  if (irop_config[op].has_src2)
    o[n++] = tcc_ir_op_get_src2(ir, q);
  if (tcc_ir_op_is_mac(op))
    o[n++] = tcc_ir_op_get_accum(ir, q);
  for (int k = 0; k < n; k++)
    sc_poison(s, sc_value_base(s, o[k]));
}

/* -fyasc-facts: the call I may write what it is handed by address. */
static void sc_note_call_writes(ScState *s, int i)
{
  TCCIRState *ir = s->ir;
  const uint32_t id = TCCIR_DECODE_CALL_ID((uint32_t)tcc_ir_op_src2_imm(ir, &ir->compact_instructions[i]));
  for (int j = 0; j < i; j++)
  {
    IRQuadCompact *p = &ir->compact_instructions[j];
    int ro = 0;
    if (p->op != TCCIR_OP_FUNCPARAMVAL)
      continue;
    const uint32_t enc = (uint32_t)tcc_ir_op_src2_imm(ir, p);
    if (TCCIR_DECODE_CALL_ID(enc) != id || !tcc_ir_yf_param(ir, id, TCCIR_DECODE_PARAM_IDX(enc), &ro) || ro)
      continue;
    const int base = sc_value_base(s, tcc_ir_op_get_src1(ir, p));
    if (base == SC_NONE)
      continue;
    sc_unknown_write(s, i, base);
    s->yf_writes++;
  }
}

static int sc_is_bad(ScState *s, int off)
{
  int b = sc_object(s, off);
  if (b == SC_MANY)
    return s->nbad > 0; /* no object to ask about */
  for (int k = 0; k < s->nbad; k++)
    if (s->bad[k] == b)
      return 1;
  return 0;
}

/* Instruction A runs before B on every path to B. */
static int sc_dominates(IRCFG *cfg, int a, int b)
{
  int ba = cfg->instr_to_block[a], bb = cfg->instr_to_block[b];
  if (ba < 0 || bb < 0)
    return 0;
  return ba == bb ? a < b : tcc_ir_cfg_dominates(cfg, ba, bb);
}

/* The one write every path to I passes last, for the bytes [lo, hi). */
static const ScWrite *sc_last_write(ScState *s, int i, int lo, int hi)
{
  IRCFG *cfg = s->ctx->cfg;
  const ScWrite *last = NULL;
  /* The nearest one above in the block is last whatever is written elsewhere. */
  for (int k = 0; k < s->nw && s->w[k].instr < i; k++)
    if (s->w[k].lo < hi && lo < s->w[k].hi && cfg->instr_to_block[s->w[k].instr] == cfg->instr_to_block[i])
      last = &s->w[k];
  if (last)
    return last;
  for (int k = 0; k < s->nw; k++)
  {
    const ScWrite *w = &s->w[k];
    if (w->lo >= hi || lo >= w->hi || (w->instr > i && !s->crossed[i]))
      continue;
    if (!last)
      last = w;
    else if (sc_dominates(cfg, last->instr, w->instr))
      last = w;
    else if (!sc_dominates(cfg, w->instr, last->instr))
      return NULL;
  }
  return last && sc_dominates(cfg, last->instr, i) ? last : NULL;
}

/* Straight code leads from A to B, but for exits on the way: the copies of an
 * unrolled loop, before their tests fold. */
static int sc_same_run(const IRCFG *cfg, int a, int b)
{
  for (int k = 0; b != a; k++)
  {
    if (k == SC_MAX_RUN || cfg->blocks[b].num_preds != 1)
      return 0;
    b = cfg->blocks[b].preds[0];
  }
  return 1;
}

/* Reading register REG at I instead of the slot W wrote is worth the longer
 * life of REG: only within the run of blocks, and only up to the next call for a
 * parameter, which then needs another register than it came in, and for a
 * 64-bit value, whose moves to and from a saved pair cost more than the load. */
static int sc_reg_pays(ScState *s, const ScWrite *w, int i, int32_t reg)
{
  IRCFG *cfg = s->ctx->cfg;
  if (!sc_same_run(cfg, cfg->instr_to_block[w->instr], cfg->instr_to_block[i]))
    return 0;
  return (TCCIR_DECODE_VREG_TYPE(reg) != TCCIR_VREG_TYPE_PARAM && !irop_is_64bit(w->val)) || s->call[i] < w->instr;
}

/* V's register pair holds the bits a 64-bit access of type BT reads: a long
 * long and a double are in the same registers only under a soft-float ABI. */
static int sc_same_pair(ScState *s, IROperand v, int bt)
{
  int vt = irop_get_btype(v);
  if (TCC_FP_ARGS_IN_FP_REGS(tcc_state) || (!(vt == IROP_BTYPE_FLOAT64 && bt == IROP_BTYPE_INT64) &&
                                            !(vt == IROP_BTYPE_INT64 && bt == IROP_BTYPE_FLOAT64)))
    return 0;
  IRLiveInterval *li = tcc_ir_try_get_live_interval(s->ir, irop_get_vreg(v));
  return li && !li->is_complex && (vt == IROP_BTYPE_INT64 ? li->is_llong : li->is_double && !li->use_vfp);
}

#ifndef TCC_TARGET_X86_64
/* The constant C stored as a FROM, read as the TO of the same size. */
static int sc_pun_const(ScState *s, const IROperand *c, int from, int to, IROperand *out)
{
  const int tag = irop_get_tag(*c);
  if (from == IROP_BTYPE_INT64 && to == IROP_BTYPE_FLOAT64 && (tag == IROP_TAG_I64 || tag == IROP_TAG_IMM32))
    *out = irop_make_f64(-1, tcc_ir_pool_add_f64(s->ir, (uint64_t)irop_get_imm64_ex(s->ir, *c)));
  else if (from == IROP_BTYPE_FLOAT64 && to == IROP_BTYPE_INT64 && tag == IROP_TAG_F64)
    *out = irop_make_i64(-1, tcc_ir_pool_add_i64(s->ir, irop_get_imm64_ex(s->ir, *c)), IROP_BTYPE_INT64);
  else if (from == IROP_BTYPE_INT32 && to == IROP_BTYPE_FLOAT32 && tag == IROP_TAG_IMM32)
    *out = irop_make_f32(-1, (uint32_t)c->u.imm32);
  else if (from == IROP_BTYPE_FLOAT32 && to == IROP_BTYPE_INT32 && tag == IROP_TAG_F32)
    *out = irop_make_imm32(-1, (int32_t)c->u.f32_bits, IROP_BTYPE_INT32);
  else
    return 0;
  return 1;
}
#endif

/* The value an access of type ACC at OFF reads out of W, as an operand. */
static int sc_read_value(ScState *s, const ScWrite *w, int off, IROperand acc, IROperand *out)
{
  int bt = irop_get_btype(acc), size = sc_width(acc);
  if (!w->known || off < w->lo || off + size > w->hi)
    return 0;
  if (irop_get_vreg(w->val) >= 0)
  {
    if (off != w->lo || size < 4 || w->btype != irop_get_btype(w->val) || (bt != w->btype && !sc_same_pair(s, w->val, bt)))
      return 0;
    *out = w->val;
    out->btype = bt;
    out->is_unsigned = acc.is_unsigned;
    return 1;
  }
  if (!irop_is_immediate(w->val))
  {
    if (off != w->lo || bt != w->btype || size != PTR_SIZE)
      return 0;
    *out = w->val;
    return 1;
  }
  if (sc_is_float(bt) || sc_is_float(w->btype) || bt == IROP_BTYPE_FUNC)
  {
#ifdef TCC_TARGET_X86_64
    return 0; /* the x87 side loads from a register or memory, never from an immediate */
#else
    if (off != w->lo || (bt != w->btype && !sc_pun_const(s, &w->val, w->btype, bt, out)))
      return 0;
    if (bt == w->btype)
      *out = w->val;
    return 1;
#endif
  }
  uint64_t bits = (uint64_t)irop_get_imm64_ex(s->ir, w->val) >> (8 * (off - w->lo));
  int sh = 64 - 8 * size;
  int64_t v = acc.is_unsigned ? (int64_t)(bits << sh >> sh) : (int64_t)(bits << sh) >> sh;
  if (size == 8)
    *out = irop_make_i64(-1, tcc_ir_pool_add_i64(s->ir, v), IROP_BTYPE_INT64);
  else
    *out = irop_make_imm32(-1, (int32_t)v, IROP_BTYPE_INT32);
  out->is_unsigned = acc.is_unsigned;
  return 1;
}

/* A byte or halfword read out of a register W wrote, from bit LSB on.  Also
 * when it is the very width stored: the register may hold more than that, or
 * extend it the other way. */
static int sc_reads_field(const ScWrite *w, int off, int size, int *lsb)
{
  const int vt = irop_get_btype(w->val);
  *lsb = 8 * (off - w->lo);
  return w->known && irop_get_vreg(w->val) >= 0 && size < 4 &&
         (vt == IROP_BTYPE_INT32 || vt == IROP_BTYPE_INT16 || vt == IROP_BTYPE_INT8) &&
         off >= w->lo && off + size <= w->hi && *lsb + 8 * size <= 32;
}

/* The load I becomes the extract of BITS bits from LSB on out of VAL. */
static void sc_set_extract(TCCIRState *ir, int i, IROperand val, int lsb, int bits, int is_unsigned)
{
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand d = tcc_ir_op_get_dest(ir, q);
  int32_t arg;
  if (lsb && lsb + bits == 32)
  {
    q->op = is_unsigned ? TCCIR_OP_SHR : TCCIR_OP_SAR;
    arg = lsb;
  }
  else if (is_unsigned && !lsb)
  {
    q->op = TCCIR_OP_AND;
    arg = (int32_t)((1u << bits) - 1u);
  }
  else
  {
    q->op = is_unsigned ? TCCIR_OP_UBFX : TCCIR_OP_SBFX;
    arg = lsb | bits << 5;
  }
  d.btype = IROP_BTYPE_INT32;
  tcc_ir_pool_ensure(ir, 3);
  int base = ir->iroperand_pool_count;
  tcc_ir_pool_add(ir, d);
  tcc_ir_pool_add(ir, val);
  tcc_ir_pool_add(ir, irop_make_imm32(-1, arg, IROP_BTYPE_INT32));
  q->operand_base = base;
}

/* Floating-point arithmetic folds on constants, and takes one as it is. */
static int sc_is_fp_arith(int op)
{
  return op == TCCIR_OP_FADD || op == TCCIR_OP_FSUB || op == TCCIR_OP_FMUL || op == TCCIR_OP_FDIV || op == TCCIR_OP_FCMP;
}

/* Operand SIDE of I, or the whole load I, reads a constant slot. */
static int sc_fold_read(ScState *s, int i, int side)
{
  TCCIRState *ir = s->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand src = tcc_ir_op_get_src1_or_2(ir, q, side), acc = src, val;
  int off, indexed = q->op == TCCIR_OP_LOAD_INDEXED;
  int load = indexed || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ASSIGN;
  if (indexed)
  {
    acc = tcc_ir_op_get_dest(ir, q);
    if (side || !sc_indexed_off(s, q, src, &off))
      return 0;
  }
  else if (!src.is_lval || !sc_lval_off(s, src, &off))
    return 0;
  int size = sc_width(acc);
  if (!size || tcc_ir_access_is_volatile(ir, src))
    return 0;
  if (load)
  {
    IROperand d = tcc_ir_op_get_dest(ir, q);
    int dsize = sc_width(d);
    if (!irop_dest_defines_vreg(d) || (dsize != size && (dsize > 4 || size > 4)) ||
        sc_is_float(irop_get_btype(d)) != sc_is_float(irop_get_btype(acc)))
      return 0;
  }
  const ScWrite *w = sc_last_write(s, i, off, off + size);
  if (!w)
    return 0;
  if ((s->all_bad || sc_is_bad(s, off)) &&
      (s->ctx->cfg->instr_to_block[w->instr] != s->ctx->cfg->instr_to_block[i] || s->barrier[i] > w->instr))
    return 0;
  int lsb = -1;
  if (!sc_read_value(s, w, off, acc, &val))
  {
    /* a TEMP: a variable's home may be narrower than a word */
    if (!load || !sc_reads_field(w, off, size, &lsb) ||
        TCCIR_DECODE_VREG_TYPE(tcc_ir_op_dest_vreg(ir, q)) != TCCIR_VREG_TYPE_TEMP)
      return 0;
    val = w->val;
    val.btype = IROP_BTYPE_INT32; /* a TEMP's register is a whole word */
  }
  int32_t reg = irop_get_vreg(val);
  if (reg >= 0 && !sc_reg_pays(s, w, i, reg))
    return 0;
  /* An argument and soft-float arithmetic take a constant of any type. */
  if (!load && reg < 0 && q->op != TCCIR_OP_FUNCPARAMVAL && !sc_is_fp_arith(q->op) &&
      (size > 4 || sc_is_float(irop_get_btype(src)) || irop_get_btype(src) == IROP_BTYPE_FUNC))
    return 0;
  /* An address is worth a register of its own; a shifted operand has no immediate form. */
  if (!load && reg < 0 && (!irop_is_immediate(val) || (side && tcc_ir_barrel_shift_at(ir, q))))
    return 0;
  if (load && lsb < 0 && reg >= 0 && irop_get_btype(tcc_ir_op_get_dest(ir, q)) != irop_get_btype(val))
    return 0;

  int32_t ptr = irop_get_tag(src) == IROP_TAG_VREG ? irop_get_vreg(src) : -1;
  if (lsb >= 0)
  {
    sc_set_extract(ir, i, val, lsb, 8 * size, acc.is_unsigned);
    q = &ir->compact_instructions[i];
  }
  else
  {
    if (load)
      q->op = TCCIR_OP_ASSIGN;
    if (side)
      tcc_ir_set_src2(ir, i, val);
    else
      tcc_ir_set_src1(ir, i, val);
    if (load)
      tcc_ir_set_src2_none(ir, i);
  }
  if (ptr >= 0 && !(irop_config[q->op].has_dest && tcc_ir_op_dest_vreg(ir, q) == ptr) &&
      !(irop_config[q->op].has_src1 && tcc_ir_op_src1_vreg(ir, q) == ptr) &&
      !(irop_config[q->op].has_src2 && tcc_ir_op_src2_vreg(ir, q) == ptr))
    ssa_opt_remove_use_instr(ssa_opt_vinfo(s->ctx, ptr), i);
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, reg);
  if (vi)
    ssa_opt_add_use_instr(vi, i);
  return 1;
}

static void sc_mark_crossed(ScState *s, int n)
{
  const IRCFG *cfg = s->ctx->cfg;
  memset(s->crossed, 0, sizeof(int) * (n + 1));
  for (int b = 0; b < cfg->num_blocks; b++)
    for (int k = 0; k < cfg->blocks[b].num_succs; k++)
    {
      const int to = cfg->blocks[cfg->blocks[b].succs[k]].start_idx, end = cfg->blocks[b].end_idx;
      if (to <= cfg->blocks[b].start_idx && end <= n)
        s->crossed[to]++, s->crossed[end]--;
    }
  for (int i = 1; i <= n; i++)
    s->crossed[i] += s->crossed[i - 1];
}

int ssa_opt_slot_const(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  int n = ir->next_instruction_index, stores = 0, frame = 0, changes = 0;
  if (!ctx->cfg || ctx->no_stack_fwd || tcc_ir_frame_shared_with_nested(ir))
    return 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (ir_op_has(q->op, IR_HZ_ASM | IR_HZ_NONLOCAL | IR_HZ_VLA | IR_HZ_CHAIN))
      return 0;
    if (stores && frame)
      continue;
    IROperand d = irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : IROP_NONE;
    IROperand v = irop_config[q->op].has_src1 ? tcc_ir_op_get_src1(ir, q) : IROP_NONE;
    frame |= sc_is_frame_addr(v) || sc_is_frame_addr(d) || sc_is_frame_slot(d);
    if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE_INDEXED)
      stores |= (d.is_lval || q->op == TCCIR_OP_STORE_INDEXED) &&
                (sc_is_const_value(v) || (irop_get_tag(v) == IROP_TAG_VREG && !v.is_lval));
  }
  if (!stores || !frame)
    return 0;

  ScState s = {.ctx = ctx, .ir = ir};
  s.param_set = tcc_mallocz(ir->next_parameter + 1);
  s.barrier = tcc_malloc(sizeof(int) * (3 * n + 1));
  s.call = s.barrier + n;
  s.crossed = s.call + n;
  sc_mark_crossed(&s, n);
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    int32_t vr = tcc_ir_op_dest_vreg(ir, q);
    if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_PARAM && TCCIR_DECODE_VREG_POSITION(vr) < ir->next_parameter)
      s.param_set[TCCIR_DECODE_VREG_POSITION(vr)] = 1;
  }
  if (sc_build_bases(&s))
  {
    for (int i = 0; i < n && !s.overflow; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      s.barrier[i] = s.call[i] = -1;
      if (q->op == TCCIR_OP_NOP)
        continue;
      sc_note_escapes(&s, q);
      sc_note_write(&s, i, q);
      if (ir_op_has(q->op, IR_HZ_CALL))
      {
        s.barrier[i] = s.call[i] = i;
        if (ir->yf_calls)
          sc_note_call_writes(&s, i);
      }
    }
    /* From "here" to "the last one above". */
    for (int i = 0, barrier = -1, call = -1; i < n && !s.overflow; i++)
    {
      int b = s.barrier[i], c = s.call[i];
      s.barrier[i] = barrier;
      s.call[i] = call;
      barrier = b >= 0 ? b : barrier;
      call = c >= 0 ? c : call;
    }
    for (int i = 0; i < n && !s.overflow; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP || q->op == TCCIR_OP_BLOCK_COPY || q->op == TCCIR_OP_LOAD_POSTINC ||
          q->op == TCCIR_OP_STORE_POSTINC)
        continue;
      if (irop_config[q->op].has_src1)
        changes += sc_fold_read(&s, i, 0);
      q = &ir->compact_instructions[i];
      if (irop_config[q->op].has_src2)
        changes += sc_fold_read(&s, i, 1);
    }
  }
  if (changes && s.yf_writes && getenv("TCC_YF_STATS"))
    fprintf(stderr, "yasc-facts: slot_const: %d call write%s, %d read%s forwarded in '%s'\n", s.yf_writes,
            s.yf_writes == 1 ? "" : "s", changes, changes == 1 ? "" : "s", funcname ? funcname : "?");
  for (int t = 1; t <= 3; t++)
    tcc_free(s.base[t]);
  tcc_free(s.param_set);
  tcc_free(s.barrier);
  tcc_free(s.bad);
  tcc_free(s.w);
  return changes;
}
