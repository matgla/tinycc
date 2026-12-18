/*
 *  TCC IR - SSA DCE: sub-pass entry points driven by ssa_opt_dce()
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

struct IRSSAOptCtx;

int dce_temp_worklist(struct IRSSAOptCtx *ctx);
int dce_unreachable(struct IRSSAOptCtx *ctx);
int dce_dead_var_stores(struct IRSSAOptCtx *ctx);
int dce_orphan_params(struct IRSSAOptCtx *ctx);
int dce_dead_stackloc_stores(struct IRSSAOptCtx *ctx);
int dce_ret_path_frame_store(struct IRSSAOptCtx *ctx);
int dce_dead_phi_cycles(struct IRSSAOptCtx *ctx);
int dce_dead_overwrite_stores(struct IRSSAOptCtx *ctx);
int dce_dead_global_stores(struct IRSSAOptCtx *ctx);
int dce_var_liveness(struct IRSSAOptCtx *ctx);
