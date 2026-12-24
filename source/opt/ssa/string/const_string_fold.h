/*
 *  TCC SSA opt - constant string/memory builtin folding pass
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
struct TCCIRState;

/* SSA-phase folder for strlen/strcmp/... of constant strings. Runs after the
 * address-folding SSA passes so index-computed string addresses that only
 * become constant in SSA (docs/plan_ssa_const_string_fold.md) still fold. */
int tcc_ir_ssa_opt_const_string_fold(struct IRSSAOptCtx *ctx);

