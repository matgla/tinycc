/*
 *  Copyright (c) 2026 Mateusz Stadnik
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
 
#ifndef TCC_SCOPE_H
#define TCC_SCOPE_H

struct scope
{
  struct scope *prev;
  struct
  {
    int loc, locorig, num;
  } vla;
  struct
  {
    Sym *s;
    int n;
  } cl;
  int *bsym, *csym;
  Sym *lstk, *llstk;
  int first_obj, first_insn; /* ir frame_obj_count, next_instruction_index at entry (tcc_ir_frame_scope_block) */
#if defined(CONFIG_TCC_DEBUG) && CONFIG_TCC_DEBUG_ENV
  int first_var; /* ir next_local_variable at entry (tcc_ir_exec_var_scope) */
#endif
  /* for error recovery (recover.c): local_scope inside it, the macro-stack
     serial when it opened (a scope opened inside a replay is no brace of the
     file), and what opened it (SCOPE_*) */
  int level;
  unsigned mserial;
  unsigned char kind;
};
#define SCOPE_BRACE 1     /* a compound statement */
#define SCOPE_STMT_EXPR 2 /* a statement expression's braces */
#define SCOPE_FOR 4       /* a for statement */
#define SCOPE_FOR_BODY 8  /* ... past its ')' */
#define SCOPE_DO 16       /* the braces of a do statement's body: `while (...) ;` follows */

extern struct scope *cur_scope, *loop_scope, *root_scope;

/* recover.c: note what `break`, `continue` and `case` mean as `o` opens */
void tcc_recover_scope_opened(const struct scope *o);
void tcc_recover_scopes_free(void);

#endif /* TCC_SCOPE_H */
