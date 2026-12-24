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

/* symtab.c -- Symbol allocator, symbol/label stacks and scope lookup.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* SymAttr stays one word: every Sym carries it */
_Static_assert(sizeof(struct SymAttr) == 4, "SymAttr must stay 32 bits");

/* ------------------------------------------------------------------------- */
/* symbol allocator */
#ifndef SYM_DEBUG /* SYM_DEBUG: every Sym its own block */
static Sym *__sym_malloc(void)
{
  Sym *sym_pool, *sym, *last_sym;
  int i;

  sym_pool = tcc_malloc(SYM_POOL_NB * sizeof(Sym));
  dynarray_add(&sym_pools, &nb_sym_pools, sym_pool);

  last_sym = sym_free_first;
  sym = sym_pool;
  for (i = 0; i < SYM_POOL_NB; i++)
  {
    sym->next = last_sym;
    last_sym = sym;
    sym++;
  }
  sym_free_first = last_sym;
  return last_sym;
}
#endif

Sym *sym_malloc(void)
{
  Sym *sym;
#ifndef SYM_DEBUG
  sym = sym_free_first;
  if (!sym)
    sym = __sym_malloc();
  sym_free_first = sym->next;
  return sym;
#else
  sym = tcc_malloc(sizeof(Sym));
  return sym;
#endif
}

static const SymLocalFacts sym_no_facts;

/* The facts map: Sym -> SymLocalFacts, open-addressed with linear probing,
 * at most half full.  Only the few locals that record facts have an entry,
 * so the common lookup is the facts_nb == 0 test. */
typedef struct FactsSlot
{
  const Sym *s; /* NULL = empty */
  SymLocalFacts *f;
} FactsSlot;

static FactsSlot *facts_map;
static int facts_nb, facts_shift = 32; /* capacity = 1 << (32 - facts_shift) */

static unsigned facts_hash(const Sym *s)
{
  /* Fibonacci hashing: the top bits of the product mix every address bit. */
  return (unsigned)((uintptr_t)s >> 2) * 2654435761u >> facts_shift;
}

static FactsSlot *facts_find(const Sym *s)
{
  unsigned i, mask;
  if (!facts_nb)
    return NULL;
  mask = (1u << (32 - facts_shift)) - 1;
  for (i = facts_hash(s);; i = (i + 1) & mask)
  {
    if (facts_map[i].s == s)
      return &facts_map[i];
    if (!facts_map[i].s)
      return NULL;
  }
}

static void facts_insert(const Sym *s, SymLocalFacts *f)
{
  unsigned i, mask = (1u << (32 - facts_shift)) - 1;
  for (i = facts_hash(s); facts_map[i].s; i = (i + 1) & mask)
    ;
  facts_map[i].s = s;
  facts_map[i].f = f;
  facts_nb++;
}

SymLocalFacts *sym_facts_peek(const Sym *s)
{
  FactsSlot *e = facts_find(s);
  return e ? e->f : NULL;
}

const SymLocalFacts *sym_facts_get(const Sym *s)
{
  FactsSlot *e = facts_find(s);
  return e ? e->f : &sym_no_facts;
}

ST_FUNC int sym_is_aliased(const Sym *s)
{
  return s && sym_facts_get(s)->aliased;
}

SymLocalFacts *sym_facts(Sym *s)
{
  FactsSlot *e = facts_find(s);
  SymLocalFacts *f;
  if (e)
    return e->f;
  if (2 * (facts_nb + 1) > (1 << (32 - facts_shift)))
  {
    FactsSlot *old = facts_map;
    int i, n = facts_map ? 1 << (32 - facts_shift) : 0;
    facts_shift = facts_map ? facts_shift - 1 : 32 - 4;
    facts_map = tcc_mallocz(sizeof *facts_map << (32 - facts_shift));
    facts_nb = 0;
    for (i = 0; i < n; i++)
      if (old[i].s)
        facts_insert(old[i].s, old[i].f);
    tcc_free(old);
  }
  f = tcc_mallocz(sizeof(SymLocalFacts));
  facts_insert(s, f);
  return f;
}

void sym_free_facts(Sym *s)
{
  FactsSlot *e = facts_find(s);
  unsigned i, j, k, mask;
  if (!e)
    return;
  tcc_free(e->f->const_init_data);
  tcc_free(e->f);
  facts_nb--;
  /* Backward-shift deletion: pull later members of the probe run into the
     hole so lookups never need tombstones. */
  mask = (1u << (32 - facts_shift)) - 1;
  i = e - facts_map;
  for (j = i;;)
  {
    facts_map[i].s = NULL;
    for (;;)
    {
      j = (j + 1) & mask;
      if (!facts_map[j].s)
        return;
      k = facts_hash(facts_map[j].s);
      /* stays when its home k lies cyclically in (i, j] */
      if (i <= j ? (i < k && k <= j) : (i < k || k <= j))
        continue;
      break;
    }
    facts_map[i] = facts_map[j];
    i = j;
  }
}

/* End of TU: whatever facts are left go with the Syms. */
void sym_facts_free_all(void)
{
  int i, n = facts_map ? 1 << (32 - facts_shift) : 0;
  for (i = 0; i < n; i++)
    if (facts_map[i].s)
    {
      tcc_free(facts_map[i].f->const_init_data);
      tcc_free(facts_map[i].f);
    }
  tcc_free(facts_map);
  facts_map = NULL;
  facts_nb = 0;
  facts_shift = 32;
}

ST_INLN void sym_free(Sym *sym)
{
  sym_free_facts(sym);
#ifndef SYM_DEBUG
  /* Poison freed symbols to detect use-after-free */
  sym->v = 0xDEADBEEF;
  sym->next = sym_free_first;
  sym_free_first = sym;
#else
  tcc_free(sym);
#endif
}

/* Short Syms: only the fields up to prev (SYM_SHORT_SIZE), for macros, their
 * parameters and the expander's nesting list, which use nothing else.  Their
 * own pools and free list; a short Sym is freed with sym_free_short only. */
static Sym *sym_short_free_first;
static void **sym_short_pools;
static int nb_sym_short_pools;

ST_FUNC Sym *sym_push2_short(Sym **ps, int v, int t, int c)
{
  Sym *s;
#ifndef SYM_DEBUG
  if (!sym_short_free_first)
  {
    char *pool = tcc_malloc(SYM_POOL_NB * SYM_SHORT_SIZE);
    int i;
    dynarray_add(&sym_short_pools, &nb_sym_short_pools, pool);
    for (i = 0; i < SYM_POOL_NB; i++)
    {
      s = (Sym *)(pool + i * SYM_SHORT_SIZE);
      s->next = sym_short_free_first;
      sym_short_free_first = s;
    }
  }
  s = sym_short_free_first;
  sym_short_free_first = s->next;
#else
  s = tcc_malloc(SYM_SHORT_SIZE);
#endif
  memset(s, 0, SYM_SHORT_SIZE);
  s->v = v;
  s->type.t = t;
  s->c = c;
  s->prev = *ps;
  *ps = s;
  return s;
}

ST_FUNC void sym_free_short(Sym *s)
{
#ifndef SYM_DEBUG
  s->v = 0xDEADBEEF;
  s->next = sym_short_free_first;
  sym_short_free_first = s;
#else
  tcc_free(s);
#endif
}

/* End of TU, after free_defines. */
ST_FUNC void sym_short_pools_free(void)
{
  dynarray_reset(&sym_short_pools, &nb_sym_short_pools);
  sym_short_free_first = NULL;
}

/* Local variables sym_pop kept for the backend: freed by
 * sym_free_outlived_locals once their function has been generated. */
static void **outlived_locals;
static int nb_outlived_locals;

/* Where the current function's outlived locals begin (gen_function nests). */
ST_FUNC int sym_outlived_locals_mark(void)
{
  return nb_outlived_locals;
}

/* The function that took MARK is generated: nothing reads the Syms of the
 * locals popped since.  A nested function frees only its own; its parent's
 * block locals, popped before it, wait for the parent. */
ST_FUNC void sym_free_outlived_locals(int mark)
{
  for (int i = mark; i < nb_outlived_locals; i++)
    sym_free(outlived_locals[i]);
  nb_outlived_locals = mark;
  if (!mark)
  {
    tcc_free(outlived_locals);
    outlived_locals = NULL;
  }
}

/* Spilled parameter lists (internal spill; see sym_first in tcc.h).  A
 * file-scope prototype's parameter Syms are read only when the function is
 * called, defined or its type compared, yet the Zig compiler's kernel.c keeps
 * 14860 of them (713 KB on the device) for 5828 functions, a third on the
 * lists of forward declarations their definitions replaced.  While
 * spilling is on, post_type takes such a list off global_stack
 * (sym_params_track): the function type Sym owns it through next.  Where no
 * function is being generated (sym_params_release) each list is written to
 * the spill file as raw Syms, links cleared -- their types point at tags,
 * pointer nodes and other function types, which live to the end of the TU --
 * and freed; the type Sym's next becomes sym_params_spilled and its c (always
 * 0 for a function type) the record's offset + 1.  sym_first reads a list
 * back; the next release frees it again, or writes it anew if it changed.
 * The type Sym never moves, so a CType copied from it (&f, __typeof__, a
 * declaration since replaced) finds its list as well.  A file-scope struct's
 * or union's members go the same way (struct_decl), their record's offset in
 * the struct Sym's vreg: 6.7K member Syms (0.3 MB) in a Zig kernel compile. */
Sym sym_params_spilled = {.v = SYM_FIELD, .type = {.t = VT_VOID}}; /* void: a walk that misses sym_first fails loudly */
int gen_function_depth; /* gen_function nesting: no parameter list is spilled inside
                         * one, and sym_pop defers its frees to the outlived list */

typedef struct ParamsResident
{
  Sym *ref;      /* a function type Sym whose list is in memory */
  long rec;      /* the record it was read from, or -1 */
  uint64_t hash; /* of that record */
} ParamsResident;

/* Where a spilled list's record is: a function type's c (always 0 for one),
 * a struct's vreg (-1 otherwise; its c is the struct's size). */
static long params_rec(const Sym *ref)
{
  return (ref->v & SYM_STRUCT) ? (long)ref->vreg - 1 : (long)ref->c - 1;
}

static void params_set_rec(Sym *ref, long off)
{
  if (ref->v & SYM_STRUCT)
    ref->vreg = (int)off + 1;
  else
    ref->c = (int)off + 1;
}

static void params_clear_rec(Sym *ref)
{
  if (ref->v & SYM_STRUCT)
    ref->vreg = -1;
  else
    ref->c = 0;
}

static ParamsResident *params_res;
static int nb_params_res, cap_params_res;

#define PARAMS_HDR 8 /* record header: the parameter count, padded for the Syms */
#define PARAMS_SELF_REF ((Sym *)1) /* in a record's prev: type.ref is the Sym itself */

static void params_res_add(Sym *ref, long rec, uint64_t hash)
{
  if (nb_params_res == cap_params_res)
  {
    cap_params_res = cap_params_res ? cap_params_res * 2 : 64;
    params_res = tcc_realloc(params_res, cap_params_res * sizeof *params_res);
  }
  params_res[nb_params_res++] = (ParamsResident){ref, rec, hash};
}

static int params_res_find(Sym *ref)
{
  for (int i = nb_params_res; i-- > 0;)
    if (params_res[i].ref == ref)
      return i;
  return -1;
}

static uint64_t params_hash(const unsigned char *p, size_t n)
{
  uint64_t h = 1469598103934665603ull;
  while (n--)
    h = (h ^ *p++) * 1099511628211ull;
  return h;
}

/* REF's parameters, taken off global_stack, are its own: tracked for
 * spilling.  They lie on the stack between its top and STACK_BEFORE, in their
 * order from the bottom up, among the Syms their types made. */
ST_FUNC void sym_params_track(Sym *ref, Sym *stack_before)
{
  Sym *p, **pp, **par, *small[16];
  int n = 0, k;
  if (local_stack || !ref->next || !tcc_spill_active())
    return;
  for (p = ref->next; p; p = p->next)
  {
    if (p->a.attr_facts) /* a deprecated member: its facts are keyed by the Sym */
      return;
    n++;
  }
  par = n <= 16 ? small : tcc_malloc(n * sizeof *par);
  k = 0;
  for (p = ref->next; p; p = p->next)
    par[k++] = p;
  /* all of them there, in order, before anything changes */
  for (k = n, p = global_stack; p && p != stack_before && k > 0; p = p->prev)
    if (p == par[k - 1])
      k--;
  if (!k)
  {
    k = n;
    for (pp = &global_stack; *pp && *pp != stack_before && k > 0;)
      if (*pp == par[k - 1])
        *pp = (*pp)->prev, k--;
      else
        pp = &(*pp)->prev;
    params_res_add(ref, -1, 0);
  }
  if (par != small)
    tcc_free(par);
}

ST_FUNC Sym *sym_params_load(Sym *ref)
{
  long off = params_rec(ref);
  uint32_t hdr[PARAMS_HDR / 4];
  Sym *first = NULL, **pl = &first;
  tcc_spill_read(off, hdr, sizeof hdr);
  size_t bytes = (size_t)hdr[0] * sizeof(Sym);
  unsigned char *buf = tcc_malloc(bytes);
  tcc_spill_read(off + PARAMS_HDR, buf, bytes);
  for (uint32_t i = 0; i < hdr[0]; i++)
  {
    Sym *s = sym_malloc();
    memcpy(s, buf + i * sizeof(Sym), sizeof(Sym));
    if (s->prev == PARAMS_SELF_REF)
      s->type.ref = s;
    s->prev = NULL;
    *pl = s;
    pl = &s->next;
  }
  *pl = NULL;
  params_res_add(ref, off, params_hash(buf, bytes));
  tcc_free(buf);
  ref->next = first;
  params_clear_rec(ref);
  return first;
}

/* OLD_REF, a prototype's function type that only its function holds
 * (proto_own), takes the contents of NEW_REF, the definition's, which
 * post_type has just pushed: NEW_REF's parameter list moves over, OLD_REF's
 * own goes, and NEW_REF is freed.  The caller then points the function and
 * the declaration at OLD_REF.  0 when NEW_REF is not near global_stack's top
 * (nothing changed then). */
ST_FUNC int sym_functype_adopt(Sym *old_ref, Sym *new_ref)
{
  Sym **pp = &global_stack, keep;
  int k, i;
  for (k = 0; *pp && *pp != new_ref && k < 16; k++)
    pp = &(*pp)->prev;
  if (*pp != new_ref || old_ref->v != SYM_FIELD || new_ref->v != SYM_FIELD)
    return 0;
  *pp = new_ref->prev;
  /* OLD_REF's list: a record is left in the spill file; one taken off the
   * stack (tracked) is freed; one still on the stack stays there. */
  if (old_ref->next != &sym_params_spilled && (i = params_res_find(old_ref)) >= 0)
  {
    Sym *p, *next;
    for (p = old_ref->next; p; p = next)
    {
      next = p->next;
      sym_free(p);
    }
    memmove(&params_res[i], &params_res[i + 1], (nb_params_res - i - 1) * sizeof *params_res);
    nb_params_res--;
  }
  if ((i = params_res_find(new_ref)) >= 0)
    params_res[i].ref = old_ref;
  keep = *old_ref;
  *old_ref = *new_ref;
  old_ref->v = keep.v;
  old_ref->prev = keep.prev;
  old_ref->prev_tok = keep.prev_tok;
  old_ref->a.proto_own = 1;
  sym_free(new_ref);
  return 1;
}

/* Spill every list in memory -- only where nothing holds a parameter Sym:
 * between declarations, outside gen_function. */
ST_FUNC void sym_params_release(void)
{
  int keep = 0;
  if (!nb_params_res || gen_function_depth || local_stack || !tcc_spill_active())
    return;
  for (int i = 0; i < nb_params_res; i++)
  {
    ParamsResident e = params_res[i];
    Sym *ref = e.ref, *p, *next;
    int n = 0;
    if (ref->next == &sym_params_spilled)
      continue; /* listed twice */
    for (p = ref->next; p; p = p->next)
      n++;
    if (!n)
      continue;
    size_t bytes = PARAMS_HDR + (size_t)n * sizeof(Sym);
    unsigned char *buf = tcc_mallocz(bytes), *o = buf + PARAMS_HDR;
    ((uint32_t *)buf)[0] = n;
    for (p = ref->next; p; p = p->next, o += sizeof(Sym))
    {
      Sym *q = (Sym *)o;
      memcpy(q, p, sizeof(Sym));
      q->next = NULL;
      q->prev = NULL;
      q->prev_tok = NULL;
      if (p->type.ref == p) /* a bitfield member is its own type.ref: it gets the new address back */
        q->type.ref = NULL, q->prev = PARAMS_SELF_REF;
    }
    long off = e.rec;
    if (off < 0 || params_hash(buf + PARAMS_HDR, bytes - PARAMS_HDR) != e.hash)
      off = tcc_spill_append(buf, bytes);
    tcc_free(buf);
    if (off < 0 || off >= 0x7fffffffL)
    {
      params_res[keep++] = e; /* not written: it stays */
      continue;
    }
    for (p = ref->next; p; p = next)
    {
      next = p->next;
      sym_free(p);
    }
    ref->next = &sym_params_spilled;
    params_set_rec(ref, off);
  }
  nb_params_res = keep;
}

/* End of the TU, before global_stack goes: free the lists in memory. */
ST_FUNC void sym_params_spill_close(void)
{
  for (int i = 0; i < nb_params_res; i++)
  {
    Sym *ref = params_res[i].ref, *p, *next;
    if (ref->next == &sym_params_spilled)
      continue;
    for (p = ref->next; p; p = next)
    {
      next = p->next;
      sym_free(p);
    }
    ref->next = NULL;
  }
  tcc_free(params_res);
  params_res = NULL;
  nb_params_res = cap_params_res = 0;
  gen_function_depth = 0;
}

/* push, without hashing */
ST_FUNC Sym *sym_push2(Sym **ps, int v, int t, tcc_size_t c)
{
  Sym *s;

  s = sym_malloc();
  memset(s, 0, sizeof *s);
  s->v = v;
  s->type.t = t;
  s->c = c;
  /* add in stack */
  s->prev = *ps;
  *ps = s;
  return s;
}

/* find a symbol and return its associated structure. 's' is the top
   of the symbol stack */
ST_FUNC Sym *sym_find2(Sym *s, int v)
{
  while (s)
  {
    if (s->v == v)
      return s;
    s = s->prev;
  }
  return NULL;
}

/* Struct tag and label bindings by token.  A TU interns thousands of
 * identifiers but only tens of them are ever a tag or a label, so the head of
 * each such binding chain lives in a small open-addressed map rather than in
 * two pointers of every TokenSym (8 bytes of each on ARM).  Entries are never
 * removed: an unbound name keeps its entry with a NULL head. */
typedef struct TokHead
{
  int tok; /* 0 = empty slot; tokens start at TOK_IDENT */
  Sym *head;
} TokHead;

typedef struct TokHeadMap
{
  TokHead *e;
  int nb, mask;
} TokHeadMap;

static TokHeadMap tag_heads, label_heads;

static TokHead *tok_head_slot(TokHeadMap *m, int tok, int create)
{
  unsigned h;
  TokHead *e;

  if (!m->e)
  {
    if (!create)
      return NULL;
    m->mask = 15;
    m->e = tcc_mallocz((m->mask + 1) * sizeof *m->e);
  }
  for (h = (unsigned)tok * 2654435761u;; h++)
  {
    e = &m->e[h & m->mask];
    if (e->tok == tok)
      return e;
    if (!e->tok)
      break;
  }
  if (!create)
    return NULL;
  if (2 * (m->nb + 1) > m->mask + 1)
  {
    /* keep it at most half full: rehash into twice the slots */
    TokHead *old = m->e;
    int i, n = m->mask + 1;
    m->mask = 2 * n - 1;
    m->e = tcc_mallocz(2 * n * sizeof *m->e);
    m->nb = 0;
    for (i = 0; i < n; i++)
      if (old[i].tok)
        tok_head_slot(m, old[i].tok, 1)->head = old[i].head;
    tcc_free(old);
    return tok_head_slot(m, tok, 1);
  }
  m->nb++;
  e->tok = tok;
  return e;
}

static void tok_head_set(TokHeadMap *m, int tok, Sym *s)
{
  TokHead *e = tok_head_slot(m, tok, s != NULL);
  if (e)
    e->head = s;
}

ST_FUNC Sym *sym_tag_head(int v)
{
  TokHead *e = tok_head_slot(&tag_heads, v, 0);
  return e ? e->head : NULL;
}

ST_FUNC void sym_set_tag_head(int v, Sym *s)
{
  tok_head_set(&tag_heads, v, s);
}

ST_FUNC Sym *sym_label_head(int v)
{
  TokHead *e = tok_head_slot(&label_heads, v, 0);
  return e ? e->head : NULL;
}

ST_FUNC void sym_set_label_head(int v, Sym *s)
{
  tok_head_set(&label_heads, v, s);
}

/* Pointer type nodes, shared.  The Sym of a pointer type holds nothing but
 * the type pointed to (v = SYM_FIELD, c = -1), and a TU reads a `T *` at every
 * other declaration: stdio.c made 463 file-scope pointer nodes, 31 of them
 * distinct.  mk_pointer hands out one node per (t, ref) pair instead.  Nothing
 * writes such a node once it is made: the one pointer that is written -- the
 * one a nested declarator's suffix applies to, as in `int (*f)(int)` -- is
 * made privately (type_decl).  The nodes are on no symbol stack and live
 * until the end of the TU, as every pointer node did before (sym_pop keeps a
 * Sym whose c is not 0).  A key whose ref has been freed can only be met
 * again by a type that refers to a new Sym at that address, and the node
 * then means exactly that type. */
static Sym **ptr_nodes; /* open-addressed, at most half full */
static int ptr_nodes_nb, ptr_nodes_mask;

static unsigned ptr_node_hash(int t, const Sym *ref, int yasc)
{
  return ((unsigned)t ^ (unsigned)((uintptr_t)ref >> 2) * 2654435761u ^ (unsigned)yasc) * 2654435761u;
}

/* yasc: a pointer's qualifiers (YASC_*) and borrows(...) (in vreg, -1 for
   none) are part of its node */
static Sym **ptr_node_slot(int t, const Sym *ref, int yasc, int borrows)
{
  unsigned h;
  Sym **e;
  for (h = ptr_node_hash(t, ref, yasc) + (unsigned)borrows * 2654435761u;; h++)
  {
    e = &ptr_nodes[h & ptr_nodes_mask];
    if (!*e || ((*e)->type.t == t && (*e)->type.ref == ref &&
                ((*e)->yasc | (((*e)->ymod & YASC_PMOD_RESTRICT) ? YASC_RESTRICT : 0)) == yasc && (*e)->vreg == borrows))
      return e;
  }
}

ST_FUNC Sym *sym_pointer_node(CType *type)
{
  return sym_pointer_node_q(type, 0);
}

ST_FUNC Sym *sym_pointer_node_q(CType *type, int yasc)
{
  return sym_pointer_node_b(type, yasc, -1);
}

ST_FUNC Sym *sym_pointer_node_b(CType *type, int yasc, int borrows)
{
  Sym *s, **e = ptr_nodes ? ptr_node_slot(type->t, type->ref, yasc, borrows) : NULL;

  if (e && *e)
    return *e;
  if (2 * (ptr_nodes_nb + 1) > ptr_nodes_mask + 1)
  {
    Sym **old = ptr_nodes;
    int i, n = old ? ptr_nodes_mask + 1 : 0;
    ptr_nodes_mask = n ? 2 * n - 1 : 31;
    ptr_nodes = tcc_mallocz((ptr_nodes_mask + 1) * sizeof *ptr_nodes);
    for (i = 0; i < n; i++)
      if (old[i])
        *ptr_node_slot(old[i]->type.t, old[i]->type.ref,
                       old[i]->yasc | ((old[i]->ymod & YASC_PMOD_RESTRICT) ? YASC_RESTRICT : 0), old[i]->vreg) = old[i];
    tcc_free(old);
    e = ptr_node_slot(type->t, type->ref, yasc, borrows);
  }
  /* what sym_push(SYM_FIELD, type, 0, -1) makes, without the stack */
  s = sym_malloc();
  memset(s, 0, sizeof *s);
  s->v = SYM_FIELD;
  s->type = *type;
  s->c = -1;
  s->vreg = borrows;
  s->yasc = yasc & 0xff;
  s->ymod = (yasc & YASC_RESTRICT) ? YASC_PMOD_RESTRICT : 0;
  *e = s;
  ptr_nodes_nb++;
  return s;
}

/* yasc int handles: one node per (qualifiers, deallocator) */
static Sym **handle_nodes;
static int handle_nodes_nb;

ST_FUNC Sym *sym_handle_node(int yasc, int dealloc)
{
  Sym *s;
  for (int i = 0; i < handle_nodes_nb; i++)
    if (handle_nodes[i]->yasc == yasc && handle_nodes[i]->vreg == (dealloc ? dealloc : -1))
      return handle_nodes[i];
  s = sym_malloc();
  memset(s, 0, sizeof *s);
  s->v = SYM_HANDLE;
  s->type.t = VT_INT;
  s->c = -1;
  s->vreg = dealloc ? dealloc : -1;
  s->yasc = yasc;
  handle_nodes = tcc_realloc(handle_nodes, (handle_nodes_nb + 1) * sizeof *handle_nodes);
  handle_nodes[handle_nodes_nb++] = s;
  return s;
}

/* End of TU, before the Sym pools go. */
ST_FUNC void sym_pointer_nodes_free(void)
{
  for (int i = 0; i < handle_nodes_nb; i++)
    sym_free(handle_nodes[i]);
  tcc_free(handle_nodes);
  handle_nodes = NULL;
  handle_nodes_nb = 0;
  int i, n = ptr_nodes ? ptr_nodes_mask + 1 : 0;
  for (i = 0; i < n; i++)
    if (ptr_nodes[i])
      sym_free(ptr_nodes[i]);
  tcc_free(ptr_nodes);
  ptr_nodes = NULL;
  ptr_nodes_nb = ptr_nodes_mask = 0;
}

static int sym_is_pointer_node(Sym *s)
{
  return s->v == SYM_FIELD && ptr_nodes && *ptr_node_slot(s->type.t, s->type.ref, s->yasc, s->vreg) == s;
}

/* Parked prototypes.  System headers declare far more functions than a TU
 * calls: stdio.c's headers declare 250, 166 of them never referenced, and
 * each costs an extern Sym, a function type Sym and a Sym per parameter --
 * a quarter of the TU's symbol table.  So a plain file-scope prototype (an
 * extern function, no asm label, its return and parameter types built from
 * basic types, tags and shared pointer nodes) is parked when it is first
 * declared: what its Syms hold goes into a ParkedProto, the Syms are freed,
 * and its name's sym_identifier holds the record, tagged in bit 0.  Every
 * reader of sym_identifier (sym_find, sym_push, global_identifier_push and
 * the few direct ones) builds the Syms back first, exactly as the
 * declaration made them, at the bottom of global_stack: below any parameter
 * list that may be open there, as if declared at the start of the TU (the
 * place does not matter otherwise: nothing walks global_stack for a function
 * that has no ELF symbol yet).  The types stay valid while parked: tags are
 * kept on global_stack to the end of the TU and pointer nodes live as long. */
#define PARK_VOLATILE 0x80000000 /* in ParkedParam.v: a.param_volatile */
#define PARK_SCOPED 0x40000000   /* in ParkedParam.v: sym_scope is 1 */
#define PARK_C 0x20000000        /* in ParkedParam.v: yasc YASC_PARAM_C (SYM_FIELD's bit, never kept) */
#define PARK_OUTMAYBE 0x08000000 /* in ParkedParam.v: yasc YASC_PARAM_OUTMAYBE (above any name) */
#define PARK_OK0 0x04000000      /* ... YASC_PARAM_OK0: takes(p, ok: 0) */
#define PARK_OKGE 0x02000000     /* ... YASC_PARAM_OKGE: takes(p, ok: >= 0) */
#define PARK_SEL 0x01000000      /* ... YASC_PARAM_SEL: p ? borrows(p) : ... chooses the result */
#define PARK_QCONST 0x10000000   /* ... YASC_PARAM_QCONST: const? */

typedef struct ParkedParam
{
  int v; /* name token, 0 if unnamed; PARK_* flags */
  CType type;
} ParkedParam;

typedef struct ParkedProto
{
  int t;            /* the extern's type.t */
  struct SymAttr a; /* the extern's attributes */
  CType ret;        /* the function type Sym: return type, attributes */
  struct SymAttr fa;
  struct FuncAttr f;
  int nb_params;
  ParkedParam params[];
} ParkedProto;

static Sym *gs_bottom; /* the bottom of global_stack, once looked for */

static int park_type_ok(const CType *t)
{
  while (t->ref)
  {
    if ((t->t & (VT_BTYPE | VT_ARRAY | VT_VLA)) == VT_PTR && sym_is_pointer_node(t->ref))
      t = &t->ref->type;
    else
      return (t->ref->v & SYM_STRUCT) != 0; /* struct, union or enum tag */
  }
  return 1;
}

static int park_attr_zero(struct SymAttr a, int param)
{
  static const struct SymAttr zero;
  if (param)
    a.param_volatile = a.param_array = 0; /* (param_array only feeds a warning in a body) */
  return !memcmp(&a, &zero, sizeof a);
}

/* s is on the stack between top and bottom (exclusive) */
static int park_in(Sym *s, Sym *top, Sym *bottom)
{
  for (; top != bottom; top = top->prev)
    if (top == s)
      return 1;
  return 0;
}

static int park_is_param(Sym *s, Sym *f)
{
  for (f = f->next; f; f = f->next)
    if (f == s)
      return 1;
  return 0;
}

/* An open-addressed set of the Syms a prototype parks (its function type Sym
 * and its parameters), so that "is it on this declaration's stack segment"
 * and "is it one of ours" cost one probe per segment entry instead of a walk
 * of the segment per parameter and of the parameter list per segment entry --
 * quadratic in the parameter count (limits-fnargs.c declares 10000). */
static unsigned park_hash(Sym *p, unsigned mask)
{
  return (unsigned)(((uintptr_t)p >> 4) * 2654435761u) & mask;
}

static int park_set_has(Sym **set, unsigned mask, Sym *p)
{
  unsigned h;
  for (h = park_hash(p, mask); set[h]; h = (h + 1) & mask)
    if (set[h] == p)
      return 1;
  return 0;
}

ST_FUNC void sym_park_proto(Sym *s, Sym *stack_before)
{
  Sym *f = s->type.ref, *p, **pp, *next;
  TokenSym *ts;
  ParkedProto *rec;
  int n = 0, i, have_s = 0;
  Sym *small[64], **set = NULL;
  unsigned mask = 15, found = 0;

  /* Only what sym_unpark rebuilds exactly, made by this declaration. */
  if (local_stack || tcc_state->ir || s->v < TOK_IDENT || s->v >= tok_ident)
    return;
  ts = table_ident[s->v - TOK_IDENT];
  if (!ts || ts->sym_identifier != s || s->prev_tok || (s->type.t & VT_BTYPE) != VT_FUNC ||
      (s->type.t & (VT_STATIC | VT_INLINE | VT_TYPEDEF)) || s->r != (VT_CONST | VT_SYM) || s->c || s->sym_scope ||
      s->vreg || s->asm_label || s->a.attr_facts)
    return;
  if (f->v != SYM_FIELD || f->r || f->c || f->vreg != -1 || f->prev_tok || f->a.attr_facts || !park_type_ok(&f->type))
    return;
  for (p = f->next; p; p = p->next, n++)
    if (!(p->v & SYM_FIELD) || p->r != (VT_LOCAL | VT_LVAL) || p->c || (unsigned)p->sym_scope > 1 ||
        p->vreg != -1 || !park_attr_zero(p->a, 1) || !park_type_ok(&p->type))
      return;

  /* s, f and every parameter must lie on global_stack above stack_before --
   * the parameters only if sym_params_track has not already taken them off
   * (then f owns them).  A short prototype just walks the segment for each;
   * past that, they are n + 2 distinct Syms and the segment holds each Sym
   * once, so it holds iff the segment holds s and n + 1 members of the set
   * {f, params}. */
  int tracked = params_res_find(f);
  if (tracked >= 0 && params_res[tracked].rec >= 0)
    return; /* read back from the spill file: not this declaration's own */
  if (n < 8 || tracked >= 0)
  {
    for (p = f; p; p = tracked >= 0 ? NULL : p->next)
      if (!park_in(p, global_stack, stack_before))
        return;
    if (!park_in(s, global_stack, stack_before))
      return;
  }
  else
  {
    while (mask + 1 < 2u * (unsigned)(n + 1))
      mask = mask * 2 + 1;
    set = mask < sizeof small / sizeof small[0] ? small : tcc_malloc((mask + 1) * sizeof *set);
    memset(set, 0, (mask + 1) * sizeof *set);
    for (p = f; p; p = p->next)
    {
      unsigned h = park_hash(p, mask);
      while (set[h])
        h = (h + 1) & mask;
      set[h] = p;
    }
    for (p = global_stack; p != stack_before; p = p->prev)
      if (p == s)
        have_s = 1;
      else if (park_set_has(set, mask, p))
        found++;
    if (!have_s || found != (unsigned)n + 1)
    {
      if (set != small)
        tcc_free(set);
      return;
    }
  }

  rec = tcc_malloc(sizeof *rec + n * sizeof rec->params[0]);
  rec->t = s->type.t;
  rec->a = s->a;
  rec->ret = f->type;
  rec->fa = f->a;
  rec->f = f->f;
  rec->nb_params = n;
  for (p = f->next, i = 0; p; p = p->next, i++)
  {
    rec->params[i].v = (p->v & ~SYM_FIELD) | (p->a.param_volatile ? PARK_VOLATILE : 0) | (p->sym_scope ? PARK_SCOPED : 0) |
                       ((p->yasc & YASC_PARAM_C) ? PARK_C : 0) | ((p->yasc & YASC_PARAM_OUTMAYBE) ? PARK_OUTMAYBE : 0) |
                       ((p->yasc & YASC_PARAM_OK0) ? PARK_OK0 : 0) | ((p->yasc & YASC_PARAM_OKGE) ? PARK_OKGE : 0) |
                       ((p->yasc & YASC_PARAM_SEL) ? PARK_SEL : 0) | ((p->yasc & YASC_PARAM_QCONST) ? PARK_QCONST : 0);
    rec->params[i].type = p->type;
  }

#ifdef TCC_PARK_VERIFY
  Sym *orig = tcc_malloc((n + 2) * sizeof(Sym));
  orig[0] = *s, orig[1] = *f;
  for (p = f->next, i = 2; p; p = p->next, i++)
    orig[i] = *p;
#endif
  /* Unlink them from global_stack, leaving whatever else is there. */
  for (pp = &global_stack; *pp != stack_before;)
  {
    p = *pp;
    if (p == s || (set ? park_set_has(set, mask, p) : p == f || park_is_param(p, f)))
    {
      *pp = p->prev;
      if (p == gs_bottom)
        gs_bottom = NULL;
    }
    else
      pp = &p->prev;
  }
  if (set && set != small)
    tcc_free(set);
  if (tracked >= 0)
    params_res[tracked] = params_res[--nb_params_res];
  for (p = f->next; p; p = next)
  {
    next = p->next;
    sym_free(p);
  }
  sym_free(f);
  sym_free(s);
  ts->sym_identifier = (Sym *)((uintptr_t)rec | 1);
#ifdef TCC_PARK_VERIFY
  /* build it straight back and compare everything but the stack links */
  {
    Sym *u[2], *o, *q;
    u[0] = sym_unpark(ts), u[1] = u[0]->type.ref;
    for (i = 0; i < n + 2; i++)
    {
      o = &orig[i];
      q = i < 2 ? u[i] : NULL;
      if (i >= 2)
      {
        int k;
        for (q = u[1]->next, k = 2; k < i; k++)
          q = q->next;
      }
      if (q->v != o->v || q->r != o->r || memcmp(&q->a, &o->a, sizeof q->a) || q->vreg != o->vreg ||
          memcmp(&q->c, &o->c, 2 * sizeof(int)) || q->type.t != o->type.t || q->type.ref != o->type.ref ||
          (i < 2 && q->prev_tok != o->prev_tok) || (i == 0 && q->next != o->next) ||
          (i >= 2 && !q->next != !o->next))
      {
        fprintf(stderr, "PARK MISMATCH %s sym %d\n", get_tok_str(ts->tok, NULL), i);
        abort();
      }
    }
    if (u[1]->next ? !orig[1].next : !!orig[1].next)
      abort();
    tcc_free(orig);
    fprintf(stderr, "PARK OK %s\n", get_tok_str(ts->tok, NULL));
  }
#endif
}

ST_FUNC Sym *sym_unpark(TokenSym *ts)
{
  ParkedProto *rec = (ParkedProto *)((uintptr_t)ts->sym_identifier & ~(uintptr_t)1);
  Sym *s, *f, *p, *bottom = NULL, *below = NULL, **plast;
  int i;

  /* what post_type and external_sym made, bottom up */
  f = sym_malloc();
  memset(f, 0, sizeof *f);
  plast = &f->next;
  for (i = 0; i < rec->nb_params; i++)
  {
    ParkedParam *pr = &rec->params[i];
    p = sym_malloc();
    memset(p, 0, sizeof *p);
    p->v = (pr->v & ~(PARK_VOLATILE | PARK_SCOPED | PARK_C | PARK_OUTMAYBE | PARK_OK0 | PARK_OKGE | PARK_SEL |
                      PARK_QCONST)) |
           SYM_FIELD;
    p->yasc = ((pr->v & PARK_C) ? YASC_PARAM_C : 0) | ((pr->v & PARK_OUTMAYBE) ? YASC_PARAM_OUTMAYBE : 0) |
              ((pr->v & PARK_OK0) ? YASC_PARAM_OK0 : 0) | ((pr->v & PARK_OKGE) ? YASC_PARAM_OKGE : 0) |
              ((pr->v & PARK_SEL) ? YASC_PARAM_SEL : 0) | ((pr->v & PARK_QCONST) ? YASC_PARAM_QCONST : 0);
    p->type = pr->type;
    p->r = VT_LOCAL | VT_LVAL;
    p->vreg = -1;
    p->a.param_volatile = (pr->v & PARK_VOLATILE) != 0;
    p->sym_scope = (pr->v & PARK_SCOPED) != 0;
    p->prev = below;
    if (!bottom)
      bottom = p;
    below = p;
    *plast = p;
    plast = &p->next;
  }
  f->v = SYM_FIELD;
  f->type = rec->ret;
  f->vreg = -1;
  f->a = rec->fa;
  f->f = rec->f;
  f->prev = below;
  if (!bottom)
    bottom = f;

  s = sym_malloc();
  memset(s, 0, sizeof *s);
  s->v = ts->tok;
  s->type.t = rec->t;
  s->type.ref = f;
  s->r = VT_CONST | VT_SYM;
  s->a = rec->a;
  s->prev = f;
  tcc_free(rec);

  /* under everything on global_stack */
  if (!global_stack)
    global_stack = s;
  else
  {
    if (!gs_bottom)
      gs_bottom = global_stack;
    while (gs_bottom->prev)
      gs_bottom = gs_bottom->prev;
    gs_bottom->prev = s;
  }
  bottom->prev = NULL;
  gs_bottom = bottom;
  ts->sym_identifier = s;
  return s;
}

/* The Syms pushed on global_stack since its top was ABOVE go under
 * everything else on it, as if declared at the start of the unit: a type
 * the compiler makes in the middle of a parameter list (@src()'s,
 * builtin/misc.c) must not be popped with the list's parameters. */
ST_FUNC void sym_sink_to_bottom(Sym *above)
{
  Sym *top = global_stack, *low;
  if (top == above)
    return;
  for (low = top; low->prev != above; low = low->prev)
    ;
  global_stack = above;
  low->prev = NULL;
  if (!global_stack)
  {
    global_stack = top;
    gs_bottom = low;
    return;
  }
  if (!gs_bottom)
    gs_bottom = global_stack;
  while (gs_bottom->prev)
    gs_bottom = gs_bottom->prev;
  gs_bottom->prev = top;
  gs_bottom = low;
}

/* End of TU: drop the records of the prototypes nothing named. */
ST_FUNC void sym_parked_free_all(void)
{
  int i;
  for (i = 0; i < tok_ident - TOK_IDENT; i++)
    if (table_ident[i] && SYM_IS_PARKED(table_ident[i]->sym_identifier))
    {
      tcc_free((void *)((uintptr_t)table_ident[i]->sym_identifier & ~(uintptr_t)1));
      table_ident[i]->sym_identifier = NULL;
    }
  gs_bottom = NULL;
}

/* End of TU: the Syms the heads point to are about to go. */
ST_FUNC void sym_heads_free(void)
{
  tcc_free(tag_heads.e);
  tcc_free(label_heads.e);
  memset(&tag_heads, 0, sizeof tag_heads);
  memset(&label_heads, 0, sizeof label_heads);
}

/* structure lookup */
ST_INLN Sym *struct_find(int v)
{
  Sym *s = sym_tag_head(v);
  if (!s && (yasc_star_len | yasc_self_ns))
    s = yasc_star_sym(v, 1);
  return s;
}

/* find an identifier */
ST_INLN Sym *sym_find(int v)
{
  TokenSym *ts;
  /* A builtin prototype whose name was interned exists from here on. */
  TCC_PREDEF_PROTOS_FLUSH();
  v -= TOK_IDENT;
  if ((unsigned)v >= (unsigned)(tok_ident - TOK_IDENT))
    return NULL;
  ts = table_ident[v]; /* NULL = lazy builtin, never declared as an identifier */
  if (!ts)
    /* ...unless it is a builtin prototype looked up by fixed id */
    return tcc_predef_protos_armed ? tccgen_predef_proto_find_unseen(v + TOK_IDENT) : NULL;
  if (SYM_IS_PARKED(ts->sym_identifier))
    return sym_unpark(ts);
  /* a name a yasc `import M *;` brought in: M's export (decl/module.c) */
  if (!ts->sym_identifier && (yasc_star_len | yasc_self_ns))
    return yasc_star_sym(v + TOK_IDENT, 0);
  return ts->sym_identifier;
}

int sym_scope(Sym *s)
{
  int scope;
  /* VT_ASM_FUNC has the enum constant's bits, without a ref (an assembler
     symbol or a helper the compiler calls: global) */
  if (IS_ENUM_VAL(s->type.t) && s->type.ref)
    scope = s->type.ref->sym_scope;
  else
    scope = s->sym_scope;
  return scope;
}

int token_stream_references_local_object(const int *p)
{
  while (1)
  {
    int t;
    int bt;
    CValue cv;
    Sym *s;

    tok_get(&t, &p, &cv);
    if (t == TOK_EOF || t == 0)
      break;
    if (t < TOK_IDENT)
      continue;

    s = sym_find(t);
    if (!s || !sym_scope(s))
      continue;

    bt = s->type.t & VT_BTYPE;
    if ((s->type.t & VT_TYPEDEF) || IS_ENUM_VAL(s->type.t) || bt == VT_FUNC)
      continue;

    return 1;
  }

  return 0;
}

/* push a given symbol on the symbol stack */
/* -Wshadow.  Where each declaration was, for the "shadowed declaration is
 * here" note: a side table by Sym, filled only while -Wshadow is on (a Sym
 * popped and reused gets its new place; the token is checked too). */
struct shadow_place
{
  Sym *s;
  int v, line;
  const char *file;
};
static struct shadow_place *shadow_places;
static int shadow_places_n, shadow_places_mask;
/* the parameters of the function being compiled: local_stack down to here */
static Sym *shadow_params_top, *shadow_params_bottom;

static unsigned shadow_hash(const Sym *s)
{
  return ((unsigned)((uintptr_t)s >> 3) * 2654435761u) & shadow_places_mask;
}

static void shadow_record(Sym *s)
{
  unsigned h;
  BufferedFile *f = file;
  if ((s->v & SYM_FIELD) || (s->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM || (s->v & SYM_STRUCT) || !f)
    return;
  while (f->filename[0] == ':' && f->prev)
    f = f->prev;
  if (2 * (shadow_places_n + 1) > shadow_places_mask)
  {
    struct shadow_place *old = shadow_places;
    int n = old ? shadow_places_mask + 1 : 0, m = n ? 2 * n : 256;
    shadow_places = tcc_mallocz(m * sizeof *old);
    shadow_places_mask = m - 1;
    shadow_places_n = 0;
    for (int i = 0; i < n; i++)
      if (old[i].s)
      {
        for (h = shadow_hash(old[i].s); shadow_places[h].s; h = (h + 1) & shadow_places_mask)
          ;
        shadow_places[h] = old[i];
        shadow_places_n++;
      }
    tcc_free(old);
  }
  for (h = shadow_hash(s); shadow_places[h].s && shadow_places[h].s != s; h = (h + 1) & shadow_places_mask)
    ;
  if (!shadow_places[h].s)
    shadow_places_n++;
  shadow_places[h].s = s;
  shadow_places[h].v = s->v;
  shadow_places[h].line = f->line_num;
  shadow_places[h].file = tcc_filename_intern(f->filename);
}

static const struct shadow_place *shadow_place_of(Sym *s)
{
  if (!shadow_places)
    return NULL;
  for (unsigned h = shadow_hash(s); shadow_places[h].s; h = (h + 1) & shadow_places_mask)
    if (shadow_places[h].s == s)
      return shadow_places[h].v == s->v ? &shadow_places[h] : NULL;
  return NULL;
}

void shadow_free(void)
{
  tcc_free(shadow_places);
  shadow_places = NULL;
  shadow_places_n = shadow_places_mask = 0;
  shadow_params_top = shadow_params_bottom = NULL;
}

static int shadow_is_param(Sym *p)
{
  for (Sym *q = shadow_params_top; q && q != shadow_params_bottom; q = q->prev)
    if (q == p)
      return 1;
  return 0;
}

/* -Wshadow: the local or parameter S, just declared, hides another local, a
 * parameter, or a file-scope object (not a function or a type, as gcc). */
static void check_shadow_at(Sym *s, int line);

void check_shadow(Sym *s)
{
  check_shadow_at(s, 0);
}

/* the declarator's name decl() read last came from a system header's macro
   (type_decl, while -Wshadow is on) */
int shadow_name_sys, shadow_param_sys;

/* the same, S declared at LINE (0: here) */
static void check_shadow_at(Sym *s, int line)
{
  Sym *p;
  const char *what;
  const struct shadow_place *where;
  if (!line)
  {
    /* a declaration a system header's macro expands to is quiet (gcc) */
    if (shadow_name_sys && !tcc_state->warn_system_headers)
      return;
    line = file ? file->line_num : 0;
  }
  if ((s->v & SYM_FIELD) || (s->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM || (s->v & SYM_STRUCT) ||
      (s->type.t & VT_TYPEDEF) || (s->type.t & VT_BTYPE) == VT_FUNC || !fe_check_on(tcc_state->warn_shadow))
    return;
  p = s->prev_tok;
  if (!p || SYM_IS_PARKED(p))
    return;
  if (sym_scope(p))
    what = shadow_is_param(p) ? "a parameter" : "a previous local";
  else if ((p->type.t & VT_TYPEDEF) || (p->type.t & VT_BTYPE) == VT_FUNC)
    return;
  else
    what = "a global declaration";
  if (!tcc_diag_first(tcc_state, line, DIAG_KEY(DIAG_KEY_SHADOW, (unsigned)s->v)))
    return;
  tcc_warning_c(warn_shadow)("%i:declaration of '%s' shadows %s", line, get_tok_str(s->v, NULL), what);
  where = shadow_place_of(p);
  if (where)
  {
    /* the note names its own file when it is not this one */
    BufferedFile *f = file;
    while (f && f->filename[0] == ':' && f->prev)
      f = f->prev;
    if (f && where->file == tcc_filename_intern(f->filename))
      tcc_note("%i:shadowed declaration is here", where->line);
    else
      tcc_note("shadowed declaration is at %s:%d", where->file, where->line);
  }
}

/* -Wshadow for the parameters gen_function just bound (local_stack down to
 * the marker it pushed): a parameter can only hide a file-scope name */
void check_shadow_params(Sym *func)
{
  Sym *q;
  shadow_params_top = local_stack;
  for (q = local_stack; q && q->v != SYM_FIELD; q = q->prev)
    ;
  shadow_params_bottom = q;
  if (!(tcc_state->warn_shadow & WARN_ON) && !tcc_diag_snaps_on(warn_shadow))
    return;
  /* in the order they were written, each at its own line */
  Sym *small[16], **ps = small;
  int n = 0, i;
  for (q = local_stack; q && q != shadow_params_bottom; q = q->prev)
    n++;
  if (n > 16)
    ps = tcc_malloc(n * sizeof *ps);
  for (i = n, q = local_stack; q && q != shadow_params_bottom; q = q->prev)
    ps[--i] = q;
  for (i = 0; i < n; i++)
  {
    int line = func ? unused_param_decl_line(func, ps[i]->v) : 0;
    struct shadow_place *where = (struct shadow_place *)shadow_place_of(ps[i]);
    if (where && line)
      where->line = line; /* a local hiding it names this line too */
    /* a parameter a system header's macro named is quiet, as a declaration */
    if (func && !tcc_state->warn_system_headers && unused_param_decl_sys(func, ps[i]->v))
      continue;
    check_shadow_at(ps[i], line);
  }
  if (ps != small)
    tcc_free(ps);
}

ST_FUNC Sym *sym_push(int v, CType *type, int r, tcc_size_t c)
{
  Sym *s, **ps;
  TokenSym *ts;
  int vreg = -1;
  /* register local variable at IR code generator, get Vreg number */
  int valmask = r & VT_VALMASK;

  if (r & VT_PARAM)
  {
    /* Create PARAM vreg for ALL parameters, including stack-passed ones */
    vreg = tcc_ir_get_vreg_param(tcc_state->ir);
    if (vreg >= 0)
    {
      IRLiveInterval *iv = tcc_ir_vreg_live_interval(tcc_state->ir, vreg);
      if (iv)
      {
        iv->is_volatile = (type->t & VT_VOLATILE) != 0;
        if (iv->is_volatile)
          tcc_state->ir->func_has_volatile_local = 1;
        iv->is_struct = (type->t & VT_BTYPE) == VT_STRUCT;
      }
    }
    /* For stack-passed params (VT_LOCAL), c is the stack offset;
     * for register params, c is the parameter index */
    tcc_ir_assign_physical_register(tcc_state->ir, vreg, c, -1, -1);
    /* Store original parameter offset for prolog code generation */
    tcc_ir_set_original_offset(tcc_state->ir, vreg, c);
    /* Mark float/double parameters */
    if (is_float(type->t))
    {
      int is_double = (type->t & VT_BTYPE) == VT_DOUBLE || (type->t & VT_BTYPE) == VT_LDOUBLE;
      tcc_ir_set_float_type(tcc_state->ir, vreg, 1, is_double);
    }
    /* Mark complex parameters - needs register pairs (an x87 long double:
     * 16 bytes in memory, the same storage) */
    if ((type->t & VT_COMPLEX) || TYPE_IS_X87_LDOUBLE(type->t))
      tcc_ir_vreg_type_set_complex(tcc_state->ir, vreg);
    /* Mark long long parameters (and LP64 pointers: a parameter only a nested
     * function reads has no 64-bit use here to widen it, and got a 4-byte
     * home) */
    if ((type->t & VT_BTYPE) == VT_LLONG || (PTR_SIZE == 8 && (type->t & VT_BTYPE) == VT_PTR))
    {
      tcc_ir_set_llong_type(tcc_state->ir, vreg);
    }
  }
  else
  {
    /* VT_LLOCAL (an over-aligned object, gen/init/alloc.c) is memory only */
    if (valmask == VT_LOCAL && (r & VT_LVAL) && ((type->t & VT_BTYPE) != VT_STRUCT) &&
        !(type->t & (VT_ARRAY | VT_VLA | VT_COMPLEX)) && !TYPE_IS_X87_LDOUBLE(type->t))
    {
      vreg = tcc_ir_get_vreg_var(tcc_state->ir);
      /* Set the variable's stack offset so LEA operations can find it */
      if (vreg >= 0)
      {
        IRLiveInterval *iv = tcc_ir_vreg_live_interval(tcc_state->ir, vreg);
        tcc_ir_assign_physical_register(tcc_state->ir, vreg, c, -1, -1);
        tcc_ir_set_original_offset(tcc_state->ir, vreg, c);
        if (iv)
        {
          iv->is_volatile = (type->t & VT_VOLATILE) != 0;
          if (iv->is_volatile)
            tcc_state->ir->func_has_volatile_local = 1;
        }
      }
      /* Mark float/double variables */
      if (is_float(type->t))
      {
        int is_double = (type->t & VT_BTYPE) == VT_DOUBLE || (type->t & VT_BTYPE) == VT_LDOUBLE;
        tcc_ir_set_float_type(tcc_state->ir, vreg, 1, is_double);
      }
      /* Mark complex variables - needs register pairs */
      if (type->t & VT_COMPLEX)
      {
        tcc_ir_vreg_type_set_complex(tcc_state->ir, vreg);
      }
      /* Mark long long variables (and LP64 pointers) */
      if ((type->t & VT_BTYPE) == VT_LLONG || (PTR_SIZE == 8 && (type->t & VT_BTYPE) == VT_PTR))
      {
        tcc_ir_set_llong_type(tcc_state->ir, vreg);
      }
    }
  }
  // }
  // r &= ~VT_PARAM;

  if (local_stack)
    ps = &local_stack;
  else
    ps = &global_stack;
  s = sym_push2(ps, v, type->t, c);
  s->type.ref = type->ref;
  s->r = r;
  s->vreg = vreg;
  /* -Wlifetime follows pointer locals and parameters through the raw IR,
     and the maybe members of local structs and arrays of them (no vreg);
     other arrays only for their names */
  if ((vreg >= 0 || (type->t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT || (type->t & VT_ARRAY)) && tcc_state->ir &&
      tcc_state->ir->lt_on)
    tcc_ir_lt_add_var(tcc_state->ir, vreg, s);
  /* -Wtainted-format: the frame's objects (arrays, structs, locals whose
     address is taken), each its own memory */
  if (vreg < 0 && local_stack && (r & VT_VALMASK) == VT_LOCAL && tcc_state->ir && tcc_state->ir->taint_on)
    tcc_ir_taint_add_local(tcc_state->ir, s);
  /* -Warray-bounds=2: the frame's objects, for the accesses through pointers
     to them; -Wuse-after-free: the pointer variables' names */
  if (((local_stack && (r & VT_VALMASK) == VT_LOCAL) || (r & VT_PARAM)) && tcc_state->ir &&
      (tcc_state->ir->ab_on || tcc_state->ir->ab_uaf))
    tcc_ir_ab_add_local(tcc_state->ir, s);
  /* -Wdangling-pointer names the pointer variables it follows */
  if (vreg >= 0 && (type->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && tcc_state->ir && tcc_ir_dp_wanted())
    tcc_ir_dp_add_name(tcc_state->ir, vreg, s);
  /* ... and the arrays and structs a pointer may still point into after
     their block */
  else if (vreg < 0 && local_stack && (r & VT_VALMASK) == VT_LOCAL &&
           ((type->t & VT_ARRAY) || (type->t & VT_BTYPE) == VT_STRUCT) && tcc_state->ir && tcc_ir_dp_wanted())
    tcc_ir_dp_add_frame_name(tcc_state->ir, s);
  /* don't record fields or anonymous symbols */
  /* XXX: simplify */
  if (!(v & SYM_FIELD) && (v & ~SYM_STRUCT) < SYM_FIRST_ANOM)
  {
    /* record symbol in token array (materialize a lazy builtin slot if the
       symbol's name is a builtin token referenced by fixed id) */
    ts = tok_ensure(v & ~SYM_STRUCT);
    if (v & SYM_STRUCT)
      ps = &tok_head_slot(&tag_heads, v & ~SYM_STRUCT, 1)->head;
    else
    {
      /* A builtin prototype of this name goes underneath, as if declared
         at the start of the translation unit. */
      TCC_PREDEF_PROTOS_FLUSH();
      if (SYM_IS_PARKED(ts->sym_identifier))
        sym_unpark(ts); /* it goes underneath too */
      ps = &ts->sym_identifier;
    }
    s->prev_tok = *ps;
    *ps = s;
    s->sym_scope = local_scope;
    /* yasc modules: which #include of the main file declared it (module.c) */
    if (tcc_state->yasc_module && !local_stack && !local_scope)
      yasc_note_global(v);
    if (s->prev_tok && sym_scope(s->prev_tok) == s->sym_scope)
      tcc_error("redeclaration of '%s'", get_tok_str(v & ~SYM_STRUCT, NULL));
    if (tcc_state->warn_shadow & WARN_ON)
      shadow_record(s);
  }
  return s;
}

/* push a global identifier */
ST_FUNC Sym *global_identifier_push(int v, int t, int c)
{
  Sym *s, **ps;
  s = sym_push2(&global_stack, v, t, c);
  s->r = VT_CONST | VT_SYM;
  /* don't record anonymous symbol */
  if (v < SYM_FIRST_ANOM)
  {
    TokenSym *ts = tok_ensure(v);
    TCC_PREDEF_PROTOS_FLUSH(); /* see sym_push */
    if (SYM_IS_PARKED(ts->sym_identifier))
      sym_unpark(ts);
    ps = &ts->sym_identifier;
    /* modify the top most local identifier, so that sym_identifier will
       point to 's' when popped; happens when called from inline asm */
    while (*ps != NULL && (*ps)->sym_scope)
      ps = &(*ps)->prev_tok;
    s->prev_tok = *ps;
    *ps = s;
    if (tcc_state->yasc_module)
      yasc_note_global(v);
    if (tcc_state->warn_shadow & WARN_ON)
      shadow_record(s);
  }
  return s;
}

/* pop symbols until top reaches 'b'.  If KEEP is non-zero don't really
   pop them yet from the list, but do remove them from the token array.  */
ST_FUNC void sym_pop(Sym **ptop, Sym *b, int keep)
{
  Sym *s, *ss;
  int v;

  s = *ptop;
  while (s != b)
  {
    ss = s->prev;
    v = s->v;
    /* -Wunused-*: a local or parameter whose scope ends here */
    if (!keep && ptop == &local_stack && (s->ymod & SYM_UNUSED_TRACK))
      unused_sym_popped(s);
    /* A block-scope `extern` is a copy of the object's Sym: what was done
       through it happened to the object, whose Sym the optimizers read */
    if (ptop == &local_stack && (s->r & VT_SYM) && !(v & (SYM_FIELD | SYM_STRUCT)) &&
        (s->a.addrtaken || s->a.possibly_written))
    {
      Sym *object = canonical_global_sym(s);
      object->a.addrtaken |= s->a.addrtaken;
      object->a.possibly_written |= s->a.possibly_written;
    }
    /* remove symbol in token array */
    /* XXX: simplify */
    if (!(v & SYM_FIELD) && (v & ~SYM_STRUCT) < SYM_FIRST_ANOM)
    {
      if (v & SYM_STRUCT)
        sym_set_tag_head(v & ~SYM_STRUCT, s->prev_tok);
      else
        table_ident[v - TOK_IDENT]->sym_identifier = s->prev_tok;
    }
    /* Don't free symbols that have been exported to ELF (sym->c != 0)
       as they may still be referenced by IR instructions */
    /* In IR mode the backend may still need Sym pointers (notably for
     * VT_SYM address materialization and relocations). Block-scope extern
     * declarations create temporary Sym copies that can be referenced by IR
     * after the scope ends; freeing them here can lead to missing relocations
     * and loads/stores from address 0 at runtime.
     */
    if (!keep && s->c == 0 && !(tcc_state->ir && (s->r & VT_SYM)) && !gen_function_depth)
      sym_free(s);
    else if (!keep && s->c == 0 && !(tcc_state->ir && (s->r & VT_SYM)))
    {
      /* Inside gen_function the backend runs after the body's scopes close
       * and still reads their Syms through the IR -- inline asm's saved
       * operands (svalue_to_iroperand reads sym->type), operand types naming
       * a block-scope struct or function type.  Freed here, a later scope of
       * the same function got the Sym back with another type (ASan with
       * SYM_DEBUG: 41 IR tests).  It goes with the function's outlived
       * locals instead -- also what keeps the types a nested function's
       * captures copied (captured_types) alive until compile_nested_functions
       * (bug_nested_captured_fnptr_type). */
      sym_free_facts(s);
      dynarray_add(&outlived_locals, &nb_outlived_locals, s);
    }
    else if (!keep)
    {
      /* The Sym outlives its scope (a local's c is its frame offset); its
       * facts do not, and nothing frees them later. */
      sym_free_facts(s);
      /* A local variable is still read by the backend, which generates the
       * function after its scopes close -- but by nothing once the function
       * is done.  Kept until then, they were 125k of the 136k Syms alive at
       * the end of Zig's 12.7 MB kernel.c (9 MB of a 38 MB peak). */
      int vr = s->r & VT_VALMASK;
      if (!(v & (SYM_FIELD | SYM_STRUCT)) && !(s->r & VT_SYM) && (vr == VT_LOCAL || vr == VT_LLOCAL))
        dynarray_add(&outlived_locals, &nb_outlived_locals, s);
    }
    s = ss;
  }
  if (!keep)
    *ptop = b;
}

/* label lookup */
ST_FUNC Sym *label_find(int v)
{
  return sym_label_head(v);
}

ST_FUNC Sym *label_push(Sym **ptop, int v, int flags)
{
  Sym *s, **ps;
  s = sym_push2(ptop, v, VT_STATIC, 0);
  s->r = flags;
  s->jnext = -1; /* Initialize to -1 so we know if there's an actual forward goto */
  if (flags == LABEL_FORWARD && file)
    s->vreg = file->line_num;
  ps = &tok_head_slot(&label_heads, v, 1)->head;
  if (ptop == &global_label_stack)
  {
    /* modify the top most local identifier, so that
       sym_identifier will point to 's' when popped */
    while (*ps != NULL)
      ps = &(*ps)->prev_tok;
  }
  s->prev_tok = *ps;
  *ps = s;
  return s;
}

/* Discard labels pushed onto *ptop since slast without emitting errors,
   warnings, or ELF symbols (used when unwinding a throw-away parse). */
ST_FUNC void label_discard(Sym **ptop, Sym *slast)
{
  Sym *s, *prev;
  for (s = *ptop; s != slast; s = prev)
  {
    TokHead *th = tok_head_slot(&label_heads, s->v, 0);
    prev = s->prev;
    if (th)
    {
      Sym **ps = &th->head;
      while (*ps && *ps != s)
        ps = &(*ps)->prev_tok;
      if (*ps == s)
        *ps = s->prev_tok;
    }
    sym_free(s);
  }
  *ptop = slast;
}

/* pop labels until element last is reached. Look if any labels are
   undefined. Define symbols if '&&label' was used. */
ST_FUNC void label_pop(Sym **ptop, Sym *slast, int keep)
{
  Sym *s, *s1;
  for (s = *ptop; s != slast; s = s1)
  {
    s1 = s->prev;
    if (s->ymod & SYM_UNUSED_TRACK)
      unused_label_popped(s);
    int addr_taken =
        (s->c == -3 || s->c > 0 || s->a.addrtaken); /* Remember if address was taken before modifying s->c */
    if (s->r == LABEL_DECLARED)
    {
      tcc_warning_once(warn_all, "label '%s' declared but not used", get_tok_str(s->v, NULL));
    }
    else if (s->r == LABEL_FORWARD)
    {
      if (s->vreg > 0 && file)
      {
        int saved_line = file->line_num;
        file->line_num = s->vreg;
        tcc_error("label '%s' used but not defined", get_tok_str(s->v, NULL));
        file->line_num = saved_line;
      }
      else
        tcc_error("label '%s' used but not defined", get_tok_str(s->v, NULL));
    }
    else
    {
      if (s->c)
      {
        /* In IR mode, label_pop for local labels runs at scope exit BEFORE
           codegen, so orig_ir_to_code_mapping is NULL.  Defer resolution of
           addr-taken labels by moving them to global_label_stack, which is
           popped AFTER codegen when the mapping is available. */
        if (addr_taken && tcc_state->ir && !tcc_state->ir->orig_ir_to_code_mapping && ptop != &global_label_stack &&
            !tcc_state->check_only) /* a checked-only body has no codegen to wait for */
        {
          /* Unlink from table_ident now (function scope is ending) */
          if (s->r != LABEL_GONE)
            sym_set_label_head(s->v, s->prev_tok);
          s->r = LABEL_GONE;
          /* A statement expression keeps its labels on the stack for the
             enclosing block, whose pop moves them: moved twice, the chain
             points at itself. */
          if (keep)
            continue;
          /* Create ELF symbol NOW with placeholder value (0) so that
             relocations emitted during codegen reference a valid symbol.
             Use put_extern_sym2 directly to bypass nocode_wanted check.
             After codegen the global label_pop will UPDATE this symbol
             with the correct code offset via orig_ir_to_code_mapping. */
          if (s->c == -3)
            s->c = 0; /* Reset marker so put_extern_sym2 creates new symbol */
          put_extern_sym2(s, cur_text_section->sh_num, 0, 1, 1);
          /* Push onto global_label_stack for deferred value update.
             s->c is now a valid ELF symbol index (> 0). */
          s->prev = global_label_stack;
          global_label_stack = s;
          continue;
        }

        /* Define corresponding symbol for &&label.
           In IR mode, the label position is recorded as an IR instruction index
           (s->jind) BEFORE DCE/IR compaction, so we must translate it using the
           original-index mapping.
           Also set the Thumb bit (TCC_FUNC_ADDR_BIAS) so computed goto stays in Thumb state.

           Note: s->c can be:
           - -3: LABEL_ADDR_TAKEN marker, need to reset to 0 for put_extern_sym to create symbol
           - > 0: valid ELF symbol index, put_extern_sym will UPDATE the existing symbol */
        if (s->c == -3)
          s->c = 0; /* Reset marker so put_extern_sym creates new symbol */

        TCCIRState *lir = tcc_state->ir;
        int label_at = -1; /* current index of the labelled position */
        if (lir && lir->ir_to_code_mapping && s->jind >= 0)
        {
          label_at = tcc_ir_label_insn(lir, s->jind);
          if (label_at >= lir->ir_to_code_mapping_size)
            label_at = -1;
        }
        if (label_at >= 0)
        {
          /* Where the label was carried through the passes, which is also
           * where the CFG puts an asm goto's edge: not the instruction it was
           * defined on, which a pass may have put a def in front of (the def
           * belongs to the label's block), or deleted -- and the next original
           * index need not be the next instruction any more (an unrolled
           * loop's copies carry fresh ones, so it skipped the whole body). */
          put_extern_sym(s, cur_text_section, lir->ir_to_code_mapping[label_at] + TCC_FUNC_ADDR_BIAS, 1);
        }
        else if (tcc_state->ir && tcc_state->ir->orig_ir_to_code_mapping && s->jind >= 0 &&
            s->jind < tcc_state->ir->orig_ir_to_code_mapping_size)
        {
          uint32_t off = tcc_state->ir->orig_ir_to_code_mapping[s->jind];
          /* If the instruction at jind was deleted by DSE/optimization, find the next
             valid mapping. The sentinel value 0xFFFFFFFF indicates no instruction. */
          if (off == 0xFFFFFFFF)
          {
            for (int idx = s->jind + 1; idx < tcc_state->ir->orig_ir_to_code_mapping_size; idx++)
            {
              if (tcc_state->ir->orig_ir_to_code_mapping[idx] != 0xFFFFFFFF)
              {
                off = tcc_state->ir->orig_ir_to_code_mapping[idx];
                break;
              }
            }
          }
          put_extern_sym(s, cur_text_section, off + TCC_FUNC_ADDR_BIAS, 1);
        }
        else if (tcc_state->ir && tcc_state->ir->ir_to_code_mapping && s->jind >= 0 &&
                 s->jind < tcc_state->ir->ir_to_code_mapping_size)
        {
          /* Backward-compatible fallback for older IR mapping */
          uint32_t off = tcc_state->ir->ir_to_code_mapping[s->jind];
          put_extern_sym(s, cur_text_section, off + TCC_FUNC_ADDR_BIAS, 1);
        }
        else
        {
          /* Fallback for non-IR codegen */
          put_extern_sym(s, cur_text_section, s->jnext, 1);
        }
      }
    }
    /* remove label */
    if (s->r != LABEL_GONE)
      sym_set_label_head(s->v, s->prev_tok);
    /* Don't free local label symbols whose address was taken (&&label) until
       after IR codegen, as the IR instructions still reference them. The symbol
       will be freed later with global labels after code generation. */
    if (!keep && !addr_taken)
      sym_free(s);
    else
      s->r = LABEL_GONE;
  }
  if (!keep)
    *ptop = slast;
}
