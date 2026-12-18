/*
 *  TCC IR - Internal Header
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

#include <stdbool.h>

/* ============================================================================
 * Include tcc.h first (required for all definitions)
 * This must be included before any other headers to ensure VT_*, etc are defined
 * ============================================================================ */

#define USING_GLOBALS
#include "tcc.h"

/* ============================================================================
 * Module Headers
 * ============================================================================ */

/* Note: tccir.h and tccir_operand.h are already included via tcc.h */
#include "codegen.h"
#include "core.h"
#include "dump.h"
#include "machine_op.h"
#include "op_props.h"
#include "opt.h"
#include "pool.h"
#include "regalloc.h"
#include "ssa.h"
#include "ssa_opt.h"
#include "stack.h"
#include "type.h"
#include "vreg.h"

