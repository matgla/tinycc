/*
 *  TCC - Tiny C Compiler
 *
 *  Copyright (c)2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

/* decl_dump.c -- -fdump-decls: what every declared name in this unit is, and
 * where it is declared, one line per name (docs/yasc_editor.md).
 *
 *   f	atoi	-:19:5
 *
 * The editor's go-to-definition in a .yc file cannot come from the C/C++
 * extension: its IntelliSense reads plain C, and a yasc declaration is not
 * plain C -- `out char *borrows(s) *?endptr`, `cast<trunc(int)>(x)`, a slice.
 * It drops those declarations, so Ctrl+left-click has nothing to jump to.
 * tcc reads the dialect, so it answers the question instead: it prints where
 * each name is declared while it parses, next to -fsyntax-only, and the
 * extension turns those lines into definition links and an outline.
 *
 * A line is `file:line:column:kind:name`, the same shape as -fstack-usage's
 * records, so the reader splits from the right and a path may hold ':':
 *
 *   -:19:5:f:atoi
 *
 * KIND says what the name is: f (a function, its body follows), d (a
 * prototype or an extern), v (a variable, at file scope or in a block), t
 * (a typedef), s (a struct/union/enum tag), m (a member), e (an enumerator).
 * The column is 1-based, 0 when the name did not come straight from a file
 * (a macro expansion) or before its body was read (a tag, an enumerator): the
 * reader then finds the name on that line itself.
 */

#include "gen_priv.h"

/* The column of the identifier V the tokenizer has just read, 1-based in
 * bytes; 0 when it did not come straight from a file (a macro expansion, a
 * replayed body).  The same arithmetic as -fstack-usage's: a file's buffer is
 * refilled a chunk at a time, and col_base is the part of the line before
 * the buffer's start. */
static int decl_dump_column(int v)
{
  BufferedFile *bf = file;
  if (macro_ptr || !bf || bf->fd < 0 || v < TOK_IDENT)
    return 0;
  const char *name = get_tok_str(v, NULL);
  const uint8_t *start = bf->buf_ptr - strlen(name);
  if (start + strlen(name) > bf->buf_end || memcmp(start, name, strlen(name)))
    return 0; /* not where the reader stands: do not guess */
  const uint8_t *p = start;
  while (p > bf->buffer && p[-1] != '\n')
    p--;
  return (int)(start - p) + (p == bf->buffer ? bf->col_base : 0) + 1;
}

/* type_decl has bound a declarator's name V: keep the identifier's own place,
 * which is what a reader wants to land on, rather than the line the
 * declaration began on. */
void decl_dump_capture(int v)
{
  tcc_state->decl_dump_tok = v;
  tcc_state->decl_dump_line = file ? file->line_num : 0;
  tcc_state->decl_dump_col = decl_dump_column(v);
}

/* Where the name V is declared: LINE is the line its declaration began on,
 * kept only for the names whose identifier was not read straight from a file
 * (a tag, an enumerator).  KIND: see the comment at the top of the file. */
void decl_dump_note(int v, int line, char kind)
{
  if (!tcc_state->decls_dump || v < TOK_IDENT || v >= SYM_FIRST_ANOM)
    return;
  const char *fn = tcc_diag_file(NULL); /* the real file, not a `:paste:` one */
  const char *name = get_tok_str(v, NULL);
  if (!fn || !name)
    return;
  if (tcc_state->decl_dump_tok == v && tcc_state->decl_dump_line)
    line = tcc_state->decl_dump_line;
  FILE *out = tcc_state->ppfp ? tcc_state->ppfp : stdout;
  fprintf(out, "%s:%d:%d:%c:%s\n", fn, line,
          tcc_state->decl_dump_tok == v ? tcc_state->decl_dump_col : 0, kind, name);
}
