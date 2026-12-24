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

/* nested.c -- Nested functions: trampolines, capture prescan and compilation.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"
#include "memory/vector.h"

/* gen_function lives in source/backend/generators/function.c */

/* Find NestedFunc by function symbol */
static NestedFunc *find_nested_func_by_sym(Sym *sym)
{
  for (int i = 0; i < tcc_state->nb_nested_funcs; i++)
  {
    if (tcc_state->nested_funcs[i]->sym == sym)
      return tcc_state->nested_funcs[i];
  }
  return NULL;
}

/* The static chain a reference from the function being compiled hands
 * `callee`: 0 = this frame's top (the callee is our child, or we are not a
 * nested function), k >= 1 = our incoming chain walked up k - 1 frames (1: a
 * sibling, 2: a sibling of our parent, ...). */
int nested_chain_level(const NestedFunc *callee)
{
  const NestedFunc *cur = tcc_state->current_nested_func;
  if (!cur || !callee || callee->parent_nf == cur)
    return 0;
  int callee_level = 0, cur_level = 0;
  for (const NestedFunc *p = callee; p; p = p->parent_nf)
    callee_level++;
  for (const NestedFunc *p = cur; p; p = p->parent_nf)
    cur_level++;
  return cur_level >= callee_level ? cur_level - callee_level + 1 : 0;
}

/* A call of `fs` the function being compiled emits.  For a nested callee it
 * counts the call in nb_real_calls (gen_function must know a real call
 * survives) and returns the SET_CHAIN level, or -1 when none is needed: not
 * nested.  A sibling (level 1) takes our incoming chain: on ARM it travels in
 * IP, so it is set like any other (x86_64 keeps it in the register). */
int nested_call_begin(Sym *fs, NestedFunc **nf_out)
{
  NestedFunc *nf = NULL;
  int level = -1;
  if (tcc_state->ir && fs && fs->a.nested_func)
  {
    nf = find_nested_func_by_sym(fs);
    if (nf)
      nf->nb_real_calls++;
    level = nested_chain_level(nf);
#ifdef TCC_TARGET_X86_64
    /* a sibling's chain is our own, already in the register */
    if (level == 1)
      level = -1;
#endif
  }
  if (nf_out)
    *nf_out = nf;
  return level;
}

/* SET_CHAIN for the call being emitted: R10 = the chain at `level`
 * (nested_call_begin); level < 0: no chain to set. */
void nested_emit_set_chain(int level)
{
  if (level < 0 || !tcc_state->ir)
    return;
  SValue src;
  svalue_init(&src);
  src.type.t = VT_INT;
  src.r = VT_CONST;
  src.c.i = level;
  src.vr = -1;
  tcc_ir_put(tcc_state->ir, TCCIR_OP_SET_CHAIN, &src, NULL, NULL);
}

/* The address of a nested function: a trampoline that loads the static chain
 * and branches to it, written into a block of this frame (16 bytes; 24 on
 * x86_64) when the
 * address is taken (TCCIR_OP_INIT_CHAIN_SLOT), so each activation of a
 * recursive or re-entered parent hands out its own frame.  vtop, the nested
 * function's symbol, becomes the trampoline's address, which lives as long as
 * this activation. */
void setup_nested_func_trampoline(Sym *s)
{
  NestedFunc *nf = find_nested_func_by_sym(s);
  /* A body parsed for its diagnostics only (check_only) has no code. */
  if (!nf || tcc_state->check_only)
    return;

  nf->trampoline_needed = 1;
  if (!tcc_state->ir || NOEVAL_WANTED)
    return;

#ifdef TCC_TARGET_X86_64
  loc = (loc - 24) & -8; /* movabs r10; movabs r11; jmp *r11 (x86_64-gen.c) */
#else
  loc = (loc - 16) & -4;
#endif
  tcc_state->nested_tramp_floor = loc;
  SValue target, packed, dest;
  svalue_init(&target);
  svalue_init(&packed);
  svalue_init(&dest);
  target.type.t = VT_FUNC;
  target.r = VT_CONST | VT_SYM;
  target.sym = nf->sym;
  target.vr = -1;
  packed.type.t = VT_LLONG;
  packed.r = VT_CONST;
  packed.c.i = (int64_t)loc * 256 + nested_chain_level(nf);
  packed.vr = -1;
  dest.type.t = VT_PTR;
  dest.r = 0;
  dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
  tcc_ir_put(tcc_state->ir, TCCIR_OP_INIT_CHAIN_SLOT, &target, &packed, &dest);

  vtop->r = 0;
  vtop->vr = dest.vr;
  vtop->sym = NULL;
  vtop->c.i = 0;
}

/* Saved state for parent function when compiling nested functions */
typedef struct
{
  TCCIRState *ir;
  int loc;
  int ind;
  int rsym;
  int func_ind;
  int func_align_pad;
  const char *funcname;
  CType func_vt;
  int func_var;
  int func_has_label_addr;
  int cur_scope;
  int root_scope;
  int loop_scope;
  Sym *local_stack;
  Sym *local_label_stack;
  Sym *global_label_stack;
  unsigned nocode_wanted;
  int local_scope_level;
  int nb_temp_local_vars;
  /* Use mangled names to avoid macro conflicts */
  Section *sec_text;
  struct switch_t *sec_switch;
  /* Temp local vars array */
  struct temp_local_variable tmp_vars[MAX_TEMP_LOCAL_VARIABLE_NUMBER];
} ParentSavedState;

/* The stand-in Syms tok_identifier makes for each reference to a captured
 * variable sit on no scope stack, so no sym_pop frees the facts a store
 * records on them.  Chained through prev (unused off a stack) and dropped once
 * the body is compiled; the Syms stay, IR may still point at them. */
static Sym *captured_var_syms;

void nested_track_captured_sym(Sym *s)
{
  s->prev = captured_var_syms;
  captured_var_syms = s;
}

static void free_captured_sym_facts(void)
{
  for (Sym *s = captured_var_syms; s; s = s->prev)
    sym_free_facts(s);
  captured_var_syms = NULL;
}

/* ---- the names of GNU nested functions ----
 * A nested function's Sym lives on global_stack (it is a function of the TU)
 * but its name binds like a block-scope declaration: nested_define links it
 * at the head of its chain, and the end of the defining block unlinks it
 * (nested_scope_end).  While linked it carries a nonzero sym_scope, so
 * global_identifier_push and external_sym pass over it as over any other
 * block-scope binding.  A body compiled after its parent binds the nested
 * functions its definition saw (def_vis), linked again for that compile. */
typedef struct NestedLink
{
  Sym *s;
  int level; /* local_scope of the defining block; 0: linked for a compile */
} NestedLink;
static vector(NestedLink) nested_links;

/* A block-scope function prototype: a nested function of that name defined
 * later in the same block is its `auto` forward declaration (without `auto`
 * GNU C rejects the definition), and the nested functions defined since the
 * prototype bind to it. */
typedef struct NestedProto
{
  int v;
  int level;    /* local_scope of the block */
  int first_nf; /* tcc_state->nb_nested_funcs at the prototype */
} NestedProto;
static vector(NestedProto) nested_protos;

/* A block-scope `auto` prototype makes its nested function up front (the Sym,
 * the NestedFunc), so a use before the definition passes the static chain;
 * the definition in that block adopts it. */
typedef struct NestedAuto
{
  NestedFunc *nf;
  int level; /* local_scope of the block */
} NestedAuto;
static vector(NestedAuto) nested_autos;

static void nested_link(Sym *s, int level)
{
  TokenSym *ts = tok_ensure(s->v);
  TCC_PREDEF_PROTOS_FLUSH();
  if (SYM_IS_PARKED(ts->sym_identifier))
    sym_unpark(ts);
  s->prev_tok = ts->sym_identifier;
  ts->sym_identifier = s;
  /* Bound for a compile: below every scope of the body (a parameter may
   * take the name), yet not file scope. */
  s->sym_scope = level > 0 ? level : -1;
  vector_push_back(&nested_links, ((NestedLink){s, level}));
}

static void nested_unlink(Sym *s)
{
  Sym **pp = &table_ident[s->v - TOK_IDENT]->sym_identifier;
  while (*pp && *pp != s && !SYM_IS_PARKED(*pp))
    pp = &(*pp)->prev_tok;
  if (*pp == s)
    *pp = s->prev_tok;
  s->prev_tok = NULL;
  s->sym_scope = 0;
}

static void nested_unlink_to(size_t mark)
{
  while (nested_links.size > mark)
    nested_unlink(nested_links.data[--nested_links.size].s);
}

static int nested_linked_since(size_t mark, Sym *s)
{
  for (size_t i = mark; i < nested_links.size; i++)
    if (nested_links.data[i].s == s)
      return 1;
  return 0;
}

static NestedFunc *nested_func_index_of(Sym *s, int from)
{
  for (int i = from; i < tcc_state->nb_nested_funcs; i++)
    if (tcc_state->nested_funcs[i]->sym == s)
      return tcc_state->nested_funcs[i];
  return NULL;
}

void nested_define(NestedFunc *nf)
{
  Sym *s = nf->sym;
  if (!nested_linked_since(0, s)) /* an `auto` prototype linked it */
    nested_link(s, local_scope);
  for (size_t i = 0; i < nested_protos.size; i++)
  {
    NestedProto p = nested_protos.data[i];
    if (p.v != s->v || p.level != local_scope)
      continue;
    for (int j = p.first_nf; j < tcc_state->nb_nested_funcs; j++)
    {
      NestedFunc *o = tcc_state->nested_funcs[j];
      int k;
      if (o == nf || o->compiled)
        continue;
      for (k = 0; k < o->nb_def_vis; k++)
        if (o->def_vis[k]->v == s->v)
          break;
      if (k == o->nb_def_vis)
        dynarray_add(&o->def_vis, &o->nb_def_vis, s);
      else if (!nested_func_index_of(o->def_vis[k], p.first_nf))
        o->def_vis[k] = s; /* the prototype hid an outer one */
    }
  }
  for (size_t i = 0; i < nested_links.size; i++)
    dynarray_add(&nf->def_vis, &nf->nb_def_vis, nested_links.data[i].s);
}

void nested_note_block_proto(int v)
{
  vector_push_back(&nested_protos, ((NestedProto){v, local_scope, tcc_state->nb_nested_funcs}));
}

void nested_auto_declare(NestedFunc *nf)
{
  nested_link(nf->sym, local_scope);
  vector_push_back(&nested_autos, ((NestedAuto){nf, local_scope}));
}

/* The nested function an `auto` prototype of V in this block declared and
 * nothing defined yet, or NULL. */
NestedFunc *nested_auto_find(int v)
{
  for (size_t i = 0; i < nested_autos.size; i++)
    if (nested_autos.data[i].level == local_scope && nested_autos.data[i].nf->sym->v == v)
      return nested_autos.data[i].nf;
  return NULL;
}

void nested_auto_defined(NestedFunc *nf)
{
  for (size_t i = 0; i < nested_autos.size; i++)
    if (nested_autos.data[i].nf == nf)
    {
      memmove(&nested_autos.data[i], &nested_autos.data[i + 1], (nested_autos.size - i - 1) * sizeof(NestedAuto));
      nested_autos.size--;
      return;
    }
}

/* The end of a block: each `auto` prototype in it has its definition. */
void nested_auto_check(int level)
{
  for (size_t i = 0; i < nested_autos.size; i++)
    if (nested_autos.data[i].level >= level)
      tcc_error("nested function '%s' declared but never defined", get_tok_str(nested_autos.data[i].nf->sym->v, NULL));
}

void nested_scope_end(int level)
{
  while (nested_links.size && nested_links.data[nested_links.size - 1].level >= level &&
         nested_links.data[nested_links.size - 1].level > 0)
    nested_unlink(nested_links.data[--nested_links.size].s);
  while (nested_protos.size && nested_protos.data[nested_protos.size - 1].level >= level)
    nested_protos.size--;
  while (nested_autos.size && nested_autos.data[nested_autos.size - 1].level >= level)
    nested_autos.size--;
}

/* A function at file scope starts with no nested function bound. */
void nested_names_reset(void)
{
  nested_unlink_to(0);
  nested_protos.size = 0;
  nested_autos.size = 0;
}

void nested_names_free(void)
{
  vector_cleanup(&nested_links);
  vector_cleanup(&nested_protos);
  vector_cleanup(&nested_autos);
}

/* Room for one more entry in a NestedFunc table of n entries and capacity
 * *cap: the new capacity for its arrays, or 0 when they have room. */
static int nested_table_grow(int n, int *cap)
{
  if (n < *cap)
    return 0;
  *cap = *cap ? *cap * 2 : 8;
  return *cap;
}

#define NESTED_TABLE_RESIZE(arr, cap) ((arr) = tcc_realloc((arr), (size_t)(cap) * sizeof(*(arr))))

/* A new capture entry of nf, its fields to be filled: its index. */
int nested_capture_add(NestedFunc *nf)
{
  int cap = nested_table_grow(nf->nb_captured, &nf->cap_captured);
  if (cap)
  {
    NESTED_TABLE_RESIZE(nf->captured_offsets, cap);
    NESTED_TABLE_RESIZE(nf->captured_tokens, cap);
    NESTED_TABLE_RESIZE(nf->captured_vregs, cap);
    NESTED_TABLE_RESIZE(nf->captured_types, cap);
    NESTED_TABLE_RESIZE(nf->captured_size_of, cap);
    NESTED_TABLE_RESIZE(nf->captured_chain_depth, cap);
    NESTED_TABLE_RESIZE(nf->captured_overalign, cap);
  }
  nf->captured_overalign[nf->nb_captured] = 0;
  nf->captured_size_of[nf->nb_captured] = NULL;
  return nf->nb_captured++;
}

/* A parent's variably modified type named in the body: the run-time size of
   each VLA dimension lives in a slot of the declaring frame, read through the
   static chain like a captured variable (vla_size_slot). */
static void nested_capture_vla_sizes(NestedFunc *nf, const CType *type)
{
  while ((type->t & VT_BTYPE) == VT_PTR)
  {
    const Sym *ref = type->ref;
    if (type->t & VT_VLA)
    {
      NestedFunc *up = nf->parent_nf;
      int offset = ref->c, depth = 1, i, c;
      for (i = 0; i < nf->nb_captured; i++)
        if (nf->captured_size_of[i] == ref)
          break;
      if (i == nf->nb_captured)
      {
        for (i = 0; up && i < up->nb_captured; i++)
          if (up->captured_size_of[i] == ref)
          {
            offset = up->captured_offsets[i];
            depth = up->captured_chain_depth[i] + 1;
            up->needs_chain_save = 1;
            if (tcc_state->ir && tcc_state->ir->has_static_chain)
              tcc_state->ir->needs_chain_save = 1;
            break;
          }
        c = nested_capture_add(nf);
        nf->captured_vregs[c] = -1;
        nf->captured_offsets[c] = offset;
        nf->captured_tokens[c] = 0;
        nf->captured_types[c] = *vla_size_ctype();
        nf->captured_chain_depth[c] = depth;
        nf->captured_size_of[c] = ref;
      }
    }
    type = &ref->type;
  }
  if ((type->t & VT_BTYPE) == VT_STRUCT && struct_has_vla_member(type))
    for (Sym *m = sym_first(type->ref); m; m = m->next)
      nested_capture_vla_sizes(nf, &m->type);
}

/* The frame offset to read the size slot of VLA dimension `ref` at: its own
   c, or in a nested function the capture standing for the parent's. */
int vla_size_slot(const Sym *ref)
{
  const NestedFunc *nf = tcc_state->current_nested_func;
  if (nf && tcc_state->ir)
    for (int i = 0; i < nf->nb_captured && i < tcc_state->ir->captured_count; i++)
      if (nf->captured_size_of[i] == ref)
        return tcc_state->ir->captures[i].vbase;
  return ref->c;
}

void nested_parent_typedef_add(NestedFunc *nf, int v, const CType *type)
{
  int cap = nested_table_grow(nf->nb_parent_typedefs, &nf->cap_parent_typedefs);
  if (cap)
  {
    NESTED_TABLE_RESIZE(nf->parent_typedef_tokens, cap);
    NESTED_TABLE_RESIZE(nf->parent_typedef_types, cap);
  }
  nf->parent_typedef_tokens[nf->nb_parent_typedefs] = v;
  nf->parent_typedef_types[nf->nb_parent_typedefs] = *type;
  nf->nb_parent_typedefs++;
}

void nested_parent_enum_add(NestedFunc *nf, int v, const CType *type, long long val)
{
  int cap = nested_table_grow(nf->nb_parent_enums, &nf->cap_parent_enums);
  if (cap)
  {
    NESTED_TABLE_RESIZE(nf->parent_enum_tokens, cap);
    NESTED_TABLE_RESIZE(nf->parent_enum_types, cap);
    NESTED_TABLE_RESIZE(nf->parent_enum_vals, cap);
  }
  nf->parent_enum_tokens[nf->nb_parent_enums] = v;
  nf->parent_enum_types[nf->nb_parent_enums] = *type;
  nf->parent_enum_vals[nf->nb_parent_enums] = val;
  nf->nb_parent_enums++;
}

void nested_parent_static_add(NestedFunc *nf, Sym *s)
{
  int cap = nested_table_grow(nf->nb_parent_statics, &nf->cap_parent_statics);
  if (cap)
    NESTED_TABLE_RESIZE(nf->parent_static_syms, cap);
  nf->parent_static_syms[nf->nb_parent_statics++] = s;
}

void nested_parent_tag_add(NestedFunc *nf, Sym *tag)
{
  int cap = nested_table_grow(nf->nb_parent_struct_tags, &nf->cap_parent_struct_tags);
  if (cap)
    NESTED_TABLE_RESIZE(nf->parent_struct_tag_syms, cap);
  nf->parent_struct_tag_syms[nf->nb_parent_struct_tags++] = tag;
}

void nested_func_release(NestedFunc *nf)
{
  /* the parent's compile frees the body and clears it (gen_function); one
     still here is what an error that ended the parent left */
  if (nf->func_str)
    tok_str_free(nf->func_str);
  nf->func_str = NULL;
  tcc_free(nf->def_vis);
  nf->def_vis = NULL;
  nf->nb_def_vis = 0;
  tcc_free(nf->captured_offsets);
  tcc_free(nf->captured_tokens);
  tcc_free(nf->captured_vregs);
  tcc_free(nf->captured_types);
  tcc_free(nf->captured_size_of);
  tcc_free(nf->captured_chain_depth);
  tcc_free(nf->captured_overalign);
  nf->captured_overalign = NULL;
  nf->captured_offsets = nf->captured_tokens = nf->captured_vregs = nf->captured_chain_depth = NULL;
  nf->captured_types = NULL;
  nf->captured_size_of = NULL;
  nf->nb_captured = nf->cap_captured = 0;
  tcc_free(nf->parent_typedef_tokens);
  tcc_free(nf->parent_typedef_types);
  nf->parent_typedef_tokens = NULL;
  nf->parent_typedef_types = NULL;
  nf->nb_parent_typedefs = nf->cap_parent_typedefs = 0;
  tcc_free(nf->parent_enum_tokens);
  tcc_free(nf->parent_enum_types);
  tcc_free(nf->parent_enum_vals);
  nf->parent_enum_tokens = NULL;
  nf->parent_enum_types = NULL;
  nf->parent_enum_vals = NULL;
  nf->nb_parent_enums = nf->cap_parent_enums = 0;
  tcc_free(nf->parent_static_syms);
  nf->parent_static_syms = NULL;
  nf->nb_parent_statics = nf->cap_parent_statics = 0;
  tcc_free(nf->parent_struct_tag_syms);
  nf->parent_struct_tag_syms = NULL;
  nf->nb_parent_struct_tags = nf->cap_parent_struct_tags = 0;
}

/* What compile_nested_functions binds for one body: the parent's labels,
 * typedefs, enumeration constants, statics and tags, and the nested
 * functions, as at the definition. */
typedef struct NestedEnv
{
  NestedFunc *nf;
  int live;
  size_t link_mark;
  Sym *storage; /* the typedef and enumeration constant copies */
  Sym **idents; /* owned, like static_prev and tag_prev (nested_env_leave) */
  int nb_idents;
  Sym **static_prev;
  Sym **tag_prev;
  int *static_scope; /* the parent's sym_scope of each, restored at unlink */
  int *tag_scope;
} NestedEnv;
static NestedEnv *nested_env; /* the body being compiled */

static void nested_ident_link(Sym *s)
{
  TokenSym *ts = table_ident[s->v - TOK_IDENT];
  if (SYM_IS_PARKED(ts->sym_identifier))
    sym_unpark(ts);
  s->prev_tok = ts->sym_identifier;
  ts->sym_identifier = s;
}

static void nested_env_enter(NestedEnv *e, NestedFunc *nf)
{
  memset(e, 0, sizeof(*e));
  e->nf = nf;
  e->live = 1;
  if (nf->nb_parent_typedefs + nf->nb_parent_enums)
    e->idents = tcc_malloc((size_t)(nf->nb_parent_typedefs + nf->nb_parent_enums) * sizeof(Sym *));
  if (nf->nb_parent_statics)
  {
    e->static_prev = tcc_malloc((size_t)nf->nb_parent_statics * sizeof(Sym *));
    e->static_scope = tcc_malloc((size_t)nf->nb_parent_statics * sizeof(int));
  }
  if (nf->nb_parent_struct_tags)
  {
    e->tag_prev = tcc_malloc((size_t)nf->nb_parent_struct_tags * sizeof(Sym *));
    e->tag_scope = tcc_malloc((size_t)nf->nb_parent_struct_tags * sizeof(int));
  }

  /* parent addr-taken labels, so &&label in the body finds them */
  for (int j = 0; j < nf->nb_addr_labels; j++)
  {
    Sym *lbl = nf->addr_label_syms[j];
    lbl->prev_tok = sym_label_head(lbl->v);
    sym_set_label_head(lbl->v, lbl);
  }

  /* the nested functions the definition saw, below the parent's names */
  e->link_mark = nested_links.size;
  for (int j = 0; j < nf->nb_def_vis; j++)
    if (!nested_linked_since(e->link_mark, nf->def_vis[j]))
      nested_link(nf->def_vis[j], 0);

  /* Typedefs and enumeration constants: copies on a stack of their own, so
   * gen_function's pop_local_syms does not free them. */
  for (int j = 0; j < nf->nb_parent_typedefs; j++)
  {
    int tv = nf->parent_typedef_tokens[j];
    Sym *ts_sym = sym_push2(&e->storage, tv, nf->parent_typedef_types[j].t, 0);
    ts_sym->type.ref = nf->parent_typedef_types[j].ref;
    ts_sym->sym_scope = 0;
    if ((unsigned)(tv - TOK_IDENT) < (unsigned)(tok_ident - TOK_IDENT))
    {
      nested_ident_link(ts_sym);
      e->idents[e->nb_idents++] = ts_sym;
    }
  }
  for (int j = 0; j < nf->nb_parent_enums; j++)
  {
    int ev = nf->parent_enum_tokens[j];
    Sym *es = sym_push2(&e->storage, ev, nf->parent_enum_types[j].t, 0);
    es->type.ref = nf->parent_enum_types[j].ref;
    es->r = VT_CONST;
    sym_set_enum_val(es, nf->parent_enum_vals[j]);
    if ((unsigned)(ev - TOK_IDENT) < (unsigned)(tok_ident - TOK_IDENT))
    {
      nested_ident_link(es);
      e->idents[e->nb_idents++] = es;
    }
  }

  /* Statics: the original Syms, which outlive their scope. */
  for (int j = 0; j < nf->nb_parent_statics; j++)
  {
    Sym *ss = nf->parent_static_syms[j];
    e->static_prev[j] = ss->prev_tok;
    e->static_scope[j] = ss->sym_scope;
    ss->sym_scope = -1; /* below every scope of the body: it may be shadowed */
    nested_ident_link(ss);
  }

  /* Tags: the original Syms (completed tags have c != 0, so sym_pop does not
   * free them). */
  for (int j = 0; j < nf->nb_parent_struct_tags; j++)
  {
    Sym *tag = nf->parent_struct_tag_syms[j];
    int tv = tag->v & ~SYM_STRUCT;
    e->tag_prev[j] = NULL;
    e->tag_scope[j] = tag->sym_scope;
    tag->sym_scope = -1;
    if ((unsigned)(tv - TOK_IDENT) < (unsigned)(tok_ident - TOK_IDENT))
    {
      e->tag_prev[j] = sym_tag_head(tv);
      tag->prev_tok = e->tag_prev[j];
      sym_set_tag_head(tv, tag);
    }
  }
}

/* The body is parsed: what enter bound stops binding (in reverse). */
static void nested_env_unlink(NestedEnv *e)
{
  NestedFunc *nf = e->nf;
  if (!e->live)
    return;
  e->live = 0;
  for (int j = nf->nb_parent_struct_tags - 1; j >= 0; j--)
  {
    Sym *tag = nf->parent_struct_tag_syms[j];
    int tv = tag->v & ~SYM_STRUCT;
    if ((unsigned)(tv - TOK_IDENT) < (unsigned)(tok_ident - TOK_IDENT) && sym_tag_head(tv) == tag)
      sym_set_tag_head(tv, e->tag_prev[j]);
    tag->sym_scope = e->tag_scope[j];
  }
  for (int j = nf->nb_parent_statics - 1; j >= 0; j--)
  {
    Sym *ss = nf->parent_static_syms[j];
    TokenSym *tsi = table_ident[ss->v - TOK_IDENT];
    if (tsi->sym_identifier == ss)
      tsi->sym_identifier = ss->prev_tok;
    ss->prev_tok = e->static_prev[j];
    ss->sym_scope = e->static_scope[j];
  }
  for (int j = e->nb_idents - 1; j >= 0; j--)
  {
    Sym *ts_sym = e->idents[j];
    TokenSym *tsi = table_ident[ts_sym->v - TOK_IDENT];
    if (tsi->sym_identifier == ts_sym)
      tsi->sym_identifier = ts_sym->prev_tok;
  }
  nested_unlink_to(e->link_mark);
  for (int j = nf->nb_addr_labels - 1; j >= 0; j--)
  {
    Sym *lbl = nf->addr_label_syms[j];
    if (sym_label_head(lbl->v) == lbl)
      sym_set_label_head(lbl->v, lbl->prev_tok);
  }
}

static void nested_env_leave(NestedEnv *e)
{
  nested_env_unlink(e);
  for (Sym *s = e->storage; s;)
  {
    Sym *next = s->prev;
    sym_free(s);
    s = next;
  }
  e->storage = NULL;
  tcc_free(e->idents);
  tcc_free(e->static_prev);
  tcc_free(e->tag_prev);
  tcc_free(e->static_scope);
  tcc_free(e->tag_scope);
  e->static_scope = e->tag_scope = NULL;
  e->idents = e->static_prev = e->tag_prev = NULL;
  e->nb_idents = 0;
}

/* A nested function defined in the body being compiled sees, besides the
 * body's own scope (the local_stack walk in decl), what that body sees of its
 * parent: the visible ones among the names nested_env_enter bound. */
void nested_record_inherited(NestedFunc *nf)
{
  NestedEnv *e = nested_env;
  if (!e || !e->live)
    return;
  for (int j = 0; j < e->nb_idents; j++)
  {
    Sym *s = e->idents[j];
    if (sym_find(s->v) != s)
      continue;
    if (IS_ENUM_VAL(s->type.t))
      nested_parent_enum_add(nf, s->v, &s->type, sym_enum_val(s));
    else
      nested_parent_typedef_add(nf, s->v, &s->type);
  }
  for (int j = 0; j < e->nf->nb_parent_statics; j++)
  {
    Sym *s = e->nf->parent_static_syms[j];
    if (sym_find(s->v) == s)
      nested_parent_static_add(nf, s);
  }
  for (int j = 0; j < e->nf->nb_parent_struct_tags; j++)
  {
    Sym *tag = e->nf->parent_struct_tag_syms[j];
    int tv = tag->v & ~SYM_STRUCT;
    if ((unsigned)(tv - TOK_IDENT) < (unsigned)(tok_ident - TOK_IDENT) && sym_tag_head(tv) == tag)
      nested_parent_tag_add(nf, tag);
  }
}

/* Compile all nested functions defined inside a parent function */
void compile_nested_functions(Sym *parent_sym)
{
  int nb_nested;
  ParentSavedState saved;

  (void)parent_sym; /* currently unused */

  /* Called at the end of a nested function's gen_function: that body is
   * parsed, and each body compiled from here binds its own names. */
  NestedEnv *saved_env = nested_env;
  if (nested_env)
    nested_env_unlink(nested_env);

  nb_nested = tcc_state->nb_nested_funcs;
  if (nb_nested == 0)
    return;

  /* Save debug state before nested function compilation */
  void *saved_debug_info, *saved_debug_root;
  tcc_debug_save_state(tcc_state, &saved_debug_info, &saved_debug_root);

  /* Save ALL parent global state */
  saved.ir = tcc_state->ir;
  NestedFunc *saved_current_nf = tcc_state->current_nested_func;
  saved.loc = loc;
  const int saved_tramp_floor = tcc_state->nested_tramp_floor;
  saved.ind = ind;
  saved.rsym = rsym;
  saved.func_ind = func_ind;
  saved.func_align_pad = func_align_pad;
  saved.funcname = funcname;
  saved.func_vt = func_vt;
  saved.func_var = func_var;
  saved.func_has_label_addr = func_has_label_addr;
  saved.cur_scope = (int)(intptr_t)cur_scope;
  saved.root_scope = (int)(intptr_t)root_scope;
  saved.loop_scope = (int)(intptr_t)loop_scope;
  saved.local_stack = local_stack;
  saved.local_label_stack = local_label_stack;
  saved.global_label_stack = global_label_stack;
  saved.nocode_wanted = nocode_wanted;
  saved.local_scope_level = local_scope;
  saved.nb_temp_local_vars = nb_temp_local_vars;
  saved.sec_text = cur_text_section;
  saved.sec_switch = cur_switch;
  memcpy(saved.tmp_vars, arr_temp_local_vars, sizeof(arr_temp_local_vars));

  /* Compile each nested function.
   * Reset compile_idx each time; the 'compiled' flag on each NestedFunc
   * prevents re-compilation when gen_function calls compile_nested_functions
   * recursively (for multi-level nesting). */
  int compile_idx = 0;
  while (compile_idx < tcc_state->nb_nested_funcs)
  {
    NestedFunc *nf = tcc_state->nested_funcs[compile_idx];

    /* Skip already-compiled functions (safety check) */
    if (nf->compiled)
    {
      compile_idx++;
      continue;
    }

    /* For nested function compilation, start with a fresh local_stack.
     * Captured variable resolution is handled in the identifier lookup code
     * (see tok_identifier in tccgen.c), which checks current_nested_func. */
    local_stack = NULL; /* Start fresh - captured vars handled specially */
    local_scope = 0;

    /* Track current nested function for static chain setup */
    tcc_state->current_nested_func = nf;

    /* Replay saved token stream (same as inline function expansion) */
    tccpp_setfile_replay(nf->filename);
    /* the replay owns the body from here: end_macro frees it, as does an
       error's unwind of the macro stack */
    TokenString *body = nf->func_str;
    nf->func_str = NULL;
    begin_macro_kept(body);
    next(); /* prime the first token - should be '{' */

    /* Set up text section for nested function (same as regular functions) */
    if (!cur_text_section)
      cur_text_section = text_section;

    /* Use the symbol that was already pushed during parsing */
    /* The symbol was pushed with VT_CONST to mark it as a function */

    /* Mark as compiled BEFORE gen_function to prevent recursive recompilation.
     * gen_function may discover inner nested functions (e.g., level2 inside level1)
     * and call compile_nested_functions recursively. If this function isn't marked,
     * the recursive call would try to compile it again (compile_idx is static). */
    nf->compiled = 1;

    /* Bind the parent's names the body sees, as at its definition. */
    NestedEnv env;
    nested_env_enter(&env, nf);
    nested_env = &env;

    gen_function(nf->sym);
    free_captured_sym_facts();

    nested_env_leave(&env);
    nested_env = saved_env;

    /* gen_function() resets cur_text_section=NULL and ind=0 for safety.
     * Restore them so the next nested function starts at the right offset
     * and compile_nested_functions can report the correct ind to the parent. */
    cur_text_section = saved.sec_text;
    ind = cur_text_section->data_offset;

    /* Clear current nested function */
    tcc_state->current_nested_func = NULL;

    end_macro();

    /* Continue to next nested function. If new ones were discovered during
     * compilation, they'll have indices > compile_idx, and we'll get to them
     * because compile_idx < nb_nested_funcs will still be true. */
    compile_idx++;
  }

  /* Restore ALL parent state */
  tcc_state->ir = saved.ir;
  tcc_state->current_nested_func = saved_current_nf;
  loc = saved.loc;
  tcc_state->nested_tramp_floor = saved_tramp_floor;
  /* NOTE: do NOT restore ind - nested func code is in .text and
     the parent's codegen will emit at the CURRENT ind (after nested funcs) */
  rsym = saved.rsym;
  func_ind = saved.func_ind;
  func_align_pad = saved.func_align_pad;
  funcname = saved.funcname;
  func_vt = saved.func_vt;
  func_var = saved.func_var;
  func_has_label_addr = saved.func_has_label_addr;
  cur_scope = (struct scope *)(intptr_t)saved.cur_scope;
  root_scope = (struct scope *)(intptr_t)saved.root_scope;
  loop_scope = (struct scope *)(intptr_t)saved.loop_scope;
  local_stack = saved.local_stack;
  local_label_stack = saved.local_label_stack;
  global_label_stack = saved.global_label_stack;
  nocode_wanted = saved.nocode_wanted;
  local_scope = saved.local_scope_level;
  nb_temp_local_vars = saved.nb_temp_local_vars;
  cur_text_section = saved.sec_text;
  cur_switch = saved.sec_switch;
  memcpy(arr_temp_local_vars, saved.tmp_vars, sizeof(arr_temp_local_vars));

  /* Restore debug state for parent function */
  tcc_debug_restore_state(tcc_state, saved_debug_info, saved_debug_root);

  /* Clear nested funcs list after compiling */
  tcc_state->nb_nested_funcs = 0;
}

/* Track which nested function is currently being prescanned.
 * This is needed for multi-level nesting to establish parent-child links. */
static NestedFunc *prescan_current_nf = NULL;

/* A nested function reaches a parent local through the static chain, so a
 * store to it never passes through vstore/gaddrof on the parent's
 * local_stack, and its body is compiled only after the parent's code.  A
 * captured variable may therefore be written behind its const_init
 * buffer's back.  Forget the buffer here, at definition time, before any
 * later parent statement can fold from the initializer bytes.  Any
 * capture, not just a write: a child may capture it read-only while a
 * grandchild writes it, and this prescan is the only point that still
 * sees the parent's local_stack. */
static void nested_forget_const_init(Sym *s)
{
  SymLocalFacts *f = sym_facts_peek(s);
  if (f && f->const_init_data && f->const_init_valid && !f->const_init_in_progress)
    f->const_init_valid = 0;
}

/* Pre-scan a nested function's token stream to identify captured parent variables.
 * This is called during parsing of the parent function, before the parent's block
 * generates IR, so that captured variables can be marked address-taken early.
 * If explicit_parent_nf is non-NULL, it is used as the parent (for nested funcs
 * discovered during gen_function). Otherwise, prescan_current_nf is used. */

/* Pre-scan a nested function's token stream to identify captured parent variables.
 * This is called during parsing of the parent function, before the parent's block
 * generates IR, so that captured variables can be marked address-taken early. */
void prescan_captured_vars(NestedFunc *nf, Sym *parent_local_stack, NestedFunc *explicit_parent_nf)
{
  /* If we're already inside a prescan (prescan_current_nf != NULL), this means
   * we discovered a nested function during another nested function's prescan.
   * Skip the prescan of this inner function - it will be handled later when
   * the outer function is compiled and its tokens are replayed. */
  if (prescan_current_nf != NULL)
  {
    /* Just set the parent link so we know the hierarchy */
    nf->parent_nf = prescan_current_nf;
    return;
  }

  /* Set parent_nf for multi-level nesting support.
   * If explicit_parent_nf is provided, use it (for nested funcs discovered
   * during gen_function). Otherwise, use prescan_current_nf (for nested funcs
   * discovered during prescan). */
  nf->parent_nf = explicit_parent_nf;

  /* Save and set current */
  NestedFunc *saved_current = prescan_current_nf;
  prescan_current_nf = nf;
  TokenString *tok_str = nf->func_str;

  if (!tok_str)
    return;

  /* Parameters shadow the parent's variables for the whole body.  Locals do
   * not: they are scoped, so a token is captured whenever it resolves in the
   * parent and the nested function's own scope rules pick its local where one
   * is visible (unary() tries sym_find before captured_tokens). */
  scoped_vector(int) shadowed_toks = {0};
  /* Parameter names shadow parent variables of the same name */
  {
    Sym *ref = nf->sym ? nf->sym->type.ref : NULL;
    if (ref)
    {
      for (Sym *param = sym_first(ref); param; param = param->next)
      {
        int pv = param->v & ~SYM_FIELD;
        if (pv >= TOK_IDENT)
          vector_push_back(&shadowed_toks, pv);
      }
    }
  }
  const int *p = tok_str_buf(tok_str);
  int prev_tok = 0; /* track previous token for goto detection */

  while (*p != TOK_EOF && *p != 0)
  {
    int t = *p++;

    /* Skip past token payload for multi-int tokens */
    switch (t)
    {
    case TOK_CINT:
    case TOK_CCHAR:
    case TOK_LCHAR:
    case TOK_CCHAR16:
    case TOK_LINENUM:
    case TOK_PACK_REPLAY:
    case TOK_CUINT:
    case TOK_CFLOAT:
    case TOK_CFLOAT_I:
    case TOK_CHALF:
    case TOK_CBF16:
    case TOK_CINT_I:
    case TOK_CUINT_I:
#if LONG_SIZE == 4
    case TOK_CLONG:
    case TOK_CULONG:
#endif
      p++; /* 1 extra int */
      break;
    case TOK_CDOUBLE:
    case TOK_CDOUBLE_I:
    case TOK_CLLONG:
    case TOK_CULLONG:
    case TOK_CLLONG_I:
    case TOK_CULLONG_I:
    case TOK_CBITINT:
    case TOK_CUBITINT:
#if LONG_SIZE == 8
    case TOK_CLONG:
    case TOK_CULONG:
#endif
      p += 2; /* 2 extra ints */
      break;
    case TOK_CLDOUBLE:
    case TOK_CLDOUBLE_I:
#if LDOUBLE_SIZE == 8 || defined TCC_USING_DOUBLE_FOR_LDOUBLE
      p += 2;
#elif LDOUBLE_SIZE == 12
      p += 3;
#elif LDOUBLE_SIZE == 16
      p += 4;
#endif
      break;
    case TOK_STR:
    case TOK_LSTR:
    case TOK_STR16:
    case TOK_STR32:
    case TOK_PPNUM:
    case TOK_PPSTR:
    {
      int sz = *p++;
      p += (sz + sizeof(int) - 1) / sizeof(int);
      break;
    }
    default:
      break;
    }

    if (t >= TOK_IDENT)
    {
      /* Skip tokens that are shadowed by parameters or local declarations —
       * these are NOT genuine captures of parent variables. */
      int is_shadowed = 0;
      for (int si = 0; si < (int)shadowed_toks.size; si++)
        if (shadowed_toks.data[si] == t) { is_shadowed = 1; break; }

      /* Look up this identifier in parent's local stack */
      Sym *s = !is_shadowed ? sym_find2(parent_local_stack, t) : NULL;
      if (s && ((s->r & VT_VALMASK) == VT_LOCAL || (s->r & VT_VALMASK) == VT_LLOCAL || (s->r & VT_PARAM)))
      {
        nested_forget_const_init(s);
        /* Mark as address-taken to force stack allocation */
        s->a.addrtaken = 1;
        s->ymod |= SYM_UNUSED_REF | SYM_UNUSED_READ; /* -Wunused-*: captured */
        /* Also mark in IR so register allocator knows to spill to stack */
        if (tcc_state->ir && s->vreg >= 0)
          tcc_ir_set_addrtaken(tcc_state->ir, s->vreg);

        /* Record the variable if we haven't already */
        int i;
        int already_captured = 0;
        for (i = 0; i < nf->nb_captured; i++)
        {
          if (nf->captured_tokens[i] == t)
          {
            already_captured = 1;
            break;
          }
        }
        if (!already_captured)
        {
          int c = nested_capture_add(nf);
          nf->captured_vregs[c] = s->vreg;
          nf->captured_offsets[c] = s->c;
          nf->captured_tokens[c] = t;
          nf->captured_types[c] = s->type;
          nf->captured_chain_depth[c] = 1; /* direct parent */
          if ((s->r & VT_VALMASK) == VT_LLOCAL)
            nf->captured_overalign[c] = s->a.aligned;
        }
        nested_capture_vla_sizes(nf, &s->type);
      }
      /* Not found in parent locals — search parent's own captured vars.
       * level1 captured 'a' from main with depth 1, so level2 inherits
       * it with depth 2. */
      else if (nf->parent_nf)
      {
        NestedFunc *parent_nf = nf->parent_nf;
        for (int j = 0; j < parent_nf->nb_captured; j++)
        {
          if (parent_nf->captured_tokens[j] == t)
          {
            /* Guard: check not already captured (e.g. token appears twice) */
            int dup = 0;
            for (int k = 0; k < nf->nb_captured; k++)
              if (nf->captured_tokens[k] == t)
              {
                dup = 1;
                break;
              }
            if (dup)
              break;

            int c = nested_capture_add(nf);
            nf->captured_offsets[c] = parent_nf->captured_offsets[j];
            nf->captured_tokens[c] = t;
            nf->captured_types[c] = parent_nf->captured_types[j];
            nf->captured_overalign[c] = parent_nf->captured_overalign[j];
            nf->captured_vregs[c] = parent_nf->captured_vregs[j];
            nf->captured_chain_depth[c] = parent_nf->captured_chain_depth[j] + 1;
            /* Child needs multi-hop → parent must save chain at FP-4 */
            if (nf->captured_chain_depth[c] > 1)
            {
              parent_nf->needs_chain_save = 1;
              /* Also update parent's IR if it's currently being compiled */
              if (tcc_state->ir && tcc_state->ir->has_static_chain)
                tcc_state->ir->needs_chain_save = 1;
            }
            nested_capture_vla_sizes(nf, &nf->captured_types[c]);
            break;
          }
        }
      }

      /* a variably modified typedef of the parent: its size slots */
      {
        Sym *d = is_shadowed ? NULL : sym_find(t);
        if (d && (d->type.t & VT_TYPEDEF))
          nested_capture_vla_sizes(nf, &d->type);
      }

      /* Non-local goto detection: if previous token was TOK_GOTO
       * and this identifier matches a __label__ in the parent scope,
       * record it as a non-local goto target. */
      if (prev_tok == TOK_GOTO)
      {
        int found_nlgoto = 0;
        /* Search parent's local_label_stack for this token */
        Sym *lbl;
        for (lbl = local_label_stack; lbl; lbl = lbl->prev)
        {
          if (lbl->v == t && (lbl->r == LABEL_DECLARED || lbl->r == LABEL_FORWARD || lbl->r == LABEL_DEFINED))
          {
            found_nlgoto = 1;
            /* Found a matching __label__ in parent - record as non-local goto target */
            if (nf->nb_nlgotos < MAX_NONLOCAL_GOTOS)
            {
              /* Check for duplicate */
              int dup = 0;
              for (int k = 0; k < nf->nb_nlgotos; k++)
              {
                if (nf->nlgoto_label_tokens[k] == t)
                {
                  dup = 1;
                  break;
                }
              }
              if (!dup)
              {
                nf->nlgoto_label_tokens[nf->nb_nlgotos] = t;
                nf->nlgoto_buf_offsets[nf->nb_nlgotos] = lbl->c; /* jmp_buf FP offset from __label__ alloc */
                nf->nb_nlgotos++;
                /* Also add the jmp_buf as a captured variable so the nested function
                 * can access it via the static chain. Use a synthetic token that won't
                 * collide with real variables. We use negative token values. */
                {
                  int c = nested_capture_add(nf);
                  nf->captured_vregs[c] = -1;
                  nf->captured_offsets[c] = lbl->c;
                  /* Use the label token itself as captured token - it won't collide with
                   * variables because labels and variables are in different namespaces */
                  nf->captured_tokens[c] = -t; /* negative = non-local goto buf */
                  CType buf_type;
                  buf_type.t = VT_INT; /* placeholder type for the buffer */
                  buf_type.ref = NULL;
                  nf->captured_types[c] = buf_type;
                  nf->captured_chain_depth[c] = 1; /* direct parent */
                }
              }
            }
            break;
          }
        }
        /* Not a direct parent label: inherit a non-local goto target recorded by
         * an enclosing nested function and chain its jmp_buf capture one hop deeper. */
        if (!found_nlgoto && nf->parent_nf)
        {
          NestedFunc *parent_nf = nf->parent_nf;
          for (int ngi = 0; ngi < parent_nf->nb_nlgotos; ngi++)
          {
            if (parent_nf->nlgoto_label_tokens[ngi] != t)
              continue;
            if (nf->nb_nlgotos < MAX_NONLOCAL_GOTOS)
            {
              int dup = 0;
              for (int k = 0; k < nf->nb_nlgotos; k++)
                if (nf->nlgoto_label_tokens[k] == t)
                {
                  dup = 1;
                  break;
                }
              if (!dup)
              {
                int pj = -1;
                for (int j = 0; j < parent_nf->nb_captured; j++)
                  if (parent_nf->captured_tokens[j] == -t)
                  {
                    pj = j;
                    break;
                  }
                if (pj >= 0)
                {
                  nf->nlgoto_label_tokens[nf->nb_nlgotos] = t;
                  nf->nlgoto_buf_offsets[nf->nb_nlgotos] = parent_nf->nlgoto_buf_offsets[ngi];
                  nf->nb_nlgotos++;
                  int c = nested_capture_add(nf);
                  nf->captured_vregs[c] = -1;
                  nf->captured_offsets[c] = parent_nf->captured_offsets[pj];
                  nf->captured_tokens[c] = -t;
                  nf->captured_types[c] = parent_nf->captured_types[pj];
                  nf->captured_chain_depth[c] = parent_nf->captured_chain_depth[pj] + 1;
                  if (nf->captured_chain_depth[c] > 1)
                  {
                    parent_nf->needs_chain_save = 1;
                    if (tcc_state->ir && tcc_state->ir->has_static_chain)
                      tcc_state->ir->needs_chain_save = 1;
                  }
                }
              }
            }
            break;
          }
        }
      }

      /* Address-of-label detection: if previous token was TOK_LAND (&&)
       * and this identifier matches a __label__ in the parent scope,
       * mark the label as addr-taken so it persists through label_pop
       * and record it so compile_nested_functions can make it visible. */
      if (prev_tok == TOK_LAND)
      {
        Sym *lbl;
        for (lbl = local_label_stack; lbl; lbl = lbl->prev)
        {
          if (lbl->v == t && (lbl->r == LABEL_DECLARED || lbl->r == LABEL_FORWARD || lbl->r == LABEL_DEFINED))
          {
            lbl->a.addrtaken = 1;
            if (nf->nb_addr_labels < MAX_NONLOCAL_GOTOS)
            {
              /* Check for duplicate */
              int dup = 0;
              for (int k = 0; k < nf->nb_addr_labels; k++)
              {
                if (nf->addr_label_syms[k] == lbl)
                {
                  dup = 1;
                  break;
                }
              }
              if (!dup)
                nf->addr_label_syms[nf->nb_addr_labels++] = lbl;
            }
            break;
          }
        }
      }
    }
    prev_tok = t;
  }

  /* Restore previous prescan current */
  prescan_current_nf = saved_current;
}

/* Scan a raw token buffer (int*) for identifiers that reference captured parent
 * variables. Used to capture variables referenced in VLA expression tokens
 * (vla_array_str) which are not part of the nested function body token stream. */
static void prescan_token_buf_for_captures(NestedFunc *nf, const int *p, Sym *parent_local_stack)
{
  while (*p != TOK_EOF && *p != 0)
  {
    int t = *p++;
    switch (t)
    {
    case TOK_CINT:
    case TOK_CCHAR:
    case TOK_LCHAR:
    case TOK_CCHAR16:
    case TOK_LINENUM:
    case TOK_PACK_REPLAY:
    case TOK_CUINT:
    case TOK_CFLOAT:
    case TOK_CFLOAT_I:
    case TOK_CHALF:
    case TOK_CBF16:
    case TOK_CINT_I:
    case TOK_CUINT_I:
#if LONG_SIZE == 4
    case TOK_CLONG:
    case TOK_CULONG:
#endif
      p++;
      break;
    case TOK_CDOUBLE:
    case TOK_CDOUBLE_I:
    case TOK_CLLONG:
    case TOK_CULLONG:
    case TOK_CLLONG_I:
    case TOK_CULLONG_I:
    case TOK_CBITINT:
    case TOK_CUBITINT:
#if LONG_SIZE == 8
    case TOK_CLONG:
    case TOK_CULONG:
#endif
      p += 2;
      break;
    case TOK_CLDOUBLE:
    case TOK_CLDOUBLE_I:
#if LDOUBLE_SIZE == 8 || defined TCC_USING_DOUBLE_FOR_LDOUBLE
      p += 2;
#elif LDOUBLE_SIZE == 12
      p += 3;
#elif LDOUBLE_SIZE == 16
      p += 4;
#endif
      break;
    case TOK_STR:
    case TOK_LSTR:
    case TOK_STR16:
    case TOK_STR32:
    case TOK_PPNUM:
    case TOK_PPSTR:
    {
      int sz = *p++;
      p += (sz + sizeof(int) - 1) / sizeof(int);
      break;
    }
    default:
      break;
    }
    if (t >= TOK_IDENT)
    {
      Sym *s = sym_find2(parent_local_stack, t);
      if (s && ((s->r & VT_VALMASK) == VT_LOCAL || (s->r & VT_VALMASK) == VT_LLOCAL || (s->r & VT_PARAM)))
      {
        nested_forget_const_init(s);
        s->a.addrtaken = 1;
        s->ymod |= SYM_UNUSED_REF | SYM_UNUSED_READ; /* -Wunused-*: captured */
        if (tcc_state->ir && s->vreg >= 0)
          tcc_ir_set_addrtaken(tcc_state->ir, s->vreg);
        int already = 0;
        for (int i = 0; i < nf->nb_captured; i++)
          if (nf->captured_tokens[i] == t)
          {
            already = 1;
            break;
          }
        if (!already)
        {
          int c = nested_capture_add(nf);
          nf->captured_vregs[c] = s->vreg;
          nf->captured_offsets[c] = s->c;
          nf->captured_tokens[c] = t;
          nf->captured_types[c] = s->type;
          nf->captured_chain_depth[c] = 1;
          if ((s->r & VT_VALMASK) == VT_LLOCAL)
            nf->captured_overalign[c] = s->a.aligned;
        }
      }
    }
  }
}

/* Walk a nested function's parameter types to find VLA expression token streams
 * and scan them for captured parent variables. VLA expressions are stored in
 * vla_array_str (inner dimensions) and vla_param_exprs (outermost dimension),
 * which are NOT part of the function body token stream scanned by prescan_captured_vars. */
void prescan_vla_param_captured_vars(NestedFunc *nf, Sym *parent_local_stack)
{
  Sym *func_type = nf->sym->type.ref;
  if (!func_type)
    return;
  for (Sym *arg = sym_first(func_type); arg; arg = arg->next)
  {
    if ((arg->type.t & VT_BTYPE) != VT_PTR)
      continue;
    /* Walk the array dimension chain looking for VLA expressions */
    for (Sym *field = arg->type.ref; field;)
    {
      if ((field->type.t & VT_VLA) && field->type.ref)
      {
        /* The inner field may have vla_array_str set (TYPE_NEST dimensions) */
        Sym *inner = field->type.ref;
        if (inner->vla_array_str)
          prescan_token_buf_for_captures(nf, inner->vla_array_str, parent_local_stack);
        /* Continue to inner dimensions */
        field = inner;
      }
      else
        break;
    }
    /* Also check vla_param_exprs for outermost dimension tokens */
    for (int i = 0; i < tcc_state->nb_vla_param_exprs; i++)
    {
      if (tcc_state->vla_param_exprs[i].param == arg->type.ref)
        prescan_token_buf_for_captures(nf, tcc_state->vla_param_exprs[i].tokens, parent_local_stack);
    }
  }
}
