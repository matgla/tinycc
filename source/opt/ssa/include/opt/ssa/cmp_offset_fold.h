/*
 *  TCC IR - SSA CMP constant-offset fold (ssa:cmp_offset_fold)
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

/* Fold CMP+JUMPIF/SELECT when one compared value is the other plus a known
 * integer constant (A = B + K, or a shared base A = X+K1 / B = X+K2), reducing
 * the compare to `delta cond 0`.  Signed / EQ / NE only. */ 
int ssa_opt_cmp_offset_fold(struct IRSSAOptCtx *ctx);
