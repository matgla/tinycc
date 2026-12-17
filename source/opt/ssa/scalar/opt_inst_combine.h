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

/* Single linear scan over `ctx->ir` with compile-time `switch (op)` dispatch.
 * Avoids per-pass `short first[TCCIR_OP_COUNT]` stack setup and indirect
 * `IRSSAOptGen` / rule-table calls so GCC can specialize and inline the arms. */
#define OPT_SSA_SWITCH_WALK(ctx, idx_var, op_var, ...)               \
  do {                                                               \
    TCCIRState *_comb_ir = (ctx)->ir;                                \
    int _comb_changes = 0;                                           \
    const int _comb_n = _comb_ir->next_instruction_index;            \
    for (int idx_var = 0; idx_var < _comb_n; idx_var++) {            \
      int op_var = _comb_ir->compact_instructions[idx_var].op;       \
      if (op_var == TCCIR_OP_NOP)                                    \
        continue;                                                    \
      switch (op_var) {                                              \
        __VA_ARGS__                                                  \
      default: break;                                                \
      }                                                              \
    }                                                                \
    return _comb_changes;                                            \
  } while (0)
