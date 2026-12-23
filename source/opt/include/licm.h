/*
 *  TCC IR - Loop-Invariant Code Motion (LICM) Optimization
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

#pragma once

#include "ir.h"
#include "opt.h"

#define LICM_MAX_LOOPS 128

#define LICM_MAX_LOOP_BLOCKS 64

/* Natural loops only. */
typedef struct IRLoop
{
  int header_idx;           /* Header instruction index */
  int start_idx;            /* First instruction in loop */
  int end_idx;              /* Last instruction in loop */
  int preheader_idx;        /* Where to insert hoisted code (-1 if none) */
  int *body_instrs;         /* Instruction indices in the loop body: a contiguous range, so a
                               detected loop points into its IRLoops' shared ramp (never
                               freed per loop) */
  int num_body_instrs;      /* Number of instructions in loop body */
  int body_instrs_capacity; /* Capacity of body_instrs array */
  int depth;                /* Nesting depth */
} IRLoop;

typedef struct IRLoops
{
  IRLoop *loops; /* Array of loops */
  int num_loops; /* Number of loops found */
  int incomplete; /* the cap was reached: not every back edge has its loop */
  int capacity;  /* Capacity of loops array */
  int *ramp;     /* ramp[k] == k for every instruction; each loop's body_instrs is a
                    window of it.  One array per detection instead of one copy of every
                    body -- nested loops in a big function summed to megabytes.  Windows
                    of nested loops overlap, so a shift goes through
                    tcc_ir_loops_shift_bodies (each shared entry once). */
  int ramp_len;  /* entries in ramp */
} IRLoops;

typedef enum TCCFuncPurity
{
  TCC_FUNC_PURITY_UNKNOWN = 0,
  TCC_FUNC_PURITY_IMPURE = 1, /* Has side effects or depends on global state */
  TCC_FUNC_PURITY_PURE = 2,   /* No side effects, result depends only on args */
  TCC_FUNC_PURITY_CONST = 3,  /* PURE + doesn't read memory (only args) */
} TCCFuncPurity;

/* Call after IR generation for the function; never returns UNKNOWN. */
TCCFuncPurity tcc_ir_infer_func_purity(TCCIRState *ir, Sym *func_sym);

void tcc_ir_cache_func_purity(TCCState *s, int func_token, TCCFuncPurity purity);

int tcc_ir_lookup_func_purity(TCCState *s, int func_token);

/* Forget every cached verdict (token numbers start over with the next file). */
void tcc_ir_reset_func_purity_cache(TCCState *s);

/* Checks cache, then attributes, then the well-known-function table. */
int tcc_ir_get_func_purity(TCCIRState *ir, Sym *sym);

/* Returns number of instructions hoisted, or 0 if none. */
int tcc_ir_opt_licm(TCCIRState *ir);

/* Caller owns the result and must free it with tcc_ir_free_loops(); NULL if no loops. */
IRLoops *tcc_ir_opt_licm_ex(TCCIRState *ir);

/* ssa:licm — runs on flat IR before ssa:iv_strength_reduction. */
int ssa_opt_licm(TCCIRState *ir);
int ssa_opt_licm_late(TCCIRState *ir);
int ssa_opt_licm_global_load(TCCIRState *ir);

/* ssa:licm_field_ptr — hoists loop-invariant loads of pointer-typed struct
 * fields (post rotation, right after ssa:licm_global_load). */
int ssa_opt_licm_field_ptr_load(TCCIRState *ir);

/* Must run immediately before register allocation; returns params promoted. */
int tcc_ir_promote_loop_stack_params(TCCIRState *ir);

int tcc_ir_loop_call_promotion_budget(TCCIRState *ir, IRLoops *loops);

/* Natural loops only. */
IRLoops *tcc_ir_detect_loops(TCCIRState *ir);

void tcc_ir_free_loops(IRLoops *loops);

/* After `delta` instructions were inserted at `pos`: add delta to every body
 * entry >= pos of the loops first..num_loops-1 other than `skip` (-1: none).
 * Nested loops share ramp entries; each entry moves once, not once per loop
 * that contains it. */
void tcc_ir_loops_shift_bodies(IRLoops *loops, int first, int skip, int pos, int delta);

int tcc_ir_is_in_loop(IRLoop *loop, int instr_idx);

/* Returns max values hoistable (>= 1) from register pressure over the loop body. */
int tcc_ir_estimate_hoist_budget(TCCIRState *ir, int loop_start, int loop_end, int num_params);
