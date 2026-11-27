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

/* module.c -- yasc modules: `module NAME;`, `export DECL` and `import NAME;`.
 *
 * docs/yasc_modules.md has the design.  A file that starts with
 * `module NAME;` is a module unit: its file-scope declarations are private
 * (internal linkage, as if static) unless they say `export`.  Exported names
 * keep their plain C symbol names.
 *
 * The three words are keywords only where a file-scope declaration starts,
 * in the main file of a yasc unit, and only while no typedef of that name is
 * in scope: headers (regular C) and ordinary uses such as `int module;` are
 * left alone.  Until the dialect is per file (static_analysis_todo.md P0),
 * "the module" is the main file: declarations that come from an #include
 * keep C linkage. */

#include "gen_priv.h"

#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <errno.h>
#include <ctype.h>

/* set from `export` to the end of that declaration: struct, union and enum
   bodies defined meanwhile are exported with it */
int yasc_exporting;
/* the export being parsed declared an object (its interface says extern) */
int yasc_export_object;

/* The interface: the tokens of every export, as importers will parse them */
static TokenString *yasc_iface;
/* -fmodule-header=: the same for C callers (yasc qualifiers left out, a plain
   `export inline` as its prototype), each export ending in TOK_LINEFEED */
static TokenString *yasc_cheader;
/* The export being parsed: its saved tokens, and how they end */
static TokenString *yasc_pending;
static int yasc_pending_end; /* YASC_END_* */
static int yasc_pending_body_at; /* an inline definition: where its body starts */
/* The export is a struct's method (decl/method.c): its marker's kind, tag
   and name.  The prototype every method gets ahead of the bodies
   (TOK___yasc_method_decl) is no piece of the interface. */
static int yasc_pending_method, yasc_pending_method_tag, yasc_pending_method_name;
#define YASC_END_DECL 0  /* up to and with its ';' */
#define YASC_END_HEAD 1  /* a function definition: the head, its body left in the file */
#define YASC_END_INLINE 2 /* an inline function definition, body included */
/* Every exported identifier and tag, checked again at the end of the unit:
   a struct defined after the export that uses it */
static Sym **yasc_exports;
static int nb_yasc_exports;
static char *yasc_module_src;
/* Modules imported by this unit: "L" + name while loading, "D" + name done */
static char **yasc_imported;
static int nb_yasc_imported;
/* The module unit's own imports, for its interface; "+NAME" re-exports NAME
   (`export import NAME;`) */
static char **yasc_module_imports;
static int nb_yasc_module_imports;
/* the header whose `#pragma yasc import` is being done, for diagnostics */
static const char *yasc_pragma_header;
/* -Wimplicit-module-import: "NAME\0HEADER" + its #include line in the main
   file, for each module a header the main file included imported; and the
   modules the main file imported itself */
static char **yasc_implicit_imports;
static int *yasc_implicit_lines;
static int nb_yasc_implicit_imports;
static char **yasc_explicit_imports;
static int nb_yasc_explicit_imports;
/* > 0 while an interface is being read */
static int yasc_import_depth;

/* Namespaces.  An export of module M is declared in its importers as the one
 * identifier `M.name` (a '.' no source identifier has): the interface writer
 * spells the module's own file-scope names so, and an importer's `M.name`,
 * `c.name` (import M as c) or plain `name` (import M *) reads as it.  The C
 * symbol keeps the plain name (decl.c sets it as the asm label). */
typedef struct YascLoaded
{
  char *name;
  int *own; /* its exports' qualified names, from its interface */
  int nb_own;
  int first; /* the token of its name's first part */
  struct YascLoaded **reexp; /* the modules it re-exports (`export import`) */
  int nb_reexp;
} YascLoaded;
static YascLoaded **yasc_loaded;
static int nb_yasc_loaded;
/* what the unit names a module by: `import a.b;` -> "a.b", `as c` -> "c" */
typedef struct YascAlias
{
  char *path;
  YascLoaded *mod;
  int first; /* the token of its first part */
} YascAlias;
static YascAlias **yasc_aliases;
static int nb_yasc_aliases;
int yasc_ns_active; /* aliases exist: next() calls yasc_ns_next */
/* `import M *;`: plain name - TOK_IDENT -> M.name, -1 when two such modules
   export it; yasc_star_len is its size */
static int *yasc_star_map;
int yasc_star_len;
static int yasc_ns_busy, yasc_ns_last;
/* every loaded module's exports: plain name - TOK_IDENT -> M.name (the
   last module loaded), for diagnostics */
static int *yasc_export_map;
static int yasc_export_len;

static void yasc_export_finish(void);
static void yasc_module_reset_keep_ns(void);

int yasc_in_main_file(void)
{
  return tcc_state->include_stack_ptr == tcc_state->include_stack;
}

static int yasc_decl_keyword(int t)
{
  Sym *s;
  if (tok != t || !yasc_in_main_file())
    return 0;
  s = sym_find(t);
  return !(s && (s->type.t & VT_TYPEDEF));
}

/* NAME or NAME.NAME...: the spelling, allocated */
static char *yasc_module_name(void)
{
  CString cs;
  char *name;

  cstr_new(&cs);
  for (;;)
  {
    if (tok < TOK_UIDENT)
      expect("module name");
    cstr_cat(&cs, get_tok_str(tok, NULL), -1);
    next();
    if (tok != '.')
      break;
    cstr_ccat(&cs, '.');
    next();
  }
  cstr_ccat(&cs, 0);
  name = tcc_strdup(cs.data);
  cstr_free(&cs);
  return name;
}

static int yasc_import_state(const char *name);

static void yasc_module_decl(void)
{
  TCCState *s1 = tcc_state;
  char *name;

  yasc_ns_busy = 1;
  next();
  name = yasc_module_name();
  yasc_ns_busy = 0;
  if (s1->yasc_module)
  {
    tcc_free(name);
    tcc_error("a second module declaration: the file is already module '%s'", s1->yasc_module);
  }
  if (s1->yasc_main_decl_seen)
  {
    tcc_free(name);
    tcc_error("'module' must come before the file's first declaration");
  }
  /* an #include above it brought a module's C header, which imported this
     very module (an umbrella re-exporting it, or its own header) */
  if (yasc_import_state(name))
  {
    char msg[512];
    snprintf(msg, sizeof msg,
             "module '%s' was imported above its 'module' declaration (by a C header #included before it): "
             "put 'module %s;' first",
             name, name);
    tcc_free(name);
    tcc_error("%s", msg);
  }
  s1->yasc_module = name;
  tcc_free(yasc_module_src);
  yasc_module_src = tcc_strdup(file->filename);
  skip(';');
}

static YascLoaded *yasc_import(TCCState *s1, const char *name, const char *via);
static void yasc_alias_add(const char *path, YascLoaded *m);
static void yasc_star_add(YascLoaded *m);

static int yasc_is_word(int t, const char *w)
{
  return t >= TOK_UIDENT && !strcmp(get_tok_str(t, NULL), w);
}

/* `import NAME;` (its exports are NAME.x), `import NAME as ID;` (ID.x) or
   `import NAME *;` (plain x).  REEXPORT: `export import ...`, whose module's
   exports are this module's for its importers too. */
static void yasc_module_import_add(const char *name, int reexport);

static void yasc_import_decl(int reexport)
{
  char *name, *alias = NULL;
  int star = 0;
  YascLoaded *m;

  /* the module's name is no `alias.name` */
  yasc_ns_busy = 1;
  next();
  name = yasc_module_name();
  if (yasc_is_word(tok, "as"))
  {
    next();
    if (tok < TOK_UIDENT)
    {
      tcc_free(name);
      yasc_ns_busy = 0;
      expect("a name after 'as'");
    }
    alias = tcc_strdup(get_tok_str(tok, NULL));
    next();
  }
  else if (tok == '*')
  {
    star = 1;
    next();
  }
  yasc_ns_busy = 0;
  if (tok != ';')
  {
    tcc_free(name);
    tcc_free(alias);
    expect("';' after the module name");
  }
  m = yasc_import(tcc_state, name, NULL);
  dynarray_add(&yasc_explicit_imports, &nb_yasc_explicit_imports, tcc_strdup(name));
  if (reexport)
    yasc_module_import_add(name, 1);
  if (star)
    yasc_star_add(m);
  else
    yasc_alias_add(alias ? alias : name, m);
  tcc_free(name);
  tcc_free(alias);
  skip(';');
}

/* At the start of a file-scope declaration of a yasc unit.  Returns -1 when
   `module` or `import` took the whole declaration, 1 after `export` (the
   declaration follows), 0 otherwise. */
static void yasc_export_capture(void);

/* TOK___yasc_pragma_import "NAME" ';' from `#pragma yasc import NAME` in a
   module's C header (tccpp.c): `import NAME *;`, wherever the header is
   included.  Not one of a module unit's own imports: its interface carries
   the #include that brings the header. */
static void yasc_pragma_import_decl(void)
{
  TCCState *s1 = tcc_state;
  const char *saved = yasc_pragma_header;
  char *name;
  YascLoaded *m;

  next();
  if (tok != TOK_STR)
    expect("a module name after __yasc_pragma_import");
  name = tcc_strdup(tokc.str.data);
  yasc_pragma_header = file->filename;
  next();
  if (tok != TOK_CINT)
    expect("the #include line after __yasc_pragma_import");
  if (tokc.i > 0 && (s1->warn_implicit_module_import & WARN_ON))
  {
    const size_t n = strlen(name), h = strlen(file->filename);
    char *e = tcc_malloc(n + h + 2);
    memcpy(e, name, n + 1);
    memcpy(e + n + 1, file->filename, h + 1);
    yasc_implicit_lines = tcc_realloc(yasc_implicit_lines, (nb_yasc_implicit_imports + 1) * sizeof(int));
    yasc_implicit_lines[nb_yasc_implicit_imports] = (int)tokc.i;
    dynarray_add(&yasc_implicit_imports, &nb_yasc_implicit_imports, e);
  }
  next();
  m = yasc_import(s1, name, "");
  yasc_pragma_header = saved;
  yasc_star_add(m);
  tcc_free(name);
  if (tok != ';')
    expect("';'");
  next();
}

int yasc_file_scope_decl(void)
{
  TCCState *s1 = tcc_state;

  /* the end of an imported interface's headers (yasc_import) */
  if (yasc_import_depth && tok == TOK___yasc_import_end)
    return -2;
  if (yasc_pending)
    yasc_export_finish();
  yasc_method_cur_kind = 0;
  if (tok == TOK___yasc_method || tok == TOK___yasc_method_decl)
    yasc_method_marker(); /* a struct's method follows (decl/method.c) */
  if (yasc_decl_keyword(TOK_module))
  {
    yasc_module_decl();
    return -1;
  }
  if (tok == TOK___yasc_pragma_import)
  {
    yasc_pragma_import_decl();
    return -1;
  }
  if (yasc_decl_keyword(TOK_import))
  {
    s1->yasc_main_decl_seen = 1;
    yasc_import_decl(0);
    return -1;
  }
  if (yasc_decl_keyword(TOK_export))
  {
    s1->yasc_main_decl_seen = 1;
    if (!s1->yasc_module)
      tcc_error("'export' outside a module: start the file with 'module NAME;'");
    next();
    if (tok == TOK_import)
    {
      yasc_import_decl(1);
      return -1;
    }
    if (tok == TOK_module || tok == TOK_export)
      tcc_error("'export %s' makes no sense", get_tok_str(tok, NULL));
    yasc_exporting = 1;
    yasc_export_object = 0;
    yasc_pending_method = yasc_method_cur_kind;
    yasc_pending_method_tag = yasc_method_cur_tag;
    yasc_pending_method_name = yasc_method_cur_name;
    yasc_export_capture();
    return 1;
  }
  if (tok != ';' && tok != TOK_EOF && yasc_in_main_file())
    s1->yasc_main_decl_seen = 1;
  return 0;
}

/* A struct, union or enum the module defined but did not export. */
static int yasc_private_tag(const Sym *s)
{
  return (s->ymod & (YASC_MODULE_OWN | YASC_EXPORT)) == YASC_MODULE_OWN;
}

static const char *yasc_tag_kind(const Sym *s)
{
  return IS_ENUM(s->type.t) ? "enum" : IS_UNION(s->type.t) ? "union" : "struct";
}

/* An importer must be able to write every type an export names.  Through a
   pointer a struct or union may stay opaque (an importer sees only its tag);
   by value its body must be exported.  An enum always needs its body. */
static void yasc_check_type(CType *t, int v, int by_value)
{
  int bt = t->t & VT_BTYPE;
  Sym *s;

  if (IS_ENUM(t->t))
  {
    s = t->ref;
    if (s && yasc_private_tag(s))
      tcc_error("exported '%s' uses enum %s, which is private: export the enum", get_tok_str(v, NULL),
                get_tok_str(s->v & ~SYM_STRUCT, NULL));
    return;
  }
  if (bt == VT_PTR)
  {
    yasc_check_type(&t->ref->type, v, (t->t & VT_ARRAY) ? by_value : 0);
    return;
  }
  if (bt == VT_FUNC)
  {
    s = t->ref;
    yasc_check_type(&s->type, v, 1);
    for (sym_first(s); (s = s->next) != NULL;)
      yasc_check_type(&s->type, v, 1);
    return;
  }
  if (bt == VT_STRUCT && by_value)
  {
    s = t->ref;
    if (yasc_private_tag(s))
      tcc_error("exported '%s' uses %s %s by value, but its body is private: export the definition or use a pointer",
                get_tok_str(v, NULL), yasc_tag_kind(s), get_tok_str(s->v & ~SYM_STRUCT, NULL));
  }
}

/* An exported struct or union: its members are visible to importers too. */
void yasc_check_export_members(Sym *s)
{
  Sym *f = s;
  for (sym_first(f); (f = f->next) != NULL;)
    yasc_check_type(&f->type, s->v & ~SYM_STRUCT, 1);
}

/* A file-scope declarator of the module (main file).  Settles its linkage
   and returns whether it is exported: `export`, or an earlier declaration of
   the name was. */
int yasc_module_linkage(CType *type, int v, int exported)
{
  Sym *s = sym_find(v);

  if (type->t & VT_TYPEDEF)
  {
    /* `typedef struct s s_t;` only names the struct: an importer gets an
       opaque handle.  An array of it needs the body. */
    if (exported)
      yasc_check_type(type, v, (type->t & VT_BTYPE) != VT_STRUCT);
    return exported;
  }
  if (exported)
  {
    /* `export static inline`: no symbol, the body goes to importers */
    if ((type->t & (VT_STATIC | VT_INLINE)) == VT_STATIC)
      tcc_error("'%s' cannot be both export and static", get_tok_str(v, NULL));
    if (s && (s->ymod & YASC_MODULE_OWN) && !(s->ymod & YASC_EXPORT))
      tcc_error("'%s' was declared private before: put 'export' on its first declaration", get_tok_str(v, NULL));
    yasc_check_type(type, v, 1);
    /* a plain `export inline` is also defined here, for C callers (importers
       get its body as `static inline`) */
    if ((type->t & (VT_INLINE | VT_STATIC)) == VT_INLINE)
      type->t &= ~VT_INLINE;
    return 1;
  }
  if (s && (s->ymod & YASC_EXPORT))
    return 1; /* the definition of an exported prototype */
  /* a public interface someone else declared (a header's prototype, an
     `extern`): implicit private linkage would contradict it.  C only warns
     "static storage ignored" (functions) or takes it (objects); here the
     missing word is `export`.  An explicit `static` keeps C's diagnostic. */
  if (s && !s->sym_scope && (s->r & VT_SYM) && !(s->ymod & YASC_MODULE_OWN) &&
      !(s->type.t & (VT_STATIC | VT_TYPEDEF)) && !(type->t & (VT_EXTERN | VT_STATIC)))
    tcc_error("'%s' is declared outside the module with external linkage (a header or 'extern'), but this "
              "redeclaration is private: write 'export' on it",
              get_tok_str(v, NULL));
  if (!(type->t & VT_EXTERN))
    type->t |= VT_STATIC; /* private; `extern` still names something outside */
  return 0;
}

/* The Sym a module declarator made: owned by the module, maybe exported. */
void yasc_module_sym(Sym *s, int exported)
{
  if (!s)
    return;
  if (exported)
  {
    if ((s->type.t & VT_BTYPE) != VT_FUNC && !(s->type.t & VT_TYPEDEF))
      yasc_export_object = 1;
    yasc_export_tag(s);
  }
  else if (!(s->type.t & (VT_STATIC | VT_TYPEDEF)))
    return; /* `extern`: names something outside the module, not private */
  s->ymod |= YASC_MODULE_OWN;
}

/* An exported identifier, or a struct/union/enum whose body is exported */
void yasc_export_tag(Sym *s)
{
  if (!(s->ymod & YASC_EXPORT))
    dynarray_add(&yasc_exports, &nb_yasc_exports, s);
  s->ymod |= YASC_EXPORT;
}

/* ------------------------------------------------------------------------- */
/* Namespaces */

/* MODULE.NAME as a token */
static int yasc_ns_tok(const char *module, const char *name)
{
  CString cs;
  int t;
  cstr_new(&cs);
  cstr_cat(&cs, module, -1);
  cstr_ccat(&cs, '.');
  cstr_cat(&cs, name, -1);
  t = tok_alloc(cs.data, cs.size)->tok;
  cstr_free(&cs);
  return t;
}

/* A module's export as its importers declare it (M.name): 1.  Source
   identifiers have no '.'. */
static int yasc_ns_qualified(int t)
{
  return t >= TOK_UIDENT && nb_yasc_loaded && strchr(get_tok_str(t, NULL), '.');
}

/* M.name -> name, the C symbol's name; 0 for any other identifier */
ST_FUNC int yasc_ns_plain_tok(int v)
{
  const char *n, *d;
  if (!nb_yasc_loaded || v < TOK_UIDENT)
    return 0;
  n = get_tok_str(v, NULL);
  d = strrchr(n, '.');
  return d ? tok_alloc(d + 1, strlen(d + 1))->tok : 0;
}

static YascLoaded *yasc_loaded_find(const char *name)
{
  int i;
  for (i = 0; i < nb_yasc_loaded; i++)
    if (!strcmp(yasc_loaded[i]->name, name))
      return yasc_loaded[i];
  return NULL;
}

/* The alias spelled PATH, or NULL; *PREFIX: some alias starts with PATH. */
static YascAlias *yasc_alias_find(const char *path, int *prefix)
{
  size_t n = strlen(path);
  YascAlias *found = NULL;
  int i;
  *prefix = 0;
  for (i = 0; i < nb_yasc_aliases; i++)
  {
    YascAlias *a = yasc_aliases[i];
    if (!strcmp(a->path, path))
      found = a;
    else if (!strncmp(a->path, path, n) && a->path[n] == '.')
      *prefix = 1;
  }
  return found;
}

static void yasc_alias_add(const char *path, YascLoaded *m)
{
  YascAlias *a;
  const char *dot = strchr(path, '.');
  int prefix;

  a = yasc_alias_find(path, &prefix);
  if (a)
  {
    if (a->mod != m)
      tcc_error("'%s' already names module '%s'", path, a->mod->name);
    return;
  }
  a = tcc_mallocz(sizeof *a);
  a->path = tcc_strdup(path);
  a->mod = m;
  a->first = tok_alloc(path, dot ? dot - path : (int)strlen(path))->tok;
  dynarray_add(&yasc_aliases, &nb_yasc_aliases, a);
  yasc_ns_active = 1;
}

/* *MAP[PLAIN - TOK_IDENT] = Q, growing it; returns the slot */
static int *yasc_plain_slot(int **map, int *len, int plain)
{
  const int i = plain - TOK_IDENT;
  if (i >= *len)
  {
    const int n = (i + 1) * 2;
    *map = tcc_realloc(*map, n * sizeof(int));
    memset(*map + *len, 0, (n - *len) * sizeof(int));
    *len = n;
  }
  return *map + i;
}

/* `import M *;`: M's exports by their plain names too */
static void yasc_star_add(YascLoaded *m)
{
  int i;
  for (i = 0; i < m->nb_own; i++)
  {
    const int q = m->own[i];
    int *slot = yasc_plain_slot(&yasc_star_map, &yasc_star_len, yasc_ns_plain_tok(q));
    if (!*slot)
      *slot = q;
    else if (*slot != q)
      *slot = -1; /* two modules: write which */
  }
  /* what it re-exports comes by plain names too (an import cycle is an
     error, so this ends) */
  for (i = 0; i < m->nb_reexp; i++)
    yasc_star_add(m->reexp[i]);
}

/* M's export named X as the token its importers declare it by: M.X, or the
   export of a module M re-exports; 0 when there is none */
static int yasc_ns_lookup(YascLoaded *m, int x)
{
  int q = yasc_ns_tok(m->name, get_tok_str(x, NULL)), i;
  if (sym_find(q) || sym_tag_head(q))
    return q;
  for (i = 0; i < m->nb_reexp; i++)
    if ((q = yasc_ns_lookup(m->reexp[i], x)))
      return q;
  return 0;
}

/* sym_find / struct_find found nothing for V: an `import M *` name */
__attribute__((noinline)) ST_FUNC Sym *yasc_star_sym(int v, int tag)
{
  const int i = v - TOK_IDENT;
  int q;
  if (i < 0 || i >= yasc_star_len || (q = yasc_star_map[i]) <= 0)
    return NULL;
  return tag ? sym_tag_head(q) : sym_find(q);
}

/* A file-scope declaration of V with a C symbol in the main file of a unit
   that loaded modules: a module's export of that name is the same C symbol. */
void yasc_ns_check_symbol(int v)
{
  int q;
  Sym *s;
  /* a header's declaration of the same function is regular C's business */
  if (!yasc_export_len || v < TOK_IDENT || v - TOK_IDENT >= yasc_export_len ||
      !(q = yasc_export_map[v - TOK_IDENT]) || !yasc_in_main_file())
    return;
  s = sym_find(q);
  if (!s || (s->type.t & (VT_TYPEDEF | VT_STATIC)) || IS_ENUM_VAL(s->type.t))
    return;
  tcc_error("'%s' is also the C symbol of %s, an export of an imported module: rename it or make it static",
            get_tok_str(v, NULL), get_tok_str(q, NULL));
}

/* "'x' undeclared" in an importer: a module it loaded exports x */
void yasc_ns_undeclared(int v)
{
  char buf[256];
  int i;
  const char *name;

  if (!nb_yasc_loaded || v < TOK_IDENT)
    return;
  name = get_tok_str(v, NULL);
  if (v - TOK_IDENT < yasc_star_len && yasc_star_map[v - TOK_IDENT] < 0)
    tcc_error("'%s' is exported by more than one module imported with '*': write which (MODULE.%s)", name, name);
  snprintf(buf, sizeof buf, "%s", name);
  for (i = 0; i < nb_yasc_loaded; i++)
  {
    YascLoaded *m = yasc_loaded[i];
    int j, q = yasc_ns_tok(m->name, buf);
    for (j = 0; j < m->nb_own; j++)
      if (m->own[j] == q)
        break;
    if (j == m->nb_own)
      continue;
    for (j = 0; j < nb_yasc_aliases; j++)
      if (yasc_aliases[j]->mod == m)
        tcc_error("'%s' undeclared: module %s exports it, write %s.%s", buf, m->name, yasc_aliases[j]->path, buf);
    tcc_error("'%s' undeclared: module %s exports it, but this file does not import it (another module "
              "brought it in): import %s",
              buf, m->name, m->name);
  }
}

/* An error while next() reads a qualified name */
static void yasc_ns_error(const char *fmt, const char *a, const char *b)
{
  yasc_ns_busy = 0;
  tcc_error(fmt, a, b);
}

/* tok is FIRST, the first part of an alias: read `ALIAS.name` as the token
   M.name, or leave FIRST alone when no '.' follows.  A longer alias wins
   (`a.b.x` with `import a; import a.b;` is a.b's x). */
static void yasc_ns_qualify(int first)
{
  CString path, ext;
  YascAlias *a, *na, *outer = NULL;
  int prefix, x, q;

  next();
  if (tok != '.')
  {
    unget_tok(first);
    return;
  }
  cstr_new(&path);
  cstr_cat(&path, get_tok_str(first, NULL), -1);
  cstr_ccat(&path, 0);
  a = yasc_alias_find(path.data, &prefix);
  for (;;)
  {
    /* tok is the '.' after PATH */
    next();
    if (tok < TOK_IDENT)
      yasc_ns_error("a name after '%s.' expected%s", path.data, "");
    x = tok;
    cstr_new(&ext);
    cstr_cat(&ext, path.data, path.size - 1);
    cstr_ccat(&ext, '.');
    cstr_cat(&ext, get_tok_str(x, NULL), -1);
    cstr_ccat(&ext, 0);
    na = yasc_alias_find(ext.data, &prefix);
    if (!na && !prefix)
    {
      cstr_free(&ext);
      break; /* x is a's */
    }
    /* a longer module name, or x of A */
    outer = a;
    cstr_free(&path);
    path = ext;
    a = na;
    next();
    if (tok == '.')
      continue;
    if (!outer)
      yasc_ns_error(a ? "'%s' names a module: write %s.NAME" : "no module '%s' is imported%s", path.data,
                    a ? path.data : "");
    a = outer;
    if (!(q = yasc_ns_lookup(a->mod, x)))
      yasc_ns_error("module '%s' has no export '%s'", a->mod->name, get_tok_str(x, NULL));
    cstr_free(&path);
    unget_tok(q);
    return;
  }
  if (!a)
  {
    if (yasc_loaded_find(path.data))
      yasc_ns_error("module '%s' is not imported here (another module loaded it): import %s", path.data, path.data);
    yasc_ns_error("no module '%s' is imported%s", path.data, "");
  }
  if (!(q = yasc_ns_lookup(a->mod, x)))
    yasc_ns_error("module '%s' has no export '%s'", a->mod->name, get_tok_str(x, NULL));
  cstr_free(&path);
  tok = q;
}

/* next() read an identifier or other token, with aliases registered.
   noinline: next() is on the recursive parse path, its frame stays small. */
__attribute__((noinline)) ST_FUNC void yasc_ns_next(void)
{
  const int t = tok, last = yasc_ns_last;
  int i;

  yasc_ns_last = t;
  if (yasc_ns_busy || t < TOK_UIDENT || last == '.' || last == TOK_ARROW || yasc_import_depth)
    return;
  for (i = 0; i < nb_yasc_aliases; i++)
    if (yasc_aliases[i]->first == t)
      break;
  /* a module loaded but not imported: `M.x` says so -- unless M is a tag
     here (a yasc static method call, `vec.make()`) */
  if (i == nb_yasc_aliases)
  {
    for (i = 0; i < nb_yasc_loaded; i++)
      if (yasc_loaded[i]->first == t)
        break;
    if (i == nb_yasc_loaded || struct_find(t))
      return;
  }
  /* a variable or type of that name hides the module */
  if (sym_find(t))
    return;
  yasc_ns_busy = 1;
  yasc_ns_qualify(t);
  yasc_ns_busy = 0;
  yasc_ns_last = tok;
}

static void yasc_ns_reset(void)
{
  int i;
  for (i = 0; i < nb_yasc_loaded; i++)
  {
    tcc_free(yasc_loaded[i]->name);
    tcc_free(yasc_loaded[i]->own);
    tcc_free(yasc_loaded[i]->reexp);
  }
  dynarray_reset(&yasc_loaded, &nb_yasc_loaded);
  for (i = 0; i < nb_yasc_aliases; i++)
    tcc_free(yasc_aliases[i]->path);
  dynarray_reset(&yasc_aliases, &nb_yasc_aliases);
  tcc_free(yasc_star_map);
  yasc_star_map = NULL;
  yasc_star_len = 0;
  tcc_free(yasc_export_map);
  yasc_export_map = NULL;
  yasc_export_len = 0;
  yasc_ns_active = yasc_ns_busy = yasc_ns_last = 0;
}

/* The name an importer finds T by, in an export's piece: the module's own
   file-scope names and tags as MODULE.T, a name an `import N *` brought as
   N.T, anything else (a member, a local, regular C) as it is.  In a struct
   or union body (IN_SBODY) a name is a member unless it is a typedef or an
   enumerator. */
static int yasc_iface_sym_name(Sym *s, int t)
{
  const int v = s->v & ~SYM_STRUCT;
  if (v != t)
    return v; /* `import N *` */
  if ((s->v & SYM_STRUCT) ? (s->ymod & (YASC_MODULE_OWN | YASC_MODULE_TAG)) != 0
                          : (s->ymod & YASC_MODULE_OWN) ||
                                (IS_ENUM_VAL(s->type.t) && s->type.ref && (s->type.ref->ymod & YASC_MODULE_OWN)))
    return yasc_ns_tok(tcc_state->yasc_module, get_tok_str(t, NULL));
  return t;
}

static int yasc_iface_name(int t, int prev, int in_sbody, int is_tag)
{
  Sym *s;
  if (t < TOK_IDENT || t >= SYM_FIRST_ANOM || prev == '.' || prev == TOK_ARROW || yasc_ns_qualified(t))
    return t;
  if (is_tag)
  {
    s = struct_find(t);
    return s ? yasc_iface_sym_name(s, t) : t;
  }
  s = sym_find(t);
  if (!s || (in_sbody && !(s->type.t & VT_TYPEDEF) && !IS_ENUM_VAL(s->type.t)))
    return t;
  return yasc_iface_sym_name(s, t);
}

/* A method marker's tag */
static int yasc_iface_tag(int t)
{
  Sym *s = struct_find(t);
  return s ? yasc_iface_sym_name(s, t) : t;
}

/* ------------------------------------------------------------------------- */
/* Saving an export's tokens */

static int yasc_is_inline_kw(int t)
{
  return t == TOK_INLINE1 || t == TOK_INLINE2 || t == TOK_INLINE3;
}

/* `export` was read; tok is the declaration's first token.  Save its tokens
 * up to its ';' -- or, for a function definition, up to the body's '{',
 * which stays in the file (all of it for an inline one) -- and replay them,
 * so decl() parses the declaration as usual.  The saved tokens become the
 * export's piece of the interface (yasc_export_finish).
 *
 * A '{' at nesting level 0 opens a function body when it follows a ')' --
 * unless a struct, union or enum keyword is still waiting for its body:
 * `struct __attribute__((packed)) {` ends with ')' too.  That keyword stops
 * waiting at any punctuation but ')' and ':' (an enum's base type), and at a
 * '(' that does not open an attribute (`struct s f(void) {`). */
static void yasc_export_capture(void)
{
  TCCState *s1 = tcc_state;
  TokenString *saved_capture = pp_pragma_capture;
  TokenString *str = tok_str_alloc();
  int level = 0, prev = 0, tag_waits = 0, is_inline = 0, end = YASC_END_DECL, len;

  if (*s1->pack_stack_ptr)
    tcc_error("'export' under #pragma pack is not supported yet: use __attribute__((packed))");
  yasc_pending_body_at = -1;
  /* a #pragma pack inside the declaration travels with its tokens */
  pp_pragma_capture = str;
  for (;;)
  {
    const int t = tok;
    if (t == TOK_EOF)
    {
      pp_pragma_capture = saved_capture;
      tcc_error("unexpected end of file in an exported declaration");
    }
    if (level == 0)
    {
      if (t == TOK_STRUCT || t == TOK_UNION || t == TOK_ENUM)
        tag_waits = 1;
      else if (yasc_is_inline_kw(t))
        is_inline = 1;
      else if (t == '{')
      {
        if (!tag_waits && prev == ')')
        {
          end = YASC_END_HEAD;
          break;
        }
        tag_waits = 0;
      }
      else if (t == '(')
      {
        if (prev != TOK_ATTRIBUTE1 && prev != TOK_ATTRIBUTE2)
          tag_waits = 0;
      }
      else if (t < TOK_IDENT && t != ')' && t != ':')
        tag_waits = 0;
    }
    tok_str_add_tok(str);
    if (level == 0 && t == ';')
      break;
    if (t == '{' || t == '(' || t == '[')
      level++;
    else if (t == '}' || t == ')' || t == ']')
      level--;
    prev = t;
    next();
  }
  if (end == YASC_END_HEAD && is_inline)
  {
    /* importers compile an inline body themselves: keep it, up to and with
       its closing '}', without reading past it */
    end = YASC_END_INLINE;
    yasc_pending_body_at = str->len;
    for (;;)
    {
      const int t = tok;
      if (t == TOK_EOF)
      {
        pp_pragma_capture = saved_capture;
        tcc_error("unexpected end of file in an exported declaration");
      }
      tok_str_add_tok(str);
      if (t == '{')
        level++;
      else if (t == '}' && --level == 0)
        break;
      next();
    }
  }
  pp_pragma_capture = saved_capture;

  /* The replay: the saved tokens, then the body's '{' already read from the
     file, then 0, where next() goes back to the file. */
  len = str->len;
  if (end == YASC_END_HEAD)
    tok_str_add(str, '{');
  tok_str_add(str, 0);
  begin_macro(tok_str_borrow(str, str->len), 2);
  str->len = len;
  yasc_pending = str;
  yasc_pending_end = end;
  next();
}

/* A private name an importer could not resolve: a typedef or an enumerator
 * of a private enum anywhere; in an inline body, also a private function or
 * object (not after '.' or '->': a member).  Names are looked up at file
 * scope, so a local that shadows a private global in an inline body is
 * reported too. */
static void yasc_check_piece_name(int t, int prev, int in_body)
{
  Sym *s;

  if (t < TOK_UIDENT)
    return;
  s = sym_find(t);
  if (!s)
    return;
  if (s->type.t & VT_TYPEDEF)
  {
    if ((s->ymod & (YASC_MODULE_OWN | YASC_EXPORT)) == YASC_MODULE_OWN)
      tcc_error("an exported declaration uses the private typedef '%s': export it", get_tok_str(t, NULL));
    return;
  }
  if (IS_ENUM_VAL(s->type.t))
  {
    if (s->type.ref && yasc_private_tag(s->type.ref))
      tcc_error("an exported declaration uses '%s' of a private enum: export the enum", get_tok_str(t, NULL));
    return;
  }
  if (in_body && prev != '.' && prev != TOK_ARROW &&
      (s->ymod & (YASC_MODULE_OWN | YASC_EXPORT)) == YASC_MODULE_OWN)
    tcc_error("an exported inline function uses the private '%s': export it", get_tok_str(t, NULL));
}

/* The token after P that is not a line number. */
static int yasc_peek(const int *p, const int *stop, const int **next)
{
  int t = TOK_EOF;
  CValue cv;
  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    if (t != TOK_LINENUM)
      break;
    t = TOK_EOF;
  }
  if (next)
    *next = p;
  return t & ~SYM_FIELD;
}

/* A pointer's qualifier: what may stand between a '*' and borrows(...) or
   takes(...) (declarator.c type_decl). */
static int yasc_ptr_qual(int t)
{
  return (t >= TOK_owned && t <= TOK_maybe) || (t >= TOK_CONST1 && t <= TOK_CONST3) ||
         (t >= TOK_VOLATILE1 && t <= TOK_VOLATILE3) || (t >= TOK_RESTRICT1 && t <= TOK_RESTRICT3) ||
         t == TOK__Atomic;
}

/* A yasc parameter's target is read-only unless it says inout / out / drop
   (`in`, the default): in the C header the `*` at P of a parameter's
   outermost pointer is `const *` unless its qualifiers say owned (a view,
   `view` written or not), and an array parameter's name at P is
   `T const a[]`. */
static int yasc_c_in(int t, const int *p, const int *stop)
{
  int n;
  if (t == '*')
  {
    while ((n = yasc_peek(p, stop, &p)) != TOK_EOF && yasc_ptr_qual(n))
      if (n == TOK_owned)
        return 0;
    /* another '*' after it: not the outermost; '(' : a function's; the
       name and '[': the array is (`char * view a[]` is `char * const a[]`).
*/
    if (n >= TOK_UIDENT && yasc_peek(p, stop, NULL) == '[')
      return 0;
    return n != '*' && n != '(';
  }
  /* `a[owned]`: the array a parameter becomes is owned, its elements free */
  return t >= TOK_UIDENT && yasc_peek(p, stop, &p) == '[' && yasc_peek(p, stop, NULL) != TOK_owned;
}

/* T, read after PREV (and PREV2) with P at the token after it: a yasc
   qualifier whose (...) follows -- `* borrows(x)`, `* takes(p)`,
   `struct T borrows(x)`, owned(fclose) -- as the parser reads them. */
static int yasc_qual_args(int t, int prev, int prev2, int ptr_quals, const int *p, const int *stop)
{
  const int *q;
  if (yasc_peek(p, stop, &q) != '(')
    return 0;
  if (t == TOK_owned)
    return yasc_peek(q, stop, &q) >= TOK_UIDENT && yasc_peek(q, stop, NULL) == ')';
  if (t == TOK_takes)
    return ptr_quals;
  if (t == TOK_borrows)
    return ptr_quals || ((prev2 == TOK_STRUCT || prev2 == TOK_UNION) && prev >= TOK_UIDENT);
  return 0;
}

/* The export just parsed: append its piece to the interface.
 * - an object: `extern` in front, initializers left out;
 * - a function definition: its head and ';';
 * - an inline definition: all of it, as `static inline`. */
static void yasc_export_finish(void)
{
  TokenString *str = yasc_pending;
  const int *p, *start, *stop;
  int level = 0, prev = 0, t, has_extern = 0, has_static = 0, c_proto;
  /* the C header leaves out a yasc qualifier's (...): armed by the
     qualifier, then the depth inside them */
  int prev2 = 0, ptr_quals = 0, c_arm = 0, c_skip = 0, c_const = 0, c_prev = 0;
  /* the C header leaves out a default argument (`T p = d`, default_arg.c):
     the level of its parameter list while in one */
  int c_dflt = 0;
  CValue cv;

  yasc_pending = NULL;
  if (yasc_pending_method == TOK___yasc_method_decl)
  {
    yasc_pending_method = 0;
    tok_str_free(str);
    return;
  }
  if (!yasc_iface)
    yasc_iface = tok_str_alloc();
  if (tcc_state->module_header_dir && !yasc_cheader)
    yasc_cheader = tok_str_alloc();
  if (yasc_pending_method)
  {
    /* importers register the method from its marker */
    tok_str_add(yasc_iface, TOK___yasc_method);
    tok_str_add(yasc_iface, yasc_iface_tag(yasc_pending_method_tag));
    tok_str_add(yasc_iface, yasc_pending_method_name);
    yasc_pending_method = 0;
  }
  else
  {
    /* a struct with methods: its piece leaves them out */
    TokenString *stripped = yasc_methods_strip(str);
    if (stripped)
    {
      tok_str_free(str);
      str = stripped;
    }
  }
  start = tok_str_buf(str);
  stop = start + str->len;

  for (p = start; p < stop;)
  {
    tok_get(&t, &p, &cv);
    if (t == TOK_EXTERN)
      has_extern = 1;
    else if (t == TOK_STATIC)
      has_static = 1;
  }
  if (yasc_export_object && !has_extern)
  {
    tok_str_add(yasc_iface, TOK_EXTERN);
    if (yasc_cheader)
      tok_str_add(yasc_cheader, TOK_EXTERN);
  }
  if (yasc_pending_end == YASC_END_INLINE && !has_static)
    tok_str_add(yasc_iface, TOK_STATIC);
  /* C callers of a plain `export inline` call the module's definition */
  c_proto = yasc_pending_end == YASC_END_INLINE && !has_static;

  /* the parameter lists open at each level (yasc_c_in): the '(' after a
     name or a ')' opens one; where the current parameter started, whether
     it says inout / out / drop / in, and whether it has had a '*' */
  uint32_t plist = 0;
  int pstart = 0, paccess = 0;
  /* struct and union bodies open at each level, and a struct or union
     keyword at SU_LEVEL still waiting for its body (yasc_iface_name) */
  uint32_t sbody = 0;
  int su_level = -1, su_body = 0, su_tag = 0;
  for (p = start; p < stop;)
  {
    const int in_body = yasc_pending_body_at >= 0 && p - start >= yasc_pending_body_at;
    tok_get(&t, &p, &cv);
    if (t == TOK_LINENUM)
    {
      tok_str_add2(yasc_iface, t, &cv);
      continue;
    }
    t &= ~SYM_FIELD;
    yasc_check_piece_name(t, prev, in_body);
    if (yasc_pending_end == YASC_END_INLINE && (prev == TOK_STRUCT || prev == TOK_UNION) && t >= TOK_UIDENT)
    {
      /* an inline body may reach into the struct: importers need its body */
      Sym *tag = struct_find(t);
      if (tag && yasc_private_tag(tag))
        tcc_error("an exported inline function uses %s %s, whose body is private: export the definition",
                  yasc_tag_kind(tag), get_tok_str(t, NULL));
    }
    if (level == 0 && t == '=' && yasc_pending_end == YASC_END_DECL)
    {
      /* an initializer: up to the next ',' or ';' of this level */
      int lv = 0;
      while (p < stop)
      {
        const int *q = p;
        tok_get(&t, &q, &cv);
        if (lv == 0 && (t == ',' || t == ';'))
          break;
        if (t == '{' || t == '(' || t == '[')
          lv++;
        else if (t == '}' || t == ')' || t == ']')
          lv--;
        p = q;
      }
      continue;
    }
    const int at_plist = !in_body && level > 0 && level < 32 && ((plist >> level) & 1);
    const int was_pstart = pstart;
    /* out / inout / drop: words where a parameter starts, or after its type
       before a handle's words (`int drop owned(close) fd`); names elsewhere */
    int pword = 0;
    if (at_plist && t >= TOK_out && t <= TOK_drop)
    {
      const int n = yasc_peek(p, stop, NULL);
      pword = was_pstart || (n >= TOK_owned && n <= TOK_maybe);
    }
    if (t == '(' && !in_body && level + 1 < 32)
    {
      plist = (plist & ~(1u << (level + 1))) | ((prev >= TOK_UIDENT || prev == ')') ? 1u << (level + 1) : 0);
      if ((plist >> (level + 1)) & 1)
        pstart = 1, paccess = 0;
    }
    else if (t == ',' && at_plist)
      pstart = 1, paccess = 0;
    else if (pword || (at_plist && was_pstart && t == TOK_in))
      paccess = 1;
    else if (at_plist && t == TOK_UNUSED1 && was_pstart)
      ; /* yasc `unused int x`: a parameter's declaration still starts */
    else
      pstart = 0;
    const int in_sbody = level < 32 && ((sbody >> level) & 1);
    /* after struct, union or enum: its tag (attributes may come between),
       then maybe its body */
    int is_tag = 0;
    if (t == TOK_STRUCT || t == TOK_UNION || t == TOK_ENUM)
      su_level = level, su_body = t != TOK_ENUM, su_tag = 1;
    else if (level == su_level && t == '{')
    {
      if (su_body && level + 1 < 32)
        sbody |= 1u << (level + 1);
      su_level = -1;
    }
    else if (level == su_level && su_tag && t >= TOK_UIDENT)
      is_tag = 1, su_tag = 0;
    else if (level == su_level && t < TOK_IDENT && t != ')' && t != ':' &&
             !(t == '(' && (prev == TOK_ATTRIBUTE1 || prev == TOK_ATTRIBUTE2 || prev == TOK_borrows)))
      su_level = -1;
    if (t == '{' || t == '(' || t == '[')
      level++;
    else if (t == '}' || t == ')' || t == ']')
    {
      if (level < 32)
        sbody &= ~(1u << level);
      level--;
    }
    tok_str_add2(yasc_iface, yasc_iface_name(t, prev, in_sbody, is_tag), &cv);
    const int prev_c = prev;
    prev = t;
    int c_drop = 0;
    if (c_arm)
    {
      c_arm = 0;
      c_skip = c_drop = 1; /* the '(' */
    }
    else if (c_skip)
    {
      c_drop = 1;
      c_skip += t == '(' ? 1 : t == ')' ? -1 : 0;
    }
    else if (yasc_cheader && yasc_qual_args(t, prev_c, prev2, ptr_quals, p, stop))
      c_arm = c_drop = 1;
    if (c_dflt)
    {
      if ((t == ',' && level == c_dflt) || (t == ')' && level == c_dflt - 1))
        c_dflt = 0;
      else
        c_drop = 1;
    }
    else if (!c_drop && t == '=' && at_plist)
      c_dflt = level, c_drop = 1;
    if (!c_drop)
      ptr_quals = t == '*' || (ptr_quals && yasc_ptr_qual(t));
    prev2 = prev_c;
    if (yasc_cheader && t == TOK_c_api && ptr_quals)
      tcc_error("-fmodule-header: c_api(...) in an exported declaration has no C header form here: declare it in "
                "a yasc header (tcc -yasc-c-header)");
    if (yasc_cheader && !c_drop && !(c_proto && (in_body || yasc_is_inline_kw(t))) &&
        !(t >= TOK_owned && t <= TOK_maybe) &&
        !pword && !((t == TOK_in || t == TOK_UNUSED1) && was_pstart && at_plist) &&
        /* `inout` before a function's type: its view result is written through (yasc only) */
        !(t == TOK_inout && !at_plist))
    {
      if (in_body && (t == TOK_defer || t == TOK_errdefer ||
                      (t == TOK_UNUSED1 && (prev_c == ';' || prev_c == '{' || prev_c == '}'))))
        tcc_error("-fmodule-header: an exported static inline function uses '%s', which C does not have",
                  get_tok_str(t, NULL));
      if (in_body && (prev_c == '.' || prev_c == TOK_ARROW) && yasc_method_name_known(t))
        tcc_error("-fmodule-header: an exported static inline function calls the method '%s': C has no method "
                  "calls, call the function TAG__%s",
                  get_tok_str(t, NULL), get_tok_str(t, NULL));
      /* a const already there (`const char * view s`): not twice */
      if (!c_const && at_plist && !paccess && c_prev != '(' && yasc_c_in(t, p, stop))
        tok_str_add(yasc_cheader, TOK_CONST1);
      tok_str_add2(yasc_cheader, t, &cv);
      if (t >= TOK_CONST1 && t <= TOK_CONST3)
        c_const = 1;
      else if (t == '*' || t == ',' || t == ';' || t == '(' || t == ')' || t == '[' || t == ']' || t == '{' ||
               t == '}' || t == '=')
        c_const = 0;
      c_prev = t;
    }
  }
  if (yasc_pending_end == YASC_END_HEAD)
    tok_str_add(yasc_iface, ';');
  if (yasc_cheader)
  {
    if (yasc_pending_end == YASC_END_HEAD || c_proto)
      tok_str_add(yasc_cheader, ';');
    tok_str_add(yasc_cheader, TOK_LINEFEED);
  }
  tok_str_free(str);
}

/* ------------------------------------------------------------------------- */
/* The interface file */

typedef struct YBuf
{
  unsigned char *b;
  size_t n, cap;
} YBuf;

static void yb_put(YBuf *y, const void *data, size_t n)
{
  if (y->n + n > y->cap)
  {
    y->cap = (y->n + n) * 2 + 256;
    y->b = tcc_realloc(y->b, y->cap);
  }
  memcpy(y->b + y->n, data, n);
  y->n += n;
}

static void yb_u32(YBuf *y, uint32_t v)
{
  unsigned char c[4] = {v & 0xff, (v >> 8) & 0xff, (v >> 16) & 0xff, v >> 24};
  yb_put(y, c, 4);
}

static void yb_str(YBuf *y, const char *s, int len)
{
  if (len < 0)
    len = strlen(s);
  yb_u32(y, len);
  yb_put(y, s, len);
}

/* what makes an interface from another compiler or ABI unusable */
void yasc_ymi_compiler_id(char *buf, int size)
{
  TCCState *s1 = tcc_state;
  snprintf(buf, size, "tcc %s ptr%d long%d ld%d uc%d fabi%d", TCC_VERSION, PTR_SIZE, LONG_SIZE, LDOUBLE_SIZE,
           s1->char_is_unsigned, s1->float_abi);
}

/* The token stream: punctuators and value tokens as they are (values in
 * words, strings with their size), identifiers and keywords as
 * TOK_IDENT + an index into the string table, since a unit numbers its
 * identifiers in the order it meets them. */
static void yasc_ymi_tokens(YBuf *strings, uint32_t *nb_strings, YBuf *words, uint32_t *nb_words)
{
  const int *p = tok_str_buf(yasc_iface), *stop = p + yasc_iface->len;
  int nb_ids = tok_ident - TOK_IDENT, *index = tcc_malloc(nb_ids * sizeof(int));
  uint32_t count = 0;
  int t;
  CValue cv;

  memset(index, -1, nb_ids * sizeof(int));
  *nb_strings = 0;
  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    t &= ~SYM_FIELD;
    if (t >= TOK_IDENT)
    {
      int *slot = &index[t - TOK_IDENT];
      if (*slot < 0)
      {
        *slot = (*nb_strings)++;
        yb_str(strings, get_tok_str(t, NULL), -1);
      }
      yb_u32(words, TOK_IDENT + *slot), count++;
      continue;
    }
    yb_u32(words, t), count++;
    switch (t)
    {
#if LONG_SIZE == 4
    case TOK_CLONG:
    case TOK_CULONG:
#endif
    case TOK_CINT:
    case TOK_CUINT:
    case TOK_CCHAR:
    case TOK_LCHAR:
    case TOK_CINT_I:
    case TOK_LINENUM:
    case TOK_PACK_REPLAY:
      yb_u32(words, (uint32_t)cv.i), count++;
      break;
    case TOK_CFLOAT:
    case TOK_CFLOAT_I:
      yb_u32(words, (uint32_t)cv.tab[0]), count++;
      break;
#if LONG_SIZE == 8
    case TOK_CLONG:
    case TOK_CULONG:
#endif
    case TOK_CLLONG:
    case TOK_CULLONG:
      yb_u32(words, (uint32_t)cv.i), yb_u32(words, (uint32_t)(cv.i >> 32)), count += 2;
      break;
    case TOK_CDOUBLE:
    case TOK_CDOUBLE_I:
    case TOK_CLDOUBLE:
    case TOK_CLDOUBLE_I:
    {
      /* the target's long double is a double */
      double d = (t == TOK_CLDOUBLE || t == TOK_CLDOUBLE_I) ? (double)cv.ld : cv.d;
      uint64_t u;
      memcpy(&u, &d, 8);
      yb_u32(words, (uint32_t)u), yb_u32(words, (uint32_t)(u >> 32)), count += 2;
      break;
    }
    case TOK_STR:
    case TOK_LSTR:
    case TOK_PPNUM:
    case TOK_PPSTR:
    {
      int nw = (cv.str.size + 3) / 4;
      uint32_t zero = 0;
      yb_u32(words, cv.str.size), count++;
      yb_put(words, cv.str.data, cv.str.size);
      yb_put(words, &zero, nw * 4 - cv.str.size);
      count += nw;
      break;
    }
    default:
      break;
    }
  }
  tcc_free(index);
  *nb_words = count;
}

/* DIR/a/b.EXT for module a.b; DIR is the one given, else the first
   -fmodule-dir=, else the object's directory */
static char *yasc_ymi_path(TCCState *s1, const char *dir, const char *ext)
{
  CString cs;
  const char *m;
  char *path;

  cstr_new(&cs);
  if (dir)
    cstr_cat(&cs, dir, -1);
  else if (s1->nb_module_dirs)
    cstr_cat(&cs, s1->module_dirs[0], -1);
  else if (s1->outfile && tcc_basename(s1->outfile) != s1->outfile)
    cstr_cat(&cs, s1->outfile, tcc_basename(s1->outfile) - s1->outfile - 1);
  else
    cstr_ccat(&cs, '.');
  cstr_ccat(&cs, '/');
  for (m = s1->yasc_module; *m; m++)
    cstr_ccat(&cs, *m == '.' ? '/' : *m);
  cstr_cat(&cs, ext, -1);
  cstr_ccat(&cs, 0);
  path = tcc_strdup(cs.data);
  cstr_free(&cs);
  return path;
}

static void yasc_mkdirs(char *path)
{
  char *p;
  for (p = path + 1; *p; p++)
  {
    if (*p != '/')
      continue;
    *p = 0;
#ifdef _WIN32
    mkdir(path);
#else
    mkdir(path, 0777);
#endif
    *p = '/';
  }
}

/* Is the file at PATH exactly these bytes? */
static int yasc_same_file(const char *path, const YBuf *y)
{
  FILE *f = fopen(path, "rb");
  int same = 0;
  if (f)
  {
    unsigned char *old = tcc_malloc(y->n + 1);
    same = fread(old, 1, y->n + 1, f) == y->n && !memcmp(old, y->b, y->n);
    tcc_free(old);
    fclose(f);
  }
  return same;
}

/* Write OUT to PATH through a temporary and a rename, and only when the bytes
   differ: an unchanged file keeps its time, so make rebuilds nothing. */
static void yasc_write_if_changed(const char *path, const YBuf *out, const char *what)
{
  char *dir = tcc_strdup(path), *tmp;
  FILE *f;

  if (yasc_same_file(path, out))
  {
    tcc_free(dir);
    return;
  }
  yasc_mkdirs(dir);
  tcc_free(dir);
  tmp = tcc_malloc(strlen(path) + 32);
  sprintf(tmp, "%s.%d.tmp", path, (int)getpid());
  f = fopen(tmp, "wb");
  if (!f || fwrite(out->b, 1, out->n, f) != out->n || fclose(f) != 0 || rename(tmp, path) != 0)
  {
    if (f)
      remove(tmp);
    tcc_error_noabort("cannot write the %s '%s'", what, path);
  }
  tcc_free(tmp);
}

static void yasc_ymi_write(TCCState *s1)
{
  YBuf out = {0}, strings = {0}, words = {0};
  uint32_t nb_strings, nb_words;
  char id[128], *path;
  int i;

  yasc_ymi_compiler_id(id, sizeof id);
  if (!yasc_iface)
    yasc_iface = tok_str_alloc();
  yasc_ymi_tokens(&strings, &nb_strings, &words, &nb_words);

  yb_put(&out, "YMI1", 4);
  yb_u32(&out, 3); /* format version: 2 = exports as MODULE.name, 3 = "+NAME" re-exports */
  yb_str(&out, id, -1);
  yb_str(&out, s1->yasc_module, -1);
  yb_str(&out, yasc_module_src ? yasc_module_src : "", -1);
  yb_u32(&out, s1->nb_yasc_includes);
  for (i = 0; i < s1->nb_yasc_includes; i++)
    yb_str(&out, s1->yasc_includes[i], -1);
  yb_u32(&out, nb_yasc_module_imports);
  for (i = 0; i < nb_yasc_module_imports; i++)
    yb_str(&out, yasc_module_imports[i], -1);
  yb_u32(&out, nb_strings);
  yb_put(&out, strings.b, strings.n);
  yb_u32(&out, nb_words);
  yb_put(&out, words.b, words.n);
  tcc_free(strings.b);
  tcc_free(words.b);

  path = yasc_ymi_path(s1, NULL, ".ymi");
  /* an edited function body leaves the bytes alone: no importer rebuilds */
  yasc_write_if_changed(path, &out, "module interface");
  tcc_free(path);
  tcc_free(out.b);
}

/* ------------------------------------------------------------------------- */
/* -fmodule-header=DIR: DIR/a/b.h, the interface for C callers */

/* a token as C source text */
static void yasc_c_token(CString *cs, int t, CValue *cv)
{
  char num[64];
  const char *suffix = "";

  switch (t)
  {
  case TOK_CFLOAT:
    snprintf(num, sizeof num, "%.9g", (double)cv->f);
    suffix = "f";
    break;
  case TOK_CDOUBLE:
    snprintf(num, sizeof num, "%.17g", cv->d);
    break;
  case TOK_CLDOUBLE:
    snprintf(num, sizeof num, "%.17g", (double)cv->ld);
    suffix = "L";
    break;
  case TOK_CFLOAT_I:
  case TOK_CDOUBLE_I:
  case TOK_CLDOUBLE_I:
  case TOK_CINT_I:
    tcc_error("-fmodule-header: an imaginary constant in an export");
  default:
    if (t >= TOK_IDENT && t < SYM_FIRST_ANOM)
    {
      /* another module's export, M.name: C knows it as name */
      const char *n = get_tok_str(t, NULL), *d = strrchr(n, '.');
      cstr_cat(cs, d ? d + 1 : n, -1);
      return;
    }
    cstr_cat(cs, get_tok_str(t, cv), -1);
    switch (t)
    {
    case TOK_CUINT:
      cstr_cat(cs, "u", -1);
      break;
    case TOK_CLONG:
      cstr_cat(cs, "l", -1);
      break;
    case TOK_CULONG:
      cstr_cat(cs, "ul", -1);
      break;
    case TOK_CLLONG:
      cstr_cat(cs, "ll", -1);
      break;
    case TOK_CULLONG:
      cstr_cat(cs, "ull", -1);
      break;
    }
    return;
  }
  /* a floating constant needs its point: 1e+30 has one, 2 does not */
  if (!strpbrk(num, ".eEn"))
    strcat(num, ".0");
  cstr_cat(cs, num, -1);
  cstr_cat(cs, suffix, -1);
}

/* The tokens as C: an export per line, a body's statements one per line */
static void yasc_c_text(CString *cs, TokenString *str)
{
  const int *p = tok_str_buf(str), *stop = p + str->len;
  int t, prev = TOK_LINEFEED, braces = 0, parens = 0, line_start = 1, i;
  CValue cv;

  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    if (t == TOK_LINEFEED)
    {
      cstr_ccat(cs, '\n');
      line_start = 1;
      prev = t;
      continue;
    }
    if (t == '}' && braces > 0)
    {
      braces--;
      if (!line_start)
        cstr_ccat(cs, '\n'), line_start = 1;
    }
    if (line_start)
    {
      for (i = 0; i < braces; i++)
        cstr_cat(cs, "  ", -1);
    }
    else if (prev != '(' && prev != '[' && prev != '.' && prev != TOK_ARROW && t != ',' && t != ';' && t != ')' &&
             t != ']' && t != '.' && t != TOK_ARROW && !((t == '(' || t == '[') && prev >= TOK_IDENT))
      cstr_ccat(cs, ' ');
    line_start = 0;
    yasc_c_token(cs, t, &cv);
    if (t == '(')
      parens++;
    else if (t == ')')
      parens--;
    /* a new line after a body's '{' and after each of its statements */
    if ((t == '{' && ++braces) || (t == ';' && braces > 0 && parens == 0))
    {
      cstr_ccat(cs, '\n');
      line_start = 1;
    }
    prev = t;
  }
}

static void yasc_header_write(TCCState *s1)
{
  CString cs;
  YBuf out = {0};
  char *path, *guard;
  const char *m;
  int i;

  if (!yasc_cheader)
    yasc_cheader = tok_str_alloc();
  path = yasc_ymi_path(s1, s1->module_header_dir, ".h");
  cstr_new(&cs);
  cstr_printf(&cs, "/* C header of yasc module %s (%s), written by tcc -fmodule-header.\n"
                   "   Do not edit: it is written again when the module's interface changes. */\n",
              s1->yasc_module, yasc_module_src ? tcc_basename(yasc_module_src) : "?");
  guard = tcc_malloc(strlen(s1->yasc_module) + 1);
  for (i = 0, m = s1->yasc_module; *m; m++)
    guard[i++] = *m == '.' ? '_' : toupper((unsigned char)*m);
  guard[i] = 0;
  cstr_printf(&cs, "#ifndef YASC_MODULE_%s_H\n#define YASC_MODULE_%s_H\n", guard, guard);
  tcc_free(guard);
  for (i = 0; i < s1->nb_yasc_includes; i++)
  {
    const char *h = s1->yasc_includes[i];
    cstr_printf(&cs, h[0] == '<' ? "#include %s\n" : "#include \"%s\"\n", h);
  }
  /* the headers of the modules it imports, from the same -fmodule-header= */
  for (i = 0; i < nb_yasc_module_imports; i++)
  {
    cstr_cat(&cs, "#include <", -1);
    for (m = yasc_module_imports[i] + (yasc_module_imports[i][0] == '+'); *m; m++)
      cstr_ccat(&cs, *m == '.' ? '/' : *m);
    cstr_cat(&cs, ".h>\n", -1);
  }
  /* the `#pragma yasc c_header` blocks, as they are written (tccpp.c) */
  if (s1->yasc_c_header_text.size)
  {
    cstr_cat(&cs, "\n", -1);
    cstr_cat(&cs, s1->yasc_c_header_text.data, s1->yasc_c_header_text.size);
  }
  /* yasc code including the header imports the module instead: the
     declarations with their qualifiers (tccpp.c pp_yasc_import) */
  cstr_printf(&cs, "\n#ifdef __YASC__\n#pragma yasc import %s\n#else\n", s1->yasc_module);
  yasc_c_text(&cs, yasc_cheader);
  cstr_cat(&cs, "#endif\n\n#endif\n", -1);
  yb_put(&out, cs.data, cs.size);
  cstr_free(&cs);
  yasc_write_if_changed(path, &out, "module header");
  tcc_free(path);
  tcc_free(out.b);
}

/* ------------------------------------------------------------------------- */

/* The unit was parsed: -Wimplicit-module-import for each module a header the
   main file #included imported, unless the file imports it itself too (the
   import may come after the #include).  The warning names the #include line. */
void yasc_implicit_import_warnings(TCCState *s1)
{
  int i, j, saved_line;

  if (!nb_yasc_implicit_imports || !file)
    return;
  saved_line = file->line_num;
  for (i = 0; i < nb_yasc_implicit_imports; i++)
  {
    const char *name = yasc_implicit_imports[i], *header = name + strlen(name) + 1;
    for (j = 0; j < nb_yasc_explicit_imports; j++)
      if (!strcmp(yasc_explicit_imports[j], name))
        break;
    if (j < nb_yasc_explicit_imports)
      continue;
    for (j = 0; j < i; j++)
      if (!strcmp(yasc_implicit_imports[j], name))
        break;
    if (j < i)
      continue;
    file->line_num = yasc_implicit_lines[i];
    tcc_warning_c(warn_implicit_module_import)("#include of '%s' imports module %s: write 'import %s *;'", header,
                                               name, name);
  }
  file->line_num = saved_line;
}

/* The unit was parsed: check every export again (a struct defined after the
   export that uses it) and write the interface. */
void yasc_module_finish(TCCState *s1)
{
  int i;

  if (yasc_pending)
    yasc_export_finish();
  if (!s1->yasc_module)
    return;
  for (i = 0; i < nb_yasc_exports; i++)
  {
    Sym *s = yasc_exports[i];
    if (s->v & SYM_STRUCT)
    {
      if (!IS_ENUM(s->type.t))
        yasc_check_export_members(s);
    }
    else
      yasc_check_type(&s->type, s->v, !(s->type.t & VT_TYPEDEF) || (s->type.t & VT_BTYPE) != VT_STRUCT);
  }
  /* -fsyntax-only writes nothing: an editor checking an unsaved buffer would
     leave an interface in its working directory for later imports to find */
  if (!s1->nb_errors && !s1->syntax_only)
    yasc_ymi_write(s1);
  if (!s1->nb_errors && !s1->syntax_only && s1->module_header_dir)
    yasc_header_write(s1);
  /* the namespaces stay: bodies saved for later (deferred, inline, late
     re-optimization) are compiled after this and still name `import M *`
     exports plainly; the next unit's start resets them */
  yasc_module_reset_keep_ns();
}

/* The end of a module unit: all but the namespaces */
static void yasc_module_reset_keep_ns(void)
{
  if (yasc_pending)
    tok_str_free(yasc_pending);
  if (yasc_iface)
    tok_str_free(yasc_iface);
  if (yasc_cheader)
    tok_str_free(yasc_cheader);
  yasc_pending = yasc_iface = yasc_cheader = NULL;
  /* the Syms belong to the symbol table: free only the array */
  tcc_free(yasc_exports);
  yasc_exports = NULL;
  nb_yasc_exports = 0;
  tcc_free(yasc_module_src);
  yasc_module_src = NULL;
  yasc_exporting = 0;
  dynarray_reset(&yasc_imported, &nb_yasc_imported);
  dynarray_reset(&yasc_module_imports, &nb_yasc_module_imports);
  yasc_import_depth = 0;
  yasc_pending_method = 0;
}

/* A new unit */
void yasc_module_reset(void)
{
  yasc_module_reset_keep_ns();
  yasc_ns_reset();
  dynarray_reset(&yasc_implicit_imports, &nb_yasc_implicit_imports);
  tcc_free(yasc_implicit_lines);
  yasc_implicit_lines = NULL;
  dynarray_reset(&yasc_explicit_imports, &nb_yasc_explicit_imports);
}

/* ------------------------------------------------------------------------- */
/* Reading interfaces: `import NAME;` */

typedef struct YRead
{
  const unsigned char *p, *end;
  const char *path;
} YRead;

static void yr_bad(YRead *r)
{
  tcc_error("'%s' is damaged or not a module interface", r->path);
}

static uint32_t yr_u32(YRead *r)
{
  uint32_t v;
  if (r->end - r->p < 4)
    yr_bad(r);
  v = r->p[0] | r->p[1] << 8 | r->p[2] << 16 | (uint32_t)r->p[3] << 24;
  r->p += 4;
  return v;
}

static const char *yr_bytes(YRead *r, uint32_t n)
{
  const char *s = (const char *)r->p;
  if ((uint32_t)(r->end - r->p) < n)
    yr_bad(r);
  r->p += n;
  return s;
}

/* a str as a new NUL-terminated string */
static char *yr_strdup(YRead *r)
{
  uint32_t n = yr_u32(r);
  const char *s = yr_bytes(r, n);
  char *d = tcc_malloc(n + 1);
  memcpy(d, s, n);
  d[n] = 0;
  return d;
}

static int yasc_import_state(const char *name)
{
  int i;
  for (i = 0; i < nb_yasc_imported; i++)
    if (!strcmp(yasc_imported[i] + 1, name))
      return yasc_imported[i][0];
  return 0;
}

static void yasc_import_mark(const char *name, char state)
{
  int i;
  char *e;
  for (i = 0; i < nb_yasc_imported; i++)
    if (!strcmp(yasc_imported[i] + 1, name))
    {
      yasc_imported[i][0] = state;
      return;
    }
  e = tcc_malloc(strlen(name) + 2);
  e[0] = state;
  strcpy(e + 1, name);
  dynarray_add(&yasc_imported, &nb_yasc_imported, e);
}

/* Look for a/b.ymi in each -fmodule-dir=, the object's directory, the -I
   paths, then the system include directories (-isystem, the sysroot's
   usr/include): an installed library's interfaces sit next to its headers. */
static char *yasc_ymi_find(TCCState *s1, const char *name)
{
  CString rel, cand;
  const char *m;
  char *found = NULL;
  int i, n = s1->nb_module_dirs + 1 + s1->nb_include_paths + s1->nb_sysinclude_paths;

  cstr_new(&rel);
  for (m = name; *m; m++)
    cstr_ccat(&rel, *m == '.' ? '/' : *m);
  cstr_cat(&rel, ".ymi", -1);
  cstr_ccat(&rel, 0);
  cstr_new(&cand);
  for (i = 0; i < n && !found; i++)
  {
    cstr_reset(&cand);
    if (i < s1->nb_module_dirs)
      cstr_cat(&cand, s1->module_dirs[i], -1);
    else if (i == s1->nb_module_dirs)
    {
      if (s1->outfile && tcc_basename(s1->outfile) != s1->outfile)
        cstr_cat(&cand, s1->outfile, tcc_basename(s1->outfile) - s1->outfile - 1);
      else
        cstr_ccat(&cand, '.');
    }
    else if (i < s1->nb_module_dirs + 1 + s1->nb_include_paths)
      cstr_cat(&cand, s1->include_paths[i - s1->nb_module_dirs - 1], -1);
    else
      cstr_cat(&cand, s1->sysinclude_paths[i - s1->nb_module_dirs - 1 - s1->nb_include_paths], -1);
    cstr_ccat(&cand, '/');
    cstr_cat(&cand, rel.data, -1);
    cstr_ccat(&cand, 0);
    if (access(cand.data, R_OK) == 0)
      found = tcc_strdup(cand.data);
  }
  cstr_free(&cand);
  cstr_free(&rel);
  return found;
}

static unsigned char *yasc_read_file(const char *path, size_t *size)
{
  FILE *f = fopen(path, "rb");
  unsigned char *b;
  long n;
  if (!f)
    return NULL;
  if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0)
  {
    fclose(f);
    return NULL;
  }
  b = tcc_malloc(n ? n : 1);
  if (fread(b, 1, n, f) != (size_t)n)
  {
    tcc_free(b);
    b = NULL;
  }
  fclose(f);
  *size = n;
  return b;
}

/* The token words: back to a token string of this unit, ending in TOK_EOF */
static TokenString *yr_tokens(YRead *r, int *ids, uint32_t nb_ids)
{
  TokenString *str = tok_str_alloc();
  uint32_t nb_words = yr_u32(r), w;
  const unsigned char *words_end;
  CValue cv;

  if ((uint32_t)(r->end - r->p) / 4 < nb_words)
    yr_bad(r);
  words_end = r->p + 4 * (size_t)nb_words;
  while (r->p < words_end)
  {
    w = yr_u32(r);
    if (w >= TOK_IDENT)
    {
      if (w - TOK_IDENT >= nb_ids)
        yr_bad(r);
      tok_str_add(str, ids[w - TOK_IDENT]);
      continue;
    }
    switch (w)
    {
#if LONG_SIZE == 4
    case TOK_CLONG:
    case TOK_CULONG:
#endif
    case TOK_CINT:
    case TOK_CUINT:
    case TOK_CCHAR:
    case TOK_LCHAR:
    case TOK_CINT_I:
    case TOK_LINENUM:
    case TOK_PACK_REPLAY:
    {
      uint32_t v = yr_u32(r);
      cv.i = (w == TOK_CUINT || w == TOK_CULONG) ? (uint64_t)v : (uint64_t)(int64_t)(int32_t)v;
      break;
    }
    case TOK_CFLOAT:
    case TOK_CFLOAT_I:
      cv.tab[0] = yr_u32(r);
      break;
#if LONG_SIZE == 8
    case TOK_CLONG:
    case TOK_CULONG:
#endif
    case TOK_CLLONG:
    case TOK_CULLONG:
    {
      uint64_t lo = yr_u32(r);
      cv.i = lo | (uint64_t)yr_u32(r) << 32;
      break;
    }
    case TOK_CDOUBLE:
    case TOK_CDOUBLE_I:
    case TOK_CLDOUBLE:
    case TOK_CLDOUBLE_I:
    {
      uint64_t u = yr_u32(r);
      double d;
      u |= (uint64_t)yr_u32(r) << 32;
      memcpy(&d, &u, 8);
      if (w == TOK_CLDOUBLE || w == TOK_CLDOUBLE_I)
        cv.ld = d;
      else
        cv.d = d;
      break;
    }
    case TOK_STR:
    case TOK_LSTR:
    case TOK_PPNUM:
    case TOK_PPSTR:
      cv.str.size = yr_u32(r);
      cv.str.data = (char *)yr_bytes(r, (cv.str.size + 3) & ~3u);
      break;
    default:
      if (TOK_HAS_VALUE(w) || w == 0 || w == TOK_EOF)
        yr_bad(r);
      tok_str_add(str, w);
      continue;
    }
    tok_str_add2(str, w, &cv);
  }
  if (r->p != words_end)
    yr_bad(r);
  tok_str_add(str, TOK_EOF);
  return str;
}

/* Load module NAME's interface into this unit: its imports first, then the
 * headers it included (a small buffer of #include lines, pushed like an
 * included file, parsed up to the __yasc_import_end it ends with), then its
 * tokens, replayed into decl() up to TOK_EOF.  Both sit above the importer's
 * file on the include stack, so nothing they declare is the importer's own.
 * Tokens replayed from a string are never macro-expanded: the importer's
 * macros cannot change the interface. */
/* NAME among the unit's own imports; REEXPORT marks it "+NAME" */
static void yasc_module_import_add(const char *name, int reexport)
{
  int i;
  for (i = 0; i < nb_yasc_module_imports; i++)
  {
    char *e = yasc_module_imports[i];
    if (!strcmp(e + (e[0] == '+'), name))
    {
      if (reexport && e[0] != '+')
      {
        yasc_module_imports[i] = tcc_malloc(strlen(name) + 2);
        yasc_module_imports[i][0] = '+';
        strcpy(yasc_module_imports[i] + 1, name);
        tcc_free(e);
      }
      return;
    }
  }
  if (reexport)
  {
    char *e = tcc_malloc(strlen(name) + 2);
    e[0] = '+';
    strcpy(e + 1, name);
    dynarray_add(&yasc_module_imports, &nb_yasc_module_imports, e);
  }
  else
    dynarray_add(&yasc_module_imports, &nb_yasc_module_imports, tcc_strdup(name));
}

/* yasc_import reads a dependency VIA re-exports */
static int yasc_import_reexp_edge;

/* " (through #include \"H\")" when a module's C header asked for the import */
static const char *yasc_pragma_note(char *buf, int size)
{
  if (!yasc_pragma_header)
    return "";
  snprintf(buf, size, " (its C header '%s' was #included, which imports it)", yasc_pragma_header);
  return buf;
}

/* Load module NAME's interface.  VIA: the module whose interface depends on
   it, "" for `#pragma yasc import` (a module's C header), NULL for the unit's
   own `import`. */
static YascLoaded *yasc_import(TCCState *s1, const char *name, const char *via)
{
  char id[128], *path, *src, *mod, *got_id, note[512];
  YascLoaded **reexp = NULL;
  int nb_reexp = 0, reexp_edge = yasc_import_reexp_edge;
  unsigned char *buf;
  size_t size;
  YRead r;
  uint32_t i, n, nb_ids;
  int *ids, saved_tok;
  YascLoaded *loaded;
  size_t name_len;
  CValue saved_tokc;
  CString text;
  TokenString *body;

  yasc_import_reexp_edge = 0;
  switch (yasc_import_state(name))
  {
  case 'D':
    return yasc_loaded_find(name);
  case 'L':
    if (via && via[0])
      tcc_error("modules import each other: '%s' imports '%s', which is still being imported%s", via, name,
                yasc_pragma_note(note, sizeof note));
    tcc_error("modules import each other: '%s' is still being imported%s", name, yasc_pragma_note(note, sizeof note));
  }
  if (s1->yasc_module && !strcmp(name, s1->yasc_module))
  {
    /* a part of an umbrella module importing the umbrella (or #including
       its C header, `#pragma yasc import`) */
    if (via && via[0] && reexp_edge)
      tcc_error("module '%s' re-exports '%s', the module being compiled: a part of an umbrella cannot import "
                "it%s; import the modules it needs instead",
                via, name, yasc_pragma_note(note, sizeof note));
    if (via && via[0])
      tcc_error("modules import each other: '%s' imports '%s', the module being compiled%s", via, name,
                yasc_pragma_note(note, sizeof note));
    /* its header came inside another the file #included: an umbrella's,
       which includes its parts' headers */
    if (via && s1->include_stack_ptr - s1->include_stack >= 2)
      tcc_error("module '%s' imports itself: the C header '%s' #included here brings its own header '%s'; a part "
                "of an umbrella cannot include the umbrella's header: import the modules it needs instead",
                name, s1->include_stack[1]->filename, yasc_pragma_header ? yasc_pragma_header : "?");
    if (via)
      tcc_error("module '%s' imports itself: '%s' is its own C header, which a module does not #include", name,
                yasc_pragma_header ? yasc_pragma_header : "?");
    tcc_error("module '%s' imports itself", name);
  }
  if (!via && s1->yasc_module)
    yasc_module_import_add(name, 0);
  yasc_import_mark(name, 'L');

  path = yasc_ymi_find(s1, name);
  if (!path)
  {
    const size_t n = strlen(name);
    /* stdlib.mkstemp needs stdlib: if stdlib re-exports it, that is a cycle */
    if (s1->yasc_module && !strncmp(s1->yasc_module, name, n) && s1->yasc_module[n] == '.')
      tcc_error("module '%s' not found%s: if it re-exports '%s', the module being compiled, a part of an umbrella "
                "cannot import it; import the modules it needs instead",
                name, yasc_pragma_note(note, sizeof note), s1->yasc_module);
    tcc_error("module '%s' not found%s: compile it first (its interface is looked for in -fmodule-dir=, the "
              "object's directory, -I and the system include directories)",
              name, yasc_pragma_note(note, sizeof note));
  }
  buf = yasc_read_file(path, &size);
  if (!buf)
    tcc_error("cannot read the module interface '%s'", path);
  if (s1->gen_deps)
    dynarray_add(&s1->target_deps, &s1->nb_target_deps, tcc_strdup(path));
  r.p = buf;
  r.end = buf + size;
  r.path = path;

  if (size < 8 || memcmp(buf, "YMI1", 4))
    yr_bad(&r);
  r.p += 4;
  if (yr_u32(&r) != 3)
    tcc_error("'%s' has another interface format version: rebuild module '%s'", path, name);
  yasc_ymi_compiler_id(id, sizeof id);
  got_id = yr_strdup(&r);
  if (strcmp(got_id, id))
    tcc_error("'%s' was built by another compiler or for another ABI (%s, here %s): rebuild module '%s'", path,
              got_id, id, name);
  tcc_free(got_id);
  mod = yr_strdup(&r);
  if (strcmp(mod, name))
    tcc_error("'%s' is the interface of module '%s', not '%s'", path, mod, name);
  tcc_free(mod);
  src = yr_strdup(&r);

  /* the headers, as #include lines, then the end marker */
  cstr_new(&text);
  n = yr_u32(&r);
  for (i = 0; i < n; i++)
  {
    char *h = yr_strdup(&r);
    if (h[0] == '<')
      cstr_printf(&text, "#include %s\n", h);
    else
      cstr_printf(&text, "#include \"%s\"\n", h);
    tcc_free(h);
  }
  cstr_cat(&text, "__yasc_import_end\n", -1);

  /* the modules it imports come first; "+NAME": it re-exports NAME */
  n = yr_u32(&r);
  for (i = 0; i < n; i++)
  {
    char *dep = yr_strdup(&r);
    const int re = dep[0] == '+';
    YascLoaded *d;
    const char *saved_header = yasc_pragma_header;
    yasc_import_reexp_edge = re;
    d = yasc_import(s1, dep + re, name);
    yasc_pragma_header = saved_header;
    if (re)
      dynarray_add(&reexp, &nb_reexp, d);
    tcc_free(dep);
  }

  nb_ids = yr_u32(&r);
  if ((size_t)(r.end - r.p) / 4 < nb_ids)
    yr_bad(&r);
  ids = tcc_malloc((nb_ids ? nb_ids : 1) * sizeof(int));
  loaded = tcc_mallocz(sizeof *loaded);
  loaded->name = tcc_strdup(name);
  loaded->reexp = reexp;
  loaded->nb_reexp = nb_reexp;
  name_len = strlen(name);
  loaded->first = tok_alloc(name, strchr(name, '.') ? strchr(name, '.') - name : (int)name_len)->tok;
  for (i = 0; i < nb_ids; i++)
  {
    uint32_t len = yr_u32(&r);
    const char *s = yr_bytes(&r, len);
    ids[i] = tok_alloc(s, len)->tok;
    /* NAME.x: an export of this module (the writer spells them so) */
    if (len > name_len + 1 && !memcmp(s, name, name_len) && s[name_len] == '.' &&
        !memchr(s + name_len + 1, '.', len - name_len - 1))
    {
      if (!(loaded->nb_own & (loaded->nb_own - 1)))
        loaded->own = tcc_realloc(loaded->own, (loaded->nb_own ? 2 * loaded->nb_own : 1) * sizeof(int));
      loaded->own[loaded->nb_own++] = ids[i];
    }
  }
  dynarray_add(&yasc_loaded, &nb_yasc_loaded, loaded);
  yasc_ns_active = 1;
  for (i = 0; i < (uint32_t)loaded->nb_own; i++)
    *yasc_plain_slot(&yasc_export_map, &yasc_export_len, yasc_ns_plain_tok(loaded->own[i])) = loaded->own[i];
  body = yr_tokens(&r, ids, nb_ids);
  tcc_free(ids);
  if (r.p != r.end)
    yr_bad(&r);
  tcc_free(buf);

  saved_tok = tok;
  saved_tokc = tokc;
  if (s1->include_stack_ptr >= s1->include_stack + INCLUDE_STACK_SIZE)
    tcc_error("imports nested too deep");
  /* "In file included from F:N" prints the line before the includer's:
     an #include has read its newline, an import has not */
  file->line_num++;
  *s1->include_stack_ptr++ = file;
  /* the interface is yasc -- and so is every body saved from it and compiled
     later (an `export inline`), which tcc_yasc_file finds by this name; the
     headers it includes are what they are */
  tcc_yasc_mark_file(s1, src[0] ? src : path);
  tcc_open_bf(s1, src[0] ? src : path, text.size);
  memcpy(file->buffer, text.data, text.size);
  cstr_free(&text);
  tcc_free(src);
  yasc_import_depth++;
  next();
  decl(VT_CONST); /* the headers, up to __yasc_import_end */
  begin_macro(body, 1);
  next();
  decl(VT_CONST); /* the interface, up to TOK_EOF */
  end_macro();
  yasc_import_depth--;
  tcc_close();
  s1->include_stack_ptr--;
  file->line_num--;
  tok = saved_tok;
  tokc = saved_tokc;
  yasc_import_mark(name, 'D');
  tcc_free(path);
  return loaded;
}

/* ------------------------------------------------------------------------- */
/* -fmodule-deps: what a file is and what it imports, without compiling it */

/* Print `module NAME` and `import NAME` lines for the file: one for each
 * such declaration of the main file at nesting level 0, after #if and macro
 * expansion (the file is preprocessed, nothing is parsed or imported, so no
 * interface needs to exist yet).  With several input files, a `file PATH`
 * line comes first.  A build orders its compiles by these lines: a module
 * before the files that import it. */
ST_FUNC void yasc_module_scan(TCCState *s1)
{
  FILE *out = s1->ppfp ? s1->ppfp : stdout;
  const int saved_output_type = s1->output_type;
  int level = 0, at_start = 1;

  /* the input file, under the <command line> buffer of predefines */
  if (s1->nb_files > 1)
    fprintf(out, "file %s\n", file->prev ? file->prev->filename : file->filename);
  /* -fmodule-deps runs as -E, which hands #pragma lines back as tokens for
     its output: read the file as a compile would */
  s1->output_type = TCC_OUTPUT_OBJ;
  parse_flags = PARSE_FLAG_PREPROCESS;
  next();
  while (tok != TOK_EOF)
  {
    const int t = tok;
    /* `#pragma yasc import M` in an #include'd module header */
    if (t == TOK___yasc_pragma_import)
    {
      next();
      if (tok == TOK_STR)
        fprintf(out, "import %s\n", (char *)tokc.str.data);
      next();
      continue;
    }
    if (at_start && level == 0 && s1->yasc && yasc_in_main_file() && (t == TOK_module || t == TOK_import))
    {
      char *name;
      next();
      name = yasc_module_name();
      /* import NAME as ID; / import NAME *; */
      if (t == TOK_import && yasc_is_word(tok, "as"))
      {
        next();
        if (tok >= TOK_UIDENT)
          next();
      }
      else if (t == TOK_import && tok == '*')
        next();
      if (tok == ';')
        fprintf(out, "%s %s\n", t == TOK_module ? "module" : "import", name);
      tcc_free(name);
      at_start = 0;
      continue;
    }
    at_start = 0;
    if (t == '{' || t == '(' || t == '[')
      level++;
    else if (t == '}' || t == ')' || t == ']')
    {
      if (--level == 0 && t == '}')
        at_start = 1;
    }
    else if (t == ';' && level == 0)
      at_start = 1;
    next();
  }
  s1->output_type = saved_output_type;
}
