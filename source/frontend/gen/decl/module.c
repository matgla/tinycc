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
 * docs/yasc/modules.md has the design.  A file that starts with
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
#include <fcntl.h>
#include <sys/stat.h>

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
/* Export levels.  `export public { ... }` holds what the installed C header
   declares (DIR/a/b.h), `export private { ... }` (or `export { ... }`, or an
   `export DECL;` line) what the internal one does (DIR/private/a/__b.h).  A
   module may have both blocks: the private header then includes the public
   one and adds the rest.  yasc importers see both (the levels only place the
   C declarations).  yasc_cheader holds the private level's C text,
   yasc_cheader_pub the public one's. */
#define YASC_LVL_PRIVATE 1
#define YASC_LVL_PUBLIC 2
static TokenString *yasc_cheader_pub;
static int yasc_levels_used; /* YASC_LVL_* bits: a block of that level, or an export */
static int yasc_blocks_seen; /* YASC_LVL_* bits: the export blocks written */
static int yasc_pending_level; /* the export being parsed */
/* the export being checked is a public one: what it names must be public too */
static int yasc_check_pub;
/* modules re-exported by `import M;` inside `export private { ... }` */
static char **yasc_priv_reexports;
static int nb_yasc_priv_reexports;
/* `import M: x, y;` inside an export block: M re-exported with only those
   names.  Each entry is "M\0x,y" (the module, then the names comma-joined). */
static char **yasc_reexp_lists;
static int nb_yasc_reexp_lists;
/* the modules re-exported whole */
static char **yasc_reexp_whole;
static int nb_yasc_reexp_whole;
/* the line of each of those imports, for an error the C header finds later */
static int *yasc_reexp_lines;
/* The names each C-text piece declares, comma-joined, in step with the
   TOK_LINEFEED that ends each export in yasc_cheader / yasc_cheader_pub: an
   umbrella that re-exports a part by a name list picks its pieces by them. */
static char **yasc_piece_names, **yasc_piece_names_pub;
static int nb_yasc_piece_names, nb_yasc_piece_names_pub;
/* The export being parsed: its saved tokens, and how they end */
static TokenString *yasc_pending;
static int yasc_pending_end; /* YASC_END_* */
static int yasc_pending_body_at; /* an inline definition: where its body starts */
/* the export is regular C (`export` in a #pragma tcc c_begin region): its
   piece keeps C's meaning for importers, and its C header line is as written */
static int yasc_pending_c;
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
   (`import NAME;` inside `export { ... }`) */
static char **yasc_module_imports;
static int nb_yasc_module_imports;
/* the modules a main-file #include brought in the export section (its C
   header's `#pragma yasc import`): the interface may name their exports, so
   it lists them as "~NAME" -- an importer loads their declarations even where
   the same #include finds another library's header, but not their c_header
   macros (that header gives its own) */
static char **yasc_name_imports;
static int nb_yasc_name_imports;
/* > 0 while a "~NAME" import is loaded: no c_header text is replayed */
static int yasc_import_quiet;
/* the header whose `#pragma yasc import` is being done, for diagnostics */
static const char *yasc_pragma_header;
/* yasc_pragma_header's strings: the header's own name goes with its file, and
   an error or a stop to build an interface leaves the import before it is
   restored.  Freed with the unit. */
static char **yasc_pragma_names;
static int nb_yasc_pragma_names;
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
/* The export section: from `module NAME;` to the end of its export block
   (or, without one, to its first function body).  Every export is in it
   (`export { ... }`, or `export DECL;` lines), so the interface is known
   before any body:
   -fmodule-interface reads a module only that far, and an import after the
   section is the bodies' alone -- not part of the interface, free to form a
   cycle with the modules that import this one. */
static int yasc_section_closed;
static int yasc_export_block; /* inside `export { ... }`: its YASC_LVL_* */
static int yasc_export_block_line;
/* the module being compiled seen through another module's interface, after
   its export section: NAME.x is its own x (yasc_star_sym) */
int yasc_self_ns;
static struct YascLoaded *yasc_self_loaded;
/* Which of the main file's #includes declared an identifier (yasc_decl_inc)
   or a tag (yasc_tag_inc) first: 1 + its index in s1->yasc_includes, 0 for
   none.  Indexed by token - TOK_IDENT.  The interface names only the headers
   its exports use (yasc_iface_includes): a module's own helpers' headers
   (<ctype.h> for its bodies) are no business of its importers. */
static int *yasc_decl_inc, *yasc_tag_inc;
static int yasc_inc_len;
/* the main file's #includes the interface keeps, by index (NULL: all); and
   those its C header needs (no `owned(free)` there to name free) */
static unsigned char *yasc_inc_used, *yasc_cinc_used;
/* with both export blocks: those each of the two C headers needs */
static unsigned char *yasc_cinc_pub_used, *yasc_cinc_priv_used;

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
  int *cx; /* its exported constexprs' plain names (macros, not in own) */
  int nb_cx;
  int first; /* the token of its name's first part */
  struct YascLoaded **reexp; /* the modules it re-exports (an import in its export block) */
  int nb_reexp;
  /* for an umbrella's C header, which holds its parts (`U.x`) itself: the
     headers its interface needs, its imports ("+NAME" re-exported), its
     `#pragma yasc c_header` text, and its declarations as C (NULL: it was
     compiled without -fmodule-header=) */
  char **includes;
  int nb_includes;
  char **imports;
  int nb_imports;
  char *c_header;
  int *c_header_end; /* the offset each of its blocks ends at */
  int nb_c_header;
  char *c_text;
  char **c_includes; /* the headers c_text needs */
  int nb_c_includes;
  int is_private; /* no `export public { ... }`: its only C header is internal,
                     so an importer that writes it says <private/__NAME.h> */
  int has_private; /* it has an internal C header (private/__NAME.h): no public
                      block, or both blocks (that header includes the public one) */
  char *c_text_priv; /* with both blocks: the private block's declarations as C */
  char *notice; /* its source's copyright notice, for the C headers that hold it */
  int quiet;    /* loaded for a "~" import: its c_header text not replayed yet */
  /* the pieces of c_text / c_text_priv: the names each declares
     (comma-joined) and the offset its text ends at */
  char **piece_names, **piece_names_priv;
  int *piece_end, *piece_end_priv;
  int nb_pieces, nb_pieces_priv;
  /* per reexp[i]: the names it is re-exported by (plain tokens), NULL: all */
  int **reexp_only;
  int *nb_reexp_only;
} YascLoaded;
static YascLoaded **yasc_loaded;
static int nb_yasc_loaded;
/* what the unit names a module by: `import a.b;` -> "a.b", `as c` -> "c" */
typedef struct YascAlias
{
  char *path;
  YascLoaded *mod;
  int first; /* the token of its first part */
  int restricted; /* an `import M: x,` brought it: its plain names are the list */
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
static void yasc_note_include_module(TCCState *s1, YascLoaded *m);
static int yasc_in_main_include(TCCState *s1);
static void yasc_module_reset_keep_ns(void);
static int yasc_cif_decl(void);
static void yasc_cif_reset(void);
static int yasc_typedef_macro_spelling(const int *start, const int *stop, int *macro, int *name);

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
    /* any part may be a keyword: POSIX has <net/if.h>, C <float.h> */
    if (tok < TOK_IDENT)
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

/* NAME's first part (all of a.b's "a") is a C keyword */
static int yasc_name_is_keyword(const char *name)
{
  const char *dot = strchr(name, '.');
  const int len = dot ? (int)(dot - name) : (int)strlen(name);
  return tok_alloc(name, len)->tok < TOK_UIDENT;
}

static int yasc_is_word(int t, const char *w)
{
  return t >= TOK_UIDENT && !strcmp(get_tok_str(t, NULL), w);
}

/* `public` or `private` after `export`: its YASC_LVL_* (read), else private,
   the default (nothing read) */
static int yasc_export_level_word(void)
{
  if (yasc_is_word(tok, "public"))
  {
    next();
    return YASC_LVL_PUBLIC;
  }
  if (yasc_is_word(tok, "private"))
  {
    next();
    return YASC_LVL_PRIVATE;
  }
  return YASC_LVL_PRIVATE;
}

static const char *yasc_level_name(int lvl)
{
  return lvl == YASC_LVL_PUBLIC ? "public" : "private";
}

/* tok at the '{' of `export [public|private] {` */
static void yasc_export_block_open(int lvl)
{
  if (yasc_blocks_seen & lvl)
    tcc_error("a second 'export %s { ... }' block: a module has at most one public and one private block",
              yasc_level_name(lvl));
  yasc_blocks_seen |= lvl;
  yasc_levels_used |= lvl;
  yasc_export_block = lvl;
  yasc_export_block_line = file->line_num;
  next();
}

static int yasc_import_state(const char *name);

static void yasc_module_decl(void)
{
  TCCState *s1 = tcc_state;
  char *name;

  yasc_ns_busy = 1;
  next();
  /* The export blocks say what is installed (`export public { ... }`) and
     what stays internal (`export private { ... }`); the module itself has no
     visibility word.  "private" and "public" cannot be module names. */
  if (yasc_is_word(tok, "private") || yasc_is_word(tok, "public"))
  {
    const char *kw = get_tok_str(tok, NULL);
    yasc_ns_busy = 0;
    tcc_error("'module %s NAME;' is gone: write 'module NAME;' and put the exports in 'export %s { ... }' "
              "(the installed C header is the public block's, private/__NAME.h the private block's)",
              kw, kw);
  }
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
  /* `module NAME export [public|private] { ... }`: the declaration and its
     (first) export block */
  if (tok == TOK_export)
  {
    int lvl;
    next();
    lvl = yasc_export_level_word();
    if (tok != '{')
      expect("'{' after 'module NAME export'");
    yasc_export_block_open(lvl);
    return;
  }
  skip(';');
}

static YascLoaded *yasc_import(TCCState *s1, const char *name, const char *via);

/* What an import holds while it reads another module: an import can leave by
 * a longjmp (an error, or the stop that has the driver build a missing
 * interface first, yasc_need_build), past every tcc_free of the frames it
 * leaves.  They hold their memory here instead, and the next unit's reset
 * (yasc_module_reset) frees what was left. */
typedef struct YascHeld
{
  void *p;
  void (*drop)(void *);
} YascHeld;
static YascHeld *yasc_held;
static int nb_yasc_held, yasc_held_alloc;

static void yasc_hold(void *p, void (*drop)(void *))
{
  if (!p)
    return;
  if (nb_yasc_held == yasc_held_alloc)
  {
    yasc_held_alloc = yasc_held_alloc ? 2 * yasc_held_alloc : 8;
    yasc_held = tcc_realloc(yasc_held, yasc_held_alloc * sizeof *yasc_held);
  }
  yasc_held[nb_yasc_held].p = p;
  yasc_held[nb_yasc_held++].drop = drop;
}

/* P is its owner's again (the newest one is the usual one) */
static void yasc_unhold(void *p)
{
  for (int i = nb_yasc_held; p && i-- > 0;)
    if (yasc_held[i].p == p)
    {
      memmove(yasc_held + i, yasc_held + i + 1, (--nb_yasc_held - i) * sizeof *yasc_held);
      return;
    }
}

static void yasc_held_reset(void)
{
  while (nb_yasc_held)
  {
    YascHeld *h = &yasc_held[--nb_yasc_held];
    h->drop(h->p);
  }
  tcc_free(yasc_held);
  yasc_held = NULL;
  yasc_held_alloc = 0;
}
static void yasc_alias_add(const char *path, YascLoaded *m, int restricted);
static void yasc_star_add(YascLoaded *m);
static void yasc_only_add(YascLoaded *m, const char *name);


static void yasc_constant_clash(void);

/* `import NAME;` (its exports are NAME.x), `import NAME as ID;` (ID.x),
   `import NAME *;` (plain x) or `import NAME: x, y;`: qualified as NAME.x
   as always, plus only the listed names by plain names.  REEXPORT: the
   import is inside `export { ... }`, so the module's exports are this
   module's for its importers too; a name list is this unit's naming, so it
   cannot go with it. */
static void yasc_module_import_add(const char *name, int reexport);

static void yasc_import_decl(int reexport)
{
  char *name, *alias = NULL;
  int star = 0, only = 0, i;
  char **names = NULL;
  int nb_names = 0;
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
  else if (tok == ':')
  {
    only = 1;
    /* a name is read, not expanded: an import before this one may have
       defined the constexpr's macro already (yasc_ns_qualify does the same) */
    yasc_constexpr_name = 1;
    next();
    yasc_constexpr_name = 0;
    for (;;)
    {
      if (tok < TOK_UIDENT)
      {
        tcc_free(name);
        tcc_free(alias);
        expect("a name after ':' or ','");
      }
      dynarray_add(&names, &nb_names, (char *)get_tok_str(tok, NULL)); /* the token's */
      next();
      if (tok == ',')
      {
        yasc_constexpr_name = 1;
        next();
        yasc_constexpr_name = 0;
        continue;
      }
      break;
    }
  }
  yasc_ns_busy = 0;
  if (tok != ';')
  {
    tcc_free(name);
    tcc_free(alias);
    expect("';' after the module name");
  }
  if (!star && !only && !alias && yasc_name_is_keyword(name))
  {
    /* `float.FLT_MAX` reads as the type float */
    tcc_error("module '%s' is named by a keyword, which cannot qualify its names: write 'import %s *;', "
              "'import %s: NAME, ...;' or 'import %s as ID;'",
              name, name, name, name);
  }
  {
    /* no C header asked for this one, whatever an import before it left */
    const char *saved = yasc_pragma_header;
    yasc_pragma_header = NULL;
    yasc_hold(name, tcc_free);
    yasc_hold(alias, tcc_free);
    yasc_hold(names, tcc_free);
    m = yasc_import(tcc_state, name, NULL);
    yasc_unhold(names);
    yasc_unhold(alias);
    yasc_unhold(name);
    yasc_pragma_header = saved;
  }
  dynarray_add(&yasc_explicit_imports, &nb_yasc_explicit_imports, tcc_strdup(name));
  if (reexport)
    yasc_module_import_add(name, 1);
  if (reexport && !only)
  {
    int k, n = 0;
    for (k = 0; k < nb_yasc_reexp_lists; k++)
      if (strcmp(yasc_reexp_lists[k], name))
        yasc_reexp_lines[n] = yasc_reexp_lines[k], yasc_reexp_lists[n++] = yasc_reexp_lists[k];
      else
        tcc_free(yasc_reexp_lists[k]);
    nb_yasc_reexp_lists = n;
    dynarray_add(&yasc_reexp_whole, &nb_yasc_reexp_whole, tcc_strdup(name));
  }
  {
    int k;
    for (k = 0; k < nb_yasc_reexp_whole; k++)
      if (!strcmp(yasc_reexp_whole[k], name))
        reexport = 0; /* the whole of it already: a list adds nothing */
  }
  if (only && reexport)
  {
    /* re-exported by these names only: "M\0x,y" */
    CString l;
    cstr_new(&l);
    cstr_cat(&l, name, -1);
    cstr_ccat(&l, 0);
    for (i = 0; i < nb_names; i++)
    {
      if (i)
        cstr_ccat(&l, ',');
      cstr_cat(&l, names[i], -1);
    }
    cstr_ccat(&l, 0);
    {
      char *e = tcc_malloc(l.size);
      memcpy(e, l.data, l.size);
      dynarray_add(&yasc_reexp_lists, &nb_yasc_reexp_lists, e);
      yasc_reexp_lines = tcc_realloc(yasc_reexp_lines, nb_yasc_reexp_lists * sizeof(int));
      yasc_reexp_lines[nb_yasc_reexp_lists - 1] = file ? file->line_num : 0;
    }
    cstr_free(&l);
  }
  if (!star)
    yasc_alias_add(alias ? alias : name, m, only);
  if (star)
    yasc_star_add(m);
  else
    for (i = 0; i < nb_names; i++)
      yasc_only_add(m, names[i]);
  yasc_constant_clash();
  tcc_free(names);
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
  dynarray_add(&yasc_pragma_names, &nb_yasc_pragma_names, tcc_strdup(file->filename));
  yasc_pragma_header = yasc_pragma_names[nb_yasc_pragma_names - 1];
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
  yasc_hold(name, tcc_free);
  m = yasc_import(s1, name, "");
  yasc_unhold(name);
  yasc_pragma_header = saved;
  yasc_star_add(m);
  /* below the export section an #include is the bodies' own */
  if (s1->yasc_module && !yasc_section_closed && !yasc_import_depth && yasc_in_main_include(s1))
    yasc_note_include_module(s1, m);
  tcc_free(name);
  if (tok != ';')
    expect("';'");
  next();
}

/* The main file's #include number s1->yasc_cur_include gave the identifier
   or tag V */
static void yasc_note_include_name(TCCState *s1, int v)
{
  int x = (v & ~SYM_STRUCT) - TOK_IDENT, *slot;

  if (x < 0)
    return;
  if (x >= yasc_inc_len)
  {
    int n = tok_ident - TOK_IDENT + 256;
    if (n <= x)
      n = x + 256;
    yasc_decl_inc = tcc_realloc(yasc_decl_inc, n * sizeof(int));
    yasc_tag_inc = tcc_realloc(yasc_tag_inc, n * sizeof(int));
    memset(yasc_decl_inc + yasc_inc_len, 0, (n - yasc_inc_len) * sizeof(int));
    memset(yasc_tag_inc + yasc_inc_len, 0, (n - yasc_inc_len) * sizeof(int));
    yasc_inc_len = n;
  }
  slot = (v & SYM_STRUCT) ? &yasc_tag_inc[x] : &yasc_decl_inc[x];
  if (!*slot)
    *slot = s1->yasc_cur_include + 1;
}

static int yasc_in_main_include(TCCState *s1)
{
  return !yasc_in_main_file() && s1->yasc_cur_include >= 0 && s1->yasc_cur_include < s1->nb_yasc_includes;
}

/* A file-scope identifier or tag V was declared (symtab.c): inside an
   #include of a module's main file, remember which */
void yasc_note_global(int v)
{
  TCCState *s1 = tcc_state;

  if (yasc_import_depth || (v & SYM_FIELD) || !yasc_in_main_include(s1))
    return;
  yasc_note_include_name(s1, v);
}

/* A header of the main file's include imported M (`#pragma yasc import`): M's
   exports, and those it passes on, are that include's too -- as a name and as
   a tag -- so an interface that uses one carries the #include */
static void yasc_note_include_module(TCCState *s1, YascLoaded *m)
{
  int i;
  if (m == yasc_self_loaded)
    return;
  for (i = 0; i < nb_yasc_name_imports && strcmp(yasc_name_imports[i], m->name); i++)
    ;
  if (i == nb_yasc_name_imports)
    dynarray_add(&yasc_name_imports, &nb_yasc_name_imports, tcc_strdup(m->name));
  for (i = 0; i < m->nb_own; i++)
  {
    const int q = m->own[i], p = yasc_ns_plain_tok(q);
    yasc_note_include_name(s1, q);
    yasc_note_include_name(s1, q | SYM_STRUCT);
    yasc_note_include_name(s1, p);
    yasc_note_include_name(s1, p | SYM_STRUCT);
  }
  for (i = 0; i < m->nb_cx; i++)
    yasc_note_include_name(s1, m->cx[i]);
  for (i = 0; i < m->nb_reexp; i++)
    yasc_note_include_module(s1, m->reexp[i]);
}

/* The main file's #includes whose declarations the tokens STR name (a type,
   a tag, an enumerator, a function an inline body calls), marked in USED */
static void yasc_iface_includes(TCCState *s1, TokenString *str, unsigned char *used)
{
  const int *p, *stop;
  int t, prev = 0, x, at;
  CValue cv;

  if (!str)
    return;
  p = tok_str_buf(str);
  stop = p + str->len;
  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    if (t == TOK_LINENUM || t == TOK_PACK_REPLAY)
      continue;
    t &= ~SYM_FIELD;
    x = t - TOK_IDENT;
    if (x >= 0 && x < yasc_inc_len)
    {
      at = (prev == TOK_STRUCT || prev == TOK_UNION || prev == TOK_ENUM) ? yasc_tag_inc[x] : yasc_decl_inc[x];
      if (at > 0 && at <= s1->nb_yasc_includes)
        used[at - 1] = 1;
    }
    prev = t;
  }
}

static int yasc_include_kept(int i)
{
  return !yasc_inc_used || yasc_inc_used[i];
}

static int yasc_c_include_kept(int i)
{
  return !yasc_cinc_used || yasc_cinc_used[i];
}

/* tccpp.c: the main file's #include number I was just read.  Inside an
   export block it is part of the interface (yasc_module_finish): the block's
   level, else 0 */
static unsigned char *yasc_inc_reexp;
static int yasc_inc_reexp_len;

ST_FUNC void yasc_note_main_include(int i)
{
  if (i >= yasc_inc_reexp_len)
  {
    const int n = i + 16;
    yasc_inc_reexp = tcc_realloc(yasc_inc_reexp, n);
    memset(yasc_inc_reexp + yasc_inc_reexp_len, 0, n - yasc_inc_reexp_len);
    yasc_inc_reexp_len = n;
  }
  yasc_inc_reexp[i] = yasc_export_block && tcc_state->yasc_module ? yasc_export_block : 0;
}

/* `export` in a regular-C region (#pragma tcc c_begin .. c_end) of a
   module's own file: decl() hands it to yasc_file_scope_decl too */
int yasc_c_region_export(void)
{
  return (tok == TOK_export || yasc_export_block) && !tcc_state->yasc && tcc_state->yasc_module &&
         (yasc_export_block ? yasc_in_main_file() : yasc_decl_keyword(TOK_export));
}

/* The end of the module's export section: the export block's '}', or the
   module's first function body.  With -fmodule-interface the interface is
   complete here -- written, and the rest of the file is not read. */
static void yasc_section_close(TCCState *s1)
{
  yasc_section_closed = 1;
  if (!s1->module_interface)
    return;
  yasc_module_finish(s1);
  tcc_compile_stop(s1, 0);
}

/* tccpp.c: is the export section over (a `#pragma yasc c_header` too late)? */
int yasc_section_is_closed(void)
{
  return yasc_section_closed;
}

/* `export` followed by DECL (tok at its first token), or a declaration of the
   export block, which is the same */
static int yasc_export_decl(TCCState *s1)
{
  if (tok == TOK_module || tok == TOK_export)
    tcc_error("'export %s' makes no sense", get_tok_str(tok, NULL));
  /* a struct's method replayed after it: its struct's level */
  if (!yasc_pending_level)
  {
    Sym *tag = yasc_method_cur_kind ? struct_find(yasc_method_cur_tag) : NULL;
    yasc_pending_level = tag && (tag->ymod & YASC_EXPORT_PUBLIC) ? YASC_LVL_PUBLIC : YASC_LVL_PRIVATE;
  }
  yasc_levels_used |= yasc_pending_level;
  yasc_check_pub = yasc_pending_level == YASC_LVL_PUBLIC;
  yasc_exporting = 1;
  yasc_export_object = 0;
  yasc_pending_c = !s1->yasc;
  yasc_pending_method = yasc_method_cur_kind;
  yasc_pending_method_tag = yasc_method_cur_tag;
  yasc_pending_method_name = yasc_method_cur_name;
  yasc_export_capture();
  return 1;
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
  /* a file-scope `constexpr if`: its start, its arms' ends */
  if (yasc_cif_decl())
    return -1;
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
  /* the end of `export { ... }`, and of the export section: what follows is
     the module's implementation, its imports the bodies' */
  if (yasc_export_block && tok == '}' && yasc_in_main_file())
  {
    yasc_export_block = 0;
    if (yasc_pending)
      yasc_export_finish();
    /* the other level's block may follow right after it: then the section
       ends at that block's '}'.  Closed while looking (a `#pragma yasc
       c_header` there is too late), open again for that block. */
    yasc_section_closed = 1;
    next();
    if (tok == ';')
      next();
    if (yasc_blocks_seen != (YASC_LVL_PUBLIC | YASC_LVL_PRIVATE) && tok == TOK_export && yasc_in_main_file())
      yasc_section_closed = 0;
    else
      yasc_section_close(s1);
    return -1;
  }
  /* an import inside `export { ... }` re-exports its module: the block is the
     module's whole interface, its own declarations and the modules it passes
     on.  Above the block an import is what the exports use, below it what the
     bodies use; neither reaches an importer. */
  if (yasc_decl_keyword(TOK_import))
  {
    s1->yasc_main_decl_seen = 1;
    yasc_import_decl(yasc_export_block && yasc_in_main_file());
    return -1;
  }
  if (yasc_decl_keyword(TOK_export))
  {
    s1->yasc_main_decl_seen = 1;
    if (!s1->yasc_module)
      tcc_error("'export' outside a module: start the file with 'module NAME;'");
    /* a struct's method, replayed after the struct (decl/method.c), says
       `export` itself when its struct is exported */
    if (!yasc_method_cur_kind)
    {
      if (yasc_export_block)
        tcc_error("'export' inside the export block: everything in it is exported");
      if (yasc_section_closed)
        tcc_error("'export' after the module's export section: a module declares all its exports at the top, in "
                  "an 'export public { ... }' and/or 'export private { ... }' block after its imports; define "
                  "the functions below them");
    }
    next();
    {
      int lvl = yasc_method_cur_kind ? 0 : yasc_export_level_word();
      if (tok == '{')
        return yasc_export_block_open(lvl), -1;
      if (yasc_blocks_seen && !yasc_method_cur_kind)
        tcc_error("'export' after an export block: only the other level's block may follow it");
      if (tok == TOK_import)
        tcc_error("'export import': a module re-exports another by importing it inside its export block, "
                  "'export public { import M; ... }'");
      yasc_pending_level = lvl;
    }
    return yasc_export_decl(s1);
  }
  if (yasc_export_block && yasc_in_main_file())
  {
    if (tok == TOK_EOF)
    {
      file->line_num = yasc_export_block_line;
      tcc_error("the export block has no closing '}'");
    }
    if (tok == ';')
      return 0;
    yasc_pending_level = yasc_export_block;
    return yasc_export_decl(s1);
  }
  if (tok != ';' && tok != TOK_EOF && yasc_in_main_file())
    s1->yasc_main_decl_seen = 1;
  return 0;
}

/* A file-scope function definition's body starts (decl.c): the module's
   first one ends its export section (an exported inline body or a struct's
   method belongs to the interface, and a `#pragma yasc c_header` block's
   function to the C header's text -- arm_acle.h's intrinsics) */
void yasc_function_body(int exported)
{
  TCCState *s1 = tcc_state;
  if (s1->yasc_module && !yasc_section_closed && !exported && !yasc_method_cur_kind && !yasc_import_depth &&
      !s1->yasc_c_header_line && yasc_in_main_file())
    yasc_section_close(s1);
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

/* The export being checked is public (yasc_check_pub) and S, the module's own
   export, is in its private block: the installed C header cannot name it. */
static int yasc_private_only(const Sym *s)
{
  return yasc_check_pub && (s->ymod & (YASC_MODULE_OWN | YASC_EXPORT)) == (YASC_MODULE_OWN | YASC_EXPORT) &&
         !(s->ymod & YASC_EXPORT_PUBLIC);
}

static void yasc_private_only_error(int v, const char *kind, int name)
{
  tcc_error("public '%s' uses %s%s'%s', which is in 'export private { ... }': move it to 'export public { ... }'",
            get_tok_str(v, NULL), kind, kind[0] ? " " : "", get_tok_str(name, NULL));
}

/* An importer must be able to write every type an export names.  Through a
   pointer a struct or union may stay opaque (an importer sees only its tag);
   by value its body must be exported.  An enum always needs its body. */
static void yasc_check_type(CType *t, int v, int by_value)
{
  int bt = t->t & VT_BTYPE;
  Sym *s;

  if (IS_ENUM(t->t) || ((t->t & VT_BITFIELD) && t->ref && IS_ENUM(t->ref->type.t)))
  {
    s = t->ref;
    if (s && yasc_private_tag(s))
      tcc_error("exported '%s' uses enum %s, which is private: export the enum", get_tok_str(v, NULL),
                get_tok_str(s->v & ~SYM_STRUCT, NULL));
    if (s && yasc_private_only(s))
      yasc_private_only_error(v, "enum", s->v & ~SYM_STRUCT);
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
    if (yasc_private_only(s))
      yasc_private_only_error(v, yasc_tag_kind(s), s->v & ~SYM_STRUCT);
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
   the name was.  STATIC_LINE: the line of a `static` the source wrote on
   it (0: none, or from a macro), which says nothing here (-Wredundant-static). */
int yasc_module_linkage(CType *type, int v, int exported, int static_line)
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
  /* `static` on what is private anyway -- except where a header declared the
     name with external linkage: there it keeps C's warning instead of the
     error above */
  if (static_line && (type->t & VT_STATIC) && tcc_warn_wanted(warn_redundant_static) && !tcc_state->yasc_c_header_line &&
      !(s && !s->sym_scope && (s->r & VT_SYM) && !(s->ymod & YASC_MODULE_OWN) && !(s->type.t & (VT_STATIC | VT_TYPEDEF))))
    tcc_warning_once_at(warn_redundant_static, static_line,
                        "a module's declaration is private unless it says export: drop 'static' on '%s'",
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
  {
    dynarray_add(&yasc_exports, &nb_yasc_exports, s);
    if (yasc_pending_level == YASC_LVL_PUBLIC)
      s->ymod |= YASC_EXPORT_PUBLIC;
  }
  s->ymod |= YASC_EXPORT;
}

/* ------------------------------------------------------------------------- */
/* yasc file-scope `constexpr if (COND) { ... } else if (COND) { ... } else
   { ... }` (docs/yasc/modules.md "Constants for each target")

   A constant whose value depends on the target: the condition is a constant
   expression, read here (this target's arm is compiled) and kept as written
   for the C header, which gets every arm as `#if COND` / `#elif` / `#else`,
   each constant a `#define` (its value worked out here: write literals).
   The target words (__arm__, __x86_64__, ...) are 1 for this target and 0
   for the others (yasc_target_consts), so `#if __arm__` means the same to C.
   An arm holds constexpr declarations only. */

int yasc_cif_open, yasc_cif_skip, yasc_cif_any;
static int yasc_cif_in_arm, yasc_cif_taken, yasc_cif_at, yasc_cif_line;
/* the group's typedefs, under the same #if lines: a declaration of the C
   header (yasc_cif_decl_piece), not a c_header block, so a type the module
   declares above is there before them; the names they declare, comma-joined */
static CString yasc_cif_dtext, yasc_cif_dnames;
static int yasc_cif_dany;
static void yasc_cif_decl_piece(void);
static void yasc_piece_declared(TokenString *str, CString *names);
static int yasc_in_list(const char *list, const char *word, size_t len);
static Sym **yasc_cif_q;
static int yasc_cif_nq, yasc_cif_hidden;
static int yasc_target_done;

/* this target's constant V, its macro body STR: defined for the rest of its
   arm, hidden in the arms after it (yasc_cif_arm_end) and back when the group
   closes */
ST_FUNC void yasc_cif_define(int v, int *str)
{
  define_push(v, MACRO_OBJ | MACRO_CONSTEXPR, str, NULL);
  if (!(yasc_cif_nq & (yasc_cif_nq - 1)))
    yasc_cif_q = tcc_realloc(yasc_cif_q, (yasc_cif_nq ? 2 * yasc_cif_nq : 4) * sizeof(Sym *));
  yasc_cif_q[yasc_cif_nq++] = define_find(v);
}

static void yasc_cif_hide(void)
{
  int i;
  if (yasc_cif_hidden)
    return;
  yasc_cif_hidden = 1;
  for (i = 0; i < yasc_cif_nq; i++)
    define_undef(yasc_cif_q[i]);
}

/* The target words that are not this target's macros: constants 0, so a
   `constexpr if (__x86_64__)` reads on ARM (and `__arm__` on x86).  Not
   macros: C's `#ifdef __x86_64__` keeps its meaning. */
static void yasc_target_consts(void)
{
  static const char *const names[] = {"__arm__",   "__thumb__", "__thumb2__", "__aarch64__", "__x86_64__",
                                      "__i386__",  "__riscv",   "__linux__",  "__YasOS__",   "__APPLE__",
                                      "_WIN32",    NULL};
  int i;
  if (yasc_target_done)
    return;
  yasc_target_done = 1;
  for (i = 0; names[i]; i++)
  {
    const int t = tok_alloc_const(names[i]);
    if (!define_find(t) && !sym_find(t))
    {
      CType ct;
      ct.t = VT_INT | VT_CONSTANT;
      ct.ref = NULL;
      sym_push(t, &ct, VT_CONST, 0);
    }
  }
}

/* tok at '(': the condition, its text as written into TEXT; tok is then the
   arm's '{' */
static int yasc_cif_cond(CString *text)
{
  TokenString *raw, *rep;
  const int *p, *stop;
  int t;
  int64_t v;
  CValue cv;

  if (tok != '(')
    expect("'(' after 'constexpr if'");
  raw = yasc_read_raw_parens();
  for (p = tok_str_buf(raw), stop = p + raw->len; p < stop;)
  {
    tok_get(&t, &p, &cv);
    if (text->size)
      cstr_ccat(text, ' ');
    cstr_cat(text, get_tok_str(t, &cv), -1);
  }
  cstr_ccat(text, 0);
  /* read as C's #if reads it: `defined(X)` / `defined X` is 1 or 0, then
     this target's macros (__arm__ is one here), and a name left over that
     names nothing is 0 (__cplusplus, a -D the build did not give) */
  {
    TokenString *d = tok_str_alloc();
    for (p = tok_str_buf(raw), stop = p + raw->len; p < stop;)
    {
      tok_get(&t, &p, &cv);
      if (t == TOK___HAS_ATTRIBUTE || t == TOK___HAS_BUILTIN)
      {
        /* as #if reads them: this tcc's answer */
        int x, c;
        CValue one;
        tok_get(&x, &p, &cv);
        if (x != '(')
          expect("'(' after __has_attribute / __has_builtin");
        tok_get(&x, &p, &cv);
        if (x < TOK_IDENT)
          expect("a name in __has_attribute / __has_builtin");
        tok_get(&c, &p, &cv);
        if (c != ')')
          expect("')'");
        memset(&one, 0, sizeof one);
        one.i = t == TOK___HAS_ATTRIBUTE ? tcc_attribute_supported(x) : tcc_builtin_supported(x);
        tok_str_add2(d, TOK_CINT, &one);
        continue;
      }
      if (t == TOK_DEFINED)
      {
        int paren = 0, x;
        tok_get(&x, &p, &cv);
        if (x == '(')
          paren = 1, tok_get(&x, &p, &cv);
        if (x < TOK_IDENT)
          tcc_error("'defined' wants a name in a 'constexpr if' condition");
        if (paren)
        {
          int c;
          tok_get(&c, &p, &cv);
          if (c != ')')
            expect("')' after 'defined(NAME'");
        }
        {
          CValue one;
          memset(&one, 0, sizeof one);
          one.i = define_find(x) != NULL;
          tok_str_add2(d, TOK_CINT, &one);
        }
        continue;
      }
      tok_str_add2(d, t, &cv);
    }
    tok_str_free(raw);
    raw = d;
  }
  tok_str_add(raw, 0);
  rep = yasc_expand_tokens(tok_str_buf(raw));
  tok_str_free(raw);
  {
    TokenString *z = tok_str_alloc();
    for (p = tok_str_buf(rep), stop = p + rep->len; p < stop;)
    {
      tok_get(&t, &p, &cv);
      if (t == 0)
        break;
      if (t >= TOK_UIDENT && t < SYM_FIRST_ANOM && !sym_find(t))
      {
        memset(&cv, 0, sizeof cv);
        t = TOK_CINT;
      }
      tok_str_add2(z, t, &cv);
    }
    tok_str_free(rep);
    rep = z;
  }
  tok_str_add(rep, ')');
  tok_str_add(rep, 0);
  begin_macro(rep, 1);
  next();
  v = expr_const64();
  if (tok != ')')
    expect("')' after the 'constexpr if' condition");
  next();
  if (tok != '{')
    expect("'{' after the 'constexpr if' condition");
  next();
  return v != 0;
}

/* an arm starts (tok past its '{'): ACTIVE when it is this target's */
static void yasc_cif_arm(int active)
{
  yasc_cif_in_arm = 1;
  yasc_cif_skip = !active;
  if (active)
    yasc_cif_taken = 1;
}

/* `constexpr if` read (tok at its '(') */
static void yasc_cif_begin(void)
{
  TCCState *s1 = tcc_state;
  CString c;
  int active;
  if (yasc_cif_open)
    tcc_error("'constexpr if' inside another: one level at file scope");
  yasc_cif_line = file->line_num;
  yasc_cif_open = 1;
  yasc_cif_any = yasc_cif_taken = 0;
  cstr_new(&c);
  active = yasc_cif_cond(&c);
  yasc_cif_at = s1->yasc_c_header_text.size;
  cstr_printf(&s1->yasc_c_header_text, "#if %s\n", c.data);
  cstr_reset(&yasc_cif_dtext);
  cstr_reset(&yasc_cif_dnames);
  yasc_cif_dany = 0;
  cstr_printf(&yasc_cif_dtext, "#if %s\n", c.data);
  cstr_free(&c);
  yasc_cif_arm(active);
}

/* an arm's '}' (tok): the next arm, or the group's end */
static void yasc_cif_arm_end(void)
{
  TCCState *s1 = tcc_state;
  int i;
  /* before the next token is read: no later arm meets this one's macros */
  yasc_cif_hide();
  next();
  if (tok == TOK_ELSE)
  {
    next();
    if (tok == TOK_IF)
    {
      CString c;
      int cond;
      next();
      cstr_new(&c);
      cond = yasc_cif_cond(&c);
      cstr_printf(&s1->yasc_c_header_text, "#elif %s\n", c.data);
      cstr_printf(&yasc_cif_dtext, "#elif %s\n", c.data);
      cstr_free(&c);
      yasc_cif_arm(!yasc_cif_taken && cond);
      return;
    }
    if (tok != '{')
      expect("'{' or 'if' after 'else' of a 'constexpr if'");
    next();
    cstr_printf(&s1->yasc_c_header_text, "#else\n");
    cstr_cat(&yasc_cif_dtext, "#else\n", -1);
    yasc_cif_arm(!yasc_cif_taken);
    return;
  }
  /* the end: one block of text (none when nothing was exported), then this
     target's constants */
  if (yasc_cif_any)
  {
    cstr_printf(&s1->yasc_c_header_text, "#endif\n");
    yasc_c_header_block(s1, yasc_cif_at, yasc_cif_line);
  }
  else
    s1->yasc_c_header_text.size = yasc_cif_at;
  if (yasc_cif_dany)
    yasc_cif_decl_piece();
  yasc_cif_open = yasc_cif_skip = yasc_cif_in_arm = yasc_cif_hidden = 0;
  for (i = 0; i < yasc_cif_nq; i++)
    define_restore(yasc_cif_q[i]);
  yasc_cif_nq = 0;
}

/* A typedef in a `constexpr if` arm (tok at `typedef`): its text goes into
   the C header's arm as written; in this target's arm it is declared too (the
   tokens read again: 0, the caller parses it), in another's only written (1).
   A type differs between targets as a constant does: stdint's int64_t. */
static int yasc_cif_typedef(void)
{
  TokenString *ts = tok_str_alloc();
  CString text;
  int depth = 0, prev = 0;
  cstr_new(&text);
  int word_depth = -1; /* inside `owned(f)`, `borrows(p)`: at its depth */
  while (tok != TOK_EOF && (tok != ';' || depth))
  {
    /* what yasc says of a pointer is no C: `?`, `view`, `owned(f)` stay out
       of the header's text */
    int word = tok == TOK_maybe || tok == TOK_view || tok == TOK_owned || tok == TOK_borrows || tok == TOK_takes;
    if (tok == '(' || tok == '{' || tok == '[')
    {
      if (word_depth < 0 && (prev == TOK_owned || prev == TOK_borrows || prev == TOK_takes))
        word_depth = depth;
      depth++;
    }
    else if (tok == ')' || tok == '}' || tok == ']')
      depth--;
    if (word_depth >= 0)
    {
      word = 1;
      if (depth == word_depth)
        word_depth = -1;
    }
    if (!word)
    {
      if (text.size && prev != '(' && prev != '[' && tok != ')' && tok != ']' && tok != '[' && tok != ',')
        cstr_ccat(&text, ' ');
      cstr_cat(&text, get_tok_str(tok, &tokc), -1);
    }
    tok_str_add2(ts, tok, &tokc);
    prev = tok;
    next();
  }
  if (tok != ';')
    expect("';' after the typedef");
  cstr_ccat(&text, ';');
  cstr_ccat(&text, '\n');
  cstr_cat(&yasc_cif_dtext, text.data, text.size);
  cstr_free(&text);
  yasc_cif_dany = 1;
  {
    CString name;
    cstr_new(&name);
    yasc_piece_declared(ts, &name);
    if (name.data[0] && !yasc_in_list(yasc_cif_dnames.size ? yasc_cif_dnames.data : "", name.data, strlen(name.data)))
    {
      if (yasc_cif_dnames.size)
        cstr_ccat(&yasc_cif_dnames, ',');
      cstr_cat(&yasc_cif_dnames, name.data, -1);
      cstr_ccat(&yasc_cif_dnames, 0);
      yasc_cif_dnames.size--;
    }
    cstr_free(&name);
  }
  if (yasc_cif_skip)
  {
    tok_str_free(ts);
    next();
    return 1;
  }
  tok_str_add(ts, ';');
  tok_str_add(ts, 0);
  begin_macro(ts, 1);
  next();
  return 0;
}

/* `alias NAME = KEYWORD;` in another target's arm (tok at `alias`): only
   the C header's arm gets it.  Not declared: NAME may be a keyword here
   (C23's thread_local, which the arm is there for) */
static int yasc_alias_source(const char *name, int line, CString *left, CString *right);
static int yasc_one_word(const char *text);

static int yasc_cif_skipped_alias(void)
{
  TCCState *s1 = tcc_state;
  CString lt, rt;
  const int line = file->line_num;
  int name, depth = 0;
  next();
  name = tok;
  if (name < TOK_IDENT)
    tcc_error("a 'constexpr if' arm holds word and attribute aliases: 'alias NAME = KEYWORD;'");
  /* the tokens, up to its ';' (not read: another target's) */
  while (tok != TOK_EOF && !(depth == 0 && tok == ';'))
  {
    if (tok == '(')
      depth++;
    else if (tok == ')')
      depth--;
    next();
  }
  cstr_new(&lt);
  cstr_new(&rt);
  /* the words as written: the lexer may have made `thread_local` the
     _Thread_local keyword (C23) -- read them from the source */
  {
    CString src;
    const char *p, *q;
    cstr_new(&src);
    if (yasc_source_line(line, &src))
    {
      cstr_ccat(&src, 0);
      if ((p = strstr(src.data, "alias")) && !isid(p[5]))
      {
        for (p += 5; *p == ' ' || *p == '\t'; p++)
          ;
        for (q = p; isid(*q) || isnum(*q); q++)
          ;
        cstr_cat(&lt, p, q - p);
        cstr_ccat(&lt, 0);
      }
    }
    cstr_free(&src);
  }
  {
    char nbuf[128];
    snprintf(nbuf, sizeof nbuf, "%s", lt.size ? lt.data : "");
    cstr_reset(&lt);
    if (!*nbuf || !yasc_alias_source(nbuf, line, &lt, &rt))
      tcc_error("alias '%s': its text cannot be read from the source", get_tok_str(name, NULL));
  }
  /* `NAME(auto n, ...)`: C's macro takes the names */
  if (strchr(lt.data, '('))
  {
    CString nl;
    const char *p = lt.data, *e;
    cstr_new(&nl);
    e = strchr(p, '(');
    cstr_cat(&nl, p, e - p + 1);
    for (p = e + 1; *p && *p != ')';)
    {
      const char *a = p, *w = NULL, *we = NULL;
      while (*p && *p != ',' && *p != ')')
      {
        if (isid(*p) || *p == '.')
        {
          w = p;
          while (isid(*p) || isnum(*p) || *p == '.')
            p++;
          we = p;
        }
        else
          p++;
      }
      if (w)
        cstr_cat(&nl, w, we - w);
      (void)a;
      if (*p == ',')
        cstr_cat(&nl, ", ", 2), p++;
    }
    cstr_ccat(&nl, ')');
    cstr_ccat(&nl, 0);
    cstr_free(&lt);
    lt = nl;
  }
  if (yasc_export_block)
  {
    if (yasc_one_word(rt.data) && !strchr(lt.data, '('))
      /* a word alias: C's macro; yasc importers have the word where the arm
         is theirs */
      cstr_printf(&s1->yasc_c_header_text, "#ifndef __YASC__\n#define %s %s\n#endif\n", lt.data, rt.data);
    else
      cstr_printf(&s1->yasc_c_header_text, "#define %s %s\n", lt.data, rt.data);
    yasc_cif_any = 1;
  }
  cstr_free(&lt);
  cstr_free(&rt);
  next();
  return 1;
}

/* yasc_file_scope_decl: a `constexpr if` group's words.  1: handled */
static int yasc_cif_decl(void)
{
  if (!tcc_state->yasc || !yasc_in_main_file())
    return 0;
  yasc_target_consts();
  if (yasc_cif_in_arm)
  {
    if (tok == '}')
      return yasc_cif_arm_end(), 1;
    if (tok == TOK_EOF)
    {
      file->line_num = yasc_cif_line;
      tcc_error("the 'constexpr if' has no closing '}'");
    }
    if (tok == TOK_TYPEDEF)
      return yasc_cif_typedef();
    if (tok == TOK_ALIAS1 && yasc_cif_skip)
      return yasc_cif_skipped_alias();
    if (tok != TOK_constexpr && tok != ';' && tok != TOK_ALIAS1)
      tcc_error("a 'constexpr if' at file scope holds constexpr declarations, typedefs and word aliases only");
  }
  if (tok == TOK_constexpr)
  {
    next();
    if (tok == TOK_IF)
    {
      next();
      yasc_cif_begin();
      return 1;
    }
    unget_tok(TOK_constexpr);
  }
  return 0;
}

static void yasc_cif_reset(void)
{
  cstr_free(&yasc_cif_dtext);
  cstr_free(&yasc_cif_dnames);
  cstr_new(&yasc_cif_dtext);
  cstr_new(&yasc_cif_dnames);
  yasc_cif_dany = 0;
  tcc_free(yasc_cif_q); /* the macros are the define stack's */
  yasc_cif_q = NULL;
  yasc_cif_nq = yasc_cif_hidden = 0;
  yasc_cif_open = yasc_cif_skip = yasc_cif_any = yasc_cif_in_arm = yasc_cif_taken = 0;
  yasc_target_done = 0;
}

/* ------------------------------------------------------------------------- */
/* yasc `alias T NAME(PARAMS) = TARGET;` (docs/yasc/modules.md "Aliases")

   NAME is another name of TARGET, with the type the alias declares:
   - TARGET a function: NAME is declared as written, its symbol TARGET's (an
     asm label), so a call of NAME is a call of TARGET checked against the
     alias's own type (its ownership words too).  The two types must agree.
   - TARGET a compiler word with no declaration (__builtin_alloca): every use of
     NAME reads as TARGET (yasc_tok_alias, from unary()).
   An exported alias follows the module's namespace like any export (M.NAME);
   the C header gets `#define NAME(PARAMS) TARGET(PARAMS)` in its place. */

/* the aliases whose uses read as their target: NAME -> TARGET, and for an
   argument list its parameters' count and, per target argument, which */
int yasc_nb_tok_aliases;
static int *yasc_tok_alias_name, *yasc_tok_alias_target, *yasc_tok_alias_nparams;
static unsigned char **yasc_tok_alias_map; /* NULL: no list; [0] the count, then positions */
/* per parameter, a typedef of its type the argument is cast to (0: none):
   an undeclared builtin's arguments take the alias's parameter types */
static int **yasc_tok_alias_cast;
/* `constexpr T NAME(PARAMS) { return EXPR; }`: what a call reads as
   (yasc_const_fn_decl) */
typedef struct YascCfn
{
  int *body;                              /* EXPR's tokens, 0-terminated */
  int ptok[YASC_BORROWS_MAX_PARAMS];      /* the parameters' names */
  int pcast[YASC_BORROWS_MAX_PARAMS];     /* their types (typedef tokens) */
  unsigned char uses[YASC_BORROWS_MAX_PARAMS]; /* how often EXPR names each */
  unsigned char literal[YASC_BORROWS_MAX_PARAMS]; /* `literal T c` */
  int ltype[YASC_BORROWS_MAX_PARAMS];     /* such a parameter's type (CType.t) */
  int rcast;                              /* the result's type */
  int lits;                               /* it has a literal parameter */
} YascCfn;
static YascCfn **yasc_tok_alias_cfn;
/* the exported alias being declared: its C header text, `NAME(P) TARGET(P)` */
static char *yasc_alias_cdef;
/* `alias void NAME(bool e) = @assert;`: the exported one being declared has
   no macro among the declarations (yasc_alias_no_cdef); its C macro goes
   after the include guard, read at every #include as C 7.2 wants */
static int yasc_alias_no_cdef;
/* a word alias in another arm of a `constexpr if`: its piece is not exported */
static int yasc_alias_piece_drop;
static CString yasc_assert_cdefs;

/* the target of an alias of @assert, a word no name can be */
static int yasc_at_assert_tok(void)
{
  return tok_alloc_const("@assert");
}

int yasc_alias_file_tok;
static void yasc_tok_alias_resolve(int i);

static void yasc_tok_alias_add(int v, int target, int nparams, const unsigned char *map, const int *cast)
{
  int i;
  for (i = 0; i < yasc_nb_tok_aliases; i++)
    if (yasc_tok_alias_name[i] == v)
    {
      if (yasc_tok_alias_target[i] != target ||
          (!yasc_tok_alias_cfn[i] &&
           (!yasc_tok_alias_map[i] != !map ||
            (map && (yasc_tok_alias_nparams[i] != nparams || memcmp(yasc_tok_alias_map[i], map, map[0] + 1))))))
        tcc_error("alias '%s' already names '%s'", get_tok_str(v, NULL),
                  get_tok_str(yasc_tok_alias_target[i], NULL));
      return;
    }
  if (!(yasc_nb_tok_aliases & (yasc_nb_tok_aliases - 1)))
  {
    const int n = yasc_nb_tok_aliases ? 2 * yasc_nb_tok_aliases : 4;
    yasc_tok_alias_name = tcc_realloc(yasc_tok_alias_name, n * sizeof(int));
    yasc_tok_alias_target = tcc_realloc(yasc_tok_alias_target, n * sizeof(int));
    yasc_tok_alias_nparams = tcc_realloc(yasc_tok_alias_nparams, n * sizeof(int));
    yasc_tok_alias_map = tcc_realloc(yasc_tok_alias_map, n * sizeof(unsigned char *));
    yasc_tok_alias_cast = tcc_realloc(yasc_tok_alias_cast, n * sizeof(int *));
    yasc_tok_alias_cfn = tcc_realloc(yasc_tok_alias_cfn, n * sizeof(YascCfn *));
  }
  yasc_tok_alias_name[yasc_nb_tok_aliases] = v;
  yasc_tok_alias_target[yasc_nb_tok_aliases] = target;
  yasc_tok_alias_nparams[yasc_nb_tok_aliases] = nparams;
  yasc_tok_alias_map[yasc_nb_tok_aliases] = NULL;
  yasc_tok_alias_cast[yasc_nb_tok_aliases] = NULL;
  yasc_tok_alias_cfn[yasc_nb_tok_aliases] = NULL;
  if (cast)
  {
    yasc_tok_alias_cast[yasc_nb_tok_aliases] = tcc_malloc(nparams * sizeof(int));
    memcpy(yasc_tok_alias_cast[yasc_nb_tok_aliases], cast, nparams * sizeof(int));
  }
  if (map)
  {
    yasc_tok_alias_map[yasc_nb_tok_aliases] = tcc_malloc(map[0] + 1);
    memcpy(yasc_tok_alias_map[yasc_nb_tok_aliases], map, map[0] + 1);
  }
  yasc_nb_tok_aliases++;
}

/* a typedef of type T, the K-th of alias V's, for a conversion it writes
   (`__yasc_alias_arg(T, e)`): its token */
static int yasc_alias_type_tok(int v, int k, CType *t)
{
  CType ct = *t;
  Sym *ts;
  char tn[64];
  int tt;
  snprintf(tn, sizeof tn, "__yasc_alias_%d_%d", v - TOK_IDENT, k);
  tt = tok_alloc_const(tn);
  ct.t = (ct.t & ~VT_STORAGE) | VT_TYPEDEF;
  ts = sym_find(tt);
  if (!ts || ts->sym_scope)
    sym_push(tt, &ct, 0, 0);
  return tt;
}

/* the target of the token alias NAME, else 0 */
int yasc_alias_target_of(int name)
{
  for (int i = 0; i < yasc_nb_tok_aliases; i++)
    if (yasc_tok_alias_name[i] == name)
      return yasc_tok_alias_target[i];
  return 0;
}

/* T, a name at the start of an expression: its entry when it is a file-scope
   alias read as its target (a local of that name hides it), else -1 */
int yasc_tok_alias_find(int t)
{
  Sym *s = sym_find(t);
  int i;
  if (!s || s->sym_scope)
    return -1;
  /* the Sym's own name: `import M *` finds M.f by its plain name */
  for (i = 0; i < yasc_nb_tok_aliases; i++)
    if (yasc_tok_alias_name[i] == (s->v & ~SYM_STRUCT))
      return i;
  return -1;
}

/* Blanks the comments of SRC in place and returns a copy of it with the
   string and character literals' contents blanked too.  A window that starts
   inside a block comment ends it before any other opens. */
char *yasc_blank_comments(char *src)
{
  char *p = src, *mask;
  const char *first_end = strstr(src, "*/"), *first_open = strstr(src, "/*");
  if (first_end && (!first_open || first_end < first_open))
    for (; p < first_end + 2; p++)
      if (*p != '\n')
        *p = ' ';
  while (*p)
  {
    if (p[0] == '/' && p[1] == '*')
    {
      char *e = strstr(p + 2, "*/");
      e = e ? e + 2 : p + strlen(p);
      for (; p < e; p++)
        if (*p != '\n')
          *p = ' ';
    }
    else if (p[0] == '/' && p[1] == '/')
      while (*p && *p != '\n')
        *p++ = ' ';
    else if (*p == '"' || *p == '\'')
    {
      const char q = *p++;
      while (*p && *p != q && *p != '\n')
        p += *p == '\\' && p[1] ? 2 : 1;
      if (*p == q)
        p++;
    }
    else
      p++;
  }
  mask = tcc_strdup(src);
  for (p = mask; *p; p++)
    if (*p == '"' || *p == '\'')
    {
      const char q = *p++;
      while (*p && *p != q && *p != '\n')
      {
        if (*p == '\\' && p[1])
          *p++ = ' ';
        *p++ = ' ';
      }
      if (!*p)
        break;
    }
  return mask;
}

/* The source text of `alias NAME... = TARGET;` near LINE: LEFT is NAME and
   its parameter list as written, RIGHT the target (blanks joined, comments
   left out).  0 when it cannot be read. */
static int yasc_alias_source(const char *name, int line, CString *left, CString *right)
{
  CString src;
  char *mask = NULL;
  const char *p, *q, *start = NULL;
  const size_t nl = strlen(name);
  int depth = 0, ok = 0;
  const int base = line > 12 ? line - 12 : 1;
  cstr_new(&src);
  if (!yasc_source_lines(base, 24, &src))
    goto done;
  cstr_ccat(&src, 0);
  mask = yasc_blank_comments(src.data);
  /* the last `alias NAME` that starts on LINE or above it: another arm of a
     `constexpr if` may have one of the same name */
  for (p = mask; (p = strstr(p, "alias")); p += 5)
  {
    int at = base;
    const char *c;
    if ((p > mask && (isid(p[-1]) || isnum(p[-1]))) || isid(p[5]) || isnum(p[5]))
      continue;
    for (c = mask; c < p; c++)
      at += *c == '\n';
    if (at > line)
      break;
    for (q = p + 5; *q == ' ' || *q == '\t'; q++)
      ;
    if (!strncmp(q, name, nl) && !isid(q[nl]) && !isnum(q[nl]))
      start = q;
  }
  if (!start)
    goto done;
  /* the text itself, comments blanked (strings kept) */
  start = src.data + (start - mask);
  for (p = start; *p && !(depth == 0 && *p == '='); p++)
  {
    if (*p == '(')
      depth++;
    else if (*p == ')')
      depth--;
    if (*p == '\n' || *p == '\t')
      cstr_ccat(left, ' ');
    else
      cstr_ccat(left, *p);
  }
  if (*p != '=')
    goto done;
  for (p++; *p == ' ' || *p == '\t' || *p == '\n'; p++)
    ;
  for (depth = 0; *p && !(depth == 0 && *p == ';'); p++)
  {
    /* a bracket inside a string is not one */
    const char m = mask[p - src.data];
    if (m == '(')
      depth++;
    else if (m == ')')
      depth--;
    if (*p == '\n' || *p == '\t' || *p == ' ')
    {
      if (right->size && right->data[right->size - 1] != ' ')
        cstr_ccat(right, ' ');
      continue;
    }
    cstr_ccat(right, *p);
  }
  while (left->size && left->data[left->size - 1] == ' ')
    left->size--;
  while (right->size && right->data[right->size - 1] == ' ')
    right->size--;
  cstr_ccat(left, 0);
  cstr_ccat(right, 0);
  ok = *p == ';';
done:
  tcc_free(mask);
  cstr_free(&src);
  return ok;
}

/* TEXT is one word (a keyword an alias names) */
static int yasc_one_word(const char *text)
{
  const char *p = text;
  if (!isid(*p))
    return 0;
  while (isid(*p) || isnum(*p))
    p++;
  return !*p;
}

/* `alias __packed = __attribute__((__packed__));`, `alias __yl_nonnull(...)
   = __attribute__((__nonnull__(__VA_ARGS__)));` (tok at the target's first
   token): an attribute alias.  The target is declaration words -- keywords
   and attribute lists, or nothing -- and the alias is a macro of them, one
   that cannot be defined again with another body; importers and the C
   header get its `#define`, as a constant's.  Another target's arm only
   writes it. */
static void yasc_attr_alias(int v, CType *ftype, int exported, int line)
{
  TCCState *s1 = tcc_state;
  const char *name = get_tok_str(v, NULL);
  CString left, right, def;
  int depth = 0;
  while (tok != TOK_EOF && !(depth == 0 && tok == ';'))
  {
    if (tok == '(')
      depth++;
    else if (tok == ')')
      depth--;
    else if (depth == 0 && tok >= TOK_UIDENT)
      tcc_error("alias '%s': the target is declaration words, keywords and __attribute__((...)), and '%s' is "
                "neither",
                name, get_tok_str(tok, NULL));
    next();
  }
  cstr_new(&left);
  cstr_new(&right);
  if (!yasc_alias_source(name, line, &left, &right))
    tcc_error("alias '%s': its text cannot be read from the source", name);
  cstr_new(&def);
  if (ftype && (ftype->t & VT_BTYPE) == VT_FUNC)
  {
    /* NAME(a, b, ...): the parameters' names (a type, `auto n`, is only
       what lets C's declarator have `...` after a name) */
    Sym *pa;
    int k = 0;
    cstr_printf(&def, "%s(", name);
    for (pa = sym_first(ftype->ref); pa; pa = pa->next, k++)
      cstr_printf(&def, "%s%s", k ? ", " : "", get_tok_str(pa->v & ~SYM_FIELD, NULL));
    if (ftype->ref->f.func_type == FUNC_ELLIPSIS)
      cstr_printf(&def, "%s...", k ? ", " : "");
    cstr_printf(&def, ") %s", right.data);
  }
  else
    cstr_printf(&def, "%s %s", left.data, right.data);
  cstr_ccat(&def, 0);
  if (!yasc_cif_skip)
    yasc_define_text(def.data);
  if (exported)
  {
    const int at = s1->yasc_c_header_text.size;
    cstr_printf(&s1->yasc_c_header_text, "#define %s\n#pragma tcc yasc_constexpr %s\n", def.data, name);
    if (yasc_cif_open)
      yasc_cif_any = 1;
    else
      yasc_c_header_block(s1, at, line);
  }
  /* the macro is the interface (as a constexpr's): no piece */
  yasc_alias_piece_drop = exported;
  cstr_free(&left);
  cstr_free(&right);
  cstr_free(&def);
}

/* yasc member aliases: `struct stat { ... alias st_atime = st_atim.tv_sec; }`
   -- another name of a member's member, in that struct only.  The C header
   gets `#define st_atime st_atim.tv_sec` after the struct (POSIX's own
   spelling of these). */
int yasc_nb_member_aliases;
static Sym **yasc_malias_tag;
static int *yasc_malias_name;
static TokenString **yasc_malias_path;

/* struct.c: tok is `alias` in the body of ST */
void yasc_member_alias_decl(Sym *st)
{
  TokenString *path = tok_str_alloc();
  int name, n = yasc_nb_member_aliases;
  next();
  name = tok;
  if (name < TOK_UIDENT)
    expect("the member alias's name");
  next();
  if (tok != '=')
    tcc_error("member alias '%s': 'alias %s = member.member;'", get_tok_str(name, NULL), get_tok_str(name, NULL));
  next();
  for (;;)
  {
    if (tok < TOK_UIDENT)
      tcc_error("member alias '%s': its target is a member, then '.member' as deep as it goes",
                get_tok_str(name, NULL));
    tok_str_add(path, tok);
    next();
    if (tok != '.')
      break;
    tok_str_add(path, '.');
    next();
  }
  if (tok != ';')
    expect("';' after the member alias");
  next();
  /* its first member is the struct's, declared above it */
  {
    Sym *f;
    const int first = tok_str_buf(path)[0];
    for (f = st->next; f && (f->v & ~SYM_FIELD) != first; f = f->next)
      ;
    if (!f)
      tcc_error("member alias '%s': '%s' is no member declared above it", get_tok_str(name, NULL),
                get_tok_str(first, NULL));
  }
  tok_str_add(path, 0);
  if (!(n & (n - 1)))
  {
    const int m = n ? 2 * n : 4;
    yasc_malias_tag = tcc_realloc(yasc_malias_tag, m * sizeof(Sym *));
    yasc_malias_name = tcc_realloc(yasc_malias_name, m * sizeof(int));
    yasc_malias_path = tcc_realloc(yasc_malias_path, m * sizeof(TokenString *));
  }
  yasc_malias_tag[n] = st;
  yasc_malias_name[n] = name;
  yasc_malias_path[n] = path;
  yasc_nb_member_aliases = n + 1;
}

/* unary.c: tok is the member's name after '.' or '->' on type T.  A member
   alias of T's struct: the name reads as its path (`st_atim . tv_sec`), so
   the access goes on through it */
void yasc_member_alias_use(CType *t)
{
  tcc_size_t cumofs;
  int i;
  if ((t->t & VT_BTYPE) != VT_STRUCT || !t->ref || tok < TOK_UIDENT || find_field(t, tok | SYM_FIELD, &cumofs, NULL))
    return;
  for (i = 0; i < yasc_nb_member_aliases; i++)
    if (yasc_malias_tag[i] == t->ref && yasc_malias_name[i] == tok)
    {
      TokenString *ts = tok_str_alloc();
      const int *p = tok_str_buf(yasc_malias_path[i]);
      while (*p)
        tok_str_add(ts, *p++);
      tok_str_add(ts, 0);
      begin_macro(ts, 1);
      next();
      return;
    }
}

static void yasc_member_alias_reset(void)
{
  int i;
  for (i = 0; i < yasc_nb_member_aliases; i++)
    tok_str_free(yasc_malias_path[i]);
  tcc_free(yasc_malias_tag);
  tcc_free(yasc_malias_name);
  tcc_free(yasc_malias_path);
  yasc_malias_tag = NULL;
  yasc_malias_name = NULL;
  yasc_malias_path = NULL;
  yasc_nb_member_aliases = 0;
}

/* T is a word alias (`alias complex = _Complex;`) in force here: its
   keyword, else 0 */
int yasc_word_alias_target(int t)
{
  const int i = yasc_tok_alias_find(t);
  return i >= 0 && yasc_tok_alias_nparams[i] < 0 ? yasc_tok_alias_target[i] : 0;
}

/* `alias NAME = KEYWORD;` (yasc_alias_decl, tok past '='): NAME is another
   spelling of a C keyword -- complex.h's `complex` of `_Complex`.  It
   follows the namespace as other aliases do (M.complex, `import M *`); the
   C header gets `#define NAME KEYWORD`.  The declaration itself goes on as
   an extern int that is never used: the name's symbol, for the namespace. */
static void yasc_word_alias(CType *type, int v, int exported)
{
  const char *name = get_tok_str(v, NULL);
  int target = tok;

  if (type->t & (VT_TYPEDEF | VT_STATIC | VT_INLINE | VT_ARRAY) || (type->t & VT_BTYPE) != VT_INT || type->ref)
    tcc_error("alias '%s' of a word: 'alias %s = KEYWORD;' (no type, no declarator)", name, name);
  if (target < TOK_IDENT || target >= TOK_UIDENT)
    tcc_error("alias '%s': 'alias %s = %s;' names a C keyword (a type word such as _Complex or _Bool, or a "
              "qualifier)",
              name, name, get_tok_str(target, NULL));
  next();
  if (tok != ';')
    tcc_error("alias '%s': the keyword, then ';' (one word)", name);
  type->t = VT_INT | VT_EXTERN;
  if (yasc_cif_open)
  {
    /* in a `constexpr if` arm: the C header's arm defines it, for C only
       (yasc importers get the alias, where the arm is theirs) */
    TCCState *s1 = tcc_state;
    const int plain = yasc_ns_plain_tok(v);
    if (exported)
    {
      cstr_printf(&s1->yasc_c_header_text, "#ifndef __YASC__\n#define %s %s\n#endif\n",
                  get_tok_str(plain ? plain : v, NULL), get_tok_str(target, NULL));
      yasc_cif_any = 1;
    }
    yasc_alias_no_cdef = exported;
    if (yasc_cif_skip)
    {
      yasc_alias_piece_drop = exported; /* another target's: importers do not get it */
      return;
    }
    yasc_tok_alias_add(v, target, -1, NULL, NULL);
    return;
  }
  yasc_tok_alias_add(v, target, -1, NULL, NULL);
  if (!exported || !tcc_state->module_header_dir)
    return;
  {
    const int plain = yasc_ns_plain_tok(v);
    CString cdef;
    cstr_new(&cdef);
    cstr_printf(&cdef, "%s %s", get_tok_str(plain ? plain : v, NULL), get_tok_str(target, NULL));
    cstr_ccat(&cdef, 0);
    tcc_free(yasc_alias_cdef);
    yasc_alias_cdef = tcc_strdup(cdef.data);
    cstr_free(&cdef);
  }
}

/* T is a file-scope alias of @assert */
int yasc_tok_alias_is_assert(int t)
{
  const int i = yasc_tok_alias_find(t);
  return i >= 0 && yasc_tok_alias_target[i] == yasc_at_assert_tok();
}

/* The suffix of an integer constant of type T (CType.t): long first, which
   is VT_LLONG on x86_64 */
static const char *yasc_int_suffix(int t)
{
  const int u = t & VT_UNSIGNED;
  if (t & VT_LONG)
    return u ? "UL" : "L";
  if ((t & VT_BTYPE) == VT_LLONG)
    return u ? "ULL" : "LL";
  return u ? "U" : "";
}

/* `literal` parameters (C23 7.22.4's integer-constant macros): next() tells
   yasc_lit_track every token; in a call of a constexpr function that has one,
   at that argument's top level, the number read is one of the parameter's
   type (yasc_lit_read: parse_number asks).  The lexer does it, not the call:
   a body saved for later (-O1) keeps its tokens as read, the suffix gone. */
static YascCfn *yasc_lit_c;
static int yasc_lit_state, yasc_lit_depth, yasc_lit_arg, yasc_lit_name;
/* the state before the token tracked last: unget_tok gives that token back */
static struct
{
  YascCfn *c;
  int state, depth, arg, name, on;
} yasc_lit_before;

static void yasc_lit_arm(void)
{
  yasc_lit_on = yasc_lit_arg < YASC_BORROWS_MAX_PARAMS && yasc_lit_c->literal[yasc_lit_arg];
}

ST_FUNC void yasc_lit_track(void)
{
  const int t = tok;
  yasc_lit_before.c = yasc_lit_c, yasc_lit_before.state = yasc_lit_state, yasc_lit_before.depth = yasc_lit_depth;
  yasc_lit_before.arg = yasc_lit_arg, yasc_lit_before.name = yasc_lit_name, yasc_lit_before.on = yasc_lit_on;
  if (yasc_lit_state == 2)
  {
    if (t == '(' || t == '[' || t == '{')
      yasc_lit_depth++, yasc_lit_on = 0;
    else if (t == ')' || t == ']' || t == '}')
    {
      if (--yasc_lit_depth == 0)
        yasc_lit_state = 0, yasc_lit_on = 0;
    }
    else if (t == ',' && yasc_lit_depth == 1)
      yasc_lit_arg++, yasc_lit_arm();
    return;
  }
  if (yasc_lit_state == 1 && t == '(')
  {
    yasc_lit_state = 2, yasc_lit_depth = 1, yasc_lit_arg = 0;
    yasc_lit_arm();
    return;
  }
  yasc_lit_state = 0;
  if (t >= TOK_UIDENT)
  {
    const int i = yasc_tok_alias_find(t);
    if (i >= 0 && yasc_tok_alias_cfn[i] && yasc_tok_alias_cfn[i]->lits)
      yasc_lit_state = 1, yasc_lit_c = yasc_tok_alias_cfn[i], yasc_lit_name = t;
  }
}

/* unget_tok: the token current until now is read again, tracked again */
ST_FUNC void yasc_lit_unget(void)
{
  yasc_lit_c = yasc_lit_before.c, yasc_lit_state = yasc_lit_before.state, yasc_lit_depth = yasc_lit_before.depth;
  yasc_lit_arg = yasc_lit_before.arg, yasc_lit_name = yasc_lit_before.name, yasc_lit_on = yasc_lit_before.on;
}

/* parse_number: N (OV: wider than 64 bits), SUFFIXED, is argument
   yasc_lit_arg of yasc_lit_c: tok becomes a constant of its parameter's type */
ST_FUNC void yasc_lit_read(unsigned long long n, int ov, int suffixed)
{
  const char *f = get_tok_str(yasc_lit_name, NULL);
  const int t = yasc_lit_c->ltype[yasc_lit_arg], u = t & VT_UNSIGNED;
  const int bits = (t & VT_BTYPE) == VT_LLONG ? 64 : 32;
  unsigned long long max;
  yasc_lit_on = 0; /* one number: a second one is no literal argument */
  if (suffixed)
    tcc_error("argument %d of '%s' is a 'literal' parameter's: write it without a suffix (its type gives it, "
              "as C's macro pastes it)",
              yasc_lit_arg + 1, f);
  max = u ? (bits == 64 ? ~0ULL : (1ULL << bits) - 1) : (1ULL << (bits - 1)) - 1;
  if (ov || n > max)
  {
    char tb[64];
    CType ct;
    ct.t = t, ct.ref = NULL;
    type_to_str(tb, sizeof tb, &ct, NULL);
    tcc_error("argument %d of '%s' does not fit its 'literal' parameter's type '%s'", yasc_lit_arg + 1, f, tb);
  }
  if (pp_expr)
    tok = u ? TOK_CULLONG : TOK_CLLONG; /* #if's intmax_t, as for any number there */
  else
  {
    tok = (t & VT_LONG) ? TOK_CLONG : (t & VT_BTYPE) == VT_LLONG ? TOK_CLLONG : TOK_CINT;
    if (u)
      tok++;
  }
  tokc.i = n;
}

/* decl.c: a function that is not constexpr has no `literal` parameter */
static void yasc_literal_walk(CType *type, int level, int own_ok)
{
  Sym *pa;
  const int bt = type->t & VT_BTYPE;
  if (level > 8 || !type->ref)
    return;
  if (bt == VT_PTR)
    yasc_literal_walk(&type->ref->type, level + 1, 0);
  else if (bt == VT_FUNC)
  {
    yasc_literal_walk(&type->ref->type, level + 1, 0);
    for (pa = sym_first(type->ref); pa; pa = pa->next)
    {
      if (!own_ok && (pa->yasc & YASC_PARAM_LITERAL))
        tcc_error("'literal' is only a constexpr function's parameter: its argument is pasted into the function's "
                  "C macro");
      yasc_literal_walk(&pa->type, level + 1, 0);
    }
  }
}

/* TYPE, declared; CONSTEXPR: a constexpr function, whose own parameters may
   say `literal` */
void yasc_literal_params_check(CType *type, int is_constexpr)
{
  yasc_literal_walk(type, 0, is_constexpr);
}

/* ARG, a `literal` parameter's (number K of NAME): an integer literal, maybe
   after a sign -- next() read it with the parameter's type (yasc_lit_read) */
static void yasc_lit_arg_check(int name, int k, TokenString *arg, int ptok)
{
  const int *p = tok_str_buf(arg), *stop = p + arg->len;
  int t, n = 0, ok = 1, sign = 0;
  CValue cv;
  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    if (t == TOK_LINENUM)
      continue;
    if (!n && !sign && (t == '-' || t == '+'))
      sign = 1;
    else if (!n && t >= TOK_CINT && t <= TOK_CULONG)
      n = 1;
    else
      ok = 0;
  }
  if (!ok || !n)
    tcc_error("argument %d of '%s' is an integer literal (its parameter '%s' is 'literal': C's macro pastes a "
              "suffix onto it)",
              k + 1, get_tok_str(name, NULL), get_tok_str(ptok, NULL));
}

/* the tokens of ARG, as `__yasc_alias_arg(T, (ARG))` into OUT */
static void yasc_cfn_put_arg(TokenString *out, int cast, TokenString *arg)
{
  const int *p = tok_str_buf(arg), *stop = p + arg->len;
  int t;
  CValue cv;
  tok_str_add(out, TOK___yasc_alias_arg);
  tok_str_add(out, '(');
  tok_str_add(out, cast);
  tok_str_add(out, ',');
  tok_str_add(out, '(');
  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    tok_str_add2(out, t, &cv);
  }
  tok_str_add(out, ')');
  tok_str_add(out, ')');
}

/* T names a constexpr function here */
static int yasc_is_cfn(int t)
{
  const int i = yasc_tok_alias_find(t);
  return i >= 0 && yasc_tok_alias_cfn[i];
}

/* ARG may do something when it is evaluated: an assignment, ++/--, a call
   (of anything but a constexpr function) */
static int yasc_cfn_arg_effects(TokenString *arg)
{
  const int *p = tok_str_buf(arg), *stop = p + arg->len;
  /* for each open parenthesis, whether it starts with a type: a cast's, whose
     ')' a '(' may follow without calling anything */
  char cast[32];
  int t, prev = 0, depth = 0, after_cast = 0;
  CValue cv;
  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    if (t == TOK_LINENUM)
      continue;
    if (t == '=' || t == TOK_INC || t == TOK_DEC || TOK_ASSIGN(t))
      return 1;
    if (t == '(' && (prev >= TOK_UIDENT ? !yasc_is_cfn(prev) && prev != TOK___yasc_alias_arg
                                        : prev == ']' || (prev == ')' && !after_cast)))
      return 1;
    if (prev == '(' && depth > 0 && depth <= (int)sizeof cast)
    {
      Sym *ts = t >= TOK_UIDENT ? sym_find(t) : NULL;
      cast[depth - 1] = t == TOK_INT || t == TOK_CHAR || t == TOK_SHORT || t == TOK_LONG || t == TOK_UNSIGNED ||
                        t == TOK_SIGNED1 || t == TOK_VOID || t == TOK_FLOAT || t == TOK_DOUBLE || t == TOK_BOOL ||
                        t == TOK_STRUCT || t == TOK_UNION || t == TOK_ENUM || t == TOK_CONST1 ||
                        t == TOK_VOLATILE1 || (ts && (ts->type.t & VT_TYPEDEF));
    }
    if (t == '(')
    {
      if (depth < (int)sizeof cast)
        cast[depth] = 0;
      depth++;
    }
    else if (t == ')' && depth > 0)
    {
      depth--;
      after_cast = depth < (int)sizeof cast && cast[depth];
    }
    prev = t;
  }
  return 0;
}

/* A call of constexpr function C (NAME), its arguments read: it reads as
   `__yasc_alias_arg(R, (EXPR))`, each parameter in EXPR the argument
   converted to its type -- a constant when the arguments are.  An argument
   that does something may not be evaluated twice. */
static TokenString *yasc_cfn_tokens(YascCfn *c, int name, TokenString **args, int na)
{
  TokenString *out = tok_str_alloc();
  const int *p;
  int t, k, prev = 0;
  CValue cv;
  for (k = 0; k < na; k++)
    if (c->literal[k])
      yasc_lit_arg_check(name, k, args[k], c->ptok[k]);
  for (k = 0; k < na; k++)
    if (c->uses[k] > 1 && yasc_cfn_arg_effects(args[k]))
      tcc_error("argument %d of '%s' is evaluated %d times (its parameter '%s' is used that often): give it no side "
                "effects (no assignment, ++, -- or call)",
                k + 1, get_tok_str(name, NULL), c->uses[k], get_tok_str(c->ptok[k], NULL));
  tok_str_add(out, TOK___yasc_alias_arg);
  tok_str_add(out, '(');
  tok_str_add(out, c->rcast);
  tok_str_add(out, ',');
  tok_str_add(out, '(');
  for (p = c->body;;)
  {
    tok_get(&t, &p, &cv);
    if (!t)
      break;
    for (k = 0; k < na && !(t == c->ptok[k] && prev != '.' && prev != TOK_ARROW); k++)
      ;
    if (k < na)
      yasc_cfn_put_arg(out, c->pcast[k], args[k]);
    else
      tok_str_add2(out, t, &cv);
    prev = t;
  }
  tok_str_add(out, ')');
  tok_str_add(out, ')');
  return out;
}

/* X converted to type T in a C header's macro, which `#if` may read too:
   an integer of int's rank or more by C's own conversions (`(x) + 0ULL`,
   no cast, no typedef name), anything else by a cast */
static void yasc_c_conv(CType *t, const char *x, CString *out)
{
  const int bt = t->t & VT_BTYPE, u = t->t & VT_UNSIGNED;
  if ((bt == VT_INT || bt == VT_LLONG) && !(t->t & VT_BITFIELD))
  {
    const char *suffix = yasc_int_suffix(t->t);
    (void)bt, (void)u;
    if (*suffix)
      cstr_printf(out, "((%s) + 0%s)", x, suffix);
    else
      cstr_printf(out, "(%s)", x);
    return;
  }
  {
    char tb[256];
    CType ct = *t;
    ct.t &= ~(VT_STORAGE | VT_CONSTANT);
    type_to_str_c_only = 1;
    type_to_str(tb, sizeof tb, &ct, NULL);
    type_to_str_c_only = 0;
    cstr_printf(out, "((%s)(%s))", tb, x);
  }
}

/* The C header's macro of constexpr function V (`NAME(P) TEXT`): its body
   as the source spells it from LINE on, each parameter converted.  A name
   in it must be one C reads: a parameter, a constant (a macro), another
   constexpr function, a member after '.' or '->', a keyword (sizeof). */
static char *yasc_cfn_c_text(CType *type, int v, int line, YascCfn *c, int np, int check)
{
  const char *n = get_tok_str(v, NULL), *p, *start = NULL;
  const size_t nl = strlen(n);
  CString src, body, out;
  Sym *pa;
  int k, depth = 0, prev_member = 0, prev_tag = 0;

  cstr_new(&src);
  /* an export's body was read already: its declaration is above LINE */
  if (!yasc_source_lines(line > 48 ? line - 48 : 1, 64, &src))
    tcc_error("constexpr function '%s': its text cannot be read from the source", n);
  cstr_ccat(&src, 0);
  /* `NAME(...) {`: a call of it (another body's) has no '{' after its ')';
     the last one starting on LINE or above (a `constexpr if`'s other arm may
     define the name too) */
  for (p = src.data; (p = strstr(p, n)); p += nl)
  {
    const char *q = p + nl, *c;
    int lv = 0, at = line > 48 ? line - 48 : 1;
    if ((p > src.data && (isid(p[-1]) || isnum(p[-1]))) || isid(*q) || isnum(*q))
      continue;
    for (c = src.data; c < p; c++)
      at += *c == '\n';
    if (at > line)
      break;
    while (*q == ' ' || *q == '\t')
      q++;
    if (*q != '(')
      continue;
    for (; *q; q++)
      if (*q == '(')
        lv++;
      else if (*q == ')' && --lv == 0)
        break;
    if (!*q)
      continue;
    for (q++; *q == ' ' || *q == '\t' || *q == '\n'; q++)
      ;
    if (*q == '{')
      start = q;
  }
  if (start)
  {
    for (p = start + 1; *p == ' ' || *p == '\t' || *p == '\n'; p++)
      ;
    start = !strncmp(p, "return", 6) && !isid(p[6]) ? p + 6 : NULL;
  }
  if (!start)
    tcc_error("constexpr function '%s': its text cannot be read from the source", n);
  cstr_new(&body);
  for (p = start; *p && !(depth == 0 && *p == ';');)
  {
    if (*p == ' ' || *p == '\t' || *p == '\n')
    {
      while (*p == ' ' || *p == '\t' || *p == '\n')
        p++;
      if (body.size && *p != ';')
        cstr_ccat(&body, ' ');
      continue;
    }
    if (p[0] == '/' && p[1] == '*')
    {
      const char *e = strstr(p + 2, "*/");
      p = e ? e + 2 : p + strlen(p);
      continue;
    }
    if (isid(*p))
    {
      const char *w = p;
      int x;
      while (isid(*p) || isnum(*p))
        p++;
      x = tok_alloc(w, p - w)->tok;
      for (k = 0; k < np && c->ptok[k] != x; k++)
        ;
      if (k < np && !prev_member && !prev_tag)
      {
        CString one;
        cstr_new(&one);
        cstr_cat(&one, w, p - w);
        cstr_ccat(&one, 0);
        for (pa = sym_first(type->ref); k--; pa = pa->next)
          ;
        if (pa->yasc & YASC_PARAM_LITERAL)
        {
          /* C23 7.22.4: the suffix pasted onto the literal */
          const char *sfx = yasc_int_suffix(pa->type.t);
          cstr_printf(&body, *sfx ? "%s ## %s" : "%s", one.data, sfx);
        }
        else
          yasc_c_conv(&pa->type, one.data, &body);
        cstr_free(&one);
      }
      else
      {
        /* a tag (`sizeof(struct h)`) or a typedef is declared in the header:
         * C reads it */
        if (check && !prev_member && !prev_tag && x >= TOK_UIDENT && !define_find(x) && !yasc_is_cfn(x) &&
            !(sym_find(x) && (sym_find(x)->type.t & VT_TYPEDEF)) &&
            strncmp(get_tok_str(x, NULL), "__builtin_", 10))
          tcc_error("constexpr function '%s': '%s' is no name its C macro can read (a parameter, a constant, a "
                    "constexpr function, a member, a __builtin_ function)",
                    n, get_tok_str(x, NULL));
        cstr_cat(&body, w, p - w);
      }
      prev_member = 0;
      prev_tag = x == TOK_STRUCT || x == TOK_UNION || x == TOK_ENUM;
      continue;
    }
    if (isnum(*p) || (*p == '.' && isnum(p[1])))
    {
      const char *w = p;
      while (isnum(*p) || isid(*p) || *p == '.' || ((*p == '+' || *p == '-') && strchr("eEpP", p[-1])))
        p++;
      cstr_cat(&body, w, p - w);
      prev_member = 0;
      continue;
    }
    if (*p == '"' || *p == '\'')
    {
      const char q = *p, *w = p++;
      while (*p && *p != q)
        p += p[0] == '\\' && p[1] ? 2 : 1;
      if (*p)
        p++;
      cstr_cat(&body, w, p - w);
      prev_member = 0;
      continue;
    }
    if (*p == '(' || *p == '[')
      depth++;
    else if (*p == ')' || *p == ']')
      depth--;
    prev_member = *p == '.' || (p[0] == '-' && p[1] == '>');
    if (p[0] == '-' && p[1] == '>')
      cstr_ccat(&body, *p++);
    cstr_ccat(&body, *p++);
  }
  cstr_ccat(&body, 0);
  cstr_new(&out);
  cstr_printf(&out, "%s(", get_tok_str(yasc_ns_plain_tok(v) ? yasc_ns_plain_tok(v) : v, NULL));
  for (k = 0; k < np; k++)
    cstr_printf(&out, "%s%s", k ? ", " : "", get_tok_str(c->ptok[k], NULL));
  cstr_cat(&out, ") ", -1);
  {
    CString r;
    int t0, t1;
    const int *bp = c->body;
    CValue cv0;
    cstr_new(&r);
    do
      tok_get(&t0, &bp, &cv0);
    while (t0 == TOK_LINENUM);
    do
      tok_get(&t1, &bp, &cv0);
    while (t1 == TOK_LINENUM);
    for (k = 0, pa = sym_first(type->ref); k < np && c->ptok[k] != t0; k++, pa = pa->next)
      ;
    /* `return c;` of the result's own type: converted once */
    if (!t1 && k < np && is_compatible_unqualified_types(&pa->type, &type->ref->type))
      cstr_cat(&r, body.data, -1);
    else
      yasc_c_conv(&type->ref->type, body.data, &r);
    cstr_ccat(&r, 0);
    cstr_cat(&out, r.data, -1);
    cstr_free(&r);
  }
  cstr_ccat(&out, 0);
  cstr_free(&src);
  cstr_free(&body);
  {
    char *t = tcc_strdup(out.data);
    cstr_free(&out);
    return t;
  }
}

/* decl.c: `constexpr T NAME(PARAMS) {` read (tok at '{'): a constexpr
   function.  Its body is one `return EXPR;`; a call reads as EXPR with the
   arguments converted to the parameters' types (yasc_cfn_use), so it is a
   constant expression when they are constants.  It follows the namespace
   (a symbol of the name, an unused extern function); an exported one's C
   header gets `#define NAME(P) (EXPR)`, each parameter converted as `#if`
   allows. */
void yasc_const_fn_decl(CType *type, int v, int exported, int in_module)
{
  const char *name = get_tok_str(v, NULL);
  YascCfn *c;
  Sym *pa, *sym;
  CType ft;
  int np = 0, k, line = file->line_num, prev = 0;
  const int *q;
  TokenString *body;

  if ((type->ref->type.t & VT_BTYPE) == VT_VOID)
    tcc_error("constexpr function '%s' returns a value: its body is 'return EXPR;'", name);
  if (type->ref->f.func_type == FUNC_ELLIPSIS)
    tcc_error("constexpr function '%s' has no variable arguments", name);
  c = tcc_mallocz(sizeof *c);
  for (pa = sym_first(type->ref); pa; pa = pa->next)
  {
    const int pv = pa->v & ~SYM_FIELD;
    if (pv < TOK_IDENT || pv >= SYM_FIRST_ANOM)
      tcc_error("constexpr function '%s' names its parameters", name);
    if (np == YASC_BORROWS_MAX_PARAMS)
      tcc_error("constexpr function '%s' has too many parameters", name);
    c->ptok[np] = pv;
    c->pcast[np] = yasc_alias_type_tok(v, np, &pa->type);
    if (pa->yasc & YASC_PARAM_LITERAL)
    {
      const int bt = pa->type.t & VT_BTYPE;
      if ((bt != VT_INT && bt != VT_LLONG) || IS_ENUM(pa->type.t) || (pa->type.t & (VT_BITFIELD | VT_ARRAY)))
        tcc_error("constexpr function '%s': 'literal' parameter '%s' wants an integer type of int's rank or more "
                  "(int, unsigned, long, long long): the type of a suffixed literal",
                  name, get_tok_str(pv, NULL));
      c->literal[np] = 1;
      c->ltype[np] = pa->type.t & (VT_BTYPE | VT_UNSIGNED | VT_LONG);
      c->lits = 1;
    }
    np++;
  }
  c->rcast = yasc_alias_type_tok(v, YASC_BORROWS_MAX_PARAMS, &type->ref->type);
  next();
  if (tok != TOK_RETURN)
    tcc_error("constexpr function '%s': its body is one 'return EXPR;'", name);
  next();
  body = tok_str_alloc();
  {
    int level = 0;
    while (tok != TOK_EOF && !(level == 0 && tok == ';'))
    {
      if (tok == '(' || tok == '[' || tok == '{')
        level++;
      else if (tok == ')' || tok == ']' || tok == '}')
        level--;
      if (tok == '{' || tok == '}')
        tcc_error("constexpr function '%s': its body is one 'return EXPR;'", name);
      tok_str_add_tok(body);
      next();
    }
  }
  next();
  if (tok != '}')
    tcc_error("constexpr function '%s': its body is one 'return EXPR;', nothing after it", name);
  /* the token after '}' is read once the function is known: an #if there
     may call it */
  tok_str_add(body, 0);
  /* its constants' macros: the tokens came from the export's replay, which
     next() does not expand again, and a call's tokens are not either */
  {
    TokenString *x = yasc_expand_tokens(tok_str_buf(body));
    tok_str_free(body);
    tok_str_add(x, 0);
    c->body = tok_str_ensure_heap(x);
    x->allocated_len = 0; /* the buffer is the function's */
    tok_str_free(x);
  }
  for (q = c->body;;)
  {
    int t;
    CValue cv;
    tok_get(&t, &q, &cv);
    if (!t)
      break;
    for (k = 0; k < np; k++)
      if (t == c->ptok[k] && prev != '.' && prev != TOK_ARROW && c->uses[k] < 255)
        c->uses[k]++;
    prev = t;
  }
  /* the header's text: as written (another target's arm: only that) */
  if (exported && (tcc_state->module_header_dir || yasc_cif_open))
  {
    char *text = yasc_cfn_c_text(type, v, line, c, np, !yasc_cif_skip);
    if (yasc_cif_open)
    {
      cstr_printf(&tcc_state->yasc_c_header_text, "#ifndef __YASC__\n#define %s\n#endif\n", text);
      yasc_cif_any = 1;
      yasc_alias_no_cdef = 1;
      tcc_free(text);
    }
    else
    {
      tcc_free(yasc_alias_cdef);
      yasc_alias_cdef = text;
    }
  }
  if (yasc_cif_skip)
  {
    yasc_alias_piece_drop = exported;
    tok_str_free_str(c->body);
    tcc_free(c);
    next();
    return;
  }
  yasc_tok_alias_add(v, 0, np, NULL, NULL);
  for (k = 0; k < yasc_nb_tok_aliases && yasc_tok_alias_name[k] != v; k++)
    ;
  if (yasc_tok_alias_cfn[k])
    tcc_error("constexpr function '%s' declared twice", name);
  yasc_tok_alias_cfn[k] = c;
  yasc_lit_watch += c->lits;
  ft = *type;
  ft.t = (ft.t & ~VT_STORAGE) | VT_EXTERN;
  sym = sym_push(v, &ft, VT_CONST, 0);
  if (in_module)
    yasc_module_sym(sym, exported);
  next();
}

/* tok is the target of the token alias I: another token alias declared
   before it is read as it says; any other name is the file-scope one it was
   at the declaration, whatever is in scope here (primary.c) */
static void yasc_tok_alias_resolve(int i)
{
  int j;
  for (j = 0; j < i; j++)
    if (yasc_tok_alias_name[j] == tok)
    {
      yasc_tok_alias_use(j);
      return;
    }
  yasc_alias_file_tok = tok;
}

/* unary(): tok is the alias of entry I.  It becomes its target; a call of an
   alias with an argument list becomes the target's call, the arguments read
   and put where the list says, each in parentheses (each once: the call
   evaluates each once, as a function call would) */
void yasc_tok_alias_use(int i)
{
  const unsigned char *map = yasc_tok_alias_map[i];
  const int name = tok, n = yasc_tok_alias_nparams[i];
  TokenString *args[YASC_BORROWS_MAX_PARAMS], *out;
  int na = 0, level, j;

  if (yasc_tok_alias_target[i] == yasc_at_assert_tok())
  {
    /* `@assert` then the call's '(' (builtin/misc.c at_assert) */
    tok = tok_alloc_const("assert");
    unget_tok('@');
    return;
  }
  if (!map && !yasc_tok_alias_cfn[i])
  {
    tok = yasc_tok_alias_target[i];
    yasc_tok_alias_resolve(i);
    return;
  }
  next();
  if (tok != '(')
    tcc_error(yasc_tok_alias_cfn[i] ? "'%s' is a constexpr function: it can only be called"
                                    : "alias '%s' puts its arguments in another order: it can only be called",
              get_tok_str(name, NULL));
  next();
  while (tok != ')')
  {
    if (na == YASC_BORROWS_MAX_PARAMS)
      tcc_error("too many arguments to alias '%s'", get_tok_str(name, NULL));
    args[na] = tok_str_alloc();
    int conds = 0; /* `?` still waiting for its `:`: a comma belongs to it */
    for (level = 0; !(level == 0 && (tok == ')' || (tok == ',' && !conds)));)
    {
      if (tok == TOK_EOF)
        tcc_error("unexpected end of file in a call of alias '%s'", get_tok_str(name, NULL));
      if (level == 0 && tok == '?')
        conds++;
      else if (level == 0 && tok == ':' && conds)
        conds--;
      if (tok == '(' || tok == '[' || tok == '{')
        level++;
      else if (tok == ')' || tok == ']' || tok == '}')
        level--;
      tok_str_add_tok(args[na]);
      next();
    }
    na++;
    if (tok == ',')
      next();
  }
  if (na != n)
    tcc_error("alias '%s' takes %d argument%s, not %d", get_tok_str(name, NULL), n, n == 1 ? "" : "s", na);
  if (yasc_tok_alias_cfn[i])
  {
    out = yasc_cfn_tokens(yasc_tok_alias_cfn[i], name, args, na);
    for (j = 0; j < na; j++)
      tok_str_free(args[j]);
    tok_str_add(out, 0);
    begin_macro(out, 1);
    next();
    return;
  }
  out = tok_str_alloc();
  tok_str_add(out, yasc_tok_alias_target[i]);
  tok_str_add(out, '(');
  for (j = 0; j < map[0]; j++)
  {
    const TokenString *a = args[map[1 + j]];
    const int *p = tok_str_buf((TokenString *)a), *stop = p + a->len;
    int t;
    CValue cv;
    if (j)
      tok_str_add(out, ',');
    tok_str_add(out, '(');
    if (yasc_tok_alias_cast[i] && yasc_tok_alias_cast[i][map[1 + j]])
    {
      /* `__yasc_alias_arg(T, (arg))`: the argument converted to the
         parameter's type as a call converts it (primary.c) */
      tok_str_add(out, TOK___yasc_alias_arg);
      tok_str_add(out, '(');
      tok_str_add(out, yasc_tok_alias_cast[i][map[1 + j]]);
      tok_str_add(out, ',');
      tok_str_add(out, '(');
    }
    while (p < stop)
    {
      tok_get(&t, &p, &cv);
      tok_str_add2(out, t, &cv);
    }
    if (yasc_tok_alias_cast[i] && yasc_tok_alias_cast[i][map[1 + j]])
      tok_str_add(out, ')'), tok_str_add(out, ')');
    tok_str_add(out, ')');
  }
  tok_str_add(out, ')');
  tok_str_add(out, 0);
  for (j = 0; j < na; j++)
    tok_str_free(args[j]);
  begin_macro(out, 1);
  next();
  yasc_tok_alias_resolve(i);
}

/* tccpp.c expr_preprocess: tok in a yasc `#if` names no macro.  A constexpr
   function's call goes into STR as it reads in code (1); anything else is
   C's 0 (0) */
ST_FUNC int yasc_cfn_pp(TokenString *str)
{
  const int i = yasc_nb_tok_aliases && tok >= TOK_UIDENT ? yasc_tok_alias_find(tok) : -1;
  TokenString *saved_macro, *body;
  const int *p, *stop;
  int t;
  CValue cv;
  if (i < 0 || !yasc_tok_alias_cfn[i])
    return 0;
  /* yasc_tok_alias_use reads the call and starts its tokens: taken back here */
  saved_macro = tok_macro_stack();
  yasc_tok_alias_use(i);
  body = tok_macro_stack();
  if (body == saved_macro)
    return 0;
  for (tok_str_add_tok(str), p = macro_ptr, stop = tok_str_buf(body) + body->len; p < stop && *p;)
  {
    tok_get(&t, &p, &cv);
    tok_str_add2(str, t, &cv);
  }
  macro_ptr = p;
  return 1;
}

static void yasc_tok_alias_reset(void)
{
  int i;
  for (i = 0; i < yasc_nb_tok_aliases; i++)
  {
    tcc_free(yasc_tok_alias_map[i]), tcc_free(yasc_tok_alias_cast[i]);
    if (yasc_tok_alias_cfn[i])
      tok_str_free_str(yasc_tok_alias_cfn[i]->body), tcc_free(yasc_tok_alias_cfn[i]);
  }
  tcc_free(yasc_tok_alias_map);
  tcc_free(yasc_tok_alias_cast);
  tcc_free(yasc_tok_alias_cfn);
  yasc_lit_watch = yasc_lit_on = yasc_lit_state = 0;
  yasc_tok_alias_cast = NULL;
  yasc_tok_alias_cfn = NULL;
  tcc_free(yasc_tok_alias_nparams);
  tcc_free(yasc_tok_alias_name);
  tcc_free(yasc_tok_alias_target);
  yasc_tok_alias_name = yasc_tok_alias_target = yasc_tok_alias_nparams = NULL;
  yasc_tok_alias_map = NULL;
  yasc_nb_tok_aliases = 0;
  yasc_alias_file_tok = 0;
  tcc_free(yasc_alias_cdef);
  yasc_alias_cdef = NULL;
  yasc_alias_no_cdef = yasc_alias_piece_drop = 0;
  cstr_free(&yasc_assert_cdefs);
  cstr_new(&yasc_assert_cdefs);
}

/* `alias void NAME(T e) = @assert;` (tok past `@assert`): what a call of
   NAME reads as.  The C header gets C's assert macro, by the name NAME,
   after the include guard: every #include defines it again from the NDEBUG
   in force there (C 7.2).  Variadic as in C23, so a comma inside the
   expression is no second argument. */
static void yasc_alias_assert(CType *type, int v, int exported)
{
  const char *name = get_tok_str(v, NULL);
  Sym *pa = sym_first(type->ref);

  if (tok != ';')
    tcc_error("alias '%s': '@assert' takes its operand from the alias's parameter: write '= @assert;'", name);
  if ((type->ref->type.t & VT_BTYPE) != VT_VOID || !pa || pa->next ||
      type->ref->f.func_type == FUNC_ELLIPSIS)
    tcc_error("alias '%s' of @assert: 'alias void %s(bool e) = @assert;' (void, one parameter)", name, name);
  yasc_tok_alias_add(v, yasc_at_assert_tok(), 1, NULL, NULL);
  if (!exported || !tcc_state->module_header_dir)
    return;
  yasc_alias_no_cdef = 1;
  cstr_printf(&yasc_assert_cdefs,
              "\n#ifndef __YASC__\n"
              "#undef %s\n"
              "#ifdef NDEBUG\n"
              "#define %s(...) ((void)0)\n"
              "#else\n"
              "#define %s(...) ((__VA_ARGS__) ? (void)0 : __assert_fail(#__VA_ARGS__, __FILE__, __LINE__, __func__))\n"
              "#endif\n"
              "#endif\n",
              name, name, name);
}

/* An alias says of its pointers what its target does, as a redeclaration's
   must: ALIAS's parameters go where MAP says (NULL: in order) */
static void yasc_alias_contract(CType *alias, CType *target_type, int target, int v, const unsigned char *map)
{
  Sym *pa, *tp = sym_first(target_type->ref);
  const char *w = yasc_contract_diff(&alias->ref->type, &target_type->ref->type);
  int j, k, moved = 0;
  if (map)
    for (j = 0; j < map[0]; j++)
      moved |= map[1 + j] != j;
  /* `borrows(...)` counts the parameters, which the list moved */
  if (w && !(moved && !strcmp(w, "borrows(...)")))
    tcc_error("alias '%s' does not match its target '%s': the result differs in %s", get_tok_str(v, NULL),
              get_tok_str(target, NULL), w);
  for (j = 0, pa = sym_first(alias->ref); tp && (map ? j < map[0] : pa != NULL); j++, tp = tp->next)
  {
    if (map)
      for (pa = sym_first(alias->ref), k = 0; k < map[1 + j]; k++)
        pa = pa->next;
    w = yasc_contract_diff(&pa->type, &tp->type);
    if (w && !(moved && !strcmp(w, "borrows(...)")))
      tcc_error("alias '%s' does not match its target '%s': parameter %d differs in %s", get_tok_str(v, NULL),
                get_tok_str(target, NULL), j + 1, w);
    if (!map)
      pa = pa->next;
  }
}

/* decl.c: the declarator of `alias T NAME(PARAMS)` was read (V its name, L
   VT_CONST at file scope), tok is at `= TARGET`.  Reads it, checks it and
   gives the declaration its symbol (AD->asm_label) or its token alias.
   EXPORTED: in a module's export section, so its C header gets a macro. */
void yasc_alias_decl(CType *type, AttributeDef *ad, int v, int l, int exported)
{
  const char *name = get_tok_str(v, NULL);
  char buf1[256], buf2[256];
  CString cdef;
  Sym *s, *pa;
  int target, variadic, first, c_target, builtin, nparams = 0, k, j;
  /* `= TARGET(b, a)`: [0] how many arguments, then the parameter each is */
  unsigned char map[1 + YASC_BORROWS_MAX_PARAMS], *mapp = NULL;
  const int generic = yasc_alias_generic; /* a parameter said `auto` */
  int ptok[YASC_BORROWS_MAX_PARAMS];
  int cast[YASC_BORROWS_MAX_PARAMS], *castp = NULL;

  yasc_alias_generic = 0;
  if (l != VT_CONST)
    tcc_error("alias '%s' wants file scope", name);
  if (ad->yasc_alias == 2)
  {
    CString lt, rt;
    int one;
    const int line = file->line_num;
    if (tok != '=')
      tcc_error("alias '%s' needs its target: 'alias %s = KEYWORD;' or 'alias T %s(params) = target;'", name, name,
                name);
    next();
    /* one keyword: a word alias; declaration words, an attribute list or
       nothing: an attribute alias */
    cstr_new(&lt);
    cstr_new(&rt);
    one = !yasc_alias_source(name, line, &lt, &rt) || yasc_one_word(rt.data);
    cstr_free(&lt);
    cstr_free(&rt);
    if (one && tok != ';')
      yasc_word_alias(type, v, exported);
    else
    {
      CType ft = *type; /* `alias __c(auto n, ...) = ...`: its parameters name the macro's */
      type->t = VT_INT | VT_EXTERN;
      yasc_attr_alias(v, &ft, exported, line);
    }
    return;
  }
  if (type->t & VT_TYPEDEF)
    tcc_error("'alias' does not make a typedef: '%s' (write the typedef itself)", name);
  if ((type->t & VT_BTYPE) != VT_FUNC)
    tcc_error("alias '%s' wants a function declarator: 'alias T %s(params) = target;'", name, name);
  if (type->t & VT_INLINE)
    tcc_error("alias '%s' cannot be inline: it has no body", name);
  /* no symbol of its own, private or not: it names TARGET's */
  type->t = (type->t & ~VT_STATIC) | VT_EXTERN;
  variadic = type->ref->f.func_type == FUNC_ELLIPSIS;
  for (pa = sym_first(type->ref); pa; pa = pa->next)
  {
    const int pv = pa->v & ~SYM_FIELD;
    if (pv < TOK_IDENT || pv >= SYM_FIRST_ANOM)
      tcc_error("alias '%s' names its parameters: the C header's macro takes them", name);
    if (nparams == YASC_BORROWS_MAX_PARAMS)
      tcc_error("alias '%s' has too many parameters", name);
    ptok[nparams++] = pv;
  }
  if (tok != '=')
    tcc_error("alias '%s' needs its target: 'alias ... %s(...) = target;'", name, name);
  next();
  /* `alias __yl_nonnull(...) = __attribute__((...));`: an attribute alias */
  if (tok == TOK_ATTRIBUTE1 || tok == TOK_ATTRIBUTE2 || tok == ';' || (tok >= TOK_IDENT && tok < TOK_UIDENT))
  {
    yasc_attr_alias(v, type, exported, file->line_num);
    return;
  }
  if (yasc_cif_open)
    tcc_error("alias '%s' in a 'constexpr if': only a word or attribute alias may differ by target", name);
  if (tok == '@')
  {
    next();
    if (tok < TOK_IDENT || strcmp(get_tok_str(tok, NULL), "assert"))
      tcc_error("alias '%s': '@%s' is no builtin an alias can name (there is @assert)", name,
                get_tok_str(tok, NULL));
    next();
    yasc_alias_assert(type, v, exported);
    return;
  }
  if (tok < TOK_IDENT || tok >= SYM_FIRST_ANOM)
    expect("the alias's target (a function or a compiler builtin)");
  target = tok;
  next();
  /* the target's arguments: the alias's parameters, each once, in its order */
  if (tok == '(')
  {
    unsigned char used[YASC_BORROWS_MAX_PARAMS] = {0};
    if (variadic)
      tcc_error("alias '%s': a variadic alias passes its arguments as they are (no argument list)", name);
    map[0] = 0;
    next();
    while (tok != ')')
    {
      for (k = 0; k < nparams && ptok[k] != tok; k++)
        ;
      if (k == nparams)
        tcc_error("alias '%s': the target's arguments are its parameters, and '%s' is not one", name,
                  get_tok_str(tok, NULL));
      if (used[k]++)
        tcc_error("alias '%s': '%s' is passed twice (each parameter once: its argument is evaluated once)", name,
                  get_tok_str(tok, NULL));
      map[1 + map[0]++] = (unsigned char)k;
      next();
      if (tok == ',')
        next();
      else if (tok != ')')
        expect("',' or ')'");
    }
    next();
    for (k = 0; k < nparams; k++)
      if (!used[k])
        tcc_error("alias '%s': parameter '%s' is not passed to '%s'", name, get_tok_str(ptok[k], NULL),
                  get_tok_str(target, NULL));
    mapp = map;
  }
  if (tok == ',')
    tcc_error("alias '%s': one alias per declaration", name);
  if (tok != ';')
    tcc_error("alias '%s': its target is a name (or a call of it with the parameters), '%s', then ';'", name,
              get_tok_str(target, NULL));
  if (target == v)
    tcc_error("alias '%s' names itself", name);
  s = sym_find(v);
  if (s && !s->sym_scope && (s->type.t & VT_BTYPE) == VT_FUNC && !(s->type.t & VT_TYPEDEF))
  {
    /* only the same alias said again: not a function of its own, nor an
       alias of something else */
    const Sym *ts = sym_find(target);
    const int label = ts && ts->asm_label ? ts->asm_label : target;
    for (k = 0; k < yasc_nb_tok_aliases && yasc_tok_alias_name[k] != v; k++)
      ;
    if (!(s->type.t & VT_EXTERN) && k == yasc_nb_tok_aliases)
      tcc_error("alias '%s': '%s' is already defined", name, name);
    if (s->asm_label && s->asm_label != label)
      tcc_error("alias '%s' already names '%s'", name, get_tok_str(s->asm_label, NULL));
  }
  s = sym_find(target);
  c_target = target;
  /* a compiler builtin: unary() reads the word itself (its declaration, if
     tccdecls.h has one, only types it), so a symbol of that name would be
     a call to nothing; the uses read as the word instead */
  builtin = target < TOK_BUILTIN_END && (target == TOK_alloca || !strncmp(get_tok_str(target, NULL), "__builtin_", 10));
  if (s && !(s->type.t & VT_TYPEDEF) && (s->type.t & VT_BTYPE) == VT_FUNC)
  {
    /* the types agree: as declared, or argument by argument through the list;
       an `auto` parameter leaves them to the target */
    if (!generic && !mapp && !is_compatible_types(type, &s->type))
    {
      type_to_str(buf1, sizeof buf1, type, name);
      type_to_str(buf2, sizeof buf2, &s->type, get_tok_str(target, NULL));
      tcc_error("alias '%s' does not match its target: '%s' against '%s'", name, buf1, buf2);
    }
    if (!generic)
      yasc_alias_contract(type, &s->type, target, v, mapp);
    if (!generic && mapp)
    {
      Sym *tp = sym_first(s->type.ref);
      if (!is_compatible_types(&type->ref->type, &s->type.ref->type))
        tcc_error("alias '%s' does not return what '%s' does", name, get_tok_str(target, NULL));
      for (j = 0; j < map[0]; j++, tp = tp ? tp->next : NULL)
      {
        for (pa = sym_first(type->ref), k = 0; k < map[1 + j]; k++)
          pa = pa->next;
        if (!tp && s->type.ref->f.func_type != FUNC_ELLIPSIS)
          tcc_error("alias '%s' passes '%s' more arguments than it takes", name, get_tok_str(target, NULL));
        if (tp && !is_compatible_unqualified_types(&pa->type, &tp->type))
        {
          type_to_str(buf1, sizeof buf1, &pa->type, get_tok_str(ptok[map[1 + j]], NULL));
          type_to_str(buf2, sizeof buf2, &tp->type, NULL);
          tcc_error("alias '%s': '%s' goes to an argument of type '%s'", name, buf1, buf2);
        }
      }
      if (tp)
        tcc_error("alias '%s' passes '%s' fewer arguments than it takes", name, get_tok_str(target, NULL));
      /* what lands in the target's `...` is converted to the alias's type
         first, as the parameter the alias declares */
      memset(cast, 0, sizeof cast);
      for (j = 0, tp = sym_first(s->type.ref); j < map[0]; j++, tp = tp ? tp->next : NULL)
      {
        if (tp)
          continue;
        for (pa = sym_first(type->ref), k = 0; k < map[1 + j]; k++)
          pa = pa->next;
        cast[k] = yasc_alias_type_tok(v, k, &pa->type);
        castp = cast;
      }
    }
    if ((s->ymod & YASC_MODULE_OWN) && !(s->ymod & YASC_EXPORT) && exported)
      tcc_error("exported alias '%s' names the module's private '%s': export it too (importers and the C "
                "header call it)",
                name, get_tok_str(target, NULL));
    /* a token alias has no symbol of its own to share */
    for (k = 0; k < yasc_nb_tok_aliases && yasc_tok_alias_name[k] != target; k++)
      ;
    if (builtin || mapp || generic || (s->type.t & VT_STATIC) || k < yasc_nb_tok_aliases)
    {
      yasc_tok_alias_add(v, target, nparams, mapp, castp); /* the uses read as it */
      /* a body names the alias, not a static target: the pruner of unused
         statics (inline/emit.c) does not see through it */
      if (s->type.t & VT_STATIC)
        s->a.used = 1;
    }
    else
      ad->asm_label = s->asm_label ? s->asm_label : target;
  }
  else if (s)
    tcc_error("alias '%s': '%s' is not a function", name, get_tok_str(target, NULL));
  else if (builtin)
  {
    /* no declaration to compare with or to convert the arguments: they
       take the alias's parameter types, as a call's would (an `auto` alias
       leaves them as they are) */
    if (!generic && !variadic && nparams)
    {
      if (!mapp)
      {
        map[0] = (unsigned char)nparams;
        for (k = 0; k < nparams; k++)
          map[1 + k] = (unsigned char)k;
        mapp = map;
      }
      for (pa = sym_first(type->ref), k = 0; pa; pa = pa->next, k++)
        cast[k] = yasc_alias_type_tok(v, k, &pa->type);
      castp = cast;
    }
    yasc_tok_alias_add(v, target, nparams, mapp, castp);
  }
  else
    tcc_error("alias '%s': '%s' is not declared (a function or a compiler builtin)", name,
              get_tok_str(target, NULL));
  if (!exported || !tcc_state->module_header_dir)
    return;
  /* C: `NAME(a, b) TARGET(a, b)` (the list's order on the right); variadic
     `NAME(...) TARGET(__VA_ARGS__)`, which also holds a call with no variable
     arguments */
  cstr_new(&cdef);
  {
    const int plain = yasc_ns_plain_tok(c_target);
    const char *tn = get_tok_str(plain ? plain : c_target, NULL);
    int pass;
    for (pass = 0; pass < 2; pass++)
    {
      cstr_cat(&cdef, pass ? tn : name, -1);
      cstr_ccat(&cdef, '(');
      first = 1;
      if (variadic)
        cstr_cat(&cdef, pass ? "__VA_ARGS__" : "...", -1);
      else
        for (j = 0; j < (pass && mapp ? map[0] : nparams); j++)
        {
          if (!first)
            cstr_cat(&cdef, ", ", -1);
          first = 0;
          const int pi = pass && mapp ? map[1 + j] : j;
          /* a parameter of the target's name would replace the callee too */
          const char *pn = get_tok_str(ptok[pi], NULL);
          const char *pre = !strcmp(pn, tn) ? "__ya_" : "";
          if (pass && castp && castp[pi])
          {
            /* `(T)(x)`: the conversion the yasc call makes */
            char tb[256];
            Sym *ps = sym_first(type->ref);
            for (k = 0; k < pi; k++)
              ps = ps->next;
            type_to_str_c_only = 1;
            type_to_str(tb, sizeof tb, &ps->type, NULL);
            type_to_str_c_only = 0;
            cstr_printf(&cdef, "(%s)(%s%s)", tb, pre, pn);
          }
          else
            cstr_printf(&cdef, "%s%s", pre, pn);
        }
      cstr_ccat(&cdef, ')');
      if (!pass)
        cstr_ccat(&cdef, ' ');
    }
  }
  cstr_ccat(&cdef, 0);
  tcc_free(yasc_alias_cdef);
  yasc_alias_cdef = tcc_strdup(cdef.data);
  cstr_free(&cdef);
}

/* the C header's marker of an alias's line: `#define ` and the text after it */
static int yasc_cdefine_tok(void)
{
  return tok_alloc_const("__yasc_cdefine");
}

/* the C header's marker of lines written as they are (a `const?` twin) */
static int yasc_craw_tok(void)
{
  return tok_alloc_const("__yasc_craw");
}

/* The C text of an export from token START of OUT on defines something with a
   body (a struct, union or enum, a static inline function): C may see it only
   once, but a name list copies it into an importer's header too (<mqueue.h>
   takes `struct timespec` from sys._time).  Both copies come from this text,
   so a guard named after the module and what the piece defines keeps the
   second one out: its tag (`struct tm {`), else its first name of NAMES
   (comma-joined: `typedef struct { ... } div_t;`, an inline function). */
static void yasc_c_guard_body(TokenString *out, int start, const char *names)
{
  const int *p = tok_str_buf(out) + start, *stop = tok_str_buf(out) + out->len;
  int t, n, i, *saved, body = 0, prev = 0, prev2 = 0, tag = 0;
  CValue cv;
  CString g, open;
  const char *m = tcc_state->yasc_module;

  if (!m)
    return;
  while (p < stop && !body)
  {
    tok_get(&t, &p, &cv);
    body = t == '{';
    if (body && prev >= TOK_UIDENT && (prev2 == TOK_STRUCT || prev2 == TOK_UNION || prev2 == TOK_ENUM))
      tag = prev;
    prev2 = prev, prev = t;
  }
  if (!body || (!tag && !names[0]))
    return;
  cstr_new(&g);
  for (; *m; m++)
    cstr_ccat(&g, *m == '.' ? '_' : *m);
  cstr_ccat(&g, '_');
  if (tag)
    cstr_cat(&g, get_tok_str(tag, NULL), -1);
  else
    for (; *names && *names != ','; names++)
      cstr_ccat(&g, *names);
  cstr_ccat(&g, 0);
  cstr_new(&open);
  cstr_printf(&open, "#ifndef __yasc_def_%s\n#define __yasc_def_%s\n", g.data, g.data);
  cstr_ccat(&open, 0);
  n = out->len - start;
  saved = tcc_malloc(n * sizeof(int));
  memcpy(saved, tok_str_buf(out) + start, n * sizeof(int));
  out->len = start;
  tok_str_add(out, yasc_craw_tok());
  cv.str.data = open.data;
  cv.str.size = open.size;
  tok_str_add2(out, TOK_STR, &cv);
  for (i = 0; i < n; i++)
    tok_str_add(out, saved[i]);
  tcc_free(saved);
  tok_str_add(out, yasc_craw_tok());
  cv.str.data = "\n#endif";
  cv.str.size = sizeof "\n#endif";
  tok_str_add2(out, TOK_STR, &cv);
  cstr_free(&open);
  cstr_free(&g);
}

static void yasc_c_text(CString *cs, TokenString *str);

/* Exported function V has a `const?` parameter: after its standard C
   prototype, C23 code gets a twin with the const -- the same symbol (an asm
   label) -- and a macro that picks it by the argument's type:
     long __yasc_cg_strtol(char const * s, const char * * endptr, int base) __asm__("strtol");
     #define strtol(s, endptr, base) _Generic((endptr), const char * *: ...)(...)
   Regular C's own call keeps its type checks either way.  The twin is the
   prototype's own tokens -- OUT's FROM..END, `const?` having stood at QPOS --
   with the const put back, so it names the types as the source does
   (intmax_t, wchar_t): a resolved type is the generating target's, and the
   header serves others (x86_64's intmax_t is long, ARM's long long). */
static void yasc_qconst_twin(TokenString *out, int v, int from, int qpos, int end)
{
  Sym *f = sym_find(v), *pa;
  TokenString *proto, *ptype;
  CString t, ty;
  CValue cv;
  char tw[160];
  const char *name = get_tok_str(v, NULL);
  int k, q = -1, pname = 0;

  if (!f || (f->type.t & VT_BTYPE) != VT_FUNC)
    return;
  if (f->type.ref->f.func_type == FUNC_ELLIPSIS)
    tcc_error("-fmodule-header: '%s' has a 'const?' parameter and variable arguments: C's _Generic twin cannot "
              "pass them",
              name);
  for (pa = sym_first(f->type.ref), k = 0; pa; pa = pa->next, k++)
    if (pa->yasc & YASC_PARAM_QCONST)
    {
      if (q >= 0)
        tcc_error("-fmodule-header: '%s' has two 'const?' parameters: C's _Generic twin picks by one", name);
      q = k, pname = pa->v & ~SYM_FIELD;
    }
  if (q < 0)
    return;
  if (qpos < from || qpos > end || end > out->len)
    tcc_error("-fmodule-header: '%s': the 'const?' parameter's place in the C prototype is lost", name);
  snprintf(tw, sizeof tw, "__yasc_cg_%s", name);

  /* the twin's tokens (named TW), and the `const?` parameter's type without
     its name: what _Generic picks the twin by */
  proto = tok_str_alloc();
  ptype = tok_str_alloc();
  {
    const int *base = tok_str_buf(out), *p = base + from, *e = base + end;
    int tt, named = 0, depth = 0, param = -1;
    for (;;)
    {
      if (p - base == qpos)
      {
        int next_tt = 0;
        const int *np = p;
        CValue ncv;
        if (np < e)
          tok_get(&next_tt, &np, &ncv);
        if (next_tt != TOK_CONST1)
        {
          tok_str_add(proto, TOK_CONST1);
          if (param == q)
            tok_str_add(ptype, TOK_CONST1);
        }
      }
      if (p >= e)
        break;
      tok_get(&tt, &p, &cv);
      if (!named && tt == v)
      {
        named = 1;
        tok_str_add(proto, tok_alloc_const(tw));
        continue;
      }
      tok_str_add2(proto, tt, &cv);
      if (!named)
        continue;
      if (tt == '(' && depth++ == 0)
      {
        param = 0;
        continue;
      }
      if (tt == ')' && --depth == 0)
      {
        param = -1;
        continue;
      }
      if (tt == ',' && depth == 1)
      {
        param++;
        continue;
      }
      if (param == q && depth >= 1 && tt != pname)
        tok_str_add2(ptype, tt, &cv);
    }
  }

  cstr_new(&t);
  cstr_printf(&t, "\n#if __STDC_VERSION__ > 201710L && !defined(__cplusplus)\n");
  cstr_ccat(&t, 0);
  tok_str_add(out, yasc_craw_tok());
  cv.str.data = t.data;
  cv.str.size = t.size;
  tok_str_add2(out, TOK_STR, &cv);
  cstr_free(&t);
  {
    const int *p = tok_str_buf(proto), *e = p + proto->len;
    int tt;
    while (p < e)
    {
      tok_get(&tt, &p, &cv);
      tok_str_add2(out, tt, &cv);
    }
  }
  cstr_new(&ty);
  yasc_c_text(&ty, ptype);
  cstr_ccat(&ty, 0);
  cstr_new(&t);
  cstr_printf(&t, " __asm__(\"%s\");\n#define %s(", name, name);
  for (pa = sym_first(f->type.ref), k = 0; pa; pa = pa->next, k++)
    cstr_printf(&t, "%s%s", k ? ", " : "", get_tok_str(pa->v & ~SYM_FIELD, NULL));
  cstr_printf(&t, ") _Generic((%s), %s: %s, default: %s)(", get_tok_str(pname, NULL), ty.data, tw, name);
  for (pa = sym_first(f->type.ref), k = 0; pa; pa = pa->next, k++)
    cstr_printf(&t, "%s%s", k ? ", " : "", get_tok_str(pa->v & ~SYM_FIELD, NULL));
  cstr_printf(&t, ")\n#endif");
  cstr_ccat(&t, 0);
  tok_str_add(out, yasc_craw_tok());
  cv.str.data = t.data;
  cv.str.size = t.size;
  tok_str_add2(out, TOK_STR, &cv);
  cstr_free(&t);
  cstr_free(&ty);
  tok_str_free(proto);
  tok_str_free(ptype);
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

/* A deallocator named in owned(...), takes(...) or __attribute__((malloc(...))):
   its C symbol.  An imported declaration says owned(M.free), the importer's own
   code owned(free); both release through the one C function `free`, so the
   lifetime check compares that name. */
ST_FUNC int yasc_dealloc_tok(int t)
{
  const int p = yasc_ns_plain_tok(t);
  return p ? p : t;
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

static void yasc_alias_add(const char *path, YascLoaded *m, int restricted)
{
  YascAlias *a;
  const char *dot = strchr(path, '.');
  int prefix;

  a = yasc_alias_find(path, &prefix);
  if (a)
  {
    if (a->mod != m)
      tcc_error("'%s' already names module '%s'", path, a->mod->name);
    else /* one import without a name list names the whole module: that is the wider rule */
      a->restricted = a->restricted && restricted;
    return;
  }
  a = tcc_mallocz(sizeof *a);
  a->path = tcc_strdup(path);
  a->mod = m;
  a->first = tok_alloc(path, dot ? dot - path : (int)strlen(path))->tok;
  a->restricted = restricted;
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

static int yasc_ns_lookup(YascLoaded *m, int x);
static void yasc_star_add_only(YascLoaded *m, const int *names, int nb);

/* A plain name's entry in the `*` map, OLD, and another module's export Q of
   it: Q when it is the first, -1 when two modules export it (write which) --
   but one tag that one module only declares and another defines is one type
   (yasc_tags_one_type): the complete one; and two typedefs of one type are
   one name, as C lets a typedef be repeated (tcc's stddef and a libc's
   stdint both say ptrdiff_t) */
static int yasc_star_merge(int old, int q)
{
  Sym *a, *b;
  if (!old || old == q)
    return q;
  if (old < 0)
    return old;
  a = sym_find(old);
  b = sym_find(q);
  if (a && b && (a->type.t & VT_TYPEDEF) && (b->type.t & VT_TYPEDEF) && is_compatible_types(&a->type, &b->type))
    return old;
  a = sym_tag_head(old);
  b = sym_tag_head(q);
  if (a && b && yasc_tags_one_type(a, b))
  {
    /* the one whose tag is complete, unless the other also exports the name
       (`stat`, sys.stat's function and struct, and a module that only points
       at struct stat) */
    if (!sym_find(q) && (a->c >= 0 || b->c < 0))
      return old;
    if (!sym_find(old) && (b->c >= 0 || a->c < 0))
      return q;
  }
  return -1;
}

/* `import M *;`: M's exports by their plain names too */
static void yasc_star_add(YascLoaded *m)
{
  int i;
  for (i = 0; i < m->nb_own; i++)
  {
    const int q = m->own[i];
    int *slot = yasc_plain_slot(&yasc_star_map, &yasc_star_len, yasc_ns_plain_tok(q));
    *slot = yasc_star_merge(*slot, q);
  }
  /* what it re-exports comes by plain names too (an import cycle is an
     error, so this ends); a part re-exported by a name list, those names */
  for (i = 0; i < m->nb_reexp; i++)
    if (m->reexp_only && m->reexp_only[i])
      yasc_star_add_only(m->reexp[i], m->reexp_only[i], m->nb_reexp_only[i]);
    else
      yasc_star_add(m->reexp[i]);
}

/* `import M: x, ...;`: x as M's importer would write it, by its plain name
   too.  A name M does not export says which module was asked (its re-exports
   are part of what it exports, so yasc_ns_lookup finds those). */
static void yasc_only_add(YascLoaded *m, const char *name)
{
  int v = tok_alloc(name, strlen(name))->tok;
  int q = yasc_ns_lookup(m, v);
  if (!q)
  {
    tcc_error("module '%s' has no export '%s'", m->name, name);
    return;
  }
  {
    int *slot = yasc_plain_slot(&yasc_star_map, &yasc_star_len, v);
    *slot = yasc_star_merge(*slot, q);
  }
}

/* M's export named X as the token its importers declare it by: M.X, or the
   export of a module M re-exports; 0 when there is none */
static int yasc_ns_lookup(YascLoaded *m, int x)
{
  int q = yasc_ns_tok(m->name, get_tok_str(x, NULL)), i, j;
  if (sym_find(q) || sym_tag_head(q))
    return q;
  for (i = 0; i < m->nb_cx; i++)
    if (m->cx[i] == x)
      return q;
  for (i = 0; i < m->nb_reexp; i++)
  {
    /* re-exported by a name list: only those names, constants too */
    if (m->reexp_only && m->reexp_only[i])
    {
      for (j = 0; j < m->nb_reexp_only[i] && m->reexp_only[i][j] != x; j++)
        ;
      if (j == m->nb_reexp_only[i])
        continue;
    }
    if ((q = yasc_ns_lookup(m->reexp[i], x)))
      return q;
  }
  return 0;
}

/* a loaded module's constant is a macro of its plain name: it would replace
   another module's export that an import brought by that name */
static void yasc_constant_clash(void)
{
  int i, j;
  for (i = 0; i < nb_yasc_loaded; i++)
  {
    YascLoaded *n = yasc_loaded[i];
    for (j = 0; j < n->nb_cx; j++)
    {
      const int x = n->cx[j];
      const int q = x - TOK_IDENT < yasc_star_len ? yasc_star_map[x - TOK_IDENT] : 0;
      if (q > 0 && (sym_find(q) || sym_tag_head(q)) && q != yasc_ns_lookup(n, x))
        tcc_error("'%s' is exported by more than one module: '%s' has a constant of that name, which a use of "
                  "it would read",
                  get_tok_str(x, NULL), n->name);
    }
  }
}

/* M re-exported by the plain NAMES only: those by their plain names */
static void yasc_star_add_only(YascLoaded *m, const int *names, int nb)
{
  int i;
  for (i = 0; i < nb; i++)
  {
    const int q = yasc_ns_lookup(m, names[i]);
    int *slot;
    if (!q)
      continue;
    slot = yasc_plain_slot(&yasc_star_map, &yasc_star_len, names[i]);
    *slot = yasc_star_merge(*slot, q);
  }
}

/* sym_find / struct_find found nothing for V: an `import M *` name */
/* V is SELF.x, the module being compiled's x as another interface names it:
   x's token, else 0 */
static int yasc_self_plain(int v)
{
  const char *n, *m = tcc_state->yasc_module;
  size_t l;
  if (!m || v < TOK_IDENT || v >= tok_ident)
    return 0;
  n = get_tok_str(v, NULL);
  l = strlen(m);
  if (strncmp(n, m, l) || n[l] != '.' || !n[l + 1] || strchr(n + l + 1, '.'))
    return 0;
  return tok_alloc(n + l + 1, strlen(n + l + 1))->tok;
}

/* a tag's name without its module ("sys.stat.stat" -> "stat") */
static const char *yasc_tag_plain(Sym *s)
{
  const char *n = get_tok_str(s->v & ~SYM_STRUCT, NULL), *dot = strrchr(n, '.');
  return dot ? dot + 1 : n;
}

/* Modules are translation units of their own, so C 6.2.7 holds between
   them: two struct (or union) types with the same tag, at least one never
   completed, are compatible.  A module that only points at `struct stat`
   declares it without a body; its importers see that as the type
   <sys/stat.h>'s module defines.  Only between a module's tag and another
   module's (or a plain C one): inside one unit C's own rule stands. */
ST_FUNC int yasc_tags_one_type(Sym *s1, Sym *s2)
{
  const char *n1, *n2;
  if (!nb_yasc_loaded && !tcc_state->yasc_module)
    return 0;
  if (!s1 || !s2 || (s1->c >= 0 && s2->c >= 0))
    return 0;
  if ((s1->type.t & (VT_BTYPE | VT_STRUCT_MASK)) != (s2->type.t & (VT_BTYPE | VT_STRUCT_MASK)))
    return 0;
  if ((s1->v & ~SYM_STRUCT) < TOK_IDENT || (s2->v & ~SYM_STRUCT) < TOK_IDENT ||
      (s1->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM || (s2->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM)
    return 0;
  n1 = get_tok_str(s1->v & ~SYM_STRUCT, NULL);
  n2 = get_tok_str(s2->v & ~SYM_STRUCT, NULL);
  if (!strchr(n1, '.') && !strchr(n2, '.'))
    return 0;
  return !strcmp(yasc_tag_plain(s1), yasc_tag_plain(s2));
}

/* TYPE is a struct or union nobody completed under its own name: where the
   unit has the one complete type C 6.2.7 makes it (a module only points at
   `struct T`, another module or the unit defines it), TYPE becomes that one.
   With two such it stays incomplete. */
__attribute__((noinline)) ST_FUNC void yasc_tag_complete(CType *type)
{
  Sym *const s = type->ref, *found = NULL;
  const char *plain;
  int i;

  if (!nb_yasc_loaded || (type->t & VT_BTYPE) != VT_STRUCT || !s || s->c >= 0)
    return;
  if ((s->v & ~SYM_STRUCT) < TOK_IDENT || (s->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM)
    return;
  plain = yasc_tag_plain(s);
  /* i == -1: the unit's own tag of the plain name */
  for (i = -1; i < nb_yasc_loaded; i++)
  {
    Sym *c = sym_tag_head(i < 0 ? tok_alloc(plain, strlen(plain))->tok : yasc_ns_tok(yasc_loaded[i]->name, plain));
    if (!c || c == found || c->c < 0 || c->sym_scope || c->type.t != s->type.t || !yasc_tags_one_type(s, c))
      continue;
    if (found)
      return;
    found = c;
  }
  if (found)
    type->ref = found;
}

__attribute__((noinline)) ST_FUNC Sym *yasc_star_sym(int v, int tag)
{
  const int i = v - TOK_IDENT;
  int q;
  if (yasc_self_ns && (q = yasc_self_plain(v)))
    return tag ? sym_tag_head(q) : sym_find(q);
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
    tcc_error("'%s' is exported by more than one module imported with '*' or a name list: write which (MODULE.%s)", name, name);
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
      {
        if (yasc_aliases[j]->restricted)
          tcc_error("'%s' undeclared: module %s exports it, but this file's 'import %s:' does not list it: write %s.%s",
                    buf, m->name, m->name, yasc_aliases[j]->path, buf);
        else
          tcc_error("'%s' undeclared: module %s exports it, write %s.%s", buf, m->name, yasc_aliases[j]->path, buf);
      }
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

/* the constexpr names an interface's c_header blocks carry */
typedef struct YascCx
{
  int *v, n;
} YascCx;

/* what yasc_import's interface has given so far: nothing reads another
   interface between its blocks and its YascLoaded */
static YascCx yasc_cx_pending;

/* BLOCK's `#pragma tcc yasc_constexpr NAME` lines, added to yasc_cx_pending.
   noinline: yasc_import's frame stays as it was */
static __attribute__((noinline)) void yasc_cx_scan(const char *block)
{
  YascCx *const cx = &yasc_cx_pending;
  static const char mark[] = "#pragma tcc yasc_constexpr ";
  const char *w, *e;
  for (w = strstr(block, mark); w; w = strstr(w, mark))
  {
    w += sizeof mark - 1;
    for (e = w; isid(*e) || isnum(*e); e++)
      ;
    if (e == w)
      continue;
    if (!(cx->n & (cx->n - 1)))
      cx->v = tcc_realloc(cx->v, (cx->n ? 2 * cx->n : 1) * sizeof(int));
    cx->v[cx->n++] = tok_alloc(w, e - w)->tok;
  }
}

/* Q (M.X) is a constant M exports: X's macro, which the importer reads as
   its value; NULL for any other export */
static Sym *yasc_ns_constexpr(int q, int x)
{
  Sym *s;
  if (sym_find(q) || sym_tag_head(q))
    return NULL;
  s = define_find(x);
  return s && (s->type.t & MACRO_CONSTEXPR) ? s : NULL;
}

/* tok is FIRST, the first part of an alias: read `ALIAS.name` as the token
   M.name, or leave FIRST alone when no '.' follows.  A longer alias wins
   (`a.b.x` with `import a; import a.b;` is a.b's x). */
static void yasc_ns_qualify(int first)
{
  CString path, ext;
  YascAlias *a, *na, *outer = NULL;
  Sym *cx;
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
    /* tok is the '.' after PATH; a constexpr's name is read, not its value */
    {
      const int saved = yasc_constexpr_name;
      yasc_constexpr_name = 1;
      next();
      yasc_constexpr_name = saved;
    }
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
    if ((cx = yasc_ns_constexpr(q, x)))
      pp_subst_constexpr(cx, 1);
    else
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
  if ((cx = yasc_ns_constexpr(q, x)))
    pp_subst_constexpr(cx, 0);
  else
    tok = q;
}

/* `PATH.X` in a constexpr string's initializer, read as written
   (decl.c yasc_const_str_decl): PATH an imported module (or alias), X its
   exported constexpr.  Errors otherwise; X's macro has the plain name. */
ST_FUNC void yasc_ns_check_constexpr(const char *path, int x)
{
  YascAlias *a;
  int prefix, q;

  a = yasc_alias_find(path, &prefix);
  if (!a)
  {
    if (yasc_loaded_find(path))
      tcc_error("module '%s' is not imported here (another module loaded it): import %s", path, path);
    tcc_error("no module '%s' is imported", path);
  }
  if (!(q = yasc_ns_lookup(a->mod, x)))
    tcc_error("module '%s' has no export '%s'", a->mod->name, get_tok_str(x, NULL));
  if (!yasc_ns_constexpr(q, x))
    tcc_error("'%s.%s' is not a 'constexpr' string", path, get_tok_str(x, NULL));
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
  /* an interface whose reading stopped at an error */
  tcc_free(yasc_cx_pending.v);
  yasc_cx_pending.v = NULL;
  yasc_cx_pending.n = 0;
  for (i = 0; i < nb_yasc_loaded; i++)
  {
    tcc_free(yasc_loaded[i]->name);
    tcc_free(yasc_loaded[i]->own);
    tcc_free(yasc_loaded[i]->cx);
    tcc_free(yasc_loaded[i]->reexp);
    dynarray_reset(&yasc_loaded[i]->includes, &yasc_loaded[i]->nb_includes);
    dynarray_reset(&yasc_loaded[i]->imports, &yasc_loaded[i]->nb_imports);
    dynarray_reset(&yasc_loaded[i]->c_includes, &yasc_loaded[i]->nb_c_includes);
    tcc_free(yasc_loaded[i]->c_header);
    tcc_free(yasc_loaded[i]->c_header_end);
    tcc_free(yasc_loaded[i]->c_text);
    tcc_free(yasc_loaded[i]->c_text_priv);
    dynarray_reset(&yasc_loaded[i]->piece_names, &yasc_loaded[i]->nb_pieces);
    dynarray_reset(&yasc_loaded[i]->piece_names_priv, &yasc_loaded[i]->nb_pieces_priv);
    tcc_free(yasc_loaded[i]->piece_end);
    tcc_free(yasc_loaded[i]->piece_end_priv);
    tcc_free(yasc_loaded[i]->notice);
    for (int k = 0; k < yasc_loaded[i]->nb_reexp; k++)
      if (yasc_loaded[i]->reexp_only)
        tcc_free(yasc_loaded[i]->reexp_only[k]);
    tcc_free(yasc_loaded[i]->reexp_only);
    tcc_free(yasc_loaded[i]->nb_reexp_only);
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
  yasc_self_ns = 0;
  if (yasc_self_loaded)
  {
    tcc_free(yasc_self_loaded->name);
    tcc_free(yasc_self_loaded);
    yasc_self_loaded = NULL;
  }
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
  int level = 0, prev = 0, tag_waits = 0, is_inline = 0, end = YASC_END_DECL, len, seen_eq = 0;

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
      else if (yasc_is_inline_kw(t) || t == TOK_constexpr)
        is_inline = 1; /* a constexpr function's body is its interface too */
      else if (t == '=')
        seen_eq = 1; /* an initializer: `(int){ 1 }` is no function's body */
      else if (t == '{')
      {
        if (!tag_waits && !seen_eq && prev == ')')
        {
          end = YASC_END_HEAD;
          break;
        }
        tag_waits = 0;
      }
      else if (t == '(')
      {
        /* an attribute's, a yasc qualifier's (`struct tok borrows(text) {`)
           or a tagged union's (`union(k) {`) parentheses: still the tag */
        if (prev != TOK_ATTRIBUTE1 && prev != TOK_ATTRIBUTE2 && prev != TOK_borrows && prev != TOK_takes &&
            prev != TOK_owned && prev != TOK_UNION && prev != '@' && prev != TOK_TYPEOF1 && prev != TOK_TYPEOF2 &&
            prev != TOK_TYPEOF3 && prev != TOK_ALIGNOF1 && prev != TOK_ALIGNOF2 && prev != TOK_ALIGNOF3 &&
            prev != TOK_SIZEOF)
          tag_waits = 0;
      }
      else if (t < TOK_IDENT && t != ')' && t != ':')
        tag_waits = 0;
    }
    tok_str_add_tok(str);
    if (level == 0 && t == ';')
      break;
    if (t == TOK_constexpr && tcc_state->yasc)
      yasc_constexpr_name = 1; /* its name is kept, not expanded (tccpp.c next) */
    if (t == '{' || t == '(' || t == '[')
      level++;
    else if (t == '}' || t == ')' || t == ']')
      level--;
    prev = t;
    next();
  }
  /* the export section declares; a body there would be read by every
     -fmodule-interface of the module (an inline one is the interface) */
  if (end == YASC_END_HEAD && !is_inline && !yasc_pending_method)
  {
    pp_pragma_capture = saved_capture;
    tcc_error("an exported function's body in the export section: declare it there and define it below the "
              "section (only an inline function's body belongs to the interface)");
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

  /* a member after '.' or '->' is in its struct's own name space */
  if (t < TOK_UIDENT || prev == '.' || prev == TOK_ARROW)
    return;
  s = sym_find(t);
  if (!s)
    return;
  if (s->type.t & VT_TYPEDEF)
  {
    if ((s->ymod & (YASC_MODULE_OWN | YASC_EXPORT)) == YASC_MODULE_OWN)
      tcc_error("an exported declaration uses the private typedef '%s': export it", get_tok_str(t, NULL));
    if (yasc_private_only(s))
      tcc_error("a public declaration uses the typedef '%s', which is in 'export private { ... }': move it to "
                "'export public { ... }'", get_tok_str(t, NULL));
    return;
  }
  if (IS_ENUM_VAL(s->type.t))
  {
    if (s->type.ref && yasc_private_tag(s->type.ref))
      tcc_error("an exported declaration uses '%s' of a private enum: export the enum", get_tok_str(t, NULL));
    if (s->type.ref && yasc_private_only(s->type.ref))
      tcc_error("a public declaration uses '%s', of an enum in 'export private { ... }': move the enum to "
                "'export public { ... }'", get_tok_str(t, NULL));
    return;
  }
  if (in_body &&
      (s->ymod & (YASC_MODULE_OWN | YASC_EXPORT)) == YASC_MODULE_OWN)
    tcc_error("an exported inline function uses the private '%s': export it", get_tok_str(t, NULL));
  if (in_body && yasc_private_only(s))
    tcc_error("a public inline function uses '%s', which is in 'export private { ... }': move it to "
              "'export public { ... }'", get_tok_str(t, NULL));
}

/* T is a type specifier where a declaration's words are read */
static int yasc_type_word(int t, int prev)
{
  Sym *s;
  switch (t)
  {
  case TOK_INT:
  case TOK_CHAR:
  case TOK_SHORT:
  case TOK_LONG:
  case TOK_FLOAT:
  case TOK_DOUBLE:
  case TOK_VOID:
  case TOK_BOOL:
  case TOK_UNSIGNED:
  case TOK_SIGNED1:
  case TOK_SIGNED2:
  case TOK_SIGNED3:
    return 1;
  case '}': /* `struct { ... } x` */
    return 1;
  }
  if (t < TOK_UIDENT)
    return 0;
  if (prev == TOK_STRUCT || prev == TOK_UNION || prev == TOK_ENUM)
    return 1;
  s = sym_find(t);
  return s && (s->type.t & VT_TYPEDEF);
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

/* T is __attribute__ and `((yasc_discard))` follows at P (__yl_discard
   expanded): yasc's alone, no C compiler knows it -- the tokens it takes */
static int yasc_discard_attr(int t, const int *p, const int *stop)
{
  const int *q = p;
  int n;
  if (t != TOK_ATTRIBUTE1 && t != TOK_ATTRIBUTE2)
    return 0;
  if (yasc_peek(q, stop, &q) != '(' || yasc_peek(q, stop, &q) != '(')
    return 0;
  n = yasc_peek(q, stop, &q);
  if (n < TOK_IDENT || (strcmp(get_tok_str(n, NULL), "yasc_discard") && strcmp(get_tok_str(n, NULL), "__yasc_discard__")))
    return 0;
  return yasc_peek(q, stop, &q) == ')' && yasc_peek(q, stop, &q) == ')' ? 5 : 0;
}

/* The array size after the '[' at P names an identifier (or a yasc word,
   `?sz`) before its ']' */
static int yasc_size_names(const int *p, const int *stop)
{
  int t, depth = 0;
  CValue cv;
  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    t &= ~SYM_FIELD;
    if (t == '[')
      depth++;
    else if (t == ']' && depth-- == 0)
      return 0;
    else if (t >= TOK_UIDENT)
      return 1;
  }
  return 0;
}

/* The export just parsed: append its piece to the interface.
 * - an object: `extern` in front, initializers left out;
 * - a function definition: its head and ';';
 * - an inline definition: all of it, as `static inline`. */
static void yasc_export_piece(void);

/* ... and its C declaration to its level's C text */
/* The names an export declares, comma-joined into NAMES: the function's
   (the identifier before its parameter list), else the last identifier at
   the top level (a variable, a typedef), and an enum's constants.  An
   umbrella that re-exports a part by a name list picks the part's C text by
   them. */
/* A yasc word that takes a (...) in a declaration: owned(free), borrows(s),
   takes(p), c_api(T) */
static int yasc_paren_word(int t)
{
  static const char *const words[] = {"owned", "borrows", "takes", "c_api"};
  const char *n = get_tok_str(t, NULL);
  int i;
  for (i = 0; i < (int)(sizeof words / sizeof words[0]); i++)
    if (!strcmp(n, words[i]))
      return 1;
  return 0;
}

/* The name of the declarator in parentheses that begins at V[I], a '(' before
   a '*' (`int (*B)(int)`, `void (*?d)(void)`, `void (*signal(int))(int)`):
   its first name past the qualifiers, or 0 */
static int yasc_paren_declared(const int *v, int i, int nv)
{
  int depth;

  if (i + 1 >= nv || v[i + 1] != '*')
    return 0;
  for (depth = 0; i < nv; i++)
  {
    int t = v[i];
    if (t == '(')
      depth++;
    else if (t == ')')
    {
      if (!--depth)
        break;
    }
    else if ((t == TOK_ATTRIBUTE1 || t == TOK_ATTRIBUTE2) && i + 1 < nv && v[i + 1] == '(')
    {
      /* `(* __attribute__((unused)) cb)`: skipped with its arguments */
      int d = 0;
      for (i++; i < nv; i++)
        if (v[i] == '(')
          d++;
        else if (v[i] == ')' && !--d)
          break;
    }
    else if (t >= TOK_UIDENT && !yasc_ptr_qual(t))
    {
      /* `@(view, c_api(T))`, `borrows(s)`: the word and what it takes */
      if (v[i - 1] != '@' && !yasc_paren_word(t))
        return t;
      if (i + 1 < nv && v[i + 1] == '(')
      {
        int d = 0;
        for (i++; i < nv; i++)
          if (v[i] == '(')
            d++;
          else if (v[i] == ')' && !--d)
            break;
      }
    }
    else if (t == '@' && i + 1 < nv && v[i + 1] == '(')
    {
      int d = 0;
      for (i++; i < nv; i++)
        if (v[i] == '(')
          d++;
        else if (v[i] == ')' && !--d)
          break;
    }
  }
  return 0;
}

static void yasc_piece_declared(TokenString *str, CString *names)
{
  const int *p = tok_str_buf(str), *stop = p + str->len;
  int *v = NULL, nv = 0, cap = 0, t, i, depth = 0, last = 0, fn = 0, in_enum = 0, enum_depth = 0, paren = 0;
  int init = 0; /* past a declarator's '=' */
  CValue cv;

  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    if (nv == cap)
      v = tcc_realloc(v, (cap = cap ? cap * 2 : 32) * sizeof(int));
    v[nv++] = t;
  }
  for (i = 0; i < nv; i++)
  {
    t = v[i];
    if (t == TOK_ENUM)
      in_enum = 1;
    /* a declarator list: each one's name */
    if (t == ',' && !depth)
    {
      if (paren)
        fn = paren;
      if (fn || last)
      {
        if (names->size)
          cstr_ccat(names, ',');
        cstr_cat(names, get_tok_str(fn ? fn : last, NULL), -1);
      }
      fn = last = paren = init = 0;
      continue;
    }
    if (t == '=' && !depth)
      init = 1;
    if (t == '(' && !depth && !paren && !init)
      paren = yasc_paren_declared(v, i, nv);
    if (t == '(' || t == '[' || t == '{')
    {
      if (t == '{' && in_enum && !enum_depth)
        enum_depth = depth + 1;
      depth++;
      continue;
    }
    if (t == ')' || t == ']' || t == '}')
    {
      if (t == '}' && enum_depth == depth)
        enum_depth = 0, in_enum = 0;
      depth--;
      continue;
    }
    if (t < TOK_UIDENT || (i && v[i - 1] == '@'))
      continue;
    /* an enum's constant: NAME followed by '=', ',' or '}' in its braces */
    if (enum_depth && depth == enum_depth && i + 1 < nv && (v[i + 1] == '=' || v[i + 1] == ',' || v[i + 1] == '}'))
    {
      if (names->size)
        cstr_ccat(names, ',');
      cstr_cat(names, get_tok_str(t, NULL), -1);
      continue;
    }
    if (depth || init)
      continue;
    /* the function's name is the last word before a '(' at the top level:
       `*?owned(free) malloc(...)`; a yasc word's (...) is not its list */
    if (i + 1 < nv && v[i + 1] == '(' && !yasc_paren_word(t))
      fn = t;
    last = t;
  }
  /* a name in parentheses is the declared one: what stands before them is
     the type (`lib_int (*get)(void)`) */
  if (paren)
    fn = paren;
  if (fn || last)
  {
    if (names->size)
      cstr_ccat(names, ',');
    cstr_cat(names, get_tok_str(fn ? fn : last, NULL), -1);
  }
  cstr_ccat(names, 0);
  tcc_free(v);
}

static void yasc_export_finish(void)
{
  int pub = yasc_pending_level == YASC_LVL_PUBLIC;
  TokenString *t;
  char **pn;
  int npn;
  if (pub)
  {
    t = yasc_cheader, yasc_cheader = yasc_cheader_pub, yasc_cheader_pub = t;
    pn = yasc_piece_names, yasc_piece_names = yasc_piece_names_pub, yasc_piece_names_pub = pn;
    npn = nb_yasc_piece_names, nb_yasc_piece_names = nb_yasc_piece_names_pub, nb_yasc_piece_names_pub = npn;
  }
  yasc_export_piece();
  if (pub)
  {
    t = yasc_cheader, yasc_cheader = yasc_cheader_pub, yasc_cheader_pub = t;
    pn = yasc_piece_names, yasc_piece_names = yasc_piece_names_pub, yasc_piece_names_pub = pn;
    npn = nb_yasc_piece_names, nb_yasc_piece_names = nb_yasc_piece_names_pub, nb_yasc_piece_names_pub = npn;
  }
  yasc_pending_level = 0;
  yasc_check_pub = 0;
}

/* the end of a `constexpr if` group that held typedefs: their #if text is one
   piece of the C header's declarations, here in the module's order, named by
   what they declare (a name list picks it by those) */
static void yasc_cif_decl_piece(void)
{
  TokenString *t;
  CValue cv;
  char **pn;
  int npn, pub = yasc_export_block == YASC_LVL_PUBLIC;

  cstr_cat(&yasc_cif_dtext, "#endif", -1);
  cstr_ccat(&yasc_cif_dtext, 0);
  if (!tcc_state->module_header_dir)
    return;
  if (pub)
  {
    t = yasc_cheader, yasc_cheader = yasc_cheader_pub, yasc_cheader_pub = t;
    pn = yasc_piece_names, yasc_piece_names = yasc_piece_names_pub, yasc_piece_names_pub = pn;
    npn = nb_yasc_piece_names, nb_yasc_piece_names = nb_yasc_piece_names_pub, nb_yasc_piece_names_pub = npn;
  }
  if (!yasc_cheader)
    yasc_cheader = tok_str_alloc();
  tok_str_add(yasc_cheader, yasc_craw_tok());
  cv.str.data = yasc_cif_dtext.data;
  cv.str.size = yasc_cif_dtext.size;
  tok_str_add2(yasc_cheader, TOK_STR, &cv);
  tok_str_add(yasc_cheader, TOK_LINEFEED);
  dynarray_add(&yasc_piece_names, &nb_yasc_piece_names,
               tcc_strdup(yasc_cif_dnames.size ? yasc_cif_dnames.data : ""));
  if (pub)
  {
    t = yasc_cheader, yasc_cheader = yasc_cheader_pub, yasc_cheader_pub = t;
    pn = yasc_piece_names, yasc_piece_names = yasc_piece_names_pub, yasc_piece_names_pub = pn;
    npn = nb_yasc_piece_names, nb_yasc_piece_names = nb_yasc_piece_names_pub, nb_yasc_piece_names_pub = npn;
  }
}

static void yasc_c_api_list_error(void)
{
  tcc_error("-fmodule-header: c_api(...) in a declarator list has no C header form: declare it on its own");
}

/* `__attribute__((__nonnull__(1, 3)))` into the C text STR of function V:
   the pointer parameters yasc says are never null - a view or owned pointer
   without `?`.  `?` is where null is allowed (getline's lineptr: EINVAL), so
   the yasc declaration says it once and C callers get it from here
   (docs/yasc/c_headers.md "nonnull: derived from `?`") */
static void yasc_c_nonnull(TokenString *str, int v)
{
  Sym *s = sym_find(v), *pa;
  int k = 0, n = 0;
  CValue cv;
  if (!s || (s->type.t & (VT_BTYPE | VT_TYPEDEF)) != VT_FUNC || !s->type.ref)
    return;
  for (pa = sym_first(s->type.ref); pa; pa = pa->next)
  {
    const int q = type_yasc(&pa->type);
    k++;
    /* a function pointer has no view word: without `?` it is never null too */
    const int fnptr = pa->type.ref && (pa->type.ref->type.t & VT_BTYPE) == VT_FUNC;
    if ((pa->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !((q & (YASC_VIEW | YASC_OWNED)) || fnptr) ||
        (q & (YASC_MAYBE | YASC_UNCHECKED)))
      continue;
    if (!n++)
    {
      static const int head[] = {TOK_ATTRIBUTE2, '(', '('};
      for (size_t h = 0; h < sizeof head / sizeof head[0]; h++)
        tok_str_add(str, head[h]);
      cv.i = 0;
      tok_str_add2(str, tok_alloc_const("__nonnull__"), &cv);
      tok_str_add(str, '(');
    }
    else
      tok_str_add(str, ',');
    cv.i = k;
    tok_str_add2(str, TOK_CINT, &cv);
  }
  if (n)
  {
    tok_str_add(str, ')');
    tok_str_add(str, ')');
    tok_str_add(str, ')');
  }
}

/* `__nonnull__` after each function of the declarator list that STR holds
   from FROM on (`int f(char *p), g(char *q);`): after the last one it would
   be the last one's */
static void yasc_c_nonnull_list(TokenString *str, int from)
{
  const int n = str->len - from;
  int *copy = tcc_malloc(n * sizeof(int)), t, prev = 0, depth = 0, name = 0;
  const int *p = copy, *stop = copy + n;
  CValue cv;
  memcpy(copy, tok_str_buf(str) + from, n * sizeof(int));
  str->len = from;
  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    if (t != TOK_LINENUM)
    {
      if (!depth && t == '(' && !name && prev >= TOK_UIDENT && !yasc_paren_word(prev) && prev != TOK_ATTRIBUTE1 &&
          prev != TOK_ATTRIBUTE2)
        name = prev;
      if (!depth && (t == ',' || t == ';') && name)
      {
        yasc_c_nonnull(str, name);
        name = 0;
      }
      if (t == '(' || t == '[' || t == '{')
        depth++;
      else if (t == ')' || t == ']' || t == '}')
        depth--;
      prev = t;
    }
    tok_str_add2(str, t, &cv);
  }
  tcc_free(copy);
}

static void yasc_export_piece(void)
{
  TokenString *str = yasc_pending;
  const int *p, *start, *stop;
  int level = 0, prev = 0, t, has_extern = 0, has_static = 0, c_proto;
  /* the C header leaves out a yasc qualifier's (...): armed by the
     qualifier, then the depth inside them */
  int prev2 = 0, ptr_quals = 0, c_arm = 0, c_skip = 0, c_const = 0, c_prev = 0;
  int c_sel = 0, c_next = 0; /* in `buf ? borrows(buf) :` (to its ':'); the word after an `@` dropped */
  int c_qskip = 0, c_qconst = 0; /* `const?`: its '?' to drop; the piece has one (its _Generic twin) */
  int c_qpos = 0, c_pend = 0;    /* where the const goes back in C's prototype, and where its declarator ends */
  /* a struct's `alias st_atime = st_atim.tv_sec;`: left out of C's struct,
     a `#define` after the piece (c_mdefs) */
  int c_malias = 0;
  CString c_mdefs;
  cstr_new(&c_mdefs);
  int c_noret = 0;            /* the `noreturn` of `@noreturn`: C gets __attribute__((__noreturn__)) */
  int c_unimpl = 0;           /* the `unimplemented` of `@unimplemented`: C gets __yasc_unimplemented("why") */
  int c_ugroup = -1;          /* inside its ("why"): the parentheses open (-1: not in one) */
  /* the C header leaves out a default argument (`T p = d`, default_arg.c):
     the level of its parameter list while in one */
  int c_dflt = 0;
  /* and the size of a parameter's array that names something (`out char
     dst[?sz]`: sz comes after it, which C cannot say): its [] depth */
  int c_brack = 0;
  /* c_api(T) replaces what is left of it in its declarator (docs/yasc/c_api.md):
     the C text's size where the current declarator slot starts (past its
     storage classes and attributes), still open to them, its level, a
     declarator list (where c_api has no C form), and no `in` const for the
     rest of a parameter that said c_api; each saved while a parameter list
     is open */
  int c_slot = 0, c_slot_open = 1, c_slot_level = 0, c_list = 0, c_noin = 0, c_sattr = 0, c_sdepth = 0;
  int c_capi = 0; /* the slot said c_api: no ',' of a declarator list may follow */
  /* a parameter `void buf[?n]` is `void *buf` in C (no array of void): the
     emitted type says void (no '*' since), the [...] after its name to leave out
     (1: next, then its depth) */
  int c_void = 0, c_varr = 0;
  int c_slot_at[32];
  unsigned char c_slot_level_at[32], c_list_at[32], c_noin_at[32];
  CValue cv;

  yasc_pending = NULL;
  if (yasc_pending_method == TOK___yasc_method_decl)
  {
    yasc_pending_method = 0;
    tok_str_free(str);
    return;
  }
  /* `export constexpr`: no declaration goes into the interface or the C text.
     The value crossed as a real `#define` block instead (yasc_const_define,
     tccpp.c): importers compile that line and get the macro, C headers carry
     it. A declaration there would only re-declare storage C cannot have. */
  {
    int constant = 0, brace = 0;
    const int *r = tok_str_buf(str), *rs = r + str->len;
    int u, up = 0;
    /* token by token: the string also holds values, line numbers among them */
    while (r < rs)
    {
      tok_get(&u, &r, &cv);
      if (u == TOK_LINENUM)
        continue;
      if (u == TOK_constexpr)
        constant = 1;
      if (u == '{' && up == ')')
        brace = 1; /* a function's body: not an aggregate's `= {0}` */
      up = u;
    }
    /* a constexpr function goes on as an alias does (below) */
    if (constant && !brace)
    {
      tok_str_free(str);
      return;
    }
  }
  if (!yasc_iface)
    yasc_iface = tok_str_alloc();
  if (tcc_state->module_header_dir && !yasc_cheader)
    yasc_cheader = tok_str_alloc();
  /* `alias T NAME(P) = TARGET;`: importers read it as written, the names
     qualified (the target is kept: it is what the alias means); C gets
     `#define NAME(P) TARGET(P)` (yasc_alias_decl made the text) */
  {
    const int *q = tok_str_buf(str), *qs = q + str->len;
    int u, is_alias = 0, prev_a = 0;
    while (q < qs)
    {
      tok_get(&u, &q, &cv);
      if (u == TOK_LINENUM)
        continue;
      is_alias = u == TOK_ALIAS1 || u == TOK_constexpr;
      break;
    }
    if (is_alias && yasc_alias_piece_drop)
    {
      yasc_alias_piece_drop = yasc_alias_no_cdef = 0;
      tok_str_free(str);
      return;
    }
    if (is_alias)
    {
      if (yasc_pending_c)
        tcc_error("an alias in regular C: 'alias' is yasc");
      /* a parameter's name (before ',' or ')' in the list) and the target's
         arguments stay as written: the list names the parameters.  A
         constexpr function's body keeps its parameters and members too */
      int level_a = 0, after_eq = 0, in_body = 0, nparam = 0, pnames[YASC_BORROWS_MAX_PARAMS];
      for (q = tok_str_buf(str); q < qs;)
      {
        int keep;
        tok_get(&u, &q, &cv);
        if (u == TOK_LINENUM)
        {
          tok_str_add2(yasc_iface, u, &cv);
          continue;
        }
        u &= ~SYM_FIELD;
        keep = after_eq > 1 || (level_a == 1 && u >= TOK_UIDENT &&
                                (yasc_peek(q, qs, NULL) == ',' || yasc_peek(q, qs, NULL) == ')'));
        if (keep && !in_body && !after_eq && nparam < YASC_BORROWS_MAX_PARAMS)
          pnames[nparam++] = u;
        if (u == '{')
          in_body = 1;
        if (in_body && u >= TOK_UIDENT)
        {
          int k2;
          for (k2 = 0; k2 < nparam && pnames[k2] != u; k2++)
            ;
          keep = k2 < nparam || prev_a == '.' || prev_a == TOK_ARROW;
        }
        tok_str_add2(yasc_iface, keep ? u : yasc_iface_name(u, prev_a, 0, 0), &cv);
        if (after_eq)
          after_eq++;
        if (u == '=' && level_a == 0)
          after_eq = 1;
        if (u == '(' || u == '[')
          level_a++;
        else if (u == ')' || u == ']')
          level_a--;
        prev_a = u;
      }
      if (yasc_cheader)
      {
        CString names;
        CValue text;
        /* none: the alias's C text is elsewhere (@assert's after the include
           guard, a `constexpr if` arm's in the arm), so it is no piece either:
           a name without one would drop every piece (yasc_ymi_pieces) */
        if (yasc_alias_no_cdef)
          yasc_alias_no_cdef = 0;
        else
        {
          if (!yasc_alias_cdef)
            tcc_error("-fmodule-header: the alias has no C text (internal)");
          tok_str_add(yasc_cheader, yasc_cdefine_tok());
          text.str.data = yasc_alias_cdef;
          text.str.size = strlen(yasc_alias_cdef) + 1;
          tok_str_add2(yasc_cheader, TOK_STR, &text);
          tok_str_add(yasc_cheader, TOK_LINEFEED);
          tcc_free(yasc_alias_cdef);
          yasc_alias_cdef = NULL;
          cstr_new(&names);
          yasc_piece_declared(str, &names);
          dynarray_add(&yasc_piece_names, &nb_yasc_piece_names, tcc_strdup(names.data));
          cstr_free(&names);
        }
      }
      tok_str_free(str);
      return;
    }
  }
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
  if (yasc_pending_c)
  {
    /* importers parse it as regular C, then go back to yasc */
    cv.i = (TCC_PCH_REPLAY_YASC << 16) | 0;
    tok_str_add2(yasc_iface, TOK_PACK_REPLAY, &cv);
  }

  for (p = start; p < stop;)
  {
    tok_get(&t, &p, &cv);
    if (t == TOK_EXTERN)
      has_extern = 1;
    else if (t == TOK_STATIC)
      has_static = 1;
  }
  /* a `constexpr if` arm's typedef: its C text is the arm's (yasc_cif_typedef) */
  const int c_start = yasc_cheader ? yasc_cheader->len : 0;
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
  if (yasc_cheader)
    c_slot = yasc_cheader->len;

  /* the parameter lists open at each level (yasc_c_in): the '(' after a
     name or a ')' opens one; where the current parameter started, whether
     it says inout / out / drop / in, and whether it has had a '*' */
  uint32_t plist = 0;
  int pstart = 0, paccess = 0;
  /* a parameter's state while a list inside it is open (a function
     pointer's): put back at its ')' */
  unsigned char pstart_at[32], paccess_at[32];
  /* struct and union bodies open at each level, and a struct or union
     keyword at SU_LEVEL still waiting for its body (yasc_iface_name) */
  uint32_t sbody = 0;
  int su_level = -1, su_body = 0, su_tag = 0, piece_line = file ? file->line_num : 0;
  /* a type specifier stands before, in this declarator slot: the next name
     is the one declared (kept across the parentheses of `(*name)`) */
  uint32_t typed_at = 0;
  int typed = 0, bprev = 0; /* bprev: the token before prev */
  int params[32], nparams = 0; /* the function's: its body's names */
  for (p = start; p < stop;)
  {
    const int in_body = yasc_pending_body_at >= 0 && p - start >= yasc_pending_body_at;
    tok_get(&t, &p, &cv);
    if (t == TOK_LINENUM)
    {
      piece_line = (int)cv.i;
      tok_str_add2(yasc_iface, t, &cv);
      continue;
    }
    t &= ~SYM_FIELD;
    /* a member's or a parameter's own name is no use of a typedef or an
       enumerator spelled alike */
    const int next_t = !in_body && typed && t >= TOK_UIDENT && prev != TOK_STRUCT && prev != TOK_UNION &&
                               prev != TOK_ENUM
                           ? yasc_peek(p, stop, NULL)
                           : 0;
    /* at a member's or parameter's level, or the `(*name)` of one (not of a
       top-level typedef or object: that name is the module's) */
    const int at = prev == '*' && bprev == '(' ? level - 1 : level;
    int declares =
        (next_t == ';' || next_t == ',' || next_t == ')' || next_t == '[' || next_t == ':' || next_t == '=') &&
        at > 0 && at < 32 && (((sbody | plist) >> at) & 1);
    if (declares && level == 1 && (plist & 2) && nparams < (int)(sizeof params / sizeof params[0]))
      params[nparams++] = t;
    /* in the body, a parameter's name is the parameter */
    if (in_body && prev != '.' && prev != TOK_ARROW)
      for (int i = 0; i < nparams; i++)
        declares |= params[i] == t;
    if (!declares)
      yasc_check_piece_name(t, prev, in_body);
    if (!declares && yasc_type_word(t, prev))
      typed = 1;
    else if (t == '(' || t == '[')
    {
      if (level + 1 < 32)
        typed_at = (typed_at & ~(1u << (level + 1))) | ((uint32_t)typed << (level + 1));
      if (t == '[' || yasc_peek(p, stop, NULL) != '*')
        typed = 0;
    }
    else if ((t == ')' || t == ']') && level < 32)
      typed = (typed_at >> level) & 1;
    else if (t == ',')
      typed = typed && level < 32 && ((sbody >> level) & 1); /* `int a, b;` */
    else if (t < TOK_IDENT && t != '*' && t != '?' && t != '}')
      typed = 0;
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
    int c_opens = 0, c_closes = 0; /* this '(' opens a parameter list, this ')' closes one */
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
      /* after a name or a ')': a parameter list; not after a yasc word's
         or an attribute's (...): `owned(free)`, `borrows(s)` */
      const int opens = (prev >= TOK_UIDENT || prev == ')') && !(prev >= TOK_owned && prev <= TOK_maybe_gone) &&
                        prev != TOK_borrows && prev != TOK_takes && prev != TOK_ATTRIBUTE1 && prev != TOK_ATTRIBUTE2;
      plist = (plist & ~(1u << (level + 1))) | (opens ? 1u << (level + 1) : 0);
      if (opens)
      {
        pstart_at[level + 1] = pstart, paccess_at[level + 1] = paccess;
        pstart = 1, paccess = 0;
        c_opens = 1;
      }
    }
    else if (t == ')' && !in_body && level < 32 && level > 0 && ((plist >> level) & 1))
      pstart = pstart_at[level], paccess = paccess_at[level], c_closes = 1;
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
    tok_str_add2(yasc_iface, declares ? t : yasc_iface_name(t, prev, in_sbody, is_tag), &cv);
    const int prev_c = prev;
    bprev = prev;
    prev = t;
    if (yasc_pending_c)
    {
      /* regular C: its C header line is the declaration as written, but
         for yasc_discard (__yl_discard), which only yasc reads */
      if (c_next > 0)
        c_next--;
      else if (yasc_cheader && (c_next = yasc_discard_attr(t, p, stop)) > 0)
        ;
      else if (yasc_cheader)
        tok_str_add2(yasc_cheader, t, &cv);
      continue;
    }
    int c_drop = 0;
    if (yasc_cheader && c_malias)
    {
      c_drop = 1;
      if (t == ';')
        c_malias = 0;
      else if (t == '=')
        cstr_ccat(&c_mdefs, ' ');
      else
        cstr_cat(&c_mdefs, get_tok_str(t, &cv), -1);
    }
    else if (yasc_cheader && in_sbody && t == TOK_ALIAS1 && yasc_peek(p, stop, NULL) >= TOK_UIDENT)
    {
      c_malias = c_drop = 1;
      cstr_cat(&c_mdefs, "\n#define ", -1);
    }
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
    /* `*?@(buf ? borrows(buf) : owned(free))`: C sees the pointer only */
    else if (c_sel)
    {
      c_drop = 1;
      if (t == ':')
        c_sel = 0;
    }
    else if (yasc_cheader && ptr_quals && t >= TOK_UIDENT && yasc_peek(p, stop, NULL) == '?')
      c_sel = c_drop = 1;
    /* `const?`: C's prototype is the standard one, without the const; the
       const one is the _Generic twin after it (yasc_qconst_twin) */
    else if (c_qskip)
      c_qskip = 0, c_drop = 1;
    else if (yasc_cheader && t >= TOK_CONST1 && t <= TOK_CONST3 && yasc_peek(p, stop, NULL) == '?')
      c_qskip = c_qconst = c_drop = 1, c_qpos = yasc_cheader->len;
    /* `@discard` before a declaration: C asks for no result anyway */
    else if (c_next)
      c_next = 0, c_drop = 1;
    else if (c_noret)
    {
      static const int attr[] = {TOK_ATTRIBUTE2, '(', '(', TOK_NORETURN2, ')', ')'};
      for (size_t k = 0; k < sizeof attr / sizeof attr[0]; k++)
        tok_str_add(yasc_cheader, attr[k]);
      if (c_slot_open)
        c_slot = yasc_cheader->len;
      c_noret = 0, c_drop = 1;
    }
    /* `@unimplemented("why")`: C reads __yasc_unimplemented("why"), which the
       header defines (yasc_unimpl_def): tcc's own attribute, else deprecated
       saying "unimplemented: why"; the ("why") follows as written */
    else if (c_unimpl)
    {
      CValue name;
      name.i = 0;
      tok_str_add2(yasc_cheader, tok_alloc_const("__yasc_unimplemented"), &name);
      if (yasc_peek(p, stop, NULL) != '(')
      {
        CValue empty;
        empty.str.data = (char *)"";
        empty.str.size = 1;
        tok_str_add(yasc_cheader, '(');
        tok_str_add2(yasc_cheader, TOK_STR, &empty);
        tok_str_add(yasc_cheader, ')');
        if (c_slot_open)
          c_slot = yasc_cheader->len; /* c_api(T) replaces what follows only */
      }
      else
        c_ugroup = 0;
      c_unimpl = 0, c_drop = 1;
    }
    else if (yasc_cheader && t == '@' && !in_body)
    {
      const int *q;
      int n = yasc_peek(p, stop, &q);
      if (n >= TOK_IDENT && !strcmp(get_tok_str(n, NULL), "discard") && yasc_peek(q, stop, NULL) != '(')
        c_next = c_drop = 1;
      else if (n == TOK_NORETURN1)
        c_noret = c_drop = 1;
      else if (n >= TOK_IDENT && !strcmp(get_tok_str(n, NULL), "unimplemented"))
        c_unimpl = c_drop = 1;
    }
    /* c_api(T): C sees T in place of what is left of it in the declarator */
    else if (yasc_cheader && t == TOK_c_api && !in_body && yasc_peek(p, stop, NULL) == '(')
    {
      const int *q;
      int depth = 0, u;
      CValue uv;
      if (c_list)
        yasc_c_api_list_error();
      if (level != c_slot_level)
        tcc_error("-fmodule-header: c_api(...) in a nested declarator or parameter list has no C header form");
      yasc_cheader->len = c_slot;
      c_slot_open = 0;
      yasc_peek(p, stop, &q); /* past the '(' */
      while (q < stop)
      {
        tok_get(&u, &q, &uv);
        if (u == TOK_LINENUM)
          continue;
        u &= ~SYM_FIELD;
        if (u == '(')
          depth++;
        else if (u == ')' && depth-- == 0)
          break;
        tok_str_add2(yasc_cheader, u, &uv);
      }
      c_noin = c_capi = 1, c_const = 0, c_prev = ')';
      c_arm = c_drop = 1; /* the (T) follows: left out like a qualifier's */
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
    if (c_varr)
    {
      c_drop = 1;
      c_varr = c_varr == 1 ? (t == '[' ? 2 : 0) : c_varr + (t == '[' ? 1 : t == ']' ? -1 : 0);
      if (c_varr == 1) /* its ']': done */
        c_varr = 0;
    }
    else if (c_brack)
    {
      c_brack += t == '[' ? 1 : t == ']' ? -1 : 0;
      if (c_brack)
        c_drop = 1;
    }
    else if (!c_drop && t == '[' && level > 0 && level - 1 < 32 && ((plist >> (level - 1)) & 1) &&
             yasc_size_names(p, stop))
      c_brack = 1;
    if (!c_drop)
      ptr_quals = t == '*' || (ptr_quals && yasc_ptr_qual(t));
    prev2 = prev_c;
    if (yasc_cheader && !c_drop && !(c_proto && (in_body || yasc_is_inline_kw(t))) &&
        !(t >= TOK_owned && t <= TOK_maybe) &&
        !pword && !((t == TOK_in || t == TOK_UNUSED1) && was_pstart && at_plist) &&
        /* `inout` before a function's type: its view result is written through (yasc only) */
        !(t == TOK_inout && !at_plist))
    {
      if (in_body && (t == TOK_defer || t == TOK_errdefer ||
                      (t == TOK_UNUSED1 && (prev_c == ';' || prev_c == '{' || prev_c == '}'))))
      {
        int saved_line = file ? file->line_num : 0;
        if (file && piece_line > 0)
          file->line_num = piece_line;
        tcc_error_noabort("-fmodule-header: an exported static inline function uses '%s', which C does not have",
                          get_tok_str(t, NULL));
        if (file)
          file->line_num = saved_line;
      }
      if (in_body && (prev_c == '.' || prev_c == TOK_ARROW) && yasc_method_name_known(t))
      {
        int saved_line = file ? file->line_num : 0;
        if (file && piece_line > 0)
          file->line_num = piece_line;
        tcc_error_noabort("-fmodule-header: an exported static inline function calls the method '%s': C has no method "
                          "calls, call the function TAG__%s",
                          get_tok_str(t, NULL), get_tok_str(t, NULL));
        if (file)
          file->line_num = saved_line;
      }
      /* a const already there (`const char * view s`): not twice */
      if (!c_const && !c_noin && at_plist && !paccess && c_prev != '(' && yasc_c_in(t, p, stop))
        tok_str_add(yasc_cheader, TOK_CONST1);
      if (c_void && at_plist && t >= TOK_UIDENT && yasc_peek(p, stop, NULL) == '[')
      {
        tok_str_add(yasc_cheader, '*');
        c_varr = 1;
      }
      tok_str_add2(yasc_cheader, t, &cv);
      if (t == TOK_VOID)
        c_void = 1;
      else if (!(t >= TOK_CONST1 && t <= TOK_CONST3) && !(t >= TOK_VOLATILE1 && t <= TOK_VOLATILE3))
        c_void = 0;
      /* where c_api(T)'s declarator slot starts (see c_slot) */
      if (!in_body)
      {
        if (c_slot_open)
        {
          if (c_sattr)
          {
            c_sdepth += t == '(' ? 1 : t == ')' ? -1 : 0;
            if (!c_sdepth)
              c_sattr = 0, c_slot = yasc_cheader->len;
          }
          else if (t == TOK_ATTRIBUTE1 || t == TOK_ATTRIBUTE2)
            c_sattr = 1, c_sdepth = 0;
          else if (t == TOK_EXTERN || t == TOK_STATIC || t == TOK_REGISTER || t == TOK_TYPEDEF ||
                   t == TOK_THREAD_LOCAL || yasc_is_inline_kw(t))
            c_slot = yasc_cheader->len;
          else
            c_slot_open = 0;
        }
        if (c_opens && level < 32)
        {
          c_slot_at[level] = c_slot, c_slot_level_at[level] = c_slot_level;
          c_list_at[level] = c_list, c_noin_at[level] = c_noin;
          c_slot = yasc_cheader->len, c_slot_open = 1, c_slot_level = level, c_list = c_noin = c_capi = 0;
        }
        else if (c_closes && level + 1 < 32)
        {
          c_slot = c_slot_at[level + 1], c_slot_level = c_slot_level_at[level + 1];
          c_list = c_list_at[level + 1], c_noin = c_noin_at[level + 1], c_slot_open = 0, c_capi = 0;
        }
        else if ((t == ',' && at_plist) || (t == ';' && in_sbody) ||
                 (t == '{' && level < 32 && ((sbody >> level) & 1)))
          c_slot = yasc_cheader->len, c_slot_open = 1, c_slot_level = level, c_list = c_noin = c_capi = 0;
        else if (t == ',' && c_capi)
          yasc_c_api_list_error();
        else if (t == ',')
          c_list = 1;
        /* the ("why") of __yasc_unimplemented closed: the declarator's slot
           starts after it */
        if (c_ugroup >= 0)
        {
          c_ugroup += t == '(' ? 1 : t == ')' ? -1 : 0;
          if (!c_ugroup)
            c_ugroup = -1, c_slot = yasc_cheader->len, c_slot_open = 1;
        }
      }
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
  if (yasc_pending_c)
  {
    cv.i = (TCC_PCH_REPLAY_YASC << 16) | 1;
    tok_str_add2(yasc_iface, TOK_PACK_REPLAY, &cv);
  }
  if (yasc_cheader && yasc_cif_in_arm)
    yasc_cheader->len = c_start;
  else if (yasc_cheader)
  {
    CString names;
    int macro, tname;
    if (!yasc_pending_c && yasc_pending_end == YASC_END_DECL &&
        yasc_typedef_macro_spelling(tok_str_buf(str), tok_str_buf(str) + str->len, &macro, &tname))
    {
      /* `typedef __SIZE_TYPE__ size_t;`: the target's type is the macro */
      yasc_cheader->len = c_start;
      tok_str_add(yasc_cheader, TOK_TYPEDEF);
      tok_str_add(yasc_cheader, macro);
      tok_str_add(yasc_cheader, tname);
      tok_str_add(yasc_cheader, ';');
    }
    cstr_new(&names);
    yasc_piece_declared(str, &names);
    /* C callers learn what `?` says (yasc_c_nonnull); a regular-C piece
       writes its own __yl_nonnull, having no `?` */
    c_pend = yasc_cheader->len;
    if (!yasc_pending_c && strchr(names.data, ',') && yasc_pending_end == YASC_END_DECL)
      yasc_c_nonnull_list(yasc_cheader, c_start);
    else if (!yasc_pending_c && names.data[0] && !strchr(names.data, ','))
    {
      if (yasc_pending_end == YASC_END_DECL && yasc_cheader->len &&
          tok_str_buf(yasc_cheader)[yasc_cheader->len - 1] == ';')
      {
        c_pend = --yasc_cheader->len;
        yasc_c_nonnull(yasc_cheader, tok_alloc_const(names.data));
        tok_str_add(yasc_cheader, ';');
      }
      else if (yasc_pending_end == YASC_END_HEAD || c_proto)
        yasc_c_nonnull(yasc_cheader, tok_alloc_const(names.data));
    }
    if (yasc_pending_end == YASC_END_HEAD || c_proto)
      tok_str_add(yasc_cheader, ';');
    /* part of this piece (an umbrella picks the pieces by their names) */
    if (c_qconst && names.data[0] && !strchr(names.data, ','))
      yasc_qconst_twin(yasc_cheader, tok_alloc_const(names.data), c_start, c_qpos, c_pend);
    if (c_mdefs.size)
    {
      CValue mv;
      cstr_ccat(&c_mdefs, 0);
      tok_str_add(yasc_cheader, yasc_craw_tok());
      mv.str.data = c_mdefs.data;
      mv.str.size = c_mdefs.size;
      tok_str_add2(yasc_cheader, TOK_STR, &mv);
    }
    yasc_c_guard_body(yasc_cheader, c_start, names.data);
    tok_str_add(yasc_cheader, TOK_LINEFEED);
    dynarray_add(&yasc_piece_names, &nb_yasc_piece_names, tcc_strdup(names.data));
    cstr_free(&names);
  }
  cstr_free(&c_mdefs);
  tok_str_free(str);
}

/* An exported `typedef __X__ NAME;` whose type the source spells as one of
   the compiler's predefined type macros (__SIZE_TYPE__, __WCHAR_TYPE__): the
   declaration's tokens START..STOP come expanded (`unsigned int` on ARM), so
   its source line says which macro it was.  Only a `__X__` name: the C header
   is read wherever the compiler's own macros are, never the module's.
   *MACRO and *NAME get the tokens. */
static int yasc_typedef_macro_spelling(const int *start, const int *stop, int *macro, int *name)
{
  const int *p = start;
  int t, line = 0, last = 0, prev = 0, n = 0, ok = 0;
  CValue cv;
  CString src;
  const char *q, *w, *e, *nm;
  size_t wl, nl;
  Sym *def;

  while (p < stop)
  {
    tok_get(&t, &p, &cv);
    if (t == TOK_LINENUM)
    {
      if (!line)
        line = cv.i;
      continue;
    }
    t &= ~SYM_FIELD;
    if (!n++ && t != TOK_TYPEDEF)
      return 0;
    /* one plain declarator: no list, pointer, array, function or body */
    if (t == ',' || t == '*' || t == '[' || t == '(' || t == '{')
      return 0;
    prev = last, last = t;
  }
  if (last != ';' || prev < TOK_UIDENT || !line)
    return 0;
  nm = get_tok_str(prev, NULL);
  nl = strlen(nm);
  cstr_new(&src);
  if (!yasc_source_lines(line, 1, &src))
    goto done;
  cstr_ccat(&src, 0);
  /* typedef WORD NAME ; */
  for (q = src.data; (q = strstr(q, "typedef")); q += 7)
  {
    if ((q > src.data && (isid(q[-1]) || isnum(q[-1]))) || isid(q[7]) || isnum(q[7]))
      continue;
    for (w = q + 7; *w == ' ' || *w == '\t'; w++)
      ;
    for (e = w; isid(*e) || isnum(*e); e++)
      ;
    wl = e - w;
    if (wl < 5 || w[0] != '_' || w[1] != '_' || e[-1] != '_' || e[-2] != '_')
      break;
    while (*e == ' ' || *e == '\t')
      e++;
    if (strncmp(e, nm, nl) || isid(e[nl]) || isnum(e[nl]))
      break;
    for (e += nl; *e == ' ' || *e == '\t'; e++)
      ;
    if (*e != ';')
      break;
    *macro = tok_alloc(w, (int)wl)->tok;
    def = define_find(*macro);
    if (!def || (def->type.t & MACRO_FUNC))
      break;
    *name = prev;
    ok = 1;
    break;
  }
done:
  cstr_free(&src);
  return ok;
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
           s1->char_is_unsigned, TCC_FP_ABI_ID(s1));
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
    case TOK_CCHAR16:
    case TOK_CINT_I:
    case TOK_CUINT_I:
    case TOK_LINENUM:
    case TOK_PACK_REPLAY:
      yb_u32(words, (uint32_t)cv.i), count++;
      break;
    case TOK_CFLOAT:
    case TOK_CFLOAT_I:
    case TOK_CHALF:
    case TOK_CBF16:
      yb_u32(words, (uint32_t)cv.tab[0]), count++;
      break;
#if LONG_SIZE == 8
    case TOK_CLONG:
    case TOK_CULONG:
#endif
    case TOK_CLLONG:
    case TOK_CULLONG:
    case TOK_CLLONG_I:
    case TOK_CULLONG_I:
    case TOK_CBITINT:
    case TOK_CUBITINT:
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
    case TOK_STR16:
    case TOK_STR32:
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
/* 7 = the source stamp and a "holds the C text" word after the source name;
   9 = re-export name lists after the imports, the C text's pieces (their
   names and ends) after it; 10 = the source's copyright notice after the C
   text's includes */
#define YASC_YMI_VERSION 10

/* What an interface remembers of its source: mtime (seconds, 2 words, and
   nanoseconds) and size (2 words).  All zero: no such file. */
#define YASC_STAMP_WORDS 5
typedef struct
{
  uint32_t w[YASC_STAMP_WORDS];
} YascStamp;

static void yasc_stamp(const char *path, YascStamp *st)
{
  struct stat sb;
  memset(st, 0, sizeof *st);
  if (!path || !path[0] || stat(path, &sb) != 0)
    return;
  st->w[0] = (uint32_t)(uint64_t)sb.st_mtime;
  st->w[1] = (uint32_t)((uint64_t)sb.st_mtime >> 32);
#if defined(_WIN32) || defined(__APPLE__)
  st->w[2] = 0;
#else
  st->w[2] = (uint32_t)sb.st_mtim.tv_nsec;
#endif
  st->w[3] = (uint32_t)(uint64_t)sb.st_size;
  st->w[4] = (uint32_t)((uint64_t)sb.st_size >> 32);
}

/* PATH back to the times of OLD (its bytes changed only in the stamp) */
static void yasc_keep_time(const char *path, const struct stat *old)
{
#ifndef _WIN32
  struct timespec ts[2];
  ts[0].tv_sec = old->st_atime;
  ts[1].tv_sec = old->st_mtime;
#if defined(__APPLE__)
  ts[0].tv_nsec = ts[1].tv_nsec = 0;
#else
  ts[0].tv_nsec = old->st_atim.tv_nsec;
  ts[1].tv_nsec = old->st_mtim.tv_nsec;
#endif
  utimensat(AT_FDCWD, path, ts, 0);
#endif
}

/* `-o /dev/null`: no interface can be written beside an output that is no
   regular file.  Those built on the way go into a directory of this run's
   own, removed with what is in it when the compiler exits. */
static char yasc_scratch[512];
static char **yasc_scratch_files;
static int nb_yasc_scratch_files;

static void yasc_scratch_remove(void)
{
  for (int i = 0; i < nb_yasc_scratch_files; i++)
  {
    char *path = yasc_scratch_files[i], *slash;
    remove(path);
    /* the directories of a dotted module's name; a non-empty one stays */
    while ((slash = strrchr(path, '/')) != NULL && (size_t)(slash - path) >= strlen(yasc_scratch))
    {
      *slash = 0;
      rmdir(path);
    }
    tcc_free(path);
  }
  tcc_free(yasc_scratch_files);
  rmdir(yasc_scratch);
}

static void yasc_scratch_add(const char *path)
{
  if (!yasc_scratch[0] || strncmp(path, yasc_scratch, strlen(yasc_scratch)))
    return;
  yasc_scratch_files = tcc_realloc(yasc_scratch_files, (nb_yasc_scratch_files + 1) * sizeof(char *));
  yasc_scratch_files[nb_yasc_scratch_files++] = tcc_strdup(path);
}

/* The directory interfaces go to without -fmodule-dir=: the output's */
static void yasc_out_dir(TCCState *s1, CString *cs)
{
#ifndef _WIN32
  struct stat st;
  if (s1->outfile && stat(s1->outfile, &st) == 0 && !S_ISREG(st.st_mode))
  {
    if (!yasc_scratch[0])
    {
      const char *tmp = getenv("TMPDIR");
      snprintf(yasc_scratch, sizeof yasc_scratch, "%s/tcc-ymi-XXXXXX", tmp && *tmp ? tmp : "/tmp");
      if (mkdtemp(yasc_scratch))
        atexit(yasc_scratch_remove);
      else
        yasc_scratch[0] = 0;
    }
    if (yasc_scratch[0])
    {
      cstr_cat(cs, yasc_scratch, -1);
      return;
    }
  }
#endif
  if (s1->outfile && tcc_basename(s1->outfile) != s1->outfile)
  {
    int len = (int)(tcc_basename(s1->outfile) - s1->outfile) - 1;
    if (len > 0)
      cstr_cat(cs, s1->outfile, len);
  }
  else
    cstr_ccat(cs, '.');
}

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
  else
    yasc_out_dir(s1, &cs);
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

/* Is the file at PATH exactly these bytes?  2: all but the SKIP_LEN bytes at
   SKIP (the interface's source stamp) */
static int yasc_same_file_but(const char *path, const YBuf *y, size_t skip, size_t skip_len)
{
  FILE *f = fopen(path, "rb");
  int same = 0;
  if (f)
  {
    unsigned char *old = tcc_malloc(y->n + 1);
    if (fread(old, 1, y->n + 1, f) == y->n)
    {
      if (!memcmp(old, y->b, y->n))
        same = 1;
      else if (skip_len && skip + skip_len <= y->n && !memcmp(old, y->b, skip) &&
               !memcmp(old + skip + skip_len, y->b + skip + skip_len, y->n - skip - skip_len))
        same = 2;
    }
    tcc_free(old);
    fclose(f);
  }
  return same;
}


/* Write OUT to PATH through a temporary and a rename, and only when the bytes
   differ: an unchanged file keeps its time, so make rebuilds nothing.  The
   SKIP_LEN bytes at SKIP do not count: when they are all that differs, the
   file is written with its old time kept. */
static void yasc_write_if_changed_but(const char *path, const YBuf *out, const char *what, size_t skip,
                                      size_t skip_len)
{
  char *dir = tcc_strdup(path), *tmp;
  FILE *f;
  struct stat old_st;
  int same = yasc_same_file_but(path, out, skip, skip_len);

  if (same == 1)
  {
    tcc_free(dir);
    return;
  }
  if (same == 2 && stat(path, &old_st) != 0)
    same = 0;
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
  else
  {
    yasc_scratch_add(path);
    if (same == 2)
      yasc_keep_time(path, &old_st);
  }
  tcc_free(tmp);
}

static void yasc_write_if_changed(const char *path, const YBuf *out, const char *what)
{
  yasc_write_if_changed_but(path, out, what, 0, 0);
}

static void yasc_c_text(CString *cs, TokenString *str);
static void yasc_c_text_ends(CString *cs, TokenString *str, int **ends, int *nb_ends);
static void yasc_ymi_pieces(YBuf *out, char **names, int nb_names, const int *ends, int nb_ends);
static void yasc_source_notice(const char *path, CString *out);

/* the module has both export blocks: two C headers */
static int yasc_two_headers(void)
{
  return (yasc_levels_used & (YASC_LVL_PUBLIC | YASC_LVL_PRIVATE)) == (YASC_LVL_PUBLIC | YASC_LVL_PRIVATE);
}

/* is NAME one of the unit's own imports? */
static int yasc_imports_has(const char *name)
{
  int i;
  for (i = 0; i < nb_yasc_module_imports; i++)
    if (!strcmp(yasc_module_imports[i] + (yasc_module_imports[i][0] == '+'), name))
      return 1;
  return 0;
}

static void yasc_ymi_write(TCCState *s1)
{
  YBuf out = {0}, strings = {0}, words = {0};
  uint32_t nb_strings, nb_words;
  char id[128], *path;
  int i, n;
  size_t stamp_at;

  yasc_ymi_compiler_id(id, sizeof id);
  if (!yasc_iface)
    yasc_iface = tok_str_alloc();
  yasc_ymi_tokens(&strings, &nb_strings, &words, &nb_words);

  yb_put(&out, "YMI1", 4);
  yb_u32(&out, YASC_YMI_VERSION);
  yb_str(&out, id, -1);
  yb_str(&out, s1->yasc_module, -1);
  yb_str(&out, yasc_module_src ? yasc_module_src : "", -1);
  /* the source it was made from (an importer builds the interface again when
     the source says otherwise) and whether it holds the C text */
  stamp_at = out.n;
  {
    YascStamp st;
    yasc_stamp(yasc_module_src, &st);
    yb_u32(&out, st.w[0]);
    yb_u32(&out, st.w[1]);
    yb_u32(&out, st.w[2]);
    yb_u32(&out, st.w[3]);
    yb_u32(&out, st.w[4]);
  }
  yb_u32(&out, s1->module_header_dir ? 1 : 0);
  for (i = n = 0; i < s1->nb_yasc_includes; i++)
    n += yasc_include_kept(i);
  yb_u32(&out, n);
  for (i = 0; i < s1->nb_yasc_includes; i++)
    if (yasc_include_kept(i))
      yb_str(&out, s1->yasc_includes[i], -1);
  {
    int k, nq = 0;
    char *q;
    for (k = 0; k < nb_yasc_name_imports; k++)
      nq += !yasc_imports_has(yasc_name_imports[k]);
    yb_u32(&out, nb_yasc_module_imports + nq);
    for (i = 0; i < nb_yasc_module_imports; i++)
      yb_str(&out, yasc_module_imports[i], -1);
    for (k = 0; k < nb_yasc_name_imports; k++)
      if (!yasc_imports_has(yasc_name_imports[k]))
      {
        q = tcc_malloc(strlen(yasc_name_imports[k]) + 2);
        q[0] = '~';
        strcpy(q + 1, yasc_name_imports[k]);
        yb_str(&out, q, -1);
        tcc_free(q);
      }
  }
  /* the modules re-exported by a name list: the module, then the names */
  yb_u32(&out, nb_yasc_reexp_lists);
  for (i = 0; i < nb_yasc_reexp_lists; i++)
  {
    const char *e = yasc_reexp_lists[i];
    yb_str(&out, e, -1);
    yb_str(&out, e + strlen(e) + 1, -1);
  }
  /* the macros of the `#pragma yasc c_header` blocks reach importers too:
     each block as it was written, with the line its first line is on, so an
     error in that text names the module's own line (yasc_import writes `#line`) */
  yb_u32(&out, s1->nb_yasc_c_headers);
  for (i = 0, n = 0; i < s1->nb_yasc_c_headers; i++)
  {
    yb_u32(&out, s1->yasc_c_header_lines[i]);
    yb_str(&out, s1->yasc_c_header_text.data + n, s1->yasc_c_header_sizes[i]);
    n += s1->yasc_c_header_sizes[i];
  }
  /* the declarations as C, for an umbrella's C header (-fmodule-header=) */
  if (s1->module_header_dir)
  {
    CString c;
    const int pub = (yasc_levels_used & YASC_LVL_PUBLIC) != 0;
    TokenString *primary = pub ? yasc_cheader_pub : yasc_cheader;
    int *ends = NULL, nb_ends = 0, *ends_priv = NULL, nb_ends_priv = 0;
    cstr_new(&c);
    if (primary)
      yasc_c_text_ends(&c, primary, &ends, &nb_ends);
    yb_u32(&out, 1);
    yb_str(&out, c.size ? c.data : "", c.size);
    /* with both blocks, the private block's apart (the internal header's) */
    cstr_reset(&c);
    if (yasc_two_headers() && yasc_cheader)
      yasc_c_text_ends(&c, yasc_cheader, &ends_priv, &nb_ends_priv);
    yb_str(&out, c.size ? c.data : "", c.size);
    cstr_free(&c);
    /* their pieces, for an umbrella that re-exports this by a name list */
    yasc_ymi_pieces(&out, pub ? yasc_piece_names_pub : yasc_piece_names,
                    pub ? nb_yasc_piece_names_pub : nb_yasc_piece_names, ends, nb_ends);
    yasc_ymi_pieces(&out, yasc_piece_names, nb_yasc_piece_names, ends_priv, nb_ends_priv);
    tcc_free(ends);
    tcc_free(ends_priv);
    /* and the headers they need */
    for (i = n = 0; i < s1->nb_yasc_includes; i++)
      n += yasc_c_include_kept(i);
    yb_u32(&out, n);
    for (i = 0; i < s1->nb_yasc_includes; i++)
      if (yasc_c_include_kept(i))
        yb_str(&out, s1->yasc_includes[i], -1);
    /* the source's copyright notice, which an umbrella's header carries too */
    {
      CString n;
      cstr_new(&n);
      yasc_source_notice(yasc_module_src, &n);
      yb_str(&out, n.size ? n.data : "", n.size);
      cstr_free(&n);
    }
  }
  else
    yb_u32(&out, 0);
  /* whether this module's C header is internal: an importer of a private
     module writes <private/__NAME.h> instead of its plain name */
  yb_u32(&out, s1->yasc_module_private ? 1 : 0);
  /* and whether it has one (no public block, or both blocks) */
  yb_u32(&out, s1->yasc_module_private || yasc_two_headers());
  yb_u32(&out, nb_strings);
  yb_put(&out, strings.b, strings.n);
  yb_u32(&out, nb_words);
  yb_put(&out, words.b, words.n);
  tcc_free(strings.b);
  tcc_free(words.b);

  path = yasc_ymi_path(s1, NULL, ".ymi");
  /* an edited function body leaves the bytes alone: no importer rebuilds
     (only the source stamp changes, which keeps the file's time) */
  yasc_write_if_changed_but(path, &out, "module interface", stamp_at, YASC_STAMP_WORDS * 4);
  tcc_free(path);
  tcc_free(out.b);
}

/* ------------------------------------------------------------------------- */
/* -fmodule-header=DIR: DIR/a/b.h, the interface for C callers
   (-fmodule-header-private=DIR2: a `module private NAME;` unit's goes to DIR2) */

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
  case TOK_CHALF:
  case TOK_CBF16:
    snprintf(num, sizeof num, "%.9g", (double)cv->f);
    suffix = t == TOK_CHALF ? "f16" : "bf16";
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
  case TOK_CUINT_I:
  case TOK_CLLONG_I:
  case TOK_CULLONG_I:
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

/* An attribute other C compilers may not know (tcc's yasc ones, and those
   GCC learned late, as sys/_attrs.h gates them): its name, NEXT the token
   after it */
static int yasc_c_attr_gated(int t, int next)
{
  const char *n = get_tok_str(t, NULL);
  char name[64];
  size_t len;
  if (!strncmp(n, "__", 2))
    n += 2;
  pstrcpy(name, sizeof name, n);
  len = strlen(name);
  if (len > 2 && !strcmp(name + len - 2, "__"))
    name[len - 2] = 0;
  return !strncmp(name, "yasc_", 5) || !strcmp(name, "access") || !strcmp(name, "null_terminated_string_arg") ||
         (!strcmp(name, "malloc") && next == '(');
}

/* `__attribute__((...))` at *PP (the keyword read): as C, each item that
   other compilers may not know (yasc_c_attr_gated) in `__yasc_attr(...)`,
   which the header defines -- empty but for tcc.  0, nothing read, when it
   is not that shape. */
static int yasc_c_attribute(CString *cs, const int **pp, const int *stop)
{
  const int *p = *pp, *item;
  int t, n, depth, gated, plain = 0;
  CValue cv;
  CString keep, yasc;

  tok_get(&t, &p, &cv);
  if (t != '(' || p >= stop)
    return 0;
  tok_get(&t, &p, &cv);
  if (t != '(')
    return 0;
  cstr_new(&keep);
  cstr_new(&yasc);
  for (;;)
  {
    CString *out;
    if (p >= stop)
      goto bad;
    item = p;
    tok_get(&t, &p, &cv);
    if (t == ')')
      break;
    n = TOK_EOF;
    if (p < stop)
    {
      const int *q = p;
      tok_get(&n, &q, &cv);
    }
    gated = t >= TOK_IDENT && yasc_c_attr_gated(t, n);
    out = gated ? &yasc : &keep;
    if (gated)
      cstr_cat(out, " __yasc_attr(", -1);
    else if (plain++)
      cstr_cat(out, ", ", -1);
    /* the item, up to the ',' or the ')' of this level */
    p = item;
    depth = 0;
    for (;;)
    {
      const int *before = p;
      if (p >= stop)
        goto bad;
      tok_get(&t, &p, &cv);
      if (depth == 0 && (t == ',' || t == ')'))
      {
        if (t == ')')
          p = before; /* the list's end: read again above */
        break;
      }
      if (t == '(')
        depth++;
      else if (t == ')')
        depth--;
      yasc_c_token(out, t, &cv);
      if (t == ',')
        cstr_ccat(out, ' ');
    }
    if (gated)
      cstr_ccat(out, ')');
  }
  tok_get(&t, &p, &cv);
  if (t != ')')
    goto bad;
  if (keep.size)
  {
    cstr_cat(cs, "__attribute__((", -1);
    cstr_cat(cs, keep.data, keep.size);
    cstr_cat(cs, "))", -1);
  }
  if (yasc.size)
    cstr_cat(cs, yasc.data + !keep.size, yasc.size - !keep.size);
  cstr_free(&keep);
  cstr_free(&yasc);
  *pp = p;
  return 1;
bad:
  cstr_free(&keep);
  cstr_free(&yasc);
  return 0;
}

/* The c_header blocks TEXT (LEN bytes) into a C header CS.  The constexprs'
   `#pragma tcc yasc_constexpr NAME` lines (tccpp.c) are tcc's alone - gcc's
   -Wunknown-pragmas would say each - so they go together at the end, once a
   name, under one `#ifdef __TINYC__`; an importer's replay keeps them in
   place (tcc reads that) */
/* the macro that says module NAME's c_header blocks are in the unit */
static void yasc_blocks_guard(CString *cs, const char *name)
{
  cstr_cat(cs, "YASC_MODULE_", -1);
  for (; *name; name++)
    cstr_ccat(cs, *name == '.' ? '_' : toupper((unsigned char)*name));
  cstr_cat(cs, "_BLOCKS", -1);
}

static void yasc_header_blocks(CString *cs, const char *text, int len)
{
  static const char mark[] = "#pragma tcc yasc_constexpr ";
  const char *p = text, *end = text + len;
  CString marks; /* "\n" then the lines, each ending in "\n": "\nLINE\n" finds one whole */
  cstr_new(&marks);
  cstr_ccat(&marks, '\n');
  while (p < end)
  {
    const char *nl = memchr(p, '\n', end - p);
    const char *e = nl ? nl + 1 : end;
    if ((size_t)(e - p) > sizeof mark - 1 && !memcmp(p, mark, sizeof mark - 1))
    {
      /* once a name: a `constexpr if` group names it in every arm */
      CString key;
      cstr_new(&key);
      cstr_ccat(&key, '\n');
      cstr_cat(&key, p, nl ? (int)(nl - p) : (int)(e - p));
      cstr_ccat(&key, '\n');
      cstr_ccat(&key, 0);
      cstr_ccat(&marks, 0);
      marks.size--;
      if (!strstr(marks.data, key.data))
        cstr_cat(&marks, key.data + 1, key.size - 2);
      cstr_free(&key);
    }
    else
      cstr_cat(cs, p, e - p);
    p = e;
  }
  if (marks.size > 1)
  {
    cstr_cat(cs, "#ifdef __TINYC__ /* tcc: these are constexpr constants, never redefined */\n", -1);
    cstr_cat(cs, marks.data + 1, marks.size - 1);
    cstr_cat(cs, "#endif\n", -1);
  }
  cstr_free(&marks);
}

/* `__yasc_attr(...)` for a C header that uses it (yasc_c_attribute) */
static const char yasc_attr_def[] = "#ifndef __yasc_attr\n"
                                    "#ifdef __TINYC__\n"
                                    "#define __yasc_attr(...) __attribute__((__VA_ARGS__))\n"
                                    "#else\n"
                                    "#define __yasc_attr(...)\n"
                                    "#endif\n"
                                    "#endif\n";

/* `__yasc_unimplemented("why")` for a C header that uses it (`@unimplemented`
   in an export): tcc's -Wunimplemented-call where tcc knows the attribute,
   else a deprecation that says it is unimplemented, else nothing */
static const char yasc_unimpl_def[] =
    "#ifndef __yasc_unimplemented\n"
    "#if defined(__TINYC__) && defined(__has_attribute)\n"
    "#if __has_attribute(__yasc_unimplemented__)\n"
    "#define __yasc_unimplemented(why) __attribute__((__yasc_unimplemented__(why)))\n"
    "#endif\n"
    "#endif\n"
    "#ifndef __yasc_unimplemented\n"
    "#if defined(__GNUC__) || defined(__clang__) || defined(__TINYC__)\n"
    "#define __yasc_unimplemented(why) __attribute__((__deprecated__(\"unimplemented: \" why)))\n"
    "#else\n"
    "#define __yasc_unimplemented(why)\n"
    "#endif\n"
    "#endif\n"
    "#endif\n";

/* The tokens as C: an export per line, a body's statements one per line.
   ENDS (may be NULL): the text's size after each export, appended. */
static void yasc_c_text_ends(CString *cs, TokenString *str, int **ends, int *nb_ends)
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
      if (ends)
      {
        *ends = tcc_realloc(*ends, (*nb_ends + 1) * sizeof(int));
        (*ends)[(*nb_ends)++] = cs->size;
      }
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
    if ((t == TOK_ATTRIBUTE1 || t == TOK_ATTRIBUTE2) && yasc_c_attribute(cs, &p, stop))
    {
      prev = ')';
      continue;
    }
    /* an alias's macro (yasc_export_piece): its text as it is */
    if (t == yasc_craw_tok() && p < stop)
    {
      tok_get(&t, &p, &cv);
      while (cs->size && cs->data[cs->size - 1] == ' ')
        cs->size--;
      cstr_cat(cs, cv.str.data, -1);
      prev = ';';
      line_start = 1;
      continue;
    }
    if (t == yasc_cdefine_tok() && p < stop)
    {
      tok_get(&t, &p, &cv);
      cstr_cat(cs, "#define ", -1);
      cstr_cat(cs, cv.str.data, -1);
      prev = ';';
      continue;
    }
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

static void yasc_c_text(CString *cs, TokenString *str)
{
  yasc_c_text_ends(cs, str, NULL, NULL);
}

/* The copyright/license notice of source PATH into OUT: the comments above its
 * first line of code, those paragraphs (split at blank lines) that carry a
 * copyright, SPDX, or license notice.  A C header written from the module
 * carries it, so the notice a licence asks to keep stays with the declarations
 * (an umbrella's header carries its parts' too). */
static void yasc_source_notice(const char *path, CString *out)
{
  FILE *f;
  char line[512];
  CString para;
  int in_block = 0, keep;

  if (!path || !(f = fopen(path, "r")))
    return;
  cstr_new(&para);
  for (;;)
  {
    const char *l = fgets(line, sizeof line, f), *p;
    int blank, comment;
    if (l)
    {
      for (p = l; *p == ' ' || *p == '\t'; p++)
        ;
      blank = !in_block && (*p == '\n' || *p == '\r' || !*p);
      comment = in_block || (p[0] == '/' && (p[1] == '/' || p[1] == '*'));
    }
    else
      blank = 1, comment = 0;
    /* a paragraph ends at a blank line or the first code */
    if (blank || !comment)
    {
      cstr_ccat(&para, 0);
      keep = para.size > 1 &&
             (strstr(para.data, "Copyright") || strstr(para.data, "COPYRIGHT") ||
              strstr(para.data, "SPDX-License-Identifier") || strstr(para.data, "Apache License") ||
              strstr(para.data, "GNU Lesser General Public"));
      if (keep)
      {
        if (out->size)
          cstr_ccat(out, '\n');
        cstr_cat(out, para.data, -1);
      }
      cstr_reset(&para);
      if (!comment && !blank)
        break;
      if (!l)
        break;
      continue;
    }
    cstr_cat(&para, l, -1);
    if (!in_block && p[0] == '/' && p[1] == '*')
      in_block = !strstr(p + 2, "*/");
    else if (in_block && strstr(p, "*/"))
      in_block = 0;
  }
  cstr_free(&para);
  fclose(f);
}

/* The C text's pieces into the interface: each one's names and end */
static void yasc_ymi_pieces(YBuf *out, char **names, int nb_names, const int *ends, int nb_ends)
{
  int i;
  /* every export has its names; a mismatch would pick wrong text: none then */
  if (nb_names != nb_ends)
    nb_ends = 0;
  yb_u32(out, nb_ends);
  for (i = 0; i < nb_ends; i++)
  {
    yb_str(out, names[i], -1);
    yb_u32(out, ends[i]);
  }
}

/* NAME is a part of the module named OWNER (`OWNER.x`) */
static int yasc_part_of(const char *owner, const char *name)
{
  const size_t n = strlen(owner);
  return !strncmp(name, owner, n) && name[n] == '.';
}

/* NAME is a part of the module being compiled: `U.x` for module U */
static int yasc_is_part(TCCState *s1, const char *name)
{
  return yasc_part_of(s1->yasc_module, name);
}

static const char *yasc_reexp_list(const char *name);

/* A module the unit's export block re-exports by a name list without being a
   part of it (`import syscalls: close, write;` in unistd): the header holds
   the listed declarations, as it holds a part's, rather than including the
   other module's header and with it every name that one exports. */
static int yasc_header_selects(TCCState *s1, const char *name)
{
  return !yasc_is_part(s1, name) && yasc_reexp_list(name) != NULL;
}

/* The name list part OWNER's export block re-exports module NAME by (a
   fresh "x,y"), or NULL: not by a list */
static char *yasc_owner_list(YascLoaded *owner, const char *name)
{
  CString cs;
  char *list;
  int k, j;
  for (k = 0; k < owner->nb_reexp && strcmp(owner->reexp[k]->name, name); k++)
    ;
  if (k == owner->nb_reexp || !owner->reexp_only || !owner->reexp_only[k])
    return NULL;
  cstr_new(&cs);
  for (j = 0; j < owner->nb_reexp_only[k]; j++)
  {
    if (j)
      cstr_ccat(&cs, ',');
    cstr_cat(&cs, get_tok_str(owner->reexp_only[k][j], NULL), -1);
  }
  cstr_ccat(&cs, 0);
  list = tcc_strdup(cs.data);
  cstr_free(&cs);
  return list;
}

/* What a C header holds of other modules: each one's interface, the name
   list it holds of it (NULL: all) and the module whose import brought it,
   which says the export block it lands in */
typedef struct YascHdrParts
{
  YascLoaded **m;
  char **list;
  const char **root;
  int nb;
} YascHdrParts;

/* The modules IMPORTS ("+NAME" or NAME) of OWNER (NULL: the unit) bring into
   the header, into P: a part after the parts it imports.  The unit's parts
   come whole, or the names the unit's name list re-exports, and so do the
   parts they import.  A name list of another module (the unit's,
   yasc_header_selects, or one in a part's export block) takes only those
   names, and of that module's own parts the same names: an umbrella holds
   them there, never what else it imports.  LIST: OWNER came by that list. */
static void yasc_header_parts(TCCState *s1, char **imports, int nb, YascHdrParts *p, YascLoaded *owner,
                              const char *list, const char *root)
{
  int i, j;
  for (i = 0; i < nb; i++)
  {
    const char *name = imports[i] + (imports[i][0] == '+');
    const char *r = root;
    char *sel = NULL;
    YascLoaded *m;
    if (imports[i][0] == '~' || !(m = yasc_loaded_find(name)))
      continue;
    if (list)
    {
      if (!yasc_part_of(owner->name, name))
        continue;
      sel = tcc_strdup(list);
    }
    else if (!yasc_is_part(s1, name))
    {
      if (!owner && yasc_header_selects(s1, name))
        sel = tcc_strdup(yasc_reexp_list(name));
      else if (!owner || imports[i][0] != '+' || !(sel = yasc_owner_list(owner, name)))
        continue;
      if (!owner)
        r = name;
    }
    else
    {
      const char *own = yasc_reexp_list(name);
      sel = own ? tcc_strdup(own) : NULL;
      r = name;
    }
    for (j = 0; j < p->nb && p->m[j] != m; j++)
      ;
    if (j < p->nb)
    {
      /* there already: by a list too, both lists */
      if (sel && p->list[j])
      {
        char *both = tcc_malloc(strlen(p->list[j]) + strlen(sel) + 2);
        sprintf(both, "%s,%s", p->list[j], sel);
        tcc_free(p->list[j]);
        p->list[j] = both;
      }
      tcc_free(sel);
      continue;
    }
    /* a part of the unit brings its own parts whole, as it is written */
    yasc_header_parts(s1, m->imports, m->nb_imports, p, m, yasc_is_part(s1, name) ? NULL : sel, r);
    dynarray_add(&p->m, &p->nb, m);
    p->list = tcc_realloc(p->list, p->nb * sizeof(char *));
    p->root = tcc_realloc(p->root, p->nb * sizeof(char *));
    p->list[p->nb - 1] = sel;
    p->root[p->nb - 1] = r;
  }
}

/* Module NAME, or one it re-exports, declares a word of WORDS (comma-joined):
   its header is what C reads that word from.  Not loaded: it may. */
static int yasc_module_declares_any(const char *name, const char *words, int depth)
{
  YascLoaded *m = yasc_loaded_find(name);
  int i;
  if (!m || depth > 16)
    return 1;
  for (i = 0; i < m->nb_own; i++)
  {
    const char *w = get_tok_str(yasc_ns_plain_tok(m->own[i]), NULL);
    if (yasc_in_list(words, w, strlen(w)))
      return 1;
  }
  for (i = 0; i < m->nb_cx; i++)
  {
    const char *w = get_tok_str(m->cx[i], NULL);
    if (yasc_in_list(words, w, strlen(w)))
      return 1;
  }
  for (i = 0; i < m->nb_reexp; i++)
    if (yasc_module_declares_any(m->reexp[i]->name, words, depth + 1))
      return 1;
  return 0;
}

/* Module NAME is one of P's */
static int yasc_header_has(const YascHdrParts *p, const char *name)
{
  int i;
  for (i = 0; i < p->nb; i++)
    if (!strcmp(p->m[i]->name, name))
      return 1;
  return 0;
}

/* S, unless it is in LIST already: then 0 */
static int yasc_once(char ***list, int *nb, const char *s)
{
  int i;
  for (i = 0; i < *nb; i++)
    if (!strcmp((*list)[i], s))
      return 0;
  dynarray_add(list, nb, (char *)s);
  return 1;
}

static void yasc_header_include(CString *cs, const char *h)
{
  cstr_printf(cs, h[0] == '<' ? "#include %s\n" : "#include \"%s\"\n", h);
}

/* The name of module NAME's C header under its base, as a path relative to
   that base: "a/b.h" for a public `a.b`, "a/__b.h" for a private one.  The
   leading underscores say the file is not part of the installed API. */
static void yasc_header_relname(CString *cs, const char *name, int priv)
{
  const char *dot = strrchr(name, '.'), *m;

  for (m = name; dot && m < dot; m++) /* `a.b` -> the "a" part */
    cstr_ccat(cs, *m == '.' ? '/' : *m);
  if (dot)
    cstr_ccat(cs, '/');
  if (priv)
    cstr_cat(cs, "__", -1);
  cstr_cat(cs, dot ? dot + 1 : name, -1);
  cstr_cat(cs, ".h", -1);
}

/* A fresh copy of the directory a private module's C header goes to: -fmodule-
   header-private=DIR2, else DIR/private with -fmodule-header=DIR, else none. */
static char *yasc_header_private_dir(TCCState *s1)
{
  CString cs;
  char *path;

  if (s1->module_header_private_dir)
    return tcc_strdup(s1->module_header_private_dir);
  if (!s1->module_header_dir)
    return NULL;
  cstr_new(&cs);
  cstr_cat(&cs, s1->module_header_dir, -1);
  cstr_cat(&cs, "/private", -1);
  cstr_ccat(&cs, 0);
  path = tcc_strdup(cs.data);
  cstr_free(&cs);
  return path;
}

/* What an importer writes before a private module's header name: the private
   directory relative to the public one ("private", so one -I reaches both), or
   NULL when -fmodule-header-private= names a directory of its own - the build
   then -I's it and the header keeps its plain name. */
static const char *yasc_header_private_prefix(TCCState *s1)
{
  size_t n;

  if (!s1->module_header_dir)
    return NULL;
  if (!s1->module_header_private_dir)
    return "private"; /* the default base: DIR/private */
  n = strlen(s1->module_header_dir);
  if (!strncmp(s1->module_header_private_dir, s1->module_header_dir, n)
      && s1->module_header_private_dir[n] == '/')
    return s1->module_header_private_dir + n + 1;
  return NULL; /* another tree: the build -I's it, the name stays plain */
}

/* NAME's C header under DIR: DIR/a/b.h, or DIR/a/__b.h for a private module. */
static char *yasc_header_path(TCCState *s1, const char *dir, int priv)
{
  CString cs;
  char *path;

  cstr_new(&cs);
  cstr_cat(&cs, dir, -1);
  cstr_ccat(&cs, '/');
  yasc_header_relname(&cs, s1->yasc_module, priv);
  cstr_ccat(&cs, 0);
  path = tcc_strdup(cs.data);
  cstr_free(&cs);
  return path;
}

/* The C headers a module writes (yasc_header_write): its only one, or with
   both export blocks the installed one (the public block's) and the internal
   one (the private block's, which includes the public header) */
#define YASC_HDR_ONLY 0
#define YASC_HDR_PUBLIC 1
#define YASC_HDR_PRIVATE 2

/* An importer's `#include` of another module's C header: its name under the
   public directory, plus the private prefix when it is the internal header.
   The internal C header of the importer (WANT_PRIVATE) takes module NAME's
   internal header when it has one (with both blocks, the one that says all);
   an installed header takes NAME's installed one when it has one.  Left out
   when SEEN (the C includes already written) has that header. */
static void yasc_header_module_include(CString *cs, const char *name, int want_private, char **seen, int nb_seen)
{
  YascLoaded *m = yasc_loaded_find(name);
  int priv = m && (m->is_private || (want_private && m->has_private));
  const char *prefix = priv ? yasc_header_private_prefix(tcc_state) : NULL;
  CString h;
  int i;

  cstr_new(&h);
  cstr_ccat(&h, '<');
  if (prefix)
    cstr_cat(&h, prefix, -1), cstr_ccat(&h, '/');
  yasc_header_relname(&h, name, priv);
  cstr_ccat(&h, '>');
  cstr_ccat(&h, 0);
  for (i = 0; i < nb_seen && strcmp(seen[i], h.data); i++)
    ;
  if (i == nb_seen)
    yasc_header_include(cs, h.data);
  cstr_free(&h);
}

/* NAME is re-exported by the private export block */
static int yasc_priv_reexported(const char *name)
{
  int i;
  for (i = 0; i < nb_yasc_priv_reexports; i++)
    if (!strcmp(yasc_priv_reexports[i], name))
      return 1;
  return 0;
}

/* Of the module imports, the ones C header KIND names: its only header all,
   the installed one all but the private block's re-exports, the internal one
   those (it includes the installed header, which has the rest). */
static int yasc_header_wants_import(int kind, const char *name)
{
  if (kind == YASC_HDR_ONLY)
    return 1;
  return (kind == YASC_HDR_PRIVATE) == yasc_priv_reexported(name);
}

/* The name list the unit re-exports part NAME by ("x,y"), or NULL */
static const char *yasc_reexp_list(const char *name)
{
  int i;
  for (i = 0; i < nb_yasc_reexp_lists; i++)
    if (!strcmp(yasc_reexp_lists[i], name))
      return yasc_reexp_lists[i] + strlen(yasc_reexp_lists[i]) + 1;
  return NULL;
}

/* The line of the import that re-exports part NAME by a name list, or 0 */
static int yasc_reexp_line(const char *name)
{
  int i;
  for (i = 0; i < nb_yasc_reexp_lists; i++)
    if (!strcmp(yasc_reexp_lists[i], name))
      return yasc_reexp_lines[i];
  return 0;
}

/* WORD (LEN bytes) is one of the comma-joined LIST */
static int yasc_in_list(const char *list, const char *word, size_t len)
{
  const char *w = list, *e;
  for (; *w; w = *e ? e + 1 : e)
  {
    e = strchr(w, ',');
    if (!e)
      e = w + strlen(w);
    if ((size_t)(e - w) == len && !memcmp(w, word, len))
      return 1;
  }
  return 0;
}

/* Some name of the comma-joined NAMES is in LIST */
static int yasc_any_in_list(const char *list, const char *names)
{
  const char *w = names, *e;
  for (; *w; w = *e ? e + 1 : e)
  {
    e = strchr(w, ',');
    if (!e)
      e = w + strlen(w);
    if (yasc_in_list(list, w, e - w))
      return 1;
  }
  return 0;
}

/* The c_header text of a part re-exported by a name list: what a line of a
   block is.  The compiler writes a constant as `#define N V` + `#pragma tcc
   yasc_constexpr N`, a `constexpr if` as `#if`/`#elif`/`#else`/`#endif`
   around one-line typedefs and `#define`s (a word alias in `#ifndef
   __YASC__`); anything else is a block written by hand. */
enum
{
  YCH_COND,  /* #if, #elif, #else, #endif */
  YCH_CONST, /* a constant: comes when listed or needed */
  YCH_NAMED, /* declares NAME: comes when needed */
  YCH_OTHER  /* not the compiler's: the block is hand-written */
};

typedef struct YascChUnit
{
  const char *at; /* its lines */
  int len;
  int kind;
  char name[64];
  int keep;
} YascChUnit;

static int yasc_line_is(const char *p, const char *e, const char *word)
{
  const size_t n = strlen(word);
  return (size_t)(e - p) >= n && !memcmp(p, word, n) && (p + n == e || !isid(p[n]));
}

/* the identifier at P (up to E) into NAME, its end; NULL: none */
static const char *yasc_ch_ident(const char *p, const char *e, char *name, int size)
{
  const char *w;
  while (p < e && (*p == ' ' || *p == '\t'))
    p++;
  if (p >= e || !isid(*p))
    return NULL;
  for (w = p; p < e && (isid(*p) || isnum(*p)); p++)
    ;
  snprintf(name, size, "%.*s", (int)(p - w), w);
  return p;
}

/* the name a one-line `typedef ...;` (P to E) declares: after `(*` for a
   function pointer, else its last identifier outside brackets */
static int yasc_ch_typedef_name(const char *p, const char *e, char *name, int size)
{
  const char *q;
  int depth = 0;
  name[0] = 0;
  if (memchr(p, '{', e - p))
    return 0;
  for (q = p; q < e; q++)
  {
    if (*q == '(')
    {
      const char *s = q + 1;
      while (s < e && *s == ' ')
        s++;
      if (s < e && *s == '*' && yasc_ch_ident(s + 1, e, name, size))
        return 1;
    }
    if (*q == '[')
      depth++;
    else if (*q == ']')
      depth--;
    else if (!depth && isid(*q) && (q == p || !(isid(q[-1]) || isnum(q[-1]))))
      yasc_ch_ident(q, e, name, size);
  }
  return name[0] != 0;
}

/* BLOCK (LEN bytes) as units into U (NB): 0 when it is hand-written */
static int yasc_ch_units(const char *block, int len, YascChUnit **u, int *nb)
{
  const char *p = block, *end = block + len;
  *nb = 0;
  while (p < end)
  {
    const char *nl = memchr(p, '\n', end - p), *e = nl ? nl : end, *next = nl ? nl + 1 : end;
    YascChUnit one = {p, 0, YCH_OTHER, "", 0};
    if (yasc_line_is(p, e, "#ifndef") && strncmp(p, "#ifndef __YASC__\n", 17) == 0)
    {
      /* a word alias: #ifndef __YASC__ / #define N V / #endif */
      const char *d = next, *dn = memchr(d, '\n', end - d), *en;
      if (dn && yasc_line_is(d, dn, "#define") && (en = memchr(dn + 1, '\n', end - dn - 1)) &&
          yasc_line_is(dn + 1, en, "#endif") && yasc_ch_ident(d + 7, dn, one.name, sizeof one.name))
      {
        one.kind = YCH_NAMED;
        next = en + 1;
      }
    }
    else if (yasc_line_is(p, e, "#if") || yasc_line_is(p, e, "#elif") || yasc_line_is(p, e, "#else") ||
             yasc_line_is(p, e, "#endif"))
      one.kind = YCH_COND;
    else if (yasc_line_is(p, e, "#define") && yasc_ch_ident(p + 7, e, one.name, sizeof one.name))
    {
      static const char mark[] = "#pragma tcc yasc_constexpr ";
      const size_t n = strlen(one.name);
      one.kind = YCH_NAMED;
      if ((size_t)(end - next) >= sizeof mark - 1 + n && !memcmp(next, mark, sizeof mark - 1) &&
          !memcmp(next + sizeof mark - 1, one.name, n) &&
          (next + sizeof mark - 1 + n == end || next[sizeof mark - 1 + n] == '\n'))
      {
        one.kind = YCH_CONST;
        next += sizeof mark - 1 + n;
        if (next < end)
          next++;
      }
    }
    else if (yasc_line_is(p, e, "typedef") && e > p && e[-1] == ';' &&
             yasc_ch_typedef_name(p + 7, e, one.name, sizeof one.name))
      one.kind = YCH_NAMED;
    if (one.kind == YCH_OTHER)
      return 0;
    one.len = next - p;
    *u = tcc_realloc(*u, (*nb + 1) * sizeof **u);
    (*u)[(*nb)++] = one;
    p = next;
  }
  /* a constant alone, or a `constexpr if` group */
  return *nb && ((*u)[0].kind == YCH_CONST ? *nb == 1 : !strncmp(block, "#if ", 4));
}

/* the identifiers of TEXT (LEN bytes) added to NEEDED (",a,b,") */
static void yasc_ch_need_words(CString *needed, const char *text, int len)
{
  const char *p = text, *e = text + len;
  while (p < e)
  {
    const char *w = p;
    if (!isid(*p))
    {
      p++;
      continue;
    }
    while (p < e && (isid(*p) || isnum(*p)))
      p++;
    if (!yasc_in_list(needed->data, w, p - w))
    {
      cstr_cat(needed, w, p - w);
      cstr_ccat(needed, ',');
      cstr_ccat(needed, 0);
      needed->size--;
    }
  }
}

/* A word of TEXT (to STOP) that only a piece of part M left out declares
   (NAMES, not KEEP): C cannot compile the piece NAME is in (`div` without
   `div_t`).  An error on the line of the import, which does not stop the
   declaration being read when the header is written (the next import, say). */
static void yasc_part_needs_left_out(YascLoaded *m, const char *name, const char *text, const char *stop,
                                     char **names, const char *keep, int nb)
{
  const char *p;
  int j;
  for (p = text; p < stop;)
  {
    const char *w = p;
    if (!(isalpha((unsigned char)*p) || *p == '_'))
    {
      p++;
      continue;
    }
    while (p < stop && (isalnum((unsigned char)*p) || *p == '_'))
      p++;
    for (j = 0; j < nb; j++)
      if (!keep[j] && yasc_in_list(names[j], w, p - w))
      {
        int saved = file ? file->line_num : 0, line = yasc_reexp_line(m->name);
        if (file && line)
          file->line_num = line;
        tcc_error_noabort("-fmodule-header: the name list re-exports '%s' of '%s', whose declaration uses '%.*s': "
                          "list it too",
                          name, m->name, (int)(p - w), w);
        if (file)
          file->line_num = saved;
        return;
      }
  }
}

/* The pieces of part M's C TEXT (NB of them, NAMES and ENDS) that declare a
   name of LIST, into OWN.  A `constexpr if` group's typedefs
   (yasc_cif_decl_piece) come as its constants do: those a listed name or a
   kept declaration needs, under the group's #if lines. */
static void yasc_part_text_selected(CString *own, YascLoaded *m, const char *text, char **names, const int *ends,
                                    int nb, const char *list)
{
  YascChUnit **units = tcc_mallocz(nb * sizeof *units);
  int *nb_units = tcc_mallocz(nb * sizeof *nb_units), i, j, start, changed = 1;
  char *group = tcc_mallocz(nb), *keep = tcc_mallocz(nb);
  CString needed;

  cstr_new(&needed);
  cstr_ccat(&needed, 0);
  needed.size--;
  yasc_ch_need_words(&needed, list, strlen(list));
  for (i = 0, start = 0; i < nb; start = ends[i++])
  {
    group[i] = !strncmp(text + start, "#if ", 4) && yasc_ch_units(text + start, ends[i] - start, &units[i], &nb_units[i]);
    keep[i] = !group[i] && yasc_any_in_list(list, names[i]);
    if (keep[i])
      yasc_ch_need_words(&needed, text + start, ends[i] - start);
  }
  /* the groups' typedefs those need, and what they need, until nothing changes */
  while (changed)
  {
    changed = 0;
    for (i = 0; i < nb; i++)
      for (j = 0; group[i] && j < nb_units[i]; j++)
      {
        YascChUnit *u = &units[i][j];
        if (u->keep || u->kind != YCH_NAMED || !yasc_in_list(needed.data, u->name, strlen(u->name)))
          continue;
        u->keep = keep[i] = changed = 1;
        yasc_ch_need_words(&needed, u->at, u->len);
      }
  }
  for (i = 0, start = 0; i < nb; start = ends[i++])
  {
    if (!keep[i])
      continue;
    if (!group[i])
    {
      yasc_part_needs_left_out(m, names[i], text + start, text + ends[i], names, keep, nb);
      cstr_cat(own, text + start, ends[i] - start);
      continue;
    }
    for (j = 0; j < nb_units[i]; j++)
      if (units[i][j].keep || units[i][j].kind == YCH_COND)
      {
        if (units[i][j].keep)
          yasc_part_needs_left_out(m, units[i][j].name, units[i][j].at, units[i][j].at + units[i][j].len, names,
                                   keep, nb);
        cstr_cat(own, units[i][j].at, units[i][j].len);
      }
  }
  for (i = 0; i < nb; i++)
    tcc_free(units[i]);
  tcc_free(units);
  tcc_free(nb_units);
  tcc_free(group);
  tcc_free(keep);
  cstr_free(&needed);
}

/* The c_header text of part M re-exported by LIST into CS: the constants,
   and the typedefs and macros of its `constexpr if` groups, that a listed
   name or a declaration kept (SELECTED, the part's declarations already
   chosen) needs, and a hand-written block only when it defines such a name.  An importer of the umbrella gets the names it lists. */
static void yasc_c_header_selected(CString *cs, YascLoaded *m, const char *list, const char *selected)
{
  CString needed;
  YascChUnit **units;
  int *nb_units, *hand, i, j, changed = 1;
  const int nb = m->nb_c_header;
  if (!nb)
    return;
  units = tcc_mallocz(nb * sizeof *units);
  nb_units = tcc_mallocz(nb * sizeof *nb_units);
  hand = tcc_mallocz(nb * sizeof *hand);
  cstr_new(&needed);
  cstr_ccat(&needed, 0);
  needed.size--;
  yasc_ch_need_words(&needed, list, strlen(list));
  yasc_ch_need_words(&needed, selected, strlen(selected));
  for (i = 0; i < nb; i++)
  {
    const int at = i ? m->c_header_end[i - 1] : 0, len = m->c_header_end[i] - at;
    hand[i] = !yasc_ch_units(m->c_header + at, len, &units[i], &nb_units[i]);
    if (hand[i])
    {
      /* what it names: its #defines and one-line typedefs, the rest unknown */
      const char *p = m->c_header + at, *end = p + len;
      nb_units[i] = 0;
      for (; p < end;)
      {
        const char *nl = memchr(p, '\n', end - p), *e = nl ? nl : end;
        YascChUnit one = {p, 0, YCH_NAMED, "", 0};
        const char *s = p;
        while (s < e && (*s == ' ' || *s == '\t'))
          s++;
        if ((yasc_line_is(s, e, "#define") && yasc_ch_ident(s + 7, e, one.name, sizeof one.name)) ||
            (yasc_line_is(s, e, "typedef") && e[-1] == ';' &&
             yasc_ch_typedef_name(s + 7, e, one.name, sizeof one.name)))
        {
          units[i] = tcc_realloc(units[i], (nb_units[i] + 1) * sizeof **units);
          units[i][nb_units[i]++] = one;
        }
        p = nl ? nl + 1 : end;
      }
    }
  }
  /* what is kept needs more of it, until nothing changes */
  while (changed)
  {
    changed = 0;
    for (i = 0; i < nb; i++)
    {
      const int at = i ? m->c_header_end[i - 1] : 0;
      for (j = 0; j < nb_units[i]; j++)
      {
        YascChUnit *u = &units[i][j];
        if (u->keep || (u->kind != YCH_NAMED && u->kind != YCH_CONST) ||
            !yasc_in_list(needed.data, u->name, strlen(u->name)))
          continue;
        changed = 1;
        if (!hand[i])
        {
          u->keep = 1;
          yasc_ch_need_words(&needed, u->at, u->len);
          continue;
        }
        /* a hand-written block comes whole */
        for (int k = 0; k < nb_units[i]; k++)
          units[i][k].keep = 1;
        yasc_ch_need_words(&needed, m->c_header + at, m->c_header_end[i] - at);
      }
    }
  }
  for (i = 0; i < nb; i++)
  {
    const int at = i ? m->c_header_end[i - 1] : 0;
    int any = 0;
    for (j = 0; j < nb_units[i]; j++)
      any |= units[i][j].keep;
    if (any && hand[i])
      cstr_cat(cs, m->c_header + at, m->c_header_end[i] - at);
    else if (any)
      for (j = 0; j < nb_units[i]; j++)
        if (units[i][j].keep || units[i][j].kind == YCH_COND)
          cstr_cat(cs, units[i][j].at, units[i][j].len);
    tcc_free(units[i]);
  }
  tcc_free(units);
  tcc_free(nb_units);
  tcc_free(hand);
  cstr_free(&needed);
}

/* A C header of the module (KIND YASC_HDR_*).  An umbrella's holds its parts
   (`U.x`, reached through its imports): their headers, #pragma yasc c_header
   text and declarations come in it, so a part needs no C header of its own.
   With two headers a part's declarations go where the umbrella re-exports it
   (a part with both blocks: its private ones always to the internal header). */
/* The module's own c_header blocks placed at PLACE into CS, after SEP when
   there is one: how many */
static int yasc_own_blocks(TCCState *s1, CString *cs, int place, const char *sep)
{
  int i, at = 0, n = 0;
  for (i = 0; i < s1->nb_yasc_c_headers; i++)
  {
    const int size = s1->yasc_c_header_sizes[i];
    if ((s1->yasc_c_header_place ? s1->yasc_c_header_place[i] : YASC_CH_BEFORE) == place)
    {
      if (!n)
        cstr_cat(cs, sep, -1);
      cstr_cat(cs, s1->yasc_c_header_text.data + at, size);
      n++;
    }
    at += size;
  }
  return n;
}

/* C TEXT names bool, true or false (as a word, not inside `boolean`) */
static int yasc_c_uses_bool(const char *text)
{
  static const char *const words[] = {"bool", "true", "false"};
  const char *p;
  int i;

  for (i = 0; i < 3; i++)
  {
    const size_t n = strlen(words[i]);
    for (p = text; (p = strstr(p, words[i])); p += n)
      if ((p == text || !(isalnum((unsigned char)p[-1]) || p[-1] == '_')) &&
          !(isalnum((unsigned char)p[n]) || p[n] == '_'))
        return 1;
  }
  return 0;
}

static void yasc_header_write_kind(TCCState *s1, int kind)
{
  CString cs, own;
  YBuf out = {0};
  char *path, *guard, *base, **seen = NULL, **mods = NULL;
  int nb_seen = 0, nb_mods = 0, nb_parts, i, j, attrs, unimpl, priv_file;
  YascHdrParts hp = {0};
  YascLoaded **parts;
  char **sel_text, **sel_words;
  const char *m;
  TokenString *stream = kind == YASC_HDR_PRIVATE ? yasc_cheader
                        : (kind == YASC_HDR_PUBLIC || (yasc_levels_used & YASC_LVL_PUBLIC)) ? yasc_cheader_pub
                                                                                            : yasc_cheader;
  unsigned char *cinc = kind == YASC_HDR_PRIVATE  ? yasc_cinc_priv_used
                        : kind == YASC_HDR_PUBLIC ? yasc_cinc_pub_used
                                                  : yasc_cinc_used;

  yasc_header_parts(s1, yasc_module_imports, nb_yasc_module_imports, &hp, NULL, NULL, NULL);
  parts = hp.m;
  nb_parts = hp.nb;
  for (i = 0; i < nb_parts; i++)
    if (!parts[i]->c_text)
      tcc_error("-fmodule-header: the interface of '%s' has no C declarations, which the C header of '%s' holds: "
                "compile '%s' with -fmodule-header= too",
                parts[i]->name, s1->yasc_module, parts[i]->name);
  /* a part re-exported by a name list: the pieces of those names, from both
     of its blocks, and the words they and its c_header text it needs name
     (the headers of its imports come only for those) */
  sel_text = tcc_mallocz((nb_parts + 1) * sizeof(char *));
  sel_words = tcc_mallocz((nb_parts + 1) * sizeof(char *));
  for (i = 0; i < nb_parts; i++)
  {
    YascLoaded *pm = parts[i];
    const char *list = hp.list[i];
    CString sel, words;
    if (!list)
      continue;
    cstr_new(&sel);
    if (pm->c_text && pm->nb_pieces)
      yasc_part_text_selected(&sel, pm, pm->c_text, pm->piece_names, pm->piece_end, pm->nb_pieces, list);
    if (pm->c_text_priv && pm->nb_pieces_priv)
      yasc_part_text_selected(&sel, pm, pm->c_text_priv, pm->piece_names_priv, pm->piece_end_priv,
                              pm->nb_pieces_priv, list);
    cstr_ccat(&sel, 0);
    cstr_new(&words);
    cstr_ccat(&words, 0);
    words.size--;
    yasc_ch_need_words(&words, sel.data, sel.size - 1);
    if (pm->c_header[0])
    {
      CString ch;
      cstr_new(&ch);
      yasc_c_header_selected(&ch, pm, list, sel.data);
      yasc_ch_need_words(&words, ch.data, ch.size);
      cstr_free(&ch);
    }
    sel_text[i] = tcc_strdup(sel.data);
    sel_words[i] = tcc_strdup(words.data);
    cstr_free(&sel);
    cstr_free(&words);
  }
  cstr_new(&own);
  /* the parts' declarations this header holds, then its own */
  for (i = 0; i < nb_parts; i++)
  {
    YascLoaded *pm = parts[i];
    const char *pt = pm->c_text, *pp = pm->c_text_priv, *list = hp.list[i];
    const int here = kind == YASC_HDR_ONLY || (kind == YASC_HDR_PRIVATE) == yasc_priv_reexported(hp.root[i]);
    if (list)
    {
      /* where the umbrella's block puts them */
      if (here)
        cstr_cat(&own, sel_text[i], -1);
      continue;
    }
    if (here)
      cstr_cat(&own, pt, -1);
    /* the part's private block: in the umbrella's internal header, never in
       an installed one (an umbrella with only a public block has none) */
    if (pp && pp[0] && kind != YASC_HDR_PUBLIC && !(kind == YASC_HDR_ONLY && (yasc_levels_used & YASC_LVL_PUBLIC)))
      cstr_cat(&own, pp, -1);
  }
  if (stream)
    yasc_c_text(&own, stream);
  cstr_ccat(&own, 0);
  attrs = strstr(own.data, "__yasc_attr(") != NULL;
  unimpl = strstr(own.data, "__yasc_unimplemented(") != NULL;

  /* The internal header (a module without `export public { ... }`, or the
     private block's of one with both) goes to the private directory (DIR2
     with -fmodule-header-private=DIR2, DIR/private with only
     -fmodule-header=DIR) and is named __NAME.h, so an importer that writes it
     says <private/__NAME.h> and the one -I DIR reaches it like the public
     ones.  With -fmodule-header-private= alone, away from DIR: the build -I's
     that directory and the name stays plain (docs/yasc/modules.md). */
  priv_file = kind == YASC_HDR_PRIVATE || (kind == YASC_HDR_ONLY && s1->yasc_module_private);
  if (priv_file && (base = yasc_header_private_dir(s1)))
  {
    path = yasc_header_path(s1, base, 1);
    tcc_free(base);
  }
  else
    path = yasc_ymi_path(s1, s1->module_header_dir, ".h");
  cstr_new(&cs);
  /* the copyright notices of the sources it is written from: the module's,
     then each part's it does not repeat */
  {
    CString own_notice;
    char **said = NULL;
    int nb_said = 0;
    cstr_new(&own_notice);
    yasc_source_notice(yasc_module_src, &own_notice);
    cstr_ccat(&own_notice, 0);
    if (own_notice.size > 1)
    {
      cstr_cat(&cs, own_notice.data, -1);
      cstr_ccat(&cs, '\n');
      dynarray_add(&said, &nb_said, own_notice.data);
    }
    for (i = 0; i < nb_parts; i++)
      if (parts[i]->notice && parts[i]->notice[0] && yasc_once(&said, &nb_said, parts[i]->notice))
      {
        cstr_printf(&cs, "/* %s: */\n", parts[i]->name);
        cstr_cat(&cs, parts[i]->notice, -1);
        cstr_ccat(&cs, '\n');
      }
    tcc_free(said);
    cstr_free(&own_notice);
  }
  cstr_printf(&cs, "/* %sC header of yasc module %s (%s), written by tcc -fmodule-header.\n"
                   "   Do not edit: it is written again when the module's interface changes. */\n",
              kind == YASC_HDR_PRIVATE ? "Internal " : "", s1->yasc_module,
              yasc_module_src ? tcc_basename(yasc_module_src) : "?");
  guard = tcc_malloc(strlen(s1->yasc_module) + 1);
  for (i = 0, m = s1->yasc_module; *m; m++)
    guard[i++] = *m == '.' ? '_' : toupper((unsigned char)*m);
  guard[i] = 0;
  cstr_printf(&cs, "#ifndef YASC_MODULE_%s%s_H\n#define YASC_MODULE_%s%s_H\n", guard,
              kind == YASC_HDR_PRIVATE ? "_PRIVATE" : "", guard, kind == YASC_HDR_PRIVATE ? "_PRIVATE" : "");
  tcc_free(guard);
  /* the internal header says all: the installed one, then the private block */
  if (kind == YASC_HDR_PRIVATE)
  {
    cstr_cat(&cs, "#include <", -1);
    yasc_header_relname(&cs, s1->yasc_module, 0);
    cstr_cat(&cs, ">\n", -1);
  }
  /* the headers the exports need: the parts', then its own */
  for (i = 0; i < nb_parts; i++)
    for (j = 0; j < parts[i]->nb_c_includes; j++)
      if (yasc_once(&seen, &nb_seen, parts[i]->c_includes[j]))
        yasc_header_include(&cs, parts[i]->c_includes[j]);
  for (i = 0; i < s1->nb_yasc_includes; i++)
    if ((!cinc || cinc[i]) && yasc_once(&seen, &nb_seen, s1->yasc_includes[i]))
      yasc_header_include(&cs, s1->yasc_includes[i]);
  /* the headers of the other modules imported, from the same -fmodule-header= */
  for (i = 0; i < nb_parts; i++)
    for (j = 0; j < parts[i]->nb_imports; j++)
    {
      const char *n = parts[i]->imports[j] + (parts[i]->imports[j][0] == '+');
      if (parts[i]->imports[j][0] == '~' || (hp.list[i] && !yasc_module_declares_any(n, sel_words[i], 0)))
        continue;
      if (!yasc_is_part(s1, n) && !yasc_header_has(&hp, n) && yasc_once(&mods, &nb_mods, n))
        yasc_header_module_include(&cs, n, priv_file, seen, nb_seen);
    }
  for (i = 0; i < nb_yasc_module_imports; i++)
  {
    const char *n = yasc_module_imports[i] + (yasc_module_imports[i][0] == '+');
    if (!yasc_is_part(s1, n) && !yasc_header_selects(s1, n) && yasc_header_wants_import(kind, n) &&
        yasc_once(&mods, &nb_mods, n))
      yasc_header_module_include(&cs, n, priv_file, seen, nb_seen);
  }
  /* bool, true and false are yasc words; C before C23 has them from
     <stdbool.h>, so a header that uses them includes it */
  if (yasc_c_uses_bool(own.data) && yasc_once(&seen, &nb_seen, "<stdbool.h>") &&
      yasc_once(&mods, &nb_mods, "stdbool"))
    yasc_header_include(&cs, "<stdbool.h>");
  if (attrs || unimpl)
    cstr_cat(&cs, "\n/* attributes C compilers other than tcc may not know */\n", -1);
  if (attrs)
    cstr_cat(&cs, yasc_attr_def, -1);
  if (unimpl)
    cstr_cat(&cs, yasc_unimpl_def, -1);
  /* the `#pragma yasc c_header` blocks, as they are written (tccpp.c): in the
     installed header when there are two */
  if (kind != YASC_HDR_PRIVATE)
  {
    CString blocks;
    cstr_new(&blocks);
    for (i = 0; i < nb_parts; i++)
    {
      YascLoaded *pm = parts[i];
      const char *list = hp.list[i];
      if (!pm->c_header[0])
        continue;
      cstr_cat(&blocks, "\n", -1);
      if (list)
      {
        /* a name list: what those names need of it */
        yasc_c_header_selected(&blocks, pm, list, sel_text[i]);
      }
      else
        cstr_cat(&blocks, pm->c_header, -1);
    }
    yasc_own_blocks(s1, &blocks, YASC_CH_BEFORE, "\n");
    if (blocks.size)
    {
      /* an import pastes the same text into its unit: not again from here */
      cstr_cat(&cs, "\n#ifndef ", -1);
      yasc_blocks_guard(&cs, s1->yasc_module);
      cstr_ccat(&cs, '\n');
      yasc_header_blocks(&cs, blocks.data, blocks.size);
      cstr_cat(&cs, "#endif\n", -1);
    }
    cstr_free(&blocks);
  }
  /* yasc code including the header imports the module instead: the
     declarations with their qualifiers (tccpp.c pp_yasc_import) */
  cstr_printf(&cs, "\n#ifdef __YASC__\n#pragma yasc import %s\n#else\n", s1->yasc_module);
  cstr_cat(&cs, own.data, -1);
  cstr_cat(&cs, "#endif\n", -1);
  /* `c_header begin after` blocks: they rename what is declared above */
  if (kind != YASC_HDR_PRIVATE)
    yasc_own_blocks(s1, &cs, YASC_CH_AFTER, "\n");
  cstr_cat(&cs, "\n#endif\n", -1);
  /* `c_header begin unguarded`: read at every #include; so is an alias of
     @assert (C's assert macro, yasc_alias_assert) */
  if (kind != YASC_HDR_PRIVATE)
  {
    yasc_own_blocks(s1, &cs, YASC_CH_UNGUARDED, "\n");
    if (yasc_assert_cdefs.size)
      cstr_cat(&cs, yasc_assert_cdefs.data, yasc_assert_cdefs.size);
  }
  yb_put(&out, cs.data, cs.size);
  cstr_free(&cs);
  cstr_free(&own);
  tcc_free(seen);
  tcc_free(mods);
  for (i = 0; i < hp.nb; i++)
  {
    tcc_free(hp.list[i]);
    tcc_free(sel_text[i]);
    tcc_free(sel_words[i]);
  }
  tcc_free(sel_text);
  tcc_free(sel_words);
  tcc_free(hp.list);
  tcc_free(hp.root);
  tcc_free(parts);
  yasc_write_if_changed(path, &out, "module header");
  tcc_free(path);
  tcc_free(out.b);
}

static void yasc_header_write(TCCState *s1)
{
  if (!yasc_two_headers())
  {
    yasc_header_write_kind(s1, YASC_HDR_ONLY);
    return;
  }
  yasc_header_write_kind(s1, YASC_HDR_PUBLIC);
  yasc_header_write_kind(s1, YASC_HDR_PRIVATE);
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
    yasc_check_pub = (s->ymod & YASC_EXPORT_PUBLIC) != 0;
    if (s->v & SYM_STRUCT)
    {
      if (!IS_ENUM(s->type.t))
        yasc_check_export_members(s);
    }
    else
      yasc_check_type(&s->type, s->v, !(s->type.t & VT_TYPEDEF) || (s->type.t & VT_BTYPE) != VT_STRUCT);
  }
  yasc_check_pub = 0;
  /* the C header is internal unless the module has `export public { ... }` */
  s1->yasc_module_private = !(yasc_levels_used & YASC_LVL_PUBLIC);
  /* -fsyntax-only writes nothing: an editor checking an unsaved buffer would
     leave an interface in its working directory for later imports to find */
  if (!s1->nb_errors && !s1->syntax_only)
  {
    tcc_free(yasc_inc_used);
    tcc_free(yasc_cinc_used);
    yasc_inc_used = tcc_mallocz(s1->nb_yasc_includes + 1);
    yasc_cinc_used = tcc_mallocz(s1->nb_yasc_includes + 1);
    yasc_iface_includes(s1, yasc_iface, yasc_inc_used);
    yasc_iface_includes(s1, yasc_cheader, yasc_cinc_used);
    yasc_iface_includes(s1, yasc_cheader_pub, yasc_cinc_used);
    tcc_free(yasc_cinc_pub_used);
    tcc_free(yasc_cinc_priv_used);
    yasc_cinc_pub_used = tcc_mallocz(s1->nb_yasc_includes + 1);
    yasc_cinc_priv_used = tcc_mallocz(s1->nb_yasc_includes + 1);
    yasc_iface_includes(s1, yasc_cheader_pub, yasc_cinc_pub_used);
    yasc_iface_includes(s1, yasc_cheader, yasc_cinc_priv_used);
    /* an #include in an export block re-exports its header: importers and
       that level's C header include it, needed by a declaration or not */
    for (int i = 0; i < s1->nb_yasc_includes && i < yasc_inc_reexp_len; i++)
      if (yasc_inc_reexp[i])
      {
        yasc_inc_used[i] = yasc_cinc_used[i] = 1;
        if (yasc_inc_reexp[i] == YASC_LVL_PUBLIC)
          yasc_cinc_pub_used[i] = 1;
        else
          yasc_cinc_priv_used[i] = 1;
      }
    yasc_ymi_write(s1);
  }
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
  if (yasc_cheader_pub)
    tok_str_free(yasc_cheader_pub);
  yasc_pending = yasc_iface = yasc_cheader = yasc_cheader_pub = NULL;
  yasc_levels_used = yasc_blocks_seen = yasc_pending_level = yasc_check_pub = 0;
  dynarray_reset(&yasc_priv_reexports, &nb_yasc_priv_reexports);
  dynarray_reset(&yasc_reexp_lists, &nb_yasc_reexp_lists);
  dynarray_reset(&yasc_reexp_whole, &nb_yasc_reexp_whole);
  tcc_free(yasc_reexp_lines);
  yasc_reexp_lines = NULL;
  dynarray_reset(&yasc_piece_names, &nb_yasc_piece_names);
  dynarray_reset(&yasc_piece_names_pub, &nb_yasc_piece_names_pub);
  /* the Syms belong to the symbol table: free only the array */
  tcc_free(yasc_exports);
  yasc_exports = NULL;
  nb_yasc_exports = 0;
  tcc_free(yasc_module_src);
  yasc_module_src = NULL;
  yasc_exporting = 0;
  dynarray_reset(&yasc_imported, &nb_yasc_imported);
  dynarray_reset(&yasc_module_imports, &nb_yasc_module_imports);
  dynarray_reset(&yasc_name_imports, &nb_yasc_name_imports);
  yasc_import_depth = 0;
  /* a stop to build an interface (yasc_need_build) inside a quiet import
     leaves it counted: the compile run again starts with none */
  yasc_import_quiet = 0;
  yasc_pending_method = 0;
  yasc_section_closed = 0;
  yasc_export_block = 0;
  tcc_free(yasc_decl_inc);
  tcc_free(yasc_tag_inc);
  tcc_free(yasc_inc_used);
  tcc_free(yasc_cinc_used);
  tcc_free(yasc_cinc_pub_used);
  tcc_free(yasc_cinc_priv_used);
  yasc_decl_inc = yasc_tag_inc = NULL;
  yasc_inc_used = yasc_cinc_used = yasc_cinc_pub_used = yasc_cinc_priv_used = NULL;
  yasc_inc_len = 0;
}

/* A new unit */
void yasc_module_reset(void)
{
  yasc_module_reset_keep_ns();
  yasc_tok_alias_reset();
  yasc_member_alias_reset();
  yasc_cif_reset();
  tcc_free(yasc_inc_reexp);
  yasc_inc_reexp = NULL;
  yasc_inc_reexp_len = 0;
  yasc_ns_reset();
  dynarray_reset(&yasc_implicit_imports, &nb_yasc_implicit_imports);
  tcc_free(yasc_implicit_lines);
  yasc_implicit_lines = NULL;
  dynarray_reset(&yasc_explicit_imports, &nb_yasc_explicit_imports);
  yasc_pragma_header = NULL;
  dynarray_reset(&yasc_pragma_names, &nb_yasc_pragma_names);
  yasc_held_reset();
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
      yasc_out_dir(s1, &cand);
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

/* PATH (yasc_ymi_find's) is on a system include path: an installed library's
   interface, a system header as its C header is -- its functions are
   func_sys_decl (they write their own globals only: -Wlifetime keeps what it
   knows of the program's across a call to free) */
static int yasc_ymi_sys(TCCState *s1, const char *path)
{
  for (int i = 0; path && i < s1->nb_sysinclude_paths; i++)
  {
    size_t n = strlen(s1->sysinclude_paths[i]);
    if (n && !strncmp(path, s1->sysinclude_paths[i], n) && path[n] == '/')
      return 1;
  }
  return 0;
}

/* ------------------------------------------------------------------------- */
/* Interfaces built on demand: `import a.b;` with a/b.ymi missing, from another
 * compiler or format, or older than its source a/b.yc stops the compile; the
 * driver (tcc.c) builds that interface with -fmodule-interface, in a fresh
 * compiler state, and compiles the unit again.  Building one reads its module
 * only to the end of the export section, so it costs little and needs only the
 * modules that section imports: modules whose bodies import each other build. */

static unsigned char *yasc_read_file(const char *path, size_t *size);

/* The main file of the unit (the one -c named) */
static const char *yasc_main_filename(TCCState *s1)
{
  BufferedFile *bf = s1->include_stack_ptr > s1->include_stack ? s1->include_stack[0] : file;
  return bf ? bf->true_filename : "";
}

/* a/b.yc for module a.b under DIR ("" = the current directory) */
static char *yasc_source_in(const char *dir, const char *name)
{
  CString cs;
  const char *m;
  char *path = NULL;

  cstr_new(&cs);
  if (dir[0])
  {
    cstr_cat(&cs, dir, -1);
    cstr_ccat(&cs, '/');
  }
  for (m = name; *m; m++)
    cstr_ccat(&cs, *m == '.' ? '/' : *m);
  cstr_cat(&cs, ".yc", -1);
  cstr_ccat(&cs, 0);
  if (access(cs.data, R_OK) == 0)
    path = tcc_strdup(cs.data);
  cstr_free(&cs);
  return path;
}

/* Can a missing interface be built here?  Not with -fno-module-build, and not
   by an editor's -fsyntax-only check without -fmodule-dir= (it would leave
   interfaces in its working directory) */
static int yasc_build_allowed(TCCState *s1)
{
  return !s1->no_module_build && !s1->module_deps && (!s1->syntax_only || s1->nb_module_dirs);
}

/* ROOT one directory up.  A directory and its ".." cancel out, so the
   modules built for internal/m.yc (module internal.m) are sys/b.yc, not
   internal/../sys/b.yc, and theirs no internal/../sys/../ chain: their names
   are in every diagnostic.  Not for a symbolic link, whose ".." is its
   target's parent; nor for "..".  ROOT is not NUL-terminated. */
static void yasc_root_up(CString *root)
{
  int start = root->size;

  while (start > 0 && root->data[start - 1] != '/')
    start--;
  if (root->size > start && !(root->size - start == 2 && !memcmp(root->data + start, "..", 2)))
  {
    int link = 0;
#ifndef _WIN32
    struct stat sb;
    cstr_ccat(root, 0);
    link = lstat(root->data, &sb) == 0 && S_ISLNK(sb.st_mode);
    root->size--;
#endif
    if (!link)
    {
      root->size = start > 1 ? start - 1 : start; /* "/x" goes up to "/" */
      if (root->size == 1 && root->data[0] == '.')
        root->size = 0;
      return;
    }
  }
  cstr_cat(root, root->size ? "/.." : "..", -1);
}

/* Module NAME's source: a/b.yc in the main file's module root (its directory,
   one level up per '.' of its own module name: stdio/scanf.yc of module
   stdio.scanf finds stdlib.yc next to stdio/), then in each -fmodule-src=,
   then in the include directories. */
static char *yasc_module_source(TCCState *s1, const char *name)
{
  const char *main = yasc_main_filename(s1), *m;
  CString root;
  char *found;
  int i;

  if (!yasc_build_allowed(s1))
    return NULL;
  cstr_new(&root);
  if (tcc_basename(main) > main) /* (a length of 0 would mean all of it) */
    cstr_cat(&root, main, tcc_basename(main) - main);
  if (root.size && root.data[root.size - 1] == '/')
    root.size--;
  if (root.size == 1 && root.data[0] == '.')
    root.size = 0;
  if (s1->yasc_module)
    for (m = s1->yasc_module; *m; m++)
      if (*m == '.')
        yasc_root_up(&root);
  cstr_ccat(&root, 0);
  found = yasc_source_in(root.data, name);
  cstr_free(&root);
  for (i = 0; !found && i < s1->nb_module_src_dirs; i++)
    found = yasc_source_in(s1->module_src_dirs[i], name);
  /* a module shipped next to the headers (tcc's own stddef.yc), whose
     interface beside it may be another target's or older than the source */
  for (i = 0; !found && i < s1->nb_include_paths; i++)
    found = yasc_source_in(s1->include_paths[i], name);
  for (i = 0; !found && i < s1->nb_sysinclude_paths; i++)
    found = yasc_source_in(s1->sysinclude_paths[i], name);
  return found;
}

/* The first bytes of PATH: an interface's header (format, compiler id, module
   and source names, stamp) is all yasc_ymi_fresh reads, and the import reads
   the whole file anyway when it is fresh */
static unsigned char *yasc_read_head(const char *path, size_t *size)
{
  FILE *f = fopen(path, "rb");
  unsigned char *b;
  if (!f)
    return NULL;
  b = tcc_malloc(4 * 1024 + 256); /* ids and two names: a source path is under PATH_MAX */
  *size = fread(b, 1, 4 * 1024 + 256, f);
  fclose(f);
  return b;
}

/* Is the interface at PATH (NULL: none) one this compile can read, made from
   SRC as it is now?  It must speak this format, come from this compiler and
   ABI, be NAME's, carry SRC's stamp, and hold the C text when -fmodule-header=
   asks for it (an umbrella's header copies its parts'). */
static int yasc_ymi_fresh(TCCState *s1, const char *path, const char *name, const char *src)
{
  unsigned char *buf;
  size_t size;
  int fresh = 0;
  char id[128];
  YascStamp st;

  if (!path || !(buf = yasc_read_head(path, &size)))
    return 0;
  yasc_ymi_compiler_id(id, sizeof id);
  yasc_stamp(src, &st);
  {
    const unsigned char *p = buf + 4, *end = buf + size;
    uint32_t v, n, k;
#define YF_U32(x)                                                                                                     \
  do                                                                                                                  \
  {                                                                                                                   \
    if (end - p < 4)                                                                                                  \
      goto done;                                                                                                      \
    (x) = p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;                                                       \
    p += 4;                                                                                                           \
  } while (0)
    if (size < 8 || memcmp(buf, "YMI1", 4))
      goto done;
    YF_U32(v);
    if (v != YASC_YMI_VERSION)
      goto done;
    YF_U32(n); /* compiler id */
    if ((size_t)(end - p) < n || n != strlen(id) || memcmp(p, id, n))
      goto done;
    p += n;
    YF_U32(n); /* module name */
    if ((size_t)(end - p) < n || n != strlen(name) || memcmp(p, name, n))
      goto done;
    p += n;
    YF_U32(n); /* source file */
    if ((size_t)(end - p) < n)
      goto done;
    p += n;
    for (k = 0; k < YASC_STAMP_WORDS; k++)
    {
      YF_U32(v);
      if (v != st.w[k])
        goto done;
    }
    YF_U32(v); /* holds the C text: only a header written needs it */
    if (s1->module_header_dir && !s1->syntax_only && !v)
      goto done;
    fresh = 1;
#undef YF_U32
  }
done:
  tcc_free(buf);
  return fresh;
}

/* Module NAME's interface is to be built from SRC first (tcc.c); the caller
   frees what it holds and stops the compile (tcc_compile_stop) */
static void yasc_need_build(TCCState *s1, const char *name, const char *src)
{
  char by[1100];
  BufferedFile *bf = file;

  while (bf && bf->prev && !bf->true_filename[0])
    bf = bf->prev;
  snprintf(by, sizeof by, "%s:%d", bf ? bf->filename : "?", bf ? bf->line_num : 0);
  tcc_free(s1->yasc_need_module);
  tcc_free(s1->yasc_need_src);
  tcc_free(s1->yasc_need_by);
  s1->yasc_need_module = tcc_strdup(name);
  s1->yasc_need_src = tcc_strdup(src);
  s1->yasc_need_by = tcc_strdup(by);
}

/* Before reading module NAME's interface PATH (NULL: none found): build it
   when its source is at hand and says it is missing or out of date */
static void yasc_ensure_interface(TCCState *s1, const char *name, const char *path)
{
  char *src = yasc_module_source(s1, name);
  if (src && !yasc_ymi_fresh(s1, path, name, src))
  {
    yasc_need_build(s1, name, src);
    tcc_free(src);
    tcc_compile_stop(s1, 1);
  }
  tcc_free(src);
}

/* `#include <a/b.h>` (or <private/a/__b.h>) found no file: module a.b's C
   header, not written yet?  In a yasc unit the header would only say
   `#pragma yasc import a.b`, so that is what happens (after building the
   interface if it is missing); a regular-C unit needs the header itself, which
   building the module with -fmodule-header= writes.  Returns 1 when the
   #include is done, 0 when it is an ordinary missing header. */
int yasc_header_module(TCCState *s1, const char *header, int angle)
{
  size_t len = strlen(header);
  const char *h = header, *last;
  char *name, *q, *src, *path;
  int priv = 0, fresh;

  (void)angle;
  if (len < 3 || strcmp(header + len - 2, ".h") || !yasc_build_allowed(s1))
    return 0;
  if (!strncmp(h, "private/", 8))
    h += 8, priv = 1;
  last = strrchr(h, '/');
  last = last ? last + 1 : h;
  /* a private module's header is __b.h */
  if (priv && strncmp(last, "__", 2))
    return 0;
  name = tcc_malloc(len + 1);
  for (q = name; h < header + len - 2; h++)
  {
    if (priv && h == last)
      h += 2;
    *q++ = *h == '/' ? '.' : *h;
  }
  *q = 0;
  src = yasc_module_source(s1, name);
  if (!src)
  {
    tcc_free(name);
    return 0;
  }
  /* regular C needs the header itself, which only -fmodule-header= writes */
  if (!define_find(tok_alloc("__YASC__", 8)->tok) && !s1->module_header_dir)
    tcc_error("include file '%s' not found: it is the C header of module '%s' (%s), which is written by a compile "
              "with -fmodule-header=DIR (and found with -I DIR)",
              header, name, src);
  path = yasc_ymi_find(s1, name);
  fresh = yasc_ymi_fresh(s1, path, name, src);
  tcc_free(path);
  if (!fresh)
  {
    yasc_need_build(s1, name, src);
    tcc_free(src);
    tcc_free(name);
    tcc_compile_stop(s1, 1);
  }
  tcc_free(src);
  /* regular C: the build wrote the header where -fmodule-header= says, and
     the include path does not reach it (an error, as any missing header) */
  if (!define_find(tok_alloc("__YASC__", 8)->tok))
  {
    tcc_free(name);
    return 0;
  }
  pp_yasc_import_inject(s1, name, s1->include_stack_ptr == s1->include_stack ? file->line_num - 1 : 0);
  tcc_free(name);
  return 1;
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
    case TOK_CCHAR16:
    case TOK_CINT_I:
    case TOK_CUINT_I:
    case TOK_LINENUM:
    case TOK_PACK_REPLAY:
    {
      uint32_t v = yr_u32(r);
      cv.i = (w == TOK_CUINT || w == TOK_CULONG) ? (uint64_t)v : (uint64_t)(int64_t)(int32_t)v;
      break;
    }
    case TOK_CFLOAT:
    case TOK_CFLOAT_I:
    case TOK_CHALF:
    case TOK_CBF16:
      cv.tab[0] = yr_u32(r);
      break;
#if LONG_SIZE == 8
    case TOK_CLONG:
    case TOK_CULONG:
#endif
    case TOK_CLLONG:
    case TOK_CULLONG:
    case TOK_CLLONG_I:
    case TOK_CULLONG_I:
    case TOK_CBITINT:
    case TOK_CUBITINT:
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
    case TOK_STR16:
    case TOK_STR32:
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
  /* a private block's re-export: its header goes in the internal C header */
  if (reexport && yasc_export_block == YASC_LVL_PRIVATE)
  {
    for (i = 0; i < nb_yasc_priv_reexports && strcmp(yasc_priv_reexports[i], name); i++)
      ;
    if (i == nb_yasc_priv_reexports)
      dynarray_add(&yasc_priv_reexports, &nb_yasc_priv_reexports, tcc_strdup(name));
  }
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

/* The imports being loaded right now, in nesting order: every module marked 'L'
   with the note that says how it was asked for. An import cycle is reported as
   this whole chain ("'a' imports 'b', 'b' imports 'a'"), not as one edge: a
   cycle of three or four modules gives no place to break it otherwise, and the
   notes say which edges are only there because a C header pulls another module
   in - the ones a build can drop without changing what the modules ask for. */
typedef struct
{
  char *name;
  char *note; /* how it was asked for: "" for a module's or this unit's plain
                 import, the pragma's note when a C header asked for it */
} YascChain;

static YascChain **yasc_chain;
static int nb_yasc_chain;

/* VIA: NULL for this unit's own `import`, "" for a module's C header (its
   pragma), a module name for an interface dependency. */
static void yasc_chain_push(const char *name, const char *via)
{
  YascChain *e = tcc_mallocz(sizeof **yasc_chain);
  char note[512];

  e->name = tcc_strdup(name);
  if (via && !via[0])
    e->note = tcc_strdup(yasc_pragma_note(note, sizeof note));
  else
    e->note = tcc_strdup("");
  dynarray_add(&yasc_chain, &nb_yasc_chain, e);
}

static void yasc_chain_pop(void)
{
  YascChain *e;

  if (nb_yasc_chain <= 0)
    return;
  e = yasc_chain[--nb_yasc_chain];
  tcc_free(e->name);
  tcc_free(e->note);
  tcc_free(e);
}

/* "'a' imports 'b', 'b' imports 'a'": every edge of the import cycle that ends
 * at NAME. The chain holds the imports still being loaded; the cycle starts
 * where NAME already sits in it, or at NAME itself when NAME is the module
 * being compiled (its unit never appears in its own chain). VIA says how the
 * closing edge, the one just detected, was asked for: like yasc_import's VIA. */
static char *yasc_cycle_text(const char *name, const char *via)
{
  int i, k = -1, first, last, total = 1;
  char *buf, *p;
  char close_note[512];

  for (i = 0; i < nb_yasc_chain; i++)
    if (!strcmp(yasc_chain[i]->name, name))
    {
      k = i;
      break;
    }
  first = k < 0 ? -1 : k;
  last = nb_yasc_chain - 1;
  for (i = first; i <= last; i++)
  {
    const char *from = i < 0 ? name : yasc_chain[i]->name;
    const char *to = i < last ? yasc_chain[i + 1]->name : name;
    const char *nt = i < last ? yasc_chain[i + 1]->note
                              : (via && !via[0] ? yasc_pragma_note(close_note, sizeof close_note) : "");
    total += strlen(from) + strlen(to) + strlen(nt) + 32;
  }
  buf = tcc_malloc(total);
  p = buf;
  for (i = first; i <= last; i++)
  {
    const char *from = i < 0 ? name : yasc_chain[i]->name;
    const char *to = i < last ? yasc_chain[i + 1]->name : name;
    const char *nt = i < last ? yasc_chain[i + 1]->note
                              : (via && !via[0] ? yasc_pragma_note(close_note, sizeof close_note) : "");
    p += snprintf(p, total - (p - buf), "%s'%s' imports '%s'%s", i == first ? "" : ", ", from, to, nt);
  }
  return buf;
}

/* the constexpr names scanned since yasc_cx_pending held FROM of them are M's */
static __attribute__((noinline)) void yasc_cx_take(YascLoaded *m, int from)
{
  const int n = yasc_cx_pending.n - from;
  if (n)
  {
    m->cx = tcc_realloc(m->cx, (m->nb_cx + n) * sizeof(int));
    memcpy(m->cx + m->nb_cx, yasc_cx_pending.v + from, n * sizeof(int));
    m->nb_cx += n;
  }
  yasc_cx_pending.n = from;
  if (!from)
  {
    tcc_free(yasc_cx_pending.v);
    yasc_cx_pending.v = NULL;
  }
}

/* Load module NAME's interface.  VIA: the module whose interface depends on
   it, "" for `#pragma yasc import` (a module's C header), NULL for the unit's
   own `import`. */
/* M was loaded for a "~" import (its names only) and is imported now: its
   c_header macros, as its first import would have given them */
static void yasc_replay_c_header(TCCState *s1, YascLoaded *m)
{
  CString text;
  int saved_tok;
  CValue saved_tokc;
  m->quiet = 0;
  yasc_cx_scan(m->c_header);
  cstr_new(&text);
  cstr_cat(&text, "#pragma tcc c_begin\n", -1);
  cstr_cat(&text, m->c_header, -1);
  cstr_cat(&text, "\n#pragma tcc c_end\n__yasc_import_end\n", -1);
  saved_tok = tok;
  saved_tokc = tokc;
  if (s1->include_stack_ptr >= s1->include_stack + INCLUDE_STACK_SIZE)
    tcc_error("imports nested too deep");
  file->line_num++;
  *s1->include_stack_ptr++ = file;
  tcc_open_bf(s1, m->name, text.size);
  memcpy(file->buffer, text.data, text.size);
  cstr_free(&text);
  yasc_import_depth++;
  next();
  decl(VT_CONST);
  yasc_import_depth--;
  tcc_close();
  s1->include_stack_ptr--;
  file->line_num--;
  tok = saved_tok;
  tokc = saved_tokc;
  yasc_cx_take(m, 0);
}

/* M, loaded quietly, is imported for real: its c_header text is due, and
   first that of the modules it imports, which came in just as quietly */
static void yasc_replay_quiet(TCCState *s1, YascLoaded *m)
{
  if (!m || !m->quiet)
    return;
  m->quiet = 0;
  for (int i = 0; i < m->nb_imports; i++)
    if (m->imports[i][0] != '~')
      yasc_replay_quiet(s1, yasc_loaded_find(m->imports[i] + (m->imports[i][0] == '+')));
  if (m->c_header[0])
    yasc_replay_c_header(s1, m);
}

/* M, loaded quietly, met again through its own C header: the header just gave
   the c_header text, so only the constexpr names in it are still to be taken */
static __attribute__((noinline)) void yasc_own_header_read(YascLoaded *m)
{
  const int from = yasc_cx_pending.n;
  m->quiet = 0;
  yasc_cx_scan(m->c_header);
  yasc_cx_take(m, from);
}

/* One import's own memory while it reads its interface (see yasc_hold) */
typedef struct YascImportFrame
{
  char *path, *src, *dep;
  unsigned char *buf;
  CString text;
  char **includes, **imports;
  int nb_includes, nb_imports;
  YascLoaded **reexp;
  int nb_reexp;
  const char *name;
  int pushed, done;
} YascImportFrame;

static void yasc_import_frame_drop(void *p)
{
  YascImportFrame *fr = p;
  if (fr->pushed && !fr->done)
  {
    yasc_chain_pop();
    if (fr->name)
      yasc_import_mark(fr->name, 0);
  }
  tcc_free(fr->path);
  tcc_free(fr->src);
  tcc_free(fr->dep);
  tcc_free(fr->buf);
  cstr_free(&fr->text);
  dynarray_reset(&fr->includes, &fr->nb_includes);
  dynarray_reset(&fr->imports, &fr->nb_imports);
  tcc_free(fr->reexp);
  tcc_free(fr);
}

static YascLoaded *yasc_import(TCCState *s1, const char *name, const char *via)
{
  char id[128], *mod, *got_id, note[512];
  YascImportFrame *fr;
  int reexp_edge = yasc_import_reexp_edge;
  char **c_includes = NULL, *c_header, *c_text, *c_text_priv;
  int *c_header_end = NULL, nb_c_header;
  char **piece_names = NULL, **piece_names_priv = NULL;
  int *piece_end = NULL, *piece_end_priv = NULL, nb_pieces = 0, nb_pieces_priv = 0, j;
  int **reexp_only = NULL, *nb_reexp_only = NULL;
  char *notice = NULL;
  int nb_c_includes = 0, is_private = 0, has_private = 0;
  size_t size;
  YRead r;
  uint32_t i, n, nb_ids;
  int *ids, saved_tok;
  YascLoaded *loaded;
  size_t name_len;
  CValue saved_tokc;
  CString blocks;
  TokenString *body;

  yasc_import_reexp_edge = 0;
  /* the interface carries the imports of the export section only: record even
     when the module is already loaded */
  if (!via && s1->yasc_module && !yasc_section_closed && yasc_import_state(name) == 'D')
    yasc_module_import_add(name, 0);
  switch (yasc_import_state(name))
  {
  case 'D':
  {
    YascLoaded *m = yasc_loaded_find(name);
    if (m && m->quiet && via && !via[0])
      yasc_own_header_read(m);
    else if (m && !yasc_import_quiet)
      yasc_replay_quiet(s1, m);
    return m;
  }
  case 'L':
    tcc_error("modules import each other: %s ('%s' is still being imported): no module of this cycle can be compiled first; break one of these imports",
              yasc_cycle_text(name, via), name);
  }
  if (s1->yasc_module && !strcmp(name, s1->yasc_module) && via && yasc_section_closed)
  {
    /* The bodies' import of a module whose interface imports this one back
       (or its C header, `#pragma yasc import`): its declarations name this
       module's exports as NAME.x, and all of them are declared by now -- the
       export section is over.  NAME.x reads as this unit's own x. */
    yasc_self_ns = 1;
    if (!yasc_self_loaded)
    {
      yasc_self_loaded = tcc_mallocz(sizeof *yasc_self_loaded);
      yasc_self_loaded->name = tcc_strdup(name);
    }
    return yasc_self_loaded;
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
      tcc_error("modules import each other: %s ('%s' is the module being compiled): no module of this cycle can be compiled first; break one of these imports",
                yasc_cycle_text(name, via), name);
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
  /* the interface carries the imports of the export section only: those after
     it are for the bodies, which importers never read */
  if (!via && s1->yasc_module && !yasc_section_closed)
    yasc_module_import_add(name, 0);
  fr = tcc_mallocz(sizeof *fr);
  yasc_hold(fr, yasc_import_frame_drop);
  fr->path = yasc_ymi_find(s1, name);
  yasc_ensure_interface(s1, name, fr->path);
  yasc_import_mark(name, 'L');
  yasc_chain_push(name, via);
  fr->name = name;
  fr->pushed = 1;

  if (!fr->path)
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
  fr->buf = yasc_read_file(fr->path, &size);
  if (!fr->buf)
    tcc_error("cannot read the module interface '%s'", fr->path);
  if (s1->gen_deps)
    dynarray_add(&s1->target_deps, &s1->nb_target_deps, tcc_strdup(fr->path));
  r.p = fr->buf;
  r.end = fr->buf + size;
  r.path = fr->path;

  if (size < 8 || memcmp(fr->buf, "YMI1", 4))
    yr_bad(&r);
  r.p += 4;
  if (yr_u32(&r) != YASC_YMI_VERSION)
    tcc_error("'%s' has another interface format version: rebuild module '%s'", fr->path, name);
  yasc_ymi_compiler_id(id, sizeof id);
  got_id = yr_strdup(&r);
  if (strcmp(got_id, id))
    tcc_error("'%s' was built by another compiler or for another ABI (%s, here %s): rebuild module '%s'", fr->path,
              got_id, id, name);
  tcc_free(got_id);
  mod = yr_strdup(&r);
  if (strcmp(mod, name))
    tcc_error("'%s' is the interface of module '%s', not '%s'", fr->path, mod, name);
  tcc_free(mod);
  fr->src = yr_strdup(&r);
  for (i = 0; i < YASC_STAMP_WORDS + 1; i++) /* the source stamp, has-C-text */
    yr_u32(&r);

  /* the headers, as #include lines, then its c_header text and the end
     marker */
  cstr_new(&fr->text);
  n = yr_u32(&r);
  for (i = 0; i < n; i++)
  {
    char *h = yr_strdup(&r);
    if (h[0] == '<')
      cstr_printf(&fr->text, "#include %s\n", h);
    else
      cstr_printf(&fr->text, "#include \"%s\"\n", h);
    dynarray_add(&fr->includes, &fr->nb_includes, h);
  }

  /* the modules it imports come first; "+NAME": it re-exports NAME */
  n = yr_u32(&r);
  for (i = 0; i < n; i++)
  {
    char *dep = yr_strdup(&r);
    const int re = dep[0] == '+', quiet = dep[0] == '~';
    YascLoaded *d;
    const char *saved_header = yasc_pragma_header;
    yasc_import_reexp_edge = re;
    yasc_import_quiet += quiet;
    fr->dep = dep;
    d = yasc_import(s1, dep + re + quiet, name);
    fr->dep = NULL;
    yasc_import_quiet -= quiet;
    yasc_pragma_header = saved_header;
    if (re)
      dynarray_add(&fr->reexp, &fr->nb_reexp, d);
    dynarray_add(&fr->imports, &fr->nb_imports, dep);
  }
  /* the ones re-exported by a name list */
  reexp_only = fr->nb_reexp ? tcc_mallocz(fr->nb_reexp * sizeof(int *)) : NULL;
  nb_reexp_only = fr->nb_reexp ? tcc_mallocz(fr->nb_reexp * sizeof(int)) : NULL;
  n = yr_u32(&r);
  for (i = 0; i < n; i++)
  {
    char *mod = yr_strdup(&r), *list = yr_strdup(&r), *w, *e;
    int k;
    for (k = 0; k < fr->nb_reexp && strcmp(fr->reexp[k]->name, mod); k++)
      ;
    for (w = list; k < fr->nb_reexp && *w; w = *e ? e + 1 : e)
    {
      e = strchr(w, ',');
      if (!e)
        e = w + strlen(w);
      reexp_only[k] = tcc_realloc(reexp_only[k], (nb_reexp_only[k] + 1) * sizeof(int));
      reexp_only[k][nb_reexp_only[k]++] = tok_alloc(w, e - w)->tok;
    }
    tcc_free(mod);
    tcc_free(list);
  }

  /* its `#pragma yasc c_header` blocks: regular C, read as a header is (its
     macros are the importer's from here on).  Each block is numbered back to
     the line it starts on in the module's file: an error in that text says
     that line, not our buffer's. */
  n = yr_u32(&r);
  cstr_new(&blocks);
  {
    /* through its own C header (`#pragma yasc import`), whose text holds
       the blocks already: again, a function in one would be defined twice */
    int opened = 0;
    for (i = 0; i < n; i++)
    {
      uint32_t at = yr_u32(&r);
      char *block = yr_strdup(&r);
      cstr_cat(&blocks, block, -1);
      c_header_end = tcc_realloc(c_header_end, (i + 1) * sizeof(int));
      c_header_end[i] = blocks.size;
      if (yasc_import_quiet && !(via && !via[0]))
      {
        tcc_free(block);
        continue;
      }
      yasc_cx_scan(block); /* its constexprs: `M.NAME` reads their macros */
      if (via && !via[0])
      {
        tcc_free(block);
        continue;
      }
      if (!opened++)
        cstr_cat(&fr->text, "#pragma tcc c_begin\n", -1);
      if (fr->src[0])
        cstr_printf(&fr->text, "#line %u \"%s\"\n", at, fr->src);
      cstr_cat(&fr->text, block, -1);
      tcc_free(block);
    }
    if (opened)
    {
      /* this module's C header, included later, leaves the blocks out */
      cstr_cat(&fr->text, "\n#pragma tcc c_end\n#define ", -1);
      yasc_blocks_guard(&fr->text, name);
      cstr_ccat(&fr->text, '\n');
    }
  }
  nb_c_header = n;
  c_header = tcc_mallocz(blocks.size + 1); /* CString data has no NUL of its own */
  if (blocks.size)
    memcpy(c_header, blocks.data, blocks.size);
  cstr_free(&blocks);
  cstr_cat(&fr->text, "__yasc_import_end\n", -1);
  c_text = c_text_priv = NULL;
  if (yr_u32(&r))
  {
    c_text = yr_strdup(&r);
    c_text_priv = yr_strdup(&r);
    for (j = 0; j < 2; j++)
    {
      char ***pn = j ? &piece_names_priv : &piece_names;
      int **pe = j ? &piece_end_priv : &piece_end, *np = j ? &nb_pieces_priv : &nb_pieces;
      *np = yr_u32(&r);
      *pn = *np ? tcc_mallocz(*np * sizeof(char *)) : NULL;
      *pe = *np ? tcc_mallocz(*np * sizeof(int)) : NULL;
      for (i = 0; i < *np; i++)
      {
        (*pn)[i] = yr_strdup(&r);
        (*pe)[i] = yr_u32(&r);
      }
    }
    n = yr_u32(&r);
    for (i = 0; i < n; i++)
      dynarray_add(&c_includes, &nb_c_includes, yr_strdup(&r));
    notice = yr_strdup(&r);
  }
  is_private = yr_u32(&r);
  has_private = yr_u32(&r);

  nb_ids = yr_u32(&r);
  if ((size_t)(r.end - r.p) / 4 < nb_ids)
    yr_bad(&r);
  ids = tcc_malloc((nb_ids ? nb_ids : 1) * sizeof(int));
  loaded = tcc_mallocz(sizeof *loaded);
  loaded->name = tcc_strdup(name);
  loaded->reexp = fr->reexp;
  loaded->nb_reexp = fr->nb_reexp;
  loaded->includes = fr->includes;
  loaded->nb_includes = fr->nb_includes;
  loaded->imports = fr->imports;
  loaded->nb_imports = fr->nb_imports;
  fr->reexp = NULL;
  fr->includes = fr->imports = NULL;
  fr->nb_includes = fr->nb_imports = 0;
  loaded->c_header = c_header;
  loaded->c_header_end = c_header_end;
  loaded->nb_c_header = nb_c_header;
  loaded->c_text = c_text;
  loaded->c_includes = c_includes;
  loaded->nb_c_includes = nb_c_includes;
  loaded->is_private = is_private;
  loaded->has_private = has_private;
  loaded->c_text_priv = c_text_priv;
  loaded->piece_names = piece_names;
  loaded->piece_end = piece_end;
  loaded->nb_pieces = nb_pieces;
  loaded->piece_names_priv = piece_names_priv;
  loaded->piece_end_priv = piece_end_priv;
  loaded->nb_pieces_priv = nb_pieces_priv;
  loaded->reexp_only = reexp_only;
  loaded->notice = notice;
  loaded->quiet = yasc_import_quiet && !(via && !via[0]);
  loaded->nb_reexp_only = nb_reexp_only;
  loaded->cx = yasc_cx_pending.v;
  loaded->nb_cx = yasc_cx_pending.n;
  yasc_cx_pending.v = NULL;
  yasc_cx_pending.n = 0;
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
  tcc_free(fr->buf);
  fr->buf = NULL;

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
  tcc_yasc_mark_file(s1, fr->src[0] ? fr->src : fr->path);
  tcc_open_bf(s1, fr->src[0] ? fr->src : fr->path, fr->text.size);
  file->sys = yasc_ymi_sys(s1, fr->path);
  memcpy(file->buffer, fr->text.data, fr->text.size);
  cstr_free(&fr->text);
  cstr_new(&fr->text);
  tcc_free(fr->src);
  fr->src = NULL;
  yasc_import_depth++;
  {
    int saved_pack[2 + PACK_STACK_SIZE];
    pp_pack_enter(s1, NULL, saved_pack);
    next();
    decl(VT_CONST); /* the headers, up to __yasc_import_end */
    begin_macro(body, 1);
    next();
    decl(VT_CONST); /* the interface, up to TOK_EOF */
    end_macro();
    pp_pack_leave(s1, saved_pack);
  }
  yasc_import_depth--;
  tcc_close();
  s1->include_stack_ptr--;
  file->line_num--;
  tok = saved_tok;
  tokc = saved_tokc;
  yasc_import_mark(name, 'D');
  yasc_chain_pop();
  fr->done = 1;
  yasc_unhold(fr);
  yasc_import_frame_drop(fr);
  return loaded;
}

/* ------------------------------------------------------------------------- */
/* -fmodule-deps: what a file is and what it imports, without compiling it */

/* Print `module NAME`, `import NAME` and `header-import NAME` lines for the
 * file: one for each such declaration of the main file at file scope, after #if
 * and macro expansion (the file is preprocessed, nothing is parsed or imported,
 * so no interface needs to exist yet).  `header-import` is the import a module's
 * own C header asks for (`#pragma yasc import M`): a dependency, not an edge of
 * this file's will.  With several input files, a `file PATH` line comes first.
 * A build orders its compiles by the `module`/`import` lines and adds the
 * `header-import` ones as dependencies: a module before the files that import it. */
ST_FUNC void yasc_module_scan(TCCState *s1)
{
  FILE *out = s1->ppfp ? s1->ppfp : stdout;
  const int saved_output_type = s1->output_type;
  int level = 0, at_start = 1;
  /* the level inside `export [public|private] { ... }` (1) while the scan is
     in it, else 0: its imports are imports too (re-exports) */
  int export_level = 0;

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
    int t = tok;
    /* `export { ... }`: its imports re-export, and are imports for the build */
    if (at_start && level == 0 && s1->yasc && yasc_in_main_file() && t == TOK_export)
    {
      next();
      if (yasc_is_word(tok, "public") || yasc_is_word(tok, "private"))
        next();
      if (tok == '{')
      {
        level = export_level = 1;
        next();
        continue; /* at_start stays: the block starts with a declaration */
      }
      at_start = 0;
      continue;
    }
    /* `#pragma yasc import M` in an #include'd module header: the same import,
     * but written by that module's own C header, not asked for by this file.
     * A build must still read M's interface before this object, yet it is not
     * what makes the pair of files a cycle: M does not import this module back
     * because of that line.  Hence a different keyword, so a build can order by
     * the `import` lines and treat these as dependencies only. */
    if (t == TOK___yasc_pragma_import)
    {
      next();
      if (tok == TOK_STR)
        fprintf(out, "header-import %s\n", (char *)tokc.str.data);
      next();
      continue;
    }
    if (at_start && (level == 0 || (level == export_level && t == TOK_import)) && s1->yasc &&
        yasc_in_main_file() && (t == TOK_module || t == TOK_import))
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
      else if (t == TOK_import && tok == ':')
      {
        /* `import NAME: x, y;`: this file still imports the whole module,
           the list only says which of its names are plain here */
        for (;;)
        {
          next();
          if (tok < TOK_UIDENT)
            break;
          next();
          if (tok == ',')
            continue;
          break;
        }
      }
      /* `module NAME export { ... }` declares the module too */
      if (tok == ';' || (t == TOK_module && tok == TOK_export))
        fprintf(out, "%s %s\n", t == TOK_module ? "module" : "import", name);
      tcc_free(name);
      at_start = 0;
      if (t == TOK_module && tok == TOK_export)
      {
        next();
        if (yasc_is_word(tok, "public") || yasc_is_word(tok, "private"))
          next();
        if (tok == '{')
        {
          level = export_level = 1;
          at_start = 1;
          next();
        }
      }
      continue;
    }
    at_start = 0;
    if (t == '{' || t == '(' || t == '[')
      level++;
    else if (t == '}' || t == ')' || t == ']')
    {
      if (--level == 0 && t == '}')
      {
        at_start = 1;
        export_level = 0; /* the export block (or a body) closed */
      }
      else if (export_level && level == export_level && t == '}')
        at_start = 1; /* a struct or inline body inside the block */
    }
    else if (t == ';' && (level == 0 || level == export_level))
      at_start = 1;
    next();
  }
  s1->output_type = saved_output_type;
}
