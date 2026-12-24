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

/* block.c -- Statement and compound-block parsing, scopes and VLA handling.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* ------------------------------------------------------------------------- */
/* VLA */

static void vla_restore(int loc)
{
  if (!loc)
    return;

  if (tcc_state->ir)
  {
    tcc_ir_gen_vla_sp_restore(tcc_state->ir, loc);
  }
  else
  {
    gen_vla_sp_restore(loc);
  }
}

static void vla_leave(struct scope *o)
{
  struct scope *c = cur_scope, *v = NULL;
  for (; c != o && c; c = c->prev)
    if (c->vla.num)
      v = c;
  if (v)
    vla_restore(v->vla.locorig);
}
/* ------------------------------------------------------------------------- */
/* local scopes */

static void new_scope(struct scope *o)
{
  /* copy and link previous scope */
  *o = *cur_scope;
  o->prev = cur_scope;
  cur_scope = o;
  /* Reset VLA bookkeeping for the new scope. The scope struct is copied from
   * the parent, so we must clear these fields or we'll restore SP using the
   * parent's slots. */
  cur_scope->vla.num = 0;
  cur_scope->vla.loc = 0;
  cur_scope->vla.locorig = 0;
  /* NOTE: We no longer unconditionally save SP for every scope. A pre-VLA SP
   * save slot is allocated lazily only if/when the first VLA is declared in
   * this scope. */
  /* record local declaration stack position */
  o->lstk = local_stack;
  o->llstk = local_label_stack;
  o->kind = 0;
  o->mserial = tok_macro_serial;
  {
    TCCIRState *ir = tcc_state ? tcc_state->ir : NULL;
    o->first_obj = ir ? ir->frame_obj_count : 0;
    o->first_insn = ir ? ir->next_instruction_index : 0;
#if defined(CONFIG_TCC_DEBUG) && CONFIG_TCC_DEBUG_ENV
    o->first_var = ir ? ir->next_local_variable : 0;
#endif
  }
  o->level = ++local_scope;
  tcc_recover_scope_opened(o);
}

/* The value of a statement expression is an rvalue read at its end: still an
 * lvalue (`({ int x __attribute__((cleanup(f))) = v; x; })`, `({ g++; g; })`),
 * it would be read after the cleanups ran and after the rest of the enclosing
 * expression (`({ g++; g; }) + h()`), not where the braces end. */
static void stmt_expr_settle_value(void)
{
  const int bt = vtop->type.t & VT_BTYPE;
  if ((vtop->r & VT_LVAL) && (vtop->r & VT_VALMASK) < VT_CMP && bt != VT_VOID && bt != VT_STRUCT && bt != VT_FUNC &&
      !(vtop->type.t & (VT_ARRAY | VT_COMPLEX)) && !nocode_wanted)
  {
    gv(RC_TYPE(vtop->type.t));
    /* a variable's register is not a copy: its later writes would show in the value */
    if (vtop->vr >= 0 && TCCIR_DECODE_VREG_TYPE(vtop->vr) != TCCIR_VREG_TYPE_TEMP)
    {
      SValue src = *vtop, dest;
      svalue_init(&dest);
      dest.type = vtop->type;
      dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
      tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, &src, NULL, &dest);
      vtop->vr = dest.vr;
    }
  }
}

static void prev_scope(struct scope *o, int is_expr)
{
  if (is_expr)
    stmt_expr_settle_value();

  if (o->cl.s != o->prev->cl.s)
  {
    block_cleanup(o->prev);
    defer_free_entries(o->cl.s, o->prev->cl.s);
  }
  /* the stack of the block's VLAs is released after its cleanups ran (they may read an object in it) */
  vla_leave(o->prev);
  /* -Wlifetime: the owned locals of the block end here, after its cleanups */
  if (tcc_state->ir && (tcc_state->ir->lt_nb_vars || tcc_state->ir->lt_nb_slots))
  {
    if (tcc_state->ir->lt_nb_vars)
      tcc_ir_lt_scope_end(tcc_state->ir, local_stack, o->lstk);
    /* the last one is the function body's closing brace */
    if (!tcc_state->in_inline_expansion)
      tcc_state->ir->lt_end_line = file ? file->line_num : 0;
  }

  /* pop locally defined labels */
  label_pop(&local_label_stack, o->llstk, is_expr);

  /* In the is_expr case (a statement expression is finished here),
     vtop might refer to symbols on the local_stack.  Either via the
     type or via vtop->sym.  We can't pop those nor any that in turn
     might be referred to.  To make it easier we don't roll back
     any symbols in that case; some upper level call to block() will
     do that.  We do have to remove such symbols from the lookup
     tables, though.  sym_pop will do that.  */

  /* pop locally defined symbols */
  if (tcc_state && tcc_state->ir && !is_expr && !tcc_state->in_inline_expansion && local_scope > 1 &&
      (tcc_ir_dp_wanted() || tcc_state->ir->lt_on))
    tcc_ir_dp_scope_vars(tcc_state->ir, local_stack, o->lstk, o->first_insn, tcc_state->ir->next_instruction_index);
  pop_local_syms(o->lstk, is_expr);
  /* and unbind the names of the nested functions the block defined */
  nested_auto_check(local_scope);
  nested_scope_end(local_scope);

  /* The block's objects live only while it runs (C11 6.2.4p6), whatever their
   * address did: frame colouring may then give another block's objects the
   * same bytes, so the locals of a function's disjoint statements (the cases
   * of a switch, an if and its else, inside a loop or not) do not all add up
   * in its frame.  Not for a statement expression, whose value may live in
   * one of them, nor inside an inlined body, whose objects the expansion ends
   * itself -- the local its return is redirected into outlives the braces. */
  if (tcc_state && tcc_state->ir && !is_expr && !tcc_state->in_inline_expansion)
    tcc_ir_frame_scope_block(tcc_state->ir, o->first_obj, o->first_insn, tcc_state->ir->next_instruction_index);
  if (tcc_state && tcc_state->ir)
    tcc_ir_exec_var_scope(tcc_state->ir, o->first_var, o->first_insn);
  cur_scope = o->prev;
  --local_scope;
}

/* -Wlifetime: the local stack where the innermost loop body and switch body
   began; break and continue end the scopes of what was declared since */
static Sym *lt_loop_lstk, *lt_switch_lstk;

/* objsize.c: S was declared in the innermost loop's body (so a back edge
   finds it declared again, not carrying a later store) */
int block_declared_in_loop(Sym *s)
{
  for (Sym *p = local_stack; p && p != lt_loop_lstk; p = p->prev)
    if (p == s)
      return 1;
  return 0;
}

/* leave a scope via break/continue(/goto) */
static void leave_scope(struct scope *o, Sym *body_lstk)
{
  if (!o)
    return;
  try_call_scope_cleanup(o->cl.s);
  vla_leave(o);
  if (body_lstk && tcc_state->ir && tcc_state->ir->lt_nb_vars)
    tcc_ir_lt_scope_end(tcc_state->ir, local_stack, body_lstk);
}

/* short versiona for scopes with 'if/do/while/switch' which can
   declare only types (of struct/union/enum) */
static void new_scope_s(struct scope *o)
{
  o->lstk = local_stack;
  ++local_scope;
}

static void prev_scope_s(struct scope *o)
{
  sym_pop(&local_stack, o->lstk, 0);
  --local_scope;
}

/* ------------------------------------------------------------------------- */
/* call block from 'for do while' loops */

static void lblock(int *bsym, int *csym)
{
  struct scope *lo = loop_scope, *co = cur_scope;
  int *b = co->bsym, *c = co->csym;
  Sym *lt_loop = lt_loop_lstk, *lt_switch = lt_switch_lstk;
  if (csym)
  {
    co->csym = csym;
    loop_scope = co;
    lt_loop_lstk = local_stack;
  }
  else
    lt_switch_lstk = local_stack;
  co->bsym = bsym;
  block(0);
  co->bsym = b;
  lt_loop_lstk = lt_loop;
  lt_switch_lstk = lt_switch;
  if (csym)
  {
    co->csym = c;
    loop_scope = lo;
  }
}

/* Return vtop (when B) from the current function: leave every scope up to
 * the function's -- its defers, and its errdefers when ERROR_EXIT --, then
 * hand the value over.  The jump to the epilogue is gen_return_jump. */
/* Whether the statement block() last parsed cannot complete: it returns,
 * breaks, continues, jumps or calls a noreturn function, or all its arms do.
 * Loops and switches count as completing.  Read by yasc_catch only. */
int stmt_diverges;

/* -Wimplicit-fallthrough (FT_*): how the statement block() last parsed ends,
 * and the line it starts on.  A statement after one that cannot complete is
 * unreachable: it keeps FT_DIVERGES until a label.  Code generation never
 * reads these. */
int stmt_ft, stmt_ft_line;
/* parse_attribute / parse_c23_attribute met `fallthrough` */
int attr_fallthrough_seen;
/* -Wdangling-else: the statement block() last parsed is an if with an else,
 * or a loop whose body is one -- an `else` after it would bind to that if */
/* yasc `unused(a, b);` (after `unused`, at the '('): parameters or locals
   the function leaves alone on purpose, as the parameter word `unused T a`
   says -- no -Wunused-parameter / -Wunused-variable, and for a parameter no
   -Wparam-access.  No code.  Out of line: block() is recursive. */
static void yasc_mark_unused_ok(Sym *f, Sym *s)
{
  s->ymod |= SYM_UNUSED_OK;
  /* a parameter (scope 1, the body's blocks are deeper): its declaration
     too, which -Wparam-access reads */
  if (sym_scope(s) == 1 && f && f->type.ref)
    for (Sym *p = sym_first(f->type.ref); p; p = p->next)
      if ((p->v & ~SYM_FIELD) == s->v)
      {
        p->ymod |= SYM_UNUSED_OK;
        break;
      }
}

static __attribute__((noinline)) void yasc_unused_stmt(void)
{
  Sym *f = tcc_state->cur_func_sym;
  skip('(');
  for (;;)
  {
    Sym *s = tok >= TOK_UIDENT ? sym_find(tok) : NULL;
    if (!s || !sym_scope(s) || IS_ENUM_VAL(s->type.t) || (s->type.t & VT_TYPEDEF) ||
        (s->type.t & VT_BTYPE) == VT_FUNC)
      tcc_error("unused(...) names the function's parameters or locals: '%s' is not one", get_tok_str(tok, NULL));
    yasc_mark_unused_ok(f, s);
    next();
    if (tok != ',')
      break;
    next();
  }
  skip(')');
  skip(';');
}

/* yasc `unsafe_suppress(leak, a, b);` (after the word, at the '('): one
   check off for the function's owned variables named.  The selector `leak`:
   their leaks are not reported -- a stub deallocator handed what its
   allocator never allocates yet.  Every other check on them stays (freed
   twice, used after it was freed, null).  Like unused(...), it says the
   variables are left alone on purpose.  No code; -funsafe-report lists it. */
static __attribute__((noinline)) void yasc_unsafe_suppress_stmt(void)
{
  BufferedFile *bf;
  const char *fn = tcc_diag_file(&bf);
  const int line = file ? file->line_num : 0;
  skip('(');
  if (tok < TOK_UIDENT || strcmp(get_tok_str(tok, NULL), "leak"))
    tcc_error("unsafe_suppress(...) takes what it turns off first: 'leak', not '%s'", get_tok_str(tok, NULL));
  next();
  skip(',');
  for (;;)
  {
    Sym *s = tok >= TOK_UIDENT ? sym_find(tok) : NULL;
    if (!s || !sym_scope(s) || IS_ENUM_VAL(s->type.t) || (s->type.t & VT_TYPEDEF) ||
        (s->type.t & VT_BTYPE) == VT_FUNC)
      tcc_error("unsafe_suppress(leak, ...) names the function's parameters or locals: '%s' is not one",
                get_tok_str(tok, NULL));
    /* `drop struct T *b` (a destructor of what *b owns): its members' leaks */
    if (!(type_yasc(&s->type) & (YASC_OWNED | YASC_DROP)))
      tcc_error("unsafe_suppress(leak, ...): '%s' owns nothing, so it cannot leak", get_tok_str(tok, NULL));
    if (tcc_state->ir)
      tcc_ir_lt_suppress_leak(tcc_state->ir, s->vreg);
    yasc_mark_unused_ok(tcc_state->cur_func_sym, s); /* left alone on purpose, as unused(...) says */
    next();
    if (tok != ',')
      break;
    next();
  }
  skip(')');
  skip(';');
  tcc_unsafe_note(tcc_state, fn, line, "unsafe_suppress(leak, ...)");
}

static int stmt_dangling;

/* -Wimplicit-fallthrough: a case or default label on LINE, reached from the
 * statement above it (FT_ENTRY) */
static void check_fallthrough(int ft_entry, int line)
{
  if (ft_entry != FT_FALLS || !fe_check_on(tcc_state->warn_implicit_fallthrough))
    return;
  /* gcc's -Wimplicit-fallthrough=3: a fall-through comment right before it */
  if (tcc_diag_marked(tcc_state, line, DIAG_KEY_FALLTHROUGH_COMMENT))
    return;
  if (!tcc_diag_first(tcc_state, stmt_ft_line, DIAG_KEY_FALLTHROUGH))
    return;
  tcc_warning_c(warn_implicit_fallthrough)("%i:this statement may fall through", stmt_ft_line);
  tcc_note("%i:here", line);
}

/* gcc's (unconditional) "attribute 'fallthrough' not preceding a case label
 * or default label": a fall-through statement ending on LINE, tok the token
 * after it.  A statement after it, or the switch body's '}', is no label; an
 * if arm's (tcc lets it stand there: `else` follows) and an inner block's end
 * are taken as they are. */
static int compound_depth; /* compound statements open */
static int block_do_brace; /* the '{' about to open is a do statement's body */

static void check_fallthrough_placement(int line)
{
  if (!cur_switch || tok == TOK_CASE || tok == TOK_DEFAULT || tok == TOK_ELSE || !fe_check_on(WARN_ON))
    return;
  if (tok == '}' && compound_depth != cur_switch->body_depth)
    return;
  if (!tcc_diag_first(tcc_state, line, DIAG_KEY(DIAG_KEY_FALLTHROUGH, 1)))
    return;
  tcc_warning("%i:attribute 'fallthrough' not preceding a case label or default label", line);
}

/* -Wswitch: a switch on a value of an enum type (sw->sv keeps it): a case
 * value no enumerator has, and, with no default, an enumerator no case
 * handles.  Enumerators of equal value count once.  At the switch's end,
 * before case_sort, on the unsorted cases. */
static void check_switch_enum(struct switch_t *sw, int line)
{
  Sym *en = sw->sv.type.ref, *e, *e2;
  const int t = sw->sv.type.t;
  char name[64];
  if (!IS_ENUM(t) || !en || !fe_check_on(tcc_state->warn_switch))
    return;
  if ((en->v & ~SYM_STRUCT) < SYM_FIRST_ANOM)
    snprintf(name, sizeof name, " 'enum %s'", get_tok_str(en->v & ~SYM_STRUCT, NULL));
  else
    name[0] = 0;
  for (int i = 0; i < sw->n; i++)
  {
    const struct case_t *cr = sw->p[i];
    if (cr->v1 != cr->v2) /* a GNU case range */
      continue;
    for (e = en->next; e; e = e->next)
      if (value64(sym_enum_val(e), t) == (uint64_t)cr->v1)
        break;
    if (!e && tcc_diag_first(tcc_state, cr->line, DIAG_KEY(DIAG_KEY_SWITCH, (unsigned)cr->v1 << 1 | 1)))
      tcc_warning_c(warn_switch)("%i:case value '%lld' not in enumerated type%s", cr->line,
                                 (t & VT_UNSIGNED) ? (long long)(uint64_t)cr->v1 : (long long)cr->v1, name);
  }
  if (sw->def_sym && !sw->def_unreachable)
    return;
  for (e = en->next; e; e = e->next)
  {
    const uint64_t v = value64(sym_enum_val(e), t);
    int handled = 0;
    for (e2 = en->next; e2 != e; e2 = e2->next) /* the same value was reported */
      if (value64(sym_enum_val(e2), t) == v)
        break;
    if (e2 != e)
      continue;
    for (int i = 0; i < sw->n && !handled; i++)
      handled = (t & VT_UNSIGNED) ? (uint64_t)sw->p[i]->v1 <= v && v <= (uint64_t)sw->p[i]->v2
                                  : sw->p[i]->v1 <= (int64_t)v && (int64_t)v <= sw->p[i]->v2;
    if (!handled && tcc_diag_first(tcc_state, line, DIAG_KEY(DIAG_KEY_SWITCH, (unsigned)e->v << 1)))
      tcc_warning_c(warn_switch)("%i:enumeration value '%s' not handled in switch", line, get_tok_str(e->v, NULL));
  }
}

/* yasc: a switch on a tagged union's tag with no default handles every
   value its members name (as Zig's switch on a union(enum)); the values
   that select nothing need no case */
static void check_switch_tagged(struct switch_t *sw, int line)
{
  const YascTagged *y = &yasc_tagged[sw->ytu - 1];
  const int t = sw->sv.type.t;
  char missing[256];
  int n = 0;
  missing[0] = 0;
  for (int k = 0; k < y->nvals; k++)
  {
    const uint64_t v = value64(y->vals[k], t);
    int handled = 0;
    for (int i = 0; i < sw->n && !handled; i++)
      handled = (t & VT_UNSIGNED) ? (uint64_t)sw->p[i]->v1 <= v && v <= (uint64_t)sw->p[i]->v2
                                  : sw->p[i]->v1 <= (int64_t)v && (int64_t)v <= sw->p[i]->v2;
    if (handled)
      continue;
    int l = strlen(missing);
    if (y->vnames[k])
      snprintf(missing + l, sizeof missing - l, "%s%s", n++ ? ", " : "", get_tok_str(y->vnames[k], NULL));
    else
      snprintf(missing + l, sizeof missing - l, "%s%lld", n++ ? ", " : "", (long long)y->vals[k]);
  }
  if (n)
    /* a yasc rule (tcc_yasc_rule), said at the switch's line */
    _tcc_warning_once(tcc_state->strict_lifetime ? offsetof(TCCState, warn_lifetime) : offsetof(TCCState, warn_none),
                      line, "a switch on the tag '%s' does not handle %s: add %s, or a default",
                      get_tok_str(y->tag_tok, NULL), missing, n > 1 ? "their cases" : "its case");
}

/* -Wempty-body: an `if` or `else` (WHAT) whose body is the `;` at LINE */
static void check_empty_body(const char *what, int line)
{
  if (!fe_check_on(tcc_state->warn_empty_body) || !tcc_diag_first(tcc_state, line, DIAG_KEY_EMPTY_BODY))
    return;
  tcc_warning_c(warn_empty_body)("%i:suggest braces around empty body in an '%s' statement", line, what);
}

/* -Wparentheses: the condition just parsed (on LINE) is an assignment without
 * parentheses of its own */
static void check_cond_assign(int line)
{
  if (!expr_eq_assigned || !fe_check_on(tcc_state->warn_parentheses) ||
      !tcc_diag_first(tcc_state, line, DIAG_KEY(DIAG_KEY_PARENTHESES, 1)))
    return;
  tcc_warning_c(warn_parentheses)("%i:suggest parentheses around assignment used as truth value", line);
}

void gen_return_emit(int b, int error_exit)
{
  int saved_error_exit;
  /* The return operand may still be an lvalue (`return a[i];`).  If it lives
   * in a VLA, leaving the scope restores SP (freeing the VLA) before the
   * RETURNVALUE materialises the load, so the read would hit released stack.
   * Load it into a temp first. */
  if (b && tcc_state->ir && (func_vt.t & VT_BTYPE) != VT_STRUCT && (vtop->r & VT_LVAL))
  {
    struct scope *sc;
    int has_vla = 0;
    for (sc = cur_scope; sc && sc != root_scope; sc = sc->prev)
      if (sc->vla.num)
        has_vla = 1;
    if (has_vla)
    {
      if (vtop->type.t & VT_COMPLEX)
      {
        /* A vreg temp holds a scalar (8 bytes of a _Complex double), so a
         * scalar LOAD would drop the imaginary part.  Copy the whole value
         * to a frame slot first, as defer_settle_return_value does. */
        int align;
        const int size = type_size(&vtop->type, &align);
        CValue cv;
        cv.i = loc = tcc_ir_frame_alloc(loc, size, -align);
        vsetc(&vtop->type, VT_LOCAL | VT_LVAL, &cv);
        vtop->vr = -1;
        vswap();
        vstore();
      }
      else
      {
        SValue load_dst;
        svalue_init(&load_dst);
        load_dst.type = vtop->type;
        load_dst.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        load_dst.r = 0;
        load_dst.c.i = 0;
        tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, vtop, NULL, &load_dst);
        vtop->vr = load_dst.vr;
        vtop->r = 0;
      }
    }
  }
  if (b)
    defer_settle_return_value();
  saved_error_exit = cleanup_error_exit;
  cleanup_error_exit = error_exit;
  leave_scope(root_scope, NULL);
  cleanup_error_exit = saved_error_exit;
#ifdef CONFIG_TCC_BCHECK
  /* -b: alloca's blocks and the parameters whose address was taken die here
     (the value read first: it may be one of them); the block-scope locals
     were dropped by their scopes' cleanup entries just above.  An inlined
     body's alloca blocks die with the caller's frame. */
  if (tcc_state->do_bounds_check && !tcc_state->in_inline_expansion && tcc_state->ir && tcc_state->ir->bc_locals_n)
  {
    if (b && (func_vt.t & VT_BTYPE) != VT_STRUCT)
      gv(RC_TYPE(vtop->type.t));
    bcheck_func_exit();
  }
#endif
  if (b)
  {
    if (tcc_state->in_inline_expansion)
    {
      if ((func_vt.t & VT_BTYPE) == VT_STRUCT)
      {
        /* Struct return in inline expansion: instead of copying to the
         * return slot, redirect inline_return_loc to point at the source
         * if it's a simple stack local.  This eliminates one memmove —
         * the caller's assignment will copy directly from the inlined
         * function's local variable. */
        if ((vtop->r & (VT_LOCAL | VT_LVAL)) == (VT_LOCAL | VT_LVAL) && vtop->vr == -1 &&
            !tcc_state->inline_return_redirected && !tcc_state->inline_return_copied)
        {
          /* Only the FIRST return may retarget the slot.  Retargeting again
           * would move the caller's read away from the slot the first
           * return left its value in — and that first return emits no copy,
           * so its path would read an uninitialized slot (a two-return
           * `return local;` / `return f();` body did exactly that).  Later
           * returns take the vstore() copy below, which writes into this
           * same retargeted slot.  Nor may a return retarget once an earlier
           * one copied into the slot: that copy's path would read the local. */
          LOG_INLINE_STRUCT("[inline-struct] redirect return: loc %d -> %d", (int)tcc_state->inline_return_loc,
                            (int)vtop->c.i);
          tcc_state->inline_return_loc = vtop->c.i;
          tcc_state->inline_return_redirected = 1;
          vtop--;
        }
        else
        {
          /* Fallback: copy via vstore() when source is not a simple local */
          SValue src_save = *vtop;
          tcc_state->inline_return_copied = 1;
          vtop--;
          CValue ret_cv;
          ret_cv.i = tcc_state->inline_return_loc;
          vsetc(&func_vt, VT_LOCAL | VT_LVAL, &ret_cv);
          vtop->vr = -1;
          vpushv(&src_save);
          vstore();
          vtop--;
        }
      }
      else
      {
        /* Inside inline expansion: store return value to local slot
         * instead of emitting RETURNVALUE IR op.
         * Must materialize VT_CMP/VT_JMP (comparison flags) into a 0/1
         * register value before the STORE, just like gfunc_return does
         * via tcc_ir_codegen_cmp_jmp_set.  Without this, a return of a
         * comparison expression (e.g. "return a >= b;") would store the
         * raw operand register instead of the boolean result. */
        tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
        /* If vtop is an lval (e.g. "return *p;" or "return x;" where x is
         * a local), emit an explicit LOAD into a temp first.  Without this
         * the resulting STORE would carry a DEREF source operand, which
         * the 64-bit store backend cannot split via mach_make_hi_half
         * (it expects a register pair, not a pointer).  Mirrors the
         * LOAD step in gfunc_return for the non-inline return path. */
        if (vtop->r & VT_LVAL)
        {
          SValue load_dst;
          svalue_init(&load_dst);
          load_dst.type = vtop->type;
          load_dst.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
          load_dst.r = 0;
          load_dst.c.i = 0;
          tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, vtop, NULL, &load_dst);
          vtop->vr = load_dst.vr;
          vtop->r = 0;
        }
        SValue ret_dst;
        svalue_init(&ret_dst);
        ret_dst.type = func_vt;
        /* The inline return slot is allocated at a minimum of 4 bytes (see
         * the rsize clamp where inline_ret_loc is carved out), and the
         * consumer of the expanded call reads it as a word.  Storing a
         * narrow return type at its own width left the upper bytes of the
         * slot uninitialised, so the reader tested stack garbage:
         *   strb rX,[sp,#4] ... ldr rX,[sp,#4]; cmp rX,#0
         * made `if (u8_returning_fn(...))` a coin flip.  The value is
         * already zero/sign-extended in its register, so writing the whole
         * word is correct for a narrow read of the slot as well as for the
         * word read the consumer actually performs. */
        {
          int ret_bt = ret_dst.type.t & VT_BTYPE;
          if (ret_bt == VT_BOOL || ret_bt == VT_BYTE || ret_bt == VT_SHORT)
            ret_dst.type.t = (ret_dst.type.t & ~VT_BTYPE) | VT_INT;
        }
        ret_dst.r = VT_LOCAL | VT_LVAL;
        /* The vreg (when the call site bound one) makes this a write to a
         * compiler-generated local rather than to a raw frame slot, so the
         * allocator can keep the inlined return value in a register. */
        ret_dst.vr = tcc_state->inline_return_vr;
        ret_dst.c.i = tcc_state->inline_return_loc;
        tcc_ir_put(tcc_state->ir, TCCIR_OP_STORE, vtop, NULL, &ret_dst);
        vtop--;
      }
    }
    else
    {
      gfunc_return(&func_vt);
      /* -Wlifetime: takes(p) leaves p to the caller at an error exit */
      if (error_exit && tcc_state->ir)
        tcc_ir_lt_error_return(tcc_state->ir);
    }
  }
}

/* The line of the `return` whose jump comes next: the jump is emitted after
   its ';', so file->line_num is already the next token's (-Wlifetime). */
static int gen_return_line;

/* yasc: a function whose result a parameter chooses (YASC_PARAM_SEL,
   `T *?@(buf ? borrows(buf) : owned(free)) f(...)`).  Each return says
   which answer it is -- buf itself, an owned value, nullptr, anything else
   -- and -Wlifetime holds it to what is known of buf there
   (tcc_ir_lt_sel_return).  buf and anything else are converted to the
   borrowing result, so the declared (owned) one says nothing of them. */
static int yasc_sel_ret_kind = -1;
static int32_t yasc_sel_ret_vreg = -1;

__attribute__((noinline)) static int yasc_sel_return_cast(void)
{
  Sym *f = tcc_state->cur_func_sym, *pa, *body, *v;
  int k = 0, name = 0, kind;
  yasc_sel_ret_kind = -1;
  if (!tcc_state->yasc || pp_in_c() || tcc_state->in_inline_expansion || !f || !f->type.ref ||
      (func_vt.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !func_vt.ref)
    return 0;
  for (pa = sym_first(f->type.ref); pa; pa = pa->next, k++)
    if (pa->yasc & YASC_PARAM_SEL)
    {
      name = pa->v & ~SYM_FIELD;
      break;
    }
  if (!pa || k >= YASC_BORROWS_MAX_PARAMS)
    return 0;
  for (body = local_stack; body && !(body->v == name && (body->yasc & YASC_BODY_PARAM)); body = body->prev)
    ;
  if (!body)
    return 0;
  v = (vtop->r & VT_LVAL) ? yasc_vtop_var() : NULL;
  if (is_null_pointer(vtop))
    kind = TCC_SEL_RET_NULL;
  else if (v == body)
    kind = TCC_SEL_RET_BORROW;
  else if (type_yasc(&vtop->type) & YASC_OWNED)
    kind = TCC_SEL_RET_OWNED;
  else
    kind = TCC_SEL_RET_OTHER;
  yasc_sel_ret_kind = kind;
  yasc_sel_ret_vreg = body->vreg;
  if (kind != TCC_SEL_RET_BORROW && kind != TCC_SEL_RET_OTHER)
    return 0;
  {
    CType vt = func_vt;
    int q = func_vt.ref->yasc;
    vt.ref = sym_pointer_node_b(&func_vt.ref->type, (q & ~(YASC_OWNED | YASC_FRESH | YASC_DROP | YASC_TAKEN)) | YASC_VIEW,
                                kind == TCC_SEL_RET_BORROW ? 1 << k : YASC_BORROWS_STATIC);
    yasc_returning = 1;
    gen_assign_cast(&vt);
    yasc_returning = 0;
  }
  return 1;
}

/* The return just compiled is the body's last statement: does code falling
   through it reach cleanups of the body still to be compiled? */
static int return_falls_into_cleanups(void)
{
  TCCIRState *ir = tcc_state->ir;
  if (!ir || !cur_scope->cl.s || cur_scope->cl.s == root_scope->cl.s)
    return 0;
  return ir->next_instruction_index > 0 &&
         ir->compact_instructions[ir->next_instruction_index - 1].op != TCCIR_OP_RETURNVALUE;
}

/* Jump to the function's epilogue (or past an inlined body). */
void gen_return_jump(void)
{
  SValue dest;
  /* -Wlifetime: this jump past the last instruction is a return */
  if (tcc_state->ir->lt_nb_vars && !tcc_state->in_inline_expansion)
    tcc_ir_lt_return(tcc_state->ir, gen_return_line ? gen_return_line : file ? file->line_num : 0);
  gen_return_line = 0;
  svalue_init(&dest);
  dest.vr = -1;
  dest.r = VT_CONST; /* Mark as constant so jump target is stored in u.imm32 */
  dest.c.i = rsym;   /* Chain return jumps: point to previous rsym */
  rsym = tcc_ir_put(tcc_state->ir, TCCIR_OP_JUMP, NULL, NULL, &dest);
}

/* block() is on the parser's recursive path (a compound statement, an if,
   an inline expansion's body: two frames a level), so what only some
   statements need is out of line -- an AttributeDef is 116 bytes on the
   device, an SValue 40 -- and its frame keeps the scope and the counters. */

/* A JUMP to TARGET (a chain head, -1 for a jump patched later): its index */
static __attribute__((noinline)) int block_jump(int target)
{
  SValue dest;
  svalue_init(&dest);
  dest.vr = -1;
  dest.r = VT_CONST; /* Mark as constant so jump target is stored in u.imm32 */
  dest.c.i = target;
  return tcc_ir_put(tcc_state->ir, TCCIR_OP_JUMP, NULL, NULL, &dest);
}

/* Attributes on a statement, T the first token (already read past): 1 when
   they belong to the statement that follows, 0 when the statement is just
   them (`[[fallthrough]];`), tok then on the ';' */
static __attribute__((noinline)) int block_stmt_attributes(int t)
{
  AttributeDef ad_stmt;
  unget_tok(t);
  memset(&ad_stmt, 0, sizeof ad_stmt);
  attr_fallthrough_seen = 0;
  while (tok == TOK_ATTRIBUTE1 || tok == TOK_ATTRIBUTE2 || tok == '[')
  {
    if (tok == '[')
    {
      if (!parse_c23_attribute(&ad_stmt))
        break;
    }
    else
      parse_attribute(&ad_stmt);
  }
  return tok != ';';
}

/* Attributes after a label (e.g. 'unused'): whether 'unused' was one */
static __attribute__((noinline)) int block_label_attributes(void)
{
  AttributeDef ad_tmp;
  memset(&ad_tmp, 0, sizeof ad_tmp);
  parse_attribute(&ad_tmp);
  return ad_tmp.attr_unused;
}

/* The switch value on vtop into a new temp vreg, for the case comparisons */
static __attribute__((noinline)) void block_switch_value_copy(void)
{
  SValue dest;
  svalue_init(&dest);
  dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
  /* Preserve the original type so the IR can tag the vreg correctly
    (notably VT_LLONG needs 8-byte spill slots). */
  dest.type = vtop->type;
  tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, vtop, NULL, &dest);
  vtop->vr = dest.vr;
  vtop->r = 0;
}

/* A non-local goto out of a nested function: longjmp through the parent's
   jmp_buf at BUF_OFF, a capture reached through the static chain */
static __attribute__((noinline)) void block_nonlocal_goto(int buf_off)
{
  /* Create SValue for buffer address via chain-relative access.
   * vreg=-1 + VT_LOCAL + is_lval=false → MACH_OP_CHAIN_REL with no deref,
   * giving us the address of the buffer in the parent's frame. */
  SValue buf_sv;
  svalue_init(&buf_sv);
  buf_sv.type.t = VT_INT;
  buf_sv.type.ref = NULL;
  buf_sv.r = VT_LOCAL;  /* FP-relative in parent, becomes chain-relative */
  buf_sv.c.i = buf_off; /* the jmp_buf capture's offset range */
  buf_sv.vr = -1;       /* no vreg = pure stack offset → triggers CHAIN_REL */

  /* Emit NL_LONGJMP: restores callee-saved regs, SP from 40-byte buffer and jumps to resume addr */
  tcc_ir_put(tcc_state->ir, TCCIR_OP_NL_LONGJMP, &buf_sv, NULL, NULL);
}

/* A loop whose controlling expression, on vtop, is a true constant. */
static int loop_cond_true(void)
{
  return (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST && !is_float(vtop->type.t) && vtop->c.i != 0;
}

static void loop_may_not_end(void)
{
  if (!nocode_wanted)
    tcc_state->ir->may_not_end = 1;
}

/* The jump of `goto S`: into S's chain while S is ahead, through the
   cleanups it leaves. */
static void gen_label_goto(Sym *s)
{
  if (s->r & LABEL_FORWARD)
  {
    /* start new goto chain for cleanups, linked via label->next */
    if (cur_scope->cl.s && !nocode_wanted)
    {
      sym_push2(&pending_gotos, SYM_FIELD, 0, cur_scope->cl.n);
      pending_gotos->prev_tok = s;
      s = sym_push2(&s->next, SYM_FIELD, 0, 0);
      /* sym_push2 zeroes the Sym, but 0 is a valid IR instruction index:
       * an empty chain must be -1 (what label_push stores), otherwise
       * gjmp() links this goto's JMP to instruction 0 and the label's
       * backpatch walks into it.  That is harmless while instruction 0
       * is not a jump, but at -O1+ a const-folded leading `if (f())`
       * makes it one, and it gets silently retargeted at the label. */
      s->jnext = -1;
      pending_gotos->next = s;
    }
    s->jnext = gjmp(s->jnext);
  }
  else
  {
    try_call_cleanup_goto(s->cleanupstate);
    loop_may_not_end();
    gjmp_addr(s->jind);
  }
}

/* The edges of an `asm goto` that still have a store to make: the asm branches
   to FROM[k], a label of its own, which runs EMIT(ARG) and goes on to the
   statement's label TO[k].  The fall-through path jumps over all of them. */
ST_FUNC void gen_asm_goto_trampolines(Sym **from, Sym **to, int n, void (*emit)(void *), void *arg)
{
  int k, skip = gjmp(-1);

  for (k = 0; k < n; k++)
  {
    Sym *s = from[k];

    s->r = LABEL_DEFINED;
    s->jind = gind();
    tcc_ir_label_note(tcc_state->ir, s->jind);
    tcc_ir_asm_label_note(tcc_state->ir, s->c, s->jind);
    tcc_state->ir->basic_block_start = 1;
    emit(arg);
    gen_label_goto(to[k]);
  }
  gind(); /* code again after the last goto */
  if (skip >= 0)
    tcc_ir_backpatch_to_here(tcc_state->ir, skip);
  tcc_state->ir->basic_block_start = 1;
}

void block(int flags)
{
  int a, b, c, d, e, t, kind, then_diverges;
  struct scope o;
  Sym *s;
  /* -Wimplicit-fallthrough / -Wdangling-else bookkeeping (no code depends on it) */
  int ft_entry, ft, line0, code_on0, dangling;

  if (flags & STMT_EXPR)
  {
    /* default return value is (void) */
    vpushi(0);
    vtop->type.t = VT_VOID;
  }

again:
  /* Only the expression statement below discards a value; every other
   * statement (a declaration's initializer, a nested one inside a
   * statement expression) uses it. */
  discarded_call_vtop = NULL;
  if (yasc_ntagged | yasc_nreg)
    yasc_stmt_forget();
  t = kind = tok;
  stmt_diverges = 0;
  ft_entry = stmt_ft;
  ft = -1; /* -1: an ordinary statement, see the end */
  line0 = file ? file->line_num : 0;
  /* yasc unsafe(expr) owns its line (a statement's first instruction for it) */
  if (yasc_unsafe_expr_line)
    yasc_unsafe_line_check(line0);
  yasc_stmt_bol = tok_prev_line < line0;
  code_on0 = !(nocode_wanted & CODE_OFF_BIT);
  dangling = 0;
  /* If the token carries a value, next() might destroy it. Only with
     invalid code such as f(){"123"4;} */
  if (TOK_HAS_VALUE(t))
    goto expr;
  next();
  if (objsize_ab_watch)
    objsize_branch_stmt(t); /* -Warray-bounds in loops: what may skip the rest */

  if (debug_modes)
    tcc_tcov_check_line(tcc_state, 0), tcc_tcov_block_begin(tcc_state);

  if (t == TOK_ATTRIBUTE1 || t == TOK_ATTRIBUTE2 || (t == '[' && tok == '['))
  {
    /* attributes on a statement: `[[fallthrough]];`,
       `__attribute__((fallthrough));` (in a compound statement decl() reads
       them as an empty declaration) */
    if (block_stmt_attributes(t))
      goto again; /* attributes on the statement that follows */
    next();
    ft = attr_fallthrough_seen ? FT_ATTR : -2;
    if (attr_fallthrough_seen)
      check_fallthrough_placement(line0);
  }
  else if (t == TOK_IF)
  {
    int then_ft, then_line, then_dangling;
    new_scope_s(&o);
    skip('(');
    gexpr();
    check_cond_assign(line0);
    check_nonvoid_value();
    skip(')');
    a = tcc_ir_codegen_test_gen(tcc_state->ir, 1, -1);
    {
      const int empty_line = tok == ';' ? file->line_num : 0;
      stmt_ft = FT_FALLS;
      stmt_ft_line = line0;
      block(0);
      if (empty_line && tok != TOK_ELSE)
        check_empty_body("if", empty_line);
    }
    then_diverges = stmt_diverges;
    then_ft = stmt_ft, then_line = stmt_ft_line, then_dangling = stmt_dangling;
    if (tok == TOK_ELSE)
    {
      int if_nocode, else_nocode;
      if_nocode = nocode_wanted; /* save reachability after if-body */
      d = block_jump(-1);        /* Will be patched to end of else block */
      tcc_ir_backpatch_to_here(tcc_state->ir, a);
      CODE_ON(); /* Code after if-branch is reachable via else path */
      next();
      if (tok == ';')
        check_empty_body("else", file->line_num);
      stmt_ft = FT_FALLS;
      stmt_ft_line = line0;
      block(0);
      stmt_diverges &= then_diverges;
      /* falls if an arm does; else marked if an arm is; else diverges */
      if (then_ft == FT_FALLS || stmt_ft == FT_FALLS)
        ft = FT_FALLS;
      else if (then_ft == FT_ATTR || stmt_ft == FT_ATTR)
        ft = FT_ATTR;
      else
        ft = FT_DIVERGES;
      dangling = 1;
      else_nocode = nocode_wanted; /* save reachability after else-body */
      tcc_ir_backpatch_to_here(tcc_state->ir, d);
      /* If both branches are unreachable (both returned/broke),
         code after the if-else is also unreachable */
      if ((if_nocode & else_nocode) & CODE_OFF_BIT)
        nocode_wanted |= CODE_OFF_BIT;
      else
        CODE_ON();
    }
    else
    {
      tcc_ir_backpatch_to_here(tcc_state->ir, a);
      CODE_ON(); /* Code after if is reachable when condition is false */
      stmt_diverges = 0;
      ft = FT_FALLS; /* the false path */
      (void)then_line;
      /* -Wdangling-else: `if (a) if (b) x; else y;` */
      if (then_dangling && fe_check_on(tcc_state->warn_dangling_else) &&
          tcc_diag_first(tcc_state, line0, DIAG_KEY_DANGLING_ELSE))
        tcc_warning_c(warn_dangling_else)("%i:suggest explicit braces to avoid ambiguous 'else'", line0);
    }
    prev_scope_s(&o);
  }
  else if (t == TOK_WHILE)
  {
    new_scope_s(&o);
    d = gind();
    tcc_ir_un_mark_label(tcc_state->ir);
    const_init_forget_all();
    skip('(');
    objsize_loop_hdr++; /* runs again after the body (builtin/objsize.c) */
    gexpr();
    objsize_loop_hdr--;
    check_cond_assign(line0);
    check_nonvoid_value();
    skip(')');
    // fprintf(stderr, "WHILE_COND: file=%s line=%d r=0x%x type=0x%x vr=%d VT_LVAL=%d VT_VALMASK=0x%x btype=0x%x\n",
    //         file->filename, file->line_num, vtop->r, vtop->type.t, vtop->vr, (vtop->r & VT_LVAL) ? 1 : 0,
    //         vtop->r & VT_VALMASK, vtop->type.t & VT_BTYPE);
    // a = gvtst(1, 0);
    if (loop_cond_true())
      loop_may_not_end();
    a = tcc_ir_codegen_test_gen(tcc_state->ir, 1, -1);
    b = -1; /* Initialize continue chain with -1 sentinel */
    stmt_ft = FT_FALLS;
    lblock(&a, &b);
    dangling = stmt_dangling;
    /* while (1) with no break: nothing after it is reached */
    ft = a == -1 ? FT_DIVERGES : FT_FALLS;
    d = gjmp_addr(d);
    // gsym_addr(b, d);
    tcc_ir_backpatch_to_here(tcc_state->ir, a);
    tcc_ir_backpatch(tcc_state->ir, b, d);
    if (a == -1)
      nocode_wanted |= CODE_OFF_BIT; /* as for(;;): a non-void function needs no return after it */
    // gsym(a);
    prev_scope_s(&o);
  }
  else if (t == '{')
  {
    if (debug_modes)
      tcc_debug_stabn(tcc_state, N_LBRAC, ind - func_ind);
    new_scope(&o);
    o.kind = flags & STMT_EXPR ? SCOPE_STMT_EXPR : SCOPE_BRACE;
    if (block_do_brace)
      o.kind |= SCOPE_DO;
    block_do_brace = 0;
    compound_depth++;

    /* handle local labels declarations */
    while (tok == TOK_LABEL)
    {
      do
      {
        next();
        if (tok < TOK_UIDENT)
          expect("label identifier");
        Sym *lbl = label_push(&local_label_stack, tok, LABEL_DECLARED);
        /* -Wunused-label: a nested function's goto may be its only use, and
           nothing parses that body before the label is popped */
        lbl->ymod |= SYM_UNUSED_OK;
        /* Allocate a 10-word nonlocal-goto jmp_buf on the stack for each
         * __label__. ARM stores r4-r11 (callee-saved regs), SP, resume_addr;
         * x86_64 rbx rbp r12-r15, rsp, resume_addr.
         * This ensures longjmp from a nested function restores all register
         * state correctly, not just FP/SP. */
        if (tcc_state->ir)
        {
          loc = (loc - 10 * PTR_SIZE) & ~7; /* 10 words, 8-byte aligned */
          lbl->c = loc;          /* store buffer FP offset in label sym */
        }
        next();
      } while (tok == ',');
      skip(';');
    }

    while (tok != '}')
    {
      const int decl_line = file->line_num;
      attr_fallthrough_seen = 0;
      /* a declaration is a statement to unsafe(expr)'s line rule too */
      if (yasc_unsafe_expr_line)
        yasc_unsafe_line_check(decl_line);
      yasc_stmt_bol = tok_prev_line < decl_line;
      /* Keep a preceding statement's FT_DIVERGES across non-declarations
         (e.g. case/default labels) and unreachable declarations, while still
         resetting stmt_ft if an initializer's nested catch block diverged. */
      const int ft_before = stmt_ft;
      decl(VT_LOCAL);
      stmt_diverges = (nocode_wanted & CODE_OFF_BIT) != 0;
      if (ft_before != FT_DIVERGES && !(nocode_wanted & CODE_OFF_BIT) && stmt_ft == FT_DIVERGES)
        stmt_ft = FT_FALLS, stmt_ft_line = decl_line;
      /* `[[fallthrough]];` and `__attribute__((fallthrough));` read as an
         empty declaration */
      if (attr_fallthrough_seen && stmt_ft != FT_DIVERGES)
        stmt_ft = FT_ATTR, stmt_ft_line = file->line_num;
      if (attr_fallthrough_seen)
        check_fallthrough_placement(decl_line);
      if (tok != '}')
      {
        if (flags & STMT_EXPR)
        {
          attr_check_discard(); /* the statement before, not the last one */
          if (tcc_state->unused_on)
            unused_stmt_expr_drop(); /* -Wunused-value: so is its value */
          vpop();
        }
        block(flags | STMT_COMPOUND);
      }
    }
    /* the block ends as its last statement; leaving the scope runs defers
       (block() again), which must not count */
    ft = stmt_ft, line0 = stmt_ft_line, dangling = 0;
    yasc_rbrace_line = file ? file->line_num : 0; /* an unsafe { }'s end */
    compound_depth--;

    prev_scope(&o, flags & STMT_EXPR);
    if (debug_modes)
      tcc_debug_stabn(tcc_state, N_RBRAC, ind - func_ind);
    /* Suppress next() only for the outermost '}' of an inline expansion body.
     * For nested '{...}' blocks inside the inline body, next() must fire so
     * that the enclosing while(tok != '}') loop can continue correctly.
     * in_inline_expansion stores the local_scope level of the inline entry;
     * the outermost '}' is exactly when local_scope equals that level. */
    if (local_scope && !(tcc_state->in_inline_expansion && local_scope == tcc_state->in_inline_expansion))
      next();
    else if (!nocode_wanted && yasc_void_union_falls_off())
    {
      /* a `!void` function's end: success */
    }
    else if (!local_scope)
    {
      /* For main(), always generate return 0 even if nocode_wanted is set
       * (which can happen due to control flow analysis after if/else etc.) */
      if (nocode_wanted && !strcmp(funcname, "main") && (func_vt.t & VT_BTYPE) == VT_INT)
        CODE_ON();
      if (!nocode_wanted)
        check_func_return();
    }
  }
  else if (t == TOK_RETURN)
  {
    const int return_line = file ? file->line_num : 0; /* past the ';' when the jump is emitted */
    if (defer_body_active())
      tcc_error("'return' in a defer body");
    if (type_is_errunion(&func_vt))
    {
      yasc_return_stmt();
      goto return_tail;
    }
    b = (func_vt.t & VT_BTYPE) != VT_VOID;
    if (tok != ';')
    {
      const uint8_t saved_tre = tcc_state->tre_return_expr;
      tcc_state->tre_return_expr = b && !tcc_state->in_inline_expansion;
      gexpr();
      tcc_state->tre_return_expr = saved_tre;
      if (b)
      {
        if (yasc_pp_live && (type_yasc(&func_vt) & YASC_OWNED))
          yasc_pp_return(vtop); /* plain_param.c */
        if (!yasc_sel_return_cast())
        {
          yasc_returning = 1;
          gen_assign_cast(&func_vt);
          yasc_returning = 0;
        }
      }
      else
      {
        if (vtop->type.t != VT_VOID)
          tcc_warning_once(warn_return_type, "void function returns a value");
        vtop--;
        print_vstack("block(1)");
      }
    }
    else if (b)
    {
      tcc_warning_once(warn_return_type, "'return' with no value");
      b = 0;
    }
    gen_return_emit(b, 0);
    if (yasc_sel_ret_kind >= 0)
    {
      if (b && tcc_state->ir)
        tcc_ir_lt_sel_return(tcc_state->ir, yasc_sel_ret_kind, yasc_sel_ret_vreg);
      yasc_sel_ret_kind = -1;
    }
  return_tail:
    skip(';');
    /* jump unless last stmt in top-level block -- or the body's cleanups,
       compiled after it (a goto may reach them), would run again on a
       return that is no RETURNVALUE (void, a value through memory) */
    if (tok != '}' || local_scope != 1 || return_falls_into_cleanups())
    {
      gen_return_line = return_line;
      gen_return_jump();
    }
    if (debug_modes)
      tcc_tcov_block_end(tcc_state, -1);
    CODE_OFF();
    stmt_diverges = 1;
  }
  else if (t == TOK_BREAK)
  {
    /* compute jump */
    if (!cur_scope->bsym)
      tcc_error(defer_body_active() ? "'break' out of a defer body" : "cannot break");
    if (cur_switch && cur_scope->bsym == cur_switch->bsym)
      leave_scope(cur_switch->scope, lt_switch_lstk);
    else
      leave_scope(loop_scope, lt_loop_lstk);
    *cur_scope->bsym = block_jump(*cur_scope->bsym);
    // *cur_scope->bsym = gjmp(*cur_scope->bsym);
    skip(';');
  }
  else if (t == TOK_CONTINUE)
  {
    /* compute jump */
    if (!cur_scope->csym)
      tcc_error(defer_body_active() ? "'continue' out of a defer body" : "cannot continue");
    leave_scope(loop_scope, lt_loop_lstk);
    // *cur_scope->csym = gjmp(*cur_scope->csym);
    *cur_scope->csym = block_jump(*cur_scope->csym);
    skip(';');
  }
  else if (t == TOK_FOR)
  {
    int saved_line_num, ab_for;
    new_scope(&o);
    o.kind = SCOPE_FOR;

    skip('(');
    ab_for = objsize_for_begin(); /* -Warray-bounds on the loop's last trip (objsize.c) */
    if (tok != ';')
    {
      /* c99 for-loop init decl? */
      if (!decl(VT_JMP))
      {
        /* no, regular for-loop init expr */
        const int effects = uv_effects, line = file->line_num;
        gexpr();
        unused_discard(effects, line, 0);
        vpop_discarded();
      }
    }
    skip(';');
    a = b = -1; /* Initialize break/continue chains with -1 sentinel */
    c = d = gind();
    const_init_forget_all();
    if (ab_for)
      objsize_for_phase(OS_FOR_COND);
    if (tok != ';')
    {
      objsize_loop_hdr++;
      gexpr();
      objsize_loop_hdr--;
      if (ab_for)
        objsize_for_phase(OS_FOR_STEP);
      check_cond_assign(line0);
      check_nonvoid_value();
      if (loop_cond_true())
        loop_may_not_end();
      a = tcc_ir_codegen_test_gen(tcc_state->ir, 1, -1);
    }
    else
    {
      loop_may_not_end();
      if (ab_for)
        objsize_for_phase(OS_FOR_STEP);
    }
    skip(';');
    if (tok != ')')
    {
      // e = gjmp(0);
      e = block_jump(-1);
      // d = gind();
      c = tcc_state->ir->next_instruction_index;
      {
        const int effects = uv_effects, line = file->line_num;
        objsize_loop_hdr++;
        gexpr();
        objsize_loop_hdr--;
        unused_discard(effects, line, 0);
      }
      vpop_discarded();
      gjmp_addr(d);
      tcc_ir_backpatch_to_here(tcc_state->ir, e);
      // gsym(e);
    }
    skip(')');
    o.kind |= SCOPE_FOR_BODY;
    /* Save line number before loop body for backward jump */
    saved_line_num = file->line_num;
    stmt_ft = FT_FALLS;
    if (ab_for)
      objsize_for_phase(OS_FOR_BODY);
    lblock(&a, &b);
    if (ab_for)
      objsize_for_end();
    dangling = stmt_dangling;
    /* Temporarily restore line number for backward jump instruction */
    {
      int cur_line = file->line_num;
      file->line_num = saved_line_num;
      d = gjmp_addr(c);
      file->line_num = cur_line;
    }
    tcc_ir_backpatch_to_here(tcc_state->ir, a);
    tcc_ir_backpatch(tcc_state->ir, b, c);
    /* If there was no exit condition and no break (a == -1 after lblock),
       the loop is infinite and code after it is unreachable. */
    ft = a == -1 ? FT_DIVERGES : FT_FALLS;
    if (a == -1)
      nocode_wanted |= CODE_OFF_BIT;
    // gsym_addr(b, d);
    // gsym(a);
    prev_scope(&o, 0);
  }
  else if (t == TOK_DO)
  {
    new_scope_s(&o);
    a = b = -1; /* Initialize break/continue chains with -1 sentinel */
    d = gind();
    tcc_ir_un_mark_label(tcc_state->ir);
    const_init_forget_all();
    if (tok == ';' && fe_check_on(tcc_state->warn_empty_body) &&
        tcc_diag_first(tcc_state, file->line_num, DIAG_KEY_EMPTY_BODY))
      tcc_warning_c(warn_empty_body)("%i:suggest braces around empty body in 'do' statement", file->line_num);
    stmt_ft = FT_FALLS;
    block_do_brace = tok == '{';
    lblock(&a, &b);
    /* continue jumps land at the condition check of the do/while */
    tcc_ir_backpatch_to_here(tcc_state->ir, b);
    skip(TOK_WHILE);
    skip('(');
    gexpr();
    check_cond_assign(file->line_num);
    check_nonvoid_value();
    skip(')');
    skip(';');
    /* do ... while (1) with no break: nothing after it is reached */
    const int forever = loop_cond_true();
    if (forever)
      loop_may_not_end();
    // c = gvtst(0, 0);
    c = tcc_ir_codegen_test_gen(tcc_state->ir, 0, -1);

    // gsym_addr(c, d);
    tcc_ir_backpatch(tcc_state->ir, c, d);
    // gsym(a);
    tcc_ir_backpatch_to_here(tcc_state->ir, a);
    if (forever && a == -1)
      nocode_wanted |= CODE_OFF_BIT;
    prev_scope_s(&o);
  }
  else if (t == TOK_SWITCH)
  {
    struct switch_t *sw;

    sw = tcc_mallocz(sizeof *sw);
    sw->bsym = &a;
    sw->scope = cur_scope;
    sw->prev = cur_switch;
    sw->nocode_wanted = nocode_wanted;
    sw->body_depth = compound_depth + 1;
    cur_switch = sw;

    new_scope_s(&o);
    skip('(');
    gexpr();
    skip(')');
    if (!is_integer_btype(vtop->type.t & VT_BTYPE))
      tcc_error("switch value not an integer");
    if (yasc_ntagged && tcc_state->yasc)
      sw->ytu = yasc_tag_switch_of(vtop);
    /* Materialise VT_CMP / VT_JMP* (comparison, !, &&, ||) into a 0/1 value
     * before saving: the dispatch is emitted after the body, where the flags
     * or jump chain are long gone and vr would be an operand's vreg. */
    tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
    sw->sv = *vtop--; /* save switch value */
    print_vstack("block(2)");
    a = -1; /* Initialize break chain with -1 sentinel */
    b = block_jump(-1); /* Initial jump target, will be patched */
    // b = gjmp(0); /* jump to first case */
    stmt_ft = FT_LABEL; /* the first case is reached by no statement */
    lblock(&a, NULL);
    /* If the switch has a default label, no explicit breaks were emitted
     * (a == -1), and the last case ends with dead code (return/goto/continue),
     * then ALL paths through the switch exit without reaching code after it.
     * Must be checked before the implicit break overwrites 'a'. */
    int switch_exits_all = sw->def_sym && (a == -1) && (nocode_wanted & CODE_OFF_BIT);
    ft = sw->def_sym && a == -1 && stmt_ft == FT_DIVERGES ? FT_DIVERGES : FT_FALLS;
    check_switch_enum(sw, line0);
    if (sw->ytu && (!sw->def_sym || sw->def_unreachable))
      check_switch_tagged(sw, line0);
    a = block_jump(a);
    // a = gjmp(a); /* add implicit break */
    /* case lookup */
    // gsym(b);

    prev_scope_s(&o);
    if (sw->nocode_wanted)
      goto skip_switch;
    case_sort(sw);
    sw->bsym = NULL; /* marker for 32bit:gen_opl() */
    vpushv(&sw->sv);
    // gv(RC_INT);
    c = tcc_state->ir->next_instruction_index; /* save start of case comparisons */
    /* Emit the switch dispatch under `line0` so diagnostics (such as
     * -Wuninitialized) and debug lines point at `switch (...)`, not after `}`. */
    int switch_table_id = -1;
    {
      int saved_switch_line = file->line_num;
      file->line_num = line0;
    /* The switch value is copied into a temporary vreg used by the case
      comparison chain.  When it already IS a plain temp or register-parameter
      vreg the copy is pure overhead — it is never coalesced away, so it costs
      a `mov` and a second live range spanning the whole switch body (the
      dispatch block sits after the bodies).  Reuse the vreg directly there.

      Three exclusions:
        - anything narrower than a register.  The copy is what widens a
          `char`/`short` switch value once; reused, every node of the compare
          chain re-materialises the extension (pr48809::foo +82, pr91632::foo
          +16 instructions without this guard), and the widened temp is also
          what lets const-prop collapse a constant-argument call;
        - a VAR vreg, which keeps its own identity through the body — the copy
          is what pins the dispatch to the entry value;
        - sw->n == 0, where `c` would otherwise point at whatever follows the
          empty comparison chain instead of a real landing instruction. */
    int use_jump_table = switch_can_use_jump_table(sw);
    int sv_vreg_type = vtop->vr >= 0 ? TCCIR_DECODE_VREG_TYPE(vtop->vr) : -1;
    int sv_btype = vtop->type.t & VT_BTYPE;
    int sv_full_width = (sv_btype == VT_INT || sv_btype == VT_LLONG || sv_btype == VT_PTR);
    int reuse_switch_vreg = sw->n > 0 && sv_full_width && !(vtop->type.t & VT_BITFIELD) &&
                            !tcc_ir_operand_needs_dereference(vtop) &&
                            (sv_vreg_type == TCCIR_VREG_TYPE_TEMP ||
                             (sv_vreg_type == TCCIR_VREG_TYPE_PARAM && !(vtop->r & VT_LOCAL)));
    if (!reuse_switch_vreg)
      block_switch_value_copy();
    /* Force bitfield extraction before switch comparison / jump table.
     * The ASSIGN above copies the raw containing word into the temp vreg;
     * the bitfield bits must be extracted (SHL+SAR) now so that ALL
     * subsequent uses — bounds check AND SWITCH_TABLE — operate on the
     * extracted integer, not the full word.  Without this, the bounds
     * check extracts on a duplicated copy while SWITCH_TABLE still sees
     * the unextracted full word, causing a wild jump. */
    if (vtop->type.t & VT_BITFIELD)
      gv(RC_INT);
    /* Build case jump chain; start with empty default chain (-1).
     * Use jump table for dense switches, otherwise fall back to binary search. */
    if (use_jump_table)
    {
      switch_table_id = tcc_state->ir->num_switch_tables; /* ID of the table about to be created */
      d = gcase_jump_table(sw, -1);
    }
    else
    {
      d = gcase(sw->p, sw->n, -1);
    }
    file->line_num = saved_switch_line;
    }
    vpop();

    tcc_ir_backpatch(tcc_state->ir, b, c);
    int def_target;
    if (sw->def_sym)
    {
      tcc_ir_backpatch(tcc_state->ir, d, sw->def_sym);
      def_target = sw->def_sym;
    }
    else
    {
      tcc_ir_backpatch_to_here(tcc_state->ir, d);
      def_target = tcc_state->ir->next_instruction_index;
    }
    /* Resolve switch table default entries: gcase_jump_table() initially sets
     * default entries to -1 (unresolved forward reference).  Now that the
     * default label is known, update those entries so the codegen backpatcher
     * can emit correct PC-relative offsets instead of falling back to the
     * epilogue address. */
    if (switch_table_id >= 0)
    {
      TCCIRSwitchTable *table = &tcc_state->ir->switch_tables[switch_table_id];
      table->default_target = def_target;
      for (int k = 0; k < table->num_entries; k++)
      {
        if (table->targets[k] < 0)
          table->targets[k] = def_target;
      }
    }
    /* The dispatch goes in front of the bodies once the function is done
     * (switch_head.c). */
    {
      TCCIRState *ir = tcc_state->ir;
      if (ir->switch_heads_n + 3 > ir->switch_heads_cap)
      {
        ir->switch_heads_cap = ir->switch_heads_cap * 2 + 24;
        ir->switch_heads = tcc_realloc(ir->switch_heads, sizeof(int) * ir->switch_heads_cap);
      }
      ir->switch_heads[ir->switch_heads_n++] = b;
      ir->switch_heads[ir->switch_heads_n++] = c;
      ir->switch_heads[ir->switch_heads_n++] = ir->next_instruction_index;
    }
    // gsym(d);
  skip_switch:
    /* break label */
    // gsym(a);
    tcc_ir_backpatch_to_here(tcc_state->ir, a);
    /* If every path through the switch exits (has default, no breaks, last
     * case is dead code), code after the switch is unreachable. Restore
     * CODE_OFF so that check_func_return() is not triggered spuriously. */
    if (switch_exits_all)
      CODE_OFF();
    end_switch();
  }
  else if (t == TOK_CASE)
  {
    struct case_t *cr;
    if (!cur_switch)
      expect("switch");
    if (defer_body_active())
      tcc_error("label in a defer body");
    check_fallthrough(ft_entry, line0);
    stmt_ft = FT_LABEL;
    cr = tcc_malloc(sizeof(struct case_t));
    dynarray_add(&cur_switch->p, &cur_switch->n, cr);
    t = switch_promoted_type(cur_switch->sv.type.t);
    cr->v1 = cr->v2 = value64(expr_const64(), t);
    if (tok == TOK_DOTS && gnu_ext)
    {
      next();
      cr->v2 = value64(expr_const64(), t);
      if (case_cmp(cr->v2, cr->v1) < 0)
        tcc_warning_once_always("empty case range");
    }
    /* case and default are unreachable from a switch under nocode_wanted */
    if (!cur_switch->nocode_wanted)
      cr->ind = gind();
    cr->line = file->line_num;
    skip(':');
    goto block_after_label;
  }
  else if (t == TOK_DEFAULT)
  {
    if (!cur_switch)
      expect("switch");
    if (defer_body_active())
      tcc_error("label in a defer body");
    if (cur_switch->def_sym)
      tcc_error("too many 'default'");
    check_fallthrough(ft_entry, line0);
    stmt_ft = FT_LABEL;
    cur_switch->def_sym = cur_switch->nocode_wanted ? -1 : gind();
    skip(':');
    /* yasc `default: unreachable`: says every value has its case, so the
     * missing-case checks still look */
    if (tcc_state->yasc && tok == TOK_unreachable && !sym_find(TOK_unreachable))
      cur_switch->def_unreachable = 1;
    goto block_after_label;
  }
  else if (t == TOK_GOTO)
  {
    if (defer_body_active())
      tcc_error("'goto' in a defer body");
    vla_restore(cur_scope->vla.locorig);
    if (tok == '*' && gnu_ext)
    {
      /* computed goto */
      next();
      gexpr();
      if ((vtop->type.t & VT_BTYPE) != VT_PTR)
        expect("pointer");
      ggoto();
    }
    else if (tok >= TOK_UIDENT)
    {
      /* Check for non-local goto from nested function to parent __label__ */
      NestedFunc *cur_nf = tcc_state->current_nested_func;
      int is_nonlocal_goto = 0;
      if (cur_nf && tcc_state->ir)
      {
        for (int ngi = 0; ngi < cur_nf->nb_nlgotos; ngi++)
        {
          if (cur_nf->nlgoto_label_tokens[ngi] == tok)
          {
            /* This is a non-local goto - emit longjmp to parent's jmp_buf.
             * The jmp_buf is accessed as a captured variable via the static chain. */
            int buf_off = cur_nf->nlgoto_buf_offsets[ngi];
            /* The buffer is a capture: address it by its range in this frame. */
            for (int ci = 0; ci < cur_nf->nb_captured && ci < tcc_state->ir->captured_count; ci++)
              if (cur_nf->captured_tokens[ci] == -tok)
                buf_off = tcc_state->ir->captures[ci].vbase;

            block_nonlocal_goto(buf_off);
            /* longjmp doesn't return - mark code as dead */
            CODE_OFF();
            is_nonlocal_goto = 1;
            next();
            break;
          }
        }
      }

      if (!is_nonlocal_goto)
      {
        s = label_find(tok);
        /* put forward definition if needed */
        if (!s)
          s = label_push(&global_label_stack, tok, LABEL_FORWARD);
        else if (s->r == LABEL_DECLARED)
          s->r = LABEL_FORWARD;
        s->ymod |= SYM_UNUSED_REF; /* -Wunused-label */

        gen_label_goto(s);
        next();
      } /* !is_nonlocal_goto */
    }
    else
    {
      expect("label identifier");
    }
    skip(';');
  }
  else if (t == TOK_ASM1 || t == TOK_ASM2 || t == TOK_ASM3)
  {
    asm_instr();
  }
  else if (t == TOK_unsafe && tcc_state->yasc && tok == '{' && !sym_find(TOK_unsafe))
  {
    yasc_unsafe_block();
  }
  else if (t == TOK_UNUSED1 && tcc_state->yasc && tok == '(' && !sym_find(TOK_UNUSED1) && !pp_in_c())
  {
    yasc_unused_stmt();
  }
  else if (t == TOK_unsafe_suppress && tcc_state->yasc && tok == '(' && !sym_find(TOK_unsafe_suppress) && !pp_in_c())
  {
    yasc_unsafe_suppress_stmt();
  }
  else if (t == TOK_defer && tcc_state->yasc)
  {
    defer_stmt(CLEANUP_DEFER);
  }
  else if (t == TOK_errdefer && tcc_state->yasc)
  {
    if (!type_is_errunion(&func_vt))
      tcc_error("errdefer in a function that does not return an error union");
    defer_stmt(CLEANUP_ERRDEFER);
  }
  else
  {
    if (tok == ':' && t >= TOK_UIDENT)
    {
      /* label case */
      const int label_line = file->line_num;
      if (defer_body_active())
        tcc_error("label in a defer body");
      next();
      objsize_label(); /* a goto back here: the followed allocations are lost */
      s = label_find(t);
      if (s)
      {
        if (s->r == LABEL_DEFINED)
          tcc_error("duplicate label '%s'", get_tok_str(s->v, NULL));
        s->r = LABEL_DEFINED;
        if (s->next)
        {
          Sym *pcl; /* pending cleanup goto */
          for (pcl = s->next; pcl; pcl = pcl->prev)
            if (pcl->jnext >= 0) /* Only backpatch if there's an actual forward jump */
              tcc_ir_backpatch_to_here(tcc_state->ir, pcl->jnext);
          sym_pop(&s->next, NULL, 0);
        }
        /* the gotos from outside every cleanup scope chain through the label itself, next to the ones above */
        if (s->jnext >= 0) /* Only backpatch if there's an actual forward jump */
          tcc_ir_backpatch_to_here(tcc_state->ir, s->jnext);
      }
      else
      {
        s = label_push(&global_label_stack, t, LABEL_DEFINED);
      }
      s->jind = gind();
      tcc_ir_label_note(tcc_state->ir, s->jind);
      tcc_ir_asm_label_note(tcc_state->ir, s->c, s->jind);
      tcc_state->ir->basic_block_start = 1;
      if (ASM_LABEL_ID_VALID(s->c) || s->c == -3)
        tcc_state->ir->next_insn_is_jump_target = 1;
      const_init_forget_all();
      s->cleanupstate = cur_scope->cl.s;
      stmt_ft = FT_LABEL;
      {
        /* Accept attributes after labels (e.g. 'unused') */
        const int attr_unused = block_label_attributes();
        if (tcc_state->unused_on)
          unused_label_defined(s, label_line, attr_unused);
      }
      goto label_attributes_done;

    block_after_label:
      block_label_attributes(); /* Accept attributes after labels (e.g. 'unused') */
    label_attributes_done:
      tcc_ir_un_mark_label(tcc_state->ir);
      if (debug_modes)
        tcc_tcov_reset_ind(tcc_state);
      vla_restore(cur_scope->vla.locorig);

      ft = FT_LABEL;
      if (tok != '}')
      {
        if (0 == (flags & STMT_COMPOUND))
          goto again;
        /* C23: insert implicit null-statement whithin compound statement */
      }
      else
      {
        /* we accept this, but it is a mistake */
        tcc_warning_once(warn_all, "deprecated use of label at end of compound statement");
      }
    }
    else
    {
      /* expression case */
      if (t == ';')
        ft = -2; /* the null statement: as if it were not there */
      if (t != ';')
      {
        unget_tok(t);
      expr:
        if (flags & STMT_EXPR)
        {
          const int effects = uv_effects, line = file->line_num;
          attr_check_discard(); /* the statement before this one */
          vpop();
          gexpr();
          if (tcc_state->unused_on)
            unused_stmt_expr_end(effects, line);
        }
        else
        {
          const int effects = uv_effects, line = file->line_num;
          discarded_call_vtop = vtop;
          gexpr();
          unused_discard(effects, line, 0);
          discarded_call_vtop = NULL;
          tcc_ir_codegen_drop_return(tcc_state->ir);
          attr_check_discard();
          if (tcc_state->yasc)
          {
            yasc_assigned_value();
            yasc_verify_discard();
          }
          gv_discarded_volatile();
          vpop();
        }
        skip(';');
        stmt_diverges = (nocode_wanted & CODE_OFF_BIT) != 0; /* a noreturn call */
      }
    }
  }

  /* break, continue and goto leave; a loop or a switch may complete */
  if (kind == TOK_BREAK || kind == TOK_CONTINUE || kind == TOK_GOTO)
    stmt_diverges = 1;
  else if (kind == TOK_WHILE || kind == TOK_FOR || kind == TOK_DO || kind == TOK_SWITCH)
    stmt_diverges = 0;

  /* -Wimplicit-fallthrough: how this statement ends (see stmt_ft) */
  if (kind == TOK_BREAK || kind == TOK_CONTINUE || kind == TOK_GOTO || kind == TOK_RETURN)
    ft = FT_DIVERGES;
  else if (ft == -1)
    /* an expression (a noreturn call turns the code off), asm, defer */
    ft = code_on0 && (nocode_wanted & CODE_OFF_BIT) ? FT_DIVERGES : FT_FALLS;
  if (ft == -2)
    ft = ft_entry, line0 = stmt_ft_line;
  else if (ft_entry == FT_DIVERGES && ft != FT_LABEL)
    ft = FT_DIVERGES, line0 = stmt_ft_line;
  stmt_ft = ft;
  stmt_ft_line = line0;
  stmt_dangling = dangling;

  if (debug_modes)
    tcc_tcov_check_line(tcc_state, 0), tcc_tcov_block_end(tcc_state, 0);
}

/* Error recovery (core/recover.c): the statement state an error left behind
 * goes back to what it was when the recovery point was armed. */
void block_recover_get(Sym **lt_loop, Sym **lt_switch, int *depth)
{
  *lt_loop = lt_loop_lstk;
  *lt_switch = lt_switch_lstk;
  *depth = compound_depth;
}

void block_recover_set(Sym *lt_loop, Sym *lt_switch, int depth)
{
  lt_loop_lstk = lt_loop;
  lt_switch_lstk = lt_switch;
  compound_depth = depth; /* -Wimplicit-fallthrough's switch body depth */
  stmt_dangling = 0;
  stmt_diverges = 0;
  stmt_ft = FT_LABEL; /* nothing before it falls through into it */
  stmt_ft_line = 0;
  attr_fallthrough_seen = 0;
}
