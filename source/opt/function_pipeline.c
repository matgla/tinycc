/*
 *  TCC Optimizer - Per-Function Optimization Pipeline
 *
 *  Target-independent optimization passes for a single function's IR, from
 *  propagation through the post-pipeline cleanups.  Register allocation and
 *  codegen preparation are the backend's job, driven by gen_function
 *  (source/backend/generators/); see function_pipeline.h.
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

#include "tcc.h"
#include "source/ir/core.h"
#include "source/opt/include/opt.h"
#include "source/opt/include/opt_utils.h"
#include "source/opt/include/opt_engine.h"
#include "source/opt/include/opt_pipeline.h"
#include "source/opt/include/opt_gens_fusion.h"
#include "opt/flat/bool.h"
#include "opt/flat/call_result.h"
#include "opt/flat/if_convert.h"
#include "opt/flat/indexed_chain.h"
#include "opt/flat/pair_reorder.h"
#include "opt/flat/disp.h"
#include "opt/flat/var_tmp_fwd.h"
#include "opt/flat/symaddr_cse.h"
#include "tccir.h"
#include "source/opt/include/licm.h"
#include "source/opt/include/opt_loop_utils.h"
#include "source/opt/ssa/include/ssa_opt.h"
#include "source/opt/ssa/memory/load_cse.h"
#include "source/ir/cfg.h"
#include "source/ir/ssa.h"

#include "function_pipeline.h"

#include <string.h>

#ifdef CONFIG_TCC_DEBUG
#define DUMP_IR_AFTER_PASS(ir, name) tcc_ir_dump_after_pass(ir, name)
#else
#define DUMP_IR_AFTER_PASS(ir, name) ((void)0)
#endif

/* Restore canonical `JUMPIF cond -> exit; JUMP -> body` on loop headers whose
 * exit critical edge was inverted during SSA deconstruction (possibly leaving
 * a few exit-phi ASSIGNs between JUMPIF and JUMP -> exit) and then coalesced. */
static void canon_loop_header_branches(TCCIRState *ir)
{
  if (ir->func_has_asm_goto)
    return;
  for (int i = 1; i + 2 < ir->next_instruction_index; i++) {
    int n = ir->next_instruction_index;
    IRQuadCompact *jq = &ir->compact_instructions[i];
    if (jq->op != TCCIR_OP_JUMPIF)
      continue;
    int u = i + 1;
    int ncopies = 0;
    while (u < n) {
      IRQuadCompact *cq = &ir->compact_instructions[u];
      if (cq->op == TCCIR_OP_NOP) {
        u++;
        continue;
      }
      if (cq->op == TCCIR_OP_ASSIGN && !tcc_ir_op_dest_is_lval(ir, cq) &&
          !tcc_ir_op_src1_is_lval(ir, cq) && ncopies < 8) {
        ncopies++;
        u++;
        continue;
      }
      break;
    }
    if (u >= n)
      continue;
    IRQuadCompact *uq = &ir->compact_instructions[u];
    if (uq->op != TCCIR_OP_JUMP)
      continue;
    int b = (int)tcc_ir_op_dest_imm(ir, jq);
    int e = (int)tcc_ir_op_dest_imm(ir, uq);
    if (b <= u || b >= n || e == b)
      continue;
    int cond = (int)tcc_ir_op_src1_imm(ir, jq);
    int inv = invert_condition(cond);
    if (inv < 0)
      continue;
    /* Require a back-edge JUMP from the latch below u back to the header
     * block (contiguous non-JUMP chain containing i) and verify nothing jumps into (i, u]. */
    int has_backedge = 0;
    int targeted = 0;
    for (int k = i + 1; k <= u; k++)
      if (ir->compact_instructions[k].is_jump_target)
        targeted = 1;
    for (int j = 0; j < n && !targeted; j++) {
      IRQuadCompact *q = &ir->compact_instructions[j];
      if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
        continue;
      int t = (int)tcc_ir_op_dest_imm(ir, q);
      if (t > i && t <= u)
        targeted = 1;
      if (j > u && q->op == TCCIR_OP_JUMP && t >= 0 && t < i && t < b && j < b &&
          (e <= t || e > b)) {
        int straight = 1;
        for (int k = t; k < i; k++) {
          int kop = ir->compact_instructions[k].op;
          if (kop == TCCIR_OP_JUMP || kop == TCCIR_OP_IJUMP ||
              kop == TCCIR_OP_RETURNVOID || kop == TCCIR_OP_RETURNVALUE ||
              kop == TCCIR_OP_SWITCH_TABLE) {
            straight = 0;
            break;
          }
        }
        if (straight)
          has_backedge = 1;
      }
    }
    if (targeted || !has_backedge)
      continue;
    for (int s = 0; s < ir->num_switch_tables && !targeted; s++) {
      TCCIRSwitchTable *tbl = &ir->switch_tables[s];
      if (tbl->default_target > i && tbl->default_target <= u)
        targeted = 1;
      for (int k = 0; k < tbl->num_entries && !targeted; k++)
        if (tbl->targets[k] > i && tbl->targets[k] <= u)
          targeted = 1;
    }
    if (targeted)
      continue;
    if (ncopies == 0) {
      tcc_ir_op_set_dest(ir, jq, irop_make_imm32(-1, e, IROP_BTYPE_INT32));
      tcc_ir_op_set_src1(ir, jq, irop_make_imm32(-1, inv, VT_INT));
      tcc_ir_op_set_dest(ir, uq, irop_make_imm32(-1, b, IROP_BTYPE_INT32));
    } else {
      if (insert_instr_at(ir, i + 1, TCCIR_OP_NOP, (IROperand){0}, (IROperand){0}, (IROperand){0}) < 0)
        return;
      int b_new = b + 1;
      jq = &ir->compact_instructions[i];
      tcc_ir_op_set_dest(ir, jq, irop_make_imm32(-1, i + 2, IROP_BTYPE_INT32));
      tcc_ir_op_set_src1(ir, jq, irop_make_imm32(-1, inv, VT_INT));
      IRQuadCompact *jmp_body = &ir->compact_instructions[i + 1];
      jmp_body->op = TCCIR_OP_JUMP;
      tcc_ir_set_dest(ir, i + 1, irop_make_imm32(-1, b_new, IROP_BTYPE_INT32));
      ir->compact_instructions[i + 2].is_jump_target = 1;
      i = u + 1;
    }
  }

  /* Move loop-header critical-edge exit trampolines (created when early SSA
   * splits `JUMPIF header -> exit_join` into `JUMPIF -> [exit_copies; JUMP
   * exit_join]` right before the latch/body) past the loop body before
   * `final_exit`.  Without this, the trampoline sits syntactically inside
   * `[header, backedge]`, hiding the loop exit from loop_rotate/lhd and
   * making loop-exit reloads look like per-iteration reloads. */
  {
    int n = ir->next_instruction_index;
    for (int j = 0; j < n; j++)
      if (ir->compact_instructions[j].op == TCCIR_OP_IJUMP)
        return;
    for (int i = 1; i + 4 < n; i++) {
      IRQuadCompact *jq = &ir->compact_instructions[i];
      if (jq->op != TCCIR_OP_JUMPIF)
        continue;
      int u = i + 1;
      while (u < n && ir->compact_instructions[u].op == TCCIR_OP_NOP)
        u++;
      if (u >= n || ir->compact_instructions[u].op != TCCIR_OP_JUMP)
        continue;
      int b = (int)tcc_ir_op_dest_imm(ir, jq);
      int body = (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[u]);
      if (b <= u || b >= n)
        continue;
      int nops_only = 1;
      for (int k = u + 1; k < b; k++) {
        if (ir->compact_instructions[k].op != TCCIR_OP_NOP) {
          nops_only = 0;
          break;
        }
      }
      if (!nops_only)
        continue;
      int ej = b;
      int ncopies = 0;
      while (ej < n) {
        IRQuadCompact *cq = &ir->compact_instructions[ej];
        if (cq->op == TCCIR_OP_NOP) {
          ej++;
          continue;
        }
        if (cq->op == TCCIR_OP_ASSIGN && !tcc_ir_op_dest_is_lval(ir, cq) &&
            !tcc_ir_op_src1_is_lval(ir, cq) && ncopies < 8) {
          ncopies++;
          ej++;
          continue;
        }
        break;
      }
      if (ej >= n || ir->compact_instructions[ej].op != TCCIR_OP_JUMP)
        continue;
      int tramp_len = ej - b + 1;
      if (tramp_len <= 0 || tramp_len > 16)
        continue;
      int final_exit = (int)tcc_ir_op_dest_imm(ir, &ir->compact_instructions[ej]);
      if (body <= ej || final_exit <= body || final_exit > n)
        continue;
      /* Require a non-fallthrough terminator just before final_exit and a
       * loop back-edge in (ej, final_exit) targeting the header block. */
      int last = final_exit - 1;
      while (last > ej && ir->compact_instructions[last].op == TCCIR_OP_NOP)
        last--;
      if (last <= ej)
        continue;
      int lop = ir->compact_instructions[last].op;
      if (lop != TCCIR_OP_JUMP && lop != TCCIR_OP_RETURNVOID &&
          lop != TCCIR_OP_RETURNVALUE && lop != TCCIR_OP_SWITCH_TABLE &&
          lop != TCCIR_OP_TRAP)
        continue;
      int has_backedge = 0;
      int targeted = 0;
      for (int k = i + 1; k <= ej; k++)
        if (k != b && ir->compact_instructions[k].is_jump_target)
          targeted = 1;
      for (int j = 0; j < n && !targeted; j++) {
        IRQuadCompact *q = &ir->compact_instructions[j];
        if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
          continue;
        int t = (int)tcc_ir_op_dest_imm(ir, q);
        if (t > i && t <= ej && t != b)
          targeted = 1;
        if (j > ej && j < final_exit && q->op == TCCIR_OP_JUMP && t >= 0 && t <= i) {
          int straight = 1;
          for (int k = t; k < i; k++) {
            int kop = ir->compact_instructions[k].op;
            if (kop == TCCIR_OP_JUMP || kop == TCCIR_OP_IJUMP ||
                kop == TCCIR_OP_RETURNVOID || kop == TCCIR_OP_RETURNVALUE ||
                kop == TCCIR_OP_SWITCH_TABLE) {
              straight = 0;
              break;
            }
          }
          if (straight)
            has_backedge = 1;
        }
      }
      for (int s = 0; s < ir->num_switch_tables && !targeted; s++) {
        TCCIRSwitchTable *tbl = &ir->switch_tables[s];
        if (tbl->default_target > i && tbl->default_target <= ej && tbl->default_target != b)
          targeted = 1;
        for (int k = 0; k < tbl->num_entries && !targeted; k++)
          if (tbl->targets[k] > i && tbl->targets[k] <= ej && tbl->targets[k] != b)
            targeted = 1;
      }
      if (targeted || !has_backedge)
        continue;
      int body_span = final_exit - 1 - ej;
      if (body_span <= 0)
        continue;
      IRQuadCompact tmp[16];
      memcpy(tmp, &ir->compact_instructions[b], (size_t)tramp_len * sizeof(IRQuadCompact));
      memmove(&ir->compact_instructions[b], &ir->compact_instructions[ej + 1],
              (size_t)body_span * sizeof(IRQuadCompact));
      memcpy(&ir->compact_instructions[b + body_span], tmp, (size_t)tramp_len * sizeof(IRQuadCompact));
      for (int j = 0; j < n; j++) {
        IRQuadCompact *q = &ir->compact_instructions[j];
        if (q->op != TCCIR_OP_JUMP && q->op != TCCIR_OP_JUMPIF)
          continue;
        int t = (int)tcc_ir_op_dest_imm(ir, q);
        if (t >= b && t <= ej)
          tcc_ir_op_set_dest(ir, q, irop_make_imm32(-1, t + body_span, IROP_BTYPE_INT32));
        else if (t > ej && t < final_exit)
          tcc_ir_op_set_dest(ir, q, irop_make_imm32(-1, t - tramp_len, IROP_BTYPE_INT32));
      }
      for (int s = 0; s < ir->num_switch_tables; s++) {
        TCCIRSwitchTable *tbl = &ir->switch_tables[s];
        if (tbl->default_target >= b && tbl->default_target <= ej)
          tbl->default_target += body_span;
        else if (tbl->default_target > ej && tbl->default_target < final_exit)
          tbl->default_target -= tramp_len;
        for (int k = 0; k < tbl->num_entries; k++) {
          int t = tbl->targets[k];
          if (t >= b && t <= ej)
            tbl->targets[k] = t + body_span;
          else if (t > ej && t < final_exit)
            tbl->targets[k] = t - tramp_len;
        }
      }
    }
  }
}

/* What SSA construction cannot see through: a value behind `&local`, a deref of
 * a stack slot.  Resolving these once, before the only early construction, lets
 * the SSA passes do folding that flat passes did afterwards. */
static void run_ssa_prep_passes(TCCIRState *ir)
{
  if (!ir || !tcc_state || TCC_OPT(tcc_state, optimize) < 1 || tcc_ir_opt_pass_disabled("ssa_prep"))
    return;
  IROptCtx ctx;
  tcc_ir_opt_ctx_init(&ctx, ir);
  tcc_ir_opt_run_group(&ctx, &ssa_prep_group);
  tcc_ir_opt_ctx_free(&ctx);
  tcc_ir_opt_compact_nops(ir);
  DUMP_IR_AFTER_PASS(ir, "ssa_prep");
}

/* Early target-independent SSA stage: simplify scalars, branches, loads and
 * value-numbered expressions before flat/loop cascades run. */
static void run_early_ssa_stage(TCCIRState *ir)
{
  IRCFG *cfg = NULL;
  IRSSAState *ssa = NULL;
  if (!ir || !tcc_state || TCC_OPT(tcc_state, optimize) < 1 || tcc_ir_opt_pass_disabled("ssa:early"))
    return;
  if (!tcc_ir_ssa_prepare(ir, &cfg, &ssa))
    return;
  tcc_ir_opt_run_ssa_early(ir, cfg, ssa);
  tcc_ir_ssa_deconstruct(ir, cfg, ssa);
  tcc_ir_ssa_free(ssa);
  tcc_ir_cfg_free(cfg);
  if (TCC_OPT(tcc_state, opt_jump_threading)) {
    for (int i = 0; i < 4; i++) {
      int c = tcc_ir_opt_jump_threading(ir);
      c += tcc_ir_opt_eliminate_fallthrough(ir);
      c += tcc_ir_opt_jumpif_invert(ir, 0);
      if (TCC_OPT(tcc_state, opt_dce)) {
        c += tcc_ir_opt_orphan_cmp_elim(ir);
        c += tcc_ir_opt_dce(ir);
      }
      if (!c)
        break;
      tcc_ir_opt_compact_nops(ir);
    }
    canon_loop_header_branches(ir);
  }
  DUMP_IR_AFTER_PASS(ir, "ssa:early");
}

/* ================================================================== */
/*  Phase 1: propagation + early CSE                                  */
/* ================================================================== */
static void run_propagation_passes(TCCIRState *ir)
{
  if (TCC_OPT(tcc_state, opt_ipc))
  {
    tcc_ir_opt_const_call_replace(ir);
    DUMP_IR_AFTER_PASS(ir, "const_call_replace");
    if (!tcc_ir_opt_pass_disabled("ssa:switch_call_replace") &&
        tcc_ir_opt_switch_call_replace(ir) > 0)
      DUMP_IR_AFTER_PASS(ir, "ssa:switch_call_replace");
  }

  {
    IROptCtx prop_ctx;
    tcc_ir_opt_ctx_init(&prop_ctx, ir);
    tcc_ir_opt_run_group(&prop_ctx, &propagation_group);
    tcc_ir_opt_ctx_free(&prop_ctx);
  }
  dbg_scan_overlap(ir, "P1-after-prop-group");

  tcc_state->ir_post_float_narrow = 1;

  DUMP_IR_AFTER_PASS(ir, "propagation_group");

  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("symaddr_cse"))
    tcc_ir_opt_symaddr_cse(ir);

  tcc_ir_opt_compact_nops(ir);
  DUMP_IR_AFTER_PASS(ir, "compact_nops_pre_jthread");
}

/* ================================================================== */
/*  Phase 2: gens fusion, disp, chain, bool, lea, stackoff CSE        */
/* ================================================================== */
static void run_opt_pipeline(TCCIRState *ir)
{
  IROptCtx pipeline_ctx;
  tcc_ir_opt_ctx_init(&pipeline_ctx, ir);

  if (TCC_OPT(tcc_state, optimize) > 0)
    tcc_ir_opt_gens_fusion_ex(&pipeline_ctx);

  if (TCC_OPT(tcc_state, opt_indexed_memory))
    tcc_ir_opt_gens_deref_indexed_ex(&pipeline_ctx);

  if (TCC_OPT(tcc_state, opt_disp_fusion))
    tcc_ir_opt_gens_disp_ex(&pipeline_ctx);

  if (TCC_OPT(tcc_state, opt_disp_fusion))
    tcc_ir_opt_add_deref_fold(ir);

  if (TCC_OPT(tcc_state, opt_disp_fusion)) {
    tcc_ir_opt_ctx_invalidate(&pipeline_ctx);
    tcc_ir_opt_gens_chain_ex(&pipeline_ctx);
    tcc_ir_opt_gens_pair_reorder_ex(&pipeline_ctx);
  }

  if (TCC_OPT(tcc_state, optimize) >= 1)
    tcc_ir_opt_call_chain_rename(ir);

  if (TCC_OPT(tcc_state, optimize) >= 1)
    tcc_ir_opt_stackoff_addr_cse(ir);

  if (TCC_OPT(tcc_state, opt_lea_fold))
    tcc_ir_opt_lea_fold(ir);

  if (TCC_OPT(tcc_state, opt_lea_fold))
    tcc_ir_opt_lea_rmw_fold(ir);

  if (TCC_OPT(tcc_state, opt_bool_idempotent)) {
    tcc_ir_opt_ctx_invalidate(&pipeline_ctx);
    tcc_ir_opt_gens_bool_ex(&pipeline_ctx);
  }

  tcc_ir_opt_compact_nops(ir);
  DUMP_IR_AFTER_PASS(ir, "compact_nops_pre_slfwd");

  tcc_ir_opt_ctx_free(&pipeline_ctx);
  dbg_scan_overlap(ir, "P2-after-pipeline_ctx");
}

/* ================================================================== */
/*  Phase 3: store/load forwarding + memory-group passes              */
/* ================================================================== */
static void run_store_load_fwd_passes(TCCIRState *ir)
{
  /* Redirect copied-local-field loads to their source global BEFORE store-load
   * forwarding collapses the copy field-stores; the redirected global loads then
   * CSE with the independent source loads. */
  if (TCC_OPT(tcc_state, opt_store_load_fwd) && !tcc_ir_frame_shared_with_nested(ir))
  {
    tcc_ir_opt_copy_source_load_fwd(ir);
    DUMP_IR_AFTER_PASS(ir, "ZZ_csfwd");
  }
  if (TCC_OPT(tcc_state, opt_store_load_fwd) && !tcc_ir_frame_shared_with_nested(ir))
  {
    IROptCtx esp_ctx;
    tcc_ir_opt_ctx_init(&esp_ctx, ir);
    tcc_ir_opt_run_group(&esp_ctx, &entry_store_group);
    tcc_ir_opt_ctx_free(&esp_ctx);
  }
  DUMP_IR_AFTER_PASS(ir, "entry_store_group");

  if (TCC_OPT(tcc_state, opt_redundant_store))
  {
    tcc_ir_opt_struct_copy_roundtrip_elim(ir);
  }

  if (TCC_OPT(tcc_state, opt_store_load_fwd) && !tcc_ir_frame_shared_with_nested(ir))
  {
    IROptCtx sl_ctx;
    tcc_ir_opt_ctx_init(&sl_ctx, ir);
    tcc_ir_opt_run_group(&sl_ctx, &memory_group);
    tcc_ir_opt_ctx_free(&sl_ctx);
  }
  DUMP_IR_AFTER_PASS(ir, "memory_group");

  if (TCC_OPT(tcc_state, opt_store_load_fwd) && !tcc_ir_frame_shared_with_nested(ir))
  {
    tcc_ir_opt_param_addrof_const_fold(ir);
    DUMP_IR_AFTER_PASS(ir, "ZZ_padrof");
    tcc_ir_opt_local_addrof_const_fold(ir);
    DUMP_IR_AFTER_PASS(ir, "ZZ_ladrof");
    if (TCC_OPT(tcc_state, opt_store_load_fwd))
      tcc_ir_opt_global_sl_fwd(ir);
    DUMP_IR_AFTER_PASS(ir, "ZZ_gslfwd");
    if (TCC_OPT(tcc_state, opt_store_load_fwd))
      tcc_ir_opt_invariant_global_load_hoist(ir);
    DUMP_IR_AFTER_PASS(ir, "ZZ_iglh");
  }
}

/* ================================================================== */
/*  Phase 4: dead-store, call-result, late cleanup                    */
/* ================================================================== */
static void run_dead_store_and_cleanup(TCCIRState *ir)
{
  {
    IROptCtx cr_ctx;
    tcc_ir_opt_ctx_init(&cr_ctx, ir);
    if (TCC_OPT(tcc_state, opt_dead_store))
      tcc_ir_opt_gens_call_result_ex(&cr_ctx);
    tcc_ir_opt_ctx_free(&cr_ctx);
  }

  if (TCC_OPT(tcc_state, opt_dead_store))
    tcc_ir_opt_dead_init_via_call(ir);
  DUMP_IR_AFTER_PASS(ir, "ZZ_dead_init_via_call");

  {
    const IRPassGroup *cleanup_group = &late_cleanup_group;
    IROptCtx cleanup_ctx;
    tcc_ir_opt_ctx_init(&cleanup_ctx, ir);
    tcc_ir_opt_run_group(&cleanup_ctx, cleanup_group);
    tcc_ir_opt_ctx_free(&cleanup_ctx);
    DUMP_IR_AFTER_PASS(ir, "ZZ_late_cleanup_1");

    if (TCC_OPT(tcc_state, opt_dead_store)) {
      for (int iter = 0; iter < 4; iter++) {
        IROptCtx ctx_cr;
        tcc_ir_opt_ctx_init(&ctx_cr, ir);
        int ch = tcc_ir_opt_gens_call_result_ex(&ctx_cr);
        tcc_ir_opt_ctx_free(&ctx_cr);
        if (ch == 0)
          break;
        IROptCtx ctx_lc;
        tcc_ir_opt_ctx_init(&ctx_lc, ir);
        tcc_ir_opt_run_group(&ctx_lc, cleanup_group);
        tcc_ir_opt_ctx_free(&ctx_lc);
      }
    }
  }

  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("memmove_to_indexed_stores"))
    tcc_ir_opt_memmove_to_indexed_stores(ir);
  DUMP_IR_AFTER_PASS(ir, "memmove_to_indexed_stores");
  tcc_ir_opt_compact_nops(ir);

  /* Late, for the reason spelled out below: an early run would hide the reads
   * from the interprocedural const cascades.  Unlike the address CSE it keeps
   * one direct SYMREF lvalue read in the IR, so the post-codegen reader
   * analyses stay sound. */
  if (TCC_OPT(tcc_state, optimize) >= 1)
    tcc_ir_opt_global_deref_cse(ir);

  /* Runs on the single-load shape global_deref_cse produces. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && tcc_ir_opt_bitfield_unit_narrow(ir) > 0)
    tcc_ir_opt_compact_nops(ir);

  /* NOTE: a "late" symbol-address CSE run (lval loads/stores and symref
   * indexed bases rebased onto a hoisted address — see
   * tcc_ir_opt_symaddr_cse_late) is NOT invoked: the TU-level analyses that
   * run AFTER codegen (purity inference, detect_const_result, write
   * summaries, tu_no_readers, post-opt auto-inline marking) all pattern-match
   * SYMREF operand shapes in the final IR.  Hiding accesses behind a vreg
   * base either blinds interprocedural folds (20040629-1 main 11 -> 2214) or
   * risks unsound summaries (a static whose reads became vreg-based looks
   * reader-free to tu_dead_statics).  The remaining duplicate-literal-load
   * gap belongs at the MACHINE level: extend codegen's single-entry
   * cached_global_sym reuse cache instead. */

#ifdef CONFIG_TCC_DEBUG
  if (tcc_state->dump_ir) {
    printf("=== IR AFTER LOOP ROTATION ===\n");
    tcc_ir_show(ir);
    printf("=== END IR AFTER LOOP ROTATION ===\n");
  }
#endif
}

/* ================================================================== */
/*  Phase 5: post-pipeline (pack64, shl32, deref, stack_addr, select) */
/* ================================================================== */
static void run_post_pipeline_passes(TCCIRState *ir)
{
  /* -O0 gating (docs/plans/o0_compile_perf.md §8).  Everything below marked
   * `optimize >= 1` is a pure optimization that also does nothing measurable
   * at -O0: the whole -O0 test suite stays green without them (1804
   * gcc-torture execute + 2628 compile/other tests) AND -O0 .text over the
   * torture corpus moves by +16 B total, while compile time drops ~2.7% on
   * body-heavy TUs.  Each keeps its TCC_DISABLE_PASS knob for bisecting.
   *
   * pack64_implicit is deliberately NOT gated: it is the one pass in this
   * group the -O0 suite depends on (gcc.dg/bitfld-3 computes a wrong result
   * without it), i.e. it currently masks a latent 64-bit bitfield bug in the
   * unoptimized path.  Gating it would expose that bug at -O0; it needs a
   * real fix in the OR/SHL lowering first. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("memmove_to_indexed_stores") &&
      tcc_ir_opt_memmove_to_indexed_stores(ir) > 0)
  {
    DUMP_IR_AFTER_PASS(ir, "memmove_to_indexed_stores_post");
    tcc_ir_opt_compact_nops(ir);
  }

  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("pack64"))
    tcc_ir_opt_pack64(ir);
  if (!tcc_ir_opt_pass_disabled("pack64_implicit"))
    tcc_ir_opt_pack64_implicit(ir); /* ungated on purpose -- see note above */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("pack64_from_stack_stores"))
    tcc_ir_opt_pack64_from_stack_stores(ir);
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("shl32_or_chain"))
    tcc_ir_opt_shl32_or_chain(ir);

  DUMP_IR_AFTER_PASS(ir, "ZZ2_shl32");

  /* Signed power-of-two division strength reduction is handled by ssa:strength. */

  if (TCC_OPT(tcc_state, opt_stack_addr_cse))
    tcc_ir_opt_stack_addr_cse(ir);

  DUMP_IR_AFTER_PASS(ir, "ZZ2_paf");

  if (TCC_OPT(tcc_state, opt_const_prop))
  {
    tcc_ir_opt_cmp_stack_addr_fold(ir);
  }

  DUMP_IR_AFTER_PASS(ir, "ZZ2_dle1");

  if (TCC_OPT(tcc_state, opt_jump_threading))
    tcc_ir_opt_eliminate_fallthrough(ir);

  if (TCC_OPT(tcc_state, opt_copy_prop))
  {
    tcc_ir_opt_var_tmp_fwd(ir);
  }
  DUMP_IR_AFTER_PASS(ir, "ZZ2_vtf");

  dbg_scan_overlap(ir, "R1-before-pack64_taut");
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("pack64_tautology") && tcc_ir_opt_pack64_tautology(ir) > 0)
  {
    if (TCC_OPT(tcc_state, opt_copy_prop))
    {
      tcc_ir_opt_var_tmp_fwd(ir);
    }
  }
  DUMP_IR_AFTER_PASS(ir, "ZZ2_p64t");

  dbg_scan_overlap(ir, "P3-before-cmp_narrow_64");
  dbg_scan_overlap(ir, "R4-just-before-cmp_narrow");
  DUMP_IR_AFTER_PASS(ir, "ZZ2_lge");
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("cmp_narrow_64"))
    tcc_ir_opt_cmp_narrow_64(ir);

  /* Must precede tcc_ir_opt_shift64_dead_half (run from regalloc): narrowing the
   * AND is what makes it a low-only consumer, which is the precondition that
   * pass tests before it can mark the feeding SHR's high half dead. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("and64_narrow"))
    tcc_ir_opt_and64_narrow(ir);

  /* After the mask narrowing above, before shift64_dead_half in regalloc: the
   * shift this folds away is the one that pass would have annotated. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("shift64_extract_ubfx"))
    tcc_ir_opt_shift64_extract_ubfx(ir);
  DUMP_IR_AFTER_PASS(ir, "ZZ2_a64n");

  dbg_scan_overlap(ir, "P4-before-assign_fuse");
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("assign_fuse"))
    tcc_ir_opt_assign_fuse(ir);
  dbg_scan_overlap(ir, "P4b-after-assign_fuse");
  DUMP_IR_AFTER_PASS(ir, "ZZ2_af");

  /* NOT gated: if-conversion is the one pass in this group that pays for
   itself at -O0 -- gating it grew -O0 .text by 12.7% (259,376 -> 292,418 B
   over the 286-object torture corpus).  The other seven are size-neutral
   there (+16 B total) and are gated above. */
  if (!tcc_ir_opt_pass_disabled("select"))
    tcc_ir_opt_select(ir);
  dbg_scan_overlap(ir, "P5-after-select");

  if (TCC_OPT(tcc_state, optimize) > 0)
    tcc_ir_opt_setif_neg_to_select(ir);
  DUMP_IR_AFTER_PASS(ir, "ZZ2_sel");
}

/* ================================================================== */
/*  Compute function properties: global reads, memcpy/memmove usage   */
/* ================================================================== */
static void analyze_function_properties(TCCIRState *ir, Sym *sym, int func_var,
                                         int *nonstatic_global_copier_out)
{
  (void)func_var;
  nocode_wanted = 0;

  int had_aggr_copy = 0;
  int reads_global = 0;
  int has_params = ir && ir->parameters_count > 0;
  if (ir)
  {
    for (int ii = 0; ii < ir->next_instruction_index; ii++)
    {
      IRQuadCompact *q = &ir->compact_instructions[ii];
      if (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID)
      {
        Sym *cs = tcc_ir_op_src1_sym(ir, q);
        const char *cn = cs ? get_tok_str(cs->v, NULL) : NULL;
        if (cn && (strstr(cn, "memmove") || strstr(cn, "memcpy")))
          had_aggr_copy = 1;
      }
      if (!reads_global &&
          (irop_config[q->op].has_dest || irop_config[q->op].has_src1 || irop_config[q->op].has_src2))
      {
        int call_callee = (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID);
        IROperand gops[3];
        gops[0] = tcc_ir_op_get_dest(ir, q);
        gops[1] = call_callee ? IROP_NONE : tcc_ir_get_src1(ir, ii);
        gops[2] = tcc_ir_get_src2(ir, ii);
        for (int j = 0; j < 3; j++)
          if (irop_is_sym(gops[j]) && !irop_is_local(gops[j]))
          {
            reads_global = 1;
            break;
          }
      }
    }
  }
  int nonstatic_global_copier =
      had_aggr_copy && reads_global && has_params && sym && !(sym->type.t & VT_STATIC);
  if (nonstatic_global_copier_out)
    *nonstatic_global_copier_out = nonstatic_global_copier;
}

/* ================================================================== */
/*  Main entry point — target-independent optimization only.          */
/*  Register allocation, stack layout and codegen prep are driven by   */
/*  gen_function (source/backend/generators/), which calls the backend */
/*  RA pipeline after this returns.                                    */
/* ================================================================== */
static int opt_pre_ssa_cfg_cleanup(TCCIRState *ir)
{
  int total = 0;
  const IRPassGroup *cleanup_group = &ra_late_cleanup_group;
  for (int outer = 0; outer < 3; outer++) {
    int ch = 0;
    for (int i = 0; i < 8; i++) {
      int c = tcc_ir_opt_jump_threading(ir);
      c += tcc_ir_opt_bool_diamond_branch(ir);
      c += tcc_ir_opt_eliminate_fallthrough(ir);
      c += tcc_ir_opt_jumpif_invert(ir, 0);
      if (c)
        tcc_ir_opt_compact_nops(ir);
      if (TCC_OPT(tcc_state, opt_dce)) {
        c += tcc_ir_opt_orphan_cmp_elim(ir);
        c += tcc_ir_opt_dce(ir);
      }
      ch += c;
      if (!c)
        break;
    }
    if (outer == 0 && !ch)
      break;
    IROptCtx cl_ctx;
    tcc_ir_opt_ctx_init(&cl_ctx, ir);
    if (TCC_OPT(tcc_state, opt_dead_store))
      ch += tcc_ir_opt_gens_call_result_ex(&cl_ctx);
    ch += tcc_ir_opt_run_group(&cl_ctx, cleanup_group);
    tcc_ir_opt_ctx_free(&cl_ctx);
    total += ch;
    if (!ch)
      break;
  }
  canon_loop_header_branches(ir);
  return total;
}

void tcc_ir_opt_run_pre_ssa_passes(TCCIRState *ir)
{
  int ra_ch;
  dbg_scan_overlap(ir, "ssa_regalloc_entry");

  OPT_FLAT_PASS(ir, ra_ch, "sret_nrvo", TCC_OPT(tcc_state, optimize) > 0, tcc_ir_opt_sret_nrvo(ir));
  OPT_FLAT_PASS(ir, ra_ch, "ssa:mem_init", 1, ssa_opt_mem_init(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:cfg_cleanup",
                TCC_OPT(tcc_state, optimize) >= 1 && TCC_OPT(tcc_state, opt_jump_threading),
                opt_pre_ssa_cfg_cleanup(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:struct_copy_roundtrip", TCC_OPT(tcc_state, opt_redundant_store),
                tcc_ir_opt_struct_copy_roundtrip_elim(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:or_bool_diamond", TCC_OPT(tcc_state, opt_const_prop),
                ssa_opt_or_bool_diamond(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:stack_addr_simplify", TCC_OPT(tcc_state, opt_const_prop),
                tcc_ir_opt_stack_addr_simplify(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:reroll", TCC_OPT(tcc_state, opt_reroll),
                ssa_opt_reroll(ir) ? (tcc_ir_opt_compact_nops(ir), 1) : 0);

  OPT_FLAT_PASS(ir, ra_ch, "ssa:licm", TCC_OPT(tcc_state, opt_licm), ssa_opt_licm(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:loop_rotate", TCC_OPT(tcc_state, optimize) >= 1,
                ssa_opt_loop_rotate(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:licm_global_load", TCC_OPT(tcc_state, opt_licm),
                ssa_opt_licm_global_load(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:licm_field_ptr", TCC_OPT(tcc_state, opt_licm),
                ssa_opt_licm_field_ptr_load(ir));

#ifdef TCC_TARGET_X86_64
  OPT_FLAT_PASS(ir, ra_ch, "ssa:sum_idiom",
                TCC_OPT(tcc_state, optimize) >= 2 && !TCC_OPT(tcc_state, optimize_size),
                tcc_ir_opt_x86_sum_idiom(ir));
#endif

  OPT_FLAT_PASS(ir, ra_ch, "ssa:loop_guard_elim", TCC_OPT(tcc_state, optimize) >= 1,
                tcc_ir_opt_loop_guard_elim(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:bounds_iv", TCC_OPT(tcc_state, optimize) >= 1,
                tcc_ir_opt_bounds_iv(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:first_iter_exit",
                TCC_OPT(tcc_state, optimize) >= 1 && TCC_OPT(tcc_state, opt_const_prop),
                ssa_opt_first_iter_exit(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:ptr_iv_exit_subst",
                TCC_OPT(tcc_state, optimize) >= 1 && TCC_OPT(tcc_state, opt_const_prop),
                ssa_opt_ptr_iv_exit_subst(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:loop_const_sim", TCC_OPT(tcc_state, opt_loop_unroll),
                ssa_opt_loop_const_sim(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:loop_unroll", TCC_OPT(tcc_state, opt_loop_unroll),
                ssa_opt_loop_unroll(ir));
  {
    int unrolled = ra_ch;
    int mid_ch = 0;
    OPT_FLAT_PASS(ir, mid_ch, "ssa:loop_unroll_midexit", TCC_OPT(tcc_state, opt_loop_unroll),
                  ssa_opt_loop_unroll_midexit(ir));
    if (mid_ch)
      OPT_FLAT_PASS(ir, ra_ch, "ssa:loop_unroll", TCC_OPT(tcc_state, opt_loop_unroll),
                    ssa_opt_loop_unroll(ir));
    ra_ch |= unrolled | mid_ch;
  }
  ir->unrolled_table_loads = 0;

  if (ra_ch && TCC_OPT(tcc_state, opt_store_load_fwd) &&
      !tcc_ir_opt_pass_disabled("ssa:slfwd_post_unroll")) {
    if (tcc_ir_opt_sl_forward(ir)) {
      if (TCC_OPT(tcc_state, opt_dead_store)) {
        tcc_ir_opt_dse(ir);
        tcc_ir_opt_dead_local_slot_elim(ir);
        tcc_ir_opt_dead_lea_store_elim(ir);
      }
      tcc_ir_opt_compact_nops(ir);
      tcc_ir_dump_after_pass(ir, "ssa:slfwd_post_unroll");
    }
  }

#ifdef TCC_TARGET_X86_64
  {
    int vz_ch = 0;
    OPT_FLAT_PASS(ir, vz_ch, "ssa:vectorize",
                  TCC_OPT(tcc_state, optimize) >= 2 && !TCC_OPT(tcc_state, optimize_size),
                  tcc_ir_opt_x86_vectorize(ir));
    (void)vz_ch;
  }
#endif

  OPT_FLAT_PASS(ir, ra_ch, "ssa:iv_strength_reduction", TCC_OPT(tcc_state, opt_iv_strength_red),
                ssa_opt_iv_strength_reduction(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:loop_unroll_partial",
                TCC_OPT(tcc_state, opt_loop_unroll) && TCC_OPT(tcc_state, opt_unroll_loops) &&
                    TCC_OPT(tcc_state, optimize) >= 2 && !TCC_OPT(tcc_state, optimize_size),
                ssa_opt_loop_unroll_partial(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:loop_bottom_test", TCC_OPT(tcc_state, optimize) >= 1,
                ssa_opt_loop_bottom_test(ir));

  OPT_FLAT_PASS(ir, ra_ch, "ssa:loop_header_dup", TCC_OPT(tcc_state, optimize) >= 1,
                ssa_opt_loop_header_dup(ir));

  tcc_ir_opt_compact_nops(ir);

  if (tcc_state && TCC_OPT(tcc_state, optimize) > 0)
    tcc_ir_compact_temps(ir);

  ir->sra_var_lo = ir->sra_var_hi = -1;
  ir_opt_frame_ptr_free(ir);
  if (tcc_state && TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("sra")) {
    tcc_ir_opt_sra(ir);
    tcc_ir_dump_after_pass(ir, "sra");
  }
  if (tcc_state && TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("param_home_fwd")) {
    tcc_ir_opt_param_home_fwd(ir);
    tcc_ir_dump_after_pass(ir, "param_home_fwd");
  }
}

int tcc_ir_opt_run_ssa_stage(TCCIRState *ir, struct IRCFG **out_cfg,
                             struct IRSSAState **out_ssa)
{
  tcc_ir_opt_run_pre_ssa_passes(ir);
  if (!tcc_ir_ssa_prepare(ir, out_cfg, out_ssa))
    return 0;
  tcc_ir_opt_run_ssa_pipeline(ir, *out_cfg, *out_ssa);
  return 1;
}

void tcc_ir_opt_run_function_pipeline(TCCIRState *ir, Sym *sym, int func_var,
                                      int *nonstatic_global_copier_out)
{
#ifdef CONFIG_TCC_DEBUG
  if (tcc_state->dump_ir)
  {
    tcc_ir_dump_set_show_physical_regs(0); /* Show only virtual registers */
    printf("=== IR BEFORE OPTIMIZATIONS ===\n");
    tcc_ir_show(ir);
    printf("=== END IR BEFORE OPTIMIZATIONS ===\n");
  }
#endif

  if (TCC_OPT(tcc_state, opt_dead_store) && !tcc_state->ir_late_reopt_phase)
    tcc_ir_collect_tu_static_reads_preopt(ir);

  /* `return A op self(args)` and `return self(args)` as a loop -- at the
   * top level and in the frontend's one-level self-expansions -- before any
   * pass moves the code they were recorded at (infinite_self_recursion.c). */
  if (!tcc_state->ir_late_reopt_phase && tcc_ir_opt_tail_recursion(ir, sym))
    DUMP_IR_AFTER_PASS(ir, "tail_recursion");
  ir->nb_self_exp = 0;

  /* Each switch's dispatch in front of its case bodies, before any pass
   * reads the layout. */
  if (TCC_OPT(tcc_state, optimize) >= 1 && !tcc_ir_opt_pass_disabled("switch_head") && tcc_ir_opt_switch_head(ir))
    DUMP_IR_AFTER_PASS(ir, "switch_head");
  ir->switch_heads_n = 0;

  run_ssa_prep_passes(ir);
  run_early_ssa_stage(ir);
  run_propagation_passes(ir);
  run_opt_pipeline(ir);
  run_store_load_fwd_passes(ir);
  run_dead_store_and_cleanup(ir);
  run_post_pipeline_passes(ir);

  analyze_function_properties(ir, sym, func_var, nonstatic_global_copier_out);
}
