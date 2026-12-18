/*
 * function_pipeline.h — Target-independent optimization pipeline entry point
 *
 * Runs every optimization pass that operates on a single function's IR, from
 * propagation through the post-pipeline cleanups, in the documented ordering.
 * This unit is optimization only: register allocation, stack layout and
 * codegen preparation are the backend's job and are driven by gen_function
 * (source/backend/generators/), which calls the backend RA pipeline
 * (regalloc.h) after this returns.
 *
 * See function_pipeline.c for the full pass list.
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

#include "source/ir/core.h"

/* Run the target-independent optimization pipeline on `ir`.
 *
 * Writes *nonstatic_global_copier out (1 if the function copies an aggregate
 * from a non-static global and takes a parameter, used by the inline classify
 * code that follows gen_function).
 *
 * Side-effects: mutates the global `loc` (shrinks the stack frame when
 * optimization eliminates locals); reads tcc_state->optimize and the
 * tcc_state->opt_* feature flags.
 */
struct IRCFG;
struct IRSSAState;

void tcc_ir_opt_run_function_pipeline(TCCIRState *ir, Sym *sym, int func_var,
                                      int *nonstatic_global_copier);
void tcc_ir_opt_run_pre_ssa_passes(TCCIRState *ir);
int tcc_ir_opt_run_ssa_stage(TCCIRState *ir, struct IRCFG **out_cfg,
                             struct IRSSAState **out_ssa);

