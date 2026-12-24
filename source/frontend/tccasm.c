/*
 *  GAS like assembler for TCC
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

#define USING_GLOBALS
#include "tcc.h"
#ifdef CONFIG_TCC_ASM

#include <stdlib.h>

static Section *last_text_section; /* to handle .previous asm directive */

/* .pushsection/.popsection: the stack of sections the pushes left, newest
 * first. `.popsection` returns to the section saved by the latest push,
 * whatever section is current now, and restores the .previous target saved
 * with it, so the saved values cannot live in `Section.prev`: a `.section`
 * between a push and its pop leaves them in a section the pop does not read,
 * and pushing the same section twice overwrites its own.  See
 * docs/bugs/asm-popsection-wrong-section-prev-pointer-not-stack.md. */
typedef struct PushedSection
{
  Section *sec;               /* the section that was current when the push ran */
  Section *last;              /* last_text_section at the push, restored with it */
  struct PushedSection *next; /* the push before this one */
} PushedSection;

static PushedSection *pushed_sections;

static int asmgoto_n;
static int asmgoto_check_n; /* the check-only parses' asm goto labels */

/* Assembler macro support */
#define ASM_MACRO_MAX_ARGS 16
typedef struct AsmMacro
{
  int name;                        /* token for macro name */
  int nb_args;                     /* number of arguments */
  int args[ASM_MACRO_MAX_ARGS];    /* argument tokens */
  TokenString *defs[ASM_MACRO_MAX_ARGS]; /* the parameter's default value tokens
                                              (`b=2`), NULL when it has none */
  unsigned char req[ASM_MACRO_MAX_ARGS]; /* the parameter is `:req`: a call must
                                             give it; an omitted one is empty */
  unsigned char vararg[ASM_MACRO_MAX_ARGS]; /* the parameter is `:vararg`: as
                                             the last parameter, a call gives it
                                             every remaining argument, commas
                                             included */
  TokenString *body;               /* macro body tokens */
  struct AsmMacro *next;
} AsmMacro;

static AsmMacro *asm_macros = NULL;
static AsmMacro *asm_macro_open; /* the .macro being read: in the list once its .endm is */

/* GAS's macro invocation counter, the number \@ expands to: the number of
 * macro expansions executed so far in this assembler state (the first one
 * expands as 0).  It lives with the macro list: both last until
 * tcc_asm_cleanup. */
static unsigned asm_macro_count;

/* An assignment whose expression names a symbol that is not defined yet
   (`.set a, b` or `a = b` with `b` defined later).  It cannot be evaluated
   where it is written: GAS resolves it once the assembly is complete, so `a`
   follows `b`'s final value.  Keep the assignment until the end of the
   compilation unit -- `b` may be defined after the asm unit that wrote the
   assignment -- and resolve it there, before tccelf_end_file reads the
   symbols; see asm_resolve_pending_sets and
   docs/bugs/asm-set-to-later-label-evaluates-to-zero.md.
   The symbols are named by their token: a later definition of the same name
   may push a new Sym, and the assignment must follow it. */
typedef struct PendingSet
{
  int alias, target;  /* the symbol being assigned, the one the expression names */
  long addend;        /* the expression's constant part */
  unsigned char done; /* another definition of the alias took it already */
  struct PendingSet *next;
} PendingSet;

static PendingSet *pending_sets = NULL;

static void pending_sets_cancel(int alias)
{
  PendingSet *p;

  for (p = pending_sets; p; p = p->next)
    if (p->alias == alias)
      p->done = 1; /* a newer assignment of the same symbol wins */
}

static void pending_set_add(Sym *alias, Sym *target, long addend)
{
  PendingSet *p = tcc_mallocz(sizeof(PendingSet));

  pending_sets_cancel(alias->v);
  p->alias = alias->v;
  p->target = target->v;
  p->addend = addend;
  p->next = pending_sets;
  pending_sets = p;
}

static void pending_sets_free(void)
{
  PendingSet *p, *next;

  for (p = pending_sets; p; p = next)
  {
    next = p->next;
    tcc_free(p);
  }
  pending_sets = NULL;
}

/* Give every pending assignment the value its target has now.  An alias may
   name another alias, so repeat until nothing more resolves.  Called at the
   end of every assembly unit and once more at the end of the file
   (tcc_asm_end_file): a target may be defined after the unit that wrote the
   assignment -- a C global later in the file, a label in a later asm unit --
   so the assignments are kept until the file end, when `final` is set.  Only
   then may one that is still unresolved be given its last value:
   - a target with an ELF entry but no value is resolved at link time (a C
     global in another object, a linker-script symbol such as _estack): the
     alias stays undefined, as it was before the pending assignments, so the
     link resolves it or fails loudly instead of silently making the alias
     the absolute value 0 (docs/bugs/asm-set-to-later-label-evaluates-to-zero.md,
     the reviewer's finding);
   - a target the file never saw keeps the absolute value the expression
     folded to, so nothing that linked before fails to link. */
static addr_t asm_sym_offset(const ElfSym *esym);

static void asm_resolve_pending_sets(int final)
{
  PendingSet *p;
  int progress = 1;

  while (progress)
  {
    progress = 0;
    for (p = pending_sets; p; p = p->next)
    {
      ElfSym *ae, *te;
      Sym *alias, *target;

      if (p->done)
        continue;
      alias = sym_find(p->alias);
      ae = elfsym(alias);
      if (!ae || (alias->type.t & VT_EXTERN) == 0)
      {
        p->done = 1; /* a real definition of the name took it: it wins */
        continue;
      }
      target = sym_find(p->target);
      te = elfsym(target);
      if (!te || te->st_shndx == SHN_UNDEF)
        continue;
      ae->st_shndx = te->st_shndx;
      /* A Thumb function symbol's st_value carries the interworking bit 0:
         offset arithmetic must measure from the symbol without it, as
         asm_sym_offset does elsewhere in label arithmetic.  A zero-addend
         alias keeps the raw value, copying the symbol's bit like
         `.set a, func` does. */
      if (p->addend != 0)
        ae->st_value = p->addend + asm_sym_offset(te);
      else
        ae->st_value = te->st_value;
      p->done = 1;
      progress = 1;
    }
  }

  if (!final)
    return; /* the file may still define the target: keep the assignment */

  for (p = pending_sets; p; p = p->next)
  {
    ElfSym *ae, *te;
    Sym *alias, *target;

    if (p->done)
      continue;
    alias = sym_find(p->alias);
    ae = elfsym(alias);
    if (!ae || (alias->type.t & VT_EXTERN) == 0)
      continue;
    target = sym_find(p->target);
    te = elfsym(target);
    if (te)
    {
      /* undefined but link-resolvable: keep the alias undefined with the
         addend, as the code before the pending assignments had it */
      ae->st_shndx = te->st_shndx;
      ae->st_value = p->addend;
    }
    else
    {
      ae->st_shndx = SHN_ABS;
      ae->st_value = p->addend;
    }
  }

  pending_sets_free();
}

/* `.long end - start` with a label defined later: the value is not known where
   the word is written.  The word is left zero and patched once both labels have
   a place, at the end of an assembly unit or of the file.  The symbols are kept
   as Sym pointers: a numeric local label's name is reused by its next
   definition. */
typedef struct LabelDiff
{
  Section *sec;
  unsigned long offset;
  int size;
  Sym *plus, *minus; /* plus may be NULL */
  uint64_t addend;
  char *filename;
  int line;
  struct LabelDiff *next;
} LabelDiff;

static LabelDiff *label_diffs;
/* the size of the data directive operand being read, the only place a
   difference may stay unresolved; 0 elsewhere */
static int asm_defer_diff;

static void label_diff_free(LabelDiff *d)
{
  tcc_free(d->filename);
  tcc_free(d);
}

static void label_diffs_free(void)
{
  while (label_diffs)
  {
    LabelDiff *d = label_diffs;
    label_diffs = d->next;
    label_diff_free(d);
  }
}

/* Write the zero placeholder of the operand E and remember it. */
static void asm_defer_label_diff(const ExprValue *e, int size)
{
  int i;

  if (e->pcrel)
    tcc_error("invalid operation with label");
  if (!nocode_wanted && !tcc_gen_machine_dry_run_is_active())
  {
    LabelDiff *d = tcc_mallocz(sizeof(LabelDiff));
    d->sec = cur_text_section;
    d->offset = ind;
    d->size = size;
    d->plus = e->sym;
    d->minus = e->minus;
    d->addend = e->v;
    /* an asm statement's text is a buffer of its own: name the C source */
    BufferedFile *at = file->prev && !strcmp(file->filename, ":asm:") ? file->prev : file;
    d->filename = tcc_strdup(at->filename);
    d->line = at->line_num;
    d->next = label_diffs;
    label_diffs = d;
    /* a symbol table entry is what marks the symbol as referenced */
    if (d->plus && !d->plus->c)
      put_extern_sym(d->plus, NULL, 0, 0);
    if (!d->minus->c)
      put_extern_sym(d->minus, NULL, 0, 0);
  }
  for (i = 0; i < size; i++)
    g(0);
}

static void asm_resolve_label_diffs(int final)
{
  LabelDiff **pp = &label_diffs, *d;

  while ((d = *pp) != NULL)
  {
    ElfSym *a = d->plus ? elfsym(d->plus) : NULL;
    ElfSym *b = elfsym(d->minus);
    int b_placed = b && b->st_shndx != SHN_UNDEF && b->st_shndx != SHN_COMMON;

    if (b_placed && (a ? a->st_shndx == b->st_shndx : !d->plus && b->st_shndx == SHN_ABS))
    {
      uint64_t v = d->addend + (a ? asm_sym_offset(a) : 0) - asm_sym_offset(b);
      int i;

      for (i = 0; i < d->size; i++)
        d->sec->data[d->offset + i] = i < 8 ? v >> (i * 8) : (v >> 63 ? 0xff : 0);
    }
    else if (!final)
    {
      pp = &d->next;
      continue;
    }
    else if (b_placed && d->plus && d->size == 4 && b->st_shndx == d->sec->sh_num)
    {
      /* the other label is external or in another section: PC-relative */
      Section *saved_section = cur_text_section;
      int saved_ind = ind, saved_nocode = nocode_wanted;
      ExprValue e;

      memset(&e, 0, sizeof(e));
      e.v = d->addend - asm_sym_offset(b);
      e.sym = d->plus;
      e.pcrel = 1;
      cur_text_section = d->sec;
      ind = d->offset;
      nocode_wanted = 0;
      gen_expr32(&e);
      cur_text_section = saved_section;
      ind = saved_ind;
      nocode_wanted = saved_nocode;
    }
    else
    {
      tcc_error("invalid operation with label: '%s' - '%s' at %s:%d is not a constant",
                d->plus ? get_tok_str(d->plus->v, NULL) : "0", get_tok_str(d->minus->v, NULL), d->filename, d->line);
    }
    *pp = d->next;
    label_diff_free(d);
  }
}

static AsmMacro *asm_macro_find(int name)
{
  AsmMacro *m;
  for (m = asm_macros; m; m = m->next)
  {
    if (m->name == name)
      return m;
  }
  return NULL;
}

/* A .macro body's string is kept as text and read at each expansion, so a bad
 * escape would be reported where the macro is used, or not at all.  Read one
 * that needs no argument now, at its own line. */
static void asm_macro_check_escapes(const AsmMacro *m, const char *s, int len)
{
  int i, k, may_fail = 0;

  if (*s != '"')
    return;
  for (i = 1; i + 1 < len; i++)
  {
    const char *after = s + i + 1;
    if (s[i] != '\\')
      continue;
    if (*after == '@' || *after == '(')
      return;
    for (k = 0; k < m->nb_args; k++)
    {
      const char *name = get_tok_str(m->args[k], NULL);
      if (!strncmp(after, name, strlen(name)))
        return;
    }
    if (*after == 'x' || *after == 'u' || *after == 'U')
      may_fail = 1;
    i++;
  }
  if (may_fail)
    tok_check_string_escapes(s, len);
}

static void asm_macro_free(AsmMacro *m)
{
  for (int i = 0; i < ASM_MACRO_MAX_ARGS; i++)
    if (m->defs[i])
      tok_str_free(m->defs[i]);
  if (m->body)
    tok_str_free(m->body);
  tcc_free(m);
}

/* a .macro an error cut short */
static void asm_macro_open_drop(void)
{
  if (asm_macro_open)
    asm_macro_free(asm_macro_open);
  asm_macro_open = NULL;
}

static void asm_macros_free(void)
{
  AsmMacro *m, *next;
  asm_macro_open_drop();
  for (m = asm_macros; m; m = next)
  {
    next = m->next;
    asm_macro_free(m);
  }
  asm_macros = NULL;
  asm_macro_count = 0;
}

ST_FUNC void tcc_asm_cleanup(void)
{
  asm_macros_free();
  pending_sets_free();
  label_diffs_free();
#ifdef TCC_TARGET_ARM
  tcc_asm_free_symbolic_immediates();
#endif
  /* an unbalanced .pushsection ends with the unit: its saved sections are
     Sections of this TCCState, which tcc_delete is about to free. */
  while (pushed_sections)
  {
    PushedSection *p = pushed_sections;
    pushed_sections = p->next;
    tcc_free(p);
  }
  /* .previous must not find a Section of the previous TCCState: tcc_delete
     has freed its section table, so the static would be dangling. */
  last_text_section = NULL;
}

/* End of the compilation unit (the whole file, C or asm): the last chance of
   a pending `.set` / `name = expr` assignment.  Its target may be defined
   after the asm unit that wrote it -- a C global later in the file, a label
   in a later asm unit -- so it is resolved here, before tccelf_end_file
   reads the symbols; whatever is still unresolved gets its last value (see
   asm_resolve_pending_sets). */
ST_FUNC void tcc_asm_end_file(void)
{
  asm_resolve_pending_sets(1);
  asm_resolve_label_diffs(1);
}

/* GAS reads a macro parameter reference as '\' followed by the parameter's
   name: the name is the identifier characters that follow the backslash. */
static int asm_macro_name_char(int c)
{
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/* The text one macro argument stands for, as GAS substitutes its text: the
   spelling of the tokens the call wrote for it (arg is that token string). */
static void asm_macro_arg_text(TokenString *arg, CString *out)
{
  const int *arg_ptr = tok_str_buf(arg);
  int t;
  CValue cv;

  for (;;)
  {
    tok_get(&t, &arg_ptr, &cv);
    if (t == TOK_EOF)
      break;
    if (t == TOK_LINENUM)
      continue;
    if (t == TOK_PPNUM || t == TOK_PPSTR)
    {
      cstr_cat(out, (const char *)cv.str.data, cv.str.size - 1);
    }
    else if (t == TOK_STR)
    {
      /* A string argument reaches here as TOK_STR: the call site lexes with
       * PARSE_FLAG_TOK_STR, so next() decoded it into its unquoted content
       * (size counting the NUL).  Inside the body's string, GAS substitutes
       * the argument's text without the surrounding quotes ("pre_\a" with
       * a="hello" gives "pre_hello"), so append the decoded text as-is --
       * not get_tok_str(), which re-quotes it. */
      cstr_cat(out, (const char *)cv.str.data, cv.str.size - 1);
    }
    else
    {
      const char *s = get_tok_str(t, &cv);
      if (s)
        cstr_cat(out, s, -1);
    }
  }
}

/* One string token of a macro body, held as its raw text (TOK_PPSTR): replace
   every \name that names an argument with that argument's text, as GAS does
   for the body text as a whole.  Stays a raw token: re-reading the expanded
   body through next() parses it into a string token, so the substitution comes
   before the string's escapes - "\val" with val=abc gives abc, not a vertical
   tab and "al".  A \name of no argument, and a bare argument name, are left
   as the text they are. */
static void asm_macro_subst_string(AsmMacro *m, TokenString *arg_strs[], TokenString *expanded, CValue *cv)
{
  const char *s = (const char *)cv->str.data;
  CString out;
  CValue ncv;
  int i;

  cstr_new_s(&out);
  for (i = 0; s[i] != '\0';)
  {
    int matched = 0;
    if (s[i] == '\\')
    {
      int j = i + 1, k;
      while (asm_macro_name_char(s[j]))
        j++;
      for (k = 0; k < m->nb_args; k++)
      {
        const char *name = get_tok_str(m->args[k], NULL);
        int nlen = name ? (int)strlen(name) : 0;
        if (nlen > 0 && nlen == j - (i + 1) && memcmp(name, s + i + 1, nlen) == 0)
        {
          asm_macro_arg_text(arg_strs[k], &out);
          i = j;
          matched = 1;
          break;
        }
      }
    }
    if (!matched)
      cstr_ccat(&out, s[i++]);
  }
  cstr_ccat(&out, '\0');

  ncv.str.size = out.size; /* the NUL counted, as a tokenizer PPSTR carries it */
  ncv.str.data = out.data;
  tok_str_add2(expanded, TOK_PPSTR, &ncv);
  cstr_free_s(&out);
}

/* A token whose text can join with a neighbouring word when GAS substitutes
 * an argument as text: a number or a user identifier.  Builtin keywords,
 * directives and instruction names (TOK_IDENT..TOK_IDENT+NB_BUILTIN_TOKS-1),
 * operators and strings separate the text on either side of a substitution. */
static int asm_macro_word_tok(int t)
{
  return t == TOK_PPNUM || (t >= TOK_IDENT + NB_BUILTIN_TOKS && t < tok_ident);
}

/* The spelling of a word token, appended to out (get_tok_str's buffer is
 * reused by the next call, so it is copied at once). */
static void asm_macro_word_spelling(int t, CValue *cv, CString *out)
{
  if (t == TOK_PPNUM)
    cstr_cat(out, (const char *)cv->str.data, cv->str.size - 1);
  else
  {
    const char *s = get_tok_str(t, NULL);
    if (s)
      cstr_cat(out, s, -1);
  }
}

static int asm_get_prefix_name(TCCState *s1, const char *prefix, unsigned int n)
{
  char buf[64];
  snprintf(buf, sizeof(buf), "%s%u", prefix, n);
  return tok_alloc_const(buf);
}

ST_FUNC int asm_get_local_label_name(TCCState *s1, unsigned int n)
{
  return asm_get_prefix_name(s1, "L..", n);
}

static int tcc_assemble_internal(TCCState *s1, int do_preprocess, int global);
static Sym *asm_new_label(TCCState *s1, int label, int is_local);
static Sym *asm_new_label1(TCCState *s1, int label, int is_local, int sh_num, int value);

/* If a C name has an _ prepended then only asm labels that start
   with _ are representable in C, by removing the first _.  ASM names
   without _ at the beginning don't correspond to C names, but we use
   the global C symbol table to track ASM names as well, so we need to
   transform those into ones that don't conflict with a C name,
   so prepend a '.' for them, but force the ELF asm name to be set.  */
static int asm2cname(int v, int *addeddot)
{
  const char *name;
  *addeddot = 0;
  if (!tcc_state->leading_underscore)
    return v;
  name = get_tok_str(v, NULL);
  if (!name)
    return v;
  if (name[0] == '_')
  {
    v = tok_alloc_const(name + 1);
  }
  else if (!strchr(name, '.'))
  {
    char newname[256];
    snprintf(newname, sizeof newname, ".%s", name);
    v = tok_alloc_const(newname);
    *addeddot = 1;
  }
  return v;
}

/* The file-scope C symbol whose asm label (`__asm__("name")` on its
 * declaration) is LABEL: the asm names that symbol, not a new one.  A static
 * one would otherwise get a second, undefined global of the same name. */
static Sym *asm_label_c_sym(int label)
{
  for (Sym *s = global_stack; s; s = s->prev)
    if (s->asm_label == label && !s->sym_scope && s->v >= TOK_IDENT && s->v < SYM_FIRST_ANOM && !IS_ASM_SYM(s) &&
        ((s->type.t & VT_BTYPE) == VT_FUNC || (s->r & VT_SYM)))
      return s;
  return NULL;
}

static Sym *asm_label_find(int v)
{
  Sym *sym;
  int addeddot, label = v;
  v = asm2cname(v, &addeddot);
  sym = sym_find(v);
  while (sym && sym->sym_scope && !(sym->type.t & VT_STATIC))
    sym = sym->prev_tok;
  if (!sym)
    sym = asm_label_c_sym(label);
  return sym;
}

static Sym *asm_label_push(int v)
{
  int addeddot, v2 = asm2cname(v, &addeddot);
  /* We always add VT_EXTERN, for sym definition that's tentative
     (for .set, removed for real defs), for mere references it's correct
     as is.  */
  Sym *sym = global_identifier_push(v2, VT_ASM | VT_EXTERN | VT_STATIC, 0);
  if (addeddot)
    sym->asm_label = v;
  return sym;
}

/* Return a symbol we can use inside the assembler, having name NAME.
   Symbols from asm and C source share a namespace.  If we generate
   an asm symbol it's also a (file-global) C symbol, but it's
   either not accessible by name (like "L.123"), or its type information
   is such that it's not usable without a proper C declaration.

   Sometimes we need symbols accessible by name from asm, which
   are anonymous in C, in this case CSYM can be used to transfer
   all information from that symbol to the (possibly newly created)
   asm symbol.  */
ST_FUNC Sym *get_asm_sym(int name, Sym *csym)
{
  Sym *sym = asm_label_find(name);
  if (!sym)
  {
    sym = asm_label_push(name);
    if (csym)
      sym->c = csym->c;
  }
  return sym;
}

static Sym *asm_section_sym(TCCState *s1, Section *sec)
{
  char buf[100];
  int label;
  Sym *sym;
  snprintf(buf, sizeof buf, "L.%s", sec->name);
  label = tok_alloc_const(buf);
  sym = asm_label_find(label);
  return sym ? sym : asm_new_label1(s1, label, 1, sec->sh_num, 0);
}

/* We do not use the C expression parser to handle symbols. Maybe the
   C expression parser could be tweaked to do so. */

static int asm_has_label(const ExprValue *pe)
{
  return pe->sym || pe->minus;
}

/* `$' begins a symbol name for GNU as (`.global $g`), except where an
 * instruction's operand takes it as the prefix of an immediate -- there the
 * target's parser has consumed it.  With TOK a `$' and a name behind it, read
 * both as one name. */
static void asm_join_dollar_name(void)
{
  char name[256];
  int n = 0;

  if (tok != '$')
    return;
  while (tok == '$' && n < 8)
    name[n++] = '$', next();
  if (tok < TOK_IDENT)
    expect("identifier");
  if (snprintf(name + n, sizeof name - n, "%s", get_tok_str(tok, NULL)) >= (int)sizeof name - n)
    tcc_error("symbol name too long");
  tok = tok_alloc_const(name);
}

/* next(), where a symbol name is due */
static void asm_next_name(void)
{
  next();
  asm_join_dollar_name();
}

static void asm_expr_unary(TCCState *s1, ExprValue *pe)
{
  Sym *sym;
  int op, label;
  uint64_t n;
  const char *p;

  pe->minus = NULL;
  asm_join_dollar_name();
  switch (tok)
  {
  case TOK_PPNUM:
    p = tokc.str.data;
    n = strtoull(p, (char **)&p, 0);
    if (*p == 'b' || *p == 'f')
    {
      /* backward or forward label */
      label = asm_get_local_label_name(s1, n);
      sym = asm_label_find(label);
      if (*p == 'b')
      {
        /* backward : find the last corresponding defined label */
        if (sym && (!sym->c || elfsym(sym)->st_shndx == SHN_UNDEF))
          sym = sym->prev_tok;
        if (!sym)
          tcc_error("local label '%d' not found backward", (int)n);
      }
      else
      {
        /* forward */
        if (!sym || (sym->c && elfsym(sym)->st_shndx != SHN_UNDEF))
        {
          /* if the last label is defined, then define a new one */
          sym = asm_label_push(label);
        }
      }
      pe->v = 0;
      pe->sym = sym;
      pe->pcrel = 0;
    }
    else if (*p == '\0')
    {
      pe->v = n;
      pe->sym = NULL;
      pe->pcrel = 0;
    }
    else
    {
      tcc_error("invalid number syntax");
    }
    next();
    break;
  case '=':
    /* GAS-style "=expr". Semantics are target-specific (e.g. ldr pseudo-op).
       At the expression level we treat it as a no-op unary operator. */
    next();
    asm_expr_unary(s1, pe);
    break;
  case '+':
    next();
    asm_expr_unary(s1, pe);
    break;
  case '-':
  case '~':
  case '!':
    op = tok;
    next();
    asm_expr_unary(s1, pe);
    if (asm_has_label(pe))
      tcc_error("invalid operation with label");
    if (op == '-')
      pe->v = -pe->v;
    else if (op == '~')
      pe->v = ~pe->v;
    else
      pe->v = !pe->v; /* GAS logical NOT: !0 == 1, !5 == 0 */
    break;
  case TOK_CCHAR:
  case TOK_LCHAR:
    pe->v = tokc.i;
    pe->sym = NULL;
    pe->pcrel = 0;
    next();
    break;
  case '(':
    next();
    asm_expr(s1, pe);
    skip(')');
    break;
  case '.':
    pe->v = ind;
    pe->sym = asm_section_sym(s1, cur_text_section);
    pe->pcrel = 0;
    next();
    break;
  default:
    if (tok >= TOK_IDENT)
    {
      ElfSym *esym;
      /* label case : if the label was not found, add one */
      sym = gfunc_regpair_asm_sym(get_asm_sym(tok, NULL), REGPAIR_ASM_ADDRESS);
      esym = elfsym(sym);
      if (esym && esym->st_shndx == SHN_ABS)
      {
        /* if absolute symbol, no need to put a symbol value.  Sign-extend:
           a negative `.set` constant is stored in the 32-bit st_value as
           its two's complement (e.g. -1 -> 0xffffffff), and ExprValue.v
           is 64-bit signed: zero-extending made `.if NEG < 0` false and
           `.quad NEG` emit 4294967295.  See
           docs/bugs/asm-expr-shn-abs-zero-extended.md. */
        pe->v = (int64_t)(int32_t)esym->st_value;
        pe->sym = NULL;
        pe->pcrel = 0;
      }
      else
      {
        pe->v = 0;
        pe->sym = sym;
        pe->pcrel = 0;
      }
      next();
    }
    else
    {
      tcc_error("bad expression syntax [%s]", get_tok_str(tok, &tokc));
    }
    break;
  }
}

/* A label's place in its section, for label arithmetic.  On ARM a Thumb
 * function symbol carries bit 0 in st_value (the interworking marker), but
 * GAS measures `. - func` and `end - func` from the label itself: counting
 * the bit made yasld's thunk template size 15 instead of 16. */
static addr_t asm_sym_offset(const ElfSym *esym)
{
#if defined(TCC_TARGET_ARM)
  if (ELFW(ST_TYPE)(esym->st_info) == STT_FUNC)
    return esym->st_value & TCC_CODE_ADDR_MASK;
#endif
  return esym->st_value;
}

static void asm_expr_prod(TCCState *s1, ExprValue *pe)
{
  int op;
  ExprValue e2;

  asm_expr_unary(s1, pe);
  for (;;)
  {
    op = tok;
    if (op != '*' && op != '/' && op != '%' && op != TOK_SHL && op != TOK_SAR)
      break;
    next();
    asm_expr_unary(s1, &e2);
    if (asm_has_label(pe) || asm_has_label(&e2))
      tcc_error("invalid operation with label");
    switch (op)
    {
    case '*':
      pe->v *= e2.v;
      break;
    case '/':
      if (e2.v == 0)
      {
      div_error:
        tcc_error("division by zero");
      }
      /* GAS evaluates / and % signed (truncating toward zero); v is
         uint64_t, so cast both operands.  INT64_MIN / -1 overflows
         signed division (UB in C); GAS wraps it to INT64_MIN. */
      if ((int64_t)pe->v == INT64_MIN && (int64_t)e2.v == -1)
        pe->v = (uint64_t)INT64_MIN;
      else
        pe->v = (uint64_t)((int64_t)pe->v / (int64_t)e2.v);
      break;
    case '%':
      if (e2.v == 0)
        goto div_error;
      /* Same signedness as '/'; INT64_MIN % -1 is 0. */
      if ((int64_t)pe->v == INT64_MIN && (int64_t)e2.v == -1)
        pe->v = 0;
      else
        pe->v = (uint64_t)((int64_t)pe->v % (int64_t)e2.v);
      break;
    case TOK_SHL:
      /* A count >= 64 is UB in C (and a negative count is the same case as
         an unsigned one above 2^63): GAS warns "shift count out of range"
         and yields 0. */
      if (e2.v >= 64)
      {
        tcc_warning("shift count out of range (%llu is not between 0 and 63)", (unsigned long long)e2.v);
        pe->v = 0;
      }
      else
        pe->v <<= e2.v;
      break;
    default:
    case TOK_SAR:
      if (e2.v >= 64)
      {
        tcc_warning("shift count out of range (%llu is not between 0 and 63)", (unsigned long long)e2.v);
        pe->v = 0;
      }
      else
        pe->v >>= e2.v;
      break;
    }
  }
}

static void asm_expr_logic(TCCState *s1, ExprValue *pe)
{
  int op;
  ExprValue e2;

  asm_expr_prod(s1, pe);
  for (;;)
  {
    op = tok;
    if (op != '&' && op != '|' && op != '^')
      break;
    next();
    asm_expr_prod(s1, &e2);
    if (asm_has_label(pe) || asm_has_label(&e2))
      tcc_error("invalid operation with label");
    switch (op)
    {
    case '&':
      pe->v &= e2.v;
      break;
    case '|':
      pe->v |= e2.v;
      break;
    default:
    case '^':
      pe->v ^= e2.v;
      break;
    }
  }
}

/* PE + E2 or PE - E2 where one side already holds an unresolved difference. */
static void asm_expr_join_diff(ExprValue *pe, const ExprValue *e2, int op)
{
  Sym *plus2 = op == '+' ? e2->sym : e2->minus;
  Sym *minus2 = op == '+' ? e2->minus : e2->sym;

  if (pe->pcrel || e2->pcrel || (pe->sym && plus2) || (pe->minus && minus2))
    tcc_error("invalid operation with label");
  if (plus2)
    pe->sym = plus2;
  if (minus2)
    pe->minus = minus2;
  if (pe->sym == pe->minus)
    pe->sym = pe->minus = NULL;
}

static inline void asm_expr_sum(TCCState *s1, ExprValue *pe)
{
  int op;
  ExprValue e2;

  asm_expr_logic(s1, pe);
  for (;;)
  {
    op = tok;
    if (op != '+' && op != '-')
      break;
    next();
    asm_expr_logic(s1, &e2);
    if (op == '+')
      pe->v += e2.v;
    else
      pe->v -= e2.v;
    if (pe->minus || e2.minus)
      asm_expr_join_diff(pe, &e2, op);
    else if (op == '+')
    {
      if (pe->sym != NULL && e2.sym != NULL)
        tcc_error("invalid operation with label");
      if (pe->sym == NULL && e2.sym != NULL)
        pe->sym = e2.sym;
      /* The flag survives `+` whichever operand the sum takes its symbol
         from: `ro + (0 - .)` carries pcrel on a symbol-less right operand
         (taking it only together with e2.sym dropped it, and the word went
         out as R_ARM_ABS32), and `(0 - .) + ro` carries it on the left,
         where assigning e2.pcrel overwrote it with e2's 0.  OR it in --
         the PC-relative side is not always the one donating the symbol. */
      if (e2.pcrel)
        pe->pcrel = 1;
    }
    else
    {
      /* NOTE: we are less powerful than gas in that case
         because we store only one symbol in the expression */
      if (!e2.sym)
      {
        /* OK */
      }
      else if (pe->sym == e2.sym)
      {
        /* OK */
        pe->sym = NULL; /* same symbols can be subtracted to NULL */
      }
      else
      {
        ElfSym *esym1, *esym2;
        esym1 = elfsym(pe->sym);
        esym2 = elfsym(e2.sym);
        if (esym1 && esym2 && esym1->st_shndx == esym2->st_shndx && esym1->st_shndx != SHN_UNDEF)
        {
          /* we also accept defined symbols in the same section */
          pe->v += asm_sym_offset(esym1) - asm_sym_offset(esym2);
          pe->sym = NULL;
        }
        else if (esym2 && esym2->st_shndx == cur_text_section->sh_num && (!asm_defer_diff || asm_defer_diff == 4))
        {
          /* When subtracting a defined symbol in current section
             this actually makes the value PC-relative.  */
          pe->v += 0 - asm_sym_offset(esym2);
          pe->pcrel = 1;
          e2.sym = NULL;
        }
        else if (asm_defer_diff)
        {
          /* a data word: maybe both get a place later */
          pe->minus = e2.sym;
        }
        else
        {
          tcc_error("invalid operation with label");
        }
      }
    }
  }
}

static inline void asm_expr_cmp(TCCState *s1, ExprValue *pe)
{
  int op;
  ExprValue e2;

  asm_expr_sum(s1, pe);
  for (;;)
  {
    op = tok;
    if (op != TOK_EQ && op != TOK_NE && (op > TOK_GT || op < TOK_ULE))
      break;
    next();
    asm_expr_sum(s1, &e2);
    if (asm_has_label(pe) || asm_has_label(&e2))
      tcc_error("invalid operation with label");
    switch (op)
    {
    case TOK_EQ:
      pe->v = pe->v == e2.v;
      break;
    case TOK_NE:
      pe->v = pe->v != e2.v;
      break;
    case TOK_LT:
      pe->v = (int64_t)pe->v < (int64_t)e2.v;
      break;
    case TOK_GE:
      pe->v = (int64_t)pe->v >= (int64_t)e2.v;
      break;
    case TOK_LE:
      pe->v = (int64_t)pe->v <= (int64_t)e2.v;
      break;
    case TOK_GT:
      pe->v = (int64_t)pe->v > (int64_t)e2.v;
      break;
    default:
      break;
    }
    /* GAS compare results are -1/0 not 1/0.  */
    pe->v = -(int64_t)pe->v;
  }
}

/* GAS logical operators: lowest precedence, operands evaluated to absolute
   values, result 1/0 (the compare level yields -1/0, so !! normalizes). */
static void asm_expr_land(TCCState *s1, ExprValue *pe)
{
  ExprValue e2;

  asm_expr_cmp(s1, pe);
  for (;;)
  {
    if (tok != TOK_LAND)
      break;
    next();
    asm_expr_cmp(s1, &e2);
    if (asm_has_label(pe) || asm_has_label(&e2))
      tcc_error("invalid operation with label");
    pe->v = pe->v && e2.v;
  }
}

static void asm_expr_lor(TCCState *s1, ExprValue *pe)
{
  ExprValue e2;

  asm_expr_land(s1, pe);
  for (;;)
  {
    if (tok != TOK_LOR)
      break;
    next();
    asm_expr_land(s1, &e2);
    if (asm_has_label(pe) || asm_has_label(&e2))
      tcc_error("invalid operation with label");
    pe->v = pe->v || e2.v;
  }
}

ST_FUNC void asm_expr(TCCState *s1, ExprValue *pe)
{
  asm_expr_lor(s1, pe);
}

/* A constant operand whose width is the directive's business: a fill value
 * keeps its low bytes, a .sleb128 takes all of it. */
static int64_t asm_int64_expr(TCCState *s1)
{
  ExprValue e;
  asm_expr(s1, &e);
  if (e.sym)
    expect("constant");
  return e.v;
}

/* A size, count or number: what an int cannot hold is refused, not cut. */
ST_FUNC int asm_int_expr(TCCState *s1)
{
  int64_t v = asm_int64_expr(s1);
  if (v < INT32_MIN || v > INT32_MAX)
    tcc_error("operand %lld is out of range", (long long)v);
  return v;
}

static Sym *asm_new_label1(TCCState *s1, int label, int is_local, int sh_num, int value)
{
  Sym *sym;
  ElfSym *esym;

  sym = gfunc_regpair_asm_sym(asm_label_find(label), REGPAIR_ASM_DEFINE);
  if (sym)
  {
    esym = elfsym(sym);
    /* A VT_EXTERN symbol, even if it has a section is considered
       overridable.  This is how we "define" .set targets.  Real
       definitions won't have VT_EXTERN set.  */
    if (esym && esym->st_shndx != SHN_UNDEF)
    {
      /* the label is already defined */
      /* A re-assignment of a `.set` symbol (is_local == 2) must patch the ELF
         entry in place: the references written before the assignment already
         have relocations pointing at that entry, so pushing a second symbol
         for the name would leave them at the old value (GAS keeps one symbol
         and its new value).  See
         docs/bugs/asm-set-reassign-keeps-earlier-references-at-old-value.md. */
      if (IS_ASM_SYM(sym) && is_local != 2 && (is_local == 1 || (sym->type.t & VT_EXTERN)))
        goto new_label;
      if (!(sym->type.t & VT_EXTERN))
        tcc_error("assembler label '%s' already defined", get_tok_str(label, NULL));
    }
  }
  else
  {
  new_label:
    sym = asm_label_push(label);
  }
  if (!sym->c)
    put_extern_sym2(sym, SHN_UNDEF, 0, 0, 1);
  esym = elfsym(sym);

  esym->st_shndx = sh_num;
  esym->st_value = value;
  /* Only a label definition consumes the pending `.thumb_func`: an assignment
     (`name = expr`, `.set`, is_local == 2) and the internal symbols (section
     anchors, numeric local labels, is_local == 1) must not take it, or the
     constant gets +1 and is typed as a function while the label that follows
     never gets the Thumb bit.  See docs/bugs/asm-thumb-func-consumed-by-assignment.md. */
  if (is_local == 0 && (s1->thumb_func == 1 || s1->thumb_func == label))
  {
    esym->st_info |= STT_FUNC;
    s1->thumb_func = 0;
    esym->st_value += 1;
  }
#ifdef TCC_TARGET_ARM_THUMB
  /* ARMv8-M is Thumb-only: a defined function symbol's value must carry
     bit 0 (the Thumb bit). tcc's C backend already sets it; do the same for
     hand-written asm that types a label with `.type X, %function` (e.g.
     lib/arm_string.S and the lib/fp soft-float routines). Otherwise GNU ld -- which links the
     tcc runtime archives into the pico-sdk benchmark -- reports "unknown
     destination type (ARM/Thumb)", and Thumb function pointers to these
     routines would drop into ARM mode. tcc's own linker drops bit 0 when it
     encodes the branch offset, so setting it here is transparent there. */
  else if (sh_num != SHN_UNDEF && ELFW(ST_TYPE)(esym->st_info) == STT_FUNC && (esym->st_value & 1) == 0)
    esym->st_value += 1;
#endif
  if (is_local != 2)
    sym->type.t &= ~VT_EXTERN;
  return sym;
}

static Sym *asm_new_label(TCCState *s1, int label, int is_local)
{
  return asm_new_label1(s1, label, is_local, cur_text_section->sh_num, ind);
}

/* Set the value of LABEL to that of some expression (possibly
   involving other symbols).  LABEL can be overwritten later still.  */
static Sym *set_symbol(TCCState *s1, int label)
{
  long n;
  ExprValue e;
  Sym *sym;
  ElfSym *esym;
  next();
  asm_expr(s1, &e);
  n = e.v;
  esym = elfsym(e.sym);
  if (esym)
    n += esym->st_value;
  if (e.sym && (!esym || esym->st_shndx == SHN_UNDEF))
  {
    /* The expression names a symbol with no value yet: folding it here made
       LABEL the absolute value 0.  Define LABEL as an undefined symbol
       instead (`.global` and references to it keep working) and let the
       pending assignment give it the target's value at the end of the file
       -- the target may be defined after this asm unit. */
    sym = asm_new_label1(s1, label, 2, SHN_UNDEF, 0);
    elfsym(sym)->st_other |= ST_ASM_SET;
    pending_set_add(sym, e.sym, n);
    return sym;
  }
  sym = asm_new_label1(s1, label, 2, esym ? esym->st_shndx : SHN_ABS, n);
  elfsym(sym)->st_other |= ST_ASM_SET;
  if (esym && ELFW(ST_TYPE)(esym->st_info) == STT_FUNC)
    elfsym(sym)->st_info = ELFW(ST_INFO)(ELFW(ST_BIND)(elfsym(sym)->st_info), STT_FUNC);
  pending_sets_cancel(sym->v);
  return sym;
}

static void use_section1(TCCState *s1, Section *sec)
{
  cur_text_section->data_offset = ind;
  cur_text_section = sec;
  ind = cur_text_section->data_offset;
}

static void use_section(TCCState *s1, const char *name)
{
  Section *sec;
  sec = find_section(s1, name);
  use_section1(s1, sec);
}

static void push_section(TCCState *s1, const char *name)
{
  Section *sec = find_section(s1, name);
  PushedSection *p = tcc_malloc(sizeof(*p));
  p->sec = cur_text_section;
  p->last = last_text_section;
  p->next = pushed_sections;
  pushed_sections = p;
  /* Every section switch records the section it leaves, so a later
     .previous returns to it (.section does the same). */
  last_text_section = cur_text_section;
  use_section1(s1, sec);
}

static void pop_section(TCCState *s1)
{
  PushedSection *p = pushed_sections;
  if (!p) {
    /* GNU as warns and keeps assembling in the current section; a stray
       .popsection must not abort the unit (only -w silences it). */
    tcc_warning(".popsection without .pushsection");
    return;
  }
  pushed_sections = p->next;
  /* Restore the section the latest .pushsection saved, and the .previous
     target saved with it: a .previous after the pop returns to the section
     saved at the push (GNU as), not to the section the pop left.  A push
     made before any section switch saved no target; the restored section
     is then its own, the no-op swap .previous had before the push (GNU as
     warns and ignores a .previous without a corresponding .section there). */
  use_section1(s1, p->sec);
  last_text_section = p->last ? p->last : p->sec;
  tcc_free(p);
}

/* Scan over one branch of a conditional, with the branch's own directive
 * already read.  Nested conditionals inside it are skipped whole: every `.ifXX`
 * spelling raises the depth, and a `.endif` or `.elseXX` at a deeper depth
 * belongs to the nested conditional, not to this one.
 * Stops at the first directive of this depth: `.endif`, or -- when `to_else` --
 * one of the `.elseXX` continuations.  Returns that token, `tok` left on it. */
static int asm_skip_branch(int to_else)
{
  int depth = 0;
  for (;;)
  {
    next();
    if (tok == CH_EOF)
      tcc_error("end of file in a conditional block: missing .endif");
    if (tok >= TOK_ASMDIR_IF_FIRST && tok <= TOK_ASMDIR_IF_LAST)
      depth++;
    else if (tok == TOK_ASMDIR_endif)
    {
      if (depth-- == 0)
        break;
    }
    else if (depth == 0 && to_else && tok >= TOK_ASMDIR_ELSE_FIRST && tok <= TOK_ASMDIR_ELSE_LAST)
      break;
  }
  return tok;
}

/* `.ifc a,b`: the text up to the first comma against the rest of the line.
 * Compared token by token, as GAS reads it: blanks around the tokens do not
 * count, a quoted string keeps its quotes and the blanks inside them. */
static int asm_ifc_equal(void)
{
  CString text[2];
  int equal, i;

  for (i = 0; i < 2; i++)
  {
    cstr_new(&text[i]);
    while ((i || tok != ',') && tok != ';' && tok != TOK_LINEFEED && tok != CH_EOF)
    {
      cstr_cat(&text[i], get_tok_str(tok, &tokc), -1);
      cstr_ccat(&text[i], ' ');
      next();
    }
    if (!i)
    {
      if (tok != ',')
        tcc_error("bad format for .ifc or .ifnc");
      next();
    }
  }
  equal = text[0].size == text[1].size && (!text[0].size || !memcmp(text[0].data, text[1].data, text[0].size));
  cstr_free(&text[0]);
  cstr_free(&text[1]);
  return equal;
}

/* Read the condition an `.ifXX` directive (or an `.elseif`, which states the
 * same kind of condition) tests.  `tok_dir` is the directive, `tok` its first
 * argument. */
static int asm_cond_condition(TCCState *s1, int tok_dir)
{
  switch (tok_dir)
  {
  case TOK_ASMDIR_if:
  case TOK_ASMDIR_ifeq:
  case TOK_ASMDIR_ifne:
  case TOK_ASMDIR_elseif:
  {
    /* GAS tests the whole 64-bit expression value.  asm_int_expr() would
       narrow it to int, making e.g. `.if 0x100000000` false. */
    ExprValue e;
    asm_expr(s1, &e);
    if (e.sym)
      expect("constant");
    /* `.ifeq` states the negation of the test, `.ifne` and `.elseif` the test
       itself. */
    return tok_dir == TOK_ASMDIR_ifeq ? e.v == 0 : e.v != 0;
  }
  case TOK_ASMDIR_ifdef:
  case TOK_ASMDIR_ifndef:
  {
    /* GAS tests whether the symbol is defined. */
    Sym *label = asm_label_find(tok);
    ElfSym *esym = label ? elfsym(label) : NULL;
    int defined = esym && esym->st_shndx != SHN_UNDEF;
    next();
    return tok_dir == TOK_ASMDIR_ifndef ? !defined : defined;
  }
  case TOK_ASMDIR_ifc:
    return asm_ifc_equal();
  case TOK_ASMDIR_ifnc:
    return !asm_ifc_equal();
  default:
    tcc_error("unsupported assembler directive %s", get_tok_str(tok_dir, NULL));
    return 0;
  }
}

/* A conditional whose condition was false: read on through the rest of its
 * chain until one of the continuations states a branch to assemble -- an
 * `.elseif` whose condition is true, the unconditional `.else`/`.elsec`, or the
 * `.endif` that ends the chain.  That directive is read (its condition tested);
 * the tokens of the branch to assemble are left to the caller's loop. */
static void asm_skip_conditional(TCCState *s1)
{
  for (;;)
  {
    int tok_dir = asm_skip_branch(1);
    next(); /* the directive itself; its arguments follow it, or none */
    if (tok_dir == TOK_ASMDIR_endif || tok_dir == TOK_ASMDIR_else || tok_dir == TOK_ASMDIR_elsec)
      return; /* the chain ends, or this unconditional branch is assembled */
    if (asm_cond_condition(s1, tok_dir))
      return; /* this branch is assembled */
    /* not taken either: skip its branch and look for the next continuation */
  }
}

/* Reached at the end of the branch that was taken: skip everything up to the
 * `.endif` that ends the chain, so the later branches of a conditional are
 * never assembled as well.  `.elseif`'s own condition is not tested: the chain
 * has already chosen its branch. */
static void asm_skip_cond_rest(void)
{
  asm_skip_branch(0);
  next();
}

/* A `.float`/`.single` operand: the IEEE-754 single-precision value of the
 * number.  A number is read as the float it is written as (`.float 1` is 1.0,
 * as in GAS); anything else is read the way the assembler reads an integer
 * expression and converted.  After a leading sign only the operand itself is
 * read, not the rest of an expression around it. */
static float asm_float_value(TCCState *s1)
{
  int sign = 0;

  if (tok == '-' || tok == '+')
  {
    sign = tok;
    next();
  }
  if (tok == TOK_PPNUM)
  {
    char *end;
    float f = strtof(tokc.str.data, &end);
    if (*end == '\0')
    {
      next();
      return sign == '-' ? -f : f;
    }
  }
  if (tok >= TOK_IDENT)
  {
    /* GAS accepts the special values inf, infinity and nan (any case) as
     * .float/.single operands; they lex as identifiers, so they would
     * otherwise fall into the symbol path below and be rejected with
     * "constant expected".  strtof parses exactly those spellings (any
     * case), so an identifier it consumes whole is one of them; any other
     * identifier stops strtof early and stays on the symbol path. */
    const char *name = get_tok_str(tok, NULL);
    char *end;
    float f = strtof(name, &end);
    if (*end == '\0' && end != name)
    {
      next();
      return sign == '-' ? -f : f;
    }
  }
  {
    ExprValue e;
    float f;
    if (sign)
      asm_expr_unary(s1, &e); /* the sign is already read: read its operand */
    else
      asm_expr(s1, &e);
    if (e.sym)
      expect("constant");
    f = (float)(int64_t)e.v;
    return sign == '-' ? -f : f;
  }
}

static void asm_parse_directive(TCCState *s1, int global)
{
  int n, offset, v, size, tok1, is_align = 0, nop_pad = 0, fill_given = 0, max_skip = 0;
  Section *sec;
  uint8_t *ptr;

  /* assembler directive */
  sec = cur_text_section;
  switch (tok)
  {
  case TOK_ASMDIR_align:
  case TOK_ASMDIR_balign:
  case TOK_ASMDIR_p2align:
  case TOK_ASMDIR_skip:
  case TOK_ASMDIR_space:
  case TOK_ASMDIR_zero:
    tok1 = tok;
    next();
#if defined(TCC_TARGET_ARM) || defined(TCC_TARGET_ARM64)
    /* GAS on ARM: `.align N` is 2^N bytes (`.align 2` is word alignment,
       `.align 7` the 128 bytes a vector table needs); .balign stays bytes.
       A bare `.align` (no operand) is valid and aligns to 4 bytes, the
       same as `.align 2`. */
    if (tok1 == TOK_ASMDIR_align
        && (tok == TOK_LINEFEED || tok == ';' || tok == CH_EOF))
      n = 2;
    else
#endif
    if (tok == TOK_LINEFEED || tok == ';' || tok == CH_EOF)
    {
      /* GAS accepts .balign/.p2align/.skip/.space/.zero with the operand
         omitted and treats each as a no-op: .balign/.p2align align 1 (no
         padding), .skip/.space/.zero emit/skip 0 bytes.  Any other directive
         in this group (.align off ARM) keeps the operand-required parse. */
      switch (tok1)
      {
      case TOK_ASMDIR_balign:
        n = 1;
        break;
      case TOK_ASMDIR_align:
      case TOK_ASMDIR_p2align:
      case TOK_ASMDIR_skip:
      case TOK_ASMDIR_space:
      case TOK_ASMDIR_zero:
        n = 0;
        break;
      default:
        n = asm_int_expr(s1);
        break;
      }
    }
    else
      n = asm_int_expr(s1);
#if defined(TCC_TARGET_ARM) || defined(TCC_TARGET_ARM64)
    if (tok1 == TOK_ASMDIR_align)
      tok1 = TOK_ASMDIR_p2align;
#endif
    /* The alignment family is .align/.balign/.p2align: named once here, in
       the spelling the user wrote and before the p2align -> align rewriting
       below, so both places that need to know it (the size computation and
       the nop padding at zero_pad) read one answer and no spelling can be
       left out of a condition.  .skip/.space/.zero are not alignment. */
    is_align = tok1 == TOK_ASMDIR_align || tok1 == TOK_ASMDIR_balign ||
               tok1 == TOK_ASMDIR_p2align;
    if (tok1 == TOK_ASMDIR_p2align)
    {
      if (n < 0 || n > 30)
        tcc_error("invalid p2align, must be between 0 and 30");
      n = 1 << n;
      tok1 = TOK_ASMDIR_align;
    }
    if (is_align)
    {
      if (n == 0)
        n = 1;  /* GAS: an alignment of 0 aligns to 1 byte, i.e. no padding */
      if (n < 0 || (n & (n - 1)) != 0)
        tcc_error("alignment must be a positive power of two");
      offset = (ind + n - 1) & -n;
      size = offset - ind;
      /* the section must have a compatible alignment */
      if (sec->sh_addralign < n)
        sec->sh_addralign = n;
    }
    else
    {
      if (n < 0)
        n = 0;
      size = n;
    }
    v = 0;
    if (tok == ',')
    {
      next();
      if (is_align && (tok == ',' || tok == ';' || tok == TOK_LINEFEED || tok == CH_EOF))
      {
        /* An empty fill argument (`.p2align N,,M`, which GCC emits
           routinely) is the fill omitted: the padding keeps its default
           value, zero or nop as below. */
      }
      else
      {
        v = asm_int64_expr(s1);
        fill_given = 1;
      }
      if (is_align && tok == ',')
      {
        /* The third argument, max skip: if aligning would need to skip
           more than this many bytes, the address is left unaligned.  An
           empty one is the argument omitted, as for the fill. */
        next();
        if (tok != ';' && tok != TOK_LINEFEED && tok != CH_EOF)
        {
          int64_t skip = asm_int64_expr(s1);
          /* a limit past any padding is no limit */
          max_skip = skip > INT32_MAX || skip < 0 ? 0 : (int)skip;
        }
      }
    }
    if (!fill_given && is_align && (sec->sh_flags & SHF_EXECINSTR))
    {
      /* No fill value and an executable section: pad with nop, not zero.
         0x0000 executes as movs r0, r0 and clobbers the flags; GAS pads
         Thumb code with nop (0xbf00) for .align/.balign/.p2align alike,
         an empty fill argument counting as no fill.
         .skip/.space/.org and an explicit fill keep their zero fill. */
      nop_pad = 1;
    }
    /* A max-skip the padding would exceed leaves the address unaligned;
       GAS counts only a positive limit, 0 or less is no limit.  The
       section alignment above is raised whatever the padding does. */
    if (max_skip > 0 && size > max_skip)
      size = 0;
  zero_pad:
    if (sec->sh_type != SHT_NOBITS)
    {
      sec->data_offset = ind;
      ptr = section_ptr_add(sec, size);
      if (ptr != NULL)
      {
        if (nop_pad)
        {
#if defined(TCC_TARGET_ARM_THUMB)
          int i = 0;
          if (size > 0 && (ind & 1))
            ptr[i++] = 0;  /* keep the nops halfword aligned */
          for (; i + 1 < size; i += 2)
          {
            ptr[i] = 0x00;
            ptr[i + 1] = 0xbf;
          }
#elif defined(TCC_TARGET_X86_64)
          memset(ptr, 0x90, size);
#elif defined(TCC_TARGET_ARM)
          int i = 0;
          while (i + 3 < size)
          {
            ptr[i++] = 0x00;
            ptr[i++] = 0x00;
            ptr[i++] = 0xa0;
            ptr[i++] = 0xe1;
          }
          if (i < size)
            memset(ptr + i, 0, size - i);
#else
          memset(ptr, 0, size);
#endif
        }
        else
          memset(ptr, v, size);
      }
    }
    ind += size;
    /* An alignment the next function in .text starts at: split_text_by_function
     * gives it its own section, which needs this alignment, not just 4. */
    if (is_align && sec == text_section && s1->text_split_pending && !(ind & (n - 1)))
      split_align_note(s1, (unsigned)ind, (unsigned)(n < 4 ? 4 : n));
    break;
  case TOK_ASMDIR_quad:
  case TOK_ASMDIR_8byte:
    size = 8;
    goto asm_data;
  case TOK_ASMDIR_byte:
    size = 1;
    goto asm_data;
  case TOK_ASMDIR_word:
#if defined(TCC_TARGET_ARM) || defined(TCC_TARGET_ARM64)
    /* GAS on ARM: .word is 32 bits (a vector table of .words of symbols). */
    size = 4;
    goto asm_data;
#endif
  case TOK_ASMDIR_short:
  case TOK_ASMDIR_hword:
  case TOK_ASMDIR_2byte:
    size = 2;
    goto asm_data;
  case TOK_ASMDIR_long:
  case TOK_ASMDIR_int:
  case TOK_ASMDIR_4byte:
    size = 4;
    goto asm_data;
  case TOK_ASMDIR_octa:
    size = 16;
  asm_data:
    next();
    for (;;)
    {
      ExprValue e;
      asm_defer_diff = size;
      asm_expr(s1, &e);
      asm_defer_diff = 0;
      if (sec->sh_type != SHT_NOBITS)
      {
        if (e.minus)
        {
          asm_defer_label_diff(&e, size);
        }
        else if (size == 4)
        {
          gen_expr32(&e);
        }
        else if (size == 8)
        {
          gen_expr64(&e);
        }
        else if (size == 16)
        {
          /* GAS `.octa`: 16 bytes.  tcc's assembler expressions are 64-bit, so
             the top half is the sign extension `.octa -1` expects. */
          int i;
          gen_expr64(&e);
          for (i = 0; i < 4; i++)
            gen_le16((e.v >> 63) ? 0xffff : 0);
        }
        else
        {
          if (e.sym)
            expect("constant");
          if (size == 1)
            g(e.v);
          else
            gen_le16(e.v);
        }
      }
      else
      {
        ind += size;
      }
      if (tok != ',')
        break;
      next();
    }
    break;
  case TOK_ASMDIR_sleb128:
    /* GAS `.sleb128`: each value as its signed LEB128 byte sequence. */
    next();
    for (;;)
    {
      long long sv = asm_int64_expr(s1);
      for (;;)
      {
        int byte = (int)sv & 0x7f, more;
        sv >>= 7;
        if ((byte & 0x40) == 0 && sv == 0)
          more = 0;
        else if ((byte & 0x40) && sv == -1)
          more = 0;
        else
        {
          more = 1;
          byte |= 0x80;
        }
        if (sec->sh_type != SHT_NOBITS)
          g(byte);
        else
          ind++;
        if (!more)
          break;
      }
      if (tok != ',')
        break;
      next();
    }
    break;
  case TOK_ASMDIR_even:
    /* GAS `.even`: pad the location counter to the next even address.  That is
       a 2-byte alignment written as a count (like `.balign 2`), not the exponent
       ARM's `.align` takes, and its optional argument is the fill byte, not an
       alignment. */
    next();
    v = 0;
    if (tok != ';' && tok != TOK_LINEFEED && tok != CH_EOF)
      v = asm_int64_expr(s1);
    offset = (ind + 1) & ~1;
    size = offset - ind;
    if (sec->sh_addralign < 2)
      sec->sh_addralign = 2;
    goto zero_pad;
  case TOK_ASMDIR_fill:
  {
    int repeat, size, val, i, j;
    uint8_t repeat_buf[8];
    next();
    repeat = asm_int_expr(s1);
    if (repeat < 0)
    {
      tcc_error("repeat < 0; .fill ignored");
      break;
    }
    size = 1;
    val = 0;
    if (tok == ',')
    {
      next();
      size = asm_int_expr(s1);
      if (size < 0)
      {
        tcc_error("size < 0; .fill ignored");
        break;
      }
      if (size > 8)
        size = 8;
      if (tok == ',')
      {
        next();
        val = asm_int64_expr(s1);
      }
    }
    /* XXX: endianness */
    repeat_buf[0] = val;
    repeat_buf[1] = val >> 8;
    repeat_buf[2] = val >> 16;
    repeat_buf[3] = val >> 24;
    repeat_buf[4] = 0;
    repeat_buf[5] = 0;
    repeat_buf[6] = 0;
    repeat_buf[7] = 0;
    for (i = 0; i < repeat; i++)
    {
      for (j = 0; j < size; j++)
      {
        g(repeat_buf[j]);
      }
    }
  }
  break;
  case TOK_ASMDIR_rept:
  {
    int repeat, depth;
    TokenString *init_str;
    next();
    repeat = asm_int_expr(s1);
    init_str = tok_str_alloc();
    /* each .endr closes the innermost open block: a nested .rept / .irp keeps
       the one that ends it in the body, for the replay to take */
    for (depth = 0; next(), depth > 0 || tok != TOK_ASMDIR_endr;)
    {
      if (tok == CH_EOF)
        tcc_error("we at end of file, .endr not found");
      if (tok == TOK_ASMDIR_rept || tok == TOK_ASMDIR_irp)
        depth++;
      else if (tok == TOK_ASMDIR_endr)
        depth--;
      tok_str_add_tok(init_str);
    }
    tok_str_add(init_str, TOK_EOF);
    begin_macro(init_str, 1);
    while (repeat-- > 0)
    {
      tcc_assemble_internal(s1, (parse_flags & PARSE_FLAG_PREPROCESS), global);
      macro_ptr = tok_str_buf(init_str);
    }
    end_macro();
    next();
    break;
  }
  case TOK_ASMDIR_irp:
  {
    /* GAS '.irp sym, value[, value...]': assemble the body once per value, with
       `\sym' replaced by that value's tokens — the substitution a macro call
       does, for one argument. */
    int loop_sym;
    TokenString *body, *vals[ASM_MACRO_MAX_ARGS];
    int nvals = 0, i;
    int saved_parse_flags = parse_flags;

    next();
    if (tok < TOK_IDENT)
      expect("macro parameter name");
    loop_sym = tok;
    next();
    if (tok == ',')
      next();
    /* the values - each one can be several tokens */
    while (tok != TOK_LINEFEED && tok != ';' && tok != CH_EOF)
    {
      if (nvals >= ASM_MACRO_MAX_ARGS)
        tcc_error("too many .irp values");
      vals[nvals] = tok_str_alloc();
      while (tok != ',' && tok != TOK_LINEFEED && tok != ';' && tok != CH_EOF)
      {
        tok_str_add_tok(vals[nvals]);
        next();
      }
      tok_str_add(vals[nvals], TOK_EOF);
      nvals++;
      if (tok == ',')
        next();
    }
    /* collect the body until .endr */
    parse_flags |= PARSE_FLAG_ACCEPT_STRAYS; /* allow \sym syntax */
    body = tok_str_alloc();
    for (int depth = 0; next(), depth > 0 || tok != TOK_ASMDIR_endr;)
    {
      if (tok == CH_EOF)
        tcc_error("unexpected end of file in .irp");
      if (tok == TOK_ASMDIR_rept || tok == TOK_ASMDIR_irp)
        depth++;
      else if (tok == TOK_ASMDIR_endr)
        depth--;
      if (tok == '\\')
      {
        /* `\sym' is stored with its '\', as in a .macro body: only a token
           preceded by '\' is a reference to replace. */
        next();
        tok_str_add(body, '\\');
        tok_str_add_tok(body);
      }
      else
      {
        tok_str_add_tok(body);
      }
    }
    parse_flags = saved_parse_flags;
    tok_str_add(body, TOK_EOF);
    for (i = 0; i < nvals; i++)
    {
      TokenString *expanded = tok_str_alloc();
      const int *bp = tok_str_buf(body);
      int t;
      CValue cv;
      for (;;)
      {
        tok_get(&t, &bp, &cv);
        if (t == TOK_EOF)
          break;
        if (t == TOK_LINENUM)
          continue;
        if (t == '\\')
        {
          CValue bcv;
          int bt;
          tok_get(&bt, &bp, &bcv);
          while (bt == TOK_LINENUM) /* the name opened a line */
            tok_get(&bt, &bp, &bcv);
          if (bt == TOK_EOF)
          {
            tok_str_add2(expanded, '\\', &cv);
            break;
          }
          if (bt == loop_sym)
          {
            const int *vp = tok_str_buf(vals[i]);
            int vt;
            CValue vcv;
            for (;;)
            {
              tok_get(&vt, &vp, &vcv);
              if (vt == TOK_EOF)
                break;
              if (vt == TOK_LINENUM)
                continue;
              tok_str_add2(expanded, vt, &vcv);
            }
            continue;
          }
          /* not the loop parameter: copy '\' and the token */
          tok_str_add2(expanded, '\\', &cv);
          tok_str_add2(expanded, bt, &bcv);
          continue;
        }
        tok_str_add2(expanded, t, &cv);
      }
      tok_str_add(expanded, TOK_EOF);
      begin_macro(expanded, 1);
      tcc_assemble_internal(s1, (parse_flags & PARSE_FLAG_PREPROCESS), global);
      end_macro();
    }
    for (i = 0; i < nvals; i++)
      tok_str_free(vals[i]);
    tok_str_free(body);
    next();
    break;
  }
  case TOK_ASMDIR_macro:
  {
    /* .macro name [arg1[, arg2[[:attr]][=default], ...]]
     * A parameter may carry a GAS attribute and a default value, and a call may
     * omit an argument: it then takes its default, or an empty argument when it
     * has none (see the expansion in tcc_assemble_internal). */
    AsmMacro *m;
    int macro_name;
    next();
    if (tok < TOK_IDENT)
      expect("macro name");
    macro_name = tok;
    asm_macro_open_drop();
    m = asm_macro_open = tcc_mallocz(sizeof(AsmMacro));
    m->name = macro_name;
    m->nb_args = 0;
    /* Accept strays for the whole parameter list, as the body is collected:
     * a default may be written `\a`, and the lexer peeks at the character
     * after `=` (and after an argument name) while reading that token, so
     * the flag must already be set before the first argument is read.  A
     * default's backslash is stored with the following token, as in a body,
     * so the call's substitution inserts the default's text literally, as
     * GNU as does, instead of refusing the definition. */
    int saved_parse_flags = parse_flags;
    parse_flags |= PARSE_FLAG_ACCEPT_STRAYS;
    next();
    /* parse optional arguments */
    while (tok != TOK_LINEFEED && tok != ';' && tok != CH_EOF)
    {
      if (m->nb_args >= ASM_MACRO_MAX_ARGS)
        tcc_error("too many macro arguments");
      if (tok < TOK_IDENT)
        expect("argument name");
      m->args[m->nb_args] = tok;
      next();
      /* GAS attributes: `a:req` must be given at the call.  `a:novar` needs no
       * check here: tcc substitutes only what the body writes as \a, so an
       * argument name is never a variable name.  `a:vararg` is stored and
       * honoured when the last parameter's arguments are collected. */
      while (tok == ':')
      {
        int neg = 0;
        const char *attr;
        next();
        if (tok == '!')
          neg = 1, next();
        if (tok < TOK_IDENT)
          expect("argument attribute");
        attr = get_tok_str(tok, NULL);
        if (!attr)
          expect("argument attribute");
        if (strcmp(attr, "req") == 0)
          m->req[m->nb_args] = !neg;
        else if (strcmp(attr, "vararg") == 0)
          m->vararg[m->nb_args] = !neg;
        else if (strcmp(attr, "novar") != 0)
          tcc_error("unsupported macro argument attribute '%s'", attr);
        next();
      }
      /* default value: the tokens up to the next ',' or end of line */
      if (tok == '=')
      {
        TokenString *def = m->defs[m->nb_args] = tok_str_alloc();
        next();
        while (tok != ',' && tok != TOK_LINEFEED && tok != ';' && tok != CH_EOF)
        {
          tok_str_add_tok(def);
          next();
        }
        tok_str_add(def, TOK_EOF);
      }
      m->nb_args++;
      if (tok == ',')
        next();
    }
    parse_flags = saved_parse_flags;
    /* collect macro body until the .endm that matches this .macro */
    m->body = tok_str_alloc();
    {
      int saved_parse_flags = parse_flags;
      int depth = 0; /* nested .macro definitions inside the body */
      parse_flags |= PARSE_FLAG_ACCEPT_STRAYS; /* allow \arg syntax */
      /* Keep a string of the body as its raw text (TOK_PPSTR): the \arg inside
       * it must still be spelled \arg when the expansion substitutes it, and a
       * parsed string token has already folded \v, \t, ... into bytes.
       * next() parses the PPSTR back into a string token when the expanded
       * body is read (tcc_assemble_internal sets PARSE_FLAG_TOK_STR). */
      parse_flags &= ~PARSE_FLAG_TOK_STR;
      /* GNU as nests macro definitions: a .macro inside the body opens a level
       * of its own and every .endm closes the innermost open .macro, so the
       * body ends only at the .endm that would take the depth below zero. */
      {
        int first_tok = 1, has_loop = 0;
        for (;;)
        {
          /* A token separated from the previous one by whitespace (or a
           * comment) in the body is stored behind a '\t' marker: expansion
           * joins a word with a substitution only where the body wrote them
           * with no separation (`.byte 5\b` joins, `\ldx r4` does not), and
           * the token stream alone no longer says which.  next() leaves
           * file->buf_ptr at the delimiter after the previous token, so the
           * byte there says whether the next token follows it directly.
           * Reading from a token string (macro_ptr) has no such byte: no
           * marker, so the substitution does not join. */
          int separated = 0;
          if (!first_tok && !macro_ptr && file)
          {
            uint8_t *p = file->buf_ptr;
            if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\f' || *p == '\v' ||
                (*p == '/' && p[1] == '*') || *p == '#')
              separated = 1;
          }
          next();
          first_tok = 0;
          if (tok == TOK_ASMDIR_endm && depth == 0)
            break;
          if (tok == CH_EOF)
            tcc_error("unexpected end of file in .macro");
          if (tok == TOK_ASMDIR_macro)
            depth++;
          else if (tok == TOK_ASMDIR_endm && depth > 0)
            depth--;
          if (separated && tok != TOK_LINEFEED)
            tok_str_add(m->body, '\t');
          if (tok == '\\')
          {
            /* GAS-style \arg - peek next token.  The '\' is stored together
             * with the token: at expansion only a token preceded by '\' is
             * substituted, so a bare identifier that happens to share an
             * argument's name stays an ordinary symbol. */
            next();
            tok_str_add(m->body, '\\');
            tok_str_add_tok(m->body);
          }
          else
          {
            if (tok == TOK_ASMDIR_irp)
              has_loop = 1;
            tok_str_add_tok(m->body);
            /* the body's own line is here, not at the invocation */
            if (tok == TOK_PPSTR && !depth && !has_loop)
              asm_macro_check_escapes(m, (const char *)tokc.str.data, tokc.str.size - 1);
          }
        }
      }
      parse_flags = saved_parse_flags;
    }
    tok_str_add(m->body, TOK_EOF);
    /* add macro to list */
    m->next = asm_macros;
    asm_macros = m;
    asm_macro_open = NULL;
    next();
    break;
  }
  case TOK_ASMDIR_endm:
    tcc_error(".endm without .macro");
    break;
  case TOK_ASMDIR_org:
  {
    unsigned long n;
    ExprValue e;
    ElfSym *esym;
    next();
    asm_expr(s1, &e);
    if ((int64_t)e.v < INT32_MIN || (int64_t)e.v > INT32_MAX)
      tcc_error("operand %lld is out of range", (long long)e.v);
    n = e.v;
    esym = elfsym(e.sym);
    if (esym)
    {
      if (esym->st_shndx != cur_text_section->sh_num)
        expect("constant or same-section symbol");
      /* GAS measures `.org sym + N` from the symbol's place in its section:
       * a Thumb function symbol's st_value carries the interworking bit 0,
       * which must not shift the padded location (docs/bugs/asm-org-thumb-
       * function-symbol-off-by-one.md). */
      n += asm_sym_offset(esym);
    }
    if (n < ind)
      tcc_error("attempt to .org backwards");
    /* optional fill byte: `.org N, fill`; without one the padding is zero
     * (never a nop: `.org` is not an alignment directive) */
    v = 0;
    if (tok == ',')
    {
      next();
      v = asm_int64_expr(s1);
    }
    size = n - ind;
    goto zero_pad;
  }
  break;
  case TOK_ASMDIR_set:
  case TOK_ASMDIR_equ:
    asm_next_name();
    tok1 = tok;
    next();
    /* Also accept '.set stuff', but don't do anything with this.
       It's used in GAS to set various features like '.set mips16'.  */
    if (tok == ',')
      set_symbol(s1, tok1);
    break;
  case TOK_ASMDIR_thumb_set:
    /* GAS '.thumb_set symbol, expression': a '.set' whose symbol is a Thumb
       function, so its value carries the interworking bit and the symbol is
       typed STT_FUNC.  set_symbol()/asm_new_label1 do not add the bit to an
       assigned symbol (only a label under .thumb_func, or .type X, %function
       applied after the definition, does), so add it and the type here. */
    asm_next_name();
    tok1 = tok;
    next();
    if (tok == ',')
    {
      ElfSym *esym = elfsym(set_symbol(s1, tok1));
      if (esym)
      {
        esym->st_info |= STT_FUNC;
        if ((esym->st_value & 1) == 0)
          esym->st_value += 1;
      }
    }
    break;
  case TOK_ASMDIR_inst:
  case TOK_ASMDIR_inst_n:
  case TOK_ASMDIR_inst_w:
    /* GAS '.inst': raw instruction encodings.  '.inst.n' and '.inst.w' force
       the 16- or 32-bit encoding; plain '.inst' takes the narrow one when the
       value fits in 16 bits, as GAS does for ARM. */
    tok1 = tok;
    next();
    for (;;)
    {
      ExprValue e;
      asm_expr(s1, &e);
      size = tok1 == TOK_ASMDIR_inst_n ? 2
             : tok1 == TOK_ASMDIR_inst_w ? 4
             : (e.sym || (e.v & ~0xffffu)) ? 4
                                           : 2;
      if (sec->sh_type != SHT_NOBITS)
      {
        if (size == 4)
        {
          gen_expr32(&e);
        }
        else
        {
          if (e.sym)
            expect("constant");
          gen_le16(e.v);
        }
      }
      else
      {
        ind += size;
      }
      if (tok != ',')
        break;
      next();
    }
    break;
  case TOK_ASMDIR_globl:
  case TOK_ASMDIR_global:
  case TOK_ASMDIR_weak:
  case TOK_ASMDIR_hidden:
    tok1 = tok;
    do
    {
      Sym *sym;
      asm_next_name();
      if (tok < TOK_IDENT)
        expect("identifier");
      sym = gfunc_regpair_asm_sym(get_asm_sym(tok, NULL),
                                  tok1 == TOK_ASMDIR_hidden ? REGPAIR_ASM_MENTION : REGPAIR_ASM_DEFINE);
      if (tok1 != TOK_ASMDIR_hidden)
        sym->type.t &= ~VT_STATIC;
      if (tok1 == TOK_ASMDIR_weak)
        sym->a.weak = 1;
      else if (tok1 == TOK_ASMDIR_hidden)
        sym->a.visibility = STV_HIDDEN, sym->a.vis_explicit = 1;
      update_storage(sym);
      next();
    } while (tok == ',');
    break;
  case TOK_ASMDIR_local:
    /* GAS '.local symbol': the other side of '.global' — the symbol keeps a
       local (STB_LOCAL) binding. */
    do
    {
      Sym *sym;
      next();
      sym = gfunc_regpair_asm_sym(get_asm_sym(tok, NULL), REGPAIR_ASM_DEFINE);
      sym->type.t |= VT_STATIC;
      update_storage(sym);
      next();
    } while (tok == ',');
    break;
  case TOK_ASMDIR_comm:
  case TOK_ASMDIR_lcomm:
    /* GAS '.comm symbol, size[, align]' and its local form '.lcomm': the symbol
       gets `size` zero-initialised bytes in .bss, aligned to `align`.  A common
       does not move the location counter of the section it is written in, so the
       current section is put back as it was. */
    {
      Sym *sym;
      Section *cs, *saved = cur_text_section;
      int align;

      tok1 = tok;
      asm_next_name();
      if (tok < TOK_IDENT)
        expect("symbol name");
      sym = gfunc_regpair_asm_sym(get_asm_sym(tok, NULL), REGPAIR_ASM_DEFINE);
      next();
      skip(',');
      size = asm_int_expr(s1);
      if (size < 0)
        tcc_error("invalid %s size", get_tok_str(tok1, NULL));
      align = 1;
      if (tok == ',')
      {
        next();
        align = asm_int_expr(s1);
        if (align < 1)
          tcc_error("invalid %s alignment", get_tok_str(tok1, NULL));
      }
      if (tok1 == TOK_ASMDIR_lcomm)
        sym->type.t |= VT_STATIC;
      else
        sym->type.t &= ~VT_STATIC;
      cs = find_section(s1, ".bss");
      use_section1(s1, cs);
      offset = (int)section_add(cs, size, align);
      put_extern_sym(sym, cs, offset, (unsigned long)size);
      update_storage(sym);
      ind = cs->data_offset; /* what section_add reserved, for the switch back */
      use_section1(s1, saved);
    }
    break;
  case TOK_ASMDIR_string:
  case TOK_ASMDIR_ascii:
  case TOK_ASMDIR_asciz:
  {
    const char *p;
    int i, size, t;

    t = tok;
    next();
    for (;;)
    {
      if (tok != TOK_STR)
        expect("string constant");
      p = tokc.str.data;
      size = tokc.str.size;
      if (t == TOK_ASMDIR_ascii && size > 0)
        size--;
      for (i = 0; i < size; i++)
        g(p[i]);
      next();
      if (tok == ',')
      {
        next();
      }
      else if (tok != TOK_STR)
      {
        break;
      }
    }
  }
  break;
  case TOK_ASMDIR_float:
  case TOK_ASMDIR_single:
    /* GAS '.float' and '.single': 4-byte IEEE-754 single-precision values. */
    next();
    for (;;)
    {
      union {
        float f;
        uint32_t u;
      } cv;
      cv.f = asm_float_value(s1);
      if (sec->sh_type != SHT_NOBITS)
        gen_le32((int)cv.u);
      else
        ind += 4;
      if (tok != ',')
        break;
      next();
    }
    break;
  case TOK_ASMDIR_text:
  case TOK_ASMDIR_data:
  case TOK_ASMDIR_bss:
  {
    char sname[64];
    tok1 = tok;
    n = 0;
    next();
    if (tok != ';' && tok != TOK_LINEFEED)
    {
      n = asm_int_expr(s1); /* leaves tok on the line end: no next() */
    }
    if (n)
      snprintf(sname, sizeof(sname), "%s%d", get_tok_str(tok1, NULL), n);
    else
      snprintf(sname, sizeof(sname), "%s", get_tok_str(tok1, NULL));
    /* Every section switch records the section it leaves, so a later
       .previous returns to it (.section/.pushsection do the same). */
    last_text_section = cur_text_section;
    use_section(s1, sname);
  }
  break;
  case TOK_ASMDIR_file:
  {
    const char *p;
    const int saved_parse_flags = parse_flags;
    /* the file name is read raw (TOK_PPSTR, quotes included), so the flag is
     * off for the name only; from the next token on the lexer must be back to
     * normal, or every later string of this asm text stays TOK_PPSTR:
     * .asciz/.ascii/.string and the flags of .section are then refused, and
     * .ident passes TOK_PPSTR to get_tok_str(tok, NULL) and crashes. */
    parse_flags &= ~PARSE_FLAG_TOK_STR;
    next();
    if (tok == TOK_PPNUM)
      next();
    parse_flags = saved_parse_flags;
    if (tok == TOK_PPSTR && tokc.str.data[0] == '"')
    {
      tokc.str.data[tokc.str.size - 2] = 0;
      p = tokc.str.data + 1;
    }
    else if (tok >= TOK_IDENT)
    {
      p = get_tok_str(tok, &tokc);
    }
    else
    {
      skip_to_eol(0);
      break;
    }
    tccpp_putfile(p);
    next();
  }
  break;
  case TOK_ASMDIR_ident:
  {
    char ident[256];

    ident[0] = '\0';
    next();
    if (tok == TOK_STR)
      pstrcat(ident, sizeof(ident), tokc.str.data);
    else if (tok < TOK_IDENT)
      expect("string or identifier");
    else
      pstrcat(ident, sizeof(ident), get_tok_str(tok, NULL));
    tcc_warning_c(warn_unsupported)("ignoring .ident %s", ident);
    next();
  }
  break;
  case TOK_ASMDIR_size:
  {
    asm_next_name();
    /* A symbol not defined yet is valid (GAS creates it); the size is
       ignored either way, so no label lookup is needed here. */
    /* XXX .size name,label2-label1 */
    if (tok < TOK_IDENT)
      expect("identifier");
    tcc_warning_c(warn_unsupported)("ignoring .size %s,*", get_tok_str(tok, NULL));
    next();
    skip(',');
    while (tok != TOK_LINEFEED && tok != ';' && tok != CH_EOF)
    {
      next();
    }
  }
  break;
  case TOK_ASMDIR_type:
  {
    Sym *sym;
    const char *newtype;
    int st_type;

    asm_next_name();
    sym = gfunc_regpair_asm_sym(get_asm_sym(tok, NULL), REGPAIR_ASM_MENTION);
    next();
    skip(',');
    if (tok == TOK_STR)
    {
      newtype = tokc.str.data;
    }
    else
    {
      if (tok == '@' || tok == '%' || tok == '#')
        next();
      newtype = get_tok_str(tok, NULL);
    }

    if (!strcmp(newtype, "function") || !strcmp(newtype, "STT_FUNC"))
    {
      if (IS_ASM_SYM(sym))
        sym->type.t = (sym->type.t & ~VT_ASM) | VT_ASM_FUNC;
      st_type = STT_FUNC;
    set_st_type:
      if (sym->c)
      {
        ElfSym *esym = elfsym(sym);
        esym->st_info = ELFW(ST_INFO)(ELFW(ST_BIND)(esym->st_info), st_type);
#ifdef TCC_TARGET_ARM_THUMB
        /* `.type X, %function` applied after X is already defined (GAS allows
           either order): set the Thumb bit now too. See asm_new_label1. */
        if (st_type == STT_FUNC && esym->st_shndx != SHN_UNDEF && esym->st_shndx < SHN_LORESERVE
            && (esym->st_value & 1) == 0)
          esym->st_value += 1;
#endif
      }
    }
    else if (!strcmp(newtype, "object") || !strcmp(newtype, "STT_OBJECT"))
    {
      st_type = STT_OBJECT;
      goto set_st_type;
    }
    else
      tcc_warning_c(warn_unsupported)("change type of '%s' from 0x%x to '%s' ignored", get_tok_str(sym->v, NULL),
                                      sym->type.t, newtype);

    next();
  }
  break;
  case TOK_ASMDIR_pushsection:
  case TOK_ASMDIR_section:
  {
    char sname[256];
    int old_nb_section = s1->nb_sections;
    int flags = SHF_ALLOC, flags_given = 0;

    tok1 = tok;
    /* XXX: support more options */
    next();
    sname[0] = '\0';
    while (tok != ';' && tok != TOK_LINEFEED && tok != ',')
    {
      if (tok == TOK_STR)
        pstrcat(sname, sizeof(sname), tokc.str.data);
      else
        pstrcat(sname, sizeof(sname), get_tok_str(tok, NULL));
      next();
    }
    if (tok == ',')
    {
      const char *p;
      flags_given = 1;
      /* skip section options */
      next();
      if (tok != TOK_STR)
        expect("string constant");
      for (p = tokc.str.data; *p; ++p)
      {
        if (*p == 'w')
          flags |= SHF_WRITE;
        if (*p == 'x')
          flags |= SHF_EXECINSTR;
      }
      next();
      if (tok == ',')
      {
        next();
        if (tok == '@' || tok == '%')
          next();
        /* On ARM GAS reads '@' as a line comment, so in
           `.section name,"aS",@progbits` the type never arrives as a token:
           the token after the ',' can already be the line terminator.  Only
           consume a type token when one is actually there, or the unconditional
           next() would swallow the first token of the next directive and the
           end-of-line check would fail. */
        if (tok != ';' && tok != TOK_LINEFEED && tok != CH_EOF)
          next();
        /* The type may be followed by further arguments: an entsize, a COMDAT
           group name and linkage (GCC emits `.section name,"aMS",%progbits,1`
           for mergeable strings and `.section name,"axG",%progbits,grp,comdat`
           for COMDAT groups).  Skip them: tcc has no COMDAT groups, and the
           section flags above are all the section needs. */
        while (tok == ',')
        {
          next();
          while (tok != ';' && tok != TOK_LINEFEED && tok != ',' && tok != CH_EOF)
            next();
        }
      }
    }
    if (!flags_given && (strcmp(sname, ".text") == 0 ||
                         strncmp(sname, ".text.", 6) == 0))
      /* No flags string: GAS derives the defaults from the name, and a
         `.text` / `.text.*` name is executable (flags "ax").  Without
         SHF_EXECINSTR a `.balign` in the section pads with 0x0000
         (`movs r0, r0`, which sets the flags) instead of nop. */
      flags |= SHF_EXECINSTR;
    /* The same for `.data` / `.data.*` ("aw") and `.bss` / `.bss.*` ("aw",
       NOBITS): the exact name or a '.'-separated prefix, `.datafoo` has no
       defaults. */
    if (!flags_given && (strcmp(sname, ".data") == 0 || strncmp(sname, ".data.", 6) == 0 ||
                         strcmp(sname, ".bss") == 0 || strncmp(sname, ".bss.", 5) == 0))
      flags |= SHF_WRITE;
    if (tok1 == TOK_ASMDIR_section)
    {
      last_text_section = cur_text_section;
      use_section(s1, sname);
    }
    else
    {
      /* push_section records the section it leaves and saves the .previous
         target on the stack itself. */
      push_section(s1, sname);
    }
    /* If we just allocated a new section reset its alignment to
       1.  new_section normally acts for GCC compatibility and
       sets alignment to PTR_SIZE.  The assembler behaves different. */
    if (old_nb_section != s1->nb_sections)
    {
      cur_text_section->sh_addralign = 1;
      cur_text_section->sh_flags = flags;
      if (!flags_given && (strcmp(sname, ".bss") == 0 || strncmp(sname, ".bss.", 5) == 0))
        cur_text_section->sh_type = SHT_NOBITS;
    }
  }
  break;
  case TOK_ASMDIR_previous:
  {
    Section *sec;
    next();
    if (!last_text_section)
      tcc_error("no previous section referenced");
    sec = cur_text_section;
    use_section1(s1, last_text_section);
    last_text_section = sec;
  }
  break;
  case TOK_ASMDIR_popsection:
    next();
    pop_section(s1);
    break;
#ifdef TCC_TARGET_I386
  case TOK_ASMDIR_code16:
  {
    next();
    s1->seg_size = 16;
  }
  break;
  case TOK_ASMDIR_code32:
  {
    next();
    s1->seg_size = 32;
  }
  break;
#endif
#ifdef TCC_TARGET_X86_64
  /* added for compatibility with GAS */
  case TOK_ASMDIR_code64:
    next();
    break;
#endif
#ifdef TCC_TARGET_RISCV64
  case TOK_ASMDIR_option:
    next();
    switch (tok)
    {
    case TOK_ASM_rvc:   /* Will be deprecated soon in favor of arch */
    case TOK_ASM_norvc: /* Will be deprecated soon in favor of arch */
    case TOK_ASM_pic:
    case TOK_ASM_nopic:
    case TOK_ASM_relax:
    case TOK_ASM_norelax:
    case TOK_ASM_push:
    case TOK_ASM_pop:
      /* TODO: unimplemented */
      next();
      break;
    case TOK_ASM_arch:
      /* TODO: unimplemented, requires extra parsing */
      tcc_error("unimp .option '.%s'", get_tok_str(tok, NULL));
      break;
    default:
      tcc_error("unknown .option '.%s'", get_tok_str(tok, NULL));
      break;
    }
    break;
#endif
  /* TODO: Implement symvar support. FreeBSD >= 14 needs this */
  case TOK_ASMDIR_symver:
    next();
    next();
    skip(',');
    next();
    skip('@');
    next();
    break;
  case TOK_ASMDIR_syntax:
    next();
    next();
    break;
  case TOK_ASMDIR_thumb:
    next();
    break;
  case TOK_ASMDIR_if:
  case TOK_ASMDIR_ifdef:
  case TOK_ASMDIR_ifndef:
  case TOK_ASMDIR_ifeq:
  case TOK_ASMDIR_ifne:
  case TOK_ASMDIR_ifc:
  case TOK_ASMDIR_ifnc:
  {
    /* GAS conditional assembly: `.if expr`, `.ifdef sym`, `.ifndef sym`,
     * `.ifeq expr`, `.ifne expr`, ...  A branch whose condition is false hands
     * over to the next one of the same chain. */
    int tok_dir = tok;
    next();
    if (!asm_cond_condition(s1, tok_dir))
      asm_skip_conditional(s1);
    break;
  }
  case TOK_ASMDIR_else:
  case TOK_ASMDIR_elsec:
  case TOK_ASMDIR_elseif:
    /* reached at the end of the branch that was taken */
    asm_skip_cond_rest();
    break;
  case TOK_ASMDIR_endif:
    next();
    break;
  case TOK_ASMDIR_cpu:
  case TOK_ASMDIR_arch:
    /* `.cpu cortex-m33` / `.arch armv7-m`: the target is fixed by the
       command line; the name lexes as several tokens because of the hyphen,
       so skip the line. */
    next();
    while (tok != ';' && tok != TOK_LINEFEED && tok != CH_EOF)
      next();
    break;
  case TOK_ASMDIR_incbin:
  {
    /* `.incbin "file"[, skip[, count]]` — the file's bytes, verbatim.  Found
       like GAS does: as given, then beside the including file, then on the
       -I path. */
    char name[1024], path[1024];
    long skip_bytes = 0, count = -1, got;
    FILE *f = NULL;
    int i;
    next();
    if (tok != TOK_STR)
      expect("file name");
    pstrcpy(name, sizeof(name), tokc.str.data);
    next();
    if (tok == ',')
    {
      next();
      skip_bytes = asm_int_expr(s1);
      if (tok == ',')
      {
        next();
        count = asm_int_expr(s1);
      }
    }
    pstrcpy(path, sizeof(path), name);
    f = fopen(name, "rb");
    if (!f && !IS_ABSPATH(name))
    {
      const char *slash = strrchr(file->filename, '/');
      int dl = slash ? (int)(slash + 1 - file->filename) : 0;
      if (dl >= (int)sizeof(path))
        dl = sizeof(path) - 1;
      memcpy(path, file->filename, dl);
      path[dl] = '\0';
      pstrcat(path, sizeof(path), name);
      f = fopen(path, "rb");
    }
    for (i = 0; !f && !IS_ABSPATH(name) && i < s1->nb_include_paths; i++)
    {
      pstrcpy(path, sizeof(path), s1->include_paths[i]);
      pstrcat(path, sizeof(path), "/");
      pstrcat(path, sizeof(path), name);
      f = fopen(path, "rb");
    }
    if (!f)
      tcc_error("can't find .incbin file '%s'", name);
    /* A dependency like an #include (-MD), so an edited blob rebuilds. */
    if (s1->gen_deps)
      dynarray_add(&s1->target_deps, &s1->nb_target_deps, tcc_strdup(path));
    if (skip_bytes > 0 && fseek(f, skip_bytes, SEEK_SET) != 0)
      tcc_error(".incbin: can't skip %ld bytes in '%s'", skip_bytes, path);
    {
      /* Per chunk what g() does per byte: nothing under nocode_wanted, only
         advance ind in a dry run, else write and advance. */
      char *buf = tcc_malloc(65536);
      for (;;)
      {
        long want = 65536;
        if (count >= 0 && count < want)
          want = count;
        if (want == 0)
          break;
        got = (long)fread(buf, 1, want, f);
        if (!nocode_wanted)
        {
          if (!tcc_gen_machine_dry_run_is_active())
          {
            if (ind + got > cur_text_section->data_allocated)
              section_realloc(cur_text_section, ind + got);
            memcpy(cur_text_section->data + ind, buf, got);
          }
          ind += got;
        }
        if (count >= 0)
          count -= got;
        if (got < want)
          break;
      }
      tcc_free(buf);
    }
    fclose(f);
    if (count > 0)
      tcc_error(".incbin: '%s' is shorter than the requested count", path);
    break;
  }
#ifdef TCC_TARGET_ARM
  case TOK_ASMDIR_fpu:
  {
    /* `.fpu <name>` — enable the named FP unit's instruction encodings.
       The name (e.g. fpv5-sp-d16) lexes as several tokens because of the
       hyphens, so rebuild it the same way `.section` rebuilds its name. */
    char fpu_name[64];
    next();
    fpu_name[0] = '\0';
    while (tok != ';' && tok != TOK_LINEFEED && tok != CH_EOF)
    {
      if (tok == TOK_STR)
        pstrcat(fpu_name, sizeof(fpu_name), tokc.str.data);
      else
        pstrcat(fpu_name, sizeof(fpu_name), get_tok_str(tok, NULL));
      next();
    }
    tcc_asm_set_fpu(fpu_name);
  }
  break;
#endif
  case TOK_ASMDIR_thumb_func:
    next();
    /* GAS accepts both `.thumb_func` (affects next label) and
       `.thumb_func <symbol>` (marks the given symbol as Thumb). */
    if (tok == TOK_LINEFEED || tok == ';')
      s1->thumb_func = 1;
    else
    {
      s1->thumb_func = tok;
      next();
    }
    break;
  case TOK_ASMDIR_eabi_attribute:
    /* `.eabi_attribute N, V`: a Tag_FP_FAST-style attribute the linker reads.
       tcc does not use them, so the arguments are skipped. */
    next();
    while (tok != ';' && tok != TOK_LINEFEED && tok != CH_EOF)
      next();
    break;
  case TOK_ASMDIR_fnstart:
  case TOK_ASMDIR_fnend:
  case TOK_ASMDIR_save:
  case TOK_ASMDIR_setfp:
  case TOK_ASMDIR_cantunwind:
    /* The ARM EH pseudo-ops describing a function's unwind info: tcc emits its
       own tables, so these are recognised and their arguments skipped. */
    next();
    while (tok != ';' && tok != TOK_LINEFEED && tok != CH_EOF)
      next();
    break;
  case TOK_ASMDIR_ltorg:
  case TOK_ASMDIR_pool:
    /* GAS dumps the literal pool it has been collecting here.  tcc's ARM backend
       keeps its own pool and flushes it itself, and a hand-written
       `ldr Rt, =expr` emits its literal word inline, so there is nothing to
       dump at this point. */
    next();
    break;
  default:
    tcc_error("unknown assembler directive '.%s'", get_tok_str(tok, NULL));
    break;
  }
}

/* assemble a file */
static int tcc_assemble_internal(TCCState *s1, int do_preprocess, int global)
{
  int opcode;
  int saved_parse_flags = parse_flags;
  asm_defer_diff = 0; /* an error may have left it set */

  parse_flags = PARSE_FLAG_ASM_FILE | PARSE_FLAG_TOK_STR;
  if (do_preprocess)
    parse_flags |= PARSE_FLAG_PREPROCESS;
  for (;;)
  {
    next();

    if (tok == TOK_EOF)
      break;
    tcc_debug_line(s1);
    parse_flags |= PARSE_FLAG_LINEFEED; /* XXX: suppress that hack */
  redo:
    asm_join_dollar_name(); /* `$g:' */
    if (tok == '#')
    {
      /* horrible gas comment */
      while (tok != TOK_LINEFEED)
        next();
    }
    else if (tok >= TOK_ASMDIR_FIRST && tok <= TOK_ASMDIR_LAST)
    {
      asm_parse_directive(s1, global);
    }
    else if (tok == TOK_PPNUM)
    {
      const char *p;
      int n;
      p = tokc.str.data;
      n = strtoul(p, (char **)&p, 10);
      if (*p != '\0')
        expect("':'");
      /* new local label */
      asm_new_label(s1, asm_get_local_label_name(s1, n), 1);
      next();
      skip(':');
      goto redo;
    }
    else if (tok >= TOK_IDENT)
    {
      /* instruction or label */
      opcode = tok;
      next();
      if (tok == ':')
      {
        /* new label */
        asm_new_label(s1, opcode, 0);
        next();
        goto redo;
      }
      else if (tok == '=')
      {
        set_symbol(s1, opcode);
        goto redo;
      }
      else
      {
        /* check for macro expansion */
        AsmMacro *m = asm_macro_find(opcode);
        if (m)
        {
          /* expand macro */
          TokenString *arg_strs[ASM_MACRO_MAX_ARGS];
          TokenString *expanded;
          const int *body_ptr;
          int arg_count = 0;
          int i, t;
          CValue cv;
          /* the value \@ of this expansion takes: the count of expansions so
           * far, and this expansion is the next one (GAS counts every macro
           * execution, nested ones included) */
          unsigned invocation = asm_macro_count++;

          /* initialize arg_strs */
          for (i = 0; i < ASM_MACRO_MAX_ARGS; i++)
            arg_strs[i] = NULL;

          /* collect arguments - each argument can be multiple tokens */
          while (tok != TOK_LINEFEED && tok != ';' && tok != CH_EOF)
          {
            if (arg_count >= m->nb_args)
              tcc_error("too many arguments for macro '%s'", get_tok_str(m->name, NULL));
            arg_strs[arg_count] = tok_str_alloc();
            /* The last parameter, when `:vararg`, takes every remaining
             * argument: keep the commas too, so `\a` in the body stands for
             * the whole rest of the call line, as GAS collects it. */
            int is_vararg = m->nb_args > 0 && arg_count == m->nb_args - 1 && m->vararg[arg_count];
            /* collect tokens until comma or end of line */
            while ((is_vararg || tok != ',') && tok != TOK_LINEFEED && tok != ';' && tok != CH_EOF)
            {
              tok_str_add_tok(arg_strs[arg_count]);
              next();
            }
            tok_str_add(arg_strs[arg_count], TOK_EOF);
            arg_count++;
            if (tok == ',')
              next();
          }
          /* an argument the call omits takes the parameter's default value, or
           * an empty argument when it has none, as GAS passes it; only a `:req`
           * parameter must be given. */
          for (i = arg_count; i < m->nb_args; i++)
          {
            if (m->req[i])
              tcc_error("required argument '%s' of macro '%s' is missing",
                        get_tok_str(m->args[i], NULL), get_tok_str(m->name, NULL));
            if (m->defs[i])
            {
              arg_strs[i] = m->defs[i]; /* the macro's own tokens */
            }
            else
            {
              arg_strs[i] = tok_str_alloc();
              tok_str_add(arg_strs[i], TOK_EOF);
            }
          }

          /* build expanded token string with argument substitution */
          expanded = tok_str_alloc();
          body_ptr = tok_str_buf(m->body);
          /* GAS substitutes an argument as text: a word next to a substitution
           * joins with it (`.byte 5\b` with b=2 is `.byte 52`).  The token
           * stream has no whitespace, so a word is joined with the word
           * before or after a substitution, not with a word inside the same
           * argument or body run: allow_merge is set only at a substitution
           * boundary (the first token of a substituted argument, and the
           * token after one).  A join replaces the last emitted word token
           * with the single token its two spellings make. */
          {
            int prev_start = 0; /* expanded->len before the last word token */
            int prev_tok = 0;
            int have_prev_word = 0;
            int allow_merge = 0;
            CString prev_spell;
            cstr_new_s(&prev_spell);
#define ASM_EMIT(t_, cv_, merge_) \
            do { \
              if ((merge_) && have_prev_word && asm_macro_word_tok(t_)) { \
                asm_macro_word_spelling(t_, cv_, &prev_spell); \
                cstr_ccat(&prev_spell, '\0'); \
                expanded->len = prev_start; \
                if (prev_tok == TOK_PPNUM) { \
                  CValue _ncv; \
                  _ncv.str.data = prev_spell.data; \
                  _ncv.str.size = prev_spell.size; \
                  tok_str_add2(expanded, TOK_PPNUM, &_ncv); \
                } else { \
                  prev_tok = tok_alloc_const(prev_spell.data); \
                  tok_str_add2(expanded, prev_tok, cv_); \
                } \
              } else { \
                prev_start = expanded->len; \
                tok_str_add2(expanded, t_, cv_); \
                if (asm_macro_word_tok(t_)) { \
                  prev_tok = t_; \
                  cstr_reset(&prev_spell); \
                  asm_macro_word_spelling(t_, cv_, &prev_spell); \
                  have_prev_word = 1; \
                } else { \
                  have_prev_word = 0; \
                } \
              } \
              allow_merge = 0; \
            } while (0)
            for (;;)
            {
            tok_get(&t, &body_ptr, &cv);
            if (t == TOK_EOF)
              break;
            /* skip line number tokens */
            if (t == TOK_LINENUM)
            {
              continue;
            }
            /* a '\t' marker: the body wrote whitespace before this token, so
             * it does not join with a substitution before it */
            if (t == '\t')
            {
              have_prev_word = 0;
              allow_merge = 0;
              continue;
            }
            if (t == '\\')
            {
              /* GAS-style \arg: substitute the next token only when it
               * names a macro argument; anything else (including a bare
               * identifier that shares an argument's name) is copied */
              CValue bcv;
              int bt;
              tok_get(&bt, &body_ptr, &bcv);
              while (bt == TOK_LINENUM) /* the name opened a line */
                tok_get(&bt, &body_ptr, &bcv);
              if (bt == TOK_EOF)
              {
                ASM_EMIT('\\', &cv, 0);
                break;
              }
              if (bt == '@')
              {
                /* GAS's \@: the macro invocation counter.  Emit it as the
                 * number token the expression parser reads (TOK_PPNUM, its
                 * text NUL-terminated and the size counting it, as the
                 * tokenizer carries it). */
                char num[16];
                CValue ncv;
                int n = snprintf(num, sizeof num, "%u", invocation);
                ncv.str.data = num;
                ncv.str.size = n + 1;
                ASM_EMIT(TOK_PPNUM, &ncv, 1);
                allow_merge = 1;
                continue;
              }
              /* GAS's empty separator \(): expands to nothing. */
              if (bt == '(')
              {
                int ct;
                CValue ccv;
                tok_get(&ct, &body_ptr, &ccv);
                if (ct == ')')
                  continue;
                /* not the empty separator: copy '\' and the tokens read */
                ASM_EMIT('\\', &cv, 0);
                ASM_EMIT(bt, &bcv, 0);
                if (ct == TOK_EOF)
                  break;
                ASM_EMIT(ct, &ccv, 0);
                have_prev_word = 0;
                continue;
              }
              for (i = 0; i < m->nb_args; i++)
              {
                if (bt == m->args[i])
                {
                  /* substitute with argument tokens */
                  const int *arg_ptr = tok_str_buf(arg_strs[i]);
                  int at;
                  CValue acv;
                  {
                    int first = 1;
                    for (;;)
                    {
                      tok_get(&at, &arg_ptr, &acv);
                      if (at == TOK_EOF)
                        break;
                      if (at == TOK_LINENUM)
                        continue;
                      ASM_EMIT(at, &acv, first);
                      first = 0;
                    }
                  }
                  allow_merge = 1;
                  goto next_body_tok;
                }
              }
              /* not an argument reference: copy '\' and the token */
              ASM_EMIT('\\', &cv, 0);
              ASM_EMIT(bt, &bcv, 0);
              have_prev_word = 0;
              continue;
            }
            /* a string of the body: substitute \arg in its text */
            if (t == TOK_PPSTR)
            {
              asm_macro_subst_string(m, arg_strs, expanded, &cv);
              have_prev_word = 0;
              allow_merge = 0;
              continue;
            }
            /* not an argument reference, copy token as-is */
            ASM_EMIT(t, &cv, allow_merge);
          next_body_tok:;
            }
#undef ASM_EMIT
            cstr_free_s(&prev_spell);
          }
          tok_str_add(expanded, TOK_EOF);

          /* execute expanded macro */
          begin_macro(expanded, 1);
          tcc_assemble_internal(s1, (parse_flags & PARSE_FLAG_PREPROCESS), global);
          end_macro();

          /* free arg strings: the ones this call built.  A default value is the
           * macro's own token string and stays. */
          for (i = 0; i < m->nb_args; i++)
          {
            if (arg_strs[i] && arg_strs[i] != m->defs[i])
              tok_str_free(arg_strs[i]);
          }
          /* skip end-of-line check, continue to next iteration */
          parse_flags &= ~PARSE_FLAG_LINEFEED;
          continue;
        }
        else
        {
          asm_opcode(s1, opcode);
        }
      }
    }
    /* end of line */
    if (tok != ';' && tok != TOK_LINEFEED)
      expect("end of line");
    parse_flags &= ~PARSE_FLAG_LINEFEED; /* XXX: suppress that hack */
  }

  parse_flags = saved_parse_flags;
  return 0;
}

/* Assemble the current file */
ST_FUNC int tcc_assemble(TCCState *s1, int do_preprocess)
{
  int ret;
#ifdef TCC_TARGET_ARM
  arm_init(s1);
#endif
  tcc_debug_start(s1);
  /* default section is text */
  cur_text_section = text_section;
  ind = cur_text_section->data_offset;
  nocode_wanted = 0;
  ret = tcc_assemble_internal(s1, do_preprocess, 1);
  cur_text_section->data_offset = ind;
  asm_resolve_pending_sets(0); /* the file may still define a target: tcc_asm_end_file finishes them */
  asm_resolve_label_diffs(0);
#ifdef TCC_TARGET_ARM
  tcc_asm_resolve_symbolic_immediates();
#endif
  tcc_debug_end(s1);
  return ret;
}

/********************************************************************/
/* GCC inline asm support */

/* assemble the string 'str' in the current C compilation unit without
   C preprocessing. */
/* what tcc_assemble_inline changed, for an error in the text
   (asm_inline_recover) */
static const int *asm_inline_macro_ptr;
static int asm_inline_dotid, asm_inline_dolid, asm_inline_parse_flags;

static void tcc_assemble_inline(TCCState *s1, const char *str, int len, int global)
{
  const int *saved_macro_ptr = macro_ptr;
  int dotid = set_idnum('.', IS_ID);
#ifndef TCC_TARGET_RISCV64
  int dolid = set_idnum('$', IS_NUM); /* inside a name; at its start: asm_join_dollar_name */
  asm_inline_dolid = dolid;
#endif

  asm_inline_macro_ptr = saved_macro_ptr;
  asm_inline_dotid = dotid;
  asm_inline_parse_flags = parse_flags;
  tcc_open_bf(s1, ":asm:", len);
  memcpy(file->buffer, str, len);
  macro_ptr = NULL;
  s1->asm_inline = 1; /* an error in the text: recover.c may go on */
  tcc_assemble_internal(s1, 0, global);
  asm_resolve_pending_sets(0); /* the file may still define a target: tcc_asm_end_file finishes them */
  asm_resolve_label_diffs(0);
#ifdef TCC_TARGET_ARM
  tcc_asm_resolve_symbolic_immediates();
#endif
  s1->asm_inline = 0;
  tcc_close();

#ifndef TCC_TARGET_RISCV64
  set_idnum('$', dolid);
#endif
  set_idnum('.', dotid);
  macro_ptr = saved_macro_ptr;
}

/* An error in an asm statement's text: the C parse is put back as
   tcc_assemble_inline would have (the error is said and the statement's
   function, compiled, has an error: recover.c) */
ST_FUNC void asm_inline_recover(void)
{
  TCCState *s1 = tcc_state;
  if (!s1->asm_inline)
    return;
  s1->asm_inline = 0;
  while (file && !strcmp(file->filename, ":asm:"))
    tcc_close();
#ifndef TCC_TARGET_RISCV64
  set_idnum('$', asm_inline_dolid);
#endif
  set_idnum('.', asm_inline_dotid);
  macro_ptr = asm_inline_macro_ptr;
  parse_flags = asm_inline_parse_flags;
  tok = ';'; /* where the asm statement was read up to */
}

/* find a constraint by its number or id (gcc 3 extended
   syntax). return -1 if not found. Return in *pp in char after the
   constraint */
ST_FUNC int find_constraint(ASMOperand *operands, int nb_operands, const char *name, const char **pp)
{
  int index;
  TokenSym *ts;
  const char *p;

  if (isnum(*name))
  {
    index = 0;
    while (isnum(*name))
    {
      index = (index * 10) + (*name) - '0';
      name++;
    }
    if ((unsigned)index >= nb_operands)
      index = -1;
  }
  else if (*name == '[')
  {
    name++;
    p = strchr(name, ']');
    if (p)
    {
      ts = tok_alloc(name, p - name);
      for (index = 0; index < nb_operands; index++)
      {
        if (operands[index].id == ts->tok)
          goto found;
      }
      index = -1;
    found:
      name = p + 1;
    }
    else
    {
      index = -1;
    }
  }
  else
  {
    index = -1;
  }
  if (pp)
    *pp = name;
  return index;
}

/* The explicit operands are stored first, followed by the goto labels.  GCC
 * additionally numbers one hidden input for each '+' output, after all the
 * explicit inputs and before the labels.  Keep that numbering out of the
 * operand array, but account for it when resolving a numeric reference. */
static int asm_plus_outputs(ASMOperand *operands, int nb_outputs, int *indices)
{
  int n = 0;

  for (int i = 0; i < nb_outputs; i++)
  {
    const char *p = operands[i].constraint;
    int is_rw = 0;

    while (*p == '=' || *p == '&' || *p == '+' || *p == '%')
    {
      if (*p == '+')
        is_rw = 1;
      p++;
    }
    if (is_rw)
    {
      if (indices)
        indices[n] = i;
      n++;
    }
  }
  return n;
}

/* Resolve a reference in an asm template.  nb_operands is the number of
 * explicit outputs and inputs; the labels follow them in the array.  A
 * numeric reference to a hidden '+' input names that output, while a numeric
 * %l reference names a label after all hidden inputs. */
static int find_asm_operand(ASMOperand *operands, int nb_operands, int nb_outputs, int nb_labels,
                            const char *name, const char **pp, int modifier)
{
  int plus_outputs[MAX_ASM_OPERANDS];
  int nplus = asm_plus_outputs(operands, nb_outputs, plus_outputs);
  int label_start = nb_operands + nplus;
  int index;

  if (isnum(*name))
  {
    const char *p = name;

    index = 0;
    while (isnum(*p))
    {
      index = index * 10 + (*p) - '0';
      p++;
    }
    if (pp)
      *pp = p;

    if (modifier == 'l')
    {
      if (index < label_start || index >= label_start + nb_labels)
        index = -1;
      else
        index = nb_operands + index - label_start;
    }
    else if (index >= nb_operands && index < label_start)
    {
      /* A hidden input is the input half of its '+' output. */
      index = plus_outputs[index - nb_operands];
    }
    else if (index >= nb_operands)
    {
      /* A label is only a value through its 'l' modifier. */
      index = -1;
    }
  }
  else
  {
    index = find_constraint(operands, nb_operands + nb_labels, name, pp);
    if (index >= 0 && ((modifier == 'l' && index < nb_operands) ||
                       (modifier != 'l' && index >= nb_operands)))
      index = -1;
  }
  return index;
}

/* Is C an operand modifier letter (`%k0')? */
static int asm_operand_modifier(int c)
{
  /* P in GCC would add "@PLT" to symbol refs in PIC mode,
     and make literal operands not be decorated with '$'.  */
  if (c && strchr("cnbwhkqlP", c))
    return 1;
#if defined(TCC_TARGET_RISCV64)
  return c == 'z';
#elif defined(TCC_TARGET_ARM)
  /* the low and the high word of a 64-bit value, and its second register */
  return c == 'Q' || c == 'R' || c == 'H';
#else
  return 0;
#endif
}

static void subst_asm_operands(ASMOperand *operands, int nb_operands, int nb_outputs, int nb_labels,
                               CString *out_str, const char *str)
{
  int c, index, modifier;
  ASMOperand *op;
  SValue sv;

  for (;;)
  {
    c = *str++;
    if (c == '%')
    {
      if (*str == '%')
      {
        str++;
        goto add_char;
      }
      modifier = 0;
      if (asm_operand_modifier(*str))
        modifier = *str++;
      index = find_asm_operand(operands, nb_operands, nb_outputs, nb_labels, str, &str, modifier);
      if (index < 0)
        tcc_error("invalid operand reference after %%");
      op = &operands[index];
      if (modifier == 'l')
      {
        cstr_cat(out_str, get_tok_str(op->is_label, NULL), -1);
      }
      else
      {
        sv = *op->vt;
        if (op->x87_slot)
        {
          cstr_cat(out_str, op->x87_slot == 1 ? "%st" : "%st(1)", -1);
          continue;
        }
        if (op->xmm_reg >= 0)
        {
          cstr_printf(out_str, "%%xmm%d", op->xmm_reg);
          continue;
        }
        if (op->vfp_reg >= 0)
        {
          cstr_printf(out_str, "%c%d", op->vfp_double ? 'd' : 's', op->vfp_reg);
          continue;
        }
        if (op->reg >= 0)
        {
          sv.r = op->reg;
          if (op->is_memory)
            sv.r |= VT_LVAL;
        }
#ifdef TCC_TARGET_ARM
        if ((modifier == 'R' || modifier == 'H') && op->reg >= 0 && !op->is_memory && !op->reg_pair)
          tcc_error("%%%c names the second register of a 64-bit operand", modifier);
#endif
        subst_asm_operand(out_str, &sv, modifier);
      }
    }
    else
    {
    add_char:
      cstr_ccat(out_str, c);
      if (c == '\0')
        break;
    }
  }
}

/* The errors of an asm statement's operands that need no code: the
   constraints (asm_check_constraints) and the operand references in its
   text (subst_asm_operands') */
static void asm_check_operands(ASMOperand *operands, int nb_operands, int nb_outputs, int nb_labels, const char *str)
{
  asm_check_constraints(operands, nb_operands, nb_outputs);
  for (; *str; str++)
  {
    int modifier = 0;

    if (*str != '%')
      continue;
    if (str[1] == '%')
    {
      str++;
      continue;
    }
    str++;
    if (asm_operand_modifier(*str))
      modifier = *str++;
    if (find_asm_operand(operands, nb_operands, nb_outputs, nb_labels, str, NULL, modifier) < 0)
      tcc_error("invalid operand reference after %%");
    str--;
  }
}

/* Does this asm's text name operand IDX with one of the modifiers in MODS (any
   way at all when MODS is NULL)?  The walk is the one asm_check_operands does,
   stopped at the operand it resolves to. */
static int asm_text_names(ASMOperand *operands, int nb_operands, int nb_outputs, int nb_labels, const char *str,
                          int idx, const char *mods)
{
  for (; *str; str++)
  {
    int modifier = 0;

    if (*str != '%')
      continue;
    if (str[1] == '%')
    {
      str++;
      continue;
    }
    str++;
    if (asm_operand_modifier(*str))
      modifier = *str++;
    if ((!mods || (modifier && strchr(mods, modifier))) &&
        find_asm_operand(operands, nb_operands, nb_outputs, nb_labels, str, NULL, modifier) == idx)
      return 1;
    str--;
  }
  return 0;
}

/* Does this asm's text branch to the label operand at index IDX?  `%l[..]' is
   the only way a statement can name one of its own labels, so a label its text
   does not name cannot be reached from the asm: no output store is missing on
   such an edge, and no stub is laid out for it (asm_out_edge_stubs). */
static int asm_text_reaches_label(ASMOperand *operands, int nb_operands, int nb_outputs, int nb_labels,
                                  const char *str, int idx)
{
  return asm_text_names(operands, nb_operands, nb_outputs, nb_labels, str, idx, NULL);
}

/* An operand whose text names its second register needs a pair even where a
   single register would satisfy the constraint (a 64-bit input). */
static void asm_mark_named_pairs(ASMOperand *operands, int nb_operands, int nb_outputs, int nb_labels, const char *str)
{
#ifdef TCC_TARGET_ARM
  for (int i = 0; i < nb_operands; i++)
    operands[i].names_pair = asm_text_names(operands, nb_operands, nb_outputs, nb_labels, str, i, "RH");
#endif
}

/* Define the assembler symbol NAME — created with the statement that references
 * it (asm_instr) — at the current code position.  Not asm_new_label: a symbol
 * this compiler already laid out once must keep its ELF identity, or the
 * relocation the branch to it got would name another symbol. */
static void asm_def_label_here(int name)
{
  Sym *sym = asm_label_find(name);
  ElfSym *esym;
  if (!sym)
    return;
  if (!sym->c)
    put_extern_sym2(sym, SHN_UNDEF, 0, 0, 1);
  esym = elfsym(sym);
  if (!esym)
    return;
  esym->st_shndx = cur_text_section->sh_num;
  esym->st_value = ind + TCC_FUNC_ADDR_BIAS;
}

#if defined(TCC_TARGET_X86_64) || defined(TCC_TARGET_I386)
#define ASM_BRANCH "jmp"
#elif defined(TCC_TARGET_RISCV64)
#define ASM_BRANCH "j"
#else
#define ASM_BRANCH "b"
#endif

/* One unconditional branch to NAME, assembled at the current position.  The target is a
 * symbol this compiler defines later, so the assembler leaves a relocation. */
static void asm_branch_to(int name)
{
  char line[64];
  int n = snprintf(line, sizeof line, ASM_BRANCH " %s\n", get_tok_str(name, NULL));
  tcc_assemble_inline(tcc_state, line, n, 0);
}

/* An `asm goto` with outputs stores them after the asm body, but its branches
 * to the labels leave from inside that body: on such an edge the C variable
 * kept the value the asm never wrote (docs/bugs/
 * asm-goto-output-not-stored-on-jump-edge.md).  Route each label edge the asm
 * can take (asm_text_reaches_label) through a stub that repeats the stores
 * before reaching the label, and let the fall-through jump over the stubs:
 *
 *     <asm body>  b <stub_k>      (the user's own branch, %l[L])
 *     b <join>                    (fall-through)
 *   <stub_k>: <output stores>  b <label_k>
 *   <join>:   <output stores>     (the C code after the statement)
 *
 * A label its text never names has no stub: nothing branches to it from the
 * asm, and a statement with no stub emits exactly what it did before.
 * The registers the asm wrote are untouched between its body and a stub: only
 * branches come between them, and the constraint solver already kept the
 * registers of live values out of the outputs. */
static void asm_out_edge_stubs(ASMOperand *operands, int nb_operands, int nb_outputs, int nb_labels,
                               uint8_t *clobber_regs, int out_reg, int out_join)
{
#if defined(TCC_TARGET_ARM_THUMB)
  /* The prolog's STMDB left saved_regset below SP, and every output-store
   * block -- each stub below and the caller's fall-through asm_gen_code --
   * computes its SP-relative homes against that SP.  Each block's epilogue
   * (asm_gen_code) clears asm_save_sp_bias after its own LDMIA, which is
   * right for the code after the statement, but would leave the next block
   * of another edge computing its offsets 4 * popcount(saved_regset) too
   * low (docs/bugs/asm-goto-stubs-zero-sp-bias.md).  So re-arm the bias
   * before every block, the last one for the caller's fall-through. */
  extern int asm_save_sp_bias;
  const int saved_sp_bias = asm_save_sp_bias;
#endif
  asm_branch_to(out_join);
  for (int k = 0; k < nb_labels; k++)
  {
    const ASMOperand *op = &operands[nb_operands + k];
    if (!op->label_goto)
      continue; /* its name was not set: no stub for this label (asm_instr) */
    asm_def_label_here(op->is_label); /* where the asm's branch lands */
    /* A fresh start: the stores of the other edge are not this path's history.
     * A strldr cache entry from the fall-through copy would let this one be
     * dropped, and the label's path would store nothing. */
    tcc_gen_machine_mov_equiv_reset();
    tcc_gen_machine_strldr_cache_reset();
#if defined(TCC_TARGET_ARM_THUMB)
    asm_save_sp_bias = saved_sp_bias;
#endif
    asm_gen_code(operands, nb_operands, nb_outputs, 1, clobber_regs, out_reg);
    asm_branch_to(op->label_goto);
  }
#if defined(TCC_TARGET_ARM_THUMB)
  asm_save_sp_bias = saved_sp_bias; /* the caller's fall-through stores */
#endif
  asm_def_label_here(out_join);
  tcc_gen_machine_mov_equiv_reset();
  tcc_gen_machine_strldr_cache_reset();
}

/* A register output to a byte-reversed (big-endian scalar_storage_order)
   member: the asm works in native order, so it writes elsewhere and the value
   is stored into the member after the statement. */
static int asm_output_needs_swap(const ASMOperand *op)
{
  const SValue *ov = op->vt;
  const char *cstr = op->constraint;

  if (!ov || !(ov->r & VT_LVAL) || (ov->type.t & VT_ARRAY))
    return 0;
  /* a bit-field says it by its member (gv, vstore) */
  if (!ov->sso_reversed && !((ov->type.t & VT_BITFIELD) && ov->type.ref && ov->type.ref->a.sso_be))
    return 0;
  while (*cstr == '=' || *cstr == '&' || *cstr == '+' || *cstr == '%')
    ++cstr;
  return !strpbrk(cstr, "mQoV");
}

/* The outputs written elsewhere, for the store back into their members. */
typedef struct AsmSsoOutputs
{
  SValue orig[MAX_ASM_OPERANDS];
  ASMOperand *operands;
  int nb_outputs;
  uint8_t redirect[MAX_ASM_OPERANDS];
} AsmSsoOutputs;

static void asm_store_sso_outputs(void *arg)
{
  AsmSsoOutputs *o = arg;
  int i;

  for (i = 0; i < o->nb_outputs; ++i)
  {
    if (!o->redirect[i])
      continue;
    vpushv(&o->orig[i]);
    vpushv(o->operands[i].vt);
    vstore(); /* swaps */
    vpop();
  }
}

/* Lower a fully parsed GCC-style inline asm block.
 * This is shared between the classic front-end path and IR codegen.
 */
ST_FUNC void tcc_asm_emit_inline(ASMOperand *operands, int nb_operands, int nb_outputs, int nb_labels,
                                 uint8_t *clobber_regs, const uint8_t *reserved_regs, const char *asm_str, int asm_len,
                                 int must_subst, int out_join)
{
  int out_reg;
  Section *sec;
  CString astr, astr1;

  if (!operands)
    tcc_error("tcc_asm_emit_inline: NULL operands");
  if (!asm_str || asm_len < 0)
    tcc_error("tcc_asm_emit_inline: invalid asm string");

  if (must_subst)
    asm_mark_named_pairs(operands, nb_operands, nb_outputs, nb_labels, asm_str);
  /* compute constraints */
  asm_compute_constraints(operands, nb_operands, nb_outputs, clobber_regs, reserved_regs, &out_reg);

  /* generate loads -- before the substitution: the prolog's register saves
   * move SP, and an SP-based memory operand has to account for them */
  asm_gen_code(operands, nb_operands, nb_outputs, 0, clobber_regs, out_reg);

  cstr_new_s(&astr);
  cstr_cat(&astr, asm_str, asm_len + 1);

  /* substitute operands in the asm string */
  if (must_subst)
  {
    cstr_new_s(&astr1);
    cstr_cat(&astr1, astr.data, astr.size);
    cstr_reset(&astr);
    subst_asm_operands(operands, nb_operands, nb_outputs, nb_labels, &astr, astr1.data);
    cstr_free_s(&astr1);
  }

  /* We don't allow switching section within inline asm to bleed out. */
  sec = cur_text_section;
  tcc_assemble_inline(tcc_state, astr.data, astr.size - 1, 0);
  if (sec != cur_text_section)
  {
    tcc_warning("inline asm tries to change current section");
    use_section1(tcc_state, sec);
  }

  /* the label edges this asm can take run through the output stubs; the
   * fall-through jumps over them to the stores below (OUT_JOIN is that jump's
   * target, 0 when the statement laid out no stub) */
  if (out_join && nb_labels > 0 && nb_outputs > 0)
    asm_out_edge_stubs(operands, nb_operands, nb_outputs, nb_labels, clobber_regs, out_reg, out_join);

  /* store output values */
  asm_gen_code(operands, nb_operands, nb_outputs, 1, clobber_regs, out_reg);

  cstr_free_s(&astr);
}

static void maybe_substitute_inline_const_arg(SValue *sv)
{
  if (!tcc_state->in_inline_expansion)
    return;
  if ((sv->r & (VT_VALMASK | VT_LVAL)) != (VT_LOCAL | VT_LVAL))
    return;

  for (int i = 0; i < tcc_state->inline_const_arg_count; i++)
  {
    if (tcc_state->inline_const_args[i].vreg == sv->vr && tcc_state->inline_const_args[i].stack_offset == sv->c.i)
    {
      *sv = tcc_state->inline_const_args[i].value;
      return;
    }
  }
}

static void parse_asm_operands(ASMOperand *operands, int *nb_operands_ptr, int is_output)
{
  ASMOperand *op;
  int nb_operands;
  char *astr;

  /* An empty list is legal and may be closed at once: the output list can be
   * empty before ')' (asm("nop" : )) or before a second ':' (asm("nop" : :)),
   * and the input list can be empty before ')' (asm("" : "=r"(y) : )).  Only
   * ':' means "empty list"; with ')' the list stays empty and the caller goes
   * on. */
  if (tok != ':' && tok != ')')
  {
    nb_operands = *nb_operands_ptr;
    for (;;)
    {
      if (nb_operands >= MAX_ASM_OPERANDS)
        tcc_error("too many asm operands");
      op = &operands[nb_operands++];
      op->id = 0;
      op->reg = -1;
      op->x87_slot = 0;
      op->xmm_reg = -1;
      op->vfp_reg = -1;
      op->vfp_double = 0;
      if (tok == '[')
      {
        next();
        if (tok < TOK_IDENT)
          expect("identifier");
        op->id = tok;
        next();
        skip(']');
      }
      astr = parse_mult_str("string constant")->data;
      pstrcpy(op->constraint, sizeof op->constraint, astr);
      skip('(');
      gexpr();
      /* Only input operands may take the inlined constant argument.  An output
       * operand must stay an lvalue (test_lvalue() below), and the operand's
       * current value is what the asm must see -- the call.c side already drops
       * the map entry when the body writes the parameter, so a surviving entry
       * means the value still equals the argument.
       * A memory constraint ("m" and kin, see asm_instr's marker loop) hands
       * the asm the OBJECT: it must stay an lvalue with an address, never the
       * constant -- the template would print an immediate where an address
       * belongs ("bad expression syntax"). */
      if (!is_output)
      {
        const char *c = op->constraint;
        while (*c == '=' || *c == '&' || *c == '+' || *c == '%')
          ++c;
        if (!strpbrk(c, "mQoV"))
          maybe_substitute_inline_const_arg(vtop);
      }
#ifdef CONFIG_TCC_BCHECK
      /* -b: checked now, before the asm's operands are set up (a call in
         the middle of them breaks the operand registers) */
      if (vtop->r & VT_MUSTBOUND)
        gbound();
#endif
      /* Record a local register variable's register now, while its Sym is in
       * scope: by the time the IR lowers the asm the value may live in any
       * register (or be spilled) and the function's locals have been popped. */
      op->regvar = 0;
      if (vtop->sym && (vtop->r & (VT_VALMASK | VT_LVAL)) == (VT_LOCAL | VT_LVAL) && !(vtop->sym->r & VT_PARAM) &&
          (vtop->sym->r & VT_VALMASK) < VT_CONST)
        op->regvar = 1 + (vtop->sym->r & VT_VALMASK);
      if (is_output)
      {
        if (!(vtop->type.t & VT_ARRAY))
          test_lvalue();
      }
      else
      {
        /* we want to avoid LLOCAL case, except when the 'm'
           constraint is used. Note that it may come from
           register storage, so we need to convert (reg)
           case */
        if (!strpbrk(op->constraint, "mQoV") &&
            (((vtop->r & VT_LVAL) && ((vtop->r & VT_VALMASK) == VT_LLOCAL || (vtop->r & VT_VALMASK) < VT_CONST)) ||
             (vtop->type.t & VT_BITFIELD)))
        {
          /* A bit-field must be extracted here too, not only when it lives in
           * a register: a global's bit-field is a VT_CONST lvalue, so the
           * condition above leaves it as the raw word that holds it and the
           * asm operand sees the whole storage unit instead of the field.
           * gv(RC_INT) does the shift/mask (or the packed load). */
          gv(RC_INT);
        }
        /* A comparison or &&/|| result lives in the flags or a jump chain, not
         * in a value: `"r"(a > b)` handed the asm the left operand's register
         * (and the next operand's code could clobber the flags).  Make it the
         * 0/1 value now. */
        else if ((vtop->r & VT_VALMASK) == VT_CMP || (vtop->r & VT_VALMASK) == VT_JMP ||
                 (vtop->r & VT_VALMASK) == VT_JMPI)
        {
          gv(RC_INT);
        }
      }
      op->vt = vtop;
      skip(')');
      if (tok == ',')
      {
        next();
      }
      else
      {
        break;
      }
    }
    *nb_operands_ptr = nb_operands;
  }
}

/* An asm output can change any tracked local whose bytes it overlaps. */
static void asm_forget_const_init_outputs(ASMOperand *operands, int nb_outputs)
{
  int i;
  if (nocode_wanted || unevaluated_operand)
    return;
  for (i = 0; i < nb_outputs; ++i)
  {
    SValue *ov = operands[i].vt;
    int dst_off, dst_size;
    Sym *s;
    if ((ov->r & (VT_VALMASK | VT_LVAL)) != (VT_LOCAL | VT_LVAL))
      continue;
    dst_off = (int)ov->c.i;
    dst_size = type_size(&ov->type, &(int){0});
    for (s = local_stack; s; s = s->prev)
    {
      SymLocalFacts *f = sym_facts_peek(s);
      int base;
      if (!f || !f->const_init_data || !f->const_init_valid || f->const_init_in_progress)
        continue;
      base = (int)s->c;
      if (dst_off + dst_size > base && dst_off < base + f->const_init_size)
        f->const_init_valid = 0;
    }
  }
}

/* parse the GCC asm() instruction */
ST_FUNC void asm_instr(void)
{
  CString astr, *astr1;

  ASMOperand operands[MAX_ASM_OPERANDS];
  int nb_outputs, nb_operands, i, must_subst, out_reg, nb_labels;
  int out_stub = 0; /* one label's edge will run through an output stub */
  uint8_t clobber_regs[NB_ASM_REGS];
  Section *sec;

  /* since we always generate the asm() instruction, we can ignore
     volatile */
  while (tok == TOK_VOLATILE1 || tok == TOK_VOLATILE2 || tok == TOK_VOLATILE3 || tok == TOK_GOTO)
  {
    next();
  }

  astr1 = parse_asm_str();
  cstr_new_s(&astr);
  cstr_cat(&astr, astr1->data, astr1->size);

  nb_operands = 0;
  nb_outputs = 0;
  nb_labels = 0;
  Sym *swap_from[MAX_ASM_OPERANDS], *swap_to[MAX_ASM_OPERANDS];
  int nb_swap_labels = 0;
  must_subst = 0;
  memset(clobber_regs, 0, sizeof(clobber_regs));
  if (tok == ':')
  {
    next();
    must_subst = 1;
    /* output args */
    parse_asm_operands(operands, &nb_operands, 1);
    nb_outputs = nb_operands;
    if (tok == ':')
    {
      next();
      if (tok != ')')
      {
        /* input args */
        parse_asm_operands(operands, &nb_operands, 0);
        if (tok == ':')
        {
          /* clobber list */
          /* XXX: handle registers */
          next();
          for (;;)
          {
            if (tok == ':')
              break;
            if (tok == ')')
              break;
            asm_clobber(clobber_regs, parse_mult_str("string constant")->data);
            if (tok == ',')
            {
              next();
            }
            else
            {
              break;
            }
          }
        }
        if (tok == ':')
        {
          /* goto labels */
          int swap_edges = 0;
          if (!nocode_wanted && !tcc_state->check_only)
            for (i = 0; i < nb_outputs; ++i)
              swap_edges |= asm_output_needs_swap(&operands[i]);
          next();
          for (;;)
          {
            Sym *csym;
            int asmname;
            if (nb_operands + nb_labels >= MAX_ASM_OPERANDS)
              tcc_error("too many asm operands");
            if (tok < TOK_UIDENT)
              expect("label identifier");
            operands[nb_operands + nb_labels++].id = tok;
            operands[nb_operands + nb_labels - 1].label_goto = 0; /* a stub names it below */

            csym = label_find(tok);
            if (!csym)
            {
              csym = label_push(&global_label_stack, tok, LABEL_FORWARD);
            }
            else
            {
              if (csym->r == LABEL_DECLARED)
                csym->r = LABEL_FORWARD;
            }
            csym->ymod |= SYM_UNUSED_REF; /* -Wunused-label */
            next();
            if (swap_edges)
            {
              /* the asm goes to a label of its own, which stores the outputs
                 and goes on to CSYM */
              swap_to[nb_swap_labels] = csym;
              csym = label_push(&global_label_stack, asm_get_prefix_name(tcc_state, "LGs.", ++asmgoto_n),
                                LABEL_FORWARD);
              csym->ymod |= SYM_UNUSED_REF;
              swap_from[nb_swap_labels++] = csym;
            }
            if (tcc_state->check_only)
            {
              /* a body parsed for its diagnostics: nothing reaches the
                 object (no ELF symbol, no asm label), and the label is
                 matched by an id of its own (tcc_ir_asm_label_note) */
              asmname = operands[nb_operands + nb_labels - 1].id;
              if (!csym->c)
                csym->c = ASM_CHECK_LABEL_ID(++asmgoto_check_n);
            }
            else if (nb_outputs &&
                     asm_text_reaches_label(operands, nb_operands, nb_outputs, nb_labels, astr.data,
                                            nb_operands + nb_labels - 1))
            {
              /* The asm's branch to this label must not land on the label:
                 the outputs have to be stored on that edge first, and the
                 stores tcc emits after the asm body are on the fall-through
                 path only.  Name the edge after a stub tcc lays out between
                 them (tcc_asm_emit_inline) and give the label itself a name
                 for the stub to branch to. */
              /* c <= 0: a LABEL_ADDR_TAKEN marker (&&label) is as much "no
                 ELF symbol yet" as 0 -- the label's symbol is created here and
                 its value filled in at the label definition, as when the asm
                 goto comes first. */
              if (csym->c <= 0)
                put_extern_sym2(csym, SHN_UNDEF, 0, 0, 1);
              asmname = asm_get_prefix_name(tcc_state, "LGo.", ++asmgoto_n);
              Sym *stub = asm_label_find(asmname);
              if (!stub)
                stub = asm_label_push(asmname);
              if (!stub->c)
                put_extern_sym2(stub, SHN_UNDEF, 0, 0, 1);
              operands[nb_operands + nb_labels - 1].label_goto = asm_get_prefix_name(tcc_state, "LGt.", ++asmgoto_n);
              get_asm_sym(operands[nb_operands + nb_labels - 1].label_goto, csym);
              out_stub = 1;
            }
            else
            {
              asmname = asm_get_prefix_name(tcc_state, "LG.", ++asmgoto_n);
              /* c <= 0: a LABEL_ADDR_TAKEN marker (&&label) is as much "no
                 ELF symbol yet" as 0 -- the label's symbol is created here and
                 its value filled in at the label definition, as when the asm
                 goto comes first. */
              if (csym->c <= 0)
                put_extern_sym2(csym, SHN_UNDEF, 0, 0, 1);
              get_asm_sym(asmname, csym);
            }
            operands[nb_operands + nb_labels - 1].is_label = asmname;
            operands[nb_operands + nb_labels - 1].label_sym = csym->c;
            operands[nb_operands + nb_labels - 1].label_jind = csym->r == LABEL_DEFINED ? csym->jind : -1;

            if (tok != ',')
              break;
            next();
          }
        }
      }
    }
  }
  skip(')');
  asm_forget_const_init_outputs(operands, nb_outputs);
  /* NOTE: we do not eat the ';' so that we can restore the current
     token after the assembler parsing */
  if (tok != ';')
    expect("';'");
  /* the operands' errors, said here (the statement is dropped, the parse
     goes on), not when the function is generated */
  if (must_subst && !nocode_wanted) /* dead code was never checked: nothing generates it */
    asm_check_operands(operands, nb_operands, nb_outputs, nb_labels, astr.data);

  /* IR-only mode: inline asm still relies on legacy backend load/store
     operand materialization and physical register state. */
  if (tcc_state->ir)
  {
    /* Record inline asm for IR codegen lowering.
     * Emit marker ops so liveness/regalloc see uses/defs across the barrier.
     */
    int asm_len = astr.size - 1;

    /* asm_compute_constraints() — which derives op->is_rw from a '+' constraint
     * modifier — only runs later at codegen time (tcc_asm_emit_inline).  The IR
     * marker emission below tests operands[i].is_rw to decide whether a "+r"
     * output also needs an ASM_INPUT (read) marker.  Without computing it here,
     * is_rw is read from uninitialized operand stack memory, so the read marker
     * for "+r" operands is dropped intermittently (it survives on the host but
     * vanishes on the self-hosted -O1 build) — leaving the operand load missing
     * and the post-asm store reading an uninitialized pointer slot. */
    for (i = 0; i < nb_outputs; ++i)
    {
      const char *cstr = operands[i].constraint;
      operands[i].is_rw = 0;
      for (; *cstr == '=' || *cstr == '&' || *cstr == '+' || *cstr == '%'; ++cstr)
        if (*cstr == '+')
          operands[i].is_rw = 1;
      /* `"=m"(*p)` / `"=r"(*p)`: the asm (or the store after it) writes
       * through p, so p is an INPUT of the asm, but the only IR mention of it
       * was the ASM_OUTPUT marker's deref destination -- which dead-code
       * passes do not count as a use of p.  `T0 <-- P0` was deleted and the
       * store went through a register nobody set (or, at -O2, one an input
       * had just been loaded into).  Such an output gets a read marker too,
       * like a "+" one: a deref SOURCE is a use everywhere. */
      SValue *ov = operands[i].vt;
      operands[i].addr_read = !operands[i].is_rw && (ov->r & VT_LVAL) && (ov->r & VT_VALMASK) < VT_CONST;
    }

#ifdef TCC_TARGET_ARM
    /* System instructions only: a call the backend emits as them, which no
     * pass has to treat as an asm statement (asm_machine_call_name). */
    char mc_name[64];
    if (!nb_labels && TCC_OPT(tcc_state, optimize) > 0 && !tcc_ir_opt_pass_disabled("asm:machine_call") &&
        asm_machine_call_name(astr.data, operands, nb_operands, nb_outputs, clobber_regs, mc_name, sizeof(mc_name)))
    {
      CType ret = {.t = VT_VOID};
      if (nb_outputs)
      {
        ret = operands[0].vt->type;
        ret.t &= ~(VT_CONSTANT | VT_VOLATILE);
      }
      if (nb_operands > nb_outputs)
      {
        vpushv(operands[nb_outputs].vt);
        gv(RC_INT);
      }
      gen_internal_call(mc_name, nb_operands - nb_outputs, &ret);
      if (nb_outputs)
      {
        vpushv(operands[0].vt);
        vswap();
        vstore();
      }
      vpop();
      cstr_free_s(&astr);
      next();
      for (i = 0; i < nb_operands; i++)
        vpop();
      return;
    }
#endif
    /* Register outputs to byte-reversed members write a native-order
     * temporary: passing the raw lvalue to TCCIR_OP_ASM_OUTPUT / asm_gen_code
     * would store it unswapped (and the IR rejects it outright).  A read-write
     * operand is first loaded through sso_load_operand(), which swaps it.
     * The result is stored back after the ASM_OUTPUT markers.  An `asm goto'
     * leaves from inside the asm too, through output stubs, so there the
     * temporary is a frame slot that every edge can read. */
    AsmSsoOutputs sso;
    sso.operands = operands;
    sso.nb_outputs = nb_outputs;
    memset(sso.redirect, 0, sizeof sso.redirect);
    if (!nocode_wanted)
    {
      for (i = 0; i < nb_outputs; ++i)
      {
        SValue *ov = operands[i].vt;
        if (!asm_output_needs_swap(&operands[i]))
          continue;
        sso.orig[i] = *ov;
        sso.redirect[i] = 1;
        operands[i].addr_read = 0;
        operands[i].regvar = 0;
        SValue tmp;
        svalue_init(&tmp);
        tmp.type = ov->type;
        if (tmp.type.t & VT_BITFIELD)
          tmp.type.t &= ~VT_STRUCT_MASK;
        if (nb_labels)
        {
          int align, size;
          tmp.type.t &= ~(VT_STRUCT_MASK | VT_VOLATILE | VT_CONSTANT);
          size = type_size(&tmp.type, &align);
          loc = tcc_ir_frame_alloc(loc, size, -align);
          tmp.r = VT_LOCAL | VT_LVAL;
          tmp.c.i = loc;
          tmp.vr = -1;
          tmp.volatile_access = 1;
          if (operands[i].is_rw)
          {
            SValue loaded;
            sso_load_operand(&sso.orig[i], &loaded);
            vpushv(&tmp);
            vpushv(&loaded);
            vstore();
            vpop();
          }
          *ov = tmp;
        }
        else if (operands[i].is_rw)
        {
          SValue loaded;
          sso_load_operand(ov, &loaded);
          *ov = loaded;
        }
        else
        {
          tmp.r = 0;
          tmp.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
          *ov = tmp;
        }
      }
    }
    /* The name the fall-through path jumps over the output stubs to, when this
     * `asm goto' branches to one of its labels (asm_text_reaches_label) and so
     * runs through one. */
    int out_join = 0;
    if (out_stub)
    {
      out_join = asm_get_prefix_name(tcc_state, "LGj.", ++asmgoto_n);
      Sym *jsym = asm_label_find(out_join);
      if (!jsym)
        jsym = asm_label_push(out_join);
      if (!jsym->c)
        put_extern_sym2(jsym, SHN_UNDEF, 0, 0, 1);
    }

    int inline_asm_id = tcc_ir_add_inline_asm(tcc_state->ir, astr.data, asm_len, must_subst, operands, nb_operands,
                                              nb_outputs, nb_labels, clobber_regs, out_join);

    /* A memory operand ("m" and kin) hands the asm the OBJECT, not a value:
     * its marker below must not be answered from a tracked store, nor the
     * store before it deleted for want of a reader.  That is exactly a volatile
     * access, which every forwarding and dead-store pass already respects --
     * an "m" input on `buf[1] = x;` was forwarded x and the store dropped, so
     * the asm read a slot nobody had written (and, at -O1, no slot at all).
     * Only the marker operands are marked; the codegen reads ia->values. */
    for (i = 0; i < nb_operands; ++i)
    {
      const char *cstr = operands[i].constraint;
      while (*cstr == '=' || *cstr == '&' || *cstr == '+' || *cstr == '%')
        ++cstr;
      if (!strpbrk(cstr, "mQoV") || !(operands[i].vt->r & VT_LVAL))
        continue;
      operands[i].vt->volatile_access = 1;
      /* ...the bytes as they lie: a byte-reversed member is the asm's to read */
      operands[i].vt->sso_reversed = 0;
      /* ...and the object must HAVE an address: a scalar local or parameter
       * would otherwise live in a register, and `ldr r0, %0` printed `ldr r0,
       * r4`.  Exactly what `&v` does (unary.c). */
      SValue *ov = operands[i].vt;
      if (ov->sym && ((ov->r & VT_VALMASK) == VT_LOCAL || (ov->r & VT_PARAM)))
      {
        ov->sym->a.addrtaken = 1;
        tcc_ir_set_addrtaken(tcc_state->ir, ov->sym->vreg);
      }
    }

    /* Read operands (inputs + read/write outputs) */
    for (i = 0; i < nb_outputs; ++i)
    {
      if (operands[i].is_rw || operands[i].addr_read)
        tcc_ir_put(tcc_state->ir, TCCIR_OP_ASM_INPUT, operands[i].vt, NULL, NULL);
    }
    for (i = nb_outputs; i < nb_operands; ++i)
    {
      tcc_ir_put(tcc_state->ir, TCCIR_OP_ASM_INPUT, operands[i].vt, NULL, NULL);
    }

    tcc_ir_put_inline_asm(tcc_state->ir, inline_asm_id);

    /* Written operands (outputs) */
    for (i = 0; i < nb_outputs; ++i)
    {
      tcc_ir_put(tcc_state->ir, TCCIR_OP_ASM_OUTPUT, NULL, NULL, operands[i].vt);
    }

    /* Store the asm's native-order results back into the byte-reversed
     * members redirected above: on the fall-through path, then on each edge
     * the asm can take to a label. */
    asm_store_sso_outputs(&sso);
    if (nb_swap_labels)
      gen_asm_goto_trampolines(swap_from, swap_to, nb_swap_labels, asm_store_sso_outputs, &sso);

    cstr_free_s(&astr);

    /* restore the current C token */
    next();

    /* free the value stack entries for asm operands */
    for (i = 0; i < nb_operands; i++)
      vpop();
    return;
  }

  if (must_subst)
    asm_mark_named_pairs(operands, nb_operands, nb_outputs, nb_labels, astr.data);
  /* compute constraints */
  asm_compute_constraints(operands, nb_operands, nb_outputs, clobber_regs, NULL, &out_reg);

  /* substitute the operands in the asm string. No substitution is
     done if no operands (GCC behaviour) */
#ifdef ASM_DEBUG
  printf("asm: \"%s\"\n", (char *)astr.data);
#endif
  if (must_subst)
  {
    cstr_reset(astr1);
    cstr_cat(astr1, astr.data, astr.size);
    cstr_reset(&astr);
    subst_asm_operands(operands, nb_operands, nb_outputs, nb_labels, &astr, astr1->data);
  }

#ifdef ASM_DEBUG
  printf("subst_asm: \"%s\"\n", (char *)astr.data);
#endif

  /* generate loads */
  asm_gen_code(operands, nb_operands, nb_outputs, 0, clobber_regs, out_reg);

  /* We don't allow switching section within inline asm to
     bleed out to surrounding code.  */
  sec = cur_text_section;
  /* assemble the string with tcc internal assembler */
  tcc_assemble_inline(tcc_state, astr.data, astr.size - 1, 0);
  cstr_free_s(&astr);
  if (sec != cur_text_section)
  {
    tcc_warning("inline asm tries to change current section");
    use_section1(tcc_state, sec);
  }

  /* restore the current C token */
  next();

  /* store the output values if needed */
  asm_gen_code(operands, nb_operands, nb_outputs, 1, clobber_regs, out_reg);

  /* free everything */
  for (i = 0; i < nb_operands; i++)
  {
    vpop();
  }
}

ST_FUNC void asm_global_instr(void)
{
  CString *astr;
  int saved_nocode_wanted = nocode_wanted;

  /* Global asm blocks are always emitted.  */
  nocode_wanted = 0;
  next();
  astr = parse_asm_str();
  skip(')');
  /* NOTE: we do not eat the ';' so that we can restore the current
     token after the assembler parsing */
  if (tok != ';')
    expect("';'");

#ifdef ASM_DEBUG
  printf("asm_global: \"%s\"\n", (char *)astr->data);
#endif
  cur_text_section = text_section;
  ind = cur_text_section->data_offset;

  /* assemble the string with tcc internal assembler */
  tcc_assemble_inline(tcc_state, astr->data, astr->size - 1, 1);

  cur_text_section->data_offset = ind;

  /* restore the current C token */
  next();

  nocode_wanted = saved_nocode_wanted;
}

/********************************************************/
#else
ST_FUNC int tcc_assemble(TCCState *s1, int do_preprocess)
{
  tcc_error("asm not supported");
}

ST_FUNC void tcc_asm_end_file(void)
{
}

ST_FUNC void asm_inline_recover(void)
{
}

ST_FUNC void asm_instr(void)
{
  tcc_error("inline asm() not supported");
}

ST_FUNC void asm_global_instr(void)
{
  tcc_error("inline asm() not supported");
}
#endif /* CONFIG_TCC_ASM */
