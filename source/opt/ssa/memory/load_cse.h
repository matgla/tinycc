/*
 *  TCC IR - SSA Global Load CSE + Stack Store-Load Forwarding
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

struct IRBasicBlock;
struct IRCFG;
struct IRSSAOptCtx;
struct TCCIRState;

/* Expose repeated word reads hidden in CMP/ALU operands (works pre- or post-SSA). */
int ssa_opt_expose_cmp_loads(struct TCCIRState *ir);
int ssa_opt_expose_cmp_loads_cfg(struct TCCIRState *ir, struct IRCFG *cfg);
/* Same, for repeated global scalar reads folded into CMP/ALU/indexed-load operands. */
int ssa_opt_expose_sym_loads(struct TCCIRState *ir);
int ssa_opt_expose_sym_loads_cfg(struct TCCIRState *ir, struct IRCFG *cfg);

/* Global-load CSE + stack store-load forwarding on SSA-form IR: canonicalizes
 * addresses (LEA/stack-slot resolution) and folds redundant loads / forwards
 * dominating stores to their loads.  See ir/opt/ssa_opt.h for the driver. */
int ssa_opt_load_cse(struct IRSSAOptCtx *ctx);
