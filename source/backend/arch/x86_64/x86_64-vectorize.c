/*
 *  TCC IR - x86_64 loop vectorizer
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

/* x86_64 only, -O2 (docs/plans/x86_64_target.md, "Vectorizer").  A counted
 * innermost loop
 *
 *     for (; i < bound; i++) body
 *
 * whose body computes lane-wise -- int / unsigned, float or double elements
 * of unit-stride arrays indexed by i, invariants, i itself, + - * & | ^,
 * shifts by constants, FP + - * /, negation, int <-> float conversion --
 * gets in front of it
 *
 *     [the body's invariant scalar arithmetic, cloned]
 *     r = __tcc_vloop#k(i, bound, bases..., invariants...);
 *     [acc OP= (int)r;]  i = r [>> 32];
 *     [bottom-tested: if (i >= bound) goto exit;]
 *
 * which the x86_64 call emitter expands into an SSE2 loop over the whole
 * vectors of [i, bound) (source/opt/include/vloop.h holds the descriptor
 * #k); the scalar loop runs the rest.  Stores may not overlap another
 * access of the loop: same base, same offset is the same element in the
 * same iteration (in order); every other store/access pair is checked at
 * run time, before the vector loop, which is skipped when the ranges meet.
 * An int reduction (acc += / ^= / |= / &= / *= a lane value) is one per
 * loop; int arithmetic wraps, so the lanes' order does not matter.  FP
 * reductions are not reordered (no -ffast-math), and nothing traps: no
 * division, no access the scalar loop would not make.
 *
 * Variables the body writes: i (its increment), the reduction's, and ones
 * local to the body (written before any read in it, named nowhere else).
 * Invariant scalar arithmetic in the body (`a[row]`'s address recomputed
 * each iteration) is cloned in front of the call, equal expressions once,
 * and passed as an argument.
 *
 * Runs after the full unrolling (regalloc_entry.c), on the shapes loop
 * rotation leaves:
 *   top-tested     H: CMP i,bound; JUMPIF exit if >=S; body; JMP H
 *   bottom-tested  H: body; CMP i,bound; JUMPIF H if <S   (entry guarded)
 * TCC_DISABLE_PASS=ssa:vectorize; TCC_VZ_DEBUG=1 says why a loop is not. */

#define USING_GLOBALS
#include "ir.h"
#include "opt.h"
#include "x86_64-vloop.h"


static TCCVLoop *vz_loops;
static int vz_n, vz_cap;

const TCCVLoop *tcc_vloop_get(int idx)
{
  return idx >= 0 && idx < vz_n ? &vz_loops[idx] : NULL;
}

enum
{
  S_NONE,
  S_IV,      /* (int)(i + c) */
  S_IV64,    /* widened by ZEXT: the low word is i + c */
  S_IVSHL32, /* (i + c) << 32 */
  S_IVX,     /* (long)(i + c) */
  S_IVS,     /* (long)(i + c) << s */
  S_ADDR,    /* uniform base + off + ((long)(i + c) << s) */
  S_UNI,     /* uniform: an invariant operand or a cloned scalar, + off */
  S_VEC,     /* vector node `node` */
  S_PIV      /* induction variable c (a pointer, or the count-down counter)
              * as at the iteration's start, + off */
};

typedef struct
{
  int kind, c, s, node;
  int pend;     /* char/short lanes: a left shift not applied yet */
  int ext;      /* int lanes: known to be extended from `ext & 0xff` bits,
                 * zero-extended with 0x100 (0: unknown) */
  int scal;     /* S_UNI / S_ADDR base: the scalar, or -1 for `op` */
  int bt;       /* S_UNI: its btype */
  int64_t off;  /* added to the uniform value (an address) */
  IROperand op; /* S_UNI / S_ADDR base with scal -1 */
} VzVal;

typedef struct
{
  int32_t vr;
  VzVal v;
} VzSym;

/* invariant scalar arithmetic of the body, cloned before the call */
typedef struct
{
  int k; /* the instruction */
  int src_scal[2];
  IROperand src_op[2]; /* a source that is no scalar: the invariant */
  int32_t newvr;
  uint8_t needed;
} VzScal;

typedef struct
{
  IROperand op;
  int scal;    /* the value is scalar `scal`'s clone; -1: `op` */
  int base;    /* addresses accesses (needs a register in the loop) */
  int fp;      /* 1 float, 2 double */
} VzArg;

#define VZ_MAX_SYMS 128
#define VZ_MAX_SCAL 32
#define VZ_MAX_LOCALS 8
#define VZ_MAX_PREDS 32
#define VZ_MAX_PLOADS 16

/* if-conversion: a predicate is TRUE, NONE (no path), or entry p of
 * Vz.pred: parent AND (neg ? NOT mask : mask), or (mask -1) the OR node */
#define VZ_P_TRUE (-1)
#define VZ_P_NONE (-2)
#define VZ_JOIN 6 /* paths into one instruction */

typedef struct
{
  int parent, mask, neg, node;
} VzPred;

typedef struct
{
  int kind, arg, size;
  int64_t imm;
  int pred; /* read under it */
} VzAccess;

typedef struct
{
  TCCIRState *ir;
  int lo, hi;
  int32_t iv, acc;
  int32_t locals[VZ_MAX_LOCALS];
  int nlocals;
  VzSym sym[VZ_MAX_SYMS];
  int nsym;
  VzScal scal[VZ_MAX_SCAL];
  int nscal;
  VzArg args[TCC_VL_MAX_ARGS];
  int nargs;
  TCCVLoop L;
  int itype; /* the int lanes: VL_I32, or VL_I8 / VL_I16 for a loop over
              * char / short arrays whose values all end in their stores */
  int widen; /* int lanes over char/short memory too: loads extended,
              * stores truncated (VL_I32 with narrow elements) */
  int force_widen; /* the narrow lanes failed: try int lanes */
  int lanes; /* 0 until a typed node fixes it */
  int incremented;
  IROperand iv_dest, acc_dest;
  /* pointer / count-down loops: the variables stepped by a constant */
  struct
  {
    int32_t vr;
    int64_t step;
    int ptr, inc;
    IROperand wdest; /* how the body writes it */
    int wop;         /* ASSIGN or STORE */
    IROperand rd;    /* how the body reads it */
  } ivs[4];
  int nivs;
  int trip;       /* VL_TRIP_* */
  int ctl;        /* the controlling induction variable (count / ptr) */
  /* if-conversion */
  VzPred pred[VZ_MAX_PREDS];
  int npred;
  int cur;       /* the predicate of the instruction being walked */
  int *incoming; /* per body instruction: VZ_JOIN predicates its jumps
                  * bring (VZ_P_NONE: none) */
  VzVal cmp_v1, cmp_v2;
  int cmp_k, cmp_bt;
  VzAccess pload[VZ_MAX_PLOADS], uload[TCC_VL_MAX_NODES];
  int npload, nuload;
} Vz;

static int vz_debug = -1;
static int vz_at = -1; /* the instruction being walked, for TCC_VZ_DEBUG */

#define VZ_FAIL()                                                                                                      \
  do                                                                                                                   \
  {                                                                                                                    \
    if (vz_debug)                                                                                                      \
      fprintf(stderr, "vz: %s: no (vectorize.c:%d, insn %d)\n", funcname, __LINE__, vz_at);                                                       \
    return 0;                                                                                                          \
  } while (0)

/* ---- operands -------------------------------------------------------------- */

static int32_t vz_var_vr(IROperand o)
{
  const int32_t vr = irop_get_vreg(o);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR)
    return -1;
  if ((o.tag == IROP_TAG_VREG && !o.is_lval) || (o.tag == IROP_TAG_STACKOFF && o.is_lval))
    return vr;
  return -1;
}

/* a variable or parameter as a value: a plain vreg, or its slot (STACKOFF,
 * is_lval: before promotion, or a parameter passed on the stack) */
static int32_t vz_varlike(IROperand o)
{
  const int32_t vr = irop_get_vreg(o);
  if (vr < 0)
    return -1;
  const int t = TCCIR_DECODE_VREG_TYPE(vr);
  if (t != TCCIR_VREG_TYPE_VAR && t != TCCIR_VREG_TYPE_PARAM)
    return -1;
  if ((o.tag == IROP_TAG_VREG && !o.is_lval) || (o.tag == IROP_TAG_STACKOFF && o.is_lval))
    return vr;
  return -1;
}

static int vz_plain_var(TCCIRState *ir, int32_t vr)
{
  IRLiveInterval *iv = vr >= 0 ? tcc_ir_get_live_interval(ir, vr) : NULL;
  return iv && !iv->addrtaken && !iv->is_volatile;
}

static int vz_plain_int_var(TCCIRState *ir, IROperand o)
{
  const int32_t vr = vz_var_vr(o);
  if (vr < 0 || o.btype != IROP_BTYPE_INT32 || !vz_plain_var(ir, vr))
    return 0;
  IRLiveInterval *iv = tcc_ir_get_live_interval(ir, vr);
  return !iv->is_float && !iv->is_llong && !iv->is_complex;
}

/* the vreg the instruction defines (a temp, or a variable in either form) */
static int32_t vz_def(IROperand d)
{
  if (irop_is_none(d))
    return -1;
  const int32_t var = vz_var_vr(d);
  if (var >= 0)
    return var;
  return !d.is_lval && d.tag == IROP_TAG_VREG ? irop_get_vreg(d) : -1;
}

/* the vreg instruction q defines: none for a store (its dest is the
 * address) */
static int32_t vz_varlike(IROperand o);

static int32_t vz_qdef(TCCIRState *ir, const IRQuadCompact *q)
{
  if (q->op == TCCIR_OP_STORE)
  {
    /* a store to a variable or parameter itself (not through it) writes it */
    const IROperand d = tcc_ir_op_get_dest(ir, q);
    return vz_varlike(d);
  }
  if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest || q->op == TCCIR_OP_STORE_INDEXED ||
      q->op == TCCIR_OP_STORE_POSTINC)
    return -1;
  return vz_def(tcc_ir_op_get_dest(ir, q));
}

static int vz_ivx(const void *zv, int32_t vr);

/* operand slot w (0 dest .. 3 the fourth) of q, or none */
static IROperand vz_slot(TCCIRState *ir, const IRQuadCompact *q, int w)
{
  switch (w)
  {
  case 0:
    return irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
  case 1:
    return irop_config[q->op].has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
  case 2:
    return irop_config[q->op].has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
  default:
    return ir_op_has(q->op, IROP_A_SLOT3) ? tcc_ir_op_get_scale(ir, q) : irop_make_none();
  }
}

/* q names vreg vr in some operand */
static int vz_names(TCCIRState *ir, const IRQuadCompact *q, int32_t vr)
{
  for (int w = 0; w < 4; w++)
  {
    const IROperand o = vz_slot(ir, q, w);
    if (!irop_is_none(o) && irop_get_vreg(o) == vr)
      return 1;
  }
  return 0;
}

static int vz_is_local(Vz *z, int32_t vr)
{
  for (int k = 0; k < z->nlocals; k++)
    if (z->locals[k] == vr)
      return 1;
  return 0;
}

/* not written in [lo, hi]: an immediate, an address, or a vreg no
 * instruction there defines */
static int vz_invariant(Vz *z, IROperand o)
{
  TCCIRState *ir = z->ir;
  if (irop_is_none(o))
    return 0;
  const int tag = irop_get_tag(o);
  const int32_t var = vz_varlike(o);
  if (var < 0)
  {
    if (tag == IROP_TAG_STACKOFF || tag == IROP_TAG_SYMREF || irop_is_immediate(o))
      return !o.is_lval;
    if (tag != IROP_TAG_VREG || o.is_lval)
      return 0;
  }
  const int32_t vr = var >= 0 ? var : irop_get_vreg(o);
  if (vr < 0 || vr == z->iv || vr == z->acc)
    return 0;
  if (var >= 0 && !vz_plain_var(ir, vr))
    return 0;
  for (int k = z->lo; k <= z->hi; k++)
    if (vz_qdef(ir, &ir->compact_instructions[k]) == vr)
      return 0;
  return 1;
}

static int vz_same_op(IROperand a, IROperand b)
{
  if (irop_get_tag(a) != irop_get_tag(b) || a.is_lval != b.is_lval || irop_get_vreg(a) != irop_get_vreg(b) ||
      a.btype != b.btype)
    return 0;
  switch (irop_get_tag(a))
  {
  case IROP_TAG_VREG:
    return 1;
  case IROP_TAG_IMM32:
    return a.u.imm32 == b.u.imm32 && a.is_unsigned == b.is_unsigned;
  case IROP_TAG_STACKOFF:
    return irop_get_stack_offset(a) == irop_get_stack_offset(b) && a.is_param == b.is_param;
  case IROP_TAG_SYMREF:
    return a.u.imm32 == b.u.imm32;
  default:
    return 0;
  }
}

static VzSym *vz_find(Vz *z, int32_t vr)
{
  for (int k = 0; k < z->nsym; k++)
    if (z->sym[k].vr == vr)
      return &z->sym[k];
  return NULL;
}

/* temp vr (single definition) or body-local variable vr is now v */
static int vz_set(Vz *z, int32_t vr, VzVal v)
{
  if (vr < 0)
    return 0;
  VzSym *s = vz_find(z, vr);
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR)
  {
    if (!vz_is_local(z, vr))
      return 0;
  }
  else if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || s)
    return 0;
  if (!s)
  {
    if (z->nsym == VZ_MAX_SYMS)
      return 0;
    s = &z->sym[z->nsym++];
    s->vr = vr;
  }
  s->v = v;
  return 1;
}

static VzVal vz_mk(int kind)
{
  VzVal v;
  memset(&v, 0, sizeof v);
  v.kind = kind;
  v.node = v.scal = -1;
  return v;
}

/* the induction variable vr is (pointer / count-down loops), or -1 */
static int vz_ivx(const void *zv, int32_t vr)
{
  const Vz *z = zv;
  for (int k = 0; vr >= 0 && k < z->nivs; k++)
    if (z->ivs[k].vr == vr)
      return k;
  return -1;
}

/* what operand o is: a body temp's or local's symbol, i, or an invariant */
static VzVal vz_val(Vz *z, IROperand o)
{
  if (irop_is_none(o))
    return vz_mk(S_NONE);
  {
    const int j = vz_ivx(z, vz_varlike(o));
    if (j >= 0)
    {
      VzVal v = vz_mk(S_PIV);
      v.c = j;
      v.off = z->ivs[j].inc ? z->ivs[j].step : 0;
      return v;
    }
  }
  const int32_t var = vz_var_vr(o);
  if (var >= 0 && var == z->iv)
    return z->incremented ? vz_mk(S_NONE) : vz_mk(S_IV);
  if (var >= 0 && vz_is_local(z, var))
  {
    VzSym *s = vz_find(z, var);
    return s ? s->v : vz_mk(S_NONE);
  }
  if (o.tag == IROP_TAG_VREG && !o.is_lval)
  {
    VzSym *s = vz_find(z, irop_get_vreg(o));
    if (s)
      return s->v;
  }
  if (vz_invariant(z, o))
  {
    VzVal v = vz_mk(S_UNI);
    v.op = o;
    v.bt = o.btype;
    return v;
  }
  return vz_mk(S_NONE);
}

static int vz_uni_imm(VzVal v)
{
  return v.kind == S_UNI && v.scal < 0 && !v.off && irop_is_immediate(v.op);
}

/* ---- scalars ------------------------------------------------------------- */

/* instruction k computes an invariant scalar from uniform v1 [, v2]: a new
 * scalar, or an equal one met before */
static int vz_scalar(Vz *z, int k, VzVal v1, VzVal v2, int nsrc)
{
  TCCIRState *ir = z->ir;
  const IRQuadCompact *q = &ir->compact_instructions[k];
  if (v1.off || (nsrc > 1 && v2.off))
    return -1;
  const int s1 = v1.scal, s2 = nsrc > 1 ? v2.scal : -1;
  const IROperand d = tcc_ir_op_get_dest(ir, q);
  for (int e = 0; e < z->nscal; e++)
  {
    const VzScal *c = &z->scal[e];
    const IRQuadCompact *cq = &ir->compact_instructions[c->k];
    if (cq->op != q->op || c->src_scal[0] != s1 || c->src_scal[1] != s2 ||
        tcc_ir_op_get_dest(ir, cq).btype != d.btype)
      continue;
    if (s1 < 0 && !vz_same_op(c->src_op[0], v1.op))
      continue;
    if (nsrc > 1 && s2 < 0 && !vz_same_op(c->src_op[1], v2.op))
      continue;
    return e;
  }
  if (z->nscal == VZ_MAX_SCAL)
    return -1;
  VzScal *c = &z->scal[z->nscal];
  memset(c, 0, sizeof *c);
  c->k = k;
  c->src_scal[0] = s1;
  c->src_scal[1] = s2;
  c->src_op[0] = v1.op;
  c->src_op[1] = nsrc > 1 ? v2.op : irop_make_none();
  return z->nscal++;
}

/* an immediate's value as an int64 of its btype */
static int vz_imm_value(Vz *z, IROperand o, int64_t *v)
{
  if (!irop_is_immediate(o) || o.is_lval)
    return 0;
  if (o.btype == IROP_BTYPE_INT64)
    *v = irop_get_imm64_ex(z->ir, o);
  else if (o.btype == IROP_BTYPE_INT32)
    *v = o.is_unsigned ? (int64_t)(uint32_t)irop_get_imm32(o) : (int64_t)irop_get_imm32(o);
  else
    return 0;
  return 1;
}

/* instruction k on uniform operands: folded when they are all immediates
 * (a fully unrolled body is left with `T <- #2; T2 <- T SHL #32 ...`), else
 * a scalar computed before the loop */
static VzVal vz_scal_val(Vz *z, int e, int bt);

static VzVal vz_uni_op(Vz *z, int k, VzVal v1, VzVal v2, int nsrc)
{
  TCCIRState *ir = z->ir;
  const IRQuadCompact *q = &ir->compact_instructions[k];
  const IROperand d = tcc_ir_op_get_dest(ir, q);
  int64_t a, b = 0, r;
  if (vz_uni_imm(v1) && (nsrc < 2 || vz_uni_imm(v2)) && vz_imm_value(z, v1.op, &a) &&
      (nsrc < 2 || vz_imm_value(z, v2.op, &b)) && (d.btype == IROP_BTYPE_INT32 || d.btype == IROP_BTYPE_INT64))
  {
    const int w64 = d.btype == IROP_BTYPE_INT64, ok_shift = b >= 0 && b < (w64 ? 64 : 32);
    int ok = 1;
    switch (q->op)
    {
    case TCCIR_OP_ASSIGN: r = a; break;
    case TCCIR_OP_ZEXT: r = v1.op.btype == IROP_BTYPE_INT32 ? (int64_t)(uint32_t)a : a; break;
    case TCCIR_OP_ADD: r = (int64_t)((uint64_t)a + (uint64_t)b); break;
    case TCCIR_OP_SUB: r = (int64_t)((uint64_t)a - (uint64_t)b); break;
    case TCCIR_OP_MUL: r = (int64_t)((uint64_t)a * (uint64_t)b); break;
    case TCCIR_OP_AND: r = a & b; break;
    case TCCIR_OP_OR: r = a | b; break;
    case TCCIR_OP_XOR: r = a ^ b; break;
    case TCCIR_OP_SHL: ok = ok_shift; r = ok ? (int64_t)((uint64_t)a << b) : 0; break;
    case TCCIR_OP_SAR: ok = ok_shift; r = ok ? (w64 ? a >> b : (int64_t)((int32_t)a >> b)) : 0; break;
    case TCCIR_OP_SHR: ok = ok_shift; r = ok ? (int64_t)(w64 ? (uint64_t)a >> b : (uint64_t)(uint32_t)a >> b) : 0; break;
    default: ok = 0; r = 0; break;
    }
    if (!w64)
      r = (int64_t)(int32_t)r;
    if (ok)
    {
      /* (an int64 past 32 bits: a pooled immediate, `(long)k << 32`) */
      VzVal v = vz_mk(S_UNI);
      v.op = r == (int32_t)r ? irop_make_imm32(-1, (int32_t)r, d.btype)
                             : irop_make_i64(-1, tcc_ir_pool_add_i64(ir, r), d.btype);
      v.bt = d.btype;
      return v;
    }
  }
  const int e = vz_scalar(z, k, v1, v2, nsrc);
  return e < 0 ? vz_mk(S_NONE) : vz_scal_val(z, e, d.btype);
}

static VzVal vz_scal_val(Vz *z, int e, int bt)
{
  VzVal v = vz_mk(S_UNI);
  v.scal = e;
  v.bt = bt;
  (void)z;
  return v;
}

/* ---- arguments and nodes -------------------------------------------------- */

static int vz_fp_kind(int btype)
{
  return btype == IROP_BTYPE_FLOAT32 ? 1 : btype == IROP_BTYPE_FLOAT64 ? 2 : 0;
}

/* frame offsets x and y in one object: the frame layout moves objects
 * whole, so their distance holds */
static int vz_same_object(TCCIRState *ir, int x, int y)
{
  if (ir->frame_relaid)
    return 0;
  for (int k = 0; k < ir->frame_obj_count; k++)
  {
    const int start = ir->frame_objs[FRAME_OBJ_WORDS * k], size = ir->frame_objs[FRAME_OBJ_WORDS * k + 1];
    if (x >= start && x < start + size && y >= start && y < start + size)
      return 1;
  }
  return 0;
}

/* the argument for uniform v (as a base: an address); frame and symbol
 * addresses share one, the difference going to *delta */
static int vz_arg(Vz *z, VzVal v, int base, int64_t *delta)
{
  *delta = 0;
  IROperand o = v.op;
  if (v.scal < 0 && base)
    o.btype = IROP_BTYPE_INT64;
  for (int k = 2; k < z->nargs; k++)
  {
    VzArg *a = &z->args[k];
    if (a->scal != v.scal)
      continue;
    if (v.scal >= 0 || vz_same_op(a->op, o))
    {
      a->base |= base;
      return k;
    }
    if (!base || !a->base || irop_get_tag(a->op) != irop_get_tag(o) || a->op.is_lval || o.is_lval)
      continue;
    if (irop_get_tag(o) == IROP_TAG_STACKOFF && vz_var_vr(o) < 0 && vz_var_vr(a->op) < 0 && !o.is_param &&
        !a->op.is_param && vz_same_object(z->ir, irop_get_stack_offset(o), irop_get_stack_offset(a->op)))
    {
      *delta = (int64_t)irop_get_stack_offset(o) - irop_get_stack_offset(a->op);
      return k;
    }
    if (irop_get_tag(o) == IROP_TAG_SYMREF)
    {
      IRPoolSymref *x = irop_get_symref_ex(z->ir, o), *y = irop_get_symref_ex(z->ir, a->op);
      if (x && y && x->sym == y->sym && x->flags == y->flags)
      {
        *delta = (int64_t)x->addend - y->addend;
        return k;
      }
    }
  }
  if (z->nargs == TCC_VL_MAX_ARGS)
    return -1;
  VzArg *a = &z->args[z->nargs];
  a->op = o;
  a->scal = v.scal;
  a->base = base;
  a->fp = base ? 0 : vz_fp_kind(v.bt);
  return z->nargs++;
}

static int vz_lanes_of(int type)
{
  return type == VL_F64 ? 2 : type == VL_I8 ? 16 : type == VL_I16 ? 8 : 4;
}

static int vz_narrow(int type)
{
  return type == VL_I8 || type == VL_I16;
}

static int vz_node(Vz *z, int kind, int type, int op, int arg, int a, int b, int64_t imm)
{
  if (z->L.nnodes == TCC_VL_MAX_NODES)
    return -1;
  if (kind != VN_STORE)
  {
    if (z->lanes && z->lanes != vz_lanes_of(type))
      return -1;
    z->lanes = vz_lanes_of(type);
  }
  /* reuse an equal leaf */
  if (kind == VN_SPLAT || kind == VN_CONST || kind == VN_IOTA || kind == VN_LOAD_UNI)
    for (int k = 0; k < z->L.nnodes; k++)
    {
      const TCCVNode *n = &z->L.n[k];
      if (n->kind == kind && n->type == type && n->arg == arg && n->imm == imm && n->op == op && n->b == b)
        return k;
    }
  TCCVNode *n = &z->L.n[z->L.nnodes];
  memset(n, 0, sizeof *n);
  n->kind = (uint8_t)kind;
  n->type = (uint8_t)type;
  n->op = (uint8_t)op;
  n->arg = (int8_t)arg;
  n->a = (int16_t)a;
  n->b = (int16_t)b;
  n->imm = imm;
  n->reg = -1;
  n->m = -1;
  switch (kind)
  {
  case VN_SPLAT:
  case VN_CONST:
  case VN_LOAD_UNI:
    n->uni = 1;
    break;
  case VN_BIN:
    n->uni = z->L.n[a].uni && (b < 0 || z->L.n[b].uni);
    break;
  case VN_NEG:
  case VN_CVT:
    n->uni = z->L.n[a].uni;
    break;
  case VN_CMP:
  case VN_ANDN:
    n->uni = z->L.n[a].uni && z->L.n[b].uni;
    break;
  default:
    break;
  }
  return z->L.nnodes++;
}

static int vz_vtype_bt(int type)
{
  return type == VL_I32 ? IROP_BTYPE_INT32 : type == VL_F32 ? IROP_BTYPE_FLOAT32 : IROP_BTYPE_FLOAT64;
}

/* value v as a vector of `type` lanes: a node, or -1 */
static int vz_vec(Vz *z, VzVal v, int type)
{
  if (v.pend)
  {
    /* (x << a) in w-bit lanes: 0 for a >= w */
    const int a = v.pend, w = type == VL_I8 ? 8 : 16;
    v.pend = 0;
    const int x = vz_vec(z, v, type);
    if (x < 0 || !vz_narrow(type))
      return -1;
    return a >= w ? vz_node(z, VN_CONST, type, 0, -1, -1, -1, 0) : vz_node(z, VN_BIN, type, TCCIR_OP_SHL, -1, x, -1, a);
  }
  switch (v.kind)
  {
  case S_VEC:
    return z->L.n[v.node].type == type ? v.node : -1;
  case S_IV:
  {
    if (type != z->itype)
      return -1;
    return vz_node(z, VN_IOTA, type, 0, -1, -1, -1, v.c);
  }
  case S_UNI:
  {
    /* (narrow lanes take any int's low bits) */
    if (v.off || (vz_narrow(type) ? v.bt != IROP_BTYPE_INT32 && v.bt != IROP_BTYPE_INT16 && v.bt != IROP_BTYPE_INT8
                                  : v.bt != vz_vtype_bt(type)))
      return -1;
    if (vz_uni_imm(v))
    {
      const int64_t bits =
          type == VL_F64 ? irop_get_imm64_ex(z->ir, v.op) : (int64_t)(uint32_t)irop_get_imm32(v.op);
      return vz_node(z, VN_CONST, type, 0, -1, -1, -1, bits);
    }
    if (v.scal < 0 && irop_get_tag(v.op) != IROP_TAG_VREG && vz_varlike(v.op) < 0)
      return -1;
    int64_t delta;
    const int arg = vz_arg(z, v, 0, &delta);
    return arg < 0 ? -1 : vz_node(z, VN_SPLAT, type, 0, arg, -1, -1, 0);
  }
  default:
    return -1;
  }
}

/* the lane type of an element of btype: char / short only in a narrow
 * loop, which has nothing else */
static int vz_elem_type(Vz *z, int btype)
{
  if (z->widen && (btype == IROP_BTYPE_INT8 || btype == IROP_BTYPE_INT16))
    return VL_I32; /* (vz_msize: the element is narrower than the lane) */
  if (vz_narrow(z->itype))
    return btype == IROP_BTYPE_INT8 && z->itype == VL_I8 ? VL_I8 : btype == IROP_BTYPE_INT16 && z->itype == VL_I16 ? VL_I16 : -1;
  return btype == IROP_BTYPE_INT32     ? VL_I32
         : btype == IROP_BTYPE_FLOAT32 ? VL_F32
         : btype == IROP_BTYPE_FLOAT64 ? VL_F64
                                       : -1;
}

/* an int value's btype in the loop's int lanes */
static int vz_int_bt(Vz *z, int btype)
{
  return btype == IROP_BTYPE_INT32 ||
         ((vz_narrow(z->itype) || z->widen) && (btype == IROP_BTYPE_INT8 || btype == IROP_BTYPE_INT16));
}

/* the memory size of an element of btype in int lanes over narrow memory
 * (0: the lane's own) */
static int vz_msize(Vz *z, int btype)
{
  if (!z->widen)
    return 0;
  return btype == IROP_BTYPE_INT8 ? 1 : btype == IROP_BTYPE_INT16 ? 2 : 0;
}

/* a memory node's element size */
static int vz_size(int type);
static int vz_nsize(const TCCVNode *n)
{
  return (n->kind == VN_LOAD || n->kind == VN_LOAD_UNI || n->kind == VN_STORE) && n->op ? n->op : vz_size(n->type);
}

/* uniform v as an address base (a pointer, not read from memory) */
static int vz_base_ok(VzVal v)
{
  if (v.kind != S_UNI)
    return 0;
  if (v.scal >= 0)
    return v.bt == IROP_BTYPE_INT64;
  if (irop_is_immediate(v.op) || vz_fp_kind(v.op.btype))
    return 0;
  if (v.op.is_lval && vz_varlike(v.op) < 0)
    return 0; /* a pointer read from memory */
  return irop_get_tag(v.op) != IROP_TAG_VREG || v.op.btype == IROP_BTYPE_INT64;
}

/* the access of `type` elements at address a: node kind, argument and byte
 * offset (stride 1: a's index scaled by the element size) */
static int vz_access_m(Vz *z, VzVal a, int type, int msize, int *kind, int *arg, int64_t *off)
{
  const int size = msize ? msize : vz_size(type);
  VzVal b = a;
  if (a.kind == S_PIV)
  {
    /* through a pointer stepped by the element size: its value at the loop's
     * start is the base, the elements done the index */
    if (!z->ivs[a.c].ptr || z->ivs[a.c].step != size)
      return 0;
    VzVal base = vz_mk(S_UNI);
    base.op = z->ivs[a.c].rd;
    base.bt = IROP_BTYPE_INT64;
    int64_t delta;
    *kind = VN_LOAD;
    *arg = vz_arg(z, base, 1, &delta);
    if (*arg < 0)
      return 0;
    *off = a.off + delta;
    return *off == (int32_t)*off;
  }
  if (a.kind == S_ADDR)
  {
    if ((1 << a.s) != size)
      return 0;
    b.kind = S_UNI;
    *kind = VN_LOAD;
  }
  else if (a.kind == S_UNI)
    *kind = VN_LOAD_UNI;
  else
    return 0;
  if (!vz_base_ok(b))
    return 0;
  int64_t delta;
  *arg = vz_arg(z, b, 1, &delta);
  if (*arg < 0)
    return 0;
  *off = a.off + delta + (a.kind == S_ADDR ? (int64_t)a.c * size : 0);
  return *off == (int32_t)*off;
}

static int vz_index_val(VzVal v, int *c, int *s)
{
  if (v.kind == S_IVX)
    *c = v.c, *s = 0;
  else if (v.kind == S_IVS)
    *c = v.c, *s = v.s;
  else
    return 0;
  return 1;
}

/* uniform base b + ((long)(i + c) << s) */
static VzVal vz_addr(VzVal b, int c, int s)
{
  VzVal a = b;
  a.kind = S_ADDR;
  a.c = c;
  a.s = s;
  return a;
}

/* operand o read through a temp's address (T***DEREF*** in an ALU op): the
 * element load it is, into *v.  0 when o is no such read; -1 when it is
 * one the loop cannot take. */
static int vz_access_m(Vz *z, VzVal a, int type, int msize, int *kind, int *arg, int64_t *off);
static int vz_elem_type(Vz *z, int btype);
static int vz_msize(Vz *z, int btype);
static int vz_nsize(const TCCVNode *n);

static int vz_deref(Vz *z, IROperand o, VzVal *v)
{
  if (irop_is_none(o) || !o.is_lval || o.tag != IROP_TAG_VREG || vz_varlike(o) >= 0 || irop_get_vreg(o) < 0)
    return 0;
  IROperand ao = o;
  ao.is_lval = 0;
  ao.btype = IROP_BTYPE_INT64;
  const VzVal av = vz_val(z, ao);
  const int type = vz_elem_type(z, o.btype), msize = vz_msize(z, o.btype);
  int kind, arg;
  int64_t off;
  if (type < 0 || !vz_access_m(z, av, type, msize, &kind, &arg, &off))
    return -1;
  VzVal r = vz_mk(S_VEC);
  r.node = vz_node(z, kind, type, msize, arg, -1, msize ? !o.is_unsigned : -1, off);
  if (r.node < 0)
    return -1;
  r.ext = msize ? 8 * msize | (o.is_unsigned ? 0x100 : 0) : 0;
  /* (the predicated-load rule: as for a LOAD's) */
  const TCCVNode *ln = &z->L.n[r.node];
  VzAccess acc = {ln->kind, ln->arg, vz_nsize(ln), ln->imm, z->cur};
  VzAccess *list = z->cur == VZ_P_TRUE ? z->uload : z->pload;
  int *nl = z->cur == VZ_P_TRUE ? &z->nuload : &z->npload;
  if (*nl == (z->cur == VZ_P_TRUE ? TCC_VL_MAX_NODES : VZ_MAX_PLOADS))
    return -1;
  list[(*nl)++] = acc;
  *v = r;
  return 1;
}

/* ---- int lanes over char/short values ------------------------------------ */

/* v read through an operand of a char/short btype: the IR reads a register
 * home extended by the reader's type, so the lanes get that extension (an
 * AND, or a shift pair) unless they hold it already.  zext: as ZEXT reads. */
static VzVal vz_xop(Vz *z, VzVal v, IROperand o, int zext)
{
  if (vz_narrow(z->itype) || (o.btype != IROP_BTYPE_INT8 && o.btype != IROP_BTYPE_INT16) ||
      (v.kind != S_VEC && v.kind != S_IV) || (v.kind == S_VEC && z->L.n[v.node].type != VL_I32))
    return v;
  const int bits = o.btype == IROP_BTYPE_INT8 ? 8 : 16, uns = zext || o.is_unsigned;
  const int want = bits | (uns ? 0x100 : 0);
  if (v.kind == S_VEC && v.ext == want)
    return v;
  int x = vz_vec(z, v, VL_I32);
  if (x < 0)
    return vz_mk(S_NONE);
  if (uns)
  {
    const int m = vz_node(z, VN_CONST, VL_I32, 0, -1, -1, -1, (1 << bits) - 1);
    x = m < 0 ? -1 : vz_node(z, VN_BIN, VL_I32, TCCIR_OP_AND, -1, x, m, 0);
  }
  else
  {
    x = vz_node(z, VN_BIN, VL_I32, TCCIR_OP_SHL, -1, x, -1, 32 - bits);
    x = x < 0 ? -1 : vz_node(z, VN_BIN, VL_I32, TCCIR_OP_SAR, -1, x, -1, 32 - bits);
  }
  if (x < 0)
    return vz_mk(S_NONE);
  VzVal r = vz_mk(S_VEC);
  r.node = x;
  r.ext = want;
  return r;
}

/* ---- predicates (if-conversion) ------------------------------------------ */

static int vz_pred_and(Vz *z, int parent, int mask, int neg)
{
  if (parent == VZ_P_NONE)
    return VZ_P_NONE;
  for (int p = 0; p < z->npred; p++)
    if (z->pred[p].parent == parent && z->pred[p].mask == mask && z->pred[p].neg == neg)
      return p;
  if (z->npred == VZ_MAX_PREDS)
    return VZ_P_NONE - 1; /* full */
  z->pred[z->npred] = (VzPred){parent, mask, neg, -1};
  return z->npred++;
}

/* the predicate's mask node (TRUE: -2) */
static int vz_pred_mask(Vz *z, int p)
{
  if (p == VZ_P_TRUE)
    return -2;
  if (p < 0)
    return -1;
  VzPred *pr = &z->pred[p];
  if (pr->node >= 0)
    return pr->node;
  int m = pr->mask;
  if (pr->neg)
  {
    /* the comparison's opposite */
    const TCCVNode *c = &z->L.n[m];
    /* (FP: cmpps' predicates come in opposite pairs 0/4, 1/5, 2/6) */
    m = vz_node(z, VN_CMP, c->type, 0, -1, c->a, c->b, c->imm & 8 ? c->imm ^ 0x40 : c->imm ^ 1);
  }
  if (m >= 0 && pr->parent != VZ_P_TRUE)
  {
    const int pm = vz_pred_mask(z, pr->parent);
    m = pm < 0 ? -1 : vz_node(z, VN_BIN, z->L.n[m].type, TCCIR_OP_AND, -1, pm, m, 0);
  }
  pr->node = m;
  return m;
}

/* the paths of the n predicates p[]: each diamond's two arms give back
 * their parent, until no pair does (then an OR of the masks) */
static int vz_pred_join(Vz *z, int *p, int n)
{
  for (int changed = 1; changed;)
  {
    changed = 0;
    for (int a = 0; a < n && !changed; a++)
    {
      if (p[a] == VZ_P_TRUE)
        return VZ_P_TRUE;
      if (p[a] < 0)
        return VZ_P_NONE - 1;
      for (int b = a + 1; b < n && !changed; b++)
      {
        const VzPred *x = &z->pred[p[a]], *y = p[b] >= 0 ? &z->pred[p[b]] : NULL;
        if (p[b] == p[a])
          p[b] = p[--n], changed = 1;
        else if (y && x->mask >= 0 && x->parent == y->parent && x->mask == y->mask && x->neg != y->neg)
        {
          p[a] = x->parent;
          p[b] = p[--n];
          changed = 1;
        }
      }
    }
  }
  if (n == 1)
    return p[0];
  int o = -1;
  for (int a = 0; a < n; a++)
  {
    const int m = vz_pred_mask(z, p[a]);
    if (m < 0)
      return VZ_P_NONE - 1;
    o = o < 0 ? m : vz_node(z, VN_BIN, z->L.n[m].type, TCCIR_OP_OR, -1, o, m, 0);
    if (o < 0)
      return VZ_P_NONE - 1;
  }
  if (z->npred == VZ_MAX_PREDS)
    return VZ_P_NONE - 1;
  z->pred[z->npred] = (VzPred){VZ_P_NONE, -1, 0, o};
  return z->npred++;
}

static int vz_same_sym(VzVal a, VzVal b)
{
  return a.kind == b.kind && a.c == b.c && a.s == b.s && a.node == b.node && a.scal == b.scal && a.off == b.off &&
         a.pend == b.pend && (a.kind != S_UNI && a.kind != S_ADDR ? 1 : a.scal >= 0 || vz_same_op(a.op, b.op));
}

/* the lane type to blend a and b in */
static int vz_blend_type(Vz *z, VzVal a, VzVal b)
{
  if (a.kind == S_VEC)
    return z->L.n[a.node].type;
  if (b.kind == S_VEC)
    return z->L.n[b.node].type;
  const VzVal u = a.kind == S_UNI ? a : b;
  if (u.kind == S_UNI && vz_fp_kind(u.bt))
    return u.bt == IROP_BTYPE_FLOAT32 ? VL_F32 : VL_F64;
  return z->itype;
}

/* vr is now r under the current predicate: where it held a value, the
 * lanes off the predicate keep it */
static int vz_def_val(Vz *z, int32_t vr, VzVal r)
{
  VzSym *s = vr >= 0 ? vz_find(z, vr) : NULL;
  if (z->cur == VZ_P_TRUE || !s)
  {
    if (s && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
    {
      s->v = r; /* defined again after its arms */
      return 1;
    }
    return vz_set(z, vr, r);
  }
  const VzVal old = s->v;
  if (vz_same_sym(old, r))
    return 1;
  const int type = vz_blend_type(z, r, old);
  const int a = vz_vec(z, r, type), b = vz_vec(z, old, type), m = vz_pred_mask(z, z->cur);
  if (a < 0 || b < 0 || m < 0)
    return 0;
  const int sel = vz_node(z, VN_SEL, type, 0, -1, a, b, 0);
  if (sel < 0)
    return 0;
  z->L.n[sel].m = (int16_t)m;
  z->L.n[sel].uni = z->L.n[a].uni && z->L.n[b].uni && z->L.n[m].uni;
  VzVal v = vz_mk(S_VEC);
  v.node = sel;
  s->v = v;
  return 1;
}

/* a mask for `cond` (JUMPIF's) on the values the CMP before compared */
static int vz_cond_mask(Vz *z, int cond)
{
  if (z->itype == VL_I32 && (z->cmp_bt == IROP_BTYPE_FLOAT32 || z->cmp_bt == IROP_BTYPE_FLOAT64))
  {
    /* after FCMP the backends read LT/LE/EQ ordered, NE/GE/GT unordered-or
     * (fcmp_cc): cmpps lt 1, le 2, eq 0, neq 4, nlt 5, nle 6 */
    int pr;
    switch (cond)
    {
    case TOK_LT: case TOK_ULT: pr = 1; break;
    case TOK_LE: case TOK_ULE: pr = 2; break;
    case TOK_EQ: pr = 0; break;
    case TOK_NE: pr = 4; break;
    case TOK_GE: case TOK_UGE: pr = 5; break;
    case TOK_GT: case TOK_UGT: pr = 6; break;
    default: return -1;
    }
    const int type = z->cmp_bt == IROP_BTYPE_FLOAT32 ? VL_F32 : VL_F64;
    const int a = vz_vec(z, z->cmp_v1, type), b = vz_vec(z, z->cmp_v2, type);
    if (a < 0 || b < 0)
      return -1;
    return vz_node(z, VN_CMP, type, 0, -1, a, b, 8 | pr << 4);
  }
  if (z->itype != VL_I32 || !(z->cmp_bt == IROP_BTYPE_INT32 || (z->widen && vz_int_bt(z, z->cmp_bt))))
    return -1;
  int swap = 0, neg = 0, uns = 0, eq = 0;
  switch (cond)
  {
  case TOK_GT: break;
  case TOK_LT: swap = 1; break;
  case TOK_GE: swap = 1, neg = 1; break;
  case TOK_LE: neg = 1; break;
  case TOK_UGT: uns = 1; break;
  case TOK_ULT: uns = 1, swap = 1; break;
  case TOK_UGE: uns = 1, swap = 1, neg = 1; break;
  case TOK_ULE: uns = 1, neg = 1; break;
  case TOK_EQ: eq = 1; break;
  case TOK_NE: eq = 1, neg = 1; break;
  default: return -1;
  }
  const int a = vz_vec(z, z->cmp_v1, VL_I32), b = vz_vec(z, z->cmp_v2, VL_I32);
  if (a < 0 || b < 0)
    return -1;
  return vz_node(z, VN_CMP, VL_I32, 0, -1, swap ? b : a, swap ? a : b, neg | uns << 1 | eq << 2);
}

/* ---- the body walk ---------------------------------------------------------- */

/* char/short lanes: v << a, pending (a right shift by a may undo it) */
static VzVal vz_nshl(Vz *z, VzVal v, int a)
{
  if (v.pend || (v.kind != S_VEC && v.kind != S_IV) || a < 0 || a > 31)
    return vz_mk(S_NONE);
  (void)z;
  v.pend = a;
  return v;
}

/* char/short lanes: v >> a (either kind): only undoing v's pending << a
 * with the lanes' bits inside the 32 - a kept -- the extension of a
 * narrowed value, which leaves the low bits as they were */
static VzVal vz_nshr(Vz *z, VzVal v, int a)
{
  const int w = z->itype == VL_I8 ? 8 : 16;
  if (!v.pend || v.pend != a || 32 - a < w)
    return vz_mk(S_NONE);
  v.pend = 0;
  return v;
}

static int vz_walk(Vz *z)
{
  TCCIRState *ir = z->ir;
  int reduced = 0;
  z->cur = VZ_P_TRUE;
  z->cmp_k = -1;
  for (int k = z->lo; k <= z->hi; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    vz_at = k;
    int *in = &z->incoming[VZ_JOIN * (k - z->lo)];
    if (in[0] != VZ_P_NONE)
    {
      int p[VZ_JOIN + 1], n = 0;
      if (z->cur != VZ_P_NONE)
        p[n++] = z->cur;
      for (int j = 0; j < VZ_JOIN && in[j] != VZ_P_NONE; j++)
        p[n++] = in[j];
      z->cur = vz_pred_join(z, p, n);
    }
    if (z->cur < VZ_P_NONE)
      VZ_FAIL();
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (z->cur == VZ_P_NONE)
      VZ_FAIL(); /* no path reaches it */
    if (q->op == TCCIR_OP_CMP || q->op == TCCIR_OP_TEST_ZERO || q->op == TCCIR_OP_FCMP)
    {
      /* (TEST_ZERO x: x against 0) */
      const IROperand c1 = tcc_ir_op_get_src1(ir, q);
      z->cmp_v1 = vz_val(z, c1);
      if (q->op != TCCIR_OP_TEST_ZERO)
        z->cmp_v2 = vz_val(z, tcc_ir_op_get_src2(ir, q));
      else
      {
        z->cmp_v2 = vz_mk(S_UNI);
        z->cmp_v2.op = irop_make_imm32(-1, 0, c1.btype);
        z->cmp_v2.bt = c1.btype;
      }
      if (z->widen)
      {
        z->cmp_v1 = vz_xop(z, z->cmp_v1, c1, 0);
        if (q->op != TCCIR_OP_TEST_ZERO)
          z->cmp_v2 = vz_xop(z, z->cmp_v2, tcc_ir_op_get_src2(ir, q), 0);
      }
      z->cmp_bt = c1.btype;
      z->cmp_k = k;
      continue;
    }
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF)
    {
      /* a forward branch inside the body: its target's paths */
      const int t = (int)tcc_ir_op_dest_imm(ir, q);
      if (t <= k || t > z->hi)
        VZ_FAIL();
      int taken = z->cur;
      if (q->op == TCCIR_OP_JUMPIF)
      {
        int c = k - 1;
        while (c > z->cmp_k && ir->compact_instructions[c].op == TCCIR_OP_NOP)
          c--;
        if (c != z->cmp_k)
          VZ_FAIL();
        const int m = vz_cond_mask(z, (int)tcc_ir_op_src1_imm(ir, q));
        if (m < 0)
          VZ_FAIL();
        taken = vz_pred_and(z, z->cur, m, 0);
        z->cur = vz_pred_and(z, z->cur, m, 1);
      }
      else
        z->cur = VZ_P_NONE;
      if (taken < VZ_P_NONE || z->cur < VZ_P_NONE)
        VZ_FAIL();
      if (taken != VZ_P_NONE)
      {
        int *tin = &z->incoming[VZ_JOIN * (t - z->lo)], j = 0;
        while (j < VZ_JOIN && tin[j] != VZ_P_NONE)
          j++;
        if (j == VZ_JOIN)
          VZ_FAIL();
        tin[j] = taken;
      }
      continue;
    }
    /* a shifted second operand (the backends' barrel shift): char/short
     * lanes only, on a lane op */
    const uint8_t bs = tcc_ir_barrel_shift_at(ir, q);
    if (bs && (q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB && q->op != TCCIR_OP_AND && q->op != TCCIR_OP_OR &&
               q->op != TCCIR_OP_XOR && q->op != TCCIR_OP_MUL))
      VZ_FAIL();
    const IROperand d = vz_slot(ir, q, 0), s1 = vz_slot(ir, q, 1), s2 = vz_slot(ir, q, 2);
    const int32_t dv = vz_qdef(ir, q);
    const int dvar = dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR;
    /* a variable may only be i (the increment), acc (the reduction) or
     * local to the body */
    if (dvar && dv != z->iv && dv != z->acc && !vz_is_local(z, dv) && vz_ivx(z, dv) < 0)
      VZ_FAIL();
    VzVal v1 = vz_val(z, s1), v2 = vz_val(z, s2), r = vz_mk(S_NONE);
    if (q->op != TCCIR_OP_LOAD && q->op != TCCIR_OP_LOAD_INDEXED && q->op != TCCIR_OP_STORE &&
        q->op != TCCIR_OP_STORE_INDEXED)
    {
      /* an operand read from memory: its element load */
      if (vz_deref(z, s1, &v1) < 0 || vz_deref(z, s2, &v2) < 0)
        VZ_FAIL();
    }
    if (z->widen && q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_STORE_INDEXED)
    {
      v1 = vz_xop(z, v1, s1, q->op == TCCIR_OP_ZEXT);
      v2 = vz_xop(z, v2, s2, 0);
    }
    if (bs && !vz_narrow(z->itype))
    {
      /* int lanes: the shift as a lane op on the second operand */
      const int type = (bs >> 5) & 7, amount = bs & 31;
      const int x = (v2.kind == S_VEC || v2.kind == S_IV) && type >= 1 && type <= 3 && d.btype != IROP_BTYPE_INT64
                        ? vz_vec(z, v2, VL_I32)
                        : -1;
      const int sh = x < 0 ? -1
                           : !amount ? x
                                     : vz_node(z, VN_BIN, VL_I32,
                                               type == 1 ? TCCIR_OP_SHL : type == 2 ? TCCIR_OP_SHR : TCCIR_OP_SAR, -1,
                                               x, -1, amount);
      if (sh < 0 || dv == z->iv || dv == z->acc)
        VZ_FAIL();
      v2 = vz_mk(S_VEC);
      v2.node = sh;
    }
    else if (bs)
    {
      const int type = (bs >> 5) & 7, amount = bs & 31;
      v2 = type == 1 ? vz_nshl(z, v2, amount) : type == 2 || type == 3 ? vz_nshr(z, v2, amount) : vz_mk(S_NONE);
      if (v2.kind == S_NONE || v2.kind == S_UNI || dv == z->iv || dv == z->acc || d.btype == IROP_BTYPE_INT64)
        VZ_FAIL();
    }
    switch (q->op)
    {
    case TCCIR_OP_ASSIGN:
    case TCCIR_OP_ZEXT:
    case TCCIR_OP_LOAD:
      if (dv == z->iv || dv == z->acc)
        VZ_FAIL();
      if (q->op == TCCIR_OP_LOAD && s1.is_lval && s1.tag == IROP_TAG_VREG && vz_var_vr(s1) < 0)
      {
        /* an element load through its address (computed in the body, or
         * invariant: one element) */
        IROperand ao = s1;
        ao.is_lval = 0;
        ao.btype = IROP_BTYPE_INT64; /* the address (the operand names the element's type) */
        const VzVal av = vz_val(z, ao);
        const int type = vz_elem_type(z, s1.btype), msize = vz_msize(z, s1.btype);
        int kind, arg;
        int64_t off;
        if (type < 0 || d.btype != s1.btype || !vz_access_m(z, av, type, msize, &kind, &arg, &off))
          VZ_FAIL();
        r = vz_mk(S_VEC);
        r.node = vz_node(z, kind, type, msize, arg, -1, msize ? !s1.is_unsigned : -1, off);
        r.ext = msize ? 8 * msize | (s1.is_unsigned ? 0x100 : 0) : 0;
        if (r.node < 0)
          VZ_FAIL();
        break;
      }
      if (v1.kind == S_NONE)
        VZ_FAIL();
      r = v1;
      if (q->op == TCCIR_OP_ZEXT || d.btype != s1.btype)
      {
        if (v1.kind == S_IV && d.btype == IROP_BTYPE_INT64)
          r.kind = S_IV64;
        else if (v1.kind == S_VEC && (vz_narrow(z->itype) || z->widen) && vz_int_bt(z, d.btype) &&
                 vz_int_bt(z, s1.btype))
          ; /* a char/short widened or narrowed: the same low bits (int lanes:
             * the reader's extension follows at its use, vz_xop) */
        else if (v1.kind == S_PIV && q->op == TCCIR_OP_ASSIGN && !vz_fp_kind(d.btype))
          ; /* a pointer copied (x86_64 types some address temps INT32): only
             * ever an address or its own step -- never a lane value */
        else if (v1.kind == S_UNI && !vz_fp_kind(d.btype) && !vz_fp_kind(s1.btype) && !s1.is_lval)
        {
          r = vz_uni_op(z, k, v1, v2, 1);
          if (r.kind == S_NONE)
            VZ_FAIL();
        }
        else
          VZ_FAIL();
      }
      else if (v1.kind == S_UNI)
        r.bt = d.btype;
      break;
    case TCCIR_OP_LOAD_INDEXED:
    {
      const IROperand sc = tcc_ir_op_get_scale(ir, q);
      const int type = vz_elem_type(z, d.btype), msize = vz_msize(z, d.btype);
      int c, s, kind, arg;
      int64_t off;
      if (type < 0 || !irop_is_immediate(sc) || (v1.kind != S_UNI && v1.kind != S_PIV))
        VZ_FAIL();
      if (v1.kind == S_PIV)
      {
        /* p[k]: the pointer, a constant further */
        VzVal b = v1;
        if (!vz_uni_imm(v2))
          VZ_FAIL();
        b.off += (int64_t)irop_get_imm32(v2.op) << irop_get_imm32(sc);
        if (!vz_access_m(z, b, type, msize, &kind, &arg, &off))
          VZ_FAIL();
      }
      else if (vz_index_val(v2, &c, &s) && s == 0)
      {
        if (!vz_access_m(z, vz_addr(v1, c, (int)irop_get_imm32(sc)), type, msize, &kind, &arg, &off))
          VZ_FAIL();
      }
      else if (vz_uni_imm(v2))
      {
        VzVal b = v1;
        b.off += (int64_t)irop_get_imm32(v2.op) << irop_get_imm32(sc);
        if (!vz_access_m(z, b, type, msize, &kind, &arg, &off))
          VZ_FAIL();
      }
      else
        VZ_FAIL();
      r = vz_mk(S_VEC);
      r.node = vz_node(z, kind, type, msize, arg, -1, msize ? !d.is_unsigned : -1, off);
      r.ext = msize ? 8 * msize | (d.is_unsigned ? 0x100 : 0) : 0;
      if (r.node < 0)
        VZ_FAIL();
      break;
    }
    case TCCIR_OP_STORE_INDEXED:
    case TCCIR_OP_STORE:
    {
      /* STORE_INDEXED: dest base, src1 value, src2 index;  STORE: dest the
       * address (lval), src1 value -- or the variable itself: a write */
      if (q->op == TCCIR_OP_STORE && dv >= 0)
      {
        r = v1;
        break;
      }
      const int mbt = q->op == TCCIR_OP_STORE ? d.btype : s1.btype;
      const int type = vz_elem_type(z, mbt), msize = vz_msize(z, mbt);
      int kind, arg;
      int64_t off;
      if (type < 0)
        VZ_FAIL();
      if (q->op == TCCIR_OP_STORE_INDEXED)
      {
        const IROperand sc = tcc_ir_op_get_scale(ir, q);
        IROperand bo = d;
        if (vz_var_vr(bo) < 0 && bo.tag == IROP_TAG_VREG)
          bo.is_lval = 0;
        const VzVal b = vz_val(z, bo);
        int c, s;
        if (b.kind == S_PIV && irop_is_immediate(sc) && vz_uni_imm(v2))
        {
          VzVal a = b;
          a.off += (int64_t)irop_get_imm32(v2.op) << irop_get_imm32(sc);
          if (!vz_access_m(z, a, type, msize, &kind, &arg, &off))
            VZ_FAIL();
        }
        else if (b.kind != S_UNI || !irop_is_immediate(sc) || !vz_index_val(v2, &c, &s) || s ||
                 !vz_access_m(z, vz_addr(b, c, (int)irop_get_imm32(sc)), type, msize, &kind, &arg, &off))
          VZ_FAIL();
      }
      else
      {
        if (!d.is_lval || d.tag != IROP_TAG_VREG || vz_var_vr(d) >= 0 ||
            (d.btype != s1.btype && !((vz_narrow(type) || msize) && vz_int_bt(z, s1.btype))))
          VZ_FAIL();
        IROperand ao = d;
        ao.is_lval = 0;
        ao.btype = IROP_BTYPE_INT64;
        if (!vz_access_m(z, vz_val(z, ao), type, msize, &kind, &arg, &off))
          VZ_FAIL();
      }
      if (kind != VN_LOAD || z->cur != VZ_P_TRUE)
        VZ_FAIL(); /* a store to one element every iteration, or not in all */
      const int val = vz_vec(z, v1, type);
      if (val < 0 || vz_node(z, VN_STORE, type, msize, arg, val, -1, off) < 0)
        VZ_FAIL();
      continue;
    }
    case TCCIR_OP_SHL:
    case TCCIR_OP_SAR:
    case TCCIR_OP_SHR:
    {
      if (v1.kind == S_UNI && v2.kind == S_UNI && (d.btype == IROP_BTYPE_INT32 || d.btype == IROP_BTYPE_INT64))
      {
        r = vz_uni_op(z, k, v1, v2, 2);
        if (r.kind == S_NONE)
          VZ_FAIL();
        break;
      }
      if (!irop_is_immediate(s2))
        VZ_FAIL();
      const int amount = (int)irop_get_imm32(s2);
      if (q->op == TCCIR_OP_SHL && (v1.kind == S_IV || v1.kind == S_IV64) && amount == 32 &&
          d.btype == IROP_BTYPE_INT64)
      {
        r = v1, r.kind = S_IVSHL32;
        break;
      }
      if (q->op == TCCIR_OP_SAR && v1.kind == S_IVSHL32 && amount == 32)
      {
        r = v1, r.kind = S_IVX;
        break;
      }
      if (q->op == TCCIR_OP_SHL && v1.kind == S_IVX && amount >= 0 && amount <= 3 && d.btype == IROP_BTYPE_INT64)
      {
        r = v1, r.kind = S_IVS, r.s = amount;
        break;
      }
      if (!vz_int_bt(z, d.btype) || amount < 0 || amount > 31)
        VZ_FAIL();
      if (vz_narrow(z->itype))
      {
        /* char/short lanes: << waits (a later >> by as much may undo it);
         * a right shift reads high bits otherwise */
        r = q->op == TCCIR_OP_SHL ? vz_nshl(z, v1, amount) : vz_nshr(z, v1, amount);
        if (r.kind == S_NONE)
          VZ_FAIL();
        break;
      }
      const int a = vz_vec(z, v1, z->itype);
      if (a < 0)
        VZ_FAIL();
      r = vz_mk(S_VEC);
      r.node = vz_node(z, VN_BIN, z->itype, q->op, -1, a, -1, amount);
      if (r.node < 0)
        VZ_FAIL();
      break;
    }
    case TCCIR_OP_ADD:
    case TCCIR_OP_SUB:
    case TCCIR_OP_MUL:
    case TCCIR_OP_AND:
    case TCCIR_OP_OR:
    case TCCIR_OP_XOR:
    {
      /* a pointer / counter +- a constant */
      if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && v1.kind == S_PIV && vz_uni_imm(v2) && !bs)
      {
        r = v1;
        r.off += q->op == TCCIR_OP_ADD ? irop_get_imm64_ex(ir, v2.op) : -irop_get_imm64_ex(ir, v2.op);
        break;
      }
      /* the increment: i = i + 1 */
      if (dv == z->iv)
      {
        if (q->op != TCCIR_OP_ADD || z->cur != VZ_P_TRUE || z->incremented || v1.kind != S_IV || v1.c || !irop_is_immediate(s2) ||
            irop_get_imm32(s2) != 1)
          VZ_FAIL();
        z->incremented = 1;
        z->iv_dest = d;
        continue;
      }
      /* the reduction: acc = acc OP value */
      if (dv >= 0 && dv == z->acc)
      {
        if (reduced || d.btype != IROP_BTYPE_INT32 || q->op == TCCIR_OP_SUB || z->itype != VL_I32 ||
            z->cur != VZ_P_TRUE)
          VZ_FAIL();
        IROperand other;
        VzVal ov;
        if (vz_var_vr(s1) == dv)
          other = s2, ov = v2;
        else if (vz_var_vr(s2) == dv)
          other = s1, ov = v1;
        else
          VZ_FAIL();
        if (vz_var_vr(other) == dv)
          VZ_FAIL();
        /* (ov: already read -- a deref'd operand is its load, the widen
         * extension applied) */
        const int val = vz_vec(z, ov, VL_I32);
        if (val < 0)
          VZ_FAIL();
        reduced = 1;
        z->L.red = val;
        z->L.red_op = q->op;
        z->acc_dest = d;
        continue;
      }
      if (d.btype == IROP_BTYPE_INT64)
      {
        /* address arithmetic: base + index, +- a constant */
        const int sub = q->op == TCCIR_OP_SUB;
        int c, s;
        if (!sub && q->op != TCCIR_OP_ADD)
          ;
        else if (!sub && vz_index_val(v2, &c, &s) && v1.kind == S_UNI && !vz_uni_imm(v1))
        {
          r = vz_addr(v1, c, s);
          break;
        }
        else if (!sub && vz_index_val(v1, &c, &s) && v2.kind == S_UNI && !vz_uni_imm(v2))
        {
          r = vz_addr(v2, c, s);
          break;
        }
        else if ((v1.kind == S_ADDR || (v1.kind == S_UNI && !vz_uni_imm(v1))) && vz_uni_imm(v2))
        {
          r = v1;
          r.off += sub ? -irop_get_imm64_ex(ir, v2.op) : irop_get_imm64_ex(ir, v2.op);
          break;
        }
      }
      if (d.btype != IROP_BTYPE_INT32 && d.btype != IROP_BTYPE_INT64)
        VZ_FAIL();
      /* i + c stays symbolic (an index or an iota) */
      if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && d.btype == IROP_BTYPE_INT32 && v1.kind == S_IV &&
          vz_uni_imm(v2))
      {
        r = v1;
        r.c += q->op == TCCIR_OP_ADD ? (int)irop_get_imm32(v2.op) : -(int)irop_get_imm32(v2.op);
        break;
      }
      /* invariant: a scalar, computed once before the loop */
      if (v1.kind == S_UNI && v2.kind == S_UNI)
      {
        r = vz_uni_op(z, k, v1, v2, 2);
        if (r.kind == S_NONE)
          VZ_FAIL();
        break;
      }
      if (!vz_int_bt(z, d.btype))
        VZ_FAIL();
      const int a = vz_vec(z, v1, z->itype), b = vz_vec(z, v2, z->itype);
      if (a < 0 || b < 0)
        VZ_FAIL();
      r = vz_mk(S_VEC);
      r.node = vz_node(z, VN_BIN, z->itype, q->op, -1, a, b, 0);
      if (r.node < 0)
        VZ_FAIL();
      break;
    }
    case TCCIR_OP_FADD:
    case TCCIR_OP_FSUB:
    case TCCIR_OP_FMUL:
    case TCCIR_OP_FDIV:
    {
      const int type = vz_elem_type(z, d.btype);
      if (type != VL_F32 && type != VL_F64)
        VZ_FAIL();
      const int a = vz_vec(z, v1, type), b = vz_vec(z, v2, type);
      if (a < 0 || b < 0)
        VZ_FAIL();
      r = vz_mk(S_VEC);
      r.node = vz_node(z, VN_BIN, type, q->op, -1, a, b, 0);
      if (r.node < 0)
        VZ_FAIL();
      break;
    }
    case TCCIR_OP_FNEG:
    {
      const int type = vz_elem_type(z, d.btype);
      if (type != VL_F32 && type != VL_F64)
        VZ_FAIL();
      const int a = vz_vec(z, v1, type);
      r = vz_mk(S_VEC);
      r.node = a < 0 ? -1 : vz_node(z, VN_NEG, type, 0, -1, a, -1, 0);
      if (r.node < 0)
        VZ_FAIL();
      break;
    }
    case TCCIR_OP_UBFX:
    case TCCIR_OP_SBFX:
    {
      /* int lanes: (x >> lsb) in `width` bits, zero / sign extended -- two
       * lane shifts.  src2 packs lsb (bits 0-4) and width (5-9, 0 = 8). */
      if (vz_narrow(z->itype) || !irop_is_immediate(s2) || d.btype != IROP_BTYPE_INT32 || irop_is_64bit(s1))
        VZ_FAIL();
      const int param = (int)irop_get_imm32(s2);
      const int lsb = param & 31, width = ((param >> 5) & 31) ? (param >> 5) & 31 : 8;
      if (param & ~0x3FF || lsb + width > 32)
        VZ_FAIL();
      int x = vz_vec(z, v1, VL_I32);
      if (x >= 0 && 32 - lsb - width)
        x = vz_node(z, VN_BIN, VL_I32, TCCIR_OP_SHL, -1, x, -1, 32 - lsb - width);
      if (x >= 0 && 32 - width)
        x = vz_node(z, VN_BIN, VL_I32, q->op == TCCIR_OP_UBFX ? TCCIR_OP_SHR : TCCIR_OP_SAR, -1, x, -1, 32 - width);
      if (x < 0)
        VZ_FAIL();
      r = vz_mk(S_VEC);
      r.node = x;
      break;
    }
    case TCCIR_OP_CVT_ITOF:
    case TCCIR_OP_CVT_FTOI:
    {
      const int itof = q->op == TCCIR_OP_CVT_ITOF;
      const int from = itof ? VL_I32 : VL_F32, to = itof ? VL_F32 : VL_I32;
      if (s1.btype != (itof ? IROP_BTYPE_INT32 : IROP_BTYPE_FLOAT32) ||
          d.btype != (itof ? IROP_BTYPE_FLOAT32 : IROP_BTYPE_INT32) || s1.is_unsigned || d.is_unsigned)
        VZ_FAIL();
      const int a = vz_vec(z, v1, from);
      r = vz_mk(S_VEC);
      r.node = a < 0 ? -1 : vz_node(z, VN_CVT, to, 0, -1, a, -1, 0);
      if (r.node < 0)
        VZ_FAIL();
      break;
    }
    default:
      if (vz_debug)
        fprintf(stderr, "vz: %s: op %s\n", funcname, tcc_ir_get_op_name((TccIrOp)q->op));
      VZ_FAIL();
    }
    /* the loads' elements: one under a predicate must be read by every
     * iteration too (the vector loop reads it in every lane) */
    if (r.kind == S_VEC && (z->L.n[r.node].kind == VN_LOAD || z->L.n[r.node].kind == VN_LOAD_UNI))
    {
      const TCCVNode *ln = &z->L.n[r.node];
      VzAccess acc = {ln->kind, ln->arg, vz_nsize(ln), ln->imm, z->cur};
      VzAccess *list = z->cur == VZ_P_TRUE ? z->uload : z->pload;
      int *nl = z->cur == VZ_P_TRUE ? &z->nuload : &z->npload;
      if (*nl == (z->cur == VZ_P_TRUE ? TCC_VL_MAX_NODES : VZ_MAX_PLOADS))
        VZ_FAIL();
      list[(*nl)++] = acc;
    }
    {
      /* an induction variable's one step: its start value + step */
      const int j = vz_ivx(z, dv);
      if (j >= 0)
      {
        if (r.kind != S_PIV || r.c != j || r.off != z->ivs[j].step || z->ivs[j].inc || z->cur != VZ_P_TRUE)
          VZ_FAIL();
        z->ivs[j].inc = 1;
        continue;
      }
    }
    if (dv < 0 || !vz_def_val(z, dv, r))
      VZ_FAIL();
  }
  for (int j = 0; j < z->nivs; j++)
    if (!z->ivs[j].inc)
      VZ_FAIL();
  if ((z->trip == VL_TRIP_LT && !z->incremented) || (z->acc >= 0 && !reduced) || z->cur != VZ_P_TRUE)
    VZ_FAIL();
  for (int p = 0; p < z->npload; p++)
  {
    /* the arms reading that element cover every path */
    int preds[VZ_MAX_PLOADS], np = 0;
    for (int o = 0; o < z->npload; o++)
      if (z->pload[o].kind == z->pload[p].kind && z->pload[o].arg == z->pload[p].arg &&
          z->pload[o].imm == z->pload[p].imm && z->pload[o].size == z->pload[p].size)
        preds[np++] = z->pload[o].pred;
    int ok = vz_pred_join(z, preds, np) == VZ_P_TRUE;
    for (int u = 0; u < z->nuload && !ok; u++)
      ok = z->uload[u].kind == z->pload[p].kind && z->uload[u].arg == z->pload[p].arg &&
           z->uload[u].imm == z->pload[p].imm && z->uload[u].size == z->pload[p].size;
    for (int n = 0; n < z->L.nnodes && !ok; n++)
    {
      const TCCVNode *sn = &z->L.n[n];
      ok = sn->kind == VN_STORE && z->pload[p].kind == VN_LOAD && sn->arg == z->pload[p].arg &&
           sn->imm == z->pload[p].imm && vz_nsize(sn) == z->pload[p].size;
    }
    if (!ok)
      VZ_FAIL();
  }
  /* the body's temps are its own */
  for (int k = 0; k < ir->next_instruction_index; k++)
  {
    if (k >= z->lo && k <= z->hi)
      continue;
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP)
      continue;
    for (int w = 0; w < 4; w++)
    {
      const IROperand o = vz_slot(ir, q, w);
      if (!irop_is_none(o) && o.tag == IROP_TAG_VREG && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(o)) == TCCIR_VREG_TYPE_TEMP &&
          vz_find(z, irop_get_vreg(o)))
        VZ_FAIL();
    }
  }
  return 1;
}

/* the variables local to the body (first named there by a write, named
 * nowhere else); then the reduction variable: the one other variable but i
 * the body writes.  0 when there are more. */
static int vz_vars(Vz *z)
{
  TCCIRState *ir = z->ir;
  int32_t seen[32];
  int nseen = 0;
  z->acc = -1;
  for (int k = z->lo; k <= z->hi; k++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op == TCCIR_OP_NOP)
      continue;
    const int32_t dv = vz_qdef(ir, q);
    /* reads first: the operands other than the definition */
    for (int w = 0; w < 4; w++)
    {
      const IROperand o = vz_slot(ir, q, w);
      const int32_t vr = irop_is_none(o) ? -1 : irop_get_vreg(o);
      if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR || (w == 0 && vr == dv) || vz_ivx(z, vr) >= 0)
        continue;
      int s = 0;
      while (s < nseen && seen[s] != vr)
        s++;
      if (s == nseen)
      {
        if (nseen == 32)
          return 0;
        seen[nseen++] = vr; /* read before written: not local */
      }
    }
    if (dv < 0 || dv == z->iv || TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_VAR || vz_is_local(z, dv) ||
        vz_ivx(z, dv) >= 0)
      continue;
    int s = 0;
    while (s < nseen && seen[s] != dv)
      s++;
    if (s < nseen)
    {
      /* written after a read: the reduction */
      if (z->acc >= 0 && z->acc != dv)
        return 0;
      z->acc = dv;
      continue;
    }
    if (nseen < 32)
      seen[nseen++] = dv;
    else
      return 0;
    /* first a write: local, unless named outside the body */
    if (!vz_plain_var(ir, dv) || z->nlocals == VZ_MAX_LOCALS)
      return 0;
    for (int j = 0; j < ir->next_instruction_index; j++)
      if ((j < z->lo || j > z->hi) && ir->compact_instructions[j].op != TCCIR_OP_NOP &&
          vz_names(ir, &ir->compact_instructions[j], dv))
        return 0;
    z->locals[z->nlocals++] = dv;
  }
  return 1;
}

/* ---- legality and registers ---------------------------------------------- */

static int vz_size(int type)
{
  return type == VL_F64 ? 8 : type == VL_I8 ? 1 : type == VL_I16 ? 2 : 4;
}

/* the run-time checks between each store and the loop's other accesses */
static int vz_checks(Vz *z)
{
  TCCVLoop *L = &z->L;
  for (int s = 0; s < L->nnodes; s++)
  {
    const TCCVNode *S = &L->n[s];
    if (S->kind != VN_STORE)
      continue;
    for (int a = 0; a < L->nnodes; a++)
    {
      const TCCVNode *A = &L->n[a];
      if (a == s || (A->kind != VN_LOAD && A->kind != VN_LOAD_UNI && A->kind != VN_STORE))
        continue;
      if (A->kind != VN_LOAD_UNI && A->arg == S->arg && A->imm == S->imm && vz_nsize(A) == vz_nsize(S))
        continue; /* the same element, in the same iteration */
      if (A->kind == VN_LOAD && A->arg == S->arg && vz_nsize(A) == vz_nsize(S) &&
          (A->imm - S->imm) % vz_nsize(S) == 0)
      {
        /* the same array, d elements apart: a[i] = f(a[i + d]).  d > 0 reads
         * ahead what later iterations write -- fine when this lane group
         * reads before it writes (the load first) or reads past it (d >=
         * lanes); d <= -lanes reads what earlier groups wrote whole. */
        const int64_t dd = (A->imm - S->imm) / vz_nsize(S);
        if ((dd > 0 && (a < s || dd >= z->lanes)) || dd <= -z->lanes)
          continue;
      }
      if (A->kind == VN_STORE && a < s)
        continue; /* that pair is checked already */
      TCCVCheck c;
      memset(&c, 0, sizeof c);
      c.sarg = S->arg, c.soff = (int32_t)S->imm, c.ssize = (uint8_t)vz_nsize(S);
      c.aarg = A->arg, c.aoff = (int32_t)A->imm, c.asize = (uint8_t)vz_nsize(A);
      c.astride = A->kind != VN_LOAD_UNI;
      int dup = 0;
      for (int k = 0; k < L->nchecks; k++)
        dup |= !memcmp(&L->checks[k], &c, sizeof c);
      if (dup)
        continue;
      if (L->nchecks == TCC_VL_MAX_CHECKS)
        return 0;
      L->checks[L->nchecks++] = c;
    }
  }
  return 1;
}

/* SysV places for the arguments, reordered: i, bound, the bases (in
 * registers: they address the loop's accesses), the int values, the FP
 * values; a value past the registers is read from the stack. */
static int vz_place_args(Vz *z)
{
  static const int8_t gpr[6] = {TREG_RDI, TREG_RSI, TREG_RDX, TREG_RCX, TREG_R8, TREG_R9};
  int order[TCC_VL_MAX_ARGS], perm[TCC_VL_MAX_ARGS], n = 0;
  order[n++] = 0, order[n++] = 1;
  for (int pass = 0; pass < 3; pass++)
    for (int a = 2; a < z->nargs; a++)
    {
      const VzArg *g = &z->args[a];
      if (pass == 0 ? g->base : pass == 1 ? !g->base && !g->fp : !g->base && g->fp)
        order[n++] = a;
    }
  VzArg sorted[TCC_VL_MAX_ARGS];
  int ngpr = 0, nfp = 0, nstk = 0;
  for (int k = 0; k < n; k++)
  {
    const int a = order[k];
    perm[a] = k;
    sorted[k] = z->args[a];
    TCCVLoop *L = &z->L;
    L->arg_kind[k] = (uint8_t)(k < 2 ? 0 : z->args[a].fp);
    L->arg_stk[k] = -1;
    if (L->arg_kind[k] ? nfp < 8 : ngpr < 6)
      L->arg_reg[k] = L->arg_kind[k] ? (int8_t)nfp++ : gpr[ngpr++];
    else
    {
      if (k >= 2 && z->args[a].base)
        return 0;
      L->arg_reg[k] = -1;
      L->arg_stk[k] = (int16_t)(8 * nstk++);
    }
  }
  memcpy(z->args, sorted, sizeof(VzArg) * n);
  for (int k = 0; k < z->L.nnodes; k++)
    if (z->L.n[k].arg >= 0)
      z->L.n[k].arg = (int8_t)perm[z->L.n[k].arg];
  for (int k = 0; k < z->L.nchecks; k++)
  {
    z->L.checks[k].sarg = (int8_t)perm[z->L.checks[k].sarg];
    z->L.checks[k].aarg = (int8_t)perm[z->L.checks[k].aarg];
  }
  return 1;
}

/* the value operands of node n (-1: none) */
static void vz_operands(const TCCVNode *n, int ops[3])
{
  const int two = n->kind == VN_BIN || n->kind == VN_CMP || n->kind == VN_ANDN || n->kind == VN_SEL;
  ops[0] = two || n->kind == VN_NEG || n->kind == VN_CVT || n->kind == VN_STORE ? n->a : -1;
  ops[1] = two ? n->b : -1;
  ops[2] = n->kind == VN_SEL ? n->m : -1;
}

/* every value node's xmm.  Before the loop, the uniform values (FP
 * invariants in their argument registers) in order, each freed after its
 * last use there unless the loop reads it; the reduction and the iotas live
 * throughout; in the loop, each value from its definition to its last use.
 * 0 when 13 do not suffice. */
static int vz_regs(Vz *z)
{
  TCCVLoop *L = &z->L;
  int last[TCC_VL_MAX_NODES];
  uint8_t loop_live[TCC_VL_MAX_NODES];
  uint32_t busy = 0; /* xmm0..12 */
  L->iota_step = -1;
  for (int k = 0; k < L->nnodes; k++)
    if (L->n[k].kind == VN_IOTA)
    {
      L->iota_step = vz_node(z, VN_CONST, z->itype, 0, -1, -1, -1, z->lanes);
      if (L->iota_step < 0)
        return 0;
      break;
    }
  memset(loop_live, 0, sizeof loop_live);
  for (int k = 0; k < L->nnodes; k++)
    last[k] = -1;
  for (int k = 0; k < L->nnodes; k++)
  {
    const TCCVNode *n = &L->n[k];
    const int in_loop = !n->uni && n->kind != VN_IOTA;
    int ops[3];
    vz_operands(n, ops);
    for (int j = 0; j < 3; j++)
      if (ops[j] >= 0)
      {
        last[ops[j]] = k;
        loop_live[ops[j]] |= in_loop;
      }
    if (n->kind == VN_IOTA)
      loop_live[k] = 1;
  }
  if (L->red >= 0)
    last[L->red] = L->nnodes, loop_live[L->red] = 1;
  if (L->iota_step >= 0)
    loop_live[L->iota_step] = 1;
  for (int a = 2; a < z->nargs; a++)
    if (L->arg_kind[a] && L->arg_reg[a] >= 0)
      busy |= 1u << L->arg_reg[a];
  L->red_reg = -1;
#define VZ_TAKE(dst)                                                                                                   \
  do                                                                                                                   \
  {                                                                                                                    \
    int _r = 0;                                                                                                        \
    while (_r < 13 && (busy >> _r & 1))                                                                                \
      _r++;                                                                                                            \
    if (_r == 13)                                                                                                      \
      return 0;                                                                                                        \
    busy |= 1u << _r;                                                                                                  \
    (dst) = _r;                                                                                                        \
  } while (0)
#define VZ_FREE(x) (busy &= ~(1u << L->n[x].reg))
  if (L->red >= 0)
    VZ_TAKE(L->red_reg);
  /* before the loop */
  for (int k = 0; k < L->nnodes; k++)
  {
    TCCVNode *n = &L->n[k];
    if (!n->uni && n->kind != VN_IOTA)
      continue;
    int r;
    if (n->kind == VN_SPLAT && L->arg_kind[n->arg] && L->arg_reg[n->arg] >= 0)
      r = L->arg_reg[n->arg]; /* splatted in place */
    else
      VZ_TAKE(r);
    n->reg = (int8_t)r;
    int ops[3];
    vz_operands(n, ops);
    for (int j = 0; j < 3; j++)
    {
      int dup = 0;
      for (int i = 0; i < j; i++)
        dup |= ops[i] == ops[j];
      if (ops[j] >= 0 && !dup && !loop_live[ops[j]] && last[ops[j]] == k)
        VZ_FREE(ops[j]);
    }
    if (!loop_live[k] && last[k] < 0)
      VZ_FREE(k); /* read by nothing */
  }
  /* FP arguments no node reads stay out of the way until here */
  for (int a = 2; a < z->nargs; a++)
    if (L->arg_kind[a] && L->arg_reg[a] >= 0)
    {
      int used = 0;
      for (int k = 0; k < L->nnodes; k++)
        used |= L->n[k].kind == VN_SPLAT && L->n[k].arg == a && L->n[k].reg == L->arg_reg[a] && loop_live[k];
      if (!used)
      {
        int other = 0; /* another node took the register */
        for (int k = 0; k < L->nnodes; k++)
          other |= L->n[k].reg == L->arg_reg[a] && (L->n[k].uni || L->n[k].kind == VN_IOTA) && loop_live[k];
        if (!other && L->red_reg != L->arg_reg[a])
          busy &= ~(1u << L->arg_reg[a]);
      }
    }
  /* in the loop */
  for (int k = 0; k < L->nnodes; k++)
  {
    TCCVNode *n = &L->n[k];
#define VZ_DIES(x) ((x) >= 0 && last[x] == k && !L->n[x].uni && L->n[x].kind != VN_IOTA)
    if (n->uni || n->kind == VN_IOTA)
      continue;
    if (n->kind == VN_STORE)
    {
      if (VZ_DIES(n->a))
        VZ_FREE(n->a);
      continue;
    }
    int r;
    if (n->kind == VN_CMP || n->kind == VN_ANDN || n->kind == VN_SEL)
    {
      /* computed in the temporaries: the result may take any operand's */
      int ops[3];
      vz_operands(n, ops);
      for (int j = 0; j < 3; j++)
      {
        int dup = 0;
        for (int i = 0; i < j; i++)
          dup |= ops[i] == ops[j];
        if (!dup && VZ_DIES(ops[j]))
          VZ_FREE(ops[j]);
      }
      VZ_TAKE(r);
      n->reg = (int8_t)r;
      if (last[k] < 0 && k != L->red)
        busy &= ~(1u << r);
      continue;
    }
    /* the first operand's register may be the result's (two-address ops);
     * the second's is freed after the result has its own */
    const int fa = (n->kind == VN_BIN || n->kind == VN_NEG || n->kind == VN_CVT) && VZ_DIES(n->a);
    const int fb = n->kind == VN_BIN && n->b != n->a && VZ_DIES(n->b);
#undef VZ_DIES
    if (fa)
      r = L->n[n->a].reg; /* two-address: the result where a was */
    else
      VZ_TAKE(r);
    n->reg = (int8_t)r;
    if (fb)
      VZ_FREE(n->b);
    if (last[k] < 0 && k != L->red)
      busy &= ~(1u << r); /* never read */
  }
#undef VZ_TAKE
#undef VZ_FREE
  return 1;
}

/* ---- the rewrite ----------------------------------------------------------- */

static IRQuadCompact vz_quad(TCCIRState *ir, TccIrOp op, IROperand d, IROperand s1, IROperand s2)
{
  IRQuadCompact nq;
  memset(&nq, 0, sizeof nq);
  nq.op = op;
  int base = -1, b;
  if (irop_config[op].has_dest)
    base = tcc_ir_iroperand_pool_add(ir, d);
  if (irop_config[op].has_src1)
  {
    b = tcc_ir_iroperand_pool_add(ir, s1);
    if (base < 0)
      base = b;
  }
  if (irop_config[op].has_src2)
  {
    b = tcc_ir_iroperand_pool_add(ir, s2);
    if (base < 0)
      base = b;
  }
  nq.operand_base = base < 0 ? 0 : base;
#if !TCC_IR_SMALL_QUAD
  nq.orig_index = tcc_ir_fresh_orig_index(ir);
#endif
  return nq;
}

static int32_t vz_new_temp(TCCIRState *ir, int btype)
{
  const int32_t vr = tcc_ir_get_vreg_temp(ir);
  if (btype == IROP_BTYPE_INT64)
    tcc_ir_set_llong_type(ir, vr);
  return vr;
}

static void vz_need(Vz *z, int e)
{
  if (e < 0 || z->scal[e].needed)
    return;
  z->scal[e].needed = 1;
  vz_need(z, z->scal[e].src_scal[0]);
  vz_need(z, z->scal[e].src_scal[1]);
}

/* the needed scalars' instructions, cloned in order into fresh temps */
static int vz_clone_scalars(Vz *z, IRQuadCompact *out, int max)
{
  TCCIRState *ir = z->ir;
  int n = 0;
  for (int e = 0; e < z->nscal; e++)
  {
    VzScal *c = &z->scal[e];
    if (!c->needed)
      continue;
    if (n == max)
      return -1;
    const IRQuadCompact *q = &ir->compact_instructions[c->k];
    IROperand d = tcc_ir_op_get_dest(ir, q), s[2];
    const int nsrc = irop_config[q->op].has_src2 ? 2 : 1;
    for (int j = 0; j < 2; j++)
    {
      /* (a source read through a body-local variable: the value it held) */
      s[j] = j < nsrc ? (j ? tcc_ir_op_get_src2(ir, q) : tcc_ir_op_get_src1(ir, q)) : irop_make_none();
      if (j < nsrc && c->src_scal[j] >= 0)
        s[j] = irop_make_vreg(z->scal[c->src_scal[j]].newvr, s[j].btype);
      else if (j < nsrc)
        s[j] = c->src_op[j];
    }
    c->newvr = vz_new_temp(ir, d.btype);
    out[n++] = vz_quad(ir, q->op, irop_make_vreg(c->newvr, d.btype), s[0], s[1]);
  }
  return n;
}

static int vz_skip_nops(TCCIRState *ir, int k, int step)
{
  while (k >= 0 && k < ir->next_instruction_index && ir->compact_instructions[k].op == TCCIR_OP_NOP)
    k += step;
  return k;
}

/* no jump from outside [lo, hi] lands inside it after lo */
static int vz_no_side_entry(TCCIRState *ir, int lo, int hi)
{
  for (int k = 0; k < ir->next_instruction_index; k++)
  {
    if (k >= lo && k <= hi)
      continue;
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
      continue;
    const int t = (int)tcc_ir_op_dest_imm(ir, q);
    if (t > lo && t <= hi)
      return 0;
  }
  return 1;
}

/* no jump from outside [h, j] lands on h */
static int vz_only_backedge(TCCIRState *ir, int h, int j)
{
  for (int k = 0; k < ir->next_instruction_index; k++)
  {
    if (k >= h && k <= j)
      continue;
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if ((q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) && (int)tcc_ir_op_dest_imm(ir, q) == h)
      return 0;
    if (q->op == TCCIR_OP_SWITCH_TABLE || q->op == TCCIR_OP_IJUMP)
      return 0;
  }
  return 1;
}

/* the loop [lo, hi] with i and bound: a descriptor, or 0 */
/* the int lanes: char / short when the body's element accesses are */
static int vz_int_lanes(Vz *z)
{
  TCCIRState *ir = z->ir;
  int bt = -1, n8 = 0, n16 = 0, wide = 0;
  z->itype = VL_I32;
  z->widen = 0;
  for (int k = z->lo; k <= z->hi; k++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[k];
    IROperand m;
    switch (q->op)
    {
    case TCCIR_OP_LOAD:
      m = tcc_ir_op_get_src1(ir, q);
      if (!m.is_lval || vz_varlike(m) >= 0)
        continue;
      break;
    case TCCIR_OP_LOAD_INDEXED:
      m = tcc_ir_op_get_dest(ir, q);
      break;
    case TCCIR_OP_STORE:
      m = tcc_ir_op_get_dest(ir, q);
      break;
    case TCCIR_OP_STORE_INDEXED:
      m = tcc_ir_op_get_src1(ir, q);
      break;
    default:
      continue;
    }
    n8 |= m.btype == IROP_BTYPE_INT8;
    n16 |= m.btype == IROP_BTYPE_INT16;
    wide |= m.btype != IROP_BTYPE_INT8 && m.btype != IROP_BTYPE_INT16;
  }
  (void)bt;
  /* only chars, or only shorts: their own lanes (unless those failed);
   * mixed with ints (or with each other): int lanes over narrow memory */
  if ((n8 || n16) && (wide || (n8 && n16) || z->force_widen))
    z->widen = 1;
  else if (n8)
    z->itype = VL_I8;
  else if (n16)
    z->itype = VL_I16;
  return 1;
}

/* the read of variable vr that temp t holds (t <- vr), or none */
static IROperand vz_read_of(TCCIRState *ir, int a, int b, IROperand t, int32_t vr)
{
  if (vz_varlike(t) == vr)
    return t;
  if (t.tag != IROP_TAG_VREG || t.is_lval || TCCIR_DECODE_VREG_TYPE(irop_get_vreg(t)) != TCCIR_VREG_TYPE_TEMP)
    return irop_make_none();
  for (int k = a; k <= b; k++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[k];
    if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && vz_qdef(ir, q) == irop_get_vreg(t))
    {
      const IROperand x = tcc_ir_op_get_src1(ir, q);
      return vz_varlike(x) == vr && x.btype == t.btype ? x : irop_make_none();
    }
  }
  return irop_make_none();
}

/* variable vr written once in [a, b] with (its own value) + c: an
 * induction variable of step c */
static int vz_add_iv(Vz *z, int a, int b, int32_t vr)
{
  TCCIRState *ir = z->ir;
  int w = -1;
  for (int k = a; k <= b; k++)
    if (ir->compact_instructions[k].op != TCCIR_OP_NOP && vz_qdef(ir, &ir->compact_instructions[k]) == vr)
    {
      if (w >= 0)
        return -1;
      w = k;
    }
  if (w < 0 || z->nivs == 4 || !vz_plain_var(ir, vr))
    return -1;
  const IRQuadCompact *q = &ir->compact_instructions[w];
  const IROperand d = tcc_ir_op_get_dest(ir, q);
  IROperand val = tcc_ir_op_get_src1(ir, q), x = irop_make_none(), c = irop_make_none();
  int sub = 0;
  if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
    x = val, c = tcc_ir_op_get_src2(ir, q), sub = q->op == TCCIR_OP_SUB;
  else if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE)
  {
    /* the value: a temp t <- x +- c */
    if (val.tag != IROP_TAG_VREG || val.is_lval)
      return -1;
    for (int k = a; k <= b; k++)
    {
      const IRQuadCompact *tq = &ir->compact_instructions[k];
      if ((tq->op == TCCIR_OP_ADD || tq->op == TCCIR_OP_SUB) && vz_qdef(ir, tq) == irop_get_vreg(val))
      {
        x = tcc_ir_op_get_src1(ir, tq), c = tcc_ir_op_get_src2(ir, tq), sub = tq->op == TCCIR_OP_SUB;
        break;
      }
    }
  }
  else
    return -1;
  if (irop_is_none(x) || !irop_is_immediate(c) || tcc_ir_barrel_shift_at(ir, q))
    return -1;
  const IROperand rd = vz_read_of(ir, a, b, x, vr);
  if (irop_is_none(rd))
    return -1;
  const int64_t step = sub ? -irop_get_imm64_ex(ir, c) : irop_get_imm64_ex(ir, c);
  const int j = z->nivs++;
  z->ivs[j].vr = vr;
  z->ivs[j].step = step;
  z->ivs[j].ptr = d.btype == IROP_BTYPE_INT64;
  z->ivs[j].inc = 0;
  z->ivs[j].wdest = d;
  z->ivs[j].wop = q->op == TCCIR_OP_STORE ? TCCIR_OP_STORE : TCCIR_OP_ASSIGN;
  z->ivs[j].rd = rd;
  return j;
}

/* pointer / count-down loops: every variable the body writes, but locals
 * and the reduction's, is an induction variable; pointers step forward by
 * a power of two, the counter by -1 */
static int vz_find_ivs(Vz *z, int hlo, int32_t counter)
{
  TCCIRState *ir = z->ir;
  for (int k = hlo; k <= z->hi; k++)
  {
    const int32_t dv = vz_qdef(ir, &ir->compact_instructions[k]);
    const int t = dv >= 0 ? TCCIR_DECODE_VREG_TYPE(dv) : -1;
    if ((t != TCCIR_VREG_TYPE_VAR && t != TCCIR_VREG_TYPE_PARAM) || vz_ivx(z, dv) >= 0)
      continue;
    const int j = vz_add_iv(z, hlo, z->hi, dv);
    if (j < 0)
      continue; /* a local or the reduction, or refused by the walk */
    if (dv == counter)
      z->ivs[j].ptr = 0; /* (a size_t counter is 64-bit too) */
    const int64_t st = z->ivs[j].step;
    if (z->ivs[j].ptr ? st <= 0 || (st & (st - 1)) || st > 8 : st != -1)
      return 0;
    if (k < z->lo)
      z->ivs[j].inc = 1; /* the counter's decrement in the header */
  }
  return 1;
}

static int vz_analyze(Vz *z, IROperand bound)
{
  vz_at = -1;
  if (!vz_vars(z) || !vz_int_lanes(z))
    VZ_FAIL();
  if (vz_narrow(z->itype) && z->acc >= 0)
    VZ_FAIL(); /* a reduction adds ints */
  if (z->trip == VL_TRIP_LT && (!vz_invariant(z, bound) || (bound.tag == IROP_TAG_VREG && bound.btype != IROP_BTYPE_INT32)))
    VZ_FAIL();
  if (z->trip == VL_TRIP_PTR && !vz_invariant(z, bound))
    VZ_FAIL();
  if (!vz_walk(z) || !z->lanes)
    return 0;
  /* worth it: some vector memory access or a reduction */
  int mem = z->L.red >= 0;
  for (int k = 0; k < z->L.nnodes; k++)
    mem |= z->L.n[k].kind == VN_LOAD || z->L.n[k].kind == VN_STORE;
  if (!mem)
    VZ_FAIL();
  /* a constant trip count below one vector */
  if (z->trip == VL_TRIP_LT && irop_is_immediate(bound) && irop_get_imm32(bound) < z->lanes)
    VZ_FAIL();
  if (!vz_checks(z) || !vz_place_args(z) || !vz_regs(z))
    VZ_FAIL();
  return 1;
}

int tcc_ir_opt_x86_vectorize(TCCIRState *ir)
{
  if (ir->func_has_label_addr || ir->func_has_asm_goto || ir->inline_asm_count > 0 || ir->num_switch_tables)
    return 0;
  if (vz_debug < 0)
    vz_debug = getenv("TCC_VZ_DEBUG") != NULL;
  int changes = 0;
  for (int j = 0; j < ir->next_instruction_index; j++)
  {
    IRQuadCompact *bq = &ir->compact_instructions[j];
    if (bq->op != TCCIR_OP_JUMP && bq->op != TCCIR_OP_JUMPIF)
      continue;
    const int h = (int)tcc_ir_op_dest_imm(ir, bq);
    if (h < 0 || h >= j)
      continue;
    int lo, hi, exit_to, trip = VL_TRIP_LT, trip_signed = 0;
    IROperand ivo = irop_make_none(), bound = irop_make_none();
    if (bq->op == TCCIR_OP_JUMPIF)
    {
      /* bottom-tested: body; CMP i,bound; JUMPIF H if <S */
      const int c = vz_skip_nops(ir, j - 1, -1);
      if (c <= h || tcc_ir_op_src1_imm(ir, bq) != TOK_LT || ir->compact_instructions[c].op != TCCIR_OP_CMP)
        continue;
      ivo = tcc_ir_op_get_src1(ir, &ir->compact_instructions[c]);
      bound = tcc_ir_op_get_src2(ir, &ir->compact_instructions[c]);
      lo = h, hi = c - 1, exit_to = j + 1;
      if (exit_to >= ir->next_instruction_index || !vz_plain_int_var(ir, ivo))
        continue;
    }
    else
    {
      /* top-tested: H: [header] JUMPIF exit; body; JMP H.  Headers:
       *   CMP i,bound / JUMPIF >=S         i < bound
       *   CMP p,end   / JUMPIF >=U or ==   p < end, p != end
       *   TEST_ZERO n / JUMPIF ==          for (; n; n--)
       *   t <- n; n <- t - 1; TEST_ZERO t / JUMPIF ==    while (n--) */
      const IRQuadCompact *q0 = &ir->compact_instructions[h];
      int e = vz_skip_nops(ir, h + 1, 1);
      if (q0->op == TCCIR_OP_CMP && e < j && ir->compact_instructions[e].op == TCCIR_OP_JUMPIF)
      {
        const int cond = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[e]);
        ivo = tcc_ir_op_get_src1(ir, q0), bound = tcc_ir_op_get_src2(ir, q0);
        if (cond == TOK_GE && vz_plain_int_var(ir, ivo))
          trip = VL_TRIP_LT;
        else if ((cond == TOK_UGE || cond == TOK_EQ) && vz_varlike(ivo) >= 0 && ivo.btype == IROP_BTYPE_INT64)
          trip = VL_TRIP_PTR;
        else
          continue;
      }
      else if (q0->op == TCCIR_OP_TEST_ZERO && e < j && ir->compact_instructions[e].op == TCCIR_OP_JUMPIF &&
               tcc_ir_op_src1_imm(ir, &ir->compact_instructions[e]) == TOK_EQ &&
               vz_varlike(tcc_ir_op_get_src1(ir, q0)) >= 0)
      {
        trip = VL_TRIP_COUNT;
        ivo = tcc_ir_op_get_src1(ir, q0);
      }
      else if (q0->op == TCCIR_OP_ASSIGN && vz_varlike(tcc_ir_op_get_src1(ir, q0)) >= 0)
      {
        /* t <- n; n <- t - 1 (or through a temp and a store); then
         * TEST_ZERO t / JUMPIF ==  (while (n--)), or CMP t,#0 / JUMPIF <=S
         * (while (n-- > 0): a signed count) */
        const int32_t nv = vz_varlike(tcc_ir_op_get_src1(ir, q0)), tv = vz_qdef(ir, q0);
        int k = vz_skip_nops(ir, h + 1, 1), ok = 1;
        while (k < j && ok && ir->compact_instructions[k].op != TCCIR_OP_TEST_ZERO &&
               ir->compact_instructions[k].op != TCCIR_OP_CMP)
        {
          const IRQuadCompact *hq = &ir->compact_instructions[k];
          const int32_t hd = vz_qdef(ir, hq);
          ok = (hq->op == TCCIR_OP_ADD || hq->op == TCCIR_OP_SUB || hq->op == TCCIR_OP_STORE ||
                hq->op == TCCIR_OP_ASSIGN) &&
               hd >= 0 && (hd == nv || TCCIR_DECODE_VREG_TYPE(hd) == TCCIR_VREG_TYPE_TEMP);
          k = vz_skip_nops(ir, k + 1, 1);
        }
        e = vz_skip_nops(ir, k + 1, 1);
        if (!ok || e >= j || ir->compact_instructions[e].op != TCCIR_OP_JUMPIF ||
            irop_get_vreg(tcc_ir_op_get_src1(ir, &ir->compact_instructions[k])) != tv)
          continue;
        const int cond = (int)tcc_ir_op_src1_imm(ir, &ir->compact_instructions[e]);
        if (ir->compact_instructions[k].op == TCCIR_OP_TEST_ZERO && cond == TOK_EQ)
          trip_signed = 0;
        else if (ir->compact_instructions[k].op == TCCIR_OP_CMP && cond == TOK_LE &&
                 irop_is_immediate(tcc_ir_op_get_src2(ir, &ir->compact_instructions[k])) &&
                 irop_get_imm32(tcc_ir_op_get_src2(ir, &ir->compact_instructions[k])) == 0)
          trip_signed = 1;
        else
          continue;
        trip = VL_TRIP_COUNT;
        ivo = tcc_ir_op_get_src1(ir, q0);
      }
      else
        continue;
      lo = e + 1, hi = j - 1, exit_to = -1;
    }
    if (lo > hi || !vz_only_backedge(ir, h, j))
      continue;
    if (!vz_no_side_entry(ir, lo, hi))
      continue;
    Vz *z = tcc_malloc(sizeof *z);
    int *incoming = tcc_malloc(sizeof(int) * VZ_JOIN * (hi - lo + 1));
    int analyzed = 0;
    /* a char/short loop that its own lanes cannot take (a right shift, a
     * compare, a reduction) may still go in int lanes */
    for (int attempt = 0; attempt < 2 && !analyzed; attempt++)
    {
      memset(z, 0, sizeof *z);
      z->ir = ir, z->lo = lo, z->hi = hi;
      z->incoming = incoming;
      for (int t = 0; t < VZ_JOIN * (hi - lo + 1); t++)
        z->incoming[t] = VZ_P_NONE;
      z->trip = z->L.trip = trip;
      z->iv = trip == VL_TRIP_LT ? vz_var_vr(ivo) : -1;
      z->L.red = -1;
      z->nargs = 2;
      z->args[0].op = ivo, z->args[0].scal = -1;
      z->args[1].op = trip == VL_TRIP_COUNT ? irop_make_imm32(-1, 0, IROP_BTYPE_INT32) : bound;
      z->args[1].scal = -1;
      z->force_widen = attempt;
      if (trip != VL_TRIP_LT)
      {
        /* the induction variables; the controlling one among them */
        if (!vz_find_ivs(z, h, trip == VL_TRIP_COUNT ? vz_varlike(ivo) : -1))
          break;
        z->ctl = vz_ivx(z, vz_varlike(ivo));
        if (z->ctl < 0 || (trip == VL_TRIP_PTR) != z->ivs[z->ctl].ptr)
          break;
        z->L.trip_shift = trip == VL_TRIP_PTR ? __builtin_ctzll((uint64_t)z->ivs[z->ctl].step) : 0;
        z->L.trip_w64 = ivo.btype == IROP_BTYPE_INT64;
        z->L.trip_signed = trip_signed;
      }
      analyzed = vz_analyze(z, bound);
      if (!analyzed && !vz_narrow(z->itype))
        break;
    }
    if (!analyzed)
    {
      tcc_free(z->incoming);
      tcc_free(z);
      continue;
    }
    if (z->acc >= 0 && !vz_plain_int_var(ir, z->acc_dest))
    {
      tcc_free(z->incoming);
      tcc_free(z);
      continue;
    }
    for (int a = 2; a < z->nargs; a++)
      vz_need(z, z->args[a].scal);
    IRQuadCompact nq[VZ_MAX_SCAL + TCC_VL_MAX_ARGS + 32];
    int n = vz_clone_scalars(z, nq, VZ_MAX_SCAL);
    if (n < 0)
    {
      tcc_free(z->incoming);
      tcc_free(z);
      continue;
    }
    z->L.lanes = z->lanes;
    z->L.nargs = z->nargs;
    if (vz_n == vz_cap)
    {
      vz_cap = vz_cap ? 2 * vz_cap : 8;
      vz_loops = tcc_realloc(vz_loops, sizeof(TCCVLoop) * vz_cap);
    }
    const int idx = vz_n++;
    vz_loops[idx] = z->L;
    if (vz_debug && getenv("TCC_VZ_DEBUG")[0] == '2')
      for (int k = 0; k < z->L.nnodes; k++)
      {
        const TCCVNode *dn = &z->L.n[k];
        fprintf(stderr, "vz:   n%d kind %d type %d op %d arg %d a %d b %d m %d imm %lld reg %d uni %d\n", k, dn->kind,
                dn->type, dn->op, dn->arg, dn->a, dn->b, dn->m, (long long)dn->imm, dn->reg, dn->uni);
      }
    if (vz_debug)
      fprintf(stderr, "vz: %s: loop at %d vectorized (#%d, %d lanes, %d nodes, %d args, %d checks)\n", funcname, h, idx,
              z->lanes, z->L.nnodes, z->nargs, z->L.nchecks);

    /* [scalars] r = __tcc_vloop#idx(i, bound, ...); [acc OP= (int)r;
     * r >>= 32;] i = r; [CMP i,bound; JUMPIF exit if >=S] -- before the loop */
    IROperand old_iv = irop_make_none();
    if (exit_to >= 0)
    {
      old_iv = irop_make_vreg(vz_new_temp(ir, ivo.btype), ivo.btype);
      nq[n++] = vz_quad(ir, TCCIR_OP_ASSIGN, old_iv, ivo, irop_make_none());
    }
    const int call_id = ir->next_call_id++;
    for (int a = 0; a < z->nargs; a++)
    {
      IROperand o = z->args[a].op;
      if (z->args[a].scal >= 0)
        o = irop_make_vreg(z->scal[z->args[a].scal].newvr,
                           tcc_ir_op_get_dest(ir, &ir->compact_instructions[z->scal[z->args[a].scal].k]).btype);
      nq[n++] = vz_quad(ir, TCCIR_OP_FUNCPARAMVAL, irop_make_none(), o,
                        irop_make_imm32(-1, TCCIR_ENCODE_PARAM(call_id, a), IROP_BTYPE_INT32));
    }
    Sym *fn = external_global_sym(tok_alloc_const("__tcc_vloop"), &func_old_type);
    const int red = z->L.red >= 0, wide_r = red || trip != VL_TRIP_LT;
    const int32_t rv = vz_new_temp(ir, wide_r ? IROP_BTYPE_INT64 : IROP_BTYPE_INT32);
    const IROperand r = irop_make_vreg(rv, wide_r ? IROP_BTYPE_INT64 : IROP_BTYPE_INT32);
    nq[n++] = vz_quad(ir, TCCIR_OP_FUNCCALLVAL, r,
                      irop_make_symref(-1, tcc_ir_pool_add_symref(ir, fn, idx, 0), 0, IROP_BTYPE_FUNC),
                      irop_make_imm32(-1, TCCIR_ENCODE_CALL(call_id, z->nargs), IROP_BTYPE_INT32));
    if (trip != VL_TRIP_LT)
    {
      /* k elements done: [acc OP= (int)r; k = r >> 32;] each pointer
       * += k * step, the counter -= k */
      IROperand k64 = r;
      if (red)
      {
        const IROperand lo32 = irop_make_vreg(vz_new_temp(ir, IROP_BTYPE_INT32), IROP_BTYPE_INT32);
        k64 = irop_make_vreg(vz_new_temp(ir, IROP_BTYPE_INT64), IROP_BTYPE_INT64);
        nq[n++] = vz_quad(ir, TCCIR_OP_ASSIGN, lo32, r, irop_make_none());
        nq[n++] = vz_quad(ir, (TccIrOp)z->L.red_op, z->acc_dest, z->acc_dest, lo32);
        nq[n++] = vz_quad(ir, TCCIR_OP_SHR, k64, r, irop_make_imm32(-1, 32, IROP_BTYPE_INT32));
      }
      for (int v = 0; v < z->nivs; v++)
      {
        const int bt = z->ivs[v].ptr ? IROP_BTYPE_INT64 : z->ivs[v].rd.btype;
        IROperand kk = k64, nv = irop_make_vreg(vz_new_temp(ir, bt), bt);
        if (z->ivs[v].ptr)
        {
          const int sh = __builtin_ctzll((uint64_t)z->ivs[v].step);
          if (sh)
          {
            kk = irop_make_vreg(vz_new_temp(ir, IROP_BTYPE_INT64), IROP_BTYPE_INT64);
            nq[n++] = vz_quad(ir, TCCIR_OP_SHL, kk, k64, irop_make_imm32(-1, sh, IROP_BTYPE_INT32));
          }
          nq[n++] = vz_quad(ir, TCCIR_OP_ADD, nv, z->ivs[v].rd, kk);
        }
        else
        {
          if (bt != IROP_BTYPE_INT64)
          {
            kk = irop_make_vreg(vz_new_temp(ir, bt), bt);
            nq[n++] = vz_quad(ir, TCCIR_OP_ASSIGN, kk, k64, irop_make_none());
          }
          nq[n++] = vz_quad(ir, TCCIR_OP_SUB, nv, z->ivs[v].rd, kk);
        }
        nq[n++] = vz_quad(ir, (TccIrOp)z->ivs[v].wop, z->ivs[v].wdest, nv, irop_make_none());
      }
    }
    else if (red)
    {
      const IROperand lo32 = irop_make_vreg(vz_new_temp(ir, IROP_BTYPE_INT32), IROP_BTYPE_INT32);
      const IROperand hi64 = irop_make_vreg(vz_new_temp(ir, IROP_BTYPE_INT64), IROP_BTYPE_INT64);
      const IROperand i32 = irop_make_vreg(vz_new_temp(ir, IROP_BTYPE_INT32), IROP_BTYPE_INT32);
      nq[n++] = vz_quad(ir, TCCIR_OP_ASSIGN, lo32, r, irop_make_none());
      nq[n++] = vz_quad(ir, (TccIrOp)z->L.red_op, z->acc_dest, z->acc_dest, lo32);
      nq[n++] = vz_quad(ir, TCCIR_OP_SHR, hi64, r, irop_make_imm32(-1, 32, IROP_BTYPE_INT32));
      nq[n++] = vz_quad(ir, TCCIR_OP_ASSIGN, i32, hi64, irop_make_none());
      nq[n++] = vz_quad(ir, TCCIR_OP_ASSIGN, z->iv_dest, i32, irop_make_none());
    }
    else
      nq[n++] = vz_quad(ir, TCCIR_OP_ASSIGN, z->iv_dest, r, irop_make_none());
    if (exit_to >= 0)
    {
      /* A bottom-tested (do-while) loop must run its body at least once even
       * when i >= bound on entry.  Only take the early exit if the vector call
       * actually advanced the induction variable. */
      nq[n++] = vz_quad(ir, TCCIR_OP_CMP, irop_make_none(), ivo, old_iv);
      nq[n++] = vz_quad(ir, TCCIR_OP_JUMPIF, irop_make_imm32(-1, h, IROP_BTYPE_INT32),
                        irop_make_imm32(-1, TOK_EQ, IROP_BTYPE_INT32), irop_make_none());
      nq[n++] = vz_quad(ir, TCCIR_OP_CMP, irop_make_none(), ivo, bound);
      nq[n++] = vz_quad(ir, TCCIR_OP_JUMPIF, irop_make_imm32(-1, exit_to, IROP_BTYPE_INT32),
                        irop_make_imm32(-1, TOK_GE, IROP_BTYPE_INT32), irop_make_none());
      ir->compact_instructions[h].is_jump_target = 1;
      ir->compact_instructions[exit_to].is_jump_target = 1;
    }
    tcc_ir_insert_instructions_before(ir, h, nq, n);
    j += n;
    tcc_free(z->incoming);
    tcc_free(z);
    changes++;
  }
  return changes;
}
