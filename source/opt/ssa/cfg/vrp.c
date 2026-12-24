/*
 *  TCC IR - SSA Value Range Propagation (ssa:vrp)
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

/* Dominator-tree walk carrying a per-SSA-value [min,max] range map, scoped per
 * subtree by the domwalk mark/reset watermark; folds CMP/TEST_ZERO+JUMPIF/SETIF/SELECT. */

#define USING_GLOBALS

#include "ir.h"
#include "ssa_opt.h"
#include "opt_utils.h"
#include "opt_ssa_domwalk.h"
#include "opt_range.h"
#include "opt/ssa/vrp.h"
#include "memory/small_sequence.h"
#include "memory/vector.h"
#include <limits.h>

#define VRP_TOK_ULT 0x92
#define VRP_TOK_UGE 0x93
#define VRP_TOK_EQ  0x94
#define VRP_TOK_NE  0x95
#define VRP_TOK_ULE 0x96
#define VRP_TOK_UGT 0x97
#define VRP_TOK_LT  0x9c
#define VRP_TOK_GE  0x9d
#define VRP_TOK_LE  0x9e
#define VRP_TOK_GT  0x9f

/* Endpoints are int32: every seeding path clamps to the int32 domain before storing, and sv_set
 * drops anything that would not fit.  Only the intermediate math below runs in int64. */
/* nz: the value is known non-zero where no single signed interval says so (`x >u 0`).
 * sign64: a 64-bit value has no range here, only a known sign (1 >= 0, -1 < 0, 0 unknown). */
typedef struct { int32_t lo, hi; uint8_t valid, nz; int8_t sign64; } SVRange;
typedef struct { int slot; SVRange prev; } SVUndo;
/* A 64-bit value's unsigned interval (see the 64-bit ranges section). */
typedef struct { uint64_t lo, hi; uint8_t valid; } SVU64;
typedef struct { int slot; SVU64 prev; } SVUndo64;
/* A phi operand's range on its edge: the value at the end of the pred, under the facts in
 * scope there and the edge's own condition (sv_record_phi_edges). */
typedef struct { int32_t lo, hi; uint64_t ulo, uhi; uint8_t v32, v64; } SVPhiEdge;

/* Inline-first per-function scratch (heap only past the inline cap).  Caps measured over
 * gcc.c-torture/execute (28,407 calls): 64 slots keeps 97.9% of range maps off the heap
 * (the 26/28-slot mode is 73% of calls), and 32 flags covers 100% of params, 99.8% of vars. */
TCC_SMALL_SEQUENCE_DEFINE(SVRangeSeq, SVRange, 64)
TCC_SMALL_SEQUENCE_DEFINE(SVFlagSeq, uint8_t, 32)
TCC_VECTOR_DEFINE(SVUndoVec, SVUndo)
TCC_VECTOR_DEFINE(SVUndo64Vec, SVUndo64)

/* sv_prove_below / sv_nonzero / sv_dec_iv: how deep one proof goes (dirname's
   end <= len: three loops after each other, an inlined function's return
   slot, ~12 levels), and how many steps it may take in all -- a phi joining
   phis would otherwise make a failing search exponential in the depth */
#define SV_CHAIN_DEPTH 16
#define SV_CHAIN_STEPS 512

typedef struct
{
  IRSSAOptCtx *ctx;
  SVRange *ranges;      /* [cap]; TEMP [0,temp_cap), stable PARAM [temp_cap,+param_cap), stable VAR [+var_cap) */
  int cap;
  int temp_cap;         /* TEMP-region size = vinfo_cap; PARAM then VAR slots follow it */
  uint8_t *param_stable; /* [param_cap]: PARAM p never written + address never taken */
  int param_cap;
  uint8_t *var_stable;  /* [var_cap]: VAR v written exactly once + address never taken + not volatile */
  int var_cap;
  SVUndoVec *log;       /* dominator-scope undo trail: (slot, prior range); owned by ssa_opt_vrp */
  int *var_writes;      /* [var_cap * SV_VAR_WRITES]: a VAR's writes, all of them (-1 after the last), or
                           var_writes[v * SV_VAR_WRITES] == -2: not known (addressed, volatile, too many, partial) */
  uint8_t *var_addr;    /* [var_cap]: the VAR's address is taken */
  int chain_steps;      /* what is left of one proof's steps (sv_chain_step) */
  int any_trip;         /* > 0: a back edge is being proved, for every trip: no fact in scope (sv_nonzero) */
  int stored;           /* > 0: the value being proved is one a VAR's write stored (sv_write_is_current) */
  int anchor[SV_CHAIN_DEPTH + 1]; /* [depth]: where sv_prove_below's value at that depth is defined: a block's */
  int anchor_at[SV_CHAIN_DEPTH + 1]; /* number, and the instruction (-1: a phi) */
  SVU64 *base64;        /* [cap] or NULL: def-intrinsic 64-bit ranges, sound everywhere */
  SVU64 *cur64;         /* [cap] or NULL: scoped 64-bit refinements (undo via log64) */
  SVUndo64Vec *log64;   /* their undo trail; a main-log entry with slot SV_LOG64 marks one */
  int *phi_off;         /* [cap] or NULL: a phi dest slot's first record in phi_edge, -1 none */
  SVPhiEdge *phi_edge;  /* one record per phi operand */
  int block;            /* the block sv_visit is rewriting */
  int wrapv;            /* -fwrapv: signed arithmetic may wrap, so no fact may assume it does not */
  int sym_budget;       /* symbolic-bound proof steps left for this run (compile-time cap) */
  int cur_cmp;          /* the compare sv_cmp_verdict is deciding */
  struct SVTerm *term;  /* [num_blocks] each block's closing compare, decoded on first use */
} SVState;

#define SV_LOG64 (-2)

/* the writes of a VAR the value folds may look through (inlined functions'
   return slots, which SSA leaves in memory: ssa.c's store-only rule) */
#define SV_VAR_WRITES 4

/* A block's closing `CMP a,b ; JUMPIF tok`: state 0 not decoded yet, 1 none usable, 2 decoded.  The
 * relation queries ask for the same edges over and over; a fold in a block resets its entry. */
typedef struct SVTerm
{
  int8_t state;
  int cmp_idx, tok, target, ft;
} SVTerm;

/* ------------------------------------------------------------------ pure range math */

/* Read a constant into the sign-extended int32 domain; reject 64-bit-typed operands, and
 * registers, whose "immediate" reads as 0. */
static int sv_read_const32(const TCCIRState *ir, IROperand op, int64_t *out)
{
  if (op.btype == IROP_BTYPE_INT64 || !irop_is_plain_imm(op))
    return 0;
  *out = (int64_t)(int32_t)irop_get_imm64_ex(ir, op);
  return 1;
}

/* Fold a compare over [lo,hi]: 1 always, 0 never, -1 unknown.  Unsigned only when both endpoints share sign. */
static int sv_fold_cmp(int64_t lo, int64_t hi, int64_t c, int tok)
{
  if ((tok == VRP_TOK_ULT || tok == VRP_TOK_UGE || tok == VRP_TOK_ULE || tok == VRP_TOK_UGT) &&
      (lo < 0) != (hi < 0))
    return -1;
  int a = evaluate_compare_condition(lo, c, tok);
  int b = evaluate_compare_condition(hi, c, tok);
  if (a < 0 || b < 0 || a != b)
    return -1;
  return a;
}

/* Whether [lo,hi] proves `x <tok> c`: 1 always, 0 never, -1 unknown. */
static int sv_range_verdict(int64_t lo, int64_t hi, int64_t c, int tok)
{
  if (tok == VRP_TOK_EQ || tok == VRP_TOK_NE)
  {
    if (c < lo || c > hi)
      return (tok == VRP_TOK_NE) ? 1 : 0;
    if (lo == hi)
      return (tok == VRP_TOK_EQ) ? 1 : 0;
    return -1;
  }
  return sv_fold_cmp(lo, hi, c, tok);
}

/* Interval in signed int32 where `x <tok> c` holds; 0 if not a single signed interval. */
static int sv_interval_for(int tok, int64_t c, int64_t *lo, int64_t *hi)
{
  switch (tok)
  {
  case VRP_TOK_LT: if (c <= (int64_t)INT32_MIN) return 0; *lo = INT32_MIN; *hi = c - 1; return 1;
  case VRP_TOK_LE: *lo = INT32_MIN; *hi = c; return 1;
  case VRP_TOK_GT: if (c >= (int64_t)INT32_MAX) return 0; *lo = c + 1; *hi = INT32_MAX; return 1;
  case VRP_TOK_GE: *lo = c; *hi = INT32_MAX; return 1;
  case VRP_TOK_EQ: *lo = *hi = c; return 1;
  /* c in (0,2^31): the unsigned interval below c stays under 2^31, so it is also the signed one. */
  case VRP_TOK_ULT: if (c <= 0) return 0; *lo = 0; *hi = c - 1; return 1;
  case VRP_TOK_ULE: if (c < 0) return 0; *lo = 0; *hi = c; return 1;
  default: return 0;
  }
}

/* Whether `a <tok> b` is decided for every a in [alo,ahi], b in [blo,bhi]: 1/0/-1 unknown. */
static int sv_range_verdict2(int64_t alo, int64_t ahi, int64_t blo, int64_t bhi, int tok)
{
  switch (tok)   /* unsigned order matches signed order only when both ranges are non-negative */
  {
  case VRP_TOK_ULT: case VRP_TOK_ULE: case VRP_TOK_UGT: case VRP_TOK_UGE:
    if (alo < 0 || blo < 0)
      return -1;
    tok = (tok == VRP_TOK_ULT) ? VRP_TOK_LT : (tok == VRP_TOK_ULE) ? VRP_TOK_LE
        : (tok == VRP_TOK_UGT) ? VRP_TOK_GT : VRP_TOK_GE;
    break;
  }
  switch (tok)
  {
  case VRP_TOK_LT: return (ahi < blo) ? 1 : (alo >= bhi) ? 0 : -1;
  case VRP_TOK_LE: return (ahi <= blo) ? 1 : (alo > bhi) ? 0 : -1;
  case VRP_TOK_GT: return (alo > bhi) ? 1 : (ahi <= blo) ? 0 : -1;
  case VRP_TOK_GE: return (alo >= bhi) ? 1 : (ahi < blo) ? 0 : -1;
  case VRP_TOK_EQ: return (ahi < blo || alo > bhi) ? 0 : (alo == ahi && blo == bhi) ? 1 : -1;
  case VRP_TOK_NE: return (ahi < blo || alo > bhi) ? 1 : (alo == ahi && blo == bhi) ? 0 : -1;
  }
  return -1;
}

/* --------------------------------------------------------------- scoped range map */

static int sv_slot(SVState *s, int32_t vr)
{
  if (vr < 0)
    return -1;
  int ty = TCCIR_DECODE_VREG_TYPE(vr);
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  if (ty == TCCIR_VREG_TYPE_TEMP)
  {
    if (pos >= s->temp_cap)
      return -1;
    /* A multi-def TEMP (regalloc fallback path) would fold a range refined on a different value. */
    IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
    if (vi && vi->def_count > 1)
      return -1;
    return pos;
  }
  /* An unwritten, never-addressed PARAM is a constant input: its range is function-wide stable. */
  if (ty == TCCIR_VREG_TYPE_PARAM)
  {
    if (pos >= s->param_cap || !s->param_stable[pos])
      return -1;
    return s->temp_cap + pos;
  }
  /* A stable VAR holds one value its store dominates, so its range is sound in dominator scope. */
  if (ty == TCCIR_VREG_TYPE_VAR)
  {
    if (pos >= s->var_cap || !s->var_stable[pos])
      return -1;
    return s->temp_cap + s->param_cap + pos;
  }
  return -1;
}

/* Tracking slot for an operand READ.  An is_lval operand is trackable only as a direct
 * VAR-slot read (is_local && !is_llocal); any deref reads a pointee, not the slot. */
static int sv_operand_slot(SVState *s, IROperand op)
{
  if (irop_is_sym(op))
    return -1;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0)
    return -1;
  if (op.is_lval &&
      (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR || !irop_is_local(op) || irop_is_llocal(op)))
    return -1;
  return sv_slot(s, vr);
}

/* [lo,hi] for an operand: singleton for a plain int32 immediate, else its slot's range. */
static int sv_operand_range(SVState *s, IROperand op, int64_t *lo, int64_t *hi)
{
  if (op.btype != IROP_BTYPE_INT32 && op.btype != IROP_BTYPE_INT8 && op.btype != IROP_BTYPE_INT16)
    return 0;
  if (irop_is_immediate(op))
  {
    int64_t c;
    if (!irop_is_plain_imm(op) || !sv_read_const32(s->ctx->ir, op, &c))
      return 0;
    *lo = *hi = c;
    return 1;
  }
  int sl = sv_operand_slot(s, op);
  if (sl < 0 || !s->ranges[sl].valid)
    return 0;
  *lo = s->ranges[sl].lo;
  *hi = s->ranges[sl].hi;
  return 1;
}

/* A decoded `CMP x,#c`.  c_ok is 0 when the immediate leaves the int32 domain: the range folds
 * need it, but the tautology-vs-0 fold does not, so it is reported rather than rejected. */
typedef struct
{
  IROperand x;      /* the compared value (src1) */
  IROperand c_op;   /* the immediate (src2), for readers that need it raw */
  int32_t xvr;
  int slot;         /* x's tracking slot, or -1 */
  int64_t c;
  int c_ok;
  int swapped;      /* `CMP #c,x`: the reader's condition token applies to (c, x) */
} SVCmp;

/* Decode `CMP x,#c`, or `TEST_ZERO x` as x vs 0; 0 unless the rhs is an immediate. */
static int sv_read_cmp(SVState *s, int cmp_idx, SVCmp *out)
{
  TCCIRState *ir = s->ctx->ir;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  /* A fused barrel shift means the real rhs is (src2 SHIFT #n) — the visible
   * operand does not describe the compared value (fuzz seed signed:8890,
   * test 393). */
  if (tcc_ir_barrel_shift_at(ir, cq))
    return 0;
  out->swapped = 0;
  if (cq->op == TCCIR_OP_TEST_ZERO)
  {
    out->x = tcc_ir_op_get_src1(ir, cq);
    /* A 64-bit or float test is not a 32-bit compare against 0. */
    if (out->x.btype != IROP_BTYPE_INT32 && out->x.btype != IROP_BTYPE_INT8 &&
        out->x.btype != IROP_BTYPE_INT16)
      return 0;
    out->c_op = irop_make_imm32(-1, 0, IROP_BTYPE_INT32);
    out->xvr = irop_get_vreg(out->x);
    out->slot = sv_operand_slot(s, out->x);
    out->c = 0;
    out->c_ok = 1;
    return 1;
  }
  IROperand cs1 = tcc_ir_op_get_src1(ir, cq);
  IROperand cs2 = tcc_ir_op_get_src2(ir, cq);
  /* `CMP #c,x` (a rotated loop's `0 < n` guard): read as x against c; the
   * callers swap the condition token. */
  if (!irop_is_immediate(cs2) && irop_is_immediate(cs1) && !irop_is_sym(cs1))
  {
    IROperand t = cs1;
    cs1 = cs2;
    cs2 = t;
    out->swapped = 1;
  }
  if (!irop_is_immediate(cs2))
    return 0;
  out->x = cs1;
  out->c_op = cs2;
  out->xvr = irop_get_vreg(out->x);
  out->slot = sv_operand_slot(s, out->x);
  out->c = 0;
  out->c_ok = sv_read_const32(ir, cs2, &out->c);
  return 1;
}

static void sv_set(SVState *s, int slot, int64_t lo, int64_t hi);

/* The phi that defines vr, or NULL if vr is not a phi result. */
/* A loop phi carries a value across a BACK EDGE: that operand holds the
 * PREVIOUS iteration's value, so any range in scope at the current program
 * point (this iteration's guards) says nothing about it.  Evaluating such an
 * operand with sv_resolve_range let `if (t >= TOK_IDENT) { if (prev_tok ==
 * TOK_LAND) ... }` fold the prev_tok check away (prescan_captured_vars lost
 * its &&-label block: every parent-__label__ address-of in a nested function
 * failed with "label used but not defined").  An edge P->H is a back edge
 * iff the phi's block H dominates P. */
static int sv_phi_is_loop_phi(SVState *s, IRPhiNode *phi, int32_t dest_vr)
{
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, dest_vr);
  IRCFG *cfg = s->ctx->cfg;
  if (!vi || vi->def_phi_block < 0 || !cfg)
    return 1; /* unknown home block: assume the worst */
  for (int i = 0; i < phi->num_operands; i++)
  {
    int p = phi->operands[i].pred_block;
    if (p < 0 || p >= cfg->num_blocks ||
        tcc_ir_cfg_dominates(cfg, vi->def_phi_block, p))
      return 1;
  }
  return 0;
}

static IRPhiNode *sv_phi_for(SVState *s, int32_t vr)
{
  if (vr < 0)
    return NULL;
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
  if (!vi || vi->def_phi_block < 0 || !s->ctx->ssa || !s->ctx->ssa->block_phis)
    return NULL;
  for (IRPhiNode *p = s->ctx->ssa->block_phis[vi->def_phi_block]; p; p = p->next)
    if (p->dest_vreg == vr)
      return p;
  return NULL;
}

/* Classify a phi operand as an immediate or a stable source slot (direct, or one
 * ASSIGN/LOAD hop).  Returns 0 for anything else; callers must treat that as abort. */
static int sv_classify_operand(SVState *s, int32_t vr, int *is_const, int64_t *c, int *slot)
{
  *is_const = 0;
  *slot = -1;
  if (vr < 0)
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
  if (vi && vi->def_instr >= 0)
  {
    IRQuadCompact *dq = &s->ctx->ir->compact_instructions[vi->def_instr];
    if (dq->op != TCCIR_OP_ASSIGN && dq->op != TCCIR_OP_LOAD)
      return 0;
    if (tcc_ir_barrel_shift_at(s->ctx->ir, dq))
      return 0;
    IROperand src = tcc_ir_op_get_src1(s->ctx->ir, dq);
    int64_t cv;
    if (irop_is_immediate(src) && sv_read_const32(s->ctx->ir, src, &cv))
    {
      *is_const = 1;
      *c = cv;
      return 1;
    }
    int ssl = sv_operand_slot(s, src);
    if (ssl >= 0)
    {
      *slot = ssl;
      return 1;
    }
    return 0;
  }
  /* No defining instruction: a direct PARAM/VAR entry value. */
  int sl = sv_slot(s, vr);
  if (sl >= 0)
  {
    *slot = sl;
    return 1;
  }
  return 0;
}

/* Best-effort [lo,hi] for a vreg: its own scoped range, a constant def, or a stable source's range. */
static int sv_resolve_range(SVState *s, int32_t vr, int64_t *lo, int64_t *hi)
{
  int sl = sv_slot(s, vr);
  if (sl >= 0 && s->ranges[sl].valid)
  {
    *lo = s->ranges[sl].lo;
    *hi = s->ranges[sl].hi;
    return 1;
  }
  int is_const = 0, slot = -1;
  int64_t c;
  if (!sv_classify_operand(s, vr, &is_const, &c, &slot))
    return 0;
  if (is_const)
  {
    *lo = *hi = c;
    return 1;
  }
  if (slot >= 0 && s->ranges[slot].valid)
  {
    *lo = s->ranges[slot].lo;
    *hi = s->ranges[slot].hi;
    return 1;
  }
  return 0;
}

/* Whether no operand of `phi` can equal K — stronger than the interval hull, which may include K. */
static int sv_phi_excludes_const(SVState *s, IRPhiNode *phi, int64_t K)
{
  if (phi->num_operands == 0)
    return 0;
  for (int i = 0; i < phi->num_operands; i++)
  {
    int64_t lo, hi;
    if (!sv_resolve_range(s, phi->operands[i].vreg, &lo, &hi))
      return 0;
    if (K >= lo && K <= hi)
      return 0;
  }
  return 1;
}

/* On an edge pinning a phi to K, refine its one non-constant stable source S to [K,K].
 * Requires a unique such S and no operand constant == K, else S is not the taken edge. */
static void sv_backprop_phi_eq(SVState *s, IRPhiNode *phi, int64_t K)
{
  int uniq_slot = -1;
  for (int i = 0; i < phi->num_operands; i++)
  {
    int is_const = 0, slot = -1;
    int64_t c;
    if (!sv_classify_operand(s, phi->operands[i].vreg, &is_const, &c, &slot))
      return;
    if (is_const)
    {
      if (c == K)
        return;   /* this edge can also produce K: source not unique */
      continue;   /* constant != K: infeasible edge */
    }
    if (slot < 0 || (uniq_slot >= 0 && uniq_slot != slot))
      return;
    uniq_slot = slot;
  }
  if (uniq_slot < 0)
    return;
  if (s->ranges[uniq_slot].valid &&
      (K < s->ranges[uniq_slot].lo || K > s->ranges[uniq_slot].hi))
    return;   /* contradicts an in-scope range: leave it, DCE handles dead edge */
  sv_set(s, uniq_slot, K, K);
}

/* The sole writer, so it enforces SVRange's int32 domain: a fact that would not fit is dropped
 * rather than truncated (unreachable today — every caller already clamps). */
static void sv_set(SVState *s, int slot, int64_t lo, int64_t hi)
{
  if (lo < (int64_t)INT32_MIN || hi > (int64_t)INT32_MAX)
    return;
  SVUndo entry = { slot, s->ranges[slot] };
  SVUndoVec_push_back(s->log, entry);
  s->ranges[slot].valid = 1;
  s->ranges[slot].lo = (int32_t)lo;
  s->ranges[slot].hi = (int32_t)hi;
}

static void sv_set_sign64(SVState *s, int slot, int sign)
{
  SVUndo entry = { slot, s->ranges[slot] };
  SVUndoVec_push_back(s->log, entry);
  s->ranges[slot].sign64 = (int8_t)sign;
}

static void sv_set_nonzero(SVState *s, int slot)
{
  if (s->ranges[slot].nz)
    return;
  SVUndo entry = { slot, s->ranges[slot] };
  SVUndoVec_push_back(s->log, entry);
  s->ranges[slot].nz = 1;
}

/* Meet a new fact with any range already in scope; an empty meet marks a dead path — skip. */
static void sv_set_intersect(SVState *s, int slot, int64_t lo, int64_t hi)
{
  if (s->ranges[slot].valid)
  {
    if (s->ranges[slot].lo > lo) lo = s->ranges[slot].lo;
    if (s->ranges[slot].hi < hi) hi = s->ranges[slot].hi;
    if (lo > hi)
      return;
  }
  sv_set(s, slot, lo, hi);
}

static int sv_mark(void *state) { return (int)((SVState *)state)->log->size; }

static void sv_reset(void *state, int wm)
{
  SVState *s = state;
  SVUndo entry;
  while (s->log->size > (size_t)wm)
  {
    SVUndoVec_pop_back(s->log, &entry);
    if (entry.slot == SV_LOG64)
    {
      SVUndo64 e64 = { 0, { 0 } };
      SVUndo64Vec_pop_back(s->log64, &e64);
      s->cur64[e64.slot] = e64.prev;
      continue;
    }
    s->ranges[entry.slot] = entry.prev;
  }
}

static int sv_last_real(TCCIRState *ir, int start, int end)
{
  for (int j = end - 1; j >= start; j--)
    if (ir->compact_instructions[j].op != TCCIR_OP_NOP)
      return j;
  return -1;
}

static int sv_first_real(TCCIRState *ir, int start, int end)
{
  for (int j = start; j < end; j++)
    if (ir->compact_instructions[j].op != TCCIR_OP_NOP)
      return j;
  return -1;
}

/* Blocks a JUMPIF's two edges land in, or -1 each when there is none: the target may index past
 * instr_to_block (which is sized num_instrs), and the fall-through may run off the last block. */
static void sv_jumpif_edges(IRSSAOptCtx *ctx, int jmp_idx, int *target_block, int *ft_block)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  int n = cfg->num_instrs;
  int target = (int)tcc_ir_op_dest_u_imm32(ir, &ir->compact_instructions[jmp_idx]);
  int ft = ir_skip_nops_forward(ir, jmp_idx + 1, n);
  *target_block = (target >= 0 && target < n) ? cfg->instr_to_block[target] : -1;
  *ft_block = (ft < n) ? cfg->instr_to_block[ft] : -1;
}

static int sv_same_operand(IROperand x, IROperand y);

/* ------------------------------------------------------------------ 64-bit ranges */

/* A 64-bit value's unsigned interval.  Two tiers:
 *   base64[slot]  the range of the value itself: what its def computes from its operands'
 *                 ranges, a non-loop phi's hull, plus whatever the walk learns at the def
 *                 (a def's value is fixed, so a range proven where it executes holds at
 *                 every use).  Computed once before the walk, tightened during it.
 *   cur64[slot]   a refinement in dominator scope: an edge `x <u c` on the way here.
 * Lookups prefer cur64, which is always within base64.  An unknown value has no range
 * (valid == 0); only the intervals below are ever stored, so nothing here wraps. */

#define SV64_MAX UINT64_MAX

/* A slot the 64-bit tiers may describe: one definition in total (a phi-defined value
 * re-defined in place, ssa_opt_def_total's case, would merge two values). */
static int sv64_slot(SVState *s, int32_t vr)
{
  int sl = sv_slot(s, vr);
  if (sl < 0 || sl >= s->temp_cap)
    return sl;
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
  return (vi && ssa_opt_def_total(vi) > 1) ? -1 : sl;
}

/* The tighter of the two tiers (the base may tighten after a scoped range was set). */
static int sv64_get(SVState *s, int slot, uint64_t *lo, uint64_t *hi)
{
  if (slot < 0 || !s->base64)
    return 0;
  const SVU64 *c = &s->cur64[slot], *b = &s->base64[slot];
  if (!c->valid && !b->valid)
    return 0;
  *lo = !c->valid ? b->lo : !b->valid ? c->lo : c->lo > b->lo ? c->lo : b->lo;
  *hi = !c->valid ? b->hi : !b->valid ? c->hi : c->hi < b->hi ? c->hi : b->hi;
  return 1;
}

static int sv64_operand_slot(SVState *s, IROperand op)
{
  int sl = sv_operand_slot(s, op);
  return sl < 0 ? -1 : sv64_slot(s, irop_get_vreg(op));
}

/* The record for operand k of phi p, or NULL. */
static SVPhiEdge *sv_phi_edge(SVState *s, IRPhiNode *p, int k)
{
  if (!s->phi_off)
    return NULL;
  int ds = sv_slot(s, p->dest_vreg);
  if (ds < 0 || s->phi_off[ds] < 0)
    return NULL;
  return &s->phi_edge[s->phi_off[ds] + k];
}

/* int32 range of operand k of phi p: its edge record, else what the operand resolves to. */
static int sv_phi_operand_range(SVState *s, IRPhiNode *p, int k, int64_t *lo, int64_t *hi)
{
  SVPhiEdge *e = sv_phi_edge(s, p, k);
  if (e && e->v32)
  {
    *lo = e->lo;
    *hi = e->hi;
    return 1;
  }
  return sv_resolve_range(s, p->operands[k].vreg, lo, hi);
}

/* [lo,hi] of a 64-bit operand: a plain immediate, or its slot's range. */
static int sv64_operand(SVState *s, IROperand op, uint64_t *lo, uint64_t *hi)
{
  if (op.btype != IROP_BTYPE_INT64)
    return 0;
  if (irop_is_immediate(op))
  {
    if (irop_is_sym(op) || !irop_is_plain_imm(op))
      return 0;
    *lo = *hi = (uint64_t)irop_get_imm64_ex(s->ctx->ir, op);
    return 1;
  }
  return sv64_get(s, sv64_operand_slot(s, op), lo, hi);
}

/* A 32-bit operand known to lie in [lo,hi] with lo >= 0: its scoped int32 range, or what its
 * def's shape bounds it to (the base pass runs before any int32 range exists). */
static int sv64_src32(SVState *s, IROperand op, int64_t *lo, int64_t *hi, int depth)
{
  TCCIRState *ir = s->ctx->ir;
  if (op.btype != IROP_BTYPE_INT32 && op.btype != IROP_BTYPE_INT16 && op.btype != IROP_BTYPE_INT8)
    return 0;
  if (sv_operand_range(s, op, lo, hi) && *lo >= 0)
    return 1;
  int32_t vr = irop_get_vreg(op);
  if (depth > 3 || op.is_lval || irop_is_sym(op) || irop_is_immediate(op) || vr < 0 ||
      TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
  if (!vi || vi->def_instr < 0 || ssa_opt_def_total(vi) != 1)
    return 0;
  IRQuadCompact *dq = &ir->compact_instructions[vi->def_instr];
  if (tcc_ir_barrel_shift_at(ir, dq))
    return 0;
  IROperand d1 = tcc_ir_op_get_src1(ir, dq);
  IROperand d2 = irop_config[dq->op].has_src2 ? tcc_ir_op_get_src2(ir, dq) : d1;
  uint64_t ulo, uhi;
  int64_t k;
  switch (dq->op)
  {
  case TCCIR_OP_SETIF:
  case TCCIR_OP_BOOL_OR:
  case TCCIR_OP_BOOL_AND:
    *lo = 0;
    *hi = 1;
    return 1;
  case TCCIR_OP_ASSIGN:
    if (d1.btype == IROP_BTYPE_INT64)
    {
      /* the low word of a value below 2^31 is the value */
      if (!d1.is_lval && sv64_operand(s, d1, &ulo, &uhi) && uhi <= (uint64_t)INT32_MAX)
      {
        *lo = (int64_t)ulo;
        *hi = (int64_t)uhi;
        return 1;
      }
      return 0;
    }
    return !d1.is_lval && sv64_src32(s, d1, lo, hi, depth + 1);
  case TCCIR_OP_UBFX:
  {
    if (!irop_is_immediate(d2))
      return 0;
    uint32_t enc = (uint32_t)irop_get_imm64_ex(ir, d2);
    int width = (enc >> 5) & 0x1F;
    if (width == 0)
      width = 8;
    if (width >= 32)
      return 0;
    *lo = 0;
    *hi = ((int64_t)1 << width) - 1;
    return 1;
  }
  case TCCIR_OP_AND:
    if (d1.btype == IROP_BTYPE_INT32 && sv_read_const32(ir, d2, &k) && k >= 0)
    {
      *lo = 0;
      *hi = k;
      return 1;
    }
    return 0;
  case TCCIR_OP_SHR:
    if (d1.btype == IROP_BTYPE_INT32 && sv_read_const32(ir, d2, &k) && k >= 1 && k <= 31)
    {
      *lo = 0;
      *hi = (int64_t)(0xFFFFFFFFu >> k);
      return 1;
    }
    return 0;
  default:
    return 0;
  }
}

/* A 32-bit operand read as the unsigned word it is: [0, 2^32-1] when nothing better is known. */
static void sv64_word(SVState *s, IROperand op, uint64_t *lo, uint64_t *hi)
{
  int64_t a, b;
  if (sv64_src32(s, op, &a, &b, 0))
  {
    *lo = (uint64_t)a;
    *hi = (uint64_t)b;
  }
  else
  {
    *lo = 0;
    *hi = 0xFFFFFFFFu;
  }
}

/* The smallest all-ones value covering v (0 for 0). */
static uint64_t sv64_fill(uint64_t v)
{
  v |= v >> 1;
  v |= v >> 2;
  v |= v >> 4;
  v |= v >> 8;
  v |= v >> 16;
  v |= v >> 32;
  return v;
}

/* A shift count: an immediate or a ranged 32-bit value, within [0,63]. */
static int sv64_count(SVState *s, IROperand op, int *c1, int *c2)
{
  int64_t lo, hi;
  if (irop_is_immediate(op))
  {
    if (irop_is_sym(op) || !irop_is_plain_imm(op))
      return 0;
    lo = hi = irop_get_imm64_ex(s->ctx->ir, op);
  }
  else if (!sv64_src32(s, op, &lo, &hi, 0))
    return 0;
  if (lo < 0 || hi > 63)
    return 0;
  *c1 = (int)lo;
  *c2 = (int)hi;
  return 1;
}

/* Whether the edges into `block` from its dominators prove a >=u b (a `CMP a,b` with
 * `>=u`/`>u`/`==` on the way, or the swapped forms).  Walks the idom chain while each step
 * is entered from its idom alone. */
static int sv64_dominating_uge(SVState *s, int block, IROperand a, IROperand b)
{
  TCCIRState *ir = s->ctx->ir;
  IRCFG *cfg = s->ctx->cfg;
  for (int steps = 0; steps < 16 && block > 0; steps++)
  {
    IRBasicBlock *bb = &cfg->blocks[block];
    int pred = bb->idom;
    if (pred < 0 || pred == block)
      return 0;
    if (bb->num_preds == 1 && bb->preds[0] == pred)
    {
      IRBasicBlock *pb = &cfg->blocks[pred];
      int term = sv_last_real(ir, pb->start_idx, pb->end_idx);
      int cmp_idx = term >= 0 ? sv_last_real(ir, pb->start_idx, term) : -1;
      if (cmp_idx >= 0 && ir->compact_instructions[term].op == TCCIR_OP_JUMPIF &&
          ir->compact_instructions[cmp_idx].op == TCCIR_OP_CMP &&
          !tcc_ir_barrel_shift_at(ir, &ir->compact_instructions[cmp_idx]))
      {
        IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
        IROperand x = tcc_ir_op_get_src1(ir, cq), y = tcc_ir_op_get_src2(ir, cq);
        int tb, fb;
        sv_jumpif_edges(s->ctx, term, &tb, &fb);
        int tok = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[term]);
        if ((block == tb) != (block == fb))
        {
          int eff = block == tb ? tok : vrp_negate_cmp_tok(tok);
          if (sv_same_operand(x, a) && sv_same_operand(y, b) &&
              (eff == VRP_TOK_UGE || eff == VRP_TOK_UGT || eff == VRP_TOK_EQ))
            return 1;
          if (sv_same_operand(x, b) && sv_same_operand(y, a) &&
              (eff == VRP_TOK_ULE || eff == VRP_TOK_ULT || eff == VRP_TOK_EQ))
            return 1;
        }
      }
    }
    block = pred;
  }
  return 0;
}

/* The range a def at idx computes from its operands' current ranges. */
static int sv64_eval(SVState *s, int idx, uint64_t *rlo, uint64_t *rhi)
{
  TCCIRState *ir = s->ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[idx];
  if (tcc_ir_barrel_shift_at(ir, q))
    return 0;
  int op = q->op;
  IROperand src1 = tcc_ir_op_get_src1(ir, q);
  IROperand src2 = irop_config[op].has_src2 ? tcc_ir_op_get_src2(ir, q) : src1;
  uint64_t alo = 0, ahi = SV64_MAX, blo = 0, bhi = SV64_MAX;
  int ha = sv64_operand(s, src1, &alo, &ahi);
  int hb = irop_config[op].has_src2 && sv64_operand(s, src2, &blo, &bhi);
  int c1, c2;
  switch (op)
  {
  case TCCIR_OP_ASSIGN:
  case TCCIR_OP_LOAD:
  case TCCIR_OP_ZEXT:
    if (ha)
      break;
    if (src1.btype == IROP_BTYPE_INT64 || src1.is_lval)
      return 0;
    if (op == TCCIR_OP_LOAD)
      return 0;
    /* a word widened: ZEXT always zero-extends, an ASSIGN does for an unsigned word */
    {
      int64_t a, b;
      if (sv64_src32(s, src1, &a, &b, 0))
      {
        *rlo = (uint64_t)a;
        *rhi = (uint64_t)b;
        return 1;
      }
      if (op == TCCIR_OP_ZEXT || (src1.is_unsigned && src1.btype == IROP_BTYPE_INT32))
      {
        *rlo = 0;
        *rhi = src1.btype == IROP_BTYPE_INT8 ? 0xFF : src1.btype == IROP_BTYPE_INT16 ? 0xFFFF : 0xFFFFFFFFu;
        return 1;
      }
    }
    return 0;
  case TCCIR_OP_SETIF:
  case TCCIR_OP_BOOL_OR:
  case TCCIR_OP_BOOL_AND:
    *rlo = 0;
    *rhi = 1;
    return 1;
  case TCCIR_OP_AND:
    if (!ha && !hb)
      return 0;
    *rlo = 0;
    *rhi = ahi < bhi ? ahi : bhi;
    return 1;
  case TCCIR_OP_OR:
    if (!ha || !hb)
      return 0;
    *rlo = alo > blo ? alo : blo;
    *rhi = sv64_fill(ahi | bhi);
    if (ahi <= SV64_MAX - bhi && ahi + bhi < *rhi)
      *rhi = ahi + bhi;
    return 1;
  case TCCIR_OP_XOR:
    if (!ha || !hb)
      return 0;
    *rlo = 0;
    *rhi = sv64_fill(ahi | bhi);
    return 1;
  case TCCIR_OP_ADD:
    if (!ha || !hb || ahi > SV64_MAX - bhi)
      return 0;
    *rlo = alo + blo;
    *rhi = ahi + bhi;
    return 1;
  case TCCIR_OP_SUB:
    if (!ha || !hb)
      return 0;
    if (alo >= bhi)
    {
      *rlo = alo - bhi;
      *rhi = ahi - blo;
      return 1;
    }
    /* a guard on the way says a >=u b: no wrap, so a - b is in [0, ahi - blo] */
    if (ahi >= blo && sv64_dominating_uge(s, s->ctx->cfg->instr_to_block[idx], src1, src2))
    {
      *rlo = 0;
      *rhi = ahi - blo;
      return 1;
    }
    return 0;
  case TCCIR_OP_SHL:
    if (!ha || !sv64_count(s, src2, &c1, &c2) || ahi > (SV64_MAX >> c2))
      return 0;
    *rlo = alo << c1;
    *rhi = ahi << c2;
    return 1;
  case TCCIR_OP_SAR:
    if (ahi > (uint64_t)INT64_MAX)
      return 0;
    /* fallthrough: a non-negative value shifts the same either way */
  case TCCIR_OP_SHR:
    if (!sv64_count(s, src2, &c1, &c2))
      return 0;
    if (!ha)
    {
      if (op == TCCIR_OP_SAR || c1 == 0)
        return 0;
      ahi = SV64_MAX;
      alo = 0;
    }
    *rlo = alo >> c2;
    *rhi = ahi >> c1;
    return 1;
  case TCCIR_OP_MUL:
    if (!ha || !hb || (ahi && bhi > SV64_MAX / ahi))
      return 0;
    *rlo = alo * blo;
    *rhi = ahi * bhi;
    return 1;
  case TCCIR_OP_UMULL:
    sv64_word(s, src1, &alo, &ahi);
    sv64_word(s, src2, &blo, &bhi);
    *rlo = alo * blo;
    *rhi = ahi * bhi;
    return 1;
  case TCCIR_OP_UDIV:
    if (!hb || blo == 0)
      return 0;
    *rlo = ha ? alo / bhi : 0;
    *rhi = ahi / blo;
    return 1;
  case TCCIR_OP_UMOD:
    if (!hb || bhi == 0)
      return 0;
    *rlo = 0;
    *rhi = bhi - 1 < ahi ? bhi - 1 : ahi;
    return 1;
  case TCCIR_OP_PACK64:
  {
    sv64_word(s, src1, &alo, &ahi);
    sv64_word(s, src2, &blo, &bhi);
    *rlo = (blo << 32) | (blo == bhi ? alo : 0);
    *rhi = (bhi << 32) | (blo == bhi ? ahi : 0xFFFFFFFFu);
    return 1;
  }
  case TCCIR_OP_SELECT:
    if (!ha || !hb)
      return 0;
    *rlo = alo < blo ? alo : blo;
    *rhi = ahi > bhi ? ahi : bhi;
    return 1;
  default:
    return 0;
  }
  *rlo = alo;
  *rhi = ahi;
  return 1;
}

/* Meet [lo,hi] into r; 1 when r narrowed (an empty meet is a dead path: left alone). */
static int sv64_meet(SVU64 *r, uint64_t lo, uint64_t hi)
{
  if (r->valid)
  {
    if (r->lo > lo)
      lo = r->lo;
    if (r->hi < hi)
      hi = r->hi;
    if (lo > hi || (lo == r->lo && hi == r->hi))
      return 0;
  }
  r->valid = 1;
  r->lo = lo;
  r->hi = hi;
  return 1;
}

/* Scoped refinement of slot to within [lo,hi]. */
static void sv64_refine(SVState *s, int slot, uint64_t lo, uint64_t hi)
{
  uint64_t olo, ohi;
  if (sv64_get(s, slot, &olo, &ohi))
  {
    if (olo > lo)
      lo = olo;
    if (ohi < hi)
      hi = ohi;
    if (lo > hi || (lo == olo && hi == ohi))
      return;
  }
  SVUndo64 e64 = { slot, s->cur64[slot] };
  SVUndo64Vec_push_back(s->log64, e64);
  SVUndo marker = { SV_LOG64, { 0 } };
  SVUndoVec_push_back(s->log, marker);
  s->cur64[slot].valid = 1;
  s->cur64[slot].lo = lo;
  s->cur64[slot].hi = hi;
}

/* dest of a 64-bit value def, its slot, or -1. */
static int sv64_dest_slot(SVState *s, IRQuadCompact *q)
{
  TCCIRState *ir = s->ctx->ir;
  if (!irop_config[q->op].has_dest)
    return -1;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  if (d.btype != IROP_BTYPE_INT64 || d.is_lval || irop_is_sym(d))
    return -1;
  return sv64_slot(s, irop_get_vreg(d));
}

/* A non-loop 64-bit phi's hull over its operands, or 0. */
static int sv64_phi_hull(SVState *s, IRPhiNode *p, uint64_t *rlo, uint64_t *rhi)
{
  if (p->btype != IROP_BTYPE_INT64 || p->num_operands <= 0 || sv_phi_is_loop_phi(s, p, p->dest_vreg))
    return 0;
  uint64_t lo = SV64_MAX, hi = 0;
  for (int k = 0; k < p->num_operands; k++)
  {
    uint64_t olo, ohi;
    SVPhiEdge *e = sv_phi_edge(s, p, k);
    if (e && e->v64)
    {
      olo = e->ulo;
      ohi = e->uhi;
    }
    else if (!sv64_get(s, sv64_slot(s, p->operands[k].vreg), &olo, &ohi))
      return 0;
    if (olo < lo)
      lo = olo;
    if (ohi > hi)
      hi = ohi;
  }
  *rlo = lo;
  *rhi = hi;
  return 1;
}

/* The base tier: every def's range from its operands' (unknown when they are), non-loop phis
 * as hulls.  Without loop phis the value graph is acyclic, so a few rounds settle it; every
 * stored range is sound whenever the rounds stop.  Allocates nothing for a function with no
 * 64-bit def. */
static void sv64_base_pass(SVState *s)
{
  TCCIRState *ir = s->ctx->ir;
  IRCFG *cfg = s->ctx->cfg;
  int n = cfg->num_instrs;
  int any = 0;
  for (int i = 0; i < n && !any; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_NOP && irop_config[q->op].has_dest &&
        tcc_ir_op_get_dest(ir, q).btype == IROP_BTYPE_INT64)
      any = 1;
  }
  if (!any)
    return;
  s->base64 = tcc_mallocz((size_t)s->cap * 2 * sizeof(SVU64));
  s->cur64 = s->base64 + s->cap;
  for (int round = 0; round < 8; round++)
  {
    int changed = 0;
    for (int b = 0; b < cfg->num_blocks; b++)
    {
      IRBasicBlock *bb = &cfg->blocks[b];
      if (s->ctx->ssa && s->ctx->ssa->block_phis)
        for (IRPhiNode *p = s->ctx->ssa->block_phis[b]; p; p = p->next)
        {
          uint64_t lo, hi;
          int ds = sv64_slot(s, p->dest_vreg);
          if (ds >= 0 && sv64_phi_hull(s, p, &lo, &hi))
            changed |= sv64_meet(&s->base64[ds], lo, hi);
        }
      for (int i = bb->start_idx; i < bb->end_idx; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        if (q->op == TCCIR_OP_NOP)
          continue;
        int ds = sv64_dest_slot(s, q);
        uint64_t lo, hi;
        if (ds >= 0 && sv64_eval(s, i, &lo, &hi))
          changed |= sv64_meet(&s->base64[ds], lo, hi);
      }
    }
    if (!changed)
      break;
  }
}

/* During the walk: a def evaluated under the edges in scope.  Its value is fixed, so what
 * holds here holds at every use: the result tightens the base tier too. */
static void sv64_seed_def(SVState *s, int idx)
{
  if (!s->base64)
    return;
  IRQuadCompact *q = &s->ctx->ir->compact_instructions[idx];
  int ds = sv64_dest_slot(s, q);
  uint64_t lo, hi;
  if (ds < 0 || !sv64_eval(s, idx, &lo, &hi))
    return;
  sv64_meet(&s->base64[ds], lo, hi);
}

static void sv64_seed_phis(SVState *s, int block)
{
  if (!s->base64 || !s->ctx->ssa || !s->ctx->ssa->block_phis)
    return;
  for (IRPhiNode *p = s->ctx->ssa->block_phis[block]; p; p = p->next)
  {
    uint64_t lo, hi;
    int ds = sv64_slot(s, p->dest_vreg);
    if (ds >= 0 && !s->cur64[ds].valid && sv64_phi_hull(s, p, &lo, &hi))
      sv64_meet(&s->base64[ds], lo, hi);
  }
}

/* Unsigned verdict of [alo,ahi] tok [blo,bhi]: 1 always, 0 never, -1 unknown.  Signed tokens
 * read the same when both sides are below 2^63. */
static int sv64_verdict(uint64_t alo, uint64_t ahi, uint64_t blo, uint64_t bhi, int tok)
{
  if (tok == VRP_TOK_LT || tok == VRP_TOK_GE || tok == VRP_TOK_LE || tok == VRP_TOK_GT)
  {
    if (ahi > (uint64_t)INT64_MAX || bhi > (uint64_t)INT64_MAX)
      return -1;
    tok = tok == VRP_TOK_LT ? VRP_TOK_ULT : tok == VRP_TOK_GE ? VRP_TOK_UGE :
          tok == VRP_TOK_LE ? VRP_TOK_ULE : VRP_TOK_UGT;
  }
  switch (tok)
  {
  case VRP_TOK_ULT: return ahi < blo ? 1 : alo >= bhi ? 0 : -1;
  case VRP_TOK_UGE: return alo >= bhi ? 1 : ahi < blo ? 0 : -1;
  case VRP_TOK_ULE: return ahi <= blo ? 1 : alo > bhi ? 0 : -1;
  case VRP_TOK_UGT: return alo > bhi ? 1 : ahi <= blo ? 0 : -1;
  case VRP_TOK_EQ:
    if (alo == ahi && blo == bhi && alo == blo)
      return 1;
    return (ahi < blo || alo > bhi) ? 0 : -1;
  case VRP_TOK_NE:
    if (alo == ahi && blo == bhi && alo == blo)
      return 0;
    return (ahi < blo || alo > bhi) ? 1 : -1;
  default:
    return -1;
  }
}

/* The two sides of a 64-bit CMP / TEST_ZERO, or 0 when it is not one. */
static int sv64_cmp_sides(SVState *s, int cmp_idx, IROperand *a, IROperand *b, int *is_test)
{
  TCCIRState *ir = s->ctx->ir;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  if (tcc_ir_barrel_shift_at(ir, cq))
    return 0;
  *a = tcc_ir_op_get_src1(ir, cq);
  if (a->btype != IROP_BTYPE_INT64)
    return 0;
  *is_test = cq->op == TCCIR_OP_TEST_ZERO;
  if (*is_test)
    *b = irop_make_imm32(0, 0, IROP_BTYPE_INT64);
  else
  {
    *b = tcc_ir_op_get_src2(ir, cq);
    if (b->btype != IROP_BTYPE_INT64)
      return 0;
  }
  return 1;
}

/* Verdict for a 64-bit compare: 1/0/-1 as sv_cmp_verdict, or -2 when the compare is not a
 * 64-bit one (the int32 logic then decides). */
static int sv64_cmp_verdict(SVState *s, int cmp_idx, int tok, SVCmp *cmp, int32_t *b_vr)
{
  IROperand a, b;
  int is_test;
  if (!s->base64 || !sv64_cmp_sides(s, cmp_idx, &a, &b, &is_test))
    return -2;
  uint64_t alo, ahi, blo, bhi;
  if (is_test)
    blo = bhi = 0;
  else if (!sv64_operand(s, b, &blo, &bhi))
    return -2;
  if (!sv64_operand(s, a, &alo, &ahi))
    return -2;
  int v = sv64_verdict(alo, ahi, blo, bhi, tok);
  if (v < 0)
    return -2;
  cmp->xvr = irop_get_vreg(a);
  *b_vr = is_test || irop_is_immediate(b) ? -1 : irop_get_vreg(b);
  return v;
}

/* Refine the sides of a 64-bit compare by the edge condition eff_tok. */
static void sv64_enter_cmp(SVState *s, int cmp_idx, int eff_tok)
{
  IROperand a, b;
  int is_test;
  if (!s->base64 || !sv64_cmp_sides(s, cmp_idx, &a, &b, &is_test))
    return;
  uint64_t alo = 0, ahi = SV64_MAX, blo = 0, bhi = SV64_MAX;
  int sa = sv64_operand_slot(s, a);
  int sb = is_test || irop_is_immediate(b) ? -1 : sv64_operand_slot(s, b);
  sv64_operand(s, a, &alo, &ahi);
  if (is_test)
    blo = bhi = 0;
  else if (!sv64_operand(s, b, &blo, &bhi) && irop_is_immediate(b))
    return;
  int tok = eff_tok;
  if (tok == VRP_TOK_LT || tok == VRP_TOK_GE || tok == VRP_TOK_LE || tok == VRP_TOK_GT)
  {
    if (ahi > (uint64_t)INT64_MAX || bhi > (uint64_t)INT64_MAX)
      return;
    tok = tok == VRP_TOK_LT ? VRP_TOK_ULT : tok == VRP_TOK_GE ? VRP_TOK_UGE :
          tok == VRP_TOK_LE ? VRP_TOK_ULE : VRP_TOK_UGT;
  }
  switch (tok)
  {
  case VRP_TOK_ULT:   /* a < b */
    if (bhi == 0)
      return;
    if (sa >= 0) sv64_refine(s, sa, 0, bhi - 1);
    if (sb >= 0 && alo < SV64_MAX) sv64_refine(s, sb, alo + 1, SV64_MAX);
    break;
  case VRP_TOK_ULE:
    if (sa >= 0) sv64_refine(s, sa, 0, bhi);
    if (sb >= 0) sv64_refine(s, sb, alo, SV64_MAX);
    break;
  case VRP_TOK_UGT:   /* a > b */
    if (blo == SV64_MAX)
      return;
    if (sa >= 0) sv64_refine(s, sa, blo + 1, SV64_MAX);
    if (sb >= 0 && ahi > 0) sv64_refine(s, sb, 0, ahi - 1);
    break;
  case VRP_TOK_UGE:
    if (sa >= 0) sv64_refine(s, sa, blo, SV64_MAX);
    if (sb >= 0) sv64_refine(s, sb, 0, ahi);
    break;
  case VRP_TOK_EQ:
    if (sa >= 0) sv64_refine(s, sa, blo, bhi);
    if (sb >= 0) sv64_refine(s, sb, alo, ahi);
    break;
  case VRP_TOK_NE:
    /* only a constant other side trims an end */
    if (sa >= 0 && blo == bhi && alo < ahi)
    {
      if (blo == alo) sv64_refine(s, sa, alo + 1, ahi);
      else if (blo == ahi) sv64_refine(s, sa, alo, ahi - 1);
    }
    break;
  default:
    break;
  }
}

/* An edge of `T <- x AND #k ; T ==/!= 0` with 64-bit x: x & k == 0 leaves x within ~k's bits,
 * so x <=u ~k; x & k != 0 needs one of k's bits, so x >=u k's lowest. */
static void sv64_enter_and_test(SVState *s, int xslot, uint64_t k, int eff_tok)
{
  if (!s->base64 || xslot < 0 || k == 0)
    return;
  if (eff_tok == VRP_TOK_EQ)
    sv64_refine(s, xslot, 0, ~k);
  else if (eff_tok == VRP_TOK_NE)
    sv64_refine(s, xslot, k & (~k + 1), SV64_MAX);
}

/* ------------------------------------------------------- relations between values */

/* Relation facts: docs/optimizations/value_range_analysis.md. */

/* An operand naming one SSA value: a plain register read of a single-def TEMP or a stable PARAM/VAR. */
static int32_t sv_value_vr(SVState *s, IROperand op)
{
  if (op.is_lval || irop_is_sym(op) || irop_is_immediate(op))
    return -1;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0 || sv_slot(s, vr) < 0)
    return -1;
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
  if (vi && ssa_opt_def_total(vi) != 1)
    return -1;
  return vr;
}

/* Block holding vr's definition; -1 for a PARAM/VAR entry value, which every block sees. */
static int sv_def_block(SVState *s, int32_t vr)
{
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
  if (!vi)
    return -1;
  if (vi->def_phi_block >= 0)
    return vi->def_phi_block;
  if (vi->def_instr >= 0 && vi->def_instr < s->ctx->cfg->num_instrs)
    return s->ctx->cfg->instr_to_block[vi->def_instr];
  return -1;
}

/* pred's closing `CMP ; JUMPIF` as the edge pred->block sees it: the CMP's operands and the token that
 * holds between them on that edge.  0 unless it is a plain (unshifted, non-volatile) word compare. */
static SVTerm *sv_term(SVState *s, int pred)
{
  SVTerm *t = &s->term[pred];
  if (t->state)
    return t;
  TCCIRState *ir = s->ctx->ir;
  IRBasicBlock *pb = &s->ctx->cfg->blocks[pred];
  t->state = 1;
  int term = sv_last_real(ir, pb->start_idx, pb->end_idx);
  if (term < 0 || ir->compact_instructions[term].op != TCCIR_OP_JUMPIF)
    return t;
  int cmp_idx = sv_last_real(ir, pb->start_idx, term);
  if (cmp_idx < 0)
    return t;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  if (cq->op != TCCIR_OP_CMP || tcc_ir_barrel_shift_at(ir, cq) || tcc_ir_instr_access_is_volatile(ir, cq))
    return t;
  sv_jumpif_edges(s->ctx, term, &t->target, &t->ft);
  t->cmp_idx = cmp_idx;
  t->tok = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[term]);
  t->state = 2;
  return t;
}

static int sv_edge_cmp(SVState *s, int pred, int block, IROperand *ao, IROperand *bo, int *tok)
{
  TCCIRState *ir = s->ctx->ir;
  SVTerm *tm = sv_term(s, pred);
  if (tm->state != 2)
    return 0;
  int is_target = block == tm->target, is_ft = block == tm->ft;
  if (is_target == is_ft)
    return 0;
  int t = is_target ? tm->tok : vrp_negate_cmp_tok(tm->tok);
  IRQuadCompact *cq = &ir->compact_instructions[tm->cmp_idx];
  *ao = tcc_ir_op_get_src1(ir, cq);
  *bo = tcc_ir_op_get_src2(ir, cq);
  if (t < 0 || ao->btype != bo->btype || (ao->btype != IROP_BTYPE_INT32 && ao->btype != IROP_BTYPE_INT64))
    return 0;
  *tok = t;
  return 1;
}

/* v is a 32-bit constant: an immediate copied into a single-def register. */
static int sv_value_const(SVState *s, int32_t v, int64_t *k)
{
  int is_const = 0, slot;
  if (v < 0 || sv_slot(s, v) < 0 || ssa_opt_def_total(ssa_opt_vinfo(s->ctx, v)) != 1)
    return 0;
  return sv_classify_operand(s, v, &is_const, k, &slot) && is_const;
}

/* CMP operand op denotes the value v: v's own register, or the constant v holds (a rotated loop's guard
 * compares the phi's initial #0, not the register the phi receives). */
static int sv_op_is(SVState *s, IROperand op, int32_t v)
{
  if (irop_is_immediate(op))
  {
    int64_t c, k;
    return op.btype == IROP_BTYPE_INT32 && irop_is_plain_imm(op) && sv_read_const32(s->ctx->ir, op, &c) &&
           sv_value_const(s, v, &k) && k == c;
  }
  return irop_get_vreg(op) == v && sv_value_vr(s, op) == v;
}

/* `x tok y` on the edge pred->block from pred's closing `CMP x,y ; JUMPIF` over the values a, b. */
static int sv_edge_rel(SVState *s, int pred, int block, int32_t a, int32_t b, int32_t *x, int32_t *y, int *tok,
                       int *btype)
{
  IROperand ao, bo;
  int t;
  if (!sv_edge_cmp(s, pred, block, &ao, &bo, &t))
    return 0;
  /* cheap reject: a register operand that is neither value cannot match */
  int32_t va = irop_is_immediate(ao) ? -2 : irop_get_vreg(ao), vb = irop_is_immediate(bo) ? -2 : irop_get_vreg(bo);
  if ((va != -2 && va != a && va != b) || (vb != -2 && vb != a && vb != b))
    return 0;
  if (sv_op_is(s, ao, a) && sv_op_is(s, bo, b))
    *x = a, *y = b;
  else if (sv_op_is(s, ao, b) && sv_op_is(s, bo, a))
    *x = b, *y = a;
  else
    return 0;
  *tok = t;
  *btype = ao.btype;
  return 1;
}

/* Whether the known `x t y` implies `a want b`. */
static int sv_rel_match(int32_t x, int32_t y, int t, int32_t a, int32_t b, int want)
{
  if (x == a && y == b)
    return vrp_cmp_implies(t, want);
  if (x == b && y == a)
  {
    int st = vrp_swap_cmp_tok(t);
    return st >= 0 && vrp_cmp_implies(st, want);
  }
  return 0;
}

/* v on the edge pred->block: its phi operand if block's phi defines v, else v if live into block. */
static int32_t sv_value_on_edge(SVState *s, int32_t v, int pred, int block)
{
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, v);
  if (vi && vi->def_phi_block == block)
  {
    IRPhiNode *phi = sv_phi_for(s, v);
    if (!phi)
      return -1;
    for (int k = 0; k < phi->num_operands; k++)
      if (phi->operands[k].pred_block == pred)
        return phi->operands[k].vreg;
    return -1;
  }
  int db = sv_def_block(s, v);
  if (db < 0)
    return v;
  return (db != block && tcc_ir_cfg_dominates(s->ctx->cfg, db, block)) ? v : -1;
}

/* `a want b` on entry to a merge block: every incoming edge's own branch establishes it. */
static int sv_rel_merge(SVState *s, int block, int32_t a, int32_t b, int want, int btype)
{
  IRBasicBlock *bb = &s->ctx->cfg->blocks[block];
  for (int k = 0; k < bb->num_preds; k++)
  {
    int p = bb->preds[k];
    int32_t ak = sv_value_on_edge(s, a, p, block);
    int32_t x, y;
    int t, bt;
    int64_t ka, kb;
    if (ak < 0)
      return 0;
    /* no compare closes p: only the two-constants case below can hold */
    if (sv_term(s, p)->state != 2 && (btype != IROP_BTYPE_INT32 || !sv_value_const(s, ak, &ka)))
      return 0;
    int32_t bk = sv_value_on_edge(s, b, p, block);
    if (bk < 0)
      return 0;
    if (sv_edge_rel(s, p, block, ak, bk, &x, &y, &t, &bt) && bt == btype && sv_rel_match(x, y, t, ak, bk, want))
      continue;
    /* An edge with no deciding compare, of two constants (a guard folded away). */
    if (btype != IROP_BTYPE_INT32 || !sv_value_const(s, ak, &ka) || !sv_value_const(s, bk, &kb) ||
        evaluate_compare_condition(ka, kb, want) != 1)
      return 0;
  }
  return bb->num_preds > 0;
}

/* `a want b` at `block` from the edges on its dominator path; reads no scoped state. */
static int sv_rel_at(SVState *s, int block, int32_t a, int32_t b, int want, int btype)
{
  IRCFG *cfg = s->ctx->cfg;
  for (int c = block, steps = 0; c >= 0 && c < cfg->num_blocks && steps < 32; steps++)
  {
    IRBasicBlock *bb = &cfg->blocks[c];
    int32_t x, y;
    int t, bt;
    if (bb->num_preds == 1 && bb->preds[0] == bb->idom && bb->preds[0] != c)
    {
      if (sv_edge_rel(s, bb->preds[0], c, a, b, &x, &y, &t, &bt) && bt == btype && sv_rel_match(x, y, t, a, b, want))
        return 1;
    }
    else if (bb->num_preds >= 2 && sv_rel_merge(s, c, a, b, want, btype))
      return 1;
    if (bb->idom == c)
      break;
    c = bb->idom;
  }
  return 0;
}

/* `a want b` at `block`; an unsigned order also follows from the signed one over a non-negative a. */
static int sv_rel_holds(SVState *s, int block, IROperand ao, IROperand bo, int want)
{
  int32_t a = sv_value_vr(s, ao), b = sv_value_vr(s, bo);
  if (a < 0 || b < 0 || ao.btype != bo.btype || (ao.btype != IROP_BTYPE_INT32 && ao.btype != IROP_BTYPE_INT64))
    return 0;
  if (sv_rel_at(s, block, a, b, want, ao.btype))
    return 1;
  int sgn = want == VRP_TOK_ULT ? VRP_TOK_LT : want == VRP_TOK_ULE ? VRP_TOK_LE
          : want == VRP_TOK_UGT ? VRP_TOK_GT : want == VRP_TOK_UGE ? VRP_TOK_GE : -1;
  if (sgn < 0 || ao.btype != IROP_BTYPE_INT32)
    return 0;
  IROperand lower = (sgn == VRP_TOK_LT || sgn == VRP_TOK_LE) ? ao : bo;
  int64_t lo, hi;
  return sv_operand_range(s, lower, &lo, &hi) && lo >= 0 && sv_rel_at(s, block, a, b, sgn, ao.btype);
}

/* Signed 32-bit arithmetic whose overflow is undefined: the result may be assumed to fit. */
static int sv_nsw(SVState *s, IROperand dest, IROperand src1, IROperand src2)
{
  return !s->wrapv && dest.btype == IROP_BTYPE_INT32 && src1.btype == IROP_BTYPE_INT32 &&
         src2.btype == IROP_BTYPE_INT32 && !dest.is_unsigned && !src1.is_unsigned && !src2.is_unsigned;
}

/* Range of a register shifted by a fused barrel shift ((kind << 5) | amount). */
static int sv_shift_range(uint8_t enc, int have, int64_t xlo, int64_t xhi, int64_t *lo, int64_t *hi)
{
  int amt = enc & 0x1F;
  switch (enc >> 5)
  {
  case 1:
    if (!have)
      return 0;
    *lo = xlo * ((int64_t)1 << amt);
    *hi = xhi * ((int64_t)1 << amt);
    return *lo >= (int64_t)INT32_MIN && *hi <= (int64_t)INT32_MAX;
  case 2:
    if (have && (xlo >= 0 || (xhi < 0 && amt >= 1)))
    {
      *lo = (int64_t)((uint32_t)xlo >> amt);
      *hi = (int64_t)((uint32_t)xhi >> amt);
      return 1;
    }
    if (amt < 1)
      return 0;
    *lo = 0;
    *hi = (int64_t)(0xFFFFFFFFu >> amt);
    return 1;
  case 3:
    *lo = (have ? xlo : (int64_t)INT32_MIN) >> amt;
    *hi = (have ? xhi : (int64_t)INT32_MAX) >> amt;
    return 1;
  default:
    return 0;
  }
}

/* The value src2 contributes to q: its range, shifted when q carries a barrel shift. */
static int sv_src2_range(SVState *s, IRQuadCompact *q, IROperand src2, int64_t *lo, int64_t *hi)
{
  uint8_t enc = tcc_ir_barrel_shift_at(s->ctx->ir, q);
  if (!enc)
    return sv_operand_range(s, src2, lo, hi);
  if (src2.btype != IROP_BTYPE_INT32 || irop_is_immediate(src2))
    return 0;
  int64_t xlo = 0, xhi = 0;
  int have = sv_operand_range(s, src2, &xlo, &xhi);
  return sv_shift_range(enc, have, xlo, xhi, lo, hi);
}

/* ------------------------------------------------------------ midpoint values */

/* The single defining instruction of value vr (NULL for a phi or entry value), its plain register
 * copies followed: vr is updated to the value the returned instruction defines (which may itself be a
 * copy of a value with no single def -- a multi-def VAR). */
static IRQuadCompact *sv_def_of(SVState *s, int32_t *vr)
{
  TCCIRState *ir = s->ctx->ir;
  for (int n = 0; n < 8; n++)
  {
    IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, *vr);
    if (!vi || vi->def_instr < 0 || ssa_opt_def_total(vi) != 1)
      return NULL;
    IRQuadCompact *q = &ir->compact_instructions[vi->def_instr];
    /* `T <- V [LOAD]` of a register (not a deref) is a move too */
    if ((q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD) || tcc_ir_barrel_shift_at(ir, q))
      return q;
    IROperand src = tcc_ir_op_get_src1(ir, q);
    int32_t v = sv_value_vr(s, src);
    if (v < 0 || src.btype != IROP_BTYPE_INT32 || tcc_ir_op_get_dest(ir, q).btype != IROP_BTYPE_INT32)
      return q;
    *vr = v;
  }
  return NULL;
}

/* A plain 32-bit value-producing def: register dest, no volatile access. */
static int sv_word_def(TCCIRState *ir, IRQuadCompact *q)
{
  IROperand d = tcc_ir_op_get_dest(ir, q);
  return !d.is_lval && !irop_is_sym(d) && d.btype == IROP_BTYPE_INT32 && !tcc_ir_instr_access_is_volatile(ir, q);
}

/* The register operand of q as a copy-rooted value, or -1. */
static int32_t sv_op_value(SVState *s, IROperand op)
{
  int32_t v = op.btype == IROP_BTYPE_INT32 ? sv_value_vr(s, op) : -1;
  if (v >= 0)
    sv_def_of(s, &v);
  return v;
}

/* t + (t >>u 31) -- sdiv_pow2's rounding bias -- is t for the t >= 0 of a midpoint. */
static int32_t sv_strip_bias(SVState *s, int32_t t)
{
  TCCIRState *ir = s->ctx->ir;
  int32_t v = t;
  IRQuadCompact *q = sv_def_of(s, &v);
  if (q && q->op == TCCIR_OP_ADD && tcc_ir_barrel_shift_at(ir, q) == ((2 << 5) | 31) && sv_word_def(ir, q))
  {
    int32_t a = sv_op_value(s, tcc_ir_op_get_src1(ir, q)), b = sv_op_value(s, tcc_ir_op_get_src2(ir, q));
    if (a >= 0 && a == b)
      return a;
  }
  return v;
}

/* d = y - x (no wrap) with x <= y where d is computed; *lt when even x < y holds there. */
static int sv_is_span(SVState *s, int32_t d, int32_t x, int32_t *y, int *lt)
{
  TCCIRState *ir = s->ctx->ir;
  IRQuadCompact *q = sv_def_of(s, &d);
  if (!q || q->op != TCCIR_OP_SUB || tcc_ir_barrel_shift_at(ir, q) || !sv_word_def(ir, q))
    return 0;
  IROperand s1 = tcc_ir_op_get_src1(ir, q), s2 = tcc_ir_op_get_src2(ir, q);
  if (!sv_nsw(s, tcc_ir_op_get_dest(ir, q), s1, s2) || sv_op_value(s, s2) != x)
    return 0;
  int32_t yv = sv_value_vr(s, s1), xv = sv_value_vr(s, s2);
  int blk = sv_def_block(s, d);
  if (yv < 0 || xv < 0 || !sv_rel_at(s, blk, xv, yv, VRP_TOK_LE, IROP_BTYPE_INT32))
    return 0;
  *lt = sv_rel_at(s, blk, xv, yv, VRP_TOK_LT, IROP_BTYPE_INT32);
  *y = sv_op_value(s, s1);
  return *y >= 0;
}

/* Value vr is a midpoint of x <= y, so x <= vr <= y:
 *   x + (y - x) / 2^k      (DIV #k, SAR #k or SHR #k, separate or fused into the ADD as a barrel shift)
 *   (x + y) / 2, (x + y) >> 1   (trunc and floor both stay inside [x, y])
 * The span y - x and the sum x + y must not wrap (no -fwrapv); x <= y is a relation where they are
 * computed.  *strict: x < y holds there and the form rounds down (a span halved at least once, the
 * floor (x + y) >> 1), so vr <= y - 1.  Reads no scoped state. */
static int sv_midpoint(SVState *s, int32_t vr, int32_t *xo, int32_t *yo, int *strict)
{
  TCCIRState *ir = s->ctx->ir;
  if (s->wrapv)
    return 0;
  IRQuadCompact *q = sv_def_of(s, &vr);
  if (!q || !sv_word_def(ir, q))
    return 0;
  IROperand s1 = tcc_ir_op_get_src1(ir, q), s2 = tcc_ir_op_get_src2(ir, q);
  uint8_t enc = tcc_ir_barrel_shift_at(ir, q);
  *strict = 0;
  if (q->op == TCCIR_OP_ADD)
  {
    for (int order = 0; order < 2; order++)
    {
      /* x is the addend, the other operand the halved span */
      IROperand xo_op = order ? s2 : s1, h_op = order ? s1 : s2;
      if (order && enc)
        break;   /* a barrel shift belongs to src2: src2 is not a plain x */
      int32_t h = sv_op_value(s, h_op), t = -1, x;
      int halves = 0, lt = 0;
      if (h < 0)
        continue;
      if (enc)
      {
        if (((enc >> 5) == 2 || (enc >> 5) == 3) && (enc & 0x1F) >= 1)
          t = h, halves = 1;
      }
      else
      {
        int32_t hv = h;
        IRQuadCompact *hq = sv_def_of(s, &hv);
        int64_t k;
        if (hq && sv_word_def(ir, hq) && !tcc_ir_barrel_shift_at(ir, hq) &&
            irop_is_plain_imm(tcc_ir_op_get_src2(ir, hq)) && sv_read_const32(ir, tcc_ir_op_get_src2(ir, hq), &k) &&
            ((hq->op == TCCIR_OP_DIV && k >= 1) ||
             ((hq->op == TCCIR_OP_SAR || hq->op == TCCIR_OP_SHR) && k >= 1 && k <= 31)))
        {
          t = sv_op_value(s, tcc_ir_op_get_src1(ir, hq));
          halves = hq->op != TCCIR_OP_DIV || k >= 2;
        }
      }
      if (t >= 0 && (x = sv_op_value(s, xo_op)) >= 0 && sv_is_span(s, sv_strip_bias(s, t), x, yo, &lt))
      {
        *xo = x;
        *strict = halves && lt;   /* t >= 1 halved: at most t - 1 */
        return 1;
      }
    }
    return 0;
  }
  int64_t k;
  if (enc || !irop_is_plain_imm(s2) || !sv_read_const32(ir, s2, &k) ||
      !((q->op == TCCIR_OP_SAR && k == 1) || (q->op == TCCIR_OP_DIV && k == 2)))
    return 0;
  int32_t u = sv_op_value(s, s1);
  if (u < 0)
    return 0;
  int32_t u0 = u;
  if (q->op == TCCIR_OP_SAR)
    u = sv_strip_bias(s, u);   /* (u + (u >>u 31)) >> 1 is the truncating u / 2 */
  int floor_div = q->op == TCCIR_OP_SAR && u == u0;   /* a plain >> 1 rounds down; trunc rounds -3/2 up */
  IRQuadCompact *aq = sv_def_of(s, &u);
  if (!aq || aq->op != TCCIR_OP_ADD || tcc_ir_barrel_shift_at(ir, aq) || !sv_word_def(ir, aq))
    return 0;
  IROperand a1 = tcc_ir_op_get_src1(ir, aq), a2 = tcc_ir_op_get_src2(ir, aq);
  int32_t x = sv_value_vr(s, a1), y = sv_value_vr(s, a2);
  if (!sv_nsw(s, tcc_ir_op_get_dest(ir, aq), a1, a2) || x < 0 || y < 0)
    return 0;
  int blk = sv_def_block(s, u);
  if (sv_rel_at(s, blk, x, y, VRP_TOK_LE, IROP_BTYPE_INT32))
    ;
  else if (sv_rel_at(s, blk, y, x, VRP_TOK_LE, IROP_BTYPE_INT32))
  {
    int32_t t = x;
    x = y;
    y = t;
  }
  else
    return 0;
  *strict = floor_div && sv_rel_at(s, blk, x, y, VRP_TOK_LT, IROP_BTYPE_INT32);
  *xo = sv_op_value(s, irop_make_vreg(x, IROP_BTYPE_INT32));
  *yo = sv_op_value(s, irop_make_vreg(y, IROP_BTYPE_INT32));
  return *xo >= 0 && *yo >= 0;
}

/* ------------------------------------------------------- symbolic upper bounds */

/* `a <= b + c` between two SSA values (c a constant, over the integers): docs/optimizations/
 * value_range_analysis.md.  Proved by structural recursion over a's (and then b's) definition, the
 * relations on the dominator path, and induction over loop phis (hypothesis `phi <= b + c` with b
 * invariant in the loop or a phi of the same header).  Reads no scoped state. */
typedef struct { int32_t a, b; int64_t c; } SVSymHyp;
typedef struct
{
  SVState *s;
  int budget;
  int nhyp;
  SVSymHyp hyp[8];
} SVSym;

static int sv_sym_le(SVSym *y, int32_t a, int32_t b, int64_t c, int block, int depth);

/* a <= b + c for the values a and b carry on the edge pred->block. */
static int sv_sym_le_edge(SVSym *y, int32_t a, int32_t b, int64_t c, int pred, int block, int depth)
{
  int32_t x, w;
  int t, bt;
  int64_t ka, kb;
  if (sv_value_const(y->s, a, &ka) && sv_value_const(y->s, b, &kb))
    return ka <= kb + c;
  if (c >= -1 && sv_edge_rel(y->s, pred, block, a, b, &x, &w, &t, &bt) && bt == IROP_BTYPE_INT32 &&
      sv_rel_match(x, w, t, a, b, c >= 0 ? VRP_TOK_LE : VRP_TOK_LT))
    return 1;
  return sv_sym_le(y, a, b, c, pred, depth + 1);
}

/* a <= b + c where pv (a or b) is a phi: each edge's values, a loop phi under the hypothesis being
 * proved.  The other value must be live into the phi's block -- invariant in its loop -- or a phi of the
 * same block (the pair then moves together). */
static int sv_sym_le_phi(SVSym *y, int32_t a, int32_t b, int64_t c, int32_t pv, int depth)
{
  SVState *s = y->s;
  IRCFG *cfg = s->ctx->cfg;
  IRPhiNode *phi = sv_phi_for(s, pv);
  int h = sv_def_block(s, pv);
  if (!phi || phi->num_operands <= 0 || phi->btype != IROP_BTYPE_INT32 || h < 0)
    return 0;
  for (int k = 0; k < phi->num_operands; k++)
  {
    int p = phi->operands[k].pred_block;
    if (p < 0 || p >= cfg->num_blocks || phi->operands[k].vreg < 0 ||
        sv_value_vr(s, irop_make_vreg(phi->operands[k].vreg, IROP_BTYPE_INT32)) < 0 ||
        sv_value_on_edge(s, a, p, h) < 0 || sv_value_on_edge(s, b, p, h) < 0)
      return 0;
  }
  int loop = sv_phi_is_loop_phi(s, phi, pv);
  if (loop)
  {
    if (y->nhyp >= 8)
      return 0;
    y->hyp[y->nhyp++] = (SVSymHyp){ a, b, c };
  }
  int ok = 1;
  for (int k = 0; ok && k < phi->num_operands; k++)
  {
    int p = phi->operands[k].pred_block;
    ok = sv_sym_le_edge(y, sv_value_on_edge(s, a, p, h), sv_value_on_edge(s, b, p, h), c, p, h, depth);
  }
  if (loop)
    y->nhyp--;
  return ok;
}

/* a <= w (+1 when strict) from a compare on block's dominator path, then w <= b + c. */
static int sv_sym_le_via(SVSym *y, int32_t a, int32_t b, int64_t c, int block, int depth)
{
  SVState *s = y->s;
  IRCFG *cfg = s->ctx->cfg;
  int tried = 0;
  for (int cb = block, steps = 0; cb >= 0 && cb < cfg->num_blocks && steps < 12 && tried < 2; steps++)
  {
    IRBasicBlock *bb = &cfg->blocks[cb];
    IROperand ao, bo;
    int t;
    if (bb->num_preds == 1 && bb->preds[0] == bb->idom && bb->preds[0] != cb &&
        sv_edge_cmp(s, bb->preds[0], cb, &ao, &bo, &t) && ao.btype == IROP_BTYPE_INT32 &&
        ((!irop_is_immediate(ao) && irop_get_vreg(ao) == a) || (!irop_is_immediate(bo) && irop_get_vreg(bo) == a)))
    {
      if (sv_op_is(s, bo, a) && !irop_is_immediate(bo))
      {
        IROperand x = ao;
        ao = bo;
        bo = x;
        t = vrp_swap_cmp_tok(t);
      }
      int32_t w = sv_value_vr(s, bo);
      if (!irop_is_immediate(ao) && sv_op_is(s, ao, a) && w >= 0 && w != b && w != a &&
          (t == VRP_TOK_LT || t == VRP_TOK_LE || t == VRP_TOK_EQ))
      {
        tried++;
        if (sv_sym_le(y, w, b, c + (t == VRP_TOK_LT), block, depth + 1))
          return 1;
      }
    }
    if (bb->idom == cb)
      break;
    cb = bb->idom;
  }
  return 0;
}

static int sv_sym_le(SVSym *y, int32_t a, int32_t b, int64_t c, int block, int depth)
{
  SVState *s = y->s;
  TCCIRState *ir = s->ctx->ir;
  if (c >= (int64_t)UINT32_MAX)
    return 1;   /* a <= INT32_MAX <= INT32_MIN + c <= b + c */
  if (a < 0 || b < 0 || c <= -(int64_t)UINT32_MAX)
    return 0;
  if (a == b)
    return c >= 0;
  if (--y->budget < 0 || --s->sym_budget < 0 || depth > 10)
    return 0;
  int32_t ar = a, br = b;
  IRQuadCompact *q = sv_def_of(s, &ar);
  sv_def_of(s, &br);
  if (ar == br)
    return c >= 0;
  for (int i = 0; i < y->nhyp; i++)
    if (y->hyp[i].a == ar && y->hyp[i].b == br)
      return y->hyp[i].c <= c;
  /* (at depth 0 the caller has asked the relation already) */
  if (depth > 0 && c >= -1 && sv_rel_at(s, block, a, b, c >= 0 ? VRP_TOK_LE : VRP_TOK_LT, IROP_BTYPE_INT32))
    return 1;
  int64_t k;
  if (q && sv_word_def(ir, q))
  {
    IROperand s1 = tcc_ir_op_get_src1(ir, q), s2 = tcc_ir_op_get_src2(ir, q);
    if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && !tcc_ir_barrel_shift_at(ir, q) &&
        sv_nsw(s, tcc_ir_op_get_dest(ir, q), s1, s2) && irop_is_plain_imm(s2) && sv_read_const32(ir, s2, &k))
    {
      int32_t x = sv_value_vr(s, s1);
      if (x >= 0 && sv_sym_le(y, x, b, c - (q->op == TCCIR_OP_SUB ? -k : k), block, depth + 1))
        return 1;
    }
    else if (q->op == TCCIR_OP_SELECT)
    {
      int32_t u = sv_value_vr(s, s1), v = sv_value_vr(s, s2);
      if (u >= 0 && v >= 0 && sv_sym_le(y, u, b, c, block, depth + 1) && sv_sym_le(y, v, b, c, block, depth + 1))
        return 1;
    }
    int32_t mx, my;
    int st;
    if (sv_midpoint(s, ar, &mx, &my, &st) && sv_sym_le(y, my, b, c + st, block, depth + 1))
      return 1;
  }
  else if (!q && sv_phi_for(s, ar) && sv_sym_le_phi(y, ar, br, c, ar, depth))
    return 1;
  /* b's side: b = w + k bounds b from below by w + k; a midpoint of x <= w is at least x. */
  IRQuadCompact *bq = sv_def_of(s, &br);
  if (bq && sv_word_def(ir, bq))
  {
    IROperand s1 = tcc_ir_op_get_src1(ir, bq), s2 = tcc_ir_op_get_src2(ir, bq);
    if ((bq->op == TCCIR_OP_ADD || bq->op == TCCIR_OP_SUB) && !tcc_ir_barrel_shift_at(ir, bq) &&
        sv_nsw(s, tcc_ir_op_get_dest(ir, bq), s1, s2) && irop_is_plain_imm(s2) && sv_read_const32(ir, s2, &k))
    {
      int32_t x = sv_value_vr(s, s1);
      if (x >= 0 && sv_sym_le(y, a, x, c + (bq->op == TCCIR_OP_SUB ? -k : k), block, depth + 1))
        return 1;
    }
    int32_t mx, my;
    int st;
    if (sv_midpoint(s, br, &mx, &my, &st) && sv_sym_le(y, a, mx, c, block, depth + 1))
      return 1;
  }
  else if (!bq && sv_phi_for(s, br) && sv_sym_le_phi(y, ar, br, c, br, depth))
    return 1;
  return depth == 0 && sv_sym_le_via(y, a, b, c, block, depth);
}

/* a <= b + c at block, as one bounded query. */
static int sv_sym_query(SVState *s, int32_t a, int32_t b, int64_t c, int block)
{
  if (s->sym_budget <= 0)
    return 0;
  SVSym y = { .s = s, .budget = 32, .nhyp = 0 };
  return sv_sym_le(&y, a, b, c, block, 0);
}

/* The compare being decided controls a loop through v: v is a loop phi of the compare's own block (a
 * header's exit test), or the compare closes a block with a back edge (a rotated loop's latch).  Such a
 * test decided always-true would be an infinite loop; the symbolic proof is not tried on it, to save
 * compile time (ranges and direct relations still are). */
static int sv_loop_control(SVState *s, int32_t v)
{
  IRCFG *cfg = s->ctx->cfg;
  IRPhiNode *phi;
  if (sv_def_block(s, v) == s->block && (phi = sv_phi_for(s, v)) && sv_phi_is_loop_phi(s, phi, v))
    return 1;
  SVTerm *tm = sv_term(s, s->block);
  return tm->state == 2 && tm->cmp_idx == s->cur_cmp &&
         ((tm->target >= 0 && tcc_ir_cfg_dominates(cfg, tm->target, s->block)) ||
          (tm->ft >= 0 && tcc_ir_cfg_dominates(cfg, tm->ft, s->block)));
}

/* Decide `a tok b` over two word registers from symbolic bounds: 1, 0, -1 unknown.  An unsigned order
 * needs both values non-negative (it is then the signed one).  The direct relation between a and b is
 * the caller's to ask (sv_rel_holds): the proof does not repeat it. */
static int sv_sym_verdict(SVState *s, IROperand ao, IROperand bo, int tok)
{
  int32_t a = sv_value_vr(s, ao), b = sv_value_vr(s, bo);
  if (a < 0 || b < 0 || ao.btype != IROP_BTYPE_INT32 || bo.btype != IROP_BTYPE_INT32)
    return -1;
  int u = tok == VRP_TOK_ULT ? VRP_TOK_LT : tok == VRP_TOK_ULE ? VRP_TOK_LE
        : tok == VRP_TOK_UGT ? VRP_TOK_GT : tok == VRP_TOK_UGE ? VRP_TOK_GE : -1;
  if (u >= 0)
  {
    int64_t lo, hi;
    if (!sv_operand_range(s, ao, &lo, &hi) || lo < 0 || !sv_operand_range(s, bo, &lo, &hi) || lo < 0)
      return -1;
    tok = u;
  }
  int blk = s->block;
  if (sv_loop_control(s, a) || sv_loop_control(s, b))
    return -1;
  switch (tok)
  {
  case VRP_TOK_LT: return sv_sym_query(s, a, b, -1, blk) ? 1 : sv_sym_query(s, b, a, 0, blk) ? 0 : -1;
  case VRP_TOK_LE: return sv_sym_query(s, a, b, 0, blk) ? 1 : sv_sym_query(s, b, a, -1, blk) ? 0 : -1;
  case VRP_TOK_GT: return sv_sym_query(s, b, a, -1, blk) ? 1 : sv_sym_query(s, a, b, 0, blk) ? 0 : -1;
  case VRP_TOK_GE: return sv_sym_query(s, b, a, 0, blk) ? 1 : sv_sym_query(s, a, b, -1, blk) ? 0 : -1;
  case VRP_TOK_EQ:
  case VRP_TOK_NE:
    if (sv_sym_query(s, a, b, -1, blk) || sv_sym_query(s, b, a, -1, blk))
      return tok == VRP_TOK_NE;
    return -1;
  }
  return -1;
}

/* ----------------------------------------------------------------- range seeding */

/* dest <- #c, or dest <- x (inheriting x's range). */
static void sv_seed_assign(SVState *s, int dslot, IROperand src1)
{
  int64_t c;
  if (irop_is_immediate(src1))
  {
    if (sv_read_const32(s->ctx->ir, src1, &c))
      sv_set(s, dslot, c, c);
    return;
  }
  int sslot = sv_operand_slot(s, src1);
  if (sslot >= 0 && s->ranges[sslot].valid)
    sv_set(s, dslot, s->ranges[sslot].lo, s->ranges[sslot].hi);
}

/* A narrow memory read zero/sign-extends, so the loaded width bounds dest by itself. */
static void sv_seed_width(SVState *s, int dslot, IROperand src1)
{
  if (!src1.is_lval || irop_is_llocal(src1))
    return;
  if (src1.btype == IROP_BTYPE_INT8)
    sv_set_intersect(s, dslot, src1.is_unsigned ? 0 : -128, src1.is_unsigned ? 255 : 127);
  else if (src1.btype == IROP_BTYPE_INT16)
    sv_set_intersect(s, dslot, src1.is_unsigned ? 0 : -32768, src1.is_unsigned ? 65535 : 32767);
}

/* dest <- a +/- b, clamped to int32 when signed overflow is undefined, met with a dominating a <= b. */
static void sv_seed_addsub(SVState *s, IRQuadCompact *q, int dslot, int op, IROperand src1, IROperand src2)
{
  IROperand dest = tcc_ir_op_get_dest(s->ctx->ir, q);
  int nsw = sv_nsw(s, dest, src1, src2);
  int64_t lo = INT32_MIN, hi = INT32_MAX, alo, ahi, blo, bhi;
  int known = 0;
  if (sv_operand_range(s, src1, &alo, &ahi) && sv_src2_range(s, q, src2, &blo, &bhi))
  {
    int add = (op == TCCIR_OP_ADD);
    int64_t rlo = add ? alo + blo : alo - bhi;
    int64_t rhi = add ? ahi + bhi : ahi - blo;
    if (rlo >= (int64_t)INT32_MIN && rhi <= (int64_t)INT32_MAX)
      lo = rlo, hi = rhi, known = 1;
    else if (nsw && rlo <= (int64_t)INT32_MAX && rhi >= (int64_t)INT32_MIN)
    {
      lo = rlo < (int64_t)INT32_MIN ? INT32_MIN : rlo;
      hi = rhi > (int64_t)INT32_MAX ? INT32_MAX : rhi;
      known = lo > (int64_t)INT32_MIN || hi < (int64_t)INT32_MAX;
    }
  }
  if (op == TCCIR_OP_SUB && nsw && !tcc_ir_barrel_shift_at(s->ctx->ir, q))
  {
    if (sv_rel_holds(s, s->block, src2, src1, VRP_TOK_LT))
      lo = lo < 1 ? 1 : lo, known = 1;
    else if (sv_rel_holds(s, s->block, src2, src1, VRP_TOK_LE))
      lo = lo < 0 ? 0 : lo, known = 1;
    else if (sv_rel_holds(s, s->block, src1, src2, VRP_TOK_LT))
      hi = hi > -1 ? -1 : hi, known = 1;
    else if (sv_rel_holds(s, s->block, src1, src2, VRP_TOK_LE))
      hi = hi > 0 ? 0 : hi, known = 1;
  }
  if (known && lo <= hi)
    sv_set_intersect(s, dslot, lo, hi);
}

/* dest <- x MUL/DIV/UDIV/UMOD/IMOD #k: scale or bound x's range. */
static void sv_seed_muldiv(SVState *s, int dslot, int op, IROperand src1, IROperand src2)
{
  int64_t k, xlo, xhi;
  if (!irop_is_plain_imm(src2) || !sv_read_const32(s->ctx->ir, src2, &k))
    return;
  if (op == TCCIR_OP_UMOD)
  {
    if (k > 0)   /* any unsigned value mod k lands in [0,k-1] */
      sv_set_intersect(s, dslot, 0, k - 1);
    return;
  }
  if (op == TCCIR_OP_IMOD)
  {
    int64_t a = (k < 0 ? -k : k) - 1;
    if (k == 0)
      return;
    int has_x = sv_operand_range(s, src1, &xlo, &xhi);   /* C remainder keeps the dividend's sign */
    sv_set_intersect(s, dslot, (has_x && xlo >= 0) ? 0 : -a, (has_x && xhi <= 0) ? 0 : a);
    return;
  }
  if (!sv_operand_range(s, src1, &xlo, &xhi))
    return;
  if (op == TCCIR_OP_MUL)
  {
    int64_t lo = (k < 0 ? xhi : xlo) * k, hi = (k < 0 ? xlo : xhi) * k;
    if (lo >= (int64_t)INT32_MIN && hi <= (int64_t)INT32_MAX)
      sv_set(s, dslot, lo, hi);
    return;
  }
  /* DIV/UDIV #k (k>0) truncate toward zero, which is monotonic; UDIV additionally needs a
   * non-negative x so the unsigned quotient matches the signed one. */
  if (k <= 0 || (op == TCCIR_OP_UDIV && xlo < 0))
    return;
  sv_set(s, dslot, xlo / k, xhi / k);
}

/* dest <- x OR/XOR #k for non-negative x and k: the result stays inside the joint bit hull. */
static void sv_seed_orxor(SVState *s, int dslot, int op, IROperand src1, IROperand src2)
{
  int64_t k, xlo, xhi;
  if (!irop_is_plain_imm(src2) || !sv_read_const32(s->ctx->ir, src2, &k) || k < 0)
    return;
  if (!sv_operand_range(s, src1, &xlo, &xhi) || xlo < 0)
    return;
  int64_t mask = 1;
  while (mask <= (xhi | k))
    mask <<= 1;
  mask -= 1;
  if (op == TCCIR_OP_OR)
    sv_set_intersect(s, dslot, xlo > k ? xlo : k, mask);   /* x|k >= max(x,k) */
  else
    sv_set_intersect(s, dslot, 0, mask);
}

/* dest <- SELECT a,b: either arm may be taken, so dest lies in the hull of both. */
static void sv_seed_select(SVState *s, int dslot, IROperand src1, IROperand src2)
{
  int64_t alo, ahi, blo, bhi;
  if (!sv_operand_range(s, src1, &alo, &ahi) || !sv_operand_range(s, src2, &blo, &bhi))
    return;
  sv_set_intersect(s, dslot, alo < blo ? alo : blo, ahi > bhi ? ahi : bhi);
}

/* dest <- UBFX/SBFX x,#(lsb|width<<5): the extracted field is definitionally bounded by its
 * width regardless of x — UBFX to [0,2^w-1], SBFX to [-2^(w-1),2^(w-1)-1].  src2 decodes as in
 * fold_bfx_value (width 0 means 8); a full-width extract leaves the int32 domain, so skip it. */
static void sv_seed_bfx(SVState *s, int dslot, int op, IROperand src2)
{
  if (!irop_is_immediate(src2))
    return;
  uint32_t enc = (uint32_t)irop_get_imm64_ex(s->ctx->ir, src2);
  int width = (enc >> 5) & 0x1F;
  if (width == 0)
    width = 8;
  if (width >= 32)
    return;
  if (op == TCCIR_OP_UBFX)
    sv_set(s, dslot, 0, ((int64_t)1 << width) - 1);
  else
    sv_set(s, dslot, -((int64_t)1 << (width - 1)), ((int64_t)1 << (width - 1)) - 1);
}

/* dest <- x AND/SHL/SAR/SHR #k. */
static void sv_seed_bitop(SVState *s, IRQuadCompact *q, int dslot, int op,
                          IROperand src1, IROperand src2)
{
  TCCIRState *ir = s->ctx->ir;
  int64_t k;
  if (!irop_is_immediate(src2) || !sv_read_const32(ir, src2, &k))
    return;
  int sslot = sv_operand_slot(s, src1);
  int have_src = (sslot >= 0 && s->ranges[sslot].valid);
  if (op == TCCIR_OP_AND)
  {
    if (k < 0)
      return;
    int64_t hi = k;   /* for non-negative x, x&k <= min(x,k) */
    if (have_src && s->ranges[sslot].lo >= 0 && s->ranges[sslot].hi < hi)
      hi = s->ranges[sslot].hi;
    sv_set(s, dslot, 0, hi);
    return;
  }
  if (k < 0 || k > 31)
    return;

  if (op == TCCIR_OP_SHR)
  {
    /* SHR #k (k>=1) zeroes the top k bits, bounding a 32-bit value to [0, 0xFFFFFFFF>>k]
     * regardless of input; tighten with the source range only when x is non-negative. */
    int is32 = tcc_ir_op_get_dest(ir, q).btype != IROP_BTYPE_INT64 && src1.btype != IROP_BTYPE_INT64;
    int64_t lo = 0, hi;
    if (k >= 1 && is32)
      hi = (int64_t)(uint32_t)(0xFFFFFFFFu >> k);
    else if (have_src && s->ranges[sslot].lo >= 0)
      hi = s->ranges[sslot].hi >> k;
    else
      return;
    if (have_src && s->ranges[sslot].lo >= 0)   /* intersect with the (tighter) source-derived range */
    {
      int64_t slo = s->ranges[sslot].lo >> k, shi = s->ranges[sslot].hi >> k;
      if (slo > lo) lo = slo;
      if (shi < hi) hi = shi;
    }
    if (lo <= hi)
      sv_set(s, dslot, lo, hi);
    return;
  }

  if (!have_src)
    return;
  int64_t xlo = s->ranges[sslot].lo, xhi = s->ranges[sslot].hi;
  if (op == TCCIR_OP_SHL)
  {
    int64_t lo = xlo * (1LL << k), hi = xhi * (1LL << k);
    if (lo >= (int64_t)INT32_MIN && hi <= (int64_t)INT32_MAX)
      sv_set(s, dslot, lo, hi);
  }
  else if (op == TCCIR_OP_SAR)
    sv_set(s, dslot, xlo >> k, xhi >> k);
}

/* SAR #k bounds any 32-bit value to [INT32_MIN>>k, INT32_MAX>>k] — the shape `(intN_t)x`
 * lowers to (SHL #k; SAR #k) before it becomes an SBFX. */
static void sv_seed_sar_width(SVState *s, IRQuadCompact *q, int dslot, IROperand src1, IROperand src2)
{
  int64_t k;
  if (!irop_is_plain_imm(src2) || !sv_read_const32(s->ctx->ir, src2, &k) || k < 1 || k > 31)
    return;
  if (src1.btype != IROP_BTYPE_INT32 || tcc_ir_op_get_dest(s->ctx->ir, q).btype != IROP_BTYPE_INT32)
    return;
  sv_set_intersect(s, dslot, (int64_t)INT32_MIN >> k, (int64_t)INT32_MAX >> k);
}

/* Bits common to every value of [lo,hi]: the shared leading prefix of the two endpoints.
 * Only for a range that does not straddle zero, where unsigned order matches signed order. */
static int sv_range_known_bits(int64_t lo, int64_t hi, uint32_t *ones, uint32_t *zeros)
{
  if ((lo < 0) != (hi < 0))
    return 0;
  uint32_t ulo = (uint32_t)lo, diff = ulo ^ (uint32_t)hi;
  uint32_t prefix = 0xFFFFFFFFu;
  while (diff)
  {
    prefix <<= 1;
    diff >>= 1;
  }
  *ones = ulo & prefix;
  *zeros = ~ulo & prefix;
  return 1;
}

/* `d <- x AND #k` / `d <- x OR #k` whose mask cannot change any value of x's range is
 * `d <- x`.  zig.h's full-width signed truncate (x & SIGN) ? x | MIN : x & MAX is exactly
 * this once the branch edge bounds x to one sign (sv_enter_and_test). */
static int sv_try_fold_mask_identity(IRSSAOptCtx *ctx, SVState *s, int idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[idx];
  int op = q->op;
  if (op != TCCIR_OP_AND && op != TCCIR_OP_OR && op != TCCIR_OP_SBFX && op != TCCIR_OP_UBFX)
    return 0;
  if (tcc_ir_barrel_shift_at(ir, q))
    return 0;
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  IROperand src1 = tcc_ir_op_get_src1(ir, q);
  IROperand src2 = tcc_ir_op_get_src2(ir, q);
  if (dest.is_lval || irop_is_sym(dest) || irop_is_immediate(src1) || !irop_is_plain_imm(src2))
    return 0;
  if (dest.btype == IROP_BTYPE_INT64 && src1.btype == IROP_BTYPE_INT64 && op != TCCIR_OP_SBFX &&
      op != TCCIR_OP_UBFX)
  {
    /* A known sign decides only the sign-bit masks: x >= 0 keeps x & (INT64_MAX | anything),
     * x < 0 keeps x | INT64_MIN. */
    int sl = sv_operand_slot(s, src1);
    uint64_t uk = (uint64_t)irop_get_imm64_ex(ir, src2), sign = (uint64_t)1 << 63;
    int known = sl >= 0 ? s->ranges[sl].sign64 : 0;
    if (op == TCCIR_OP_AND ? !(known > 0 && (uk | sign) == ~(uint64_t)0)
                           : !(known < 0 && uk == sign))
      return 0;
    q->op = TCCIR_OP_ASSIGN;
    tcc_ir_set_src2_none(ir, idx);
    return 1;
  }
  int64_t k, lo, hi;
  if (!sv_read_const32(ir, src2, &k) || !sv_operand_range(s, src1, &lo, &hi))
    return 0;
  if (op == TCCIR_OP_SBFX || op == TCCIR_OP_UBFX)
  {
    /* A bit-0 field as wide as every value of x: (intN_t)x of an x that already fits.
     * The copy keeps the bits, so dest must read them the same way: same btype. */
    int width = (int)((k >> 5) & 0x1F);
    if ((k & 0x1F) != 0 || (k & UBFX_HI_HALF) || width == 0 || dest.btype != src1.btype ||
        dest.is_unsigned != src1.is_unsigned)
      return 0;
    int64_t flo = op == TCCIR_OP_SBFX ? -((int64_t)1 << (width - 1)) : 0;
    int64_t fhi = op == TCCIR_OP_SBFX ? ((int64_t)1 << (width - 1)) - 1 : ((int64_t)1 << width) - 1;
    if (lo < flo || hi > fhi)
      return 0;
  }
  else
  {
    uint32_t ones, zeros, uk = (uint32_t)k;
    if (dest.btype != IROP_BTYPE_INT32 || src1.btype != IROP_BTYPE_INT32 ||
        !sv_range_known_bits(lo, hi, &ones, &zeros))
      return 0;
    if (op == TCCIR_OP_AND ? (~uk & ~zeros) != 0 : (uk & ~ones) != 0)
      return 0;
  }
  q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src2_none(ir, idx);
  return 1;
}

/* A midpoint of x <= y lies in [x.lo, y.hi]. */
static void sv_seed_midpoint(SVState *s, int dslot, int32_t vr)
{
  int32_t x, y;
  int st;
  int64_t xlo, xhi, ylo, yhi;
  if (!sv_midpoint(s, vr, &x, &y, &st))
    return;
  int hx = sv_resolve_range(s, x, &xlo, &xhi), hy = sv_resolve_range(s, y, &ylo, &yhi);
  int64_t lo = hx ? xlo : INT32_MIN, hi = hy ? yhi - st : INT32_MAX;
  if ((hx || hy) && lo <= hi)
    sv_set_intersect(s, dslot, lo, hi);
}

/* Seed dest's range from a value-producing def; SSA is single-def so no kill is needed. */
static void sv_seed_def(SVState *s, IRQuadCompact *q)
{
  TCCIRState *ir = s->ctx->ir;
  int op = q->op;
  if (!irop_config[op].has_dest)
    return;
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  if (dest.is_lval || irop_is_sym(dest))
    return;
  int dslot = sv_slot(s, irop_get_vreg(dest));
  if (dslot < 0)
    return;
  /* Only ADD/SUB read src2 through sv_src2_range; for the rest a fused shift hides the value. */
  if (tcc_ir_barrel_shift_at(ir, q) && op != TCCIR_OP_ADD && op != TCCIR_OP_SUB)
    return;

  IROperand src1 = tcc_ir_op_get_src1(ir, q);
  IROperand src2 = tcc_ir_op_get_src2(ir, q);

  if (op == TCCIR_OP_ASSIGN || op == TCCIR_OP_LOAD)
  {
    sv_seed_assign(s, dslot, src1);
    sv_seed_width(s, dslot, src1);
    /* the low word of a 64-bit value below 2^31 is the value */
    uint64_t ulo, uhi;
    if (dest.btype == IROP_BTYPE_INT32 && src1.btype == IROP_BTYPE_INT64 && !src1.is_lval &&
        sv64_operand(s, src1, &ulo, &uhi) && uhi <= (uint64_t)INT32_MAX)
      sv_set_intersect(s, dslot, (int64_t)ulo, (int64_t)uhi);
  }
  else if (op == TCCIR_OP_LOAD_INDEXED || op == TCCIR_OP_LOAD_POSTINC)
  {
    /* access width and signedness come from the dest */
    if (dest.btype == IROP_BTYPE_INT8)
      sv_set(s, dslot, dest.is_unsigned ? 0 : -128, dest.is_unsigned ? 255 : 127);
    else if (dest.btype == IROP_BTYPE_INT16)
      sv_set(s, dslot, dest.is_unsigned ? 0 : -32768, dest.is_unsigned ? 65535 : 32767);
  }
  else if (op == TCCIR_OP_SETIF || op == TCCIR_OP_BOOL_OR || op == TCCIR_OP_BOOL_AND)
    sv_set(s, dslot, 0, 1);   /* all produce a definitional 0/1 */
  else if (op == TCCIR_OP_UBFX || op == TCCIR_OP_SBFX)
    sv_seed_bfx(s, dslot, op, src2);
  else if (op == TCCIR_OP_ADD || op == TCCIR_OP_SUB)
    sv_seed_addsub(s, q, dslot, op, src1, src2);
  else if (op == TCCIR_OP_AND || op == TCCIR_OP_SHL || op == TCCIR_OP_SAR || op == TCCIR_OP_SHR)
  {
    sv_seed_bitop(s, q, dslot, op, src1, src2);
    if (op == TCCIR_OP_SAR)
      sv_seed_sar_width(s, q, dslot, src1, src2);
  }
  else if (op == TCCIR_OP_MUL || op == TCCIR_OP_DIV || op == TCCIR_OP_UDIV ||
           op == TCCIR_OP_UMOD || op == TCCIR_OP_IMOD)
    sv_seed_muldiv(s, dslot, op, src1, src2);
  else if (op == TCCIR_OP_OR || op == TCCIR_OP_XOR)
    sv_seed_orxor(s, dslot, op, src1, src2);
  else if (op == TCCIR_OP_SELECT)
    sv_seed_select(s, dslot, src1, src2);
  else if (op == TCCIR_OP_ZEXT && !src1.is_lval && src1.btype == IROP_BTYPE_INT32)
  {
    /* A non-negative int32 range is the same set of values zero-extended. */
    int sslot = sv_operand_slot(s, src1);
    if (sslot >= 0 && s->ranges[sslot].valid && s->ranges[sslot].lo >= 0)
      sv_set(s, dslot, s->ranges[sslot].lo, s->ranges[sslot].hi);
  }
  if (op == TCCIR_OP_ADD || op == TCCIR_OP_SAR || op == TCCIR_OP_DIV)
    sv_seed_midpoint(s, dslot, irop_get_vreg(dest));
}

/* ------------------------------------------------------------ range-driven rewrites */

static void sv_drop_use(IRSSAOptCtx *ctx, IROperand op, int idx)
{
  if (irop_is_immediate(op) || irop_is_sym(op))
    return;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, irop_get_vreg(op));
  if (vi)
    ssa_opt_remove_use_instr(vi, idx);
}

/* q becomes `dest <- src1`; a fresh orig_index leaves a shared barrel annotation to its other owners. */
static void sv_rewrite_to_copy(IRSSAOptCtx *ctx, int idx, IROperand src1)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[idx];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  if (irop_config[q->op].has_src1)
    sv_drop_use(ctx, tcc_ir_op_get_src1(ir, q), idx);
  if (irop_config[q->op].has_src2)
    sv_drop_use(ctx, tcc_ir_op_get_src2(ir, q), idx);
  if (tcc_ir_barrel_shift_at(ir, q))
    q->orig_index = tcc_ir_fresh_orig_index(ir);
  q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1(ir, idx, src1);
  tcc_ir_set_src2_none(ir, idx);
  tcc_ir_op_set_dest(ir, q, dest);
  if (!irop_is_immediate(src1))
  {
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, irop_get_vreg(src1));
    if (vi)
      ssa_opt_add_use_instr(vi, idx);
  }
}

static int sv_plain_int32_def(TCCIRState *ir, IRQuadCompact *q)
{
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  return !dest.is_lval && !irop_is_sym(dest) && dest.btype == IROP_BTYPE_INT32 &&
         !tcc_ir_instr_access_is_volatile(ir, q);
}

/* `d <- x op y` with y (after its barrel shift) always 0 is `d <- x`: sdiv_pow2's bias of an x >= 0. */
static int sv_try_fold_zero_operand(IRSSAOptCtx *ctx, SVState *s, int idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[idx];
  if (q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB && q->op != TCCIR_OP_OR && q->op != TCCIR_OP_XOR)
    return 0;
  if (!sv_plain_int32_def(ir, q))
    return 0;
  IROperand src1 = tcc_ir_op_get_src1(ir, q), src2 = tcc_ir_op_get_src2(ir, q);
  int64_t lo, hi;
  if (src1.is_lval || irop_is_immediate(src2) || src1.btype != IROP_BTYPE_INT32 ||
      !sv_src2_range(s, q, src2, &lo, &hi) || lo != 0 || hi != 0)
    return 0;
  sv_rewrite_to_copy(ctx, idx, src1);
  return 1;
}

/* A pure 32-bit def whose range is one value is that constant. */
static int sv_try_fold_singleton(IRSSAOptCtx *ctx, SVState *s, int idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[idx];
  switch (q->op)
  {
  case TCCIR_OP_ADD: case TCCIR_OP_SUB: case TCCIR_OP_MUL: case TCCIR_OP_AND: case TCCIR_OP_OR:
  case TCCIR_OP_XOR: case TCCIR_OP_SHL: case TCCIR_OP_SHR: case TCCIR_OP_SAR: case TCCIR_OP_UBFX:
  case TCCIR_OP_SBFX: case TCCIR_OP_DIV: case TCCIR_OP_UDIV: case TCCIR_OP_IMOD: case TCCIR_OP_UMOD:
    break;
  default:
    return 0;
  }
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  int dslot = sv_slot(s, irop_get_vreg(dest));
  if (dslot < 0 || dslot >= s->temp_cap || !s->ranges[dslot].valid || s->ranges[dslot].lo != s->ranges[dslot].hi)
    return 0;
  if (!sv_plain_int32_def(ir, q))
    return 0;
  sv_rewrite_to_copy(ctx, idx, irop_make_imm32(-1, s->ranges[dslot].lo, IROP_BTYPE_INT32));
  return 1;
}

/* Signed x / 2^n and x % 2^n of a non-negative x are a shift and a mask. */
static int sv_try_fold_div_pow2(IRSSAOptCtx *ctx, SVState *s, int idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[idx];
  if ((q->op != TCCIR_OP_DIV && q->op != TCCIR_OP_IMOD) || tcc_ir_barrel_shift_at(ir, q) || !sv_plain_int32_def(ir, q))
    return 0;
  IROperand src1 = tcc_ir_op_get_src1(ir, q), src2 = tcc_ir_op_get_src2(ir, q);
  int64_t k, lo, hi;
  if (src1.btype != IROP_BTYPE_INT32 || !irop_is_plain_imm(src2) || !sv_read_const32(ir, src2, &k) || k < 2)
    return 0;
  int n = is_power_of_2(k);
  if (n < 1 || n > 30 || !sv_operand_range(s, src1, &lo, &hi) || lo < 0)
    return 0;
  if (q->op == TCCIR_OP_DIV)
  {
    q->op = TCCIR_OP_SHR;
    tcc_ir_set_src2(ir, idx, irop_make_imm32(-1, n, IROP_BTYPE_INT32));
  }
  else
  {
    q->op = TCCIR_OP_AND;
    tcc_ir_set_src2(ir, idx, irop_make_imm32(-1, (int32_t)(k - 1), IROP_BTYPE_INT32));
  }
  return 1;
}

/* x % k is x, and x / k is 0, for 0 <= x < k: a constant k above x's range, or a register k above x by
 * range or symbolic bound (k > x >= 0 also rules out a zero divisor). */
static int sv_try_fold_below_divisor(IRSSAOptCtx *ctx, SVState *s, int idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[idx];
  int op = q->op;
  if ((op != TCCIR_OP_IMOD && op != TCCIR_OP_UMOD && op != TCCIR_OP_DIV && op != TCCIR_OP_UDIV) ||
      tcc_ir_barrel_shift_at(ir, q) || !sv_plain_int32_def(ir, q))
    return 0;
  IROperand src1 = tcc_ir_op_get_src1(ir, q), src2 = tcc_ir_op_get_src2(ir, q);
  int64_t lo, hi, k, klo, khi;
  if (src1.btype != IROP_BTYPE_INT32 || src2.btype != IROP_BTYPE_INT32 || irop_is_immediate(src1) ||
      !sv_operand_range(s, src1, &lo, &hi) || lo < 0)
    return 0;
  if (irop_is_immediate(src2))
  {
    if (!irop_is_plain_imm(src2) || !sv_read_const32(ir, src2, &k))
      return 0;
    /* an unsigned divisor >= 2^31 is above every non-negative x */
    if (!(k > hi || (k < 0 && (op == TCCIR_OP_UMOD || op == TCCIR_OP_UDIV))))
      return 0;
  }
  else
  {
    s->cur_cmp = -1;   /* no compare is being decided */
    if (!(sv_operand_range(s, src2, &klo, &khi) && klo > hi) && !sv_rel_holds(s, s->block, src1, src2, VRP_TOK_LT) &&
        sv_sym_verdict(s, src1, src2, VRP_TOK_LT) != 1)
      return 0;
  }
  if (op == TCCIR_OP_IMOD || op == TCCIR_OP_UMOD)
    sv_rewrite_to_copy(ctx, idx, src1);
  else
    sv_rewrite_to_copy(ctx, idx, irop_make_imm32(-1, 0, IROP_BTYPE_INT32));
  return 1;
}

/* LP64 int -> long, `(ZEXT x << 32) >> 32`, of a non-negative x is the ZEXT itself. */
static int sv_try_fold_sext64(IRSSAOptCtx *ctx, SVState *s, int idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[idx];
  if (q->op != TCCIR_OP_SAR || tcc_ir_barrel_shift_at(ir, q))
    return 0;
  IROperand dest = tcc_ir_op_get_dest(ir, q), src1 = tcc_ir_op_get_src1(ir, q), src2 = tcc_ir_op_get_src2(ir, q);
  if (dest.is_lval || dest.btype != IROP_BTYPE_INT64 || src1.btype != IROP_BTYPE_INT64 ||
      !irop_is_plain_imm(src2) || irop_get_imm64_ex(ir, src2) != 32 || sv_value_vr(s, src1) < 0)
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, irop_get_vreg(src1));
  if (!vi || vi->def_instr < 0)
    return 0;
  IRQuadCompact *sq = &ir->compact_instructions[vi->def_instr];
  if (sq->op != TCCIR_OP_SHL || tcc_ir_barrel_shift_at(ir, sq))
    return 0;
  IROperand y = tcc_ir_op_get_src1(ir, sq), amt = tcc_ir_op_get_src2(ir, sq);
  if (y.btype != IROP_BTYPE_INT64 || !irop_is_plain_imm(amt) || irop_get_imm64_ex(ir, amt) != 32 ||
      sv_value_vr(s, y) < 0)
    return 0;
  IRSSAVregInfo *yi = ssa_opt_vinfo(ctx, irop_get_vreg(y));
  if (!yi || yi->def_instr < 0 || ir->compact_instructions[yi->def_instr].op != TCCIR_OP_ZEXT)
    return 0;
  int ys = sv_slot(s, irop_get_vreg(y));
  if (ys < 0 || !s->ranges[ys].valid || s->ranges[ys].lo < 0)
    return 0;
  sv_rewrite_to_copy(ctx, idx, y);
  return 1;
}

/* `x <tok> c` for a 64-bit x whose range is non-negative int32 and any 64-bit
 * constant c: on [0, INT32_MAX] signed and unsigned order agree, so the
 * endpoints decide it exactly.  1 always, 0 never, -1 unknown. */
static int sv_range_verdict64(int64_t lo, int64_t hi, int64_t c, int tok)
{
  if (lo < 0)
    return -1;
  uint64_t ulo = (uint64_t)lo, uhi = (uint64_t)hi, uc = (uint64_t)c;
  switch (tok)
  {
  case VRP_TOK_EQ: return (c < lo || c > hi) ? 0 : (lo == hi ? 1 : -1);
  case VRP_TOK_NE: return (c < lo || c > hi) ? 1 : (lo == hi ? 0 : -1);
  case VRP_TOK_LT: return hi < c ? 1 : lo >= c ? 0 : -1;
  case VRP_TOK_LE: return hi <= c ? 1 : lo > c ? 0 : -1;
  case VRP_TOK_GT: return lo > c ? 1 : hi <= c ? 0 : -1;
  case VRP_TOK_GE: return lo >= c ? 1 : hi < c ? 0 : -1;
  case VRP_TOK_ULT: return uhi < uc ? 1 : ulo >= uc ? 0 : -1;
  case VRP_TOK_ULE: return uhi <= uc ? 1 : ulo > uc ? 0 : -1;
  case VRP_TOK_UGT: return ulo > uc ? 1 : uhi <= uc ? 0 : -1;
  case VRP_TOK_UGE: return ulo >= uc ? 1 : uhi < uc ? 0 : -1;
  default: return -1;
  }
}

/* ------------------------------------------------------------------- branch folds */

/* Commit a verdict to a CMP+JUMPIF: 1 -> JUMP, 0 -> both NOP; drops the dead edge's phi operands. */
static void sv_commit_jumpif(IRSSAOptCtx *ctx, int cmp_idx, int jmp_idx, int verdict)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  IRQuadCompact *jq = &ir->compact_instructions[jmp_idx];
  IROperand jdst = tcc_ir_op_get_dest(ir, jq);
  int target_block, ft_block;
  sv_jumpif_edges(ctx, jmp_idx, &target_block, &ft_block);
  int src_block = cfg->instr_to_block[jmp_idx];

  cq->op = TCCIR_OP_NOP;
  if (verdict == 1)
  {
    jq->op = TCCIR_OP_JUMP;
    tcc_ir_set_dest(ir, jmp_idx, jdst);
    if (ft_block >= 0 && ft_block != target_block)   /* drop the phi edge on the dead fall-through */
      ssa_drop_phi_edge(ctx, src_block, ft_block);
  }
  else
  {
    jq->op = TCCIR_OP_NOP;
    if (target_block >= 0)   /* drop the phi edge on the dead target */
      ssa_drop_phi_edge(ctx, src_block, target_block);
  }
}

/* Drop a folded CMP's use of one operand vreg from that vreg's use list. */
static void sv_drop_cmp_use(IRSSAOptCtx *ctx, int32_t vr, int cmp_idx)
{
  if (vr < 0)
    return;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (vi)
    ssa_opt_remove_use_instr(vi, cmp_idx);
}

/* Whether the instruction after idx (skipping NOPs) reads the same flag state: folding the
 * compare away would leave it consuming garbage flags (see ssa_fold_test_zero's chain fold). */
static int sv_next_reads_flags(TCCIRState *ir, int idx)
{
  int n = ir->next_instruction_index;
  int k = ir_skip_nops_forward(ir, idx + 1, n);
  if (k >= n)
    return 0;
  int op = ir->compact_instructions[k].op;
  return op == TCCIR_OP_SETIF || op == TCCIR_OP_SELECT || op == TCCIR_OP_JUMPIF;
}

/* Verdict for the CMP/TEST_ZERO at cmp_idx under tok: 1 always, 0 never, -1 unknown.
 * Fills *cmp for use-list upkeep; *b_vr is the rhs vreg when the rhs is a register. */
static int sv_cmp_verdict(SVState *s, int cmp_idx, int tok, SVCmp *cmp, int32_t *b_vr)
{
  TCCIRState *ir = s->ctx->ir;
  *b_vr = -1;
  cmp->xvr = -1;
  if (tok < 0)
    return -1;
  /* Deciding the compare must not delete the reads it is made of: a volatile access is
   * mandated however decidable the comparison is (`x >=u 0` still reads x). */
  if (tcc_ir_instr_access_is_volatile(ir, &ir->compact_instructions[cmp_idx]))
    return -1;
  /* A deref/sym x yields slot = -1 (the base vreg's range describes the wrong value), which
   * disables only the range fold; the tautology-vs-0 path below holds for any value. */
  {
    int v64 = sv64_cmp_verdict(s, cmp_idx, tok, cmp, b_vr);
    if (v64 != -2)
      return v64;
  }
  if (sv_read_cmp(s, cmp_idx, cmp))
  {
    if (cmp->swapped && (tok = vrp_swap_cmp_tok(tok)) < 0)
      return -1;
    int verdict = -1;
    if (irop_get_imm64_ex(ir, cmp->c_op) == 0)   /* tautology vs 0, no range needed */
    {
      if (tok == VRP_TOK_UGE) verdict = 1;
      else if (tok == VRP_TOK_ULT) verdict = 0;
    }
    /* ... and vs the other ends of the 32-bit compare: nothing is above
     * 0xFFFFFFFF unsigned, below INT32_MIN or above INT32_MAX signed.  zig.h
     * checks every __builtin_*_overflow result against zig_minInt/zig_maxInt
     * of its width, which inlining makes exactly these at full width. */
    if (verdict < 0 && cmp->c_ok && cmp->x.btype != IROP_BTYPE_INT64)
    {
      if (cmp->c == -1 && (tok == VRP_TOK_UGT || tok == VRP_TOK_ULE))
        verdict = tok == VRP_TOK_ULE;
      else if (cmp->c == INT32_MIN && (tok == VRP_TOK_LT || tok == VRP_TOK_GE))
        verdict = tok == VRP_TOK_GE;
      else if (cmp->c == INT32_MAX && (tok == VRP_TOK_GT || tok == VRP_TOK_LE))
        verdict = tok == VRP_TOK_LE;
    }
    if (verdict < 0 && cmp->slot >= 0 && s->ranges[cmp->slot].nz && cmp->c_ok && cmp->c == 0 &&
        cmp->x.btype == IROP_BTYPE_INT32)
    {
      if (tok == VRP_TOK_EQ || tok == VRP_TOK_ULE)
        verdict = 0;
      else if (tok == VRP_TOK_NE || tok == VRP_TOK_UGT)
        verdict = 1;
    }
    if (verdict < 0 && cmp->slot >= 0 && s->ranges[cmp->slot].valid && cmp->c_ok)
      verdict = sv_range_verdict(s->ranges[cmp->slot].lo, s->ranges[cmp->slot].hi, cmp->c, tok);
    if (verdict < 0 && cmp->slot >= 0 && s->ranges[cmp->slot].valid && !cmp->c_ok &&
        cmp->x.btype == IROP_BTYPE_INT64 && cmp->c_op.btype == IROP_BTYPE_INT64 && !irop_is_sym(cmp->c_op))
      verdict = sv_range_verdict64(s->ranges[cmp->slot].lo, s->ranges[cmp->slot].hi,
                                   irop_get_imm64_ex(ir, cmp->c_op), tok);
    /* A phi whose operands all exclude c decides `x == c` even when the interval hull cannot. */
    if (verdict < 0 && cmp->c_ok && (tok == VRP_TOK_EQ || tok == VRP_TOK_NE))
    {
      IRPhiNode *phi = sv_phi_for(s, cmp->xvr);
      if (phi && !sv_phi_is_loop_phi(s, phi, cmp->xvr) &&
          sv_phi_excludes_const(s, phi, cmp->c))
        verdict = (tok == VRP_TOK_NE) ? 1 : 0;
    }
    return verdict;
  }
  /* Register rhs: decide from the two operands' intervals. */
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  s->cur_cmp = cmp_idx;
  if (cq->op != TCCIR_OP_CMP)
    return -1;
  /* Same barrel-shift bail as sv_read_cmp: b's range would describe the
   * UNshifted register. */
  if (tcc_ir_barrel_shift_at(ir, cq))
    return -1;
  IROperand a = tcc_ir_op_get_src1(ir, cq), b = tcc_ir_op_get_src2(ir, cq);
  int64_t alo, ahi, blo, bhi;
  int verdict = -1;
  if (sv_operand_range(s, a, &alo, &ahi) && sv_operand_range(s, b, &blo, &bhi))
    verdict = sv_range_verdict2(alo, ahi, blo, bhi, tok);
  if (verdict < 0 && sv_rel_holds(s, s->block, a, b, tok))
    verdict = 1;
  else if (verdict < 0 && vrp_negate_cmp_tok(tok) >= 0 && sv_rel_holds(s, s->block, a, b, vrp_negate_cmp_tok(tok)))
    verdict = 0;
  if (verdict < 0)
    verdict = sv_sym_verdict(s, a, b, tok);
  if (verdict >= 0)
  {
    cmp->xvr = irop_get_vreg(a);
    *b_vr = irop_get_vreg(b);
  }
  return verdict;
}

/* Fold CMP x,rhs / TEST_ZERO x ; JUMPIF: -> unconditional JUMP (taken) or NOP,NOP (never). */
static int sv_try_fold_jumpif(IRSSAOptCtx *ctx, SVState *s, int cmp_idx, int jmp_idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *jq = &ir->compact_instructions[jmp_idx];
  int tok = (int)tcc_ir_op_src1_imm(ir, jq);

  SVCmp cmp;
  int32_t b_vr;
  int verdict = sv_cmp_verdict(s, cmp_idx, tok, &cmp, &b_vr);
  if (verdict < 0 || sv_next_reads_flags(ir, jmp_idx))
    return 0;

  sv_commit_jumpif(ctx, cmp_idx, jmp_idx, verdict);
  sv_drop_cmp_use(ctx, cmp.xvr, cmp_idx);
  sv_drop_cmp_use(ctx, b_vr, cmp_idx);
  return 1;
}

/* Two CMP operands denote the identical value: same vreg and same addressing flags. */
static int sv_same_operand(IROperand x, IROperand y)
{
  int32_t vx = irop_get_vreg(x);
  return vx >= 0 && vx == irop_get_vreg(y) && x.is_lval == y.is_lval && irop_is_sym(x) == irop_is_sym(y) &&
         irop_is_llocal(x) == irop_is_llocal(y) && irop_is_local(x) == irop_is_local(y);
}

/* Fold B's leading `CMP a,b ; JUMPIF c2` when its idom-pred ends in `CMP a,b ; JUMPIF c1` and
 * !c1 decides c2.  Leading-CMP only, so the operands cannot have been redefined since entry. */
static int sv_try_fold_regreg(IRSSAOptCtx *ctx, int block, int cmp_idx, int jmp_idx)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  IRBasicBlock *bb = &cfg->blocks[block];
  if (bb->num_preds != 1 || bb->preds[0] != bb->idom)
    return 0;
  if (sv_first_real(ir, bb->start_idx, bb->end_idx) != cmp_idx)
    return 0;

  /* Only the pred's JUMPIF runs between the two CMPs — no store — so even non-volatile lval
   * operands hold identical values at both, provided the full operand identity (vreg + flags)
   * matches. */
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  IROperand a_op = tcc_ir_op_get_src1(ir, cq), b_op = tcc_ir_op_get_src2(ir, cq);
  int32_t a = irop_get_vreg(a_op);
  int32_t b = irop_get_vreg(b_op);
  if (a < 0 || b < 0)
    return 0;

  IRBasicBlock *pb = &cfg->blocks[bb->preds[0]];
  int pterm = sv_last_real(ir, pb->start_idx, pb->end_idx);
  if (pterm < 0 || ir->compact_instructions[pterm].op != TCCIR_OP_JUMPIF)
    return 0;
  int pcmp = sv_last_real(ir, pb->start_idx, pterm);
  if (pcmp < 0 || ir->compact_instructions[pcmp].op != TCCIR_OP_CMP)
    return 0;
  IRQuadCompact *pcq = &ir->compact_instructions[pcmp];
  IROperand pa_op = tcc_ir_op_get_src1(ir, pcq), pb_op = tcc_ir_op_get_src2(ir, pcq);

  /* Each volatile read is a separate mandated access, so the second CMP does not repeat the
   * first one's value, and folding it would delete the second read. */
  if (tcc_ir_instr_access_is_volatile(ir, cq) || tcc_ir_instr_access_is_volatile(ir, pcq))
    return 0;
  /* A CMP's fused barrel shift lives in the side table, not in its operands. */
  if (tcc_ir_barrel_shift_at(ir, cq) || tcc_ir_barrel_shift_at(ir, pcq))
    return 0;

  int eff = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, &ir->compact_instructions[jmp_idx]));
  if (sv_same_operand(a_op, pa_op) && sv_same_operand(b_op, pb_op))
    ;                               /* same operand order: eff = c2 unchanged */
  else if (sv_same_operand(a_op, pb_op) && sv_same_operand(b_op, pa_op))
    eff = vrp_swap_cmp_tok(eff);     /* operands swapped */
  else
    return 0;
  if (eff < 0)
    return 0;

  /* Only the fall-through edge carries !c1; bail on the taken edge or if it is ambiguous. */
  IRQuadCompact *pjq = &ir->compact_instructions[pterm];
  int target_block, ft_block;
  sv_jumpif_edges(ctx, pterm, &target_block, &ft_block);
  if (block != ft_block || block == target_block)
    return 0;

  int known = vrp_negate_cmp_tok((int)tcc_ir_op_src1_imm(ir, pjq));
  if (known < 0)
    return 0;

  int verdict = -1;
  if (vrp_cmp_implies(known, eff))
    verdict = 1;
  else if (vrp_cmp_implies(known, vrp_negate_cmp_tok(eff)))
    verdict = 0;
  if (verdict < 0)
    return 0;

  sv_commit_jumpif(ctx, cmp_idx, jmp_idx, verdict);
  sv_drop_cmp_use(ctx, a, cmp_idx);
  sv_drop_cmp_use(ctx, b, cmp_idx);
  return 1;
}

/* Fold CMP/TEST_ZERO ; SETIF: rewrite SETIF to ASSIGN of the constant verdict. */
static int sv_try_fold_setif(IRSSAOptCtx *ctx, SVState *s, int cmp_idx, int set_idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  IRQuadCompact *sq = &ir->compact_instructions[set_idx];
  int tok = (int)tcc_ir_op_src1_imm(ir, sq);

  SVCmp cmp;
  int32_t b_vr;
  int v = sv_cmp_verdict(s, cmp_idx, tok, &cmp, &b_vr);
  if (v < 0 || sv_next_reads_flags(ir, set_idx))
    return 0;

  IROperand set_dest = tcc_ir_op_get_dest(ir, sq);
  cq->op = TCCIR_OP_NOP;
  sq->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1_imm32(ir, set_idx, v, IROP_BTYPE_INT32);
  tcc_ir_op_set_dest(ir, sq, set_dest);

  sv_drop_cmp_use(ctx, cmp.xvr, cmp_idx);
  sv_drop_cmp_use(ctx, b_vr, cmp_idx);
  return 1;
}

/* min/max: `CMP a,b ; SELECT` whose arms are a and b.  With a <= b known -- not strictly -- the select
 * yields the arm it picks when a < b: on a == b both arms hold the same value.  Returns the condition
 * value that picks that arm (1: src1), or -1. */
static int sv_minmax_arm(SVState *s, int cmp_idx, int sel_idx, int tok, SVCmp *cmp, int32_t *b_vr)
{
  TCCIRState *ir = s->ctx->ir;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx], *sq = &ir->compact_instructions[sel_idx];
  if (cq->op != TCCIR_OP_CMP || tok < 0 || tcc_ir_barrel_shift_at(ir, cq) || tcc_ir_barrel_shift_at(ir, sq) ||
      tcc_ir_instr_access_is_volatile(ir, cq))
    return -1;
  IROperand ao = tcc_ir_op_get_src1(ir, cq), bo = tcc_ir_op_get_src2(ir, cq);
  int32_t a = sv_value_vr(s, ao), b = sv_value_vr(s, bo);
  int32_t u = sv_value_vr(s, tcc_ir_op_get_src1(ir, sq)), w = sv_value_vr(s, tcc_ir_op_get_src2(ir, sq));
  if (a < 0 || b < 0 || a == b || ao.btype != IROP_BTYPE_INT32 || bo.btype != IROP_BTYPE_INT32 ||
      !((u == a && w == b) || (u == b && w == a)))
    return -1;
  int uns = tok == VRP_TOK_ULT || tok == VRP_TOK_ULE || tok == VRP_TOK_UGT || tok == VRP_TOK_UGE;
  int64_t alo, ahi, blo, bhi;
  int ra = sv_operand_range(s, ao, &alo, &ahi), rb = sv_operand_range(s, bo, &blo, &bhi);
  int nonneg = ra && rb && alo >= 0 && blo >= 0;
  int le_ab, le_ba;
  if (uns && !nonneg)
  {
    le_ab = sv_rel_holds(s, s->block, ao, bo, VRP_TOK_ULE);
    le_ba = !le_ab && sv_rel_holds(s, s->block, bo, ao, VRP_TOK_ULE);
  }
  else
  {
    le_ab = (ra && rb && ahi <= blo) || sv_rel_holds(s, s->block, ao, bo, VRP_TOK_LE) || sv_sym_query(s, a, b, 0, s->block);
    le_ba = !le_ab && ((ra && rb && bhi <= alo) || sv_rel_holds(s, s->block, bo, ao, VRP_TOK_LE) ||
                       sv_sym_query(s, b, a, 0, s->block));
  }
  if (!le_ab && !le_ba)
    return -1;
  /* the condition on a strict a < b (or b < a): two non-negative stand-ins read the same either way */
  int v = le_ab ? evaluate_compare_condition(0, 1, tok) : evaluate_compare_condition(1, 0, tok);
  if (v < 0)
    return -1;
  cmp->xvr = a;
  *b_vr = b;
  return v;
}

/* Fold CMP/TEST_ZERO ; SELECT then,else [cond]: rewrite to `dest <- chosen arm`. */
static int sv_try_fold_select(IRSSAOptCtx *ctx, SVState *s, int cmp_idx, int sel_idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  IRQuadCompact *sq = &ir->compact_instructions[sel_idx];
  int tok = (int)tcc_ir_op_cond_imm(ir, sq);

  SVCmp cmp;
  int32_t b_vr;
  int v = sv_cmp_verdict(s, cmp_idx, tok, &cmp, &b_vr);
  if (v < 0)
    v = sv_minmax_arm(s, cmp_idx, sel_idx, tok, &cmp, &b_vr);
  if (v < 0 || sv_next_reads_flags(ir, sel_idx))
    return 0;

  IROperand chosen = tcc_ir_op_get_src1_or_2(ir, sq, !v);
  IROperand dropped = tcc_ir_op_get_src1_or_2(ir, sq, v);
  IROperand sel_dest = tcc_ir_op_get_dest(ir, sq);
  cq->op = TCCIR_OP_NOP;
  sq->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1(ir, sel_idx, chosen);
  tcc_ir_op_set_dest(ir, sq, sel_dest);

  sv_drop_cmp_use(ctx, cmp.xvr, cmp_idx);
  sv_drop_cmp_use(ctx, b_vr, cmp_idx);
  sv_drop_cmp_use(ctx, irop_get_vreg(dropped), sel_idx);   /* the unchosen arm is no longer read */
  return 1;
}

/* --------------------------------------------------------------- domwalk hooks */

/* An edge of `T <- x AND #k ; T ==/!= 0` (CMP T,#0 or TEST_ZERO T) bounds x.
 * 32-bit x: when k reaches x's sign bit m (the top bit of k, with x in [-2^m, 2^m-1];
 * m = 31 always qualifies), `== 0` clears the sign and every bit of k, so x is in
 * [0, ~k & (2^m-1)]; `!= 0` with k == 2^m sets it, x in [-2^m,-1].
 * 64-bit x has no range, only a sign: `== 0` with bit 63 in k is x >= 0, `!= 0` with
 * k == bit 63 alone is x < 0. */
static void sv_enter_and_test(SVState *s, int cmp_idx, int eff_tok)
{
  if (eff_tok != VRP_TOK_EQ && eff_tok != VRP_TOK_NE)
    return;
  TCCIRState *ir = s->ctx->ir;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  if (tcc_ir_barrel_shift_at(ir, cq))
    return;
  IROperand t = tcc_ir_op_get_src1(ir, cq);
  if (cq->op == TCCIR_OP_CMP)
  {
    IROperand c = tcc_ir_op_get_src2(ir, cq);
    if (!irop_is_plain_imm(c) || irop_get_imm64_ex(ir, c) != 0)
      return;
  }
  int32_t tvr = irop_get_vreg(t);
  int is64 = t.btype == IROP_BTYPE_INT64;
  if (t.is_lval || irop_is_sym(t) || (t.btype != IROP_BTYPE_INT32 && !is64) ||
      tvr < 0 || TCCIR_DECODE_VREG_TYPE(tvr) != TCCIR_VREG_TYPE_TEMP)
    return;
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, tvr);
  if (!vi || vi->def_instr < 0 || ssa_opt_def_total(vi) != 1)
    return;
  IRQuadCompact *dq = &ir->compact_instructions[vi->def_instr];
  if (dq->op != TCCIR_OP_AND || tcc_ir_barrel_shift_at(ir, dq))
    return;
  IROperand x = tcc_ir_op_get_src1(ir, dq), kop = tcc_ir_op_get_src2(ir, dq);
  if (x.btype != t.btype || tcc_ir_op_get_dest(ir, dq).btype != t.btype || !irop_is_plain_imm(kop))
    return;
  int xslot = sv_operand_slot(s, x);
  if (xslot < 0)
    return;
  if (is64)
  {
    uint64_t uk = (uint64_t)irop_get_imm64_ex(ir, kop), sign = (uint64_t)1 << 63;
    sv64_enter_and_test(s, sv64_operand_slot(s, x), uk, eff_tok);
    if (eff_tok == VRP_TOK_EQ && (uk & sign))
      sv_set_sign64(s, xslot, 1);
    else if (eff_tok == VRP_TOK_NE && uk == sign)
      sv_set_sign64(s, xslot, -1);
    return;
  }
  int64_t k;
  if (!sv_read_const32(ir, kop, &k) || k == 0)
    return;
  /* and64_narrow can narrow the AND operand to INT32 while keeping the 64-bit vreg.
   * A 32-bit range derived from the low word must not be written to a 64-bit slot. */
  {
    IRLiveInterval *xli = tcc_ir_vreg_live_interval(ir, irop_get_vreg(x));
    if (xli && xli->is_llong)
      return;
  }
  int64_t xlo = INT32_MIN, xhi = INT32_MAX;
  if (s->ranges[xslot].valid)
  {
    xlo = s->ranges[xslot].lo;
    xhi = s->ranges[xslot].hi;
  }
  uint32_t uk = (uint32_t)k;
  int m = 31;
  while (!(uk >> m))
    m--;
  int64_t sign = (int64_t)1 << m;
  if (xlo < -sign || xhi > sign - 1)
    return;   /* bit m is not x's sign: x & k says nothing interval-shaped */
  if (eff_tok == VRP_TOK_EQ)
    sv_set_intersect(s, xslot, 0, (int64_t)(~uk & (uint32_t)(sign - 1)));
  else if (uk == (uint32_t)sign)
    sv_set_intersect(s, xslot, -sign, -1);
}

/* `a tok b` holds here between two registers: each side's range bounds the other's.  `i < n` puts
 * i under n's upper bound and n above i's lower bound; an unsigned order does the same over
 * non-negative ranges (a <u b with b in [0, bhi] puts a in [0, bhi - 1]). */
static void sv_refine_pair(SVState *s, IROperand ao, IROperand bo, int tok)
{
  if (ao.btype != IROP_BTYPE_INT32 || bo.btype != IROP_BTYPE_INT32)
    return;
  if (tok == VRP_TOK_GT || tok == VRP_TOK_GE || tok == VRP_TOK_UGT || tok == VRP_TOK_UGE)
  {
    IROperand t = ao;
    ao = bo;
    bo = t;
    tok = vrp_swap_cmp_tok(tok);
  }
  int as = sv_operand_slot(s, ao), bs = sv_operand_slot(s, bo);
  int64_t alo, ahi, blo, bhi;
  int ha = sv_operand_range(s, ao, &alo, &ahi), hb = sv_operand_range(s, bo, &blo, &bhi);
  int d = tok == VRP_TOK_LT || tok == VRP_TOK_ULT;
  switch (tok)
  {
  case VRP_TOK_LT:
  case VRP_TOK_LE:
    if (as >= 0 && hb && bhi - d >= (int64_t)INT32_MIN)
      sv_set_intersect(s, as, INT32_MIN, bhi - d);
    if (bs >= 0 && ha && alo + d <= (int64_t)INT32_MAX)
      sv_set_intersect(s, bs, alo + d, INT32_MAX);
    break;
  case VRP_TOK_ULT:
  case VRP_TOK_ULE:
    /* b in [0, bhi] bounds a's unsigned value, so a is non-negative too; b's own lower bound needs b
     * known non-negative (a large unsigned b reads negative). */
    if (as >= 0 && hb && blo >= 0 && bhi - d >= 0)
      sv_set_intersect(s, as, 0, bhi - d);
    if (bs >= 0 && hb && blo >= 0 && ha && alo >= 0 && alo + d > blo)
      sv_set_intersect(s, bs, alo + d, bhi);
    break;
  case VRP_TOK_EQ:
    if (as >= 0 && hb)
      sv_set_intersect(s, as, blo, bhi);
    if (bs >= 0 && ha)
      sv_set_intersect(s, bs, alo, ahi);
    break;
  }
}

/* On entering a block whose sole predecessor is its immediate dominator, refine the
 * compared value's range by the edge condition (taken edge if this is the jump target). */
/* Refine the ranges in scope by the condition on the edge pred -> block, when pred ends in
 * a compare and a JUMPIF that reaches block on exactly one of its two edges. */
static void sv_apply_edge(SVState *s, int pred, int block)
{
  IRSSAOptCtx *ctx = s->ctx;
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  IRBasicBlock *pb = &cfg->blocks[pred];
  int term = sv_last_real(ir, pb->start_idx, pb->end_idx);
  if (term < 0)
    return;
  IRQuadCompact *jq = &ir->compact_instructions[term];
  if (jq->op != TCCIR_OP_JUMPIF)
    return;
  int cmp_idx = sv_last_real(ir, pb->start_idx, term);
  if (cmp_idx < 0)
    return;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  if (cq->op != TCCIR_OP_CMP && cq->op != TCCIR_OP_TEST_ZERO)
    return;

  int tok = (int)tcc_ir_op_src1_imm(ir, jq);

  /* A target past the last instruction is the function exit: this block is then unambiguously
   * the fall-through, which is what we refine on. */
  int target_block, ft_block;
  sv_jumpif_edges(ctx, term, &target_block, &ft_block);

  int is_target = (block == target_block);
  int is_ft = (block == ft_block);
  if (is_target == is_ft)   /* ambiguous (both/neither): no sound edge fact */
    return;

  int eff_tok = is_target ? tok : vrp_negate_cmp_tok(tok);
  if (eff_tok < 0)
    return;
  sv_enter_and_test(s, cmp_idx, eff_tok);
  sv64_enter_cmp(s, cmp_idx, eff_tok);
  if (cq->op == TCCIR_OP_CMP && !tcc_ir_barrel_shift_at(ir, cq) && !tcc_ir_instr_access_is_volatile(ir, cq) &&
      !irop_is_immediate(tcc_ir_op_get_src1(ir, cq)) && !irop_is_immediate(tcc_ir_op_get_src2(ir, cq)))
  {
    sv_refine_pair(s, tcc_ir_op_get_src1(ir, cq), tcc_ir_op_get_src2(ir, cq), eff_tok);
    return;
  }

  SVCmp cmp;
  if (!sv_read_cmp(s, cmp_idx, &cmp) || !cmp.c_ok)
    return;
  /* `CMP #c,x`: the token reads (c, x); swapping commutes with the edge negation above. */
  if (cmp.swapped && (eff_tok = vrp_swap_cmp_tok(eff_tok)) < 0)
    return;
  int64_t lo, hi;
  if (!sv_interval_for(eff_tok, cmp.c, &lo, &hi))
  {
    /* `x != 0`, `x >u c`, `x >=u c` (c != 0): x is non-zero.  Word compares
     * only: a narrow read of the same value could still be zero. */
    if (cmp.slot >= 0 && cmp.x.btype == IROP_BTYPE_INT32 &&
        ((eff_tok == VRP_TOK_NE && cmp.c == 0) || eff_tok == VRP_TOK_UGT ||
         (eff_tok == VRP_TOK_UGE && cmp.c != 0)))
      sv_set_nonzero(s, cmp.slot);
    /* No representable interval: still trim an in-scope range at its boundary. */
    if (cmp.slot < 0 || !s->ranges[cmp.slot].valid)
      return;
    int64_t rlo = s->ranges[cmp.slot].lo, rhi = s->ranges[cmp.slot].hi;
    if (eff_tok == VRP_TOK_NE && rlo < rhi)
    {
      if (cmp.c == rlo)
        sv_set(s, cmp.slot, rlo + 1, rhi);
      else if (cmp.c == rhi)
        sv_set(s, cmp.slot, rlo, rhi - 1);
    }
    else if ((eff_tok == VRP_TOK_UGE || eff_tok == VRP_TOK_UGT) && cmp.c >= 0 && rlo >= 0)
    {
      int64_t nlo = cmp.c + (eff_tok == VRP_TOK_UGT);   /* non-negative range: unsigned = signed */
      if (nlo > rlo && nlo <= rhi)
        sv_set(s, cmp.slot, nlo, rhi);
    }
    return;
  }

  if (cmp.slot >= 0)
  {
    int64_t rlo = lo, rhi = hi;
    if (s->ranges[cmp.slot].valid)   /* intersect with the range already in scope */
    {
      if (s->ranges[cmp.slot].lo > rlo) rlo = s->ranges[cmp.slot].lo;
      if (s->ranges[cmp.slot].hi < rhi) rhi = s->ranges[cmp.slot].hi;
    }
    if (rlo <= rhi)
      sv_set(s, cmp.slot, rlo, rhi);
  }

  /* A singleton edge fact pins the compared value; push that equality back through a phi. */
  if (lo == hi && cmp.slot >= 0)
  {
    IRPhiNode *phi = sv_phi_for(s, cmp.xvr);
    if (phi && !sv_phi_is_loop_phi(s, phi, cmp.xvr))
      sv_backprop_phi_eq(s, phi, lo);
  }
}

static int sv_enter(IRSSAOptCtx *ctx, int block, void *state)
{
  SVState *s = state;
  IRBasicBlock *bb = &ctx->cfg->blocks[block];
  /* A self-loop pred is circular: the block is also reached from entry, so its own
   * back-edge condition never holds unconditionally on arrival. */
  if (bb->num_preds == 1 && bb->preds[0] == bb->idom && bb->preds[0] != block)
    sv_apply_edge(s, bb->preds[0], block);
  return 0;
}

/* ------------------------------------------------------------ loop-phi induction */

/* Loop-phi bounds by induction: docs/optimizations/value_range_analysis.md. */
typedef struct { int32_t vr; int64_t bound; int dir; } SVHyp;
typedef struct
{
  SVState *s;
  int header;
  int budget;
  int nhyp;
  SVHyp hyp[16];
} SVInd;

static int sv_ind_vr(SVInd *in, int32_t vr, int64_t bound, int dir, int depth);
static int sv_range_on_edge(SVState *s, int32_t v, int pred, int block, int64_t *lo, int64_t *hi);

/* The bound x must keep for x >> k to keep `bound`. */
static int64_t sv_sar_bound(int64_t bound, int k, int dir)
{
  return dir > 0 ? bound * ((int64_t)1 << k) : bound * ((int64_t)1 << k) + ((int64_t)1 << k) - 1;
}

static int sv_ind_imm(int64_t c, int64_t bound, int dir)
{
  return dir > 0 ? c >= bound : c <= bound;
}

/* An operand of an in-loop def: an immediate, or a register value proved recursively. */
static int sv_ind_op(SVInd *in, IROperand op, int64_t bound, int dir, int depth)
{
  int64_t c;
  if (irop_is_immediate(op))
    return irop_is_plain_imm(op) && sv_read_const32(in->s->ctx->ir, op, &c) && sv_ind_imm(c, bound, dir);
  int32_t vr = sv_value_vr(in->s, op);
  return vr >= 0 && op.btype == IROP_BTYPE_INT32 && sv_ind_vr(in, vr, bound, dir, depth);
}

/* src2 as q reads it: a fused SHR #k bounds it to [0, 2^(32-k)-1], a SAR #k scales its bound. */
static int sv_ind_src2(SVInd *in, IRQuadCompact *q, IROperand op, int64_t bound, int dir, int depth)
{
  uint8_t enc = tcc_ir_barrel_shift_at(in->s->ctx->ir, q);
  int amt = enc & 0x1F;
  if (!enc)
    return sv_ind_op(in, op, bound, dir, depth);
  if ((enc >> 5) == 2 && amt >= 1)
    return dir > 0 ? bound <= 0 : bound >= (int64_t)(0xFFFFFFFFu >> amt);
  if ((enc >> 5) == 3)
    return sv_ind_op(in, op, sv_sar_bound(bound, amt, dir), dir, depth);
  return 0;
}

static int sv_ind_def(SVInd *in, IRQuadCompact *q, int block, int64_t bound, int dir, int depth)
{
  SVState *s = in->s;
  TCCIRState *ir = s->ctx->ir;
  IROperand dest = tcc_ir_op_get_dest(ir, q), src1 = tcc_ir_op_get_src1(ir, q), src2 = tcc_ir_op_get_src2(ir, q);
  int64_t c;
  if (tcc_ir_barrel_shift_at(ir, q) && q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB)
    return 0;
  if ((q->op == TCCIR_OP_LOAD_INDEXED || q->op == TCCIR_OP_LOAD_POSTINC) && dest.is_unsigned &&
      (dest.btype == IROP_BTYPE_INT8 || dest.btype == IROP_BTYPE_INT16))
    return dir > 0 ? bound <= 0 : bound >= (dest.btype == IROP_BTYPE_INT8 ? 255 : 65535);
  if (dest.btype != IROP_BTYPE_INT32 || tcc_ir_instr_access_is_volatile(ir, q))
    return 0;
  switch (q->op)
  {
  case TCCIR_OP_ASSIGN:
    return sv_ind_op(in, src1, bound, dir, depth);
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  {
    int sub = q->op == TCCIR_OP_SUB;
    if (!sv_nsw(s, dest, src1, src2))
      return 0;
    if (!tcc_ir_barrel_shift_at(ir, q) && irop_is_plain_imm(src2) && sv_read_const32(ir, src2, &c))
      return sv_ind_op(in, src1, bound - (sub ? -c : c), dir, depth);
    if (!sub && irop_is_plain_imm(src1) && sv_read_const32(ir, src1, &c))
      return sv_ind_src2(in, q, src2, bound - c, dir, depth);
    if (!sub)
      return (sv_ind_op(in, src1, bound, dir, depth) && sv_ind_src2(in, q, src2, 0, dir, depth)) ||
             (sv_ind_src2(in, q, src2, bound, dir, depth) && sv_ind_op(in, src1, 0, dir, depth));
    if (!tcc_ir_barrel_shift_at(ir, q))
    {
      int32_t a = sv_value_vr(s, src1), b = sv_value_vr(s, src2);
      int lt = dir > 0 ? bound == 1 : bound == -1;
      int fits = dir > 0 ? bound <= 1 : bound >= -1;
      if (a >= 0 && b >= 0 && fits &&
          sv_rel_at(s, block, dir > 0 ? b : a, dir > 0 ? a : b, lt ? VRP_TOK_LT : VRP_TOK_LE, IROP_BTYPE_INT32))
        return 1;
    }
    return sv_ind_op(in, src1, bound, dir, depth) && sv_ind_src2(in, q, src2, 0, -dir, depth);
  }
  case TCCIR_OP_AND:
    if (irop_is_plain_imm(src2) && sv_read_const32(ir, src2, &c) && c >= 0)
      return dir > 0 ? bound <= 0 : c <= bound;
    return 0;
  case TCCIR_OP_SHR:
    if (!irop_is_plain_imm(src2) || !sv_read_const32(ir, src2, &c) || c < 1 || c > 31)
      return 0;
    return dir > 0 ? bound <= 0 : bound >= (int64_t)(0xFFFFFFFFu >> c);
  case TCCIR_OP_SAR:
    if (!irop_is_plain_imm(src2) || !sv_read_const32(ir, src2, &c) || c < 0 || c > 31)
      return 0;
    return sv_ind_op(in, src1, sv_sar_bound(bound, (int)c, dir), dir, depth);
  case TCCIR_OP_DIV:
    if (!irop_is_plain_imm(src2) || !sv_read_const32(ir, src2, &c) || c < 1)
      return 0;
    if (dir > 0)
      return sv_ind_op(in, src1, bound * c, dir, depth);
    return sv_ind_op(in, src1, bound >= 0 ? bound * c + c - 1 : bound * c, dir, depth);
  case TCCIR_OP_UBFX:
    return dir > 0 && bound <= 0;
  case TCCIR_OP_LOAD:
    if (!src1.is_lval || irop_is_llocal(src1) || !src1.is_unsigned ||
        (src1.btype != IROP_BTYPE_INT8 && src1.btype != IROP_BTYPE_INT16))
      return 0;
    return dir > 0 ? bound <= 0 : bound >= (src1.btype == IROP_BTYPE_INT8 ? 255 : 65535);
  case TCCIR_OP_SELECT:
    return sv_ind_op(in, src1, bound, dir, depth) && sv_ind_op(in, src2, bound, dir, depth);
  default:
    return 0;
  }
}

/* vr >= bound (dir 1) or vr <= bound (dir -1) for every value it takes in the loop. */
static int sv_ind_vr(SVInd *in, int32_t vr, int64_t bound, int dir, int depth)
{
  SVState *s = in->s;
  if (dir > 0 ? bound <= (int64_t)INT32_MIN : bound >= (int64_t)INT32_MAX)
    return 1;
  /* a bound no int32 meets: false, and the scaling above (sv_sar_bound, DIV)
     always starts from one that fits, so it stays inside int64 */
  if (dir > 0 ? bound > (int64_t)INT32_MAX : bound < (int64_t)INT32_MIN)
    return 0;
  if (--in->budget < 0 || depth > 12)
    return 0;
  int db = sv_def_block(s, vr);
  if (db < 0 || !tcc_ir_cfg_dominates(s->ctx->cfg, in->header, db))
  {
    int64_t lo, hi;
    return sv_resolve_range(s, vr, &lo, &hi) && (dir > 0 ? lo >= bound : hi <= bound);
  }
  for (int i = 0; i < in->nhyp; i++)
    if (in->hyp[i].vr == vr && in->hyp[i].dir == dir)
      return dir > 0 ? in->hyp[i].bound >= bound : in->hyp[i].bound <= bound;
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
  if (!vi)
    return 0;
  if (vi->def_phi_block >= 0)
  {
    IRPhiNode *phi = sv_phi_for(s, vr);
    if (!phi || phi->num_operands <= 0 || phi->btype != IROP_BTYPE_INT32 || in->nhyp >= 16)
      return 0;
    in->hyp[in->nhyp++] = (SVHyp){ vr, bound, dir };
    int ok = 1;
    for (int k = 0; ok && k < phi->num_operands; k++)
      ok = phi->operands[k].vreg >= 0 && sv_value_vr(s, irop_make_vreg(phi->operands[k].vreg, IROP_BTYPE_INT32)) >= 0 &&
           sv_ind_vr(in, phi->operands[k].vreg, bound, dir, depth + 1);
    in->nhyp--;
    return ok;
  }
  if (vi->def_instr < 0)
    return 0;
  int32_t mx, my;
  int st;
  if (sv_midpoint(s, vr, &mx, &my, &st) && sv_ind_vr(in, dir > 0 ? mx : my, dir > 0 ? bound : bound + st, dir, depth + 1))
    return 1;
  return sv_ind_def(in, &s->ctx->ir->compact_instructions[vi->def_instr], db, bound, dir, depth + 1);
}

/* A loop phi's range from its entry values, kept on each side the back edges provably respect. */
static void sv_seed_loop_phi(SVState *s, int block, IRPhiNode *p, int dslot)
{
  IRCFG *cfg = s->ctx->cfg;
  if (p->btype != IROP_BTYPE_INT32 || ssa_opt_def_total(ssa_opt_vinfo(s->ctx, p->dest_vreg)) != 1)
    return;
  int64_t lo = INT64_MAX, hi = INT64_MIN;
  int entries = 0;
  for (int k = 0; k < p->num_operands; k++)
  {
    int pred = p->operands[k].pred_block;
    if (pred < 0 || pred >= cfg->num_blocks)
      return;
    if (tcc_ir_cfg_dominates(cfg, block, pred))
      continue;
    int64_t olo, ohi;
    if (!sv_range_on_edge(s, p->operands[k].vreg, pred, block, &olo, &ohi))
      return;
    lo = olo < lo ? olo : lo;
    hi = ohi > hi ? ohi : hi;
    entries++;
  }
  if (!entries)
    return;
  int64_t bound[2] = { lo, hi };
  int proved[2] = { 0, 0 };
  for (int side = 0; side < 2; side++)
  {
    int dir = side == 0 ? 1 : -1;
    if (dir > 0 ? bound[side] <= (int64_t)INT32_MIN : bound[side] >= (int64_t)INT32_MAX)
      continue;
    SVInd in = { .s = s, .header = block, .budget = 64, .nhyp = 1 };
    in.hyp[0] = (SVHyp){ p->dest_vreg, bound[side], dir };
    int ok = 1;
    for (int k = 0; ok && k < p->num_operands; k++)
      if (tcc_ir_cfg_dominates(cfg, block, p->operands[k].pred_block))
        ok = p->operands[k].vreg >= 0 && sv_ind_vr(&in, p->operands[k].vreg, bound[side], dir, 0);
    proved[side] = ok;
  }
  /* A side the induction missed may still be bounded by every back edge itself: the rotated
   * `for (i = 0; i < 128; i++)` latch tests i + 1 < 128 on its edge, which bounds the next i with no
   * hypothesis.  Each back-edge value's range is re-read on its edge (sv_range_on_edge); values of the
   * loop the walk has not reached contribute nothing but their edge compares. */
  if (!proved[0] || !proved[1])
  {
    int64_t blo = lo, bhi = hi;
    int have[2] = { 1, 1 };
    for (int k = 0; k < p->num_operands && (have[0] || have[1]); k++)
    {
      int pred = p->operands[k].pred_block;
      int64_t olo, ohi;
      if (!tcc_ir_cfg_dominates(cfg, block, pred))
        continue;
      if (!sv_range_on_edge(s, p->operands[k].vreg, pred, block, &olo, &ohi))
      {
        have[0] = have[1] = 0;
        break;
      }
      have[0] &= olo > (int64_t)INT32_MIN;
      have[1] &= ohi < (int64_t)INT32_MAX;
      blo = olo < blo ? olo : blo;
      bhi = ohi > bhi ? ohi : bhi;
    }
    if (!proved[0] && have[0])
      proved[0] = 1, lo = blo;
    if (!proved[1] && have[1])
      proved[1] = 1, hi = bhi;
  }
  if (proved[0] || proved[1])
    sv_set(s, dslot, proved[0] ? lo : INT32_MIN, proved[1] ? hi : INT32_MAX);
}

/* Whether the CMP operand x reads v: the same slot, or the slot v copies (`T <- P0 [LOAD]`). */
static int sv_op_reads(SVState *s, IROperand x, int32_t v)
{
  int xs = sv_operand_slot(s, x);
  if (xs < 0 || irop_is_immediate(x))
    return 0;
  if (xs == sv_slot(s, v))
    return 1;
  int is_const = 0, slot = -1;
  int64_t c;
  return sv_classify_operand(s, v, &is_const, &c, &slot) && !is_const && slot == xs;
}

/* Meet [*lo,*hi] (the range of value v) with what the edge pred->c's compare says about v. */
static void sv_edge_bound(SVState *s, int pred, int c, int32_t v, int64_t *lo, int64_t *hi)
{
  IROperand ao, bo;
  int t;
  int64_t k, ilo, ihi, olo, ohi;
  if (!sv_edge_cmp(s, pred, c, &ao, &bo, &t) || ao.btype != IROP_BTYPE_INT32)
    return;
  if (sv_op_reads(s, bo, v) && !sv_op_reads(s, ao, v))
  {
    IROperand x = ao;
    ao = bo;
    bo = x;
    t = vrp_swap_cmp_tok(t);
  }
  if (t < 0 || !sv_op_reads(s, ao, v))
    return;
  if (irop_is_immediate(bo))
  {
    if (!irop_is_plain_imm(bo) || !sv_read_const32(s->ctx->ir, bo, &k) || !sv_interval_for(t, k, &ilo, &ihi))
      return;
  }
  else if (sv_operand_range(s, bo, &olo, &ohi))
  {
    /* x tok y over y's range (in scope at the merge, so also at pred) */
    ilo = INT32_MIN, ihi = INT32_MAX;
    if (t == VRP_TOK_LT || t == VRP_TOK_LE)
      ihi = ohi - (t == VRP_TOK_LT);
    else if (t == VRP_TOK_GT || t == VRP_TOK_GE)
      ilo = olo + (t == VRP_TOK_GT);
    else if (t == VRP_TOK_EQ)
      ilo = olo, ihi = ohi;
    else if ((t == VRP_TOK_ULT || t == VRP_TOK_ULE) && olo >= 0)
      ilo = 0, ihi = ohi - (t == VRP_TOK_ULT);
    else
      return;
  }
  else
    return;
  if (ilo > *lo) *lo = ilo;
  if (ihi < *hi) *hi = ihi;
}

/* [lo,hi] of v on the edge pred->block while the walk visits block.  The scoped state is block's:
 * its facts were learned on block's dominator path, which pred's path contains, so they hold at pred;
 * the compares on pred's own path below that, and the edge itself, are re-read here (they went out of
 * scope with pred's subtree).  0 when nothing bounds v or the edge is infeasible. */
static int sv_range_on_edge(SVState *s, int32_t v, int pred, int block, int64_t *lo, int64_t *hi)
{
  IRCFG *cfg = s->ctx->cfg;
  int64_t l = INT32_MIN, h = INT32_MAX;
  if (!sv_resolve_range(s, v, &l, &h))
    l = INT32_MIN, h = INT32_MAX;
  if (v >= 0 && sv_slot(s, v) >= 0)
  {
    sv_edge_bound(s, pred, block, v, &l, &h);
    for (int c = pred, steps = 0; c >= 0 && c < cfg->num_blocks && steps < 16 && !tcc_ir_cfg_dominates(cfg, c, block);
         steps++)
    {
      IRBasicBlock *cb = &cfg->blocks[c];
      if (cb->idom == c || cb->idom < 0)
        break;
      if (cb->num_preds == 1 && cb->preds[0] == cb->idom)
        sv_edge_bound(s, cb->idom, c, v, &l, &h);
      c = cb->idom;
    }
  }
  if (l > h || (l == INT32_MIN && h == INT32_MAX))
    return 0;
  *lo = l;
  *hi = h;
  return 1;
}

/* A phi every incoming edge of which compares its operand against one value w live into the block
 * (`i < n` on a rotated loop's guard and on its back edge) keeps that relation at the block: bound it
 * by w's range.  The candidate w comes from the first edge's compare; sv_rel_merge checks the rest. */
static void sv_seed_phi_rel(SVState *s, int block, IRPhiNode *p, int dslot)
{
  IRBasicBlock *bb = &s->ctx->cfg->blocks[block];
  if (p->btype != IROP_BTYPE_INT32 || bb->num_preds < 2 || ssa_opt_def_total(ssa_opt_vinfo(s->ctx, p->dest_vreg)) != 1)
    return;
  int p0 = bb->preds[0];
  int32_t a0 = sv_value_on_edge(s, p->dest_vreg, p0, block);
  IROperand ao, bo;
  int t;
  if (a0 < 0 || !sv_edge_cmp(s, p0, block, &ao, &bo, &t) || ao.btype != IROP_BTYPE_INT32)
    return;
  IROperand wo;
  if (sv_op_is(s, ao, a0))
    wo = bo;
  else if (sv_op_is(s, bo, a0))
    wo = ao, t = vrp_swap_cmp_tok(t);
  else
    return;
  int32_t w = sv_value_vr(s, wo);
  int64_t wlo, whi;
  if (w < 0 || sv_value_on_edge(s, w, p0, block) != w || sv_def_block(s, w) == block ||
      !sv_resolve_range(s, w, &wlo, &whi))
    return;
  static const int wants[][2] = {
    { VRP_TOK_LT, VRP_TOK_LE }, { VRP_TOK_GT, VRP_TOK_GE }, { VRP_TOK_ULT, VRP_TOK_ULE },
  };
  for (int r = 0; r < 3; r++)
    for (int i = 0; i < 2; i++)
    {
      int want = wants[r][i];
      if (!vrp_cmp_implies(t, want) || !sv_rel_merge(s, block, p->dest_vreg, w, want, IROP_BTYPE_INT32))
        continue;
      int d = i == 0;
      if (want == VRP_TOK_LT || want == VRP_TOK_LE)
      {
        if (whi - d >= (int64_t)INT32_MIN)
          sv_set_intersect(s, dslot, INT32_MIN, whi - d);
      }
      else if (want == VRP_TOK_GT || want == VRP_TOK_GE)
      {
        if (wlo + d <= (int64_t)INT32_MAX)
          sv_set_intersect(s, dslot, wlo + d, INT32_MAX);
      }
      else if (wlo >= 0 && whi - d >= 0)
        sv_set_intersect(s, dslot, 0, whi - d);
      i = 2;   /* the strict form holds: the weak one adds nothing */
    }
}

/* Phi dest = hull of its operands; a loop phi by induction (back-edge scoped ranges are stale). */
static void sv_seed_phis(SVState *s, int block)
{
  if (!s->ctx->ssa || !s->ctx->ssa->block_phis)
    return;
  for (IRPhiNode *p = s->ctx->ssa->block_phis[block]; p; p = p->next)
  {
    int dslot = sv_slot(s, p->dest_vreg);
    if (dslot < 0 || s->ranges[dslot].valid || p->num_operands <= 0)
      continue;
    if (sv_phi_is_loop_phi(s, p, p->dest_vreg))
      sv_seed_loop_phi(s, block, p, dslot);
    else
    {
      int64_t lo = INT64_MAX, hi = INT64_MIN;
      int k;
      for (k = 0; k < p->num_operands; k++)
      {
        int64_t olo, ohi, elo, ehi;
        int pred = p->operands[k].pred_block;
        /* two sound views of the operand on its edge (the facts recorded
           when the edge was entered; a query of the edge's compare): keep
           what both allow, or whichever one answered */
        const int have_rec = sv_phi_operand_range(s, p, k, &olo, &ohi);
        const int have_edge = pred >= 0 && pred < s->ctx->cfg->num_blocks &&
                              sv_range_on_edge(s, p->operands[k].vreg, pred, block, &elo, &ehi);
        if (!have_rec && !have_edge)
          break;
        if (!have_rec)
          olo = elo, ohi = ehi;
        else if (have_edge && (elo > olo ? elo : olo) <= (ehi < ohi ? ehi : ohi))
        {
          if (elo > olo)
            olo = elo;
          if (ehi < ohi)
            ohi = ehi;
        }
        if (olo < lo) lo = olo;
        if (ohi > hi) hi = ohi;
      }
      if (k == p->num_operands)
        sv_set(s, dslot, lo, hi);
    }
    sv_seed_phi_rel(s, block, p, dslot);
  }
}

/* ------------------------------------------------------- induction-variable bounds */

static int sv_same_value_d(SVState *s, IROperand x, IROperand y, int depth);
static int sv_def_past_copies(SVState *s, int32_t *vr);

/* Two TEMPs, each defined once by the same pure operation on operands with
 * the same values: one value (a yasc slice's `s.len` is `s >> 32` wherever
 * it is read, each read a TEMP of its own). */
static int sv_same_def(SVState *s, int32_t a, int32_t b, int depth)
{
  TCCIRState *ir = s->ctx->ir;
  if (depth > 4 || a < 0 || b < 0 || TCCIR_DECODE_VREG_TYPE(a) != TCCIR_VREG_TYPE_TEMP ||
      TCCIR_DECODE_VREG_TYPE(b) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  /* through copies first: `T1 <- T0` is T0 */
  sv_def_past_copies(s, &a);
  sv_def_past_copies(s, &b);
  if (a == b)
    return 1;
  if (a < 0 || b < 0 || TCCIR_DECODE_VREG_TYPE(a) != TCCIR_VREG_TYPE_TEMP || TCCIR_DECODE_VREG_TYPE(b) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *va = ssa_opt_vinfo(s->ctx, a), *vb = ssa_opt_vinfo(s->ctx, b);
  if (!va || !vb || va->def_instr < 0 || vb->def_instr < 0 || ssa_opt_def_total(va) != 1 || ssa_opt_def_total(vb) != 1)
    return 0;
  IRQuadCompact *qa = &ir->compact_instructions[va->def_instr], *qb = &ir->compact_instructions[vb->def_instr];
  if (qa->op != qb->op || tcc_ir_barrel_shift_at(ir, qa) || tcc_ir_barrel_shift_at(ir, qb))
    return 0;
  switch (qa->op)
  {
  case TCCIR_OP_ADD: case TCCIR_OP_SUB: case TCCIR_OP_AND: case TCCIR_OP_OR: case TCCIR_OP_XOR:
  case TCCIR_OP_SHL: case TCCIR_OP_SHR: case TCCIR_OP_SAR: case TCCIR_OP_ASSIGN:
    break;
  default:
    return 0;
  }
  IROperand da = tcc_ir_op_get_dest(ir, qa), db = tcc_ir_op_get_dest(ir, qb);
  if (da.btype != db.btype || da.is_unsigned != db.is_unsigned)
    return 0;
  IROperand a1 = tcc_ir_op_get_src1(ir, qa), b1 = tcc_ir_op_get_src1(ir, qb);
  if (a1.is_lval || b1.is_lval || !sv_same_value_d(s, a1, b1, depth + 1))
    return 0;
  if (qa->op == TCCIR_OP_ASSIGN)
    return 1;
  IROperand a2 = tcc_ir_op_get_src2(ir, qa), b2 = tcc_ir_op_get_src2(ir, qb);
  return !a2.is_lval && !b2.is_lval && sv_same_value_d(s, a2, b2, depth + 1);
}

/* Two operands with the same value: one vreg, one constant, or one
   computation (sv_same_def). */
static int sv_same_value_d(SVState *s, IROperand x, IROperand y, int depth)
{
  int64_t xl, xh, yl, yh;
  if (x.btype == IROP_BTYPE_INT64 || y.btype == IROP_BTYPE_INT64)
  {
    /* a 64-bit operand: the same register or the same constant only */
    if (irop_is_immediate(x) && irop_is_immediate(y))
      return irop_get_imm64_ex(s->ctx->ir, x) == irop_get_imm64_ex(s->ctx->ir, y);
    return sv_same_operand(x, y) || (!x.is_lval && !y.is_lval && sv_same_def(s, irop_get_vreg(x), irop_get_vreg(y), depth));
  }
  if (sv_same_operand(x, y))
    return 1;
  /* equal here is not equal in every trip */
  if ((!s->any_trip || (irop_is_immediate(x) && irop_is_immediate(y))) && sv_operand_range(s, x, &xl, &xh) &&
      sv_operand_range(s, y, &yl, &yh) && xl == xh && yl == yh && xl == yl)
    return 1;
  return !x.is_lval && !y.is_lval && !irop_is_immediate(x) && !irop_is_immediate(y) &&
         sv_same_def(s, irop_get_vreg(x), irop_get_vreg(y), depth);
}

static int sv_same_value(SVState *s, IROperand x, IROperand y)
{
  return sv_same_value_d(s, x, y, 0);
}

/* A loop bound Y that is one value through the whole loop at header H: a
 * constant, a never-written PARAM, or a TEMP defined before H. */
static int sv_loop_invariant(SVState *s, IROperand y, int header)
{
  IRCFG *cfg = s->ctx->cfg;
  int32_t vr;
  if (irop_is_immediate(y))
    return irop_is_plain_imm(y);
  if (sv_operand_slot(s, y) < 0)
    return 0;
  vr = irop_get_vreg(y);
  /* a stable VAR's one store may sit inside the loop */
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
  {
    IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
    int b = !vi ? -1 : vi->def_phi_block >= 0 ? vi->def_phi_block
                     : vi->def_instr >= 0 ? cfg->instr_to_block[vi->def_instr] : -1;
    if (b < 0 || b == header || !tcc_ir_cfg_dominates(cfg, b, header))
      return 0;
  }
  return 1;
}

/* The compare that an edge PRED -> BLOCK is taken under, read as `v TOK y`
 * for the value V: 1 and *y, *tok, or 0 when the edge is not conditional on
 * such a compare. */
static int sv_edge_cmp_v(SVState *s, int pred, int block, IROperand v, IROperand *y, int *tok)
{
  TCCIRState *ir = s->ctx->ir;
  IRBasicBlock *pb = &s->ctx->cfg->blocks[pred];
  int target_block, ft_block, t;
  int term = sv_last_real(ir, pb->start_idx, pb->end_idx);
  if (term < 0 || ir->compact_instructions[term].op != TCCIR_OP_JUMPIF)
    return 0;
  int cmp = sv_last_real(ir, pb->start_idx, term);
  IRQuadCompact *cq = cmp >= 0 ? &ir->compact_instructions[cmp] : NULL;
  if (!cq || cq->op != TCCIR_OP_CMP || tcc_ir_barrel_shift_at(ir, cq) ||
      tcc_ir_instr_access_is_volatile(ir, cq))
    return 0;
  sv_jumpif_edges(s->ctx, term, &target_block, &ft_block);
  if (target_block == ft_block)
    return 0;
  t = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[term]);
  if (block == ft_block)
    t = vrp_negate_cmp_tok(t);
  else if (block != target_block)
    return 0;
  IROperand a = tcc_ir_op_get_src1(ir, cq), b = tcc_ir_op_get_src2(ir, cq);
  if (a.btype != IROP_BTYPE_INT32 || b.btype != IROP_BTYPE_INT32)
    return 0;
  if (sv_same_value(s, a, v))
    *y = b;
  else if (sv_same_value(s, b, v))
  {
    *y = a;
    t = vrp_swap_cmp_tok(t);
  }
  else
    return 0;
  *tok = t;
  return t >= 0;
}

/* An induction variable against its loop's own bound.  x = phi(init, next)
 * at the header H, next = x + 1, and each edge into H is taken only under
 * `v < Y` for the value v it brings (init on the way in, next on the back
 * edge; both signed or both unsigned): every x then is below Y, so x + 1
 * never wraps and x only grows from init.  Signed with init >= 0, or
 * unsigned: x <u Y.  Decides the CMP x,Y / CMP x,#K (K >= Y) of a check like
 * -fsanitize=bounds' `i <u n` for `for (i = 0; i < n; i++) a[i]`, a[n]. */
static int sv_try_fold_iv_bound(IRSSAOptCtx *ctx, SVState *s, int cmp_idx, int jmp_idx)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  int tok = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[jmp_idx]);
  if (cq->op != TCCIR_OP_CMP || tok < 0 || tcc_ir_barrel_shift_at(ir, cq) ||
      tcc_ir_instr_access_is_volatile(ir, cq) || sv_next_reads_flags(ir, jmp_idx))
    return 0;
  IROperand x = tcc_ir_op_get_src1(ir, cq), k = tcc_ir_op_get_src2(ir, cq);
  IRPhiNode *phi = NULL;
  for (int side = 0; side < 2 && !phi; side++)
  {
    if (side)
    {
      IROperand t = x;
      x = k;
      k = t;
      tok = vrp_swap_cmp_tok(tok);
      if (tok < 0)
        return 0;
    }
    if (x.btype == IROP_BTYPE_INT32 && !x.is_lval && !irop_is_immediate(x) && irop_get_vreg(x) >= 0 &&
        TCCIR_DECODE_VREG_TYPE(irop_get_vreg(x)) == TCCIR_VREG_TYPE_TEMP)
      phi = sv_phi_for(s, irop_get_vreg(x));
  }
  if (!phi || phi->num_operands != 2 || k.btype != IROP_BTYPE_INT32)
    return 0;
  int32_t xvr = irop_get_vreg(x);
  IRSSAVregInfo *xvi = ssa_opt_vinfo(ctx, xvr);
  if (!xvi || ssa_opt_def_total(xvi) != 1)
    return 0;
  int h = xvi->def_phi_block;
  int back = -1, entry = -1;
  for (int i = 0; i < 2; i++)
  {
    int p = phi->operands[i].pred_block;
    if (p < 0 || p >= cfg->num_blocks)
      return 0;
    if (tcc_ir_cfg_dominates(cfg, h, p))
      back = i;
    else
      entry = i;
  }
  if (back < 0 || entry < 0)
    return 0;

  /* next = x + 1 */
  int32_t nvr = phi->operands[back].vreg;
  IRSSAVregInfo *nvi = nvr >= 0 ? ssa_opt_vinfo(ctx, nvr) : NULL;
  if (!nvi || nvi->def_instr < 0 || ssa_opt_def_total(nvi) != 1)
    return 0;
  IRQuadCompact *nq = &ir->compact_instructions[nvi->def_instr];
  if (nq->op != TCCIR_OP_ADD || tcc_ir_barrel_shift_at(ir, nq))
    return 0;
  IROperand n1 = tcc_ir_op_get_src1(ir, nq), n2 = tcc_ir_op_get_src2(ir, nq), one;
  if (sv_same_operand(n1, x))
    one = n2;
  else if (sv_same_operand(n2, x))
    one = n1;
  else
    return 0;
  int64_t c, lo, hi;
  if (!irop_is_immediate(one) || !irop_is_plain_imm(one) || !sv_read_const32(ir, one, &c) || c != 1)
    return 0;
  IROperand next = tcc_ir_op_get_dest(ir, nq), init;
  init = irop_make_vreg(phi->operands[entry].vreg, IROP_BTYPE_INT32);

  /* the back edge: next < Y */
  IROperand y, y2;
  int btok, etok;
  s->any_trip++;
  int guarded = sv_edge_cmp_v(s, phi->operands[back].pred_block, h, next, &y, &btok);
  s->any_trip--;
  if (!guarded || (btok != VRP_TOK_LT && btok != VRP_TOK_ULT))
    return 0;
  if (!sv_loop_invariant(s, y, h))
    return 0;
  /* the way in: init < Y, compared on the edge or both constants */
  if (sv_edge_cmp_v(s, phi->operands[entry].pred_block, h, init, &y2, &etok))
  {
    if (etok != btok || !sv_same_value(s, y, y2))
      return 0;
  }
  else
  {
    int64_t yl, yh;
    if (!sv_operand_range(s, init, &lo, &hi) || !sv_operand_range(s, y, &yl, &yh) || lo != hi || yl != yh)
      return 0;
    if (btok == VRP_TOK_LT ? !(lo < yl) : !((uint32_t)lo < (uint32_t)yl))
      return 0;
  }
  /* x <u Y: unsigned guards, or signed ones from a non-negative start */
  if (btok == VRP_TOK_LT && (!sv_operand_range(s, init, &lo, &hi) || lo < 0))
    return 0;

  /* the check: x against Y itself, or against a constant at or above a constant Y */
  int verdict = -1;
  int64_t kl, kh, yl, yh;
  int above = sv_same_value(s, k, y) ||
              (sv_operand_range(s, k, &kl, &kh) && sv_operand_range(s, y, &yl, &yh) && kl == kh && yl == yh &&
               (uint32_t)kl >= (uint32_t)yl && kl >= yl);
  if (!above)
    return 0;
  /* signed guards (from a start >= 0) give x <s Y and x <u Y; unsigned ones
     only x <u Y (x = 5, Y = 0x80000000) */
  switch (tok)
  {
  case VRP_TOK_ULT: case VRP_TOK_ULE: case VRP_TOK_NE:
    verdict = 1;
    break;
  case VRP_TOK_UGE: case VRP_TOK_UGT: case VRP_TOK_EQ:
    verdict = 0;
    break;
  case VRP_TOK_LT: case VRP_TOK_LE:
    verdict = btok == VRP_TOK_LT ? 1 : -1;
    break;
  case VRP_TOK_GE: case VRP_TOK_GT:
    verdict = btok == VRP_TOK_LT ? 0 : -1;
    break;
  default:
    return 0;
  }
  if (verdict < 0)
    return 0;
  sv_commit_jumpif(ctx, cmp_idx, jmp_idx, verdict);
  sv_drop_cmp_use(ctx, irop_get_vreg(tcc_ir_op_get_src1(ir, cq)), cmp_idx);
  sv_drop_cmp_use(ctx, irop_get_vreg(tcc_ir_op_get_src2(ir, cq)), cmp_idx);
  return 1;
}

/* ---------------------------------------------- decreasing loops: v <u Y by chains */

#define SV_PROVE_DEPTH 8

static int sv_chain_step(SVState *s, int depth)
{
  if (depth == 0)
    s->chain_steps = SV_CHAIN_STEPS;
  return depth <= SV_CHAIN_DEPTH && --s->chain_steps >= 0;
}

/* The instruction defining vr, past plain copies (*vr follows them), or -1. */
static int sv_def_past_copies(SVState *s, int32_t *vr)
{
  TCCIRState *ir = s->ctx->ir;
  for (int k = 0; k < SV_PROVE_DEPTH; k++)
  {
    if (*vr < 0 || TCCIR_DECODE_VREG_TYPE(*vr) != TCCIR_VREG_TYPE_TEMP)
      return -1;
    IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, *vr);
    if (!vi || vi->def_instr < 0 || ssa_opt_def_total(vi) != 1)
      return -1;
    IRQuadCompact *q = &ir->compact_instructions[vi->def_instr];
    IROperand src = tcc_ir_op_get_src1(ir, q);
    if (q->op == TCCIR_OP_ASSIGN && src.tag == IROP_TAG_VREG && !src.is_lval && !irop_is_local(src) &&
        !irop_is_llocal(src) && src.btype == IROP_BTYPE_INT32 && irop_get_vreg(src) >= 0)
    {
      *vr = irop_get_vreg(src);
      continue;
    }
    return vi->def_instr;
  }
  return -1;
}

static int sv_dec_iv_ge1(SVState *s, int32_t xvr, IROperand *init, int depth);

/* v != 0: a constant, a fact in scope, or a decreasing loop's variable
   (always >= 1).  A fact in scope is about this trip's value: under any_trip
   (an earlier trip's may be asked about) it says nothing. */
static int sv_nonzero(SVState *s, IROperand v, int depth)
{
  int64_t lo, hi;
  IROperand init;
  if (!s->any_trip || irop_is_immediate(v))
  {
    if (sv_operand_range(s, v, &lo, &hi) && (lo > 0 || hi < 0))
      return 1;
    int slot = sv_operand_slot(s, v);
    if (slot >= 0 && s->ranges[slot].nz)
      return 1;
  }
  int32_t vr = irop_get_vreg(v);
  if (vr < 0 || v.is_lval || irop_is_immediate(v) || !sv_chain_step(s, depth))
    return 0;
  sv_def_past_copies(s, &vr);
  return sv_dec_iv_ge1(s, vr, &init, depth + 1);
}

/* Is the edge PRED -> BLOCK taken only with v > 0 (`v >u 0`, `v != 0`,
 * `v >s 0`)?  Its own compare, or one on the single-predecessor edge into a
 * block on PRED's dominator chain (every way to PRED took it), or v known
 * non-zero. */
static int sv_edge_positive(SVState *s, int pred, int block, IROperand v, int depth)
{
  IRCFG *cfg = s->ctx->cfg;
  IROperand y;
  int tok, from = pred, to = block;
  for (int k = 0; k < SV_PROVE_DEPTH && from >= 0; k++)
  {
    int64_t c;
    if (sv_edge_cmp_v(s, from, to, v, &y, &tok) && irop_is_immediate(y) && irop_is_plain_imm(y) &&
        sv_read_const32(s->ctx->ir, y, &c) && c == 0 &&
        (tok == VRP_TOK_UGT || tok == VRP_TOK_NE || tok == VRP_TOK_GT))
      return 1;
    /* up PRED's dominator chain: the edge into a block with one predecessor */
    to = k == 0 ? pred : cfg->blocks[to].idom;
    if (to < 0 || cfg->blocks[to].num_preds != 1)
    {
      if (to < 0 || to == cfg->blocks[to].idom)
        break;
      from = -1;
      for (int j = 0; j < SV_PROVE_DEPTH && to >= 0 && cfg->blocks[to].num_preds != 1; j++)
        to = to == cfg->blocks[to].idom ? -1 : cfg->blocks[to].idom;
      /* out of steps on a block with no predecessor (preds is NULL) or with
         several: one edge of them proves nothing */
      if (to < 0 || cfg->blocks[to].num_preds != 1)
        break;
    }
    from = cfg->blocks[to].preds[0];
  }
  return sv_nonzero(s, v, depth + 1);
}

/* sv_edge_positive for a loop's back edge: in every trip, not only in the
 * one the facts in scope are about. */
static int sv_back_edge_positive(SVState *s, int pred, int block, IROperand v, int depth)
{
  s->any_trip++;
  int r = sv_edge_positive(s, pred, block, v, depth);
  s->any_trip--;
  return r;
}

/* v is `w - 1` (past copies): 1 and *w. */
static int sv_is_dec(SVState *s, IROperand v, IROperand *w)
{
  TCCIRState *ir = s->ctx->ir;
  int32_t vr = irop_get_vreg(v);
  if (vr < 0 || v.is_lval || irop_is_immediate(v))
    return 0;
  int def = sv_def_past_copies(s, &vr);
  if (def < 0)
    return 0;
  IRQuadCompact *q = &ir->compact_instructions[def];
  if ((q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB) || tcc_ir_barrel_shift_at(ir, q))
    return 0;
  IROperand b = tcc_ir_op_get_src2(ir, q);
  int64_t c;
  *w = tcc_ir_op_get_src1(ir, q);
  return irop_is_immediate(b) && irop_is_plain_imm(b) && sv_read_const32(ir, b, &c) &&
         c == (q->op == TCCIR_OP_ADD ? -1 : 1) && w->tag == IROP_TAG_VREG && !w->is_lval &&
         w->btype == IROP_BTYPE_INT32;
}

/* x = phi(init, next) at H with two edges in, next = x - 1. */
typedef struct
{
  int h, back, entry;    /* H, and the blocks its two edges come from */
  IROperand init, next;
} SVDecPhi;

static int sv_dec_phi(SVState *s, int32_t xvr, SVDecPhi *d, int depth)
{
  IRCFG *cfg = s->ctx->cfg;
  if (xvr < 0 || TCCIR_DECODE_VREG_TYPE(xvr) != TCCIR_VREG_TYPE_TEMP || !sv_chain_step(s, depth))
    return 0;
  IRPhiNode *phi = sv_phi_for(s, xvr);
  IRSSAVregInfo *xvi = ssa_opt_vinfo(s->ctx, xvr);
  if (!phi || phi->num_operands != 2 || !xvi || ssa_opt_def_total(xvi) != 1)
    return 0;
  int h = xvi->def_phi_block, back = -1, entry = -1;
  for (int i = 0; i < 2; i++)
  {
    int p = phi->operands[i].pred_block;
    if (p < 0 || p >= cfg->num_blocks)
      return 0;
    if (tcc_ir_cfg_dominates(cfg, h, p))
      back = i;
    else
      entry = i;
  }
  if (back < 0 || entry < 0)
    return 0;
  IROperand next = irop_make_vreg(phi->operands[back].vreg, IROP_BTYPE_INT32), a;
  if (!sv_is_dec(s, next, &a))
    return 0;
  int32_t avr = irop_get_vreg(a);
  sv_def_past_copies(s, &avr);
  if (avr != xvr)
    return 0;
  *d = (SVDecPhi){ h, phi->operands[back].pred_block, phi->operands[entry].pred_block,
                   irop_make_vreg(phi->operands[entry].vreg, IROP_BTYPE_INT32), next };
  return 1;
}

/* A decreasing loop's variable whose every edge into H is taken only with
 * the value it brings above 0: x is >= 1 at each trip, x - 1 never wraps, and
 * x <=u init. */
static int sv_dec_iv_ge1(SVState *s, int32_t xvr, IROperand *init, int depth)
{
  SVDecPhi d;
  if (!sv_dec_phi(s, xvr, &d, depth))
    return 0;
  *init = d.init;
  return sv_back_edge_positive(s, d.back, d.h, d.next, depth + 1) &&
         sv_edge_positive(s, d.entry, d.h, d.init, depth + 1);
}

/* A decreasing loop's variable that is at most its start: the back edge is
 * taken only with the x it decremented above 0 (`i-- > 0`: x may be 0, the
 * last trip's), so x - 1 never wraps; or sv_dec_iv_ge1. */
static int sv_dec_iv(SVState *s, int32_t xvr, SVDecPhi *d, int depth)
{
  IROperand init;
  return sv_dec_phi(s, xvr, d, depth) &&
         (sv_back_edge_positive(s, d->back, d->h, irop_make_vreg(xvr, IROP_BTYPE_INT32), depth + 1) ||
          sv_dec_iv_ge1(s, xvr, &init, depth + 1));
}

/* The writes of the VAR the LOAD at DEF reads, every one (-1 ends the
   list), or NULL when they are not all known */
static const int *sv_load_var_writes(SVState *s, int def)
{
  TCCIRState *ir = s->ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[def];
  if (!s->var_writes || q->op != TCCIR_OP_LOAD || tcc_ir_instr_access_is_volatile(ir, q))
    return NULL;
  IROperand src = tcc_ir_op_get_src1(ir, q);
  int32_t vr = irop_get_vreg(src);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR || !src.is_lval || !irop_is_local(src) ||
      irop_is_llocal(src) || src.btype != IROP_BTYPE_INT32)
    return NULL;
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  if (pos < 0 || pos >= s->var_cap || s->var_writes[pos * SV_VAR_WRITES] < 0)
    return NULL;
  return &s->var_writes[pos * SV_VAR_WRITES];
}

static IROperand sv_write_value(SVState *s, int w)
{
  IROperand v = tcc_ir_op_get_src1(s->ctx->ir, &s->ctx->ir->compact_instructions[w]);
  if (!irop_is_immediate(v) && !v.is_lval && irop_get_vreg(v) >= 0)
    v.btype = IROP_BTYPE_INT32;
  return v;
}

/* Is block FROM's end (or instruction AT_A in it) always passed before
 * instruction AT_B of block B?  -1 for AT: the block's phis. */
static int sv_pos_dominates(SVState *s, int a, int at_a, int b, int at_b)
{
  return a == b ? at_a < at_b : tcc_ir_cfg_dominates(s->ctx->cfg, a, b);
}

/* May a proof about what the write W (one of VW) stored use the names W used
 * as they are at the compare?  A name is its newest instance; the stored
 * value was made from those of W's time.  So no name W can see (its def
 * dominates W) may be defined again after the write the LOAD at L read:
 *  - between that write and L: only where a way W -> def -> L passes no other
 *    write (then the def's block B dominates W and lies on it);
 *  - between L and the compare: each step of the chain (a phi, a LOAD, a
 *    computation) is passed on the way, so such a def lies after one of them
 *    and that one dominates W.
 * Conservative: 0 when the way back from L is long. */
#define SV_WRITE_WALK 64
static int sv_block_has_write(SVState *s, int b, const int *vw)
{
  for (int k = 0; k < SV_VAR_WRITES && vw[k] >= 0; k++)
    if (s->ctx->cfg->instr_to_block[vw[k]] == b)
      return 1;
  return 0;
}

static int sv_in_list(const int *list, int n, int b)
{
  for (int i = 0; i < n; i++)
    if (list[i] == b)
      return 1;
  return 0;
}

static int sv_write_is_current(SVState *s, int w, const int *vw, int l, int depth)
{
  IRCFG *cfg = s->ctx->cfg;
  int wb = cfg->instr_to_block[w], lb = cfg->instr_to_block[l];
  int back[SV_WRITE_WALK], nback = 0, fwd[SV_WRITE_WALK], nfwd = 0;
  for (int k = 0; k <= depth; k++)
    if (s->anchor[k] >= 0 && sv_pos_dominates(s, s->anchor[k], s->anchor_at[k], wb, w))
      return 0;
  if (sv_pos_dominates(s, lb, l, wb, w))
    return 0;
  if (sv_pos_dominates(s, wb, w, lb, l))
    return 1;
  /* one stored value in another's proof: only the plain case above */
  if (s->stored)
    return 0;
  /* a write before L in its own block is the one L reads */
  for (int k = 0; k < SV_VAR_WRITES && vw[k] >= 0; k++)
    if (cfg->instr_to_block[vw[k]] == lb && vw[k] < l)
      return 1; /* W is not: it never reaches L */
  /* back: the blocks with no write from which L is reached with none */
  for (int i = -1; i < nback; i++)
  {
    IRBasicBlock *bb = &cfg->blocks[i < 0 ? lb : back[i]];
    for (int k = 0; k < bb->num_preds; k++)
    {
      int p = bb->preds[k];
      if (sv_block_has_write(s, p, vw) || sv_in_list(back, nback, p))
        continue;
      if (nback == SV_WRITE_WALK)
        return 0;
      back[nback++] = p;
    }
  }
  /* those of them W reaches through each other: B's preds include W's block,
     or one already reached */
  for (int grown = 1; grown;)
  {
    grown = 0;
    for (int i = 0; i < nback; i++)
    {
      IRBasicBlock *bb = &cfg->blocks[back[i]];
      if (sv_in_list(fwd, nfwd, back[i]))
        continue;
      for (int k = 0; k < bb->num_preds; k++)
        if (bb->preds[k] == wb || sv_in_list(fwd, nfwd, bb->preds[k]))
        {
          if (tcc_ir_cfg_dominates(cfg, back[i], wb))
            return 0;
          fwd[nfwd++] = back[i];
          grown = 1;
          break;
        }
    }
  }
  return 1;
}

/* v <u y (STRICT) or v <=u y, from v's definition: a decreasing loop's
 * variable is at most its start, `w - 1` with w != 0 is below w, a phi
 * joining values is below y when each one is. */
static int sv_prove_below(SVState *s, IROperand v, IROperand y, int strict, int depth)
{
  int64_t vl, vh, yl, yh;
  if (v.btype != IROP_BTYPE_INT32)
    return 0;
  /* what needs no search first: a chain's last step is often one of these,
     one level past where the search stops (dirname: three loops, then an
     inlined function's return slot) */
  if (!strict && sv_same_value(s, v, y))
    return 1;
  int64_t vc;
  if (!strict && irop_is_immediate(v) && irop_is_plain_imm(v) && sv_read_const32(s->ctx->ir, v, &vc) && vc == 0)
    return 1; /* 0 <=u anything */
  if (sv_operand_range(s, v, &vl, &vh) && sv_operand_range(s, y, &yl, &yh) && vl >= 0 && yl >= 0 &&
      (strict ? vh < yl : vh <= yl))
    return 1;
  if (!sv_chain_step(s, depth))
    return 0;
  int32_t vr = irop_get_vreg(v);
  if (vr < 0 || v.is_lval || irop_is_immediate(v))
    return 0;
  /* a VAR's own value: which write's, nobody asks here */
  if (s->stored && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR)
    return 0;
  int def = sv_def_past_copies(s, &vr);
  s->anchor[depth] = def >= 0 ? s->ctx->cfg->instr_to_block[def] : sv_def_block(s, vr);
  s->anchor_at[depth] = def;
  if (def < 0)
  {
    SVDecPhi d;
    IROperand w;
    IRPhiNode *phi = sv_phi_for(s, vr);
    if (!phi)
      return 0;
    if (sv_dec_iv(s, vr, &d, depth + 1))
    {
      /* a rotated `i-- > 0` brings w - 1 in, its guard's w > 0 known on that
         edge only */
      if (sv_is_dec(s, d.init, &w) && sv_edge_positive(s, d.entry, d.h, w, depth + 1))
        return sv_prove_below(s, w, y, 0, depth + 1);
      return sv_prove_below(s, d.init, y, strict, depth + 1);
    }
    if (sv_phi_is_loop_phi(s, phi, vr) || phi->num_operands <= 0)
      return 0;
    for (int i = 0; i < phi->num_operands; i++)
      if (!sv_prove_below(s, irop_make_vreg(phi->operands[i].vreg, IROP_BTYPE_INT32), y, strict, depth + 1))
        return 0;
    return 1;
  }
  TCCIRState *ir = s->ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[def];
  /* a VAR's value: below y when everything ever stored there is (an inlined
     function's return slot: dirname's `end`) */
  const int *w = sv_load_var_writes(s, def);
  if (w)
  {
    for (int k = 0; k < SV_VAR_WRITES && w[k] >= 0; k++)
    {
      IROperand wv = sv_write_value(s, w[k]);
      if (wv.is_lval || (!irop_is_immediate(wv) && !sv_write_is_current(s, w[k], w, def, depth)))
        return 0;
      s->stored++;
      int below = sv_prove_below(s, wv, y, strict, depth + 1);
      s->stored--;
      if (!below)
        return 0;
    }
    return 1;
  }
  if ((q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB) || tcc_ir_barrel_shift_at(ir, q))
    return 0;
  IROperand a = tcc_ir_op_get_src1(ir, q), b = tcc_ir_op_get_src2(ir, q);
  int64_t c;
  if (!irop_is_immediate(b) || !irop_is_plain_imm(b) || !sv_read_const32(ir, b, &c) || a.is_lval ||
      a.btype != IROP_BTYPE_INT32)
    return 0;
  /* w + 1 <= y when w <u y: no wrap, y is at most UINT_MAX (dirname's
     `end = i + 1` against len, i below len) */
  if (!strict && c == (q->op == TCCIR_OP_ADD ? 1 : -1))
    return sv_prove_below(s, a, y, 1, depth + 1);
  if (c != (q->op == TCCIR_OP_ADD ? -1 : 1))
    return 0;
  /* w - 1 < w <= y */
  return sv_nonzero(s, a, depth + 1) && sv_prove_below(s, a, y, 0, depth + 1);
}

/* ---- the zero strnlen found ---------------------------------------------
 * r = strnlen(p, m) is at most m, and below m only at a zero: p[r] == 0.  A
 * byte load p[i] reads that zero when i is r on a path where `r != m` (or
 * `r <u m`) held and nothing wrote memory between the call and the load
 * (yasc's `p[0:n:0]` after n = strnlen(p, max): path lengths).  r = strlen(p)
 * is always at a zero: no test needed, only no write since (libgen). */
#define SV_WRITES (IR_HZ_MEM_WRITE | IR_HZ_CALL | IR_HZ_ASM | IR_HZ_NONLOCAL | IR_HZ_UPDATES_SRC | \
                   IR_HZ_DEST_LVAL | IR_HZ_DEST_STACKOFF | IR_HZ_CHAIN | IR_HZ_VLA)

/* A write into a VAR whose address is never taken: no pointer reaches it */
static int sv_private_var_write(SVState *s, IRQuadCompact *q)
{
  TCCIRState *ir = s->ctx->ir;
  if (!s->var_addr || (q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_ASSIGN))
    return 0;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  int32_t vr = irop_get_vreg(d);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR || irop_is_llocal(d) ||
      (d.is_lval && !irop_is_local(d)))
    return 0;
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  return pos >= 0 && pos < s->var_cap && !s->var_addr[pos];
}

/* Any instruction in [lo, hi) that may write memory a pointer reaches */
static int sv_writes_in(SVState *s, int lo, int hi)
{
  TCCIRState *ir = s->ctx->ir;
  for (int k = lo; k < hi; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op != TCCIR_OP_NOP && ir_q_hazards(ir, q, SV_WRITES) && !sv_private_var_write(s, q))
      return 1;
  }
  return 0;
}

/* From instruction AT (exclusive) in block TO up to instruction FROM_IDX
 * (exclusive) in block FROM, along predecessors when each block on the way
 * has one (the only path): 1 when it gets there with no write on the way.
 * R, M (R's vreg >= 0): one edge on the way also has to be taken under
 * `r != m` or `r <u m`. */
static int sv_clean_path(SVState *s, int from, int from_idx, int to, int at, IROperand r, IROperand m)
{
  IRCFG *cfg = s->ctx->cfg;
  int fact = irop_get_vreg(r) < 0, b = to, end = at;
  for (int k = 0; k < 4 * SV_PROVE_DEPTH; k++)
  {
    IRBasicBlock *bb = &cfg->blocks[b];
    if (b == from)
      return from_idx < end && !sv_writes_in(s, from_idx + 1, end) && fact;
    if (sv_writes_in(s, bb->start_idx, end) || bb->num_preds != 1)
      return 0;
    int pred = bb->preds[0];
    IROperand y;
    int tok;
    if (!fact && sv_edge_cmp_v(s, pred, b, r, &y, &tok) && (tok == VRP_TOK_NE || tok == VRP_TOK_ULT) &&
        sv_same_value(s, y, m))
      fact = 1;
    b = pred;
    end = cfg->blocks[b].end_idx;
  }
  return 0;
}

/* VR (past copies) is strnlen(BASE, m)'s result (1; *M its m) or
   strlen(BASE)'s (2: the zero needs no test); *CALL its call */
static int sv_strnlen_of(SVState *s, int32_t vr, IROperand base, int *call, IROperand *m)
{
  TCCIRState *ir = s->ctx->ir;
  int def = sv_def_past_copies(s, &vr);
  if (def < 0 || ir->compact_instructions[def].op != TCCIR_OP_FUNCCALLVAL)
    return 0;
  Sym *callee = tcc_ir_op_src1_sym(ir, &ir->compact_instructions[def]);
  const char *name = ir_opt_helper_table_name(callee);
  if (!name)
    return 0;
  int id = resolve_str_builtin_id(callee->v, name), kind;
  if (!strcmp(name, "__tcc_strnlen") || id == STRBI_STRNLEN)
    kind = 1;
  else if (!strcmp(name, "__tcc_strlen") || id == STRBI_STRLEN)
    kind = 2;
  else
    return 0;
  IROperand p;
  if (!ir_opt_get_call_param_operand(ir, def, 0, &p) || !sv_same_value(s, p, base))
    return 0;
  if (kind == 1 && !ir_opt_get_call_param_operand(ir, def, 1, m))
    return 0;
  if (kind == 2)
    *m = irop_make_vreg(-1, IROP_BTYPE_INT32);
  *call = def;
  return kind;
}

/* The write at W (block WB) stores strnlen(base, m)'s result with the fact
   on its way and nothing written since the call, or a constant k that IX
   (read here) is not */
static int sv_strnlen_write(SVState *s, int w, int wb, IROperand base, IROperand ix)
{
  TCCIRState *ir = s->ctx->ir;
  IROperand v = sv_write_value(s, w), m;
  int64_t k, lo, hi;
  int call;
  if (irop_is_immediate(v))
    return irop_is_plain_imm(v) && sv_read_const32(ir, v, &k) &&
           ((k == 0 && sv_nonzero(s, ix, 0)) || (sv_operand_range(s, ix, &lo, &hi) && (k < lo || k > hi)));
  int kind;
  if (v.is_lval || !(kind = sv_strnlen_of(s, irop_get_vreg(v), base, &call, &m)))
    return 0;
  return sv_clean_path(s, s->ctx->cfg->instr_to_block[call], call, wb, w,
                       kind == 2 ? irop_make_vreg(-1, IROP_BTYPE_INT32) : v, m);
}

/* IX = the VAR's value read at VDEF (its writes VW): every write that may
   reach VDEF, the last in its block, with nothing written after it on the
   way -- up VDEF's single-predecessor chain to a write, or to a join whose
   every predecessor ends by writing the VAR (the phi SSA did not make) */
static int sv_strnlen_var(SVState *s, int vdef, const int *vw, IROperand base, IROperand ix)
{
  IRCFG *cfg = s->ctx->cfg;
  int b = cfg->instr_to_block[vdef], end = vdef;
  for (int step = 0; step < 4 * SV_PROVE_DEPTH; step++)
  {
    IRBasicBlock *bb = &cfg->blocks[b];
    int last = -1;
    for (int k = 0; k < SV_VAR_WRITES && vw[k] >= 0; k++)
      if (cfg->instr_to_block[vw[k]] == b && vw[k] < end && vw[k] > last)
        last = vw[k];
    if (last >= 0)
      return !sv_writes_in(s, last + 1, end) && sv_strnlen_write(s, last, b, base, ix);
    if (sv_writes_in(s, bb->start_idx, end))
      return 0;
    if (bb->num_preds == 1)
    {
      b = bb->preds[0];
      end = cfg->blocks[b].end_idx;
      continue;
    }
    if (bb->num_preds < 2)
      return 0;
    for (int j = 0; j < bb->num_preds; j++)
    {
      int p = bb->preds[j], pl = -1;
      for (int k = 0; k < SV_VAR_WRITES && vw[k] >= 0; k++)
        if (cfg->instr_to_block[vw[k]] == p && vw[k] > pl)
          pl = vw[k];
      if (pl < 0 || sv_writes_in(s, pl + 1, cfg->blocks[p].end_idx) || !sv_strnlen_write(s, pl, p, base, ix))
        return 0;
    }
    return 1;
  }
  return 0;
}

/* the load at LD (block LB): T <- base LOAD_INDEXED i, a byte, scale 0.
   1 when it reads the zero strnlen found */
static int sv_strnlen_zero(SVState *s, int lb, int ld)
{
  TCCIRState *ir = s->ctx->ir;
  IRCFG *cfg = s->ctx->cfg;
  IRQuadCompact *q = &ir->compact_instructions[ld];
  IROperand dest = tcc_ir_op_get_dest(ir, q), base = tcc_ir_op_get_src1(ir, q), ix = tcc_ir_op_get_src2(ir, q);
  IROperand sc = tcc_ir_op_get_scale(ir, q);
  int64_t scale;
  if (dest.btype != IROP_BTYPE_INT8 || tcc_ir_instr_access_is_volatile(ir, q) || base.is_lval || ix.is_lval ||
      ix.btype != IROP_BTYPE_INT32 || irop_get_vreg(ix) < 0 || irop_is_immediate(ix) ||
      (irop_is_immediate(sc) && (!sv_read_const32(ir, sc, &scale) || scale != 0)))
    return 0;
  IROperand m;
  IROperand none = irop_make_vreg(-1, IROP_BTYPE_INT32);
  int call, kind;
  if ((kind = sv_strnlen_of(s, irop_get_vreg(ix), base, &call, &m)))
    return sv_clean_path(s, cfg->instr_to_block[call], call, lb, ld,
                         kind == 2 ? none : irop_make_vreg(irop_get_vreg(ix), IROP_BTYPE_INT32), m);
  int32_t vr = irop_get_vreg(ix);
  int vdef = sv_def_past_copies(s, &vr);
  const int *vw = vdef >= 0 ? sv_load_var_writes(s, vdef) : NULL;
  if (vw)
    return sv_clean_path(s, cfg->instr_to_block[vdef], vdef, lb, ld, none, none) &&
           sv_strnlen_var(s, vdef, vw, base, ix);
  /* i = phi(r..., k...): each r strnlen's with the fact on its way in, each
     constant k not a value i has here (`if (len == 0) return`) */
  if (vdef >= 0 || vr < 0)
    return 0;
  IRPhiNode *phi = sv_phi_for(s, vr);
  IRSSAVregInfo *vi = ssa_opt_vinfo(s->ctx, vr);
  if (!phi || !vi || phi->num_operands <= 0 || sv_phi_is_loop_phi(s, phi, vr))
    return 0;
  int pb = vi->def_phi_block;
  if (pb < 0 || !sv_clean_path(s, pb, cfg->blocks[pb].start_idx - 1, lb, ld, none, none))
    return 0;
  int64_t lo, hi;
  int have_range = sv_operand_range(s, ix, &lo, &hi);
  int nonzero = sv_nonzero(s, ix, 0);
  for (int j = 0; j < phi->num_operands; j++)
  {
    int32_t ovr = phi->operands[j].vreg;
    int pred = phi->operands[j].pred_block;
    int64_t k;
    IROperand o = irop_make_vreg(ovr, IROP_BTYPE_INT32);
    int odef = ovr;
    int d = ovr >= 0 ? sv_def_past_copies(s, &odef) : -1;
    if (d >= 0 && ir->compact_instructions[d].op == TCCIR_OP_ASSIGN)
    {
      IROperand c = tcc_ir_op_get_src1(ir, &ir->compact_instructions[d]);
      if (irop_is_immediate(c) && irop_is_plain_imm(c) && sv_read_const32(ir, c, &k) &&
          ((k == 0 && nonzero) || (have_range && (k < lo || k > hi))))
        continue;
    }
    if (pred < 0 || !(kind = sv_strnlen_of(s, ovr, base, &call, &m)))
      return 0;
    /* strlen's zero needs no test; strnlen's may be the edge into the phi's
       block itself */
    IROperand y;
    int tok;
    if (kind == 2 || (sv_edge_cmp_v(s, pred, pb, o, &y, &tok) && (tok == VRP_TOK_NE || tok == VRP_TOK_ULT) &&
                      sv_same_value(s, y, m)))
      o = none;
    if (!sv_clean_path(s, cfg->instr_to_block[call], call, pred, cfg->blocks[pred].end_idx, o, m))
      return 0;
  }
  return 1;
}

/* Decide an unsigned CMP a,b from sv_prove_below (the check of a[i] when i
 * counts down from len - 1: dirname, basename). */
static int sv_try_fold_below(IRSSAOptCtx *ctx, SVState *s, int cmp_idx, int jmp_idx)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *cq = &ir->compact_instructions[cmp_idx];
  int tok = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[jmp_idx]);
  if (cq->op != TCCIR_OP_CMP || tok < 0 || tcc_ir_barrel_shift_at(ir, cq) ||
      tcc_ir_instr_access_is_volatile(ir, cq) || sv_next_reads_flags(ir, jmp_idx))
    return 0;
  IROperand a = tcc_ir_op_get_src1(ir, cq), b = tcc_ir_op_get_src2(ir, cq);
  if (a.btype != IROP_BTYPE_INT32 || b.btype != IROP_BTYPE_INT32)
    return 0;
  int verdict = -1;
  for (int side = 0; side < 2 && verdict < 0; side++)
  {
    IROperand x = side ? b : a, k = side ? a : b;
    int t = side ? vrp_swap_cmp_tok(tok) : tok;
    if (t == VRP_TOK_ULT || t == VRP_TOK_UGE)
    {
      if (sv_prove_below(s, x, k, 1, 0))
        verdict = t == VRP_TOK_ULT;
    }
    else if (t == VRP_TOK_ULE || t == VRP_TOK_UGT)
    {
      if (sv_prove_below(s, x, k, 0, 0))
        verdict = t == VRP_TOK_ULE;
    }
  }
  if (verdict < 0)
    return 0;
  sv_commit_jumpif(ctx, cmp_idx, jmp_idx, verdict);
  sv_drop_cmp_use(ctx, irop_get_vreg(a), cmp_idx);
  sv_drop_cmp_use(ctx, irop_get_vreg(b), cmp_idx);
  return 1;
}

/* At the end of block P: for every phi of a successor B, the range its operand from P has on
 * the edge P -> B, recorded before the walk leaves P's scope.  The walk visits dominator
 * children in order, so a join's preds are usually recorded by the time its phis are seeded;
 * an operand without a record falls back to what it resolves to. */
static void sv_record_phi_edges(SVState *s, int pred)
{
  IRCFG *cfg = s->ctx->cfg;
  if (!s->phi_off)
    return;
  IRBasicBlock *pb = &cfg->blocks[pred];
  for (int si = 0; si < pb->num_succs; si++)
  {
    int b = pb->succs[si];
    if (b == pred || b < 0 || !s->ctx->ssa->block_phis[b])
      continue;
    int wm = sv_mark(s);
    sv_apply_edge(s, pred, b);
    for (IRPhiNode *p = s->ctx->ssa->block_phis[b]; p; p = p->next)
      for (int k = 0; k < p->num_operands; k++)
      {
        if (p->operands[k].pred_block != pred)
          continue;
        SVPhiEdge *e = sv_phi_edge(s, p, k);
        if (!e)
          continue;
        int64_t lo, hi;
        e->v32 = (uint8_t)(p->btype != IROP_BTYPE_INT64 &&
                           sv_resolve_range(s, p->operands[k].vreg, &lo, &hi));
        if (e->v32)
        {
          e->lo = (int32_t)lo;
          e->hi = (int32_t)hi;
        }
        uint64_t ulo, uhi;
        e->v64 = (uint8_t)(p->btype == IROP_BTYPE_INT64 &&
                           sv64_get(s, sv64_slot(s, p->operands[k].vreg), &ulo, &uhi));
        if (e->v64)
        {
          e->ulo = ulo;
          e->uhi = uhi;
        }
      }
    sv_reset(s, wm);
  }
}

/* Room for one edge record per phi operand. */
static void sv_phi_edges_init(SVState *s)
{
  IRCFG *cfg = s->ctx->cfg;
  if (!s->ctx->ssa || !s->ctx->ssa->block_phis)
    return;
  int total = 0;
  for (int b = 0; b < cfg->num_blocks; b++)
    for (IRPhiNode *p = s->ctx->ssa->block_phis[b]; p; p = p->next)
      total += p->num_operands;
  if (total == 0)
    return;
  s->phi_off = tcc_malloc((size_t)s->cap * sizeof(int));
  for (int i = 0; i < s->cap; i++)
    s->phi_off[i] = -1;
  s->phi_edge = tcc_mallocz((size_t)total * sizeof(SVPhiEdge));
  int off = 0;
  for (int b = 0; b < cfg->num_blocks; b++)
    for (IRPhiNode *p = s->ctx->ssa->block_phis[b]; p; p = p->next)
    {
      int ds = sv_slot(s, p->dest_vreg);
      if (ds >= 0 && s->phi_off[ds] < 0)
        s->phi_off[ds] = off;
      off += p->num_operands;
    }
}

static int sv_visit(IRSSAOptCtx *ctx, int block, void *state)
{
  SVState *s = state;
  TCCIRState *ir = ctx->ir;
  IRBasicBlock *bb = &ctx->cfg->blocks[block];
  int changes = 0;

  s->block = block;
  sv_seed_phis(s, block);
  sv64_seed_phis(s, block);
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (q->op == TCCIR_OP_CMP || q->op == TCCIR_OP_TEST_ZERO)
    {
      int j = i + 1;
      while (j < bb->end_idx && ir->compact_instructions[j].op == TCCIR_OP_NOP)
        j++;
      if (j < bb->end_idx)
      {
        int op2 = ir->compact_instructions[j].op;
        int fired = 0;
        if (op2 == TCCIR_OP_JUMPIF)
        {
          fired = sv_try_fold_jumpif(ctx, s, i, j);
          if (!fired && q->op == TCCIR_OP_CMP && !tcc_ir_op_src2_is_imm(ir, q))
            fired = sv_try_fold_regreg(ctx, block, i, j);
          if (!fired)
            fired = sv_try_fold_iv_bound(ctx, s, i, j);
          if (!fired)
            fired = sv_try_fold_below(ctx, s, i, j);
        }
        else if (op2 == TCCIR_OP_SETIF)
          fired = sv_try_fold_setif(ctx, s, i, j);
        else if (op2 == TCCIR_OP_SELECT)
          fired = sv_try_fold_select(ctx, s, i, j);
        if (fired)
          s->term[block].state = 0;   /* its compare may be gone */
        changes += fired;
      }
      continue;
    }
    changes += sv_try_fold_mask_identity(ctx, s, i);
    changes += sv_try_fold_div_pow2(ctx, s, i);
    changes += sv_try_fold_sext64(ctx, s, i);
    changes += sv_try_fold_zero_operand(ctx, s, i);
    changes += sv_try_fold_below_divisor(ctx, s, i);
    sv_seed_def(s, q);
    sv64_seed_def(s, i);
    if (q->op == TCCIR_OP_LOAD_INDEXED && sv_strnlen_zero(s, block, i))
    {
      int dslot = sv_slot(s, irop_get_vreg(tcc_ir_op_get_dest(ir, q)));
      if (dslot >= 0)
        sv_set(s, dslot, 0, 0);
    }
    changes += sv_try_fold_singleton(ctx, s, i);
  }
  sv_record_phi_edges(s, block);
  return changes;
}

/* Whether any instruction directly writes vr (as a non-lval dest). */
int ssa_opt_vrp(IRSSAOptCtx *ctx)
{
  IRCFG *cfg = ctx->cfg;
  if (!cfg || cfg->num_blocks == 0 || ctx->vinfo_cap <= 0)
    return 0;

  TCCIRState *ir = ctx->ir;
  small_sequence(SVRangeSeq) ranges_owner = { 0 };
  small_sequence(SVFlagSeq) param_stable_owner = { 0 }, var_stable_owner = { 0 };
  scoped_named_vector(SVUndoVec) log_owner = { 0 };
  scoped_named_vector(SVUndo64Vec) log64_owner = { 0 };

  SVState s = { 0 };
  s.ctx = ctx;
  s.log = &log_owner;
  s.log64 = &log64_owner;
  s.wrapv = tcc_state && TCC_OPT(tcc_state, opt_wrapv);
  s.sym_budget = 1024;
  s.cur_cmp = -1;
  s.term = tcc_mallocz(sizeof(SVTerm) * (size_t)cfg->num_blocks);
  s.temp_cap = ctx->vinfo_cap;
  s.param_cap = ir->next_parameter > 0 ? ir->next_parameter : 0;
  s.var_cap = ir->next_local_variable > 0 ? ir->next_local_variable : 0;
  s.cap = s.temp_cap + s.param_cap + s.var_cap;
  SVRangeSeq_init(&ranges_owner, (size_t)s.cap);
  s.ranges = SVRangeSeq_data(&ranges_owner);

  /* Precomputed so sv_slot's per-lookup test is O(1) instead of an O(n) scan.
   * ONE fused pass over the instructions collects write counts and
   * address-taken flags for every PARAM and VAR slot at once; the previous
   * per-slot sv_vreg_ever_written / sv_var_write_count /
   * ir_opt_vreg_address_taken_between scans made setup O((P+V)*n) —
   * 18.5 s of tests2/101_cleanup's -O1 compile before the domwalk even
   * started (the pass runs ~23x through the pipeline).
   *
   * Semantics mirrored exactly: a PARAM counts as written only by a
   * non-lval dest (sv_vreg_ever_written); a VAR write counts lval slot
   * STOREs too (sv_var_write_count); address-taken is a LEA whose src1 is
   * the slot's vreg. */
  if (s.param_cap > 0 || s.var_cap > 0)
  {
    int n = ir->next_instruction_index;
    uint8_t *pw = s.param_cap > 0 ? tcc_mallocz((size_t)s.param_cap * 2) : NULL;
    uint8_t *pt = pw ? pw + s.param_cap : NULL;
    uint8_t *vw = s.var_cap > 0 ? tcc_mallocz((size_t)s.var_cap * 2) : NULL;
    uint8_t *vt = vw ? vw + s.var_cap : NULL;
    int *vwr = s.var_cap > 0 ? tcc_malloc((size_t)s.var_cap * SV_VAR_WRITES * sizeof(int)) : NULL;
    for (int k = 0; vwr && k < s.var_cap * SV_VAR_WRITES; k++)
      vwr[k] = -1;
    for (int ap = 0; pt && ap < s.param_cap; ap++)
    {
      int32_t avr = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_PARAM, ap);
      IRLiveInterval *vli = tcc_ir_try_get_live_interval(ir, avr);
      if (tcc_ir_vreg_flag_addrtaken_get(ir, avr) || (vli && (vli->addrtaken || vli->is_volatile)))
        pt[ap] = 1;
    }
    for (int ap = 0; vt && ap < s.var_cap; ap++)
    {
      int32_t avr = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_VAR, ap);
      IRLiveInterval *vli = tcc_ir_try_get_live_interval(ir, avr);
      if (tcc_ir_vreg_flag_addrtaken_get(ir, avr) || (vli && (vli->addrtaken || vli->is_volatile)))
        vt[ap] = 1;
    }
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      if (q->op == TCCIR_OP_LEA)
      {
        int32_t avr = tcc_ir_op_src1_vreg(ir, q);
        if (avr >= 0)
        {
          int at = TCCIR_DECODE_VREG_TYPE(avr), ap = TCCIR_DECODE_VREG_POSITION(avr);
          if (pt && at == TCCIR_VREG_TYPE_PARAM && ap >= 0 && ap < s.param_cap)
            pt[ap] = 1;
          if (vt && at == TCCIR_VREG_TYPE_VAR && ap >= 0 && ap < s.var_cap)
            vt[ap] = 1;
        }
      }
      if (!irop_config[q->op].has_dest)
        continue;
      int32_t dvr = tcc_ir_op_dest_vreg(ir, q);
      if (dvr < 0)
        continue;
      {
        int dt = TCCIR_DECODE_VREG_TYPE(dvr), dp = TCCIR_DECODE_VREG_POSITION(dvr);
        if (pw && dt == TCCIR_VREG_TYPE_PARAM && dp >= 0 && dp < s.param_cap && !tcc_ir_op_dest_is_lval(ir, q))
          pw[dp] = 1;
        if (vw && dt == TCCIR_VREG_TYPE_VAR && dp >= 0 && dp < s.var_cap && vw[dp] < 2)
          vw[dp]++;
        if (vwr && dt == TCCIR_VREG_TYPE_VAR && dp >= 0 && dp < s.var_cap && vwr[dp * SV_VAR_WRITES] != -2)
        {
          IROperand d = tcc_ir_op_get_dest(ir, q);
          int *w = &vwr[dp * SV_VAR_WRITES], k = 0;
          while (k < SV_VAR_WRITES && w[k] >= 0)
            k++;
          if (k == SV_VAR_WRITES || (q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_ASSIGN) ||
              d.btype != IROP_BTYPE_INT32 || irop_is_llocal(d) || (d.is_lval && !irop_is_local(d)) ||
              tcc_ir_barrel_shift_at(ir, q))
            w[0] = -2;
          else
            w[k] = i;
        }
      }
    }
    if (s.param_cap > 0)
    {
      SVFlagSeq_init(&param_stable_owner, (size_t)s.param_cap);
      s.param_stable = SVFlagSeq_data(&param_stable_owner);
      for (int p = 0; p < s.param_cap; p++)
        s.param_stable[p] = !pw[p] && !pt[p];
    }
    /* Stable VAR: written once, address never taken, not volatile. */
    if (s.var_cap > 0)
    {
      SVFlagSeq_init(&var_stable_owner, (size_t)s.var_cap);
      s.var_stable = SVFlagSeq_data(&var_stable_owner);
      for (int v = 0; v < s.var_cap; v++)
      {
        int is_vol = (v < ir->variables_live_intervals_size &&
                      ir->variables_live_intervals[v].is_volatile);
        s.var_stable[v] = !is_vol && vw[v] == 1 && !vt[v];
        if (is_vol || vt[v])
          vwr[v * SV_VAR_WRITES] = -2;
      }
      s.var_writes = vwr;
      s.var_addr = tcc_mallocz((size_t)s.var_cap);
      for (int v = 0; v < s.var_cap; v++)
        s.var_addr[v] = vt[v];
    }
    tcc_free(pw);
    tcc_free(vw);
  }

  OptSSADomWalk walk = {
      .state = &s,
      .mark = sv_mark,
      .reset = sv_reset,
      .enter = sv_enter,
      .visit = sv_visit,
      .children_in_order = 1,
  };
  sv64_base_pass(&s);
  sv_phi_edges_init(&s);
  int changes = opt_ssa_domwalk(ctx, &walk);
  tcc_free(s.base64);
  tcc_free(s.phi_off);
  tcc_free(s.phi_edge);
  tcc_free(s.var_writes);
  tcc_free(s.var_addr);
  tcc_free(s.term);
  /* Our branch folds strand blocks, whose phi operands must go the same way
   * ssa_opt_branch prunes its own (a stale operand's def is later NOP'd by
   * dce, leaving it unresolvable for good). */
  if (changes > 0)
    changes += ssa_opt_prune_unreachable_phis(ctx);
  return changes;
}
