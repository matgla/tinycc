/*
 *  TCC SSA opt - global value numbering (dominator-tree GVN)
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

/* Dominator-tree global value numbering: hash pure instructions by
 * (opcode, operands) and rewrite a redundant instruction dominated by a
 * congruent one into ASSIGN dest = earlier-result.  Returns the number of
 * instructions rewritten. */
int ssa_opt_gvn(struct IRSSAOptCtx *ctx);

/* A call to a PURE or CONST callee repeating an earlier call in its block --
 * same arguments, no memory write in between -- reuses that call's result.
 * Returns the number of calls removed. */
int ssa_opt_pure_call_cse(struct IRSSAOptCtx *ctx);

