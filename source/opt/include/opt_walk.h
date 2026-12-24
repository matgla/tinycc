/*
 *  TCC IR - Switch-dispatched instruction walk macros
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

#if defined(__GNUC__) || defined(__TINYC__)
#define OPT_WALK_NOINLINE __attribute__((noinline))
#else
#define OPT_WALK_NOINLINE
#endif

/* Single linear scan over `ir->compact_instructions` with compile-time
 * `switch (op)` dispatch.  Avoids per-pass `short first[TCCIR_OP_COUNT]`
 * stack setup and indirect rule-table calls so the compiler can inline the
 * per-opcode arms. */
#define OPT_IR_SWITCH_WALK(ir_expr, idx_var, op_var, ...)                                                              \
  do {                                                                                                                 \
    TCCIRState *_comb_ir = (ir_expr);                                                                                  \
    int _comb_changes = 0;                                                                                             \
    const int _comb_n = _comb_ir->next_instruction_index;                                                              \
    for (int idx_var = 0; idx_var < _comb_n; idx_var++) {                                                              \
      int op_var = _comb_ir->compact_instructions[idx_var].op;                                                         \
      if (op_var == TCCIR_OP_NOP)                                                                                      \
        continue;                                                                                                      \
      switch (op_var) {                                                                                                \
        __VA_ARGS__                                                                                                    \
      default: break;                                                                                                  \
      }                                                                                                                \
    }                                                                                                                  \
    return _comb_changes;                                                                                              \
  } while (0)

#define OPT_FLAT_SWITCH_WALK(ctx, idx_var, op_var, ...) OPT_IR_SWITCH_WALK((ctx)->ir, idx_var, op_var, __VA_ARGS__)

/* Reverse iteration skipping NOPs over [lo .. hi] or a full IROptCtx. */
#define IR_FOR_EACH_INSTR_RANGE_REV(ir, i, hi, lo)                                                                     \
  for (int i = (hi); i >= (lo); i--)                                                                                   \
    if ((ir)->compact_instructions[i].op != TCCIR_OP_NOP)

#define IR_FOR_EACH_INSTR_REV(ctx, i) IR_FOR_EACH_INSTR_RANGE_REV((ctx)->ir, i, (ctx)->n - 1, 0)
