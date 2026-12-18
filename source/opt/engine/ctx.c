/*
 *  TCC IR - Pre-SSA optimization context (IROptCtx)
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
#include "opt_engine.h"
#include "opt_utils.h"
#include "licm.h"

void tcc_ir_opt_ctx_init(IROptCtx *ctx, TCCIRState *ir)
{
  ctx->ir = ir;
  ctx->n = ir->next_instruction_index;
  ctx->generation = 1;
  ctx->du.def = NULL;
  ctx->du_gen = 0;
  ctx->du_mode = IR_DU_MODE_FULL;
  ctx->merge_bitmap = NULL;
  ctx->merge_gen = 0;
  ctx->block_starts = NULL;
  ctx->block_starts_gen = 0;
  ctx->loops = NULL;
  ctx->loops_gen = 0;
  ctx->pass_state = NULL;
  ctx->changes = 0;
  /* A fresh generation count: whatever the feature cache holds is from another life. */
  ir->fn_features_gen = 0;
  ir->opt_generation = 0;
}

void tcc_ir_opt_ctx_free(IROptCtx *ctx)
{
  ctx->ir->fn_features_gen = 0;
  ctx->ir->opt_generation = 0;
  if (ctx->du.def) {
    tcc_free(ctx->du.def);
    ctx->du.def = NULL;
  }
  if (ctx->merge_bitmap) {
    tcc_free(ctx->merge_bitmap);
    ctx->merge_bitmap = NULL;
  }
  if (ctx->block_starts) {
    tcc_free(ctx->block_starts);
    ctx->block_starts = NULL;
  }
  if (ctx->loops) {
    tcc_ir_free_loops(ctx->loops);
    ctx->loops = NULL;
  }
}

void tcc_ir_opt_ctx_invalidate(IROptCtx *ctx)
{
  ctx->generation++;
  ctx->n = ctx->ir->next_instruction_index;
  /* What the cached analyses held is stale now and rebuilt on the next ask:
   * kept until then, it sat under the passes that never ask (SRA held the
   * peak of a Zig kernel compile over 0.1 MB of a stale frame-pointer map). */
  if (ctx->du.def)
  {
    tcc_free(ctx->du.def);
    ctx->du.def = NULL;
  }
  ir_opt_frame_ptr_free(ctx->ir);
}

const IROptDU *tcc_ir_opt_ctx_require_du(IROptCtx *ctx)
{
  return tcc_ir_opt_ctx_require_du_mode(ctx, ctx->du_mode);
}

const IROptDU *tcc_ir_opt_ctx_require_du_mode(IROptCtx *ctx, uint8_t mode)
{
  if (ctx->du_gen != ctx->generation || ctx->du.mode != mode) {
    if (ctx->du.def)
      tcc_free(ctx->du.def);
    ir_opt_du_build_mode(ctx->ir, &ctx->du, mode);
    ctx->du_gen = ctx->generation;
    ctx->du_mode = mode;
  }
  return &ctx->du;
}

const uint8_t *tcc_ir_opt_ctx_require_merge(IROptCtx *ctx)
{
  if (ctx->merge_gen != ctx->generation) {
    if (ctx->merge_bitmap)
      tcc_free(ctx->merge_bitmap);
    ctx->merge_bitmap = ir_opt_build_merge_bitmap(ctx->ir, ctx->n);
    ctx->merge_gen = ctx->generation;
  }
  return ctx->merge_bitmap;
}

const uint8_t *tcc_ir_opt_ctx_require_block_starts(IROptCtx *ctx)
{
  if (ctx->block_starts_gen != ctx->generation) {
    if (ctx->block_starts)
      tcc_free(ctx->block_starts);
    ctx->block_starts = ir_opt_build_block_starts_bitmap(ctx->ir, ctx->n);
    ctx->block_starts_gen = ctx->generation;
  }
  return ctx->block_starts;
}

IRLoops *tcc_ir_opt_ctx_require_loops(IROptCtx *ctx)
{
  if (ctx->loops_gen != ctx->generation) {
    if (ctx->loops)
      tcc_ir_free_loops(ctx->loops);
    ctx->loops = tcc_ir_detect_loops(ctx->ir);
    ctx->loops_gen = ctx->generation;
  }
  return ctx->loops;
}

