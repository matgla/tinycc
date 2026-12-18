/*
 *  TCC IR - Static Single Assignment (SSA)
 *
 *  Copyright (c) 2025-2026 Mateusz Stadnik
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

#ifndef TCC_IR_SSA_H
#define TCC_IR_SSA_H

#include "cfg.h"

struct TCCIRState;

typedef struct IRPhiOperand
{
  int32_t vreg;
  int pred_block;
} IRPhiOperand;

typedef struct IRPhiNode
{
  int32_t dest_vreg;
  int32_t orig_vreg;
  IRPhiOperand *operands;
  int num_operands;
  int cap_operands;
  int btype; /* IROP_BTYPE_* of the original variable */
  uint8_t ldbl;       /* the variable's x87 long double marker (irop ldbl), 0 elsewhere */
  uint8_t is_unsigned; /* irop is_unsigned of the variable (a narrow value's extension on the copies) */
  uint8_t is_complex; /* irop is_complex of the variable: the copies must carry it, or ldbl/complex defs lose their type */
  struct IRPhiNode *next;
} IRPhiNode;

typedef struct IRSSAState
{
  IRCFG *cfg;
  IRPhiNode **block_phis; /* array[num_blocks]: linked list of phis per block */
  int32_t next_ssa_vreg;  /* next available SSA vreg position (TEMP type) */
  uint8_t *is_promotable; /* bitset indexed by VAR position */
  uint8_t *var_store_def_ok; /* per VAR: its widest read in bytes (0xFF for a
                              * non-scalar access).  An INT32 or INT64 slot
                              * STORE at least that wide covers every read, so
                              * rename rewrites it to a fresh-name ASSIGN def;
                              * phi placement consults the same test, so an
                              * upward-exposed (global) var gets phis for its
                              * STORE defs too (ssa_store_slot_def_pos). */
  int num_vars;           /* size of VAR namespace at construct time */
} IRSSAState;

IRSSAState *tcc_ir_ssa_construct(struct TCCIRState *ir, IRCFG *cfg);
void tcc_ir_ssa_rename(struct TCCIRState *ir, IRSSAState *ssa);
int tcc_ir_ssa_prepare(struct TCCIRState *ir, IRCFG **out_cfg,
                       IRSSAState **out_ssa);
void tcc_ir_ssa_deconstruct(struct TCCIRState *ir, IRCFG *cfg, IRSSAState *ssa);
void tcc_ir_ssa_promote_multidef(struct TCCIRState *ir);
void tcc_ir_compact_temps(struct TCCIRState *ir);
void tcc_ir_ssa_free(IRSSAState *ssa);

#endif
