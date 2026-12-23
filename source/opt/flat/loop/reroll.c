/*
 *  TCC IR - Loop re-rolling: collapse N identical consecutive blocks into a counted loop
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

#include "tcc.h"
#include "tccir.h"
#include "tccir_operand.h"
#include "ir.h"
#include "opt.h"
#include "opt_reroll.h"
#include "log.h"

#define REROLL_MIN_PERIOD  3
#define REROLL_MAX_PERIOD  32
#define REROLL_MIN_REPEATS 4

#ifndef LOG_REROLL
#ifdef TCC_LOG_REROLL
#define LOG_REROLL(...) fprintf(stderr, "[REROLL] " __VA_ARGS__), fprintf(stderr, "\n")
#else
#define LOG_REROLL(...) ((void)0)
#endif
#endif

/* Inserts at pos and shifts later jump targets accordingly. */
int insert_instr_at(TCCIRState *ir, int pos, TccIrOp op, IROperand dest, IROperand src1, IROperand src2);

/* Re-lays the operand pool for the new opcode; needed for ops without a dest, since insert_instr_at assumes a 3-slot layout. */
void write_instr_at_nop(TCCIRState *ir, int pos, TccIrOp op, IROperand dest, IROperand src1, IROperand src2);

/* Per-iteration rename: vreg-in-iter-0 -> vreg-in-iter-k. */
typedef struct VregRenameMap {
  int *src;
  int *dst;
  int  count;
  int  cap;
} VregRenameMap;

static void vrmap_init(VregRenameMap *m)
{
  m->cap = 32;
  m->src = (int *)tcc_malloc(m->cap * sizeof(int));
  m->dst = (int *)tcc_malloc(m->cap * sizeof(int));
  m->count = 0;
}

static void vrmap_free(VregRenameMap *m)
{
  tcc_free(m->src);
  tcc_free(m->dst);
  m->src = m->dst = NULL;
  m->cap = m->count = 0;
}

static void vrmap_reset(VregRenameMap *m) { m->count = 0; }

/* Map is injective: each dst comes from exactly one src; 0 on conflict. */
static int vrmap_bind(VregRenameMap *m, int src, int dst)
{
  for (int i = 0; i < m->count; i++) {
    if (m->src[i] == src) return m->dst[i] == dst;
    if (m->dst[i] == dst) return 0;
  }
  if (m->count == m->cap) {
    m->cap *= 2;
    m->src = (int *)tcc_realloc(m->src, m->cap * sizeof(int));
    m->dst = (int *)tcc_realloc(m->dst, m->cap * sizeof(int));
  }
  m->src[m->count] = src;
  m->dst[m->count] = dst;
  m->count++;
  return 1;
}

/* Vregs DEFINED (as dest) within the canonical body; everything else is an external input whose value is observable. */
typedef struct VregSet {
  int *v;
  int  count;
  int  cap;
} VregSet;

static void vrset_init(VregSet *s) { s->cap = 16; s->count = 0; s->v = (int *)tcc_malloc(s->cap * sizeof(int)); }
static void vrset_free(VregSet *s) { tcc_free(s->v); s->v = NULL; s->cap = s->count = 0; }
static void vrset_reset(VregSet *s) { s->count = 0; }

static int vrset_contains(const VregSet *s, int v)
{
  for (int i = 0; i < s->count; i++) if (s->v[i] == v) return 1;
  return 0;
}

static void vrset_add(VregSet *s, int v)
{
  if (vrset_contains(s, v)) return;
  if (s->count == s->cap) {
    s->cap *= 2;
    s->v = (int *)tcc_realloc(s->v, s->cap * sizeof(int));
  }
  s->v[s->count++] = v;
}

static int op_is_unsafe_for_reroll(TccIrOp op)
{
  /* Calls, memory and flags are compared operand by operand by the caller. */
  if (op == TCCIR_OP_NOP || op == TCCIR_OP_RETURN_ADDRESS)
    return 1;
  return ir_op_has(op, IR_HZ_FROM_OP & ~(IR_HZ_CALL | IR_HZ_CALL_PARAM | IR_HZ_MEM_READ | IR_HZ_MEM_WRITE |
                                          IR_HZ_UPDATES_SRC | IR_HZ_FLAGS_SET | IR_HZ_FLAGS_READ | IR_HZ_HINT));
}

/* src2 is (call_id << 16) | argc-or-param-idx; call_id is fresh per iteration, so only the low 16 bits may be compared. */
static int call_meta_src2_equiv(TccIrOp op, IROperand a, IROperand b)
{
  if (op != TCCIR_OP_FUNCPARAMVAL && op != TCCIR_OP_FUNCPARAMVOID &&
      op != TCCIR_OP_FUNCCALLVAL && op != TCCIR_OP_FUNCCALLVOID)
    return -1; /* not a call-meta op; defer to default comparison */
  if (irop_get_tag(a) != IROP_TAG_IMM32 || irop_get_tag(b) != IROP_TAG_IMM32)
    return -1;
  return (a.u.imm32 & 0xFFFF) == (b.u.imm32 & 0xFFFF);
}

static int operand_equiv(TCCIRState *ir, IROperand a, IROperand b,
                         VregRenameMap *map, const VregSet *internal_defs)
{
  if (irop_is_none(a) != irop_is_none(b)) return 0;
  if (irop_is_none(a)) return 1;

  int tag_a = irop_get_tag(a);
  int tag_b = irop_get_tag(b);
  /* VREG and STACKOFF are interchangeable encodings of one vreg: compare the underlying vreg and ignore encoding flags, since the opcode carries the deref. */
  int va_is_vlike = (tag_a == IROP_TAG_VREG || tag_a == IROP_TAG_STACKOFF);
  int vb_is_vlike = (tag_b == IROP_TAG_VREG || tag_b == IROP_TAG_STACKOFF);
  if (va_is_vlike && vb_is_vlike) {
    if (a.btype != b.btype) return 0;
    if (a.is_unsigned != b.is_unsigned || a.is_lval != b.is_lval ||
        irop_is_local(a) != irop_is_local(b) || irop_is_llocal(a) != irop_is_llocal(b) ||
        irop_is_const(a) != irop_is_const(b) || a.is_param != b.is_param)
      return 0;
    if (a.vreg_type == TCCIR_VREG_TYPE_PARAM && b.vreg_type != TCCIR_VREG_TYPE_PARAM) return 0;
    if (b.vreg_type == TCCIR_VREG_TYPE_PARAM && a.vreg_type != TCCIR_VREG_TYPE_PARAM) return 0;
    int vra = irop_get_vreg(a);
    int vrb = irop_get_vreg(b);
    if (vra < 0 && vrb < 0) {
      /* Pure STACKOFF: the raw frame offset literal is the identity. */
      if (tag_a == IROP_TAG_STACKOFF && tag_b == IROP_TAG_STACKOFF)
        return a.u.imm32 == b.u.imm32;
      return 1; /* both none-vreg of same other shape */
    }
    if (vra < 0 || vrb < 0) return 0;
    /* External vregs are observable inputs: strict equality, no renaming. */
    if (internal_defs && !vrset_contains(internal_defs, vra))
      return vra == vrb;
    return vrmap_bind(map, vra, vrb);
  }

  if (tag_a != tag_b) return 0;
  if (a.is_lval != b.is_lval) return 0;
  if (irop_is_llocal(a) != irop_is_llocal(b)) return 0;
  if (irop_is_local(a) != irop_is_local(b)) return 0;
  if (irop_is_const(a) != irop_is_const(b)) return 0;
  if (a.btype != b.btype) return 0;
  if (a.vreg_type != b.vreg_type) return 0;
  if (a.is_unsigned != b.is_unsigned) return 0;
  if (irop_is_sym(a) != irop_is_sym(b)) return 0;
  if (a.is_param != b.is_param) return 0;

  switch (tag_a) {
    case IROP_TAG_IMM32:
      return a.u.imm32 == b.u.imm32;
    case IROP_TAG_F32:
      return a.u.f32_bits == b.u.f32_bits;
    case IROP_TAG_I64:
    case IROP_TAG_F64:
      return irop_get_imm64_ex(ir, a) == irop_get_imm64_ex(ir, b);
    case IROP_TAG_SYMREF: {
      IRPoolSymref *ra = irop_get_symref_ex(ir, a);
      IRPoolSymref *rb = irop_get_symref_ex(ir, b);
      if (!ra || !rb) return ra == rb;
      /* Addend must match too: foo[0] and foo[1] are foo+0 vs foo+sizeof_elt. */
      return ra->sym == rb->sym && ra->addend == rb->addend && ra->flags == rb->flags;
    }
  }
  return 0;
}

/* 4th-slot operand (scale/accum/cond); trivially equivalent when the opcode has none. */
static int extra_operand_equiv(TCCIRState *ir, const IRQuadCompact *qa, const IRQuadCompact *qb,
                               VregRenameMap *map, const VregSet *internal_defs)
{
  TccIrOp op = qa->op;
  if (op != TCCIR_OP_LOAD_INDEXED && op != TCCIR_OP_STORE_INDEXED &&
      op != TCCIR_OP_MLA && op != TCCIR_OP_SELECT)
    return 1;
  IROperand a = tcc_ir_op_get_scale(ir, qa); /* same slot as accum/cond */
  IROperand b = tcc_ir_op_get_scale(ir, qb);
  return operand_equiv(ir, a, b, map, internal_defs);
}

/* Compares [base,base+P) against iteration k under vreg renaming; resets `map` to a fresh binding for k. */
static int block_matches(TCCIRState *ir, int base, int P, int k,
                         VregRenameMap *map, const VregSet *internal_defs)
{
  vrmap_reset(map);
  for (int i = 0; i < P; i++) {
    IRQuadCompact *qa = &ir->compact_instructions[base + i];
    IRQuadCompact *qb = &ir->compact_instructions[base + k * P + i];
    if (qa->op != qb->op) return 0;
    /* barrel fusion runs before reroll: `add s, s, n lsl #2` and `lsl #3` differ only in the side table */
    if (tcc_ir_barrel_shift_at(ir, qa) != tcc_ir_barrel_shift_at(ir, qb)) return 0;
    /* Reject every branch target in iterations k>=1, i==0 included: an edge landing on an iteration boundary cannot be represented by the single-entry rerolled loop. */
    if (qb->is_jump_target) return 0;
    if (!operand_equiv(ir, tcc_ir_op_get_dest(ir, qa), tcc_ir_op_get_dest(ir, qb), map, internal_defs)) return 0;
    if (!operand_equiv(ir, tcc_ir_op_get_src1(ir, qa), tcc_ir_op_get_src1(ir, qb), map, internal_defs)) return 0;

    IROperand sa2 = tcc_ir_op_get_src2(ir, qa);
    IROperand sb2 = tcc_ir_op_get_src2(ir, qb);
    int cm = call_meta_src2_equiv(qa->op, sa2, sb2);
    if (cm == 0) return 0;
    if (cm < 0 && !operand_equiv(ir, sa2, sb2, map, internal_defs)) return 0;

    if (!extra_operand_equiv(ir, qa, qb, map, internal_defs)) return 0;
  }
  return 1;
}

/* Vregs written in [base, base+P): exactly those eligible for cross-iteration renaming. */
static void collect_body_defs(TCCIRState *ir, int base, int P, VregSet *defs)
{
  vrset_reset(defs);
  for (int i = 0; i < P; i++) {
    IRQuadCompact *q = &ir->compact_instructions[base + i];
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_is_none(d)) continue;
    int tag = irop_get_tag(d);
    if (tag != IROP_TAG_VREG && tag != IROP_TAG_STACKOFF) continue;
    int v = irop_get_vreg(d);
    if (v >= 0) vrset_add(defs, v);
  }
}

/* body_is_safe(base, P) for every P in [1, max_P] in one walk: safe[P] is set
 * iff [base, base+P) holds no unsafe op, no branch target past its first
 * instruction, and every call group in it stays whole.
 *
 * Every call group must stay whole in [base, base+P): a phase-shifted boundary
 * would NOP a call's params while its CALL survives past the run, and the
 * backend callsite scan then aborts.  An unsafe op, an inner branch target, an
 * unverifiable param or a CALL whose params lie before `base` rejects every
 * longer body as well, so the walk stops there; a group still open at the end
 * of a prefix only rejects that one length. */
static void body_safe_periods(TCCIRState *ir, int base, int max_P, uint8_t *safe)
{
  /* Groups opened by params but not yet closed by their call; at most P fit in a P-length body. */
  int open_ids[REROLL_MAX_PERIOD];
  int n_open = 0;
  memset(safe, 0, (size_t)(max_P + 1));
  for (int i = 0; i < max_P; i++) {
    IRQuadCompact *q = &ir->compact_instructions[base + i];
    if (op_is_unsafe_for_reroll(q->op)) return;
    if (i > 0 && q->is_jump_target) return;
    if (q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_FUNCPARAMVOID) {
      IROperand s2 = tcc_ir_op_get_src2(ir, q);
      if (irop_get_tag(s2) != IROP_TAG_IMM32) return; /* can't verify -> reject */
      int cid = TCCIR_DECODE_CALL_ID((uint32_t)s2.u.imm32);
      int found = 0;
      for (int j = 0; j < n_open; j++) if (open_ids[j] == cid) { found = 1; break; }
      if (!found) open_ids[n_open++] = cid;
    } else if (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) {
      IROperand s2 = tcc_ir_op_get_src2(ir, q);
      if (!irop_is_none(s2)) { /* untracked call (no id) -- backend won't scan it */
        if (irop_get_tag(s2) != IROP_TAG_IMM32) return;
        if (TCCIR_DECODE_CALL_ARGC((uint32_t)s2.u.imm32) != 0) { /* zero-arg: self-contained */
          int cid = TCCIR_DECODE_CALL_ID((uint32_t)s2.u.imm32);
          int idx = -1;
          for (int j = 0; j < n_open; j++) if (open_ids[j] == cid) { idx = j; break; }
          if (idx < 0) return; /* CALL whose params are outside the body -> split */
          open_ids[idx] = open_ids[--n_open];
        }
      }
    }
    safe[i + 1] = n_open == 0; /* still-open group ends past the body boundary -> split */
  }
}

/* An upper bound on count_repeats: consecutive blocks whose opcodes alone
 * repeat the body's.  A byte compare per instruction, no operand copies, no
 * rename map; the full count below can only be smaller. */
static int count_op_repeats(TCCIRState *ir, int base, int P)
{
  int n = ir->next_instruction_index;
  int reps = 1;
  while (base + (reps + 1) * P <= n) {
    const IRQuadCompact *qa = &ir->compact_instructions[base];
    const IRQuadCompact *qb = &ir->compact_instructions[base + reps * P];
    int k = 0;
    while (k < P && qa[k].op == qb[k].op)
      k++;
    if (k < P) break;
    reps++;
  }
  return reps;
}

static int count_repeats(TCCIRState *ir, int base, int P,
                         VregRenameMap *map, const VregSet *internal_defs)
{
  int n = ir->next_instruction_index;
  int reps = 1;
  while (base + (reps + 1) * P <= n) {
    if (!block_matches(ir, base, P, reps, map, internal_defs)) break;
    reps++;
  }
  return reps;
}

static int run_safe_no_external_use(TCCIRState *ir, int base, int P, int N)
{
  int run_lo = base;
  int run_hi = base + P * N;

  /* Open-addressed set of vregs written anywhere in the run. */
  unsigned ht_size = 64;
  while (ht_size < (unsigned)(run_hi - run_lo) * 2u)
    ht_size <<= 1;
  int *ht = (int *)tcc_malloc(ht_size * sizeof(int));
  for (unsigned j = 0; j < ht_size; j++) ht[j] = -1;
#define RS_HASH(v) (((uint32_t)(v) * 2654435761u) & (ht_size - 1))

  for (int i = run_lo; i < run_hi; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_is_none(d)) continue;
    int tag = irop_get_tag(d);
    if (tag != IROP_TAG_VREG && tag != IROP_TAG_STACKOFF) continue;
    int v = irop_get_vreg(d);
    if (v < 0) continue;
    unsigned h = RS_HASH(v);
    while (ht[h] >= 0 && ht[h] != v)
      h = (h + 1) & (ht_size - 1);
    ht[h] = v;
  }

  /* Any reference from outside the run makes it unsafe to reroll. */
  int unsafe = 0;
  for (int i = 0; i < ir->next_instruction_index && !unsafe; i++) {
    if (i >= run_lo && i < run_hi) continue;
    IRQuadCompact *q = &ir->compact_instructions[i];
    IROperand ops[3] = {
      tcc_ir_op_get_dest(ir, q),
      tcc_ir_op_get_src1(ir, q),
      tcc_ir_op_get_src2(ir, q),
    };
    for (int s = 0; s < 3 && !unsafe; s++) {
      IROperand op = ops[s];
      if (irop_is_none(op)) continue;
      int tag = irop_get_tag(op);
      if (tag != IROP_TAG_VREG && tag != IROP_TAG_STACKOFF) continue;
      int v = irop_get_vreg(op);
      if (v < 0) continue;
      unsigned h = RS_HASH(v);
      while (ht[h] >= 0 && ht[h] != v)
        h = (h + 1) & (ht_size - 1);
      if (ht[h] == v) unsafe = 1;
    }
  }

#undef RS_HASH
  tcc_free(ht);
  return !unsafe;
}

/* Identity rename (V->V for every internal vreg) means the rerolled loop leaves the same final vreg values, so external uses need no further check. */
static int run_has_identity_rename(TCCIRState *ir, int base, int P, int N,
                                   const VregSet *internal_defs)
{
  for (int k = 1; k < N; k++) {
    VregRenameMap map;
    vrmap_init(&map);
    if (!block_matches(ir, base, P, k, &map, internal_defs)) {
      vrmap_free(&map);
      return 0;
    }
    for (int i = 0; i < map.count; i++) {
      if (vrset_contains(internal_defs, map.src[i]) && map.src[i] != map.dst[i]) {
        vrmap_free(&map);
        return 0;
      }
    }
    vrmap_free(&map);
  }
  return 1;
}

/* Cost model: the rolled loop pays ADD+CMP+JUMPIF per element and gives up
 * the post-indexed/folded addressing the straight-line body gets for free
 * (its pointer-step ASSIGNs and increments fold into the memory operands at
 * codegen), so re-rolling is a plain loss on a body that only moves data -
 * at most a load/store pair per element plus address steps (2-3 machine
 * ops). A body that computes, or moves more than two values per element,
 * is long enough to pay for the counter. Memory accesses are counted as
 * memory opcodes plus operands read through a pointer: the frontend folds
 * some accesses into the consuming op (e.g. ADD with a DEREF operand). */
static int reroll_deref_operand(IRQuadCompact *q, IROperand op)
{
  if (irop_is_none(op) || !irop_has_vreg(op))
    return 0;
  return !irop_is_vreg_value(op);
}

static int reroll_body_moves_only_data(TCCIRState *ir, int base, int P)
{
  int mem = 0;
  for (int i = 0; i < P; i++) {
    IRQuadCompact *q = &ir->compact_instructions[base + i];
    switch (q->op) {
      case TCCIR_OP_LOAD:
      case TCCIR_OP_LOAD_INDEXED:
      case TCCIR_OP_LOAD_POSTINC:
      case TCCIR_OP_STORE:
      case TCCIR_OP_STORE_INDEXED:
      case TCCIR_OP_STORE_POSTINC:
        mem++;
        continue;
      case TCCIR_OP_ASSIGN:
      case TCCIR_OP_ADD:
      case TCCIR_OP_SUB:
        break; /* step or folded access; counted via operands below */
      default:
        return 0; /* computes: the roll is priced in */
    }
    mem += reroll_deref_operand(q, tcc_ir_op_get_src1(ir, q))
         + reroll_deref_operand(q, tcc_ir_op_get_src2(ir, q))
         + reroll_deref_operand(q, tcc_ir_op_get_scale(ir, q));
  }
  return mem <= 2;
}

/* Safe iff the iteration rename is the identity, or no vreg defined in the run is referenced outside it. */
static int reroll_is_safe(TCCIRState *ir, int base, int P, int N)
{
  VregSet defs;
  vrset_init(&defs);
  collect_body_defs(ir, base, P, &defs);
  int ok = run_has_identity_rename(ir, base, P, N, &defs)
        || run_safe_no_external_use(ir, base, P, N);
  vrset_free(&defs);
  return ok;
}

/* Replaces the run with counter + canonical body + back-edge. */
static void reroll_rewrite(TCCIRState *ir, int base, int P, int N)
{
  /* NOP-out iterations 1..N-1 in place, so no index shifting is needed. */
  for (int i = base + P; i < base + P * N; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    q->op = TCCIR_OP_NOP;
    q->is_jump_target = 0;
  }

  int counter_vreg = tcc_ir_get_vreg_var(ir);
  IROperand counter_op = irop_make_vreg(counter_vreg, IROP_BTYPE_INT32);
  IROperand zero_imm   = irop_make_imm32(-1, 0, IROP_BTYPE_INT32);
  IROperand one_imm    = irop_make_imm32(-1, 1, IROP_BTYPE_INT32);
  IROperand n_imm      = irop_make_imm32(-1, N, IROP_BTYPE_INT32);

  int base_was_target = ir->compact_instructions[base].is_jump_target;
  /* insert_instr_at shifts existing jump targets >= base, so a branch to the
   * run's first instruction now lands one past the counter init. */
  int rc = insert_instr_at(ir, base, TCCIR_OP_ASSIGN, counter_op, zero_imm, irop_make_none());
  if (rc < 0) return; /* OOM; leave IR untouched */
  tcc_ir_keep_label_ahead(ir, base);

  int body_start = base + 1;
  /* A branch into the run must enter through the init: skipping it left the
   * counter undefined (a run after an init loop's exit ran 3 times of 4). */
  if (base_was_target)
  {
    for (int i = 0; i < ir->next_instruction_index; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if ((q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) &&
          (int)tcc_ir_op_dest_imm(ir, q) == body_start)
        tcc_ir_op_set_dest_imm32(ir, q, base, IROP_BTYPE_INT32);
    }
    for (int ti = 0; ti < ir->num_switch_tables; ti++)
    {
      TCCIRSwitchTable *table = &ir->switch_tables[ti];
      if (table->default_target == body_start)
        table->default_target = base;
      for (int tj = 0; tj < table->num_entries; tj++)
        if (table->targets[tj] == body_start)
          table->targets[tj] = base;
    }
    ir->compact_instructions[base].is_jump_target = 1;
  }
  int after_run  = base + 1 + P * N;  /* first index past NOPs */

  rc = insert_instr_at(ir, after_run, TCCIR_OP_ADD, counter_op, counter_op, one_imm);
  if (rc < 0) return;

  /* CMP has no dest, so insert_instr_at's fixed 3-slot layout is wrong: insert a NOP, then re-lay the slots CMP uses. */
  rc = insert_instr_at(ir, after_run + 1, TCCIR_OP_NOP,
                       irop_make_none(), irop_make_none(), irop_make_none());
  if (rc < 0) return;
  write_instr_at_nop(ir, after_run + 1, TCCIR_OP_CMP,
                     irop_make_none(), counter_op, n_imm);

  /* body_start < pos, so insert_instr_at's shift of targets >= pos leaves this back-edge put. */
  IROperand jmp_target = irop_make_imm32(-1, body_start, IROP_BTYPE_INT32);
  IROperand cond_imm   = irop_make_imm32(-1, TOK_LT, IROP_BTYPE_INT32);
  rc = insert_instr_at(ir, after_run + 2, TCCIR_OP_JUMPIF, jmp_target, cond_imm, irop_make_none());
  if (rc < 0) return;

  ir->compact_instructions[after_run + 2].no_unroll = 1;

  /* Downstream passes (compact, jump-threading, SSA build) only preserve marked targets. */
  ir->compact_instructions[body_start].is_jump_target = 1;
  /* The first iteration now runs for all N: an inlined body ending in the run spans the loop. */
  tcc_ir_frame_scope_widen(ir, base, after_run + 2);

  LOG_REROLL("rerolled run @%d P=%d N=%d into counter=%d loop", base, P, N, counter_vreg);
}

/* Linear scan picking the highest-coverage (P,N) at each position. */
/* Timed at its production call site (ssa:reroll in tcc_ir_ssa_regalloc). */
int tcc_ir_opt_reroll(TCCIRState *ir)
{
  if (!ir || ir->next_instruction_index < REROLL_MIN_PERIOD * REROLL_MIN_REPEATS)
    return 0;

  VregRenameMap map;
  vrmap_init(&map);
  VregSet defs;
  vrset_init(&defs);

  int rerolled = 0;
  int i = 0;
  while (i + REROLL_MIN_PERIOD * REROLL_MIN_REPEATS <= ir->next_instruction_index) {
    int best_P = 0;
    int best_N = 0;
    int best_score = 0;

    int max_P = REROLL_MAX_PERIOD;
    if (i + REROLL_MIN_REPEATS * max_P > ir->next_instruction_index)
      max_P = (ir->next_instruction_index - i) / REROLL_MIN_REPEATS;

    uint8_t safe[REROLL_MAX_PERIOD + 1];
    body_safe_periods(ir, i, max_P, safe);
    for (int P = REROLL_MIN_PERIOD; P <= max_P; P++) {
      if (!safe[P]) continue;

      /* Opcode-only prematch: skips collect_body_defs + full block_matches on the common no-match case; i+2P<=n holds since max_P caps i+REROLL_MIN_REPEATS*P<=n. */
      {
        int opmatch = 1;
        for (int k = 0; k < P; k++)
          if (ir->compact_instructions[i + k].op != ir->compact_instructions[i + P + k].op) { opmatch = 0; break; }
        if (!opmatch) continue;
      }

      /* A copy/fill body: the counter traffic is a plain loss. Depends on the
       * body alone, so reject before count_repeats walks the whole run -- on a
       * long run of such bodies (gcc.c-torture/compile/20050423-1: 200x
       * `a += b; b -= a;`) that walk at every position made this pass
       * quadratic, ~9 s of an on-device -O2 compile. */
      if (reroll_body_moves_only_data(ir, i, P))
        continue;
      /* A run of period P also opcode-matches at 2P, 3P, ... and every one of
       * those candidates re-walked the whole run with the full matcher (a
       * 262K-instruction function in tests2/101_cleanup walked 2M
       * instructions for one re-roll).  Its score cannot beat a smaller
       * period's unless its opcode-only repeat count says so: bound first. */
      int reps_ub = count_op_repeats(ir, i, P);
      if (reps_ub < REROLL_MIN_REPEATS || reps_ub * P <= best_score)
        continue;
      collect_body_defs(ir, i, P, &defs);
      int reps = count_repeats(ir, i, P, &map, &defs);
      if (reps < REROLL_MIN_REPEATS) continue;
      int score = reps * P;
      if (score > best_score) {
        best_score = score;
        best_P = P;
        best_N = reps;
      }
    }

    if (best_P > 0 && reroll_is_safe(ir, i, best_P, best_N)) {
      reroll_rewrite(ir, i, best_P, best_N);
      rerolled++;
      i = i + 1 /*ASSIGN*/ + best_P /*body*/ + (best_N - 1) * best_P /*NOPs*/ + 3 /*ADD+CMP+JUMPIF*/;
    } else {
      i++;
    }
  }

  vrmap_free(&map);
  vrset_free(&defs);
  return rerolled;
}

/* Runs on flat IR at the head of the tcc_ir_ssa_regalloc flat region. */
int ssa_opt_reroll(TCCIRState *ir)
{
  return tcc_ir_opt_reroll(ir);
}
