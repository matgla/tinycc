/*
 *  TCC IR — Optimization DSL: Type Definitions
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

#include <stdint.h>

/* Requires ir.h (for IROperand) to be included first. See docs/optimizations/opt_dsl_framework.md. */

/* Which source operand's SSA def PAIR() (opt_dsl_ssa.h) resolves. */
typedef enum {
  IR_PAIR_NONE         = 0,
  IR_PAIR_DEF_OF_SRC1,
  IR_PAIR_DEF_OF_SRC2,
} IRPairLink;

typedef struct {
  IRPairLink  link;        /* which source's def to resolve (NONE = disabled) */
  int         op;          /* required opcode of that def, or -1 for any */
  int         single_use;  /* also require the def's result has exactly one use */
} IROptPairSpec;
