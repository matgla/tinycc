/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

/* defer.c -- the yasc dialect's `defer` and `errdefer` statements.
 *
 * `defer STMT` runs STMT whenever its scope is left: falling off the end,
 * return, break, continue or goto out of it, last registered first, in the
 * same list as __attribute__((cleanup)) variables (cleanup.c).  The body is
 * saved as tokens when the defer is met and compiled again at every exit
 * (try_call_scope_cleanup), the way Zig expands defers, so it has no run-time
 * cost beyond its own code.  docs/yasc/errors.md has the design.
 *
 * Replaying tokens at another place has three traps, handled here:
 *  - names must bind where the defer was written, not to a local declared
 *    later that shadows them: the locals pushed since are hidden;
 *  - the body must not leave itself (return, break or continue out of it,
 *    goto, labels): it is compiled once per exit, and would jump from one
 *    copy into the code around another;
 *  - its warnings would repeat once per exit: only the first copy reports. */

#include "gen_priv.h"

/* inline_expansion_depth + 1 while a defer body is compiled; an inline
 * expansion inside the body (its own returns are fine) raises the depth. */
int defer_body_level; /* error recovery puts it back (core/recover.c) */

/* Set while the exits of a function's error return are compiled: the
 * errdefers run only then (try_call_scope_cleanup). */
int cleanup_error_exit;

int defer_body_active(void)
{
  return defer_body_level && defer_body_level == tcc_state->inline_expansion_depth + 1;
}

/* --- `static` locals in a defer body: one object across copies ---
 *
 * A defer body is parsed once per exit (defer_replay), so a `static`
 * declaration in it would allocate a fresh object per copy.  The first
 * copy's Sym is remembered, keyed by the defer's identity chain and by
 * the declaration's offset in the token stream being read; a later copy
 * re-binds that same Sym instead of allocating again, and its initializer
 * (already laid out by the first copy) is skipped.  A nested defer gets
 * a fresh entry on every replay of its enclosing body, so the chain is
 * the top-level entry's Sym (stable, parsed once) followed by the
 * defer_site offset of each nested level, which repeats identically. */

typedef struct DeferReplayFrame
{
  Sym *cls;
  struct DeferReplayFrame *prev;
} DeferReplayFrame;

static DeferReplayFrame *defer_replay_stack;

typedef struct DeferStatic
{
  Sym *top;     /* top-level defer entry of the chain */
  int *offsets; /* defer_site of each nested level, root first */
  int depth;    /* number of nested levels */
  int decl_off; /* token offset of the declaration in the current stream */
  int v;        /* name token */
  Sym *sym;     /* the first copy's static Sym */
  struct DeferStatic *next;
} DeferStatic;

static DeferStatic *defer_statics;

/* The identity of the defer body being replayed now, plus the current
 * declaration's offset.  0 when not in a defer body. */
static int defer_static_key(Sym **top_out, int **offsets_out, int *depth_out, int *decl_off_out)
{
  DeferReplayFrame *frame;
  TokenString *stack;
  int depth = 0, i;

  if (!defer_replay_stack)
    return 0;
  for (frame = defer_replay_stack; frame; frame = frame->prev)
    depth++;
  stack = tok_macro_stack();
  if (!stack || !macro_ptr)
    return 0;
  *offsets_out = tcc_malloc(depth * sizeof(int));
  i = depth;
  for (frame = defer_replay_stack; frame; frame = frame->prev)
    (*offsets_out)[--i] = frame->cls->defer_site;
  /* the chain is the root frame's Sym (parsed once) plus the defer_site
   * offset of each frame below it, root first */
  frame = defer_replay_stack;
  while (frame->prev)
    frame = frame->prev;
  *top_out = frame->cls;
  if (depth > 1)
    memmove(*offsets_out, *offsets_out + 1, (depth - 1) * sizeof(int));
  *depth_out = depth - 1;
  *decl_off_out = (int)(macro_ptr - tok_str_buf(stack));
  return 1;
}

Sym *defer_static_rebind(int v, CType *type)
{
  Sym *top;
  int *offsets, depth, decl_off, i;
  DeferStatic *entry;
  Sym *s;

  if (!defer_static_key(&top, &offsets, &depth, &decl_off))
    return NULL;
  for (entry = defer_statics; entry; entry = entry->next)
  {
    if (entry->top != top || entry->depth != depth || entry->decl_off != decl_off || entry->v != v)
      continue;
    for (i = 0; i < depth; i++)
      if (entry->offsets[i] != offsets[i])
        break;
    if (i < depth)
      continue;
    tcc_free(offsets);
    s = entry->sym;
    if (!s || s->v != v || s->c <= 0 || (s->r & VT_VALMASK) != VT_CONST || s->type.t != type->t)
      return NULL;
    /* Re-bind the first copy's Sym: it outlives its scope (c != 0 keeps
     * it from sym_pop's free), so the copies share one IR Sym, not just
     * one ELF index.  As sym_push does for an identifier binding. */
    s->prev = local_stack;
    local_stack = s;
    if (v >= TOK_IDENT && v < SYM_FIRST_ANOM)
    {
      TokenSym *ts = tok_ensure(v);
      s->prev_tok = ts->sym_identifier;
      ts->sym_identifier = s;
    }
    s->sym_scope = local_scope;
    return s;
  }
  tcc_free(offsets);
  return NULL;
}

void defer_static_remember(Sym *sym, int v, CType *type)
{
  Sym *top;
  int *offsets, depth, decl_off, i;
  DeferStatic *entry;

  if (!sym || sym->c <= 0 || (sym->r & VT_VALMASK) != VT_CONST)
    return;
  if (!defer_static_key(&top, &offsets, &depth, &decl_off))
    return;
  for (entry = defer_statics; entry; entry = entry->next)
    if (entry->top == top && entry->depth == depth && entry->decl_off == decl_off && entry->v == v)
    {
      for (i = 0; i < depth; i++)
        if (entry->offsets[i] != offsets[i])
          break;
      if (i == depth)
      {
        tcc_free(offsets);
        return;
      }
    }
  entry = tcc_mallocz(sizeof *entry);
  entry->top = top;
  entry->offsets = offsets;
  entry->depth = depth;
  entry->decl_off = decl_off;
  entry->v = v;
  entry->sym = sym;
  entry->next = defer_statics;
  defer_statics = entry;
}

/* Save the statement after `defer`: a braced block, or one expression
 * statement up to its ';'.  The lookahead after it is read, as block()
 * expects. */
static TokenString *defer_capture(void)
{
  TokenString *saved_capture = pp_pragma_capture;
  TokenString *str = tok_str_alloc();
  const int braces = tok == '{';
  int level = 0, recorded_len = 0;

  if (!braces && (tok == TOK_IF || tok == TOK_FOR || tok == TOK_WHILE || tok == TOK_DO || tok == TOK_SWITCH))
    tcc_error("a defer takes an expression or a block: put the statement in braces");
  /* #pragma pack inside the body travels with the tokens, as for a saved
   * function body (skip_or_save_block) */
  pp_pragma_capture = str;
  for (;;)
  {
    const int t = tok;
    if (t == TOK_EOF)
    {
      pp_pragma_capture = saved_capture;
      tcc_error("unexpected end of file");
    }
    if (!braces && level == 0 && t == '}')
    {
      pp_pragma_capture = saved_capture;
      expect("';'");
    }
    tok_str_add_tok(str);
    recorded_len = str->len;
    next();
    if (t == '{' || t == '(' || t == '[')
      level++;
    else if (t == '}' || t == ')' || t == ']')
    {
      if (--level == 0 && braces && t == '}')
        break;
    }
    else if (t == ';' && level == 0 && !braces)
      break;
  }
  pp_pragma_capture = saved_capture;
  if (str->len > recorded_len)
  {
    /* a #pragma pack read with the lookahead is outside the body */
    const int *buf = tok_str_buf(str);
    pp_apply_pack_replays(tcc_state, buf + recorded_len, buf + str->len);
    str->len = recorded_len;
  }
  tok_str_add(str, TOK_EOF);
  return str;
}

/* `defer` / `errdefer` was read; tok is the statement's first token. */
void defer_stmt(int kind)
{
  Sym *cls;

  /* A case label after it would jump past the defer, and the scope's end
   * would still run it. */
  if (cur_switch && cur_scope->prev == cur_switch->scope)
    tcc_error("defer directly in a switch body: put the case in braces");
  if (defer_body_active() && kind == CLEANUP_ERRDEFER)
    tcc_error("errdefer in a defer body");

  cls = sym_push2(&all_cleanups, SYM_FIELD | ++cur_scope->cl.n, kind, 0);
  cls->defer_site = -1;
  if (defer_body_active() && defer_replay_stack && tok_macro_stack() && macro_ptr)
    /* a defer written in a defer body: name it by the enclosing replay
     * and by where it stands in that body's token stream, so its
     * replays from each copy of the enclosing body key alike */
    cls->defer_site = (int)(macro_ptr - tok_str_buf(tok_macro_stack()));
  cls->defer_str = defer_capture();
  /* -Wunused-*: what the body names is used, replayed or not */
  if (tcc_state->unused_on)
    unused_scan_tokens(cls->defer_str, NULL, 1);
  cls->prev_tok = local_stack;
  cls->vreg = 0;
  cls->next = cur_scope->cl.s;
  cur_scope->cl.s = cls;
}

/* Local names pushed since the defer was written, unbound for its replay. */
typedef struct
{
  int v;     /* token, with SYM_STRUCT for a tag */
  Sym *bound; /* what it was bound to before the replay */
} DeferHidden;

static int defer_hide_later_names(Sym *since, DeferHidden **out)
{
  DeferHidden *h = NULL;
  int n = 0, cap = 0;
  Sym *s;

  for (s = local_stack; s && s != since; s = s->prev)
  {
    const int v = s->v;
    if ((v & SYM_FIELD) || (v & ~SYM_STRUCT) >= SYM_FIRST_ANOM)
      continue;
    if (n == cap)
    {
      cap = cap ? cap * 2 : 8;
      h = tcc_realloc(h, cap * sizeof *h);
    }
    h[n].v = v;
    if (v & SYM_STRUCT)
    {
      h[n].bound = sym_tag_head(v & ~SYM_STRUCT);
      sym_set_tag_head(v & ~SYM_STRUCT, s->prev_tok);
    }
    else
    {
      h[n].bound = table_ident[v - TOK_IDENT]->sym_identifier;
      table_ident[v - TOK_IDENT]->sym_identifier = s->prev_tok;
    }
    n++;
  }
  *out = h;
  return n;
}

static void defer_restore_names(DeferHidden *h, int n)
{
  /* the newest first was saved first: restore backwards so it wins */
  while (n-- > 0)
  {
    if (h[n].v & SYM_STRUCT)
      sym_set_tag_head(h[n].v & ~SYM_STRUCT, h[n].bound);
    else
      table_ident[h[n].v - TOK_IDENT]->sym_identifier = h[n].bound;
  }
  tcc_free(h);
}

/* Compile one copy of the body of cleanup entry CLS here. */
void defer_replay(Sym *cls)
{
  TokenString *body = cls->defer_str;
  DeferHidden *hidden;
  const int nhidden = defer_hide_later_names(cls->prev_tok, &hidden);
  const int saved_tok = tok;
  const CValue saved_tokc = tokc;
  /* Exits are compiled in CODE_OFF regions too (try_call_scope_cleanup); the
   * body's own branches must not change the reachability around it. */
  const int saved_nocode_wanted = nocode_wanted;
  int *const saved_bsym = cur_scope->bsym, *const saved_csym = cur_scope->csym;
  const int saved_level = defer_body_level;
  const int saved_error_exit = cleanup_error_exit;
  const unsigned char saved_warn_none = tcc_state->warn_none;

  cur_scope->bsym = cur_scope->csym = NULL; /* break / continue out: an error */
  cleanup_error_exit = 0; /* the body's own scopes end normally */
  defer_body_level = tcc_state->inline_expansion_depth + 1;
  if (cls->vreg++ > 0)
    tcc_state->warn_none = 1; /* the first copy reported them */

  {
    DeferReplayFrame *frame = tcc_mallocz(sizeof *frame);
    frame->cls = cls;
    frame->prev = defer_replay_stack;
    defer_replay_stack = frame;

    /* an error in it ends this copy (core/recover.c): the names and the
       scope's break / continue are put back all the same */
    replay_body_recovering(tok_str_borrow(body, body->len), NULL);

    defer_replay_stack = frame->prev;
    tcc_free(frame);
  }

  tcc_state->warn_none = saved_warn_none;
  cleanup_error_exit = saved_error_exit;
  defer_body_level = saved_level;
  cur_scope->bsym = saved_bsym;
  cur_scope->csym = saved_csym;
  nocode_wanted = saved_nocode_wanted;
  tok = saved_tok;
  tokc = saved_tokc;
  defer_restore_names(hidden, nhidden);
}

/* Free the bodies of the entries FROM .. TO (exclusive): their scope ended.
 * An errdefer no error exit replayed is compiled once without code, so its
 * errors are still reported. */
void defer_free_entries(Sym *from, Sym *to)
{
  for (; from && from != to; from = from->next)
    if (from->type.t && from->defer_str)
    {
      if (from->type.t == CLEANUP_ERRDEFER && from->vreg == 0)
      {
        nocode_wanted++;
        defer_replay(from);
        nocode_wanted--;
      }
      tok_str_free(from->defer_str);
      from->defer_str = NULL;
      if (from->defer_site < 0)
      {
        /* a top-level entry's scope ended: no copy of it will be replayed
         * again, so its remembered statics are dead.  A nested entry's
         * statics must stay: its enclosing body may still be replayed. */
        DeferStatic **link = &defer_statics;
        while (*link)
        {
          if ((*link)->top == from)
          {
            DeferStatic *dead = *link;
            *link = dead->next;
            tcc_free(dead->offsets);
            tcc_free(dead);
          }
          else
            link = &(*link)->next;
        }
      }
    }
}

/* `return EXPR;` with cleanups to run (a yasc defer or a variable with
 * __attribute__((cleanup))): EXPR is the value before they run, as in Zig
 * and C.  Load an lvalue, settle compare flags, and copy a register value
 * naming a variable (an assignment's result) into a temporary first;
 * a struct or a _Complex lvalue is copied to a temp local (a temp holds a
 * scalar: 8 bytes of a _Complex double). */
void defer_settle_return_value(void)
{
  Sym *cls;
  int pending = 0;

  /* Every pending entry runs a function that may write the returned value or
     what it reads (a defer body, a cleanup attribute's function), so the
     value must settle before they run.  (-b's entries only drop regions: a
     value read after them is still there, merely no longer checked.) */
  for (cls = cur_scope->cl.s; cls && cls != root_scope->cl.s; cls = cls->next)
    if ((cls->type.t && cls->type.t != CLEANUP_BCHECK) || cls->cleanup_func)
      pending = 1;
  if (!pending || !tcc_state->ir)
    return;
  if ((vtop->type.t & VT_BTYPE) == VT_STRUCT || (vtop->type.t & VT_COMPLEX))
  {
    if (vtop->r & VT_LVAL)
    {
      int align, vr = -1;
      const int size = type_size(&vtop->type, &align);
      CValue cv;
      /* a _Complex result sits in a temp local not marked as one (vr -1,
         op/complex.c): get_temp_local_var could hand out that very slot */
      if (vtop->type.t & VT_COMPLEX)
        cv.i = loc = tcc_ir_frame_alloc(loc, size, -align);
      else
        cv.i = get_temp_local_var(size, align, &vr);
      vsetc(&vtop->type, VT_LOCAL | VT_LVAL, &cv);
      vtop->vr = vr;
      vswap();
      vstore();
    }
    return;
  }
  tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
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
  else if ((vtop->r & VT_VALMASK) == 0 && vtop->vr >= 0 &&
           TCCIR_DECODE_VREG_TYPE(vtop->vr) != TCCIR_VREG_TYPE_TEMP)
  {
    /* An assignment's value names the destination's vreg (`return v = y;`
     * leaves vtop->vr on v, not on a temp), so a defer writing v would
     * change the result.  Copy it to a fresh temp first.  A pending
     * char/short cast must resolve before the copy: ASSIGN has no
     * truncation, and the wide value would survive in the temp. */
    if (vtop->r & (VT_MUSTCAST | (VT_MUSTCAST << 1)))
      force_charshort_cast();
    if ((vtop->r & VT_VALMASK) == 0 && vtop->vr >= 0 &&
        TCCIR_DECODE_VREG_TYPE(vtop->vr) != TCCIR_VREG_TYPE_TEMP)
    {
      SValue copy_dst;
      svalue_init(&copy_dst);
      copy_dst.type = vtop->type;
      copy_dst.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
      copy_dst.r = 0;
      copy_dst.c.i = 0;
      tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, vtop, NULL, &copy_dst);
      vtop->vr = copy_dst.vr;
      vtop->r = 0;
    }
  }
}
