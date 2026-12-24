/*
 *  TCC IR - Direct switch-dispatched instruction combiner walk (OptInstCombine)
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

#include "opt_walk.h"

/* Single linear scan over `ctx->ir` with compile-time `switch (op)` dispatch.
 * Avoids per-pass `short first[TCCIR_OP_COUNT]` stack setup and indirect
 * `IRSSAOptGen` / rule-table calls so GCC can specialize and inline the arms. */
#define OPT_SSA_SWITCH_WALK(ctx, idx_var, op_var, ...) OPT_IR_SWITCH_WALK((ctx)->ir, idx_var, op_var, __VA_ARGS__)
