/*
 *  TCC IR - Well-formedness of the IR after every pass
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

/* What every pass may assume of the IR it is handed, checked after each one:
 *
 *   V1  a jump, a switch table entry: an instruction of this function (or its end)
 *   V2  an instruction's operands lie inside the operand pool
 *   V3  a temporary that is read has a definition reaching the read
 *   V4  in SSA form a name has one definition, instruction or phi
 *   V5  a phi has one operand for each reachable predecessor, and no other
 *   V6  a call finds each of its arguments exactly once
 *   V7  at level 2: a temporary is defined on every path to a read
 *   V8  two instructions do not share an orig_index (the key of the side tables)
 *   V9  a flag reader has a compare before it, and stands right behind the
 *       compare's first reader if it is not the first
 *
 * What was broken before the pass is not reported again.  A host debug tool,
 * off unless TCC_IR_VERIFY=<level> is set (docs/ir_checks.md). */

#define USING_GLOBALS
#include "ir.h"

#include "opt.h"

#if defined(CONFIG_TCC_DEBUG) && CONFIG_TCC_DEBUG_ENV

TCC_DBG_ENV_INT(vf_level, "TCC_IR_VERIFY", 0)
TCC_DBG_ENV_STR(vf_break, "TCC_IR_BREAK")

static struct VState
{
  struct IRSSAState *ssa;
  Sym *sym;
  TCCIRState *ir;
  int on, quiet, nbad, uninit; /* uninit: some phi has an operand without a value */
  uint8_t *said; /* per temporary: reported by this walk */
  int nsaid;
  int bad[10], known[10]; /* times each rule is broken: now, and before this pass */
} V;

static void vf_say(const char *pass, int rule, int at, const char *fmt, ...)
{
  va_list ap;
  char b[200];
  if (V.bad[rule]++ < V.known[rule] || (V.quiet && rule != 9)) /* V9 is the frontend's to keep too */
    return;
  /* A program that reads uninitialised variables has such temps from the start; passes rename and copy them. */
  if (rule == 3 && (V.known[3] || V.uninit))
    return;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  if (V.nbad++ < 4)
    fprintf(stderr, "irverify: %s:%s: after %s: V%d at %d: %s\n", tcc_state->current_filename,
            get_tok_str(V.sym->v, NULL), pass, rule, at, b);
}

/* 1 when the targets are good enough to build a CFG from */
static int vf_shape(TCCIRState *ir, const char *pass)
{
  int n = ir->next_instruction_index, ok = 1;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig c = irop_config[q->op];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int post = q->op == TCCIR_OP_LOAD_POSTINC || q->op == TCCIR_OP_STORE_POSTINC;
    int ops = (ir_op_props[q->op] & IROP_A_SLOT3) || post ? 4 : c.has_dest + c.has_src1 + c.has_src2;
    if (ops && (int)q->operand_base + ops > ir->iroperand_pool_count)
      vf_say(pass, 2, i, "%s: operands %d.. of %d", tcc_ir_get_op_name(q->op), (int)q->operand_base,
             ir->iroperand_pool_count), ok = 0;
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF)
    {
      int t = irop_get_imm32(tcc_ir_op_get_dest(ir, q));
      if (t < 0 || t > n)
        vf_say(pass, 1, i, "jump to %d of %d", t, n), ok = 0;
    }
    if (q->op == TCCIR_OP_SWITCH_TABLE)
    {
      int t = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
      if (t < 0 || t >= ir->num_switch_tables)
      {
        vf_say(pass, 1, i, "switch table %d of %d", t, ir->num_switch_tables), ok = 0;
        continue;
      }
      TCCIRSwitchTable *tb = &ir->switch_tables[t];
      for (int j = 0; j < tb->num_entries; j++)
        if (tb->targets[j] < 0 || tb->targets[j] > n)
          vf_say(pass, 1, i, "switch entry %d jumps to %d of %d", j, tb->targets[j], n), ok = 0;
    }
  }
  return ok;
}

static void vf_calls(TCCIRState *ir, const char *pass)
{
  int n = ir->next_instruction_index, ids = ir->next_call_id + 1;
  uint32_t *seen = tcc_mallocz(ids * sizeof *seen);
  uint8_t *twice = tcc_mallocz(ids);
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_FUNCPARAMVAL)
      continue;
    uint32_t e = (uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
    int id = TCCIR_DECODE_CALL_ID(e), p = TCCIR_DECODE_PARAM_IDX(e);
    if (id >= ids || p >= 32)
      continue;
    twice[id] |= seen[id] >> p & 1;
    seen[id] |= 1u << p;
  }
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
      continue;
    uint32_t e = (uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
    int id = TCCIR_DECODE_CALL_ID(e), argc = TCCIR_DECODE_CALL_ARGC(e);
    if (id >= ids || argc >= 32)
      continue;
    if (seen[id] != (1u << argc) - 1 || twice[id])
      vf_say(pass, 6, i, "call %d takes %d arguments, found set 0x%x%s", id, argc, seen[id], twice[id] ? ", one twice" : "");
  }
  tcc_free(seen);
  tcc_free(twice);
}

/* orig_index keys the side tables (barrel_shifts, zero_half64, bfi_params...):
 * an instruction that shares one reads another's annotation. */
static void vf_orig(TCCIRState *ir, const char *pass)
{
  int *first = tcc_mallocz((ir->max_orig_index + 1) * sizeof *first);
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || q->orig_index < 0 || q->orig_index > ir->max_orig_index)
      continue;
    if (first[q->orig_index])
      vf_say(pass, 8, i, "%s has the orig_index %d of the %s at %d", tcc_ir_get_op_name(q->op), q->orig_index,
             tcc_ir_get_op_name(ir->compact_instructions[first[q->orig_index] - 1].op), first[q->orig_index] - 1);
    else
      first[q->orig_index] = i + 1;
  }
  tcc_free(first);
}

/* A pass that folds a compare rewrites the readers it finds right behind the
 * first one and drops the compare. */
static void vf_flags(TCCIRState *ir, const char *pass)
{
  int set = 0, read = 0, gap = 0; /* flags are set; read once; something stands behind that read */
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    const IRQuadCompact *q = &ir->compact_instructions[i];
    const int op = q->op;
    if (q->is_jump_target)
      set = 1, read = gap = 0; /* by another block, perhaps */
    if (op == TCCIR_OP_NOP)
      continue;
    if (op == TCCIR_OP_SETIF || op == TCCIR_OP_SELECT || op == TCCIR_OP_JUMPIF)
    {
      if (!set)
        vf_say(pass, 9, i, "%s reads flags that nothing before it sets", tcc_ir_get_op_name(op));
      else if (gap)
        vf_say(pass, 9, i, "%s reads the flags again, away from their first reader", tcc_ir_get_op_name(op));
      read = 1;
      continue;
    }
    /* a soft-float compare leaves its answer in the flags */
    if (ir_op_has(op, IR_HZ_FLAGS_SET) || op == TCCIR_OP_FUNCCALLVOID)
      set = 1, read = gap = 0;
    else if (read)
      gap = 1;
  }
}

/* Does control still go from block A to block B?  In SSA form the CFG keeps
 * the edges a pass has folded away; the instructions decide. */
static int vf_edge(TCCIRState *ir, IRCFG *cfg, int a, int b)
{
  int i = cfg->blocks[a].end_idx - 1, to = cfg->blocks[b].start_idx, fall = cfg->blocks[a].end_idx;
  while (i >= cfg->blocks[a].start_idx && ir->compact_instructions[i].op == TCCIR_OP_NOP)
    i--;
  if (i < cfg->blocks[a].start_idx)
    return fall == to;
  IRQuadCompact *q = &ir->compact_instructions[i];
  if (q->op == TCCIR_OP_TRAP)
    return 0;
  if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF)
  {
    int t = irop_get_imm32(tcc_ir_op_get_dest(ir, q));
    return (t < cfg->num_instrs && cfg->instr_to_block[t] == b) || (q->op == TCCIR_OP_JUMPIF && fall == to);
  }
  if (q->op == TCCIR_OP_SWITCH_TABLE)
  {
    TCCIRSwitchTable *t = &ir->switch_tables[irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q))];
    for (int j = 0; j < t->num_entries; j++)
      if (t->targets[j] < cfg->num_instrs && cfg->instr_to_block[t->targets[j]] == b)
        return 1;
    return 0;
  }
  if (q->op == TCCIR_OP_IJUMP || (ir_op_props[q->op] & IROP_A_MAY_BRANCH))
    return 1;
  return !(ir_op_props[q->op] & IROP_A_NO_FALLTHROUGH) && fall == to;
}

/* A block of NOPs only: a dropped jump may fall through one, and its phis then know the block before. */
static int vf_empty(TCCIRState *ir, IRCFG *cfg, int b)
{
  for (int i = cfg->blocks[b].start_idx; i < cfg->blocks[b].end_idx; i++)
    if (ir->compact_instructions[i].op != TCCIR_OP_NOP)
      return 0;
  return 1;
}

static int vf_temp(IROperand op)
{
  int v = irop_is_none(op) ? -1 : irop_get_vreg(op);
  return v >= 0 && TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(v) : -1;
}

#define VF_HAS(s, t) ((s)[(t) >> 5] >> ((t) & 31) & 1)
#define VF_ADD(s, t) ((s)[(t) >> 5] |= 1u << ((t) & 31))

static int vf_first(int t)
{
  if (t >= V.nsaid)
  {
    V.said = tcc_realloc(V.said, t + 256);
    memset(V.said + V.nsaid, 0, t + 256 - V.nsaid);
    V.nsaid = t + 256;
  }
  return !V.said[t]++;
}

/* One walk over block B: OUT gains its definitions; with CHECK, reads are checked against it. */
static void vf_block(TCCIRState *ir, IRCFG *cfg, int b, uint32_t *out, const char *pass, int rule)
{
  for (int i = cfg->blocks[b].start_idx; i < cfg->blocks[b].end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig c = irop_config[q->op];
    if (q->op == TCCIR_OP_NOP)
      continue;
    int post = q->op == TCCIR_OP_LOAD_POSTINC || q->op == TCCIR_OP_STORE_POSTINC, t;
    IROperand d = c.has_dest ? tcc_ir_op_get_dest(ir, q) : IROP_NONE;
    int dt = vf_temp(d), defs = dt >= 0 && irop_get_tag(d) == IROP_TAG_VREG && !d.is_lval &&
                                q->op != TCCIR_OP_STORE_INDEXED && q->op != TCCIR_OP_STORE_POSTINC;
    if (rule)
    {
      IROperand u[4] = {c.has_src1 ? tcc_ir_op_get_src1(ir, q) : IROP_NONE,
                        c.has_src2 ? tcc_ir_op_get_src2(ir, q) : IROP_NONE,
                        (ir_op_props[q->op] & IROP_A_SLOT3) || post ? ir->iroperand_pool[q->operand_base + 3] : IROP_NONE,
                        defs ? IROP_NONE : d};
      for (int k = 0; k < 4; k++)
        if ((t = vf_temp(u[k])) >= 0 && !VF_HAS(out, t) && vf_first(t)) /* a copy propagated is not one more fault */
          vf_say(pass, rule, i, "%s reads T%d, %s", tcc_ir_get_op_name(q->op), t,
                 rule == 3 ? "which nothing before it defines" : "undefined on some path");
    }
    if (defs)
      VF_ADD(out, dt);
  }
}

static void vf_temps(TCCIRState *ir, const char *pass, int all_paths)
{
  IRCFG *own = V.ssa ? NULL : tcc_ir_cfg_build(ir), *cfg = V.ssa ? V.ssa->cfg : own;
  int nb = cfg->num_blocks, w = (ir->next_temporary_variable >> 5) + 1;
  for (int b = 0; V.ssa && b < nb; b++)
    for (IRPhiNode *p = V.ssa->block_phis[b]; p; p = p->next)
      if (TCCIR_DECODE_VREG_POSITION(p->dest_vreg) >> 5 >= w)
        w = (TCCIR_DECODE_VREG_POSITION(p->dest_vreg) >> 5) + 1;
  uint32_t *out = tcc_malloc((size_t)nb * w * 4), *cur = tcc_malloc(w * 4);
  uint8_t *reach = tcc_mallocz(nb);
  if (V.said)
    memset(V.said, 0, V.nsaid);
  int *stack = tcc_malloc((nb + 1) * sizeof *stack), sp = 0;
  memset(out, all_paths ? 0xff : 0, (size_t)nb * w * 4);
  if (nb)
    reach[stack[sp++] = 0] = 1;
  while (sp)
  {
    IRBasicBlock *b = &cfg->blocks[stack[--sp]];
    for (int s = 0; s < b->num_succs; s++)
      if (b->succs[s] >= 0 && b->succs[s] < nb && !reach[b->succs[s]] &&
          vf_edge(ir, cfg, (int)(b - cfg->blocks), b->succs[s]))
        reach[stack[sp++] = b->succs[s]] = 1;
  }
  for (int changed = 1; changed;)
  {
    changed = 0;
    for (int b = 0; b < nb; b++)
    {
      if (!reach[b])
        continue;
      int first = 1;
      memset(cur, 0, w * 4);
      for (int k = 0; b && k < cfg->blocks[b].num_preds; k++)
      {
        int p = cfg->blocks[b].preds[k];
        if (!reach[p] || !vf_edge(ir, cfg, p, b))
          continue;
        for (int j = 0; j < w; j++)
          cur[j] = first ? out[(size_t)p * w + j] : all_paths ? cur[j] & out[(size_t)p * w + j] : cur[j] | out[(size_t)p * w + j];
        first = 0;
      }
      if (V.ssa)
        for (IRPhiNode *p = V.ssa->block_phis[b]; p; p = p->next)
          VF_ADD(cur, TCCIR_DECODE_VREG_POSITION(p->dest_vreg));
      vf_block(ir, cfg, b, cur, pass, 0);
      if (memcmp(cur, &out[(size_t)b * w], w * 4))
      {
        memcpy(&out[(size_t)b * w], cur, w * 4);
        changed = 1;
      }
    }
  }
  for (int b = 0; b < nb; b++)
  {
    if (!reach[b])
      continue;
    int first = 1;
    memset(cur, 0, w * 4);
    for (int k = 0; b && k < cfg->blocks[b].num_preds; k++)
    {
      int p = cfg->blocks[b].preds[k];
      if (!reach[p] || !vf_edge(ir, cfg, p, b))
        continue;
      for (int j = 0; j < w; j++)
        cur[j] = first ? out[(size_t)p * w + j] : all_paths ? cur[j] & out[(size_t)p * w + j] : cur[j] | out[(size_t)p * w + j];
      first = 0;
    }
    if (V.ssa)
      for (IRPhiNode *p = V.ssa->block_phis[b]; p; p = p->next)
      {
        int at = cfg->blocks[b].start_idx, t = TCCIR_DECODE_VREG_POSITION(p->dest_vreg);
        VF_ADD(cur, t);
        if (all_paths)
          continue;
        for (int k = 0; k < p->num_operands; k++)
        {
          int from = p->operands[k].pred_block, v = p->operands[k].vreg, is = 0;
          V.uninit |= v < 0;
          for (int j = 0; j < cfg->blocks[b].num_preds; j++)
            is += cfg->blocks[b].preds[j] == from;
          if (from < 0 || from >= nb || !is)
            vf_say(pass, 5, at, "phi T%d has an operand for block %d, no predecessor of block %d", t, from, b);
          else if (reach[from] && v >= 0 && TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP &&
                   !VF_HAS(&out[(size_t)from * w], TCCIR_DECODE_VREG_POSITION(v)))
            vf_say(pass, 3, at, "phi T%d reads T%d from block %d, which nothing defines by then", t,
                   TCCIR_DECODE_VREG_POSITION(v), from);
        }
        for (int j = 0; j < cfg->blocks[b].num_preds; j++)
        {
          int from = cfg->blocks[b].preds[j], is = 0;
          for (int k = 0; k < p->num_operands; k++)
            is += p->operands[k].pred_block == from;
          if (reach[from] && !is && !vf_empty(ir, cfg, from) && vf_edge(ir, cfg, from, b))
            vf_say(pass, 5, at, "phi T%d has no operand for predecessor %d of block %d", t, from, b);
        }
      }
    vf_block(ir, cfg, b, cur, pass, all_paths ? 7 : 3);
  }
  tcc_free(out);
  tcc_free(cur);
  tcc_free(reach);
  tcc_free(stack);
  if (own)
    tcc_ir_cfg_free(own);
}

/* Names ssa_rename made: one definition each.  Temporaries it left alone (several definitions) are counted once
 * when it is done and may not grow. */
static void vf_single(TCCIRState *ir, const char *pass)
{
  IRCFG *cfg = V.ssa->cfg;
  int n = ir->next_temporary_variable + 1;
  uint8_t *def = tcc_mallocz(n);
  for (int b = 0; b < cfg->num_blocks; b++)
    for (IRPhiNode *p = V.ssa->block_phis[b]; p; p = p->next)
    {
      int t = TCCIR_DECODE_VREG_POSITION(p->dest_vreg);
      if (t < n && def[t]++)
        vf_say(pass, 4, cfg->blocks[b].start_idx, "T%d is defined by two phis", t);
    }
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (!irop_config[q->op].has_dest || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    int t = vf_temp(d);
    if (t < 0 || t >= n || irop_get_tag(d) != IROP_TAG_VREG || d.is_lval)
      continue;
    if (def[t]++)
      vf_say(pass, 4, i, "T%d is defined twice", t);
  }
  tcc_free(def);
}

static void vf_run(TCCIRState *ir, const char *pass)
{
  memset(V.bad, 0, sizeof V.bad);
  if (!ir->next_instruction_index || !vf_shape(ir, pass))
    return;
  vf_calls(ir, pass);
  vf_orig(ir, pass);
  vf_flags(ir, pass);
  vf_temps(ir, pass, 0);
  if (vf_level() >= 2)
    vf_temps(ir, pass, 1);
  if (V.ssa)
    vf_single(ir, pass);
}

void tcc_ir_check_begin(TCCIRState *ir, Sym *sym)
{
  V.on = vf_level() > 0 && !tcc_state->nb_errors;
  V.ssa = NULL;
  V.sym = sym;
  V.ir = ir;
  V.nbad = 0;
  memset(V.known, 0, sizeof V.known);
  V.uninit = 0;
  if (V.on)
  {
    V.quiet = 1;
    vf_run(ir, "frontend");
    V.quiet = 0;
    memcpy(V.known, V.bad, sizeof V.known);
  }
  tcc_ir_exec_begin(ir, sym);
}

/* From renaming to phi resolution the joins are phis beside the instructions. */
void tcc_ir_check_ssa(struct IRSSAState *ssa)
{
  V.ssa = ssa;
  tcc_ir_exec_ssa(ssa);
}

/* TCC_IR_BREAK=PASS, TCC_IR_BREAK=PASS,jump: the test of the checks themselves.  After PASS the function's first ADD
 * subtracts, or its first jump leaves the function. */
static void vf_sabotage(TCCIRState *ir, const char *pass)
{
  const char *b = vf_break();
  size_t n = strlen(pass);
  if (!b || strncmp(b, pass, n) || (b[n] && b[n] != ','))
    return;
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (!b[n] && q->op == TCCIR_OP_ADD)
    {
      q->op = TCCIR_OP_SUB;
      return;
    }
    if (b[n] && q->op == TCCIR_OP_JUMPIF)
    {
      tcc_ir_set_dest(ir, i, irop_make_imm32(-1, ir->next_instruction_index + 7, IROP_BTYPE_INT32));
      return;
    }
  }
}

void tcc_ir_check_pass(TCCIRState *ir, const char *pass)
{
  if (V.on && ir == V.ir)
    vf_sabotage(ir, pass);
  if (V.on && ir == V.ir && strcmp(pass, "ssa_promote"))
  {
    /* renaming gives every read no store reaches a name of its own, and leaves some temporaries several definitions */
    /* ... and resolution turns a dead phi's undefined operand into a dead copy. */
    V.quiet = !strcmp(pass, "ssa_rename") || !strcmp(pass, "ra_resolve_phis");
    vf_run(ir, pass);
    V.quiet = 0;
    memcpy(V.known, V.bad, sizeof V.known);
  }
  tcc_ir_exec_check(ir, pass);
}

/* The allocator takes over. */
void tcc_ir_check_alloc(void)
{
  V.on = 0;
  V.ssa = NULL;
  tcc_ir_exec_pause();
}

/* TCC_IR_BREAK=regalloc: the two operands of one instruction share a register.  The interval goes back
 * afterwards, so the object file is right. */
static IRLiveInterval *vf_share_register(TCCIRState *ir, const char *after, int *old)
{
  const char *b = vf_break();
  if (!b || strcmp(b, after))
    return NULL;
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_MUL && q->op != TCCIR_OP_CMP)
      continue;
    int v1 = tcc_ir_op_src1_vreg(ir, q), v2 = irop_get_vreg(tcc_ir_op_get_src2(ir, q));
    IRLiveInterval *a = v1 >= 0 ? tcc_ir_vreg_live_interval(ir, v1) : NULL;
    IRLiveInterval *c = v2 >= 0 ? tcc_ir_vreg_live_interval(ir, v2) : NULL;
    if (!a || !c || a->allocation.offset || c->allocation.offset || a->allocation.r0 > 12 || c->allocation.r0 > 12 ||
        a->allocation.r0 == c->allocation.r0)
      continue;
    *old = c->allocation.r0;
    c->allocation.r0 = a->allocation.r0;
    return c;
  }
  return NULL;
}

void tcc_ir_check_regs(TCCIRState *ir, const char *after)
{
  int old;
  IRLiveInterval *c = vf_share_register(ir, after, &old);
  tcc_ir_exec_regs(ir, after);
  if (c)
    c->allocation.r0 = old;
}

void tcc_ir_check_end(void)
{
  tcc_ir_exec_end();
}

#endif
