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

/* decl.c -- Top-level declaration loop and _Static_assert.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* `_Static_assert`, or C23's `static_assert` keyword.  Before C23 the latter
 * is an ordinary identifier (<assert.h> defines it as a macro). */
int tok_is_static_assert(void)
{
  return tok == TOK_STATIC_ASSERT || (tok == TOK_static_assert && TCC_C23(tcc_state));
}

/* [p, end), a constexpr's spelling, reads as one operand wherever its macro
   stands: prefix operators on a name, number or character constant, or on
   text one pair of parentheses encloses.  Anything else gets a pair. */
static int yasc_one_operand(const char *p, const char *end)
{
  int depth = 0;
  while (p < end && *p && strchr("-+~! \t", *p))
    p++;
  if (p >= end)
    return 0;
  if (*p == '\'')
  {
    for (p++; p < end && *p != '\''; p++)
      p += *p == '\\';
    return p + 1 >= end;
  }
  if (*p == '(')
  {
    for (; p < end; p++)
      if (*p == '(')
        depth++;
      else if (*p == ')' && !--depth)
        break;
    return p + 1 >= end;
  }
  /* a name or a pp-number (`1.5e-3`): a sign after an exponent is a
     number's, never a name's (`e+1`) */
  const int number = p < end && (isnum(*p) || (*p == '.' && isnum(p[1])));
  for (; p < end; p++)
    if (!(isid(*p) || isnum(*p) || *p == '.' ||
          (number && (*p == '+' || *p == '-') && strchr("eEpP", p[-1]) && isnum(p[1]))))
      return 0;
  return 1;
}

/* a copy of [p, end), in parentheses when it is not one operand */
static char *yasc_operand_text(const char *p, const char *end)
{
  const int paren = !yasc_one_operand(p, end);
  const size_t n = end - p;
  char *own = tcc_malloc(n + 3);
  own[0] = '(';
  memcpy(own + paren, p, n);
  own[paren + n] = ')';
  own[n + 2 * paren] = 0;
  return own;
}

/* the name a constexpr makes a macro of: not one yet, not declared */
static void yasc_const_name_free(int v)
{
  if (yasc_cif_skip)
    return; /* another target's arm: this target's may have the name */
  /* a macro of the name already - another constexpr (POSIX puts SEEK_SET in
     two headers) or a plain #define (a C header's) - is fine when the
     constant spells it the same: yasc_const_define_body and define_push
     compare the bodies */
  if (define_find(v))
    return;
  if (sym_find(v))
    tcc_error("'%s' was already declared: 'constexpr' has no storage to agree with it", get_tok_str(v, NULL));
}

/* A constexpr string's initializer as the source at LINE spells it, when
   it joins other constexpr strings (`P64 "d"`, `m.A "b"`): TEXT gets the C
   header's text (names and literals as written, `m.A` as `A`: C names are
   plain), BODY the macro's tokens, the same as a `#define` of that text
   reads.  0 (nothing added) when it names nothing or cannot be read: then
   the bytes are the spelling.  The value itself came from the tokens: the
   declaration may be a replay (an export block's), whose names next() has
   expanded already -- the source keeps what they were. */
__attribute__((noinline)) static int yasc_const_str_spelling(int v, int line, CString *text, TokenString *body)
{
  CString src, path;
  const char *n = get_tok_str(v, NULL), *p, *start = NULL;
  size_t nl = strlen(n);
  int names = 0, pieces = 0, ok = 0;
  CValue cv;

  cstr_new(&src);
  if (!yasc_source_lines(line, 16, &src))
    goto done;
  cstr_ccat(&src, 0);
  /* NAME [ ... ] = */
  for (p = src.data; (p = strstr(p, n)); p += nl)
  {
    const char *q = p + nl;
    if ((p > src.data && (isid(p[-1]) || isnum(p[-1]))) || isid(*q) || isnum(*q))
      continue;
    while (*q == ' ' || *q == '\t')
      q++;
    if (*q == '[')
    {
      while (*q && *q != ']')
        q++;
      if (*q)
        q++;
      while (*q == ' ' || *q == '\t')
        q++;
    }
    if (*q == '=' && q[1] != '=')
    {
      start = q + 1;
      break;
    }
  }
  if (!start)
    goto done;
  cstr_new(&path);
  for (p = start;;)
  {
    /* blanks, line ends and comments between the pieces */
    for (;;)
    {
      if (*p == ' ' || *p == '\t' || *p == '\n')
        p++;
      else if (p[0] == '/' && p[1] == '*')
      {
        const char *e = strstr(p + 2, "*/");
        if (!e)
          goto fail;
        p = e + 2;
      }
      else if (p[0] == '/' && p[1] == '/')
      {
        while (*p && *p != '\n')
          p++;
      }
      else
        break;
    }
    if (*p == ';' || *p == ',')
      break;
    if (pieces++)
    {
      tok_str_add(body, ' ');
      cstr_ccat(text, ' ');
    }
    if (*p == '"')
    {
      const char *q = p + 1;
      CString lit;
      while (*q && *q != '"' && *q != '\n')
        q += q[0] == '\\' && q[1] ? 2 : 1;
      if (*q != '"')
        goto fail;
      q++;
      cstr_new(&lit);
      cstr_cat(&lit, p, q - p);
      cstr_ccat(&lit, 0);
      cv.str.data = lit.data;
      cv.str.size = lit.size;
      tok_str_add2(body, TOK_PPSTR, &cv);
      cstr_cat(text, p, q - p);
      cstr_free(&lit);
      p = q;
    }
    else if (isid(*p))
    {
      /* NAME, or M.NAME / a.b.NAME by an imported module's name */
      const char *w = p;
      int x;
      cstr_reset(&path);
      for (;;)
      {
        const char *q;
        while (isid(*p) || isnum(*p))
          p++;
        x = tok_alloc(w, p - w)->tok;
        for (q = p; *q == ' ' || *q == '\t'; q++)
          ;
        if (*q != '.')
          break;
        for (q++; *q == ' ' || *q == '\t'; q++)
          ;
        if (!isid(*q))
          goto fail;
        if (path.size)
          cstr_ccat(&path, '.');
        cstr_cat(&path, w, p - w);
        w = p = q;
      }
      if (path.size)
      {
        cstr_ccat(&path, 0);
        yasc_ns_check_constexpr(path.data, x);
      }
      else if (!define_find(x))
        tcc_error("'constexpr' string '%s': '%s' is not a 'constexpr' string", n, get_tok_str(x, NULL));
      tok_str_add(body, x);
      cstr_cat(text, get_tok_str(x, NULL), -1);
      names++;
    }
    else
      goto fail;
  }
  ok = names > 0;
fail:
  cstr_free(&path);
done:
  cstr_free(&src);
  if (!ok)
  {
    cstr_reset(text);
    tok_str_free_str(tok_str_ensure_heap(body));
    tok_str_new(body);
  }
  return ok;
}

/* `constexpr char NAME[] = "text";` (yasc_const_decl): the macro is the
   literal, as `#define NAME "text"` would be.  The initializer may join
   literals and other constexpr strings, C's way (`P64 "d"`, `m.A "b"`):
   then the macro and the C header keep that spelling
   (yasc_const_str_spelling), so a header whose names differ per target (a
   `constexpr if`'s arms) is right for every target. */
static void yasc_const_str_decl(CType *type, int v, int exported)
{
  CString *s, text;
  TokenString body;
  CValue cv;
  int line, i, n = type->ref->c;

  yasc_const_name_free(v);
  line = file->line_num;
  if (tok != '=')
    tcc_error("'constexpr' string '%s' needs a value", get_tok_str(v, NULL));
  next();
  if (tok >= TOK_IDENT)
    tcc_error("'constexpr' string '%s': '%s' is not a 'constexpr' string", get_tok_str(v, NULL),
              get_tok_str(tok, NULL));
  if (tok != TOK_STR)
    tcc_error("'constexpr' string '%s' wants string literals and 'constexpr' strings, joined as C joins them",
              get_tok_str(v, NULL));
  s = parse_mult_str("a string literal");
  if (tok != ',' && tok != ';')
    tcc_error("'constexpr' string '%s' wants string literals and 'constexpr' strings, joined as C joins them",
              get_tok_str(v, NULL));
  if (n >= 0 && n < s->size)
    tcc_error("'constexpr' string '%s' is longer than its array (%d bytes, %d with its 0)", get_tok_str(v, NULL), n,
              s->size);
  cstr_new(&text);
  tok_str_new(&body);
  if (yasc_const_str_spelling(v, line, &text, &body))
  {
    cstr_ccat(&text, 0);
    yasc_const_define_body(v, &body, text.data, line, exported);
    cstr_free(&text);
    return;
  }
  /* as C writes it: the bytes but quotes, backslashes and the unprintable */
  cstr_ccat(&text, '"');
  for (i = 0; i < s->size - 1; i++)
  {
    unsigned char c = s->data[i];
    if (c == '"' || c == '\\')
      cstr_ccat(&text, '\\'), cstr_ccat(&text, c);
    else if (c == '\n')
      cstr_cat(&text, "\\n", 2);
    else if (c == '\t')
      cstr_cat(&text, "\\t", 2);
    else if (c < 0x20 || c >= 0x7f)
      cstr_printf(&text, "\\%03o", c);
    else
      cstr_ccat(&text, c);
  }
  cstr_ccat(&text, '"');
  cstr_ccat(&text, 0);
  cv.str.data = s->data;
  cv.str.size = s->size;
  tok_str_add2(&body, TOK_STR, &cv);
  yasc_const_define_body(v, &body, text.data, line, exported);
  cstr_free(&text);
}

/* `constexpr T *NAME = <integer constant as a pointer>;` (yasc_const_decl):
   SIG_ERR, MAP_FAILED.  The macro is the initializer as written; a C header
   (and an importer, which compiles that text) gets a C cast of the value. */
static void yasc_const_ptr_decl(CType *type, int v, int exported)
{
  TokenString *init;
  int line, level = 0;
  int64_t value;
  char ctype[256], c_text[320];

  yasc_const_name_free(v);
  line = file->line_num;
  if (tok != '=')
    tcc_error("'constexpr' pointer '%s' needs a value", get_tok_str(v, NULL));
  next();
  /* the initializer's tokens: kept for the macro, then read as an expression */
  init = tok_str_alloc();
  while (tok != TOK_EOF && !(level == 0 && (tok == ',' || tok == ';')))
  {
    if (tok == '(' || tok == '[' || tok == '{')
      level++;
    else if (tok == ')' || tok == ']' || tok == '}')
      level--;
    tok_str_add_tok(init);
    next();
  }
  {
    TokenString *replay = tok_str_alloc();
    const int *p = tok_str_buf(init), *stop = p + init->len;
    int t;
    CValue cv;
    while (p < stop)
    {
      tok_get(&t, &p, &cv);
      tok_str_add2(replay, t, &cv);
    }
    tok_str_add2(replay, tok, &tokc); /* the ',' or ';' after it */
    tok_str_add(replay, 0);
    begin_macro(replay, 1);
    next();
    expr_eq();
    if ((vtop->r & (VT_VALMASK | VT_LVAL)) == VT_CONST && (vtop->r & VT_SYM))
    {
      /* an object's or a function's address (`&__fe_dfl_env`): the C
         header writes it as written, in parentheses */
      CType to = *type;
      CString ct;
      const int *p = tok_str_buf(init), *stop = p + init->len;
      int t, prev = 0;
      CValue cv;
      to.t &= ~VT_CONSTANT;
      gen_assign_cast(&to);
      vpop();
      cstr_new(&ct);
      cstr_ccat(&ct, '(');
      while (p < stop)
      {
        tok_get(&t, &p, &cv);
        if (t == TOK_LINENUM)
          continue;
        if (prev >= TOK_IDENT && t >= TOK_IDENT)
          cstr_ccat(&ct, ' ');
        cstr_cat(&ct, get_tok_str(t, &cv), -1);
        prev = t;
      }
      cstr_ccat(&ct, ')');
      cstr_ccat(&ct, 0);
      yasc_const_define_body(v, init, ct.data, line, exported);
      cstr_free(&ct);
      tcc_free(init);
      return;
    }
    if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) != VT_CONST)
      tcc_error("'constexpr' pointer '%s' wants an integer constant made a pointer (unsafe_cast<addr(T)> or "
                "unsafe_cast<fn(T)>), or an object's address",
                get_tok_str(v, NULL));
    {
      CType to = *type; /* constexpr made it const: the value is not stored */
      to.t &= ~VT_CONSTANT;
      gen_assign_cast(&to);
    }
    value = vtop->c.i;
    vpop();
  }
  {
    CType plain = *type; /* the constant's own const is not the cast's */
    plain.t &= ~VT_CONSTANT;
    type_to_str_c_only = 1;
    type_to_str(ctype, sizeof ctype, &plain, NULL);
    type_to_str_c_only = 0;
  }
  snprintf(c_text, sizeof c_text, "((%s)%lld)", ctype, (long long)value);
  yasc_const_define_body(v, init, c_text, line, exported);
  tcc_free(init);
}

/* `constexpr float _Complex I = _Complex_I;` (yasc_const_decl): a floating or
   complex constant.  Its value is checked here and its type must be the one
   C gives the initializer as written; the macro and the C header keep that
   spelling -- numbers, `+ - * / ( )` and other constexpr names (`M.X` as
   `X`: C names are plain) -- so a C reader gets the same value of the same
   type, and a name stays the name (C's `I` is `_Complex_I`).  The spelling is
   read from the source (an export block's declaration is replayed with its
   names expanded). */
static void yasc_const_float_decl(CType *type, int v, int exported)
{
  const char *n = get_tok_str(v, NULL), *p, *start = NULL;
  const size_t nl = strlen(n);
  CString src, text, path;
  TokenString body;
  CValue cv;
  CType et;
  int line, pieces = 0, paren = 0;
  char b1[96], b2[96];

  yasc_const_name_free(v);
  line = file->line_num;
  if (tok != '=')
    tcc_error("'constexpr' constant '%s' needs a value", n);
  next();
  expr_eq();
  if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM | VT_NONCONST)) != VT_CONST)
    tcc_error("'constexpr' constant '%s' wants a constant expression", n);
  et = vtop->type;
  vpop();
  if (tok != ',' && tok != ';')
    expect("',' or ';'");
  if ((et.t & (VT_BTYPE | VT_LONG | VT_COMPLEX)) != (type->t & (VT_BTYPE | VT_LONG | VT_COMPLEX)))
  {
    CType dt = *type;
    dt.t &= ~(VT_CONSTANT | VT_STORAGE);
    et.t &= ~(VT_CONSTANT | VT_STORAGE);
    type_to_str(b1, sizeof b1, &et, NULL);
    type_to_str(b2, sizeof b2, &dt, NULL);
    tcc_error("'constexpr' constant '%s': its value is a '%s', not '%s' (C reads the spelling: write the type's "
              "suffix, f or L, or the type's own constants)",
              n, b1, b2);
  }

  cstr_new(&src);
  cstr_new(&text);
  cstr_new(&path);
  tok_str_new(&body);
  if (!yasc_source_lines(line, 16, &src))
    tcc_error("'constexpr' constant '%s': its spelling cannot be read from the source", n);
  cstr_ccat(&src, 0);
  /* NAME = , in the code */
  {
    char *mask = yasc_blank_comments(src.data);
    for (p = mask; (p = strstr(p, n)); p += nl)
    {
      const char *q = p + nl;
      if ((p > mask && (isid(p[-1]) || isnum(p[-1]))) || isid(*q) || isnum(*q))
        continue;
      while (*q == ' ' || *q == '\t')
        q++;
      if (*q == '=' && q[1] != '=')
      {
        start = src.data + (q + 1 - mask);
        break;
      }
    }
    tcc_free(mask);
  }
  if (!start)
    tcc_error("'constexpr' constant '%s': its spelling cannot be read from the source", n);
again:
  for (p = start;;)
  {
    int blank = 0;
    for (;;)
    {
      if (*p == ' ' || *p == '\t' || *p == '\n')
        p++, blank = 1;
      else if (p[0] == '/' && p[1] == '*')
      {
        const char *e = strstr(p + 2, "*/");
        if (!e)
          goto bad;
        p = e + 2, blank = 1;
      }
      else if (p[0] == '/' && p[1] == '/')
      {
        while (*p && *p != '\n')
          p++;
      }
      else
        break;
    }
    if (*p == ';' || *p == ',')
      break;
    if (blank && pieces)
    {
      tok_str_add(&body, ' ');
      cstr_ccat(&text, ' ');
    }
    pieces++;
    if (isnum(*p) || (*p == '.' && isnum(p[1])))
    {
      /* a pp-number: digits, letters, '.', a sign after an exponent */
      const char *q = p;
      CString num;
      while (isnum(*q) || isid(*q) || *q == '.' ||
             ((*q == '+' || *q == '-') && strchr("eEpP", q[-1])))
        q++;
      cstr_new(&num);
      cstr_cat(&num, p, q - p);
      cstr_ccat(&num, 0);
      cv.str.size = num.size;
      cv.str.data = num.data;
      tok_str_add2(&body, TOK_PPNUM, &cv);
      cstr_cat(&text, p, q - p);
      cstr_free(&num);
      p = q;
    }
    else if (isid(*p))
    {
      /* NAME, or M.NAME by an imported module's name */
      const char *w = p;
      int x;
      cstr_reset(&path);
      for (;;)
      {
        const char *q;
        while (isid(*p) || isnum(*p))
          p++;
        x = tok_alloc(w, p - w)->tok;
        for (q = p; *q == ' ' || *q == '\t'; q++)
          ;
        if (*q != '.')
          break;
        for (q++; *q == ' ' || *q == '\t'; q++)
          ;
        if (!isid(*q))
          goto bad;
        if (path.size)
          cstr_ccat(&path, '.');
        cstr_cat(&path, w, p - w);
        w = p = q;
      }
      if (path.size)
      {
        cstr_ccat(&path, 0);
        yasc_ns_check_constexpr(path.data, x);
      }
      else if (!define_find(x))
        tcc_error("'constexpr' constant '%s': '%s' is not a 'constexpr' constant", n, get_tok_str(x, NULL));
      tok_str_add(&body, x);
      cstr_cat(&text, get_tok_str(x, NULL), -1);
    }
    else if (strchr("+-*/()", *p) && *p)
    {
      tok_str_add(&body, (unsigned char)*p);
      cstr_ccat(&text, *p++);
    }
    else
      goto bad;
  }
  if (!paren && !yasc_one_operand(text.data, (char *)text.data + text.size))
  {
    /* `1.0 / 3.0`: read again, between parentheses */
    paren = 1;
    pieces = 0;
    tok_str_free_str(tok_str_ensure_heap(&body));
    tok_str_new(&body);
    tok_str_add(&body, '(');
    cstr_reset(&text);
    cstr_ccat(&text, '(');
    goto again;
  }
  if (paren)
  {
    tok_str_add(&body, ')');
    cstr_ccat(&text, ')');
  }
  cstr_free(&src);
  cstr_free(&path);
  cstr_ccat(&text, 0);
  yasc_const_define_body(v, &body, text.data, line, exported);
  cstr_free(&text);
  return;
bad:
  tcc_error("'constexpr' constant '%s' wants numbers, '+ - * / ( )' and 'constexpr' names: C reads its spelling", n);
}

/* `constexpr pthread_mutex_t PTHREAD_MUTEX_INITIALIZER = {{0}};`
   (yasc_const_decl): an initializer of a struct, union or array.  The macro
   and the C header are its text as written (braces, numbers, designators,
   other constants' names); a declaration that uses it checks it. */
static void yasc_const_aggr_decl(CType *type, int v, int exported)
{
  const char *n = get_tok_str(v, NULL), *p, *eq = NULL, *end;
  const size_t nl = strlen(n);
  CString src, text;
  int line = file->line_num, level = 0;

  yasc_const_name_free(v);
  if (tok != '=')
    tcc_error("'constexpr' constant '%s' needs a value", n);
  next();
  if (tok != '{')
    tcc_error("'constexpr' constant '%s' of a struct, union or array: its value is a braced initializer", n);
  while (tok != TOK_EOF && !(level == 0 && (tok == ',' || tok == ';')))
  {
    if (tok == '{' || tok == '(' || tok == '[')
      level++;
    else if (tok == '}' || tok == ')' || tok == ']')
      level--;
    else if (tok >= TOK_UIDENT && level > 0)
    {
      /* a designator's member, or a constant */
    }
    next();
  }
  cstr_new(&src);
  cstr_new(&text);
  if (yasc_source_lines(line, 8, &src))
  {
    cstr_ccat(&src, 0);
    for (p = src.data; (p = strstr(p, n)); p += nl)
    {
      const char *q = p + nl;
      if ((p > src.data && (isid(p[-1]) || isnum(p[-1]))) || isid(*q) || isnum(*q))
        continue;
      while (*q == ' ' || *q == '\t')
        q++;
      if (*q == '=' && q[1] != '=')
      {
        eq = q + 1;
        break;
      }
    }
  }
  if (!eq)
    tcc_error("'constexpr' constant '%s': its spelling cannot be read from the source", n);
  for (level = 0, p = eq; *p && !(level == 0 && (*p == ';' || *p == ','));)
  {
    if (*p == '{')
      level++;
    else if (*p == '}')
      level--;
    if (*p == '\n' || *p == '\t')
    {
      cstr_ccat(&text, ' ');
      p++;
      continue;
    }
    if (*p == '/' && p[1] == '*')
    {
      const char *e = strstr(p + 2, "*/");
      p = e ? e + 2 : p + strlen(p);
      continue;
    }
    if (*p == '"' || *p == '\'')
      tcc_error("'constexpr' constant '%s': its initializer holds numbers, names and braces", n);
    cstr_ccat(&text, *p++);
  }
  end = text.data;
  (void)end;
  cstr_ccat(&text, 0);
  {
    char *t = text.data, *e;
    while (*t == ' ')
      t++;
    e = t + strlen(t);
    while (e > t && e[-1] == ' ')
      *--e = 0;
    yasc_const_define_c(v, "", t, line, exported);
  }
  cstr_free(&text);
  cstr_free(&src);
}

/* yasc `constexpr T NAME = <constant expression>`: a compile-time constant with
 * no storage and no symbol. The initializer must be an integer constant that
 * fits T; its value becomes an object-like macro of the name (yasc_const_define,
 * tccpp.c), so every reader sees it - in expressions, in #if, in #ifndef
 * include guards - exactly like the `#define` it replaces. EXPORTED: a module
 * exports it, so yasc_const_define also adds the `#define` line to the module's
 * c_header blocks - importers and C headers get the same macro across the
 * boundary. On return tok is ',' or ';', so a declaration list continues
 * normally. */
/* [p, end) is one character constant: `'0'`, `'\n'`, `'\''`, `'\x7f'` */
static int yasc_one_char_constant(const char *p, const char *end)
{
  if (end - p < 3 || *p != '\'' || end[-1] != '\'')
    return 0;
  for (p++; p < end - 1; p++)
  {
    if (*p == '\\')
    {
      if (++p >= end - 1)
        return 0;
    }
    else if (*p == '\'' || *p == '\n')
      return 0;
  }
  return 1;
}

/* [p, end) spells an integer constant C reads the same way: numbers,
   operators, parentheses and the names of other constants (macros: a
   constexpr's, or a #define's), never `M.X` */
static int yasc_int_spelling_ok(const char *p, const char *end)
{
  while (p < end)
  {
    if (isnum(*p))
    {
      while (p < end && (isnum(*p) || isid(*p)))
        p++;
    }
    else if (isid(*p))
    {
      const char *w = p;
      while (p < end && (isid(*p) || isnum(*p)))
        p++;
      {
        /* a constant: a macro's name, or an enumerator's */
        const int x = tok_alloc(w, p - w)->tok;
        Sym *e = define_find(x) ? NULL : sym_find(x);
        if (!define_find(x) && !(e && !e->sym_scope && IS_ENUM_VAL(e->type.t)))
          return 0;
      }
      while (p < end && (*p == ' ' || *p == '\t'))
        p++;
      if (p < end && *p == '.')
        return 0;
    }
    else if (strchr("()+-*/%<>&|^~!= \t", *p) && *p)
      p++;
    else
      return 0;
  }
  return 1;
}

void yasc_const_decl(CType *type, int v, int l, int exported)
{
  yasc_constexpr_name = 0; /* the name was not a macro: not the value's */
  int64_t value;
  char spelling[96];
  const char *suffix = "";
  int size, align, line, src_line, bt = type->t & VT_BTYPE;
  CType et;

  if (l != VT_CONST)
  {
    tcc_error("'constexpr' constant '%s' wants file scope: inside a function no macro comes of it",
              get_tok_str(v, NULL));
    return;
  }
  if (type->t & VT_TYPEDEF)
  {
    tcc_error("'constexpr' does not make a typedef: '%s'", get_tok_str(v, NULL));
    return;
  }
  /* a string (`constexpr char NAME[] = "..."`) or a pointer made of an
     integer (`constexpr sighandler_t SIG_ERR = unsafe_cast<fn(...)>(-1)`) */
  if ((type->t & VT_ARRAY) && type->ref && (type->ref->type.t & VT_BTYPE) == VT_BYTE &&
      !(type->ref->type.t & VT_ARRAY))
  {
    yasc_const_str_decl(type, v, exported);
    return;
  }
  if ((type->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR)
  {
    yasc_const_ptr_decl(type, v, exported);
    return;
  }
  if ((type->t & VT_BTYPE) == VT_STRUCT || (type->t & VT_ARRAY))
  {
    yasc_const_aggr_decl(type, v, exported);
    return;
  }
  if ((bt == VT_FLOAT || bt == VT_DOUBLE || bt == VT_LDOUBLE) && !(type->t & (VT_ARRAY | VT_BITFIELD)))
  {
    yasc_const_float_decl(type, v, exported);
    return;
  }
  if (type->t & VT_COMPLEX)
  {
    tcc_error("'constexpr' constant '%s': a complex constant is a floating one (float, double or long double "
              "_Complex)",
              get_tok_str(v, NULL));
    return;
  }
  if (bt == VT_HALF || bt == VT_BF16)
  {
    /* C reads `1.5f16` as a float: no macro has the type */
    tcc_error("'constexpr' constant '%s': a _Float16 or __bf16 has no constant of its own, write a float one",
              get_tok_str(v, NULL));
    return;
  }
  switch (bt)
  {
  case VT_BOOL:
  case VT_BYTE:
  case VT_SHORT:
  case VT_INT:
  case VT_LONG:
  case VT_LLONG:
    break;
  default:
    tcc_error("'constexpr' constant '%s' wants an integer or floating type, a char array (a string) or a pointer",
              get_tok_str(v, NULL));
    return;
  }
  if (type->t & (VT_ARRAY | VT_BITFIELD))
  {
    tcc_error("'constexpr' constant '%s' wants a scalar", get_tok_str(v, NULL));
    return;
  }
  /* the name must mean one thing: not already a macro (-D, a #define above),
     not an object or function already declared */
  yasc_const_name_free(v);
  /* the declaration's line: an exported constant's replayed `#define` is
     numbered with it, so an error at the use names this one */
  line = tokc.i;
  if (tok != '=')
    tcc_error("'constexpr' constant '%s' needs a value", get_tok_str(v, NULL));
  src_line = file->line_num;
  next();
  if (yasc_cif_skip)
  {
    /* another target's arm: its text only, as C's #if leaves an arm it does
       not take (its names may be another target's: __WCHAR_MAX__) */
    CString src;
    const char *n = get_tok_str(v, NULL), *p, *eq = NULL, *end;
    const size_t nl = strlen(n);
    int level = 0;
    while (tok != TOK_EOF && !(level == 0 && (tok == ',' || tok == ';')))
    {
      if (tok == '(')
        level++;
      else if (tok == ')')
        level--;
      next();
    }
    cstr_new(&src);
    if (yasc_source_line(src_line, &src))
    {
      cstr_ccat(&src, 0);
      tcc_free(yasc_blank_comments(src.data));
      for (p = src.data; (p = strstr(p, n)); p += nl)
      {
        const char *q = p + nl;
        if ((p > src.data && (isid(p[-1]) || isnum(p[-1]))) || isid(*q) || isnum(*q))
          continue;
        while (*q == ' ' || *q == '\t')
          q++;
        if (*q == '=' && q[1] != '=')
        {
          eq = q + 1;
          break;
        }
      }
    }
    if (!eq || !(end = strpbrk(eq, ";,")))
      tcc_error("'constexpr' constant '%s': its spelling cannot be read from the source", n);
    while (*eq == ' ' || *eq == '\t')
      eq++;
    while (end > eq && (end[-1] == ' ' || end[-1] == '\t'))
      end--;
    {
      char *own = yasc_operand_text(eq, end);
      yasc_const_define_c(v, own, own, line, exported);
      tcc_free(own);
    }
    cstr_free(&src);
    return;
  }
  /* the value and the type C gives the expression as written */
  expr_const1();
  if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM | VT_NONCONST)) != VT_CONST)
    expect("constant expression");
  value = vtop->c.i;
  et = vtop->type;
  vpop();
  if (!is_integer_btype(et.t & VT_BTYPE) || (et.t & VT_COMPLEX))
    tcc_error("'constexpr' constant '%s': its value is not an integer: convert it (cast<int(T)>)",
              get_tok_str(v, NULL));
  /* range-check against the declared type, target widths from type_size */
  size = type_size(type, &align);
  if (size <= 0 || size > 8)
    tcc_error("'constexpr' constant '%s' has an incomplete type", get_tok_str(v, NULL));
  else if (yasc_cif_skip)
    ; /* another target's arm: its widths are not this target's (`long`) */
  else if (size == 8 && (type->t & VT_UNSIGNED) && (et.t & VT_UNSIGNED) && btype_size(et.t & VT_BTYPE) == 8)
    ; /* every 64-bit pattern of an unsigned 64-bit expression (0xff..ffULL) */
  else
  {
    /* the type's own width: _Bool is 0 or 1, _BitInt(N) has N bits */
    const int width = bt == VT_BOOL ? 1 : IS_BITINT(type->t) ? BITINT_WIDTH(type->t) : 8 * size;
    if (type->t & VT_UNSIGNED || bt == VT_BOOL)
    {
      if (value < 0 || (width < 64 && value >> width))
        tcc_error("'%s' value %lld does not fit its declared type", get_tok_str(v, NULL), (long long)value);
    }
    else if (value < 0 && (et.t & VT_UNSIGNED) && btype_size(et.t & VT_BTYPE) == 8)
      tcc_error("'%s' value %llu does not fit its declared type", get_tok_str(v, NULL), (unsigned long long)value);
    else if (width < 64 && (value < -(1LL << (width - 1)) || value >= (1LL << (width - 1))))
      tcc_error("'%s' value %lld does not fit its declared type", get_tok_str(v, NULL), (long long)value);
  }
  /* the macro's spelling: decimal with the declared type's suffix, so a C
     reader gets a constant of the same type (as yasc_c_token writes exports) */
  /* `long` is VT_INT (or VT_LLONG) with the VT_LONG bit: its own suffix */
  if (type->t & VT_UNSIGNED)
    suffix = (type->t & VT_LONG) ? "ul" : bt == VT_INT ? "u" : bt == VT_LLONG ? "ull" : "";
  else
    suffix = (type->t & VT_LONG) ? "l" : bt == VT_LLONG ? "ll" : "";
  snprintf(spelling, sizeof spelling, "%lld%s", (long long)value, suffix);
  /* the type's minimum is no negated literal of the type: `-2147483648`
     negates a long long */
  if (!(type->t & VT_UNSIGNED) && ((size == 4 && value == INT32_MIN) || (size == 8 && value == INT64_MIN)))
    snprintf(spelling, sizeof spelling, "(%lld%s-1)", (long long)(value + 1), suffix);
  /* the macro (and an exported one's C header) keeps the source's spelling
     (`(1 << 0)`, `0040000`) when C gives it the declared type and it names
     nothing: numbers and operators only.  A header that #defines the same
     text, before or after, is then the same macro */
  {
    CString src;
    const char *c_text = spelling;
    char *own = NULL;
    /* another target's arm: C gives the spelling its type there */
    const int same = yasc_cif_skip ||
                     (et.t & (VT_BTYPE | VT_UNSIGNED | VT_LONG)) == (type->t & (VT_BTYPE | VT_UNSIGNED | VT_LONG));
    cstr_new(&src);
    /* a char constant has C's type int, as its value's decimal spelling
       does: `constexpr char T = '0'` keeps `'0'` too */
    if ((same || bt == VT_BYTE) && yasc_source_line(src_line, &src))
    {
      const char *n = get_tok_str(v, NULL), *p, *eq = NULL, *end;
      size_t nl = strlen(n);
      char *mask;
      int found = 0;
      cstr_ccat(&src, 0);
      mask = yasc_blank_comments(src.data);
      for (p = mask; (p = strstr(p, n)); p += nl)
      {
        const char *q = p + nl;
        if ((p > mask && ((isid(p[-1]) || isnum(p[-1])) || p[-1] == '_')) || (isid(*q) || isnum(*q)) || *q == '_')
          continue;
        while (*q == ' ' || *q == '\t')
          q++;
        if (*q == '=' && q[1] != '=')
        {
          eq = src.data + (q + 1 - mask);
          found++;
        }
      }
      tcc_free(mask);
      /* two arms of a `constexpr if` on the line: which text was evaluated
         is not known, the value's decimal is */
      if (found == 1 && (end = strchr(eq, ';')))
      {
        while (*eq == ' ' || *eq == '\t')
          eq++;
        while (end > eq && (end[-1] == ' ' || end[-1] == '\t'))
          end--;
        if (end > eq && ((same && yasc_int_spelling_ok(eq, end)) || yasc_one_char_constant(eq, end)))
        {
          own = yasc_operand_text(eq, end);
          c_text = own;
        }
      }
    }
    cstr_free(&src);
    /* more than a number (the type's minimum): read token by token */
    if (c_text == spelling && spelling[0] == '(')
      c_text = own = tcc_strdup(spelling);
    yasc_const_define_c(v, spelling, c_text, line, exported);
    tcc_free(own);
  }
}

void do_Static_assert(void)
{
  int c;
  const char *msg;

  next();
  skip('(');
  c = expr_const();
  msg = "_Static_assert fail";
  if (tok == ',')
  {
    next();
    msg = parse_mult_str("string constant")->data;
  }
  skip(')');
  if (c == 0)
    tcc_error("%s", msg);
  skip(';');
}

/* Save a function body for replay away from its definition, together with
 * the #pragma pack state it is defined under (see pp_pack_snapshot).  When
 * nothing compiles the body here (!COMPILED_NOW), its own pack directives are
 * applied to the live state now too: they sit at this point of the file, and
 * the declarations after the body must see them. */
/* FN's tokens are no longer wanted.  If they are the deferred body still being
 * replayed (adopted by save_function_body), define_deferred_function frees them
 * once its replay ends: the stream reads past the body's end from them. */
static void inline_fn_drop_tokens(InlineFunc *fn)
{
  if (fn->func_str && fn->func_str == tcc_state->deferred_body && tcc_state->deferred_adopted)
    tcc_state->deferred_adopted = 2; /* adopted, then dropped */
  else
    tok_str_free(fn->func_str);
}

/* An error the lexer raised while a body was saved (error1): kept for the
   parse of the saved part to raise where it reads the marker. */
ST_FUNC void save_body_error(TCCState *s1, int line, const char *msg)
{
  tcc_free(s1->save_body_msg);
  s1->save_body_msg = (char *)msg;
  s1->save_body_line = line;
  longjmp(*s1->save_body_jmp, 1);
}

/* next() read the marker save_body_cut left: the lexer's error, here, and
   the end of the compile as it was at -O0 */
ST_FUNC void save_body_raise(TCCState *s1)
{
  if (!s1->save_body_msg)
    return;
  s1->error_fatal = 1;
  tcc_error("%i:%s", s1->save_body_line, s1->save_body_msg); /* tccgen_finish frees it */
}

/* The save of SYM's body STR stopped: STOP 1 at an error of the lexer, 2 at
   the end of the input (no '}').  At -O0 the body is parsed as it is read:
   the errors before that point come first, then the lexer's own or "...
   before '<eof>'".  So the part saved is parsed now (no code: the compile
   fails), the lexer's error raised where the parse reaches its marker.
   Never returns: the end of the input or that error ends the compile. */
static void save_body_cut(TokenString *str, int stop, Sym *sym)
{
  TCCState *s1 = tcc_state;
  CValue cv;
  if (stop == 2)
  {
    cv.i = file->line_num; /* where -O0 reads the end of the input */
    tok_str_add2(str, TOK_LINENUM, &cv);
  }
  else
  {
    cv.i = TCC_PCH_REPLAY_ERROR << 16;
    tok_str_add2(str, TOK_PACK_REPLAY, &cv);
  }
  tok_str_add(str, TOK_EOF);
  tcc_check_scratch_begin(s1);
  begin_macro(str, 1);
  next();
  gen_function_check_only(sym);
  save_body_raise(s1);
  tcc_error("unexpected end of file");
}

static void save_function_body(TokenString **str, int **pack, OptSnap *snap, int compiled_now, Sym *sym)
{
  TCCState *s1 = tcc_state;
  int captures = pp_pack_captures;
  jmp_buf jb, *const saved_jmp = s1->save_body_jmp;
  const int saved_parse_flags = parse_flags, saved_subst = pp_subst_depth, saved_pp_expr = pp_expr;
  const int *const saved_macro_ptr = macro_ptr;
  TokenString *const saved_macro_stack = tok_macro_stack();
  SValue *const saved_vtop = vtop;
  int stop;
  tcc_diag_queue_begin(s1); /* the body may speak away from its place */
  *pack = pp_pack_snapshot(tcc_state);
  /* Fallback option state at the definition; skip_or_save_block takes the
   * state at the closing brace into s1->save_body_opts, which overrides it
   * below (in-body #pragma comment(option) directives in, the look-ahead
   * token past '}' out). */
  if (snap)
    opt_snap_take(tcc_state, snap);
  s1->save_body_opts.valid = 0;
  if ((stop = setjmp(jb)) != 0)
  {
    /* what the lexer was in the middle of is abandoned with the compile */
    s1->save_body_jmp = saved_jmp;
    pp_pragma_capture = NULL;
    parse_flags = saved_parse_flags;
    pp_subst_depth = saved_subst;
    pp_expr = saved_pp_expr;
    vtop = saved_vtop; /* a `#if`'s expression cut short */
    tok_macro_restore(saved_macro_stack, saved_macro_ptr);
    /* the replay owns the tokens now: the function's record lets them go
       (the compile ends, its records are freed after the macro stack) */
    save_body_cut(saved_block_take(), stop, sym);
  }
  s1->save_body_jmp = &jb;
  /* a body a regular-C macro defines in yasc code: its expansion's "yasc off"
     came before the '{', and a replay starts in the file's dialect */
  const int dialect = s1->yasc;
  /* the body's file as it starts: the token read after its '}' may already
     be another file's (an #include right after it), and a header that ends
     with the body is closed by then, its name freed with it */
  const char *const body_file = file ? tcc_filename_intern(file->filename) : NULL;
  const int file_dialect = file ? file->yasc : dialect;
  skip_or_save_block(str);
  if (snap && s1->save_body_opts.valid)
  {
    *snap = s1->save_body_opts;
    s1->save_body_opts.valid = 0;
  }
  s1->save_body_jmp = saved_jmp;
  /* ... and a replay starts in the dialect of that file's name
     (tccpp_setfile_replay, an inline expansion), which a `#pragma tcc
     c_begin` section of a yasc file is not in, though it cleared file->yasc */
  if (body_file &&
      (dialect != file_dialect || dialect != (s1->nb_yasc_files && tcc_yasc_file(s1, body_file))))
    tok_str_lead_yasc(*str, dialect);
  /* what the parse says after the body comes after what the body says,
     wherever it is parsed (driver/diag_out.c) */
  if (s1->diag_in_parse && !s1->in_inline_expansion)
    s1->diag_anchor = ++s1->diag_decl_seq;
  /* Replayed after the TU is parsed, its asm must not name an r0/r1 function. */
  gfunc_regpair_note_asm_names(*str);
  if (!compiled_now && pp_pack_captures != captures)
  {
    const int *buf = tok_str_buf(*str);
    pp_apply_pack_replays(tcc_state, buf, buf + (*str)->len);
  }
  /* A deferred body compiled now (define_deferred_function) records what it
   * replays: the same tokens, already kept and spilled.  Take that one and
   * drop the copy -- it would be written to the spill file a second time and
   * read back beside the first while the function compiles. */
  TokenString *src = tcc_state->deferred_body;
  if (compiled_now && src && !tcc_state->deferred_adopted && src->len == (*str)->len &&
      !memcmp(tok_str_buf(src), tok_str_buf(*str), sizeof(int) * src->len))
  {
    tok_str_free(*str);
    *str = src;
    tcc_state->deferred_adopted = 1;
    return;
  }
  tok_str_fit(*str);
  *str = tok_str_keep(*str);
  tok_str_spill(*str); /* internal spill: out of the heap until replayed */
}

/* A file-scope function definition's body, from its opening '{' in the
 * current token stream: record a static inline as a deferred body, register an
 * auto-inline candidate, or generate the code.  Called at the definition
 * itself, or at the end of the TU for a body gen_deferred_function_bodies
 * replays. */
/* SYM's own parameters have a size to evaluate at its entry (`int p[n]`,
   func_vla_arg).  vla_param_exprs also holds the prototypes' since the last
   definition -- `void *memcpy(out void dst[n], ...)` in <string.h> -- which
   say nothing of SYM. */
static int func_has_vla_param_exprs(Sym *sym)
{
  for (Sym *arg = sym->type.ref ? sym_first(sym->type.ref) : NULL; arg; arg = arg->next)
  {
    if ((arg->type.t & VT_BTYPE) != VT_PTR || !arg->type.ref)
      continue;
    if (arg->type.ref->type.t & VT_VLA)
      return 1;
    for (int i = 0; i < tcc_state->nb_vla_param_exprs; i++)
      if (tcc_state->vla_param_exprs[i].param == arg->type.ref)
        return 1;
  }
  return 0;
}

static void define_global_function(Sym *sym, Section *ad_section)
{
  /* static inline functions are just recorded as a kind
     of macro. Their code will be emitted at the end of
     the compilation unit only if they are used */
  if ((sym->type.t & VT_INLINE) && !(sym->type.ref && (sym->type.ref->f.func_ctor || sym->type.ref->f.func_dtor)))
  {
    struct InlineFunc *fn;
    fn = tcc_mallocz(sizeof *fn);
    fn->filename = tcc_filename_intern(file->filename);
    fn->anchor = tcc_state->diag_anchor;
    fn->sym = sym;
    if (ad_section)
      inline_func_rare(fn)->section = ad_section;
    dynarray_add(&tcc_state->inline_fns, &tcc_state->nb_inline_fns, fn);
    save_function_body(&fn->func_str, &fn->pack, &fn->opts, 0, sym);
    /* -Wunused-function/-variable: the statics it names are used, whether
       or not anything ever parses the body */
    if (tcc_state->unused_on)
      unused_scan_tokens(fn->func_str, sym, 0);

    /* An explicit `inline` used to *disable* the inliner: this branch
     * saved the body and deferred emission, but never set
     * func_auto_inline, so every call site emitted a plain call.  Only
     * functions the user did NOT mark inline reached the auto-inline
     * path below.  That is backwards, and it costs the most in exactly
     * the code that relies on the idiom -- header-defined `static
     * inline` helpers.  lib/fp/soft is the extreme case: every helper in
     * soft_common.h is `static inline`, so __aeabi_dadd made 18 calls to
     * one-shift accessors that gcc folds into the body (3.76x on the
     * double benchmarks).
     *
     * Apply the same eligibility test the auto path uses and set the
     * flag so call sites replay the body.  Deferred emission is a
     * strict win over the auto path here: if every call site inlines
     * and the address is never taken, gen_inline_functions emits no
     * standalone copy at all.
     *
     * The gate must be token-length based.  gen_function's post-opt
     * revoke (IR > 8 / call-heavy) cannot help a deferred body -- it
     * compiles after the call sites have already been decided.
     *
     * STATIC ONLY.  A non-static `inline` is a C99 inline *definition*
     * (and gnu89 `extern inline` another rule again): the standalone
     * body is emitted on different terms, and marking it auto_inline
     * makes gen_inline_functions skip emission while some call site
     * still needs the symbol -- "undefined symbol 'add1_inline'".
     * Static inline has internal linkage, so dropping the standalone
     * copy once every site inlined is safe, and it is the idiom that
     * matters here (all of soft_common.h). */
    if (sym->type.ref && (sym->type.t & VT_STATIC) &&
        sym->type.ref->f.func_type != FUNC_ELLIPSIS &&
        !sym->type.ref->f.func_alwinl && !sym->type.ref->f.func_noinline &&
        (TCC_OPT(tcc_state, opt_inline_functions) || TCC_OPT(tcc_state, opt_inline_small)) &&
        !func_has_vla_param_exprs(sym) && fn->func_str)
    {
      int sig = auto_inline_sig_ok(sym);
      int thr = TCC_OPT(tcc_state, opt_inline_limit) > 0 ? TCC_OPT(tcc_state, opt_inline_limit)
                                                : (TCC_OPT(tcc_state, opt_inline_functions) ? 60 : 30);
      /* Void-returning with 64-bit params: same narrow cap as the auto
       * path (longer bodies trip an IR coalescing bug on narrowed locals). */
      if (sig == 2)
        thr = 15;
      /* The body compiles after its call sites have decided, so the class a plain
       * static gets from what it compiled to has to be judged from its tokens. */
      int small_leaf = 0;
      if (sig == 1 && fn->func_str->len > thr && fn->func_str->len <= STATIC_INLINE_LEAF_TOKENS &&
          !tcc_ir_opt_pass_disabled("inline:static_inline_leaf"))
      {
        const int ops = inline_body_leaf_ops(fn->func_str, 0);
        small_leaf = ops >= 0 && ops <= STATIC_INLINE_LEAF_EST_OPS;
      }
      if (sig && (fn->func_str->len <= thr || small_leaf) && !inline_body_has_apply_args(fn->func_str) &&
          !inline_body_has_unsafe_loops(fn->func_str) && !inline_body_has_static_local(fn->func_str))
      {
        sym->type.ref->f.func_auto_inline = 1;
        sym->type.ref->f.func_small_leaf = small_leaf;
        /* Body is still owed to gen_inline_functions, unlike the auto
         * path below which compiles the standalone copy right here. */
        sym->type.ref->f.func_deferred_inline = 1;
      }
    }

    /* Scan saved token stream for __builtin_va_arg_pack() usage.
     * If found, mark the function so call sites can expand it. */
    if (fn->func_str && sym->type.ref)
    {
      const int *p = tok_str_buf(fn->func_str);
      while (*p != TOK_EOF && *p != 0)
      {
        if (*p == TOK_builtin_va_arg_pack)
        {
          sym->type.ref->f.func_va_arg_pack = 1;
          break;
        }
        /* Skip token payload */
        int t = *p++;
        switch (t)
        {
        case TOK_CINT:
        case TOK_CUINT:
        case TOK_CCHAR:
        case TOK_LCHAR:
        case TOK_CCHAR16:
        case TOK_CFLOAT:
        case TOK_CFLOAT_I:
        case TOK_CINT_I:
        case TOK_CUINT_I:
        case TOK_LINENUM:
        case TOK_PACK_REPLAY:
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
      }
    }
  }
  else if (sym->type.ref && sym->type.ref->f.func_type != FUNC_ELLIPSIS && !sym->type.ref->f.func_alwinl &&
           !sym->type.ref->f.func_noinline && !sym->type.ref->f.func_ctor && !sym->type.ref->f.func_dtor &&
           /* Only auto-inline functions whose signature is safe: scalar/pointer
            * params that fit in 32-bit registers, and scalar or struct return
            * types.  64-bit types and struct *parameters* are not handled.
            * Returns 2 for void+llong signatures (body-length gated below). */
           auto_inline_sig_ok(sym) && (TCC_OPT(tcc_state, opt_inline_functions) || TCC_OPT(tcc_state, opt_inline_small)) &&
           /* Don't auto-inline functions with VLA parameters: the VLA size
            * expressions (which may have side effects like i++) are evaluated
            * during function prolog, outside the saved body token stream.
            * Inlining would replay only the body, losing those side effects. */
           !func_has_vla_param_exprs(sym))
  {
    /* Auto-inline candidate: save the body as a token stream so call
     * sites within this TU can replay it.
     *
     * Static functions: defer standalone compilation; suppress it entirely
     *   if all call sites are inlined and address not taken. We set
     *   VT_INLINE so gen_inline_functions handles deferred emission.
     *
     * Non-static functions: MUST always have a globally-visible symbol for
     *   other TUs. We compile the standalone definition immediately via
     *   token-stream replay (same mechanism as gen_inline_functions), then
     *   keep the token stream in inline_fns for call-site inlining within
     *   this TU. VT_INLINE is NOT set so ELF linkage stays global. */
    struct InlineFunc *fn;
    fn = tcc_mallocz(sizeof *fn);
    fn->filename = tcc_filename_intern(file->filename);
    fn->anchor = tcc_state->diag_anchor;
    fn->sym = sym;
    tcc_state->save_body_inline = fn;
    save_function_body(&fn->func_str, &fn->pack, &fn->opts, 1, sym);
    tcc_state->save_body_inline = NULL;

    int threshold = TCC_OPT(tcc_state, opt_inline_limit) > 0 ? TCC_OPT(tcc_state, opt_inline_limit)
                                                    : (TCC_OPT(tcc_state, opt_inline_functions) ? 60 : 30);
    int is_static = !!(sym->type.t & VT_STATIC);
    int body_len = fn->func_str ? fn->func_str->len : 0;

    if (TCC_LOG_INLINE_STRUCT)
      fprintf(stderr, "[auto-inline] candidate: %s  static=%d  len=%d  threshold=%d\n",
              get_tok_str(sym->v & ~SYM_FIELD, NULL), is_static, body_len, threshold);
    LOG_INLINE_STRUCT("[auto-inline] candidate: %s  static=%d  len=%d  threshold=%d  ret_btype=%d",
                      get_tok_str(sym->v & ~SYM_FIELD, NULL), is_static, body_len, threshold,
                      sym->type.ref ? (sym->type.ref->type.t & VT_BTYPE) : -1);

    Section *saved_text = cur_text_section;
    cur_text_section = ad_section ? ad_section : function_text_section(tcc_state, sym);
    if (cur_text_section->sh_num > bss_section->sh_num)
      cur_text_section->sh_flags = text_section->sh_flags;

    /* Void-returning functions with 64-bit params: only inline very
     * short bodies (≤ 15 tokens) — longer bodies may trigger an IR
     * coalescing bug with narrowed locals. */
    int void_llong_limit = (auto_inline_sig_ok(sym) == 2) ? 15 : threshold;
    if (fn->func_str && body_len <= void_llong_limit && !inline_body_has_apply_args(fn->func_str) &&
        !inline_body_has_unsafe_loops(fn->func_str))
    {
      if (TCC_LOG_INLINE_STRUCT)
        fprintf(stderr, "[auto-inline] SMALL: registering %s as inline candidate\n",
                get_tok_str(sym->v & ~SYM_FIELD, NULL));

      /* Small enough: register as inline candidate for call-site replay.
       *
       * We compile the standalone definition immediately for BOTH static
       * and non-static functions.  We deliberately do NOT set VT_INLINE:
       *   - Setting VT_INLINE would defer compilation to gen_inline_functions,
       *     but alias attributes and other code may reference sym->c before
       *     gen_inline_functions runs, causing "aliased to undefined symbol"
       *     errors and similar failures.
       *   - The standalone definition is always emitted.  Under
       *     -ffunction-sections it lands in its own .text.<name>
       *     section, and the linker's gc_sections() drops it when
       *     every call site was inlined and the address never taken.
       *     (Before function-sections was real, this sentence claimed
       *     --gc-sections would collect it out of the monolithic
       *     .text, which was never true -- section-granularity GC
       *     cannot drop a function from a section it shares.)
       *
       * fn->func_str is preserved (not consumed) so call-site replay
       * can still inline the body later.  The compilation uses an owning
       * COPY of the token stream.
       *
       * Save/restore tok+tokc: the replay leaves tok=TOK_EOF which would
       * cause the outer decl() loop to stop parsing prematurely. */
      sym->type.ref->f.func_auto_inline = 1;
      /* Set VT_INLINE for static functions so can_inline_eval=1 at call sites.
       * Non-static functions must NOT get VT_INLINE — their standalone definition
       * must remain globally visible for other translation units. */
      if (is_static)
        sym->type.t |= VT_INLINE;
      dynarray_add(&tcc_state->inline_fns, &tcc_state->nb_inline_fns, fn);

      TokenString *compile_ts = tok_str_borrow(fn->func_str, body_len);
      compile_ts->owner = fn->func_str; /* for tok_str_release_parsed */
      int saved_outer_tok = tok;
      const int saved_outer_yasc = tcc_state->yasc; /* the replay sets its own dialect */
      CValue saved_outer_tokc = tokc;
      if (TCC_LOG_INLINE_STRUCT)
        fprintf(stderr, "[auto-inline] SMALL: compiling standalone for %s\n",
                get_tok_str(sym->v & ~SYM_FIELD, NULL));
      tcc_state->had_nested_funcs = 0;
      TokenString *saved_replay = tcc_state->compile_replay;
      tcc_state->compile_replay = compile_ts;
      OptSnap saved_snap;
      opt_snap_enter(tcc_state, &fn->opts, &saved_snap);
      begin_macro(compile_ts, 2); /* borrowed tokens: only the header is freed */
      next();
      gen_function(sym);
      end_macro();
      opt_snap_leave(tcc_state, &saved_snap);
      tcc_state->compile_replay = saved_replay;
      tok = saved_outer_tok;
      tcc_state->yasc = saved_outer_yasc;
      tokc = saved_outer_tokc;
      /* Revoke auto-inline for functions that contain nested function
       * definitions — their closure/trampoline semantics cannot be
       * replicated by token-replay inline expansion. */
      if (tcc_state->had_nested_funcs)
      {
        sym->type.ref->f.func_auto_inline = 0;
        if (is_static)
          sym->type.t &= ~VT_INLINE;
      }
      /* gen_function's post-opt check will revoke auto_inline
       * if the compiled IR exceeds 8 instructions. */
      /* If auto_inline was revoked (either by had_nested_funcs above or
       * by gen_function's post-opt size/call-count check), the function
       * is already compiled standalone and won't be inlined at any
       * callsite.  If the body is pure and within the eval-only cap,
       * promote to func_eval_only_inline so try_inline_const_eval can
       * still fold all-constant calls (mirrors the TOO-LARGE branch's
       * retroactive promotion below).  Otherwise free the token stream
       * so gen_inline_functions doesn't re-emit a duplicate body.
       * Skip the promotion path when nested funcs revoked: token-replay
       * cannot reproduce closure/trampoline semantics. */
      if (!sym->type.ref->f.func_auto_inline)
      {
        /* A register-only loop body (func_const_arg_loop, set from the
         * optimized IR) is exempt from the no-side-effects rule: the
         * counter and accumulator updates that trip it (`i++`, `n += x`)
         * are exactly what a loop is made of, and the loop is why the
         * body was demoted.  CTFE re-checks side effects before it
         * evaluates, so only the all-constant-argument replay path gains
         * these — where ssa:loop_const_sim collapses the expanded loop to
         * its final value. */
        int loop_helper = sym->type.ref->f.func_const_arg_loop;
        int promote_eval_only = !tcc_state->had_nested_funcs && fn->func_str && body_len <= 160 &&
                                !inline_body_has_apply_args(fn->func_str) &&
                                (loop_helper || !inline_body_has_side_effects(fn->func_str));
        if (promote_eval_only)
        {
          sym->type.ref->f.func_eval_only_inline = 1;
          /* VT_INLINE already set above for static; keep it set so
           * gen_inline_functions' eval-only skip branch catches us. */
        }
        else if (sym->type.ref->f.func_late_reopt ||
                 sym->type.ref->f.func_keep_tokens_for_noreturn)
        {
          /* Keep tokens — end-of-TU late_reopt may re-compile (either
           * already flagged, or pending noreturn-propagation decision). */
        }
        else if (sym->type.ref->f.tu_static_writer)
        {
          /* Keep tokens — function writes >=1 non-const static global;
           * end-of-TU TU-wide DSE analysis may decide to re-compile via
           * late_reopt to eliminate dead static stores. */
        }
        else
        {
          if (is_static)
            sym->type.t &= ~VT_INLINE;
          if (fn->func_str)
          {
            inline_fn_drop_tokens(fn);
            fn->func_str = NULL;
          }
          fn->sym = NULL;
        }
      }
      if (TCC_LOG_INLINE_STRUCT)
        fprintf(stderr, "[auto-inline] SMALL: done compiling %s sym->c=%d\n",
                get_tok_str(sym->v & ~SYM_FIELD, NULL), (int)sym->c);
    }
    else
    {
      /* Too large to inline-expand, but if the body is pure and under
       * a higher eval-only cap, keep the token stream so
       * try_inline_const_eval can still fold all-constant calls.
       * Regular inline-expansion paths skip functions tagged
       * func_eval_only_inline. */
      const int eval_only_cap = 160;
      int has_apply = fn->func_str ? inline_body_has_apply_args(fn->func_str) : 0;
      int has_side = fn->func_str ? inline_body_has_side_effects(fn->func_str) : 1;
      int eval_only_candidate = fn->func_str && body_len <= eval_only_cap && !has_apply && !has_side;

      if (TCC_LOG_INLINE_STRUCT)
        fprintf(
            stderr,
            "[auto-inline] TOO LARGE: compiling %s normally (len=%d > threshold=%d) cap=%d apply=%d side=%d%s\n",
            get_tok_str(sym->v & ~SYM_FIELD, NULL), body_len, threshold, eval_only_cap, has_apply, has_side,
            eval_only_candidate ? " (eval-only retained)" : "");

      if (eval_only_candidate)
      {
        sym->type.ref->f.func_eval_only_inline = 1;
        if (is_static)
          sym->type.t |= VT_INLINE;
        dynarray_add(&tcc_state->inline_fns, &tcc_state->nb_inline_fns, fn);

        TokenString *compile_ts = tok_str_borrow(fn->func_str, body_len);
        compile_ts->owner = fn->func_str; /* for tok_str_release_parsed */

        int saved_outer_tok = tok;

        const int saved_outer_yasc = tcc_state->yasc; /* the replay sets its own dialect */
        CValue saved_outer_tokc = tokc;
        TokenString *saved_replay = tcc_state->compile_replay;
        tcc_state->compile_replay = compile_ts;
        OptSnap saved_snap;
        opt_snap_enter(tcc_state, &fn->opts, &saved_snap);
        begin_macro(compile_ts, 2); /* borrowed tokens: only the header is freed */
        next();
        gen_function(sym);
        end_macro();
        opt_snap_leave(tcc_state, &saved_snap);
        tcc_state->compile_replay = saved_replay;
        tok = saved_outer_tok;
        tcc_state->yasc = saved_outer_yasc;
        tokc = saved_outer_tokc;
        /* Promoted as a small straight-line leaf: inline it at every call
         * site, not only the all-constant ones. */
        if (sym->type.ref->f.func_small_leaf)
          sym->type.ref->f.func_eval_only_inline = 0;
      }
      else if (fn->func_str)
      {
        int saved_outer_tok = tok;
        const int saved_outer_yasc = tcc_state->yasc; /* the replay sets its own dialect */
        CValue saved_outer_tokc = tokc;
        const int post_opt_inline_cap = 512;
        if (body_len <= post_opt_inline_cap)
        {
          /* Preserve token stream for post-optimization re-inlining.
           * Compile from a copy (same pattern as the small-function path). */
          dynarray_add(&tcc_state->inline_fns, &tcc_state->nb_inline_fns, fn);
          TokenString *compile_ts = tok_str_borrow(fn->func_str, body_len);
          compile_ts->owner = fn->func_str; /* for tok_str_release_parsed */
          TokenString *saved_replay = tcc_state->compile_replay;
          tcc_state->compile_replay = compile_ts;
          OptSnap saved_snap;
          opt_snap_enter(tcc_state, &fn->opts, &saved_snap);
          begin_macro(compile_ts, 2); /* borrowed tokens: only the header is freed */
          next();
          gen_function(sym);
          end_macro();
          opt_snap_leave(tcc_state, &saved_snap);
          tcc_state->compile_replay = saved_replay;
          if (sym->type.ref->f.func_small_leaf || sym->type.ref->f.func_inl_few_callers) {
            /* Promoted as a small straight-line leaf (see gen_function):
             * its optimized body is what gets duplicated, not its tokens,
             * so it inlines at every call site.  A few-callers leaf inlines
             * at each of its few sites. */
          } else if (sym->type.ref->f.func_auto_inline) {
            /* Retroactively promoted: convert to eval-only so callsite
             * inlining only fires when ALL args are compile-time constants.
             * The original body is too large for unconditional inlining. */
            sym->type.ref->f.func_auto_inline = 0;
            sym->type.ref->f.func_eval_only_inline = 1;
          } else if (sym->type.ref->f.func_late_reopt ||
                     sym->type.ref->f.func_keep_tokens_for_noreturn) {
            /* Keep tokens — end-of-TU late_reopt may re-compile. */
          } else if (sym->type.ref->f.tu_static_writer) {
            /* Keep tokens — TU-wide DSE may flag this for re-compile. */
          } else {
            /* Not promoted: prevent gen_inline_functions re-compilation. */
            inline_fn_drop_tokens(fn);
            fn->func_str = NULL;
            fn->sym = NULL;
          }
        }
        else
        {
          /* Body exceeds post_opt_inline_cap.  If the function writes a
           * non-const static, we still need its tokens for end-of-TU
           * re-compilation; preserve them by going through the same
           * inline_fns path used for the smaller-body case. */
          if (TCC_OPT(tcc_state, opt_dead_store)) {
            TokenString *compile_ts = tok_str_borrow(fn->func_str, body_len);
            compile_ts->owner = fn->func_str; /* for tok_str_release_parsed */
            dynarray_add(&tcc_state->inline_fns, &tcc_state->nb_inline_fns, fn);
            TokenString *saved_replay = tcc_state->compile_replay;
            tcc_state->compile_replay = compile_ts;
            OptSnap saved_snap;
            opt_snap_enter(tcc_state, &fn->opts, &saved_snap);
            begin_macro(compile_ts, 2); /* borrowed tokens: only the header is freed */
            next();
            gen_function(sym);
            end_macro();
            opt_snap_leave(tcc_state, &saved_snap);
            tcc_state->compile_replay = saved_replay;
            if (!sym->type.ref->f.tu_static_writer &&
                !sym->type.ref->f.func_late_reopt &&
                !sym->type.ref->f.func_keep_tokens_for_noreturn &&
                /* A small straight-line leaf inlines at every call site
                 * whatever its source length: its optimized size (a few
                 * ops) is what gets duplicated.  Zig's MultiArrayList.slice
                 * is 536 tokens and 8 ops once its loop unrolls. */
                !sym->type.ref->f.func_small_leaf) {
              /* Not a static writer — discard tokens to save memory. */
              inline_fn_drop_tokens(fn);
              fn->func_str = NULL;
              fn->sym = NULL;
            }
          } else {
            TokenString *ts = fn->func_str;
            fn->func_str = NULL;
            OptSnap saved_snap;
            opt_snap_enter(tcc_state, &fn->opts, &saved_snap);
            begin_macro_kept(ts);
            next();
            gen_function(sym);
            end_macro();
            opt_snap_leave(tcc_state, &saved_snap);
            tcc_free(fn->pack);
            inline_func_free_rare(fn);
            tcc_free(fn);
          }
        }
        tok = saved_outer_tok;
        tcc_state->yasc = saved_outer_yasc;
        tokc = saved_outer_tokc;
      }
      else
      {
        tcc_free(fn->pack);
        inline_func_free_rare(fn);
        tcc_free(fn);
      }
    }

    cur_text_section = saved_text;
  }
  else
  {
    /* compute text section */
    cur_text_section = ad_section;
    if (!cur_text_section)
      cur_text_section = function_text_section(tcc_state, sym);
    else if (cur_text_section->sh_num > bss_section->sh_num)
      cur_text_section->sh_flags = text_section->sh_flags;
    /* When -fdead-store-elimination is enabled, save the body as a
     * token stream so the end-of-TU late_reopt pass can re-compile
     * this function if TU-wide analysis flags it as a writer of a
     * static global with no reachable readers.  This path covers
     * functions that auto_inline_sig_ok rejects (e.g., double/long
     * double params), which would otherwise never reach gen_late_reopt
     * because they are not in inline_fns.  Bound the saved body
     * length so very large functions don't pin extra memory. */
    const int late_reopt_cap = 512;
    if (TCC_OPT(tcc_state, opt_dead_store))
    {
      struct InlineFunc *fn = tcc_mallocz(sizeof *fn);
      fn->filename = tcc_filename_intern(file->filename);
    fn->anchor = tcc_state->diag_anchor;
      fn->sym = sym;
      fn->func_str = NULL;
      save_function_body(&fn->func_str, &fn->pack, &fn->opts, 1, sym);
      int body_len = fn->func_str ? fn->func_str->len : 0;
      if (fn->func_str && body_len > 0 && body_len <= late_reopt_cap)
      {
        dynarray_add(&tcc_state->inline_fns, &tcc_state->nb_inline_fns, fn);
        TokenString *compile_ts = tok_str_borrow(fn->func_str, body_len);
        compile_ts->owner = fn->func_str; /* for tok_str_release_parsed */
        int saved_outer_tok = tok;
        const int saved_outer_yasc = tcc_state->yasc; /* the replay sets its own dialect */
        CValue saved_outer_tokc = tokc;
        tcc_state->had_nested_funcs = 0;
        TokenString *saved_replay = tcc_state->compile_replay;
        tcc_state->compile_replay = compile_ts;
        OptSnap saved_snap;
        opt_snap_enter(tcc_state, &fn->opts, &saved_snap);
        begin_macro(compile_ts, 2); /* borrowed tokens: only the header is freed */
        next();
        gen_function(sym);
        end_macro();
        opt_snap_leave(tcc_state, &saved_snap);
        tcc_state->compile_replay = saved_replay;
        tok = saved_outer_tok;
        tcc_state->yasc = saved_outer_yasc;
        tokc = saved_outer_tokc;
        /* Token-replay cannot reproduce nested function closure
         * semantics during re-compile; drop tokens in that case.
         * Otherwise keep only bodies that either write statics for
         * TU-wide DSE or were speculatively preserved for call-fact
         * late reopt. */
        if (tcc_state->had_nested_funcs ||
            (!sym->type.ref->f.tu_static_writer &&
             !sym->type.ref->f.func_keep_tokens_for_noreturn &&
             !sym->type.ref->f.func_late_reopt))
        {
          inline_fn_drop_tokens(fn);
          fn->func_str = NULL;
          fn->sym = NULL;
        }
      }
      else
      {
        /* Body empty or exceeds the cap: compile via replay (if we
         * have a saved stream) without inline_fns preservation. */
        if (fn->func_str)
        {
          int saved_outer_tok2 = tok;
          const int saved_outer_yasc2 = tcc_state->yasc; /* the replay sets its own dialect */
          CValue saved_outer_tokc2 = tokc;
          TokenString *ts = fn->func_str;
          fn->func_str = NULL;
          OptSnap saved_snap;
          opt_snap_enter(tcc_state, &fn->opts, &saved_snap);
          begin_macro_kept(ts);
          next();
          gen_function(sym);
          end_macro();
          opt_snap_leave(tcc_state, &saved_snap);
          tok = saved_outer_tok2;
          tcc_state->yasc = saved_outer_yasc2;
          tokc = saved_outer_tokc2;
        }
        else
        {
          gen_function(sym);
        }
        tcc_free(fn->pack);
        inline_func_free_rare(fn);
        tcc_free(fn);
      }
    }
    else
    {
      gen_function(sym);
    }
    /* Nested functions are now compiled inside gen_function,
     * before pop_local_syms, so parent locals are still accessible. */
  }
}

/* -finline-functions-called-once: save a function's body instead of
 * generating it, so the end of the TU (gen_deferred_function_bodies) knows
 * every body -- and every call site -- before it generates any of them.  A
 * non-static function is deferred too: it is always emitted, but a caller
 * compiled at its definition could inline nothing defined further down.  A
 * static inline, an old-style or variadic definition, and one whose VLA
 * parameters evaluate expressions at the definition are left alone. */
/* Whether T, the token before a name followed by '(', ends the declaration
 * specifiers of a block-scope declaration (`zig_extern zig_i128 __divti3(...);`
 * in zig.h): a type keyword or a typedef name.  The name is being declared,
 * with its prototype, not called. */
static int tok_ends_decl_specifiers(int t)
{
  switch (t)
  {
  case TOK_VOID: case TOK_CHAR: case TOK_INT: case TOK_FLOAT: case TOK_DOUBLE: case TOK_BOOL:
  case TOK_FLOAT32: case TOK_FLOAT64: case TOK_FLOAT32X: case TOK_FLOAT16: case TOK_FP16: case TOK_BF16:
  case TOK_SHORT: case TOK_LONG: case TOK_UNSIGNED: case TOK_SIGNED1: case TOK_SIGNED2: case TOK_SIGNED3:
  case TOK_CONST1: case TOK_CONST2: case TOK_CONST3:
  case TOK_VOLATILE1: case TOK_VOLATILE2: case TOK_VOLATILE3:
    return 1;
  }
  if (t < TOK_UIDENT)
    return 0;
  Sym *s = sym_find(t);
  return s && (s->type.t & VT_TYPEDEF);
}

/* Whether BODY calls a function that has no prototype here: an identifier
 * with no declaration in scope (an implicit declaration), or one declared
 * without a prototype.  Replayed at the end of the TU, the call would be
 * checked against a prototype that only appears further down -- pr47428's
 * `fn (0)` became "too few arguments".  Token replay cannot restore the scope
 * as of the definition, so such a body is generated here instead.  An
 * identifier that is a parameter, or that the body mentioned before (a local
 * function pointer), is not a file-scope reference; nor is a predefined token
 * (a builtin unary() expands itself, or a library name like memcpy), nor a
 * struct/union/enum tag. */
static int body_calls_unprototyped(Sym *sym, TokenString *body)
{
  const int *start = tok_str_buf(body), *p = start, *end = start + body->len;
  int prev = 0;
  CValue cv;
  while (p < end)
  {
    int t;
    const int *at = p, *next_tok;
    tok_get(&t, &p, &cv);
    for (next_tok = p; next_tok < end && *next_tok == TOK_LINENUM;)
      next_tok += 2;
    /* yasc's cast<PERM(T), ...>: `as(`, `ptr(`, `trunc(` name permissions,
       not functions -- skip to the '>' that closes the list */
    if ((t == TOK_cast || t == TOK_unsafe_cast) && !sym_find(t) && next_tok < end && *next_tok == TOK_LT)
    {
      int depth = 0;
      p = next_tok;
      tok_get(&t, &p, &cv); /* the '<' */
      while (p < end)
      {
        tok_get(&t, &p, &cv);
        if (t == '(')
          depth++;
        else if (t == ')')
          depth--;
        else if (t == TOK_GT && depth <= 0)
          break;
      }
      prev = TOK_GT;
      continue;
    }
    /* A tag after struct/union/enum names a type: `struct T (*fp)(void)`. */
    if (t >= TOK_UIDENT && prev != '.' && prev != TOK_ARROW && prev != TOK_STRUCT && prev != TOK_UNION &&
        prev != TOK_ENUM && next_tok < end && *next_tok == '(')
    {
      Sym *s = sym_find(t);
      if (s && !IS_ASM_SYM(s))
      {
        if ((s->type.t & VT_BTYPE) == VT_FUNC && s->type.ref->f.func_type == FUNC_OLD)
          return 1;
      }
      else if (t >= TOK_BUILTIN_END)
      {
        int local = tok_ends_decl_specifiers(prev);
        for (Sym *param = sym_first(sym->type.ref); param && !local; param = param->next)
          local = (param->v & ~SYM_FIELD) == t;
        for (const int *q = start; q < at && !local;)
        {
          int u;
          CValue ucv;
          tok_get(&u, &q, &ucv);
          local = u == t;
        }
        if (!local)
          return 1;
      }
    }
    if (t != TOK_LINENUM)
      prev = t;
  }
  return 0;
}

/* At a function definition, before it merges into the declarations before
 * it: -Wstrict-prototypes, a definition that is not a prototype (an old-style
 * one, or `()` before C23) with no prototype before it; -Wmissing-prototypes,
 * a global function (not main, not inline) with no prototype before it --
 * how a header and its source drift apart.  A yasc module's export is its
 * declaration (the interface is made from it). */
static void definition_prototype_checks(int v, CType *type, int line, int in_module)
{
  Sym *prev = sym_find(v);
  int proto_before;
  while (prev && prev->sym_scope)
    prev = prev->prev_tok;
  proto_before = prev && (prev->type.t & VT_BTYPE) == VT_FUNC && prev->type.ref->f.func_type != FUNC_OLD;
  if (proto_before)
    return;
  if (type->ref->f.func_type == FUNC_OLD)
    tcc_warning_once_at(warn_strict_prototypes, line, "function declaration isn't a prototype");
  if (!in_module && !(type->t & (VT_STATIC | VT_INLINE)) && !type->ref->f.func_rewritten_extern_inline &&
      strcmp(get_tok_str(v, NULL), "main"))
    tcc_warning_once_at(warn_missing_prototypes, line, "no previous prototype for '%s'", get_tok_str(v, NULL));
}

static int defer_function_body(Sym *sym, Section *section)
{
  if (!(TCC_OPT(tcc_state, opt_inline_called_once) || TCC_OPT(tcc_state, opt_drop_unused_statics)) || func_has_vla_param_exprs(sym) ||
      (sym->type.t & VT_INLINE) || !sym->type.ref || sym->type.ref->f.func_type != FUNC_NEW || sym->a.nested_func)
    return 0;
  DeferredFunc *d = tcc_mallocz(sizeof *d);
  d->filename = tcc_filename_intern(file->filename);
  d->anchor = tcc_state->diag_anchor;
  d->sym = sym;
  d->section = section;
  tcc_state->save_body_deferred = d;
  save_function_body(&d->body, &d->pack, &d->opts, 0, sym);
  tcc_state->save_body_deferred = NULL;
  int unprototyped = body_calls_unprototyped(sym, d->body);
  tok_str_release(d->body);
  if (unprototyped)
  {
    /* Generate it now, from the saved tokens, as if never deferred. */
    int saved_tok = tok, saved_line = file->line_num;
    const int saved_yasc = tcc_state->yasc; /* the replay sets its own dialect */
    CValue saved_tokc = tokc;
    define_deferred_function(d);
    tok = saved_tok;
    tokc = saved_tokc;
    tcc_state->yasc = saved_yasc;
    file->line_num = saved_line;
    tcc_free(d->pack);
    tcc_free(d);
    return 1;
  }
  dynarray_add(&tcc_state->deferred_fns, &tcc_state->nb_deferred_fns, d);
  return 1;
}

/* Generate a body defer_function_body saved: replay its tokens through the
 * definition path it skipped. */
void define_deferred_function(DeferredFunc *d)
{
  TokenString *body = d->body;
  int saved_pack[PACK_STACK_SIZE + 1];
  int saved_budget = called_once_budget_begin(body->len);
  Sym *saved_sym = tcc_state->deferred_sym;
  int saved_sites = tcc_state->deferred_call_sites;
  const int saved_anchor = tcc_diag_anchor_enter(tcc_state, d->anchor);
  tcc_state->deferred_sym = d->sym;
  tcc_state->deferred_call_sites = d->call_sites;
  d->body = NULL;
  tccpp_setfile_replay(d->filename);
  pp_pack_enter(tcc_state, d->pack, saved_pack);
  OptSnap saved_snap;
  opt_snap_enter(tcc_state, &d->opts, &saved_snap);
  /* Replayed through a borrowed header, so save_function_body can adopt the
   * body itself; if nothing does, it goes here as before. */
  TokenString *saved_deferred = tcc_state->deferred_body;
  int saved_adopted = tcc_state->deferred_adopted;
  tcc_state->deferred_body = body;
  tcc_state->deferred_adopted = 0;
  begin_macro(tok_str_borrow(body, body->len), 2);
  next();
  define_global_function(d->sym, d->section);
  end_macro();
  opt_snap_leave(tcc_state, &saved_snap);
  if (tcc_state->deferred_adopted != 1)
    tok_str_free(body); /* not adopted, or adopted and dropped */
  tcc_state->deferred_body = saved_deferred;
  tcc_state->deferred_adopted = saved_adopted;
  pp_pack_leave(tcc_state, saved_pack);
  tcc_state->deferred_sym = saved_sym;
  tcc_state->deferred_call_sites = saved_sites;
  tcc_state->diag_anchor = saved_anchor;
  called_once_budget_end(saved_budget);
}

/* A copy of STR, to replay without consuming it. */
TokenString *tok_str_clone(TokenString *str)
{
  TokenString *copy = tok_str_alloc();
  for (const int *p = tok_str_buf(str), *end = p + str->len; p < end; p++)
    tok_str_add(copy, *p);
  tok_str_sys_copy(str, copy);
  return copy;
}

/* Complete TYPE, an array whose size its initializer decides, from the saved
 * tokens INIT: the size-only pass decl_initializer_alloc runs first, over a
 * copy, so INIT stays whole for the replay. */
static void size_array_from_saved_init(CType *type, TokenString *init)
{
  TokenString *copy = tok_str_clone(init);
  int saved_tok = tok, saved_line = file->line_num, saved_nocode_wanted = nocode_wanted;
  CValue saved_tokc = tokc;
  init_params ip = {0};
  /* Unshare the size-holding ref, as decl_initializer_alloc does: a typedef
   * of an unsized array keeps its own. */
  type->ref = sym_push(SYM_FIELD, &type->ref->type, 0, type->ref->c);
  ip.flex_array_ref = type->ref;
  nocode_wanted |= DATA_ONLY_WANTED;
  begin_macro(copy, 1);
  next();
  decl_initializer(&ip, type, 0, DIF_FIRST | DIF_SIZE_ONLY, -1);
  end_macro();
  nocode_wanted = saved_nocode_wanted;
  tok = saved_tok;
  tokc = saved_tokc;
  file->line_num = saved_line;
}

/* -fdrop-unused-statics: save the initializer of a file-scope static object
 * instead of parsing it, so the end of the TU (prune_unused_statics) emits it
 * only if something live refers to it.  The symbol is declared now, with its
 * complete type, so every later mention resolves; until it is defined it is
 * undefined (or still tentative), which no initializer-reading fold trusts.
 * An object whose size its initializer decides, or that carries attributes
 * about where or whether it is emitted, is defined here as before. */
static int defer_static_data(CType *type, AttributeDef *ad, int r, int v)
{
  int align;
  if (!TCC_OPT(tcc_state, opt_drop_unused_statics) || !(type->t & VT_STATIC) || (type->t & VT_EXTERN) || ad->section ||
      ad->a.used || ad->alias_target || ad->asm_label || ad->cleanup_func)
    return 0;
  const int unsized = type_size(type, &align) < 0;
  if (unsized && (!(type->t & VT_ARRAY) || type_size(&type->ref->type, &align) < 0))
    return 0;
#ifdef CONFIG_TCC_BCHECK
  if (tcc_state->do_bounds_check)
    return 0;
#endif
  if ((type->t & VT_BTYPE) == VT_STRUCT)
  {
    Sym *field = sym_first(type->ref);
    while (field && field->next)
      field = field->next;
    if (field && (field->type.t & VT_ARRAY) && field->type.ref->c < 0)
      return 0; /* a flexible array member: the initializer sizes it */
  }
  Sym *sym = sym_find(v);
  if (sym)
  {
    ElfSym *esym = sym->c ? elfsym(sym) : NULL;
    if (!(sym->type.t & VT_EXTERN) || (esym && esym->st_shndx != SHN_UNDEF && esym->st_shndx != SHN_COMMON))
      return 0; /* already defined: let the definition path report it */
  }
  /* an aggregate's initializer not in braces (nor a string, nor a compound
     literal) is an error: said now, as the definition path says it (saved,
     the ',' after its first element would end it) */
  if ((type->t & VT_ARRAY || (type->t & VT_BTYPE) == VT_STRUCT) && !(type->t & VT_VECTOR) && tok != '{' &&
      !TOK_IS_STR(tok) && tok != '(')
    return 0;
  TokenString *init;
  int *pack = pp_pack_snapshot(tcc_state); /* the initializer replays at the end of the TU */
  /* The initializer's dialect as read, and its file: the token read after
     its ';' may already be another file's, and a header that ends with it
     is closed by then, its name freed with it. */
  const int dialect = tcc_state->yasc;
  const char *const data_file = file ? tcc_filename_intern(file->filename) : NULL;
  const int file_dialect = file ? file->yasc : dialect;
  skip_save_stop_semicolon = 1; /* a ';' right in its braces ends it: no initializer holds one */
  skip_or_save_block(&init);
  skip_save_stop_semicolon = 0;
  if (unsized)
  {
    saved_block_hold(init);
    size_array_from_saved_init(type, init);
    if (type_size(type, &align) < 0)
      tcc_error("unknown type size");
    saved_block_take();
  }
  /* A replay starts in the dialect of that file's name (tccpp_setfile_replay),
     which a `#pragma tcc c_begin` section of a yasc file is not in, though it
     cleared file->yasc: say the dialect the initializer was read in first,
     as save_function_body does for a saved body. */
  if (data_file &&
      (dialect != file_dialect || dialect != (tcc_state->nb_yasc_files && tcc_yasc_file(tcc_state, data_file))))
    tok_str_lead_yasc(init, dialect);
  /* Declared, not defined, until the replay: the way a tentative static
   * is (decl() marks an uninitialized one VT_EXTERN). */
  CType declared = *type;
  declared.t |= VT_EXTERN;
  if (sym)
    patch_storage(sym, ad, &declared);
  else
  {
    sym = sym_push(v, &declared, r | VT_SYM, 0);
    patch_storage(sym, ad, NULL);
  }
  DeferredData *d = tcc_mallocz(sizeof *d);
  d->filename = data_file ? data_file : tcc_filename_intern(file->filename);
  d->anchor = tcc_state->diag_anchor;
  d->sym = sym;
  d->type = *type;
  d->ad = *ad;
  d->r = r;
  d->pack = pack;
  /* As a saved body is: a 16-byte header, the tokens in the spill file. */
  init = tok_str_keep(init);
  tok_str_spill(init);
  d->init = init;
  dynarray_add(&tcc_state->deferred_data, &tcc_state->nb_deferred_data, d);
  tcc_diag_queue_begin(tcc_state); /* its initializer speaks at the end of the unit */
  if (tcc_state->diag_in_parse) /* before what the parse says after it (driver/diag_out.c) */
    tcc_state->diag_anchor = ++tcc_state->diag_decl_seq;
  return 1;
}

/* Define an object defer_static_data saved: replay its initializer through
 * the allocation it skipped. */
static void define_deferred_data_replay(void *arg)
{
  DeferredData *d = arg;
  TokenString *init = d->init;
  d->init = NULL;
  begin_macro_kept(init);
  next();
  decl_initializer_alloc(&d->type, &d->ad, d->r, 1, d->sym->v, 1);
  if (tok != TOK_EOF)
    expect("';'");
  end_macro();
}

/* An error in the initializer ends its replay; the next one goes on
   (core/recover.c). */
void define_deferred_data(DeferredData *d)
{
  int saved_pack[PACK_STACK_SIZE + 1];
  const int anchor = tcc_diag_anchor_enter(tcc_state, d->anchor);
  const int saved_yasc = tcc_state->yasc; /* the replay sets its own dialect */
  tccpp_setfile_replay(d->filename);
  pp_pack_enter(tcc_state, d->pack, saved_pack);
  replay_recovering(define_deferred_data_replay, d);
  pp_pack_leave(tcc_state, saved_pack);
  tcc_state->yasc = saved_yasc;
  tcc_state->diag_anchor = anchor;
}

/* Parse the initializer of an object prune_unused_statics dropped, for its
 * diagnostics only: an invalid initializer is an error whether or not the
 * object is used (96_nodata_wanted).  Under check_only nothing reaches the
 * object file; the initializer is laid out in check_scratch. */
typedef struct
{
  DeferredData *d;
  TokenString *init;
} DroppedDataReplay;

static void check_dropped_deferred_data_replay(void *arg)
{
  DroppedDataReplay *a = arg;
  int align, size = type_size(&a->d->type, &align);
  init_params p = {0};
  p.sec = tcc_state->check_scratch;
  const unsigned long addr = section_add(p.sec, size > 0 ? size : 0, align > 0 ? align : 1);
  begin_macro_kept(a->init);
  next();
  decl_initializer(&p, &a->d->type, addr, DIF_FIRST, -1);
  init_ovr_free(&p);
  if (tok != TOK_EOF)
    expect("';'");
  end_macro();
}

void check_dropped_deferred_data(DeferredData *d, TokenString *init)
{
  DroppedDataReplay a = {d, init};
  int saved_pack[PACK_STACK_SIZE + 1];
  const int saved_nocode_wanted = nocode_wanted;
  nocode_wanted = DATA_ONLY_WANTED;
  const int anchor = tcc_diag_anchor_enter(tcc_state, d->anchor);
  const int saved_yasc = tcc_state->yasc; /* the replay sets its own dialect */
  tcc_state->check_only++;
  tccpp_setfile_replay(d->filename);
  pp_pack_enter(tcc_state, d->pack, saved_pack);
  replay_recovering(check_dropped_deferred_data_replay, &a); /* goes on after an error */
  pp_pack_leave(tcc_state, saved_pack);
  tcc_state->yasc = saved_yasc;
  tcc_state->check_only--;
  tcc_state->diag_anchor = anchor;
  nocode_wanted = saved_nocode_wanted;
}

/* The same for a function body (gen_function_check_only). */
void check_dropped_function(DeferredFunc *d, TokenString *body)
{
  int saved_pack[PACK_STACK_SIZE + 1];
  const int anchor = tcc_diag_anchor_enter(tcc_state, d->anchor);
  tccpp_setfile_replay(d->filename);
  pp_pack_enter(tcc_state, d->pack, saved_pack);
  OptSnap saved_snap;
  opt_snap_enter(tcc_state, &d->opts, &saved_snap);
  begin_macro_kept(body);
  next();
  gen_function_check_only(d->sym);
  end_macro();
  opt_snap_leave(tcc_state, &saved_snap);
  pp_pack_leave(tcc_state, saved_pack);
  tcc_state->diag_anchor = anchor;
}

/* -Wunused-*: the variable V just declared, at LINE: a local (or static
   local) followed to its scope's end, a file-scope static to the unit's */
static void unused_decl_var(int l, CType *type, AttributeDef *ad, int v, int line)
{
  Sym *sym = sym_find(v);
  if (!sym)
    return;
  if (l != VT_CONST)
    unused_declare_local(sym, line, ad->attr_unused || ad->a.used || ad->cleanup_func);
  else if (l == VT_CONST && (type->t & VT_STATIC))
  {
    if (ad->attr_unused)
      sym->ymod |= SYM_UNUSED_OK;
    if (!ad->a.used && !ad->section && !ad->alias_target)
      unused_declare_static(sym, line, 0);
  }
}

/* C23 `auto` / GNU `__auto_type` (ad->auto_tok): TYPE becomes the type of
   the initializer after lvalue conversion -- arrays and functions decay,
   top-level qualifiers go -- with the qualifiers and storage class written
   in the declaration specifiers.  The initializer is read once unevaluated
   for its type, as typeof reads its operand, and the declaration then goes
   on as if the type had been written: tok is '=' again, its tokens follow,
   and the ',' or ';' after them.  In yasc the pointer's qualifiers (owned,
   maybe, view) come with the type; a copy of an owned variable, member or
   dereference is an error, since nothing says whether it moves or is
   borrowed.  Any other owned value (a call's result, a cast of one) is taken
   as `T * owned q = ...` takes it. */
static void decl_auto_infer(CType *type, CType *btype, AttributeDef *ad, int v, int first)
{
  const char *kw = get_tok_str(ad->auto_tok, NULL);
  TokenString *init, *view;
  CType it;
  Sym *src, *saved_labels;
  int q, lval, *buf;

  if (type->t & VT_TYPEDEF)
    tcc_error("'%s' declares a variable, not a typedef", kw);
  if (!v || type->t != btype->t || type->ref != btype->ref)
    tcc_error("'%s' declares a plain name: the type comes from the initializer", kw);
  if (!first)
    tcc_error("'%s' declares one variable at a time", kw);
  if (tok != '=')
    tcc_error("'%s' needs an initializer to take the type from", kw);
  next();
  if (tok == '{')
    tcc_error("'%s' takes the type of an expression, not of a braced initializer", kw);
  skip_or_save_block(&init); /* up to the ',' or ';', which is kept for later */
  unget_tok(0);

  view = tok_str_borrow(init, init->len);
  begin_macro(view, 2);
  next();
  nocode_wanted++;
  unevaluated_operand++;
  saved_labels = global_label_stack;
  expr_eq();
  if (tok != TOK_EOF)
    expect("',' or ';'");
  it = vtop->type;
  src = yasc_vtop_var();
  lval = vtop->r & VT_LVAL;
  vpop();
  unevaluated_operand--;
  nocode_wanted--;
  /* The type-only parse must leave no label behind: one defined in a
     statement expression of the initializer sits on global_label_stack as
     LABEL_DEFINED, and the replay below would meet it again and reject it
     as a duplicate.  Undo the definitions this parse made -- a symbol it
     pushed is dropped from the -Wunused-label record (the replay's own
     definition is tracked then), unlinked from the label table and freed,
     so the replay pushes it again.  A forward reference the parse leaves
     behind (a goto to a label after the declaration) stays: the replay's
     label_find meets it, as it does today. */
  for (Sym **pl = &global_label_stack; *pl != saved_labels;)
  {
    Sym *s = *pl;
    if (s->r == LABEL_DEFINED)
    {
      Sym *prev = s->prev;
      s->ymod |= SYM_UNUSED_REF;
      unused_label_popped(s);
      sym_set_label_head(s->v, s->prev_tok);
      sym_free(s);
      *pl = prev;
    }
    else
      pl = &s->prev;
  }
  end_macro_to(view);

  if (it.t & (VT_ARRAY | VT_VLA))
  {
    /* VLAs decay to an element pointer just like fixed arrays; keeping VT_VLA
       would make decl reject the initializer as a VLA declaration. */
    it = it.ref->type;
    mk_pointer(&it);
  }
  else if ((it.t & VT_BTYPE) == VT_FUNC)
    mk_pointer(&it);
  else if (it.t & VT_BITFIELD)
    it.t &= ~VT_STRUCT_MASK;
  if ((it.t & VT_BTYPE) == VT_VOID)
    tcc_error("'%s' cannot take the type void", kw);
  it.t &= ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE | VT_RODATA_REL | VT_SELF_REL);

  q = type_yasc(&it);
  if ((q & YASC_OWNED) && !(q & (YASC_FRESH | YASC_UNCHECKED)) && lval)
  {
    if (src)
      tcc_error("'%s' would copy the owned pointer '%s': write move(%s) or borrow(%s)", kw, get_tok_str(src->v, NULL),
                get_tok_str(src->v, NULL), get_tok_str(src->v, NULL));
    tcc_error("'%s' would copy an owned pointer: write move(...) or borrow(...)", kw);
  }
  if (q & YASC_FRESH)
    yasc_requalify(&it, q & ~YASC_FRESH);

  if (btype->t & (VT_CONSTANT | VT_VOLATILE))
    parse_btype_qualify(&it, btype->t & (VT_CONSTANT | VT_VOLATILE));
  it.t |= btype->t & VT_STORAGE;
  *type = it;

  /* the initializer again, now for real: the replay ends where the saved
     tokens do (0 instead of TOK_EOF) and the ',' or ';' ungot above follows */
  buf = (int *)tok_str_buf(init);
  buf[init->len - 1] = 0;
  begin_macro(init, 1);
  tok = '=';
}

/* 'l' is VT_LOCAL or VT_CONST to define default storage type
   or VT_CMP if parsing old style parameter list
   or VT_JMP if parsing c99 for decl: for (int i = 0, ...) */
/* A nested function's assembler name, "name.N" (N counts every nested
   function of the unit).  Out of line: the buffer would sit in decl()'s
   frame, which a declaration's initializer puts on the parser's recursive
   path (calls in it, inline expansions). */
static __attribute__((noinline)) int nested_func_label(int v)
{
  static int nested_func_uid = 0;
  char mangled[256];
  snprintf(mangled, sizeof(mangled), "%s.%d", get_tok_str(v, NULL), nested_func_uid++);
  return tok_alloc(mangled, strlen(mangled))->tok;
}

/* The next NestedFunc slot, emptied (nb_nested_funcs counts it once it is
   made).  A slot is allocated once and reused by later parents: the pointer
   never moves. */
static __attribute__((noinline)) NestedFunc *nested_func_slot(void)
{
  if (tcc_state->nb_nested_funcs >= tcc_state->nested_funcs_capacity)
  {
    int old_capacity = tcc_state->nested_funcs_capacity;
    tcc_state->nested_funcs_capacity = old_capacity ? old_capacity * 2 : 4;
    tcc_state->nested_funcs =
        tcc_realloc(tcc_state->nested_funcs, tcc_state->nested_funcs_capacity * sizeof(NestedFunc *));
    memset(tcc_state->nested_funcs + old_capacity, 0,
           (tcc_state->nested_funcs_capacity - old_capacity) * sizeof(NestedFunc *));
  }
  if (!tcc_state->nested_funcs[tcc_state->nb_nested_funcs])
    tcc_state->nested_funcs[tcc_state->nb_nested_funcs] = tcc_mallocz(sizeof(NestedFunc));
  NestedFunc *nf = tcc_state->nested_funcs[tcc_state->nb_nested_funcs];
  nested_func_release(nf);
  memset(nf, 0, sizeof(*nf));
  pstrncpy(nf->filename, file->filename, sizeof(nf->filename));
  return nf;
}

/* A nested function's Sym: it lives on global_stack, bypassing external_sym
   (each parent may define a nested function of the same name), and its name
   binds in the defining block (nested_define, nested_auto_declare).  It is
   marked nested_func, which a use of the name in the parent body reads for
   the static chain, and named "name.N" (nested_func_label). */
static __attribute__((noinline)) Sym *nested_func_sym(int v, CType *type, AttributeDef *ad)
{
  type->t &= ~VT_EXTERN;
  type->t |= VT_STATIC;
  Sym *s = sym_push2(&global_stack, v, type->t, 0);
  s->r = VT_CONST | VT_SYM;
  s->a = ad->a;
  s->type.ref = type->ref;
  if (local_stack)
    sym_copy_ref(s, &global_stack);
  s->a.nested_func = 1;
  attr_apply_decl_facts(s, ad);
  s->asm_label = nested_func_label(v);
  put_extern_sym(s, cur_text_section, 0, 0); /* placeholder address */
  return s;
}

/* A block-scope `auto` prototype of V: the nested function defined later in
   the block, made now so the uses before the definition reach it (GNU C). */
static __attribute__((noinline)) Sym *nested_auto_proto(int v, CType *type, AttributeDef *ad)
{
  NestedFunc *nf = nested_auto_find(v);
  if (nf)
  {
    if (!is_compatible_types(&nf->sym->type, type))
      tcc_error("conflicting types for '%s'", get_tok_str(v, NULL));
    return nf->sym;
  }
  nf = nested_func_slot();
  nf->sym = nested_func_sym(v, type, ad);
  nf->parent_nf = tcc_state->current_nested_func; /* nested_chain_level */
  tcc_state->nb_nested_funcs++;
  tcc_state->had_nested_funcs = 1;
  nested_auto_declare(nf);
  return nf->sym;
}

/* The definition of a nested function an `auto` prototype made: the
   definition's type (its parameters have names) and attributes. */
static __attribute__((noinline)) void nested_auto_adopt(NestedFunc *nf, CType *type, AttributeDef *ad)
{
  Sym *s = nf->sym;
  type->t &= ~VT_EXTERN;
  type->t |= VT_STATIC;
  if (!is_compatible_types(&s->type, type))
    tcc_error("conflicting types for '%s'", get_tok_str(s->v, NULL));
  merge_funcattr(&type->ref->f, &s->type.ref->f);
  merge_symattr(&ad->a, &s->a);
  /* what the prototype and the uses before the definition already set on the
     symbol outlives the definition's attributes */
  const unsigned facts = s->a.attr_facts, addrtaken = s->a.addrtaken;
  s->type = *type;
  s->a = ad->a;
  s->a.nested_func = 1;
  s->a.attr_facts |= facts;
  s->a.addrtaken |= addrtaken;
  attr_apply_decl_facts(s, ad);
  if (local_stack)
    sym_copy_ref(s, &global_stack);
  nested_auto_defined(nf);
}

RecoverDeclList *recover_decl_list;
RecoverDeclResume recover_decl_resume;

/* The declaration lists being parsed (an error in one may go on with its
   next declarator: core/recover.c), innermost first.  Their records are
   kept off decl()'s frame, which an initializer's calls and inline
   expansions put on the parser's recursive path: taken from a free list,
   given back when decl() returns (DECL_RETURN) or an error's recovery
   unwinds past them (decl_list_unwind). */
static RecoverDeclList *decl_list_free;

/* C11 6.7.1: where `_Thread_local` may stand. */
static __attribute__((noinline)) void thread_storage_check(int t, const AttributeDef *ad, int l)
{
  if (t & VT_TYPEDEF)
    tcc_error("'_Thread_local' used with 'typedef'");
  if (ad->auto_storage)
    tcc_error("'_Thread_local' used with 'auto'");
  if ((t & VT_BTYPE) == VT_FUNC)
    tcc_error("'_Thread_local' on a function");
  if (l == VT_LOCAL && !(t & (VT_STATIC | VT_EXTERN)))
    tcc_error("'_Thread_local' at block scope needs 'static' or 'extern'");
}

/* A function type Sym of one declaration's own, its parameter list shared. */
static __attribute__((noinline)) Sym *sym_func_type_private(Sym *ref)
{
  Sym *s = sym_push2(&global_stack, SYM_FIELD, ref->type.t, ref->c);
  Sym *const prev = s->prev;
  *s = *ref;
  s->prev = prev;
  s->prev_tok = NULL;
  if (ref->a.attr_facts)
  {
    const SymLocalFacts facts = *sym_facts_get(ref);
    *sym_facts(s) = facts;
  }
  return s;
}

static __attribute__((noinline)) RecoverDeclList *decl_list_push(CType *btype, AttributeDef *adbase, int l)
{
  RecoverDeclList *dl = decl_list_free;
  if (dl)
    decl_list_free = dl->outer;
  else
    dl = tcc_malloc(sizeof *dl);
  memset(dl, 0, sizeof *dl);
  dl->outer = recover_decl_list;
  dl->btype = btype;
  dl->adbase = adbase;
  dl->l = l;
  recover_decl_list = dl;
  return dl;
}

/* back to MARK (a recovery point's), NULL: all of them */
void decl_list_unwind(RecoverDeclList *mark)
{
  while (recover_decl_list && recover_decl_list != mark)
  {
    RecoverDeclList *dl = recover_decl_list;
    recover_decl_list = dl->outer;
    dl->outer = decl_list_free;
    decl_list_free = dl;
  }
}

/* the end of the unit */
void decl_list_reset(void)
{
  decl_list_unwind(NULL);
  while (decl_list_free)
  {
    RecoverDeclList *dl = decl_list_free;
    decl_list_free = dl->outer;
    tcc_free(dl);
  }
}

/* decl()'s way out: a file-scope or block-scope list's record goes */
#define DECL_RETURN(x)                                                                                                 \
  do                                                                                                                   \
  {                                                                                                                    \
    if (dl)                                                                                                            \
      decl_list_unwind(dl->outer);                                                                                     \
    return (x);                                                                                                        \
  } while (0)

int decl(int l)
{
  int v, has_init, r, oldint, align, exported, this_exported, in_module, ndecl;
  CType type, btype;
  Sym *sym;
  AttributeDef ad, adbase;
  /* the declaration list an error goes on in (core/recover.c) */
  RecoverDeclList *dl = l == VT_CONST || l == VT_LOCAL ? decl_list_push(&btype, &adbase, l) : NULL;
  while (1)
  {
    if (yasc_ntagged | yasc_nreg)
      yasc_stmt_forget(); /* `int k = *p;` is no copy of a tag read before it */
    if (l == VT_CONST && tcc_state->diag_in_parse)
    {
      /* a fatal error or the -fmax-errors cap stopped the parse: the bodies
         saved before it are still parsed (core/recover.c tcc_recover_stop) */
      if (tcc_state->diag_stop)
        DECL_RETURN(0);
      /* the next file-scope declaration: its diagnostics' anchor */
      if (!recover_decl_resume.on)
        tcc_state->diag_anchor = ++tcc_state->diag_decl_seq;
    }
    /* an error in the list's last declarator: it goes on with the next one
       (core/recover.c) */
    if (recover_decl_resume.on && recover_decl_resume.l == l && dl)
    {
      recover_decl_resume.on = 0;
      btype = recover_decl_resume.btype;
      adbase = recover_decl_resume.adbase;
      oldint = recover_decl_resume.oldint;
      exported = recover_decl_resume.exported;
      ndecl = 1;
      goto resume_list;
    }
    /* Between file-scope declarations no saved body is being replayed. */
    if (l == VT_CONST)
      {
      tok_str_release_spilled();
      sym_params_release();
    }

    exported = 0;
    if (l == VT_CONST)
    {
      /* yasc: the methods of the struct just defined (decl/method.c) */
      if (yasc_methods_pending())
        yasc_methods_flush();
      yasc_exporting = 0;
      /* a module's C header imports it in a yasc unit, the header itself
         being regular C (`#pragma yasc import`, decl/module.c) */
      if (tcc_state->yasc || tok == TOK___yasc_pragma_import || yasc_c_region_export())
      {
        exported = yasc_file_scope_decl();
        if (exported == -2)
          DECL_RETURN(0); /* the end of an imported interface's headers */
        if (exported < 0)
          continue;
      }
    }

    oldint = 0;
    /* yasc `alias` is a declaration word at file scope only (btype.c) */
    yasc_alias_scope = l == VT_CONST;
    floatn_retypedef = 0;
    const int got_btype = parse_btype(&btype, &adbase, l == VT_LOCAL);
    yasc_alias_scope = 0;
    if (!got_btype)
    {
      if (l == VT_JMP)
        DECL_RETURN(0);
      /* skip redundant ';' if not in old parameter decl scope */
      if (tok == ';' && l != VT_CMP)
      {
        next();
        continue;
      }
      if (tok_is_static_assert())
      {
        do_Static_assert();
        continue;
      }
      if (l != VT_CONST)
        break;
      if (tok == TOK_ASM1 || tok == TOK_ASM2 || tok == TOK_ASM3)
      {
        /* global asm block */
        asm_global_instr();
        continue;
      }
      if (tok >= TOK_UIDENT || tok == '*' || tok == '(')
      {
        /* special test for old K&R protos without explicit int
           type. Only accepted when defining global data, including
           pointer or parenthesized declarators such as '*p;' or
           '(*fp)();'. */
        btype.t = VT_INT;
        oldint = 1;
      }
      else
      {
        if (tok != TOK_EOF)
          expect("declaration");
        break;
      }
    }

    if (tok == ';')
    {
      if (floatn_retypedef) /* glibc's `typedef double _Float64;` (btype.c) */
      {
        floatn_retypedef = 0;
        next();
        continue;
      }
      if ((btype.t & VT_BTYPE) == VT_STRUCT)
      {
        v = btype.ref->v;
        if (!(v & SYM_FIELD) && (v & ~SYM_STRUCT) >= SYM_FIRST_ANOM)
          tcc_warning("unnamed struct/union that defines no instances");
        next();
        continue;
      }
      if (IS_ENUM(btype.t))
      {
        next();
        continue;
      }
    }

    ndecl = 0;
  resume_list:
    if (dl)
    {
      dl->oldint = oldint;
      dl->exported = exported;
      dl->scope = cur_scope;
      dl->struct_depth = struct_body_depth;
      dl->active = 1;
    }
    for (;; ndecl++)
    { /* iterate thru each declaration */
      Sym *stack_before = global_stack;
      type = btype;
      ad = adbase;
      declarator_last_functype = NULL;
      patch_own_functype = NULL;
      /* the declarator's line, for the definition checks */
      const int decl_line = file->line_num - ((tok_flags & TOK_FLAG_BOL) && !macro_ptr);
      /* a deprecated declaration names deprecated things quietly */
      if (adbase.attr_deprecated)
        attr_deprecated_suppress++;
      /* yasc: a local's plain pointer waits for its body (plain_param.c); a
         for-init declaration (VT_JMP) declares locals too */
      const int pp_local = (l == VT_LOCAL || l == VT_JMP) && tcc_state->yasc ? yasc_pp_local_begin() : -1;
      if (dl)
        dl->init_base = init_brace_depth;
      /* an error in the declarator still declares its name (core/recover.c) */
      recover_decl.l = l == VT_CONST || l == VT_LOCAL ? l : 0;
      recover_decl.v = 0;
      recover_decl.storage = type.t & VT_STORAGE;
      /* yasc: a global's or static's pointers are views (declarator.c) */
      yasc_global_decl = !tcc_state->yasc || (type.t & VT_TYPEDEF) ? 0
                         : l == VT_CONST                           ? 1
                         : (l == VT_LOCAL || l == VT_JMP) && (type.t & VT_EXTERN) ? 1
                         : (l == VT_LOCAL || l == VT_JMP) && (type.t & VT_STATIC) ? 2
                                                                                   : 0;
      /* borrows(owner) on a global or a static: bound to its Sym below (a
         block-scope extern is a copy of the global's: refused) */
      const int gb_decl = (yasc_global_decl == 1 && l == VT_CONST) || yasc_global_decl == 2;
      yasc_gborrow_clear_pending();
      type_decl(&type, &ad, &v, TYPE_DIRECT);
      /* `A16 x __attribute__((aligned(4)))`: a variable's own alignment, and a
         typedef's, replaces the named typedef's, lower too */
      if (ad.own_aligned && (type.t & VT_BTYPE) != VT_FUNC)
        ad.a.aligned = ad.own_aligned;
      yasc_global_decl = 0;
      yasc_alias_params = 0; /* an alias's parameter list is over (btype_no_auto) */
      recover_decl.l = 0;
      if (pp_local >= 0)
      {
        const int keep = !(type.t & (VT_TYPEDEF | VT_EXTERN | VT_STATIC)) && (type.t & VT_BTYPE) != VT_FUNC;
        yasc_pp_local_end(pp_local, v, keep);
        yasc_pp_redundant_view(&type, keep);
      }
      if (adbase.attr_deprecated)
        attr_deprecated_suppress--;
      /* yasc: a plain pointer parameter waits for its definition's body */
      yasc_pp_declarator(l == VT_CONST && tok == '{' && (type.t & VT_BTYPE) == VT_FUNC ? type.ref : NULL);
      if (ad.auto_tok)
        decl_auto_infer(&type, &btype, &ad, v, ndecl == 0);
      /* this declarator built the function type itself, not a typedef or typeof */
      const int own_functype = (type.t & VT_BTYPE) == VT_FUNC && type.ref && type.ref == declarator_last_functype;
      /* `F die;`: the function's attributes (noreturn) are merged into its
         type's Sym, now or by a later redeclaration -- not the typedef's */
      if ((type.t & VT_BTYPE) == VT_FUNC && type.ref && type.ref == btype.ref &&
          (!(type.t & VT_TYPEDEF) || ad.f.func_noreturn))
        type.ref = sym_func_type_private(type.ref);
      /* yasc default arguments go to the function's name (default_arg.c) */
      yasc_default_bind(v, &type);
      if (!(type.t & VT_TYPEDEF) && (type.t & VT_BTYPE) != VT_FUNC)
        yasc_src_object_check(&type, "an object");
      /* #pragma GCC visibility covers every declaration it encloses, extern
       * ones too; an attribute on the declaration wins.  Not typedefs: their
       * attributes merge into every later declaration that uses them. */
      if (tcc_state->visibility_stack_depth && !ad.a.vis_explicit && !(type.t & VT_TYPEDEF))
      {
        ad.a.visibility = tcc_state->visibility_stack[tcc_state->visibility_stack_depth - 1];
        ad.a.vis_explicit = 1;
      }
      /* yasc module: private unless exported (decl/module.c) */
      in_module = l == VT_CONST && tcc_state->yasc_module && yasc_in_main_file();
      this_exported = in_module ? yasc_module_linkage(&type, v, exported, ndecl ? 0 : adbase.static_line) : 0;
      apply_post_declarator_mode(&type, &ad);
      /* Apply __attribute__((vector_size(N))) if it appeared after the declarator
       * name (e.g. "typedef int V2SI __attribute__((vector_size(8)))").
       * decl_spec_type handles it when the attribute precedes the name;
       * this covers the post-declarator position. */
      if (ad.vector_size && !(btype.t & VT_VECTOR) && !(type.t & VT_VECTOR))
      {
        int flags = type.t & (VT_STORAGE | VT_CONSTANT | VT_VOLATILE);
        CType elem = {type.t & ~(VT_STORAGE | VT_CONSTANT | VT_VOLATILE), type.ref};
        make_vector_type(&type, &elem, ad.vector_size);
        type.t |= flags; /* qualifiers belong on the vector, not its element */
      }
#if 0
            {
                char buf[500];
                type_to_str(buf, sizeof(buf), &type, get_tok_str(v, NULL));
                printf("type = '%s'\n", buf);
            }
#endif
      /* yasc `constexpr`: check, fold, macro (yasc_const_decl) — no symbol, no
         storage: the name is a macro for every reader from here on. An exported
         one also rides the module's c_header blocks to importers and C headers.
         The declaration list continues at the tail below. */
      if (ad.yasc_constexpr)
      {
        /* `constexpr T f(params) { return EXPR; }` (decl/module.c): a
           definition, the list ends at its '}' */
        if ((type.t & VT_BTYPE) == VT_FUNC && tok == '{' && l == VT_CONST)
        {
          yasc_constexpr_name = 0;
          yasc_const_fn_decl(&type, v, in_module && this_exported, in_module);
          break;
        }
        yasc_const_decl(&type, v, l, in_module && this_exported);
        goto constexpr_done;
      }
      if (ad.thread_storage)
        thread_storage_check(type.t, &ad, l);
      if ((type.t & VT_BTYPE) == VT_FUNC)
      {
        yasc_literal_params_check(&type, ad.yasc_constexpr);
        if ((type.t & VT_STATIC) && (l != VT_CONST))
          tcc_error("function without file scope cannot be static");
        /* if old style function prototype, we accept a
           declaration list */
        sym = type.ref;
        if (sym->f.func_type == FUNC_OLD && l == VT_CONST)
        {
          CType saved_func_vt = func_vt;
          func_vt = type;
          decl(VT_CMP);
          func_vt = saved_func_vt;
        }
        else if (sym->f.func_type == FUNC_OLD && l == VT_LOCAL && tok != '{')
        {
          CType saved_func_vt = func_vt;
          func_vt = type;
          decl(VT_CMP);
          func_vt = saved_func_vt;
        }

        if ((type.t & (VT_EXTERN | VT_INLINE)) == (VT_EXTERN | VT_INLINE))
        {
          /* always_inline functions must be handled as if they
             don't generate multiple global defs, even if extern
             inline, i.e. GNU inline semantics for those.  Rewrite
             them into static inline.  */
          if (tcc_state->gnu89_inline || sym->f.func_alwinl)
          {
            type.t = (type.t & ~VT_EXTERN) | VT_STATIC;
            type.ref->f.func_rewritten_extern_inline = 1;
          }
          else
            type.t &= ~VT_INLINE; /* always compile otherwise */
        }
      }
      else if (oldint)
      {
        tcc_warning_once(warn_implicit_int, "type defaults to int");
      }

      /* yasc `alias T f(params) = target;`: reads `= target`, gives the
         declaration TARGET's symbol (decl/module.c) */
      if (ad.yasc_alias)
        yasc_alias_decl(&type, &ad, v, l, in_module && this_exported);
      else if (gnu_ext && (tok == TOK_ASM1 || tok == TOK_ASM2 || tok == TOK_ASM3))
      {
        ad.asm_label = asm_label_instr();
        ad.asm_label_written = 1;
        /* parse one last attribute list, after asm label */
        parse_attribute(&ad);
#if 0
                /* gcc does not allow __asm__("label") with function definition,
                   but why not ... */
                if (tok == '{')
                    expect(";");
#endif
      }

      /* a yasc module's export, declared in its importer under its
         qualified name (`M.f`, decl/module.c): the symbol keeps the C name */
      if (!ad.asm_label && l == VT_CONST && !(type.t & (VT_TYPEDEF | VT_STATIC)) && v >= TOK_IDENT &&
          v < SYM_FIRST_ANOM && !(ad.asm_label = yasc_ns_plain_tok(v)))
        yasc_ns_check_symbol(v); /* the importer's own: no export's C name */

      /* malloc, nonnull, returns_nonnull: into the types (attribute.c) */
      if (ad.attr_malloc || ad.attr_nonnull || ad.attr_nonnull_all)
        attr_apply_pointer_facts(&type, &ad, own_functype);
#ifdef TCC_TARGET_PE
      if (ad.a.dllimport || ad.a.dllexport)
      {
        if (type.t & VT_STATIC)
          tcc_error("cannot have dll linkage with static");
        if (type.t & VT_TYPEDEF)
        {
          tcc_warning("'%s' attribute ignored for typedef",
                      ad.a.dllimport ? (ad.a.dllimport = 0, "dllimport") : (ad.a.dllexport = 0, "dllexport"));
        }
        else if (ad.a.dllimport)
        {
          if ((type.t & VT_BTYPE) == VT_FUNC)
            ad.a.dllimport = 0;
          else
            type.t |= VT_EXTERN;
        }
      }
#endif
      if (tok == '{')
      {
        if (dl)
          dl->active = 0; /* a definition, no list */
        if ((type.t & VT_BTYPE) != VT_FUNC)
          expect("function definition");
        /* its result would point into its own frame, gone at the return */
        if (type_borrows(&type.ref->type) & YASC_BORROWS_FRAME)
          tcc_error("'%s' returns borrows(frame), memory in its caller's frame: only a builtin (alloca) gives that, "
                    "declare it as an alias of one",
                    get_tok_str(v, NULL));
        /* a yasc module's first body ends its export section (decl/module.c) */
        if (l == VT_CONST && tcc_state->yasc_module)
          yasc_function_body(exported > 0);

        /* reject abstract declarators in old-style function definition
           make old style params without decl have int type.
           New-style (FUNC_NEW/FUNC_ELLIPSIS) unnamed params are valid
           in GNU C and C23. */
        sym = type.ref;
        sym_first(sym); /* the loop steps from the type Sym to its parameters */
        while ((sym = sym->next) != NULL)
        {
          if (!(sym->v & ~SYM_FIELD) && type.ref->f.func_type == FUNC_OLD)
            expect("identifier");
          if (sym->type.t == VT_VOID)
            sym->type = int_type;
        }

        /* apply post-declaraton attributes */
        merge_funcattr(&type.ref->f, &ad.f);

        if (l == VT_LOCAL)
        {
          /* ── nested function definition ── */

          /* Defined in the block of an `auto` prototype: the function that
           * prototype made, already counted in nb_nested_funcs. */
          NestedFunc *nf = nested_auto_find(v);
          const int adopted = nf != NULL;
          if (adopted)
            nested_auto_adopt(nf, &type, &ad);
          else
          {
            Sym *prev_proto = sym_find(v);
            nf = nested_func_slot();
            nf->sym = nested_func_sym(v, &type, &ad);
            if (prev_proto && (prev_proto->type.t & VT_BTYPE) == VT_FUNC &&
                prev_proto->a.attr_facts && sym_facts_peek(prev_proto) &&
                !nf->sym->a.attr_facts)
            {
              SymLocalFacts *pf = sym_facts_peek(prev_proto);
              SymLocalFacts *df = sym_facts(nf->sym);
              df->deprecated = pf->deprecated;
              df->deprecated_msg = pf->deprecated_msg;
              df->deprecated_file = pf->deprecated_file;
              df->deprecated_line = pf->deprecated_line;
              nf->sym->a.attr_facts = 1;
            }
          }

          /* Save the token stream (function body only, not parameters) */
          skip_or_save_block(&nf->func_str);
          /* -Wunused-*: codegen parses the body, a check-only parse never */
          if (tcc_state->unused_on)
            unused_scan_tokens(nf->func_str, nf->sym, 1);
          nested_define(nf);

          /* Pre-scan to identify captured parent variables.
           * If we're inside a nested function's gen_function, current_nested_func
           * is the parent. Pass it explicitly for multi-level nesting. */
          prescan_captured_vars(nf, local_stack, tcc_state->current_nested_func);

          /* Also scan VLA parameter expressions for captured variables.
           * VLA expressions (vla_array_str) are not part of the function body
           * token stream, so prescan_captured_vars won't find them. */
          prescan_vla_param_captured_vars(nf, local_stack);

          /* Register small nested functions as auto-inline candidates so
           * call sites in the parent can inline them via token replay.
           * Safe when captures are either all shadowed (no genuine captures)
           * or all genuine captures are read-only (never written or
           * address-taken).  Write captures produce VAR-to-VAR IR patterns
           * the optimizer can mishandle after inlining. */
          if (tcc_state->ir && nf->func_str &&
              !nf->sym->type.ref->f.func_noinline &&
              (TCC_OPT(tcc_state, opt_inline_functions) || TCC_OPT(tcc_state, opt_inline_small)) &&
              auto_inline_sig_ok(nf->sym) && nf->nb_nlgotos == 0 &&
              nf->nb_addr_labels == 0 &&
              (!nested_has_genuine_capture(nf) || nested_capture_is_read_only(nf)))
          {
            int body_len = nf->func_str->len;
            int threshold = TCC_OPT(tcc_state, opt_inline_limit) > 0 ? TCC_OPT(tcc_state, opt_inline_limit)
                                                            : (TCC_OPT(tcc_state, opt_inline_functions) ? 60 : 30);
            if (body_len <= threshold && !inline_body_has_apply_args(nf->func_str) &&
                !inline_body_has_static_local(nf->func_str) && !inline_body_has_unsafe_loops(nf->func_str))
            {
              nf->sym->type.ref->f.func_auto_inline = 1;
              struct InlineFunc *fn = tcc_mallocz(sizeof *fn);
              fn->filename = tcc_filename_intern(file->filename);
    fn->anchor = tcc_state->diag_anchor;
              fn->sym = nf->sym;
              /* Copy the token stream — nf->func_str is freed by end_macro()
               * during compile_nested_functions, so InlineFunc needs its own. */
              fn->func_str = tok_str_alloc();
              if (body_len > 0)
              {
                int *buf = tcc_malloc(body_len * sizeof(int));
                memcpy(buf, tok_str_buf(nf->func_str), body_len * sizeof(int));
                fn->func_str->data.str = buf;
                fn->func_str->allocated_len = body_len;
                fn->func_str->len = body_len;
              }
              tok_str_sys_copy(nf->func_str, fn->func_str);
              dynarray_add(&tcc_state->inline_fns, &tcc_state->nb_inline_fns, fn);
              inline_record_def_bindings(fn, nf);

            }
          }

          /* Capture parent-scope typedefs, enumeration constants and
           * struct/union/enum tags so the nested function body can reference
           * them.  Walk the local_stack which is still live at this point
           * (before pop_local_syms); only a name's innermost binding is
           * visible here, so a shadowed one is not recorded. */
          for (Sym *ts = local_stack; ts; ts = ts->prev)
          {
            int named = !(ts->v & SYM_FIELD) && (ts->v & ~SYM_STRUCT) < SYM_FIRST_ANOM;
            if (named && !(ts->v & SYM_STRUCT) && sym_find(ts->v) != ts)
              continue; /* hidden by an inner binding of the name */
            if (named && (ts->v & SYM_STRUCT) && sym_tag_head(ts->v & ~SYM_STRUCT) != ts)
              continue;
            if (IS_ENUM_VAL(ts->type.t) && !(ts->v & SYM_STRUCT) && (ts->r & VT_VALMASK) == VT_CONST)
            {
              nested_parent_enum_add(nf, ts->v, &ts->type, sym_enum_val(ts));
            }
            else if (named && !(ts->v & SYM_STRUCT) && (ts->r & (VT_VALMASK | VT_SYM)) == (VT_CONST | VT_SYM) &&
                     !(ts->type.t & VT_TYPEDEF) && ts->c > 0)
            {
              /* a static local or block-scope extern variable */
              nested_parent_static_add(nf, ts);
            }
            else if (ts->type.t & VT_TYPEDEF)
            {
              nested_parent_typedef_add(nf, ts->v, &ts->type);
            }
            else if ((ts->v & SYM_STRUCT) && ts->c != 0)
            {
              /* the original struct tag sym (survives pop_local_syms
               * because completed struct tags have c != 0 so sym_pop won't free them) */
              nested_parent_tag_add(nf, ts);
            }
          }
          /* ...and those an enclosing nested function's body sees from its
           * own parent (not on local_stack). */
          nested_record_inherited(nf);

          /* Pin struct field Syms reachable from captured typedefs/struct tags.
           * pop_local_syms frees Syms with c==0 (which includes struct fields
           * at offset 0).  Setting VT_SYM in r prevents sym_pop from freeing
           * them, keeping the struct type's field chain valid for the nested
           * function.  Also pin VLA-related Syms in the field type chain.
           * For VLA-only structs, the struct tag itself has c==0 (compile-time
           * size is 0) and must also be pinned. */
          for (int ti = 0; ti < nf->nb_parent_typedefs; ti++)
          {
            CType *ct = &nf->parent_typedef_types[ti];
            if ((ct->t & VT_BTYPE) == VT_STRUCT && ct->ref)
            {
              /* Pin the struct tag if its compile-time size is 0 */
              if (ct->ref->c == 0)
                ct->ref->r |= VT_SYM;
              for (Sym *f = sym_first(ct->ref); f; f = f->next)
              {
                if (f->c == 0)
                  f->r |= VT_SYM;
                /* Also pin the VLA ref Sym if present */
                if ((f->type.t & VT_VLA) && f->type.ref && f->type.ref->c == 0)
                  f->type.ref->r |= VT_SYM;
              }
            }
          }
          for (int si = 0; si < nf->nb_parent_struct_tags; si++)
          {
            Sym *ss = nf->parent_struct_tag_syms[si];
            if (ss)
            {
              for (Sym *f = sym_first(ss); f; f = f->next)
              {
                if (f->c == 0)
                  f->r |= VT_SYM;
                if ((f->type.t & VT_VLA) && f->type.ref && f->type.ref->c == 0)
                  f->type.ref->r |= VT_SYM;
              }
            }
          }

          /* Non-local goto: emit setjmp for each __label__ targeted by this nested function.
           * For each target label, we:
           *   1. Emit SETJMP(buf) where buf is the 12-byte jmp_buf allocated during __label__ processing
           *   2. If setjmp returns nonzero (longjmp occurred), emit a forward goto to the label
           * This allows the nested function to longjmp back to the parent's label. */
          if (tcc_state->ir && nf->nb_nlgotos > 0)
          {
            /* Only emit NL_SETJMP for labels owned by this function (chain_depth == 1);
             * inherited non-local gotos jump to an ancestor's already-set jmp_buf. */
            int has_owned_nlgoto = 0;
            for (int ngi = 0; ngi < nf->nb_nlgotos && !has_owned_nlgoto; ngi++)
            {
              int lbl_tok = nf->nlgoto_label_tokens[ngi];
              for (int ci = 0; ci < nf->nb_captured; ci++)
              {
                if (nf->captured_tokens[ci] == -lbl_tok)
                {
                  if (nf->captured_chain_depth[ci] == 1)
                    has_owned_nlgoto = 1;
                  break;
                }
              }
            }
            if (!has_owned_nlgoto)
              goto skip_nlgoto_setjmp;

            /* Force a frame pointer since longjmp restores FP */
            tcc_state->force_frame_pointer = 1;

            /* Force all local variables and parameters to be stack-resident.
             * NL_SETJMP saves callee-saved registers at this point (the nested
             * function definition site), but locals may be modified between the
             * setjmp and the nested function call.  NL_LONGJMP restores registers
             * to the setjmp-time values, which would overwrite those modifications.
             * By marking every local/parameter as address-taken we ensure their
             * live values reside on the stack, where NL_LONGJMP cannot corrupt them. */
            for (Sym *s = local_stack; s; s = s->prev)
            {
              if ((s->r & VT_VALMASK) == VT_LOCAL || (s->r & VT_PARAM))
              {
                s->a.addrtaken = 1;
                if (s->vreg >= 0)
                  tcc_ir_set_addrtaken(tcc_state->ir, s->vreg);
              }
            }

            for (int ngi = 0; ngi < nf->nb_nlgotos; ngi++)
            {
              int lbl_tok = nf->nlgoto_label_tokens[ngi];
              int buf_off = nf->nlgoto_buf_offsets[ngi];
              int is_owned = 0;
              for (int ci = 0; ci < nf->nb_captured; ci++)
              {
                if (nf->captured_tokens[ci] == -lbl_tok)
                {
                  is_owned = (nf->captured_chain_depth[ci] == 1);
                  break;
                }
              }
              if (!is_owned)
                continue;

              /* Create SValue for buffer address (FP-relative, no deref = address) */
              SValue buf_sv;
              svalue_init(&buf_sv);
              buf_sv.type.t = VT_INT;
              buf_sv.type.ref = NULL;
              buf_sv.r = VT_LOCAL;
              buf_sv.c.i = buf_off;
              buf_sv.vr = -1;

              /* Create dest SValue for setjmp return value */
              SValue dest_sv;
              svalue_init(&dest_sv);
              dest_sv.type.t = VT_INT;
              dest_sv.type.ref = NULL;
              dest_sv.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
              dest_sv.r = 0;
              dest_sv.c.i = 0;

              /* Emit NL_SETJMP: saves r4-r11, SP, resume_addr into 40-byte buf */
              tcc_ir_put(tcc_state->ir, TCCIR_OP_NL_SETJMP, &buf_sv, NULL, &dest_sv);

              /* Push setjmp result on vstack and test if nonzero */
              vpushi(0);
              vtop->vr = dest_sv.vr;
              vtop->r = 0;
              vtop->type.t = VT_INT;
              vtop->type.ref = NULL;
              vtop->c.i = 0;

              /* Compare with 0: result != 0 means longjmp return */
              vpushi(0);
              gen_op(TOK_NE);

              /* Conditional forward jump to the label */
              int jump_chain = tcc_ir_codegen_test_gen(tcc_state->ir, 0, -1);

              /* Find or create the label symbol for forward reference */
              Sym *lbl_s = label_find(lbl_tok);
              if (!lbl_s)
                lbl_s = label_push(&global_label_stack, lbl_tok, LABEL_FORWARD);
              else if (lbl_s->r == LABEL_DECLARED)
                lbl_s->r = LABEL_FORWARD;

              /* Chain the conditional jump to the label's forward chain */
              if (lbl_s->jnext >= 0)
                tcc_ir_backpatch_first(tcc_state->ir, lbl_s->jnext, jump_chain);
              lbl_s->jnext = jump_chain;
            }
          }
          skip_nlgoto_setjmp:

          if (!adopted)
            tcc_state->nb_nested_funcs++;
          tcc_state->had_nested_funcs = 1;

          /* Continue parsing parent body - nested func saved */
          break;
        }
        else if (l != VT_CONST)
        {
          tcc_error("cannot use local functions");
        }

        /* put function symbol */
        type.t &= ~VT_EXTERN;
        if (tcc_warn_wanted(warn_strict_prototypes) || tcc_warn_wanted(warn_missing_prototypes))
          definition_prototype_checks(v, &type, decl_line, in_module);
        patch_own_functype = own_functype ? type.ref : NULL;
        sym = external_sym(v, &type, 0, &ad);
        patch_own_functype = NULL;
        if (tcc_state->warn_cross_tu & WARN_ON)
          tcc_typesig_note(v, decl_line, 1); /* where, for the link's report */
        yasc_pp_rekey(sym->type.ref); /* the prototype's type, when one came first */
        if (TCC_SU_WANTED(tcc_state))
          tcc_stack_usage_declarator(tcc_state, sym, v, decl_line);
        decl_dump_note(v, decl_line, 'f'); /* -fdump-decls: this name is defined here */
        attr_apply_decl_facts(sym, &ad);
        if (in_module)
          yasc_module_sym(sym, this_exported);
        yasc_exporting = 0; /* types defined in the body are the body's */
        if (tcc_state->unused_on)
        {
          if (ad.attr_unused)
            sym->ymod |= SYM_UNUSED_OK;
          if ((sym->type.t & VT_STATIC) && !(sym->type.t & VT_INLINE))
            unused_declare_static(sym, decl_line, 1);
          unused_params_bind(sym);
        }
        else if (tcc_warn_wanted(warn_shadow))
          unused_params_bind(sym); /* -Wshadow gives a parameter's own line */
        /* a plain pointer parameter waiting for this body: compiled now (an
           error comes, nothing is written), so its report keeps its place
           at every -O (decl/plain_param.c) */
        if (yasc_pp_waiting(sym->type.ref) || !defer_function_body(sym, ad.section))
          define_global_function(sym, ad.section);
        break;
      }
      else
      {
        if (l == VT_CMP)
        {
          /* find parameter in function parameter list */
          for (sym = sym_first(func_vt.ref); sym; sym = sym->next)
            if ((sym->v & ~SYM_FIELD) == v)
              goto found;
          tcc_error("declaration for parameter '%s' but no such parameter", get_tok_str(v, NULL));
        found:
          if (type.t & VT_STORAGE) /* 'register' is okay */
            tcc_error("storage class specified for '%s'", get_tok_str(v, NULL));
          if (sym->type.t != VT_VOID)
            tcc_error("redefinition of parameter '%s'", get_tok_str(v, NULL));
          /* A float keeps its type: the double its caller passes is
             converted on entry (knr_params_receive). */
          sym->a.param_volatile = (type.t & VT_VOLATILE) != 0;
          sym->a.param_array = (type.t & VT_ARRAY) != 0;
          convert_parameter_type(&type);
          sym->type = type;
        }
        else if (type.t & VT_TYPEDEF)
        {
          /* save typedefed type  */
          /* XXX: test storage specifiers ? */
          sym = sym_find(v);
          /* sym->v != v: another module's export, found by its plain name.  The
             module that repeats it declares a name of its own (to export);
             taking the import's Sym would leave it without one. */
          if (sym && sym->sym_scope == local_scope && !(in_module && sym->v != v))
          {
            if (!is_compatible_types(&sym->type, &type) || !(sym->type.t & VT_TYPEDEF))
            {
              /* Fallback: structural comparison for identical struct/union
                 typedefs that have different Sym* pointers.  This happens
                 when multiple auto-PCH replays define the same typedef. */
              if (!(sym->type.t & VT_TYPEDEF) || !compare_types_structural(&sym->type, &type))
                tcc_error("incompatible redefinition of '%s'", get_tok_str(v, NULL));
              /* Structurally identical; keep existing type to preserve
                 Sym* identity for earlier references. */
            }
            else
            {
              sym->type = type;
            }
          }
          else
          {
            sym = sym_push(v, &type, 0, 0);
            if (local_stack && tcc_state->unused_on)
              unused_declare_typedef(sym, decl_line, ad.attr_unused || ad.a.used);
          }
          sym->a = ad.a;
          attr_apply_decl_facts(sym, &ad);
          decl_dump_note(v, decl_line, 't'); /* -fdump-decls: the name it declares */
          if ((type.t & VT_BTYPE) == VT_FUNC)
            merge_funcattr(&sym->type.ref->f, &ad.f);
          if (in_module)
            yasc_module_sym(sym, this_exported);
          if (debug_modes)
            tcc_debug_typedef(tcc_state, sym);
        }
        else if ((type.t & VT_BTYPE) == VT_VOID && !(type.t & VT_EXTERN))
        {
          tcc_error("declaration of void object");
        }
        else
        {
          r = 0;
          if ((type.t & VT_BTYPE) == VT_FUNC)
          {
            /* external function definition */
            /* specific case for func_call attribute */
            merge_funcattr(&type.ref->f, &ad.f);
          }
          else if (!(type.t & VT_ARRAY))
          {
            /* not lvalue if array */
            r |= VT_LVAL;
          }
          has_init = (tok == '=');
          /* yasc `T x = undefined;`: an automatic local with no value on
             purpose (decl_initializer_alloc: one the flow check cannot
             follow needs it, as it needs an initializer) */
          yasc_decl_undefined = 0;
          if (has_init && tcc_state->yasc && l != VT_CONST && !(type.t & (VT_STATIC | VT_EXTERN)) &&
              (type.t & VT_BTYPE) != VT_FUNC && !sym_find(TOK_undefined))
          {
            next();
            if (tok == TOK_undefined)
            {
              next();
              if (tok != ',' && tok != ';')
                expect("',' or ';' after 'undefined'");
              has_init = 0;
              yasc_decl_undefined = 1;
            }
            else
              unget_tok('=');
          }
          if (has_init && (type.t & VT_VLA))
          {
            /* C23 / GNU `int a[n] = {};`: allocated, then cleared
               (init/alloc.c).  No other initializer. */
            next();
            if (tok == '{')
              next();
            else
              tcc_error("variable length array cannot be initialized");
            if (tok != '}')
              tcc_error("variable length array cannot be initialized");
            next();
            has_init = 0;
            vla_zero_init = 1;
            yasc_decl_undefined = 1;
          }

          /* where this declaration of a file-scope name is: a later one that
             does not match says which one it conflicts with */
          if (!local_scope && !(type.t & VT_TYPEDEF))
            decl_place_here(v);
          /* -fdump-decls: a prototype or an extern is `d`, anything with its
             own storage (a global, a local) is `v` */
          decl_dump_note(v, decl_line, (type.t & VT_BTYPE) == VT_FUNC ? 'd' : 'v');

          if (((type.t & VT_EXTERN) && (!has_init || l != VT_CONST)) ||
              (type.t & VT_BTYPE) == VT_FUNC
              /* as with GCC, uninitialized global arrays with no size
                are considered extern: */
              || ((type.t & VT_ARRAY) && !has_init && l == VT_CONST && type.ref->c < 0)
              /* likewise, accept tentative file-scope declarations of
                incomplete struct/union objects and let a later complete
                definition provide the storage. */
              || (!has_init && l == VT_CONST && !(type.t & VT_STATIC) && (type.t & VT_BTYPE) == VT_STRUCT &&
                  type_size(&type, &align) < 0))
          {
            /* external variable or function */
            int is_inc_tent = !(type.t & VT_EXTERN) && (type.t & VT_BTYPE) != VT_FUNC && !has_init && l == VT_CONST;
            if (l == VT_LOCAL && (type.t & VT_BTYPE) == VT_FUNC && ad.auto_storage && !(type.t & VT_EXTERN))
            {
              nested_auto_proto(v, &type, &ad);
              goto constexpr_done;
            }
            int fresh = l == VT_CONST && (type.t & VT_BTYPE) == VT_FUNC && !ad.asm_label && !ad.alias_target &&
                        !sym_find(v);
            type.t |= VT_EXTERN;
            patch_own_functype = own_functype ? type.ref : NULL;
            sym = external_sym(v, &type, r, &ad);
            patch_own_functype = NULL;
            if (is_inc_tent && !sym->a.tentative)
            {
              sym->a.tentative = 1;
              dynarray_add(&tcc_state->tentative_syms, &tcc_state->nb_tentative_syms, sym);
            }
            if (tcc_state->warn_cross_tu & WARN_ON)
              tcc_typesig_note(v, decl_line, 0);
            attr_apply_decl_facts(sym, &ad); /* before parking: a Sym with facts is never parked */
            if (fresh && own_functype && !local_stack && sym->type.ref == type.ref)
              type.ref->a.proto_own = 1;
            if (l == VT_LOCAL && (type.t & VT_BTYPE) == VT_FUNC)
              nested_note_block_proto(v); /* a nested function of that name defined later */
            if (ad.attr_unused && tcc_state->unused_on)
              sym->ymod |= SYM_UNUSED_OK;
            /* a first prototype: kept compactly until something names it */
            if (fresh)
              sym_park_proto(sym, stack_before);
          }
          else
          {
            if (l == VT_CONST || (type.t & VT_STATIC))
              r |= VT_CONST;
            else
              r |= VT_LOCAL;
            /* yasc: a borrowing struct kept beyond a call borrows static storage */
            if (tcc_state->yasc && (r & VT_VALMASK) == VT_CONST && yasc_borrowing_struct(&type) &&
                !(ad.sbind_set && ad.sbind_static && !ad.sbind_nb))
              tcc_error("'%s' outlives every call: write 'struct %s borrows(static)'", get_tok_str(v, NULL),
                        get_tok_str(type.ref->v & ~SYM_STRUCT, NULL));
            if (has_init)
              next();
            else if (l == VT_CONST)
              /* uninitialized global variables may be overridden */
              type.t |= VT_EXTERN;
            if (l == VT_CONST && (tcc_state->warn_cross_tu & WARN_ON))
              tcc_typesig_note(v, decl_line, 1);
            if (!(has_init && l == VT_CONST && defer_static_data(&type, &ad, r, v)))
              decl_initializer_alloc(&type, &ad, r, has_init, v, l == VT_CONST);
            yasc_decl_undefined = 0;
            if (ad.attr_deprecated | ad.attr_unused_result | ad.attr_discardable | ad.attr_fmt_kind | ad.attr_fmt_arg)
              attr_apply_decl_facts(sym_find(v), &ad);
            if (tcc_state->unused_on)
              unused_decl_var(l, &type, &ad, v, decl_line);
          }

          if (ad.alias_target && l == VT_CONST)
            apply_alias_attribute(sym_find(v), ad.alias_target);
          if (in_module)
            yasc_module_sym(sym_find(v), this_exported);
        }
      constexpr_done:
        if (tcc_state->yasc)
          yasc_gborrow_bind(gb_decl && v && !(type.t & VT_TYPEDEF) && (type.t & VT_BTYPE) != VT_FUNC ? sym_find(v)
                                                                                                    : NULL);
        if (tok != ',')
        {
          if (l == VT_JMP)
            DECL_RETURN(1);
          skip(';');
          break;
        }
        next();
      }
    }
    if (dl)
      dl->active = 0;
  }
  DECL_RETURN(0);
}

#undef DECL_RETURN

/* ------------------------------------------------------------------------- */
#undef gjmp_addr
#undef gjmp
/* ------------------------------------------------------------------------- */
