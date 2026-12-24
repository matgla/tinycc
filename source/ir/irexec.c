/*
 *  TCC IR - Interpreter that checks every pass against the frontend's IR
 *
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

/* Translation validation by running: the IR the frontend wrote is the
 * reference.  It runs on generated inputs; an input on which it does something
 * undefined, or whose result depends on uninitialised data, is thrown away.
 * After every pass the IR runs on the same inputs and must make the same
 * calls with the same arguments and visible memory, and return the same value.
 * The first pass after which it does not is reported on stderr, and the
 * function is left alone from there on.
 *
 * A host debug tool, off unless TCC_IR_EXEC=<inputs> is set, and compiled out
 * of the device compiler (CONFIG_TCC_DEBUG_ENV).  docs/ir_checks.md says what
 * it models and what it skips. */

#define USING_GLOBALS
#include "ir.h"

#include "licm.h"
#include "opt.h"
#include "opt_utils.h"
#include "codegen.h"
#include "machine_op.h"
#include "regalloc.h"
#include "memref.h"
#include "func_write_summary.h"

#if defined(CONFIG_TCC_DEBUG) && CONFIG_TCC_DEBUG_ENV

#include <math.h>

TCC_DBG_ENV_INT(xv_inputs, "TCC_IR_EXEC", 0)
TCC_DBG_ENV_INT(xv_seed, "TCC_IR_EXEC_SEED", 0)
TCC_DBG_ENV_INT(xv_local_calls, "TCC_IR_EXEC_LOCAL_CALLS", 1)
TCC_DBG_ENV_INT(xv_regs, "TCC_IR_EXEC_REGS", 1)
TCC_DBG_ENV_INT(xv_scratch, "TCC_IR_EXEC_SCRATCH", 1)
TCC_DBG_ENV_FLAG(xv_dump, "TCC_IR_EXEC_DUMP")
TCC_DBG_ENV_FLAG(xv_strict, "TCC_IR_EXEC_STRICT")
TCC_DBG_ENV_INT(xv_trace, "TCC_IR_EXEC_TRACE", -1)
TCC_DBG_ENV_FLAG(xv_verbose, "TCC_IR_EXEC_VERBOSE")
TCC_DBG_ENV_STR(xv_only, "TCC_IR_EXEC_FUNC")

/* Address space.  Nothing lies below XV_FUNCS, so null and small integers fault. */
#define XV_FUNCS 0x10000000u  /* function addresses, 16 bytes each, not readable */
#define XV_GLOBALS 0x20000000u
#define XV_SECTIONS 0x30000000u /* what this unit defines, as its sections lay it out */
#define XV_WILD 0x40000000u   /* what pointer inputs point into: every byte exists */
#define XV_WILD_END 0x60000000u
#define XV_FRAME_LO 0x70000000u
#define XV_FRAME 0x70100000u  /* frame offset 0 */
#define XV_ARGS 0x70200000u   /* incoming stack arguments */
#define XV_HOMES 0x70300000u  /* variables whose address is taken, 64 bytes each */
#define XV_REGS 0x70400000u   /* names for incoming register arguments; never memory */
#define XV_END 0x70500000u

#define XV_STEPS 20000
#define XV_EVENTS 256
#define XV_ARGC 12 /* arguments */
#define XV_ARGW 48 /* ... and the words they are passed in */
#define XV_BLOB 65536       /* bytes a callee is shown of one object */
#define XV_BLOB_LATE 4096   /* ... once an input has used up XV_MEMORY */
#define XV_MEMORY (1 << 21) /* for what the callees of one input were shown; twice that ends it */
#define XV_RESTARTS 60

enum { XV_OK, XV_UB, XV_UNSUP, XV_TIMEOUT, XV_FORCE, XV_DIFF };
enum { XV_E_CALL = 1, XV_E_RET, XV_E_TRAP };

typedef struct XVal
{
  uint64_t v;
  int obj;      /* 1 + the object the address was formed from, 0 none (reference run) */
  uint32_t org; /* the input word the value came from, 0 none */
  uint8_t undef; /* the register was never written */
} XVal;

typedef struct XLine /* 64 bytes of memory */
{
  uint32_t key; /* address >> 6, 0 = free (nothing lives there) */
  uint32_t epoch[16]; /* each word's: calls change one global and not its neighbour */
  uint64_t have; /* bytes that hold a value */
  uint64_t fp;   /* bytes of a frame address: their value is not comparable */
  uint64_t dirty;
  uint8_t b[64];
  int obj[16];
  uint32_t org[16];
} XLine;

typedef struct XObj
{
  uint32_t lo, hi;
  uint8_t ro;
  uint8_t back; /* of a pointer a call returned: the block may be over when it is used */
} XObj;

typedef struct XGlob
{
  int v, c; /* a static's ELF index or an extern's token; the other is 0 */
  uint32_t addr, size;
  Section *sec; /* `known`: the bytes there may be relied on */
  uint32_t off;
  Sym *sym;
  uint8_t isfunc, isstatic, known, ro;
  uint32_t epoch; /* the last call that may have written it */
  uint64_t h;     /* what differs from what that call left */
} XGlob;

typedef struct XArg /* one word: a struct and its words passed one by one compare equal */
{
  uint32_t v, mask; /* mask: the bits that are initialised and the operand has */
  uint8_t fp;       /* a frame address: v is not comparable */
  int n, before;    /* bytes seen through it, and how many of them lie before it */
  uint32_t at;      /* where xv_seen() has them, and then n flags: the byte is initialised */
} XArg;

typedef struct XBytes
{
  uint8_t *b;
  uint32_t n, cap;
} XBytes;

typedef struct XEvent
{
  int kind, at, argc;
  int back; /* the argument that the call returns, or -1: the reference's choice */
  uint32_t callee;
  uint64_t mem; /* what differs from the initial state in memory others can see */
  XArg a[XV_ARGW];
} XEvent;

/* A call of a pure function that got pointers to the frame: no event, since passes merge and remove such calls, but the
 * result goes with what the reference's callee could see there. */
typedef struct XPure
{
  uint32_t key, res; /* the function, the other arguments and public memory; what the result is made from */
  int back, n;
  int word[XV_ARGW];
  XArg a[XV_ARGW];
} XPure;

typedef struct XInput
{
  uint32_t seed;
  int nev, steps, bad, npure;
  XEvent *ev;
  XPure *pure;
  XBytes seen; /* of the arguments in ev and pure */
} XInput;

typedef struct XForce /* input words that have to be pointers */
{
  uint32_t addr;
  uint8_t nonnull;
} XForce;

/* Where the frame and each variable lie is the compiler's: the second run of an
 * input moves them, and an input whose outcome changes says nothing. */
#define XV_FRAME_AT (XV_FRAME - (X.fill == 2 ? 0x348u : 0))
#define XV_HOME_AT(pos) (XV_HOMES + (X.fill == 2 ? 8 + ((pos) < 8000 ? 8000 - (pos) : (pos)) * 64 : (pos) * 64))

static struct XState
{
  TCCIRState *ir;
  struct IRSSAState *ssa;
  Sym *sym;
  int on, dead; /* checking; a difference was reported or the IR is unsupported */
  uint64_t last;
  XInput *in;
  int nin, usable;
  XGlob *g;
  int ng, gcap;
  struct { Sym *s; int g; } *alias; /* more names of a global: `&&l` of a function inlined twice */
  int nalias;
  uint32_t gnext, fnext;
  Section *secs[24];
  int nsecs;
  XObj *o;
  int no, ocap;
  XForce *f;
  int nf, fcap, frozen; /* frozen: the inputs are settled, no more pointers */
  int ret_bytes, sret;
  uint8_t *pcls; /* each parameter as the frontend typed it: 1 64-bit integer, 2 double,
                    3 bool, or 4 | unsigned | 2 for 16 bits, else 8 */
  int npcls;
  int *fobj; /* the frontend's frame objects: offset, size, first and last + 1 instruction of their block (-1 none) */
  int front; /* the frontend's IR runs */
  int nfobj;
  int *vsc; /* each variable's block, first and last + 1 instruction, 0: not yet */
  int nvsc, vsccap;
  TCCIRState *vscir;
  /* one run */
  int ref; /* the reference run: check for undefined behaviour, record */
  uint32_t seed, epoch, fill;
  XLine *l;
  int lcap, nl;
  uint64_t hpub, hstat, hsret;
  int status, at, nev;
  const char *why;
  XInput *cur;
  XEvent *evout;
  XBytes now; /* xv_seen() of a later run's call */
  XVal *t, *var, *par;
  int nt, nvar, npar;
  uint8_t *vmem, *pmem; /* the variable lives in memory */
  uint8_t *vsize;       /* the widest access the frontend makes to a variable by name, 0 none */
  int nvsize;
  uint64_t fl1, fl2;    /* operands of the last compare */
  int flq, flfp;
  int trace;
  /* after register allocation: where the operands really are */
  int phys, paused;
  uint32_t r[16], s[32], wrote;
  char msg[300];
  /* statistics of the whole compile */
  int s_funcs, s_unsup, s_noinput, s_checks, s_diffs;
} X;

/* ------------------------------------------------------------------ values */

static uint32_t xv_mix(uint32_t a, uint32_t b)
{
  uint64_t x = ((uint64_t)a << 32 | b) + 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return (uint32_t)(x ^ (x >> 31));
}

/* What nobody has written.  Fill 3 is fill 1 inverted: a comparison of such a value comes out the other way. */
static uint32_t xv_junk(uint32_t a)
{
  return X.fill == 3 ? ~xv_mix(1, a) : xv_mix(X.fill, a);
}

/* An input word: mostly the small numbers conditions test for. */
static uint32_t xv_interesting(uint32_t h)
{
  uint32_t r = h >> 5;
  switch (h & 15)
  {
  case 0: case 1: case 2: case 3: return r % 5;
  case 4: case 5: return r % 17;
  case 6: return 0u - 1 - r % 4;
  case 7: return 1u << (r & 31);
  case 8: return 0x7fffffffu + r % 3 - 1;
  case 9: case 10: return r % 400;
  case 11:
    /* one byte four times, but 0x70: a program that clears the second byte would have an address of the frame */
    r = 32 + r % 95;
    return 0x01010101u * (r == XV_FRAME_LO >> 24 ? r + 1 : r);
  case 12: return 0x3f800000u + ((r & 7) << 22);
  default:
    r = xv_mix(h, 77);
    return r >= XV_FRAME_LO - 64 && r < XV_REGS ? r ^ 0x80000000u : r; /* never by chance an address of the frame */
  }
}

static uint32_t xv_epoch(uint32_t a);
static uint32_t xv_input_word(uint32_t addr)
{
  addr &= ~3u;
  for (int i = 0; i < X.nf; i++)
    if (X.f[i].addr == addr)
    {
      uint32_t h = xv_mix(X.seed, addr);
      /* the caller's struct-return buffer is nobody else's (tcc_ir_sret_dealias) */
      if (X.sret && addr == XV_REGS)
        return XV_WILD + 0x8000u + 5 * 0x10000u;
      if (!X.f[i].nonnull && h % 4 == 0)
        return 0;
      /* one input in four has pointers that may be equal */
      uint32_t slot = X.seed % 4 == 3 ? h % 3 : (uint32_t)i + 8;
      return XV_WILD + slot * 0x10000u + 0x8000u;
    }
  /* a call changes what others can reach, not what the caller passed */
  return xv_interesting(xv_mix(xv_mix(X.seed, addr), xv_epoch(addr)));
}

/* ----------------------------------------------------------------- symbols */

static uint32_t xv_key_sym(Sym *s, int *v, int *c)
{
  if (s->v >= SYM_FIRST_ANOM || (s->type.t & VT_STATIC))
  {
    *v = 0;
    *c = s->c > 0 ? s->c : -1 - (s->v & 0x0fffffff);
  }
  else
  {
    *v = s->v;
    *c = 0;
  }
  return 0;
}

static XGlob *xv_glob_new(int v, int c, int isfunc)
{
  for (int i = 0; i < X.ng; i++)
    if (X.g[i].v == v && X.g[i].c == c)
      return &X.g[i];
  if (X.ng == X.gcap)
    X.g = tcc_realloc(X.g, (X.gcap = X.gcap * 2 + 16) * sizeof *X.g);
  XGlob *g = &X.g[X.ng++];
  memset(g, 0, sizeof *g);
  g->v = v;
  g->c = c;
  g->isfunc = isfunc;
  g->epoch = X.epoch;
  return g;
}

static void xv_glob_place(XGlob *g, ElfSym *es)
{
  if (g->isfunc)
  {
    g->addr = XV_FUNCS + X.fnext++ * 16;
    return;
  }
  if (es && es->st_shndx != SHN_UNDEF && es->st_shndx < SHN_LORESERVE && es->st_shndx < tcc_state->nb_sections &&
      (!(tcc_state->sections[es->st_shndx]->sh_flags & SHF_EXECINSTR) || /* code: a label of a top-level asm */
       ELFW(ST_TYPE)(es->st_info) == STT_OBJECT)) /* but data placed in .text is data */
  {
    Section *sec = tcc_state->sections[es->st_shndx];
    g->sec = sec;
    g->off = es->st_value;
    if (es->st_size)
      g->size = es->st_size;
    else if (!g->size)
      g->size = sec->data_offset > g->off ? sec->data_offset - g->off : 0;
    g->ro = !(sec->sh_flags & SHF_WRITE);
    Sym *s = g->sym ? g->sym : g->v ? sym_find(g->v) : NULL;
    for (CType *t = s ? &s->type : NULL; t; t = t->t & VT_ARRAY ? &t->ref->type : NULL)
      g->known |= !!(t->t & VT_CONSTANT);
    g->known |= g->ro || g->isstatic;
  }
  if (g->sec)
  {
    /* global_base_share reaches one symbol from another of its section */
    int i;
    for (i = 0; i < X.nsecs && X.secs[i] != g->sec; i++)
      ;
    if (i == X.nsecs)
    {
      if (X.nsecs == 24)
      {
        X.dead = 1;
        return;
      }
      X.secs[X.nsecs++] = g->sec;
    }
    g->addr = XV_SECTIONS + (uint32_t)i * 0x800000u + 0x400000u + g->off;
    return;
  }
  g->addr = X.gnext;
  uint32_t span = (g->size ? g->size : 0x10000u) + 64;
  if (span > 0x200000u)
    span = 0x200000u;
  X.gnext += (span + 63) & ~63u;
  if (X.gnext >= XV_SECTIONS)
    X.dead = 1;
}

static XGlob *xv_glob_at(uint32_t a);

/* The caller's buffer for a returned struct: nobody else looks before the return. */
static int xv_is_sret(uint32_t a)
{
  return X.sret && a - XV_WILD - 5 * 0x10000u < 0x10000u;
}

/* The call whose effects the word at `a` shows. */
static uint32_t xv_epoch(uint32_t a)
{
  if (a >= XV_FRAME_LO || xv_is_sret(a))
    return 1;
  XGlob *g = NULL;
  for (uint32_t k = 0; k < 4 && a < XV_WILD && !g; k++) /* a packed one starts anywhere */
    g = xv_glob_at((a & ~3u) + k);
  return !g ? X.epoch : g->known ? 1 : g->epoch;
}

static int xv_glob_index(Sym *s)
{
  int v, c, n = X.ng;
  for (int i = 0; i < n; i++)
    if (X.g[i].sym == s) /* codegen may have given it an ELF index since */
      return i;
  for (int i = 0; i < X.nalias; i++)
    if (X.alias[i].s == s)
      return X.alias[i].g;
  xv_key_sym(s, &v, &c);
  XGlob *g = xv_glob_new(v, c, (s->type.t & VT_BTYPE) == VT_FUNC);
  if (X.ng != n)
  {
    g->sym = s;
    g->isstatic = (s->type.t & VT_STATIC) || s->v >= SYM_FIRST_ANOM;
    int bt = s->type.t & VT_BTYPE;
    if (!g->isfunc && s->v < SYM_FIRST_ANOM && (bt != VT_STRUCT || s->type.ref->c >= 0))
    {
      int al, sz = type_size(&s->type, &al);
      if (sz > 0)
        g->size = sz;
    }
    xv_glob_place(g, s->c > 0 ? elfsym(s) : NULL);
  }
  else
  {
    X.alias = tcc_realloc(X.alias, (X.nalias + 1) * sizeof *X.alias);
    X.alias[X.nalias].s = s;
    X.alias[X.nalias++].g = (int)(g - X.g);
  }
  return (int)(g - X.g);
}

static XGlob *xv_glob_at(uint32_t a)
{
  for (int i = 0; i < X.ng; i++)
    if (!X.g[i].isfunc && a >= X.g[i].addr && a - X.g[i].addr < (X.g[i].size ? X.g[i].size : 0x10000u))
      return &X.g[i];
  return NULL;
}

static const char *xv_func_name(uint32_t a)
{
  for (int i = 0; i < X.ng; i++)
    if (X.g[i].isfunc && X.g[i].addr == a)
      return X.g[i].v ? get_tok_str(X.g[i].v, NULL) : "<static function>";
  return "<pointer>";
}

/* ------------------------------------------------------------------ memory */

static int xv_private(uint32_t a)
{
  return a >= XV_FRAME_LO;
}

/* A byte of a section's initial contents; a pointer there is the address its relocation names. */
static int xv_sec_byte(Section *sec, uint32_t off)
{
  Section *rel = sec->reloc;
  ElfW_Rel *r = rel ? (ElfW_Rel *)rel->data : NULL, *end = rel ? (ElfW_Rel *)(rel->data + rel->data_offset) : NULL;
  for (; r < end; r++)
    if (off >= r->r_offset && off < r->r_offset + 4)
    {
      int idx = ELFW(R_SYM)(r->r_info);
      ElfSym *es = &((ElfSym *)symtab_section->data)[idx];
      const char *nm = (char *)symtab_section->link->data + es->st_name;
      int isf = ELFW(ST_TYPE)(es->st_info) == STT_FUNC ||
                (es->st_shndx != SHN_UNDEF && es->st_shndx < SHN_LORESERVE &&
                 (tcc_state->sections[es->st_shndx]->sh_flags & SHF_EXECINSTR) &&
                 ELFW(ST_TYPE)(es->st_info) != STT_OBJECT);
      int n = X.ng, loc = ELFW(ST_BIND)(es->st_info) == STB_LOCAL || !nm[0];
      XGlob *t = loc ? xv_glob_new(0, idx, isf) : xv_glob_new(tok_alloc_const(nm), 0, isf);
      if (X.ng != n)
      {
        t->isstatic = loc;
        xv_glob_place(t, es);
      }
      uint32_t add = 0;
      if (sec->sh_type != SHT_NOBITS)
        memcpy(&add, sec->data + r->r_offset, 4);
      return (t->addr + add) >> (8 * (off - r->r_offset)) & 0xff;
    }
  return sec->sh_type != SHT_NOBITS && off < sec->data_offset ? sec->data[off] : 0;
}

/* The byte memory held when the run began (or after the last call that could change it). */
static int xv_init_byte(uint32_t a, int *have)
{
  *have = 1;
  if ((a >= XV_FRAME_LO && a < XV_ARGS) || a >= XV_HOMES)
  {
    *have = 0;
    return xv_junk(a) & 0xff;
  }
  if (a >= XV_SECTIONS && a < XV_WILD)
  {
    uint32_t i = (a - XV_SECTIONS) / 0x800000u, off = (a - XV_SECTIONS) % 0x800000u - 0x400000u;
    XGlob *g = xv_glob_at(a);
    if (i < (uint32_t)X.nsecs && off < 0x400000u && (!(X.secs[i]->sh_flags & SHF_WRITE) || (g && g->known)))
      return xv_sec_byte(X.secs[i], off);
  }
  return xv_input_word(a) >> (8 * (a & 3)) & 0xff;
}

static uint64_t xv_contrib(uint32_t a, int b, int fp)
{
  if (fp)
    b = 0x1ff + (a & 3); /* the frame's layout is the compiler's */
  return (uint64_t)xv_mix(a, b) << 16 ^ xv_mix(b + 7, a);
}

static XLine *xv_line_at(uint32_t a)
{
  uint32_t key = a >> 6;
  int h = xv_mix(key, 3) & (X.lcap - 1);
  if (!X.lcap)
    return NULL;
  while (X.l[h].key && X.l[h].key != key)
    h = (h + 1) & (X.lcap - 1);
  return X.l[h].key ? &X.l[h] : NULL;
}

static XLine *xv_line(uint32_t a)
{
  uint32_t key = a >> 6;
  if (X.nl * 2 >= X.lcap)
  {
    XLine *old = X.l;
    int n = X.lcap;
    X.lcap = n ? n * 2 : 256;
    X.l = tcc_mallocz(X.lcap * sizeof *X.l);
    for (int i = 0; i < n; i++)
      if (old[i].key)
      {
        int h = xv_mix(old[i].key, 3) & (X.lcap - 1);
        while (X.l[h].key)
          h = (h + 1) & (X.lcap - 1);
        X.l[h] = old[i];
      }
    tcc_free(old);
  }
  int h = xv_mix(key, 3) & (X.lcap - 1);
  while (X.l[h].key && X.l[h].key != key)
    h = (h + 1) & (X.lcap - 1);
  XLine *l = &X.l[h];
  int w = a >> 2 & 15;
  uint32_t ep = xv_epoch(a & ~3u);
  if (!l->key)
  {
    X.nl++;
    memset(l, 0, sizeof *l);
    l->key = key;
  }
  if (l->epoch[w] != ep)
  {
    uint64_t m = 15ull << (4 * w);
    l->epoch[w] = ep;
    l->have &= ~m;
    l->fp &= ~m;
    l->dirty &= ~m;
    l->obj[w] = 0;
    for (int i = 4 * w; i < 4 * w + 4; i++)
    {
      int have, b = xv_init_byte((key << 6) + i, &have);
      l->b[i] = b;
      l->have |= (uint64_t)have << i;
    }
    l->org[w] = !(a >= XV_FRAME_LO && a < XV_ARGS) && a < XV_HOMES ? (key << 6) + 4 * w : 0;
  }
  return l;
}

static void xv_stop(int status, const char *why)
{
  if (X.status == XV_OK)
  {
    X.status = status;
    X.why = why;
  }
}

/* The block of the variable whose home starts at LO (reference run).  A parameter lives as long as the function. */
static int xv_var_block(uint32_t lo, int *start, int *end)
{
  if (lo < XV_HOMES || lo >= XV_REGS)
    return 0;
  *start = 0;
  *end = 0x7fffffff;
  if (lo >= XV_HOMES + 0x80000u)
    return 1;
  int pos = (lo - XV_HOMES) / 64;
  if (pos >= X.nvsc || X.vsc[2 * pos + 1] <= 0)
    return 0;
  *start = X.vsc[2 * pos];
  *end = X.vsc[2 * pos + 1];
  return 1;
}

/* A pointer a call returned, to an object whose block or inlined body is over where the frontend's IR now is
 * (C11 6.2.4p2).  Not for addresses the IR forms itself: it reads an inlined call's result after the body's end. */
static int xv_dead_object(XVal p)
{
  for (int i = 0; X.ref && X.front && p.obj && X.o[p.obj - 1].back && i < X.nfobj; i++)
  {
    const int *o = &X.fobj[4 * i];
    if (o[3] >= 0 && X.o[p.obj - 1].lo == XV_FRAME_AT + o[0] && X.o[p.obj - 1].hi == XV_FRAME_AT + o[0] + o[1] &&
        (X.at >= o[3] || X.at < o[2]))
      return 1;
  }
  int end, start;
  return X.ref && X.front && p.obj && X.o[p.obj - 1].back && xv_var_block(X.o[p.obj - 1].lo, &start, &end) &&
         (X.at >= end || X.at < start);
}

/* May the program touch [a, a+n)?  In the reference run a wrong address that
 * came from an input word makes that word a pointer and starts over. */
static int xv_touch(XVal p, int n, int write)
{
  uint32_t a = (uint32_t)p.v;
  if (xv_dead_object(p))
    return xv_stop(XV_UB, "pointer to an object whose block is over"), 0;
  int ok = (a >= XV_GLOBALS && a + n <= XV_WILD_END) || (a >= XV_FRAME_LO && a + n <= XV_REGS);
  if (ok && X.ref && p.obj)
  {
    XObj *o = &X.o[p.obj - 1];
    ok = a >= o->lo && a + n <= o->hi && !(write && o->ro);
    if (!ok)
      p.org = 0;
  }
  /* an input word that looks like an address by chance */
  if (ok && X.ref && !p.obj && p.org && (a < XV_WILD || a >= XV_WILD_END))
    ok = 0;
  if (ok)
    return 1;
  if (!X.ref && !write && !xv_strict())
    return 0; /* a read moved above its guard: harmless unless the value is used, and then that shows */
  if (!X.ref)
  {
    snprintf(X.msg, sizeof X.msg, "%s address 0x%x, which the program never does", write ? "writes" : "reads", a);
    xv_stop(XV_DIFF, X.msg);
    return 0;
  }
  if (p.org)
  {
    int i;
    for (i = 0; i < X.nf && X.f[i].addr != (p.org & ~3u); i++)
      ;
    if (X.frozen && (i == X.nf || !X.f[i].nonnull))
      return xv_stop(XV_UB, "pointer found late"), 0;
    if (i == X.nf)
    {
      if (X.nf == X.fcap)
        X.f = tcc_realloc(X.f, (X.fcap = X.fcap * 2 + 16) * sizeof *X.f);
      X.f[X.nf].addr = p.org & ~3u;
      X.f[X.nf++].nonnull = 0;
      xv_stop(XV_FORCE, "pointer");
      return 0;
    }
    if (!X.f[i].nonnull)
    {
      X.f[i].nonnull = 1;
      xv_stop(XV_FORCE, "nonnull");
      return 0;
    }
  }
  xv_stop(XV_UB, "invalid access");
  return 0;
}

static int xv_is_frame_addr(uint64_t v)
{
  return v >= XV_FRAME_LO - 64 && v < XV_REGS;
}

static void xv_put_byte(uint32_t a, int b, int fp)
{
  XLine *l = xv_line(a);
  int i = a & 63;
  uint64_t bit = 1ull << i;
  if (!xv_private(a))
  {
    XGlob *g = a < XV_WILD ? xv_glob_at(a) : NULL;
    uint64_t unread, *h = xv_is_sret(a) ? &X.hsret : !g ? &X.hpub : g->known ? &X.hstat : &g->h;
    if (g && g->sym && g->sym->a.tu_no_readers)
      h = &unread; /* nobody looks: such stores may go (dead_static_store) */
    unread = 0;
    int have, b0 = xv_init_byte(a, &have);
    l = xv_line(a);
    if ((l->dirty & bit) && (l->b[i] != b0 || (l->fp & bit)))
      *h -= xv_contrib(a, l->b[i], (l->fp & bit) != 0);
    if (b != b0 || fp)
      *h += xv_contrib(a, b, fp);
  }
  l->b[i] = b;
  l->have |= bit;
  l->dirty |= bit;
  l->fp = fp ? l->fp | bit : l->fp & ~bit;
}

static void xv_write(XVal p, int n, XVal v)
{
  if (!xv_touch(p, n, 1))
    return;
  uint32_t a = (uint32_t)p.v;
  int fp = n == 4 && xv_is_frame_addr(v.v);
  for (int i = 0; i < n; i++)
    xv_put_byte(a + i, v.v >> (8 * i) & 0xff, fp);
  for (int i = 0; i < n; i += 4)
  {
    XLine *l = xv_line(a + i);
    l->obj[(a + i) >> 2 & 15] = n == 4 && !(a & 3) ? v.obj : 0;
    l->org[(a + i) >> 2 & 15] = n == 4 && !(a & 3) ? v.org : 0;
  }
}

static XVal xv_read(XVal p, int n)
{
  XVal r = {0};
  if (!xv_touch(p, n, 0))
  {
    r.v = xv_mix(X.fill, (uint32_t)p.v);
    return r;
  }
  uint32_t a = (uint32_t)p.v;
  if (X.ref && a >= XV_HOMES && a - XV_HOMES < (uint32_t)X.nvar * 64 && X.vmem[(a - XV_HOMES) / 64] == 1)
  {
    int any = 0;
    for (int i = 0; i < n; i++)
      any |= xv_line(a + i)->have >> ((a + i) & 63) & 1;
    if (!any)
      xv_stop(XV_UB, "uninitialised variable");
  }
  for (int i = 0; i < n; i++)
    r.v |= (uint64_t)xv_line(a + i)->b[(a + i) & 63] << (8 * i);
  if (n == 4 && !(a & 3))
  {
    XLine *l = xv_line(a);
    r.obj = l->obj[a >> 2 & 15];
    r.org = l->org[a >> 2 & 15];
  }
  return r;
}

/* ---------------------------------------------------------------- operands */

static int xv_obj_back(uint32_t lo, uint32_t hi, int ro, int back)
{
  for (int i = 0; i < X.no; i++)
    if (X.o[i].lo == lo && X.o[i].hi == hi && X.o[i].back == back)
      return i + 1;
  if (X.no == X.ocap)
    X.o = tcc_realloc(X.o, (X.ocap = X.ocap * 2 + 16) * sizeof *X.o);
  X.o[X.no].lo = lo;
  X.o[X.no].hi = hi;
  X.o[X.no].ro = ro;
  X.o[X.no].back = back;
  return ++X.no;
}

static int xv_obj(uint32_t lo, uint32_t hi, int ro)
{
  return xv_obj_back(lo, hi, ro, 0);
}

static XVal xv_frame_addr(int off)
{
  XVal r = {XV_FRAME_AT + (uint32_t)off};
  for (int past = 0; X.ref && past < 2 && !r.obj; past++) /* `&a[N]` points past the end of a */
    for (int i = 0; i < X.nfobj; i++)
      if (off >= X.fobj[4 * i] && off < X.fobj[4 * i] + X.fobj[4 * i + 1] + past)
        r.obj = xv_obj(XV_FRAME_AT + X.fobj[4 * i], XV_FRAME_AT + X.fobj[4 * i] + X.fobj[4 * i + 1], 0);
  return r;
}

static XVal xv_sym_addr(Sym *s, int addend)
{
  XVal r = {0};
  if (!s)
    return xv_stop(XV_UNSUP, "symbol"), r;
  int gi = xv_glob_index(s); /* may move X.g */
  XGlob *g = &X.g[gi];
  r.v = (uint32_t)(g->addr + addend);
  if (X.ref && !g->isfunc && g->size)
    r.obj = xv_obj(g->addr, g->addr + g->size, g->ro);
  return r;
}

static int xv_bytes(IROperand op)
{
  switch (irop_get_btype(op))
  {
  case IROP_BTYPE_INT64: case IROP_BTYPE_FLOAT64: return 8;
  case IROP_BTYPE_INT8: return 1;
  case IROP_BTYPE_INT16: return 2;
  case IROP_BTYPE_STRUCT: return 0;
  default: return 4;
  }
}

static XVal xv_extend(XVal r, IROperand op)
{
  if (irop_get_btype(op) == IROP_BTYPE_INT8)
    r.v = op.is_unsigned ? (uint8_t)r.v : (uint32_t)(int8_t)r.v;
  else if (irop_get_btype(op) == IROP_BTYPE_INT16)
    r.v = op.is_unsigned ? (uint16_t)r.v : (uint32_t)(int16_t)r.v;
  return r;
}

static XVal xv_load(XVal p, IROperand op)
{
  int n = xv_bytes(op);
  if (!n || op.is_complex)
  {
    XVal z = {0};
    return xv_stop(XV_UNSUP, "aggregate load"), z;
  }
  return xv_extend(xv_read(p, n), op);
}

static XVal *xv_reg(int vreg, int *mem)
{
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  *mem = 0;
  switch (TCCIR_DECODE_VREG_TYPE(vreg))
  {
  case TCCIR_VREG_TYPE_TEMP:
    if (pos >= X.nt)
    {
      int n = pos + 64;
      X.t = tcc_realloc(X.t, n * sizeof *X.t);
      for (int i = X.nt; i < n; i++)
        X.t[i] = (XVal){(uint64_t)xv_junk(i + 1000) << 32 | xv_junk(i), .undef = 1};
      X.nt = n;
    }
    return &X.t[pos];
  case TCCIR_VREG_TYPE_VAR:
    if (pos < X.nvar)
      return *mem = X.vmem[pos], &X.var[pos];
    break;
  case TCCIR_VREG_TYPE_PARAM:
    if (pos < X.npar)
      return *mem = X.pmem[pos], &X.par[pos];
  }
  xv_stop(XV_UNSUP, "register");
  static XVal sink;
  return &sink;
}

/* ------------------------------------------------------ physical operands */

/* After register allocation an operand is what machine_op_from_ir says, the
 * one answer the emitters work from: a register, a spill slot, a constant.
 * Two values that share a register by mistake, a slot another object overlaps,
 * a register the emitters may take as scratch, show up as wrong values. */

#ifdef TCC_TARGET_ARM
int mach_slot_load_width(const MachineOperand *op); /* arm-thumb-gen.h, which the IR's files do not see */
int mach_slot_store_width(const MachineOperand *op);
#endif
static XVal xv_load(XVal p, IROperand op);
static XVal xv_extend(XVal r, IROperand op);
static XVal xv_sym_addr(Sym *s, int addend);

static int xv_is_call(TCCIRState *ir, IRQuadCompact *q)
{
  if (q->op == TCCIR_OP_FUNCCALLVOID || q->op == TCCIR_OP_FUNCCALLVAL)
    return !tcc_ir_call_clobbers_nothing(ir, q);
  return q->op == TCCIR_OP_BLOCK_COPY && tcc_ir_op_src2_imm(ir, q) >= TCCIR_BLOCK_COPY_MEMCPY_MIN_BYTES;
}

/* The address a memory operand is at; a register's value for one that holds the address. */
static XVal xv_phys_addr(IROperand op)
{
  MachineOperand m = machine_op_from_ir(X.ir, &op);
  XVal r = {0};
  switch (m.kind)
  {
  case MACH_OP_REG:
    if (m.u.reg.r0 < 16)
      r.v = X.r[m.u.reg.r0];
    return r;
  case MACH_OP_SPILL:
    r.v = XV_FRAME_AT + m.u.spill.offset;
    return m.needs_deref ? xv_read(r, 4) : r;
  case MACH_OP_FRAME_ADDR:
    r.v = XV_FRAME_AT + m.u.frame.offset;
    return r;
  case MACH_OP_PARAM_STACK:
    r.v = XV_ARGS + m.u.param.offset;
    return r;
  case MACH_OP_IMM:
    r.v = (uint32_t)m.u.imm.val;
    return r;
  case MACH_OP_SYMBOL:
    return xv_sym_addr(m.u.sym.sym, m.u.sym.addend);
  }
  xv_stop(XV_UNSUP, "physical address");
  return r;
}

static XVal xv_phys_val(IROperand op)
{
  MachineOperand m = machine_op_from_ir(X.ir, &op);
  XVal r = {0};
  switch (m.kind)
  {
  case MACH_OP_NONE: /* mach_ensure_in_reg: whatever, but not a crash */
    return r;
  case MACH_OP_REG:
    if (m.needs_deref)
      return xv_load(xv_phys_addr(op), op);
    if (m.u.reg.r0 < 16)
      r.v = X.r[m.u.reg.r0];
    if (m.is_64bit && m.u.reg.r1 >= 0 && m.u.reg.r1 < 16)
      r.v |= (uint64_t)X.r[m.u.reg.r1] << 32;
    return r;
  case MACH_OP_VFP_REG:
    r.v = X.s[m.u.reg.r0 & 31];
    return r;
  case MACH_OP_SPILL:
    if (!m.needs_deref)
    {
      int n = m.is_64bit ? 8 : 4;
#ifdef TCC_TARGET_ARM
      if (n == 4 && (op.btype == IROP_BTYPE_INT8 || op.btype == IROP_BTYPE_INT16))
        n = mach_slot_load_width(&m);
#endif
      r = xv_read((XVal){XV_FRAME_AT + m.u.spill.offset}, n);
      return n < 4 ? xv_extend(r, op) : r;
    }
    return xv_load(xv_phys_addr(op), op);
  case MACH_OP_FRAME_ADDR:
    return xv_phys_addr(op);
  case MACH_OP_PARAM_STACK: /* whatever needs_deref says: mach_ensure_in_reg */
    if (m.is_addr)
      return xv_phys_addr(op);
    return xv_load(xv_phys_addr(op), op);
  default:
    return m.needs_deref ? xv_load(xv_phys_addr(op), op)
                         : m.kind == MACH_OP_IMM ? (XVal){m.is_64bit ? (uint64_t)m.u.imm.val : (uint32_t)m.u.imm.val}
                                                 : xv_phys_addr(op);
  }
}

static void xv_phys_set(IROperand op, XVal v, int src64)
{
  MachineOperand m = machine_op_from_ir(X.ir, &op);
  int n = xv_bytes(op);
  switch (m.kind)
  {
  case MACH_OP_NONE:
    return;
  case MACH_OP_REG:
    if (m.needs_deref)
      break;
    if (m.u.reg.r0 < 16)
    {
      X.r[m.u.reg.r0] = (uint32_t)v.v;
      X.wrote |= 1u << m.u.reg.r0;
    }
    if (m.is_64bit && m.u.reg.r1 >= 0 && m.u.reg.r1 < 16)
    {
      X.r[m.u.reg.r1] = (uint32_t)(v.v >> 32);
      X.wrote |= 1u << m.u.reg.r1;
    }
    return;
  case MACH_OP_VFP_REG:
    X.s[m.u.reg.r0 & 31] = (uint32_t)v.v;
    return;
  case MACH_OP_IMM:
    if (!m.needs_deref)
      return; /* rematerialised where it is read */
    break;
  case MACH_OP_SPILL:
#ifdef TCC_TARGET_ARM
    if (!m.needs_deref && n < 4)
      n = mach_slot_store_width(&m);
#endif
    break;
  }
  if (n == 8 && !src64)
    n = 4;
  xv_write(xv_phys_addr(op), n, v);
}

static void xv_clobber(uint32_t core, uint32_t vfp)
{
  for (int i = 0; i < 16; i++)
    if (core >> i & 1)
      X.r[i] = xv_mix(X.fill + i, X.at + 0x51000000);
  for (int i = 0; i < 32; i++)
    if (vfp >> i & 1)
      X.s[i] = xv_mix(X.fill + i, X.at + 0x52000000);
}

/* What the instruction at X.at may have destroyed besides its result: the
 * scratch registers tcc_ls_find_free_scratch_reg would hand out there. */
static void xv_phys_after(IRQuadCompact *q)
{
  TCCIRState *ir = X.ir;
  if (q->op == TCCIR_OP_NOP || q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_FUNCPARAMVOID ||
      q->op == TCCIR_OP_JUMP || q->op == TCCIR_OP_JUMPIF || q->op == TCCIR_OP_RETURNVALUE || q->op == TCCIR_OP_RETURNVOID)
    return;
  uint32_t live = X.wrote, may = 0x100f | ir->ls.spare_scratch_regs | (ir->leaffunc ? 0 : 1u << 14);
  if (X.at < ir->ls.live_regs_by_instruction_size && ir->ls.live_regs_by_instruction)
    live |= ir->ls.live_regs_by_instruction[X.at];
  for (int i = 0; i < ir->ls.next_interval_index; i++)
  {
    LSLiveInterval *iv = &ir->ls.intervals[i];
    if ((iv->reg_type != LS_REG_TYPE_INT && iv->reg_type != LS_REG_TYPE_LLONG) || (int)iv->start > X.at || (int)iv->end < X.at)
      continue;
    if (iv->r0 >= 0 && iv->r0 < 16)
      live |= 1u << iv->r0;
    if (iv->r1 >= 0 && iv->r1 < 16)
      live |= 1u << iv->r1;
  }
  if (xv_scratch())
    xv_clobber(may & ~live, 0);
}

/* The prologue has put each parameter where the allocator wants it. */
static void xv_phys_param(int i, XVal v, int wide, int incoming_stack)
{
  IRLiveInterval *li = &X.ir->parameters_live_intervals[i];
  int r0 = li->allocation.r0, r1 = li->allocation.r1;
  if (li->allocation.offset)
  {
    if (!incoming_stack || li->nested_home)
      xv_write((XVal){XV_FRAME_AT + li->allocation.offset}, wide ? 8 : 4, v);
    return;
  }
  if (LS_IS_VFP_REG(r0))
    X.s[LS_VFP_REG_NUM(r0)] = (uint32_t)v.v;
  else if (r0 < 13)
  {
    X.r[r0] = (uint32_t)v.v;
    if (wide && r1 < 13)
      X.r[r1] = (uint32_t)(v.v >> 32);
  }
}

/* Where a variable that lives in memory lives. */
static XVal xv_home(int vreg)
{
  XVal r = {0};
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM)
  {
    IRLiveInterval *li = &X.ir->parameters_live_intervals[pos];
    r.v = li->incoming_stack ? XV_ARGS + li->original_offset : 0x80000 + XV_HOME_AT(pos);
  }
  else
  {
    r.v = XV_HOME_AT(pos);
  }
  uint8_t *m = TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM ? X.pmem : X.vmem;
  if (X.ref && m && m[pos] == 1 && r.v >= XV_HOMES)
  {
    IRLiveInterval *li = tcc_ir_vreg_live_interval(X.ir, vreg);
    if (li && !li->is_complex && !li->is_struct)
    {
      int n = li->is_llong || li->is_double ? 8 : 4;
      if (m == X.vmem && n == 4 && pos < X.nvsize && X.vsize[pos] && X.vsize[pos] < 4)
        n = X.vsize[pos];
      r.obj = xv_obj((uint32_t)r.v, (uint32_t)r.v + n, 0);
    }
  }
  return r;
}

static int xv_stackoff_delta(IROperand op, int vreg)
{
  if (irop_get_btype(op) == IROP_BTYPE_STRUCT)
    return 0;
  IRLiveInterval *li = tcc_ir_vreg_live_interval(X.ir, vreg);
  return li ? op.u.imm32 - li->original_offset : 0;
}

/* The address an operand's storage has. */
static XVal xv_addr(IROperand op)
{
  XVal r = {0};
  int vreg = irop_get_vreg(op);
  if (X.phys)
    return xv_phys_addr(op);
  switch (irop_get_tag(op))
  {
  case IROP_TAG_SYMREF:
  {
    IRPoolSymref *s = irop_get_symref_ex(X.ir, op);
    return xv_sym_addr(s->sym, s->addend);
  }
  case IROP_TAG_IMM32: case IROP_TAG_I64:
    r.v = (uint32_t)irop_get_imm64_ex(X.ir, op);
    return r;
  case IROP_TAG_STACKOFF:
    if (vreg < 0)
    {
      int off = irop_get_stack_offset(op), chain;
      if (tcc_ir_capture_lookup(X.ir, off, &chain) >= 0)
        return xv_stop(XV_UNSUP, "capture"), r;
      if (op.is_param)
      {
        r.v = XV_ARGS + off;
        return r;
      }
      return xv_frame_addr(off);
    }
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
      break;
    r = xv_home(vreg);
    r.v += xv_stackoff_delta(op, vreg);
    return r;
  case IROP_TAG_VREG:
  {
    if (vreg < 0)
      break;
    int mem;
    XVal *p = xv_reg(vreg, &mem);
    if (!op.is_lval)
      return xv_home(vreg);
    if (mem)
      return xv_read(xv_home(vreg), 4);
    r = *p;
    r.v = (uint32_t)r.v;
    return r;
  }
  }
  xv_stop(XV_UNSUP, "address operand");
  return r;
}

/* uninit_ub may do anything with a function that reads a variable before it is written (C11 6.3.2.1p2) */
static XVal xv_defined(XVal v)
{
  if (v.undef && X.ref)
    xv_stop(XV_UB, "uninitialised variable");
  v.undef = 0;
  return v;
}

/* An operand's value: what machine_op_from_ir and the emitters read. */
static XVal xv_val(IROperand op)
{
  XVal r = {0};
  int tag = irop_get_tag(op), vreg = irop_get_vreg(op), mem;
  if (tag != IROP_TAG_NONE && op.is_complex)
    return xv_stop(XV_UNSUP, "complex"), r;
  if (X.phys)
    return xv_phys_val(op);
  switch (tag)
  {
  case IROP_TAG_NONE:
    return r;
  case IROP_TAG_IMM32: case IROP_TAG_I64: case IROP_TAG_F64:
    if (op.is_lval)
      return xv_load(xv_addr(op), op);
    r.v = irop_get_imm64_ex(X.ir, op);
    if (!irop_is_64bit(op))
      r.v = (uint32_t)r.v;
    return r;
  case IROP_TAG_F32:
    if (op.is_lval)
      return xv_load((XVal){op.u.f32_bits}, op);
    r.v = op.u.f32_bits;
    return r;
  case IROP_TAG_SYMREF:
    return op.is_lval ? xv_load(xv_addr(op), op) : xv_addr(op);
  case IROP_TAG_STACKOFF:
    if (vreg >= 0)
    {
      XVal *p = xv_reg(vreg, &mem);
      if (!mem)
      {
        if (op.is_lval)
          return xv_defined(*p);
        break;
      }
    }
    return op.is_lval ? xv_load(xv_addr(op), op) : xv_addr(op);
  case IROP_TAG_VREG:
    if (vreg < 0)
      break;
    if (op.is_lval)
      return xv_load(xv_addr(op), op);
    {
      XVal *p = xv_reg(vreg, &mem);
      if (mem)
        return xv_load(xv_home(vreg), op);
      r = xv_defined(*p);
      if (!irop_is_64bit(op))
        r.v = (uint32_t)r.v;
      return r;
    }
  }
  xv_stop(XV_UNSUP, "operand");
  return r;
}

/* Does xv_val() load OP?  A variable whose address nobody takes is an lvalue operand too, but no call can change it. */
static int xv_reads_memory(IROperand op)
{
  int vreg = irop_get_vreg(op), mem = 1;
  if (op.is_lval && irop_get_tag(op) == IROP_TAG_STACKOFF && vreg >= 0)
    xv_reg(vreg, &mem);
  return op.is_lval && mem;
}

static XVal xv_val_w(IROperand op, int is64)
{
  XVal r = xv_val(op);
  if (!is64)
    r.v = (uint32_t)r.v;
  else if (!irop_is_64bit(op) && !irop_is_immediate(op))
    r.v = (uint32_t)r.v;
  return r;
}

static void xv_set(IROperand op, XVal v, int src64)
{
  if (X.trace)
    fprintf(stderr, "  %04d: 0x%llx\n", X.at, (long long)v.v);
  int vreg = irop_get_vreg(op), mem, n = xv_bytes(op);
  if (op.is_complex || !n)
  {
    xv_stop(XV_UNSUP, "aggregate store");
    return;
  }
  if (X.phys)
  {
    xv_phys_set(op, v, src64);
    return;
  }
  if ((irop_get_tag(op) == IROP_TAG_VREG && !op.is_lval) || (irop_get_tag(op) == IROP_TAG_STACKOFF && vreg >= 0))
  {
    if (vreg < 0)
    {
      xv_stop(XV_UNSUP, "destination");
      return;
    }
    XVal *p = xv_reg(vreg, &mem);
    if (!mem)
    {
      if (n != 8)
        v.v = (uint32_t)v.v;
      *p = v;
      return;
    }
    /* a narrow result into a variable that is read wider: mach_slot_store_width */
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    if (n < 4 && TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR && pos < X.nvsize && X.vsize[pos] == 4 &&
        X.vmem[pos] == 1 && (irop_get_tag(op) == IROP_TAG_VREG || !xv_stackoff_delta(op, vreg)))
      n = 4;
  }
  if (irop_get_tag(op) == IROP_TAG_IMM32 && !op.is_lval)
    return; /* the emitters drop it */
  if (n == 8 && !src64)
    n = 4;
  xv_write(irop_get_tag(op) == IROP_TAG_VREG && !op.is_lval ? xv_home(vreg) : xv_addr(op), n, v);
}

/* ------------------------------------------------------------------ floats */

static double xv_fp(uint64_t v, int d)
{
  if (d)
  {
    double x;
    memcpy(&x, &v, 8);
    return x;
  }
  float f;
  uint32_t w = (uint32_t)v;
  memcpy(&f, &w, 4);
  return f;
}

static uint64_t xv_fp_bits(double x, int d)
{
  if (d)
  {
    uint64_t v;
    if (x != x)
      return 0x7ff8000000000000ull;
    memcpy(&v, &x, 8);
    return v;
  }
  float f = (float)x;
  uint32_t w;
  if (x != x)
    return 0x7fc00000u;
  memcpy(&w, &f, 4);
  return w;
}

static uint64_t xv_fp_arith(int op, double a, double b, int d)
{
  /* single operations are done in single: the cast below would round twice */
  if (!d)
  {
    float x = (float)a, y = (float)b, r = op == '+' ? x + y : op == '-' ? x - y : op == '*' ? x * y : x / y;
    return xv_fp_bits(r, 0);
  }
  return xv_fp_bits(op == '+' ? a + b : op == '-' ? a - b : op == '*' ? a * b : a / b, 1);
}

static uint64_t xv_fp_to_int(double x, int is64, int uns)
{
  double lo = uns ? -1 : is64 ? -9223372036854777856.0 : -2147483649.0;
  double hi = uns ? (is64 ? 18446744073709551616.0 : 4294967296.0) : is64 ? 9223372036854775808.0 : 2147483648.0;
  if (!(x > lo && x < hi))
  {
    xv_stop(X.ref ? XV_UB : XV_UNSUP, "float to integer out of range");
    return 0;
  }
  return uns ? (uint64_t)x : (uint64_t)(int64_t)x;
}

/* ------------------------------------------------------------------- calls */

typedef struct XPend
{
  int call, idx;
  uint32_t epoch; /* when the instruction was reached: the operand is read at the call */
  IROperand op;
} XPend;

/* The runtime helpers the passes fold.  1: done, the result in *r. */
static int xv_helper(const char *n, XVal *a, int argc, XVal *r, int *flags)
{
  int32_t s0 = (int32_t)a[0].v, s1 = (int32_t)a[1].v;
  *flags = 0;
  memset(r, 0, sizeof *r);
  if (ir_opt_is_memcpy_or_memmove_name(n))
  {
    uint32_t len = (uint32_t)a[2].v;
    if (len > 4096)
      return xv_stop(X.ref ? XV_UB : XV_UNSUP, "long copy"), 1;
    if (X.ref && !strstr(n, "memmove") && len && a[0].v != a[1].v && a[0].v < a[1].v + len && a[1].v < a[0].v + len)
      return xv_stop(XV_UB, "overlapping memcpy"), 1;
    if (!len || a[0].v == a[1].v)
      return *r = a[0], 1;
    if (!xv_touch(a[1], len, 0) || !xv_touch(a[0], len, 1))
      return 1;
    uint32_t d = (uint32_t)a[0].v, s = (uint32_t)a[1].v;
    uint8_t *b = tcc_malloc(len);
    uint8_t *f = tcc_malloc(len);
    int *ob = tcc_malloc((len / 4 + 1) * sizeof *ob);
    uint32_t *og = tcc_malloc((len / 4 + 1) * sizeof *og);
    for (uint32_t i = 0; i < len; i++)
    {
      XLine *l = xv_line(s + i);
      b[i] = l->b[(s + i) & 63];
      f[i] = (l->have >> ((s + i) & 63) & 1) | (l->fp >> ((s + i) & 63) & 1) << 1;
      if (!(i & 3))
      {
        ob[i / 4] = l->obj[(s + i) >> 2 & 15];
        og[i / 4] = l->org[(s + i) >> 2 & 15];
      }
    }
    for (uint32_t i = 0; i < len; i++)
    {
      xv_put_byte(d + i, b[i], f[i] >> 1);
      XLine *l = xv_line(d + i);
      if (!(f[i] & 1))
        l->have &= ~(1ull << ((d + i) & 63));
      if (!((d + i) & 3) || !i)
      {
        int w = !(s & 3) && !(d & 3) && i + 4 <= len;
        l->obj[(d + i) >> 2 & 15] = w ? ob[i / 4] : 0;
        l->org[(d + i) >> 2 & 15] = w ? og[i / 4] : 0;
      }
    }
    tcc_free(b);
    tcc_free(f);
    tcc_free(ob);
    tcc_free(og);
    *r = a[0];
    return 1;
  }
  int si, fi;
  if (ir_opt_memset_params(n, &si, &fi) || !strncmp(n, "__aeabi_memclr", 14))
  {
    uint32_t len = (uint32_t)a[n[0] == '_' ? 1 : 2].v;
    int fill = !strncmp(n, "__aeabi_memclr", 14) ? 0 : (int)a[n[0] == '_' ? 2 : 1].v & 0xff;
    if (len > 4096)
      return xv_stop(X.ref ? XV_UB : XV_UNSUP, "long memset"), 1;
    if (len && xv_touch(a[0], len, 1))
      for (uint32_t i = 0; i < len; i++)
      {
        uint32_t d = (uint32_t)a[0].v + i;
        xv_put_byte(d, fill, 0);
        XLine *l = xv_line(d);
        l->obj[d >> 2 & 15] = 0;
        l->org[d >> 2 & 15] = 0;
      }
    *r = a[0];
    return 1;
  }
  if (!strcmp(n, "strlen") || !strcmp(n, "__tcc_strlen"))
  {
    XVal p = a[0];
    for (int i = 0; i < 4096 && X.status == XV_OK; i++, p.v++)
      if (!xv_read(p, 1).v)
        return r->v = i, 1;
    return xv_stop(X.ref ? XV_UB : XV_UNSUP, "long string"), 1;
  }
  {
    /* str*, memcmp, memchr: a byte at a time, as the library does */
    const char *m = !strncmp(n, "__tcc_", 6) ? n + 6 : !strncmp(n, "__builtin_", 10) ? n + 10 : n;
    int cmp = !strcmp(m, "strcmp") ? 1 : !strcmp(m, "strncmp") ? 2 : !strcmp(m, "memcmp") ? 3 : 0;
    int cpy = !strcmp(m, "strcpy") ? 1 : !strcmp(m, "stpcpy") ? 2 : !strcmp(m, "strcat") ? 3 : !strcmp(m, "strncpy") ? 4 : 0;
    int chr = !strcmp(m, "strchr") ? 1 : !strcmp(m, "strnlen") ? 2 : !strcmp(m, "memchr") ? 3 : 0;
    uint32_t lim = cmp > 1 || cpy == 4 || chr == 3 ? (uint32_t)a[2].v : chr == 2 ? (uint32_t)a[1].v : 4096;
    XVal p = a[0], q = a[1];
    uint32_t i = 0;
    if ((cmp || cpy || chr) && lim > 4096)
      return xv_stop(X.ref ? XV_UB : XV_UNSUP, "long string"), 1;
    if (cmp)
    {
      for (; i < lim && X.status == XV_OK; i++, p.v++, q.v++)
      {
        int x = (uint8_t)xv_read(p, 1).v, y = (uint8_t)xv_read(q, 1).v;
        if (x != y)
          return r->v = x < y ? 0xffffffffu : 1, 1; /* only the sign is the program's: see xv_call */
        if (!x && cmp != 3)
          return 1;
      }
      if (i == 4096 && cmp == 1)
        xv_stop(X.ref ? XV_UB : XV_UNSUP, "long string");
      return 1;
    }
    if (chr)
    {
      for (; i < lim && X.status == XV_OK; i++, p.v++)
      {
        int x = (uint8_t)xv_read(p, 1).v;
        if (chr != 2 && x == (uint8_t)a[1].v)
          return *r = p, 1;
        if (!x && chr != 3)
          return r->v = chr == 2 ? i : 0, 1;
      }
      r->v = chr == 2 ? lim : 0;
      return 1;
    }
    if (cpy)
    {
      for (; cpy == 3 && i < 4096 && X.status == XV_OK && xv_read(p, 1).v; i++)
        p.v++;
      uint32_t d0 = (uint32_t)p.v;
      for (i = 0; i < lim && X.status == XV_OK; i++, p.v++)
      {
        XVal c = {0};
        c = xv_read(q, 1);
        if (X.ref && (uint32_t)q.v >= d0 && (uint32_t)q.v <= p.v)
          return xv_stop(XV_UB, "overlapping strcpy"), 1;
        xv_write(p, 1, c);
        if (c.v)
          q.v++;
        else if (cpy != 4)
          return *r = cpy == 2 ? p : a[0], 1;
      }
      *r = a[0];
      return 1;
    }
  }
  if (!strcmp(n, "__popcountsi2") || !strcmp(n, "__popcountdi2"))
    return r->v = __builtin_popcountll(n[10] == 's' ? (uint32_t)a[0].v : a[0].v), 1;
  if (!strcmp(n, "__paritysi2") || !strcmp(n, "__paritydi2"))
    return r->v = __builtin_parityll(n[8] == 's' ? (uint32_t)a[0].v : a[0].v), 1;
  static const struct
  {
    const char *name;
    double (*f)(double);
  } math[] = {{"fabs", fabs}, {"floor", floor}, {"ceil", ceil}, {"trunc", trunc},
#ifndef __YasOS__ /* YasOS libc has no rint/nearbyint: left as unknown calls there */
              {"rint", rint}, {"nearbyint", nearbyint},
#endif
              {"round", round}, {"sqrt", sqrt}};
  for (unsigned i = 0; i < sizeof math / sizeof *math; i++)
  {
    size_t l = strlen(math[i].name);
    if (!strncmp(n, math[i].name, l) && (!n[l] || !strcmp(n + l, "f")))
      return r->v = xv_fp_bits(math[i].f(xv_fp(a[0].v, !n[l])), !n[l]), 1;
  }
  if (!strcmp(n, "__bswapsi2"))
    return r->v = __builtin_bswap32((uint32_t)a[0].v), 1;
  if (!strcmp(n, "__bswapdi2"))
    return r->v = __builtin_bswap64(a[0].v), 1;
  /* library functions the passes evaluate and this file does not */
  if (!strncmp(n, "str", 3) || !strncmp(n, "mem", 3) || !strncmp(n, "__tcc_", 6) || !strncmp(n, "__builtin_", 10) ||
      !strncmp(n, "is", 2) || !strncmp(n, "__is", 4) || !strcmp(n, "abs") || !strcmp(n, "labs") || !strncmp(n, "ffs", 3) ||
      (n[0] == '_' && n[1] == '_' && n[strlen(n) - 1] == '2') || strstr(n, "_chk"))
    return xv_stop(XV_UNSUP, n), 1;
  if (strncmp(n, "__aeabi_", 8))
    return 0;
  n += 8;
  if (!strcmp(n, "lmul"))
    return r->v = a[0].v * a[1].v, 1;
  if (!strcmp(n, "llsl") || !strcmp(n, "llsr") || !strcmp(n, "lasr"))
  {
    uint32_t k = (uint32_t)a[1].v;
    if (k > 63)
      return xv_stop(X.ref ? XV_UB : XV_UNSUP, "shift"), 1;
    r->v = n[1] == 'l' && n[3] == 'l' ? a[0].v << k : n[1] == 'l' ? a[0].v >> k : (uint64_t)((int64_t)a[0].v >> k);
    return 1;
  }
  if (!strcmp(n, "ldivmod") || !strcmp(n, "uldivmod") || !strcmp(n, "lmod") || !strcmp(n, "ulmod") ||
      !strcmp(n, "idiv") || !strcmp(n, "uidiv") || !strcmp(n, "idivmod") || !strcmp(n, "uidivmod"))
  {
    int l = strchr(n, 'l') != NULL, u = n[0] == 'u', mod = !strcmp(n, "lmod") || !strcmp(n, "ulmod");
    if (!strcmp(n, "idivmod") || !strcmp(n, "uidivmod"))
      return xv_stop(XV_UNSUP, n), 1; /* result in a pair */
    uint64_t x = l ? a[0].v : u ? (uint32_t)a[0].v : (uint64_t)(int64_t)s0;
    uint64_t y = l ? a[1].v : u ? (uint32_t)a[1].v : (uint64_t)(int64_t)s1;
    if (!y || (!u && (int64_t)y == -1 && (int64_t)x == INT64_MIN))
      return xv_stop(X.ref ? XV_UB : XV_UNSUP, "division"), 1;
    r->v = u ? (mod ? x % y : x / y) : (uint64_t)(mod ? (int64_t)x % (int64_t)y : (int64_t)x / (int64_t)y);
    return 1;
  }
  int d = n[0] == 'd';
  if (!strcmp(n, "dadd") || !strcmp(n, "fadd") || !strcmp(n, "dsub") || !strcmp(n, "fsub") || !strcmp(n, "dmul") ||
      !strcmp(n, "fmul") || !strcmp(n, "ddiv") || !strcmp(n, "fdiv"))
  {
    int op = n[1] == 'a' ? '+' : n[1] == 's' ? '-' : n[1] == 'm' ? '*' : '/';
    return r->v = xv_fp_arith(op, xv_fp(a[0].v, d), xv_fp(a[1].v, d), d), 1;
  }
  if (!strcmp(n, "cdcmple") || !strcmp(n, "cfcmple"))
    return *flags = n[1] == 'd' ? 2 : 1, 1;
  if ((n[0] == 'd' || n[0] == 'f') && !strncmp(n + 1, "cmp", 3))
  {
    double x = xv_fp(a[0].v, d), y = xv_fp(a[1].v, d);
    const char *c = n + 4;
    r->v = !strcmp(c, "eq") ? x == y : !strcmp(c, "lt") ? x < y : !strcmp(c, "le") ? x <= y :
           !strcmp(c, "ge") ? x >= y : !strcmp(c, "gt") ? x > y : x != x || y != y;
    return 1;
  }
  if (!strcmp(n, "f2d"))
    return r->v = xv_fp_bits(xv_fp(a[0].v, 0), 1), 1;
  if (!strcmp(n, "d2f"))
    return r->v = xv_fp_bits(xv_fp(a[0].v, 1), 0), 1;
  if (!strcmp(n, "i2d") || !strcmp(n, "i2f"))
    return r->v = xv_fp_bits(n[2] == 'd' ? (double)s0 : (float)s0, n[2] == 'd'), 1;
  if (!strcmp(n, "ui2d") || !strcmp(n, "ui2f"))
    return r->v = xv_fp_bits(n[3] == 'd' ? (double)(uint32_t)s0 : (float)(uint32_t)s0, n[3] == 'd'), 1;
  if (!strcmp(n, "l2d") || !strcmp(n, "l2f"))
    return r->v = xv_fp_bits(n[2] == 'd' ? (double)(int64_t)a[0].v : (float)(int64_t)a[0].v, n[2] == 'd'), 1;
  if (!strcmp(n, "ul2d") || !strcmp(n, "ul2f"))
    return r->v = xv_fp_bits(n[3] == 'd' ? (double)a[0].v : (float)a[0].v, n[3] == 'd'), 1;
  if (!strcmp(n, "d2iz") || !strcmp(n, "f2iz") || !strcmp(n, "d2uiz") || !strcmp(n, "f2uiz") ||
      !strcmp(n, "d2lz") || !strcmp(n, "f2lz") || !strcmp(n, "d2ulz") || !strcmp(n, "f2ulz"))
  {
    r->v = xv_fp_to_int(xv_fp(a[0].v, d), strchr(n, 'l') != NULL, n[2] == 'u');
    if (!strchr(n, 'l'))
      r->v = (uint32_t)r->v;
    return 1;
  }
  return xv_stop(XV_UNSUP, "runtime helper"), 1;
}

/* Of an argument of the reference, or of the call that runs. */
static uint8_t *xv_seen(const XArg *a, int ref)
{
  return (ref || X.ref ? &X.cur->seen : &X.now)->b + a->at;
}

static int xv_same_arg(const XArg *e, const XArg *g)
{
  if (e->fp != g->fp || (!e->fp && ((e->v ^ g->v) & e->mask & g->mask)))
    return 0;
  for (int i = 0; i < e->n; i++)
    if (xv_seen(e, 1)[e->n + i] && xv_seen(e, 1)[i] != xv_seen(g, 0)[i])
      return 0;
  return 1;
}

static void xv_arg(XEvent *e, uint32_t v, uint32_t mask)
{
  if (e->argc >= XV_ARGW)
  {
    xv_stop(XV_UNSUP, "many arguments");
    return;
  }
  XArg *x = &e->a[e->argc++];
  x->v = v;
  x->mask = mask;
  x->fp = mask == ~0u && (xv_is_frame_addr(v) || xv_is_sret(v));
}

static void xv_arg_value(XEvent *e, uint64_t v, int bytes)
{
  xv_arg(e, (uint32_t)v, bytes >= 4 ? ~0u : (1u << (8 * bytes)) - 1);
  if (bytes == 8)
    xv_arg(e, (uint32_t)(v >> 32), ~0u);
}

/* A pointer into the frame: how much of what it points into the callee may see, on both sides of it. */
static int xv_extent(XVal v, int *before)
{
  *before = 0;
  if (!X.ref || !v.obj)
    return 0;
  XObj *o = &X.o[v.obj - 1];
  if (v.v < o->lo || v.v >= o->hi)
    return 0;
  uint32_t n = o->hi - v.v, pos = ((uint32_t)v.v - XV_HOMES - 0x80000u) / 64;
  if (v.v >= XV_HOMES + 0x80000u && pos < (uint32_t)X.npcls && X.pcls[pos] > 2) /* a narrow parameter's home */
  {
    uint32_t w = X.pcls[pos] == 3 || !(X.pcls[pos] & 2) ? 1 : 2, at = v.v - XV_HOME_AT(pos) - 0x80000u;
    n = at >= w ? 0 : n < w - at ? n : w - at;
  }
  uint32_t max = X.cur->seen.n + 2 * (o->hi - o->lo) > XV_MEMORY ? XV_BLOB_LATE : XV_BLOB, b = v.v - o->lo;
  n = n > max ? max : n;
  *before = b > max - n ? max - n : b;
  return n + *before;
}

static void xv_blob(XArg *a)
{
  uint32_t at = a->v - a->before;
  XBytes *m = X.ref ? &X.cur->seen : &X.now;
  if (a->n <= 0)
    return;
  if (X.ref && m->n + 2 * a->n > 2 * XV_MEMORY)
  {
    a->n = 0;
    xv_stop(XV_TIMEOUT, "bytes seen by callees");
    return;
  }
  if (m->n + 2 * a->n > m->cap)
    m->b = tcc_realloc(m->b, m->cap = 2 * (m->n + 2 * a->n));
  a->at = m->n;
  m->n += 2 * a->n;
  uint8_t *s = m->b + a->at;
  for (int i = 0; i < a->n; i++)
  {
    XLine *l = xv_line(at + i);
    int k = (at + i) & 63;
    s[i] = l->b[k];
    s[a->n + i] = (l->have >> k & 1) && !(l->fp >> k & 1);
  }
}

static void xv_event(XEvent *e)
{
  e->at = X.at;
  e->mem = X.hpub * 31 + X.hstat;
  for (int i = 0; i < X.ng; i++)
    e->mem += X.g[i].h * (2 * i + 37);
  if (e->kind != XV_E_CALL)
    e->mem += X.hsret * 41;
  if (X.nev >= XV_EVENTS)
  {
    xv_stop(X.ref ? XV_TIMEOUT : XV_UNSUP, "events");
    return;
  }
  if (X.ref)
  {
    X.evout = tcc_realloc(X.evout, (X.nev + 1) * sizeof *e);
    X.evout[X.nev++] = *e;
    return;
  }
  if (X.nev >= X.cur->nev)
  {
    snprintf(X.msg, sizeof X.msg, "does more than the program: event %d", X.nev);
    xv_stop(XV_DIFF, X.msg);
    return;
  }
  XEvent *w = &X.cur->ev[X.nev++];
  static const char *const kinds[] = {"", "call", "return", "trap"};
  if (w->kind != e->kind || w->callee != e->callee)
    snprintf(X.msg, sizeof X.msg, "event %d is %s %s, was %s %s", X.nev - 1, kinds[e->kind],
             e->kind == XV_E_CALL ? xv_func_name(e->callee) : "", kinds[w->kind],
             w->kind == XV_E_CALL ? xv_func_name(w->callee) : "");
  else
  {
    X.msg[0] = 0;
    int argc = w->argc < e->argc ? w->argc : e->argc;
    for (int i = 0; i < argc && !X.msg[0]; i++)
      if (!xv_same_arg(&w->a[i], &e->a[i]))
      {
        if (e->kind == XV_E_RET)
          snprintf(X.msg, sizeof X.msg, "returns 0x%llx, was 0x%llx", (long long)e->a[i].v, (long long)w->a[i].v);
        else
          snprintf(X.msg, sizeof X.msg, "event %d, call %s: argument %d is 0x%llx%s, was 0x%llx%s", X.nev - 1,
                   xv_func_name(e->callee), i, (long long)e->a[i].v, e->a[i].n ? " (or what it points to)" : "",
                   (long long)w->a[i].v, w->a[i].fp ? " (frame)" : "");
      }
    if (!X.msg[0] && w->mem != e->mem)
      snprintf(X.msg, sizeof X.msg, "memory differs at event %d, %s %s", X.nev - 1, kinds[e->kind],
               e->kind == XV_E_CALL ? xv_func_name(e->callee) : "");
    if (!X.msg[0])
      return;
  }
  xv_stop(XV_DIFF, X.msg);
}

static int xv_defined_here(Sym *s)
{
  if (!s)
    return 0;
  if (s == X.sym || s->v == X.sym->v || (s->type.t & (VT_STATIC | VT_INLINE)))
    return 1;
  ElfSym *es = s->c > 0 ? elfsym(s) : NULL;
  return es && es->st_shndx != SHN_UNDEF;
}

/* An unknown function may return a pointer it was given (strcpy, strchr): the argument that this one returns in a
 * run whose hash is H, or -1.  Only a frame address, and only where the types say that the result may point there.
 * Not a variable's of which the frontend did not say where its block ends. */
static int xv_returned_arg(Sym *callee, const XVal *a, const XEvent *e, const int *word, const IROperand *ops, int argc, uint32_t h)
{
  CType *rt = callee && callee->type.ref ? &callee->type.ref->type : NULL;
  if (!rt || (rt->t & VT_BTYPE) != VT_PTR || (h & 1))
    return -1;
  const int bits = VT_BTYPE | VT_UNSIGNED | VT_ARRAY;
  CType *to = &rt->ref->type;
  int got[XV_ARGC], n = 0, i = 0;
  if ((to->t & VT_BTYPE) == VT_VOID || (to->t & VT_BTYPE) == VT_FUNC)
    return -1;
  for (Sym *p = callee->type.ref->next; p && i < argc; p = p->next, i++)
  {
    if (irop_get_btype(ops[i]) == IROP_BTYPE_STRUCT)
      return -1;
    CType *from = (p->type.t & VT_BTYPE) == VT_PTR ? &p->type.ref->type : NULL;
    int start, end;
    uint32_t at = (uint32_t)a[i].v;
    if (from && e->a[word[i]].fp && (at < XV_HOMES || at >= XV_REGS || (a[i].obj && xv_var_block(X.o[a[i].obj - 1].lo, &start, &end))) &&
        (from->t & bits) == (to->t & bits) &&
        ((to->t & VT_BTYPE) != VT_STRUCT || from->ref == to->ref) &&
        !(i < 32 && (SYM_FACTS(callee)->param_nocapture >> i & 1))) /* proven not to come back */
      got[n++] = i;
  }
  return n ? got[(h >> 1) % n] : -1;
}

/* What a pure call's result is made from: H, and the bytes of the frame that the reference's callee could see.  A later
 * run's call has the result of the reference's call that it agrees with; one that agrees with none gets another. */
static uint32_t xv_pure_call(Sym *callee, const XVal *a, XEvent *e, const int *word, const IROperand *ops, int argc,
                             uint32_t h, int *back)
{
  XPure p = {.key = h, .back = -1};
  for (int i = 0, k = 0; i < e->argc; i++) /* by words: sra passes a struct's one by one */
  {
    while (k + 1 < argc && word[k + 1] <= i)
      k++;
    if (!e->a[i].fp)
      continue;
    p.a[p.n] = e->a[i];
    p.a[p.n].n = X.ref && word[k] == i && irop_get_btype(ops[k]) != IROP_BTYPE_STRUCT ? xv_extent(a[k], &p.a[p.n].before) : 0;
    p.word[p.n++] = i;
  }
  if (!p.n)
    return h;
  XInput *in = X.cur;
  if (X.ref)
  {
    for (int k = 0; k < p.n; k++)
    {
      xv_blob(&p.a[k]);
      for (int i = 0; i < p.a[k].n; i++)
        if (xv_seen(&p.a[k], 1)[p.a[k].n + i])
          h = xv_mix(h, k * 0x200000 + i * 256 + xv_seen(&p.a[k], 1)[i] + 1);
    }
    p.res = h;
    *back = p.back = xv_returned_arg(callee, a, e, word, ops, argc, xv_mix(h, 99));
    if (in->npure >= XV_EVENTS)
      xv_stop(XV_TIMEOUT, "pure calls");
    else
    {
      in->pure = tcc_realloc(in->pure, (in->npure + 1) * sizeof p);
      in->pure[in->npure++] = p;
    }
    return h;
  }
  for (int i = 0; i < in->npure; i++)
  {
    const XPure *w = &in->pure[i];
    int same = w->key == p.key && w->n == p.n;
    for (int k = 0; k < p.n && same; k++)
    {
      p.a[k].n = w->a[k].n;
      p.a[k].before = w->a[k].before;
      X.now.n = 0;
      xv_blob(&p.a[k]);
      same = p.word[k] == w->word[k] && xv_same_arg(&w->a[k], &p.a[k]);
    }
    if (same)
    {
      *back = w->back;
      return w->res;
    }
  }
  return xv_mix(h, 0xbad);
}

static void xv_call(IRQuadCompact *q, XPend *pend, int *npend)
{
  TCCIRState *ir = X.ir;
  uint32_t enc = (uint32_t)irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
  int id = TCCIR_DECODE_CALL_ID(enc), argc = 0;
  XVal a[XV_ARGC] = {0};
  IROperand ops[XV_ARGC];
  int k = 0;
  for (int i = 0; i < *npend; i++)
    if (pend[i].call != id)
      pend[k++] = pend[i];
    else if (pend[i].idx >= XV_ARGC)
      xv_stop(XV_UNSUP, "many arguments");
    else if (X.ref && pend[i].epoch != X.epoch && xv_reads_memory(pend[i].op))
      xv_stop(XV_UB, "f(*p, g()): *p before or after g (C11 6.5.2.2p10)");
    else
    {
      ops[pend[i].idx] = pend[i].op;
      if (pend[i].idx >= argc)
        argc = pend[i].idx + 1;
    }
  *npend = k;
  if (X.status != XV_OK)
    return;
  static XEvent e;
  int word[XV_ARGC];
  memset(&e, 0, sizeof e);
  X.now.n = 0;
  e.kind = XV_E_CALL;
  e.back = -1;
  for (int i = 0; i < argc && X.status == XV_OK; i++)
  {
    word[i] = e.argc;
    if (irop_get_btype(ops[i]) == IROP_BTYPE_STRUCT)
    {
      int n = irop_type_size(ops[i]);
      if (n > 128 || n <= 0)
      {
        xv_stop(XV_UNSUP, "large struct argument");
        return;
      }
      XVal p = xv_addr(ops[i]);
      if (!xv_touch(p, n, 0))
        return;
      int any = 0;
      for (int k = 0; k < n; k++)
        any |= xv_line((uint32_t)p.v + k)->have >> (((uint32_t)p.v + k) & 63) & 1;
      if (!any && X.ref)
        xv_stop(XV_UB, "uninitialised struct");
      any = 0;
      for (int k = 0; k < n; k++)
        any |= !(xv_line((uint32_t)p.v + k)->have >> (((uint32_t)p.v + k) & 63) & 1);
      Sym *cs = tcc_ir_op_src1_sym(ir, q);
      if (any && X.ref && cs && tcc_ir_get_func_purity(ir, cs))
        xv_stop(XV_UB, "padding in the argument of a pure function"); /* its result is made from what it gets */
      for (int k = 0; k < n; k += 4)
      {
        uint32_t w = 0, m = 0;
        for (int b = 0; b < 4 && k + b < n; b++)
        {
          uint32_t at = (uint32_t)p.v + k + b;
          XLine *l = xv_line(at);
          if (!(l->have >> (at & 63) & 1))
            continue;
          w |= (uint32_t)l->b[at & 63] << (8 * b);
          m |= 0xffu << (8 * b);
        }
        xv_arg(&e, w, m);
      }
      continue;
    }
    /* `&P` of a parameter in the caller's argument area: build_reg_arg_moves and its stack counterpart */
    if (X.phys && irop_is_local(ops[i]) && !irop_is_llocal(ops[i]) && !ops[i].is_lval &&
        machine_op_from_ir(ir, &ops[i]).kind == MACH_OP_PARAM_STACK)
      a[i] = xv_phys_addr(ops[i]);
    else
      a[i] = xv_val(ops[i]);
    if (xv_dead_object(a[i]))
      xv_stop(XV_UB, "pointer to an object whose block is over");
    xv_arg_value(&e, a[i].v, xv_bytes(ops[i]));
  }
  if (X.status != XV_OK)
    return;
  IROperand cop = tcc_ir_op_get_src1(ir, q);
  Sym *callee = !cop.is_lval && irop_is_sym(cop) ? tcc_ir_op_src1_sym(ir, q) : NULL;
  const char *name = callee && callee->v < SYM_FIRST_ANOM ? get_tok_str(callee->v, NULL) : NULL;
  XVal r = {0};
  int flags, back = -1;
  IROperand dest = q->op == TCCIR_OP_FUNCCALLVAL ? tcc_ir_op_get_dest(ir, q) : IROP_NONE;
  if (name && !argc && !X.ref && callee->type.ref && callee->type.ref->next && callee->type.ref->next->type.t != VT_VOID)
  {
    xv_stop(XV_UNSUP, "forwarded arguments"); /* they are still in r0-r3 */
    return;
  }
  /* a helper the passes fold, unless the unit defines its own function of that name */
  if (name && ir_opt_sym_is_library_helper(callee) && xv_helper(name, a, argc, &r, &flags))
  {
    if (!argc && !X.ref && X.status == XV_OK) /* forwarded: they are still in r0-r3 */
    {
      xv_stop(XV_UNSUP, "forwarded arguments");
      return;
    }
    if (X.phys && xv_is_call(ir, q))
      xv_clobber(0x500f & ~tcc_ir_caller_save_mask_at(ir, X.at), 0xffff);
    if (flags)
    {
      X.fl1 = a[0].v;
      X.fl2 = a[1].v;
      X.flq = -1;
      X.flfp = flags;
    }
    else if (q->op == TCCIR_OP_FUNCCALLVAL && X.status == XV_OK)
      xv_set(dest, r, 1);
    return;
  }
  if (callee && !xv_local_calls() && xv_defined_here(callee))
  {
    xv_stop(XV_UNSUP, "calls a function of this unit");
    return;
  }
  if (callee && xv_defined_here(callee))
  {
    /* a call the unit has an answer for: const_call_replace and switch_call_replace put it there */
    int64_t val;
    int bt, nrep = 0, rep[64], known = 0;
    const TCCFuncSwitchSnapshot *snap;
    if (callee == X.sym || callee->v == X.sym->v)
    {
      xv_stop(XV_UNSUP, "calls itself");
      return;
    }
    if (tcc_ir_lookup_const_result(tcc_state, func_cache_token(callee), &val, &bt))
      known = 1;
    else if (e.argc == 1 && (snap = tcc_ir_lookup_switch_func(tcc_state, func_cache_token(callee))))
    {
      known = tcc_ir_simulate_switch_func_ex(snap, (int32_t)e.a[0].v, &val, &bt, rep, &nrep) && !nrep;
      if (!known)
      {
        xv_stop(XV_UNSUP, "switch function");
        return;
      }
    }
    if (known)
    {
      r.v = (uint64_t)val;
      if (q->op == TCCIR_OP_FUNCCALLVAL && !irop_is_none(dest))
      {
        if (X.phys)
          xv_clobber(0x500f & ~tcc_ir_caller_save_mask_at(ir, X.at), 0xffff);
        xv_set(dest, r, 1);
      }
      return;
    }
  }
  XVal fv = xv_val(cop);
  if (callee && xv_func_name((uint32_t)fv.v)[0] == '<' && name && (callee->type.t & VT_BTYPE) != VT_FUNC)
  {
    xv_stop(XV_UNSUP, name);
    return;
  }
  if (X.status != XV_OK)
    return;
  e.callee = (uint32_t)fv.v;
  int pure = callee ? tcc_ir_get_func_purity(ir, callee) : 0;
  int noret = callee && tcc_ir_callee_is_noreturn(callee);
  uint32_t h;
  if (!X.ref && !argc && pure && callee->type.ref && callee->type.ref->next)
  {
    xv_stop(XV_UNSUP, "forwarded arguments");
    return;
  }
  if (id < ir->sret_calls_size && ir->sret_calls[id] && e.argc)
    e.a[0].fp = 1; /* where a struct result is built is the compiler's (sret_nrvo) */
  h = xv_mix(X.seed, e.callee);
  for (int i = 0; i < e.argc; i++)
    h = xv_mix(h, e.a[i].fp ? 1 : e.a[i].v & e.a[i].mask);
  if (pure != TCC_FUNC_PURITY_PURE && pure != TCC_FUNC_PURITY_CONST)
  {
    int sret = id < ir->sret_calls_size ? ir->sret_calls[id] : 0;
    XEvent *w = !X.ref && X.nev < X.cur->nev ? &X.cur->ev[X.nev] : NULL;
    for (int i = 0, k = 0; i < e.argc; i++)
    {
      if (!e.a[i].fp)
        continue;
      while (k + 1 < argc && word[k + 1] <= i)
        k++;
      int before = 0, n = X.ref ? (word[k] == i ? xv_extent(a[k], &before) : 0) : 0;
      if (w && i < w->argc)
        n = w->a[i].n, before = w->a[i].before;
      if (sret && !i)
        n = before = 0;
      e.a[i].n = n;
      e.a[i].before = before;
      xv_blob(&e.a[i]);
      FuncWriteSummary *ws = callee ? fws_lookup(callee) : NULL;
      for (int p = 0; ws && p < ws->num_params; p++) /* what the callee writes before it looks */
        if (ws->params[p].param_idx < argc && word[ws->params[p].param_idx] == i)
          for (int b = 0; before + b < e.a[i].n && b < FWS_MAX_BYTES; b++)
            if (ws->params[p].must_write[b / 8] >> (b & 7) & 1)
              xv_seen(&e.a[i], 0)[n + before + b] = 0;
    }
    xv_event(&e);
    if (X.status != XV_OK)
      return;
    /* what the oracle does depends on the reference's arguments: these may hold more initialised bits */
    if (!X.ref)
    {
      h = xv_mix(X.seed, w->callee);
      for (int i = 0; i < w->argc; i++)
        h = xv_mix(h, w->a[i].fp ? 1 : w->a[i].v & w->a[i].mask);
    }
    if (noret)
    {
      X.status = -1;
      return;
    }
    h = xv_mix(h, X.nev);
    if (!X.ref)
      back = w->back;
    else if (!sret)
      back = X.evout[X.nev - 1].back = xv_returned_arg(callee, a, &e, word, ops, argc, xv_mix(h, 99));
    /* the callee may change whatever it can reach */
    X.epoch++;
    X.hpub = 0;
    for (int i = 0; i < X.ng; i++)
    {
      MemLoc m = {.kind = MEMLOC_GLOBAL, .sym = X.g[i].sym, .size = X.g[i].size};
      if (X.g[i].known || X.g[i].isfunc ||
          (m.sym && callee && xv_defined_here(callee) && !tcc_ir_call_may_write(ir, X.at, m)))
        continue;
      X.g[i].epoch = X.epoch;
      X.g[i].h = 0;
    }
    Sym *pt = callee && callee->type.ref ? callee->type.ref->next : NULL;
    /* The optimiser forwards past a callee of this unit that stores through no
     * pointer, as it does for the globals above: such a one leaves its
     * arguments' memory alone here too.  A frame location stands for "any
     * pointer": only an unattributed store can reach the caller's. */
    MemLoc any = {.kind = MEMLOC_FRAME, .size = 1};
    const int reads_only = callee && xv_defined_here(callee) && !tcc_ir_call_may_write(ir, X.at, any);
    for (int i = 0; i < argc; i++)
    {
      int wi = word[i], isret = sret && !i, isconst = 0;
      int n = isret ? sret : e.a[wi].n;
      if (!isret)
      {
        isconst = pt && (pt->type.t & VT_BTYPE) == VT_PTR && (pt->type.ref->type.t & VT_CONSTANT);
        if (pt)
          pt = pt->next;
      }
      if (irop_get_btype(ops[i]) == IROP_BTYPE_STRUCT || !e.a[wi].fp || isconst || (reads_only && !isret))
        continue;
      uint32_t at = e.a[wi].v - (isret ? 0 : e.a[wi].before);
      for (int b = 0; b < n; b++)
        xv_put_byte(at + b, xv_interesting(xv_mix(h, (b >> 8) * 0x10000 + wi * 64 + (b & 255) / 4)) >> (8 * (b & 3)) & 0xff, 0);
      for (int b = 0; b < n; b += 4)
      {
        XLine *l = xv_line(at + b);
        l->obj[(at + b) >> 2 & 15] = 0;
        l->org[(at + b) >> 2 & 15] = 0;
      }
    }
  }
  else if (pure == TCC_FUNC_PURITY_PURE)
  {
    e.mem = X.hpub + X.hstat;
    for (int i = 0; i < X.ng; i++)
      e.mem += X.g[i].h * (2 * i + 37);
    h = xv_mix(h, (uint32_t)(X.epoch + e.mem));
    if (!(id < ir->sret_calls_size && ir->sret_calls[id]))
      h = xv_pure_call(callee, a, &e, word, ops, argc, h, &back);
  }
  if (X.phys)
    xv_clobber(0x500f & ~tcc_ir_caller_save_mask_at(ir, X.at), 0xffff);
  if (q->op != TCCIR_OP_FUNCCALLVAL || irop_is_none(dest))
    return;
  if (back >= 0 && irop_get_btype(dest) == IROP_BTYPE_INT32)
  {
    r = a[back];
    if (r.obj)
      r.obj = xv_obj_back(X.o[r.obj - 1].lo, X.o[r.obj - 1].hi, X.o[r.obj - 1].ro, 1);
    xv_set(dest, r, 1);
    return;
  }
  /* A result that is dereferenced has to be a pointer: one input word per call event. */
  uint32_t src = XV_REGS + 0x40000 + (h & 0x3fffc);
  if (X.ref && irop_get_btype(dest) == IROP_BTYPE_INT32)
    r.org = src;
  r.v = xv_input_word(src);
  if (irop_get_btype(dest) == IROP_BTYPE_INT64)
    r.v |= (uint64_t)xv_input_word(src + 4) << 32;
  else if (irop_get_btype(dest) == IROP_BTYPE_FLOAT64)
    r.v = xv_fp_bits((double)(int32_t)xv_input_word(src) / 4, 1);
  if (callee && callee->type.ref)
  {
    int bt = callee->type.ref->type.t & (VT_BTYPE | VT_UNSIGNED);
    if ((bt & VT_BTYPE) == VT_BOOL)
      r.v &= 1;
    else if ((bt & VT_BTYPE) == VT_BYTE)
      r.v = bt & VT_UNSIGNED ? (uint8_t)r.v : (uint32_t)(int8_t)r.v;
    else if ((bt & VT_BTYPE) == VT_SHORT)
      r.v = bt & VT_UNSIGNED ? (uint16_t)r.v : (uint32_t)(int16_t)r.v;
    if (callee->type.ref->f.func_ret_zext)
      r.v &= tcc_ir_ret_zext_mask(callee->type.ref->f.func_ret_zext);
  }
  xv_set(dest, r, 1);
}

/* ------------------------------------------------------------ instructions */

static uint32_t xv_barrel(uint32_t m, uint8_t bs)
{
  int n = bs & 31;
  switch (bs >> 5)
  {
  case 1: return m << n;
  case 2: return m >> n;
  case 3: return (uint32_t)((int32_t)m >> n);
  case 4: return n ? m >> n | m << (32 - n) : m;
  }
  return m;
}

/* The condition of a JUMPIF, SETIF or SELECT on the flags as they are. */
static int xv_cond(int tok)
{
  if (X.flfp)
  {
    double a = xv_fp(X.fl1, X.flfp == 2), b = xv_fp(X.fl2, X.flfp == 2);
    if (a != a || b != b)
    {
      int r = nan_compare_branch_result(tok);
      if (r < 0)
        xv_stop(X.ref ? XV_UB : XV_UNSUP, "unordered compare");
      return r;
    }
    switch (tok)
    {
    case TOK_EQ: return a == b;
    case TOK_NE: return a != b;
    case TOK_LT: case TOK_ULT: return a < b;
    case TOK_LE: case TOK_ULE: return a <= b;
    case TOK_GT: case TOK_UGT: return a > b;
    case TOK_GE: case TOK_UGE: return a >= b;
    }
    xv_stop(XV_UNSUP, "condition");
    return 0;
  }
  if (X.flq < 0)
  {
    xv_stop(XV_UNSUP, "flags");
    return 0;
  }
  /* The machine's flags: the condition's own signedness decides. */
  int is64 = X.flq == 64;
  int64_t s1 = is64 ? (int64_t)X.fl1 : (int32_t)X.fl1, s2 = is64 ? (int64_t)X.fl2 : (int32_t)X.fl2;
  uint64_t u1 = is64 ? X.fl1 : (uint32_t)X.fl1, u2 = is64 ? X.fl2 : (uint32_t)X.fl2;
  switch (tok)
  {
  case TOK_EQ: return u1 == u2;
  case TOK_NE: return u1 != u2;
  case TOK_LT: return s1 < s2;
  case TOK_GE: return s1 >= s2;
  case TOK_LE: return s1 <= s2;
  case TOK_GT: return s1 > s2;
  case TOK_ULT: return u1 < u2;
  case TOK_UGE: return u1 >= u2;
  case TOK_ULE: return u1 <= u2;
  case TOK_UGT: return u1 > u2;
  case 0x98: return is64 ? s1 - s2 < 0 : (int32_t)(s1 - s2) < 0;   /* TOK_Nset */
  case 0x99: return is64 ? s1 - s2 >= 0 : (int32_t)(s1 - s2) >= 0; /* TOK_Nclear */
  }
  xv_stop(XV_UNSUP, "condition");
  return 0;
}

static int xv_supported(int op)
{
  switch (op)
  {
  case TCCIR_OP_IJUMP: case TCCIR_OP_VLA_ALLOC: case TCCIR_OP_VLA_SP_SAVE: case TCCIR_OP_VLA_SP_RESTORE:
  case TCCIR_OP_ASM_INPUT: case TCCIR_OP_INLINE_ASM: case TCCIR_OP_ASM_OUTPUT: case TCCIR_OP_CALLSEQ_BEGIN:
  case TCCIR_OP_CALLARG_REG: case TCCIR_OP_CALLARG_STACK: case TCCIR_OP_CALLSEQ_END: case TCCIR_OP_INIT_CHAIN_SLOT:
  case TCCIR_OP_SET_CHAIN: case TCCIR_OP_SETJMP: case TCCIR_OP_LONGJMP: case TCCIR_OP_NL_SETJMP:
  case TCCIR_OP_NL_LONGJMP: case TCCIR_OP_BUILTIN_APPLY_ARGS: case TCCIR_OP_BUILTIN_APPLY:
  case TCCIR_OP_BUILTIN_RETURN: case TCCIR_OP_RETURN_ADDRESS: case TCCIR_OP_ADC_GEN: case TCCIR_OP_ADC_USE:
  case TCCIR_OP_SUBC_GEN: case TCCIR_OP_SUBC_USE:
    return 0;
  }
  return 1;
}

static void xv_ret(IROperand *src)
{
  static XEvent e;
  memset(&e, 0, sizeof e);
  e.kind = XV_E_RET;
  if (src)
  {
    if (irop_get_btype(*src) == IROP_BTYPE_STRUCT || src->is_complex)
    {
      xv_stop(XV_UNSUP, "aggregate result");
      return;
    }
    xv_arg_value(&e, xv_val(*src).v, X.ret_bytes);
  }
  if (X.status == XV_OK)
    xv_event(&e);
  if (X.status == XV_OK)
    X.status = -1; /* finished */
}

/* EMPTY are the NEMPTY blocks control came through without meeting an instruction, FROM the one before them: a jump
 * that hops over nothing but NOPs is dropped without giving the blocks it falls into an operand of their own.  The
 * copies of every edge on the way are made, so the last one that has an operand counts. */
static void xv_phis(int from, const int *empty, int nempty, int to)
{
  IRPhiNode *p;
  int n = 0, i = 0;
  for (p = X.ssa->block_phis[to]; p; p = p->next)
    n++;
  if (!n)
    return;
  XVal *tmp = tcc_mallocz(n * sizeof *tmp);
  for (p = X.ssa->block_phis[to]; p; p = p->next, i++)
  {
    int k = p->num_operands, mem;
    for (int e = nempty; e >= 0 && k == p->num_operands; e--)
      for (k = 0; k < p->num_operands && p->operands[k].pred_block != (e ? empty[e - 1] : from); k++)
        ;
    if (k == p->num_operands)
    {
      snprintf(X.msg, sizeof X.msg, "phi of T%d in block %d has no operand for predecessor %d",
               TCCIR_DECODE_VREG_POSITION(p->dest_vreg), to, from);
      xv_stop(XV_DIFF, X.msg);
    }
    else if (p->operands[k].vreg >= 0)
      tmp[i] = *xv_reg(p->operands[k].vreg, &mem);
    else
      tmp[i].v = xv_mix(X.fill, p->dest_vreg);
  }
  for (p = X.ssa->block_phis[to], i = 0; p; p = p->next, i++)
  {
    int mem;
    *xv_reg(p->dest_vreg, &mem) = tmp[i];
  }
  tcc_free(tmp);
}

static int xv_classify(TCCIRState *ir)
{
  X.nvar = ir->next_local_variable;
  X.npar = ir->next_parameter;
  X.vmem = tcc_mallocz(X.nvar + 1);
  X.pmem = tcc_mallocz(X.npar + 1);
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (!xv_supported(q->op))
    {
      snprintf(X.msg, sizeof X.msg, "instruction %s", tcc_ir_get_op_name(q->op));
      return 0;
    }
    for (int s = 0; s < 3; s++)
    {
      if (!(s == 0 ? irop_config[q->op].has_dest : s == 1 ? irop_config[q->op].has_src1 : irop_config[q->op].has_src2))
        continue;
      IROperand op = tcc_ir_op_get_slot(ir, q, s);
      int v = irop_get_vreg(op);
      if (irop_is_sym(op) && irop_get_sym_ex(ir, op)) /* placed before any memory is looked at */
        xv_glob_index(irop_get_sym_ex(ir, op));
      if (v < 0 || irop_is_none(op))
        continue;
      int ty = TCCIR_DECODE_VREG_TYPE(v), pos = TCCIR_DECODE_VREG_POSITION(v);
      uint8_t *m = ty == TCCIR_VREG_TYPE_VAR && pos < X.nvar     ? &X.vmem[pos]
                   : ty == TCCIR_VREG_TYPE_PARAM && pos < X.npar ? &X.pmem[pos]
                                                                 : NULL;
      if (!m)
        continue;
      if ((q->op == TCCIR_OP_LEA && s == 1) || irop_get_btype(op) == IROP_BTYPE_STRUCT ||
          (irop_get_tag(op) == IROP_TAG_STACKOFF && (!op.is_lval || xv_stackoff_delta(op, v))))
        *m = *m ? *m : 1;
      IRLiveInterval *li = tcc_ir_vreg_live_interval(ir, v);
      if (li && li->addrtaken && !*m)
        *m = 1;
      if (irop_get_btype(op) == IROP_BTYPE_STRUCT || (irop_get_tag(op) == IROP_TAG_STACKOFF && xv_stackoff_delta(op, v)))
        *m = 2; /* more than one word */
    }
  }
  return 1;
}

static void xv_step(IRQuadCompact *q, XPend **pend, int *npend, int *pcap, int *pc)
{
  TCCIRState *ir = X.ir;
  const IRRegistersConfig cf = irop_config[q->op];
  IROperand d = cf.has_dest ? tcc_ir_op_get_dest(ir, q) : IROP_NONE;
  IROperand o1 = cf.has_src1 ? tcc_ir_op_get_src1(ir, q) : IROP_NONE;
  IROperand o2 = cf.has_src2 ? tcc_ir_op_get_src2(ir, q) : IROP_NONE;
  IROperand o4 = (ir_op_props[q->op] & IROP_A_SLOT3) ? ir->iroperand_pool[q->operand_base + 3] : IROP_NONE;
  int d64 = cf.has_dest && irop_is_64bit(d);
  int is64 = d64 || irop_is_64bit(o1) || irop_is_64bit(o2);
  XVal a = {0}, b = {0}, r = {0};
  uint8_t bs = 0;

  switch (q->op)
  {
  case TCCIR_OP_NOP: case TCCIR_OP_PREFETCH: case TCCIR_OP_FUNCPARAMVOID:
    return;
  case TCCIR_OP_TRAP:
  {
    if (q->unreachable)
    {
      snprintf(X.msg, sizeof X.msg, "reaches code marked unreachable at %d", X.at);
      xv_stop(X.ref ? XV_UB : XV_DIFF, X.msg);
      return;
    }
    static XEvent e;
    memset(&e, 0, sizeof e);
    e.kind = XV_E_TRAP;
    xv_event(&e);
    if (X.status == XV_OK)
      X.status = -1;
    return;
  }
  case TCCIR_OP_RETURNVOID:
    xv_ret(NULL);
    return;
  case TCCIR_OP_RETURNVALUE:
    xv_ret(&o1);
    return;
  case TCCIR_OP_JUMP:
    *pc = irop_get_imm32(d);
    return;
  case TCCIR_OP_JUMPIF:
    if (xv_cond((int)irop_get_imm64_ex(ir, o1)))
      *pc = irop_get_imm32(d);
    return;
  case TCCIR_OP_SWITCH_TABLE:
  {
    TCCIRSwitchTable *t = &ir->switch_tables[irop_get_imm64_ex(ir, o2)];
    uint32_t x = (uint32_t)xv_val(o1).v;
    *pc = x < (uint32_t)t->num_entries ? t->targets[x] : t->default_target;
    return;
  }
  case TCCIR_OP_SWITCH_LOAD:
  {
    TCCIRSwitchValueTable *t = &ir->switch_value_tables[irop_get_imm64_ex(ir, o2)];
    uint32_t x = (uint32_t)xv_val(o1).v;
    xv_set(d, xv_val(x < (uint32_t)t->num_entries ? t->values[x] : t->default_val), 1);
    return;
  }
  case TCCIR_OP_FUNCPARAMVAL:
  {
    uint32_t enc = (uint32_t)irop_get_imm64_ex(ir, o2);
    if (*npend == *pcap)
      *pend = tcc_realloc(*pend, (*pcap = *pcap * 2 + 16) * sizeof **pend);
    XPend *p = &(*pend)[(*npend)++];
    p->call = TCCIR_DECODE_CALL_ID(enc);
    p->idx = TCCIR_DECODE_PARAM_IDX(enc);
    p->epoch = X.epoch;
    p->op = o1;
    return;
  }
  case TCCIR_OP_FUNCCALLVOID: case TCCIR_OP_FUNCCALLVAL:
    xv_call(q, *pend, npend);
    return;
  case TCCIR_OP_LOAD: case TCCIR_OP_ASSIGN: case TCCIR_OP_STORE:
    a = xv_val(o1);
    /* a narrow LOAD from a register extends as the source's type says */
    if (q->op == TCCIR_OP_LOAD && !irop_is_immediate(o1))
      a = xv_extend(a, o1);
    if (!irop_is_64bit(o1) && !(irop_is_immediate(o1) && d64))
      a.v = (uint32_t)a.v;
    if (q->op == TCCIR_OP_STORE)
    {
      if (!d.is_lval && irop_get_tag(d) == IROP_TAG_VREG)
        xv_set(d, a, 1);
      else
        xv_set(d, a, irop_is_64bit(o1) || irop_is_immediate(o1));
    }
    else
      xv_set(d, a, 1);
    return;
  case TCCIR_OP_LEA:
    if (X.phys)
    {
      int k = machine_op_from_ir(ir, &o1).kind;
      xv_set(d, k == MACH_OP_SPILL ? xv_phys_val(o1) : xv_phys_addr(o1), 1);
      return;
    }
    if (irop_get_tag(o1) == IROP_TAG_VREG && irop_get_vreg(o1) >= 0 &&
        TCCIR_DECODE_VREG_TYPE(irop_get_vreg(o1)) == TCCIR_VREG_TYPE_TEMP)
      o1.is_lval = 1; /* a temporary has no address of its own: it holds one */
    xv_set(d, xv_addr(o1), 1);
    return;
  case TCCIR_OP_LOAD_INDEXED: case TCCIR_OP_STORE_INDEXED:
  {
    int ld = q->op == TCCIR_OP_LOAD_INDEXED;
    int sh = irop_is_immediate(o4) ? (int)irop_get_imm64_ex(ir, o4) : 2;
    a = xv_val(ld ? o1 : d);
    b = xv_val(o2);
    if (X.status != XV_OK)
      return;
    if (!a.obj && !a.org && b.obj)
      a.obj = b.obj;
    a.v = (uint32_t)(a.v + ((uint32_t)b.v << (sh & 31)));
    if (ld)
      xv_set(d, xv_load(a, d), 1);
    else
    {
      int n = xv_bytes(o1);
      b = xv_val(o1);
      if (!n)
        xv_stop(XV_UNSUP, "aggregate store");
      else if (X.status == XV_OK)
        xv_write(a, n, b);
    }
    return;
  }
  case TCCIR_OP_LOAD_POSTINC: case TCCIR_OP_STORE_POSTINC:
  {
    int ld = q->op == TCCIR_OP_LOAD_POSTINC, mem;
    IROperand po = ld ? o1 : d, off = ir->iroperand_pool[q->operand_base + 3];
    int vr = irop_get_vreg(po);
    if (vr < 0)
    {
      xv_stop(XV_UNSUP, "post-increment");
      return;
    }
    if (X.phys)
    {
      po.is_lval = 0;
      a = xv_phys_val(po);
    }
    else
    {
      XVal *p = xv_reg(vr, &mem);
      if (mem)
      {
        xv_stop(XV_UNSUP, "post-increment");
        return;
      }
      a = *p;
    }
    b = ld ? xv_load(a, d) : xv_val(o1);
    if (X.status != XV_OK)
      return;
    if (!ld)
      xv_write(a, xv_bytes(o1), b);
    a.v = (uint32_t)(a.v + irop_get_imm64_ex(ir, off));
    if (X.phys)
      xv_phys_set(po, a, 0);
    else
      *xv_reg(vr, &mem) = a;
    if (ld)
      xv_set(d, b, 1);
    return;
  }
  case TCCIR_OP_BLOCK_COPY:
  {
    XVal m[3];
    int fl;
    m[0] = xv_addr(d);
    m[1] = xv_addr(o1);
    m[2] = (XVal){(uint64_t)irop_get_imm64_ex(ir, o2)};
    if (X.status == XV_OK)
      xv_helper("memmove", m, 3, &r, &fl);
    return;
  }
  case TCCIR_OP_CMP: case TCCIR_OP_FCMP: case TCCIR_OP_TEST_ZERO:
    bs = q->op == TCCIR_OP_CMP ? tcc_ir_barrel_shift_at(ir, q) : 0;
    X.fl1 = xv_val_w(o1, is64).v;
    X.fl2 = q->op == TCCIR_OP_TEST_ZERO ? 0 : xv_val_w(o2, is64).v;
    if (bs)
      X.fl2 = xv_barrel((uint32_t)X.fl2, bs);
    X.flq = is64 ? 64 : 32;
    X.flfp = q->op == TCCIR_OP_FCMP ? (irop_get_btype(o1) == IROP_BTYPE_FLOAT64 ? 2 : 1) : 0;
    return;
  case TCCIR_OP_SETIF:
    r.v = xv_cond((int)irop_get_imm64_ex(ir, o1));
    xv_set(d, r, 1);
    return;
  case TCCIR_OP_SELECT:
    r = xv_val_w(xv_cond((int)irop_get_imm64_ex(ir, o4)) ? o1 : o2, d64);
    xv_set(d, r, 1);
    return;
  default:
    break;
  }

  /* arithmetic: everything below is dest = f(src1, src2[, src4]) */
  a = xv_val_w(o1, is64);
  b = xv_val_w(o2, is64);
  if (X.status != XV_OK)
    return;
  if (!is64 && (bs = tcc_ir_barrel_shift_at(ir, q)))
  {
    b.v = xv_barrel((uint32_t)b.v, bs);
    b.obj = 0;
  }
  /* Signed overflow is UB at both widths: a pass may assume x + 7 > x for a long long too (cmp_offset_fold
   * does), so a wrapping 64-bit input must stop the run, not blame the pass. */
  int bt = irop_get_btype(d);
  int nsw = X.ref && !TCC_OPT(tcc_state, opt_wrapv) && (bt == IROP_BTYPE_INT32 || bt == IROP_BTYPE_INT64) &&
            irop_get_btype(o1) == bt && irop_get_btype(o2) == bt && !d.is_unsigned &&
            !o1.is_unsigned && !o2.is_unsigned && !a.obj && !b.obj;
  int ovf64 = 0;
  int64_t sa = is64 ? (int64_t)a.v : (int32_t)a.v, sb = is64 ? (int64_t)b.v : (int32_t)b.v, wide = 0, w64;
  uint32_t ua = (uint32_t)a.v, ub = (uint32_t)b.v;
  int fd = irop_get_btype(d) == IROP_BTYPE_FLOAT64;
  switch (q->op)
  {
  case TCCIR_OP_ADD:
    r.v = a.v + b.v;
    wide = is64 ? 0 : sa + sb;
    ovf64 = is64 && __builtin_add_overflow(sa, sb, &w64);
    r.obj = a.obj ? a.obj : b.obj;
    r.org = a.org ? a.org : b.org;
    break;
  case TCCIR_OP_SUB:
    r.v = a.v - b.v;
    wide = is64 ? 0 : sa - sb;
    ovf64 = is64 && __builtin_sub_overflow(sa, sb, &w64);
    r.obj = a.obj && b.obj ? 0 : a.obj;
    r.org = a.org;
    break;
  case TCCIR_OP_MUL:
    r.v = a.v * b.v;
    wide = is64 ? 0 : sa * sb;
    ovf64 = is64 && __builtin_mul_overflow(sa, sb, &w64);
    break;
  case TCCIR_OP_MLA:
    if (d64)
    {
      xv_stop(XV_UNSUP, "64-bit mla");
      return;
    }
    b = xv_val(o4);
    r.v = ua * ub + b.v;
    r.obj = b.obj;
    r.org = b.org;
    nsw = 0;
    break;
  case TCCIR_OP_UMULL: r.v = (uint64_t)ua * ub; break;
  case TCCIR_OP_SMULL: r.v = (uint64_t)((int64_t)(int32_t)ua * (int32_t)ub); break;
  case TCCIR_OP_UMAAL:
  {
    uint64_t c = xv_val(o4).v;
    r.v = (uint64_t)ua * ub + (uint32_t)c + (c >> 32);
    break;
  }
  case TCCIR_OP_SMULBB: case TCCIR_OP_SMULBT: case TCCIR_OP_SMULTB: case TCCIR_OP_SMULTT:
  case TCCIR_OP_SMLABB: case TCCIR_OP_SMLABT: case TCCIR_OP_SMLATB: case TCCIR_OP_SMLATT:
  {
    int acc = q->op >= TCCIR_OP_SMLABB, k = q->op - (acc ? TCCIR_OP_SMLABB : TCCIR_OP_SMULBB);
    r.v = (uint32_t)((int16_t)(k & 2 ? ua >> 16 : ua) * (int16_t)(k & 1 ? ub >> 16 : ub));
    if (acc)
      r.v += xv_val(o4).v;
    nsw = 0;
    break;
  }
  case TCCIR_OP_DIV: case TCCIR_OP_PDIV: case TCCIR_OP_IMOD:
    if (!sb || (sb == -1 && sa == (is64 ? INT64_MIN : INT32_MIN)))
    {
      xv_stop(X.ref ? XV_UB : XV_UNSUP, "division");
      return;
    }
    r.v = (uint64_t)(q->op == TCCIR_OP_IMOD ? sa % sb : sa / sb);
    break;
  case TCCIR_OP_UDIV: case TCCIR_OP_UMOD:
    if (!b.v)
    {
      xv_stop(X.ref ? XV_UB : XV_UNSUP, "division");
      return;
    }
    r.v = q->op == TCCIR_OP_UMOD ? a.v % b.v : a.v / b.v;
    break;
  case TCCIR_OP_AND:
    r.v = a.v & b.v;
    r.obj = a.obj ? a.obj : b.obj;
    break;
  case TCCIR_OP_OR: r.v = a.v | b.v; r.obj = a.obj ? a.obj : b.obj; break;
  case TCCIR_OP_XOR: r.v = a.v ^ b.v; break;
  case TCCIR_OP_SHL: case TCCIR_OP_SHR: case TCCIR_OP_SAR: case TCCIR_OP_ROR:
  {
    int w = is64 && (d64 || irop_is_64bit(o1)) ? 64 : 32;
    if (ub >= (uint32_t)w)
    {
      xv_stop(X.ref ? XV_UB : XV_UNSUP, "shift");
      return;
    }
    if (w == 32)
      r.v = q->op == TCCIR_OP_SHL   ? ua << ub
            : q->op == TCCIR_OP_SHR ? ua >> ub
            : q->op == TCCIR_OP_SAR ? (uint32_t)((int32_t)ua >> ub)
                                    : xv_barrel(ua, 4 << 5 | ub);
    else
      r.v = q->op == TCCIR_OP_SHL ? a.v << ub : q->op == TCCIR_OP_SHR ? a.v >> ub : (uint64_t)((int64_t)a.v >> ub);
    nsw = 0;
    break;
  }
  case TCCIR_OP_UBFX: case TCCIR_OP_SBFX:
  {
    uint32_t e = ub, lsb = e & 31, w = e >> 5 & 31, x = ua;
    if (!w)
      w = 8;
    if (irop_is_64bit(o1) && (e & 0x1000))
      x = (uint32_t)(a.v >> 32);
    x >>= lsb;
    r.v = w >= 32 ? x : x & ((1u << w) - 1);
    if (q->op == TCCIR_OP_SBFX && (r.v >> (w - 1) & 1))
      r.v = (uint32_t)(r.v | ~((1u << w) - 1));
    break;
  }
  case TCCIR_OP_BFI:
  {
    uint32_t p = tcc_ir_bfi_params_at(ir, q), lsb = p & 0xff, w = p >> 8;
    uint32_t m = (w >= 32 ? ~0u : (1u << w) - 1) << lsb;
    r.v = (ua & ~m) | ((ub << lsb) & m);
    break;
  }
  case TCCIR_OP_ZEXT:
    r = a;
    if (irop_get_btype(o1) == IROP_BTYPE_INT8)
      r.v = (uint8_t)a.v;
    else if (irop_get_btype(o1) == IROP_BTYPE_INT16)
      r.v = (uint16_t)a.v;
    else if (!irop_is_64bit(o1))
      r.v = ua;
    break;
  case TCCIR_OP_PACK64: r.v = (uint64_t)ub << 32 | ua; break;
  case TCCIR_OP_BOOL_OR: r.v = a.v || b.v; break;
  case TCCIR_OP_BOOL_AND: r.v = a.v && b.v; break;
  case TCCIR_OP_CLZ: r.v = ua ? __builtin_clz(ua) : 32; break;
  case TCCIR_OP_RBIT:
    for (int i = 0; i < 32; i++)
      r.v |= (uint64_t)(ua >> i & 1) << (31 - i);
    break;
  case TCCIR_OP_REV: r.v = __builtin_bswap32(ua); break;
  case TCCIR_OP_REV16: r.v = (ua >> 8 & 0x00ff00ffu) | (ua << 8 & 0xff00ff00u); break;
  case TCCIR_OP_REV64: r.v = __builtin_bswap64(a.v); break;
  case TCCIR_OP_FADD: case TCCIR_OP_FSUB: case TCCIR_OP_FMUL: case TCCIR_OP_FDIV:
    r.v = xv_fp_arith(q->op == TCCIR_OP_FADD ? '+' : q->op == TCCIR_OP_FSUB ? '-' : q->op == TCCIR_OP_FMUL ? '*' : '/',
                      xv_fp(a.v, fd), xv_fp(b.v, fd), fd);
    break;
  case TCCIR_OP_FNEG: r.v = a.v ^ (fd ? 1ull << 63 : 1ull << 31); break;
  case TCCIR_OP_FMIN: r.v = xv_fp_bits(fmin(xv_fp(a.v, fd), xv_fp(b.v, fd)), fd); break;
  case TCCIR_OP_FMAX: r.v = xv_fp_bits(fmax(xv_fp(a.v, fd), xv_fp(b.v, fd)), fd); break;
  case TCCIR_OP_FMA: case TCCIR_OP_FMS: case TCCIR_OP_FNMS:
    xv_stop(XV_UNSUP, "contraction"); /* rounds differently by permission */
    return;
  case TCCIR_OP_CVT_FTOF: r.v = xv_fp_bits(xv_fp(a.v, irop_get_btype(o1) == IROP_BTYPE_FLOAT64), fd); break;
  case TCCIR_OP_CVT_ITOF:
    if (irop_is_64bit(o1))
      r.v = o1.is_unsigned ? xv_fp_bits(fd ? (double)a.v : (float)a.v, fd)
                           : xv_fp_bits(fd ? (double)(int64_t)a.v : (float)(int64_t)a.v, fd);
    else
      r.v = o1.is_unsigned ? xv_fp_bits(fd ? (double)ua : (float)ua, fd)
                           : xv_fp_bits(fd ? (double)(int32_t)ua : (float)(int32_t)ua, fd);
    break;
  case TCCIR_OP_CVT_FTOI:
    r.v = xv_fp_to_int(xv_fp(a.v, irop_get_btype(o1) == IROP_BTYPE_FLOAT64), d64, d.is_unsigned);
    break;
  default:
    xv_stop(XV_UNSUP, tcc_ir_get_op_name(q->op));
    return;
  }
  if (nsw && (bt == IROP_BTYPE_INT64 ? ovf64 : wide != (int32_t)wide))
  {
    xv_stop(XV_UB, "signed overflow");
    return;
  }
  if (!is64)
    r.v = (uint32_t)r.v;
  xv_set(d, r, 1);
}

static XVal xv_unwritten(int var)
{
  return (XVal){(uint64_t)xv_junk(var + 5000) << 32 | xv_junk(var + 6000), .undef = 1};
}

/* [a, end) is as it was before anything was written there; a line that nothing has touched is. */
static void xv_renew(uint32_t a, uint32_t end)
{
  while (a < end)
  {
    uint32_t next = (a | 63) + 1 < end ? (a | 63) + 1 : end;
    XLine *l = xv_line_at(a);
    for (; l && a < next; a++)
    {
      l->have &= ~(1ull << (a & 63));
      l->fp &= ~(1ull << (a & 63));
      l->b[a & 63] = xv_junk(a) & 0xff;
      l->obj[a >> 2 & 15] = 0;
      l->org[a >> 2 & 15] = 0;
    }
    a = next;
  }
}

/* An object of a block is a new one each time the block is entered (C11 6.2.4p6). */
static void xv_enter_blocks(int from, int to)
{
  for (int i = 0; i < X.nvsc && i < X.nvar; i++)
  {
    int s = X.vsc[2 * i], end = X.vsc[2 * i + 1];
    if (to < s || to >= end || (from >= s && from < end))
      continue;
    X.var[i] = xv_unwritten(i);
    if (X.vmem[i])
      xv_renew(XV_HOME_AT(i), XV_HOME_AT(i) + 64);
  }
  for (int i = 0; i < X.nfobj; i++)
  {
    int *o = &X.fobj[4 * i];
    if (o[2] < 0 || to < o[2] || to >= o[3] || (from >= o[2] && from < o[3]))
      continue;
    xv_renew(XV_FRAME_AT + o[0], XV_FRAME_AT + o[0] + o[1]);
  }
}

static int xv_run(TCCIRState *ir, XInput *in, int ref, uint32_t fill)
{
  IRCFG *cfg = X.ssa ? X.ssa->cfg : NULL;
  XPend *pend = NULL;
  int npend = 0, pcap = 0, steps = 0, pc = 0, blk = cfg ? cfg->instr_to_block[0] : 0;
  int from = blk, nempty = 0, live = 0;
  int *empty = cfg ? tcc_malloc(sizeof *empty * cfg->num_blocks) : NULL;
  int limit = ref ? XV_STEPS : in->steps * 4 + 2000;
  X.ir = ir;
  X.ref = ref;
  X.trace = xv_trace() >= 0 && in == &X.in[xv_trace()];
  if (X.trace)
    fprintf(stderr, "irexec: run of input %d\n", xv_trace());
  X.seed = in->seed;
  X.fill = fill;
  X.epoch = 1;
  X.at = -1;
  X.cur = in;
  X.status = XV_OK;
  X.why = "";
  X.nev = 0;
  if (ref)
    in->npure = in->seen.n = 0;
  X.hpub = X.hstat = X.hsret = 0;
  for (int i = 0; i < X.ng; i++)
  {
    X.g[i].epoch = 1;
    X.g[i].h = 0;
  }
  X.flq = -1;
  X.flfp = 0;
  if (X.l)
    memset(X.l, 0, X.lcap * sizeof *X.l);
  X.nl = 0;
  X.t = NULL;
  X.nt = 0;
  X.vmem = X.pmem = NULL;
  X.var = X.par = NULL;
  if (!xv_classify(ir))
    xv_stop(XV_UNSUP, X.msg);
  X.var = tcc_mallocz((X.nvar + 1) * sizeof *X.var);
  X.par = tcc_mallocz((X.npar + 1) * sizeof *X.par);
  for (int i = 0; i < X.nvar; i++)
    X.var[i] = xv_unwritten(i);
  for (int i = 0; i < X.npar; i++)
  {
    IRLiveInterval *li = &ir->parameters_live_intervals[i];
    uint32_t at = li->incoming_stack ? XV_ARGS + li->original_offset : XV_REGS + i * 8;
    int cls = i < X.npcls ? X.pcls[i] : 0, wide = cls == 1 || cls == 2;
    X.par[i].v = xv_input_word(at);
    X.par[i].org = wide ? 0 : at;
    if (wide)
      X.par[i].v |= (uint64_t)xv_input_word(at + 4) << 32;
    /* the caller extends a narrow argument, but a narrow complex one fills its word with two parts */
    if (cls == 3)
      X.par[i].v &= 1;
    else if (cls >= 4 && !li->is_complex)
    {
      uint32_t w = (uint32_t)X.par[i].v;
      X.par[i].v = cls & 2 ? (cls & 1 ? (uint16_t)w : (uint32_t)(int16_t)w) : (cls & 1 ? (uint8_t)w : (uint32_t)(int8_t)w);
    }
    if (cls == 2)
      X.par[i].v = xv_fp_bits((double)(int32_t)xv_input_word(at) / 4, 1);
    if (X.trace)
      fprintf(stderr, "  P%d at 0x%x: 0x%llx class %d\n", i, at, (long long)X.par[i].v, cls);
    if (X.pmem[i] && !li->incoming_stack)
      xv_write(xv_home(TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_PARAM, i)),
               wide ? 8 : cls == 3 ? 1 : cls < 4 ? 4 : cls & 2 ? 2 : 1, X.par[i]);
    else if (li->incoming_stack && (cls == 2 || X.phys))
      xv_write((XVal){at}, wide ? 8 : 4, X.par[i]);
  }
  if (X.phys)
  {
    uint8_t *used = tcc_mallocz(X.npar + 1);
    xv_clobber(0xffff, ~0u);
    for (int i = 0; i < ir->next_instruction_index; i++)
      for (int s = 0; s < 4; s++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        if (q->op == TCCIR_OP_NOP ||
            !(s == 0 ? irop_config[q->op].has_dest : s == 1 ? irop_config[q->op].has_src1
                                                   : s == 2 ? irop_config[q->op].has_src2
                                                            : ir_op_props[q->op] & IROP_A_SLOT3))
          continue;
        IROperand op = s == 3 ? ir->iroperand_pool[q->operand_base + 3] : tcc_ir_op_get_slot(ir, q, s);
        int v = irop_get_vreg(op);
        if (v >= 0 && TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_PARAM && TCCIR_DECODE_VREG_POSITION(v) < X.npar &&
            (s || op.is_lval))
          used[TCCIR_DECODE_VREG_POSITION(v)] = 1;
      }
    for (int k = 0; k < 2; k++) /* one that is never read may share its register */
      for (int i = 0; i < X.npar; i++)
        if (used[i] == k)
          xv_phys_param(i, X.par[i], i < X.npcls && (X.pcls[i] == 1 || X.pcls[i] == 2),
                        ir->parameters_live_intervals[i].incoming_stack);
    tcc_free(used);
  }
  while (X.status == XV_OK)
  {
    if (pc >= ir->next_instruction_index || pc < 0)
    {
      if (pc != ir->next_instruction_index)
      {
        snprintf(X.msg, sizeof X.msg, "jumps to %d, outside the function", pc);
        xv_stop(XV_DIFF, X.msg);
      }
      else
        xv_ret(NULL);
      break;
    }
    if (++steps > limit)
    {
      snprintf(X.msg, sizeof X.msg, "still running after %d steps; the program takes %d", steps, in->steps);
      xv_stop(ref ? XV_TIMEOUT : XV_DIFF, X.msg);
      break;
    }
    if (X.front)
      xv_enter_blocks(X.at, pc);
    X.at = pc;
    int next = pc + 1;
    live |= ir->compact_instructions[pc].op != TCCIR_OP_NOP;
    X.wrote = 0;
    xv_step(&ir->compact_instructions[pc], &pend, &npend, &pcap, &next);
    if (X.phys && X.status == XV_OK)
      xv_phys_after(&ir->compact_instructions[pc]);
    if (cfg && X.status == XV_OK && next >= 0 && next < ir->next_instruction_index)
    {
      int to = cfg->instr_to_block[next];
      if (to != blk || (next != pc + 1 && next == cfg->blocks[to].start_idx))
      {
        if (live)
          from = blk, nempty = 0;
        else if (nempty < cfg->num_blocks) /* more is a loop of empty blocks */
          empty[nempty++] = blk;
        live = 0;
        xv_phis(from, empty, nempty, to);
        blk = to;
        if (X.ssa->block_phis[to])
          live = 1;
      }
    }
    pc = next;
  }
  if (X.status == -1)
  {
    X.status = XV_OK;
    if (!ref && X.nev < in->nev)
    {
      snprintf(X.msg, sizeof X.msg, "stops after %d events, the program has %d", X.nev, in->nev);
      xv_stop(XV_DIFF, X.msg);
    }
  }
  if (X.trace && X.status != XV_OK)
    fprintf(stderr, "  stops at %d: %s\n", X.at, X.why);
  if (ref)
    in->steps = steps;
  tcc_free(pend);
  tcc_free(empty);
  tcc_free(X.t);
  tcc_free(X.var);
  tcc_free(X.par);
  tcc_free(X.vmem);
  tcc_free(X.pmem);
  return X.status;
}

/* ------------------------------------------------------------------ driver */

static uint64_t xv_hash_ir(TCCIRState *ir)
{
  uint64_t h = ir->next_instruction_index + (X.ssa ? 1u << 30 : 0);
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP)
    {
      h = h * 1099511628211ull + 1;
      continue;
    }
    h = h * 1099511628211ull + q->op * 8 + q->unreachable;
    h = h * 31 + tcc_ir_barrel_shift_at(ir, q) + 256 * tcc_ir_bfi_params_at(ir, q);
    for (int s = 0; s < 4; s++)
    {
      if (s == 0 && !irop_config[q->op].has_dest)
        continue;
      if (s == 1 && !irop_config[q->op].has_src1)
        continue;
      if (s == 2 && !irop_config[q->op].has_src2)
        continue;
      int post = q->op == TCCIR_OP_LOAD_POSTINC || q->op == TCCIR_OP_STORE_POSTINC;
      if (s == 3 && !(ir_op_props[q->op] & IROP_A_SLOT3) && !post)
        continue;
      IROperand op = s == 3 ? ir->iroperand_pool[q->operand_base + 3] : tcc_ir_op_get_slot(ir, q, s);
      h = (h ^ (uint32_t)op.vr) * 1099511628211ull;
      h = (h ^ (uint32_t)op.u.imm32) * 1099511628211ull + op.is_unsigned + 2 * op.is_param;
    }
  }
  if (X.ssa)
    for (int b = 0; b < X.ssa->cfg->num_blocks; b++)
      for (IRPhiNode *p = X.ssa->block_phis[b]; p; p = p->next)
        for (int k = 0; k < p->num_operands; k++)
          h = (h ^ (uint32_t)p->operands[k].vreg) * 1099511628211ull + p->dest_vreg + 3 * p->operands[k].pred_block;
  for (int t = 0; t < ir->num_switch_tables; t++)
    for (int j = 0; j < ir->switch_tables[t].num_entries; j++)
      h = (h ^ (uint32_t)ir->switch_tables[t].targets[j]) * 1099511628211ull;
  return h;
}

static void xv_drop(void)
{
  for (int i = 0; i < X.nin; i++)
  {
    tcc_free(X.in[i].ev);
    tcc_free(X.in[i].pure);
    tcc_free(X.in[i].seen.b);
  }
  tcc_free(X.in);
  tcc_free(X.fobj);
  tcc_free(X.pcls);
  tcc_free(X.vsize);
  tcc_free(X.now.b);
  X.now = (XBytes){0};
  if (X.lcap > 4096) /* each run clears it */
  {
    tcc_free(X.l);
    X.l = NULL;
    X.lcap = 0;
  }
  X.pcls = X.vsize = NULL;
  X.in = NULL;
  X.fobj = NULL;
  X.nin = X.on = X.front = X.paused = X.phys = 0;
  X.ssa = NULL;
}

/* The frontend ends a block or an inlined body, the instructions from START on, that declared the variables from FIRST_VAR
 * on.  What an inner block said stands.  The value of a statement expression or an inlined body may be read from one of them
 * afterwards: by name, which xv_dead_object() lets pass. */
void tcc_ir_exec_var_scope(TCCIRState *ir, int first_var, int start)
{
  if (xv_inputs() <= 0)
    return;
  if (X.vscir != ir)
    X.nvsc = 0;
  X.vscir = ir;
  int n = ir->next_local_variable;
  if (n > X.vsccap)
    X.vsc = tcc_realloc(X.vsc, (X.vsccap = n * 2 + 16) * 2 * sizeof *X.vsc);
  for (; X.nvsc < n; X.nvsc++)
    X.vsc[2 * X.nvsc] = X.vsc[2 * X.nvsc + 1] = 0;
  for (int i = first_var; i < n; i++)
    if (!X.vsc[2 * i + 1])
    {
      X.vsc[2 * i] = start;
      X.vsc[2 * i + 1] = ir->next_instruction_index;
    }
}

/* tcc_ir_frame_scope_insert, until the reference has run */
void tcc_ir_exec_scope_insert(TCCIRState *ir, int before_idx)
{
  for (int i = 0; X.vscir == ir && !X.on && i < X.nvsc; i++)
  {
    X.vsc[2 * i] += X.vsc[2 * i] > before_idx;
    X.vsc[2 * i + 1] += X.vsc[2 * i + 1] >= before_idx && X.vsc[2 * i + 1] > 0;
  }
}

/* The frontend is done with the function: what the IR does now is the reference. */
void tcc_ir_exec_begin(TCCIRState *ir, Sym *sym)
{
  int want = xv_inputs();
  xv_drop();
  if (want <= 0 || PTR_SIZE != 4 || tcc_state->nb_errors || ir->naked || ir->has_static_chain || ir->is_variadic)
    return;
  if (xv_only() && strcmp(xv_only(), get_tok_str(sym->v, NULL)))
    return;
  X.s_funcs++;
  X.ir = ir;
  X.sym = sym;
  X.nsecs = X.dead = X.nalias = X.ng = X.no = X.nf = X.usable = X.frozen = 0;
  X.gnext = XV_GLOBALS + 64;
  X.fnext = 1;
  int bt = sym->type.ref->type.t & VT_BTYPE;
  X.ret_bytes = bt == VT_BYTE || bt == VT_BOOL ? 1 : bt == VT_SHORT ? 2 : bt == VT_LLONG || bt == VT_DOUBLE || bt == VT_LDOUBLE ? 8 : 4;
  X.nfobj = ir->frame_obj_count;
  X.fobj = tcc_malloc((X.nfobj + 1) * 4 * sizeof *X.fobj);
  for (int i = 0; i < X.nfobj; i++)
  {
    X.fobj[4 * i] = ir->frame_objs[i * FRAME_OBJ_WORDS];
    X.fobj[4 * i + 1] = ir->frame_objs[i * FRAME_OBJ_WORDS + 2];
    X.fobj[4 * i + 2] = ir->frame_objs[i * FRAME_OBJ_WORDS + 4] - 1;
    X.fobj[4 * i + 3] = (ir->frame_objs[i * FRAME_OBJ_WORDS + 3] >> 4) - 1;
  }
  X.sret = bt == VT_STRUCT;
  X.npcls = ir->next_parameter;
  X.pcls = tcc_mallocz(X.npcls + 1);
  for (int i = 0; i < X.npcls; i++)
  {
    IRLiveInterval *li = &ir->parameters_live_intervals[i];
    X.pcls[i] = li->is_double ? 2 : li->is_llong ? 1 : 0;
  }
  {
    int pos = X.sret, total = pos, narrow = 0;
    for (int k = 0; k < 2; k++)
    {
      if (k)
        pos = X.sret && total == ir->next_parameter ? 1 : 0;
      for (Sym *p = sym->type.ref->next; p; p = p->next)
      {
        int t = p->type.t & VT_BTYPE, al, n = t == VT_STRUCT ? (type_size(&p->type, &al) + 3) / 4 : 1, c = 0;
        if (t == VT_BOOL)
          c = 3;
        else if (t == VT_BYTE || t == VT_SHORT)
          c = 4 | (t == VT_SHORT ? 2 : 0) | ((p->type.t & VT_UNSIGNED) != 0);
        if (!k)
          total += n, narrow |= c;
        else if (c && pos < X.npcls)
          X.pcls[pos] = c;
        pos += n;
      }
      if (!k && narrow && total != ir->next_parameter && total - 1 != ir->next_parameter)
      {
        X.s_unsup++; /* which register holds which narrow parameter is not clear */
        return;
      }
    }
  }
  X.nvsize = ir->next_local_variable;
  X.vsize = tcc_mallocz(X.nvsize + 1);
  for (int i = 0; i < ir->next_instruction_index; i++)
    for (int s = 0; s < 3; s++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if (q->op == TCCIR_OP_NOP || (q->op == TCCIR_OP_LEA && s == 1) ||
          !(s == 0 ? irop_config[q->op].has_dest : s == 1 ? irop_config[q->op].has_src1 : irop_config[q->op].has_src2))
        continue;
      IROperand op = tcc_ir_op_get_slot(ir, q, s);
      int v = irop_get_vreg(op), n;
      if (v < 0 || irop_is_none(op) || TCCIR_DECODE_VREG_TYPE(v) != TCCIR_VREG_TYPE_VAR ||
          TCCIR_DECODE_VREG_POSITION(v) >= X.nvsize)
        continue;
      n = xv_bytes(op);
      uint8_t *w = &X.vsize[TCCIR_DECODE_VREG_POSITION(v)];
      *w = !n ? 8 : n > *w ? n : *w;
    }
  if (loc < -0xf0000)
  {
    X.s_unsup++; /* the frame does not fit in its part of the address space */
    return;
  }
  X.front = 1;
  X.nin = want;
  X.in = tcc_mallocz(want * sizeof *X.in);
  const char *unsup = NULL, *last = "";
  for (int i = 0; i < want && !unsup && !X.dead; i++)
  {
    XInput *in = &X.in[i];
    int st, tries = 0;
    in->seed = xv_seed() * 1000003u + i;
    do
    {
      X.evout = NULL;
      st = xv_run(ir, in, 1, 1);
      in->ev = X.evout;
      in->nev = X.nev;
      if (st != XV_OK)
      {
        tcc_free(in->ev);
        in->ev = NULL;
      }
    } while (st == XV_FORCE && ++tries < XV_RESTARTS);
    in->bad = st != XV_OK;
    last = X.why;
    if (st == XV_UNSUP)
      unsup = X.why;
    X.usable += !in->bad;
  }
  X.frozen = 1;
  /* Pointers found late change what an earlier input means; what depends on uninitialised data says nothing. */
  for (int i = 0; i < want && !unsup && !X.dead; i++)
    for (int k = 0; k < 4 && !X.in[i].bad; k++)
    {
      int st;
      X.evout = NULL;
      if (k == 0)
      {
        tcc_free(X.in[i].ev);
        st = xv_run(ir, &X.in[i], 1, 1);
        X.in[i].ev = X.evout;
        X.in[i].nev = X.nev;
      }
      else
      {
        int steps = X.in[i].steps;
        st = xv_run(ir, &X.in[i], 0, 1 + k);
        X.in[i].steps = steps;
      }
      if (st != XV_OK)
      {
        last = X.why;
        X.in[i].bad = 1;
        X.usable--;
      }
    }
  if (unsup || X.dead)
    X.s_unsup++;
  else if (!X.usable)
    X.s_noinput++;
  if (xv_verbose())
    fprintf(stderr, "irexec: %s: %d of %d inputs usable%s%s\n", get_tok_str(sym->v, NULL), unsup ? 0 : X.usable, want,
            unsup ? "; unsupported: " : X.usable ? "" : "; last: ", unsup ? unsup : X.usable ? "" : last);
  X.front = 0;
  X.on = !unsup && !X.dead && X.usable > 0;
  if (X.on && xv_dump())
  {
    printf("=== irexec: %s as the frontend wrote it ===\n", get_tok_str(sym->v, NULL));
    tcc_ir_show(ir);
  }
  X.last = xv_hash_ir(ir);
}

/* Between renaming and phi resolution the IR is read with SSA's phis. */
void tcc_ir_exec_ssa(struct IRSSAState *ssa)
{
  X.ssa = ssa;
}

/* The IR after PASS, against the reference. */
void tcc_ir_exec_check(TCCIRState *ir, const char *pass)
{
  if (!X.on || ir != X.ir || (X.paused && !X.phys) || !strcmp(pass, "ssa_promote"))
    return;
  uint64_t h = xv_hash_ir(ir);
  if (h == X.last && !X.phys)
    return;
  X.last = h;
  X.s_checks++;
  for (int i = 0; i < X.nin; i++)
  {
    if (X.in[i].bad)
      continue;
    int st = xv_run(ir, &X.in[i], 0, 1);
    if (st == XV_OK)
      continue;
    X.on = 0;
    if (st == XV_DIFF)
    {
      X.s_diffs++;
      fprintf(stderr, "irexec: %s:%s: after %s: input %d%s: %s (at %d)\n", tcc_state->current_filename,
              get_tok_str(X.sym->v, NULL), pass, i, X.in[i].seed % 4 == 3 && X.nf > 1 ? " [pointers may be equal]" : "", X.why,
              X.at);
      if (xv_dump())
      {
        fflush(stdout);
        printf("=== irexec: %s after %s ===\n", get_tok_str(X.sym->v, NULL), pass);
        tcc_ir_dump_set_show_physical_regs(X.phys);
        tcc_ir_show(ir);
        tcc_ir_dump_set_show_physical_regs(0);
        fflush(stdout);
      }
    }
    else if (xv_verbose())
      fprintf(stderr, "irexec: %s: stopped after %s: %s\n", get_tok_str(X.sym->v, NULL), pass, X.why);
    return;
  }
}

/* The allocator begins: names no longer say what a read sees, registers do not yet. */
void tcc_ir_exec_pause(void)
{
  X.paused = 1;
}

/* Registers and slots are assigned: the IR as the emitters will read it. */
void tcc_ir_exec_regs(TCCIRState *ir, const char *after)
{
  if (!X.on || ir != X.ir || !xv_regs())
    return;
  X.phys = 1;
  tcc_ir_exec_check(ir, after);
  X.phys = 0;
}

/* The function is emitted. */
void tcc_ir_exec_end(void)
{
  if (!xv_inputs())
    return;
  if (xv_verbose())
    fprintf(stderr, "irexec: total: %d functions, %d unsupported, %d without a usable input, %d checks, %d differences\n",
            X.s_funcs, X.s_unsup, X.s_noinput, X.s_checks, X.s_diffs);
  xv_drop();
  X.nvsc = 0;
  X.vscir = NULL;
}

#endif
