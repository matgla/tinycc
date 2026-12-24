/*
 *  TCC IR — Optimization DSL: SSA cross-instruction (pair) support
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

/* SSA-only companion to opt_dsl.h: PAIR() matches a source operand's single SSA
 * def (a def-use peephole's producer) and binds its operands; RETIRE_PAIR()
 * fixes the use lists after a rewrite forwards past the producer.  Include ir.h
 * and ssa_opt.h first.  Do NOT include from flat (pre-SSA) DSL passes — the
 * matchers call the SSA use-def API. */

#include "ssa_opt.h"
#include "opt_dsl_types.h"
#include "opt_dsl_helpers.h"

typedef struct {
  int             idx;    /* index of the defining instruction */
  int             op;     /* its opcode */
  IRSSAVregInfo  *vi;     /* vreg info of the linked source operand */
  IROperand       dest;
  IROperand       src1;
  IROperand       src2;
} OptDslPair;

typedef int (*OptDslSSARule)(IRSSAOptCtx *ctx, int i);

/* Out-of-line SSA DSL runtime helpers (defined in source/opt/ssa/engine/use_def.c). */
IRSSAVregInfo *opt_dsl_pair_find(IRSSAOptCtx *ctx, int i, IROptPairSpec spec);
int opt_dsl_pair_match(IRSSAOptCtx *ctx, int i, IROptPairSpec spec, OptDslPair *out);
void opt_dsl_pair_release(IRSSAOptCtx *ctx, int i, IRSSAVregInfo *pvi, int pidx,
                          IROperand new_linked, int delete_second);
void opt_dsl_pair_retire(IRSSAOptCtx *ctx, int i, const OptDslPair *p,
                         IROperand new_linked, int delete_second);
void opt_dsl_drop_use(IRSSAOptCtx *ctx, const IROperand *op, int i);
void opt_dsl_add_use(IRSSAOptCtx *ctx, const IROperand *op, int i);
int opt_dsl_chain(IRSSAOptCtx *ctx, int i, const OptDslSSARule *rules, int count);

/* PAIR(...) — after MATCH, bind the SSA def of a source operand (pidx/pop/pvi) or bail the dispatch. */
#define PAIR(...) \
  IRSSAVregInfo *pvi; \
  do { \
    const IROptPairSpec _opt_dsl_ps = { __VA_ARGS__ }; \
    pvi = opt_dsl_pair_find(ctx, i, _opt_dsl_ps); \
  } while (0); \
  if (!pvi) \
    return 0; \
  int pidx = pvi->def_instr; \
  IRQuadCompact *_opt_dsl_pq = &ir->compact_instructions[pidx]; \
  int pop = _opt_dsl_pq->op; \
  (void)pidx; (void)pop

/* PBIND(slot) binds the producer's dest/src1/src2 as pdest/psrc1/psrc2; use it directly after PAIR. */
#define PBIND(name) IROperand p##name = tcc_ir_op_get_##name(ir, _opt_dsl_pq)

/* RETIRE_PAIR(new_linked, delete_second) — after the guards, before REWRITE: move use lists off the producer. */
#define RETIRE_PAIR(new_linked, delete_second) \
  opt_dsl_pair_release(ctx, i, pvi, pidx, (new_linked), (delete_second))
