/*
 *  TCC SSA opt - constant-fold runtime helper calls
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

#include <stdint.h>

struct IRSSAOptCtx;

/* Fold a call to a bit-op runtime helper (__popcount/__clz/__ctz/__parity
 * si2·di2, ffs/ffsl/ffsll) whose argument is a compile-time constant into that
 * constant.  tcc lowers __builtin_popcount(const) etc. to a helper call; GCC
 * evaluates it at compile time (gcc-execute/builtin-bitops-1).
 * The same for the 64-bit and soft-float helpers of ir_opt_helper_op. */
int tcc_ir_ssa_opt_bitop_const_fold(struct IRSSAOptCtx *ctx);

/* Introspection hook for unit tests: classify a bit-op helper `name` and
 * evaluate it on `val`.  Returns 1 (writes *out) when foldable, else 0. */
int tcc_ir_bitop_const_eval(const char *name, int64_t val, int *out);

