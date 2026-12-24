/*
 *  TCC IR - SSA DCE: dead VAR-slot stores and cross-block VAR slot liveness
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
#include "dce_common.h"
#include "dce_passes.h"


#define VL_BIT(bm, p) ((bm)[(p) >> 5] & (1u << ((p) & 31)))
#define VL_SET(bm, p) ((bm)[(p) >> 5] |= (1u << ((p) & 31)))
#define VL_CLR(bm, p) ((bm)[(p) >> 5] &= ~(1u << ((p) & 31)))

static int vl_var_pos(IROperand op, int num_vars)
{
  int32_t vr = irop_get_vreg(op);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR)
    return -1;
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  return pos < num_vars ? pos : -1;
}

/* ============================================================================
 * Dead VAR-Slot Stores (whole-function scan)
 * ============================================================================ */

static int var_addr_is_write_only(IRSSAOptCtx *ctx, int32_t vreg)
{
  IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, vreg);
  if (!vi)
    return 0;
  TCCIRState *ir = ctx->ir;
  for (int u = 0; u < vi->use_count; u++) {
    if (vi->uses[u].kind == SSA_USE_PHI)
      return 0;
    int idx = vi->uses[u].idx;
    IRQuadCompact *q = &ir->compact_instructions[idx];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED) {
      if (tcc_ir_op_dest_vreg(ir, q) == vreg)
        continue;
    }
    return 0;
  }
  return 1;
}

static int var_temp_dest_is_safe(IRSSAOptCtx *ctx, int32_t dvr)
{
  return dvr >= 0 &&
         TCCIR_DECODE_VREG_TYPE(dvr) == TCCIR_VREG_TYPE_TEMP &&
         (!sl_temp_has_live_uses(ctx, dvr) || var_addr_is_write_only(ctx, dvr));
}

int dce_dead_var_stores(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  int n = ir->next_instruction_index;
  int num_vars = ir->next_local_variable;
  int changes = 0;

  if (num_vars <= 0)
    return 0;

  /* Nested functions read parent VARs via the frame pointer, invisibly to this scan. */
  if (dce_has_chain_op(ir))
    return 0;

  uint8_t *var_used = tcc_mallocz((num_vars + 7) / 8);
  uint8_t *var_addrtaken = tcc_mallocz((num_vars + 7) / 8);

  /* A volatile store is a mandated side effect even if the slot is never read. */
  for (int p = 0; p < num_vars && p < ir->variables_live_intervals_size; p++)
    if (ir->variables_live_intervals[p].is_volatile)
      var_used[p / 8] |= (1 << (p % 8));

  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;

    IROperand src_ops[3];
    int nops = dce_collect_src_ops(ir, q, src_ops);
    for (int oi = 0; oi < nops; oi++) {
      IROperand s = src_ops[oi];
      int pos = vl_var_pos(s, num_vars);
      if (pos < 0)
        continue;
      if (irop_is_local(s) && !s.is_lval) {
        int safe = irop_config[q->op].has_dest &&
                   var_temp_dest_is_safe(ctx, tcc_ir_op_dest_vreg(ir, q));
        if (!safe)
          var_addrtaken[pos / 8] |= (1 << (pos % 8));
      } else {
        var_used[pos / 8] |= (1 << (pos % 8));
      }
    }

    /* is_lval && !is_local means the dest VAR's value is read as a pointer, not written. */
    if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED) {
      IROperand dest = tcc_ir_op_get_dest(ir, q);
      int pos = vl_var_pos(dest, num_vars);
      if (pos >= 0 &&
          (q->op == TCCIR_OP_STORE_INDEXED || (dest.is_lval && !irop_is_local(dest))))
        var_used[pos / 8] |= (1 << (pos % 8));
    }

    if (q->op == TCCIR_OP_LEA) {
      int pos = vl_var_pos(tcc_ir_op_get_src1(ir, q), num_vars);
      if (pos >= 0 && !var_temp_dest_is_safe(ctx, tcc_ir_op_dest_vreg(ir, q)))
        var_addrtaken[pos / 8] |= (1 << (pos % 8));
    }

    if (q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ASSIGN ||
        q->op == TCCIR_OP_FUNCPARAMVAL) {
      int pos = vl_var_pos(tcc_ir_op_get_src1(ir, q), num_vars);
      if (pos >= 0)
        var_used[pos / 8] |= (1 << (pos % 8));
    }
  }

  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    int pos = vl_var_pos(tcc_ir_op_get_dest(ir, q), num_vars);
    if (pos < 0)
      continue;
    /* STORE to a dead VAR is safe to eliminate; other side-effect ops are not */
    if (q->op != TCCIR_OP_STORE && ssa_opt_has_side_effects(q->op))
      continue;
    if ((var_addrtaken[pos / 8] & (1 << (pos % 8))) ||
        (var_used[pos / 8] & (1 << (pos % 8))))
      continue;
    if (dce_instr_reads_volatile(ir, q))
      continue;

    ssa_opt_nop_instr(ctx, i);
    changes++;
  }

  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_LEA && q->op != TCCIR_OP_ASSIGN)
      continue;
    IROperand src1 = tcc_ir_op_get_src1(ir, q);
    if (!(irop_is_local(src1) && !src1.is_lval))
      continue;
    int pos = vl_var_pos(src1, num_vars);
    if (pos < 0)
      continue;
    if ((var_addrtaken[pos / 8] & (1 << (pos % 8))) ||
        (var_used[pos / 8] & (1 << (pos % 8))))
      continue;
    int32_t dvr = tcc_ir_op_dest_vreg(ir, q);
    if (dvr < 0 || TCCIR_DECODE_VREG_TYPE(dvr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    if (!var_addr_is_write_only(ctx, dvr))
      continue;
    IRSSAVregInfo *vi = ssa_opt_vinfo(ctx, dvr);
    if (!vi)
      continue;
    int keeps_volatile = 0;
    for (int u = 0; u < vi->use_count; u++)
      if (vi->uses[u].kind == SSA_USE_INSTR &&
          dce_instr_reads_volatile(ir, &ir->compact_instructions[vi->uses[u].idx]))
        keeps_volatile = 1;
    if (keeps_volatile)
      continue;
    for (int u = vi->use_count - 1; u >= 0; u--) {
      if (vi->uses[u].kind != SSA_USE_INSTR)
        continue;
      int si = vi->uses[u].idx;
      if (ir->compact_instructions[si].op == TCCIR_OP_NOP)
        continue;
      ssa_opt_nop_instr(ctx, si);
      changes++;
    }
    ssa_opt_nop_instr(ctx, i);
    changes++;
  }

  tcc_free(var_used);
  tcc_free(var_addrtaken);
  return changes;
}

/* ============================================================================
 * Cross-Block Local VAR Slot Liveness
 * ============================================================================ */

/* True only for a write to the VAR's own slot, not through a pointer held in it. */
static int vl_store_is_slot_def(IROperand d)
{
  if (irop_is_sym(d))
    return 0;
  return !d.is_lval || (irop_is_local(d) && !irop_is_llocal(d));
}

/* Every def returned must be safe to NOP when dead: side-effect ops never kill, except the STORE slot-def form. */
static int vl_def_pos(TCCIRState *ir, IRQuadCompact *q, int num_vars)
{
  if (!irop_config[q->op].has_dest)
    return -1;
  IROperand d = tcc_ir_op_get_dest(ir, q);
  if (ssa_opt_has_side_effects(q->op)) {
    if (q->op != TCCIR_OP_STORE || !vl_store_is_slot_def(d))
      return -1;
  } else {
    if (irop_is_sym(d) || (d.is_lval && (!irop_is_local(d) || irop_is_llocal(d))))
      return -1;
  }
  int p = vl_var_pos(d, num_vars);
  if (p < 0)
    return -1;
  int bt = irop_get_btype(d);
  if (bt == IROP_BTYPE_STRUCT)
    return -1;
  IRLiveInterval *iv =
      tcc_ir_get_live_interval(ir, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_VAR, p));
  if (iv && (iv->is_llong || iv->is_double) &&
      bt != IROP_BTYPE_INT64 && bt != IROP_BTYPE_FLOAT64)
    return -1;
  return p;
}

/* Set the bit of every candidate VAR `q` reads in `live` (bits are MAP's
 * dense numbers), except those already set in `kill` (NULL: none).  With kill
 * = the block's defs-so-far this adds the instruction's upward-exposed uses
 * straight into the block's USE set. */
static void vl_mark_uses(TCCIRState *ir, IRQuadCompact *q, int num_vars, const int *map,
                         uint32_t *live, const uint32_t *kill)
{
  IROperand src_ops[3];
  int nops = dce_collect_src_ops(ir, q, src_ops);
  int p[4], k = 0;
  for (int oi = 0; oi < nops; oi++)
    if ((p[k] = vl_var_pos(src_ops[oi], num_vars)) >= 0)
      k++;
  if (irop_config[q->op].has_dest &&
      vl_def_pos(ir, q, num_vars) < 0 &&
      (p[k] = vl_var_pos(tcc_ir_op_get_dest(ir, q), num_vars)) >= 0)
    k++;
  while (k-- > 0) {
    int m = map[p[k]];
    if (m >= 0 && (!kill || !VL_BIT(kill, m)))
      VL_SET(live, m);
  }
}

static int vl_removable(TCCIRState *ir, IRQuadCompact *q)
{
  /* `x = *r` with a volatile *r: the write to x is dead, the read is not. */
  if (dce_instr_reads_volatile(ir, q))
    return 0;
  IROperand src_ops[3];
  int nops = dce_collect_src_ops(ir, q, src_ops);
  for (int oi = 0; oi < nops; oi++) {
    int32_t vr = irop_get_vreg(src_ops[oi]);
    if (vr >= 0) {
      IRLiveInterval *iv = tcc_ir_get_live_interval(ir, vr);
      if (iv && iv->is_volatile)
        return 0;
    }
  }
  return 1;
}

static void vl_union_succs(const IRCFG *cfg, int b, int nw,
                           const uint32_t *lin, uint32_t *live)
{
  memset(live, 0, (size_t)nw * sizeof(uint32_t));
  for (int s = 0; s < cfg->blocks[b].num_succs; s++) {
    const uint32_t *sin = lin + (size_t)cfg->blocks[b].succs[s] * nw;
    for (int w = 0; w < nw; w++)
      live[w] |= sin[w];
  }
}

int dce_var_liveness(IRSSAOptCtx *ctx)
{
  TCCIRState *ir = ctx->ir;
  int n = ir->next_instruction_index;
  int num_vars = ir->next_local_variable;
  int changes = 0;

  if (num_vars <= 0 || n == 0 || ir->has_static_chain)
    return 0;

  for (int i = 0; i < n; i++) {
    switch (ir->compact_instructions[i].op) {
    case TCCIR_OP_IJUMP:
    case TCCIR_OP_SETJMP:
    case TCCIR_OP_NL_SETJMP:
    case TCCIR_OP_LONGJMP:
    case TCCIR_OP_NL_LONGJMP:
    case TCCIR_OP_SET_CHAIN:
    case TCCIR_OP_INIT_CHAIN_SLOT:
    case TCCIR_OP_INLINE_ASM:
    case TCCIR_OP_ASM_INPUT:
    case TCCIR_OP_ASM_OUTPUT:
    case TCCIR_OP_BUILTIN_APPLY_ARGS:
    case TCCIR_OP_BUILTIN_APPLY:
    case TCCIR_OP_BUILTIN_RETURN:
      return 0;
    default:
      break;
    }
  }

  /* ctx->cfg may be stale after branch rewrites — build a fresh one */
  IRCFG *cfg = tcc_ir_cfg_build(ir);
  if (!cfg || cfg->num_blocks == 0) {
    tcc_ir_cfg_free(cfg);
    return 0;
  }

  int nb = cfg->num_blocks;
  uint32_t *excl = tcc_mallocz((size_t)((num_vars + 31) / 32) * sizeof(uint32_t));

  /* sticky iv->addrtaken deliberately NOT consulted: escapes are re-derived below */
  for (int p = 0; p < num_vars; p++) {
    IRLiveInterval *iv =
        tcc_ir_get_live_interval(ir, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_VAR, p));
    if (!iv || iv->is_volatile)
      VL_SET(excl, p);
  }
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    IROperand src_ops[3];
    int nops = dce_collect_src_ops(ir, q, src_ops);
    for (int oi = 0; oi < nops; oi++) {
      IROperand s = src_ops[oi];
      int p = vl_var_pos(s, num_vars);
      if (p < 0)
        continue;
      /* Addr[V] escapes; any VAR feeding a LEA is address-taken */
      if ((irop_is_local(s) && !s.is_lval) || q->op == TCCIR_OP_LEA)
        VL_SET(excl, p);
    }
  }

  /* Only a VAR with a definition this pass may remove needs its liveness:
   * the rest are never asked about, and liveness is per VAR.  They get dense
   * numbers for the bitsets, which were blocks x every VAR slot -- most of them
   * promoted by SSA long before (kernel.c's largest function: three 204 KB
   * sets for 4166 slots, at what had become the compile's peak). */
  int *map = tcc_malloc((size_t)num_vars * sizeof(int));
  int ncand = 0;
  for (int p = 0; p < num_vars; p++)
    map[p] = -1;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int dp = vl_def_pos(ir, q, num_vars);
    if (dp >= 0 && !VL_BIT(excl, dp) && map[dp] < 0)
      map[dp] = ncand++;
  }
  if (!ncand) {
    tcc_free(map);
    tcc_free(excl);
    tcc_ir_cfg_free(cfg);
    return 0;
  }
  int nw = (ncand + 31) / 32;
  size_t bmsz = (size_t)nw * sizeof(uint32_t);
  uint32_t *use = tcc_mallocz((size_t)nb * bmsz);
  uint32_t *def = tcc_mallocz((size_t)nb * bmsz);
  uint32_t *lin = tcc_mallocz((size_t)nb * bmsz);
  uint32_t *live = tcc_mallocz(bmsz);

  for (int b = 0; b < nb; b++) {
    uint32_t *ub = use + (size_t)b * nw;
    uint32_t *db = def + (size_t)b * nw;
    for (int i = cfg->blocks[b].start_idx; i < cfg->blocks[b].end_idx; i++) {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      /* Uses go straight into USE: clearing and OR-ing a whole bitset per
       * instruction made this O(instructions x VARs). */
      vl_mark_uses(ir, q, num_vars, map, ub, db);
      int dp = vl_def_pos(ir, q, num_vars);
      if (dp >= 0 && !VL_BIT(excl, dp))
        VL_SET(db, map[dp]);
    }
  }

  int unstable = 1, rounds = 0;
  while (unstable && rounds++ <= nb + 2) {
    unstable = 0;
    for (int b = nb - 1; b >= 0; b--) {
      vl_union_succs(cfg, b, nw, lin, live);
      uint32_t *ub = use + (size_t)b * nw;
      uint32_t *db = def + (size_t)b * nw;
      uint32_t *ib = lin + (size_t)b * nw;
      for (int w = 0; w < nw; w++) {
        uint32_t v = ub[w] | (live[w] & ~db[w]);
        if (v != ib[w]) {
          ib[w] = v;
          unstable = 1;
        }
      }
    }
  }

  if (!unstable) {
    for (int b = 0; b < nb; b++) {
      vl_union_succs(cfg, b, nw, lin, live);
      for (int i = cfg->blocks[b].end_idx - 1; i >= cfg->blocks[b].start_idx; i--) {
        IRQuadCompact *q = &ir->compact_instructions[i];
        if (q->op == TCCIR_OP_NOP)
          continue;
        int dp = vl_def_pos(ir, q, num_vars);
        if (dp >= 0 && !VL_BIT(excl, dp)) {
          int m = map[dp];
          if (!VL_BIT(live, m) && vl_removable(ir, q)) {
            ssa_opt_nop_instr(ctx, i);
            changes++;
            continue;
          }
          VL_CLR(live, m);
        }
        vl_mark_uses(ir, q, num_vars, map, live, NULL);
      }
    }
  }

  tcc_free(map);
  tcc_free(excl);
  tcc_free(use);
  tcc_free(def);
  tcc_free(lin);
  tcc_free(live);
  tcc_ir_cfg_free(cfg);
  return changes;
}
