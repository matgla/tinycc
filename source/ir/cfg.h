/*
 *  TCC IR - Control Flow Graph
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

#ifndef TCC_IR_CFG_H
#define TCC_IR_CFG_H

struct TCCIRState;
struct IRQuadCompact;

/* The edge, dominance-frontier and dominator-child lists of all blocks live
 * in one array per kind, owned by the IRCFG (edge_store, df_store,
 * dom_children_store); each block points at its slice, NULL when empty.  A
 * realloc'd list per block (four per block, each rounded up to four ints)
 * plus their capacity fields was ~40% of a CFG's heap bytes (more on the
 * device, where each small block also pays allocator overhead), and two are
 * alive at once through register allocation.  The CFG is read-only once
 * built: nothing outside cfg.c adds an edge. */
#include "small_ir.h"

typedef struct IRBasicBlock
{
  ir_insn_idx_t start_idx;
  ir_insn_idx_t end_idx;
  ir_block_idx_t num_succs;
  ir_block_idx_t num_preds;
  ir_block_idx_t idom;
  ir_block_idx_t rpo_number;
  ir_block_idx_t num_df;
  ir_block_idx_t num_dom_children;
  int *succs;
  int *preds;
  int *dom_frontier;
  int *dom_children;
} IRBasicBlock;

typedef struct IRCFG
{
  IRBasicBlock *blocks;
  int num_blocks;
  int *rpo_order;
  int rpo_count;
  ir_block_idx_t *instr_to_block;
  int num_instrs;
  int *edge_store;         /* every block's succs, then every block's preds */
  int *df_store;           /* every block's dom_frontier */
  int *dom_children_store; /* every block's dom_children */
  /* dominator-tree DFS stamps for O(1) dominance queries; -1 = unreachable */
  int *dom_tin;
  int *dom_tout;
  int dom_dfs_count;
  /* NULL without an IJUMP; else 1 for a block a computed goto may enter (a
   * label's): such a block cannot be duplicated or given a single entry */
  uint8_t *label_block;
} IRCFG;

IRCFG *tcc_ir_cfg_build(struct TCCIRState *ir);
/* 1 for a TRAP or a call to a noreturn callee: ends its block, no fall-through. */
int tcc_ir_cfg_instr_ends_flow(struct TCCIRState *ir, struct IRQuadCompact *q);
void tcc_ir_cfg_free(IRCFG *cfg);
/* An instruction was inserted at `pos` (insert_instr_at) into the block of
 * instruction pos - 1: shift the later blocks' ranges and instr_to_block so
 * the CFG -- and the phis keyed by its blocks -- still describe the IR. */
void tcc_ir_cfg_note_insert(IRCFG *cfg, int pos);
/* Insert inside known block `blk` at `pos` (including `pos == blocks[blk].start_idx`). */
void tcc_ir_cfg_note_insert_in_block(IRCFG *cfg, int pos, int blk);
/* Does the natural loop of back edge latch_b -> header_b hold a block a
 * computed goto may enter?  It cannot be copied (unrolled, rotated) then. */
int tcc_ir_cfg_loop_has_label_block(const IRCFG *cfg, int header_b, int latch_b);
/* Cheap flat pre-scan: false only when the function provably has no back-edge
 * (loop passes may then skip CFG+dominator construction entirely). */
int tcc_ir_cfg_flat_has_backedge(struct TCCIRState *ir);
/* True for a CFG cycle or control flow whose successors are unknown. */
int tcc_ir_cfg_has_cycle(struct TCCIRState *ir);
/* Populate rpo_order/rpo_count only — for consumers that need a dataflow
 * ordering but no dominance (the dominator fixpoint can be quadratic on
 * many-predecessor joins; don't pay it for an ordering). */
void tcc_ir_cfg_compute_rpo(IRCFG *cfg);
void tcc_ir_cfg_compute_dominators(IRCFG *cfg);
void tcc_ir_cfg_compute_dom_frontiers(IRCFG *cfg);
int tcc_ir_cfg_dominates(IRCFG *cfg, int a, int b);

#endif
