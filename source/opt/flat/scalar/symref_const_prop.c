/*
 *  TCC IR - Symref constant propagation (flat pass)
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
/* Relocated flat pass, Branch A [A*]; see docs/plan_legacy_flat_ir_ssa_retire.md */

#define USING_GLOBALS

#include <stdint.h>

#include "ir.h"
#include "opt.h"
#include "opt_engine.h"
#include "opt_utils.h"
#include "opt_du.h"

/* Propagate ASSIGN T <- &S+addend into later TMP uses within a basic block. */
int tcc_ir_opt_symref_const_prop(TCCIRState *ir)
{
  if (!ir || ir->next_instruction_index == 0)
    return 0;

  const int n = ir->next_instruction_index;
  int changes = 0;

  int max_tmp_pos = 0;
  int has_assign_symref = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    if (!irop_config[q->op].has_dest)
      continue;
    int32_t dvr = tcc_ir_op_dest_vreg(ir, q);
    if (TCCIR_DECODE_VREG_TYPE(dvr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    const int pos = TCCIR_DECODE_VREG_POSITION(dvr);
    if (pos > max_tmp_pos)
      max_tmp_pos = pos;
    if (q->op == TCCIR_OP_ASSIGN && !has_assign_symref)
    {
      IROperand src1 = tcc_ir_op_get_src1(ir, q);
      if (irop_is_sym(src1) && !src1.is_lval)
        has_assign_symref = 1;
    }
  }
  if (max_tmp_pos == 0 || !has_assign_symref)
    return 0;

  /* Per-tmp tracked symref. gen 0 means invalid; bumps on block boundaries. */
  typedef struct
  {
    int gen;
    uint32_t pool_idx;
    int btype;
    uint8_t is_unsigned;
  } SymrefTmp;

  SymrefTmp *map = tcc_mallocz(sizeof(SymrefTmp) * (max_tmp_pos + 1));
  int current_gen = 1;
  int *block_start_seen = tcc_mallocz(sizeof(int) * n);
  int block_start_gen = 1;
  ir_opt_mark_block_starts(ir, block_start_seen, block_start_gen, n);

  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];

    if (i != 0 && block_start_seen[i] == block_start_gen)
      current_gen++;

    if (q->op == TCCIR_OP_NOP)
      continue;

    /* Control-flow ops clear the map; do not rewrite their operands. */
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF || q->op == TCCIR_OP_IJUMP ||
        q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID)
    {
      current_gen++;
      continue;
    }
    if (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID)
    {
      current_gen++;
      /* fall through to substitute call argument operands */
    }

    /* An inline asm memory marker ("m") needs the object's ADDRESS as a value:
     * folded to a symbol reference, the backend prints the marker as the symbol
     * text and encodes a pc-relative literal load, which does not reach an
     * object past +/-4 KB (docs/bugs/asm-memory-operand-global-symbol-out-of-
     * pc12-range.md).  Kept as a vreg deref, the address is materialised in a
     * register through the literal pool instead, at any distance -- so the
     * marker is never rewritten, and its temp's definition stays live for DCE
     * (docs/bugs/asm-input-memory-source-drops-symref.md).  The dest record
     * below still runs: an asm write kills a tracked tmp like any other write. */
    const int is_asm_marker = (q->op == TCCIR_OP_ASM_INPUT || q->op == TCCIR_OP_ASM_OUTPUT);

    /* Substitute symref into operand uses (src1, src2).  Skip the dest. */
    for (int slot = 0; slot < 2 && !is_asm_marker; slot++)
    {
      int has = (slot == 0) ? irop_config[q->op].has_src1 : irop_config[q->op].has_src2;
      if (!has)
        continue;
      IROperand opnd = tcc_ir_op_get_src1_or_2(ir, q, slot != 0);
      /* Operand must be a plain vreg (not already a sym/imm operand). */
      if (irop_is_sym(opnd))
        continue;
      int32_t opnd_vr = irop_get_vreg(opnd);
      if (TCCIR_DECODE_VREG_TYPE(opnd_vr) != TCCIR_VREG_TYPE_TEMP)
        continue;
      int pos = TCCIR_DECODE_VREG_POSITION(opnd_vr);
      if (pos > max_tmp_pos || map[pos].gen != current_gen)
        continue;

      /* Replace with a fresh symref operand carrying use-site flags.  A
       * STRUCT operand (a by-value struct argument read through the pointer)
       * keeps its type in u.s.ctype_idx and the symref index in u.s.aux_data
       * (irop_get_symref_ex); written to u.pool_idx, the index overlaid the
       * ctype and aux_data named whatever symbol was there before. */
      const int use_btype = irop_get_btype(opnd);
      if (use_btype == IROP_BTYPE_STRUCT && map[pos].pool_idx > INT16_MAX)
        continue;
      IROperand new_opnd = irop_make_symref(-1, map[pos].pool_idx, opnd.is_lval, use_btype);
      if (use_btype == IROP_BTYPE_STRUCT)
      {
        new_opnd.u.s.ctype_idx = opnd.u.s.ctype_idx;
        new_opnd.u.s.aux_data = (int16_t)map[pos].pool_idx;
      }
      new_opnd.is_unsigned = opnd.is_unsigned;
      /* A _Complex argument read through the pointer stays a pair. */
      new_opnd.is_complex = opnd.is_complex;
      /* Same access, its address spelled as the symbol: keep what is proven
       * about it (not volatile, alignment).  Without NONVOLATILE the load
       * counts as possibly volatile in any function with a volatile or atomic
       * access, and global_init will not fold a const table read through it. */
      if (opnd.is_lval)
        new_opnd.aux = opnd.aux;

      if (slot == 0)
        tcc_ir_set_src1(ir, i, new_opnd);
      else
        tcc_ir_set_src2(ir, i, new_opnd);
      changes++;
    }

    /* Record fresh ASSIGN(symref) defs; any other write to the tmp kills it. */
    if (irop_config[q->op].has_dest)
    {
      int32_t dvr = tcc_ir_op_dest_vreg(ir, q);
      if (TCCIR_DECODE_VREG_TYPE(dvr) == TCCIR_VREG_TYPE_TEMP)
      {
        int pos = TCCIR_DECODE_VREG_POSITION(dvr);
        int recorded = 0;
        if (q->op == TCCIR_OP_ASSIGN)
        {
          IROperand src1 = tcc_ir_op_get_src1(ir, q);
          if (irop_is_sym(src1) && !src1.is_lval && pos <= max_tmp_pos)
          {
            map[pos].gen = current_gen;
            map[pos].pool_idx = irop_get_btype(src1) == IROP_BTYPE_STRUCT ? (uint32_t)(uint16_t)src1.u.s.aux_data
                                                                          : (uint32_t)src1.u.pool_idx;
            map[pos].btype = irop_get_btype(src1);
            map[pos].is_unsigned = src1.is_unsigned;
            recorded = 1;
          }
        }
        /* Not a fresh copy record → this write kills any tracked symref. */
        if (!recorded && pos <= max_tmp_pos && map[pos].gen == current_gen)
          map[pos].gen = 0;
      }
    }
  }

  tcc_free(map);
  tcc_free(block_start_seen);
  return changes;
}

