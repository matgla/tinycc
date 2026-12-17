/*
 *  TCC SSA opt - constant string/memory builtin folding pass (driver + registry)
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#include "ir.h"
#include "ssa_opt.h"
#include "opt_utils.h"
#include "str_handlers.h"
#include "const_string_fold.h"

/* Registry: append a handler TU's object here — dispatch is by builtin_id. */
static const StrFoldHandler *const g_handlers[] = {
    &tcc_strfold_strlen,
    &tcc_strfold_strcmp,
    &tcc_strfold_strncmp,
    &tcc_strfold_memcmp,
    &tcc_strfold_memchr,
    &tcc_strfold_strcpy,
    &tcc_strfold_strspn,
    &tcc_strfold_strcspn,
    &tcc_strfold_strchr,
    &tcc_strfold_index,
    &tcc_strfold_strrchr,
    &tcc_strfold_rindex,
    &tcc_strfold_strstr,
    &tcc_strfold_strpbrk,
    &tcc_strfold_fortify_str,
};

static const StrFoldHandler *g_by_id[STRBI__COUNT];
static int g_index_built;

static void ensure_index_built(void)
{
  if (g_index_built)
    return;
  for (size_t k = 0; k < sizeof(g_handlers) / sizeof(g_handlers[0]); k++)
  {
    const StrFoldHandler *h = g_handlers[k];
    if (h->builtin_id > STRBI_UNKNOWN && h->builtin_id < STRBI__COUNT)
      g_by_id[h->builtin_id] = h;
  }
  g_index_built = 1;
}

/* ctx may be NULL: the early flat-region run has no SSA state yet, and every
 * handler either ignores it or checks it (str_strcpy). */
static int const_string_fold_core(TCCIRState *ir, IRSSAOptCtx *ctx)
{
  int changes = 0;

  ensure_index_built();
  /* The handlers' evaluators ask single-def and defining-instruction
   * questions per call argument, each a function scan without the vreg
   * index.  can_fold only reads; a fold edits the IR its own way, so the
   * index is marked stale after each one. */
  int vidx = tcc_ir_vreg_index_open(ir);

  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    Sym *callee;
    int id;
    const StrFoldHandler *h;
    StrFoldCtx c;

    if (q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
      continue;

    callee = tcc_ir_op_src1_sym(ir, q);
    if (!callee)
      continue;

    const char *cname = ir_opt_helper_table_name(callee);
    id = resolve_str_builtin_id(cname ? callee->v : 0, cname);
    /* -ffortify's string check (builtin/fortify.c): known only here, so the
       frontend does not take it for a string builtin */
    if (id == STRBI_UNKNOWN && cname && cname[0] == '_' && !strcmp(cname, "__tcc_fortify_str"))
      id = STRBI_FORTIFY_STR;
    if (id <= STRBI_UNKNOWN || id >= STRBI__COUNT)
      continue;

    h = g_by_id[id];
    if (!h)
      continue;

    c.ssa = ctx;
    c.ir = ir;
    c.call_idx = i;
    c.builtin_id = id;
    c.is_valued = (q->op == TCCIR_OP_FUNCCALLVAL);

    int folded = h->fold(&c);
    if (folded)
    {
      changes += folded;
      tcc_ir_vreg_index_dirty(ir);
    }
  }

  tcc_ir_vreg_index_close(ir, vidx);
  return changes;
}

int strfold_finish_sym_or_null(StrFoldCtx *c, IROperand sym, int off)
{
  IRQuadCompact *q = &c->ir->compact_instructions[c->call_idx];
  IROperand res;

  if (off < 0)
  {
    res = irop_make_imm32(-1, 0, IROP_BTYPE_INT32);
  }
  else
  {
    IRPoolSymref *sr = irop_get_symref_ex(c->ir, sym);
    uint32_t pidx;
    if (!sr)
      return 0;
    pidx = tcc_ir_pool_add_symref(c->ir, sr->sym, sr->addend + off, sr->flags);
    res = irop_make_symref(irop_get_vreg(sym), pidx, sym.is_lval, irop_get_btype(sym));
  }

  ir_opt_nop_call_params(c->ir, c->call_idx);
  q->op = TCCIR_OP_ASSIGN;
  tcc_ir_set_src1(c->ir, c->call_idx, res);
  tcc_ir_set_src2(c->ir, c->call_idx, IROP_NONE);
  return 1;
}

int tcc_ir_ssa_opt_const_string_fold(IRSSAOptCtx *ctx)
{
  int changes = const_string_fold_core(ctx->ir, ctx);

  if (changes)
    tcc_ir_ssa_opt_rebuild(ctx);

  return changes;
}

int tcc_ir_ssa_opt_const_string_fold_flat(TCCIRState *ir)
{
  return const_string_fold_core(ir, NULL);
}
