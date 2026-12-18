/*
 *  TCC IR - Control Flow Graph and Dominator Tree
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

#define USING_GLOBALS
#include "ir.h"
#include "cfg.h"
#include "memory/small_sequence.h"
#include "memory/unique_ptr.h"
#include "opt.h"

typedef struct IRCycleWork
{
  int indegree;
  int queued_block;
} IRCycleWork;

TCC_SMALL_SEQUENCE_DEFINE(IRCycleSequence, IRCycleWork, 32)

/* Edges are enumerated twice (cfg_build_edges): the counting pass bumps the
 * counts only, sizing every block's slice of cfg->edge_store; the filling
 * pass stores them.  A duplicate successor is counted but not stored (its
 * slice keeps the unused slot); the pred is recorded either way, as before. */
static void cfg_add_edge(IRCFG *cfg, int from, int to, int fill)
{
  IRBasicBlock *fb = &cfg->blocks[from];
  IRBasicBlock *tb = &cfg->blocks[to];
  if (!fill) {
    fb->num_succs++;
    tb->num_preds++;
    return;
  }
  /* Avoid duplicate successor edges */
  for (int i = 0; i < fb->num_succs; i++)
    if (fb->succs[i] == to)
      goto add_pred;
  fb->succs[fb->num_succs++] = to;
add_pred:
  tb->preds[tb->num_preds++] = from;
}

/* An instruction control never continues past: a TRAP, or a call to a
 * provably noreturn callee (the predicate DCE already trusts).  It ends its
 * block with no fall-through successor, so the cold block of a panic guard
 * does not become a predecessor of the code after the guard. */
int tcc_ir_cfg_instr_ends_flow(TCCIRState *ir, IRQuadCompact *q)
{
  if (q->op == TCCIR_OP_TRAP)
    return 1;
  if (q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
    return 0;
  return tcc_ir_callee_is_noreturn(tcc_ir_op_src1_sym(ir, q));
}

/* lbl[0..nlbl): the blocks of the function's labels, the successors of an
 * IJUMP (a computed goto reaches any label whose address was taken). */
static void cfg_build_edges(TCCIRState *ir, IRCFG *cfg, int fill, const int *lbl, int nlbl)
{
  int n = cfg->num_instrs;
  /* Filling a switch block's edges: seen[to] == b once `to` is a successor
   * of b, which the scan in cfg_add_edge would find in O(cases). */
  int *seen = NULL;
  for (int b = 0; b < cfg->num_blocks; b++) {
    int last = cfg->blocks[b].end_idx - 1;
    if (last < cfg->blocks[b].start_idx)
      continue;
    IRQuadCompact *q = &ir->compact_instructions[last];

    if (q->op == TCCIR_OP_JUMP) {
      int target = (int)tcc_ir_op_dest_imm(ir, q);
      if (target >= 0 && target < n)
        cfg_add_edge(cfg, b, cfg->instr_to_block[target], fill);
    }
    else if (q->op == TCCIR_OP_JUMPIF) {
      int target = (int)tcc_ir_op_dest_imm(ir, q);
      if (target >= 0 && target < n)
        cfg_add_edge(cfg, b, cfg->instr_to_block[target], fill);
      if (b + 1 < cfg->num_blocks)
        cfg_add_edge(cfg, b, b + 1, fill);
    }
    else if (q->op == TCCIR_OP_INLINE_ASM) {
      for (int k = 0, target; (target = tcc_ir_asm_goto_target(ir, q, k)) >= 0; k++)
        if (target < n)
          cfg_add_edge(cfg, b, cfg->instr_to_block[target], fill);
      if (b + 1 < cfg->num_blocks)
        cfg_add_edge(cfg, b, b + 1, fill);
    }
    else if (q->op == TCCIR_OP_SWITCH_TABLE) {
      int table_id = (int)tcc_ir_op_src2_imm(ir, q);
      if (table_id >= 0 && table_id < ir->num_switch_tables) {
        TCCIRSwitchTable *table = &ir->switch_tables[table_id];
        if (fill && !seen) {
          seen = tcc_malloc(cfg->num_blocks * sizeof(int));
          for (int i = 0; i < cfg->num_blocks; i++)
            seen[i] = -1;
        }
        for (int ti = 0; ti < table->num_entries; ti++) {
          int target = table->targets[ti];
          if (target < 0 || target >= n)
            continue;
          int to = cfg->instr_to_block[target];
          if (!fill) {
            cfg_add_edge(cfg, b, to, 0);
            continue;
          }
          IRBasicBlock *fb = &cfg->blocks[b];
          if (seen[to] != b) {
            seen[to] = b;
            fb->succs[fb->num_succs++] = to;
          }
          cfg->blocks[to].preds[cfg->blocks[to].num_preds++] = b;
        }
      }
    }
    else if (q->op == TCCIR_OP_IJUMP) {
      for (int k = 0; k < nlbl; k++)
        cfg_add_edge(cfg, b, lbl[k], fill);
    }
    else if (q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID ||
             tcc_ir_cfg_instr_ends_flow(ir, q)) {
      /* no successors */
    }
    else {
      if (b + 1 < cfg->num_blocks)
        cfg_add_edge(cfg, b, b + 1, fill);
    }
  }
  tcc_free(seen);
}

int tcc_ir_cfg_loop_has_label_block(const IRCFG *cfg, int header_b, int latch_b)
{
  if (!cfg || !cfg->label_block)
    return 0;
  if (cfg->label_block[header_b] || cfg->label_block[latch_b])
    return 1;
  /* the blocks reaching the latch without passing the header */
  unique_ptr(uint8_t) seen = tcc_mallocz(cfg->num_blocks);
  unique_ptr(int) stack = tcc_malloc(sizeof(int) * cfg->num_blocks);
  int sp = 0, found = 0;
  seen[header_b] = seen[latch_b] = 1;
  stack[sp++] = latch_b;
  while (sp > 0 && !found) {
    const IRBasicBlock *bb = &cfg->blocks[stack[--sp]];
    for (int i = 0; i < bb->num_preds && !found; i++) {
      int p = bb->preds[i];
      if (p < 0 || p >= cfg->num_blocks || seen[p])
        continue;
      seen[p] = 1;
      found = cfg->label_block[p];
      stack[sp++] = p;
    }
  }
  return found;
}

int tcc_ir_cfg_flat_has_backedge(TCCIRState *ir)
{
  if (!ir)
    return 0;
  int n = ir->next_instruction_index;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_INLINE_ASM)
      for (int k = 0, target; (target = tcc_ir_asm_goto_target(ir, q, k)) >= 0; k++)
        if (target <= i)
          return 1;
    if (q->op == TCCIR_OP_IJUMP || q->op == TCCIR_OP_SWITCH_TABLE || q->op == TCCIR_OP_SWITCH_LOAD)
      return 1;
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) {
      int target = (int)tcc_ir_op_dest_imm(ir, q);
      if (target >= 0 && target <= i)
        return 1;
    }
  }
  return 0;
}

int tcc_ir_cfg_has_cycle(TCCIRState *ir)
{
  if (!tcc_ir_cfg_flat_has_backedge(ir))
    return 0;
  for (int i = 0; i < ir->next_instruction_index; i++) {
    int op = ir->compact_instructions[i].op;
    if (op == TCCIR_OP_IJUMP || op == TCCIR_OP_SWITCH_TABLE || op == TCCIR_OP_SWITCH_LOAD)
      return 1;
  }

  unique_ptr(IRCFG) cfg = tcc_ir_cfg_build(ir);
  if (!cfg)
    return 0;
  small_sequence(IRCycleSequence) work = {0};
  int has_cycle = 1;
  if (IRCycleSequence_init(&work, cfg->num_blocks) == 0) {
    IRCycleWork *nodes = IRCycleSequence_data(&work);
    for (int b = 0; b < cfg->num_blocks; b++) {
      IRBasicBlock *block = &cfg->blocks[b];
      for (int s = 0; s < block->num_succs; s++)
        nodes[block->succs[s]].indegree++;
    }
    int head = 0, tail = 0;
    for (int b = 0; b < cfg->num_blocks; b++)
      if (nodes[b].indegree == 0)
        nodes[tail++].queued_block = b;
    while (head < tail) {
      IRBasicBlock *block = &cfg->blocks[nodes[head++].queued_block];
      for (int s = 0; s < block->num_succs; s++) {
        int successor = block->succs[s];
        if (--nodes[successor].indegree == 0)
          nodes[tail++].queued_block = successor;
      }
    }
    has_cycle = tail != cfg->num_blocks;
  }
  tcc_ir_cfg_free(unique_ptr_release(cfg));
  return has_cycle;
}

IRCFG *tcc_ir_cfg_build(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  if (n == 0)
    return NULL;

  IRCFG *cfg = tcc_mallocz(sizeof(IRCFG));
  cfg->num_instrs = n;

  /* Recompute jump targets from scratch — don't trust stale flags. */
  uint8_t *is_leader = tcc_mallocz(n);
  is_leader[0] = 1;
  int has_ijump = 0;
  for (int i = 0; i < n; i++) {
    IRQuadCompact *q = &ir->compact_instructions[i];
    has_ijump |= q->op == TCCIR_OP_IJUMP;
    if (q->op == TCCIR_OP_INLINE_ASM)
      for (int k = 0, target; (target = tcc_ir_asm_goto_target(ir, q, k)) >= 0; k++)
        if (target < n)
          is_leader[target] = 1;
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF) {
      int target = (int)tcc_ir_op_dest_imm(ir, q);
      if (target >= 0 && target < n) {
        is_leader[target] = 1;
      }
    }
    /* Switch case/default targets must be leaders; otherwise SCCP folds
     * values along the wrong chain via merged blocks. */
    if (q->op == TCCIR_OP_SWITCH_TABLE) {
      int table_id = (int)tcc_ir_op_src2_imm(ir, q);
      if (table_id >= 0 && table_id < ir->num_switch_tables) {
        TCCIRSwitchTable *table = &ir->switch_tables[table_id];
        for (int ti = 0; ti < table->num_entries; ti++) {
          int target = table->targets[ti];
          if (target >= 0 && target < n)
            is_leader[target] = 1;
        }
        if (table->default_target >= 0 && table->default_target < n)
          is_leader[table->default_target] = 1;
      }
    }
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF ||
        q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID ||
        q->op == TCCIR_OP_IJUMP || q->op == TCCIR_OP_SWITCH_TABLE ||
        (q->op == TCCIR_OP_INLINE_ASM && tcc_ir_asm_goto_target(ir, q, 0) >= 0) ||
        tcc_ir_cfg_instr_ends_flow(ir, q)) {
      if (i + 1 < n) {
        is_leader[i + 1] = 1;
      }
    }
  }

  /* A computed goto enters at a label no jump names: each label starts a
   * block, which every IJUMP leads to.  Without the edges, a value set
   * before a label dominated its reads after it, and a pass forwarded it
   * into the loop the computed goto closes. */
  if (has_ijump)
    for (int k = 0; k < ir->label_count; k++) {
      const int p = ir->label_pos[IR_LABEL_WORDS * k + 1];
      if (p >= 0 && p < n)
        is_leader[p] = 1;
    }

  /* Count blocks */
  int nb = 0;
  for (int i = 0; i < n; i++)
    if (is_leader[i])
      nb++;

  if (nb > TCC_IR_MAX_BLOCKS || n > TCC_IR_ORIG_INDEX_MAX)
    tcc_error("function too large: %d basic blocks, %d IR instructions", nb, n);
  cfg->blocks = tcc_hot_mallocz(nb * sizeof(IRBasicBlock));
  cfg->instr_to_block = tcc_hot_mallocz(n * sizeof(ir_block_idx_t)); /* every entry written below */

  /* Create blocks */
  int bi = -1;
  for (int i = 0; i < n; i++) {
    if (is_leader[i]) {
      if (bi >= 0)
        cfg->blocks[bi].end_idx = i;
      bi++;
      cfg->blocks[bi].start_idx = i;
      cfg->blocks[bi].idom = -1;
      cfg->blocks[bi].rpo_number = -1;
    }
    cfg->instr_to_block[i] = bi;
  }
  if (bi >= 0)
    cfg->blocks[bi].end_idx = n;
  cfg->num_blocks = bi + 1;

  tcc_free(is_leader);

  /* The label blocks an IJUMP leads to, each once. */
  int nlbl = 0;
  int *lbl = NULL;
  if (has_ijump && ir->label_count > 0) {
    lbl = tcc_malloc(sizeof(int) * ir->label_count);
    for (int k = 0; k < ir->label_count; k++) {
      const int p = ir->label_pos[IR_LABEL_WORDS * k + 1];
      if (p < 0 || p >= n)
        continue;
      int b = cfg->instr_to_block[p];
      if (!cfg->label_block)
        cfg->label_block = tcc_mallocz(cfg->num_blocks);
      if (!cfg->label_block[b])
        lbl[nlbl++] = b;
      cfg->label_block[b] = 1;
    }
  }

  /* Build edges: count, carve each block's slices out of one array, fill. */
  cfg_build_edges(ir, cfg, 0, lbl, nlbl);
  int total_edges = 0;
  for (int b = 0; b < cfg->num_blocks; b++)
    total_edges += cfg->blocks[b].num_succs + cfg->blocks[b].num_preds;
  cfg->edge_store = total_edges ? tcc_malloc(total_edges * sizeof(int)) : NULL;
  int *slot = cfg->edge_store;
  for (int b = 0; b < cfg->num_blocks; b++) {
    IRBasicBlock *bb = &cfg->blocks[b];
    bb->succs = bb->num_succs ? slot : NULL;
    slot += bb->num_succs;
    bb->num_succs = 0;
  }
  for (int b = 0; b < cfg->num_blocks; b++) {
    IRBasicBlock *bb = &cfg->blocks[b];
    bb->preds = bb->num_preds ? slot : NULL;
    slot += bb->num_preds;
    bb->num_preds = 0;
  }
  cfg_build_edges(ir, cfg, 1, lbl, nlbl);
  tcc_free(lbl);

  return cfg;
}

void tcc_ir_cfg_note_insert(IRCFG *cfg, int pos)
{
  if (!cfg || pos <= 0 || pos > cfg->num_instrs)
    return;
  for (int b = 0; b < cfg->num_blocks; b++)
  {
    IRBasicBlock *bb = &cfg->blocks[b];
    if (bb->start_idx >= pos)
      bb->start_idx++;
    if (bb->end_idx >= pos)
      bb->end_idx++;
  }
  ir_block_idx_t *m = tcc_hot_realloc(cfg->instr_to_block, (size_t)(cfg->num_instrs + 1) * sizeof(ir_block_idx_t));
  memmove(m + pos + 1, m + pos, (size_t)(cfg->num_instrs - pos) * sizeof(ir_block_idx_t));
  m[pos] = m[pos - 1];
  cfg->instr_to_block = m;
  cfg->num_instrs++;
}

void tcc_ir_cfg_note_insert_in_block(IRCFG *cfg, int pos, int blk)
{
  if (!cfg || pos < 0 || pos > cfg->num_instrs || blk < 0 || blk >= cfg->num_blocks)
    return;
  for (int b = 0; b < cfg->num_blocks; b++)
  {
    IRBasicBlock *bb = &cfg->blocks[b];
    if (b == blk)
    {
      bb->end_idx++;
    }
    else if (b > blk)
    {
      bb->start_idx++;
      bb->end_idx++;
    }
  }
  ir_block_idx_t *m = tcc_hot_realloc(cfg->instr_to_block, (size_t)(cfg->num_instrs + 1) * sizeof(ir_block_idx_t));
  memmove(m + pos + 1, m + pos, (size_t)(cfg->num_instrs - pos) * sizeof(ir_block_idx_t));
  m[pos] = (ir_block_idx_t)blk;
  cfg->instr_to_block = m;
  cfg->num_instrs++;
}

void tcc_ir_cfg_free(IRCFG *cfg)
{
  if (!cfg)
    return;
  tcc_free(cfg->edge_store);
  tcc_free(cfg->label_block);
  tcc_free(cfg->df_store);
  tcc_free(cfg->dom_children_store);
  tcc_hot_free(cfg->blocks);
  tcc_free(cfg->rpo_order);
  tcc_hot_free(cfg->instr_to_block);
  tcc_free(cfg->dom_tin);
  tcc_free(cfg->dom_tout);
  tcc_free(cfg);
}

/* Iterative DFS for reverse postorder.  Public: consumers that only need
 * rpo_order/rpo_count (e.g. a plain dataflow ordering) call this instead of
 * tcc_ir_cfg_compute_dominators, whose fixpoint is quadratic on
 * many-predecessor join blocks and was being paid just for this ordering. */
void tcc_ir_cfg_compute_rpo(IRCFG *cfg)
{
  if (!cfg)
    return;
  int nb = cfg->num_blocks;
  if (nb == 0)
    return;
  tcc_free(cfg->rpo_order);
  cfg->rpo_order = NULL;
  cfg->rpo_count = 0;

  uint8_t *visited = tcc_mallocz(nb);
  int *postorder = tcc_malloc(nb * sizeof(int)); /* written before read */
  int po_count = 0;

  /* Explicit-stack DFS */
  typedef struct { int block; int ci; } DFSFrame;
  DFSFrame *stack = tcc_malloc(nb * sizeof(DFSFrame));
  int sp = 0;

  visited[0] = 1;
  stack[sp++] = (DFSFrame){0, 0};

  while (sp > 0) {
    DFSFrame *top = &stack[sp - 1];
    IRBasicBlock *bb = &cfg->blocks[top->block];
    if (top->ci < bb->num_succs) {
      int s = bb->succs[top->ci];
      top->ci++;
      if (s >= 0 && s < nb && !visited[s]) {
        visited[s] = 1;
        stack[sp++] = (DFSFrame){s, 0};
      }
    }
    else {
      postorder[po_count++] = top->block;
      sp--;
    }
  }

  /* Reverse postorder */
  cfg->rpo_order = tcc_malloc(po_count * sizeof(int));
  cfg->rpo_count = po_count;
  for (int i = 0; i < po_count; i++) {
    int b = postorder[po_count - 1 - i];
    cfg->rpo_order[i] = b;
    cfg->blocks[b].rpo_number = i;
  }

  tcc_free(visited);
  tcc_free(postorder);
  tcc_free(stack);
}

/* Semidominator EVAL with iterative path compression (simple unbalanced
 * Lengauer-Tarjan forest).  Returns the label of minimum semi on the ancestor
 * path of v, excluding the forest root; an unlinked v returns itself.
 * `stk` is caller scratch of at least np ints (avoids recursion: the ancestor
 * chain can be as deep as the function has blocks). */
static int cfg_snca_eval(int v, int *ancestor, int *label, const int *semi, int *stk)
{
  if (ancestor[v] < 0)
    return v;
  /* collect the not-yet-compressed path v .. child-of-root */
  int sp = 0, u = v;
  while (ancestor[ancestor[u]] >= 0) {
    stk[sp++] = u;
    u = ancestor[u];
  }
  /* unwind top-down so each node merges an already-compressed ancestor */
  while (sp > 0) {
    int x = stk[--sp];
    int a = ancestor[x];
    if (semi[label[a]] < semi[label[x]])
      label[x] = label[a];
    ancestor[x] = ancestor[a];
  }
  return label[v];
}

void tcc_ir_cfg_compute_dominators(IRCFG *cfg)
{
  if (!cfg || cfg->num_blocks == 0)
    return;

  tcc_ir_cfg_compute_rpo(cfg);

  /* Entry dominates itself */
  cfg->blocks[0].idom = 0;

  /* Lengauer-Tarjan semidominators + semi-NCA construction, replacing the
   * Cooper-Harvey-Kennedy fixpoint: CHK's intersect re-walks idom chains,
   * which is quadratic on a many-predecessor join block over a deep
   * dominator chain — an 8k-pred `goto` ladder spent 25% of its whole
   * compile in the fixpoint.  The dominator tree is unique, so the result
   * is identical to CHK's; only the construction cost changes (path
   * compression makes the pred sweep near-linear).
   *
   * Every array below is indexed by DFS preorder number over the succ
   * edges; `vertex` maps preorder back to block index.  Unreachable blocks
   * are never visited and keep idom == -1, exactly as under CHK, whose
   * reachable set (rpo over the same succ edges) is the same. */
  int nb = cfg->num_blocks;
  /* One block for everything below: a CFG builds these on every pass that asks, 8000
   * times in eight units, and each array was its own trip through malloc. */
  typedef struct { int block; int ci; } DomFrame;
  int *scratch = tcc_malloc(sizeof(int) * (size_t)nb * 7 + sizeof(DomFrame) * (size_t)nb);
  if (nb > 1) {
    int *pre = scratch;          /* block -> preorder, -1 unreachable */
    int *vertex = scratch + nb;  /* preorder -> block */
    int *parent = vertex + nb;   /* preorder -> preorder of DFS parent */
    for (int i = 0; i < nb; i++)
      pre[i] = -1;

    int *semi = parent + nb, *ancestor = semi + nb, *label = ancestor + nb, *estk = label + nb;
    DomFrame *stack = (DomFrame *)(estk + nb);
    int sp = 0, np = 0;
    pre[0] = 0; vertex[0] = 0; parent[0] = 0; np = 1;
    stack[sp++] = (DomFrame){0, 0};
    while (sp > 0) {
      DomFrame *top = &stack[sp - 1];
      IRBasicBlock *bb = &cfg->blocks[top->block];
      if (top->ci < bb->num_succs) {
        int s = bb->succs[top->ci];
        top->ci++;
        if (s >= 0 && s < nb && pre[s] < 0) {
          pre[s] = np; vertex[np] = s; parent[np] = pre[top->block];
          np++;
          stack[sp++] = (DomFrame){s, 0};
        }
      } else {
        sp--;
      }
    }

    /* Semidominators, processing vertices in decreasing preorder.  The
     * uniform eval covers both theorem cases: an unlinked (smaller-preorder)
     * pred still has semi == its own preorder, so eval returning it yields
     * exactly the pred's number. */
    for (int i = 0; i < np; i++) {
      semi[i] = i;
      ancestor[i] = -1;
      label[i] = i;
    }
    for (int w = np - 1; w >= 1; w--) {
      IRBasicBlock *bb = &cfg->blocks[vertex[w]];
      for (int pi = 0; pi < bb->num_preds; pi++) {
        int p = bb->preds[pi];
        if (p < 0 || p >= nb || pre[p] < 0)
          continue; /* unreachable pred contributes nothing (CHK skipped it too) */
        int u = cfg_snca_eval(pre[p], ancestor, label, semi, estk);
        if (semi[u] < semi[w])
          semi[w] = semi[u];
      }
      ancestor[w] = parent[w]; /* LINK(parent, w) */
    }

    /* Semi-NCA: idom(w) = NCA(parent(w), sdom(w)) on the partially built
     * idom tree.  Preorder processing makes every consulted ancestor's idom
     * final; the ascent target strictly decreases, bounded by the root. */
    int *idom_pre = ancestor; /* reuse: linking is done */
    idom_pre[0] = 0;
    for (int w = 1; w < np; w++) {
      int a = parent[w];
      while (a > semi[w])
        a = idom_pre[a];
      idom_pre[w] = a;
      cfg->blocks[vertex[w]].idom = vertex[a];
    }

  }

  /* Pre/post-order stamps over the idom tree for O(1) dominance queries. */
  {
    int nb = cfg->num_blocks;
    tcc_free(cfg->dom_tin);
    tcc_free(cfg->dom_tout);
    cfg->dom_tin = tcc_malloc(sizeof(int) * nb);
    cfg->dom_tout = tcc_malloc(sizeof(int) * nb);
    cfg->dom_dfs_count = nb;
    for (int i = 0; i < nb; i++) { cfg->dom_tin[i] = -1; cfg->dom_tout[i] = -1; }

    int *ccount = scratch;
    memset(ccount, 0, sizeof(int) * nb);
    for (int ri = 0; ri < cfg->rpo_count; ri++) {
      int b = cfg->rpo_order[ri];
      int p = cfg->blocks[b].idom;
      if (b != 0 && p >= 0 && p != b)
        ccount[p]++;
    }
    int *cstart = ccount + nb;
    cstart[0] = 0;
    for (int i = 0; i < nb; i++) cstart[i + 1] = cstart[i] + ccount[i];
    int *chld = cstart + nb + 1;
    int *nxt = ccount; /* reuse as per-parent write cursor, then DFS child cursor */
    for (int i = 0; i < nb; i++) nxt[i] = cstart[i];
    for (int ri = 0; ri < cfg->rpo_count; ri++) {
      int b = cfg->rpo_order[ri];
      int p = cfg->blocks[b].idom;
      if (b != 0 && p >= 0 && p != b)
        chld[nxt[p]++] = b;
    }
    for (int i = 0; i < nb; i++) nxt[i] = cstart[i];

    if (cfg->rpo_count > 0) {
      int *stack = chld + nb;
      int sp = 0, clock = 0;
      stack[sp++] = 0;
      cfg->dom_tin[0] = clock++;
      while (sp > 0) {
        int b = stack[sp - 1];
        if (nxt[b] < cstart[b + 1]) {
          int c = chld[nxt[b]++];
          cfg->dom_tin[c] = clock++;
          stack[sp++] = c;
        } else {
          cfg->dom_tout[b] = clock++;
          sp--;
        }
      }
    }
  }
  tcc_free(scratch);
}

int tcc_ir_cfg_dominates(IRCFG *cfg, int a, int b)
{
  if (!cfg || a < 0 || b < 0 || a >= cfg->num_blocks || b >= cfg->num_blocks)
    return 0;
  if (a == b)
    return 1;
  if (cfg->dom_tin && a < cfg->dom_dfs_count && b < cfg->dom_dfs_count) {
    if (cfg->dom_tin[a] < 0 || cfg->dom_tin[b] < 0)
      return 0;
    return cfg->dom_tin[a] < cfg->dom_tin[b] && cfg->dom_tout[b] < cfg->dom_tout[a];
  }
  while (b >= 0) {
    if (b == a)
      return 1;
    if (b == cfg->blocks[b].idom)
      return b == a;
    b = cfg->blocks[b].idom;
  }
  return 0;
}

/* Dominance-frontier runner walk, memoized.  The outer loop visits join
 * blocks `b` in ascending order and each runner receives a given `b` at most
 * once, so a per-runner "last target recorded" int replaces the old
 * nb×(nb/8) bitset matrix (which was 34 MB of zeroed PSRAM on a 16k-block
 * function).  When the runner already carries `b`, the walk that recorded it
 * also climbed on to idom(b), so the whole remaining suffix is done: break.
 * That bound makes the total work O(Σ|DF|) instead of O(n²) on
 * many-predecessor joins (8k-pred `goto` ladders were 38% of the compile).
 * Run twice, like cfg_build_edges: counting (num_df only), then filling. */
static void cfg_df_walk(IRCFG *cfg, int *last_df, int fill)
{
  int nb = cfg->num_blocks;
  for (int i = 0; i < nb; i++)
    last_df[i] = -1;

  for (int b = 0; b < nb; b++) {
    IRBasicBlock *bb = &cfg->blocks[b];
    /* The entry block has the function's entry as one more predecessor, so an entry that is also a
     * loop header (its back edges are its only listed preds) is a join: without it the values a loop
     * defines were never seen to need a phi at the header (long long pr78675 read an undefined name). */
    if (bb->num_preds + (b == 0) < 2)
      continue;
    if (bb->idom < 0)
      continue;
    /* idom(entry) is the entry itself, but it is also in the frontier of the blocks that reach it */
    const int stop = b == 0 ? -1 : bb->idom;
    for (int pi = 0; pi < bb->num_preds; pi++) {
      int runner = bb->preds[pi];
      if (runner < 0 || cfg->blocks[runner].idom < 0)
        continue;
      int steps = 0;
      while (runner != stop && steps < nb) {
        if (last_df[runner] == b)
          break;
        last_df[runner] = b;
        IRBasicBlock *rb = &cfg->blocks[runner];
        if (fill)
          rb->dom_frontier[rb->num_df] = b;
        rb->num_df++;
        if (runner == cfg->blocks[runner].idom)
          break;
        runner = cfg->blocks[runner].idom;
        if (runner < 0)
          break;
        steps++;
      }
    }
  }
}

void tcc_ir_cfg_compute_dom_frontiers(IRCFG *cfg)
{
  if (!cfg || cfg->num_blocks == 0)
    return;
  int nb = cfg->num_blocks;
  tcc_free(cfg->dom_children_store);
  tcc_free(cfg->df_store);
  for (int b = 0; b < nb; b++) {
    cfg->blocks[b].num_dom_children = 0;
    cfg->blocks[b].num_df = 0;
  }

  /* Build dominator tree children: count, carve slices, fill in block order. */
  int total = 0;
  for (int b = 1; b < nb; b++) {
    int idom = cfg->blocks[b].idom;
    if (idom >= 0 && idom != b) {
      cfg->blocks[idom].num_dom_children++;
      total++;
    }
  }
  cfg->dom_children_store = total ? tcc_malloc(total * sizeof(int)) : NULL;
  int *slot = cfg->dom_children_store;
  for (int b = 0; b < nb; b++) {
    IRBasicBlock *bb = &cfg->blocks[b];
    bb->dom_children = bb->num_dom_children ? slot : NULL;
    slot += bb->num_dom_children;
    bb->num_dom_children = 0;
  }
  for (int b = 1; b < nb; b++) {
    int idom = cfg->blocks[b].idom;
    if (idom >= 0 && idom != b) {
      IRBasicBlock *ib = &cfg->blocks[idom];
      ib->dom_children[ib->num_dom_children++] = b;
    }
  }

  /* Dominance frontiers, the same way. */
  int *last_df = tcc_malloc(nb * sizeof(int));
  cfg_df_walk(cfg, last_df, 0);
  total = 0;
  for (int b = 0; b < nb; b++)
    total += cfg->blocks[b].num_df;
  cfg->df_store = total ? tcc_malloc(total * sizeof(int)) : NULL;
  slot = cfg->df_store;
  for (int b = 0; b < nb; b++) {
    IRBasicBlock *bb = &cfg->blocks[b];
    bb->dom_frontier = bb->num_df ? slot : NULL;
    slot += bb->num_df;
    bb->num_df = 0;
  }
  cfg_df_walk(cfg, last_df, 1);
  tcc_free(last_df);
}
