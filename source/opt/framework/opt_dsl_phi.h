/*
 *  TCC IR - Optimization DSL: SSA phi support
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

#pragma once

#include "ssa_opt.h"
#include "opt_dsl_entry.h"

typedef enum {
  IR_PHI_PATTERN_TRIVIAL,
} IROptPhiPattern;

typedef struct {
  IROptPhiPattern kind;
} IROptPhiPatternSpec;

typedef struct {
  int32_t replacement;
} IROptPhiRewriteSpec;

typedef int (*OptDslPhiRule)(IRSSAOptCtx *ctx, IRPhiNode *phi,
                             IROptPhiRewriteSpec *rewrite);

/* Out-of-line phi DSL runtime helpers (defined in source/opt/ssa/engine/use_def.c). */
int opt_dsl_phi_count(IRSSAOptCtx *ctx, int *operand_count);
int opt_dsl_phi_has_use(IRSSAVregInfo *vi, int block, int slot);
void opt_dsl_phi_remove_use(IRSSAVregInfo *vi, int block, int slot);
int opt_dsl_phi_metadata_valid(IRSSAOptCtx *ctx, int block, IRPhiNode *phi);
int opt_dsl_phi_remove(IRSSAOptCtx *ctx, int block, IRPhiNode **link);
int opt_dsl_phi_match(IRPhiNode *phi, IROptPhiPatternSpec spec, int32_t *replacement);
int opt_dsl_run_phi_rules(IRSSAOptCtx *ctx, const OptDslPhiRule *rules, int count);

/* OPT_GEN_PHI(name) — opens the body opt_dsl_body_##name; tables call opt_dsl_dispatch_##name, which TCC_DISABLE_PASS=gen:name
 * turns off (OPT_DSL_GEN_OFF, opt_dsl.h). */
#define OPT_GEN_PHI(name)                                                                                              \
  static int opt_dsl_body_##name(IRSSAOptCtx *ctx, IRPhiNode *phi, IROptPhiRewriteSpec *rewrite);                      \
  static int opt_dsl_dispatch_##name(IRSSAOptCtx *ctx, IRPhiNode *phi, IROptPhiRewriteSpec *rewrite)                   \
  {                                                                                                                    \
    OPT_DSL_GEN_OFF(name);                                                                                             \
    return opt_dsl_body_##name(ctx, phi, rewrite);                                                                     \
  }                                                                                                                    \
  static int opt_dsl_body_##name(IRSSAOptCtx *ctx, IRPhiNode *phi, IROptPhiRewriteSpec *rewrite)

#define PATTERN_PHI(...) \
  int32_t replacement_vreg = -1; \
  do { \
    const IROptPhiPatternSpec _opt_dsl_phi_pat = { __VA_ARGS__ }; \
    if (!opt_dsl_phi_match(phi, _opt_dsl_phi_pat, &replacement_vreg)) \
      return 0; \
  } while (0); \
  (void)ctx

#define REWRITE_PHI(...) \
  do { \
    const IROptPhiRewriteSpec _opt_dsl_phi_rw = { __VA_ARGS__ }; \
    *rewrite = _opt_dsl_phi_rw; \
    return 1; \
  } while (0)

#define OPT_PHI_ENTRY(name) opt_dsl_dispatch_##name

