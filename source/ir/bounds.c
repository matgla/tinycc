/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

/*
 * -Warray-bounds=2: the value ranges of array subscripts, on the raw IR of a
 * function before any pass (as ir/lifetime.c), so what it reports is the
 * same at every -O.  Off unless the level is 2: plain -Warray-bounds (and
 * -Wall) is level 1, the frontend's constant and loop-pattern checks.
 *
 * The frontend records each `a[i]` of an array of known size whose index is
 * in a variable or a temp (tcc_ir_ab_site: where the address computation
 * starts, the index vreg, the element count, `&a[n]` allowed or not).  Here
 * an interval abstract interpretation over the raw IR's blocks follows the
 * vregs those indexes are computed from (the backward slice, and the other
 * side of each comparison of them): one interval per vreg and per block,
 * narrowed on the edges of `CMP` + `JUMPIF` and `TEST_ZERO` + `JUMPIF`.
 * The raw IR is not SSA -- a variable is assigned in many places -- but an
 * interval per variable and per program point needs none: a dense analysis
 * is the "check SSA" of the plan, built only when the option is on.
 *
 * Loops: a loop is unrolled iteration by iteration while each iteration is
 * DEFINITE -- its header state decides every exit, as for `i = 0; while (i
 * <= 10)` -- so the last trip is seen with its own values (i == 10), not a
 * widened [0, 10].  An iteration that may leave the loop on an unknown
 * condition (a break on a load, a return, a noreturn call) ends the
 * unrolling after that iteration (whose own subscripts are still checked,
 * as code under an unknown `if`): from there the usual widening (after two
 * plain joins) and two narrowing passes find a post-fixpoint, and a final
 * pass lets states out of the loop.  The widened trips are not checked:
 * they run only for some values of what is unknown (`j < n` past the trips
 * the header decided), so a range out of bounds there is not proven.
 *
 * A subscript is reported when its block is reached and the index's whole
 * interval lies outside [0, n - 1] ([0, n] for `&a[n]`): proven out of
 * bounds on a feasible path, never an unknown range.  Every subscript is
 * reported once, with gcc's text -- the first value found out of bounds
 * (the first such trip of a loop), or gcc's "[lo, hi] is outside" for a
 * range -- and a note with all the values; not when the level-1 loop
 * pattern already said it.
 *
 * Unknown: what an inlined body computes (the function is checked on its
 * own; so -O0 and -O2 agree), memory, globals, 64-bit and floating values,
 * variables whose address is taken.  Functions with computed gotos, asm
 * goto, setjmp or an irreducible CFG are skipped; caps on the blocks,
 * loops, followed vregs and visited instructions keep the cost bounded (a
 * function that runs out says only what it proved so far).
 */

#define USING_GLOBALS
#include "ir.h"
#include "cfg.h"

#define AB_MAX_SITES 512
#define AB_MAX_DEREFS 2048 /* accesses through pointers checked per function */
#define AB_MAX_OBJS 1024   /* the frame's objects recorded per function */
#define AB_MAX_TRACK 128
#define AB_MAX_BLOCKS 8192
#define AB_MAX_LOOPS 512
#define AB_MAX_STATE (8 << 20) /* bytes of blocks x followed vregs states */
#define AB_UNROLL 4096         /* iterations of one loop, unrolled */
#define AB_BUDGET (1 << 21)    /* instructions visited per function */

/* a subscript the frontend recorded */
typedef struct IRAbSite
{
  int start, end; /* what gen_op('+') emitted for the address: [start, end) */
  int32_t vreg;   /* the index: a variable or a temp, read at start */
  int n, line;
  uint8_t is_unsigned, one_past, done;
  char type[64]; /* gcc's 'int[10]' */
} IRAbSite;

/* a local object of the frame (an array, a struct, a scalar whose address
   is taken), for the accesses through pointers into it */
typedef struct IRAbObj
{
  int off, size, tok, line;
  int32_t vreg; /* a scalar in a vreg, whose address `&x` may be taken; -1 */
  char type[48]; /* gcc's 'int[4]' */
} IRAbObj;

int tcc_ir_ab_active(void)
{
  TCCState *s1 = tcc_state;
  return s1->array_bounds_level >= 2 && ((s1->warn_array_bounds & WARN_ON) || s1->diag_snaps_or[offsetof(TCCState, warn_array_bounds) - offsetof(TCCState, warn_none)]) && !s1->warn_none;
}

void tcc_ir_ab_begin(TCCIRState *ir)
{
  TCCState *s1 = tcc_state;
  ir->ab_on = tcc_ir_ab_active();
  /* yasc's -Wlifetime follows owned pointers itself */
  ir->ab_uaf = ((s1->warn_use_after_free & WARN_ON) || s1->nb_diag_snaps) && !s1->warn_none && !ir->lt_on;
  ir->ab_nb_sites = 0;
  ir->ab_nb_inl = 0;
  ir->ab_nb_said = 0;
  ir->ab_nb_objs = 0;
}

void tcc_ir_ab_free(TCCIRState *ir)
{
  tcc_free(ir->ab_sites);
  ir->ab_sites = NULL;
  ir->ab_nb_sites = 0;
  tcc_free(ir->ab_inl);
  ir->ab_inl = NULL;
  ir->ab_nb_inl = 0;
  tcc_free(ir->ab_said);
  ir->ab_said = NULL;
  ir->ab_nb_said = 0;
  tcc_free(ir->ab_objs);
  ir->ab_objs = NULL;
  ir->ab_nb_objs = 0;
}

void tcc_ir_ab_add_local(TCCIRState *ir, Sym *sym)
{
  int align, size = type_size(&sym->type, &align);
  CType ct = sym->type;
  if (size <= 0 || ir->ab_nb_objs >= AB_MAX_OBJS || (sym->type.t & VT_VLA))
    return;
  /* a parameter: only its name (one on the stack is no object we know) */
  if ((sym->r & VT_PARAM) && sym->vreg < 0)
    return;
  /* -Wuse-after-free alone: the pointers' names */
  if (!ir->ab_on && (sym->vreg < 0 || (sym->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR))
    return;
  if (!(ir->ab_nb_objs & (ir->ab_nb_objs - 1)))
    ir->ab_objs = tcc_realloc(ir->ab_objs, (ir->ab_nb_objs ? 2 * ir->ab_nb_objs : 4) * sizeof(IRAbObj));
  IRAbObj *o = &ir->ab_objs[ir->ab_nb_objs++];
  o->off = (int)sym->c;
  o->size = size;
  o->vreg = sym->vreg;
  o->tok = (sym->v & ~SYM_STRUCT) < SYM_FIRST_ANOM ? sym->v & ~SYM_STRUCT : 0;
  o->line = file ? file->line_num : 0;
  o->type[0] = 0;
  if (!ir->ab_on)
    return;
  ct.t &= ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE);
  type_to_str(o->type, sizeof o->type, &ct, NULL);
  for (char *p = o->type; (p = strstr(p, " [")) != NULL;)
    memmove(p, p + 1, strlen(p));
}

/* the frontend's loop pattern (objsize.c) reported subscript idx at line */
void tcc_ir_ab_said(TCCIRState *ir, int line, long long idx)
{
  if (ir->ab_nb_said >= AB_MAX_SITES)
    return;
  if (!(ir->ab_nb_said & (ir->ab_nb_said - 1)))
    ir->ab_said = tcc_realloc(ir->ab_said, (ir->ab_nb_said ? 2 * ir->ab_nb_said : 4) * 2 * sizeof(long long));
  ir->ab_said[2 * ir->ab_nb_said] = line;
  ir->ab_said[2 * ir->ab_nb_said + 1] = idx;
  ir->ab_nb_said++;
}

int tcc_ir_ab_site(TCCIRState *ir, int32_t vreg, int is_unsigned, int n, int line, const char *type)
{
  const int start = ir->next_instruction_index;
  /* the IR was rolled back over them (a folded call's arguments) */
  while (ir->ab_nb_sites && ir->ab_sites[ir->ab_nb_sites - 1].end > start)
    ir->ab_nb_sites--;
  if (ir->ab_nb_sites >= AB_MAX_SITES)
    return -1;
  if (!(ir->ab_nb_sites & (ir->ab_nb_sites - 1)))
    ir->ab_sites = tcc_realloc(ir->ab_sites, (ir->ab_nb_sites ? 2 * ir->ab_nb_sites : 4) * sizeof(IRAbSite));
  IRAbSite *s = &ir->ab_sites[ir->ab_nb_sites];
  s->start = start;
  s->end = INT32_MAX;
  s->vreg = vreg;
  s->n = n;
  s->line = line;
  s->is_unsigned = is_unsigned;
  s->one_past = 0;
  s->done = 0;
  pstrcpy(s->type, sizeof s->type, type);
  return ir->ab_nb_sites++;
}

void tcc_ir_ab_site_mid(TCCIRState *ir, int site)
{
  if (site < ir->ab_nb_sites)
    ir->ab_sites[site].end = ir->next_instruction_index;
}

void tcc_ir_ab_site_end(TCCIRState *ir, int site, int one_past_ok)
{
  if (site < ir->ab_nb_sites)
  {
    ir->ab_sites[site].one_past = !!one_past_ok;
    ir->ab_sites[site].done = 1;
  }
}

void tcc_ir_ab_inline_mark(TCCIRState *ir, int begin)
{
  if (begin)
  {
    if (!(ir->ab_nb_inl & (ir->ab_nb_inl - 1)))
      ir->ab_inl = tcc_realloc(ir->ab_inl, (ir->ab_nb_inl ? 2 * ir->ab_nb_inl : 4) * 2 * sizeof(int));
    ir->ab_inl[2 * ir->ab_nb_inl] = ir->next_instruction_index;
    ir->ab_inl[2 * ir->ab_nb_inl + 1] = INT32_MAX;
    ir->ab_nb_inl++;
  }
  else if (ir->ab_nb_inl)
    ir->ab_inl[2 * ir->ab_nb_inl - 1] = ir->next_instruction_index;
}

/* ------------------------------------------------------------------------ */

/* A followed vreg's value: an integer interval [lo, hi]; or, for a pointer
   into an object (obj != 0), its offset from the object's start in [lo, hi]
   and the bytes left from it to the object's end in [rlo, rhi].  The two
   intervals are kept apart because the object's size may be an interval of
   its own (malloc(n)); a proof reads only them, so obj -- which object, 1 +
   its index in AbCtx.objs, -1 a pointer into one of several -- only names
   the object in the report.  An integer has obj 0 and [rlo, rhi] unknown. */
typedef struct AbIv
{
  int32_t lo, hi;
  int32_t rlo, rhi;
  int32_t obj;
  uint8_t wide; /* over-approximated: a loop's widening, or a path that may not run */
  uint8_t var;  /* a pointer that went through a variable or got a variable index:
                   one the frontend's constant checks (level 1) never saw */
  uint8_t freed; /* a deallocator released it, on every path here */
} AbIv;

#define AB_IV(l, h) ((AbIv){(l), (h), INT32_MIN, INT32_MAX, 0, 0, 0, 0})
#define AB_TOP AB_IV(INT32_MIN, INT32_MAX)

typedef struct AbLoop
{
  int head, parent;
  int nbody, *body;   /* every block of it, nested loops' too */
  int nitems, *items; /* its own blocks and the headers of the loops right inside, in RPO */
  uint8_t has_site;
  /* while it is being walked */
  uint8_t active, quiet, has_exit, back_reach;
  AbIv *back; /* what its latches send to the header */
} AbLoop;

/* an object a pointer points into, for the report */
enum
{
  AB_OBJ_FRAME, /* ir->ab_objs[idx] */
  AB_OBJ_GLOBAL,
  AB_OBJ_ALLOC, /* the allocator's call at instruction idx */
};

typedef struct AbObjRef
{
  uint8_t kind;
  int idx, line;
  Sym *sym;
  int64_t slo, shi; /* an allocation's size: every one seen */
} AbObjRef;

/* an access through a pointer vreg: `*p`, `p[k]` once p + k is computed */
typedef struct AbDeref
{
  int at, line;
  int32_t vreg;
  uint8_t width;
} AbDeref;

/* what an access through a pointer was proven to do */
typedef struct AbDHit
{
  uint8_t side, ranges; /* side: 1 past the end, 2 before the start */
  uint8_t partial;      /* an access past the end that starts inside */
  uint8_t freed;        /* -Wuse-after-free: through a pointer released on every path */
  int obj;              /* the object, -1 several */
  int64_t first, lo, hi; /* the offsets: the first proven, all of them */
} AbDHit;

/* a deallocator's call: the FUNCPARAMVAL of what it releases at param,
   the vreg it passes (a temp or a variable) and the variable it copies */
typedef struct AbFree
{
  int at, param, line;
  int32_t vreg, var;
} AbFree;

/* what a subscript was proven to be */
typedef struct AbHit
{
  uint8_t side; /* 0 none, 1 above, 2 below */
  uint8_t ranges; /* one of the proofs was a range, not a value */
  int64_t first;  /* the first value proven (the first trip out of bounds) */
  int64_t lo, hi; /* all of them */
} AbHit;

typedef struct AbCtx
{
  TCCIRState *ir;
  IRCFG *cfg;
  int n, nb, nt, ns; /* ns: nt + the state's flags slot (index nt) */
  int *map[4], mapn[4]; /* by vreg type, position -> slot, -1 not followed */
  AbIv *in;             /* nb x nt */
  uint8_t *reach;
  AbIv *cur, *tmp, *tmp2;
  uint8_t *inl; /* per instruction: in an inlined body */
  int *inner;   /* per block: the innermost loop, -1 none */
  int *head_loop;
  int *pdom_tin, *pdom_tout; /* post-dominator DFS stamps (0..nb-1) */
  AbLoop *loops;
  int nloops;
  uint32_t *bits; /* nloops x bwords: the loops' blocks */
  int bwords;
  int ntop, *top;
  IRAbSite *sites;
  int nsites;
  int *site_first; /* per block */
  AbHit *hits;
  int act[AB_MAX_LOOPS], nact;
  int checking, abort;
  int uaf_ok; /* -Wuse-after-free may check: every enclosing loop is in its
                 final pass or a decided trip (its states are a fixpoint) */
  long visits;
  AbObjRef *objs;
  int nobjs;
  AbDeref *derefs;
  int nderefs;
  int *deref_first; /* per block */
  AbDHit *dhits;
  AbFree *frees; /* -Wuse-after-free: the deallocators' calls */
  int nfrees;
  int *free_first; /* per block */
  uint8_t *free_hit; /* per free: released twice */
} AbCtx;

static int ab_in_loop(AbCtx *c, int l, int b)
{
  return (c->bits[(size_t)l * c->bwords + (b >> 5)] >> (b & 31)) & 1;
}

/* the slot of a vreg, -1 not followed */
static int ab_slot(AbCtx *c, int32_t v)
{
  int t, p;
  if (v < 0)
    return -1;
  t = TCCIR_DECODE_VREG_TYPE(v), p = TCCIR_DECODE_VREG_POSITION(v);
  if (t < TCCIR_VREG_TYPE_VAR || t > TCCIR_VREG_TYPE_PARAM || p >= c->mapn[t])
    return -1;
  return c->map[t][p];
}

/* an integer operand of 32 bits or less */
static int ab_int_op(IROperand op)
{
  int bt;
  if (irop_is_none(op) || op.is_complex)
    return 0;
  bt = irop_get_btype(op);
  return bt == IROP_BTYPE_INT32 || bt == IROP_BTYPE_INT8 || bt == IROP_BTYPE_INT16;
}

/* the vreg whose value op reads (not memory through it, not its address), -1 */
static int32_t ab_value_vreg(IROperand op)
{
  if (!ab_int_op(op) || !irop_is_vreg_value(op))
    return -1;
  if (irop_get_tag(op) == IROP_TAG_STACKOFF && irop_is_local(op) && !op.is_lval)
    return -1;
  return irop_get_vreg(op);
}

/* may v be followed: its address is not taken */
static int ab_followable(AbCtx *c, int32_t v)
{
  int t = TCCIR_DECODE_VREG_TYPE(v), p = TCCIR_DECODE_VREG_POSITION(v);
  if (t < TCCIR_VREG_TYPE_VAR || t > TCCIR_VREG_TYPE_PARAM || p >= c->mapn[t])
    return 0;
  IRLiveInterval *iv = tcc_ir_try_get_live_interval(c->ir, v);
  return !iv || !iv->addrtaken;
}

static int ab_follow(AbCtx *c, int32_t v)
{
  int t, p;
  if (v < 0 || !ab_followable(c, v))
    return 0;
  t = TCCIR_DECODE_VREG_TYPE(v), p = TCCIR_DECODE_VREG_POSITION(v);
  if (c->map[t][p] >= 0 || c->nt >= AB_MAX_TRACK)
    return 0;
  c->map[t][p] = c->nt++;
  return 1;
}

/* The variable a temp copies at instruction at, in its block (from): the
   temp is an ASSIGN or LOAD of it, a few instructions back, with no write
   to it since.  -1 none. */
static int32_t ab_copy_of(AbCtx *c, int from, int at, int32_t t)
{
  TCCIRState *ir = c->ir;
  if (t < 0 || TCCIR_DECODE_VREG_TYPE(t) != TCCIR_VREG_TYPE_TEMP)
    return -1;
  for (int j = at - 1; j >= from && j >= at - 16; j--)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (!irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_is_none(d) || !irop_dest_defines_vreg(d) || irop_get_vreg(d) != t)
      continue;
    if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD)
      return -1;
    int32_t v = ab_value_vreg(tcc_ir_op_get_src1(ir, q));
    if (v < 0 || TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP)
      return -1;
    for (int k = j + 1; k < at; k++)
    {
      IRQuadCompact *w = &ir->compact_instructions[k];
      if (irop_config[w->op].has_dest)
      {
        IROperand wd = tcc_ir_op_get_dest(ir, w);
        if (!irop_is_none(wd) && irop_dest_defines_vreg(wd) && irop_get_vreg(wd) == v)
          return -1;
      }
    }
    return v;
  }
  return -1;
}

/* The comparison block b's last jump tests: the CMP or TEST_ZERO right
   before it, and the condition (true on the taken edge).  -1 none. */
static int ab_cond(AbCtx *c, IRBasicBlock *bb, int *cond)
{
  TCCIRState *ir = c->ir;
  int last = bb->end_idx - 1;
  IRQuadCompact *lq = &ir->compact_instructions[last], *tq;
  if (lq->op != TCCIR_OP_JUMPIF || last <= bb->start_idx || c->inl[last - 1])
    return -1;
  tq = &ir->compact_instructions[last - 1];
  if (tq->op != TCCIR_OP_CMP && tq->op != TCCIR_OP_TEST_ZERO)
    return -1;
  *cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, lq));
  switch (*cond)
  {
  case TOK_LT: case TOK_LE: case TOK_GT: case TOK_GE: case TOK_EQ: case TOK_NE:
  case TOK_ULT: case TOK_ULE: case TOK_UGT: case TOK_UGE:
    break;
  default:
    return -1;
  }
  if (!ab_int_op(tcc_ir_op_get_src1(ir, tq)) || (tq->op == TCCIR_OP_CMP && !ab_int_op(tcc_ir_op_get_src2(ir, tq))))
    return -1;
  return last - 1;
}

static int ab_alloc_call(AbCtx *c, int from, int at, int p[2]);

/* is v followed, or computed from a followed vreg (rel) */
static int ab_related(AbCtx *c, uint8_t **rel, int32_t v)
{
  int t, p;
  if (v < 0)
    return 0;
  if (ab_slot(c, v) >= 0)
    return 1;
  t = TCCIR_DECODE_VREG_TYPE(v), p = TCCIR_DECODE_VREG_POSITION(v);
  return t >= TCCIR_VREG_TYPE_VAR && t <= TCCIR_VREG_TYPE_PARAM && p < c->mapn[t] && rel[t][p];
}

/* Propagate tracked dependencies backward through blocks/instructions until
   fixpoint (or until AB_MAX_TRACK slots are full). */
static void ab_slice_propagate(AbCtx *c, uint8_t **rel)
{
  TCCIRState *ir = c->ir;
  int changed = 1;
  while (changed)
  {
    changed = 0;
    for (int b = c->nb - 1; b >= 0; b--)
    {
      IRBasicBlock *bb = &c->cfg->blocks[b];
      int cond, ci = ab_cond(c, bb, &cond);
      if (ci >= 0)
      {
        IRQuadCompact *tq = &ir->compact_instructions[ci];
        int32_t x = ab_value_vreg(tcc_ir_op_get_src1(ir, tq));
        int32_t y = tq->op == TCCIR_OP_CMP ? ab_value_vreg(tcc_ir_op_get_src2(ir, tq)) : -1;
        int32_t xv = ab_copy_of(c, bb->start_idx, ci, x), yv = ab_copy_of(c, bb->start_idx, ci, y);
        /* in a loop with a check in it, what decides its trips too: the
           iterations are unrolled only while they are decided (`*p++` counted
           by i) */
        if ((c->inner[b] >= 0 && c->loops[c->inner[b]].has_site) || ab_related(c, rel, x) || ab_related(c, rel, xv) ||
            ab_related(c, rel, y) || ab_related(c, rel, yv))
        {
          changed |= ab_follow(c, x);
          changed |= ab_follow(c, xv);
          changed |= ab_follow(c, y);
          changed |= ab_follow(c, yv);
        }
      }
      for (int i = bb->end_idx - 1; i >= bb->start_idx; i--)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        if (!irop_config[q->op].has_dest || c->inl[i])
          continue;
        IROperand d = tcc_ir_op_get_dest(ir, q);
        int32_t dv, s1, s2;
        if (irop_is_none(d) || !irop_dest_defines_vreg(d) || (dv = irop_get_vreg(d)) < 0 || !ab_followable(c, dv))
          continue;
        s1 = ab_value_vreg(tcc_ir_op_get_src1(ir, q));
        s2 = ab_value_vreg(tcc_ir_op_get_src2(ir, q));
        if (ab_slot(c, dv) >= 0)
        {
          int p[2];
          changed |= ab_follow(c, s1);
          changed |= ab_follow(c, s2);
          if (q->op == TCCIR_OP_FUNCCALLVAL && ab_alloc_call(c, bb->start_idx, i, p))
            for (int k = 0; k < 2; k++)
              if (p[k] >= 0)
                changed |= ab_follow(c, ab_value_vreg(tcc_ir_op_get_src1(ir, &ir->compact_instructions[p[k]])));
        }
        else if (!ir->ab_on && (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_STORE ||
                                q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) &&
                 ((s1 >= 0 && ab_slot(c, s1) >= 0) || (s2 >= 0 && ab_slot(c, s2) >= 0)))
          changed |= ab_follow(c, dv);
        else if (!rel[TCCIR_DECODE_VREG_TYPE(dv)][TCCIR_DECODE_VREG_POSITION(dv)] &&
                 (ab_related(c, rel, s1) || ab_related(c, rel, s2)))
          rel[TCCIR_DECODE_VREG_TYPE(dv)][TCCIR_DECODE_VREG_POSITION(dv)] = 1, changed = 1;
      }
    }
  }
}

/* The vregs worth following: the subscripts' indexes and what they are
   computed from; and both sides of each comparison of them or of a value
   computed from them (`i - 1 < 18`), with what those are computed from. */
static void ab_slice(AbCtx *c)
{
  TCCIRState *ir = c->ir;
  uint8_t *rel[4] = {0};
  uint8_t *guard_hits[4] = {0};
  for (int t = TCCIR_VREG_TYPE_VAR; t <= TCCIR_VREG_TYPE_PARAM; t++)
  {
    rel[t] = tcc_mallocz(c->mapn[t] + 1);
    guard_hits[t] = tcc_mallocz(c->mapn[t] + 1);
  }
  /* what is released first: a deref of it is only checked once it is */
  for (int s = 0; s < c->nfrees; s++)
  {
    ab_follow(c, c->frees[s].vreg);
    ab_follow(c, c->frees[s].var);
  }
  for (int s = 0; s < c->nsites; s++)
    ab_follow(c, c->sites[s].vreg);
  /* -Wuse-after-free alone follows only what comes from a released
     pointer, forwards (below) */
  for (int s = 0; ir->ab_on && s < c->nderefs; s++)
    ab_follow(c, c->derefs[s].vreg);
  ab_slice_propagate(c, rel);

  /* Contradictory-guard pruning: also follow vregs tested in multiple branch
     conditions within the remaining AB_MAX_TRACK budget, even if unrelated
     to any subscript. */
  if (c->nt < AB_MAX_TRACK)
  {
    int guard_changed = 0;
    for (int b = 0; b < c->nb && c->nt < AB_MAX_TRACK; b++)
    {
      IRBasicBlock *bb = &c->cfg->blocks[b];
      int cond, ci = ab_cond(c, bb, &cond);
      if (ci < 0)
        continue;
      IRQuadCompact *tq = &ir->compact_instructions[ci];
      int32_t x = ab_value_vreg(tcc_ir_op_get_src1(ir, tq));
      int32_t y = tq->op == TCCIR_OP_CMP ? ab_value_vreg(tcc_ir_op_get_src2(ir, tq)) : -1;
      int32_t cand[4] = {x, ab_copy_of(c, bb->start_idx, ci, x), y, ab_copy_of(c, bb->start_idx, ci, y)};
      for (int k = 0; k < 4; k++)
      {
        int32_t v = cand[k];
        int dup = 0;
        if (v < 0 || !ab_followable(c, v))
          continue;
        for (int j = 0; j < k; j++)
          if (cand[j] == v)
            dup = 1;
        if (dup)
          continue;
        int vt = TCCIR_DECODE_VREG_TYPE(v), vp = TCCIR_DECODE_VREG_POSITION(v);
        if (guard_hits[vt][vp] < 2)
          guard_hits[vt][vp]++;
        if (guard_hits[vt][vp] >= 2)
          guard_changed |= ab_follow(c, v);
      }
    }
    if (guard_changed)
      ab_slice_propagate(c, rel);
  }

  for (int t = 0; t < 4; t++)
  {
    tcc_free(rel[t]);
    tcc_free(guard_hits[t]);
  }
}

/* ---- intervals ---------------------------------------------------------- */

static AbIv ab_fit(int64_t lo, int64_t hi)
{
  if (lo < INT32_MIN || hi > INT32_MAX || lo > hi)
    return AB_TOP;
  return AB_IV((int32_t)lo, (int32_t)hi);
}

/* what an operand holds, in state st */
static AbIv ab_val(AbCtx *c, const AbIv *st, IROperand op)
{
  if (!ab_int_op(op))
    return AB_TOP;
  if (irop_is_immediate(op) && !op.is_lval)
  {
    int32_t k = (int32_t)(uint32_t)irop_get_imm64_ex(c->ir, op);
    return AB_IV(k, k);
  }
  int s = ab_slot(c, ab_value_vreg(op));
  return s >= 0 ? st[s] : AB_TOP;
}

static int ab_const(AbIv a, int32_t *k)
{
  *k = a.lo;
  return a.lo == a.hi;
}

/* the values of a type: the operand's width and signedness */
static AbIv ab_type_range(IROperand d)
{
  switch (irop_get_btype(d))
  {
  case IROP_BTYPE_INT8:
    return d.is_unsigned ? AB_IV(0, 255) : AB_IV(-128, 127);
  case IROP_BTYPE_INT16:
    return d.is_unsigned ? AB_IV(0, 65535) : AB_IV(-32768, 32767);
  default:
    return AB_TOP;
  }
}

static int64_t ab_smear(int64_t v)
{
  int64_t m = 0;
  while (m < v)
    m = 2 * m + 1;
  return m;
}

/* ---- pointers ----------------------------------------------------------- */

/* the bytes an access of btype bt reads or writes; 0 not followed */
static int ab_width(int bt)
{
  switch (bt)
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
  default:
    return 0;
  }
}


/* the object ref (kind, idx, sym), 1 + its index; -1 when the table is full */
static int ab_obj_ref(AbCtx *c, int kind, int idx, Sym *sym, int line)
{
  for (int k = 0; k < c->nobjs; k++)
    if (c->objs[k].kind == kind && c->objs[k].idx == idx && c->objs[k].sym == sym)
      return k + 1;
  if (c->nobjs >= 256)
    return -1;
  if (!(c->nobjs & (c->nobjs - 1)))
    c->objs = tcc_realloc(c->objs, (c->nobjs ? 2 * c->nobjs : 4) * sizeof(AbObjRef));
  AbObjRef *o = &c->objs[c->nobjs++];
  o->kind = kind, o->idx = idx, o->sym = sym, o->line = line;
  o->slo = INT64_MAX, o->shi = INT64_MIN;
  return c->nobjs;
}

/* a pointer OFF bytes into object OBJ, whose size is in [slo, shi] */
static AbIv ab_ptr(int obj, int64_t off, int64_t slo, int64_t shi)
{
  AbIv v = AB_TOP;
  v.obj = obj;
  if (off < INT32_MIN || off > INT32_MAX)
    return v;
  v.lo = v.hi = (int32_t)off;
  if (slo >= 0 && shi >= slo && shi - off <= INT32_MAX && slo - off >= INT32_MIN)
    v.rlo = (int32_t)(slo - off), v.rhi = (int32_t)(shi - off);
  return v;
}

/* a struct whose last member is a flexible array: an initializer may give
   it more than its size */
static int ab_has_flex(CType *t)
{
  Sym *f, *last = NULL;
  if ((t->t & VT_BTYPE) != VT_STRUCT || !t->ref)
    return 0;
  for (f = t->ref->next; f; f = f->next)
    last = f;
  return last && (last->type.t & VT_ARRAY) && last->type.ref && last->type.ref->c <= 1;
}

/* op names a known object (a local, a global, a string literal), or a
   place in one: *v a pointer to it */
static int ab_object(AbCtx *c, IROperand op, AbIv *v)
{
  TCCIRState *ir = c->ir;
  int tag = irop_get_tag(op);
  if (op.is_complex)
    return 0;
  if (tag == IROP_TAG_STACKOFF && irop_get_vreg(op) < 0 && !op.is_param)
  {
    int off = irop_get_stack_offset(op), n = 0, idx = -1;
    int64_t start = INT64_MAX, end = INT64_MIN;
    for (int k = 0; k < ir->ab_nb_objs; k++)
    {
      IRAbObj *o = &ir->ab_objs[k];
      if (o->vreg >= 0 || off < o->off || off >= o->off + o->size)
        continue;
      n++, idx = k;
      if (o->off < start)
        start = o->off;
      if (o->off + o->size > end)
        end = o->off + o->size;
    }
    if (!n)
      return 0;
    /* slots that scopes share: the hull of their objects, none named */
    *v = ab_ptr(n == 1 ? ab_obj_ref(c, AB_OBJ_FRAME, idx, NULL, ir->ab_objs[idx].line) : -1, off - start,
                end - start, end - start);
    return 1;
  }
  if (tag == IROP_TAG_SYMREF)
  {
    IRPoolSymref *r = irop_get_symref_ex(ir, op);
    Sym *sym = r ? r->sym : NULL;
    int align, size;
    /* not an extern scalar: a linker's symbol (`extern uint32_t _sdata`)
       marks where memory starts, not an object of its type's size */
    if (!sym || (sym->type.t & VT_BTYPE) == VT_FUNC || ab_has_flex(&sym->type) ||
        ((sym->type.t & VT_ARRAY) && sym->type.ref && sym->type.ref->c < 0) ||
        ((sym->type.t & VT_EXTERN) && !(sym->type.t & VT_ARRAY)))
      return 0;
    if ((size = type_size(&sym->type, &align)) <= 0)
      return 0;
    *v = ab_ptr(ab_obj_ref(c, AB_OBJ_GLOBAL, 0, sym, 0), r->addend, size, size);
    return 1;
  }
  return 0;
}

/* op is the address of a known object: *v the pointer it is */
static int ab_addr(AbCtx *c, IROperand op, AbIv *v)
{
  return !op.is_lval && ab_object(c, op, v);
}

/* `&x` (LEA): a struct's or array's place in the frame, a global, or a
   scalar variable whose address is taken */
static int ab_lea(AbCtx *c, IROperand op, AbIv *v)
{
  TCCIRState *ir = c->ir;
  int32_t vr = irop_get_vreg(op);
  int w;
  if (vr < 0 || irop_get_tag(op) == IROP_TAG_SYMREF)
    return ab_object(c, op, v);
  if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR || op.is_complex || !(w = ab_width(irop_get_btype(op))))
    return 0;
  for (int k = 0; k < ir->ab_nb_objs; k++)
    if (ir->ab_objs[k].vreg == vr)
    {
      *v = ab_ptr(ab_obj_ref(c, AB_OBJ_FRAME, k, NULL, ir->ab_objs[k].line), 0, ir->ab_objs[k].size,
                  ir->ab_objs[k].size);
      return 1;
    }
  *v = ab_ptr(-1, 0, w, w);
  return 1;
}

/* what op holds: a known object's address, or a followed value */
static AbIv ab_pval(AbCtx *c, IROperand op)
{
  AbIv v;
  if (ab_addr(c, op, &v))
    return v;
  return ab_val(c, c->cur, op);
}

/* x + y (sign -1: x - y) of a pointer and an integer */
static AbIv ab_ptr_add(AbIv p, AbIv i, int sign)
{
  AbIv v = AB_TOP;
  int64_t lo = sign > 0 ? i.lo : -(int64_t)i.hi, hi = sign > 0 ? i.hi : -(int64_t)i.lo;
  v.obj = p.obj;
  if (i.lo == INT32_MIN || i.hi == INT32_MAX)
    return v;
  if (p.lo != INT32_MIN && p.hi != INT32_MAX && (int64_t)p.lo + lo >= INT32_MIN && (int64_t)p.hi + hi <= INT32_MAX)
    v.lo = (int32_t)(p.lo + lo), v.hi = (int32_t)(p.hi + hi);
  if (p.rlo != INT32_MIN && p.rhi != INT32_MAX && (int64_t)p.rlo - hi >= INT32_MIN && (int64_t)p.rhi - lo <= INT32_MAX)
    v.rlo = (int32_t)(p.rlo - hi), v.rhi = (int32_t)(p.rhi - lo);
  return v;
}

/* FUNCPARAMVAL instruction at (from at's block start) of argument idx
   (from 0) of call call_id, whose value is unchanged up to at; -1 none */
static int ab_param_at(AbCtx *c, int from, int at, int call_id, int idx)
{
  TCCIRState *ir = c->ir;
  for (int j = at - 1; j >= from && j >= at - 64; j--)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (q->op != TCCIR_OP_FUNCPARAMVAL)
      continue;
    int64_t e = irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
    if (TCCIR_DECODE_CALL_ID(e) != call_id || TCCIR_DECODE_PARAM_IDX(e) != idx)
      continue;
    int32_t v = ab_value_vreg(tcc_ir_op_get_src1(ir, q));
    for (int k = j + 1; v >= 0 && k < at; k++)
    {
      IRQuadCompact *w = &ir->compact_instructions[k];
      if (irop_config[w->op].has_dest)
      {
        IROperand wd = tcc_ir_op_get_dest(ir, w);
        if (!irop_is_none(wd) && irop_dest_defines_vreg(wd) && irop_get_vreg(wd) == v)
          return -1;
      }
    }
    return j;
  }
  return -1;
}

/* the call at instruction at is of an allocator with a size: the
   FUNCPARAMVAL instructions of its size arguments in p[0], p[1] (-1: none,
   or not found), 1; 0 not an allocator */
static int ab_alloc_call(AbCtx *c, int from, int at, int p[2])
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[at];
  IROperand f = tcc_ir_op_get_src1(ir, q);
  int a, b;
  p[0] = p[1] = -1;
  if (q->op != TCCIR_OP_FUNCCALLVAL || !irop_is_sym(f) || f.is_lval)
    return 0;
  IRPoolSymref *r = irop_get_symref_ex(ir, f);
  if (!r || r->addend || !objsize_alloc_size_args(r->sym, &a, &b))
    return 0;
  int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q)));
  p[0] = ab_param_at(c, from, at, call_id, a - 1);
  if (b)
  {
    p[1] = ab_param_at(c, from, at, call_id, b - 1);
    if (p[1] < 0)
      p[0] = -1;
  }
  return 1;
}

/* the allocator's call at instruction at: a pointer to the start of an
   object of the size its arguments say */
static AbIv ab_alloc(AbCtx *c, int at)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[at];
  int p[2];
  int from = c->cfg->blocks[c->cfg->instr_to_block[at]].start_idx;
  if (!ab_alloc_call(c, from, at, p))
    return AB_TOP;
  int obj = ab_obj_ref(c, AB_OBJ_ALLOC, at, NULL, q->line_num);
  int64_t lo = -1, hi = -1;
  if (p[0] >= 0)
  {
    AbIv a = ab_val(c, c->cur, tcc_ir_op_get_src1(ir, &ir->compact_instructions[p[0]]));
    lo = a.lo, hi = a.hi;
    if (p[1] >= 0)
    {
      AbIv b = ab_val(c, c->cur, tcc_ir_op_get_src1(ir, &ir->compact_instructions[p[1]]));
      if (a.lo >= 0 && b.lo >= 0 && a.hi != INT32_MAX && b.hi != INT32_MAX)
        lo = (int64_t)a.lo * b.lo, hi = (int64_t)a.hi * b.hi;
      else
        lo = hi = -1;
    }
    if (lo < 0 || hi == INT32_MAX || hi > INT32_MAX)
      lo = hi = -1;
  }
  if (obj > 0 && lo >= 0)
  {
    AbObjRef *o = &c->objs[obj - 1];
    if (lo < o->slo)
      o->slo = lo;
    if (hi > o->shi)
      o->shi = hi;
  }
  return ab_ptr(obj, 0, lo, hi);
}

/* the value instruction q computes, in the current state */
static AbIv ab_eval(AbCtx *c, IRQuadCompact *q, IROperand d)
{
  TCCIRState *ir = c->ir;
  IROperand s1 = tcc_ir_op_get_src1(ir, q), s2 = tcc_ir_op_get_src2(ir, q);
  AbIv a, b;
  int32_t k;
  int64_t p[4], lo, hi;
  switch (q->op)
  {
  case TCCIR_OP_ASSIGN:
  case TCCIR_OP_LOAD:
  case TCCIR_OP_STORE: /* into a vreg: a parameter's new value */
    return ab_pval(c, s1);
  case TCCIR_OP_LEA:
    return ab_lea(c, s1, &a) ? a : AB_TOP;
  case TCCIR_OP_ZEXT:
  {
    int w = 32;
    a = ab_val(c, c->cur, s1);
    if (a.obj)
      return AB_TOP;
    for (int i = 0; i < 2; i++)
    {
      int bt = irop_get_btype(i ? d : s1);
      if (bt == IROP_BTYPE_INT8 && w > 8)
        w = 8;
      else if (bt == IROP_BTYPE_INT16 && w > 16)
        w = 16;
    }
    if (w == 32)
      return a;
    if (a.lo >= 0 && a.hi < (1 << w))
      return a;
    return AB_IV(0, (1 << w) - 1);
  }
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  case TCCIR_OP_MUL:
  case TCCIR_OP_SHL:
  case TCCIR_OP_SAR:
  case TCCIR_OP_SHR:
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  case TCCIR_OP_DIV:
  case TCCIR_OP_PDIV:
  case TCCIR_OP_UDIV:
  case TCCIR_OP_IMOD:
  case TCCIR_OP_UMOD:
    break;
  default:
    return AB_TOP;
  }
  if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
  {
    a = ab_pval(c, s1), b = ab_pval(c, s2);
    if (a.obj && !b.obj)
    {
      AbIv r = ab_ptr_add(a, b, q->op == TCCIR_OP_ADD ? 1 : -1);
      r.var = a.var || b.lo != b.hi || ab_slot(c, ab_value_vreg(s2)) >= 0;
      return r;
    }
    if (b.obj && !a.obj && q->op == TCCIR_OP_ADD)
    {
      AbIv r = ab_ptr_add(b, a, 1);
      r.var = b.var || a.lo != a.hi || ab_slot(c, ab_value_vreg(s1)) >= 0;
      return r;
    }
    if (a.obj || b.obj)
      return AB_TOP; /* p - q */
  }
  else
  {
    a = ab_val(c, c->cur, s1), b = ab_val(c, c->cur, s2);
    if (a.obj || b.obj)
      return AB_TOP;
  }
  switch (q->op)
  {
  case TCCIR_OP_ADD:
    return ab_fit((int64_t)a.lo + b.lo, (int64_t)a.hi + b.hi);
  case TCCIR_OP_SUB:
    return ab_fit((int64_t)a.lo - b.hi, (int64_t)a.hi - b.lo);
  case TCCIR_OP_MUL:
    p[0] = (int64_t)a.lo * b.lo, p[1] = (int64_t)a.lo * b.hi, p[2] = (int64_t)a.hi * b.lo, p[3] = (int64_t)a.hi * b.hi;
    lo = hi = p[0];
    for (int i = 1; i < 4; i++)
      lo = p[i] < lo ? p[i] : lo, hi = p[i] > hi ? p[i] : hi;
    return ab_fit(lo, hi);
  case TCCIR_OP_SHL:
    if (!ab_const(b, &k) || k < 0 || k > 31)
      return AB_TOP;
    return ab_fit((int64_t)a.lo * ((int64_t)1 << k), (int64_t)a.hi * ((int64_t)1 << k));
  case TCCIR_OP_SAR:
    if (!ab_const(b, &k) || k < 0 || k > 31)
      return AB_TOP;
    return AB_IV(a.lo >> k, a.hi >> k);
  case TCCIR_OP_SHR:
    if (!ab_const(b, &k) || k < 0 || k > 31)
      return AB_TOP;
    if (k == 0)
      return a;
    if (a.lo >= 0)
      return AB_IV(a.lo >> k, a.hi >> k);
    if (a.hi < 0)
      return AB_IV((int32_t)((uint32_t)a.lo >> k), (int32_t)((uint32_t)a.hi >> k));
    return AB_IV(0, (int32_t)(0xffffffffu >> k));
  case TCCIR_OP_AND:
    if (a.lo >= 0 && b.lo >= 0)
      return AB_IV(0, a.hi < b.hi ? a.hi : b.hi);
    if (a.lo >= 0)
      return AB_IV(0, a.hi);
    if (b.lo >= 0)
      return AB_IV(0, b.hi);
    return AB_TOP;
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
    if (a.lo < 0 || b.lo < 0)
      return AB_TOP;
    hi = ab_smear(a.hi > b.hi ? a.hi : b.hi);
    lo = q->op == TCCIR_OP_OR ? (a.lo > b.lo ? a.lo : b.lo) : 0;
    return ab_fit(lo, hi);
  case TCCIR_OP_DIV:
  case TCCIR_OP_PDIV:
    if (!ab_const(b, &k) || k == 0)
      return AB_TOP;
    if (k > 0)
      return ab_fit((int64_t)a.lo / k, (int64_t)a.hi / k);
    return ab_fit((int64_t)a.hi / k, (int64_t)a.lo / k);
  case TCCIR_OP_UDIV:
    if (!ab_const(b, &k) || k <= 0)
      return AB_TOP;
    if (a.lo >= 0)
      return AB_IV(a.lo / k, a.hi / k);
    if (k == 1)
      return a;
    return AB_IV(0, (int32_t)(0xffffffffu / (uint32_t)k));
  case TCCIR_OP_IMOD:
  {
    int64_t m;
    if (b.lo > 0)
      m = b.hi;
    else if (b.hi < 0 && b.lo > INT32_MIN)
      m = -(int64_t)b.lo;
    else
      return AB_TOP;
    if (a.lo >= 0)
      return ab_fit(0, a.hi < m - 1 ? a.hi : m - 1);
    if (a.hi <= 0)
      return ab_fit(a.lo > 1 - m ? a.lo : 1 - m, 0);
    return ab_fit(1 - m, m - 1);
  }
  case TCCIR_OP_UMOD:
    if (b.lo <= 0)
      return a.lo >= 0 && b.hi < 0 ? a : AB_TOP;
    if (a.lo >= 0)
      return AB_IV(0, a.hi < b.hi - 1 ? a.hi : b.hi - 1);
    return AB_IV(0, b.hi - 1);
  default:
    return AB_TOP;
  }
}

/* instruction i, on the current state */
static void ab_instr(AbCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (!irop_config[q->op].has_dest)
    return;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  if (irop_is_none(d) || !irop_dest_defines_vreg(d))
    return;
  int s = ab_slot(c, irop_get_vreg(d));
  if (s < 0)
    return;
  AbIv r;
  if (c->inl[i] || !ab_int_op(d))
    r = AB_TOP;
  else if (!ir->ab_on)
  {
    /* -Wuse-after-free alone: no ranges, a released pointer through
       copies and p + k */
    int s1 = ab_slot(c, ab_value_vreg(tcc_ir_op_get_src1(ir, q)));
    int s2 = irop_config[q->op].has_src2 ? ab_slot(c, ab_value_vreg(tcc_ir_op_get_src2(ir, q))) : -1;
    r = AB_TOP;
    if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_ADD ||
        q->op == TCCIR_OP_SUB)
      r.freed = (s1 >= 0 && c->cur[s1].freed) || (s2 >= 0 && c->cur[s2].freed);
    c->cur[s] = r;
    return;
  }
  else if (q->op == TCCIR_OP_FUNCCALLVAL)
    r = ab_alloc(c, i);
  else
  {
    r = ab_eval(c, q, d);
    /* a pointer survives copies and + / - of an integer only */
    if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD && q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_ADD &&
        q->op != TCCIR_OP_SUB && q->op != TCCIR_OP_LEA)
      r.rlo = INT32_MIN, r.rhi = INT32_MAX, r.obj = 0;
  }
  AbIv t = ab_type_range(d);
  if (r.lo < t.lo || r.hi > t.hi)
    r = t;
  /* over-approximated when what it is computed from is, or on a path that
     may not run */
  {
    int s1 = ab_slot(c, ab_value_vreg(tcc_ir_op_get_src1(ir, q)));
    int s2 = irop_config[q->op].has_src2 ? ab_slot(c, ab_value_vreg(tcc_ir_op_get_src2(ir, q))) : -1;
    r.wide = (s1 >= 0 && c->cur[s1].wide) || (s2 >= 0 && c->cur[s2].wide) || c->cur[c->nt].lo;
    if (q->op == TCCIR_OP_FUNCCALLVAL)
      r.wide |= c->cur[c->nt].lo;
  }
  {
    int vt = TCCIR_DECODE_VREG_TYPE(irop_get_vreg(d));
    if (r.obj && (vt == TCCIR_VREG_TYPE_VAR || vt == TCCIR_VREG_TYPE_PARAM))
      r.var = 1;
  }
  /* a released pointer stays one through p + k (`p->next`) */
  if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && !c->inl[i])
  {
    int s1 = ab_slot(c, ab_value_vreg(tcc_ir_op_get_src1(ir, q)));
    int s2 = ab_slot(c, ab_value_vreg(tcc_ir_op_get_src2(ir, q)));
    r.freed = (s1 >= 0 && c->cur[s1].freed) || (s2 >= 0 && c->cur[s2].freed);
  }
  else if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD && q->op != TCCIR_OP_STORE)
    r.freed = 0;
  c->cur[s] = r;
}

/* x and y after `x COND y` holds; 0: it cannot */
static int ab_constrain(AbIv *x, int cond, AbIv *y)
{
  switch (cond)
  {
  case TOK_ULT: case TOK_ULE:
    if (x->lo >= 0 && y->lo >= 0)
      return ab_constrain(x, cond == TOK_ULT ? TOK_LT : TOK_LE, y);
    if (y->lo >= 0)
    {
      /* x, as unsigned, below y: x is not negative */
      int64_t h = (int64_t)y->hi - (cond == TOK_ULT);
      if (x->lo < 0)
        x->lo = 0;
      if (x->hi > h)
        x->hi = (int32_t)h;
    }
    else if (y->hi < 0 && x->hi < 0)
      return ab_constrain(x, cond == TOK_ULT ? TOK_LT : TOK_LE, y);
    break;
  case TOK_UGT: case TOK_UGE:
    return ab_constrain(y, cond == TOK_UGT ? TOK_ULT : TOK_ULE, x);
  case TOK_LT:
    if ((int64_t)y->hi - 1 < x->hi)
      x->hi = (int32_t)((int64_t)y->hi - 1 < INT32_MIN ? INT32_MIN : y->hi - 1);
    if ((int64_t)x->lo + 1 > y->lo)
      y->lo = (int32_t)((int64_t)x->lo + 1 > INT32_MAX ? INT32_MAX : x->lo + 1);
    if (y->hi == INT32_MIN || x->lo == INT32_MAX)
      return 0;
    break;
  case TOK_LE:
    if (y->hi < x->hi)
      x->hi = y->hi;
    if (x->lo > y->lo)
      y->lo = x->lo;
    break;
  case TOK_GT:
    return ab_constrain(y, TOK_LT, x);
  case TOK_GE:
    return ab_constrain(y, TOK_LE, x);
  case TOK_EQ:
    if (y->lo > x->lo)
      x->lo = y->lo;
    if (y->hi < x->hi)
      x->hi = y->hi;
    *y = *x;
    break;
  case TOK_NE:
    for (int k = 0; k < 2; k++)
    {
      AbIv *u = k ? y : x, *v = k ? x : y;
      if (v->lo != v->hi)
        continue;
      if (u->lo == v->lo && u->hi == v->lo)
        return 0;
      if (u->lo == v->lo)
        u->lo++;
      else if (u->hi == v->lo)
        u->hi--;
    }
    break;
  }
  return x->lo <= x->hi && y->lo <= y->hi;
}

static int ab_negate(int cond)
{
  switch (cond)
  {
  case TOK_LT: return TOK_GE;
  case TOK_GE: return TOK_LT;
  case TOK_LE: return TOK_GT;
  case TOK_GT: return TOK_LE;
  case TOK_EQ: return TOK_NE;
  case TOK_NE: return TOK_EQ;
  case TOK_ULT: return TOK_UGE;
  case TOK_UGE: return TOK_ULT;
  case TOK_ULE: return TOK_UGT;
  default: return TOK_ULE; /* TOK_UGT */
  }
}

/* narrow state st by `x COND y` (the comparison at ci); 0: infeasible */
static int ab_narrow(AbCtx *c, AbIv *st, int from, int ci, int cond)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *tq = &ir->compact_instructions[ci];
  IROperand xo = tcc_ir_op_get_src1(ir, tq);
  IROperand yo = tq->op == TCCIR_OP_CMP ? tcc_ir_op_get_src2(ir, tq) : irop_make_imm32(-1, 0, IROP_BTYPE_INT32);
  AbIv x = ab_val(c, st, xo), y = ab_val(c, st, yo);
  /* pointers: offsets compare only within one object */
  if ((x.obj || y.obj) && !(x.obj == y.obj && x.obj > 0))
    return 1;
  if (!ab_constrain(&x, cond, &y))
    return 0;
  for (int k = 0; k < 2; k++)
  {
    IROperand op = k ? yo : xo;
    AbIv v = k ? y : x;
    int32_t r = ab_value_vreg(op);
    int s = ab_slot(c, r), sv = ab_slot(c, ab_copy_of(c, from, ci, r));
    if (s >= 0)
      st[s] = v;
    if (sv >= 0)
    {
      AbIv *w = &st[sv];
      if (v.lo > w->lo)
        w->lo = v.lo;
      if (v.hi < w->hi)
        w->hi = v.hi;
      if (w->lo > w->hi)
        return 0;
    }
  }
  return 1;
}

/* ---- the walk ----------------------------------------------------------- */

/* *d grows to hold *v too */
static void ab_hull(AbIv *d, const AbIv *v)
{
  if (v->lo < d->lo)
    d->lo = v->lo;
  if (v->hi > d->hi)
    d->hi = v->hi;
  if (v->rlo < d->rlo)
    d->rlo = v->rlo;
  if (v->rhi > d->rhi)
    d->rhi = v->rhi;
  if (v->obj != d->obj)
    d->obj = -1;
  d->wide |= v->wide;
  d->var |= v->var;
  d->freed &= v->freed;
}

static int ab_pdom_intersect(int b1, int b2, const int *rev_rpo, const int *ipdom)
{
  while (b1 != b2)
  {
    while (rev_rpo[b1] > rev_rpo[b2])
      b1 = ipdom[b1];
    while (rev_rpo[b2] > rev_rpo[b1])
      b2 = ipdom[b2];
  }
  return b1;
}

static int ab_pdom(const AbCtx *c, int a, int b)
{
  if (a < 0 || a >= c->nb || b < 0 || b >= c->nb || !c->pdom_tin)
    return 0;
  return c->pdom_tin[a] >= 0 && c->pdom_tin[b] >= c->pdom_tin[a] && c->pdom_tout[b] <= c->pdom_tout[a];
}

/* Post-dominator DFS intervals on blocks reaching an exit (virtual exit = nb). */
static void ab_compute_pdom(AbCtx *c)
{
  IRCFG *cfg = c->cfg;
  const int nb = c->nb, N = nb + 1, exit_n = nb;
  int *rev_rpo = tcc_malloc(N * sizeof(int));
  int *rev_order = tcc_malloc(N * sizeof(int));
  int *post = tcc_malloc(N * sizeof(int));
  int *ipdom = tcc_malloc(N * sizeof(int));
  int *stk_n = tcc_malloc(N * sizeof(int));
  int *stk_i = tcc_malloc(N * sizeof(int));
  uint8_t *vis = tcc_mallocz(N);
  int sp = 0, np = 0;

  for (int i = 0; i < N; i++)
    rev_rpo[i] = ipdom[i] = -1;

  vis[exit_n] = 1;
  stk_n[0] = exit_n;
  stk_i[0] = 0;
  sp = 1;
  while (sp > 0)
  {
    int u = stk_n[sp - 1], idx = stk_i[sp - 1];
    int lim = u == exit_n ? nb : cfg->blocks[u].num_preds;
    if (idx < lim)
    {
      stk_i[sp - 1] = idx + 1;
      int w = u == exit_n ? idx : cfg->blocks[u].preds[idx];
      if (u == exit_n && (cfg->blocks[w].num_succs != 0 || cfg->blocks[w].rpo_number < 0))
        continue;
      if (cfg->blocks[w].rpo_number < 0 || vis[w])
        continue;
      vis[w] = 1;
      stk_n[sp] = w;
      stk_i[sp] = 0;
      sp++;
    }
    else
    {
      post[np++] = u;
      sp--;
    }
  }
  for (int k = 0; k < np; k++)
  {
    int u = post[np - 1 - k];
    rev_order[k] = u;
    rev_rpo[u] = k;
  }

  ipdom[exit_n] = exit_n;
  int changed = 1;
  while (changed)
  {
    changed = 0;
    for (int k = 1; k < np; k++)
    {
      int u = rev_order[k], new_ipdom = -1;
      IRBasicBlock *ub = &cfg->blocks[u];
      if (ub->num_succs == 0)
        new_ipdom = exit_n;
      else
      {
        for (int j = 0; j < ub->num_succs; j++)
        {
          int v = ub->succs[j];
          if (rev_rpo[v] >= 0 && ipdom[v] >= 0)
            new_ipdom = new_ipdom < 0 ? v : ab_pdom_intersect(v, new_ipdom, rev_rpo, ipdom);
        }
      }
      if (new_ipdom >= 0 && ipdom[u] != new_ipdom)
      {
        ipdom[u] = new_ipdom;
        changed = 1;
      }
    }
  }

  int *first_c = tcc_malloc(N * sizeof(int));
  int *next_s = tcc_malloc(N * sizeof(int));
  for (int i = 0; i < N; i++)
    first_c[i] = next_s[i] = -1;
  for (int i = 0; i < nb; i++)
    if (ipdom[i] >= 0)
    {
      next_s[i] = first_c[ipdom[i]];
      first_c[ipdom[i]] = i;
    }

  c->pdom_tin = tcc_malloc(N * sizeof(int));
  c->pdom_tout = tcc_malloc(N * sizeof(int));
  for (int i = 0; i < N; i++)
    c->pdom_tin[i] = c->pdom_tout[i] = -1;

  int dfs_t = 0;
  stk_n[0] = exit_n;
  stk_i[0] = first_c[exit_n];
  c->pdom_tin[exit_n] = dfs_t++;
  sp = 1;
  while (sp > 0)
  {
    int u = stk_n[sp - 1], ch = stk_i[sp - 1];
    if (ch >= 0)
    {
      stk_i[sp - 1] = next_s[ch];
      c->pdom_tin[ch] = dfs_t++;
      stk_n[sp] = ch;
      stk_i[sp] = first_c[ch];
      sp++;
    }
    else
    {
      c->pdom_tout[u] = dfs_t - 1;
      sp--;
    }
  }

  tcc_free(first_c);
  tcc_free(next_s);
  tcc_free(rev_rpo);
  tcc_free(rev_order);
  tcc_free(post);
  tcc_free(ipdom);
  tcc_free(stk_n);
  tcc_free(stk_i);
  tcc_free(vis);
}

static void ab_join(AbIv *dst, uint8_t *reached, const AbIv *src, int nt, int32_t nt_lo)
{
  if (!*reached)
  {
    memcpy(dst, src, nt * sizeof(AbIv));
    dst[nt - 1].lo = nt_lo;
    *reached = 1;
    return;
  }
  for (int s = 0; s < nt - 1; s++)
    ab_hull(&dst[s], &src[s]);
  if (nt_lo < dst[nt - 1].lo)
    dst[nt - 1].lo = nt_lo;
}

/* the widening of one bound after two plain joins: to 0 / -1 when the sign
   holds, else to the type's end */
static int32_t ab_widen_lo(int32_t h, int32_t n, int k)
{
  return k < 2 ? n : n >= 0 && h >= 0 ? 0 : INT32_MIN;
}

static int32_t ab_widen_hi(int32_t h, int32_t n, int k)
{
  return k < 2 ? n : n < 0 && h < 0 ? -1 : INT32_MAX;
}

/* state st leaves along an edge to block `to` (-1: out of the function) */
static void ab_edge(AbCtx *c, int to, const AbIv *st)
{
  int drop = 0;
  int32_t nt_lo = st[c->nt].lo;
  /* Rejoining at a strict post-dominator closes the open wide branch. */
  if (to >= 0 && nt_lo > 0 && nt_lo - 1 != to && ab_pdom(c, to, nt_lo - 1))
    nt_lo = 0;
  for (int k = c->nact - 1; k >= 0; k--)
  {
    AbLoop *l = &c->loops[c->act[k]];
    if (to >= 0 && to == l->head)
    {
      if (!drop)
        ab_join(l->back, &l->back_reach, st, c->ns, nt_lo);
      return;
    }
    if (to >= 0 && ab_in_loop(c, c->act[k], to))
      break;
    l->has_exit = 1;
    if (l->quiet)
      drop = 1;
  }
  if (!drop && to >= 0)
    ab_join(&c->in[(size_t)to * c->ns], &c->reach[to], st, c->ns, nt_lo);
}

/* subscript s, in the current state */
static void ab_check(AbCtx *c, int si)
{
  IRAbSite *s = &c->sites[si];
  AbHit *h = &c->hits[si];
  int slot = ab_slot(c, s->vreg);
  AbIv v = slot >= 0 ? c->cur[slot] : AB_TOP;
  int64_t lo = v.lo, hi = v.hi, max = (int64_t)s->n - 1 + s->one_past;
  int side;
  if (c->cur[c->nt].lo)
    return; /* the path may not run */
  if (s->is_unsigned)
  {
    if (v.hi < 0)
      lo += (int64_t)1 << 32, hi += (int64_t)1 << 32;
    else if (v.lo < 0)
      return;
  }
  if (lo > max)
    side = 1;
  else if (hi < 0)
    side = 2;
  else
    return;
  if (!h->side)
  {
    h->side = side, h->lo = lo, h->hi = hi, h->first = lo;
  }
  else if (h->side == side)
  {
    if (lo < h->lo)
      h->lo = lo;
    if (hi > h->hi)
      h->hi = hi;
  }
  else
    return;
  if (lo != hi)
    h->ranges = 1;
}

/* access di through a pointer, in the current state */
static void ab_dcheck(AbCtx *c, int di)
{
  AbDeref *d = &c->derefs[di];
  AbDHit *h = &c->dhits[di];
  int slot = ab_slot(c, d->vreg), side;
  if (slot < 0 || c->cur[c->nt].lo)
    return;
  AbIv v = c->cur[slot];
  if (v.freed && c->ir->ab_uaf && c->uaf_ok)
    h->freed = 1;
  if (!c->checking || !c->ir->ab_on || !v.obj || !v.var)
    return;
  /* proven: every offset it may have is past the end, or before the start */
  if (v.rhi != INT32_MAX && (int64_t)v.rhi < d->width)
    side = 1;
  else if (v.hi < 0)
    side = 2;
  else
    return;
  if (v.lo == INT32_MIN || v.hi == INT32_MAX)
    return; /* the offset itself is unknown: say nothing that would need it */
  if (!h->side)
  {
    h->side = side, h->lo = v.lo, h->hi = v.hi, h->first = v.lo, h->obj = v.obj;
  }
  else if (h->side == side)
  {
    if (v.lo < h->lo)
      h->lo = v.lo;
    if (v.hi > h->hi)
      h->hi = v.hi;
    if (v.obj != h->obj)
      h->obj = -1;
  }
  else
    return;
  if (v.lo != v.hi)
    h->ranges = 1;
  if (side == 1 && v.rhi > 0)
    h->partial = 1;
}

/* free fi runs: what it releases was released on every path already (a
   second free), and is released from here on */
static void ab_free(AbCtx *c, int fi)
{
  AbFree *f = &c->frees[fi];
  int s = ab_slot(c, f->vreg), sv = ab_slot(c, f->var);
  if (c->uaf_ok && !c->cur[c->nt].lo && ((s >= 0 && c->cur[s].freed) || (sv >= 0 && c->cur[sv].freed)))
    c->free_hit[fi] = 1;
  if (s >= 0)
    c->cur[s].freed = 1;
  if (sv >= 0)
    c->cur[sv].freed = 1;
}

/* is the comparison at ci on an over-approximated value */
static int ab_cond_wide(AbCtx *c, int from, int ci)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *tq = &ir->compact_instructions[ci];
  for (int k = 0; k < 2; k++)
  {
    if (k && tq->op != TCCIR_OP_CMP)
      break;
    int32_t r = ab_value_vreg(k ? tcc_ir_op_get_src2(ir, tq) : tcc_ir_op_get_src1(ir, tq));
    int s = ab_slot(c, r), sv = ab_slot(c, ab_copy_of(c, from, ci, r));
    if ((s >= 0 && c->cur[s].wide) || (sv >= 0 && c->cur[sv].wide))
      return 1;
  }
  return 0;
}

static void ab_block(AbCtx *c, int b)
{
  TCCIRState *ir = c->ir;
  IRBasicBlock *bb = &c->cfg->blocks[b];
  int si = c->site_first[b], di = c->deref_first[b], fi = c->free_first[b], last = bb->end_idx - 1, cond, ci;
  /* the budget is time: a block's instructions, and its state copied in
     (and out on each edge), which grows with what is followed */
  if ((c->visits += bb->end_idx - bb->start_idx + (c->ns >> 3)) > AB_BUDGET)
  {
    c->abort = 1;
    return;
  }
  memcpy(c->cur, &c->in[(size_t)b * c->ns], c->ns * sizeof(AbIv));
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    for (; si < c->nsites && c->sites[si].start == i; si++)
      if (c->checking)
        ab_check(c, si);
    for (; di < c->nderefs && c->derefs[di].at == i; di++)
      if (c->checking || c->uaf_ok)
        ab_dcheck(c, di);
    for (; fi < c->nfrees && c->frees[fi].at == i; fi++)
      ab_free(c, fi);
    ab_instr(c, i);
  }
  IRQuadCompact *lq = &ir->compact_instructions[last];
  int next = bb->end_idx < c->n ? c->cfg->instr_to_block[bb->end_idx] : -1;
  if (lq->op == TCCIR_OP_JUMP)
  {
    int t = (int)tcc_ir_op_dest_imm(ir, lq);
    ab_edge(c, t >= 0 && t < c->n ? c->cfg->instr_to_block[t] : -1, c->cur);
  }
  else if (lq->op == TCCIR_OP_JUMPIF)
  {
    int t = (int)tcc_ir_op_dest_imm(ir, lq);
    int tb = t >= 0 && t < c->n ? c->cfg->instr_to_block[t] : -1;
    if (!ir->ab_on || (ci = ab_cond(c, bb, &cond)) < 0)
    {
      ab_edge(c, tb, c->cur);
      ab_edge(c, next, c->cur);
      return;
    }
    memcpy(c->tmp, c->cur, c->ns * sizeof(AbIv));
    memcpy(c->tmp2, c->cur, c->ns * sizeof(AbIv));
    int ok1 = ab_narrow(c, c->tmp, bb->start_idx, ci, cond);
    int ok2 = ab_narrow(c, c->tmp2, bb->start_idx, ci, ab_negate(cond));
    /* undecided on an over-approximated value: the edge may never be
       taken -- unless it leaves the loop, which it does once it ends */
    if (ok1 && ok2 && ab_cond_wide(c, bb->start_idx, ci))
    {
      int l = c->inner[b];
      if ((l < 0 || (tb >= 0 && ab_in_loop(c, l, tb))) && !c->tmp[c->nt].lo)
        c->tmp[c->nt].lo = b + 1;
      if ((l < 0 || (next >= 0 && ab_in_loop(c, l, next))) && !c->tmp2[c->nt].lo)
        c->tmp2[c->nt].lo = b + 1;
    }
    if (ok1)
      ab_edge(c, tb, c->tmp);
    if (ok2)
      ab_edge(c, next, c->tmp2);
  }
  else if (lq->op == TCCIR_OP_RETURNVALUE || lq->op == TCCIR_OP_RETURNVOID)
    ab_edge(c, -1, c->cur);
  else if (tcc_ir_cfg_instr_ends_flow(ir, lq))
  {
    /* a noreturn call or a trap: the program may stop in this iteration
       (inside an inlined body it does not count, as the call it is) */
    if (!c->inl[last])
      for (int k = 0; k < c->nact; k++)
        c->loops[c->act[k]].has_exit = 1;
  }
  else
    ab_edge(c, next, c->cur);
}

static void ab_loop(AbCtx *c, int l);

/* the blocks of loop l (-1: the function) once, from their in-states */
static void ab_walk(AbCtx *c, int l)
{
  int nitems = l < 0 ? c->ntop : c->loops[l].nitems, *items = l < 0 ? c->top : c->loops[l].items;
  for (int k = 0; k < nitems && !c->abort; k++)
  {
    int b = items[k];
    if (!c->reach[b])
      continue;
    if (c->head_loop[b] >= 0 && c->head_loop[b] != l)
      ab_loop(c, c->head_loop[b]);
    else
      ab_block(c, b);
  }
}

/* one pass over loop l from header state h: what comes back in l->back */
static void ab_pass(AbCtx *c, AbLoop *l, const AbIv *h)
{
  for (int k = 0; k < l->nbody; k++)
    c->reach[l->body[k]] = 0;
  memcpy(&c->in[(size_t)l->head * c->ns], h, c->ns * sizeof(AbIv));
  c->reach[l->head] = 1;
  l->back_reach = 0;
  l->has_exit = 0;
  ab_walk(c, (int)(l - c->loops));
}

static int ab_leq(const AbIv *a, const AbIv *b, int nt)
{
  for (int s = 0; s < nt; s++)
    if (a[s].lo < b[s].lo || a[s].hi > b[s].hi || a[s].rlo < b[s].rlo || a[s].rhi > b[s].rhi ||
        (a[s].obj != b[s].obj && b[s].obj != -1) || a[s].freed < b[s].freed)
      return 0;
  return 1;
}

static void ab_loop(AbCtx *c, int li)
{
  AbLoop *l = &c->loops[li];
  const int nt = c->ns;
  const size_t sz = nt * sizeof(AbIv);
  AbIv *h = tcc_malloc(3 * sz), *h0 = h + nt, *nh = h + 2 * nt;
  memcpy(h, &c->in[(size_t)l->head * nt], sz);
  l->back = tcc_malloc(sz);
  l->active = 1;
  l->quiet = 0;
  c->act[c->nact++] = li;

  /* definite iterations, one by one */
  int iter = 0;
  if (l->has_site)
    for (; iter < AB_UNROLL && !c->abort; iter++)
    {
      ab_pass(c, l, h);
      if (!l->back_reach)
        goto done; /* it ended */
      memcpy(h, l->back, sz);
      if (l->has_exit)
        break; /* the next trip may not happen */
    }
  if (c->abort)
    goto done;

  /* the rest: widen to a post-fixpoint, narrow, then the final pass */
  {
    const int saved_checking = c->checking, saved_uaf = c->uaf_ok;
    memcpy(h0, h, sz);
    c->checking = 0;
    c->uaf_ok = 0;
    l->quiet = 1;
    for (int k = 0; !c->abort; k++)
    {
      ab_pass(c, l, h);
      memcpy(nh, h0, sz);
      if (l->back_reach)
        for (int s = 0; s < nt; s++)
          ab_hull(&nh[s], &l->back[s]);
      if (ab_leq(nh, h, nt))
        break;
      for (int s = 0; s < nt; s++)
      {
        if (s == c->nt)
        {
          if (nh[s].lo < h[s].lo)
            h[s].lo = nh[s].lo;
          continue;
        }
        if (nh[s].lo < h[s].lo)
          h[s].lo = ab_widen_lo(h[s].lo, nh[s].lo, k);
        if (nh[s].hi > h[s].hi)
          h[s].hi = ab_widen_hi(h[s].hi, nh[s].hi, k);
        if (nh[s].rlo < h[s].rlo)
          h[s].rlo = ab_widen_lo(h[s].rlo, nh[s].rlo, k);
        if (nh[s].rhi > h[s].rhi)
          h[s].rhi = ab_widen_hi(h[s].rhi, nh[s].rhi, k);
        if (nh[s].obj != h[s].obj)
          h[s].obj = -1;
        h[s].freed &= nh[s].freed;
      }
    }
    for (int k = 0; k < 2 && !c->abort && c->ir->ab_on; k++)
    {
      ab_pass(c, l, h);
      memcpy(nh, h0, sz);
      if (l->back_reach)
        for (int s = 0; s < nt; s++)
          ab_hull(&nh[s], &l->back[s]);
      for (int s = 0; s < c->nt; s++)
      {
        if (nh[s].lo > h[s].lo)
          h[s].lo = nh[s].lo;
        if (nh[s].hi < h[s].hi)
          h[s].hi = nh[s].hi;
        if (nh[s].rlo > h[s].rlo)
          h[s].rlo = nh[s].rlo;
        if (nh[s].rhi < h[s].rhi)
          h[s].rhi = nh[s].rhi;
      }
    }
    /* what the loop carries is over-approximated from here on */
    for (int s = 0; s < c->nt; s++)
      if (h[s].lo != h0[s].lo || h[s].hi != h0[s].hi || h[s].rlo != h0[s].rlo || h[s].rhi != h0[s].rhi)
        h[s].wide = 1;
    /* the final pass lets states out, and checks nothing: the trips it
       stands for happen only for some values of what is unknown (`j < n`
       past the trips the header decided), so even a range entirely out of
       bounds there is not proven on a path that is known to run */
    l->quiet = 0;
    c->uaf_ok = saved_uaf; /* the released bits are a fixpoint now */
    if (!c->abort)
      ab_pass(c, l, h);
    c->checking = saved_checking;
  }
done:
  c->nact--;
  l->active = 0;
  tcc_free(l->back);
  l->back = NULL;
  tcc_free(h);
}

/* ---- setup -------------------------------------------------------------- */

/* the natural loops: 0, or -1 when the CFG is irreducible or too big */
static int ab_find_loops(AbCtx *c)
{
  IRCFG *cfg = c->cfg;
  const int nb = c->nb;
  int *stack = tcc_malloc(nb * sizeof(int));
  c->head_loop = tcc_malloc(nb * sizeof(int));
  c->inner = tcc_malloc(nb * sizeof(int));
  for (int b = 0; b < nb; b++)
    c->head_loop[b] = c->inner[b] = -1;
  c->bwords = (nb + 31) / 32;
  for (int r = 0; r < cfg->rpo_count; r++)
  {
    int u = cfg->rpo_order[r];
    IRBasicBlock *ub = &cfg->blocks[u];
    for (int k = 0; k < ub->num_succs; k++)
    {
      int h = ub->succs[k], l;
      if (cfg->blocks[h].rpo_number < 0 || cfg->blocks[h].rpo_number > r)
        continue;
      if (!tcc_ir_cfg_dominates(cfg, h, u))
        goto fail; /* irreducible */
      if ((l = c->head_loop[h]) < 0)
      {
        if (c->nloops >= AB_MAX_LOOPS)
          goto fail;
        l = c->head_loop[h] = c->nloops++;
        c->loops = tcc_realloc(c->loops, c->nloops * sizeof(AbLoop));
        c->bits = tcc_realloc(c->bits, (size_t)c->nloops * c->bwords * sizeof(uint32_t));
        memset(&c->loops[l], 0, sizeof(AbLoop));
        memset(&c->bits[(size_t)l * c->bwords], 0, c->bwords * sizeof(uint32_t));
        c->loops[l].head = h;
        c->bits[(size_t)l * c->bwords + (h >> 5)] |= 1u << (h & 31);
      }
      /* the blocks that reach the latch u without passing h */
      int sp = 0;
      uint32_t *bits = &c->bits[(size_t)l * c->bwords];
      if (!((bits[u >> 5] >> (u & 31)) & 1))
      {
        bits[u >> 5] |= 1u << (u & 31);
        stack[sp++] = u;
      }
      while (sp)
      {
        IRBasicBlock *xb = &cfg->blocks[stack[--sp]];
        for (int p = 0; p < xb->num_preds; p++)
        {
          int y = xb->preds[p];
          if (cfg->blocks[y].rpo_number < 0 || ((bits[y >> 5] >> (y & 31)) & 1))
            continue;
          bits[y >> 5] |= 1u << (y & 31);
          stack[sp++] = y;
        }
      }
    }
  }
  /* sizes, then the nesting: bigger loops first */
  int *order = tcc_malloc((c->nloops + 1) * sizeof(int));
  for (int l = 0; l < c->nloops; l++)
  {
    AbLoop *lp = &c->loops[l];
    lp->body = tcc_malloc(nb * sizeof(int));
    for (int r = 0; r < cfg->rpo_count; r++)
      if (ab_in_loop(c, l, cfg->rpo_order[r]))
        lp->body[lp->nbody++] = cfg->rpo_order[r];
    order[l] = l;
  }
  for (int i = 1; i < c->nloops; i++)
    for (int j = i; j > 0 && c->loops[order[j]].nbody > c->loops[order[j - 1]].nbody; j--)
    {
      int t = order[j];
      order[j] = order[j - 1], order[j - 1] = t;
    }
  for (int i = 0; i < c->nloops; i++)
  {
    AbLoop *lp = &c->loops[order[i]];
    lp->parent = c->inner[lp->head];
    for (int k = 0; k < lp->nbody; k++)
      c->inner[lp->body[k]] = order[i];
  }
  tcc_free(order);
  /* each loop's own items, and the function's, in RPO */
  c->top = tcc_malloc(nb * sizeof(int));
  for (int l = 0; l < c->nloops; l++)
    c->loops[l].items = tcc_malloc(c->loops[l].nbody * sizeof(int));
  for (int r = 0; r < cfg->rpo_count; r++)
  {
    int b = cfg->rpo_order[r], l = c->inner[b];
    int owner = c->head_loop[b] >= 0 ? c->loops[c->head_loop[b]].parent : l;
    if (c->head_loop[b] >= 0)
    {
      /* the header: an item of its loop (walked there) and of the parent */
      AbLoop *self = &c->loops[c->head_loop[b]];
      self->items[self->nitems++] = b;
    }
    if (owner < 0)
      c->top[c->ntop++] = b;
    else if (c->head_loop[b] >= 0 || l == owner)
      c->loops[owner].items[c->loops[owner].nitems++] = b;
  }
  tcc_free(stack);
  return 0;
fail:
  tcc_free(stack);
  return -1;
}

static int ab_site_cmp(const void *a, const void *b)
{
  const IRAbSite *x = a, *y = b;
  return x->start < y->start ? -1 : x->start > y->start;
}

/* a recorded subscript the IR still has: its address computation reads
   the index */
static int ab_site_valid(AbCtx *c, IRAbSite *s)
{
  TCCIRState *ir = c->ir;
  if (!s->done || s->start >= s->end || s->end > c->n || c->inl[s->start])
    return 0;
  for (int i = s->start; i < s->end; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (ab_value_vreg(tcc_ir_op_get_src1(ir, q)) == s->vreg || ab_value_vreg(tcc_ir_op_get_src2(ir, q)) == s->vreg)
      return 1;
  }
  return 0;
}

static void ab_report(AbCtx *c)
{
  for (int i = 0; i < c->nsites; i++)
  {
    IRAbSite *s = &c->sites[i];
    AbHit *h = &c->hits[i];
    int said = 0;
    if (!h->side)
      continue;
    for (int k = 0; k < c->ir->ab_nb_said && !said; k++)
      said = h->side == 1 && !h->ranges && c->ir->ab_said[2 * k] == s->line && c->ir->ab_said[2 * k + 1] >= h->lo &&
             c->ir->ab_said[2 * k + 1] <= h->hi;
    if (said)
      continue;
    if (h->ranges)
      tcc_warning_once_at(warn_array_bounds, s->line, "array subscript [%lld, %lld] is outside array bounds of '%s'",
                          (long long)h->lo, (long long)h->hi, s->type);
    else
      tcc_warning_once_at(warn_array_bounds, s->line, "array subscript %lld is %s array bounds of '%s'",
                          (long long)h->first, h->side == 1 ? "above" : "below", s->type);
    if (h->lo == h->hi)
      tcc_note("%i:the subscript is %lld on a path that reaches it", s->line, (long long)h->lo);
    else
      tcc_note("%i:the subscript is in [%lld, %lld] on the paths that reach it", s->line, (long long)h->lo,
               (long long)h->hi);
  }
}

/* the accesses through pointer vregs, in order: not in an inlined body, not
   on a line whose subscript the index check follows (`a[i]` is both) */
static void ab_collect_derefs(AbCtx *c)
{
  TCCIRState *ir = c->ir;
  for (int i = 0; i < c->n && c->nderefs < AB_MAX_DEREFS; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (c->inl[i] || q->op == TCCIR_OP_NOP)
      continue;
    for (int role = 0; role < 3; role++)
    {
      IROperand op;
      if (role == 0 && irop_config[q->op].has_dest)
        op = tcc_ir_op_get_dest(ir, q);
      else if (role == 1 && irop_config[q->op].has_src1)
        op = tcc_ir_op_get_src1(ir, q);
      else if (role == 2 && irop_config[q->op].has_src2)
        op = tcc_ir_op_get_src2(ir, q);
      else
        continue;
      int32_t v;
      int w, line = q->line_num, dup = 0;
      if (irop_is_none(op) || irop_get_tag(op) != IROP_TAG_VREG || !op.is_lval || op.is_complex ||
          (v = irop_get_vreg(op)) < 0 || !(w = ab_width(irop_get_btype(op))))
        continue;
      for (int k = 0; k < c->nsites && !dup; k++)
        dup = c->sites[k].line == line;
      for (int k = c->nderefs - 1; k >= 0 && c->derefs[k].at == i && !dup; k--)
        dup = c->derefs[k].vreg == v;
      if (dup)
        continue;
      if (!(c->nderefs & (c->nderefs - 1)))
        c->derefs = tcc_realloc(c->derefs, (c->nderefs ? 2 * c->nderefs : 4) * sizeof(AbDeref));
      AbDeref *d = &c->derefs[c->nderefs++];
      d->at = i, d->line = line, d->vreg = v, d->width = (uint8_t)w;
    }
  }
}

/* the call at instruction at releases its argument: the argument's index
   (from 0), the call's id; -1 not a deallocator */
static int ab_dealloc_call(TCCIRState *ir, int at, int *call_id)
{
  IRQuadCompact *q = &ir->compact_instructions[at];
  IROperand f;
  int k;
  if (q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
    return -1;
  f = tcc_ir_op_get_src1(ir, q);
  if (!irop_is_sym(f) || f.is_lval)
    return -1;
  IRPoolSymref *r = irop_get_symref_ex(ir, f);
  if (!r || r->addend || !(k = objsize_dealloc_arg(r->sym)))
    return -1;
  *call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q)));
  return k - 1;
}

/* the deallocators' calls, in order (not in an inlined body) */
static void ab_collect_frees(AbCtx *c)
{
  TCCIRState *ir = c->ir;
  for (int i = 0; i < c->n && c->nfrees < AB_MAX_DEREFS; i++)
  {
    int call_id, k = c->inl[i] ? -1 : ab_dealloc_call(ir, i, &call_id);
    if (k < 0)
      continue;
    int from = c->cfg->blocks[c->cfg->instr_to_block[i]].start_idx;
    int j = ab_param_at(c, from, i, call_id, k);
    int32_t v = j >= 0 ? ab_value_vreg(tcc_ir_op_get_src1(ir, &ir->compact_instructions[j])) : -1;
    if (v < 0)
      continue;
    if (!(c->nfrees & (c->nfrees - 1)))
      c->frees = tcc_realloc(c->frees, (c->nfrees ? 2 * c->nfrees : 4) * sizeof(AbFree));
    AbFree *f = &c->frees[c->nfrees++];
    f->at = i, f->param = j, f->line = ir->compact_instructions[i].line_num, f->vreg = v;
    f->var = TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP ? ab_copy_of(c, from, j, v) : v;
  }
}

/* the name of the variable vreg v is, or copies or offsets (`p->next`) at
   instruction at; NULL */
static const char *ab_var_name(AbCtx *c, int at, int32_t v)
{
  TCCIRState *ir = c->ir;
  const int from = c->cfg->blocks[c->cfg->instr_to_block[at]].start_idx;
  for (int depth = 0; v >= 0 && TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP && depth < 4; depth++)
  {
    int32_t w = -1;
    for (int j = at - 1; j >= from && j >= at - 16 && w < 0; j--)
    {
      IRQuadCompact *q = &ir->compact_instructions[j];
      if (!irop_config[q->op].has_dest)
        continue;
      IROperand d = tcc_ir_op_get_dest(ir, q);
      if (irop_is_none(d) || !irop_dest_defines_vreg(d) || irop_get_vreg(d) != v)
        continue;
      if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
        w = ab_value_vreg(tcc_ir_op_get_src1(ir, q));
      if (w < 0 && (q->op == TCCIR_OP_ADD))
        w = ab_value_vreg(tcc_ir_op_get_src2(ir, q));
      at = j;
      break;
    }
    v = w;
  }
  for (int k = 0; v >= 0 && k < ir->ab_nb_objs; k++)
    if (ir->ab_objs[k].vreg == v && ir->ab_objs[k].tok)
      return get_tok_str(ir->ab_objs[k].tok, NULL);
  return NULL;
}

/* -Wuse-after-free's reports */
static void ab_freport(AbCtx *c)
{
  for (int i = 0; i < c->nderefs; i++)
  {
    AbDeref *d = &c->derefs[i];
    const char *name;
    if (!c->dhits[i].freed)
      continue;
    name = ab_var_name(c, d->at, d->vreg);
    if (name)
      tcc_warning_once_at(warn_use_after_free, d->line, "'%s' is used after it was freed", name);
    else
      tcc_warning_once_at(warn_use_after_free, d->line, "a pointer is used after it was freed");
  }
  for (int i = 0; i < c->nfrees; i++)
  {
    AbFree *f = &c->frees[i];
    const char *name;
    if (!c->free_hit[i])
      continue;
    name = ab_var_name(c, f->param, f->vreg);
    if (name)
      tcc_warning_once_at(warn_use_after_free, f->line, "'%s' is freed twice", name);
    else
      tcc_warning_once_at(warn_use_after_free, f->line, "a pointer is freed twice");
  }
}

static void ab_dreport(AbCtx *c)
{
  TCCIRState *ir = c->ir;
  for (int i = 0; i < c->nderefs; i++)
  {
    AbDeref *d = &c->derefs[i];
    AbDHit *h = &c->dhits[i];
    AbObjRef *o = h->obj > 0 ? &c->objs[h->obj - 1] : NULL;
    const char *name = NULL;
    char type[64] = "", size[48] = "";
    int w = d->width, decl = 0, bytes = -1;
    const int aligned = h->lo % w == 0 && h->hi % w == 0 && !h->partial;
    if (!h->side)
      continue;
    if (o && o->kind == AB_OBJ_FRAME)
    {
      IRAbObj *fo = &ir->ab_objs[o->idx];
      name = fo->tok ? get_tok_str(fo->tok, NULL) : NULL;
      pstrcpy(type, sizeof type, fo->type);
      decl = fo->line, bytes = fo->size;
    }
    else if (o && o->kind == AB_OBJ_GLOBAL)
    {
      CType ct = o->sym->type;
      int align;
      name = (o->sym->v & ~SYM_STRUCT) < SYM_FIRST_ANOM ? get_tok_str(o->sym->v, NULL) : NULL;
      bytes = type_size(&o->sym->type, &align);
      ct.t &= ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE);
      type_to_str(type, sizeof type - 4, &ct, NULL);
      for (char *p = type; (p = strstr(p, " [")) != NULL;)
        memmove(p, p + 1, strlen(p));
    }
    else if (o && o->kind == AB_OBJ_ALLOC && o->slo <= o->shi)
    {
      if (o->slo == o->shi)
        snprintf(size, sizeof size, "%lld bytes", (long long)o->shi);
      else
        snprintf(size, sizeof size, "%lld to %lld bytes", (long long)o->slo, (long long)o->shi);
    }
    if (type[0] && !strchr(type, '['))
      pstrcat(type, sizeof type, "[1]");
    if (aligned && type[0] && h->ranges)
      tcc_warning_once_at(warn_array_bounds, d->line, "array subscript [%lld, %lld] is outside array bounds of '%s'",
                          (long long)(h->lo / w), (long long)(h->hi / w), type);
    else if (aligned && type[0])
      tcc_warning_once_at(warn_array_bounds, d->line, "array subscript %lld is outside array bounds of '%s'",
                          (long long)(h->first / w), type);
    else if (aligned && size[0] && h->ranges)
      tcc_warning_once_at(warn_array_bounds, d->line, "array subscript [%lld, %lld] is outside the %s allocated",
                          (long long)(h->lo / w), (long long)(h->hi / w), size);
    else if (aligned && size[0])
      tcc_warning_once_at(warn_array_bounds, d->line, "array subscript %lld is outside the %s allocated",
                          (long long)(h->first / w), size);
    else if (name && bytes > 0)
      tcc_warning_once_at(warn_array_bounds, d->line, "access of %d bytes at offset %lld is outside '%s' (%d bytes)", w,
                          (long long)h->first, name, bytes);
    else if (size[0])
      tcc_warning_once_at(warn_array_bounds, d->line, "access of %d bytes at offset %lld is outside the %s allocated", w,
                          (long long)h->first, size);
    else
      tcc_warning_once_at(warn_array_bounds, d->line, "access of %d bytes at offset %lld is %s the object it points into",
                          w, (long long)h->first, h->side == 1 ? "past the end of" : "before the start of");
    if (name && decl)
      tcc_note("%i:'%s' declared here", decl, name);
    else if (o && o->kind == AB_OBJ_ALLOC && o->line)
      tcc_note("%i:allocated here", o->line);
    if (aligned && h->lo == h->hi)
      tcc_note("%i:the subscript is %lld on a path that reaches it", d->line, (long long)(h->lo / w));
    else if (aligned)
      tcc_note("%i:the subscript is in [%lld, %lld] on the paths that reach it", d->line, (long long)(h->lo / w),
               (long long)(h->hi / w));
    else if (h->lo == h->hi)
      tcc_note("%i:the offset is %lld bytes on a path that reaches it", d->line, (long long)h->lo);
    else
      tcc_note("%i:the offset is in [%lld, %lld] bytes on the paths that reach it", d->line, (long long)h->lo,
               (long long)h->hi);
  }
}

void tcc_ir_ab_check(TCCIRState *ir)
{
  AbCtx c;
  const int n = ir->next_instruction_index;
  memset(&c, 0, sizeof c);
  c.ir = ir;
  c.n = n;
  c.sites = ir->ab_sites;
  c.nsites = ir->ab_on ? ir->ab_nb_sites : 0;
  if (!n)
    goto out;
  /* -Wuse-after-free: only a function that releases something */
  int any_free = 0;
  for (int i = 0, call_id; ir->ab_uaf && i < n && !any_free; i++)
    any_free = ab_dealloc_call(ir, i, &call_id) >= 0;
  if (!ir->ab_on && !any_free)
    goto out;
  for (int i = 0; i < n; i++)
  {
    int op = ir->compact_instructions[i].op;
    if (op == TCCIR_OP_IJUMP || op == TCCIR_OP_SETJMP || op == TCCIR_OP_NL_SETJMP || op == TCCIR_OP_SWITCH_TABLE ||
        (op == TCCIR_OP_INLINE_ASM && tcc_ir_asm_goto_target(ir, &ir->compact_instructions[i], 0) >= 0))
      goto out;
  }
  c.inl = tcc_mallocz(n);
  for (int k = 0; k < ir->ab_nb_inl; k++)
    for (int i = ir->ab_inl[2 * k]; i < ir->ab_inl[2 * k + 1] && i < n; i++)
      c.inl[i] = 1;
  /* the subscripts that are still there, in order */
  tcc_qsort(c.sites, c.nsites, sizeof(IRAbSite), ab_site_cmp);
  int ns = 0;
  for (int i = 0; i < c.nsites; i++)
    if (ab_site_valid(&c, &c.sites[i]))
      c.sites[ns++] = c.sites[i];
  c.nsites = ns;
  ab_collect_derefs(&c);
  if (!c.nsites && !c.nderefs && !any_free)
    goto out;

  c.cfg = tcc_ir_cfg_build(ir);
  if (!c.cfg || (c.nb = c.cfg->num_blocks) > AB_MAX_BLOCKS)
    goto out;
  if (any_free)
    ab_collect_frees(&c);
  tcc_ir_cfg_compute_dominators(c.cfg);
  if (ab_find_loops(&c) < 0)
    goto out;
  ab_compute_pdom(&c);

  c.mapn[TCCIR_VREG_TYPE_VAR] = ir->next_local_variable;
  c.mapn[TCCIR_VREG_TYPE_TEMP] = ir->next_temporary_variable;
  c.mapn[TCCIR_VREG_TYPE_PARAM] = ir->next_parameter;
  for (int t = TCCIR_VREG_TYPE_VAR; t <= TCCIR_VREG_TYPE_PARAM; t++)
  {
    c.map[t] = tcc_malloc((c.mapn[t] + 1) * sizeof(int));
    for (int p = 0; p < c.mapn[t]; p++)
      c.map[t][p] = -1;
  }
  /* loops with a bounds check are unrolled while their trips are decided
     (-Wuse-after-free needs no trip of its own) */
  for (int i = 0; ir->ab_on && i < c.nsites + c.nderefs; i++)
  {
    int b = c.cfg->instr_to_block[i < c.nsites ? c.sites[i].start : c.derefs[i - c.nsites].at];
    for (int l = c.inner[b]; l >= 0; l = c.loops[l].parent)
      c.loops[l].has_site = 1;
  }
  ab_slice(&c);
  c.ns = c.nt + 1;
  if (!c.nt || (size_t)c.ns * c.nb * sizeof(AbIv) > AB_MAX_STATE)
    goto out;

  c.in = tcc_malloc((size_t)c.nb * c.ns * sizeof(AbIv));
  c.reach = tcc_mallocz(c.nb);
  c.cur = tcc_malloc(3 * c.ns * sizeof(AbIv));
  c.tmp = c.cur + c.ns;
  c.tmp2 = c.tmp + c.ns;
  c.hits = tcc_mallocz(c.nsites * sizeof(AbHit));
  c.site_first = tcc_malloc(c.nb * sizeof(int));
  for (int b = 0, si = 0; b < c.nb; b++)
  {
    while (si < c.nsites && c.sites[si].start < c.cfg->blocks[b].start_idx)
      si++;
    c.site_first[b] = si;
  }
  c.dhits = tcc_mallocz((c.nderefs + 1) * sizeof(AbDHit));
  c.deref_first = tcc_malloc(c.nb * sizeof(int));
  for (int b = 0, di = 0; b < c.nb; b++)
  {
    while (di < c.nderefs && c.derefs[di].at < c.cfg->blocks[b].start_idx)
      di++;
    c.deref_first[b] = di;
  }
  c.free_hit = tcc_mallocz(c.nfrees + 1);
  c.free_first = tcc_malloc(c.nb * sizeof(int));
  for (int b = 0, fi = 0; b < c.nb; b++)
  {
    while (fi < c.nfrees && c.frees[fi].at < c.cfg->blocks[b].start_idx)
      fi++;
    c.free_first[b] = fi;
  }

  for (int s = 0; s < c.nt; s++)
    c.in[s] = AB_TOP;
  c.in[c.nt] = AB_IV(0, 0); /* the entry: certainly reached */
  c.reach[0] = 1;
  c.checking = 1;
  c.uaf_ok = 1;
  ab_walk(&c, -1);
  ab_report(&c);
  if (ir->ab_on)
    ab_dreport(&c);
  if (ir->ab_uaf)
    ab_freport(&c);

out:
  tcc_free(c.inl);
  for (int t = 0; t < 4; t++)
    tcc_free(c.map[t]);
  for (int l = 0; l < c.nloops; l++)
  {
    tcc_free(c.loops[l].body);
    tcc_free(c.loops[l].items);
  }
  tcc_free(c.loops);
  tcc_free(c.bits);
  tcc_free(c.head_loop);
  tcc_free(c.pdom_tin);
  tcc_free(c.pdom_tout);
  tcc_free(c.inner);
  tcc_free(c.top);
  tcc_free(c.in);
  tcc_free(c.reach);
  tcc_free(c.cur);
  tcc_free(c.hits);
  tcc_free(c.site_first);
  tcc_free(c.objs);
  tcc_free(c.derefs);
  tcc_free(c.deref_first);
  tcc_free(c.dhits);
  tcc_free(c.frees);
  tcc_free(c.free_first);
  tcc_free(c.free_hit);
  if (c.cfg)
    tcc_ir_cfg_free(c.cfg);
  tcc_ir_ab_free(ir);
}
