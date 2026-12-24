/*
 *  TCC SSA opt - CMP equality-fact propagation (CFG/dominator pass)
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

/* Walk the dominator tree pushing equality/inequality facts derived from
 * CMP+JEQ / CMP+JNE terminators.  When a dominated block repeats a CMP on the
 * same operand pair, the active fact folds the following JUMPIF to an
 * unconditional JUMP (always taken) or NOP (never taken).  Returns the number
 * of instructions rewritten. */
int ssa_opt_cmp_eq_prop(struct IRSSAOptCtx *ctx);

