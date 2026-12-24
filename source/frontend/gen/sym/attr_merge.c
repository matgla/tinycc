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

/* attr_merge.c -- Symbol attribute merging, type/storage patching and alias resolution.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* Merge symbol attributes.  */
void merge_symattr(struct SymAttr *sa, struct SymAttr *sa1)
{
  /* A re-declaration's aligned keeps the largest of all declarations of
     the name, as gcc does (a later smaller one must not lower it). */
  if (sa1->aligned > sa->aligned)
    sa->aligned = sa1->aligned;
  sa->packed |= sa1->packed;
  sa->weak |= sa1->weak;
  sa->nodebug |= sa1->nodebug;
  if (sa1->visibility != STV_DEFAULT)
  {
    int vis = sa->visibility;
    if (vis == STV_DEFAULT || vis > sa1->visibility)
      vis = sa1->visibility;
    sa->visibility = vis;
  }
  sa->vis_explicit |= sa1->vis_explicit;
  sa->dllexport |= sa1->dllexport;
#ifdef TCC_TARGET_PE
  sa->nodecorate |= sa1->nodecorate;
#endif
  sa->dllimport |= sa1->dllimport;
  sa->naked |= sa1->naked;
  sa->transparent_union |= sa1->transparent_union;
  sa->used |= sa1->used;
}

/* Merge function attributes.  */
void merge_funcattr(struct FuncAttr *fa, struct FuncAttr *fa1)
{
  if (fa1->func_call && !fa->func_call)
    fa->func_call = fa1->func_call;
  if (fa1->func_type && !fa->func_type)
    fa->func_type = fa1->func_type;
  if (fa1->func_args && !fa->func_args)
    fa->func_args = fa1->func_args;
  if (fa1->func_alwinl)
    fa->func_alwinl = 1;
  if (fa1->func_noreturn)
    fa->func_noreturn = 1;
  if (fa1->func_ctor)
    fa->func_ctor = 1;
  if (fa1->func_dtor)
    fa->func_dtor = 1;
  if (fa1->func_pure)
    fa->func_pure = 1;
  if (fa1->func_leaf)
    fa->func_leaf = 1;
  if (fa1->func_returns_twice)
    fa->func_returns_twice = 1;
  if (fa1->func_sys_decl)
    fa->func_sys_decl = 1;
  if (fa1->func_const)
    fa->func_const = 1;
  if (fa1->func_noinline)
    fa->func_noinline = 1;
  if (fa1->func_no_instrument)
    fa->func_no_instrument = 1;
  /* func_rewritten_extern_inline is parser provenance for one specific
     definition and should not be inherited by a later replacement
     definition. */
}

/* Merge attributes.  */
void merge_attr(AttributeDef *ad, AttributeDef *ad1)
{
  merge_symattr(&ad->a, &ad1->a);
  merge_funcattr(&ad->f, &ad1->f);

  if (ad1->section)
    ad->section = ad1->section;
  if (ad1->alias_target)
    ad->alias_target = ad1->alias_target;
  if (ad1->asm_label)
  {
    ad->asm_label = ad1->asm_label;
    ad->asm_label_written |= ad1->asm_label_written;
  }
  if (ad1->attr_mode)
    ad->attr_mode = ad1->attr_mode;
  ad->attr_unused |= ad1->attr_unused;
  if (ad1->vector_size)
    ad->vector_size = ad1->vector_size;
  if (ad1->has_ctor_prio)
    ad->ctor_prio = ad1->ctor_prio, ad->has_ctor_prio = 1;
  if (ad1->has_dtor_prio)
    ad->dtor_prio = ad1->dtor_prio, ad->has_dtor_prio = 1;
}

/* The function type a declaration's own declarator built (decl.c sets it
 * around external_sym): no typedef or other declaration holds it. */
Sym *patch_own_functype;

/* Where a file-scope name was last declared: so a redefinition error can
 * name the declaration it conflicts with, as gcc does ("previous declaration
 * of 'f' was here" at the earlier place).  Keyed by token, as a file-scope
 * name is one symbol (typesig.c keeps places the same way), and kept apart
 * from sym_facts: this is reached for every global, most of which say
 * nothing else, and a SymLocalFacts is a hundred bytes. */
typedef struct DeclPlace
{
  int v;            /* 0: a free slot */
  const char *file; /* interned (tcc_diag_file) */
  int line;
} DeclPlace;

static DeclPlace *dp_locs;
static int dp_n, dp_cap; /* dp_cap a power of 2 */

static DeclPlace *dp_loc(int v, int add)
{
  unsigned h;
  if (!dp_cap)
  {
    if (!add)
      return NULL;
    dp_cap = 64;
    dp_locs = tcc_mallocz(dp_cap * sizeof *dp_locs);
  }
  for (h = (unsigned)v * 2654435761u;; h++)
  {
    DeclPlace *l = &dp_locs[h & (dp_cap - 1)];
    if (l->v == v)
      return l;
    if (!l->v)
    {
      if (!add)
        return NULL;
      if (2 * (dp_n + 1) > dp_cap)
      {
        DeclPlace *old = dp_locs;
        int i, n = dp_cap;
        dp_cap *= 2;
        dp_locs = tcc_mallocz(dp_cap * sizeof *dp_locs);
        for (i = 0; i < n; i++)
          if (old[i].v)
          {
            unsigned g = (unsigned)old[i].v * 2654435761u;
            while (dp_locs[g & (dp_cap - 1)].v)
              g++;
            dp_locs[g & (dp_cap - 1)] = old[i];
          }
        tcc_free(old);
        return dp_loc(v, add);
      }
      dp_n++;
      l->v = v;
      return l;
    }
  }
}

/* The place of the declaration before this one of V, and this one's place:
 * external_sym() is called for the declaration being parsed, so what was
 * recorded there is the one a redefinition error conflicts with. */
static int dp_prev_v, dp_prev_line;
static const char *dp_prev_file;

void decl_place_here(int v)
{
  BufferedFile *f = file;
  DeclPlace *l;
  int line;
  const char *fn;
  while (f && f->filename[0] == ':' && f->prev)
    f = f->prev;
  if (!f || local_scope || v <= 0 || (v & (SYM_STRUCT | SYM_FIELD)) || v >= SYM_FIRST_ANOM)
    return;
  line = f->line_num - ((tok_flags & TOK_FLAG_BOL) && !macro_ptr);
  fn = tcc_diag_file(NULL);
  if (line <= 0 || !fn)
    return;
  l = dp_loc(v, 1);
  if (l->line == line && l->file == fn)
    return; /* the same declaration, met again: keep what we captured */
  if (l->line > 0)
    dp_prev_v = v, dp_prev_line = l->line, dp_prev_file = l->file;
  l->file = fn;
  l->line = line;
}

void decl_place_free(void)
{
  tcc_free(dp_locs);
  dp_locs = NULL;
  dp_prev_file = NULL;
  dp_prev_v = dp_prev_line = 0;
  dp_n = dp_cap = 0;
}

/* The note that follows a redefinition error: where the declaration it
 * conflicts with was.  error1 emits what tcc_fixit_next() leaves after the
 * diagnostic it prints (the error raises before any note of ours could run)
 * and names the file tcc_fixit_next_at() gives for that note. */
static void tcc_note_prev_decl(int v)
{
  static char prev_note[128]; /* read while error1 still runs */
  if (dp_prev_v != v || dp_prev_line <= 0 || !dp_prev_file)
    return; /* nothing was recorded before this declaration */
  snprintf(prev_note, sizeof prev_note, "previous declaration of '%s' was here", get_tok_str(v, NULL));
  tcc_fixit_next(dp_prev_line, NULL, 0, NULL, prev_note);
  tcc_fixit_next_at(dp_prev_file); /* its note names that file, not this one */
}

/* Whether SRC marks a parameter nonnull that DST does not. */
static int param_nonnull_missing(Sym *dst, Sym *src)
{
  Sym *d = sym_first(dst), *s = sym_first(src);
  for (; d && s; d = d->next, s = s->next)
    if (s->a.nonnull && !d->a.nonnull && (d->type.t & VT_BTYPE) == VT_PTR)
      return 1;
  return 0;
}

static void param_nonnull_or(Sym *dst, Sym *src)
{
  Sym *d = sym_first(dst), *s = sym_first(src);
  for (; d && s; d = d->next, s = s->next)
    if (s->a.nonnull && (d->type.t & VT_BTYPE) == VT_PTR)
      d->a.nonnull = 1;
}

/* nonnull on any declaration counts, as with GCC: each function type only
 * this function holds takes the other declaration's marks.  Before the
 * types are patched: a definition's type replaces the prototype's. */
static void param_nonnull_merge(Sym *old_ref, Sym *new_ref)
{
  if (!old_ref || !new_ref || old_ref == new_ref)
    return;
  if (new_ref == patch_own_functype && param_nonnull_missing(new_ref, old_ref))
    param_nonnull_or(new_ref, old_ref);
  if (old_ref->a.proto_own && param_nonnull_missing(old_ref, new_ref))
    param_nonnull_or(old_ref, new_ref);
}

/* yasc: how one pointer level (or int handle) of two declarations differs
   in what it says -- NULL when it does not, or when either says nothing:
   written in regular C (a header's prototype before the yasc one), or a
   plain pointer in yasc, an error of its own (`T *restrict p` too) */
static const char *yasc_level_diff(CType *a, CType *b)
{
  const int words = YASC_OWNED | YASC_VIEW | YASC_MAYBE | YASC_OUT | YASC_DROP | YASC_TAKEN | YASC_RESTRICT;
  int qa = type_yasc(a), qb = type_yasc(b), d;
  if (!(qa & (YASC_OWNED | YASC_VIEW)) || !(qb & (YASC_OWNED | YASC_VIEW)) || ((qa | qb) & YASC_UNCHECKED))
    return NULL;
  d = (qa ^ qb) & words;
  if (d & (YASC_OWNED | YASC_VIEW))
    return "owned / view";
  if (d & YASC_MAYBE)
    return "? (may be null)";
  if (d & YASC_OUT)
    return "out";
  /* in (the default: a const target) or inout */
  if ((qa & YASC_VIEW) && (a->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && (b->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR &&
      ((a->ref->type.t ^ b->ref->type.t) & VT_CONSTANT))
    return "in / inout (whether its target is written)";
  if (d & YASC_DROP)
    return "drop";
  if (d & YASC_TAKEN)
    return "takes(...)";
  if (d & YASC_RESTRICT)
    return "restrict";
  /* where a view points: borrows(...), the elision, static */
  if ((qa & YASC_VIEW) && type_borrows(a) != type_borrows(b))
    return "borrows(...)";
  return NULL;
}

/* ... at every pointer level of a declared type */
const char *yasc_contract_diff(CType *a, CType *b)
{
  for (int depth = 0; depth < 8; depth++)
  {
    const char *w = yasc_level_diff(a, b);
    if (w)
      return w;
    if ((a->t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || (b->t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !a->ref || !b->ref)
      return NULL;
    a = &a->ref->type, b = &b->ref->type;
  }
  return NULL;
}

/* A function declared again (or defined) in yasc says what it does with its
   pointers as the declaration before it did: callers that saw only that one
   are checked against it.  C's compatibility leaves the yasc words out. */
static void yasc_redecl_check(Sym *sym, CType *type)
{
  Sym *o = sym->type.ref, *n = type->ref, *po, *pn;
  const char *w, *name = get_tok_str(sym->v, NULL);
  int i = 1;
  if (!o || !n || o == n)
    return;
  if ((w = yasc_contract_diff(&o->type, &n->type)))
    tcc_error("'%s' is declared again with another yasc contract: the result differs in %s", name, w);
  for (po = sym_first(o), pn = sym_first(n); po && pn; po = po->next, pn = pn->next, i++)
    if ((w = yasc_contract_diff(&po->type, &pn->type)) ||
        (!((po->yasc | pn->yasc) & YASC_PARAM_C) && ((po->yasc ^ pn->yasc) & YASC_PARAM_OUTMAYBE) &&
         (type_yasc(&po->type) & YASC_OUT) && (w = "?out / out (whether every return writes it)")) ||
        (((po->yasc ^ pn->yasc) & (YASC_PARAM_OK0 | YASC_PARAM_OKGE)) &&
         (w = "takes(..., ok: ...) (which status means it was taken)")) ||
        (((po->yasc ^ pn->yasc) & YASC_PARAM_SEL) && (w = "whether it chooses the result ('? borrows(...) :')")))
    {
      int v = pn->v & ~SYM_FIELD;
      if (v >= TOK_UIDENT)
        tcc_error("'%s' is declared again with another yasc contract: parameter %d ('%s') differs in %s", name, i,
                  get_tok_str(v, NULL), w);
      tcc_error("'%s' is declared again with another yasc contract: parameter %d differs in %s", name, i, w);
    }
}

/* A yasc definition against a declaration written in regular C (a header's
   prototype): their parameters have the same C type, so the error says only
   "incompatible", which reads as though the two lines were the same.  They
   are not: a bare pointer in yasc is `in`, its target is read, while a C
   parameter is written through.  Says which parameter has to say inout, and
   how it would be written. */
static void yasc_c_param_note(Sym *sym, CType *type)
{
  static char note[256]; /* read while error1 still runs */
  Sym *o = sym->type.ref, *n = type->ref, *po, *pn;
  int i = 1;
  if (!o || !n)
    return;
  for (po = sym_first(o), pn = sym_first(n); po && pn; po = po->next, pn = pn->next, i++)
  {
    CType *a = &po->type, *b = &pn->type;
    if ((a->t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || (b->t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !a->ref || !b->ref)
      continue;
    if ((a->ref->type.t & VT_BTYPE) != (b->ref->type.t & VT_BTYPE) ||
        ((a->ref->type.t & VT_BTYPE) == VT_STRUCT && a->ref->type.ref != b->ref->type.ref))
      continue; /* the C types really differ: the plain error says that well */
    if ((type_yasc(a) & (YASC_OWNED | YASC_VIEW)) || !(type_yasc(b) & YASC_VIEW))
      continue; /* only a yasc pointer against a regular-C one says this */
    if (!((b->ref->type.t & VT_CONSTANT) && !(a->ref->type.t & VT_CONSTANT)))
      continue; /* `in` (its target is read) against C, which writes it */
    {
      int v = pn->v & ~SYM_FIELD;
      if (v >= TOK_UIDENT)
      {
        snprintf(note, sizeof note,
                 "the yasc definition does not match the regular-C declaration: parameter %d ('%s') reads what it"
                 " points at, the C one writes it: write 'inout' for its type",
                 i, get_tok_str(v, NULL));
        tcc_note_next(0, NULL, note);
        return;
      }
    }
  }
}

/* Merge some type attributes.  */
/* A program's sprintf / vsprintf that its C library header declares too
 * (chk_implicit_call): declared again it is taken for the program's own; calls
 * already checked as the library's when it is defined are said. */
static void fortify_own_function(Sym *sym, CType *type)
{
  const SymLocalFacts *f = sym_facts_peek(sym);
  if (f && f->fort_called && !(type->t & VT_EXTERN))
    tcc_warning("'%s' is defined after calls that -ffortify checked as the C library's: declare it before them",
                get_tok_str(sym->v, NULL));
  if (sym->type.ref->f.func_sys_decl && !type->ref->f.func_sys_decl)
  {
    const char *name = get_tok_str(sym->v, NULL);
    if (!strcmp(name, "sprintf") || !strcmp(name, "vsprintf"))
      sym_facts(sym)->fort_own = 1;
  }
}

static void patch_type(Sym *sym, CType *type)
{
  int old_rewritten_extern_inline = 0;
  int new_rewritten_extern_inline = 0;

  if ((sym->type.t & VT_BTYPE) == VT_FUNC && sym->type.ref)
    old_rewritten_extern_inline = sym->type.ref->f.func_rewritten_extern_inline;
  if ((type->t & VT_BTYPE) == VT_FUNC && type->ref)
    new_rewritten_extern_inline = type->ref->f.func_rewritten_extern_inline;
  if ((sym->type.t & VT_BTYPE) == VT_FUNC && (type->t & VT_BTYPE) == VT_FUNC && sym->type.ref && type->ref)
    fortify_own_function(sym, type);

  /* IS_ENUM_VAL also matches VT_ASM_FUNC: an asm symbol typed `.type f,
     %function` carries the enum constant's bits.  Such a symbol is not a
     defined enum constant -- the label has cleared its VT_EXTERN -- and a
     C declaration of it must merge, not be refused as a redefinition
     (docs/bugs/asm-type-function-then-c-declaration-redefinition.md). */
  if (!(type->t & VT_EXTERN) || (IS_ENUM_VAL(sym->type.t) && !IS_ASM_SYM(sym)))
  {
    if (!(sym->type.t & VT_EXTERN))
    {
      /* A rewritten 'extern inline' definition behaves like an inline-only
         body and may be replaced once by a later real definition (plain,
         inline, or static inline).  Another rewritten extern-inline is still
         a duplicate definition and must be rejected. */
      if (old_rewritten_extern_inline && !new_rewritten_extern_inline)
      {
        sym->type.t &= ~(VT_STATIC | VT_INLINE);
        /* the replaced body is no longer what a call may expand */
        for (int i = 0; i < tcc_state->nb_inline_fns; i++)
        {
          InlineFunc *replaced = tcc_state->inline_fns[i];
          if (replaced->sym != sym)
            continue;
          replaced->sym = NULL;
          if (replaced->func_str)
            tok_str_free(replaced->func_str);
          replaced->func_str = NULL;
        }
        sym->type.ref->f.func_auto_inline = 0;
        sym->type.ref->f.func_eval_only_inline = 0;
      }
      else
      {
        tcc_note_prev_decl(sym->v);
        tcc_error("redefinition of '%s'", get_tok_str(sym->v, NULL));
      }
    }
    sym->type.t &= ~VT_EXTERN;
  }

  if (IS_ASM_SYM(sym))
  {
    /* An asm label that C now declares a function: asm already names it,
     * so its body keeps the AAPCS convention (gfunc_regpair_ret). */
    if ((type->t & VT_BTYPE) == VT_FUNC)
      sym->a.regpair_ret = REGPAIR_RET_NO;
    /* stay static if both are static */
    sym->type.t = type->t & (sym->type.t | ~VT_STATIC);
    sym->type.ref = type->ref;
    if ((type->t & VT_BTYPE) != VT_FUNC && !(type->t & VT_ARRAY))
      sym->r |= VT_LVAL;
  }

  Sym *capi_old = NULL, *capi_new = NULL, *yapi_old = NULL, *yapi_new = NULL;
  /* first: a yasc difference also makes the C types differ (in / out) */
  if ((sym->type.t & VT_BTYPE) == VT_FUNC && (type->t & VT_BTYPE) == VT_FUNC)
  {
    yasc_redecl_check(sym, type);
    capi_old = yasc_capi_of(sym->type.ref);
    capi_new = yasc_capi_of(type->ref);
    yapi_old = yasc_capi_yasc_type(sym->type.ref);
    yapi_new = yasc_capi_yasc_type(type->ref);
  }
  if (!is_compatible_types(&sym->type, type))
  {
    /* a regular-C declaration of a function whose yasc one says c_api(...):
       the C type it says (decl/c_api.c) */
    if ((capi_old || capi_new) && (type->t & VT_BTYPE) == VT_FUNC && yasc_capi_redecl(sym, type))
      return;
    tcc_note_prev_decl(sym->v); /* first: it clears a note not yet asked for */
    yasc_c_param_note(sym, type);
    tcc_error("incompatible types for redefinition of '%s'", get_tok_str(sym->v, NULL));
  }
  else if ((sym->type.t & VT_BTYPE) == VT_FUNC)
  {
    int static_proto = sym->type.t & VT_STATIC;
    /* warn if static follows non-static function declaration */
    if ((type->t & VT_STATIC) &&
        !static_proto
        /* XXX this test for inline shouldn't be here.  Until we
           implement gnu-inline mode again it silences a warning for
           mingw caused by our workarounds.  */
        && !((type->t | sym->type.t) & VT_INLINE))
      tcc_warning("static storage ignored for redefinition of '%s'", get_tok_str(sym->v, NULL));

    /* set 'inline' if both agree or if one has static */
    if ((type->t | sym->type.t) & VT_INLINE)
    {
      if (!((type->t ^ sym->type.t) & VT_INLINE) || ((type->t | sym->type.t) & VT_STATIC))
        static_proto |= VT_INLINE;
    }

    Sym *old_ref = sym->type.ref;
    param_nonnull_merge(old_ref, type->ref);
    if (0 == (type->t & VT_EXTERN))
    {
      struct FuncAttr f = sym->type.ref->f;
      /* put complete type, use static from prototype */
      sym->type.t = (type->t & ~(VT_STATIC | VT_INLINE)) | static_proto;
      sym->type.ref = type->ref;
      merge_funcattr(&sym->type.ref->f, &f);
      sym->type.ref->f.func_rewritten_extern_inline = new_rewritten_extern_inline;
    }
    else
    {
      sym->type.t &= ~VT_INLINE | static_proto;
      /* the prototype's type is a typedef's (shared): a nonnull this
       * declaration adds needs the type its declarator built */
      if (!old_ref->a.proto_own && type->ref == patch_own_functype && old_ref->f.func_type != FUNC_OLD &&
          type->ref->f.func_type != FUNC_OLD && param_nonnull_missing(old_ref, type->ref))
      {
        merge_funcattr(&type->ref->f, &old_ref->f);
        sym->type.ref = type->ref;
      }
    }

    /* A definition replacing its own prototype's type: the prototype's type
     * Sym takes the definition's contents and the definition's goes, so no
     * orphaned type Sym per defined function stays on global_stack (4.8K of
     * them in the Zig kernel.c compile).  Not K&R: knr_proto keeps old_ref. */
    if (!local_scope && !local_stack && sym->type.ref == type->ref && old_ref && old_ref != type->ref &&
        old_ref->a.proto_own && old_ref->f.func_type != FUNC_OLD && type->ref->f.func_type != FUNC_OLD &&
        sym_functype_adopt(old_ref, type->ref))
    {
      sym->type.ref = old_ref;
      type->ref = old_ref;
    }

    /* An old-style definition met by a prototype, in either order: the
     * symbol keeps the definition's parameters -- its body (and an inline
     * replay of it) binds their names and declared types -- and calls take
     * the prototype (knr_call_type). */
    if (!local_scope && sym->type.ref->f.func_type == FUNC_OLD && sym_first(sym->type.ref) &&
        old_ref->f.func_type != FUNC_OLD && sym->type.ref != old_ref)
    {
      merge_funcattr(&old_ref->f, &sym->type.ref->f);
      sym_facts(sym)->knr_proto = old_ref;
    }
    else if (sym->type.ref->f.func_type == FUNC_OLD && type->ref->f.func_type != FUNC_OLD && !local_scope)
    {
      if (sym_first(sym->type.ref))
      {
        merge_funcattr(&sym->type.ref->f, &type->ref->f);
        merge_funcattr(&type->ref->f, &sym->type.ref->f);
        sym_facts(sym)->knr_proto = type->ref;
      }
      else
        sym->type.ref = type->ref;
    }
    if (capi_old || capi_new || yapi_old || yapi_new)
      yasc_capi_merge(sym, capi_old, capi_new, yapi_old, yapi_new);
  }
  else
  {
    if ((sym->type.t & VT_ARRAY) && type->ref->c >= 0)
    {
      /* Set the size omitted in the extern declaration on a ref of its own:
       * the old one may be a typedef's.  Global stack, as sym outlives any scope. */
      Sym *own = sym_push2(&global_stack, SYM_FIELD, sym->type.ref->type.t, type->ref->c);
      own->type.ref = sym->type.ref->type.ref;
      sym->type.ref = own;
    }
    if ((type->t ^ sym->type.t) & VT_STATIC)
      tcc_warning("storage mismatch for redefinition of '%s'", get_tok_str(sym->v, NULL));
  }
}

/* Merge some storage attributes.  */
void patch_storage(Sym *sym, AttributeDef *ad, CType *type)
{
  if (type)
    patch_type(sym, type);

#ifdef TCC_TARGET_PE
  if (sym->a.dllimport != ad->a.dllimport)
    tcc_error("incompatible dll linkage for redefinition of '%s'", get_tok_str(sym->v, NULL));
#endif
  merge_symattr(&sym->a, &ad->a);
  gfunc_regpair_check_redecl(sym);
  /* Note: func_pure/func_const attributes are handled in external_sym
   * and in the function type symbol (type.ref->f), not in sym->f.
   * We don't merge ad->f into sym->f here to avoid corrupting function
   * type information (func_type, func_args). */
  if (ad->asm_label)
    sym->asm_label = ad->asm_label;
  if (ad->asm_label_written)
    sym_facts(sym)->aliased = 1;
  update_storage(sym);
}

/* copy sym to other stack */
static Sym *sym_copy(Sym *s0, Sym **ps)
{
  Sym *s;
  s = sym_malloc(), *s = *s0; /* facts are keyed by Sym: s0 keeps them */
  s->prev = *ps, *ps = s;
  if (s->v < SYM_FIRST_ANOM)
  {
    if (SYM_IS_PARKED(table_ident[s->v - TOK_IDENT]->sym_identifier))
      sym_unpark(table_ident[s->v - TOK_IDENT]);
    ps = &table_ident[s->v - TOK_IDENT]->sym_identifier;
    s->prev_tok = *ps, *ps = s;
  }
  return s;
}

/* copy s->type.ref to stack 'ps' for VT_FUNC and VT_PTR */
void sym_copy_ref(Sym *s, Sym **ps)
{
  int bt = s->type.t & VT_BTYPE;
  /* A struct is copied only when its type is local: a local of a file-scope
   * struct type left the struct Sym itself in the chain, and the copies of its
   * members replaced the file-scope struct's own list (a spilled one with the
   * spill sentinel copied as a member). */
  if (bt == VT_FUNC || bt == VT_PTR || (bt == VT_STRUCT && s->type.ref && s->type.ref->sym_scope))
  {
    /* For VLA array types, the SYM_FIELD's next/vla_array_str union may
       contain a token stream pointer (set in post_type for TYPE_NEST),
       not a valid Sym* chain.  Don't follow next in that case. */
    int is_vla = s->type.t & VT_VLA;
    Sym **sp = &s->type.ref;
    if (bt == VT_FUNC && *sp)
      sym_first(*sp); /* copied whole below: never with a spilled list */
    for (s = *sp, *sp = NULL; s; s = s->next)
    {
      /* For struct types without local scope, don't copy - preserve type identity.
       * This fixes nested function struct return type mismatches where the struct
       * type would be copied, creating different ref pointers for the same type. */
      if ((s->type.t & VT_BTYPE) == VT_STRUCT && !s->sym_scope)
      {
        /* Keep the original global struct type, don't copy */
        *sp = s;
        sp = &s->next;
      }
      else
      {
        Sym *s2 = sym_copy(s, ps);
        sp = &(*sp = s2)->next;
        sym_copy_ref(s2, ps);
      }
      if (is_vla)
      {
        /* Stop after the first field — s2->next is in a union with
           vla_array_str and may hold a token stream pointer, not a
           valid Sym*. Do NOT clear *sp because it points to the
           next/vla_array_str union and we must preserve vla_array_str. */
        break;
      }
    }
  }
}

/* define a new external reference to a symbol 'v' */
Sym *external_sym(int v, CType *type, int r, AttributeDef *ad)
{
  Sym *s;

  /* look for global symbol */
  s = sym_find(v);
  while (s && s->sym_scope)
    s = s->prev_tok;

  /* a global variable a system header declares (errno, stdout): what a
     libc call may still write (-Wlifetime) */
  if ((type->t & VT_BTYPE) != VT_FUNC && v < SYM_FIRST_ANOM)
  {
    BufferedFile *f = file;
    while (f && f->filename[0] == ':' && f->prev)
      f = f->prev;
    if (f && f->sys)
    {
      TCCState *s1 = tcc_state;
      if ((v >> 3) >= s1->sys_globals_size)
      {
        int n = (v >> 3) + 256;
        s1->sys_globals = tcc_realloc(s1->sys_globals, n);
        memset(s1->sys_globals + s1->sys_globals_size, 0, n - s1->sys_globals_size);
        s1->sys_globals_size = n;
      }
      s1->sys_globals[v >> 3] |= 1 << (v & 7);
    }
  }
  /* remember where this declaration of a file-scope name is: a later one
     that does not match says which one it conflicts with */
  decl_place_here(v);
  if (!s)
  {
    /* push forward reference */
    s = global_identifier_push(v, type->t, 0);
    s->r |= r;
    s->a = ad->a;
    /* pure/const are NOT set on s->f: a global symbol's f shares its word
     * with sym_scope, and the lookup above takes a non-zero sym_scope for a
     * local -- so the next reference pushed a second, undefined global (a
     * static pure function called through a separate `U f`). The declaration
     * merges them into type.ref->f, which is where the readers look. */
    s->asm_label = ad->asm_label;
    if (ad->asm_label_written)
      sym_facts(s)->aliased = 1;
    s->type.ref = type->ref;
    /* copy type to the global stack */
    if (local_stack)
      sym_copy_ref(s, &global_stack);
  }
  else
  {
    patch_storage(s, ad, type);
  }
  /* push variables on local_stack if any */
  if (local_stack && (s->type.t & VT_BTYPE) != VT_FUNC)
    s = sym_copy(s, &local_stack);
  return s;
}

static Sym *find_global_alias_target_sym(int target_tok)
{
  Sym *s;

  s = sym_find(target_tok);
  while (s && s->sym_scope)
    s = s->prev_tok;
  if (s)
    return s;

  for (s = global_stack; s; s = s->prev)
  {
    if (!s->sym_scope && s->asm_label == target_tok)
      return s;
  }

  return NULL;
}

/* A block-scope `extern int g;` is a Sym of its own (external_sym copies the
 * file-scope one onto local_stack) that is freed at the end of the block, yet
 * names the same object.  The optimizers decide "same global" by comparing Sym
 * pointers, so an IR symref always carries the outermost Sym of the ELF
 * symbol: the one the file-scope declaration made, which lives for the whole
 * TU.  Installed as tcc_ir_sym_canonicalizer by tccgen_init. */
Sym *canonical_global_sym(Sym *sym)
{
  if (!sym)
    return sym;
  /* An alias names its target object: follow __attribute__((alias))
   * links, recorded on the alias Sym by apply_alias_attribute, so a
   * symref through an alias and one through the target carry the same
   * Sym.  Only data objects: a function alias keeps its own Sym (its
   * calls go through the adapter resolve_alias_symbol already made). */
  for (int depth = 0; depth < 16; depth++)
  {
    const SymLocalFacts *f = sym_facts_get(sym);
    Sym *target;
    if (!f->alias_target_tok)
      break;
    target = f->alias_target;
    if (!target)
      target = find_global_alias_target_sym(f->alias_target_tok);
    if (!target || target == sym || (target->type.t & VT_BTYPE) == VT_FUNC)
      break;
    sym = target;
  }
  if (sym->v < TOK_IDENT || sym->v >= SYM_FIRST_ANOM)
    return sym;
  TokenSym *ts = table_ident[sym->v - TOK_IDENT];
  if (!ts || SYM_IS_PARKED(ts->sym_identifier))
    return sym;
  Sym *best = sym;
  for (Sym *p = ts->sym_identifier; p; p = p->prev_tok)
  {
    if (p->sym_scope != 0 || p->type.t != sym->type.t)
      continue;
    if (sym->c > 0)
    {
      if (p->c == sym->c)
        best = p;
    }
    else if ((sym->type.t & VT_BTYPE) != VT_FUNC && (sym->type.t & VT_EXTERN))
    {
      /* No ELF index yet: external_sym made the file-scope Sym before
         * copying it onto local_stack for a block-scope `extern`, so the
         * copies share the file-scope one's name and type, not a `c`.
         * A static local hiding the name is not VT_EXTERN and has c > 0
         * before any use, so it never reaches this branch as `sym`. */
      best = p;
    }
  }
  return best;
}

static int resolve_alias_symbol(Sym *alias_sym, int target_tok, int report_error)
{
  Sym *target_sym;
  ElfSym *esym;

  target_sym = find_global_alias_target_sym(target_tok);
  if (target_sym == alias_sym)
    tcc_error("'%s' is part of alias cycle", get_tok_str(alias_sym->v, NULL));
  /* An alias reaches an r0/r1 function as a pointer would: by its adapter. */
  target_sym = gfunc_regpair_address_sym(target_sym);
  if (!target_sym || target_sym->c <= 0)
    goto not_found;

  esym = elfsym(target_sym);
  /* A tentative definition waits in COMMON until the end of the TU gives it a
   * section (finalize_tentative_definitions, which runs before
   * resolve_pending_aliases).  While it waits there is no address to alias to:
   * copying COMMON would make the alias a common symbol of its own, a second
   * object.  Leave it pending, and resolve it once the target is placed.  */
  if (!esym || esym->st_shndx == SHN_UNDEF || esym->st_shndx == SHN_COMMON)
    goto not_found;

  put_extern_sym2(alias_sym, esym->st_shndx, esym->st_value, esym->st_size, 1);
  target_sym->a.addrtaken = 1; /* written by another name: no fold of its value */
  return 1;

not_found:
  if (report_error)
  {
    tcc_error("'%s' aliased to undefined symbol '%s'", get_tok_str(alias_sym->v, NULL), get_tok_str(target_tok, NULL));
  }
  return 0;
}

static void queue_alias_symbol(Sym *alias_sym, int target_tok)
{
  pending_aliases = tcc_realloc(pending_aliases, (nb_pending_aliases + 1) * sizeof(*pending_aliases));
  pending_aliases[nb_pending_aliases].alias_sym = alias_sym;
  pending_aliases[nb_pending_aliases].target_tok = target_tok;
  ++nb_pending_aliases;
}

void apply_alias_attribute(Sym *alias_sym, int target_tok)
{
  /* Its callers must use the convention of the body it names.  A function
   * already r0/r1 has a body of its own: like gcc, defining it both normally
   * and as an alias is an error. */
  if (alias_sym->a.regpair_ret == REGPAIR_RET_YES)
    tcc_error("'%s' defined both normally and as 'alias' attribute", get_tok_str(alias_sym->v, NULL));
  if (alias_sym->a.regpair_ret == REGPAIR_RET_UNKNOWN)
    alias_sym->a.regpair_ret = REGPAIR_RET_NO;
  unused_alias_target(target_tok); /* named: not unused */
  sym_facts(alias_sym)->aliased = 1;
  /* Record the link even when resolution is deferred (target not placed
   * yet): canonical_global_sym resolves the token lazily, when the
   * alias is actually used. */
  sym_facts(alias_sym)->alias_target_tok = target_tok;
  Sym *target = find_global_alias_target_sym(target_tok);
  sym_facts(alias_sym)->alias_target = target;
  if (target)
    target->a.addrtaken = 1; /* written by another name: no fold of its value */
  if (!resolve_alias_symbol(alias_sym, target_tok, 0))
    queue_alias_symbol(alias_sym, target_tok);
}

/* An alias target is emitted whether or not anything else refers to it
 * (prune_unused_statics runs before the pending aliases are resolved). */
void mark_pending_alias_targets_used(void)
{
  for (int i = 0; i < nb_pending_aliases; i++)
  {
    Sym *target = find_global_alias_target_sym(pending_aliases[i].target_tok);
    if (target)
      target->a.used = 1;
  }
}

/* The adapters the pending aliases of r0/r1 functions resolve to: made now,
 * and kept, so gfunc_regpair_emit_adapters emits them before the aliases are
 * resolved. */
void regpair_adapt_pending_aliases(void)
{
  for (int i = 0; i < nb_pending_aliases; i++)
  {
    Sym *target = find_global_alias_target_sym(pending_aliases[i].target_tok);
    Sym *adapter = gfunc_regpair_address_sym(target);
    if (adapter && adapter != target)
      adapter->a.used = 1;
  }
}

/* Whether a not yet resolved alias names SYM.  Such a symbol must get a body
 * of its own: nothing but the alias will ever refer to it. */
int is_pending_alias_target(Sym *sym)
{
  for (int i = 0; i < nb_pending_aliases; i++)
    if (find_global_alias_target_sym(pending_aliases[i].target_tok) == sym)
      return 1;
  return 0;
}

void resolve_pending_aliases(void)
{
  int i, write_idx, progress;

  do
  {
    progress = 0;
    write_idx = 0;
    for (i = 0; i < nb_pending_aliases; ++i)
    {
      if (resolve_alias_symbol(pending_aliases[i].alias_sym, pending_aliases[i].target_tok, 0))
      {
        progress = 1;
      }
      else
      {
        pending_aliases[write_idx++] = pending_aliases[i];
      }
    }
    nb_pending_aliases = write_idx;
  } while (progress && nb_pending_aliases > 0);

  for (i = 0; i < nb_pending_aliases; ++i)
    resolve_alias_symbol(pending_aliases[i].alias_sym, pending_aliases[i].target_tok, 1);

  tcc_free(pending_aliases);
  pending_aliases = NULL;
  nb_pending_aliases = 0;
}
