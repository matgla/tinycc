/*
 *  TCC IR - SSA Construction and Destruction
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
#include "ssa.h"
#include "memory/dynamic_bitset.h"
#include "memory/vector.h"

TCC_DYNAMIC_BITSET_DEFINE(SSABitset, 256)

static inline int raw_bitset_test(const uint8_t *bits, int pos)
{
  return bits[pos / 8] & (1 << (pos % 8));
}

static inline void raw_bitset_set(uint8_t *bits, int pos)
{
  bits[pos / 8] |= (1 << (pos % 8));
}

/* ============================================================================
 * SSA Construction
 * ============================================================================ */

/* A phi (and the copies that resolve it) must say what the variable's operand was, not just its
 * btype: an x87 long double or a complex is a FLOAT64 whose ldbl/is_complex bits decide how the
 * backend moves it. */
static int ssa_pack_var_btype(IROperand d)
{
  return d.btype | ((int)irop_ldouble_kind(d) << 8) | ((int)d.is_complex << 10) | ((int)d.is_unsigned << 11);
}

static IRPhiNode *ssa_alloc_phi(int32_t orig_vreg, int32_t dest_vreg, int num_preds, int btype)
{
  IRPhiNode *phi = tcc_mallocz(sizeof(IRPhiNode));
  phi->orig_vreg = orig_vreg;
  phi->dest_vreg = dest_vreg;
  phi->num_operands = num_preds;
  phi->cap_operands = num_preds;
  /* var_btype packs the operand's type bits above the btype (ssa_pack_var_btype) */
  phi->btype = btype & 0xFF;
  phi->ldbl = (uint8_t)((btype >> 8) & 3);
  phi->is_complex = (uint8_t)((btype >> 10) & 1);
  phi->is_unsigned = (uint8_t)((btype >> 11) & 1);
  phi->operands = tcc_mallocz(num_preds * sizeof(IRPhiOperand));
  for (int i = 0; i < num_preds; i++) {
    phi->operands[i].vreg = -1;
    phi->operands[i].pred_block = -1;
  }
  return phi;
}

typedef struct {
  uint8_t *def_blocks;
  SSABitset *addrtaken;
  SSABitset *multi_block_def;
  SSABitset *global; /* upward-exposed somewhere: a read may observe a cross-block value */
  SSABitset *nonstore_def; /* has at least one def that is not a slot STORE */
  SSABitset *nonconst_def; /* has a def that is not a covering slot STORE of a plain constant */
  SSABitset *value_def;    /* a def names it as a VALUE (is_lval 0): SRA's field definitions, which have
                            * no memory form -- codegen resolves such a dest as the slot's address -- so
                            * the VAR must be renamed whatever else the rules say */
  SSABitset *off_mixed;    /* some operand names it at an offset other than its own */
  SSABitset *def_outside_entry; /* a definition outside the entry block */
  SSABitset *dom_def;           /* written exactly once, by a definition that dominates every read */
  int sra_lo, sra_hi;   /* the field VARs SRA made for this function (ir->sra_var_lo/hi) */
  int prom_sra;         /* promote SRA's field VARs past the STORE-only rule */
  int prom_single;      /* promote entry-block-only single-def VARs */
  int prom_domdef;      /* promote VARs whose one definition dominates every read (dom_def) */
  int prom_const;       /* promote store-only VARs whose every def stores a constant */
  int *var_btype;
  const uint8_t *store_def_ok; /* per VAR: an INT32 slot STORE covers every read */
  int block_bitset_bytes;
  int num_vars;
} SSAVarInfo;

/* TCC_NO_STORE2ASSIGN: bisection hook that falls the STORE-def path back to the
 * in-place rename (multi-def temp).  Read once — the callers sit in inner loops. */
TCC_DBG_ENV_FLAG(ssa_no_store2assign, "TCC_NO_STORE2ASSIGN")

/* The constant a narrow slot STORE of `c` leaves in a var of dest's type. */
static int32_t ssa_narrow_store_imm(IROperand d, int32_t c)
{
  if (d.btype == IROP_BTYPE_INT8)
    return d.is_unsigned ? (int32_t)(uint8_t)c : (int32_t)(int8_t)c;
  if (d.btype == IROP_BTYPE_INT16)
    return d.is_unsigned ? (int32_t)(uint16_t)c : (int32_t)(int16_t)c;
  return c;
}

/* A var-SLOT STORE covering every read completely redefines the variable:
 * either a plain VALUE (converted to ASSIGN with a fresh SSA name) or a memory
 * LOAD (converted to LOAD with a fresh SSA name).  Phi placement must agree, or
 * a fresh name defined on one arm is lost at the join (wrong code) — hence this
 * single predicate shared by both.  Returns the VAR position, or -1 when the
 * store must stay a real memory write. */
static int ssa_store_slot_def_pos(TCCIRState *ir, IRQuadCompact *q,
                                  const uint8_t *store_def_ok, int num_vars)
{
  if (q->op != TCCIR_OP_STORE || !store_def_ok || ssa_no_store2assign())
    return -1;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  int32_t dvr = irop_get_vreg(d);
  if (dvr < 0 || TCCIR_DECODE_VREG_TYPE(dvr) != TCCIR_VREG_TYPE_VAR)
    return -1;
  IROperand s = tcc_ir_op_get_src1(ir, q);
  int stag = irop_get_tag(s);
  int src_is_load =
      !d.is_complex && !s.is_complex &&
      (s.is_lval || irop_is_local(s)) &&
      (stag == IROP_TAG_VREG || stag == IROP_TAG_STACKOFF ||
       stag == IROP_TAG_SYMREF || stag == IROP_TAG_IMM32);
  int bytes = (d.btype == IROP_BTYPE_INT32 || (!d.is_complex && d.btype == IROP_BTYPE_FLOAT32))
                  ? 4
                  : (d.btype == IROP_BTYPE_INT64 || (!d.is_complex && d.btype == IROP_BTYPE_FLOAT64))
                        ? 8
                        : 0;
  if ((d.btype == IROP_BTYPE_INT8 || d.btype == IROP_BTYPE_INT16) &&
      ((stag == IROP_TAG_IMM32 && !s.is_lval) ||
       (src_is_load && s.btype == d.btype && s.is_unsigned == d.is_unsigned)))
    bytes = d.btype == IROP_BTYPE_INT8 ? 1 : 2;
  if (!irop_is_local(d) || !bytes)
    return -1;
  int pos = TCCIR_DECODE_VREG_POSITION(dvr);
  if (pos >= num_vars || store_def_ok[pos] > bytes)
    return -1;
  if (src_is_load) {
    /* LOAD derives its width from src1 while dest.is_64bit triggers a 64-bit
     * pair load: require matching width/scalarness for 64-bit/float, and
     * INT8/16/32 sources for INT32 so load_mop matches STORE behavior. */
    if (d.btype == IROP_BTYPE_FLOAT32 || d.btype == IROP_BTYPE_FLOAT64 || d.btype == IROP_BTYPE_INT64)
      return s.btype == d.btype ? pos : -1;
    if (d.btype == IROP_BTYPE_INT32)
      return (s.btype == IROP_BTYPE_INT8 || s.btype == IROP_BTYPE_INT16 ||
              s.btype == IROP_BTYPE_INT32)
                 ? pos
                 : -1;
    return pos;
  }
  /* A symbol's ADDRESS (a SYMREF without is_lval) is a constant like an
   * immediate; only an is_lval SYMREF reads the global.  Left a memory write,
   * the address store kept the SRA field VAR's previous def under the same
   * TEMP name, and the zero a compound literal's fill stored first reached the
   * code: `movs r0, #0; ldr r0, =msg` for every Zig panic message slice. */
  int src_is_value = (stag == IROP_TAG_VREG && !s.is_lval &&
                      (bytes == 4 || s.btype == d.btype)) ||
                     (stag == IROP_TAG_IMM32 && bytes == 4) ||
                     (stag == IROP_TAG_I64 && !s.is_lval && bytes == 8) ||
                     (stag == IROP_TAG_SYMREF && !s.is_lval && bytes == 4);
  return src_is_value ? pos : -1;
}

/* LEA/ASM_INPUT/ASM_OUTPUT all prevent SSA promotion of the referenced VAR.
 * ASM: the codegen stores SValues with the original vreg at IR emission time;
 * SSA rename would split those into different temps, leaving stale SValues. */
static int ssa_mark_addrtaken(TCCIRState *ir, IRQuadCompact *q, SSABitset *addrtaken, int num_vars)
{
  int32_t vr = -1;
  if (q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ASM_INPUT) {
    vr = tcc_ir_op_src1_vreg(ir, q);
  } else if (q->op == TCCIR_OP_ASM_OUTPUT) {
    vr = tcc_ir_op_dest_vreg(ir, q);
  } else {
    return 0;
  }
  if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR) {
    int pos = TCCIR_DECODE_VREG_POSITION(vr);
    if (pos < num_vars)
      SSABitset_set(addrtaken, pos);
  }
  return 1;
}

/* IJUMP: CFG cannot represent computed-goto edges, phi placement incomplete.
 * SETJMP: longjmp restores registers to setjmp-time values, losing
 * modifications made between setjmp and longjmp if locals are in regs. */
static int ssa_has_unsupported_ops(TCCIRState *ir)
{
  /* Phi resolution cannot yet place edge-specific copies before a branch inside inline asm. */
  if (ir->func_has_asm_goto)
    return 1;
  for (int i = 0; i < ir->next_instruction_index; i++) {
    TccIrOp op = ir->compact_instructions[i].op;
    if (op == TCCIR_OP_IJUMP || op == TCCIR_OP_SETJMP || op == TCCIR_OP_NL_SETJMP)
      return 1;
  }
  return 0;
}

static int ssa_scan_var_defs(TCCIRState *ir, IRCFG *cfg, SSAVarInfo *info)
{
  int n = ir->next_instruction_index;
  int num_vars = info->num_vars;
  int bitset_bytes = info->block_bitset_bytes;
  dynamic_bitset(SSABitset) has_def = {0};

  if (SSABitset_init(&has_def, num_vars) != 0)
    return -1;

  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;

    /* LEA marks its SOURCE var addrtaken, but its DEST is an ordinary fresh
     * full definition — the rename phase hands it a fresh name through the
     * generic dest path, so phi placement must see the def or a use at the
     * join silently binds to the older name (p = NULL; if (c) p = &x; *p
     * folded the NULL through).  ASM_INPUT has no renameable dest and
     * ASM_OUTPUT's dest is the addrtaken var itself, so both stay skipped. */
    if (ssa_mark_addrtaken(ir, q, info->addrtaken, num_vars) &&
        q->op != TCCIR_OP_LEA)
      continue;

    if (!irop_config[q->op].has_dest)
      continue;
    if (q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC ||
        q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_FUNCPARAMVOID) {
      int32_t svr = irop_get_vreg(tcc_ir_op_get_dest(ir, q));
      if (svr >= 0 && TCCIR_DECODE_VREG_TYPE(svr) == TCCIR_VREG_TYPE_VAR &&
          TCCIR_DECODE_VREG_POSITION(svr) < num_vars)
        SSABitset_set(info->nonconst_def, TCCIR_DECODE_VREG_POSITION(svr));
      continue;
    }
    /* A covering slot STORE is renamed to a fresh name (see
     * ssa_store_slot_def_pos); every other STORE updates the current name in
     * place and must not place a phi. */
    if (q->op == TCCIR_OP_STORE &&
        ssa_store_slot_def_pos(ir, q, info->store_def_ok, num_vars) < 0) {
      int32_t svr = irop_get_vreg(tcc_ir_op_get_dest(ir, q));
      if (svr >= 0 && TCCIR_DECODE_VREG_TYPE(svr) == TCCIR_VREG_TYPE_VAR &&
          TCCIR_DECODE_VREG_POSITION(svr) < num_vars)
        SSABitset_set(info->nonconst_def, TCCIR_DECODE_VREG_POSITION(svr));
      continue;
    }

    IROperand dest = tcc_ir_op_get_dest(ir, q);
    int32_t vr = irop_get_vreg(dest);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR)
      continue;

    int pos = TCCIR_DECODE_VREG_POSITION(vr);
    if (pos >= num_vars)
      continue;

    int blk = cfg->instr_to_block[i];
    if (blk != 0)
      SSABitset_set(info->def_outside_entry, pos);
    uint8_t *def_bits = &info->def_blocks[pos * bitset_bytes];
    if (SSABitset_test(&has_def, pos)) {
      if (!raw_bitset_test(def_bits, blk))
        SSABitset_set(info->multi_block_def, pos);
    }
    SSABitset_set(&has_def, pos);
    raw_bitset_set(def_bits, blk);
    if (q->op != TCCIR_OP_STORE)
      SSABitset_set(info->nonstore_def, pos);
    if (q->op != TCCIR_OP_STORE || !irop_is_plain_imm(tcc_ir_op_get_src1(ir, q)))
      SSABitset_set(info->nonconst_def, pos);
    if (q->op != TCCIR_OP_STORE && !dest.is_lval)
      SSABitset_set(info->value_def, pos);
    if (dest.btype != IROP_BTYPE_INT32 || irop_is_ldouble(dest) || dest.is_complex || dest.is_unsigned)
      info->var_btype[pos] = ssa_pack_var_btype(dest);
  }

  /* The constant-store rule needs a def to see: a VAR with none keeps memory. */
  for (int v = 0; v < num_vars; v++)
    if (!SSABitset_test(&has_def, v))
      SSABitset_set(info->nonconst_def, v);

  /* Renaming clears an operand's offset (ssa_rename_use), so a VAR named
   * anywhere at an offset other than its own home (a _Complex double read at
   * +0 and +8 -- ieee/cdivchk) must keep its memory under any widened rule. */
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int nops = irop_config[q->op].has_dest + irop_config[q->op].has_src1 + irop_config[q->op].has_src2;
    for (int k = 0; k < nops; k++) {
      uint32_t pi = q->operand_base + k;
      if (pi >= (uint32_t)ir->iroperand_pool_count)
        continue;
      IROperand o = ir->iroperand_pool[pi];
      int32_t vr = irop_get_vreg(o);
      if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR || irop_get_tag(o) != IROP_TAG_STACKOFF)
        continue;
      int pos = TCCIR_DECODE_VREG_POSITION(vr);
      if (pos >= num_vars || pos >= ir->variables_live_intervals_size)
        continue;
      if (o.u.imm32 != ir->variables_live_intervals[pos].original_offset)
        SSABitset_set(info->off_mixed, pos);
    }
  }

  for (int v = 0; v < num_vars; v++) {
    if (SSABitset_test(info->addrtaken, v))
      continue;
    /* A volatile VAR must not be promoted to a TEMP: promotion turns its
     * memory loads/stores into value copies, eliding the mandated accesses.
     * The addrtaken bitset gates promotion, so barring it here keeps a
     * volatile VAR memory-resident. */
    if (v < ir->variables_live_intervals_size &&
        (ir->variables_live_intervals[v].addrtaken ||
         ir->variables_live_intervals[v].is_volatile))
      SSABitset_set(info->addrtaken, v);
  }

  return 0;
}

/* dom_def: VARs written by exactly one instruction whose value reaches every
 * read, because the write dominates it (an earlier instruction of the same
 * block, or a block dominating the reader's).  Renaming such a VAR places no
 * phi -- nothing joins -- so it costs no copy, which is what the STORE-only
 * rule of ssa_var_promotable guards against.  It is the shape of a called-once
 * function's parameter after inlining (`p = arg;` once, read throughout the
 * body), of which zig.c kept thousands in memory, reloading each at every use.
 * Any other write -- a narrow store that only updates the name in place, a
 * post-increment's write-back -- and any read the write does not dominate (a
 * loop-carried use, a path that reads it uninitialized, a read by the defining
 * instruction itself) leaves the VAR to the other rules. */
static void ssa_scan_dominating_defs(TCCIRState *ir, IRCFG *cfg, SSAVarInfo *info)
{
  const int n = ir->next_instruction_index, num_vars = info->num_vars;
  int32_t *def_at = tcc_malloc(sizeof(int32_t) * (num_vars > 0 ? num_vars : 1));
  for (int v = 0; v < num_vars; v++)
    def_at[v] = -1; /* -1 none, -2 more than one or not a clean definition */
#define DD_VAR(o) (irop_get_vreg(o) >= 0 && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(o)) == TCCIR_VREG_TYPE_VAR && \
                   TCCIR_DECODE_VREG_POSITION(irop_get_vreg(o)) < num_vars ? TCCIR_DECODE_VREG_POSITION(irop_get_vreg(o)) : -1)
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int v;
    if (q->op == TCCIR_OP_LOAD_POSTINC && (v = DD_VAR(tcc_ir_op_get_src1(ir, q))) >= 0)
      def_at[v] = -2; /* its pointer is written back */
    if (!irop_config[q->op].has_dest || q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_FUNCPARAMVOID)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if ((v = DD_VAR(d)) < 0)
      continue;
    if (q->op == TCCIR_OP_STORE_INDEXED || ((q->op == TCCIR_OP_STORE) && !irop_is_local(d)))
      continue; /* a store THROUGH the VAR's value reads it */
    int clean = q->op != TCCIR_OP_STORE_POSTINC &&
                (q->op != TCCIR_OP_STORE || ssa_store_slot_def_pos(ir, q, info->store_def_ok, num_vars) >= 0);
    def_at[v] = def_at[v] == -1 && clean ? i : -2;
  }
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    const int ub = cfg->instr_to_block[i];
    IROperand ops[4];
    int nops = 0;
    if (irop_config[q->op].has_dest)
    {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      /* A store through the VAR, a post-increment base, or any dest that is
       * not the VAR's own definition counts as a read here. */
      if (DD_VAR(d) >= 0 && def_at[DD_VAR(d)] != i)
        ops[nops++] = d;
    }
    if (irop_config[q->op].has_src1)
      ops[nops++] = tcc_ir_op_get_src1(ir, q);
    if (irop_config[q->op].has_src2)
      ops[nops++] = tcc_ir_op_get_src2(ir, q);
    if (tcc_ir_op_is_mac(q->op) || q->op == TCCIR_OP_LOAD_INDEXED || q->op == TCCIR_OP_STORE_INDEXED ||
        q->op == TCCIR_OP_SELECT)
    {
      if (q->operand_base + 3 < (uint32_t)ir->iroperand_pool_count)
        ops[nops++] = ir->iroperand_pool[q->operand_base + 3];
    }
    for (int k = 0; k < nops; k++)
    {
      int v = DD_VAR(ops[k]);
      if (v < 0 || def_at[v] < 0)
        continue;
      const int d = def_at[v], db = cfg->instr_to_block[d];
      int ok = ub >= 0 && db >= 0 && (db == ub ? d < i : tcc_ir_cfg_dominates(cfg, db, ub));
      if (!ok)
        def_at[v] = -2;
    }
  }
  for (int v = 0; v < num_vars; v++)
    if (def_at[v] >= 0)
      SSABitset_set(info->dom_def, v);
#undef DD_VAR
  tcc_free(def_at);
}

/* Briggs semi-pruned SSA: classify each VAR as "global" (upward-exposed —
 * some read may observe a value defined in another block) or block-local
 * (every read is preceded, in its own block, by a definition that fully
 * covers it).  A block-local var can never carry a value across a CFG edge,
 * so every phi placed for it is dead by construction.  Such dead phis are far
 * from free: SSA destruction materializes them as pass-through copies in
 * every predecessor, and a loop-header + join pair turns into a loop-carried
 * web the allocator must keep live everywhere (an inlined helper's scratch
 * var per switch case each got such a pair — six webs threaded through every
 * case as copies = spill storm).  Block-local vars are also always safely
 * renameable, including the single-block-def-in-multi-block-CFG shape
 * ssa_var_promotable used to reject as "no phi needed => keep as VAR"
 * (post-loop inlined-helper scratch vars stayed memory-resident RMW).
 *
 * The "global" bit is a whole-function verdict, so it still admits dead phis
 * for a var that is upward-exposed in one block yet dead at the join a phi
 * lands on.  ssa_compute_live_in below prunes those per block; this scan stays
 * as the cheap early-out that skips phi placement for a var entirely.
 *
 * Def/read semantics mirror tcc_ir_ssa_rename exactly:
 *  - a non-STORE-family dest is a fresh full definition (kill);
 *  - a var-SLOT STORE (is_local) kills only when its width covers every READ
 *    width seen for the var (a narrow store leaves prior bytes observable to a
 *    wider read).  Whether such a covering store then goes on to take a FRESH
 *    name or updates the current one in place (ssa_store_slot_def_pos) does not
 *    change the kill, so this scan runs before — and feeds — the def scan;
 *  - every src1/src2/accum var operand is a read, as is a STORE-family dest
 *    that dereferences the var's value (!is_local).
 * Any access outside a CFG block or with STRUCT/FUNC btype marks the var
 * global (conservative: phis placed exactly as before). */

static int ssa_btype_read_bytes(int btype)
{
  switch (btype) {
  case IROP_BTYPE_INT8: return 1;
  case IROP_BTYPE_INT16: return 2;
  case IROP_BTYPE_INT32: case IROP_BTYPE_FLOAT32: return 4;
  case IROP_BTYPE_INT64: case IROP_BTYPE_FLOAT64: return 8;
  default: return 0; /* STRUCT/FUNC: force-global sentinel */
  }
}

typedef struct {
  SSABitset *global;
  uint8_t *max_read; /* per-var: widest read in bytes */
  int *killed;       /* per-var: block id + 1 of a covering def, 0 = none */
  int num_vars;
} SSAGlobalScan;

static int ssa_global_var_pos(int32_t vr, int num_vars)
{
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR)
    return -1;
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  return pos < num_vars ? pos : -1;
}

static void ssa_global_read_width(SSAGlobalScan *gs, IROperand op)
{
  int pos = ssa_global_var_pos(irop_get_vreg(op), gs->num_vars);
  if (pos < 0)
    return;
  int bytes = ssa_btype_read_bytes(op.btype);
  if (bytes == 0) {
    SSABitset_set(gs->global, pos);
    gs->max_read[pos] = 0xFF; /* non-scalar access: sticky (0xFF > any width) */
  } else if (bytes > gs->max_read[pos])
    gs->max_read[pos] = (uint8_t)bytes;
}

static void ssa_global_mark_read(SSAGlobalScan *gs, int blk, IROperand op)
{
  int pos = ssa_global_var_pos(irop_get_vreg(op), gs->num_vars);
  if (pos < 0)
    return;
  if (blk < 0 || gs->killed[pos] != blk + 1)
    SSABitset_set(gs->global, pos);
}

static void ssa_scan_var_global(TCCIRState *ir, IRCFG *cfg, SSAVarInfo *info,
                                uint8_t *max_read_out)
{
  int n = ir->next_instruction_index;
  int num_vars = info->num_vars;
  SSAGlobalScan gs = {
    .global = info->global,
    .max_read = max_read_out,
    .killed = tcc_mallocz((size_t)num_vars * sizeof(int)),
    .num_vars = num_vars,
  };

  /* Pass 1: widest read per var (so partial stores never count as kills). */
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int is_store = (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
                    q->op == TCCIR_OP_STORE_POSTINC);
    if (irop_config[q->op].has_src1)
      ssa_global_read_width(&gs, tcc_ir_op_get_src1(ir, q));
    if (irop_config[q->op].has_src2)
      ssa_global_read_width(&gs, tcc_ir_op_get_src2(ir, q));
    if (q->op == TCCIR_OP_MLA)
      ssa_global_read_width(&gs, tcc_ir_op_get_accum(ir, q));
    if (is_store) {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      if (q->op != TCCIR_OP_STORE || !irop_is_local(d)) {
        ssa_global_read_width(&gs, d); /* deref/postinc base: reads the var's value */
      } else if (ssa_btype_read_bytes(d.btype) == 0) {
        int pos = ssa_global_var_pos(irop_get_vreg(d), num_vars);
        if (pos >= 0) {
          SSABitset_set(gs.global, pos); /* STRUCT-width slot store: force-global */
          gs.max_read[pos] = 0xFF;
        }
      }
    }
  }

  /* Pass 2: upward exposure, block-ordered (instructions of a block are the
   * contiguous range [start_idx, end_idx), so linear order suffices). */
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int blk = cfg->instr_to_block ? cfg->instr_to_block[i] : -1;
    int is_store = (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
                    q->op == TCCIR_OP_STORE_POSTINC);

    if (irop_config[q->op].has_src1)
      ssa_global_mark_read(&gs, blk, tcc_ir_op_get_src1(ir, q));
    if (irop_config[q->op].has_src2)
      ssa_global_mark_read(&gs, blk, tcc_ir_op_get_src2(ir, q));
    if (q->op == TCCIR_OP_MLA)
      ssa_global_mark_read(&gs, blk, tcc_ir_op_get_accum(ir, q));

    if (is_store) {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      int pos = ssa_global_var_pos(irop_get_vreg(d), num_vars);
      if (pos < 0)
        continue;
      if (q->op != TCCIR_OP_STORE || !irop_is_local(d)) {
        /* Deref through the var's value / postinc pointer update: a read. */
        if (blk < 0 || gs.killed[pos] != blk + 1)
          SSABitset_set(gs.global, pos);
        continue;
      }
      /* Var-slot store: kills only if it covers every read of the var
       * (0xFF non-scalar sentinel in max_read blocks this). */
      int bytes = ssa_btype_read_bytes(d.btype);
      if (blk >= 0 && bytes != 0 && bytes >= gs.max_read[pos])
        gs.killed[pos] = blk + 1;
      continue;
    }

    if (!irop_config[q->op].has_dest || q->op == TCCIR_OP_FUNCPARAMVAL ||
        q->op == TCCIR_OP_FUNCPARAMVOID)
      continue;
    {
      int pos = ssa_global_var_pos(tcc_ir_op_dest_vreg(ir, q), num_vars);
      if (pos >= 0 && blk >= 0)
        gs.killed[pos] = blk + 1; /* fresh full definition */
    }
  }

  tcc_free(gs.killed);
}

/* ============================================================================
 * Pruned SSA: per-block live-in over local VARs
 * ==========================================================================*/

/* Briggs' "global" bit above says a phi is needed *somewhere*; it says nothing
 * about *where*, so placement falls back to the whole iterated dominance
 * frontier of the var's defs.  For a block-scoped
 * `{ unsigned xx = x, yy = y; ... }` inside a loop that is far too much: the
 * reads sit in the block after the init, so the var is upward-exposed and
 * counts as global, and it collects a loop-header + latch phi pair whose only
 * readers are each other.  SSA destruction materializes that dead web as a
 * pass-through copy on every edge into the latch, and dce_dead_phi_cycles
 * cannot clear it (each phi's dest is "read" by the other).  gcc-torture
 * arith-rand-ll has 46 such webs: 845 of main's 1273 instructions were
 * slot-to-slot phi copies.
 *
 * Full pruning drops them at the source -- place a phi only where the var is
 * live-in.  The def/use notions must mirror tcc_ir_ssa_rename exactly:
 *  - USE is every operand the renamer resolves through the name stack, which
 *    includes a STORE dest that is *not* a covering slot def (the renamer
 *    rewrites such a store in place, so the incoming value is read);
 *  - KILL is exactly info->def_blocks, the writes that take a fresh name.  An
 *    in-place write is therefore not a kill and keeps both the value and the
 *    phi alive.
 * Over-approximating USE or under-approximating KILL only places extra phis,
 * so both sets err towards the previous behaviour. */
static void ssa_live_mark_use(uint8_t *ue_b, const uint8_t *kill_b, IROperand op,
                              int num_vars, const int *live_idx)
{
  int pos = ssa_global_var_pos(irop_get_vreg(op), num_vars);
  if (pos < 0 || (pos = live_idx[pos]) < 0 || raw_bitset_test(kill_b, pos))
    return;
  raw_bitset_set(ue_b, pos);
}

/* Returns an nb x var_bytes block-major bitmap of live-in vars, or NULL when
 * liveness is unavailable (callers then keep semi-pruned placement).  A var's
 * bit is LIVE_IDX[var]: only the vars phi placement asks about have one (-1
 * for the rest), and each var's liveness is its own, so leaving the others out
 * changes no bit. */
static uint8_t *ssa_compute_live_in(TCCIRState *ir, IRCFG *cfg,
                                    const SSAVarInfo *info, int var_bytes, const int *live_idx)
{
  int nb = cfg->num_blocks;
  int num_vars = info->num_vars;

  if (!cfg->instr_to_block || nb <= 0 || var_bytes <= 0)
    return NULL;

  size_t sz = (size_t)nb * var_bytes;
  /* USE becomes live-in in place: the dataflow below only ever adds to a
   * block's bits, so live-in starts as USE and never drops one.  A third
   * bitmap beside the two held this pass's peak (0.21 MB each in the largest
   * function of a Zig kernel compile). */
  uint8_t *ue = tcc_mallocz(sz);
  uint8_t *kill = tcc_mallocz(sz);
  uint8_t *const live = ue;

  int n = ir->next_instruction_index;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int blk = cfg->instr_to_block[i];
    if (blk < 0 || blk >= nb)
      continue;
    uint8_t *ue_b = &ue[(size_t)blk * var_bytes];
    uint8_t *kill_b = &kill[(size_t)blk * var_bytes];

    if (irop_config[q->op].has_src1)
      ssa_live_mark_use(ue_b, kill_b, tcc_ir_op_get_src1(ir, q), num_vars, live_idx);
    if (irop_config[q->op].has_src2)
      ssa_live_mark_use(ue_b, kill_b, tcc_ir_op_get_src2(ir, q), num_vars, live_idx);
    if (q->op == TCCIR_OP_MLA)
      ssa_live_mark_use(ue_b, kill_b, tcc_ir_op_get_accum(ir, q), num_vars, live_idx);

    if (!irop_config[q->op].has_dest)
      continue;
    /* Mirrors the skips in ssa_scan_var_defs: these never define a fresh
     * name.  ASM_* mark the var addrtaken (so unpromotable) anyway; a LEA
     * dest however IS a fresh full definition (kill) — see the def scan. */
    if (q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_FUNCPARAMVOID ||
        q->op == TCCIR_OP_ASM_INPUT || q->op == TCCIR_OP_ASM_OUTPUT)
      continue;

    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC ||
        (q->op == TCCIR_OP_STORE &&
         ssa_store_slot_def_pos(ir, q, info->store_def_ok, num_vars) < 0)) {
      ssa_live_mark_use(ue_b, kill_b, d, num_vars, live_idx);
      continue;
    }
    int pos = ssa_global_var_pos(irop_get_vreg(d), num_vars);
    if (pos >= 0 && live_idx[pos] >= 0)
      raw_bitset_set(kill_b, live_idx[pos]);
  }


  /* Backward dataflow: live_in(b) = ue(b) | (U live_in(succ) & ~kill(b)).
   * Blocks are visited in reverse RPO so a loop settles in ~2 sweeps; when the
   * RPO does not cover every block (unreachable code) fall back to reverse
   * index order, which is program order here. */
  const int *order = (cfg->rpo_order && cfg->rpo_count == nb) ? cfg->rpo_order : NULL;
  int changed = 1;
  while (changed) {
    changed = 0;
    for (int oi = nb - 1; oi >= 0; oi--) {
      int b = order ? order[oi] : oi;
      if (b < 0 || b >= nb)
        continue;
      IRBasicBlock *bb = &cfg->blocks[b];
      uint8_t *live_b = &live[(size_t)b * var_bytes];
      const uint8_t *kill_b = &kill[(size_t)b * var_bytes];
      for (int si = 0; si < bb->num_succs; si++) {
        int s = bb->succs[si];
        if (s < 0 || s >= nb || s == b)
          continue;
        const uint8_t *live_s = &live[(size_t)s * var_bytes];
        for (int k = 0; k < var_bytes; k++) {
          uint8_t nv = (uint8_t)(live_b[k] | (live_s[k] & ~kill_b[k]));
          if (nv != live_b[k]) {
            live_b[k] = nv;
            changed = 1;
          }
        }
      }
    }
  }

  tcc_free(kill);
  return live;
}

/* Decide whether a local VAR should be promoted to SSA (and get phi nodes).
 *
 * Single-block CFG: no back-edges, so any non-addrtaken VAR is safely
 * promotable to a TEMP via straight-line renaming — no phi placement needed.
 * Enabling this lets GVN / cprop / DCE see local-variable defs in leaf
 * functions.
 *
 * Multi-block CFG: a VAR defined in >=2 blocks (multi_block_def) needs phis and
 * is promoted.  "Defined" includes a covering slot STORE, which the renamer
 * gives a fresh name (ssa_store_slot_def_pos) — the u3/u4 shape in
 * 304_fuzz_add_reassoc_addrtaken_alias, where the frontend writes the var in
 * STORE form and SSA used to see one multi-def temp that cprop/SCCP could not
 * thread anything through.  A VAR defined in only ONE block ALSO needs a phi
 * when that def does not dominate all later uses — i.e. its def-block has a
 * non-empty dominance frontier.  The classic case is a value defined only inside a loop
 * and read again on the next iteration through the back-edge (the loop header
 * is in the def-block's DF): without a phi it stays an unpromoted VAR with no
 * loop-header definition, and the register allocator can hand it a register
 * that is clobbered around the loop body (gcc-torture pr125291).  A value
 * defined on one arm of a branch and read after the merge is the same shape.
 * Promoting it is always safe: the phi resolver drops undef (vreg<0) operands,
 * so a path that leaves the var genuinely uninitialized is unchanged. */
/* SRA's field VARs are promoted past the STORE-only rule only in functions
 * where SRA made at most this many: promoting all 2-4 thousand of Zig's
 * main_buildOutputType turned a 141 KB function into 206 KB of spills.
 * Measured on zig.c: 1000 -> -30 KB, 2000 -> -33 KB, 4000 -> +32 KB. */
TCC_DBG_ENV_INT(ssa_prom_sra_max, "TCC_SSA_PROM_SRA_MAX", 2000)

static int ssa_var_promotable(const SSAVarInfo *info, IRCFG *cfg, int nb, int v,
                              int single_block)
{
  if (SSABitset_test(info->addrtaken, v))
    return 0;
  /* One definition that dominates every read: no phi, no copy (dom_def). */
  if (info->prom_domdef && SSABitset_test(info->dom_def, v) && !SSABitset_test(info->off_mixed, v))
    return 1;
  /* SRA's field VARs are defined as values (`&V <- x`); left in memory such a
   * definition writes nothing (zig.c: an error code built in one block of a
   * 3000-object function, past the SRA exemption's cap, read back as 0). */
  if (SSABitset_test(info->value_def, v))
    return 1;
  /* Block-local (non-global) var: no value ever crosses a CFG edge, so it is
   * renameable with no phis at all — including the single-block-def shape
   * rejected below, which otherwise stays a memory-resident VAR. */
  if (!SSABitset_test(info->global, v))
    return 1;
  if (single_block)
    return 1;
  /* An upward-exposed var whose ONLY defs are slot STOREs stays memory-
   * resident.  Its STORE defs now carry fresh SSA names (ssa_store_slot_def_pos)
   * so promoting it would be *correct*, but it buys nothing: with no other def
   * there is no value for cprop/SCCP to thread, while the phi web SSA
   * destruction materializes costs a copy in every predecessor (gcc-torture
   * loop-15 +12 insns / +74 cycles, bug_switch_in_loop +122 cycles).  Vars that
   * mix ASSIGN and STORE defs — the shape this whole path exists for — keep
   * being promoted.  So do vars whose every def stores a constant: a phi of
   * constants costs the moves the stores were, and it is what lets the value
   * passes thread an inlined `return true;` / `return false;` into the
   * caller's test of the result (the return slot is written only that way). */
  /* SRA's field VARs are exempt: SRA saw every access to the object they
   * replace, so they are plain scalars whose slot STOREs are all their defs --
   * not the loop-carried source variables the rule's cycles cost is about.
   * Promoted, the value passes see through them (zig.c -33 KB). */
  if (!SSABitset_test(info->nonstore_def, v) &&
      (SSABitset_test(info->nonconst_def, v) || SSABitset_test(info->off_mixed, v) || !info->prom_const) &&
      !(info->prom_sra && v >= info->sra_lo && v < info->sra_hi &&
        info->sra_hi - info->sra_lo <= ssa_prom_sra_max() && !SSABitset_test(info->off_mixed, v)))
    return 0;
  if (SSABitset_test(info->multi_block_def, v))
    return 1;
  /* A VAR defined only in the entry block, which nothing jumps back to,
   * needs no phi: the entry runs once and dominates every block.  Renamed, the
   * value passes see through it (zig.c -61 KB).  NOT "its def block has an
   * empty dominance frontier": the frontier under-reports on the un-rotated
   * loop shape, and promoting on it dropped a value (gcc-torture pr78675). */
  if (info->prom_single && !SSABitset_test(info->def_outside_entry, v) && cfg->blocks[0].num_preds == 0 &&
      !SSABitset_test(info->off_mixed, v))
    return 1;
  /* Single-block-def: promote iff a phi would actually be placed, i.e. some
   * def-block has a non-empty dominance frontier. */
  const uint8_t *def_bits = &info->def_blocks[v * info->block_bitset_bytes];
  for (int b = 0; b < nb; b++) {
    if (raw_bitset_test(def_bits, b) && cfg->blocks[b].num_df > 0)
      return 1;
  }
  return 0;
}

/* TCC_SSA_PROM_DBG: one line per VAR the promoter refuses, with the reason and
 * whether SRA made it. */
TCC_DBG_ENV_FLAG(ssa_prom_dbg, "TCC_SSA_PROM_DBG")

static const char *ssa_refuse_reason(const SSAVarInfo *info, IRCFG *cfg, int nb, int v)
{
  if (SSABitset_test(info->addrtaken, v))
    return "addrtaken";
  if (!SSABitset_test(info->nonstore_def, v))
    return "store-only-global";
  return "single-def-no-df";
}

static uint8_t *ssa_build_promotable(const SSAVarInfo *info, IRCFG *cfg, int nb,
                                     int *out_count)
{
  int num_vars = info->num_vars;
  int single_block = (nb <= 1);
  int count = 0;
  for (int v = 0; v < num_vars; v++) {
    if (ssa_var_promotable(info, cfg, nb, v, single_block))
      count++;
    else
      TCC_DBG_BLOCK(ssa_prom_dbg)
      {
        extern const char *funcname;
        int has_def = 0;
        for (int b = 0; b < info->block_bitset_bytes && !has_def; b++)
          has_def = info->def_blocks[v * info->block_bitset_bytes + b] != 0;
        fprintf(stderr, "[PROM] %s v=%d sra=%d defs=%d %s\n", funcname, v,
                v >= info->sra_lo && v < info->sra_hi, has_def, ssa_refuse_reason(info, cfg, nb, v));
      }
  }
  *out_count = count;
  if (count == 0)
    return NULL;

  uint8_t *is_promotable = tcc_mallocz((num_vars + 7) / 8);
  for (int v = 0; v < num_vars; v++) {
    if (ssa_var_promotable(info, cfg, nb, v, single_block))
      raw_bitset_set(is_promotable, v);
  }
  return is_promotable;
}

static int ssa_place_phis_for_var(IRSSAState *ssa, TCCIRState *ir, IRCFG *cfg, int v, int var_btype,
                                  uint8_t *def_bits, SSABitset *has_phi,
                                  SSABitset *in_worklist, int *worklist,
                                  int phi_counter,
                                  const uint8_t *live_in, int var_bytes, int live_bit)
{
  int nb = cfg->num_blocks;
  int wl_count = 0;
  SSABitset_clear(has_phi);
  SSABitset_clear(in_worklist);

  for (int b = 0; b < nb; b++) {
    if (raw_bitset_test(def_bits, b)) {
      worklist[wl_count++] = b;
      SSABitset_set(in_worklist, b);
    }
  }

  int32_t orig_vreg = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_VAR, v);

  for (int wi = 0; wi < wl_count; wi++) {
    int b = worklist[wi];
    IRBasicBlock *bb = &cfg->blocks[b];
    for (int di = 0; di < bb->num_df; di++) {
      int df = bb->dom_frontier[di];
      if (SSABitset_test(has_phi, df))
        continue;
      /* Pruned SSA: no phi where the var is dead.  Such a block is not a def
       * either, so it must not seed further frontier expansion -- every use
       * reachable from it is preceded by a real def whose block is already on
       * the worklist. */
      if (live_in && !raw_bitset_test(&live_in[(size_t)df * var_bytes], live_bit))
        continue;
      SSABitset_set(has_phi, df);

      int num_preds = cfg->blocks[df].num_preds;
      int32_t phi_dest = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_TEMP,
                                            ir->next_temporary_variable + phi_counter);
      phi_counter++;

      IRPhiNode *phi = ssa_alloc_phi(orig_vreg, phi_dest, num_preds, var_btype);
      for (int pi = 0; pi < num_preds; pi++)
        phi->operands[pi].pred_block = cfg->blocks[df].preds[pi];
      phi->next = ssa->block_phis[df];
      ssa->block_phis[df] = phi;

      if (!SSABitset_test(in_worklist, df)) {
        SSABitset_set(in_worklist, df);
        worklist[wl_count++] = df;
      }
    }
  }

  return phi_counter;
}

IRSSAState *tcc_ir_ssa_construct(TCCIRState *ir, IRCFG *cfg)
{
  if (!ir || !cfg || cfg->num_blocks == 0)
    return NULL;

  int nb = cfg->num_blocks;
  int num_vars = ir->next_local_variable;

  if (num_vars == 0 || nb == 0)
    return NULL;

  if (ssa_has_unsupported_ops(ir))
    return NULL;

  int bitset_bytes = (nb + 7) / 8;
  scoped_vector(uint8_t) def_blocks_owner = {0};
  scoped_vector(int) var_btype_owner = {0};
  dynamic_bitset(SSABitset) addrtaken = {0};
  dynamic_bitset(SSABitset) multi_block_def = {0};
  dynamic_bitset(SSABitset) global = {0};
  dynamic_bitset(SSABitset) nonstore_def = {0};
  dynamic_bitset(SSABitset) nonconst_def = {0};
  dynamic_bitset(SSABitset) value_def = {0};
  dynamic_bitset(SSABitset) off_mixed = {0};
  dynamic_bitset(SSABitset) def_outside_entry = {0};
  dynamic_bitset(SSABitset) dom_def = {0};

  if (vector_resize(&def_blocks_owner, (size_t)num_vars * bitset_bytes) != 0 ||
      vector_resize(&var_btype_owner, num_vars) != 0 ||
      SSABitset_init(&addrtaken, num_vars) != 0 ||
      SSABitset_init(&multi_block_def, num_vars) != 0 ||
      SSABitset_init(&global, num_vars) != 0 ||
      SSABitset_init(&nonstore_def, num_vars) != 0 ||
      SSABitset_init(&nonconst_def, num_vars) != 0 ||
      SSABitset_init(&value_def, num_vars) != 0 ||
      SSABitset_init(&off_mixed, num_vars) != 0 ||
      SSABitset_init(&def_outside_entry, num_vars) != 0 ||
      SSABitset_init(&dom_def, num_vars) != 0)
    return NULL;

  SSAVarInfo info = {
    .def_blocks = vector_data(&def_blocks_owner),
    .addrtaken = &addrtaken,
    .multi_block_def = &multi_block_def,
    .global = &global,
    .nonstore_def = &nonstore_def,
    .nonconst_def = &nonconst_def,
    .value_def = &value_def,
    .off_mixed = &off_mixed,
    .def_outside_entry = &def_outside_entry,
    .dom_def = &dom_def,
    .sra_lo = ir->sra_var_lo,
    .sra_hi = ir->sra_var_hi,
    .prom_sra = !tcc_ir_opt_pass_disabled("ssa_prom_sra"),
    .prom_single = !tcc_ir_opt_pass_disabled("ssa_prom_single"),
    .prom_domdef = !tcc_ir_opt_pass_disabled("ssa_prom_domdef"),
    .prom_const = !tcc_ir_opt_pass_disabled("ssa_prom_const"),
    .var_btype = vector_data(&var_btype_owner),
    .block_bitset_bytes = bitset_bytes,
    .num_vars = num_vars,
  };
  /* Read widths first: whether a slot STORE counts as a fresh definition is a
   * per-var property the def scan below needs, and the upward-exposure scan
   * does not depend on def_blocks.  One byte per var, its widest read: a
   * STORE at least that wide covers every read (the 0xFF non-scalar sentinel
   * fails every width). */
  uint8_t *var_max_read = tcc_mallocz(num_vars);
  ssa_scan_var_global(ir, cfg, &info, var_max_read);
  info.store_def_ok = var_max_read;

  if (ssa_scan_var_defs(ir, cfg, &info) != 0) {
    tcc_free(var_max_read);
    return NULL;
  }
  if (info.prom_domdef)
    ssa_scan_dominating_defs(ir, cfg, &info);

  int promotable_count;
  uint8_t *is_promotable = ssa_build_promotable(&info, cfg, nb, &promotable_count);
  if (!is_promotable) {
    tcc_free(var_max_read);
    return NULL;
  }

  IRSSAState *ssa = tcc_mallocz(sizeof(IRSSAState));
  ssa->cfg = cfg;
  ssa->block_phis = tcc_mallocz(nb * sizeof(IRPhiNode *));
  ssa->next_ssa_vreg = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_TEMP, ir->next_temporary_variable);
  ssa->is_promotable = is_promotable;
  ssa->var_store_def_ok = var_max_read;
  ssa->num_vars = num_vars;

  dynamic_bitset(SSABitset) has_phi = {0};
  dynamic_bitset(SSABitset) in_worklist = {0};
  scoped_vector(int) worklist_owner = {0};
  if (SSABitset_init(&has_phi, nb) != 0 ||
      SSABitset_init(&in_worklist, nb) != 0 ||
      vector_resize(&worklist_owner, nb) != 0) {
    tcc_ir_ssa_free(ssa);
    return NULL;
  }
  int *worklist = vector_data(&worklist_owner);
  int phi_counter = 0;
  /* Live-in only for the vars that get phis: promoted and live across a
   * block boundary (the loop below). */
  int *live_idx = tcc_malloc(sizeof(int) * (num_vars ? num_vars : 1)), nlive = 0;
  for (int v = 0; v < num_vars; v++)
    live_idx[v] = raw_bitset_test(is_promotable, v) && SSABitset_test(&global, v) ? nlive++ : -1;
  int var_bytes = (nlive + 7) / 8;
  uint8_t *live_in = ssa_compute_live_in(ir, cfg, &info, var_bytes, live_idx);

  for (int v = 0; v < num_vars; v++) {
    /* Place phis for every promoted var (is_promotable already excludes
     * addrtaken). For single-block-def vars this now also covers the ones kept
     * as VARs before — loop-carried / branch-merge-live values that need a phi.
     * In a single-block CFG the def-block has an empty DF, so this places none. */
    if (!raw_bitset_test(is_promotable, v))
      continue;
    /* Semi-pruned: a block-local var never carries a value across an edge —
     * every phi for it would be dead, so place none. */
    if (!SSABitset_test(&global, v))
      continue;
    uint8_t *def_bits = &info.def_blocks[v * bitset_bytes];
    phi_counter = ssa_place_phis_for_var(ssa, ir, cfg, v, info.var_btype[v], def_bits,
                                         &has_phi, &in_worklist, worklist,
                                         phi_counter, live_in, var_bytes, live_idx[v]);
  }

  tcc_free(live_in);
  tcc_free(live_idx);

  ssa->next_ssa_vreg = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_TEMP,
                                          ir->next_temporary_variable + phi_counter);

  return ssa;
}

/* ============================================================================
 * SSA Renaming
 * ============================================================================ */

typedef vector(int32_t) VRegStack;
/* Undo log for the dominator-tree walk: the variable index of every push, in
 * order.  A frame remembers only the log length on entry and pops exactly the
 * pushes made since then on exit -- the same stack contents as snapshotting
 * every variable's depth per frame, without the nb x num_vars depth table
 * (8 MB for one function of tinycc's own ir/codegen.c). */
typedef vector(int) VRegPushLog;

static void vstack_push(VRegStack *stacks, VRegPushLog *log, int pos, int32_t v)
{
  vector_push_back(&stacks[pos], v);
  vector_push_back(log, pos);
}

static int32_t vstack_top(VRegStack *s)
{
  return s->size > 0 ? s->data[s->size - 1] : -1;
}

static int ssa_rename_use(IROperand *op, int num_vars, const uint8_t *is_promotable,
                          VRegStack *stacks)
{
  int32_t vr = irop_get_vreg(*op);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR)
    return 0;
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  if (pos >= num_vars || !raw_bitset_test(is_promotable, pos))
    return 0;
  int32_t cur = vstack_top(&stacks[pos]);
  if (cur < 0)
    return 0;
  /* A use that dereferences the variable's *value* (is_lval set, is_local
   * clear) is a pointer dereference — e.g. `*vv` / `vv->m` after the address
   * fold collapsed `&vv->m` (offset 0) to vv itself, leaving the var operand
   * as the pointer being stored/loaded through.  Promoting vv to an SSA
   * register must KEEP the dereference: the pointer now lives in `cur`, so
   * `*cur` still loads/stores through it.  Only a var-SLOT access (is_local)
   * collapses to a plain register value.  Without this, `(vv=call())->m0=c`
   * lowered `*vv=c` to `vv=c`, dropping the store and clobbering the pointer. */
  int deref_through_value = op->is_lval && !irop_is_local(*op);
  irop_set_vreg(op, cur);
  op->tag = IROP_TAG_VREG;
  if (!deref_through_value) {
    op->is_lval = 0;
  }
  /* A struct operand keeps its C type (`f(*p)` passes sizeof(*p) bytes). */
  if (op->btype == IROP_BTYPE_STRUCT)
    op->u.s.aux_data = 0;
  else
    op->u.imm32 = 0;
  return deref_through_value ? 2 : 1;
}

static void ssa_rename_phi_defs(IRSSAState *ssa, int b, VRegStack *stacks, VRegPushLog *log,
                                int num_vars)
{
  for (IRPhiNode *phi = ssa->block_phis[b]; phi; phi = phi->next) {
    int32_t orig = phi->orig_vreg;
    if (TCCIR_DECODE_VREG_TYPE(orig) != TCCIR_VREG_TYPE_VAR)
      continue;
    int pos = TCCIR_DECODE_VREG_POSITION(orig);
    if (pos < num_vars && raw_bitset_test(ssa->is_promotable, pos))
      vstack_push(stacks, log, pos, phi->dest_vreg);
  }
}

static void ssa_rename_block_instrs(TCCIRState *ir, IRSSAState *ssa, IRBasicBlock *bb,
                                    VRegStack *stacks, VRegPushLog *log, int num_vars,
                                    int *next_temp_pos)
{
  for (int i = bb->start_idx; i < bb->end_idx; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;

    if (irop_config[q->op].has_src1) {
      IROperand s = tcc_ir_op_get_src1(ir, q);
      int r = ssa_rename_use(&s, num_vars, ssa->is_promotable, stacks);
      if (r) {
        tcc_ir_op_set_src1(ir, q, s);
        /* A var-slot LOAD becomes a register copy (ASSIGN); a LOAD that
         * dereferences the var's pointer value (r==2) stays a real LOAD. */
        if (r == 1 && q->op == TCCIR_OP_LOAD)
          q->op = TCCIR_OP_ASSIGN;
      }
    }

    if (irop_config[q->op].has_src2) {
      IROperand s = tcc_ir_op_get_src2(ir, q);
      if (ssa_rename_use(&s, num_vars, ssa->is_promotable, stacks))
        tcc_ir_op_set_src2(ir, q, s);
    }

    if (q->op == TCCIR_OP_MLA) {
      IROperand s = tcc_ir_op_get_accum(ir, q);
      if (ssa_rename_use(&s, num_vars, ssa->is_promotable, stacks))
        tcc_ir_op_set_accum(ir, q, s);
    }

    /* A plain STORE to a promoted var's SLOT (is_local) that covers every
     * read of the var is just an assignment: convert it to ASSIGN (same
     * {dest,src1} layout) so the generic dest handling below gives it a
     * FRESH SSA name.  The in-place "rename dest to the current name" path
     * below exists only for writes that may be partial (narrow stores,
     * 64-bit pairs) — routing full-width INT32 writes through it created
     * multi-def temps invisible to const/copy propagation and to the
     * allocator's def scan. */
    if (q->op == TCCIR_OP_STORE) {
      int pos = ssa_store_slot_def_pos(ir, q, ssa->var_store_def_ok, num_vars);
      if (pos >= 0 && raw_bitset_test(ssa->is_promotable, pos)) {
        IROperand d = tcc_ir_op_get_dest(ir, q), s = tcc_ir_op_get_src1(ir, q);
        if (s.is_lval || irop_is_local(s)) {
          q->op = TCCIR_OP_LOAD; /* memory load into fresh SSA temp */
        } else {
          q->op = TCCIR_OP_ASSIGN; /* falls through to fresh-def dest handling */
          if ((d.btype == IROP_BTYPE_INT8 || d.btype == IROP_BTYPE_INT16) &&
              irop_get_tag(s) == IROP_TAG_IMM32) {
            s.u.imm32 = ssa_narrow_store_imm(d, s.u.imm32);
            tcc_ir_op_set_src1(ir, q, s);
          }
        }
      }
    }

    if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
        q->op == TCCIR_OP_STORE_POSTINC) {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      if (ssa_rename_use(&d, num_vars, ssa->is_promotable, stacks))
        tcc_ir_op_set_dest(ir, q, d);
      continue;
    }

    if (irop_config[q->op].has_dest &&
        q->op != TCCIR_OP_FUNCPARAMVAL && q->op != TCCIR_OP_FUNCPARAMVOID) {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      int32_t vr = irop_get_vreg(d);
      if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR) {
        int pos = TCCIR_DECODE_VREG_POSITION(vr);
        if (pos < num_vars && raw_bitset_test(ssa->is_promotable, pos)) {
          int32_t new_name = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_TEMP, (*next_temp_pos)++);
          vstack_push(stacks, log, pos, new_name);
          irop_set_vreg(&d, new_name);
          d.tag = IROP_TAG_VREG;
          d.is_lval = 0;
          d.u.imm32 = 0;
          tcc_ir_op_set_dest(ir, q, d);
        }
      }
    }
  }
}

static void ssa_fill_successor_phis(IRSSAState *ssa, IRCFG *cfg, int b,
                                    VRegStack *stacks, int num_vars)
{
  IRBasicBlock *bb = &cfg->blocks[b];
  for (int si = 0; si < bb->num_succs; si++) {
    int succ = bb->succs[si];
    if (succ < 0)
      continue;
    IRBasicBlock *sbb = &cfg->blocks[succ];
    int pred_idx = -1;
    for (int pi = 0; pi < sbb->num_preds; pi++) {
      if (sbb->preds[pi] == b) { pred_idx = pi; break; }
    }
    if (pred_idx < 0)
      continue;
    for (IRPhiNode *phi = ssa->block_phis[succ]; phi; phi = phi->next) {
      int32_t orig = phi->orig_vreg;
      if (TCCIR_DECODE_VREG_TYPE(orig) != TCCIR_VREG_TYPE_VAR)
        continue;
      int pos = TCCIR_DECODE_VREG_POSITION(orig);
      if (pos < num_vars && raw_bitset_test(ssa->is_promotable, pos)) {
        if (pred_idx < phi->num_operands)
          phi->operands[pred_idx].vreg = vstack_top(&stacks[pos]);
      }
    }
  }
}

/* The position of V if it is a TYPE vreg below N, else -1. */
static inline int ssa_vreg_pos(int32_t v, int type, int n)
{
  return v >= 0 && TCCIR_DECODE_VREG_TYPE(v) == type && TCCIR_DECODE_VREG_POSITION(v) < n
             ? TCCIR_DECODE_VREG_POSITION(v)
             : -1;
}

/* What names a temp or a var besides the intervals: the operand pool (all of
 * it, NOP'd instructions' operands too, which keeps them consistent), the phis
 * once SSA is built, the SValues saved with inline asm and the switch value
 * tables.  Mark the TYPE positions below N that something names. */
static void ssa_vreg_holders_mark(TCCIRState *ir, IRSSAState *ssa, int type, int n, uint8_t *live)
{
  int p;
  for (int i = 0; i < ir->iroperand_pool_count; i++)
    if ((p = ssa_vreg_pos(irop_get_vreg(ir->iroperand_pool[i]), type, n)) >= 0)
      live[p] = 1;
  for (int b = 0; ssa && b < ssa->cfg->num_blocks; b++)
    for (IRPhiNode *ph = ssa->block_phis[b]; ph; ph = ph->next)
    {
      if ((p = ssa_vreg_pos(ph->dest_vreg, type, n)) >= 0)
        live[p] = 1;
      if ((p = ssa_vreg_pos(ph->orig_vreg, type, n)) >= 0)
        live[p] = 1;
      for (int k = 0; k < ph->num_operands; k++)
        if ((p = ssa_vreg_pos(ph->operands[k].vreg, type, n)) >= 0)
          live[p] = 1;
    }
#ifdef CONFIG_TCC_ASM
  for (int a = 0; ir->inline_asms && a < ir->inline_asm_count; a++)
    for (int k = 0; k < ir->inline_asms[a].nb_operands; k++)
      if ((p = ssa_vreg_pos(ir->inline_asms[a].values[k].vr, type, n)) >= 0)
        live[p] = 1;
#endif
  for (int t = 0; t < ir->num_switch_value_tables; t++)
  {
    TCCIRSwitchValueTable *vt = &ir->switch_value_tables[t];
    for (int k = 0; vt->values && k < vt->num_entries; k++)
      if ((p = ssa_vreg_pos(irop_get_vreg(vt->values[k]), type, n)) >= 0)
        live[p] = 1;
    if ((p = ssa_vreg_pos(irop_get_vreg(vt->default_val), type, n)) >= 0)
      live[p] = 1;
  }
}

/* Renumber the TYPE vregs below N through MAP in every holder. */
static void ssa_vreg_holders_remap(TCCIRState *ir, IRSSAState *ssa, int type, int n, const int *map)
{
  int p;
#define SSA_REMAP(lv)                                                                                                  \
  do                                                                                                                   \
  {                                                                                                                    \
    if ((p = ssa_vreg_pos((lv), type, n)) >= 0)                                                                        \
      (lv) = TCCIR_ENCODE_VREG(type, map[p]);                                                                          \
  } while (0)
  for (int i = 0; i < ir->iroperand_pool_count; i++)
    if ((p = ssa_vreg_pos(irop_get_vreg(ir->iroperand_pool[i]), type, n)) >= 0)
      irop_set_vreg(&ir->iroperand_pool[i], TCCIR_ENCODE_VREG(type, map[p]));
  for (int b = 0; ssa && b < ssa->cfg->num_blocks; b++)
    for (IRPhiNode *ph = ssa->block_phis[b]; ph; ph = ph->next)
    {
      SSA_REMAP(ph->dest_vreg);
      SSA_REMAP(ph->orig_vreg);
      for (int k = 0; k < ph->num_operands; k++)
        SSA_REMAP(ph->operands[k].vreg);
    }
#ifdef CONFIG_TCC_ASM
  for (int a = 0; ir->inline_asms && a < ir->inline_asm_count; a++)
    for (int k = 0; k < ir->inline_asms[a].nb_operands; k++)
      SSA_REMAP(ir->inline_asms[a].values[k].vr);
#endif
#undef SSA_REMAP
  for (int t = 0; t < ir->num_switch_value_tables; t++)
  {
    TCCIRSwitchValueTable *vt = &ir->switch_value_tables[t];
    for (int k = 0; vt->values && k < vt->num_entries; k++)
      if ((p = ssa_vreg_pos(irop_get_vreg(vt->values[k]), type, n)) >= 0)
        irop_set_vreg(&vt->values[k], TCCIR_ENCODE_VREG(type, map[p]));
    if ((p = ssa_vreg_pos(irop_get_vreg(vt->default_val), type, n)) >= 0)
      irop_set_vreg(&vt->default_val, TCCIR_ENCODE_VREG(type, map[p]));
  }
}

/* Close the gaps in the temp numbering.  By the end of renaming most temp
 * positions name nothing: the frontend's temps that the flat passes removed,
 * those ra_promote_multidef_temps_to_vars turned into vars.  In the Zig
 * compiler's kernel.c the largest function ends renaming at 20293 temps of
 * which 9392 appear in any operand -- and every per-temp array from here to
 * the end of register allocation (the intervals, the SSA use-def table, the
 * passes' own tables) is sized by the highest position.  The live temps keep
 * their order, so nothing that compares positions sees a difference.  Also
 * run before SSA (SSA == NULL, tcc_ir_compact_vregs).
 *
 * What names a temp: ssa_vreg_holders_mark.  The intervals move with them
 * (tcc_ir_vreg_compact_temps); ignored_vregs is never written; the frame
 * pointer analysis cache keys per-temp data and is dropped, the vreg index
 * rebuilt.  Returns the new temp count. */
static int ssa_compact_temps(TCCIRState *ir, IRSSAState *ssa, int n)
{
  if (n <= 0)
    return n;
  uint8_t *live = tcc_mallocz(n);
  ssa_vreg_holders_mark(ir, ssa, TCCIR_VREG_TYPE_TEMP, n, live);
  int *map = tcc_malloc(sizeof(int) * n), m = 0;
  for (int i = 0; i < n; i++)
    map[i] = live[i] ? m++ : -1;
  tcc_free(live);
  if (m == n)
  {
    tcc_free(map);
    return n;
  }
  ssa_vreg_holders_remap(ir, ssa, TCCIR_VREG_TYPE_TEMP, n, map);
  tcc_ir_vreg_compact_temps(ir, map, n, m);
  tcc_free(map);
  if (ssa)
    ssa->next_ssa_vreg = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_TEMP, m);
  tcc_ir_vreg_index_dirty(ir);
  ir_opt_frame_ptr_free(ir);
  return m;
}

/* Close the gaps in the var numbering, as ssa_compact_temps does for temps.
 * Renaming turns the promoted vars into temps: in the Zig compiler's kernel.c
 * the largest function ends it with 4166 vars of which 47 appear in any
 * operand, and the var intervals and every per-var table of the passes after
 * it (SRA, the frame relayout, region_merge, ...) are sized by the highest
 * position.  The live vars keep their order.  Also run before SSA.
 *
 * Besides ssa_vreg_holders_mark, SRA's range of field vars (ir->sra_var_lo/hi)
 * names vars.  A local Sym's vreg also does, read after this only by debug
 * info and by nested functions (captures, the static chain): neither is
 * compacted. */
static void ssa_compact_vars(TCCIRState *ir, IRSSAState *ssa)
{
  const int n = ir->next_local_variable;
  if (n <= 0 || (tcc_state && (tcc_state->do_debug || tcc_state->nb_nested_funcs || tcc_state->had_nested_funcs ||
                               tcc_state->current_nested_func)))
    return;
  uint8_t *live = tcc_mallocz(n);
  ssa_vreg_holders_mark(ir, ssa, TCCIR_VREG_TYPE_VAR, n, live);
  int *map = tcc_malloc(sizeof(int) * n), m = 0;
  for (int i = 0; i < n; i++)
    map[i] = live[i] ? m++ : -1;
  tcc_free(live);
  if (m == n)
  {
    tcc_free(map);
    return;
  }
  ssa_vreg_holders_remap(ir, ssa, TCCIR_VREG_TYPE_VAR, n, map);
  /* A range bound becomes the count of live vars below it. */
  if (ir->sra_var_lo >= 0)
  {
    int lo = 0, hi = 0;
    for (int i = 0; i < n; i++)
      if (map[i] >= 0)
        lo += i < ir->sra_var_lo, hi += i < ir->sra_var_hi;
    ir->sra_var_lo = lo, ir->sra_var_hi = hi;
  }
  tcc_ir_vreg_compact_vars(ir, map, n, m);
  tcc_free(map);
  tcc_ir_vreg_index_dirty(ir);
  ir_opt_frame_ptr_free(ir);
}

/* Before SSA -- the RA-time entry, ahead of SRA: in the Zig kernel's largest
 * function the IR names 4572 of its 11372 temps there, and SRA's tables and
 * the interval arrays (at the compile's peak) are sized by the positions.
 * Not the vars: a var nothing names still counts as promotable, and with none
 * left SSA construction picks the fallback pass schedule. */
void tcc_ir_compact_temps(TCCIRState *ir)
{
  const int n = ssa_compact_temps(ir, NULL, ir->next_temporary_variable);
  ir->next_temporary_variable = n;
  tcc_ir_vreg_fit_intervals(ir, n);
}

void tcc_ir_ssa_rename(TCCIRState *ir, IRSSAState *ssa)
{
  if (!ir || !ssa || !ssa->cfg || !ssa->is_promotable)
    return;

  IRCFG *cfg = ssa->cfg;
  int nb = cfg->num_blocks;
  int num_vars = ssa->num_vars;
  int next_temp_pos = TCCIR_DECODE_VREG_POSITION(ssa->next_ssa_vreg);

  scoped_vector(VRegStack) stacks_owner = {0};
  if (vector_resize(&stacks_owner, num_vars) != 0)
    return;
  VRegStack *stacks = vector_data(&stacks_owner);

  for (int v = 0; v < num_vars; v++) {
    if (raw_bitset_test(ssa->is_promotable, v)) {
      int32_t init_name = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_TEMP, next_temp_pos++);
      vector_push_back(&stacks[v], init_name); /* below every frame: never popped */
    }
  }

  typedef struct { int block; int child_idx; int log_mark; } DomFrame;
  scoped_vector(DomFrame) dom_stack_owner = {0};
  __attribute__((cleanup(tcc_vector_cleanup_storage))) VRegPushLog push_log_owner = {0};
  if (vector_resize(&dom_stack_owner, nb) != 0) {
    for (int v = 0; v < num_vars; v++)
      vector_cleanup(&stacks[v]);
    return;
  }
  DomFrame *dom_stack = vector_data(&dom_stack_owner);
  VRegPushLog *push_log = &push_log_owner;
  int dsp = 0;

  dom_stack[dsp++] = (DomFrame){0, 0, 0};

  while (dsp > 0) {
    DomFrame *top = &dom_stack[dsp - 1];
    int b = top->block;

    if (top->child_idx == 0) {
      top->log_mark = (int)push_log->size;
      ssa_rename_phi_defs(ssa, b, stacks, push_log, num_vars);
      ssa_rename_block_instrs(ir, ssa, &cfg->blocks[b], stacks, push_log, num_vars, &next_temp_pos);
      ssa_fill_successor_phis(ssa, cfg, b, stacks, num_vars);
    }

    IRBasicBlock *bb = &cfg->blocks[b];
    if (top->child_idx < bb->num_dom_children) {
      int child = bb->dom_children[top->child_idx];
      top->child_idx++;
      dom_stack[dsp++] = (DomFrame){child, 0, 0};
    }
    else {
      while ((int)push_log->size > top->log_mark)
        stacks[push_log->data[--push_log->size]].size--;
      dsp--;
    }
  }

  next_temp_pos = ssa_compact_temps(ir, ssa, next_temp_pos);
  ssa_compact_vars(ir, ssa);
  tcc_ir_vreg_fit_intervals(ir, next_temp_pos);
  ir->next_temporary_variable = next_temp_pos;

  for (int v = 0; v < num_vars; v++)
    vector_cleanup(&stacks[v]);
}

void tcc_ir_ssa_free(IRSSAState *ssa)
{
  if (!ssa)
    return;
  if (ssa->block_phis && ssa->cfg) {
    for (int b = 0; b < ssa->cfg->num_blocks; b++) {
      IRPhiNode *phi = ssa->block_phis[b];
      while (phi) {
        IRPhiNode *next = phi->next;
        tcc_free(phi->operands);
        tcc_free(phi);
        phi = next;
      }
    }
    tcc_free(ssa->block_phis);
  }
  tcc_free(ssa->is_promotable);
  tcc_free(ssa->var_store_def_ok);
  tcc_free(ssa);
}

/* Def-side operand filter for multi-block TEMP promotion: returns the TEMP
 * index this instruction defines, or -1 when it defines no plain TEMP. */
static int ssa_def_temp_of(TCCIRState *ir, IRQuadCompact *q, int ntmp)
{
  if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
    return -1;
  if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED ||
      q->op == TCCIR_OP_STORE_POSTINC || q->op == TCCIR_OP_FUNCPARAMVAL ||
      q->op == TCCIR_OP_FUNCPARAMVOID)
    return -1;
  int32_t vr = tcc_ir_op_dest_vreg(ir, q);
  if (vr < 0 || tcc_ir_op_dest_is_lval(ir, q) || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return -1;
  int t = TCCIR_DECODE_VREG_POSITION(vr);
  return (t >= 0 && t < ntmp) ? t : -1;
}

static inline uint64_t ssa_blockset_mix(uint64_t k)
{
  k *= 0x9E3779B97F4A7C15ull;
  return k ^ (k >> 29);
}

static void ssa_blockset_add(uint64_t *set, int cap, uint64_t key)
{
  const uint64_t k = key + 1;
  int i = (int)(ssa_blockset_mix(k) & (uint64_t)(cap - 1));
  while (set[i] && set[i] != k)
    i = (i + 1) & (cap - 1);
  set[i] = k;
}

static int ssa_blockset_has(const uint64_t *set, int cap, uint64_t key)
{
  const uint64_t k = key + 1;
  int i = (int)(ssa_blockset_mix(k) & (uint64_t)(cap - 1));
  while (set[i]) {
    if (set[i] == k)
      return 1;
    i = (i + 1) & (cap - 1);
  }
  return 0;
}

/* Promote multiply-block-defined TEMPs that flow across a merge to fresh VARs
 * so SSA construction inserts phis for them. */
static void ssa_promote_multidef_temps_to_vars(TCCIRState *ir, IRCFG *cfg)
{
  int n = ir->next_instruction_index;
  int ntmp = ir->next_temporary_variable;
  if (n <= 0 || ntmp <= 0 || !cfg || cfg->num_blocks <= 1)
    return;

  if (ir->func_has_label_addr)
    return;

  for (int i = 0; i < n; i++) {
    TccIrOp op = ir->compact_instructions[i].op;
    if (op == TCCIR_OP_IJUMP || op == TCCIR_OP_SETJMP || op == TCCIR_OP_NL_SETJMP)
      return;
  }

  int *def_block = tcc_malloc(sizeof(int) * ntmp);
  for (int t = 0; t < ntmp; t++) def_block[t] = -1;

  for (int i = 0; i < n; i++) {
    int t = ssa_def_temp_of(ir, &ir->compact_instructions[i], ntmp);
    if (t < 0) continue;
    int blk = cfg->instr_to_block[i];
    if (def_block[t] == -1) def_block[t] = blk;
    else if (def_block[t] != blk) def_block[t] = -2;
  }

  int32_t *temp_to_var = tcc_malloc(sizeof(int32_t) * ntmp);
  for (int t = 0; t < ntmp; t++) temp_to_var[t] = -1;
  uint8_t *needs_phi = tcc_mallocz(ntmp);
  {
    const uint64_t nblk = (uint64_t)cfg->num_blocks;
    int any_multi = 0;
    for (int t = 0; t < ntmp && !any_multi; t++)
      any_multi = (def_block[t] == -2);
    if (!any_multi)
      goto promote_decided;

    int ndefs = 0;
    for (int i = 0; i < n; i++) {
      int t = ssa_def_temp_of(ir, &ir->compact_instructions[i], ntmp);
      if (t >= 0 && def_block[t] == -2) ndefs++;
    }
    if (!ndefs)
      goto promote_decided;

    int dcap = 16;
    while (dcap < ndefs * 2) dcap <<= 1;
    uint64_t *defset = tcc_mallocz(sizeof(uint64_t) * dcap);

    for (int i = 0; i < n; i++) {
      int t = ssa_def_temp_of(ir, &ir->compact_instructions[i], ntmp);
      if (t < 0 || def_block[t] != -2) continue;
      ssa_blockset_add(defset, dcap, (uint64_t)t * nblk + (uint64_t)cfg->instr_to_block[i]);
    }

    for (int i = 0; i < n; i++) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP) continue;
      int32_t uses[5]; int nu = 0;
      if (irop_config[q->op].has_src1) uses[nu++] = tcc_ir_op_src1_vreg(ir, q);
      if (irop_config[q->op].has_src2) uses[nu++] = tcc_ir_op_src2_vreg(ir, q);
      if (tcc_ir_op_is_mac(q->op)) uses[nu++] = tcc_ir_op_accum_vreg(ir, q);
      if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC)
        uses[nu++] = tcc_ir_op_dest_vreg(ir, q);
      if (!nu) continue;
      const uint64_t blk = (uint64_t)cfg->instr_to_block[i];
      for (int u = 0; u < nu; u++) {
        if (uses[u] < 0 || TCCIR_DECODE_VREG_TYPE(uses[u]) != TCCIR_VREG_TYPE_TEMP) continue;
        int t = TCCIR_DECODE_VREG_POSITION(uses[u]);
        if (t < 0 || t >= ntmp || def_block[t] != -2 || needs_phi[t]) continue;
        if (!ssa_blockset_has(defset, dcap, (uint64_t)t * nblk + blk))
          needs_phi[t] = 1;
      }
    }
    tcc_free(defset);
  promote_decided:;
  }
  int any = 0;
  for (int t = 0; t < ntmp; t++) {
    if (needs_phi[t]) { temp_to_var[t] = tcc_ir_vreg_alloc_var(ir); any = 1; }
  }
  tcc_free(needs_phi);
  if (!any) { tcc_free(def_block); tcc_free(temp_to_var); return; }

  #define REMAP(getter, setter)                                                                                         \
    do {                                                                                                                \
      IROperand o = getter(ir, q);                                                                                      \
      int32_t ovr = irop_get_vreg(o);                                                                                   \
      if (ovr >= 0 && TCCIR_DECODE_VREG_TYPE(ovr) == TCCIR_VREG_TYPE_TEMP) {                                            \
        int op_t = TCCIR_DECODE_VREG_POSITION(ovr);                                                                     \
        if (op_t >= 0 && op_t < ntmp && temp_to_var[op_t] >= 0) {                                                       \
          irop_set_vreg(&o, temp_to_var[op_t]);                                                                         \
          setter(ir, q, o);                                                                                             \
        }                                                                                                               \
      }                                                                                                                 \
    } while (0)

  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP) continue;
    if (irop_config[q->op].has_dest) REMAP(tcc_ir_op_get_dest, tcc_ir_op_set_dest);
    if (irop_config[q->op].has_src1) REMAP(tcc_ir_op_get_src1, tcc_ir_op_set_src1);
    if (irop_config[q->op].has_src2) REMAP(tcc_ir_op_get_src2, tcc_ir_op_set_src2);
    if (tcc_ir_op_is_mac(q->op)) REMAP(tcc_ir_op_get_accum, tcc_ir_op_set_accum);
  }
  #undef REMAP

  tcc_free(def_block);
  tcc_free(temp_to_var);
}

void tcc_ir_ssa_promote_multidef(TCCIRState *ir)
{
  IRCFG *cfg = tcc_ir_cfg_build(ir);
  if (!cfg)
    return;
  ssa_promote_multidef_temps_to_vars(ir, cfg);
  tcc_ir_cfg_free(cfg);
}

/* Functions calling setjmp/longjmp keep every local VAR in its stack slot
 * so register values are preserved across non-local returns. */
static void ssa_mark_setjmp_addrtaken(TCCIRState *ir)
{
  int has_setjmp = 0;
  for (int i = 0; i < ir->next_instruction_index; i++) {
    int op = ir->compact_instructions[i].op;
    if (op == TCCIR_OP_SETJMP || op == TCCIR_OP_NL_SETJMP) {
      has_setjmp = 1;
      break;
    }
  }
  if (!has_setjmp)
    return;
  for (int i = 0; i < ir->next_instruction_index; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    for (int k = 0; k < 3; k++) {
      IROperand op = (k == 0)   ? tcc_ir_op_get_dest(ir, q)
                     : (k == 1) ? tcc_ir_op_get_src1(ir, q)
                                : tcc_ir_op_get_src2(ir, q);
      int32_t vr = irop_get_vreg(op);
      if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR)
        tcc_ir_set_addrtaken(ir, vr);
    }
  }
}

/* Build CFG + dominators + pruned SSA form (or an empty IRSSAState at -O0).
 * Returns 1 when a non-empty CFG was built (populating out_cfg/out_ssa),
 * or 0 on a trivial function with no blocks. */
int tcc_ir_ssa_prepare(TCCIRState *ir, IRCFG **out_cfg, IRSSAState **out_ssa)
{
  TCCPassTimer ra2_pt;
  ssa_mark_setjmp_addrtaken(ir);
  tcc_pass_timing_begin(&ra2_pt, "ra2:cfg_ssa");
  IRCFG *cfg = tcc_ir_cfg_build(ir);
  if (!cfg) {
    tcc_pass_timing_end(&ra2_pt, -1);
    if (out_cfg) *out_cfg = NULL;
    if (out_ssa) *out_ssa = NULL;
    return 0;
  }
  const int o0_direct = TCC_OPT(tcc_state, optimize) == 0 && !ir->inline_asm_count;
  if (!o0_direct) {
    tcc_ir_cfg_compute_dominators(cfg);
    tcc_ir_cfg_compute_dom_frontiers(cfg);
    ssa_promote_multidef_temps_to_vars(ir, cfg);
  }
  tcc_ir_dump_after_pass(ir, "ssa_promote");

  IRSSAState *ssa = o0_direct ? NULL : tcc_ir_ssa_construct(ir, cfg);
  if (!ssa) {
    ssa = tcc_mallocz(sizeof(IRSSAState));
    ssa->cfg = cfg;
    ssa->block_phis = tcc_mallocz(cfg->num_blocks * sizeof(IRPhiNode *));
    ssa->num_vars = ir->next_local_variable;
  } else {
    tcc_ir_ssa_rename(ir, ssa);
  }
  tcc_ir_check_ssa(ssa);
  tcc_ir_dump_after_pass(ir, "ssa_rename");
  tcc_ir_dump_ssa_after_pass(ir, ssa, "ssa_phi");
  dbg_scan_imm_dest(ir, "ssa_rename");
  dbg_scan_overlap(ir, "ssa_rename");
  tcc_pass_timing_end(&ra2_pt, -1);

  if (out_cfg) *out_cfg = cfg;
  if (out_ssa) *out_ssa = ssa;
  return 1;
}
