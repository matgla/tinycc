/*
 *  TCC IR - SSA SETIF state-mask algebra (ssa:setif_or_taut, ssa:setif_mask_fold)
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

/* Collapse `CMP <bool-chain>, <bool-chain>` (both built from compares of the
 * same operand pair) plus its flag consumer into a single compare of that pair:
 * `(a<b) ^ (a>b)`  ==>  `a != b`  (gcc PR107881). */
int ssa_opt_setif_mask_fold(struct IRSSAOptCtx *ctx);
