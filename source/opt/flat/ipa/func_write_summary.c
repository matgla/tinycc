/*
 *  TCC IR - per-function must-write byte ranges through pointer params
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
#include "opt.h"
#include "opt_alias.h"



#include "func_write_summary.h"

typedef struct FwsEntry
{
  Sym *sym;
  FuncWriteSummary summary;
  struct FwsEntry *next;
} FwsEntry;

static FwsEntry *fws_head = NULL;

FuncWriteSummary *fws_lookup(Sym *sym)
{
  for (FwsEntry *e = fws_head; e; e = e->next)
    if (e->sym == sym)
      return &e->summary;
  return NULL;
}

static FuncWriteSummary *fws_create(Sym *sym)
{
  FwsEntry *e = tcc_mallocz(sizeof(*e));
  e->sym = sym;
  e->next = fws_head;
  fws_head = e;
  return &e->summary;
}

void tcc_ir_func_write_summary_clear_all(void)
{
  while (fws_head)
  {
    FwsEntry *n = fws_head->next;
    tcc_free(fws_head);
    fws_head = n;
  }
}

static FwsParamSummary *fws_get_param(FuncWriteSummary *s, int param_idx)
{
  for (int i = 0; i < s->num_params; i++)
    if (s->params[i].param_idx == param_idx)
      return &s->params[i];
  if (s->num_params >= FWS_MAX_PARAMS)
    return NULL;
  FwsParamSummary *ps = &s->params[s->num_params++];
  ps->param_idx = param_idx;
  memset(ps->must_write, 0, sizeof(ps->must_write));
  return ps;
}

int fws_range_fully_set(const FwsParamSummary *ps, int offset, int size)
{
  if (offset < 0 || size <= 0 || offset + size > FWS_MAX_BYTES)
    return 0;
  for (int i = 0; i < size; i++)
  {
    int b = offset + i;
    if (!(ps->must_write[b >> 3] & (uint8_t)(1u << (b & 7))))
      return 0;
  }
  return 1;
}

void tcc_ir_compute_func_write_summary(TCCIRState *ir, Sym *func_sym)
{
  if (!ir || !func_sym)
    return;
  /* A weak body may be replaced by one that writes differently. */
  if (func_sym->a.weak)
    return;
  if (fws_lookup(func_sym))
    return; /* Already computed (e.g. function compiled twice). */

  const int n = ir->next_instruction_index;
  if (n == 0)
    return;

  /* Pre-scan max vreg positions per type to size the maps below. */
  int max_tmp = 0, max_var = 0, max_par = 0;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
      continue;
    IROperand ops[3];
    ops[0] = irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : (IROperand){0};
    ops[1] = irop_config[q->op].has_src1 ? tcc_ir_op_get_src1(ir, q) : (IROperand){0};
    ops[2] = irop_config[q->op].has_src2 ? tcc_ir_op_get_src2(ir, q) : (IROperand){0};
    for (int k = 0; k < 3; k++)
    {
      int32_t vr = irop_get_vreg(ops[k]);
      if (vr < 0)
        continue;
      int t = TCCIR_DECODE_VREG_TYPE(vr);
      int p = TCCIR_DECODE_VREG_POSITION(vr);
      if (t == TCCIR_VREG_TYPE_TEMP && p > max_tmp)
        max_tmp = p;
      else if (t == TCCIR_VREG_TYPE_VAR && p > max_var)
        max_var = p;
      else if (t == TCCIR_VREG_TYPE_PARAM && p > max_par)
        max_par = p;
    }
  }

  const int tmp_base = 0;
  const int var_base = max_tmp + 1;
  const int par_base = var_base + max_var + 1;
  const int total = par_base + max_par + 1;
  if (total <= 0)
    return;

  /* Bail out when PARAM vreg positions may not match argument indices
     (by-value struct/union/_Complex parameters or variadic functions). */
  if (func_sym->type.ref)
  {
    Sym *pa = sym_first(func_sym->type.ref);
    for (; pa; pa = pa->next)
    {
      if ((pa->type.t & VT_BTYPE) == VT_STRUCT || (pa->type.t & VT_COMPLEX))
        return;
    }
    if (func_sym->type.ref->f.func_type == FUNC_ELLIPSIS)
      return;
  }

  /* Per vreg: (param_idx, offset); param_idx = -1 means not tracked. */
  int8_t *vp = tcc_malloc((size_t)total);
  int32_t *vo = tcc_malloc((size_t)total * sizeof(int32_t));
  memset(vp, -1, (size_t)total);

#define VR_BIT(vr)                                                                                                     \
  ({                                                                                                                   \
    int _t = TCCIR_DECODE_VREG_TYPE(vr);                                                                               \
    int _p = TCCIR_DECODE_VREG_POSITION(vr);                                                                           \
    int _b = -1;                                                                                                       \
    if (_t == TCCIR_VREG_TYPE_TEMP)                                                                                    \
      _b = tmp_base + _p;                                                                                              \
    else if (_t == TCCIR_VREG_TYPE_VAR)                                                                                \
      _b = var_base + _p;                                                                                              \
    else if (_t == TCCIR_VREG_TYPE_PARAM)                                                                              \
      _b = par_base + _p;                                                                                              \
    _b;                                                                                                                \
  })

  /* Mark any vreg with a non-lval definition (PARAMs overwritten, or TEMPs/VARs
     defined more than once) so rewritten pointers cannot keep an old (param, off). */
  uint8_t *def_cnt = tcc_mallocz((size_t)total);
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest)
      continue;
    IROperand dst = tcc_ir_op_get_dest(ir, q);
    if (dst.is_lval || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC)
      continue;
    int32_t dvr = irop_get_vreg(dst);
    if (dvr < 0)
      continue;
    int dbit = VR_BIT(dvr);
    if (dbit < 0 || dbit >= total)
      continue;
    if (def_cnt[dbit] < 2)
      def_cnt[dbit]++;
  }

  /* Seed: every PARAM_N maps to (param_idx=N, offset=0) unless rewritten. */
  for (int p = 0; p <= max_par; p++)
  {
    if (p >= FWS_MAX_PARAMS)
      break;
    int32_t vr = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_PARAM, p);
    int bit = VR_BIT(vr);
    if (bit < 0 || bit >= total || def_cnt[bit] > 0)
      continue;
    vp[bit] = (int8_t)p;
    vo[bit] = 0;
  }

  /* Propagate via LOAD / ASSIGN / ADD #imm to fixpoint. */
  int changed = 1;
  int guard = 0;
  while (changed && guard++ < 64)
  {
    changed = 0;
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP)
        continue;
      if (!irop_config[q->op].has_dest)
        continue;
      IROperand dst = tcc_ir_op_get_dest(ir, q);
      if (dst.is_lval)
        continue; /* dst-deref is STORE-like; handled by the scan, not propagation */
      int32_t dest_vr = irop_get_vreg(dst);
      if (dest_vr < 0)
        continue;
      int dbit = VR_BIT(dest_vr);
      if (dbit < 0 || dbit >= total || vp[dbit] >= 0 || def_cnt[dbit] != 1)
        continue;

      if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD)
      {
        IROperand src = tcc_ir_op_get_src1(ir, q);
        /* An lval source is the pointed-to value (*pp), not the address pp. */
        if (src.is_lval)
          continue;
        int32_t src_vr = irop_get_vreg(src);
        if (src_vr < 0)
          continue;
        int sbit = VR_BIT(src_vr);
        if (sbit < 0 || sbit >= total || vp[sbit] < 0)
          continue;
        vp[dbit] = vp[sbit];
        vo[dbit] = vo[sbit];
        changed++;
      }
      else if (q->op == TCCIR_OP_ADD)
      {
        IROperand src1 = tcc_ir_op_get_src1(ir, q);
        IROperand src2 = tcc_ir_op_get_src2(ir, q);
        if (src1.is_lval)
          continue;
        int32_t s1_vr = irop_get_vreg(src1);
        if (s1_vr < 0)
          continue;
        int sbit = VR_BIT(s1_vr);
        if (sbit < 0 || sbit >= total || vp[sbit] < 0)
          continue;
        if (!irop_is_immediate(src2) || irop_is_sym(src2))
          continue;
        int64_t imm = irop_get_imm64_ex(ir, src2);
        if (imm < -65535 || imm > 65535)
          continue;
        int32_t new_off = vo[sbit] + (int32_t)imm;
        if (new_off < 0 || new_off >= FWS_MAX_BYTES)
          continue;
        vp[dbit] = vp[sbit];
        vo[dbit] = new_off;
        changed++;
      }
    }
  }

  /* A byte read before it is written stays observable, so it can never be claimed must-write. */
  uint8_t read_first[FWS_MAX_PARAMS][FWS_MAX_BYTES / 8];
  uint8_t must_write[FWS_MAX_PARAMS][FWS_MAX_BYTES / 8];
  memset(read_first, 0, sizeof(read_first));
  memset(must_write, 0, sizeof(must_write));
  unsigned read_params = 0;

  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->is_jump_target) /* before the NOP skip: a NOP can be the join */
      break;
    if (q->op == TCCIR_OP_NOP)
      continue;

    /* Hard stops: anything that splits control flow or may not return. */
    if (q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF || q->op == TCCIR_OP_IJUMP ||
        q->op == TCCIR_OP_SWITCH_TABLE || q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID ||
        q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID)
      break;
    /* or reads memory no operand shows */
    if (q->op == TCCIR_OP_INLINE_ASM || q->op == TCCIR_OP_SETJMP || q->op == TCCIR_OP_NL_SETJMP ||
        q->op == TCCIR_OP_LONGJMP || q->op == TCCIR_OP_NL_LONGJMP || q->op == TCCIR_OP_BUILTIN_APPLY ||
        q->op == TCCIR_OP_TRAP || q->op == TCCIR_OP_LOAD_INDEXED || q->op == TCCIR_OP_BLOCK_COPY)
      break;
    if (q->is_jump_target)
      break;

    /* Reads must be applied before this op's write to preserve program order. */
    int unknown_read = 0;
    int n_reads = tcc_ir_op_is_mac(q->op) ? 3 : 2;
    for (int k = 1; k <= n_reads; k++)
    {
      IROperand sop;
      if (k == 3)
      {
        sop = ir->iroperand_pool[q->operand_base + 3];
      }
      else
      {
        if (k == 1 && !irop_config[q->op].has_src1)
          continue;
        if (k == 2 && !irop_config[q->op].has_src2)
          continue;
        sop = tcc_ir_op_get_src1_or_2(ir, q, k != 1);
      }
      if (!sop.is_lval)
        continue;
      /* A read through a local stack slot cannot observe the caller's object. */
      if (irop_is_local(sop) && irop_get_tag(sop) == IROP_TAG_STACKOFF)
        continue;
      /* A global/symbol read or a read through an untracked pointer may alias
         any caller pointer parameter, so stop claiming later must-writes. */
      int32_t svr = irop_get_vreg(sop);
      if (svr < 0 || irop_get_tag(sop) == IROP_TAG_SYMREF)
      {
        unknown_read = 1;
        break;
      }
      int sbit = VR_BIT(svr);
      if (sbit < 0 || sbit >= total || vp[sbit] < 0)
      {
        unknown_read = 1;
        break;
      }
      int pidx = vp[sbit];
      read_params |= 1u << pidx;
      int off = vo[sbit];
      int size = ir_opt_store_btype_size_bytes(sop.btype);
      if (size <= 0)
        size = 4;
      if (off < 0 || off + size > FWS_MAX_BYTES || pidx < 0 || pidx >= FWS_MAX_PARAMS)
      {
        unknown_read = 1;
        break;
      }
      for (int b = off; b < off + size; b++)
      {
        /* An earlier must_write in program order wins over this read. */
        if (!(must_write[pidx][b >> 3] & (uint8_t)(1u << (b & 7))))
          read_first[pidx][b >> 3] |= (uint8_t)(1u << (b & 7));
      }
    }
    if (unknown_read)
      break;

    /* Only an lval dest is a pointer write; a non-lval dest overwrites the vreg itself. */
    if (q->op != TCCIR_OP_STORE && q->op != TCCIR_OP_STORE_INDEXED)
      continue;
    IROperand dst = tcc_ir_op_get_dest(ir, q);
    if (!dst.is_lval)
      continue;
    int32_t dest_vr = irop_get_vreg(dst);
    if (dest_vr < 0)
      continue;
    int dbit = VR_BIT(dest_vr);
    if (dbit < 0 || dbit >= total || vp[dbit] < 0)
      continue;

    int pidx = vp[dbit];
    int off = vo[dbit];
    int size = ir_opt_store_btype_size_bytes(dst.btype);
    if (size <= 0)
      continue;
    if (off < 0 || off + size > FWS_MAX_BYTES)
      continue;
    if (pidx < 0 || pidx >= FWS_MAX_PARAMS)
      continue;
    /* Different pointer parameters can alias at any offset; only earlier writes remain proven. */
    if (read_params & ~(1u << pidx))
      continue;

    for (int b = off; b < off + size; b++)
    {
      /* A byte already read-first can never become must-write. */
      if (!(read_first[pidx][b >> 3] & (uint8_t)(1u << (b & 7))))
        must_write[pidx][b >> 3] |= (uint8_t)(1u << (b & 7));
    }
    LOG_IR_GEN("FWS: %p param=%d offset=%d size=%d (at i=%d)", (void *)func_sym, pidx, off, size, i);
  }

  /* Commit non-empty per-param must_write bitmaps to the summary. */
  FuncWriteSummary *summary = NULL;
  for (int p = 0; p < FWS_MAX_PARAMS; p++)
  {
    int has_bits = 0;
    for (int j = 0; j < FWS_MAX_BYTES / 8; j++)
      if (must_write[p][j])
      {
        has_bits = 1;
        break;
      }
    if (!has_bits)
      continue;
    if (!summary)
      summary = fws_create(func_sym);
    FwsParamSummary *ps = fws_get_param(summary, p);
    if (!ps)
      continue;
    memcpy(ps->must_write, must_write[p], FWS_MAX_BYTES / 8);
  }

  tcc_free(vp);
  tcc_free(vo);
  tcc_free(def_cnt);

#undef VR_BIT
}
