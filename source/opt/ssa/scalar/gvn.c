/*
 *  TCC IR - SSA Global Value Numbering (GVN)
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
#include "ssa_opt.h"
#include "opt_ssa_domwalk.h"
#include "opt_utils.h" /* pure-helper predicates + call-parameter accessors */
#include "opt_range.h"
#include "licm.h" /* tcc_ir_get_func_purity */
#include "opt/ssa/gvn.h"

/* ============================================================================
 * Dominator-Tree Global Value Numbering
 *
 * Walk the dominator tree in preorder. At each block, hash each pure
 * instruction by (opcode, src1, src2). If a matching hash exists from a
 * dominating block, convert the redundant instruction to ASSIGN dest = result.
 * The cprop pass will then propagate the copy in the next driver iteration.
 *
 * This avoids calling replace_all_uses which can extend live ranges and
 * corrupt phi resolution.
 * ============================================================================ */

#define GVN_HASH_SIZE 256

typedef struct GVNEntry {
  int op;
  int32_t src1;
  int32_t src2;
  int32_t src3;  /* 3rd operand (MLA accumulator); 0 for non-MLA */
  int32_t imm1;
  int32_t imm2;
  int32_t imm3;
  Sym *sym1;     /* resolved sym for SYMREF operands (NULL otherwise) */
  Sym *sym2;
  Sym *sym3;
  uint8_t s1_tag;
  uint8_t s2_tag;
  uint8_t s3_tag;
  uint8_t s1_lval; /* lval-flag per src — key identity + STORE invalidation (local cache) */
  uint8_t s2_lval;
  uint8_t s3_lval;
  uint8_t is64;    /* result width — btype is not part of the operand key */
  int32_t result_vr;
  int def_idx;
  struct GVNEntry *next;
} GVNEntry;

/* Non-lval STACKOFF without a backing vreg (Addr[StackLoc[-N]]) is a
 * compile-time-constant frame address — safe to key by offset alone. */
#define GVN_SRC_OK(s) \
  (!(s).is_lval && !irop_is_llocal((s)) && \
   (!irop_is_local((s)) || ((s).tag == IROP_TAG_STACKOFF && irop_get_vreg(s) < 0)))

static int gvn_is_pure_alu(int op)
{
  switch (op) {
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  case TCCIR_OP_MUL:
  case TCCIR_OP_UMULL:
  case TCCIR_OP_ZEXT:
  case TCCIR_OP_MLA: /* dest = src1 * src2 + accum (also pure, has 3rd operand) */
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  case TCCIR_OP_SHL:
  case TCCIR_OP_SHR:
  case TCCIR_OP_SAR:
  case TCCIR_OP_ROR:
  case TCCIR_OP_BOOL_AND:
  case TCCIR_OP_BOOL_OR:
    return 1;
  default:
    return 0;
  }
}

static int gvn_is_commutative(int op)
{
  return ir_op_has(op, IROP_A_COMMUTATIVE);
}

static uint32_t gvn_hash(int op, uint8_t s1_tag, int32_t s1, int32_t imm1, Sym *sym1,
                          uint8_t s2_tag, int32_t s2, int32_t imm2, Sym *sym2,
                          uint8_t s3_tag, int32_t s3, int32_t imm3, Sym *sym3)
{
  uint32_t h = (uint32_t)op * 2654435761u;
  h ^= ((uint32_t)s1_tag << 28) ^ (uint32_t)s1 * 2246822519u;
  h ^= (uint32_t)imm1 * 3266489917u;
  h ^= ((uint32_t)s2_tag << 28) ^ (uint32_t)s2 * 374761393u;
  h ^= (uint32_t)imm2 * 668265263u;
  h ^= ((uint32_t)s3_tag << 28) ^ (uint32_t)s3 * 1597334677u;
  h ^= (uint32_t)imm3 * 1442695041u;
  h ^= (uint32_t)(uintptr_t)sym1 * 2654435761u;
  h ^= (uint32_t)(uintptr_t)sym2 * 2246822519u;
  h ^= (uint32_t)(uintptr_t)sym3 * 3266489917u;
  return h & (GVN_HASH_SIZE - 1);
}

/* A local volatile VAR operand: two identical reads of it must not be CSE'd,
 * since every load is a mandated memory access.  (Volatile globals carry the
 * flag on their Sym and are handled by the s*_sym VT_VOLATILE checks.) */
static int gvn_operand_is_volatile_var(TCCIRState *ir, IROperand s)
{
  int32_t v = irop_get_vreg(s);
  if (v < 0 || TCCIR_DECODE_VREG_TYPE(v) != TCCIR_VREG_TYPE_VAR ||
      !tcc_ir_vreg_is_valid(ir, v))
    return 0;
  IRLiveInterval *li = tcc_ir_vreg_live_interval(ir, v);
  return li && li->is_volatile;
}

/* An lvalue source that reads memory through a pointer (or a member of a
 * volatile aggregate) carries its volatility on the operand only, not on a Sym
 * or a VAR interval: `*p` with `volatile int *p`.  Two such reads are two
 * mandated accesses and must not be numbered together. */
static int gvn_operand_is_volatile_deref(TCCIRState *ir, IROperand s)
{
  return s.is_lval && tcc_ir_access_is_volatile(ir, s);
}

/* SYMREF pool entries are never deduplicated, so key them by resolved
 * (sym, addend) — two references to the same global must compare equal. */
static void gvn_operand_key(TCCIRState *ir, IROperand op, uint8_t *tag, int32_t *vr,
                            int32_t *imm, Sym **sym)
{
  *tag = op.tag;
  *vr = irop_get_vreg(op);
  *sym = NULL;
  if (op.tag == IROP_TAG_IMM32 || op.tag == IROP_TAG_F32)
    *imm = op.u.imm32;
  else if (op.tag == IROP_TAG_STACKOFF)
    *imm = op.u.imm32;
  else if (op.tag == IROP_TAG_SYMREF) {
    IRPoolSymref *sr = irop_get_symref_ex(ir, op);
    if (sr) {
      *sym = sr->sym;
      *imm = (int32_t)sr->addend;
    } else
      *imm = (int32_t)op.u.pool_idx;
  } else if (op.tag == IROP_TAG_I64 || op.tag == IROP_TAG_F64)
    *imm = (int32_t)op.u.pool_idx;
  else
    *imm = 0;
}

static GVNEntry *gvn_find(GVNEntry **table, int op, uint8_t s1_tag, int32_t s1,
                           int32_t imm1, Sym *sym1, uint8_t s2_tag, int32_t s2,
                           int32_t imm2, Sym *sym2, uint8_t s3_tag, int32_t s3,
                           int32_t imm3, Sym *sym3)
{
  uint32_t h = gvn_hash(op, s1_tag, s1, imm1, sym1, s2_tag, s2, imm2, sym2,
                        s3_tag, s3, imm3, sym3);
  for (GVNEntry *e = table[h]; e; e = e->next) {
    if (e->op == op && e->s1_tag == s1_tag && e->src1 == s1 && e->imm1 == imm1 &&
        e->sym1 == sym1 && e->s2_tag == s2_tag && e->src2 == s2 && e->imm2 == imm2 &&
        e->sym2 == sym2 && e->s3_tag == s3_tag && e->src3 == s3 && e->imm3 == imm3 &&
        e->sym3 == sym3)
      return e;
  }
  return NULL;
}

/* Scope tracking: record entries added per domtree level so we can pop them */
typedef struct { GVNEntry **slot; GVNEntry *prev; } GVNScopeUndo;

static GVNScopeUndo *undo_stack;
static int undo_count;
static int undo_cap;

static void gvn_scope_push(GVNEntry **table, GVNEntry *entry)
{
  uint32_t h = gvn_hash(entry->op, entry->s1_tag, entry->src1, entry->imm1, entry->sym1,
                         entry->s2_tag, entry->src2, entry->imm2, entry->sym2,
                         entry->s3_tag, entry->src3, entry->imm3, entry->sym3);
  if (undo_count >= undo_cap) {
    int nc = undo_cap ? undo_cap * 2 : 64;
    undo_stack = tcc_realloc(undo_stack, nc * sizeof(GVNScopeUndo));
    undo_cap = nc;
  }
  undo_stack[undo_count++] = (GVNScopeUndo){ &table[h], table[h] };
  entry->next = table[h];
  table[h] = entry;
}

static void gvn_scope_pop_to(int saved_count)
{
  while (undo_count > saved_count) {
    GVNScopeUndo *u = &undo_stack[--undo_count];
    *u->slot = u->prev;
  }
}

/* Entry storage.  Every allocated entry is pushed into the table right away
 * (one undo record each), so pool_count == undo_count, and an entry popped by
 * gvn_reset is unreachable: the pool is a stack that gvn_reset rewinds with the
 * scope.  It lives in fixed chunks so table pointers stay valid as it grows.
 * One GVNEntry per IR instruction up front was the largest allocation of a
 * big -O2 function (~160 KB on regcomp.c's largest), while the live depth
 * is a small fraction of that.  pool_allocs keeps the old per-function cap of
 * n allocations, so an over-budget function still stops numbering at the
 * same point. */
#define GVN_POOL_CHUNK 64
static GVNEntry **pool_chunks;
static int pool_nchunks;
static int pool_count;  /* live entries (== undo_count) */
static int pool_allocs; /* entries handed out in this function */
static int pool_cap;

static GVNEntry *gvn_alloc_entry(void)
{
  if (pool_allocs >= pool_cap)
    return NULL;
  int c = pool_count / GVN_POOL_CHUNK;
  if (c == pool_nchunks) {
    pool_chunks = tcc_realloc(pool_chunks, (pool_nchunks + 1) * sizeof(*pool_chunks));
    pool_chunks[pool_nchunks++] = tcc_malloc(GVN_POOL_CHUNK * sizeof(GVNEntry));
  }
  pool_allocs++;
  GVNEntry *e = &pool_chunks[c][pool_count++ % GVN_POOL_CHUNK];
  memset(e, 0, sizeof(*e));
  return e;
}

static void gvn_pool_free(void)
{
  for (int c = 0; c < pool_nchunks; c++)
    tcc_free(pool_chunks[c]);
  tcc_free(pool_chunks);
  pool_chunks = NULL;
  pool_nchunks = 0;
}

/* PARAM mutation bitmap.  A PARAM that is the dest of any STORE/ASSIGN-write
 * is not safe to use as a GVN hash key — its value changes mid-function.
 * Built once per function in ssa_opt_gvn().  Indexed by PARAM position. */
static uint8_t *param_mutated;
static int param_mutated_cap;

static int gvn_param_is_stable(int32_t vreg)
{
  if (vreg < 0)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_PARAM)
    return 0;
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  if (pos >= param_mutated_cap)
    return 0;
  return !(param_mutated[pos / 8] & (1u << (pos % 8)));
}

/* A plain (non-lvalue) read of a PARAM whose address was taken (`&p`, or a
 * nested-function capture): the pointer value lives in a memory cell that any
 * store through an aliased pointer can rewrite, so a local-cache entry keyed
 * on it goes stale after a store even though the operand carries no lval
 * flag.  Both encodings count: a plain VREG read and the vreg-backed STACKOFF
 * spill encoding.  A param only written through its pointee (`p->x = v`, a
 * deref store whose dest decodes to the param) does NOT count: that writes
 * the pointee, not the param's own cell — 491_block_copy_last_word_live's
 * copy loop stores through `it` on every iteration and must keep its CSE of
 * `it + 4` across them.  A direct write to a param's cell is already killed
 * by GVN_KILL_SRC on the writing instruction itself. */
static int gvn_src_addrtaken_param(TCCIRState *ir, uint8_t tag, int32_t vr)
{
  if ((tag != IROP_TAG_VREG && tag != IROP_TAG_STACKOFF) || vr < 0)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_PARAM)
    return 0;
  return tcc_ir_vreg_flag_addrtaken_get(ir, vr);
}

/* Block-local value numbering for sources GVN cannot scope across blocks:
 * VAR/memory reads (lval), multi-def vregs, mutated PARAMs.  Entries live in a
 * small per-block cache with the legacy local_alu_cse kill rules: killed on
 * source-vreg redef, on stores/addrtaken-writes when a source reads memory or
 * plain-reads an address-taken PARAM, flushed on calls/BLOCK_COPY/INLINE_ASM
 * (callees mutate addrtaken VARs). */
#define GVN_LOCAL_MAX 32

/* -1: never CSE (double indirection), 0: stable SSA value (dominator scope),
 *  1: block-local only */
static int gvn_src_class(IRSSAOptCtx *ctx, IROperand s)
{
  if (irop_is_llocal(s))
    return -1;
  int32_t v = irop_get_vreg(s);
  /* A frontend temporary slot (get_temp_local_var, VR_TEMP_LOCAL) is reused
   * across expressions and is not in SSA: the overflow builtins park one
   * operand in it, then the next call's -- `x SAR #63` of the second value
   * was replaced by the first's (x86_64, where the 64-bit operands of
   * __builtin_mul_overflow go through such slots).  Never number it. */
  if (VR_IS_TEMP_LOCAL(v))
    return -1;
  if (s.is_lval)
    return 1;
  if (irop_is_local(s))
    return (s.tag == IROP_TAG_STACKOFF && v < 0) ? 0 : 1;
  if (v >= 0) {
    int t = TCCIR_DECODE_VREG_TYPE(v);
    if (t == TCCIR_VREG_TYPE_TEMP) {
      IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, v);
      return (vi && vi->def_count <= 1) ? 0 : 1;
    }
    if (t == TCCIR_VREG_TYPE_PARAM)
      return gvn_param_is_stable(v) ? 0 : 1;
    return 1;
  }
  return 0;
}

static int gvn_local_flushes(int op)
{
  /* Stores are invalidated one location at a time (gvn_local_invalidate);
   * a BLOCK_COPY flushes everything. */
  if (op == TCCIR_OP_BLOCK_COPY)
    return 1;
  /* Everything else that may write memory GVN does not track flushes too:
   * __builtin_apply / setjmp (an expression over `*p` was reused across an
   * apply that rewrote *p), asm and its operand markers, VLA SP changes, the
   * static chain, POSTINC. */
  return ir_op_has(op, IR_HZ_FROM_OP & ~(IR_HZ_MEM_READ | IR_HZ_MEM_WRITE | IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ |
                                          IR_HZ_HINT | IR_HZ_CALL_PARAM));
}

static int gvn_local_invalidate(TCCIRState *ir, GVNEntry *lc, int lcount, IRQuadCompact *q)
{
  if (gvn_local_flushes(q->op))
    return 0;
  int is_store_like = (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
                       q->op == TCCIR_OP_STORE_POSTINC);
  int32_t kill = -1;
  int aliases_mem = 0;
  if (irop_config[q->op].has_dest) {
    kill = tcc_ir_op_dest_vreg(ir, q);
    if (kill >= 0) {
      IRLiveInterval *li = tcc_ir_vreg_live_interval(ir, kill);
      if (li && li->addrtaken)
        aliases_mem = 1;
    }
  }
  if (!is_store_like && kill < 0)
    return lcount;
  int w = 0;
  for (int c = 0; c < lcount; c++) {
    GVNEntry *e = &lc[c];
    int kills = 0;
    if ((is_store_like || aliases_mem) && (e->s1_lval || e->s2_lval || e->s3_lval))
      kills = 1;
    /* Same for an entry keyed on a plain read of an address-taken PARAM: a
     * store through a pointer that may alias its cell rewrites the pointer
     * value the entry was numbered from, stale even without an lval operand
     * (gvn-local-cache-keeps-address-taken-param-over-store). */
    if ((is_store_like || aliases_mem) &&
        (gvn_src_addrtaken_param(ir, e->s1_tag, e->src1) ||
         gvn_src_addrtaken_param(ir, e->s2_tag, e->src2) ||
         gvn_src_addrtaken_param(ir, e->s3_tag, e->src3)))
      kills = 1;
    #define GVN_KILL_SRC(tg, vr) (((tg) == IROP_TAG_VREG || (tg) == IROP_TAG_STACKOFF) && (vr) == kill)
    if (kill >= 0 && (GVN_KILL_SRC(e->s1_tag, e->src1) || GVN_KILL_SRC(e->s2_tag, e->src2) ||
                      GVN_KILL_SRC(e->s3_tag, e->src3) || e->result_vr == kill))
      kills = 1;
    #undef GVN_KILL_SRC
    if (!kills)
      lc[w++] = *e;
  }
  return w;
}

static int gvn_local_eq(const GVNEntry *e,
                        uint8_t t1, uint8_t l1, int32_t v1, int32_t m1, Sym *y1,
                        uint8_t t2, uint8_t l2, int32_t v2, int32_t m2, Sym *y2,
                        uint8_t t3, uint8_t l3, int32_t v3, int32_t m3, Sym *y3)
{
  return e->s1_tag == t1 && e->s1_lval == l1 && e->src1 == v1 && e->imm1 == m1 && e->sym1 == y1 &&
         e->s2_tag == t2 && e->s2_lval == l2 && e->src2 == v2 && e->imm2 == m2 && e->sym2 == y2 &&
         e->s3_tag == t3 && e->s3_lval == l3 && e->src3 == v3 && e->imm3 == m3 && e->sym3 == y3;
}

/* Would consumer instr at use_idx itself CSE once cur_vr is replaced by rep_vr? */
static int gvn_consumer_would_cse(IRSSAOptCtx *ctx, GVNEntry **table, int use_idx,
                                  int32_t cur_vr, int32_t rep_vr)
{
  TCCIRState *ir = ctx->ir;
  if (use_idx < 0 || use_idx >= ir->next_instruction_index)
    return 0;
  IRQuadCompact *uq = &ir->compact_instructions[use_idx];
  if (!gvn_is_pure_alu(uq->op) || uq->op == TCCIR_OP_MLA)
    return 0;
  if (!irop_config[uq->op].has_src1 || !irop_config[uq->op].has_src2)
    return 0;
  int32_t udv = tcc_ir_op_dest_vreg(ir, uq);
  if (udv < 0 || TCCIR_DECODE_VREG_TYPE(udv) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IROperand us1 = tcc_ir_op_get_src1(ir, uq);
  IROperand us2 = tcc_ir_op_get_src2(ir, uq);
  if (!GVN_SRC_OK(us1) || !GVN_SRC_OK(us2))
    return 0;
  uint8_t t1, t2;
  int32_t v1, v2, m1, m2;
  Sym *y1, *y2;
  gvn_operand_key(ir, us1, &t1, &v1, &m1, &y1);
  gvn_operand_key(ir, us2, &t2, &v2, &m2, &y2);
  if (t1 == IROP_TAG_VREG && v1 == cur_vr)
    v1 = rep_vr;
  if (t2 == IROP_TAG_VREG && v2 == cur_vr)
    v2 = rep_vr;
  if (gvn_find(table, uq->op, t1, v1, m1, y1, t2, v2, m2, y2, 0, 0, 0, NULL))
    return 1;
  if (gvn_is_commutative(uq->op) &&
      gvn_find(table, uq->op, t2, v2, m2, y2, t1, v1, m1, y1, 0, 0, 0, NULL))
    return 1;
  return 0;
}

/* LEA of a vreg-backed stack slot (address of an anonymous temp local, encoded
 * as a STACKOFF with vreg < -1) computes a frame address invariant across the
 * whole function.  CSE repeated LEAs of the same slot (dominator-scoped) into
 * one canonical LEA + ASSIGN copies, replacing the retired flat-IR lea_cse
 * pass.  vreg == -1 STACKOFFs are left to lea_fold, whose single-use
 * precondition CSE would break. */
static int gvn_try_lea(IRSSAOptCtx *ctx, GVNEntry **table, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  IROperand dest = tcc_ir_op_get_dest(ir, q);
  int32_t dest_vr = irop_get_vreg(dest);
  if (dest_vr < 0 || dest.is_lval || TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, dest_vr);
  if (vi && vi->def_count > 1)
    return 0;

  IROperand src = tcc_ir_op_get_src1(ir, q);
  if (irop_get_tag(src) != IROP_TAG_STACKOFF || src.is_lval ||
      irop_get_vreg(src) >= -1 || VR_IS_TEMP_LOCAL(irop_get_vreg(src)))
    return 0;

  /* Key by the normalized frame offset (irop_get_stack_offset masks the
   * ctype_idx half of u.s for STRUCT operands) so two views of the same slot
   * that differ only in type metadata compare equal. */
  uint8_t s1_tag = irop_get_tag(src);
  int32_t s1_vr = irop_get_vreg(src);
  int32_t s1_imm = irop_get_stack_offset(src);

  GVNEntry *existing = gvn_find(table, TCCIR_OP_LEA, s1_tag, s1_vr, s1_imm, NULL,
                                 0, 0, 0, NULL, 0, 0, 0, NULL);
  if (existing && existing->def_idx > i)
    existing = NULL;

  if (existing) {
    IROperand new_src = dest;
    irop_set_word(new_src, existing->result_vr);
    new_src.tag = IROP_TAG_VREG;
    new_src.is_lval = 0;
    new_src.u.imm32 = 0;
    IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, existing->result_vr);
    if (rvi) ssa_opt_add_use_instr(rvi, i);
    q->op = TCCIR_OP_ASSIGN;
    tcc_ir_set_src1(ir, i, new_src);
    tcc_ir_set_src2_none(ir, i);
    return 1;
  }

  GVNEntry *e = gvn_alloc_entry();
  if (!e)
    return 0;
  e->op = TCCIR_OP_LEA;
  e->s1_tag = s1_tag;
  e->src1 = s1_vr;
  e->imm1 = s1_imm;
  e->result_vr = dest_vr;
  e->def_idx = i;
  gvn_scope_push(table, e);
  return 0;
}

/* CSE duplicate calls to "const" runtime helpers — routines that touch no
 * memory, so two calls with equal arguments are interchangeable (the contract
 * stated on ir_opt_is_pure_helper_name / tcc_ir_is_pure_aeabi).
 *
 * Without this, every call is opaque to GVN (gvn_local_flushes) and the
 * soft-float helpers are re-called for each occurrence of the same expression.
 * It also costs REACHABILITY proofs: `isunordered(x,y) || !isunordered(x,y)`
 * is a tautology only once both calls are known to be one value, which is what
 * lets the dead arm — and its call to an undefined link_error symbol — be
 * deleted (gcc torture ieee/compare-fp-3 test7).
 *
 * Because these helpers read no memory, an intervening store or impure call
 * cannot change the result; only the argument values decide it.  That is why an
 * entry may live in the dominator-scoped table rather than the local cache that
 * the call barrier flushes.
 *
 * Limited to one or two register arguments, which covers the whole aeabi
 * compare/convert/arith set. */
#define GVN_PURE_CALL_MAX_ARGS 2

static int gvn_pure_callee(TCCIRState *ir, IRQuadCompact *q, Sym **out_sym)
{
  IROperand callee = tcc_ir_op_get_src1(ir, q);
  if (irop_get_tag(callee) != IROP_TAG_SYMREF)
    return 0;
  IRPoolSymref *sr = irop_get_symref_ex(ir, callee);
  if (!sr || !sr->sym || sr->addend != 0)
    return 0;
  const char *name = ir_opt_helper_table_name(sr->sym);
  if (!name)
    return 0;
  if (!tcc_ir_is_pure_aeabi(name) && !ir_opt_is_pure_helper_name(name))
    return 0;
  *out_sym = sr->sym;
  return 1;
}

/* Nothing between the two calls (exclusive) can have changed an argument.
 * Needed only for arguments that are not SSA-stable — after inlining these are
 * lvalue reads of the caller's stack slots, whose value is whatever memory
 * holds at that point.  A jump target ends the stretch because control could
 * enter carrying other values; stores and impure calls because either can
 * write the slot, including through a pointer. */
static int gvn_pure_call_args_unchanged(IRSSAOptCtx *ctx, int from, int to,
                                        const IROperand *args, int nargs)
{
  TCCIRState *ir = ctx->ir;
  if (from < 0 || to <= from)
    return 0;
  for (int k = from + 1; k < to; k++) {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->is_jump_target) /* before the NOP skip: a NOP can be the join */
      return 0;
    if (q->op == TCCIR_OP_NOP)
      continue;
    switch (q->op) {
    case TCCIR_OP_STORE:
    case TCCIR_OP_STORE_INDEXED:
    case TCCIR_OP_STORE_POSTINC:
    case TCCIR_OP_BLOCK_COPY:
    case TCCIR_OP_FUNCCALLVAL:
    case TCCIR_OP_FUNCCALLVOID:
    case TCCIR_OP_INLINE_ASM:
    case TCCIR_OP_ASM_INPUT:
    case TCCIR_OP_ASM_OUTPUT:
    case TCCIR_OP_VLA_ALLOC:
    case TCCIR_OP_SETJMP:
    case TCCIR_OP_LONGJMP:
    case TCCIR_OP_NL_SETJMP:
    case TCCIR_OP_NL_LONGJMP:
      return 0;
    default:
      break;
    }
    int32_t dv = tcc_ir_op_dest_vreg(ir, q);
    if (dv < 0)
      continue;
    for (int a = 0; a < nargs; a++)
      if (irop_get_vreg(args[a]) == dv)
        return 0;
  }
  return 1;
}

/* Reuse `prev_vr` for redundant call `call_idx` (returning `old_vr`, or <0 for void).
 * Direct replacement cannot run when a consumer carries a barrel-shift sidecar
 * (`ssa_opt_can_replace_all_uses`), so fall back to `old_vr <- prev_vr [ASSIGN]`,
 * keeping the consumer's vreg identity intact. */
static int gvn_reuse_call_result(IRSSAOptCtx *ctx, int call_idx, int32_t old_vr, int32_t prev_vr)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[call_idx];
  if (old_vr >= 0) {
    if (ssa_opt_can_replace_all_uses(ctx, old_vr)) {
      if (!ssa_opt_replace_all_uses(ctx, old_vr, prev_vr))
        return 0;
    } else {
      IROperand new_src = tcc_ir_op_get_dest(ir, q);
      irop_set_word(new_src, prev_vr);
      new_src.tag = IROP_TAG_VREG;
      new_src.is_lval = 0;
      new_src.u.imm32 = 0;
      IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, prev_vr);
      if (rvi)
        ssa_opt_add_use_instr(rvi, call_idx);
      q->op = TCCIR_OP_ASSIGN;
      tcc_ir_set_src1(ir, call_idx, new_src);
      tcc_ir_set_src2_none(ir, call_idx);
      ir_opt_nop_call_params(ir, call_idx);
      return 1;
    }
  }
  ir_opt_nop_call_params(ir, call_idx);
  ssa_opt_nop_instr(ctx, call_idx);
  return 1;
}

static int gvn_try_pure_call(IRSSAOptCtx *ctx, GVNEntry **table, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];

  Sym *callee = NULL;
  if (!gvn_pure_callee(ir, q, &callee))
    return 0;

  int32_t dest_vr = tcc_ir_op_dest_vreg(ir, q);
  if (dest_vr < 0 || tcc_ir_op_dest_is_lval(ir, q) ||
      TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *dvi = ssa_opt_vinfo(ctx, dest_vr);
  if (dvi && dvi->def_count > 1)
    return 0;

  /* Read the argument list.  A helper with more arguments than the key can
   * hold must not be numbered, or two different calls would collide. */
  IROperand args[GVN_PURE_CALL_MAX_ARGS];
  int nargs = 0;
  while (nargs < GVN_PURE_CALL_MAX_ARGS &&
         ir_opt_get_call_param_operand(ir, i, nargs, &args[nargs]))
    nargs++;
  if (nargs == 0)
    return 0;
  IROperand overflow;
  if (ir_opt_get_call_param_operand(ir, i, GVN_PURE_CALL_MAX_ARGS, &overflow))
    return 0;

  /* Argument admissibility.  GVN_SRC_OK is deliberately NOT required here:
   * it rejects local and lvalue operands, and after inlining the arguments are
   * exactly that — the callee's parameters became locals of the caller, read
   * as lvalues out of their stack slots.  That is the dominant shape this pass
   * exists to cover (gcc torture ieee/compare-fp-3 all_tests), so instead of
   * rejecting it, anything not SSA-stable clears `args_ssa_stable` and must
   * then survive gvn_pure_call_args_unchanged before it may be reused — a
   * stretch with no store, no impure call and no jump target, which is what
   * makes re-reading the same slot give the same value.
   *
   * Volatile operands are refused outright: every read of one is a mandated
   * access that must not be elided, however stable the surrounding code is. */
  int args_ssa_stable = 1;
  for (int a = 0; a < nargs; a++) {
    if (irop_is_llocal(args[a]) || gvn_operand_is_volatile_var(ir, args[a]) ||
        gvn_operand_is_volatile_deref(ir, args[a]))
      return 0;
    if (args[a].is_lval && irop_get_tag(args[a]) == IROP_TAG_SYMREF) {
      IRPoolSymref *asr = irop_get_symref_ex(ir, args[a]);
      if (!asr || !asr->sym || (asr->sym->type.t & VT_VOLATILE))
        return 0;
    }
    if (!GVN_SRC_OK(args[a]) || gvn_src_class(ctx, args[a]) != 0)
      args_ssa_stable = 0;
  }

  /* Key the arguments exactly the way every other GVN path does.  Reading the
   * value with irop_get_imm64_ex and narrowing it would be WRONG: an F64
   * operand yields the raw double bits, whose low 32 bits are zero for 1.0,
   * -1.0 and 0.0 alike, so `ddiv(1.0,0.0)` and `ddiv(-1.0,0.0)` would collide
   * and -inf would become +inf (gcc torture ieee/hugeval). */
  uint8_t t[GVN_PURE_CALL_MAX_ARGS] = {0};
  int32_t v[GVN_PURE_CALL_MAX_ARGS] = {0};
  int32_t im[GVN_PURE_CALL_MAX_ARGS] = {0};
  Sym *sy[GVN_PURE_CALL_MAX_ARGS] = {0};
  for (int a = 0; a < nargs; a++)
    gvn_operand_key(ir, args[a], &t[a], &v[a], &im[a], &sy[a]);

  /* Callee identity and arity ride in the third key slot. */
  GVNEntry *existing = gvn_find(table, TCCIR_OP_FUNCCALLVAL,
                                t[0], v[0], im[0], sy[0],
                                t[1], v[1], im[1], sy[1],
                                (uint8_t)nargs, 0, 0, callee);
  if (existing && existing->def_idx > i)
    existing = NULL;
  if (existing && !args_ssa_stable &&
      !gvn_pure_call_args_unchanged(ctx, existing->def_idx, i, args, nargs))
    existing = NULL;

  if (existing && existing->result_vr >= 0 && existing->result_vr != dest_vr)
    return gvn_reuse_call_result(ctx, i, dest_vr, existing->result_vr);

  GVNEntry *e = gvn_alloc_entry();
  if (!e)
    return 0;
  e->op = TCCIR_OP_FUNCCALLVAL;
  e->s1_tag = t[0]; e->src1 = v[0]; e->imm1 = im[0]; e->sym1 = sy[0];
  e->s2_tag = t[1]; e->src2 = v[1]; e->imm2 = im[1]; e->sym2 = sy[1];
  e->s3_tag = (uint8_t)nargs; e->sym3 = callee;
  e->result_vr = dest_vr;
  e->def_idx = i;
  gvn_scope_push(table, e);
  return 0;
}

/* CSE duplicate NARROWING copies: `Ta(i32) <- X(i64) [ASSIGN]` taking the low
 * word of a pair.  This is the pair-half-extract idiom the 64-bit multiply
 * lowering emits — `T5 <- T1` and `T9 <- T1` are the same 32 bits, once per
 * consumer, and each costs a `mov`.
 *
 * Plain copy propagation cannot touch these: forwarding X itself into the
 * consumer would hand it a PAIR operand where a single word is wanted.  So the
 * dup is rewritten to copy the FIRST narrowing instead (`T9 <- T5`), which is
 * width-preserving and therefore admissible to ra_build_assign_hints — the
 * allocator then gives both the same register and the post-RA move coalescer
 * erases the `mov`.  Only the narrowing direction is handled; a WIDENING copy
 * must materialize a high word, which is not a shared value (see the width
 * gate in ra_build_assign_hints).
 *
 * The key carries the dest's width and signedness so copies that narrow the
 * same source to different types never merge. */
static int gvn_try_assign_narrow(IRSSAOptCtx *ctx, GVNEntry **table, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (tcc_ir_barrel_shift_at(ir, q))
    return 0;

  IROperand dest = tcc_ir_op_get_dest(ir, q);
  int32_t dest_vr = irop_get_vreg(dest);
  if (dest_vr < 0 || dest.is_lval || irop_is_llocal(dest) ||
      TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  /* Integer destinations only, and never a pair/complex one: this rule is
   * about taking the low WORD of an integer pair.  irop_is_64bit() also
   * reports true for FLOAT64 and for is_complex operands (whose second half
   * lives in a different register class), so test the btype explicitly. */
  if (dest.is_complex)
    return 0;
  int dbt = irop_get_btype(dest);
  if (dbt != IROP_BTYPE_INT32 && dbt != IROP_BTYPE_INT16 && dbt != IROP_BTYPE_INT8)
    return 0;

  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, dest_vr);
  if (vi && vi->def_count > 1)
    return 0;

  IROperand src = tcc_ir_op_get_src1(ir, q);
  if (src.is_lval || irop_is_llocal(src) || irop_is_sym(src) || src.is_complex)
    return 0;
  /* Source must be an integer PAIR — same-width copies already belong to
   * cprop, and a float pair is not a low/high integer-word split. */
  if (irop_get_btype(src) != IROP_BTYPE_INT64)
    return 0;
  int32_t src_vr = irop_get_vreg(src);
  if (src_vr < 0 || (TCCIR_DECODE_VREG_TYPE(src_vr) != TCCIR_VREG_TYPE_TEMP &&
                     TCCIR_DECODE_VREG_TYPE(src_vr) != TCCIR_VREG_TYPE_PARAM))
    return 0;
  IRLiveInterval *li = tcc_ir_vreg_live_interval(ir, src_vr);
  if (li && li->is_volatile)
    return 0;
  /* Dominator-scoped table entries require an SSA-stable source. */
  if (gvn_src_class(ctx, src) != 0)
    return 0;

  int32_t key = (int32_t)((uint32_t)irop_get_btype(dest) << 1) | (dest.is_unsigned ? 1 : 0);

  GVNEntry *existing = gvn_find(table, TCCIR_OP_ASSIGN, IROP_TAG_VREG, src_vr, key,
                                NULL, 0, 0, 0, NULL, 0, 0, 0, NULL);
  if (existing && existing->def_idx > i)
    existing = NULL;

  if (existing) {
    if (existing->result_vr == dest_vr || existing->result_vr < 0)
      return 0;
    IROperand new_src = dest;
    irop_set_word(new_src, existing->result_vr);
    new_src.tag = IROP_TAG_VREG;
    new_src.is_lval = 0;
    new_src.u.imm32 = 0;
    IRSSAVregInfo *svi = ssa_opt_vinfo(ctx, src_vr);
    if (svi)
      ssa_opt_remove_use_instr(svi, i);
    IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, existing->result_vr);
    if (rvi)
      ssa_opt_add_use_instr(rvi, i);
    tcc_ir_set_src1(ir, i, new_src);
    return 1;
  }

  GVNEntry *e = gvn_alloc_entry();
  if (!e)
    return 0;
  e->op = TCCIR_OP_ASSIGN;
  e->s1_tag = IROP_TAG_VREG;
  e->src1 = src_vr;
  e->imm1 = key;
  e->result_vr = dest_vr;
  e->def_idx = i;
  gvn_scope_push(table, e);
  return 0;
}

/* 64-bit dup: ASSIGN pair-copies drop the high word downstream (seed 686), so substitute uses directly and NOP the dup */
static int gvn_subst_64bit(IRSSAOptCtx *ctx, int i, int32_t dest_vr,
                           int32_t result_vr, int result_def_idx)
{
  TCCIRState *ir = ctx->ir;
  if (result_vr == dest_vr || result_vr < 0)
    return 0;
  IROperand dest = tcc_ir_op_get_dest(ir, &ir->compact_instructions[i]);
  IROperand rdest = tcc_ir_op_get_dest(ir, &ir->compact_instructions[result_def_idx]);
  if (irop_get_btype(rdest) != irop_get_btype(dest))
    return 0;
  IRSSAVregInfo *dvi = ssa_opt_vinfo(ctx, dest_vr);
  IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, result_vr);
  if (!dvi || !rvi || rvi->def_count > 1)
    return 0;
  /* naming the survivor directly in a phi reintroduces the lost-copy problem at out-of-SSA (seed 2698) */
  for (int u = 0; u < dvi->use_count; u++)
    if (dvi->uses[u].kind == SSA_USE_PHI)
      return 0;
  if (ssa_opt_replace_all_uses(ctx, dest_vr, result_vr) == 0 && dvi->use_count > 0)
    return 0;
  ssa_opt_nop_instr(ctx, i);
  return 1;
}

/* Equal widening copies of one int are one value (ssa:vrp's (i64)x of x >= 0); ILP32 only: LP64 INT32 temps may hold addresses. */
static int gvn_try_assign_widen(IRSSAOptCtx *ctx, GVNEntry **table, int i)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (PTR_SIZE != 4 || tcc_ir_barrel_shift_at(ir, q) || tcc_ir_zero_half64_at(ir, q))
    return 0;
  IROperand dest = tcc_ir_op_get_dest(ir, q), src = tcc_ir_op_get_src1(ir, q);
  int32_t dest_vr = irop_get_vreg(dest), src_vr = irop_get_vreg(src);
  if (dest_vr < 0 || dest.is_lval || irop_is_llocal(dest) || dest.is_complex ||
      TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP || irop_get_btype(dest) != IROP_BTYPE_INT64)
    return 0;
  if (src_vr < 0 || src.is_lval || irop_is_llocal(src) || irop_is_sym(src) || src.is_complex ||
      irop_get_btype(src) != IROP_BTYPE_INT32 || gvn_src_class(ctx, src) != 0)
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, dest_vr);
  if (!vi || ssa_opt_def_total(vi) != 1)
    return 0;
  int32_t key = 0x100 | (dest.is_unsigned ? 2 : 0) | (src.is_unsigned ? 1 : 0);
  GVNEntry *existing = gvn_find(table, TCCIR_OP_ASSIGN, IROP_TAG_VREG, src_vr, key, NULL, 0, 0, 0, NULL, 0, 0, 0, NULL);
  if (existing && existing->def_idx < i)
    return gvn_subst_64bit(ctx, i, dest_vr, existing->result_vr, existing->def_idx);
  GVNEntry *e = gvn_alloc_entry();
  if (!e)
    return 0;
  e->op = TCCIR_OP_ASSIGN;
  e->s1_tag = IROP_TAG_VREG;
  e->src1 = src_vr;
  e->imm1 = key;
  e->result_vr = dest_vr;
  e->def_idx = i;
  gvn_scope_push(table, e);
  return 0;
}

/* Rewrite a redundant CMP+SETIF pair: NOP the CMP, turn the SETIF into an
 * ASSIGN copy of the earlier equal comparison's result vreg. */
static int gvn_cmp_setif_rewrite(IRSSAOptCtx *ctx, int cmp_idx, int setif_idx,
                                 int32_t result_vr, int result_def_idx)
{
  TCCIRState *ir = ctx->ir;
  IROperand pdest = tcc_ir_op_get_dest(ir, &ir->compact_instructions[result_def_idx]);
  IROperand src_vreg = irop_make_vreg(result_vr, irop_get_btype(pdest));
  ssa_opt_nop_instr(ctx, cmp_idx);
  IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, result_vr);
  if (rvi) ssa_opt_add_use_instr(rvi, setif_idx);
  ir->compact_instructions[setif_idx].op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1(ir, setif_idx, src_vreg);
  tcc_ir_set_src2_none(ir, setif_idx);
  return 1;
}

/* CMP+SETIF CSE, folded into GVN (replaces the standalone
 * tcc_ir_opt_cmp_setif_cse).  Called when q@setif_idx is a SETIF; looks back to
 * the immediately-preceding non-NOP CMP and value-numbers the pair keyed on
 * (cmp_s1, cmp_s2, btypes, cond) -> SETIF result vreg.  When both CMP operands
 * are GVN-stable (gvn_src_class 0) the pair goes in the dominator-scoped table
 * for cross-block reuse; otherwise it uses the block-local cache, inheriting
 * gvn_local_invalidate's store/call/redef bailouts. */
static int gvn_try_cmp_setif(IRSSAOptCtx *ctx, GVNEntry **table, GVNEntry *lcache,
                             int *lcountp, int setif_idx, IRBasicBlock *bb)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *setif = &ir->compact_instructions[setif_idx];

  int cmp_idx = setif_idx - 1;
  while (cmp_idx >= bb->start_idx && ir->compact_instructions[cmp_idx].op == TCCIR_OP_NOP)
    cmp_idx--;
  if (cmp_idx < bb->start_idx || ir->compact_instructions[cmp_idx].op != TCCIR_OP_CMP)
    return 0;
  IRQuadCompact *cmp = &ir->compact_instructions[cmp_idx];

  int32_t dest_vr = tcc_ir_op_dest_vreg(ir, setif);
  if (dest_vr < 0 || tcc_ir_op_dest_is_lval(ir, setif) ||
      TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;

  IROperand cmp_s1 = tcc_ir_op_get_src1(ir, cmp);
  IROperand cmp_s2 = tcc_ir_op_get_src2(ir, cmp);
  int32_t cond = (int32_t)tcc_ir_op_src1_imm(ir, setif);
  int32_t btkey = (irop_get_btype(cmp_s1) & 0xffff) | ((irop_get_btype(cmp_s2) & 0xffff) << 16);

  int c1 = gvn_src_class(ctx, cmp_s1);
  int c2 = gvn_src_class(ctx, cmp_s2);
  if (c1 < 0 || c2 < 0)
    return 0;
  int local = c1 | c2;

  uint8_t s1_tag, s2_tag;
  int32_t s1_vr, s2_vr, s1_imm, s2_imm;
  Sym *s1_sym, *s2_sym;
  gvn_operand_key(ir, cmp_s1, &s1_tag, &s1_vr, &s1_imm, &s1_sym);
  gvn_operand_key(ir, cmp_s2, &s2_tag, &s2_vr, &s2_imm, &s2_sym);
  if ((s1_sym && (s1_sym->type.t & VT_VOLATILE)) ||
      (s2_sym && (s2_sym->type.t & VT_VOLATILE)) ||
      gvn_operand_is_volatile_var(ir, cmp_s1) || gvn_operand_is_volatile_var(ir, cmp_s2) ||
      gvn_operand_is_volatile_deref(ir, cmp_s1) || gvn_operand_is_volatile_deref(ir, cmp_s2))
    return 0;
  uint8_t s1_lv = cmp_s1.is_lval, s2_lv = cmp_s2.is_lval;

  if (!local) {
    GVNEntry *existing = gvn_find(table, TCCIR_OP_SETIF, s1_tag, s1_vr, s1_imm, s1_sym,
                                  s2_tag, s2_vr, s2_imm, s2_sym, 0, btkey, cond, NULL);
    /* a dominating def at a later linear position is a rotated-loop guard */
    if (existing && existing->def_idx > setif_idx)
      existing = NULL;
    if (existing)
      return gvn_cmp_setif_rewrite(ctx, cmp_idx, setif_idx, existing->result_vr,
                                   existing->def_idx);
    IRSSAVregInfo *dvi = ssa_opt_vinfo(ctx, dest_vr);
    if (dvi && dvi->def_count > 1)
      return 0;
    GVNEntry *e = gvn_alloc_entry();
    if (!e)
      return 0;
    e->op = TCCIR_OP_SETIF;
    e->s1_tag = s1_tag; e->src1 = s1_vr; e->imm1 = s1_imm; e->sym1 = s1_sym;
    e->s2_tag = s2_tag; e->src2 = s2_vr; e->imm2 = s2_imm; e->sym2 = s2_sym;
    e->s3_tag = 0; e->src3 = btkey; e->imm3 = cond; e->sym3 = NULL;
    e->result_vr = dest_vr;
    e->def_idx = setif_idx;
    gvn_scope_push(table, e);
    return 0;
  }

  int lcount = *lcountp;
  for (int c = 0; c < lcount; c++) {
    GVNEntry *e = &lcache[c];
    if (e->op != TCCIR_OP_SETIF)
      continue;
    if (e->s1_tag == s1_tag && e->s1_lval == s1_lv && e->src1 == s1_vr &&
        e->imm1 == s1_imm && e->sym1 == s1_sym &&
        e->s2_tag == s2_tag && e->s2_lval == s2_lv && e->src2 == s2_vr &&
        e->imm2 == s2_imm && e->sym2 == s2_sym &&
        e->src3 == btkey && e->imm3 == cond)
      return gvn_cmp_setif_rewrite(ctx, cmp_idx, setif_idx, e->result_vr, e->def_idx);
  }

  IRSSAVregInfo *dvi = ssa_opt_vinfo(ctx, dest_vr);
  if (dvi && dvi->def_count > 1)
    return 0;
  if (lcount >= GVN_LOCAL_MAX)
    return 0;
  GVNEntry *e = &lcache[lcount++];
  memset(e, 0, sizeof(*e));
  e->op = TCCIR_OP_SETIF;
  e->s1_tag = s1_tag; e->s1_lval = s1_lv; e->src1 = s1_vr; e->imm1 = s1_imm; e->sym1 = s1_sym;
  e->s2_tag = s2_tag; e->s2_lval = s2_lv; e->src2 = s2_vr; e->imm2 = s2_imm; e->sym2 = s2_sym;
  e->src3 = btkey;
  e->imm3 = cond;
  e->result_vr = dest_vr;
  e->def_idx = setif_idx;
  *lcountp = lcount;
  return 0;
}

/* Availability table threaded through the domwalk engine's `state`.  The undo
 * stack, entry pool and param-mutated bitmap stay file-static (reset per
 * ssa_opt_gvn call); only the hash table varies per hook invocation. */
typedef struct GVNState {
  GVNEntry **table;
} GVNState;

static int gvn_mark(void *state)
{
  (void)state;
  return undo_count;
}

static void gvn_reset(void *state, int watermark)
{
  (void)state;
  gvn_scope_pop_to(watermark);
  pool_count = watermark; /* the popped entries are unreachable: reuse them */
}

/* Value-number one block, adding availability entries visible to its dominator
 * subtree.  The scope pushed here is restored by gvn_reset after the subtree,
 * so sibling subtrees are independent (DFS order among them is irrelevant). */
static int gvn_visit(IRSSAOptCtx *ctx, int b, void *state)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  GVNEntry **table = ((GVNState *)state)->table;
  IRBasicBlock *bb = &cfg->blocks[b];
  int changes = 0;
  GVNEntry lcache[GVN_LOCAL_MAX];
  int lcount = 0;

  for (int i = bb->start_idx; i < bb->end_idx; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (lcount > 0)
      lcount = gvn_local_invalidate(ir, lcache, lcount, q);

    if (q->op == TCCIR_OP_LEA) {
      changes += gvn_try_lea(ctx, table, i);
      continue;
    }

    if (q->op == TCCIR_OP_SETIF) {
      changes += gvn_try_cmp_setif(ctx, table, lcache, &lcount, i, bb);
      continue;
    }

    if (q->op == TCCIR_OP_ASSIGN) {
      changes += gvn_try_assign_narrow(ctx, table, i);
      changes += gvn_try_assign_widen(ctx, table, i);
      continue;
    }

    if (q->op == TCCIR_OP_FUNCCALLVAL) {
      changes += gvn_try_pure_call(ctx, table, i);
      continue;
    }

    if (!gvn_is_pure_alu(q->op))
      continue;
    int is_zext = q->op == TCCIR_OP_ZEXT;
    if (!irop_config[q->op].has_src1 || (!irop_config[q->op].has_src2 && !is_zext))
      continue;

    /* A barrel-shift side-table annotation (ir->barrel_shifts[orig_index],
     * set by tcc_ir_barrel_shift_fusion just before regalloc) folds a
     * single-use shift into this ALU op's src2 *without* changing the IR
     * operands — e.g. `t = crc SAR 8; r = t & 0xff` becomes `r = crc & 0xff`
     * with barrel_shifts[r]=SAR8.  GVN keys only on (op, operands), so such an
     * op looks identical to a genuinely-unshifted `crc & 0xff` and would be
     * wrongly merged with it (both CRC bytes end up the high byte).  The
     * annotation is part of the op's identity but not visible to the GVN key,
     * so exclude any shift-annotated op from value numbering. */
    if (tcc_ir_barrel_shift_at(ir, q))
      continue;

    IROperand dest = tcc_ir_op_get_dest(ir, q);
    int32_t dest_vr = irop_get_vreg(dest);
    if (dest_vr < 0 || dest.is_lval || TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP)
      continue;

    int is64 = irop_is_64bit(dest);

    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, dest_vr);
    if (vi && vi->def_count > 1)
      continue;

    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    /* ZEXT's unused second key records both widths: extending a byte differs from extending a word. */
    IROperand src2 = is_zext ? irop_make_imm32(-1, (irop_get_btype(src1) << 8) | irop_get_btype(dest),
                                             IROP_BTYPE_INT32) : tcc_ir_op_get_src2(ir, q);
    if (is_zext && (src1.is_complex || dest.is_complex))
      continue;

    int c1 = gvn_src_class(ctx, src1);
    int c2 = gvn_src_class(ctx, src2);
    if (c1 < 0 || c2 < 0)
      continue;
    int local = c1 | c2;
    int32_t s1v = irop_get_vreg(src1);
    int32_t s2v = irop_get_vreg(src2);

    /* MLA has a 3rd operand (accumulator) at pool[operand_base+3]. */
    IROperand accum = IROP_NONE;
    int32_t s3v = -1;
    int is_mla = (q->op == TCCIR_OP_MLA);
    if (is_mla) {
      accum = tcc_ir_op_get_accum(ir, q);
      int c3 = gvn_src_class(ctx, accum);
      if (c3 < 0)
        continue;
      local |= c3;
      s3v = irop_get_vreg(accum);
    }

    uint8_t s1_tag, s2_tag, s3_tag = 0;
    int32_t s1_vr, s2_vr, s1_imm, s2_imm;
    int32_t s3_vr = 0, s3_imm = 0;
    Sym *s1_sym, *s2_sym, *s3_sym = NULL;
    gvn_operand_key(ir, src1, &s1_tag, &s1_vr, &s1_imm, &s1_sym);
    gvn_operand_key(ir, src2, &s2_tag, &s2_vr, &s2_imm, &s2_sym);
    if (is_mla)
      gvn_operand_key(ir, accum, &s3_tag, &s3_vr, &s3_imm, &s3_sym);

    if (local) {
      /* Volatile reads must all be emitted — never CSE them. */
      if ((s1_sym && (s1_sym->type.t & VT_VOLATILE)) || (s2_sym && (s2_sym->type.t & VT_VOLATILE)) ||
          (s3_sym && (s3_sym->type.t & VT_VOLATILE)) ||
          gvn_operand_is_volatile_var(ir, src1) || gvn_operand_is_volatile_var(ir, src2) ||
          gvn_operand_is_volatile_deref(ir, src1) || gvn_operand_is_volatile_deref(ir, src2) ||
          (is_mla && (gvn_operand_is_volatile_var(ir, accum) || gvn_operand_is_volatile_deref(ir, accum))))
        continue;
      uint8_t s1_lv = src1.is_lval, s2_lv = src2.is_lval;
      uint8_t s3_lv = is_mla ? accum.is_lval : 0;
      GVNEntry *le = NULL;
      for (int c = 0; c < lcount; c++) {
        GVNEntry *e = &lcache[c];
        if (e->op != q->op)
          continue;
        if (gvn_local_eq(e, s1_tag, s1_lv, s1_vr, s1_imm, s1_sym,
                         s2_tag, s2_lv, s2_vr, s2_imm, s2_sym,
                         s3_tag, s3_lv, s3_vr, s3_imm, s3_sym) ||
            ((gvn_is_commutative(q->op) || is_mla) &&
             gvn_local_eq(e, s2_tag, s2_lv, s2_vr, s2_imm, s2_sym,
                          s1_tag, s1_lv, s1_vr, s1_imm, s1_sym,
                          s3_tag, s3_lv, s3_vr, s3_imm, s3_sym))) {
          le = e;
          break;
        }
      }
      if (le && le->is64 != is64)
        le = NULL;
      if (le && is64) {
        changes += gvn_subst_64bit(ctx, i, dest_vr, le->result_vr, le->def_idx);
      } else if (le) {
        IROperand new_src = dest;
        irop_set_word(new_src, le->result_vr);
        new_src.tag = IROP_TAG_VREG;
        new_src.is_lval = 0;
        new_src.u.imm32 = 0;
        IRSSAVregInfo *s1vi = ssa_opt_vinfo(ctx, s1v);
        if (s1vi) ssa_opt_remove_use_instr(s1vi, i);
        IRSSAVregInfo *s2vi = ssa_opt_vinfo(ctx, s2v);
        if (s2vi) ssa_opt_remove_use_instr(s2vi, i);
        if (is_mla && s3v >= 0) {
          IRSSAVregInfo *s3vi = ssa_opt_vinfo(ctx, s3v);
          if (s3vi) ssa_opt_remove_use_instr(s3vi, i);
        }
        IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, le->result_vr);
        if (rvi) ssa_opt_add_use_instr(rvi, i);
        q->op = TCCIR_OP_ASSIGN;
        tcc_ir_set_src1(ir, i, new_src);
        tcc_ir_set_src2_none(ir, i);
        changes++;
      } else if (lcount < GVN_LOCAL_MAX) {
        GVNEntry *e = &lcache[lcount++];
        memset(e, 0, sizeof(*e));
        e->op = q->op;
        e->s1_tag = s1_tag;
        e->s1_lval = s1_lv;
        e->src1 = s1_vr;
        e->imm1 = s1_imm;
        e->sym1 = s1_sym;
        e->s2_tag = s2_tag;
        e->s2_lval = s2_lv;
        e->src2 = s2_vr;
        e->imm2 = s2_imm;
        e->sym2 = s2_sym;
        e->s3_tag = s3_tag;
        e->s3_lval = s3_lv;
        e->src3 = s3_vr;
        e->imm3 = s3_imm;
        e->sym3 = s3_sym;
        e->is64 = (uint8_t)is64;
        e->result_vr = dest_vr;
        e->def_idx = i;
      }
      continue;
    }

    GVNEntry *existing = gvn_find(table, q->op, s1_tag, s1_vr, s1_imm, s1_sym,
                                   s2_tag, s2_vr, s2_imm, s2_sym, s3_tag, s3_vr, s3_imm, s3_sym);
    if (!existing && gvn_is_commutative(q->op))
      existing = gvn_find(table, q->op, s2_tag, s2_vr, s2_imm, s2_sym,
                           s1_tag, s1_vr, s1_imm, s1_sym, s3_tag, s3_vr, s3_imm, s3_sym);
    /* MLA: src1 * src2 is commutative — also try swapped src1<->src2. */
    if (!existing && is_mla)
      existing = gvn_find(table, q->op, s2_tag, s2_vr, s2_imm, s2_sym,
                           s1_tag, s1_vr, s1_imm, s1_sym, s3_tag, s3_vr, s3_imm, s3_sym);

    /* dominating def at a later linear position (rotated-loop guard) would wrap the live range around the loop */
    if (existing && (existing->def_idx > i || existing->is64 != is64))
      existing = NULL;

    /* single-use imm shift (barrel/indexed fusion) or MUL-feeding-ADD (MLA fusion) of a phi folds into its consumer; CSE to multi-use un-fuses it */
    int fusable = 0;
    if (s2_tag == IROP_TAG_IMM32 &&
        (q->op == TCCIR_OP_SHL || q->op == TCCIR_OP_SHR || q->op == TCCIR_OP_SAR ||
         q->op == TCCIR_OP_ROR))
      fusable = 1;
    else if (q->op == TCCIR_OP_MUL)
      fusable = 2;
    if (existing && fusable && s1v >= 0) {
      IRSSAVregInfo *v1 = ssa_opt_vinfo(ctx, s1v);
      IRSSAVregInfo *vs2 = (fusable == 2 && s2v >= 0) ? ssa_opt_vinfo(ctx, s2v) : NULL;
      if ((v1 && v1->def_phi_block >= 0) || (vs2 && vs2->def_phi_block >= 0)) {
        IRSSAVregInfo *dvi = ssa_opt_vinfo(ctx, dest_vr);
        IRSSAVregInfo *evi = ssa_opt_vinfo(ctx, existing->result_vr);
        int d1 = dvi && dvi->use_count == 1 && dvi->uses[0].kind == SSA_USE_INSTR;
        int e1 = evi && evi->use_count == 1 && evi->uses[0].kind == SSA_USE_INSTR;
        if (fusable == 2) {
          d1 = d1 && ir->compact_instructions[dvi->uses[0].idx].op == TCCIR_OP_ADD;
          e1 = e1 && ir->compact_instructions[evi->uses[0].idx].op == TCCIR_OP_ADD;
        }
        if ((d1 || e1) &&
            !(d1 && gvn_consumer_would_cse(ctx, table, dvi->uses[0].idx,
                                           dest_vr, existing->result_vr)))
          existing = NULL;
      }
    }

    if (existing && is64) {
      changes += gvn_subst_64bit(ctx, i, dest_vr, existing->result_vr,
                                 existing->def_idx);
      continue;
    }

    if (existing) {
      /* Convert to ASSIGN copy instead of replace_all_uses.
       * cprop will propagate the copy in the next iteration. */
      IROperand new_src;
      new_src = dest;
      irop_set_word(new_src, existing->result_vr);
      new_src.tag = IROP_TAG_VREG;
      new_src.is_lval = 0;
      new_src.u.imm32 = 0;

      /* Update use-def: remove uses of old operands */
      IRSSAVregInfo *s1vi = ssa_opt_vinfo(ctx, s1v);
      if (s1vi) ssa_opt_remove_use_instr(s1vi, i);
      IRSSAVregInfo *s2vi = ssa_opt_vinfo(ctx, s2v);
      if (s2vi) ssa_opt_remove_use_instr(s2vi, i);
      if (is_mla && s3v >= 0) {
        IRSSAVregInfo *s3vi = ssa_opt_vinfo(ctx, s3v);
        if (s3vi) ssa_opt_remove_use_instr(s3vi, i);
      }

      /* Add use of the result vreg */
      IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, existing->result_vr);
      if (rvi) ssa_opt_add_use_instr(rvi, i);

      q->op = TCCIR_OP_ASSIGN;
      tcc_ir_set_src1(ir, i, new_src);
      tcc_ir_set_src2_none(ir, i);
      changes++;
      continue;
    }

    GVNEntry *e = gvn_alloc_entry();
    if (!e) continue;
    e->op = q->op;
    e->s1_tag = s1_tag;
    e->src1 = s1_vr;
    e->imm1 = s1_imm;
    e->sym1 = s1_sym;
    e->s2_tag = s2_tag;
    e->src2 = s2_vr;
    e->imm2 = s2_imm;
    e->sym2 = s2_sym;
    e->s3_tag = s3_tag;
    e->src3 = s3_vr;
    e->imm3 = s3_imm;
    e->sym3 = s3_sym;
    e->is64 = (uint8_t)is64;
    e->result_vr = dest_vr;
    e->def_idx = i;
    gvn_scope_push(table, e);
  }

  return changes;
}

/* Mark a PARAM as mutated.  A PARAM is mutated if any instruction other than
 * its single function-entry definition writes to it.  Conservatively any
 * STORE/ASSIGN with a PARAM-typed dest counts.
 *
 * Nested functions can mutate the enclosing function's PARAMs through the
 * static chain — those writes never appear in this function's IR.  When
 * SET_CHAIN / INIT_CHAIN_SLOT is present, treat all PARAMs as mutated. */
static void gvn_param_scan(TCCIRState *ir)
{
  int np = ir->next_parameter;
  if (np <= 0) {
    param_mutated_cap = 0;
    return;
  }
  param_mutated_cap = np;
  int bytes = (np + 7) / 8;
  param_mutated = tcc_mallocz(bytes);

  int has_chain = 0;
  for (int i = 0; i < ir->next_instruction_index; i++) {
    int op = ir->compact_instructions[i].op;
    if (op == TCCIR_OP_SET_CHAIN || op == TCCIR_OP_INIT_CHAIN_SLOT) {
      has_chain = 1;
      break;
    }
  }
  if (has_chain) {
    for (int i = 0; i < bytes; i++)
      param_mutated[i] = 0xFF;
    return;
  }

  for (int i = 0; i < ir->next_instruction_index; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    /* An address-taken PARAM (`&a`) can be written through the pointer by a
     * store or a callee; no instruction names it as a dest.  Same rule as
     * VRP's param_stable. */
    if (q->op == TCCIR_OP_LEA) {
      int32_t avr = irop_get_vreg(tcc_ir_op_get_src1(ir, q));
      if (avr >= 0 && TCCIR_DECODE_VREG_TYPE(avr) == TCCIR_VREG_TYPE_PARAM) {
        int apos = TCCIR_DECODE_VREG_POSITION(avr);
        if (apos >= 0 && apos < np)
          param_mutated[apos / 8] |= (uint8_t)(1u << (apos % 8));
      }
    }
    if (!irop_config[q->op].has_dest)
      continue;
    /* A deref store (*P = v) or indexed store (P[k] = v) writes the pointee,
     * not P's own cell.  A direct cell write (non-lval vreg or STACKOFF slot)
     * and STORE_POSTINC still update P. */
    if (q->op == TCCIR_OP_STORE_INDEXED)
      continue;
    IROperand dest = tcc_ir_op_get_dest(ir, q);
    if (q->op == TCCIR_OP_STORE && irop_get_tag(dest) == IROP_TAG_VREG && dest.is_lval)
      continue;
    int32_t vr = irop_get_vreg(dest);
    if (vr < 0)
      continue;
    if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_PARAM)
      continue;
    int pos = TCCIR_DECODE_VREG_POSITION(vr);
    if (pos < np)
      param_mutated[pos / 8] |= (uint8_t)(1u << (pos % 8));
  }
}

int ssa_opt_gvn(IRSSAOptCtx *ctx)
{
  IRCFG *cfg = ctx->cfg;
  if (!cfg || cfg->num_blocks == 0)
    return 0;

  int n = ctx->ir->next_instruction_index;

  GVNEntry *table[GVN_HASH_SIZE];
  memset(table, 0, sizeof(table));

  undo_stack = NULL;
  undo_count = 0;
  undo_cap = 0;
  pool_count = 0;
  pool_allocs = 0;
  pool_cap = n;

  param_mutated = NULL;
  param_mutated_cap = 0;
  gvn_param_scan(ctx->ir);

  GVNState st = { .table = table };
  OptSSADomWalk walk = {
    .state = &st,
    .mark = gvn_mark,
    .reset = gvn_reset,
    .enter = NULL,
    .visit = gvn_visit,
  };
  int changes = opt_ssa_domwalk(ctx, &walk);

  tcc_free(undo_stack);
  undo_stack = NULL;
  gvn_pool_free();
  tcc_free(param_mutated);
  param_mutated = NULL;
  param_mutated_cap = 0;

  return changes;
}

/* Reuse read-only call results only while arguments and observed memory stay unchanged. */

#define PCSE_MAX_ARGS 8
#define PCSE_MAX_SCAN 64

static int pcse_instr_clean(TCCIRState *ir, int k, int forward)
{
  IRQuadCompact *q = &ir->compact_instructions[k];
  /* A write to an address-taken variable's own slot is a memory write. */
  if (q->op != TCCIR_OP_NOP && irop_config[q->op].has_dest &&
      tcc_ir_vreg_flag_addrtaken_get(ir, tcc_ir_op_dest_vreg(ir, q)))
    return 0;
  uint32_t hz = ir_q_hazards(ir, q, IR_HZ_ALL & ~(IR_HZ_MEM_READ | IR_HZ_SRC_LVAL | IR_HZ_FLAGS_SET |
                                                  IR_HZ_FLAGS_READ | IR_HZ_CALL_PARAM | IR_HZ_HINT |
                                                  (forward ? IR_HZ_JOIN : 0)));
  if (hz == IR_HZ_CALL)
  {
    Sym *callee = tcc_ir_op_src1_sym(ir, q);
    return callee && tcc_ir_get_func_purity(ir, callee) >= TCC_FUNC_PURITY_PURE;
  }
  if (hz == IR_HZ_MEM_WRITE && q->op == TCCIR_OP_STORE)
  {
    IROperand d = tcc_ir_op_get_dest(ir, q);
    return !d.is_lval && !irop_is_llocal(d) && irop_get_tag(d) == IROP_TAG_VREG && irop_get_vreg(d) >= 0;
  }
  return hz == 0;
}

static IROperand pcse_canon(IRSSAOptCtx *ctx, IROperand op, int *pos)
{
  TCCIRState *ir = ctx->ir;
  for (int depth = 0; depth < 8; depth++)
  {
    int32_t vr = irop_get_vreg(op);
    if (op.is_lval || irop_is_llocal(op) || irop_get_tag(op) != IROP_TAG_VREG || vr < 0 ||
        TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      break;
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
    if (!vi || ssa_opt_def_total(vi) != 1 || vi->def_instr < 0 || vi->def_instr >= *pos)
      break;
    IRQuadCompact *d = &ir->compact_instructions[vi->def_instr];
    if (d->op != TCCIR_OP_ASSIGN && d->op != TCCIR_OP_STORE && d->op != TCCIR_OP_LOAD)
      break;
    IROperand dst = tcc_ir_op_get_dest(ir, d);
    IROperand src = tcc_ir_op_get_src1(ir, d);
    if (dst.is_lval || irop_is_llocal(dst) || irop_is_llocal(src) || (d->op == TCCIR_OP_LOAD && !src.is_lval) ||
        (!src.is_lval && (irop_get_tag(src) != IROP_TAG_VREG || irop_get_vreg(src) < 0)) ||
        irop_get_btype(dst) != irop_get_btype(src) || (src.is_lval && dst.is_unsigned != src.is_unsigned))
      break;
    op = src;
    *pos = vi->def_instr;
    if (op.is_lval)
      break;
  }
  return op;
}

static int pcse_single_temp(IRSSAOptCtx *ctx, int32_t vr)
{
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  return vi && ssa_opt_def_total(vi) == 1;
}

static int pcse_vreg_unchanged(IRSSAOptCtx *ctx, int32_t vr, int a, int b)
{
  TCCIRState *ir = ctx->ir;
  int lo = a < b ? a : b;
  int hi = a < b ? b : a;
  /* Positions are not execution order: a variable written anywhere may change
   * on a back edge between two blocks. */
  if (!pcse_single_temp(ctx, vr) && ctx->cfg->instr_to_block[lo] != ctx->cfg->instr_to_block[hi])
    for (int k = 0; k < ir->next_instruction_index; k++)
    {
      IRQuadCompact *q = &ir->compact_instructions[k];
      if (q->op != TCCIR_OP_NOP && irop_config[q->op].has_dest && !tcc_ir_op_dest_is_lval(ir, q) &&
          tcc_ir_op_dest_vreg(ir, q) == vr)
        return 0;
    }
  for (int block = ctx->cfg->instr_to_block[lo] + 1;
       block <= ctx->cfg->instr_to_block[hi]; block++)
    for (IRPhiNode *phi = ctx->ssa->block_phis[block]; phi; phi = phi->next)
      if (phi->dest_vreg == vr)
        return 0;
  for (int k = lo + 1; k < hi; k++)
  {
    IRQuadCompact *q = &ir->compact_instructions[k];
    if (q->op != TCCIR_OP_NOP && irop_config[q->op].has_dest && tcc_ir_op_dest_vreg(ir, q) == vr)
      return 0;
  }
  return 1;
}

static int pcse_same_value(IRSSAOptCtx *ctx, IROperand a, int apos, IROperand b, int bpos, int depth, int *lo)
{
  TCCIRState *ir = ctx->ir;
  if (depth > 2 || irop_is_llocal(a) || irop_is_llocal(b) || a.is_lval != b.is_lval)
    return 0;
  if (tcc_ir_operand_names_volatile_var(ir, a) || tcc_ir_operand_names_volatile_var(ir, b))
    return 0;
  int tag = irop_get_tag(a);
  if (tag != irop_get_tag(b))
    return 0;
  if (a.is_lval)
  {
    if (tcc_ir_access_is_volatile(ir, a) || tcc_ir_access_is_volatile(ir, b) ||
        irop_get_btype(a) != irop_get_btype(b) || a.is_unsigned != b.is_unsigned)
      return 0;
    if (tag == IROP_TAG_VREG)
    {
      int32_t vr = irop_get_vreg(a);
      if (vr < 0 || vr != irop_get_vreg(b) || !pcse_vreg_unchanged(ctx, vr, apos, bpos))
        return 0;
    }
    else if (!ir_opt_nonvreg_expr_equal(ir, a, b))
      return 0;
    if (apos < *lo)
      *lo = apos;
    if (bpos < *lo)
      *lo = bpos;
    return 1;
  }
  if (tag == IROP_TAG_VREG)
  {
    int32_t va = irop_get_vreg(a), vb = irop_get_vreg(b);
    if (va < 0 || vb < 0)
      return 0;
    if (va == vb)
    {
      /* A variable's value holds only as far as the memory writes allow. */
      if (!pcse_single_temp(ctx, va))
      {
        *lo = apos < *lo ? apos : *lo;
        *lo = bpos < *lo ? bpos : *lo;
      }
      return pcse_vreg_unchanged(ctx, va, apos, bpos);
    }
    if (!pcse_single_temp(ctx, va) || !pcse_single_temp(ctx, vb))
      return 0;
    int da = ssa_opt_vinfo(ctx, va)->def_instr, db = ssa_opt_vinfo(ctx, vb)->def_instr;
    if (da < 0 || db < 0)
      return 0;
    IRQuadCompact *qa = &ir->compact_instructions[da];
    IRQuadCompact *qb = &ir->compact_instructions[db];
    if (!tcc_ir_opt_pass_disabled("ssa:pure_call_cse:forward") &&
        qa->op == qb->op && (qa->op == TCCIR_OP_ADD || qa->op == TCCIR_OP_SUB) &&
        irop_get_btype(tcc_ir_op_get_dest(ir, qa)) == irop_get_btype(tcc_ir_op_get_dest(ir, qb)) &&
        !tcc_ir_instr_access_is_volatile(ir, qa) && !tcc_ir_instr_access_is_volatile(ir, qb) &&
        tcc_ir_barrel_shift_at(ir, qa) == tcc_ir_barrel_shift_at(ir, qb))
    {
      IROperand x1 = tcc_ir_op_get_src1(ir, qa), x2 = tcc_ir_op_get_src1(ir, qb);
      IROperand y1 = tcc_ir_op_get_src2(ir, qa), y2 = tcc_ir_op_get_src2(ir, qb);
      int xa = da, xb = db, ya = da, yb = db;
      x1 = pcse_canon(ctx, x1, &xa);
      x2 = pcse_canon(ctx, x2, &xb);
      y1 = pcse_canon(ctx, y1, &ya);
      y2 = pcse_canon(ctx, y2, &yb);
      return pcse_same_value(ctx, x1, xa, x2, xb, depth + 1, lo) &&
             pcse_same_value(ctx, y1, ya, y2, yb, depth + 1, lo);
    }
    if (qa->op != TCCIR_OP_LOAD || qb->op != TCCIR_OP_LOAD || tcc_ir_instr_access_is_volatile(ir, qa) ||
        tcc_ir_instr_access_is_volatile(ir, qb))
      return 0;
    IROperand ra = tcc_ir_op_get_dest(ir, qa), rb = tcc_ir_op_get_dest(ir, qb);
    if (irop_get_btype(ra) != irop_get_btype(rb) || ra.is_unsigned != rb.is_unsigned)
      return 0;
    return pcse_same_value(ctx, tcc_ir_op_get_src1(ir, qa), da, tcc_ir_op_get_src1(ir, qb), db, depth + 1, lo);
  }
  if (irop_is_immediate(a))
    return irop_is_immediate(b) && irop_get_btype(a) == irop_get_btype(b) &&
           irop_get_imm64_ex(ir, a) == irop_get_imm64_ex(ir, b);
  return ir_opt_nonvreg_expr_equal(ir, a, b);
}

/* See docs/inline_readonly_wrappers.md for the bounded forward-region proof. */
static int pcse_forward_region(IRSSAOptCtx *ctx, int from, int to)
{
  IRCFG *cfg = ctx->cfg;
  TCCIRState *ir = ctx->ir;
  int first = cfg->instr_to_block[from], last = cfg->instr_to_block[to];
  if (first < 0 || last <= first || last - first > 32 ||
      !tcc_ir_cfg_dominates(cfg, first, last))
    return 0;
  for (int b = first; b <= last; b++)
  {
    IRBasicBlock *bb = &cfg->blocks[b];
    if (b > first)
      for (int p = 0; p < bb->num_preds; p++)
        if (bb->preds[p] < first || bb->preds[p] >= b)
          return 0;
    if (b < last)
      for (int a = 0; a < bb->num_succs; a++)
        if (bb->succs[a] <= b || bb->succs[a] > last)
          return 0;
  }
  for (int n = from + 1; n < to; n++)
  {
    int op = ir->compact_instructions[n].op;
    if (op == TCCIR_OP_JUMP || op == TCCIR_OP_JUMPIF)
    {
      int target = (int)tcc_ir_op_dest_u_imm32(ir, &ir->compact_instructions[n]);
      if (target <= n || target > to)
        return 0;
      continue;
    }
    if (!pcse_instr_clean(ir, n, 1))
      return 0;
  }
  return 1;
}

static int pcse_stable_arg(IRSSAOptCtx *ctx, IROperand op)
{
  if (op.is_lval || irop_is_llocal(op) || tcc_ir_operand_names_volatile_var(ctx->ir, op))
    return 0;
  if (irop_get_tag(op) == IROP_TAG_VREG)
    return pcse_single_temp(ctx, irop_get_vreg(op));
  return irop_is_immediate(op) || (irop_is_sym(op) && irop_is_local(op));
}

static int pcse_match(IRSSAOptCtx *ctx, int k, int i, int argc, const IROperand *a2, const int *p2)
{
  TCCIRState *ir = ctx->ir;
  IRQuadCompact *q1 = &ir->compact_instructions[k];
  IRQuadCompact *q2 = &ir->compact_instructions[i];
  if (TCCIR_DECODE_CALL_ARGC((uint32_t)tcc_ir_op_src2_imm(ir, q1)) != argc)
    return 0;

  int32_t d1 = -1, d2 = -1;
  if (q2->op == TCCIR_OP_FUNCCALLVAL)
  {
    if (q1->op != TCCIR_OP_FUNCCALLVAL || tcc_ir_op_dest_is_lval(ir, q1))
      return 0;
    d1 = tcc_ir_op_dest_vreg(ir, q1);
    d2 = tcc_ir_op_dest_vreg(ir, q2);
    if (!pcse_single_temp(ctx, d1) || d1 == d2 ||
        irop_get_btype(tcc_ir_op_get_dest(ir, q1)) != irop_get_btype(tcc_ir_op_get_dest(ir, q2)))
      return 0;
  }

  int lo = k;
  for (int a = 0; a < argc; a++)
  {
    IROperand op;
    int pos = ir_opt_get_call_param_index(ir, k, a);
    if (pos < 0 || !ir_opt_get_call_param_operand(ir, k, a, &op))
      return 0;
    op = pcse_canon(ctx, op, &pos);
    if (!pcse_same_value(ctx, op, pos, a2[a], p2[a], 0, &lo))
      return 0;
    if (pos < lo)
      lo = pos;
    if (p2[a] < lo)
      lo = p2[a];
  }
  int across = ctx->cfg->instr_to_block[k] != ctx->cfg->instr_to_block[i];
  if (across)
  {
    if (tcc_ir_opt_pass_disabled("ssa:pure_call_cse:forward") || !pcse_forward_region(ctx, k, i) ||
        (lo < k && !pcse_forward_region(ctx, lo, i)))
      return 0;
    for (int a = 0; a < argc; a++)
      if (!pcse_stable_arg(ctx, a2[a]))
        return 0;
  }
  for (int j = k; !across && j > lo;)
  {
    j = ir_bb_prev(ir, j, lo);
    if (j < 0)
      return 0;
    if (j > lo && !pcse_instr_clean(ir, j, 0))
      return 0;
  }

  return gvn_reuse_call_result(ctx, i, d2, d1);
}

static int pcse_prev(TCCIRState *ir, int i)
{
  for (int k = i - 1; k >= 0; k--)
    if (ir->compact_instructions[k].op != TCCIR_OP_NOP)
      return k;
  return -1;
}

static int pcse_try(IRSSAOptCtx *ctx, int i)
{
  TCCIRState *ir = ctx->ir;
  if (i >= ctx->cfg->num_instrs)
    return 0;
  IRQuadCompact *q = &ir->compact_instructions[i];
  Sym *callee = tcc_ir_op_src1_sym(ir, q);
  if (!callee || tcc_ir_get_func_purity(ir, callee) < TCC_FUNC_PURITY_PURE)
    return 0;
  if (q->op == TCCIR_OP_FUNCCALLVAL &&
      (tcc_ir_op_dest_is_lval(ir, q) || !pcse_single_temp(ctx, tcc_ir_op_dest_vreg(ir, q))))
    return 0;

  int argc = TCCIR_DECODE_CALL_ARGC((uint32_t)tcc_ir_op_src2_imm(ir, q));
  if (argc > PCSE_MAX_ARGS)
    return 0;
  IROperand a2[PCSE_MAX_ARGS];
  int p2[PCSE_MAX_ARGS];
  for (int a = 0; a < argc; a++)
  {
    p2[a] = ir_opt_get_call_param_index(ir, i, a);
    if (p2[a] < 0 || !ir_opt_get_call_param_operand(ir, i, a, &a2[a]))
      return 0;
    a2[a] = pcse_canon(ctx, a2[a], &p2[a]);
  }

  int steps = 0;
  int forward = !tcc_ir_opt_pass_disabled("ssa:pure_call_cse:forward");
  for (int k = forward ? pcse_prev(ir, i) : ir_bb_prev(ir, i, 0);
       k >= 0 && steps < (forward ? 2 * PCSE_MAX_SCAN : PCSE_MAX_SCAN);
       k = forward ? pcse_prev(ir, k) : ir_bb_prev(ir, k, 0), steps++)
  {
    IRQuadCompact *qk = &ir->compact_instructions[k];
    if ((qk->op == TCCIR_OP_FUNCCALLVAL || qk->op == TCCIR_OP_FUNCCALLVOID) &&
        tcc_ir_op_src1_sym(ir, qk) == callee && pcse_match(ctx, k, i, argc, a2, p2))
      return 1;
    if (!pcse_instr_clean(ir, k, forward) &&
        !(forward && (qk->op == TCCIR_OP_JUMP || qk->op == TCCIR_OP_JUMPIF)))
      return 0;
  }
  return 0;
}

int ssa_opt_pure_call_cse(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  int changes = 0;
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    int op = ir->compact_instructions[i].op;
    if (op == TCCIR_OP_FUNCCALLVAL || op == TCCIR_OP_FUNCCALLVOID)
      changes += pcse_try(ctx, i);
  }
  return changes;
}

/* The dominator-tree scoped walk of opt_ssa_domwalk.h (one copy, not one per
 * including pass; here because the unit-test build links this file). */
int opt_ssa_domwalk(IRSSAOptCtx *ctx, const OptSSADomWalk *w)
{
  IRCFG *cfg = ctx->cfg;
  if (!cfg || cfg->num_blocks == 0)
    return 0;

  int changes = 0;
  int sp = 0, cap = 16;
  OptSSADomWalkItem *stack = tcc_malloc(sizeof *stack * cap);
  stack[sp].kind = 0;
  stack[sp].value = 0;
  sp++;

  while (sp > 0) {
    sp--;
    if (stack[sp].kind == 1) {
      if (w->reset)
        w->reset(w->state, stack[sp].value);
      continue;
    }

    int b = stack[sp].value;
    IRBasicBlock *bb = &cfg->blocks[b];
    int wm = w->mark ? w->mark(w->state) : 0;

    if (w->enter)
      changes += w->enter(ctx, b, w->state);
    if (w->visit)
      changes += w->visit(ctx, b, w->state);

    if (sp + 1 + bb->num_dom_children > cap) {
      while (sp + 1 + bb->num_dom_children > cap)
        cap *= 2;
      stack = tcc_realloc(stack, sizeof *stack * cap);
    }
    stack[sp].kind = 1;
    stack[sp].value = wm;
    sp++;
    for (int ci = 0; ci < bb->num_dom_children; ci++) {
      stack[sp].kind = 0;
      stack[sp].value = bb->dom_children[w->children_in_order ? bb->num_dom_children - 1 - ci : ci];
      sp++;
    }
  }

  tcc_free(stack);
  return changes;
}
