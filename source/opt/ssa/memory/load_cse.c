/*
 *  TCC IR - SSA Global Load CSE + Stack Store-Load Forwarding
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
#include "opt.h"
#include "ssa_opt.h"
#include "load_cse.h"
#include "opt_du.h"
#include "opt_loop_utils.h"
#include "memory/unique_ptr.h"
#include <limits.h>

/* This is a profitability key only; SSA load CSE still proves availability and alias safety. */
static int lcse_cmp_read_root(TCCIRState *ir, const IROptDU *du, IROperand op, int before)
{
  if (op.tag != IROP_TAG_VREG || !op.is_lval || irop_is_local(op) || irop_is_llocal(op) || irop_is_sym(op) ||
      irop_get_btype(op) != IROP_BTYPE_INT32 || tcc_ir_access_is_volatile(ir, op))
    return -1;
  int32_t vr = irop_get_vreg(op);
  for (int hop = 0; hop < 8; hop++) {
    int def = ir_opt_du_def(du, vr, before);
    if (def < 0 || !ir_opt_du_is_single_def(du, vr))
      break;
    IRQuadCompact *q = &ir->compact_instructions[def];
    if (q->op != TCCIR_OP_ASSIGN)
      break;
    IROperand src = tcc_ir_op_get_src1(ir, q);
    if (!irop_is_vreg_value(src))
      break;
    vr = irop_get_vreg(src);
    before = def;
  }
  return ir_opt_du_idx(du, vr);
}

/* the instructions whose memory operands are exposed as LOADs: compares and
   two-operand arithmetic (ARM reads memory into a register for them anyway;
   as a LOAD, load_cse can reuse it -- and, with -fyasc-facts, keep it over
   stores an exclusive parameter keeps apart) */
static int lcse_exposable_op(int op)
{
  return op == TCCIR_OP_CMP || op == TCCIR_OP_ADD || op == TCCIR_OP_SUB || op == TCCIR_OP_MUL || op == TCCIR_OP_AND ||
         op == TCCIR_OP_OR || op == TCCIR_OP_XOR;
}

/* instruction I's result goes back to where operand SRC reads (a
   read-modify-write `*p = *p & m`): left folded for the RMW passes */
static int lcse_rmw(TCCIRState *ir, int i, IROperand src)
{
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (q->op == TCCIR_OP_CMP || !irop_config[q->op].has_dest)
    return 0;
  int32_t res = irop_get_vreg(tcc_ir_op_get_dest(ir, q));
  for (int j = i + 1; j < ir->next_instruction_index && j <= i + 4; j++)
  {
    IRQuadCompact *w = &ir->compact_instructions[j];
    if (w->op != TCCIR_OP_STORE)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, w), v = tcc_ir_op_get_src1(ir, w);
    if (irop_get_vreg(v) == res && d.is_lval && irop_get_vreg(d) == irop_get_vreg(src) && d.tag == src.tag)
      return 1;
  }
  return 0;
}

static int lcse_emit_exposed_load(TCCIRState *ir, IRCFG *cfg, int pos, int blk,
                                  int side, IROperand src, int inserted, int line)
{
  IROperand value = irop_make_vreg(tcc_ir_vreg_alloc_temp(ir), IROP_BTYPE_INT32);
  value.is_unsigned = src.is_unsigned;
  if (insert_instr_at(ir, pos, TCCIR_OP_LOAD, value, src, irop_make_none()) < 0)
    return 0;
  /* Edges entering the consumer must execute its new load, including switch and loop edges. */
  tcc_ir_keep_label_ahead(ir, pos);
  if (cfg)
    tcc_ir_cfg_note_insert_in_block(cfg, pos, blk);
  ir->compact_instructions[pos].line_num = line;
  IRQuadCompact *q = &ir->compact_instructions[pos + inserted + 1];
  if (side)
    tcc_ir_op_set_src2(ir, q, value);
  else
    tcc_ir_op_set_src1(ir, q, value);
  return 1;
}

int ssa_opt_expose_cmp_loads_cfg(TCCIRState *ir, IRCFG *cfg)
{
  int n = ir->next_instruction_index, candidate = 0;
  for (int i = 0; i < n && !candidate; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (lcse_exposable_op(q->op))
      for (int side = 0; side < 2; side++) {
        IROperand op = tcc_ir_op_get_src1_or_2(ir, q, side != 0);
        if (op.tag == IROP_TAG_VREG && op.is_lval && !irop_is_local(op) && !irop_is_llocal(op))
          candidate = 1;
      }
  }
  if (!candidate)
    return 0;

  IROptDU du;
  ir_opt_du_build(ir, &du);
  unique_ptr(uint8_t) reads = tcc_mallocz(du.total > 0 ? du.total : 1);
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    for (int side = 0; side < 2; side++) {
      if (side ? !irop_config[q->op].has_src2 : !irop_config[q->op].has_src1)
        continue;
      int key = lcse_cmp_read_root(ir, &du, tcc_ir_op_get_src1_or_2(ir, q, side != 0), i);
      if (key >= 0 && reads[key] < 2)
        reads[key]++;
    }
  }

  int changes = 0;
  /* Reverse insertion preserves the DU definition indices used by the profitability scan. */
  for (int i = n - 1; i >= 0; i--) {
    if (!lcse_exposable_op(ir->compact_instructions[i].op))
      continue;
    int blk = cfg ? cfg->instr_to_block[i] : -1;
    int inserted = 0;
    for (int side = 1; side >= 0; side--) {
      IRQuadCompact *q = &ir->compact_instructions[i + inserted];
      IROperand src = tcc_ir_op_get_src1_or_2(ir, q, side != 0);
      int key = lcse_cmp_read_root(ir, &du, src, i);
      if (key < 0 || reads[key] < 2 || lcse_rmw(ir, i + inserted, src))
        continue;
      if (lcse_emit_exposed_load(ir, cfg, i, blk, side, src, inserted, q->line_num)) {
        inserted++;
        changes++;
      }
    }
  }
  tcc_free(du.def);
  return changes;
}

int ssa_opt_expose_cmp_loads(TCCIRState *ir)
{
  return ssa_opt_expose_cmp_loads_cfg(ir, NULL);
}


/* ---- global scalar reads embedded in operands ----
 *
 * The frontend folds a global's read into its consumer: `CMP G***DEREF***,#100`,
 * `T <-- base LOAD_INDEXED G***DEREF***` (a[g]), `T <-- G***DEREF*** ADD x`.
 * load_cse below tracks only reads that define a value (LOAD/ASSIGN), so such a
 * read is never available to the next one: dijkstra's inner loop read its
 * global counter `i` four times per trip with nothing but a store to another
 * global in between.  A read whose (symbol, offset, width) the function reads
 * more than once becomes a LOAD into a fresh TEMP just before its consumer --
 * the same instruction the backend would have emitted -- so load_cse can reuse
 * it down the dominator tree.  Volatile reads stay where they are. */
static int lcse_sym_read_key(TCCIRState *ir, IROperand op, IRPoolSymref **out)
{
  if (!op.is_lval || !irop_is_sym(op) || irop_is_local(op) || irop_is_llocal(op) || op.is_complex)
    return 0;
  if (irop_get_tag(op) != IROP_TAG_SYMREF || irop_get_btype(op) != IROP_BTYPE_INT32)
    return 0;
  IRPoolSymref *ref = irop_get_symref_ex(ir, op);
  if (!ref || !ref->sym || (ref->sym->type.t & VT_VOLATILE) || tcc_ir_access_is_volatile(ir, op))
    return 0;
  *out = ref;
  return 1;
}

/* Which operand sides of instruction q may carry an exposable global read:
 * the value operands of a compare / two-operand ALU op, and the index of an
 * indexed load (its base, src1, is an address). */
static int lcse_sym_expose_sides(const IRQuadCompact *q)
{
  switch (q->op) {
  case TCCIR_OP_SHL: case TCCIR_OP_SHR: case TCCIR_OP_SAR:
    return 3;
  case TCCIR_OP_LOAD_INDEXED:
    return 2; /* the index; src1 is the base address */
  case TCCIR_OP_STORE_INDEXED:
    return 3; /* the stored value and the index */
  case TCCIR_OP_STORE:
  case TCCIR_OP_FUNCPARAMVAL:
    return 1; /* the value: `a = g`, `f(g)` */
  default:
    return lcse_exposable_op(q->op) ? 3 : 0;
  }
}

typedef struct { Sym *sym; int32_t addend; int n; } LcseSymCount;

int ssa_opt_expose_sym_loads_cfg(TCCIRState *ir, IRCFG *cfg)
{
  int n = ir->next_instruction_index;
  LcseSymCount cnt[32];
  int ncnt = 0;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    int sides = lcse_sym_expose_sides(q);
    if (q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ASSIGN)
      sides = 1; /* a plain read counts towards the total, it is not rewritten */
    for (int side = 0; side < 2; side++) {
      IRPoolSymref *ref;
      if (!(sides & (1 << side)))
        continue;
      if (side ? !irop_config[q->op].has_src2 : !irop_config[q->op].has_src1)
        continue;
      if (!lcse_sym_read_key(ir, tcc_ir_op_get_src1_or_2(ir, q, side != 0), &ref))
        continue;
      int k;
      for (k = 0; k < ncnt; k++)
        if (cnt[k].sym == ref->sym && cnt[k].addend == ref->addend)
          break;
      if (k == ncnt) {
        if (ncnt == 32)
          continue;
        cnt[ncnt].sym = ref->sym;
        cnt[ncnt].addend = ref->addend;
        cnt[ncnt].n = 0;
        ncnt++;
      }
      cnt[k].n++;
    }
  }

  int changes = 0;
  for (int i = n - 1; i >= 0; i--) {
    if (!lcse_sym_expose_sides(&ir->compact_instructions[i]))
      continue;
    int blk = cfg ? cfg->instr_to_block[i] : -1;
    int inserted = 0;
    for (int side = 1; side >= 0; side--) {
      IRQuadCompact *q = &ir->compact_instructions[i + inserted];
      IRPoolSymref *ref;
      if (!(lcse_sym_expose_sides(q) & (1 << side)))
        continue;
      if (side ? !irop_config[q->op].has_src2 : !irop_config[q->op].has_src1)
        continue;
      IROperand src = tcc_ir_op_get_src1_or_2(ir, q, side != 0);
      if (!lcse_sym_read_key(ir, src, &ref))
        continue;
      int k;
      for (k = 0; k < ncnt; k++)
        if (cnt[k].sym == ref->sym && cnt[k].addend == ref->addend)
          break;
      if (k == ncnt || cnt[k].n < 2)
        continue;
      /* a read-modify-write (`G = G op x`) keeps its fused form for the RMW passes */
      if (irop_config[q->op].has_dest && q->op != TCCIR_OP_CMP) {
        int32_t res = irop_get_vreg(tcc_ir_op_get_dest(ir, q));
        int rmw = 0;
        for (int j = i + inserted + 1; j < ir->next_instruction_index && j <= i + inserted + 4 && !rmw; j++) {
          IRQuadCompact *w = &ir->compact_instructions[j];
          IRPoolSymref *wref;
          if (w->op != TCCIR_OP_STORE || irop_get_vreg(tcc_ir_op_get_src1(ir, w)) != res)
            continue;
          IROperand d = tcc_ir_op_get_dest(ir, w);
          if (d.is_lval && irop_is_sym(d) && irop_get_tag(d) == IROP_TAG_SYMREF &&
              (wref = irop_get_symref_ex(ir, d)) && wref->sym == ref->sym && wref->addend == ref->addend)
            rmw = 1;
        }
        if (rmw)
          continue;
      }
      if (lcse_emit_exposed_load(ir, cfg, i, blk, side, src, inserted, q->line_num)) {
        inserted++;
        changes++;
      }
    }
  }
  return changes;
}

int ssa_opt_expose_sym_loads(TCCIRState *ir)
{
  return ssa_opt_expose_sym_loads_cfg(ir, NULL);
}


#define GLOAD_MAX 16
#define SSTORE_MAX 16
#define GSTORE_MAX 16
#define TVSTORE_MAX 16
/* keep ILOAD_MAX at 16: 32 CSEs twice as many long ranges and spills (pr54713 f6/f7) */
#define ILOAD_MAX 16
#define VSLOT_MAX 16

typedef struct {
  Sym *sym;
  int64_t addend;
  int btype;          /* ACCESS width (see lcse_sx) */
  int32_t result_vr;
  uint8_t sx;         /* sign-extending narrow read */
} GLoadEntry;

typedef struct {
  int32_t base_vr;
  int32_t result_vr;
  int btype;         /* ACCESS width: a plain LOAD's source, a LOAD_INDEXED's dest */
  int32_t idx_imm;   /* valid when idx_vr < 0 */
  int32_t idx_vr;    /* TEMP holding a runtime index, or -1 for the constant form */
  int32_t base_off;  /* frame offset when base_is_stack; base_vr is -1 then */
  uint8_t base_is_stack;
  uint8_t scale;
  uint8_t sx;        /* sign-extending narrow read */
  uint8_t ptr_obj;   /* the read carried IROP_AUX_ALIAS_PTR: a pointer object */
} ILoadEntry;

typedef struct {
  int stack_offset;
  int btype;
  int32_t stored_vr;    /* TEMP vreg, or -1 if immediate */
  IROperand stored_imm; /* valid when stored_vr == -1 */
  /* -1 for a real stack slot; else the &VAR base vreg whose offset is a shared placeholder (ptr fuzz seed 67) */
  int32_t base_var;
} SStoreEntry;

typedef struct {
  Sym *sym;
  int64_t addend;
  int btype;
  int32_t stored_vr;    /* TEMP vreg, or -1 if immediate */
  IROperand stored_imm; /* valid when stored_vr == -1 */
} GStoreEntry;

typedef struct {
  int32_t ptr_vr;
  int btype;
  int32_t stored_vr;      /* TEMP vreg, or -1 if immediate */
  IROperand stored_imm;   /* valid when stored_vr == -1 */
} TVStoreEntry;

typedef struct {
  int32_t var_vr;
  int btype;
  int32_t stored_vr;    /* TEMP vreg, or -1 if immediate */
  IROperand stored_imm; /* valid when stored_vr == -1 */
} VSlotEntry;

typedef struct {
  GLoadEntry entries[GLOAD_MAX];
  int count;
  SStoreEntry sstores[SSTORE_MAX];
  int scount;
  GStoreEntry gstores[GSTORE_MAX];
  int gscount;
  TVStoreEntry tvstores[TVSTORE_MAX];
  int tvcount;
  ILoadEntry iloads[ILOAD_MAX];
  int ilcount;
  VSlotEntry vslots[VSLOT_MAX];
  int vscount;
} GLoadState;

/* Two loads of one address yield the same register value only when they read
 * the same width with the same extension.  The width is the ACCESS width: a
 * plain LOAD (and a deref operand) reads at its source operand's btype, which
 * need not equal the dest's -- an LDRB into a 32-bit TEMP, or the LDR/LDRH
 * ssa:load_combine leaves next to a surviving p[0] byte load.  Keying on the
 * dest btype let a byte load and a word load of p CSE into each other. */
static inline int lcse_sx(IROperand op)
{
  int bt = irop_get_btype(op);
  return (bt == IROP_BTYPE_INT8 || bt == IROP_BTYPE_INT16) && !op.is_unsigned;
}

static inline int lcse_btype_wide(int bt)
{
  return bt == IROP_BTYPE_INT64 || bt == IROP_BTYPE_FLOAT64 || bt == IROP_BTYPE_STRUCT;
}

static int gload_find(const GLoadState *st, Sym *sym, int64_t addend, int btype, int sx)
{
  for (int k = 0; k < st->count; k++) {
    if (st->entries[k].sym == sym && st->entries[k].addend == addend &&
        st->entries[k].btype == btype && st->entries[k].sx == (uint8_t)sx)
      return k;
  }
  return -1;
}

static void gload_track(GLoadState *st, Sym *sym, int64_t addend, int btype, int sx,
                         int32_t result_vr)
{
  if (st->count >= GLOAD_MAX)
    return;
  GLoadEntry *e = &st->entries[st->count++];
  e->sym = sym;
  e->addend = addend;
  e->btype = btype;
  e->sx = (uint8_t)sx;
  e->result_vr = result_vr;
}

static void gload_remove_vr(GLoadState *st, int32_t vr)
{
  for (int k = 0; k < st->count; k++) {
    if (st->entries[k].result_vr == vr) {
      st->entries[k] = st->entries[--st->count];
      return;
    }
  }
}

static int sstore_find(const GLoadState *st, int offset)
{
  for (int k = 0; k < st->scount; k++) {
    if (st->sstores[k].stack_offset == offset)
      return k;
  }
  return -1;
}

static void sstore_remove_offset(GLoadState *st, int offset)
{
  int k = sstore_find(st, offset);
  if (k >= 0)
    st->sstores[k] = st->sstores[--st->scount];
}

static int slot_btype_bytes(int btype)
{
  switch (btype) {
  case IROP_BTYPE_INT8: return 1;
  case IROP_BTYPE_INT16: return 2;
  case IROP_BTYPE_INT32:
  case IROP_BTYPE_FLOAT32:
  case IROP_BTYPE_FUNC: return 4;
  case IROP_BTYPE_INT64:
  case IROP_BTYPE_FLOAT64: return 8;
  default: return 8;
  }
}

/* A store narrower than a word keeps only the low 8/16 bits and the reload
 * extends them (sign or zero, by the load's type).  Forwarding the stored TEMP
 * -- or an immediate the narrow slot cannot hold -- as a plain ASSIGN hands the
 * reload the full 32-bit value, with no truncation and no extension.  A narrow
 * TEMP store is tracked, but only the direct reload forwards it, as the UBFX /
 * SBFX of the TEMP the reload would have done (sstore_narrow_reload); an
 * immediate that is the same under both extensions (0..0x7f / 0..0x7fff) still
 * forwards as it stands. */
static int narrow_store_vr_forwardable(int btype)
{
  return btype != IROP_BTYPE_INT8 && btype != IROP_BTYPE_INT16;
}

/* Whether an entry's value may replace a read of its slot as it stands. */
static int sstore_value_forwardable(const SStoreEntry *se)
{
  return se->stored_vr < 0 || narrow_store_vr_forwardable(se->btype);
}

static int narrow_store_imm_forwardable(int btype, IROperand imm)
{
#ifdef TCC_TARGET_X86_64
  /* A tracked float immediate can be read back by a long double load, which becomes `ld <-- #imm`:
   * the x87 side loads from a register or memory, never from an immediate. */
  if (btype == IROP_BTYPE_FLOAT32 || btype == IROP_BTYPE_FLOAT64)
    return 0;
#endif
  if (btype != IROP_BTYPE_INT8 && btype != IROP_BTYPE_INT16)
    return 1;
  if (irop_get_tag(imm) != IROP_TAG_IMM32)
    return 0;
  int64_t v = irop_get_imm32(imm);
  return v >= 0 && v <= (btype == IROP_BTYPE_INT8 ? 0x7f : 0x7fff);
}

static void sstore_invalidate_overlap(GLoadState *st, int offset, int btype)
{
  int size = slot_btype_bytes(btype);
  int lo = offset;
  int hi = offset + size;
  for (int k = 0; k < st->scount; k++) {
    SStoreEntry *e = &st->sstores[k];
    int esize = slot_btype_bytes(e->btype);
    int elo = e->stack_offset;
    int ehi = elo + esize;
    /* skip exact size+offset match; sstore_track_* overwrites it */
    if (e->stack_offset == offset && esize == size)
      continue;
    if (elo < hi && ehi > lo) {
      st->sstores[k] = st->sstores[--st->scount];
      k--;
    }
  }
}

static void sstore_track_vr(GLoadState *st, int offset, int btype, int32_t stored_vr,
                            int32_t base_var)
{
  sstore_invalidate_overlap(st, offset, btype);
  int k = sstore_find(st, offset);
  if (k >= 0) {
    st->sstores[k].btype = btype;
    st->sstores[k].stored_vr = stored_vr;
    st->sstores[k].base_var = base_var;
    return;
  }
  if (st->scount >= SSTORE_MAX)
    return;
  SStoreEntry *e = &st->sstores[st->scount++];
  e->stack_offset = offset;
  e->btype = btype;
  e->stored_vr = stored_vr;
  e->base_var = base_var;
}

static void sstore_track_imm(GLoadState *st, int offset, int btype, IROperand imm,
                             int32_t base_var)
{
  sstore_invalidate_overlap(st, offset, btype);
  if (!narrow_store_imm_forwardable(btype, imm)) {
    sstore_remove_offset(st, offset);
    return;
  }
  int k = sstore_find(st, offset);
  if (k >= 0) {
    st->sstores[k].btype = btype;
    st->sstores[k].stored_vr = -1;
    st->sstores[k].stored_imm = imm;
    st->sstores[k].base_var = base_var;
    return;
  }
  if (st->scount >= SSTORE_MAX)
    return;
  SStoreEntry *e = &st->sstores[st->scount++];
  e->stack_offset = offset;
  e->btype = btype;
  e->stored_vr = -1;
  e->stored_imm = imm;
  e->base_var = base_var;
}

static void sstore_remove_vr(GLoadState *st, int32_t vr)
{
  for (int k = 0; k < st->scount; k++) {
    if (st->sstores[k].stored_vr == vr) {
      st->sstores[k] = st->sstores[--st->scount];
      return;
    }
  }
}

/* register-form write to V changes the slot a `&V`-keyed entry describes */
static void sstore_remove_base_var(GLoadState *st, int32_t var_vr)
{
  for (int k = 0; k < st->scount; k++) {
    if (st->sstores[k].base_var == var_vr) {
      st->sstores[k] = st->sstores[--st->scount];
      k--;
    }
  }
}

static void vslot_remove_var(GLoadState *st, int32_t var_vr)
{
  for (int k = 0; k < st->vscount; k++) {
    if (st->vslots[k].var_vr == var_vr) {
      st->vslots[k] = st->vslots[--st->vscount];
      k--;
    }
  }
}

/* only meaningful at the regalloc-time run, where a TEMP can be reassigned */
static void vslot_remove_stored_vr(GLoadState *st, int32_t vr)
{
  for (int k = 0; k < st->vscount; k++) {
    if (st->vslots[k].stored_vr == vr) {
      st->vslots[k] = st->vslots[--st->vscount];
      k--;
    }
  }
}

/* forwardable only if not address-taken: no pointer can alias its slot */
static int vslot_var_forwardable(TCCIRState *ir, int32_t var_vr)
{
  if (var_vr < 0 || TCCIR_DECODE_VREG_TYPE(var_vr) != TCCIR_VREG_TYPE_VAR)
    return 0;
  IRLiveInterval *vi = tcc_ir_vreg_live_interval(ir, var_vr);
  if (!vi || vi->addrtaken)
    return 0;
  return 1;
}

static int gstore_find(const GLoadState *st, Sym *sym, int64_t addend, int btype)
{
  for (int k = 0; k < st->gscount; k++) {
    if (st->gstores[k].sym == sym && st->gstores[k].addend == addend &&
        st->gstores[k].btype == btype)
      return k;
  }
  return -1;
}

/* exact (sym,addend,btype) match preserved; the calling tracker overwrites it.
 * A same-size entry of ANOTHER btype (union float/int pun) is not that match:
 * gstore_find keys on btype, so the tracker would append beside it and a later
 * load of the old type would forward the stale value.  Drop it. */
static void gstore_invalidate_overlap(GLoadState *st, Sym *sym, int64_t addend, int btype)
{
  int size = slot_btype_bytes(btype);
  int64_t lo = addend;
  int64_t hi = addend + size;
  for (int k = 0; k < st->gscount; k++) {
    GStoreEntry *e = &st->gstores[k];
    if (!sym_may_same_object(e->sym, sym))
      continue;
    int esize = slot_btype_bytes(e->btype);
    int64_t elo = e->addend;
    int64_t ehi = elo + esize;
    if (e->sym == sym && e->addend == addend && esize == size && e->btype == btype)
      continue;
    if (elo < hi && ehi > lo) {
      st->gstores[k] = st->gstores[--st->gscount];
      k--;
    }
  }
}

static void gstore_track_vr(GLoadState *st, Sym *sym, int64_t addend, int btype, int32_t stored_vr)
{
  gstore_invalidate_overlap(st, sym, addend, btype);
  int k = gstore_find(st, sym, addend, btype);
  if (!narrow_store_vr_forwardable(btype)) {
    if (k >= 0)
      st->gstores[k] = st->gstores[--st->gscount];
    return;
  }
  if (k >= 0) {
    st->gstores[k].stored_vr = stored_vr;
    return;
  }
  if (st->gscount >= GSTORE_MAX)
    return;
  GStoreEntry *e = &st->gstores[st->gscount++];
  e->sym = sym;
  e->addend = addend;
  e->btype = btype;
  e->stored_vr = stored_vr;
}

static void gstore_track_imm(GLoadState *st, Sym *sym, int64_t addend, int btype, IROperand imm)
{
  gstore_invalidate_overlap(st, sym, addend, btype);
  int k = gstore_find(st, sym, addend, btype);
  if (!narrow_store_imm_forwardable(btype, imm)) {
    if (k >= 0)
      st->gstores[k] = st->gstores[--st->gscount];
    return;
  }
  if (k >= 0) {
    st->gstores[k].stored_vr = -1;
    st->gstores[k].stored_imm = imm;
    return;
  }
  if (st->gscount >= GSTORE_MAX)
    return;
  GStoreEntry *e = &st->gstores[st->gscount++];
  e->sym = sym;
  e->addend = addend;
  e->btype = btype;
  e->stored_vr = -1;
  e->stored_imm = imm;
}

static void gstore_remove_sym(GLoadState *st, Sym *sym)
{
  for (int k = 0; k < st->gscount; k++) {
    if (sym_may_same_object(st->gstores[k].sym, sym)) {
      st->gstores[k] = st->gstores[--st->gscount];
      k--;
    }
  }
}

static void gstore_remove_vr(GLoadState *st, int32_t vr)
{
  for (int k = 0; k < st->gscount; k++) {
    if (st->gstores[k].stored_vr == vr) {
      st->gstores[k] = st->gstores[--st->gscount];
      return;
    }
  }
}

static int tvstore_find(const GLoadState *st, int32_t ptr_vr, int btype)
{
  for (int k = 0; k < st->tvcount; k++) {
    if (st->tvstores[k].ptr_vr == ptr_vr && st->tvstores[k].btype == btype)
      return k;
  }
  return -1;
}

static void tvstore_track_imm(GLoadState *st, int32_t ptr_vr, int btype, IROperand imm)
{
  int k = tvstore_find(st, ptr_vr, btype);
  if (!narrow_store_imm_forwardable(btype, imm)) {
    if (k >= 0)
      st->tvstores[k] = st->tvstores[--st->tvcount];
    return;
  }
  if (k >= 0) {
    st->tvstores[k].stored_vr = -1;
    st->tvstores[k].stored_imm = imm;
    return;
  }
  if (st->tvcount >= TVSTORE_MAX)
    return;
  TVStoreEntry *e = &st->tvstores[st->tvcount++];
  e->ptr_vr = ptr_vr;
  e->btype = btype;
  e->stored_vr = -1;
  e->stored_imm = imm;
}

static void tvstore_track_vr(GLoadState *st, int32_t ptr_vr, int btype, int32_t stored_vr)
{
  int k = tvstore_find(st, ptr_vr, btype);
  if (!narrow_store_vr_forwardable(btype)) {
    if (k >= 0)
      st->tvstores[k] = st->tvstores[--st->tvcount];
    return;
  }
  if (k >= 0) {
    st->tvstores[k].stored_vr = stored_vr;
    return;
  }
  if (st->tvcount >= TVSTORE_MAX)
    return;
  TVStoreEntry *e = &st->tvstores[st->tvcount++];
  e->ptr_vr = ptr_vr;
  e->btype = btype;
  e->stored_vr = stored_vr;
}

static void tvstore_remove_vr(GLoadState *st, int32_t vr)
{
  for (int k = 0; k < st->tvcount; k++) {
    if (st->tvstores[k].ptr_vr == vr || st->tvstores[k].stored_vr == vr) {
      st->tvstores[k] = st->tvstores[--st->tvcount];
      k--;
    }
  }
}

/* An entry whose index is a runtime register: its byte offset is unknown, so
 * every same-base range test below must treat it as "may overlap". */
static inline int iload_idx_is_reg(const ILoadEntry *e) { return e->idx_vr >= 0; }

/* A base that is a direct `Addr[StackLoc[n]]` operand carries no vreg, so it is
 * keyed by its frame offset instead and flagged.  base_vr stays -1, which no
 * real vreg key ever equals, so every base_vr comparison below reads "different
 * base" for such an entry -- the conservative answer everywhere it matters. */
static int iload_find_ex(const GLoadState *st, int32_t base_vr, int base_is_stack,
                         int32_t base_off, int32_t idx_imm, int32_t idx_vr,
                         int scale, int btype, int sx)
{
  for (int k = 0; k < st->ilcount; k++) {
    const ILoadEntry *e = &st->iloads[k];
    if (e->scale != scale || e->btype != btype || e->sx != (uint8_t)sx || e->idx_vr != idx_vr)
      continue;
    if (e->base_is_stack != (uint8_t)base_is_stack)
      continue;
    if (base_is_stack ? (e->base_off != base_off) : (e->base_vr != base_vr))
      continue;
    if (idx_vr < 0 && e->idx_imm != idx_imm)
      continue;
    return k;
  }
  return -1;
}

static int iload_find(const GLoadState *st, int32_t base_vr, int32_t idx_imm,
                      int32_t idx_vr, int scale, int btype, int sx)
{
  return iload_find_ex(st, base_vr, 0, 0, idx_imm, idx_vr, scale, btype, sx);
}

static void iload_track_ex(GLoadState *st, int32_t base_vr, int base_is_stack,
                           int32_t base_off, int32_t idx_imm, int32_t idx_vr,
                           int scale, int btype, int sx, int32_t result_vr, int ptr_obj)
{
  if (st->ilcount >= ILOAD_MAX)
    return;
  ILoadEntry *e = &st->iloads[st->ilcount++];
  e->base_vr = base_vr;
  e->result_vr = result_vr;
  e->btype = btype;
  e->sx = (uint8_t)sx;
  e->idx_imm = idx_imm;
  e->idx_vr = idx_vr;
  e->base_off = base_off;
  e->base_is_stack = (uint8_t)base_is_stack;
  e->scale = (uint8_t)scale;
  e->ptr_obj = (uint8_t)ptr_obj;
}

static void iload_track(GLoadState *st, int32_t base_vr, int32_t idx_imm, int32_t idx_vr,
                        int scale, int btype, int sx, int32_t result_vr, int ptr_obj)
{
  iload_track_ex(st, base_vr, 0, 0, idx_imm, idx_vr, scale, btype, sx, result_vr, ptr_obj);
}

/* A store of a non-pointer scalar object cannot legally modify a pointer
 * object (C11 6.5p7): tracked reads of pointer objects survive a store whose
 * lvalue carries IROP_AUX_ALIAS_PTR (tcc_ir_put; -fno-strict-aliasing and
 * union members never mark), as in LICM's field-pointer hoist. */
static int iload_spared(const ILoadEntry *e, int store_nonptr)
{
  return store_nonptr && e->ptr_obj;
}

/* a write to unknown memory: only the reads the store's class keeps apart stay */
static void iload_kill_unplaced(GLoadState *st, int store_nonptr)
{
  for (int k = 0; k < st->ilcount; k++) {
    if (iload_spared(&st->iloads[k], store_nonptr))
      continue;
    st->iloads[k] = st->iloads[--st->ilcount];
    k--;
  }
}

static void iload_remove_vr(GLoadState *st, int32_t vr)
{
  for (int k = 0; k < st->ilcount; k++) {
    if (st->iloads[k].base_vr == vr || st->iloads[k].result_vr == vr ||
        st->iloads[k].idx_vr == vr) {
      st->iloads[k] = st->iloads[--st->ilcount];
      k--;
    }
  }
}


/* a base with <=1 def is version-stable across copy chains; multi-def only safe in zero-hop `*V` form */
typedef struct {
  uint8_t *var_defs;
  uint8_t *param_defs;
  int nvar;
  int nparam;
  struct YfAlias *yf; /* -fyasc-facts: exclusive parameters, NULL none (tcc_ir_yf_alias_new) */
  int yf_hits;
} LcseDefCounts;

static void lcse_count_def(const LcseDefCounts *dc, int32_t vr)
{
  if (vr < 0)
    return;
  int type = TCCIR_DECODE_VREG_TYPE(vr);
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  if (type == TCCIR_VREG_TYPE_VAR && pos < dc->nvar && dc->var_defs[pos] < 255)
    dc->var_defs[pos]++;
  else if (type == TCCIR_VREG_TYPE_PARAM && pos < dc->nparam && dc->param_defs[pos] < 255)
    dc->param_defs[pos]++;
}

static void lcse_count_defs(TCCIRState *ir, const LcseDefCounts *dc)
{
  for (int i = 0; i < ir->next_instruction_index; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    /* POSTINC advances its pointer operand without encoding a def */
    if (q->op == TCCIR_OP_LOAD_POSTINC || q->op == TCCIR_OP_STORE_POSTINC) {
      lcse_count_def(dc, tcc_ir_op_src1_vreg(ir, q));
      lcse_count_def(dc, tcc_ir_op_dest_vreg(ir, q));
      continue;
    }
    if (!irop_config[q->op].has_dest)
      continue;
    /* STORE_INDEXED's dest slot is the BASE it stores through, read and not
       written: counting it made every PARAM an indexed store goes through
       "redefined", and the LOAD_INDEXED CSE and the stored-value forward
       (iload_track_stored) refused that base for the whole function */
    if (q->op == TCCIR_OP_STORE_INDEXED)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    /* is_lval VREG dest writes through the pointer (not a def); STACKOFF dest carrying a vreg is the named local's slot form */
    if (d.tag == IROP_TAG_VREG && !d.is_lval)
      lcse_count_def(dc, irop_get_vreg(d));
    else if (d.tag == IROP_TAG_STACKOFF)
      lcse_count_def(dc, irop_get_vreg(d));
  }
}

/* A VAR or PARAM a store through its address can change */
static int lcse_addrtaken(TCCIRState *ir, int32_t vr)
{
  return vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP && tcc_ir_vreg_flag_addrtaken_get(ir, vr);
}

static int lcse_base_stable(const LcseDefCounts *dc, int32_t vr)
{
  int type = TCCIR_DECODE_VREG_TYPE(vr);
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  if (type == TCCIR_VREG_TYPE_TEMP)
    return 1;
  if (type == TCCIR_VREG_TYPE_VAR)
    return pos < dc->nvar && dc->var_defs[pos] <= 1;
  if (type == TCCIR_VREG_TYPE_PARAM)
    return pos < dc->nparam && dc->param_defs[pos] == 0;
  return 0;
}

/* direct def of addr-taken VAR/PARAM writes its slot, aliasable via a `&V` pointer; drop vreg-keyed trackers (fuzz ptr seed 6734) */
static void ptr_state_kill_for_addrtaken_def(TCCIRState *ir, GLoadState *st, int32_t dvr)
{
  int type = TCCIR_DECODE_VREG_TYPE(dvr);
  if (type != TCCIR_VREG_TYPE_VAR && type != TCCIR_VREG_TYPE_PARAM)
    return;
  IRLiveInterval *vi = tcc_ir_vreg_live_interval(ir, dvr);
  if (vi && !vi->addrtaken)
    return;
  st->ilcount = 0;
  st->tvcount = 0;
}

/* -fyasc-facts: a store through STORE_BASE (a parameter, a variable): the
   tracked loads an exclusive parameter keeps apart from it stay, the rest go */
static void iload_keep_apart(GLoadState *st, int32_t store_base, LcseDefCounts *dc, int store_nonptr)
{
  for (int k = 0; k < st->ilcount; k++)
  {
    if (iload_spared(&st->iloads[k], store_nonptr))
      continue;
    if (store_base >= 0 && st->iloads[k].base_vr != store_base && tcc_ir_yf_alias_apart(dc->yf, st->iloads[k].base_vr, store_base))
    {
      dc->yf_hits++;
      continue;
    }
    st->iloads[k] = st->iloads[--st->ilcount];
    k--;
  }
}

/* different base_vr killed conservatively: distinct TEMPs may alias the same memory
   (unless -fyasc-facts says one is an exclusive parameter's and the other not) */
static void iload_kill_for_store(GLoadState *st, int32_t store_base_vr, int store_lo, int store_hi,
                                 LcseDefCounts *dc, int store_nonptr)
{
  for (int k = 0; k < st->ilcount; k++) {
    const ILoadEntry *e = &st->iloads[k];
    int kill = 0;
    if (iload_spared(e, store_nonptr))
      continue;
    if (e->base_vr != store_base_vr && dc && dc->yf && tcc_ir_yf_alias_apart(dc->yf, e->base_vr, store_base_vr)) {
      dc->yf_hits++;
      continue;
    }
    if (e->base_vr != store_base_vr || iload_idx_is_reg(e)) {
      kill = 1;
    } else {
      int eo = (int)e->idx_imm * (1 << e->scale);
      int eh = eo + slot_btype_bytes(e->btype);
      if (eo < store_hi && eh > store_lo)
        kill = 1;
    }
    if (kill) {
      st->iloads[k] = st->iloads[--st->ilcount];
      k--;
    }
  }
}

/* `B <- v STORE_INDEXED idx` makes v the value a later LOAD_INDEXED of the same
 * (B, idx, scale, width) reads: track it as that load's result.  The base and
 * index follow the LOAD_INDEXED rules (single-def index TEMP, a PARAM base
 * with no defs); the value is a plain TEMP at a full-register width, so the
 * reload has nothing to truncate or extend. */
static void iload_track_stored(IRSSAOptCtx *ctx, GLoadState *st, IRQuadCompact *q, const LcseDefCounts *dc)
{
  TCCIRState *ir = ctx->ir;
  IROperand base = tcc_ir_op_get_dest(ir, q);
  IROperand src = tcc_ir_op_get_src1(ir, q);
  IROperand idx = tcc_ir_op_get_src2(ir, q);
  IROperand sc = tcc_ir_op_get_scale(ir, q);
  int32_t base_vr = irop_get_vreg(base);
  int32_t svr = irop_get_vreg(src);
  int btype = irop_get_btype(base);
  if (base.tag != IROP_TAG_VREG || base.is_lval || irop_is_local(base) || base_vr < 0 ||
      tcc_ir_access_is_volatile(ir, base))
    return;
  int bt = TCCIR_DECODE_VREG_TYPE(base_vr);
  if (bt == TCCIR_VREG_TYPE_PARAM ? !lcse_base_stable(dc, base_vr)
                                  : (bt != TCCIR_VREG_TYPE_TEMP && bt != TCCIR_VREG_TYPE_VAR))
    return;
  if (btype != IROP_BTYPE_INT32 && btype != IROP_BTYPE_FLOAT32)
    return;
  if (src.tag != IROP_TAG_VREG || src.is_lval || svr < 0 || TCCIR_DECODE_VREG_TYPE(svr) != TCCIR_VREG_TYPE_TEMP ||
      irop_get_btype(src) != btype)
    return;
  if (!irop_is_immediate(sc))
    return;
  int32_t idx_vr = -1;
  if (!irop_is_immediate(idx)) {
    idx_vr = irop_get_vreg(idx);
    if (idx_vr < 0 || TCCIR_DECODE_VREG_TYPE(idx_vr) != TCCIR_VREG_TYPE_TEMP || idx.is_lval ||
        irop_is_local(idx) || irop_is_llocal(idx))
      return;
    if (ssa_opt_def_total(ssa_opt_vinfo(ctx, idx_vr)) != 1)
      return;
  }
  iload_track(st, base_vr, idx_vr < 0 ? irop_get_imm32(idx) : 0, idx_vr, irop_get_imm32(sc), btype, 0, svr, 0);
}

/* Stack provenance of an ILoadEntry base, for the case
 * ssa_opt_resolve_lea_stackloc() could NOT pin to an exact offset.
 *
 * "Unresolved" must not be read as "names global or heap memory": the common
 * miss is a frame address plus a RUNTIME term (`&arr[0] + (i << 4)` for
 * `arr[i][k]`), whose address still lands squarely in the frame — treating it
 * as non-aliasing let a direct `StackLoc[n] <- v` store keep a stale indexed
 * load alive across it (fuzz seed agg_deep:43933, test 397).
 *
 * So the answer defaults to "may be frame" and only turns into 0 when EVERY
 * reachable operand of the address computation is provably outside this frame:
 * a global/static symbol address, a caller-supplied PARAM pointer, or a plain
 * constant.  Any load-sourced or otherwise opaque term keeps the kill. */
static int iload_base_may_be_frame(IRSSAOptCtx *ctx, int32_t vr, int depth)
{
  if (vr < 0 || depth > 8)
    return 1;
  int type = TCCIR_DECODE_VREG_TYPE(vr);
  if (type == TCCIR_VREG_TYPE_PARAM)
    return 0;                     /* caller pointer: predates this frame */
  if (type != TCCIR_VREG_TYPE_TEMP)
    return 1;                     /* VAR &co: may hold &local */

  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || vi->def_instr < 0 || vi->def_count != 1)
    return 1;

  TCCIRState *ir = ctx->ir;
  IRQuadCompact *dq = &ir->compact_instructions[vi->def_instr];
  switch (dq->op) {
  case TCCIR_OP_ASSIGN:
  case TCCIR_OP_LEA:
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  case TCCIR_OP_AND:
  case TCCIR_OP_SHL:
    break;
  default:
    return 1;                     /* LOAD/CALL/…: opaque provenance */
  }

  for (int s = 0; s < 2; s++) {
    if (s == 0 ? !irop_config[dq->op].has_src1 : !irop_config[dq->op].has_src2)
      continue;
    IROperand op = tcc_ir_op_get_src1_or_2(ir, dq, s != 0);
    if (op.tag == IROP_TAG_STACKOFF || irop_is_local(op) || irop_is_llocal(op))
      return 1;                   /* a frame address feeds the computation */
    if (op.is_lval)
      return 1;                   /* value loaded from memory: unknown */
    if (op.tag == IROP_TAG_SYMREF || irop_is_sym(op))
      continue;                   /* global/static address term */
    if (irop_is_immediate(op))
      continue;                   /* constant offset/mask term */
    if (iload_base_may_be_frame(ctx, irop_get_vreg(op), depth + 1))
      return 1;
  }
  return 0;
}

/* store to the local frame can't alias PARAM/VAR-pointer or non-stack-TEMP iloads; same-base still needs byte-range overlap */
static void iload_kill_for_stack_store(IRSSAOptCtx *ctx, GLoadState *st, int32_t store_base_vr,
                                       int store_lo, int store_hi)
{
  for (int k = 0; k < st->ilcount; k++) {
    const ILoadEntry *e = &st->iloads[k];
    int kill = 0;
    if (e->base_vr == store_base_vr) {
      if (iload_idx_is_reg(e)) {
        kill = 1;
      } else {
        int eo = (int)e->idx_imm * (1 << e->scale);
        int eh = eo + slot_btype_bytes(e->btype);
        if (eo < store_hi && eh > store_lo)
          kill = 1;
      }
    } else if (e->base_is_stack) {
      kill = 1;                   /* entry names the frame outright */
    } else {
      int e_type = TCCIR_DECODE_VREG_TYPE(e->base_vr);
      if (e_type == TCCIR_VREG_TYPE_TEMP) {
        /* TEMP base aliases if it resolves to a stack location (union punning)
         * OR if it merely *derives* from one (runtime-indexed frame address). */
        if (ssa_opt_resolve_lea_stackloc(ctx, e->base_vr) != INT_MIN ||
            iload_base_may_be_frame(ctx, e->base_vr, 0))
          kill = 1;
      } else if (e_type == TCCIR_VREG_TYPE_VAR) {
        /* VAR base may hold &local; kill conservatively */
        kill = 1;
      }
      /* PARAM base = caller pointer; a fresh local store can't reach it, skip kill */
    }
    if (kill) {
      st->iloads[k] = st->iloads[--st->ilcount];
      k--;
    }
  }
}

/* a direct stack store may alias iloads whose VAR/stack-resolving-TEMP base points into the frame (ptr fuzz seed 380495) */
static void iload_kill_for_direct_stack_store(IRSSAOptCtx *ctx, GLoadState *st,
                                              int store_off, int store_size,
                                              int store_off_exact)
{
  int store_lo = store_off, store_hi = store_off + store_size;
  for (int k = 0; k < st->ilcount; k++) {
    const ILoadEntry *e = &st->iloads[k];
    int kill = 0;
    if (e->base_is_stack) {
      if (!store_off_exact || iload_idx_is_reg(e)) {
        kill = 1;
      } else {
        int elo = e->base_off + (int)e->idx_imm * (1 << e->scale);
        int ehi = elo + slot_btype_bytes(e->btype);
        if (elo < store_hi && ehi > store_lo)
          kill = 1;
      }
      if (kill) {
        st->iloads[k] = st->iloads[--st->ilcount];
        k--;
      }
      continue;
    }
    int etype = TCCIR_DECODE_VREG_TYPE(e->base_vr);
    if (etype == TCCIR_VREG_TYPE_TEMP) {
      int base_off = ssa_opt_resolve_lea_stackloc(ctx, e->base_vr);
      if (base_off != INT_MIN) {
        if (!store_off_exact || iload_idx_is_reg(e)) {
          /* placeholder store offset (named-local slot form), or a runtime
           * index: can't compare byte ranges, any stack base may alias */
          kill = 1;
        } else {
          int elo = base_off + (int)e->idx_imm * (1 << e->scale);
          int ehi = elo + slot_btype_bytes(e->btype);
          if (elo < store_hi && ehi > store_lo)
            kill = 1;
        }
      } else if (iload_base_may_be_frame(ctx, e->base_vr, 0)) {
        /* No exact offset, but the address still derives from the frame
         * (e.g. `&arr[0] + (i << 4)`): it may overlap this store. */
        kill = 1;
      }
    } else if (etype == TCCIR_VREG_TYPE_VAR) {
      /* VAR pointer may hold `&localarray[i]`; can't cheaply resolve its offset, invalidate conservatively */
      kill = 1;
    }
    if (kill) {
      st->iloads[k] = st->iloads[--st->ilcount];
      k--;
    }
  }
}

#define resolve_lea_stackloc ssa_opt_resolve_lea_stackloc

/* Copy only the live prefix of each table (entries past a count are never
 * read): a whole-struct copy moved ~2.6 KB per snapshot. */
static void gload_state_copy(GLoadState *dst, const GLoadState *src)
{
  dst->count = src->count;
  memcpy(dst->entries, src->entries, sizeof src->entries[0] * src->count);
  dst->scount = src->scount;
  memcpy(dst->sstores, src->sstores, sizeof src->sstores[0] * src->scount);
  dst->gscount = src->gscount;
  memcpy(dst->gstores, src->gstores, sizeof src->gstores[0] * src->gscount);
  dst->tvcount = src->tvcount;
  memcpy(dst->tvstores, src->tvstores, sizeof src->tvstores[0] * src->tvcount);
  dst->ilcount = src->ilcount;
  memcpy(dst->iloads, src->iloads, sizeof src->iloads[0] * src->ilcount);
  dst->vscount = src->vscount;
  memcpy(dst->vslots, src->vslots, sizeof src->vslots[0] * src->vscount);
}

/* `T <- slot [LOAD]` (8 or 16 bits) after `slot <- X [STORE]`: the reload is
 * X's low bits extended by the load's signedness, `T <- X UBFX|SBFX #0,#w`. */
static int sstore_narrow_reload(IRSSAOptCtx *ctx, int i, IRQuadCompact *q, int32_t stored_vr, IROperand src1)
{
  TCCIRState *ir = ctx->ir;
  int bt = irop_get_btype(src1);
  if ((bt != IROP_BTYPE_INT8 && bt != IROP_BTYPE_INT16) || src1.is_complex || tcc_ir_barrel_shift_at(ir, q))
    return 0;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  if (d.is_lval || irop_is_64bit(d))
    return 0;
  IROperand x = irop_make_vreg(stored_vr, IROP_BTYPE_INT32);
  IROperand bits = irop_make_imm32(-1, (bt == IROP_BTYPE_INT8 ? 8 : 16) << 5, IROP_BTYPE_INT32);
  int base = tcc_ir_iroperand_pool_add(ir, d);
  tcc_ir_iroperand_pool_add(ir, x);
  tcc_ir_iroperand_pool_add(ir, bits);
  q->operand_base = base;
  q->op = src1.is_unsigned ? TCCIR_OP_UBFX : TCCIR_OP_SBFX;
  IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, stored_vr);
  if (rvi)
    ssa_opt_add_use_instr(rvi, i);
  IRSSAVregInfo *pvi = ssa_opt_vinfo(ctx, irop_get_vreg(src1));
  if (pvi)
    ssa_opt_remove_use_instr(pvi, i);
  return 1;
}

/* `V <- X [STORE]; ...; T <- V [LOAD]`, the load 8 or 16 bits of a local
 * whose address is never taken, reached only from the store: straight-line
 * code, no live jump target after the store.  The SSA CFG is not rebuilt when
 * a branch folds, so the store's block need not dominate the load's there --
 * zig.h's two-return ctz once its zero arm folds under a `bits != 0` test.
 * The targets are recomputed from the live jumps. */
static int lcse_linear_narrow_reloads(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  const int n = ir->next_instruction_index;
  if (ctx->no_stack_fwd || n < 2 || tcc_ir_opt_pass_disabled("ssa:load_cse:linear_reload"))
    return 0;
  unique_ptr(uint8_t) tgt = tcc_mallocz((size_t)(n + 7) / 8);
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    /* a computed goto or asm goto enters at labels no jump names */
    if (q->op == TCCIR_OP_IJUMP || q->op == TCCIR_OP_INLINE_ASM)
      return 0;
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) {
      int t = (int)tcc_ir_op_dest_u_imm32(ir, q);
      if (t >= 0 && t < n)
        tgt[t >> 3] |= (uint8_t)(1u << (t & 7));
    }
  }
  for (int k = 0; k < ir->num_switch_tables; k++) {
    TCCIRSwitchTable *swt = &ir->switch_tables[k];
    for (int e = 0; e < swt->num_entries; e++)
      if (swt->targets[e] >= 0 && swt->targets[e] < n)
        tgt[swt->targets[e] >> 3] |= (uint8_t)(1u << (swt->targets[e] & 7));
    if (swt->default_target >= 0 && swt->default_target < n)
      tgt[swt->default_target >> 3] |= (uint8_t)(1u << (swt->default_target & 7));
  }

  const uint32_t stop = IROP_ENDS_BLOCK | IR_HZ_RETURN | IR_HZ_CALL | IR_HZ_ASM | IR_HZ_NONLOCAL | IR_HZ_CHAIN |
                        IR_HZ_TRAP | IR_HZ_VLA | IR_HZ_UPDATES_SRC;
  int changes = 0;
  for (int i = 1; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_LOAD || tcc_ir_barrel_shift_at(ir, q))
      continue;
    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    int bt = irop_get_btype(src1);
    int32_t v = irop_get_vreg(src1);
    if (src1.tag != IROP_TAG_STACKOFF || !src1.is_lval || !irop_is_local(src1) || irop_is_llocal(src1) || src1.is_complex ||
        (bt != IROP_BTYPE_INT8 && bt != IROP_BTYPE_INT16) || v < 0 ||
        TCCIR_DECODE_VREG_TYPE(v) != TCCIR_VREG_TYPE_VAR || !vslot_var_forwardable(ir, v) ||
        tcc_ir_access_is_volatile(ir, src1))
      continue;
    int store = -1;
    for (int j = i - 1, steps = 0; j >= 0 && steps < 64; j--) {
      if (tgt[(j + 1) >> 3] & (1u << ((j + 1) & 7)))
        break;
      IRQuadCompact *p = &ir->compact_instructions[j];
      if (p->op == TCCIR_OP_NOP)
        continue;
      steps++;
      if (ir_op_has(p->op, stop))
        break;
      if (!irop_config[p->op].has_dest)
        continue;
      IROperand d = tcc_ir_op_get_dest(ir, p);
      if (irop_get_vreg(d) != v)
        continue;
      /* the last write to V: a whole store at least as wide as the read */
      int dbt = irop_get_btype(d);
      if (p->op == TCCIR_OP_STORE && d.tag == IROP_TAG_STACKOFF && d.is_lval && irop_is_local(d) && !irop_is_llocal(d) &&
          !d.is_complex && irop_get_stack_offset(d) == irop_get_stack_offset(src1) &&
          (dbt == bt || dbt == IROP_BTYPE_INT32 || (dbt == IROP_BTYPE_INT16 && bt == IROP_BTYPE_INT8)))
        store = j;
      break;
    }
    if (store < 0)
      continue;
    IROperand x = tcc_ir_op_get_src1(ir, &ir->compact_instructions[store]);
    int32_t xv = irop_get_vreg(x);
    if (x.tag != IROP_TAG_VREG || x.is_lval || irop_is_llocal(x) || irop_is_local(x) || irop_is_64bit(x) || xv < 0 ||
        TCCIR_DECODE_VREG_TYPE(xv) != TCCIR_VREG_TYPE_TEMP)
      continue;
    /* X still holds the stored value at the load */
    int redef = 0;
    for (int k = store + 1; k < i && !redef; k++) {
      IRQuadCompact *p = &ir->compact_instructions[k];
      redef = p->op != TCCIR_OP_NOP && irop_config[p->op].has_dest && tcc_ir_op_dest_vreg(ir, p) == xv;
    }
    if (!redef && sstore_narrow_reload(ctx, i, q, xv, src1))
      changes++;
  }
  return changes;
}

typedef struct GLoadWork {
  int block;
  GLoadState *state;
} GLoadWork;

/* True when op is provably a non-address displacement (cannot carry the base
 * of another object, including via uintptr_t address differences). */
static int lcse_is_disp(IRSSAOptCtx *ctx, IROperand op, int depth)
{
  if (irop_is_immediate(op))
    return 1;
  if (depth <= 0 || op.tag != IROP_TAG_VREG || irop_is_local(op))
    return 0;
  if (op.is_lval) {
    int bt = irop_get_btype(op);
    return bt == IROP_BTYPE_INT8 || bt == IROP_BTYPE_INT16;
  }
  int32_t vr = irop_get_vreg(op);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || vi->def_count != 1 || vi->def_instr < 0)
    return 0;
  IRQuadCompact *dq = &ctx->ir->compact_instructions[vi->def_instr];
  IROperand s1 = tcc_ir_op_get_src1(ctx->ir, dq);
  switch (dq->op) {
  case TCCIR_OP_ASSIGN:
    return lcse_is_disp(ctx, s1, depth - 1);
  case TCCIR_OP_LOAD: {
    int bt = irop_get_btype(s1);
    return bt == IROP_BTYPE_INT8 || bt == IROP_BTYPE_INT16;
  }
  case TCCIR_OP_AND: {
    IROperand s2 = tcc_ir_op_get_src2(ctx->ir, dq);
    if (irop_is_immediate(s2) && (uint32_t)irop_get_imm32(s2) <= 0xFFFFu)
      return 1;
    if (irop_is_immediate(s1) && (uint32_t)irop_get_imm32(s1) <= 0xFFFFu)
      return 1;
    return lcse_is_disp(ctx, s1, depth - 1) && lcse_is_disp(ctx, s2, depth - 1);
  }
  case TCCIR_OP_SHR: {
    IROperand s2 = tcc_ir_op_get_src2(ctx->ir, dq);
    if (irop_is_immediate(s2) && (uint32_t)irop_get_imm32(s2) >= 16u)
      return 1;
    return lcse_is_disp(ctx, s1, depth - 1) && lcse_is_disp(ctx, s2, depth - 1);
  }
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  case TCCIR_OP_MUL:
  case TCCIR_OP_DIV:
  case TCCIR_OP_UDIV:
  case TCCIR_OP_IMOD:
  case TCCIR_OP_UMOD:
  case TCCIR_OP_SHL:
  case TCCIR_OP_SAR:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
    return lcse_is_disp(ctx, s1, depth - 1) &&
           lcse_is_disp(ctx, tcc_ir_op_get_src2(ctx->ir, dq), depth - 1);
  default:
    return 0;
  }
}

/* A STORE_INDEXED straight off a named global with a variable index writes
 * that object and no other: indexing past it is undefined, and
 * global_base_share, which re-bases a store onto a neighbour, only ever emits
 * constant indices (licm's glh_addr_confined_sym makes the same argument).
 * Returns the symbol, or NULL when the store cannot be placed. */
static Sym *lcse_addr_confined(IRSSAOptCtx *ctx, IROperand addr, int saw_var, int depth)
{
  TCCIRState *ir = ctx->ir;
  if (irop_get_tag(addr) == IROP_TAG_SYMREF && !addr.is_lval && !irop_is_local(addr)) {
    if (!saw_var)
      return NULL;
    IRPoolSymref *sr = irop_get_symref_ex(ir, addr);
    if (!sr || !sr->sym || sr->sym->a.weak || (sr->sym->type.t & VT_VOLATILE))
      return NULL;
    return sr->sym;
  }
  if (depth <= 0 || addr.tag != IROP_TAG_VREG || addr.is_lval)
    return NULL;
  int32_t vr = irop_get_vreg(addr);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return NULL;
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vr);
  if (!vi || vi->def_count != 1 || vi->def_instr < 0)
    return NULL;
  IRQuadCompact *dq = &ir->compact_instructions[vi->def_instr];
  IROperand s1 = tcc_ir_op_get_src1(ir, dq);
  if (dq->op == TCCIR_OP_ASSIGN)
    return lcse_addr_confined(ctx, s1, saw_var, depth - 1);
  if (dq->op != TCCIR_OP_ADD && dq->op != TCCIR_OP_SUB)
    return NULL;
  IROperand s2 = tcc_ir_op_get_src2(ir, dq);
  if (dq->op == TCCIR_OP_ADD && !(irop_get_tag(s1) == IROP_TAG_SYMREF && !s1.is_lval) &&
      irop_get_tag(s2) == IROP_TAG_SYMREF && !s2.is_lval) {
    if (!lcse_is_disp(ctx, s1, 4))
      return NULL;
    return lcse_addr_confined(ctx, s2, saw_var || !irop_is_immediate(s1), depth - 1);
  }
  if (!lcse_is_disp(ctx, s2, 4))
    return NULL;
  return lcse_addr_confined(ctx, s1, saw_var || !irop_is_immediate(s2), depth - 1);
}

/* A store whose address is a named global plus a VARIABLE displacement
 * (`G[i] = v`, `G[i].f = v`) writes that object and no other: indexing past it
 * is undefined, and global_base_share, which re-bases a store onto a
 * neighbour, only ever adds constants -- licm's glh_addr_confined_sym makes
 * the same argument.  Returns the symbol, or NULL when the store cannot be
 * placed. */
static Sym *lcse_indexed_store_sym(IRSSAOptCtx *ctx, IRQuadCompact *q)
{
  TCCIRState *ir = ctx->ir;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  if (q->op == TCCIR_OP_STORE_INDEXED) {
    IROperand ix = tcc_ir_op_get_src2(ir, q);
    return lcse_addr_confined(ctx, d, !irop_is_immediate(ix), 4);
  }
  if (q->op == TCCIR_OP_STORE && d.is_lval && d.tag == IROP_TAG_VREG && !irop_is_local(d)) {
    d.is_lval = 0;
    return lcse_addr_confined(ctx, d, 0, 4);
  }
  return NULL;
}

/* A join (a block with a predecessor other than its immediate dominator)
 * used to drop every tracked fact.  The global-scalar facts -- an available
 * load of G, a store to G -- survive it when no path from the immediate
 * dominator to the join can change G: then every way in still sees the value
 * the dominator's end state records.  The paths' blocks are those that reach
 * the join without passing the dominator; their instructions are judged by the
 * same rules the walk applies: calls and other unmodelled effects clobber
 * everything, a direct store to a global clobbers that symbol, any other
 * store that may reach a global clobbers all of them, and a copy into a vreg
 * forgets the facts that vreg carries.  The stack/indirect facts are still
 * dropped.  Returns 0 when the region is too large to look at (or loops back
 * into the join), and the caller drops everything as before. */
#define LCSE_JOIN_MAX_BLOCKS 48
static int lcse_join_on(void)
{
  static int on = -1;
  if (on < 0)
    on = !tcc_ir_opt_pass_disabled("ssa:load_cse_join");
  return on;
}
static int lcse_join_filter_globals(IRSSAOptCtx *ctx, int b, GLoadState *st)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  IRBasicBlock *bb = &cfg->blocks[b];
  int idom = bb->idom;
  int region[LCSE_JOIN_MAX_BLOCKS], nr = 0;
  if (idom < 0 || (st->count == 0 && st->gscount == 0))
    return 0;
  for (int pi = 0; pi < bb->num_preds; pi++)
    if (tcc_ir_cfg_dominates(cfg, b, bb->preds[pi]))
      return 0; /* a back edge: the join's own body runs again before it */
  /* backward from the join's predecessors to the dominator */
  for (int pi = 0; pi < bb->num_preds; pi++) {
    int p = bb->preds[pi];
    if (p == idom)
      continue;
    int seen = 0;
    for (int k = 0; k < nr; k++)
      seen |= region[k] == p;
    if (seen)
      continue;
    if (nr == LCSE_JOIN_MAX_BLOCKS)
      return 0;
    region[nr++] = p;
  }
  for (int r = 0; r < nr; r++) {
    IRBasicBlock *rb = &cfg->blocks[region[r]];
    if (!tcc_ir_cfg_dominates(cfg, idom, region[r]))
      return 0; /* unreachable from the dominator side: give up */
    for (int pi = 0; pi < rb->num_preds; pi++) {
      int p = rb->preds[pi];
      if (p == b)
        return 0; /* irreducible loop re-enters join block b */
      if (p == idom)
        continue;
      int seen = 0;
      for (int k = 0; k < nr; k++)
        seen |= region[k] == p;
      if (seen)
        continue;
      if (nr == LCSE_JOIN_MAX_BLOCKS)
        return 0;
      region[nr++] = p;
    }
  }
  for (int r = 0; r < nr && (st->count || st->gscount); r++) {
    IRBasicBlock *rb = &cfg->blocks[region[r]];
    for (int i = rb->start_idx; i < rb->end_idx; i++) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      if (ir_op_has(q->op, IR_HZ_CALL | IR_HZ_NONLOCAL | IR_HZ_UPDATES_SRC | IR_HZ_ASM | IR_HZ_CHAIN) ||
          q->op == TCCIR_OP_BLOCK_COPY) {
        st->count = 0;
        st->gscount = 0;
        break;
      }
      if (!irop_config[q->op].has_dest)
        continue;
      IROperand dest = tcc_ir_op_get_dest(ir, q);
      int writes = ir_op_has(q->op, IR_HZ_MEM_WRITE) || dest.is_lval;
      if (!writes) {
        int32_t dvr = irop_get_vreg(dest);
        if (dvr >= 0) {
          gload_remove_vr(st, dvr);
          gstore_remove_vr(st, dvr);
        }
        continue;
      }
      if (dest.tag == IROP_TAG_STACKOFF || irop_is_local(dest)) {
        if (q->op == TCCIR_OP_STORE_INDEXED && !lcse_is_disp(ctx, tcc_ir_op_get_src2(ir, q), 4)) {
          st->count = 0;
          st->gscount = 0;
          break;
        }
        continue; /* a frame write never reaches a global */
      }
      if (q->op == TCCIR_OP_STORE && !dest.is_lval) {
        /* a value copy into a VAR/TEMP, not a memory write */
        int32_t dvr = irop_get_vreg(dest);
        if (dvr >= 0) {
          gload_remove_vr(st, dvr);
          gstore_remove_vr(st, dvr);
        }
        continue;
      }
      Sym *isym = lcse_indexed_store_sym(ctx, q);
      if (isym) {
        for (int k = 0; k < st->count; k++)
          if (sym_may_same_object(st->entries[k].sym, isym))
            st->entries[k--] = st->entries[--st->count];
        for (int k = 0; k < st->gscount; k++)
          if (sym_may_same_object(st->gstores[k].sym, isym))
            st->gstores[k--] = st->gstores[--st->gscount];
        continue;
      }
      if (q->op == TCCIR_OP_STORE && irop_is_sym(dest) && dest.is_lval) {
        IRPoolSymref *sref = irop_get_symref_ex(ir, dest);
        if (sref && sref->sym) {
          for (int k = 0; k < st->count; k++)
            if (sym_may_same_object(st->entries[k].sym, sref->sym))
              st->entries[k--] = st->entries[--st->count];
          for (int k = 0; k < st->gscount; k++)
            if (sym_may_same_object(st->gstores[k].sym, sref->sym))
              st->gstores[k--] = st->gstores[--st->gscount];
          continue;
        }
      }
      st->count = 0;
      st->gscount = 0;
      break;
    }
  }
  return 1;
}

static int gload_process_block(IRSSAOptCtx *ctx, const LcseDefCounts *dc,
                               const uint8_t *reachable, GLoadState *st_init,
                               int b_init)
{
  TCCIRState *ir = ctx->ir;
  IRCFG *cfg = ctx->cfg;
  int changes = 0;

  /* iterative DFS (heap worklist) not recursion: deep branch nesting overflowed the 32 KB target stack */
  GLoadWork *work = tcc_malloc(sizeof *work * 8);
  int sp = 0, cap = 8;
  {
    GLoadState *seed = tcc_malloc(sizeof *seed);
    gload_state_copy(seed, st_init);
    work[sp].block = b_init;
    work[sp].state = seed;
    sp++;
  }

  while (sp > 0) {
    sp--;
    int b = work[sp].block;
    GLoadState *st = work[sp].state;

  for (;;) {
  IRBasicBlock *bb = &cfg->blocks[b];

  /* a non-dominator pred (back-edge/cross-edge) can modify tracked memory: drop ALL state incl available-LOAD caches
   * -- except the global facts no path from the dominator can change (lcse_join_filter_globals) */
  for (int pi = 0; pi < bb->num_preds; pi++) {
    if (reachable && !reachable[bb->preds[pi]])
      continue;
    if (bb->preds[pi] != bb->idom) {
      if (lcse_join_on() && lcse_join_filter_globals(ctx, b, st)) {
        st->scount = 0;
        st->tvcount = 0;
        st->ilcount = 0;
        st->vscount = 0;
        break;
      }
      st->count = 0;
      st->scount = 0;
      st->gscount = 0;
      st->tvcount = 0;
      st->ilcount = 0;
      st->vscount = 0;
      break;
    }
  }

  for (int i = bb->start_idx; i < bb->end_idx; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;

    /* calls (__builtin_apply too), setjmp/longjmp, BLOCK_COPY, INLINE_ASM and
     * POSTINC touch unmodelled memory: kill all state */
    if (ir_op_has(q->op, IR_HZ_CALL | IR_HZ_NONLOCAL | IR_HZ_UPDATES_SRC) ||
        q->op == TCCIR_OP_BLOCK_COPY || q->op == TCCIR_OP_INLINE_ASM) {
      st->count = 0;
      st->scount = 0;
      st->gscount = 0;
      st->tvcount = 0;
      st->ilcount = 0;
      st->vscount = 0;
      continue;
    }

    /* forward V reads before this op's dest handling so a `V <- V OP x` self-read still sees the prior value */

    /* forward T_vreg-deref stores into non-STORE/LOAD ALU operands (drops the implicit LDR) */
    if (q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_STORE_INDEXED &&
        q->op != TCCIR_OP_STORE_POSTINC &&
        q->op != TCCIR_OP_LOAD && q->op != TCCIR_OP_LOAD_INDEXED &&
        q->op != TCCIR_OP_LOAD_POSTINC &&
        /* VLA_ALLOC clobbers its size operand's register; a forwarded live vreg would be destroyed */
        q->op != TCCIR_OP_VLA_ALLOC) {
      int rewrites = 0;
      for (int side = 0; side < 2; side++) {
        IROperand op = tcc_ir_op_get_src1_or_2(ir, q, side != 0);
        /* a volatile operand is a read that must happen: never forwarded into,
         * whichever of the three kinds below it is */
        if (op.is_lval && tcc_ir_access_is_volatile(ir, op))
          continue;
        /* global-deref ALU operand (bitfield RMW fused form): forward a tracked store/load */
        if (op.is_lval && irop_is_sym(op) && !irop_is_llocal(op) && !irop_is_local(op)) {
          IRPoolSymref *ref = irop_get_symref_ex(ir, op);
          if (ref && ref->sym && !(ref->sym->type.t & VT_VOLATILE) &&
              !tcc_ir_access_is_volatile(ir, op)) {
            int op_btype = irop_get_btype(op);
            IROperand new_op;
            int have_new = 0;
            int gk = gstore_find(st, ref->sym, ref->addend, op_btype);
            if (gk >= 0) {
              GStoreEntry *ge = &st->gstores[gk];
              if (ge->stored_vr >= 0) {
                new_op = irop_make_vreg(ge->stored_vr, op_btype);
                IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, ge->stored_vr);
                if (rvi)
                  ssa_opt_add_use_instr(rvi, i);
              } else {
                new_op = ge->stored_imm;
              }
              have_new = 1;
            } else {
              int fk = gload_find(st, ref->sym, ref->addend, op_btype, lcse_sx(op));
              if (fk >= 0) {
                new_op = irop_make_vreg(st->entries[fk].result_vr, op_btype);
                IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, st->entries[fk].result_vr);
                if (rvi)
                  ssa_opt_add_use_instr(rvi, i);
                have_new = 1;
              }
            }
            if (have_new) {
              if (side == 0)
                tcc_ir_set_src1(ir, i, new_op);
              else
                tcc_ir_set_src2(ir, i, new_op);
              rewrites++;
            }
          }
          continue;
        }
        /* direct StackLoc operand: forward a tracked stack store; skip FUNCPARAMVAL aggregates; INT32 only (no hi/lo split or extension) */
        if (op.is_lval && !irop_is_sym(op) && !irop_is_llocal(op) &&
            op.tag == IROP_TAG_STACKOFF && q->op != TCCIR_OP_ASSIGN &&
            q->op != TCCIR_OP_FUNCPARAMVAL &&
            irop_get_btype(op) == IROP_BTYPE_INT32) {
          int32_t svr = irop_get_vreg(op);
          if (svr < 0 || TCCIR_DECODE_VREG_TYPE(svr) != TCCIR_VREG_TYPE_VAR) {
            int op_btype = irop_get_btype(op);
            int sk = sstore_find(st, irop_get_stack_offset(op));
            if (sk >= 0 && st->sstores[sk].btype == op_btype &&
                st->sstores[sk].base_var == -1 && sstore_value_forwardable(&st->sstores[sk])) {
              SStoreEntry *se = &st->sstores[sk];
              IROperand new_op;
              if (se->stored_vr >= 0) {
                new_op = irop_make_vreg(se->stored_vr, op_btype);
                IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, se->stored_vr);
                if (rvi)
                  ssa_opt_add_use_instr(rvi, i);
              } else {
                new_op = se->stored_imm;
              }
              /* src2 may carry a fused barrel shift (dest = src1 OP (src2
               * SHIFT #n)); substituting an immediate would fold the
               * UN-shifted value (same bail as const_prop_tmp). */
              if (side == 1 && irop_is_immediate(new_op) &&
                  tcc_ir_barrel_shift_at(ir, q))
                continue;
              if (side == 0)
                tcc_ir_set_src1(ir, i, new_op);
              else
                tcc_ir_set_src2(ir, i, new_op);
              rewrites++;
            }
          }
          continue;
        }
        if (!op.is_lval || irop_is_llocal(op) || irop_is_local(op) || op.is_complex)
          continue;
        if (op.tag != IROP_TAG_VREG)
          continue;
        int32_t pvr = irop_get_vreg(op);
        if (pvr < 0)
          continue;
        int op_btype = irop_get_btype(op);
        if (q->op == TCCIR_OP_FUNCPARAMVAL && op_btype != IROP_BTYPE_INT32)
          continue;
        IROperand new_op;
        int have_new = 0;
        if (TCCIR_DECODE_VREG_TYPE(pvr) == TCCIR_VREG_TYPE_TEMP) {
          int tk = tvstore_find(st, pvr, op_btype);
          if (tk >= 0) {
            TVStoreEntry *te = &st->tvstores[tk];
            if (te->stored_vr >= 0) {
              new_op = irop_make_vreg(te->stored_vr, op_btype);
              new_op.is_unsigned = op.is_unsigned;
              IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, te->stored_vr);
              if (rvi)
                ssa_opt_add_use_instr(rvi, i);
            } else {
              new_op = te->stored_imm;
            }
            have_new = 1;
          }
          /* deref resolving to a tracked stack/&VAR slot imm: forward it (flat addrof_var_fwd shape); imm only — a forwarded TEMP extends live ranges into spills */
          if (!have_new && !ctx->no_stack_fwd) {
            int32_t lcse_base = -1;
            int lcse_off = ssa_opt_resolve_lea_stackloc_ex(ctx, pvr, &lcse_base);
            if (lcse_off != INT_MIN) {
              int sk = sstore_find(st, lcse_off);
              if (sk >= 0 && st->sstores[sk].btype == op_btype &&
                  st->sstores[sk].base_var == lcse_base &&
                  st->sstores[sk].stored_vr < 0) {
                new_op = st->sstores[sk].stored_imm;
                have_new = 1;
              }
            }
          }
        }
        /* no forwardable store: reuse an earlier canonical (base, offset) load; skip ASSIGN (main deref-CSE path retracks its dest) */
        if (!have_new && q->op != TCCIR_OP_ASSIGN && st->ilcount > 0) {
          int32_t cb = -1, co = 0;
          if (!ssa_opt_resolve_temp_to_base_off(ctx, pvr, &cb, &co) || cb < 0) {
            cb = pvr;
            co = 0;
          }
          if (cb == pvr || lcse_base_stable(dc, cb)) {
            int fk = iload_find(st, cb, co, -1, 0, op_btype, lcse_sx(op));
            if (fk >= 0) {
              new_op = irop_make_vreg(st->iloads[fk].result_vr, op_btype);
              /* the operand's own signedness decides how a CVT_ITOF / compare reads it; the earlier load may be the other one */
              new_op.is_unsigned = op.is_unsigned;
              IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, st->iloads[fk].result_vr);
              if (rvi)
                ssa_opt_add_use_instr(rvi, i);
              have_new = 1;
            }
          }
        }
        if (!have_new)
          continue;
        /* Same barrel-shift bail as above: an immediate in an annotated src2
         * would be folded/encoded un-shifted. */
        if (side == 1 && irop_is_immediate(new_op) &&
            tcc_ir_barrel_shift_at(ir, q))
          continue;
        if (side == 0)
          tcc_ir_set_src1(ir, i, new_op);
        else
          tcc_ir_set_src2(ir, i, new_op);
        IRSSAVregInfo *pvi = ssa_opt_vinfo(ctx, pvr);
        if (pvi)
          ssa_opt_remove_use_instr(pvi, i);
        rewrites++;
      }
      if (rewrites > 0)
        changes += rewrites;
    }

    if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED) {
      IROperand dest = tcc_ir_op_get_dest(ir, q);

      /* kill aliasing iload entries before the store handlers nuke all state; STACKOFF/VAR/local dests don't alias global/heap */
      if (st->ilcount > 0) {
        int store_aliases_globals = 1;
        if (dest.tag == IROP_TAG_STACKOFF)
          store_aliases_globals = 0;
        else if (irop_is_local(dest))
          store_aliases_globals = 0;
        else if (!dest.is_lval && q->op == TCCIR_OP_STORE) {
          int32_t dvr = irop_get_vreg(dest);
          if (dvr >= 0 && TCCIR_DECODE_VREG_TYPE(dvr) == TCCIR_VREG_TYPE_VAR)
            store_aliases_globals = 0;
        }

        if (store_aliases_globals) {
          int32_t store_base_vr = irop_get_vreg(dest);
          int store_btype = q->op == TCCIR_OP_STORE_INDEXED ? irop_get_btype(tcc_ir_op_get_src1(ir, q))
                                                            : irop_get_btype(dest);
          int size = slot_btype_bytes(store_btype);
          int store_lo = 0, store_hi = size;
          int can_check = 0;
          int store_to_stack = 0;

          if (dest.tag == IROP_TAG_VREG && store_base_vr >= 0 &&
              TCCIR_DECODE_VREG_TYPE(store_base_vr) == TCCIR_VREG_TYPE_TEMP) {
            if (q->op == TCCIR_OP_STORE && dest.is_lval) {
              can_check = 1;
            } else if (q->op == TCCIR_OP_STORE_INDEXED) {
              IROperand sc = tcc_ir_op_get_scale(ir, q);
              if (tcc_ir_op_src2_is_imm(ir, q) && irop_is_immediate(sc)) {
                int io = (int)tcc_ir_op_src2_imm32(ir, q) * (1 << irop_get_imm32(sc));
                store_lo = io;
                store_hi = io + size;
                can_check = 1;
              }
            }
            /* base TEMP resolving to a local stack address can't alias PARAM/VAR-pointer or non-stack-TEMP loads */
            if (can_check && ssa_opt_resolve_lea_stackloc(ctx, store_base_vr) != INT_MIN)
              store_to_stack = 1;
          }

          int store_nonptr = irop_access_alias_ptr(dest);
          if (store_to_stack)
            iload_kill_for_stack_store(ctx, st, store_base_vr, store_lo, store_hi);
          else if (can_check)
            iload_kill_for_store(st, store_base_vr, store_lo, store_hi, (LcseDefCounts *)dc, store_nonptr);
          else if (dc->yf && dest.tag == IROP_TAG_VREG && store_base_vr >= 0 &&
                   (dest.is_lval || q->op == TCCIR_OP_STORE_INDEXED))
            iload_keep_apart(st, store_base_vr, (LcseDefCounts *)dc, store_nonptr); /* -fyasc-facts */
          else
            iload_kill_unplaced(st, store_nonptr);
        }
      }

      /* forward a tracked stack store into a stack-loadable src; apply before tracking (which may invalidate the offset) */
      if (q->op == TCCIR_OP_STORE && !ctx->no_stack_fwd) {
        IROperand src = tcc_ir_op_get_src1(ir, q);
        if (src.is_lval && !irop_is_sym(src) && !irop_is_immediate(src)) {
          int load_off = INT_MIN;
          int load_btype = irop_get_btype(src);
          int32_t load_base = -1;
          if (src.tag == IROP_TAG_STACKOFF) {
            int32_t svr = irop_get_vreg(src);
            if (svr < 0 || TCCIR_DECODE_VREG_TYPE(svr) != TCCIR_VREG_TYPE_VAR)
              load_off = irop_get_stack_offset(src);
          } else if (src.tag == IROP_TAG_VREG && !irop_is_local(src)) {
            int32_t pvr = irop_get_vreg(src);
            load_off = ssa_opt_resolve_lea_stackloc_ex(ctx, pvr, &load_base);
          }
          if (load_off != INT_MIN) {
            int sk = sstore_find(st, load_off);
            if (sk >= 0 && st->sstores[sk].btype == load_btype &&
                st->sstores[sk].base_var == load_base) {
              SStoreEntry *se = &st->sstores[sk];
              if (se->stored_vr < 0) {
                /* drop the pointer's use record: a stale entry corrupts its use-list (ptr fuzz seed 7226) */
                if (src.tag == IROP_TAG_VREG) {
                  IRSSAVregInfo *pvi = ssa_opt_vinfo(ctx, irop_get_vreg(src));
                  if (pvi)
                    ssa_opt_remove_use_instr(pvi, i);
                }
                tcc_ir_set_src1(ir, i, se->stored_imm);
                changes++;
              }
            }
          }
        }
      }

      /* track StackLoc stores; record slot width so narrower subfield loads don't reuse wider values */
      if (dest.tag == IROP_TAG_STACKOFF) {
        /* a real stack write may alias any tvstore pointer (tracked only when not stack-resolved); drop them (ptr fuzz seed 8507) */
        if (dest.is_lval || q->op == TCCIR_OP_STORE_INDEXED)
          st->tvcount = 0;
        /* a direct stack write may alias frame-pointing iloads skipped above; runs before the no_stack_fwd gate (correctness) */
        if (st->ilcount > 0 && dest.is_lval && irop_is_local(dest) &&
            q->op == TCCIR_OP_STORE) {
          /* real slot: vreg -1 (offset is identity); named local: VAR vreg + placeholder offset */
          int off_exact = (irop_get_vreg(dest) < 0);
          iload_kill_for_direct_stack_store(ctx, st, irop_get_stack_offset(dest),
                                            slot_btype_bytes(irop_get_btype(dest)),
                                            off_exact);
        }
        IROperand src = tcc_ir_op_get_src1(ir, q);
        int32_t svr = irop_get_vreg(src);
        /* direct stack stores are StackLoc lvalues; non-lvalue STACKOFF operands are addresses, not writes */
        if (!ctx->no_stack_fwd && irop_is_local(dest) && dest.is_lval && !irop_is_llocal(dest)) {
          int store_btype = q->op == TCCIR_OP_STORE_INDEXED ? irop_get_btype(tcc_ir_op_get_src1(ir, q))
                                                            : irop_get_btype(dest);
          /* dest vreg -1 = real slot (offset is identity); else VAR vreg = named local (placeholder offset) */
          int32_t dest_base = irop_get_vreg(dest);
          /* `StackLoc <- *T` (a fused memory copy) stores what T points at, not
           * T: only a plain value source is the slot's new contents -- as the
           * vslot/tvstore/gstore trackers already require. */
          if (svr >= 0 && src.tag == IROP_TAG_VREG && !src.is_lval &&
              TCCIR_DECODE_VREG_TYPE(svr) == TCCIR_VREG_TYPE_TEMP)
            sstore_track_vr(st, irop_get_stack_offset(dest), store_btype, svr, dest_base);
          else if (irop_is_immediate(src))
            sstore_track_imm(st, irop_get_stack_offset(dest), store_btype, src, dest_base);
          else {
            int off = irop_get_stack_offset(dest);
            sstore_invalidate_overlap(st, off, store_btype);
            sstore_remove_offset(st, off);
          }
        } else if (q->op == TCCIR_OP_STORE_INDEXED) {
          /* indexed stack write: const index invalidates the exact slot, runtime index drops all stack/iload forwarding (fuzz seed 2657) */
          IROperand sc = tcc_ir_op_get_scale(ir, q);
          if (tcc_ir_op_src2_is_imm(ir, q) && irop_is_immediate(sc)) {
            int off = irop_get_stack_offset(dest) +
                      (int)tcc_ir_op_src2_imm32(ir, q) * (1 << irop_get_imm32(sc));
            sstore_invalidate_overlap(st, off, irop_get_btype(dest));
            sstore_remove_offset(st, off);
            st->ilcount = 0;
          } else {
            st->scount = 0;
            st->ilcount = 0;
            if (!lcse_is_disp(ctx, tcc_ir_op_get_src2(ir, q), 4)) {
              st->count = 0;
              st->gscount = 0;
            }
          }
        } else {
          int off = irop_get_stack_offset(dest);
          int k = sstore_find(st, off);
          if (k >= 0)
            st->sstores[k] = st->sstores[--st->scount];
        }
        continue;
      }

      /* TEMP-DEREF stack store `*T = val` resolving to LEA(StackLoc[N]): STORE wraps dest in is_lval, STORE_INDEXED carries base as non-lval pointer */
      int store_dest_is_temp_indir =
          (dest.tag == IROP_TAG_VREG && !irop_is_local(dest) &&
           ((q->op == TCCIR_OP_STORE && dest.is_lval) ||
            q->op == TCCIR_OP_STORE_INDEXED));
      if (store_dest_is_temp_indir) {
        int32_t store_base = -1;
        int eff_off = ssa_opt_indirect_stack_offset_ex(ctx, q, SSA_OPT_INDIRECT_DEST, &store_base);
        if (eff_off != INT_MIN) {
          if (!ctx->no_stack_fwd) {
            IROperand src = tcc_ir_op_get_src1(ir, q);
            /* A STORE_INDEXED writes through the address in dest: the stored
             * value's type gives the store width, as codegen's STRB/STRH/STR
             * selection and byte_store_merge take it; dest's type is the fused
             * address's, always a word.  Tracking a byte store as a word let a
             * wider read be answered with the byte
             * (bug_load_cse_wide_after_byte_store). */
            int store_btype = q->op == TCCIR_OP_STORE_INDEXED ? irop_get_btype(src)
                                                               : irop_get_btype(dest);
            int32_t svr = irop_get_vreg(src);
            /* Plain value sources only, as above: `*T <- *U` stores *U. */
            if (svr >= 0 && src.tag == IROP_TAG_VREG && !src.is_lval &&
                TCCIR_DECODE_VREG_TYPE(svr) == TCCIR_VREG_TYPE_TEMP)
              sstore_track_vr(st, eff_off, store_btype, svr, store_base);
            else if (irop_is_immediate(src))
              sstore_track_imm(st, eff_off, store_btype, src, store_base);
            else {
              /* opaque value: the slot changes over the store's width, so drop
               * every entry overlapping it, as the StackLoc branch does */
              sstore_invalidate_overlap(st, eff_off, store_btype);
              sstore_remove_offset(st, eff_off);
            }
          }
          continue;
        }
        /* unresolved TEMP-DEREF store: track by TEMP vreg (SSA single-def); STORE + word-aligned only; invalidate other state, keep this entry */
        if (q->op == TCCIR_OP_STORE) {
          int store_btype = q->op == TCCIR_OP_STORE_INDEXED ? irop_get_btype(tcc_ir_op_get_src1(ir, q))
                                                            : irop_get_btype(dest);
          int width_safe_tv = (store_btype == IROP_BTYPE_INT32 ||
                               store_btype == IROP_BTYPE_INT64 ||
                               store_btype == IROP_BTYPE_FLOAT32 ||
                               store_btype == IROP_BTYPE_FLOAT64 ||
                               store_btype == IROP_BTYPE_FUNC);
          int32_t ptr_vr = irop_get_vreg(dest);
          if (width_safe_tv && ptr_vr >= 0 &&
              TCCIR_DECODE_VREG_TYPE(ptr_vr) == TCCIR_VREG_TYPE_TEMP) {
            IROperand src = tcc_ir_op_get_src1(ir, q);
            int32_t svr = irop_get_vreg(src);
            int tracked = 0;
            if (irop_is_immediate(src)) {
              tvstore_track_imm(st, ptr_vr, store_btype, src);
              tracked = 1;
            } else if (svr >= 0 &&
                       TCCIR_DECODE_VREG_TYPE(svr) == TCCIR_VREG_TYPE_TEMP &&
                       src.tag == IROP_TAG_VREG && !src.is_lval) {
              tvstore_track_vr(st, ptr_vr, store_btype, svr);
              tracked = 1;
            }
            if (tracked) {
              /* unknown pointer may alias any tracked address: drop other tvstores, global CSE/stores, and stack stores */
              for (int kk = 0; kk < st->tvcount; kk++) {
                if (st->tvstores[kk].ptr_vr != ptr_vr ||
                    st->tvstores[kk].btype != store_btype) {
                  st->tvstores[kk] = st->tvstores[--st->tvcount];
                  kk--;
                }
              }
              Sym *isym = lcse_indexed_store_sym(ctx, q);
              if (isym) {
                /* `G[i].f = v` through a computed pointer: only G changes */
                for (int k = 0; k < st->count; k++)
                  if (sym_may_same_object(st->entries[k].sym, isym))
                    st->entries[k--] = st->entries[--st->count];
                gstore_remove_sym(st, isym);
                continue;
              }
              st->count = 0;
              st->scount = 0;
              st->gscount = 0;
              continue;
            }
          }
        }
        /* unresolved indirect TEMP-DEREF store: fall through to the kill-all logic below */
      }

      if (irop_is_local(dest)) {
        continue;
      }

      /* direct VAR/TEMP non-lval STORE is a value copy, not a memory write: forget dest-keyed tracking, keep the rest; gated to STORE so indexed/postinc real writes fall through to kill-all */
      if (!dest.is_lval && q->op == TCCIR_OP_STORE) {
        int32_t dvr = irop_get_vreg(dest);
        int dtype = (dvr >= 0) ? TCCIR_DECODE_VREG_TYPE(dvr) : -1;
        if (dtype == TCCIR_VREG_TYPE_VAR || dtype == TCCIR_VREG_TYPE_TEMP) {
          if (dvr >= 0) {
            gload_remove_vr(st, dvr);
            sstore_remove_vr(st, dvr);
            gstore_remove_vr(st, dvr);
            tvstore_remove_vr(st, dvr);
            iload_remove_vr(st, dvr);
            vslot_remove_stored_vr(st, dvr);
            ptr_state_kill_for_addrtaken_def(ir, st, dvr);
            if (dtype == TCCIR_VREG_TYPE_VAR) {
              sstore_remove_base_var(st, dvr);
              vslot_remove_var(st, dvr);
            }
          }
          continue;
        }
      }

      if (irop_is_sym(dest) && dest.is_lval) {
        /* an unresolved tvstore pointer may name this very global; a direct sym store must drop them */
        st->tvcount = 0;
        IRPoolSymref *sref = irop_get_symref_ex(ir, dest);
        if (sref && sref->sym) {
          for (int k = 0; k < st->count; k++) {
            if (sym_may_same_object(st->entries[k].sym, sref->sym)) {
              st->entries[k] = st->entries[--st->count];
              k--;
            }
          }
          /* track store for same-address LOAD forwarding; STORE only; skip sub-word (LDRB/LDRH re-extends the truncation), see pr78477 */
          int store_btype_chk = irop_get_btype(dest);
          int width_safe = (store_btype_chk == IROP_BTYPE_INT32 ||
                            store_btype_chk == IROP_BTYPE_INT64 ||
                            store_btype_chk == IROP_BTYPE_FLOAT32 ||
                            store_btype_chk == IROP_BTYPE_FLOAT64 ||
                            store_btype_chk == IROP_BTYPE_FUNC);
          if (q->op == TCCIR_OP_STORE && !(sref->sym->type.t & VT_VOLATILE) && width_safe) {
            int store_btype = store_btype_chk;
            IROperand sval = tcc_ir_op_get_src1(ir, q);
            int32_t svr = irop_get_vreg(sval);
            if (irop_is_immediate(sval)) {
              gstore_track_imm(st, sref->sym, sref->addend, store_btype, sval);
            } else if (svr >= 0 && sval.tag == IROP_TAG_VREG && !sval.is_lval &&
                       TCCIR_DECODE_VREG_TYPE(svr) == TCCIR_VREG_TYPE_PARAM && lcse_base_stable(dc, svr)) {
              /* a parameter never redefined holds one value for the whole body
               * (lout's `zz_hold = x; ... zz_hold->type`) */
              gstore_track_vr(st, sref->sym, sref->addend, store_btype, svr);
            } else if (svr >= 0 && TCCIR_DECODE_VREG_TYPE(svr) == TCCIR_VREG_TYPE_TEMP &&
                       sval.tag == IROP_TAG_VREG && !sval.is_lval) {
              /* stored vreg defined by `ASSIGN #imm`: track the imm (folds downstream; cprop/fold refuse cross-block vreg resolution) */
              IRSSAVregInfo *svi = ssa_opt_vinfo(ctx, svr);
              IROperand dimm = IROP_NONE;
              int have_imm = 0;
              if (svi && svi->def_count == 1 && svi->def_instr >= 0) {
                IRQuadCompact *dq = &ir->compact_instructions[svi->def_instr];
                if (dq->op == TCCIR_OP_ASSIGN) {
                  IROperand dsrc = tcc_ir_op_get_src1(ir, dq);
                  if (irop_is_immediate(dsrc) && !dsrc.is_lval &&
                      irop_get_btype(dsrc) == store_btype) {
                    dimm = dsrc;
                    have_imm = 1;
                  }
                }
              }
              if (have_imm)
                gstore_track_imm(st, sref->sym, sref->addend, store_btype, dimm);
              else
                gstore_track_vr(st, sref->sym, sref->addend, store_btype, svr);
            } else {
              gstore_invalidate_overlap(st, sref->sym, sref->addend, store_btype);
            }
          } else if (q->op == TCCIR_OP_STORE && !width_safe) {
            /* sub-word store: don't forward; invalidate a stale wider entry */
            gstore_invalidate_overlap(st, sref->sym, sref->addend, store_btype_chk);
          } else if (q->op == TCCIR_OP_STORE_INDEXED) {
            gstore_remove_sym(st, sref->sym);
          }
        }
      } else if (lcse_indexed_store_sym(ctx, q)) {
        /* `G[i] = v`: only G's facts go (dijkstra's rgnNodes[i].iDist store
         * used to make it reload its global loop counter) */
        Sym *isym = lcse_indexed_store_sym(ctx, q);
        for (int k = 0; k < st->count; k++)
          if (sym_may_same_object(st->entries[k].sym, isym))
            st->entries[k--] = st->entries[--st->count];
        gstore_remove_sym(st, isym);
        st->tvcount = 0;
      } else {
        st->count = 0;
        st->scount = 0;
        st->gscount = 0;
        st->tvcount = 0;
        /* -fyasc-facts: a store through a parameter or variable keeps the
           loads an exclusive parameter keeps apart from it */
        if (dc->yf && dest.tag == IROP_TAG_VREG && (dest.is_lval || q->op == TCCIR_OP_STORE_INDEXED))
          iload_keep_apart(st, irop_get_vreg(dest), (LcseDefCounts *)dc, irop_access_alias_ptr(dest));
        else
          iload_kill_unplaced(st, irop_access_alias_ptr(dest));
        if (q->op == TCCIR_OP_STORE_INDEXED)
          iload_track_stored(ctx, st, q, dc);
      }
      continue;
    }

    if (irop_config[q->op].has_dest && q->op != TCCIR_OP_STORE &&
        q->op != TCCIR_OP_STORE_INDEXED && q->op != TCCIR_OP_STORE_POSTINC) {
      IROperand qdest = tcc_ir_op_get_dest(ir, q);
      /* non-STORE write through a TEMP pointer `*T <- ...`: pointee unknown, kill all */
      if (qdest.is_lval && !irop_is_local(qdest) && !irop_is_sym(qdest) &&
          qdest.tag == IROP_TAG_VREG) {
        int32_t qpvr = irop_get_vreg(qdest);
        if (qpvr >= 0 && TCCIR_DECODE_VREG_TYPE(qpvr) == TCCIR_VREG_TYPE_TEMP) {
          st->count = 0;
          st->scount = 0;
          st->gscount = 0;
          st->tvcount = 0;
          iload_kill_unplaced(st, irop_access_alias_ptr(qdest));
          /* vslot survives: a non-address-taken local can't be the pointee of an arbitrary `*T` write */
          continue;
        }
      }
      /* slot-form ASSIGN imm write: same memory semantics as the STORE-branch StackLoc tracker (addrof_var_fwd seed shape); imm only — a forwarded TEMP extends live ranges into spills */
      if (qdest.tag == IROP_TAG_STACKOFF && irop_is_local(qdest)) {
        int tracked_slot = 0;
        if (!ctx->no_stack_fwd && q->op == TCCIR_OP_ASSIGN && qdest.is_lval &&
            !irop_is_llocal(qdest)) {
          IROperand asrc = tcc_ir_op_get_src1(ir, q);
          if (irop_is_immediate(asrc) && !asrc.is_lval) {
            sstore_track_imm(st, irop_get_stack_offset(qdest), irop_get_btype(qdest),
                             asrc, irop_get_vreg(qdest));
            tracked_slot = 1;
          }
        }
        if (!tracked_slot)
        {
          int qoff = irop_get_stack_offset(qdest);
          int qbt = irop_get_btype(qdest);
          int qsz = slot_btype_bytes(qbt);
          sstore_invalidate_overlap(st, qoff, qbt);
          sstore_remove_offset(st, qoff);
          iload_kill_for_direct_stack_store(ctx, st, qoff, qsz, 1);
        }
      }
      int32_t qdvr = irop_get_vreg(qdest);
      if (qdvr >= 0 && TCCIR_DECODE_VREG_TYPE(qdvr) == TCCIR_VREG_TYPE_VAR &&
          qdest.tag != IROP_TAG_STACKOFF)
        st->scount = 0;
      if (qdvr >= 0) {
        gload_remove_vr(st, qdvr);
        sstore_remove_vr(st, qdvr);
        gstore_remove_vr(st, qdvr);
        tvstore_remove_vr(st, qdvr);
        iload_remove_vr(st, qdvr);
        vslot_remove_stored_vr(st, qdvr);
        ptr_state_kill_for_addrtaken_def(ir, st, qdvr);
        /* `V <- value` ASSIGN forwards to dominated reads; any other write to V just kills the entry */
        if (TCCIR_DECODE_VREG_TYPE(qdvr) == TCCIR_VREG_TYPE_VAR) {
          vslot_remove_var(st, qdvr);
        }
      }
    }

    /* LOAD_INDEXED CSE: dedupe `T_dest = *(base + (idx << #scale))`.  The index
     * may be constant or a single-def TEMP; the base may be a vreg or a direct
     * frame slot. */
    if (q->op == TCCIR_OP_LOAD_INDEXED) {
      IROperand idx_dest = tcc_ir_op_get_dest(ir, q);
      IROperand idx_base = tcc_ir_op_get_src1(ir, q);
      IROperand idx_idx = tcc_ir_op_get_src2(ir, q);
      IROperand idx_sc = tcc_ir_op_get_scale(ir, q);

      int32_t il_dest_vr = irop_get_vreg(idx_dest);
      int32_t il_base_vr = irop_get_vreg(idx_base);
      if (il_dest_vr < 0 || TCCIR_DECODE_VREG_TYPE(il_dest_vr) != TCCIR_VREG_TYPE_TEMP)
        continue;
      /* A volatile load must be neither replaced by an earlier value nor
       * recorded as one: the fusion passes transfer the access mark from the
       * deref operand onto the base (irop_carry_access_marks). */
      if (tcc_ir_access_is_volatile(ir, idx_base))
        continue;
      /* A direct `Addr[StackLoc[n]]` base -- what indexing a local array lowers
       * to -- has no vreg, so key it by the frame offset instead.  It is a
       * constant address for the life of the frame, hence at least as stable
       * as any vreg base. */
      int il_base_is_stack = 0;
      int32_t il_base_off = 0;
      if (idx_base.tag == IROP_TAG_STACKOFF && il_base_vr < 0 &&
          irop_is_local(idx_base) && !irop_is_llocal(idx_base)) {
        il_base_is_stack = 1;
        il_base_off = irop_get_stack_offset(idx_base);
        il_base_vr = -1;
      } else {
        if (il_base_vr < 0)
          continue;
        /* zero-hop base read: any TEMP/VAR base is version-safe; PARAM needs zero textual defs (LcseDefCounts) */
        int il_base_type = TCCIR_DECODE_VREG_TYPE(il_base_vr);
        if (il_base_type == TCCIR_VREG_TYPE_PARAM) {
          if (!lcse_base_stable(dc, il_base_vr))
            continue;
        } else if (il_base_type != TCCIR_VREG_TYPE_TEMP &&
                   il_base_type != TCCIR_VREG_TYPE_VAR)
          continue;
      }
      if (idx_base.is_lval)
        continue;
      if (!irop_is_immediate(idx_sc))
        continue;
      /* The index may also be a runtime value.  Restricted to a TEMP with a
       * single total definition: that makes the vreg identity a value identity,
       * so two loads naming the same index TEMP address the same element -- and
       * a VAR or PARAM index would need the version reasoning lcse_base_stable
       * does for bases.  ssa_opt_def_total, not def_count: a phi def plus an
       * in-place redef reports def_count == 1 and is NOT single-valued. */
      int32_t il_idx_vr = -1;
      if (!irop_is_immediate(idx_idx)) {
        il_idx_vr = irop_get_vreg(idx_idx);
        if (il_idx_vr < 0 || TCCIR_DECODE_VREG_TYPE(il_idx_vr) != TCCIR_VREG_TYPE_TEMP)
          continue;
        if (idx_idx.is_lval || irop_is_local(idx_idx) || irop_is_llocal(idx_idx))
          continue;
        if (ssa_opt_def_total(ssa_opt_vinfo(ctx, il_idx_vr)) != 1)
          continue;
      }

      int32_t il_idx = (il_idx_vr < 0) ? irop_get_imm32(idx_idx) : 0;
      int il_scale = irop_get_imm32(idx_sc);
      int il_btype = irop_get_btype(idx_dest);
      int il_sx = lcse_sx(idx_dest);
      int il_ptr_obj = irop_access_alias_ptr(idx_base);

      /* forward a tracked stack store into a LOAD_INDEXED whose base resolves to LEA(StackLoc[N]) (scale-0 byte-offset form; helper enforces scale==0, const idx) */
      if (!ctx->no_stack_fwd) {
        int32_t load_base = -1;
        int eff_off = ssa_opt_indirect_stack_offset_ex(ctx, q, SSA_OPT_INDIRECT_SRC1, &load_base);
        if (eff_off != INT_MIN) {
          int sk = sstore_find(st, eff_off);
          if (sk >= 0 && st->sstores[sk].btype == il_btype &&
              st->sstores[sk].base_var == load_base && sstore_value_forwardable(&st->sstores[sk])) {
            SStoreEntry *se = &st->sstores[sk];
            IROperand new_src;
            if (se->stored_vr >= 0) {
              new_src = irop_make_vreg(se->stored_vr, il_btype);
              IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, se->stored_vr);
              if (rvi)
                ssa_opt_add_use_instr(rvi, i);
            } else {
              new_src = se->stored_imm;
            }
            IRSSAVregInfo *bvi = ssa_opt_vinfo(ctx, il_base_vr);
            if (bvi)
              ssa_opt_remove_use_instr(bvi, i);
            q->op = TCCIR_OP_ASSIGN;
            tcc_ir_set_src1(ir, i, new_src);
            tcc_ir_set_src2_none(ir, i);
            changes++;
            continue;
          }
        }
      }

      int found = iload_find_ex(st, il_base_vr, il_base_is_stack, il_base_off,
                                il_idx, il_idx_vr, il_scale, il_btype, il_sx);
      if (found >= 0) {
        int32_t earlier_vr = st->iloads[found].result_vr;
        IROperand new_src = irop_make_vreg(earlier_vr, il_btype);

        IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, earlier_vr);
        if (rvi)
          ssa_opt_add_use_instr(rvi, i);

        if (il_base_vr >= 0) {
          IRSSAVregInfo *bvi = ssa_opt_vinfo(ctx, il_base_vr);
          if (bvi)
            ssa_opt_remove_use_instr(bvi, i);
        }

        if (il_idx_vr >= 0) {
          IRSSAVregInfo *ivi = ssa_opt_vinfo(ctx, il_idx_vr);
          if (ivi)
            ssa_opt_remove_use_instr(ivi, i);
        }
        q->op = TCCIR_OP_ASSIGN;
        tcc_ir_set_src1(ir, i, new_src);
        tcc_ir_set_src2_none(ir, i);
        iload_track_ex(st, il_base_vr, il_base_is_stack, il_base_off, il_idx,
                       il_idx_vr, il_scale, il_btype, il_sx, il_dest_vr,
                       il_ptr_obj && st->iloads[found].ptr_obj);
        changes++;
        continue;
      }
      iload_track_ex(st, il_base_vr, il_base_is_stack, il_base_off, il_idx,
                     il_idx_vr, il_scale, il_btype, il_sx, il_dest_vr, il_ptr_obj);
      continue;
    }

    if (q->op != TCCIR_OP_LOAD && q->op != TCCIR_OP_ASSIGN)
      continue;

    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    /* ASSIGN with a pointer-deref source is a load in disguise: route through the LOAD paths */
    if (q->op == TCCIR_OP_ASSIGN &&
        !(src1.is_lval && !irop_is_sym(src1) && !irop_is_local(src1) && !irop_is_llocal(src1) &&
          src1.tag == IROP_TAG_VREG))
      continue;
    int32_t dest_vr = tcc_ir_op_dest_vreg(ir, q);
    if (dest_vr < 0 || TCCIR_DECODE_VREG_TYPE(dest_vr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    if (tcc_ir_op_dest_is_lval(ir, q))
      continue;
    int dest_btype = tcc_ir_op_dest_btype(ir, q);
    if (q->op == TCCIR_OP_ASSIGN && irop_get_btype(src1) != dest_btype)
      continue;
    /* Key every lookup below on what is READ (lcse_sx), not on the dest. */
    int acc_btype = irop_get_btype(src1);
    int acc_sx = lcse_sx(src1);
    if (acc_btype != dest_btype && (lcse_btype_wide(acc_btype) || lcse_btype_wide(dest_btype)))
      continue;

    /* A volatile read has to happen every time: no store-forwarding into it,
     * and it is not a value later reads may reuse. */
    if (tcc_ir_access_is_volatile(ir, src1))
      continue;

    /* forward LOAD `T_vreg_DEREF` from a recent STORE through the same T_vreg */
    if (src1.is_lval && !irop_is_sym(src1) && !irop_is_local(src1) && !irop_is_llocal(src1) &&
        src1.tag == IROP_TAG_VREG) {
      int32_t ptr_vr_l = irop_get_vreg(src1);
      if (ptr_vr_l >= 0 && TCCIR_DECODE_VREG_TYPE(ptr_vr_l) == TCCIR_VREG_TYPE_TEMP) {
        int tk = tvstore_find(st, ptr_vr_l, acc_btype);
        if (tk >= 0) {
          TVStoreEntry *te = &st->tvstores[tk];
          IROperand new_src;
          if (te->stored_vr >= 0) {
            new_src = irop_make_vreg(te->stored_vr, dest_btype);
            IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, te->stored_vr);
            if (rvi)
              ssa_opt_add_use_instr(rvi, i);
          } else {
            new_src = te->stored_imm;
          }
          q->op = TCCIR_OP_ASSIGN;
          tcc_ir_set_src1(ir, i, new_src);
          tcc_ir_set_src2_none(ir, i);
          IRSSAVregInfo *pvi = ssa_opt_vinfo(ctx, ptr_vr_l);
          if (pvi)
            ssa_opt_remove_use_instr(pvi, i);
          changes++;
          continue;
        }
      }
    }

    /* TEMP-DEREF LOAD CSE via canonical (base_vr, offset): reuse the iload tracker; btype in the key avoids 32/64-bit collision */
    if (src1.is_lval && !irop_is_sym(src1) && !irop_is_local(src1) && !irop_is_llocal(src1) &&
        src1.tag == IROP_TAG_VREG) {
      int32_t ptr_vr = irop_get_vreg(src1);
      if (ptr_vr >= 0 && !lcse_addrtaken(ir, ptr_vr)) {
        int32_t canon_base = -1, canon_off = 0;
        /* unresolvable pointer def: key by the raw vreg (zero-hop, per-def invalidation keeps it sound) */
        if (!ssa_opt_resolve_temp_to_base_off(ctx, ptr_vr, &canon_base, &canon_off) ||
            canon_base < 0) {
          canon_base = ptr_vr;
          canon_off = 0;
        }
        /* base stability: TEMP single-def; VAR/PARAM need <=1 textual def; zero-hop form reads the current value */
        if (canon_base == ptr_vr || (lcse_base_stable(dc, canon_base) && !lcse_addrtaken(ir, canon_base))) {
          int found = iload_find(st, canon_base, canon_off, -1, 0, acc_btype, acc_sx);
          if (found >= 0) {
            int32_t earlier_vr = st->iloads[found].result_vr;
            IROperand new_src = irop_make_vreg(earlier_vr, dest_btype);
            IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, earlier_vr);
            if (rvi)
              ssa_opt_add_use_instr(rvi, i);
            IRSSAVregInfo *pvi = ssa_opt_vinfo(ctx, ptr_vr);
            if (pvi)
              ssa_opt_remove_use_instr(pvi, i);
            q->op = TCCIR_OP_ASSIGN;
            tcc_ir_set_src1(ir, i, new_src);
            tcc_ir_set_src2_none(ir, i);
            iload_track(st, canon_base, canon_off, -1, 0, acc_btype, acc_sx, dest_vr,
                        irop_access_alias_ptr(src1) && st->iloads[found].ptr_obj);
            changes++;
            continue;
          }
          iload_track(st, canon_base, canon_off, -1, 0, acc_btype, acc_sx, dest_vr,
                      irop_access_alias_ptr(src1));
        }
      }
    }

    /* Stack store-load forwarding */
    if (src1.is_lval && !irop_is_sym(src1)) {
      int stack_off = INT_MIN;
      int32_t load_base = -1;

      /* direct StackLoc load.  A VAR-vreg operand names a local by its VAR
       * and a placeholder offset, keyed as its stores are (base_var). */
      if (src1.tag == IROP_TAG_STACKOFF) {
        int32_t svr = irop_get_vreg(src1);
        if (svr < 0 || TCCIR_DECODE_VREG_TYPE(svr) != TCCIR_VREG_TYPE_VAR)
          stack_off = irop_get_stack_offset(src1);
        else if (irop_is_local(src1) && !irop_is_llocal(src1) && q->op == TCCIR_OP_LOAD && vslot_var_forwardable(ir, svr)) {
          stack_off = irop_get_stack_offset(src1);
          load_base = svr;
        }
      }


      if (stack_off == INT_MIN) {
        int32_t ptr_vr = irop_get_vreg(src1);
        stack_off = ssa_opt_resolve_lea_stackloc_ex(ctx, ptr_vr, &load_base);
      }

      if (stack_off != INT_MIN) {
        int sk = sstore_find(st, stack_off);
        if (sk >= 0) {
          SStoreEntry *se = &st->sstores[sk];
          /* `&VAR` offset is a shared placeholder: the canonical base must match (ptr fuzz seed 67) */
          if (se->base_var != load_base)
            continue;
          if (se->btype != acc_btype) {
            /* a word store read back as its low byte or halfword */
            if (q->op == TCCIR_OP_LOAD && se->btype == IROP_BTYPE_INT32 && se->stored_vr >= 0 &&
                sstore_narrow_reload(ctx, i, q, se->stored_vr, src1))
              changes++;
            continue;
          }
          if (!sstore_value_forwardable(se)) {
            if (q->op == TCCIR_OP_LOAD && sstore_narrow_reload(ctx, i, q, se->stored_vr, src1))
              changes++;
            continue;
          }
          IROperand new_src;
          if (se->stored_vr >= 0) {
            new_src = irop_make_vreg(se->stored_vr, dest_btype);
            IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, se->stored_vr);
            if (rvi)
              ssa_opt_add_use_instr(rvi, i);
          } else {
            new_src = se->stored_imm;
          }
          /* drop this LOAD's use of its old base pointer: a stale use entry corrupts the base's use-list (95_bitfields TEST2 PACKED RMW, -O1) */
          IRSSAVregInfo *pvi = ssa_opt_vinfo(ctx, irop_get_vreg(src1));
          if (pvi)
            ssa_opt_remove_use_instr(pvi, i);
          q->op = TCCIR_OP_ASSIGN;
          tcc_ir_set_src1(ir, i, new_src);
          tcc_ir_set_src2_none(ir, i);
          changes++;
          continue;
        }
      }
    }

    if (!irop_is_sym(src1) || !src1.is_lval)
      continue;

    IRPoolSymref *ref = irop_get_symref_ex(ir, src1);
    if (!ref || !ref->sym)
      continue;
    /* Volatility: the Sym answers only for a whole volatile object, so the
     * operand mark decides for `volatile int a[4]`, a volatile member of a
     * plain struct, and casts (v17/v18 in tests/ir_tests/asm/volatile_access.c). */
    if ((ref->sym->type.t & VT_VOLATILE) || tcc_ir_access_is_volatile(ir, src1))
      continue;

    /* prefer a tracked store over an earlier load: eliminates the LOAD and an immediate folds further */
    int gstore_k = gstore_find(st, ref->sym, ref->addend, acc_btype);
    if (gstore_k >= 0) {
      GStoreEntry *ge = &st->gstores[gstore_k];
      IROperand new_src;
      if (ge->stored_vr >= 0) {
        new_src = irop_make_vreg(ge->stored_vr, dest_btype);
        IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, ge->stored_vr);
        if (rvi)
          ssa_opt_add_use_instr(rvi, i);
      } else {
        new_src = ge->stored_imm;
      }
      q->op = TCCIR_OP_ASSIGN;
      tcc_ir_set_src1(ir, i, new_src);
      tcc_ir_set_src2_none(ir, i);
      gload_track(st, ref->sym, ref->addend, acc_btype, acc_sx, dest_vr);
      changes++;
      continue;
    }

    int found = gload_find(st, ref->sym, ref->addend, acc_btype, acc_sx);

    if (found >= 0) {
      int32_t earlier_vr = st->entries[found].result_vr;
      IROperand new_src = irop_make_vreg(earlier_vr, dest_btype);

      IRSSAVregInfo *rvi = ssa_opt_vinfo(ctx, earlier_vr);
      if (rvi)
        ssa_opt_add_use_instr(rvi, i);

      q->op = TCCIR_OP_ASSIGN;
      tcc_ir_set_src1(ir, i, new_src);
      tcc_ir_set_src2_none(ir, i);
      changes++;
    } else {
      gload_track(st, ref->sym, ref->addend, acc_btype, acc_sx, dest_vr);
    }
  }

  /* walk dom children from this block's END state; st passed by pointer + single-child iterated (not recursed) to stay off the 32 KB target stack */
  if (bb->num_dom_children == 1) {
    b = bb->dom_children[0];
    continue;
  }
  if (bb->num_dom_children == 0)
    break;
  /* multi-way: child[0] on the live state, other children pushed with their own heap snapshots (sibling subtrees are independent) */
  for (int ci = 1; ci < bb->num_dom_children; ci++) {
    if (sp == cap) {
      cap *= 2;
      work = tcc_realloc(work, sizeof *work * cap);
    }
    GLoadState *snap = tcc_malloc(sizeof *snap);
    gload_state_copy(snap, st);
    work[sp].block = bb->dom_children[ci];
    work[sp].state = snap;
    sp++;
  }
  b = bb->dom_children[0];
  continue;
  }

    tcc_free(st);
  }

  tcc_free(work);
  return changes;
}

int ssa_opt_load_cse(IRSSAOptCtx *ctx)
{
  IRCFG *cfg = ctx->cfg;
  if (!cfg || cfg->num_blocks == 0)
    return 0;

  LcseDefCounts dc;
  dc.nvar = ctx->ir->next_local_variable;
  dc.nparam = ctx->ir->next_parameter;
  dc.var_defs = tcc_mallocz(dc.nvar > 0 ? dc.nvar : 1);
  dc.param_defs = tcc_mallocz(dc.nparam > 0 ? dc.nparam : 1);
  lcse_count_defs(ctx->ir, &dc);
  dc.yf = tcc_ir_yf_alias_new(ctx->ir, ctx->ssa);
  dc.yf_hits = 0;

  GLoadState initial;
  initial.count = 0;
  initial.scount = 0;
  initial.gscount = 0;
  initial.tvcount = 0;
  initial.ilcount = 0;
  initial.vscount = 0;
  uint8_t *reachable = ssa_opt_compute_reachable_blocks(ctx);
  int changes = gload_process_block(ctx, &dc, reachable, &initial, 0);
  changes += lcse_linear_narrow_reloads(ctx);
  tcc_free(reachable);
  if (dc.yf)
  {
    if (dc.yf_hits && getenv("TCC_YF_STATS"))
      fprintf(stderr, "yasc-facts: load_cse: %d load%s kept over a store through another pointer in '%s'\n",
              dc.yf_hits, dc.yf_hits == 1 ? "" : "s", funcname ? funcname : "?");
    tcc_ir_yf_alias_delete(dc.yf);
  }
  tcc_free(dc.var_defs);
  tcc_free(dc.param_defs);
  return changes;
}
