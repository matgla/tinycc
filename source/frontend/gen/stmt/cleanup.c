/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2001-2004 Fabrice Bellard
 *  Copyright (c) 2025-2026 Mateusz Stadnik (modified for YasCC)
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

/* cleanup.c -- __attribute__((cleanup)) invocation on scope exit and goto.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* ------------------------------------------------------------------------- */
/* __attribute__((cleanup(fn))) */

/* Inline-expand a cleanup call if `fs` is an auto-inline candidate.
 *
 * Cleanup calls are emitted at scope-exit by try_call_scope_cleanup, which
 * bypasses unary_funcall's normal call-site path — and with it, the auto-
 * inline machinery.  For a function like 101_cleanup's INCR_GI macro
 * (`int i __attribute__((cleanup(incr_glob_i))) = 1;`) repeated 65k+ times,
 * that means each cleanup emits a BL to incr_glob_i instead of inlining
 * `glob_i += *i`, leaving tens of thousands of redundant call sequences in
 * the output.
 *
 * This helper mirrors the inline-expansion block in unary_funcall (around
 * the `(has_addr_of_label || force_always_inline)` branch), but trimmed for
 * the cleanup-call shape: one pointer argument, void return, no labels in
 * the body, no struct-return setup.  Returns 1 if the cleanup was inlined
 * (caller skips the PARAM/CALL emission), 0 otherwise. */
/* DBG_CLINL traces why a cleanup call was or was not inlined.  Every early
 * return below carries one, so this used to be 14 unlatched getenv calls on
 * the scope-exit path of any function with a cleanup attribute. */
TCC_DBG_ENV_FLAG(dbg_clinl, "DBG_CLINL")

/* Resolved lazily inside the traces: get_tok_str is a real lookup, and outside
 * a DBG_CLINL run nothing reads the name. */
static inline const char *clinl_name(Sym *fs)
{
  return fs ? get_tok_str(fs->v & ~SYM_FIELD, NULL) : "?";
}

/* Build the cleanup argument SValue for the variable vs, already vset on vtop
 * (r = vs->r, c = vs->c, sym/vreg back-filled): &vs, the address of the
 * object.  A VLA is the exception: its object lives behind its frame slot,
 * which holds the base pointer, so its address is the pointer loaded from
 * that slot (the value a[i] uses), not the slot's address
 * (docs/bugs/cleanup-of-vla-gets-slot-address.md). */
static void clinl_push_vs_arg(Sym *vs)
{
  vset(&vs->type, vs->r, vs->c);
  vtop->sym = vs;
  vtop->vr = vs->vreg; /* Set vreg so gaddrof() can compute correct address */
  if ((vs->r & VT_VALMASK) == VT_LLOCAL)
    overaligned_local_lvalue(vs);
  if (vs->type.t & VT_VLA)
  {
    /* Load the base pointer out of the VLA's slot. */
    SValue dest;
    svalue_init(&dest);
    dest.type = vs->type.ref ? vs->type.ref->type : vs->type; /* element type */
    mk_pointer(&dest.type);                                    /* -> element pointer */
    dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
    dest.r = 0;
    tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, vtop, NULL, &dest);
    *vtop = dest;
  }
  else
  {
    mk_pointer(&vtop->type);
    gaddrof();
  }
}

static int try_inline_cleanup_call(Sym *fs, Sym *vs)
{
  if (!tcc_state->ir) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: no ir\n", clinl_name(fs)));
    return 0;
  }
  if (!fs || !vs || !fs->type.ref) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: missing type.ref\n", clinl_name(fs)));
    return 0;
  }
  if (!fs->type.ref->f.func_auto_inline || fs->type.ref->f.func_noinline) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: auto_inline=%d noinline=%d\n",
                                     clinl_name(fs), fs->type.ref->f.func_auto_inline, fs->type.ref->f.func_noinline));
    return 0;
  }
  if (!TCC_OPT(tcc_state, opt_inline_functions) && !TCC_OPT(tcc_state, opt_inline_small)) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: inline opts off\n", clinl_name(fs)));
    return 0;
  }
  /* Cleanup functions return void. */
  if ((fs->type.ref->type.t & VT_BTYPE) != VT_VOID) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: not void\n", clinl_name(fs)));
    return 0;
  }
  if (fs->a.nested_func) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: nested\n", clinl_name(fs)));
    return 0;
  }

  Sym *s = fs->type.ref;
  Sym *param_sym = sym_first(s);
  if (!param_sym || param_sym->next != NULL) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: bad params\n", clinl_name(fs)));
    return 0;
  }
  if (!auto_inline_sig_ok(fs)) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: bad sig\n", clinl_name(fs)));
    return 0;
  }

  struct InlineFunc *inline_fn = NULL;
  for (int i = 0; i < tcc_state->nb_inline_fns; i++)
  {
    if (tcc_state->inline_fns[i] && tcc_state->inline_fns[i]->sym == fs)
    {
      inline_fn = tcc_state->inline_fns[i];
      break;
    }
  }
  if (!inline_fn || !inline_fn->func_str) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: no inline_fn (nb_fns=%d)\n",
                                     clinl_name(fs), tcc_state->nb_inline_fns));
    return 0;
  }

  if (inline_body_has_apply_args(inline_fn->func_str) || body_uses_frame_builtins(inline_fn->func_str)) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: apply_args\n", clinl_name(fs)));
    return 0;
  }
  if (inline_body_has_shadowed_ident(inline_fn->func_str) ||
      inline_body_has_unsafe_shadowed_ident(inline_fn->func_str, fs)) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: shadowed_ident\n", clinl_name(fs)));
    return 0;
  }
  if (inline_body_has_static_local(inline_fn->func_str)) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: static_local\n", clinl_name(fs)));
    return 0;
  }

  int *fsb = tok_str_buf(inline_fn->func_str);
  int fsl = inline_fn->func_str->len;
  if (macro_ptr && macro_ptr >= fsb && macro_ptr < fsb + fsl) {
    TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: own_macro\n", clinl_name(fs)));
    return 0;
  }
  TCC_DBG_TRACE(dbg_clinl, (stderr, "[CLINL] %s: INLINING\n", clinl_name(fs)));

  /* Build the argument SValue: &vs (address of the cleanup variable). */
  clinl_push_vs_arg(vs);
  SValue arg_val = *vtop;
  --vtop;

  /* --- Create parameter local and store the argument --- */
  Sym *saved_local = local_stack;
  int saved_local_scope = local_scope;
  int saved_inline_const_arg_count = tcc_state->inline_const_arg_count;
  tcc_state->inline_const_arg_count = 0;
  ++local_scope; /* shadow caller's same-named variables */

  int psize, palign;
  psize = type_size(&param_sym->type, &palign);
  if (psize < 4)
    psize = 4;
  if (palign < 4)
    palign = 4;
  loc = tcc_ir_frame_alloc(loc, psize, -palign);

  int pv = param_sym->v & ~SYM_FIELD;
  if (pv == 0)
    pv = anon_sym++;
  /* The prototype's type drops `volatile`; the body's parameter keeps it. */
  CType bind_type = param_sym->type;
  if (param_sym->a.param_volatile)
    bind_type.t |= VT_VOLATILE;
  Sym *psym = sym_push(pv, &bind_type, VT_LOCAL | VT_LVAL, loc);

  SValue store_dst;
  svalue_init(&store_dst);
  store_dst.type = bind_type;
  store_dst.r = VT_LOCAL | VT_LVAL;
  store_dst.vr = psym->vreg;
  store_dst.c.i = loc;
  tcc_ir_put(tcc_state->ir, TCCIR_OP_STORE, &arg_val, NULL, &store_dst);

  /* --- Save parser/codegen state --- */
  CType saved_func_vt = func_vt;
  int saved_func_var = func_var;
  int saved_func_has_label_addr = func_has_label_addr;
  int saved_rsym = rsym;
  const char *saved_funcname = funcname;
  struct scope *saved_root_scope = root_scope;
  uint8_t saved_in_inline_expansion = tcc_state->in_inline_expansion;
  int saved_inline_return_loc = tcc_state->inline_return_loc;
  int saved_inline_return_vr = tcc_state->inline_return_vr;
  uint8_t saved_inline_return_redirected = tcc_state->inline_return_redirected;
  uint8_t saved_inline_return_copied = tcc_state->inline_return_copied;
  /* Scope-exit cleanups are emitted even in CODE_OFF regions (see
   * try_call_scope_cleanup), and the replayed body's internal control flow
   * flips CODE_OFF back on when a forward branch inside it is resolved.  The
   * call this expansion replaces leaves reachability untouched, so the state
   * must survive the replay -- without this, a cleanup body containing an
   * `if` cleared the CODE_OFF a final `return` had set, and the enclosing
   * function got a spurious "function might return no value". */
  int saved_nocode_wanted = nocode_wanted;

  func_vt = s->type; /* void */
  func_var = 0;
  rsym = -1;
  tcc_state->in_inline_expansion = local_scope;
  if (!saved_in_inline_expansion && tcc_state->ir && (tcc_state->ir->lt_on || tcc_state->ir->ab_on))
    tcc_ir_lt_inline_mark(tcc_state->ir, 1);
  tcc_state->inline_return_loc = 0;
  /* -1, not 0: vreg 0 is a real vreg, and a cleanup body is void so nothing
   * should ever bind this one. */
  tcc_state->inline_return_vr = -1;
  tcc_state->inline_return_redirected = 0;
  tcc_state->inline_return_copied = 0;
  if (tcc_state->inline_expansion_depth < INLINE_NEST_MAX)
  {
    /* @src() in the cleanup's body names it (builtin/misc.c src_names_here) */
    tcc_state->inline_src_funcs[tcc_state->inline_expansion_depth] = fs->v & ~SYM_FIELD;
    tcc_state->inline_src_files[tcc_state->inline_expansion_depth] = inline_fn->filename;
  }
  tcc_state->inline_expansion_depth++;
  root_scope = cur_scope;

  /* --- Replay the function body --- */
  int saved_tok = tok;
  CValue saved_tokc = tokc;
  int *inline_label_tokens = NULL;
  int nb_inline_label_tokens = 0;
  Sym **saved_inline_labels =
      inline_hide_label_bindings(inline_fn->func_str, &inline_label_tokens, &nb_inline_label_tokens);

  TokenString *inline_ts = tok_str_alloc();
  inline_ts->data.str = tok_str_buf(inline_fn->func_str);
  inline_ts->allocated_len = 1;
  inline_ts->len = inline_fn->func_str->len;
  int saved_pack[PACK_STACK_SIZE + 1];
  pp_pack_enter(tcc_state, inline_fn->pack, saved_pack);
  OptSnap saved_snap;
  opt_snap_enter(tcc_state, &inline_fn->opts, &saved_snap);
  const char *saved_diag_replay_file = tcc_state->diag_replay_file;
  if (inline_fn->filename)
    tcc_state->diag_replay_file = inline_fn->filename;
  const unsigned saved_diag_parse = tcc_diag_parse_enter(tcc_state);
  begin_macro(inline_ts, 2);
  next();
  block(0);
  end_macro();
  tcc_diag_parse_leave(tcc_state, saved_diag_parse);
  tcc_state->diag_replay_file = saved_diag_replay_file;
  opt_snap_leave(tcc_state, &saved_snap);
  pp_pack_leave(tcc_state, saved_pack);
  inline_restore_label_bindings(inline_label_tokens, saved_inline_labels, nb_inline_label_tokens);

  tok = saved_tok;
  tokc = saved_tokc;

  /* --- Backpatch return jumps --- */
  tcc_ir_backpatch_to_here(tcc_state->ir, rsym);

  /* --- Restore state --- */
  nocode_wanted = saved_nocode_wanted;
  if (!saved_in_inline_expansion && tcc_state->in_inline_expansion && tcc_state->ir && (tcc_state->ir->lt_on || tcc_state->ir->ab_on))
    tcc_ir_lt_inline_mark(tcc_state->ir, 0);
  tcc_state->in_inline_expansion = saved_in_inline_expansion;
  tcc_state->inline_return_loc = saved_inline_return_loc;
  tcc_state->inline_return_vr = saved_inline_return_vr;
  tcc_state->inline_return_redirected = saved_inline_return_redirected;
  tcc_state->inline_return_copied = saved_inline_return_copied;
  tcc_state->inline_expansion_depth--;
  func_vt = saved_func_vt;
  func_var = saved_func_var;
  func_has_label_addr = saved_func_has_label_addr;
  rsym = saved_rsym;
  funcname = saved_funcname;
  root_scope = saved_root_scope;
  tcc_state->inline_const_arg_count = saved_inline_const_arg_count;
  sym_pop(&local_stack, saved_local, 0);
  local_scope = saved_local_scope;

  (void)psym;
  return 1;
}

void try_call_scope_cleanup(Sym *stop)
{
  Sym *cls = cur_scope->cl.s;

  /* Cleanups must still be emitted in CODE_OFF regions (unreachable by fallthrough)
   * because forward gotos can jump to cleanup landing pads.
   * Still suppress in true no-eval/const-expression contexts.
   */
  if (nocode_wanted & ~CODE_OFF_BIT)
    return;

  for (; cls != stop; cls = cls->next)
  {
    Sym *fs, *vs;

#ifdef CONFIG_TCC_BCHECK
    if (cls->type.t == CLEANUP_BCHECK)
    {
      bcheck_cleanup(cls);
      continue;
    }
#endif
    if (cls->type.t)
    {
      if (cls->type.t == CLEANUP_DEFER || cleanup_error_exit)
        defer_replay(cls);
      continue;
    }
    fs = cls->cleanup_func;
    vs = cls->prev_tok;

    /* Try to inline-expand the cleanup body in place; falls back to a normal
     * PARAM/CALL when the cleanup function is too large or otherwise unsafe
     * to inline.  Inlining is critical for tests like 101_cleanup where the
     * cleanup function is small (`glob_i += *i`) but called tens of
     * thousands of times. */
    if (try_inline_cleanup_call(fs, vs))
      continue;

    vpushsym(&fs->type, fs);
    const int call_id = tcc_state->ir ? tcc_state->ir->next_call_id++ : 0;
    /* gcc and clang allow a cleanup function to return any type and discard
     * the value.  A return made through a hidden result pointer (a struct
     * returned in memory) needs that buffer passed as the call's first
     * argument: without it &vs lands in r0, where the callee expects the
     * result pointer, and the callee writes the struct over the variable and
     * what follows (docs/bugs/cleanup-struct-return-gets-no-result-buffer.md).
     * Register returns (including the r0/r1 aggregate of gfunc_regpair_ret)
     * and the hard-float s-register shape (gfunc_sret_vfp_words) get no
     * hidden argument, so they keep the one-argument call. */
    int sret_arg = 0;
    if (fs->type.ref)
    {
      CType *rt = &fs->type.ref->type;
      if ((rt->t & VT_BTYPE) == VT_STRUCT || (rt->t & VT_COMPLEX))
      {
        const int variadic = fs->type.ref->f.func_type == FUNC_ELLIPSIS;
        CType ret;
        int ret_align, regsize, ret_nregs;
        ret_nregs = gfunc_sret_fn(fs, rt, variadic, &ret, &ret_align, &regsize);
        if (ret_nregs <= 0 && !gfunc_sret_vfp_words(rt, variadic))
        {
          /* Same buffer shape as gfunc_call's sret argument: at least
           * word-aligned, with the bcheck padding byte when enabled. */
          int size, align;
          size = type_size(rt, &align);
          loc = tcc_ir_frame_alloc_ret_temp(loc, size, -(align < 4 ? 4 : align));
          tcc_ir_frame_note_type(loc, rt);
#ifdef CONFIG_TCC_BCHECK
          if (tcc_state->do_bounds_check)
            --loc;
#endif
          vseti(VT_LOCAL, loc);
          SValue sret_num;
          svalue_init(&sret_num);
          sret_num.vr = -1;
          sret_num.r = VT_CONST;
          sret_num.c.i = TCCIR_ENCODE_PARAM(call_id, 0);
          tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, vtop, &sret_num, NULL);
          vtop--;
          if (tcc_state->ir && tcc_state->ir->lt_on)
            tcc_ir_lt_note_implicit(tcc_state->ir, call_id);
          tcc_ir_frame_note_sret_call(call_id, size);
          sret_arg = 1;
        }
      }
    }
    clinl_push_vs_arg(vs);
    SValue src1;
    svalue_init(&src1);
    src1.vr = -1;
    src1.r = VT_CONST;
    src1.c.i = TCCIR_ENCODE_PARAM(call_id, sret_arg);
    LOG_CODEGEN("FUNCPARAMVAL push: site=scope_cleanup call_id=%d param_idx=%d vtop_r=0x%x vtop_vr=%d", call_id,
                TCCIR_DECODE_PARAM_IDX((uint32_t)src1.c.i), vtop->r, vtop->vr);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, vtop, &src1, NULL);
    SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, sret_arg + 1);
    /* A nested handler needs its static chain, as at any other call. */
    nested_emit_set_chain(nested_call_begin(fs, NULL));
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &vtop[-1], &call_id_sv, NULL);
    vtop -= 2;
  }
}

void try_call_cleanup_goto(Sym *cleanupstate)
{
  Sym *oc, *cc;
  int ocd, ccd;

  if (!cur_scope->cl.s)
    return;

  /* search NCA of both cleanup chains given parents and initial depth */
  ocd = cleanupstate ? cleanupstate->v & ~SYM_FIELD : 0;
  for (ccd = cur_scope->cl.n, oc = cleanupstate; ocd > ccd; --ocd, oc = oc->next)
    ;
  for (cc = cur_scope->cl.s; ccd > ocd; --ccd, cc = cc->next)
    ;
  for (; cc != oc; cc = cc->next, oc = oc->next, --ccd)
    ;

  try_call_scope_cleanup(cc);
}

/* call 'func' for each __attribute__((cleanup(func))) */
void block_cleanup(struct scope *o)
{
  int jmp = -1; /* -1 = no pending jump */
  Sym *g, **pg;
  for (pg = &pending_gotos; (g = *pg) && g->c > o->cl.n;)
  {
    if (g->prev_tok->r & LABEL_FORWARD)
    {
      Sym *pcl = g->next;
      if (jmp < 0)
        jmp = gjmp(-1); /* -1 = no chain */
      tcc_ir_backpatch_to_here(tcc_state->ir, pcl->jnext);
      try_call_scope_cleanup(o->cl.s);
      pcl->jnext = gjmp(-1); /* -1 = no chain */
      if (!o->cl.n)
        goto remove_pending;
      g->c = o->cl.n;
      pg = &g->prev;
    }
    else
    {
    remove_pending:
      *pg = g->prev;
      sym_free(g);
    }
  }
  tcc_ir_backpatch_to_here(tcc_state->ir, jmp);
  try_call_scope_cleanup(o->cl.s);
}
