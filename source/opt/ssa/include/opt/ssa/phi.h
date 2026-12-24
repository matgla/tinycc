/*
 *  TCC SSA opt - phi simplification (CFG structural pass)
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

/* Eliminate trivial phi nodes:
 *   - all-operand-same-vreg phis -> replace dest with that vreg
 *   - all-self-operand phis -> kept (no incoming value)
 *   - mixed-operand phis -> kept (non-trivial)
 *   - single-operand (degenerate) phis -> replace with operand
 *
 * The replacement bails when a use must keep dest's exact vreg identity
 * (e.g. ARM barrel-shift src2); the phi is kept so phi resolution still
 * materializes it.
 *
 * Returns the number of phis eliminated. */
int ssa_opt_phi_simplify(struct IRSSAOptCtx *ctx);

