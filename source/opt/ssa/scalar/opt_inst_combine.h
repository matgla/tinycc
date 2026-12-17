/*
 *  TCC IR - Direct switch-dispatched instruction combiner walk (OptInstCombine)
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#pragma once

#include "opt_walk.h"

/* Single linear scan over `ctx->ir` with compile-time `switch (op)` dispatch.
 * Avoids per-pass `short first[TCCIR_OP_COUNT]` stack setup and indirect
 * `IRSSAOptGen` / rule-table calls so GCC can specialize and inline the arms. */
#define OPT_SSA_SWITCH_WALK(ctx, idx_var, op_var, ...) OPT_IR_SWITCH_WALK((ctx)->ir, idx_var, op_var, __VA_ARGS__)
