/*
 *  TCC IR - the order of the blocks while the code is in SSA form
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

/* While the code is in SSA form a block may stand anywhere: a pass that needs a
 * new one puts it at the end and jumps, so that no instruction moves and the
 * use-def chains, which name instructions by index, stay good.  Code generation
 * does care about the order (a call finds its arguments by scanning back), so
 * the blocks are laid out again when SSA ends.
 *
 * TCC_SHUFFLE_BLOCKS=<seed> checks that the passes keep to this: a random third
 * of the blocks goes to the end before each round of early SSA. */

#define USING_GLOBALS
#include "ir.h"
#include "ssa_opt.h"
#include "opt_loop_utils.h"

TCC_DBG_ENV_INT(shuffle_blocks_seed, "TCC_SHUFFLE_BLOCKS", 0)

/* Rewrite the function with its blocks in `order` (indices into cfg, which is
 * stale afterwards): a path that fell through gets a JUMP, every target follows
 * its block.  Not for a function with a computed goto or an asm goto. */
void ssa_opt_lay_out_blocks(TCCIRState *ir, IRCFG *cfg, const int *order)
{
  const int n = ir->next_instruction_index, nb = cfg->num_blocks;
  int *map = tcc_malloc(sizeof(int) * (n + 1)), w = 0, ns = 0;
  while (ir->next_instruction_index < n + nb + 1)
    insert_instr_at(ir, ir->next_instruction_index, TCCIR_OP_NOP, irop_make_none(), irop_make_none(), irop_make_none());
  IRQuadCompact *spare = tcc_malloc(sizeof *spare * (nb + 1)), *out = tcc_malloc(sizeof *out * (n + nb + 1));
  memcpy(spare, &ir->compact_instructions[n], sizeof *spare * (nb + 1));
  for (int k = 0; k < nb; k++) {
    IRBasicBlock *bb = &cfg->blocks[order[k]];
    for (int i = bb->start_idx; i < bb->end_idx; i++) { map[i] = w; out[w++] = ir->compact_instructions[i]; }
    if (!ir_op_has(out[w - 1].op, IROP_A_NO_FALLTHROUGH) && out[w - 1].op != TCCIR_OP_JUMP &&
        (k + 1 == nb ? order[k] != nb - 1 : order[k + 1] != order[k] + 1)) {
      IRQuadCompact j = spare[ns++];
      j.op = TCCIR_OP_JUMP;
      j.is_jump_target = 0;
      out[w++] = j;
      ir->iroperand_pool[j.operand_base] = irop_make_imm32(-1, bb->end_idx, IROP_BTYPE_INT32);
    }
  }
  map[n] = w;
  memcpy(ir->compact_instructions, out, sizeof *out * w);
  ir->next_instruction_index = w;
  for (int i = 0; i < w; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    q->is_jump_target = 0;
  }
  for (int i = 0; i < w; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) {
      int t = (int)tcc_ir_op_dest_imm(ir, q);
      t = map[t > n ? n : t];
      tcc_ir_op_set_dest(ir, q, irop_make_imm32(-1, t, IROP_BTYPE_INT32));
      if (t < w) ir->compact_instructions[t].is_jump_target = 1;
    }
  }
  for (int s = 0; s < ir->num_switch_tables; s++) {
    TCCIRSwitchTable *t = &ir->switch_tables[s];
    for (int k = -1; k < t->num_entries; k++) {
      int *p = k < 0 ? &t->default_target : &t->targets[k];
      if (*p < 0) continue;
      *p = map[*p > n ? n : *p];
      if (*p < w) ir->compact_instructions[*p].is_jump_target = 1;
    }
  }
  tcc_ir_frame_scope_widen(ir, 0, w);
  tcc_ir_mark_hidden_targets(ir);
  tcc_free(spare);
  tcc_free(out);
  tcc_free(map);
}

static int shuffle_ok(TCCIRState *ir)
{
  if (!shuffle_blocks_seed() || !tcc_state || TCC_OPT(tcc_state, optimize) < 1 || ir->func_has_asm_goto ||
      ir->next_instruction_index < 4)
    return 0;
  for (int i = 0; i < ir->next_instruction_index; i++)
    if (ir->compact_instructions[i].op == TCCIR_OP_IJUMP)
      return 0;
  return 1;
}

/* Moves about a third of the blocks to the end; NULL when it did nothing, else
 * what ssa_opt_unshuffle_blocks needs to lay them out again (it frees it). */
int *ssa_opt_shuffle_blocks(TCCIRState *ir, int *key_n)
{
  if (!shuffle_ok(ir))
    return NULL;
  const int n = ir->next_instruction_index;
  IRCFG *cfg = tcc_ir_cfg_build(ir);
  const int nb = cfg->num_blocks;
  int *order = tcc_malloc(sizeof(int) * nb), no = 0;
  uint8_t *tail = tcc_mallocz(nb);
  int *key = tcc_malloc(sizeof(int) * (*key_n = tcc_ir_fresh_orig_index(ir)));
  for (int i = 0; i < *key_n; i++) key[i] = -1;
  for (int i = 0; i < n; i++)
    if (ir->compact_instructions[i].orig_index >= 0 && ir->compact_instructions[i].orig_index < *key_n && key[ir->compact_instructions[i].orig_index] < 0)
      key[ir->compact_instructions[i].orig_index] = i;
  uint32_t rnd = 2654435761u * (uint32_t)shuffle_blocks_seed() + (uint32_t)n;
  for (int b = 0; b < nb; b++) {
    rnd = rnd * 1103515245u + 12345u;
    tail[b] = b && (rnd >> 16) % 3 == 0;
    if (!tail[b]) order[no++] = b;
  }
  for (int b = 0; b < nb; b++) if (tail[b]) order[no++] = b;
  ssa_opt_lay_out_blocks(ir, cfg, order);
  tcc_free(order); tcc_free(tail); tcc_ir_cfg_free(cfg);
  tcc_ir_dump_after_pass(ir, "shuffle_blocks");
  return key;
}

void ssa_opt_unshuffle_blocks(TCCIRState *ir, int *key, int key_n)
{
  if (!key)
    return;
  IRCFG *cfg = ir->next_instruction_index ? tcc_ir_cfg_build(ir) : NULL;
  if (cfg) {
    const int nb = cfg->num_blocks;
    int *order = tcc_malloc(sizeof(int) * nb), *k = tcc_malloc(sizeof(int) * nb), prev = 0;
    for (int b = 0; b < nb; b++) {
      int v = -1;
      for (int i = cfg->blocks[b].start_idx; i < cfg->blocks[b].end_idx; i++) {
        const int o = ir->compact_instructions[i].orig_index;
        if (o >= 0 && o < key_n && key[o] >= 0) { if (v < 0) v = key[o]; prev = key[o]; }
      }
      k[b] = b ? (v < 0 ? prev : v) : -1;
      int j = b;
      while (j > 0 && k[order[j - 1]] > k[b]) { order[j] = order[j - 1]; j--; }
      order[j] = b;
    }
    ssa_opt_lay_out_blocks(ir, cfg, order);
    tcc_free(order); tcc_free(k); tcc_ir_cfg_free(cfg);
  }
  tcc_free(key);
  tcc_ir_dump_after_pass(ir, "unshuffle_blocks");
}
