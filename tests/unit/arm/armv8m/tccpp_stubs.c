/*
 *  tccpp_stubs.c - minimal stub layer for the tccpp/ unit-test binary
 *  (build_tccpp/run_unit_tests_tccpp)
 *
 *  tccpp.c needs tcc_malloc/tcc_realloc/tcc_free, sym_push2 (called from
 *  define_push during tccpp_new), dynarray_reset (called from tccpp_delete),
 *  and the error/warning reporters.  This file supplies those without dragging
 *  in the rest of the compiler.
 *
 *  Compiled with USING_GLOBALS so the tcc.h macros leave _tcc_error/_tcc_warning
 *  alone and the real TCCState layout is visible.
 */

#define USING_GLOBALS
#include "tcc.h"

/* tcc.h redirects malloc/realloc/free/strdup to use_tcc_*.  Undo that here
   so this TU can call the raw libc allocators for its own implementations.
   It also rewrites tcc_malloc/tcc_mallocz/tcc_realloc into the
   allocation-attribution wrappers (tcc_malloc_at & co.), which would rewrite
   the definitions below along with the call sites -- so undo that too and
   define both spellings by hand. */
#undef malloc
#undef realloc
#undef free
#undef strdup
#undef tcc_malloc
#undef tcc_mallocz
#undef tcc_realloc

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* define_stack is defined in tccgen.c, which we do not link. */
Sym *define_stack;

/* The lazy __builtin_* prototypes (gen/decl/predef_protos.c) are not linked
   either: never armed, so tccpp's intern hook never calls in. */
unsigned char tcc_predef_protos_armed;
unsigned char tcc_predef_protos_queued;
void tccgen_predef_proto_interned(TokenSym *ts) { (void)ts; }

/* The isolated preprocessor binary does not link tccasm.c.  Production
 * preprocess_end() calls this hook to release inline-asm macros, so provide
 * the corresponding no-op for this frontend-only harness. */
void tcc_asm_cleanup(void) {}
/* decl.c: the lexer's error in a body being saved, raised by its marker */
void save_body_raise(TCCState *s1) { (void)s1; }
/* errors said where the parse reaches their marker (core/recover.c): here
   at once, as a plain error */
int tcc_error_stash(const char *fmt, ...) { (void)fmt; return TCC_PCH_REPLAY_ERROR << 16; }
void tcc_error_stash_raise(TCCState *s1, int idx) { (void)s1, (void)idx; }
int tcc_pp_diag_deferred(int kind, const char *msg) { (void)kind, (void)msg; return 0; }
int tcc_lex_error_deferred(const char *fmt, ...)
{
  if (tcc_state && tcc_state->error_set_jmp_enabled)
    longjmp(tcc_state->error_jmp_buf, 1);
  (void)fmt;
  exit(1);
}

/* tccpp.c's preprocess_start() references the target machine predefs blob that
 * normally lives in the backend (arm-thumb-gen.c).  Supply a minimal ARMv8-M
 * string so the lifecycle tests can call preprocess_start() without pulling in
 * the code generator. */
const char *const target_machine_defs =
    "__arm__\0"
    "__arm\0"
    "__ARM_ARCH_8M__\0";

void *tcc_malloc(unsigned long size)
{
  void *p = malloc(size);
  if (!p && size)
  {
    fprintf(stderr, "tcc_malloc: out of memory\n");
    exit(1);
  }
  return p;
}

void *tcc_mallocz(unsigned long size)
{
  void *p = tcc_malloc(size);
  if (p)
    memset(p, 0, size);
  return p;
}

void *tcc_realloc(void *ptr, unsigned long size)
{
  void *p = realloc(ptr, size);
  if (!p && size)
  {
    fprintf(stderr, "tcc_realloc: out of memory\n");
    exit(1);
  }
  return p;
}

/* tcc.h rewrites every tcc_malloc/tcc_mallocz/tcc_realloc call site into these
 * allocation-attribution wrappers (they record the source line of mmap-class
 * allocations for -bench), so the stub layer has to answer to the wrapper
 * names too.  The accounting is of no interest here: just forward. */
void *tcc_malloc_at(unsigned long size, const char *file, int line)
{
  (void)file;
  (void)line;
  return tcc_malloc(size);
}

void *tcc_mallocz_at(unsigned long size, const char *file, int line)
{
  (void)file;
  (void)line;
  return tcc_mallocz(size);
}

void *tcc_realloc_at(void *ptr, unsigned long size, const char *file, int line)
{
  (void)file;
  (void)line;
  return tcc_realloc(ptr, size);
}

void tcc_free(void *ptr)
{
  free(ptr);
}

/* what realpath() returned (pp_note_main_include) */
void libc_free(void *ptr)
{
  free(ptr);
}

/* Minimal sym_push2: just enough for the define_push calls in tccpp_new. */
Sym *sym_push2(Sym **ps, int v, int t, int c)
{
  Sym *s = tcc_mallocz(sizeof(Sym));
  s->v = v;
  s->type.t = t;
  s->c = c;
  s->prev = *ps;
  *ps = s;
  return s;
}

/* Minimal dynarray_reset: only needs to free a NULL-terminated/empty array. */
void dynarray_reset(void *pp, int *n)
{
  void **p = *(void ***)pp;
  int i;
  for (i = 0; i < *n; i++)
    tcc_free(p[i]);
  tcc_free(p);
  *(void ***)pp = NULL;
  *n = 0;
}

/* tccpp.c calls sym_free from free_defines()/macro_arg_find(); tccgen.c owns
   the real implementation, which we do not link. */
void sym_free(Sym *sym)
{
  tcc_free(sym);
}

/* Macro Syms are short ones (symtab.c pools them); a whole Sym will do here. */
Sym *sym_push2_short(Sym **ps, int v, int t, int c)
{
  return sym_push2(ps, v, t, c);
}

void sym_free_short(Sym *sym)
{
  tcc_free(sym);
}

int _tcc_error_noabort(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  return -1;
}

void _tcc_error(const char *fmt, ...)
{
  if (tcc_state && tcc_state->error_set_jmp_enabled)
    longjmp(tcc_state->error_jmp_buf, 1);

  {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
  }
  fputc('\n', stderr);
  exit(1);
}

void _tcc_ice(const char *fmt, ...)
{
  if (tcc_state && tcc_state->error_set_jmp_enabled)
    longjmp(tcc_state->error_jmp_buf, 1);

  {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
  }
  fputc('\n', stderr);
  exit(1);
}

void _tcc_warning(const char *fmt, ...)
{
  (void)fmt;
}

/* macro_subst_tok: NULL in yasc code (-Wzero-as-null-pointer-constant) */
void _tcc_warning_once(int woff, int line, const char *fmt, ...)
{
  (void)woff;
  (void)line;
  (void)fmt;
}

/* -------------------------------------------------------------------------
 * Additional stubs needed once tests exercise next()/skip()/preprocess().
 * These are normally provided by libtcc.c/tccgen.c/tccdebug.c, which the
 * isolated tccpp binary intentionally does not link.
 * ------------------------------------------------------------------------- */

char *pstrcpy(char *buf, size_t buf_size, const char *s)
{
  char *q, *end;

  if (buf_size > 0)
  {
    q = buf;
    end = buf + buf_size - 1;
    while (*s != '\0' && q < end)
      *q++ = *s++;
    *q = '\0';
  }
  return buf;
}

char *pstrcat(char *buf, size_t buf_size, const char *s)
{
  size_t len;
  len = strlen(buf);
  if (len < buf_size)
    pstrcpy(buf + len, buf_size - len, s);
  return buf;
}

char *pstrncpy(char *out, const char *in, size_t num)
{
  memcpy(out, in, num);
  out[num] = '\0';
  return out;
}

char *tcc_strdup(const char *str)
{
  size_t n = strlen(str) + 1;
  char *p = tcc_malloc(n);
  memcpy(p, str, n);
  return p;
}

char *tcc_basename(const char *name)
{
  char *p = (char *)name + strlen(name);
  while (p > name && p[-1] != '/' && p[-1] != '\\')
    --p;
  return p;
}

void dynarray_add(void *ptab, int *nb_ptr, void *elem)
{
  void ***ptab_p = (void ***)ptab;
  int nb = *nb_ptr + 1;
  void **tab = tcc_realloc(*ptab_p, nb * sizeof(void *));
  tab[nb - 1] = elem;
  *ptab_p = tab;
  *nb_ptr = nb;
}

void tcc_debug_bincl(TCCState *s1) { (void)s1; }
void tcc_debug_eincl(TCCState *s1) { (void)s1; }
void tcc_debug_newfile(TCCState *s1) { (void)s1; }
int tcc_set_options(TCCState *s, const char *r) { (void)s; (void)r; return -1; }

int tcc_open(TCCState *s1, const char *filename)
{
  (void)s1;
  (void)filename;
  return -1;
}

/* Faithful push/pop of the BufferedFile stack, mirroring the real libtcc.c
   (which is not linked here).  Real semantics matter: helpers such as the
   _Pragma operator push a synthetic ":pragma:" buffer, parse it, then pop
   back to the original input, so tcc_open_bf must chain `prev' and tcc_close
   must restore it (fd is always -1 for these in-memory buffers). */
void tcc_open_bf(TCCState *s1, const char *filename, int initlen)
{
  BufferedFile *bf = tcc_mallocz(sizeof(BufferedFile) + initlen);
  pstrcpy(bf->filename, sizeof(bf->filename), filename);
  bf->true_filename = bf->filename;
  bf->buf_ptr = bf->buffer;
  bf->buf_end = bf->buffer + initlen;
  *bf->buf_end = CH_EOB;
  bf->fd = -1;
  bf->line_num = 1;
  bf->line_ref = 1;
  bf->ifdef_stack_ptr = s1->ifdef_stack_ptr;
  bf->prev = file;
  bf->prev_tok_flags = tok_flags;
  file = bf;
  tok_flags = TOK_FLAG_BOL | TOK_FLAG_BOF;
}

/* the per-file yasc dialect (libtcc.c): no file is yasc here */
int tcc_yasc_file(TCCState *s1, const char *filename)
{
  (void)s1;
  (void)filename;
  return 0;
}

void tcc_yasc_mark_file(TCCState *s1, const char *filename)
{
  (void)s1;
  (void)filename;
}

/* no -iyasc directory here */
int tcc_yasc_include_dir(TCCState *s1, const char *dir)
{
  (void)s1;
  (void)dir;
  return 0;
}

/* system headers by name and the frontend checks' place table (libtcc.c):
   nothing recorded here */
void tcc_sys_mark_file(TCCState *s1, const char *filename, int line)
{
  (void)s1;
  (void)filename;
  (void)line;
}

void tcc_sys_unmark_file(TCCState *s1, const char *filename, int line)
{
  (void)s1;
  (void)filename;
  (void)line;
}

int tcc_sys_file(TCCState *s1, const char *filename, int line)
{
  (void)s1;
  (void)filename;
  (void)line;
  return 0;
}

int tcc_diag_first(TCCState *s1, int line, int key)
{
  (void)s1;
  (void)line;
  (void)key;
  return 1;
}

/* #pragma diagnostic (libtcc.c): nothing to switch here */
void tcc_pragma_diagnostic(TCCState *s1, int action, const char *option, const char *file, int line)
{
  (void)s1;
  (void)action;
  (void)option;
  (void)file;
  (void)line;
}

void tcc_diag_reset(TCCState *s1)
{
  (void)s1;
}

void tcc_close(void)
{
  BufferedFile *bf = file;
  if (bf == NULL)
    return;
  if (bf->true_filename != bf->filename)
    tcc_free(bf->true_filename);
  file = bf->prev;
  tok_flags = bf->prev_tok_flags;
  tcc_free(bf);
}

/* Expression evaluation is only reached by #if/#elif.  The real evaluator
   lives in tccgen.c and is not linked here.  Consume the preprocessed
   expression tokens so that expr_preprocess() sees TOK_EOF and returns a
   non-zero value, allowing the conditional-directive control flow to be
   exercised without crashing on the "..." error path. */
int64_t expr_const64(void)
{
  while (tok != TOK_EOF)
    next();
  return 1;
}

/* Symbol lookup used during macro expansion; not exercised by the tests. */
Sym *sym_find2(Sym *sym, int v)
{
  (void)sym;
  (void)v;
  return NULL;
}

int normalized_PATHCMP(const char *a, const char *b)
{
  return strcmp(a, b);
}

/* __has_attribute asks the attribute parser (frontend/gen/decl/attribute.c),
   which is not linked here; no test depends on its answer. */
int tcc_attribute_supported(int t)
{
  (void)t;
  return 0;
}

/* yasc module namespaces (frontend/gen/decl/module.c): no import here */
int yasc_ns_active;
void yasc_ns_next(void)
{
}

/* yasc `literal` parameters and constexpr functions in #if (decl/module.c):
   none here, so yasc_lit_watch stays 0 */
void yasc_lit_track(void)
{
}

void yasc_lit_unget(void)
{
}

void yasc_lit_read(unsigned long long n, int ov, int suffixed)
{
  (void)n;
  (void)ov;
  (void)suffixed;
}

int yasc_cfn_pp(TokenString *str)
{
  (void)str;
  return 0;
}

/* decl/module.c: a module's C header that is not written yet, and whether
   the export section is over (a `#pragma yasc c_header` too late) */
int yasc_header_module(TCCState *s1, const char *header, int angle)
{
  (void)s1;
  (void)header;
  (void)angle;
  return 0;
}

int yasc_section_is_closed(void)
{
  return 0;
}

/* Identifier lookup (tccgen.c), asked whether a token names a typedef when a
   macro's body has a C cast; no symbols here */
Sym *sym_find(int v)
{
  (void)v;
  return NULL;
}

/* -H / include-edge diagnostics (libtcc.c): nothing recorded here */
void tcc_diag_include_edge(TCCState *s1, const char *file, int line)
{
  (void)s1;
  (void)file;
  (void)line;
}

/* decl/module.c: the main file's #include of a module header */
void yasc_note_main_include(int i)
{
  (void)i;
}
/* libtcc.c, thumb.c: #pragma comment(option) and the -mcpu predefines */
int tcc_set_options_midfile(TCCState *s, const char *str)
{
  (void)s, (void)str;
  return 0;
}
const char *thumb_march_for_mcpu(const char *mcpu, char *buf, size_t size)
{
  (void)mcpu, (void)buf, (void)size;
  return "armv8-m.main";
}
