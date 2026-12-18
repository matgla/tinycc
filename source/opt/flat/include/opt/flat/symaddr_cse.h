/*
 *  TCC IR - Global Symbol Address CSE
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

#ifndef TCC_OPT_FLAT_SYMADDR_CSE_H
#define TCC_OPT_FLAT_SYMADDR_CSE_H

#include "opt_engine.h"

int tcc_ir_opt_symaddr_cse_ex(struct IROptCtx *ctx);
int tcc_ir_opt_symaddr_cse(struct TCCIRState *ir);
int tcc_ir_opt_symaddr_cse_late(struct TCCIRState *ir);

#endif
