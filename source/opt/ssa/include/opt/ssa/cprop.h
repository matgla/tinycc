/*
 *  TCC SSA opt - copy/constant propagation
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

struct IRSSAOptCtx;

int ssa_opt_cprop(struct IRSSAOptCtx *ctx);
int ssa_opt_symref_operand_cse(struct IRSSAOptCtx *ctx);
int ssa_opt_var_forward(struct IRSSAOptCtx *ctx);
int ssa_opt_var_to_param_forward(struct IRSSAOptCtx *ctx);
int ssa_opt_const_prop_tmp(struct IRSSAOptCtx *ctx);

