/*
 *  TCC SSA opt - strength reduction (MUL/UDIV/UMOD by powers of two)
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

/* Single-instruction strength reductions on power-of-two operands:
 *   MUL  x, 2^n -> SHL x, n   (immediate in either source; MUL is commutative)
 *   UDIV x, 2^n -> SHR x, n
 *   UMOD x, 2^n -> AND x, 2^n - 1
 * Returns the number of instructions rewritten. */
int ssa_opt_strength(struct IRSSAOptCtx *ctx);

