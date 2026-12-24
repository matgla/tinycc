/*
 *  TCC IR - textual IR: a function's IR written as C, and read back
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

/* TCC_IR_SAVE=dir writes the IR the frontend made of each function, as the
 * passes get it, to dir/<function>.c: C declarations of what it names, then
 * the function with __attribute__((tcc_ir)) and the IR as its body.  Such a
 * file compiles like C: the body is read instead of parsed, and the passes,
 * the checks (TCC_IR_EXEC, TCC_IR_VERIFY) and the code generator run on it.
 * A reproducer can be IR then, with no C program around it.
 *
 * The body is C tokens, one instruction per `;`:
 *
 *   ADD T3:i32, V0:i32, 1;              dest, src1, src2 as irop_config has them
 *   JUMPIF 7, cond(lt);                 a plain i32 immediate is a number
 *   STORE *stack(-20):i32, T3:i32;      `*` an lvalue: the memory at the address
 *   PARAM arg(0, 1), sym(g):i32;        call 0, argument 1; sym(g) is &g
 *
 * and directives that start with `.` for what the instructions do not say
 * (frame objects, vreg facts, switch tables, anonymous data).  docs/ir_checks.md
 * says more.  A host debug tool, compiled out with CONFIG_TCC_DEBUG_ENV=0. */

#define USING_GLOBALS
#include "ir.h"

#if defined(CONFIG_TCC_DEBUG) && CONFIG_TCC_DEBUG_ENV

#include <errno.h>
#include <sys/stat.h>

void parse_type(CType *type); /* frontend/gen/expr/indir.c */
extern int loc;

TCC_DBG_ENV_STR(tir_save_dir, "TCC_IR_SAVE")
TCC_DBG_ENV_STR(tir_save_func, "TCC_IR_SAVE_FUNC")

/* ------------------------------------------------------------------------ */
/* Names */

static const char *tir_op_name(int op)
{
  switch (op)
  {
  case TCCIR_OP_FUNCCALLVAL:
    return "CALLVAL";
  case TCCIR_OP_FUNCCALLVOID:
    return "CALLVOID";
  case TCCIR_OP_FUNCPARAMVAL:
    return "PARAM";
  case TCCIR_OP_FUNCPARAMVOID:
    return "PARAMVOID";
  case TCCIR_OP_JUMP:
    return "JUMP";
  case TCCIR_OP_JUMPIF:
    return "JUMPIF";
  case TCCIR_OP_IJUMP:
    return "IJUMP";
  }
  const char *n = tcc_ir_get_op_name((TccIrOp)op);
  return strcmp(n, "UNKNOWN_OP") ? n : NULL;
}

static int tir_op_lookup(const char *s)
{
  for (int op = 0; op < TCCIR_OP_COUNT; op++)
  {
    const char *n = tir_op_name(op);
    if (n && !strcmp(n, s))
      return op;
  }
  return -1;
}

static int tir_slot3(int op)
{
  return op == TCCIR_OP_MLA || op == TCCIR_OP_UMAAL || (op >= TCCIR_OP_SMLABB && op <= TCCIR_OP_SMLATT) ||
         op == TCCIR_OP_SELECT || op == TCCIR_OP_FMA || op == TCCIR_OP_FMS || op == TCCIR_OP_FNMS ||
         op == TCCIR_OP_LOAD_INDEXED || op == TCCIR_OP_STORE_INDEXED;
}

static const struct
{
  int tok;
  const char *name;
} tir_conds[] = {
    {TOK_EQ, "eq"}, {TOK_NE, "ne"}, {TOK_LT, "lt"}, {TOK_GT, "gt"}, {TOK_LE, "le"},
    {TOK_GE, "ge"}, {TOK_ULT, "ult"}, {TOK_UGT, "ugt"}, {TOK_ULE, "ule"}, {TOK_UGE, "uge"},
};

/* btype, signed and unsigned spelling */
static const char *const tir_types[8][2] = {
    {"i32", "u32"}, {"i64", "u64"}, {"f32", NULL}, {"f64", NULL}, {NULL, NULL}, {"fn", NULL}, {"i8", "u8"}, {"i16", "u16"},
};

/* ------------------------------------------------------------------------ */
/* An operand as fields: what the text says */

typedef struct TirOp
{
  int tag, btype, lval, uns, param, cplx, ldbl, aux;
  int32_t vreg;     /* -1: none */
  int zvreg;        /* ... written as vreg type 0 (position zpos), not as irop_set_vreg(-1) */
  uint32_t zpos;
  int64_t val;      /* IMM32/I64 value, F32/F64 bits, stack offset, symref addend */
  Sym *sym;         /* SYMREF */
  uint32_t symflags;
  CType ctype;      /* btype STRUCT */
  uint32_t pin;     /* VREG with no vreg: u.imm32 */
} TirOp;

/* The operand of the fields; pidx is the I64/F64/SYMREF pool index, cidx the
 * ctype pool index of a STRUCT. */
static IROperand tir_build(const TirOp *f, uint32_t pidx, uint32_t cidx)
{
  IROperand op;
  if (f->tag == IROP_TAG_NONE)
    return IROP_NONE;
  memset(&op, 0, sizeof op);
  op.tag = f->tag;
  op.btype = f->btype;
  op.is_lval = f->lval;
  op.is_unsigned = f->uns;
  op.is_param = f->param;
  op.is_complex = f->cplx;
#if !TCC_IR_SMALL_QUAD
  op.ldbl = f->ldbl;
#endif
  op.aux = f->aux;
  if (f->zvreg)
  {
    op.position = f->zpos;
    op.vreg_type = 0;
  }
  else
    irop_set_vreg(&op, f->vreg);
  uint32_t payload;
  switch (f->tag)
  {
  case IROP_TAG_VREG:
    payload = f->pin;
    break;
  case IROP_TAG_IMM32:
  case IROP_TAG_STACKOFF:
  case IROP_TAG_F32:
    payload = (uint32_t)f->val;
    break;
  default:
    payload = pidx;
  }
  if (f->btype == IROP_BTYPE_STRUCT)
  {
    op.u.s.ctype_idx = (uint16_t)cidx;
    op.u.s.aux_data = (int16_t)payload;
  }
  else
    op.u.imm32 = (int32_t)payload;
  return op;
}

static void tir_decode(TCCIRState *ir, IROperand op, TirOp *f, uint32_t *pidx, uint32_t *cidx)
{
  memset(f, 0, sizeof *f);
  *pidx = *cidx = 0;
  f->tag = irop_get_tag(op);
  f->vreg = -1;
  if (f->tag == IROP_TAG_NONE)
    return;
  f->btype = op.btype;
  f->lval = op.is_lval;
  f->uns = op.is_unsigned;
  f->param = op.is_param;
  f->cplx = op.is_complex;
#if !TCC_IR_SMALL_QUAD
  f->ldbl = op.ldbl;
#endif
  f->aux = op.aux;
  f->vreg = irop_get_vreg(op);
  if (op.vreg_type == 0)
  {
    f->zvreg = 1;
    f->zpos = op.position;
  }
  uint32_t payload = (uint32_t)op.u.imm32;
  if (f->btype == IROP_BTYPE_STRUCT)
  {
    payload = (uint32_t)(int32_t)op.u.s.aux_data;
    *cidx = op.u.s.ctype_idx;
    CType *ct = tcc_ir_pool_get_ctype_ptr(ir, *cidx);
    if (ct)
      f->ctype = *ct;
  }
  switch (f->tag)
  {
  case IROP_TAG_VREG:
    f->pin = payload;
    break;
  case IROP_TAG_IMM32:
  case IROP_TAG_STACKOFF:
    f->val = (int32_t)payload;
    break;
  case IROP_TAG_F32:
    f->val = payload;
    break;
  case IROP_TAG_I64:
    *pidx = payload;
    f->val = *tcc_ir_pool_get_i64_ptr(ir, payload);
    break;
  case IROP_TAG_F64:
    *pidx = payload;
    f->val = (int64_t)*tcc_ir_pool_get_f64_ptr(ir, payload);
    break;
  case IROP_TAG_SYMREF:
  {
    *pidx = payload;
    IRPoolSymref *s = tcc_ir_pool_get_symref_ptr(ir, payload);
    if (s)
    {
      f->sym = s->sym;
      f->val = s->addend;
      f->symflags = s->flags;
    }
    break;
  }
  }
}

/* ------------------------------------------------------------------------ */
/* Writing */

typedef struct TirWriter
{
  FILE *out;
  TCCIRState *ir;
  Sym **syms; /* the symbols the IR names, in order */
  int nsyms;
  Sym **structs; /* the struct types the declarations need */
  int nstructs;
  char *emitted;
  int *anon_v; /* the struct types named __tir_sN while the file is written: their own v */
  int unsupported;
} TirWriter;

static int tir_is_anon(Sym *s)
{
  return (s->v & ~SYM_FIELD) >= SYM_FIRST_ANOM;
}

static void tir_sym_name(TirWriter *w, Sym *s, char *buf, int size)
{
  if (!tir_is_anon(s))
  {
    snprintf(buf, size, "%s", get_tok_str(s->v, NULL));
    return;
  }
  for (int i = 0; i < w->nsyms; i++)
    if (w->syms[i] == s)
    {
      snprintf(buf, size, "__tir_anon%d", i);
      return;
    }
  snprintf(buf, size, "__tir_anon?");
}

static void tir_note_sym(TirWriter *w, Sym *s)
{
  if (!s)
    return;
  for (int i = 0; i < w->nsyms; i++)
    if (w->syms[i] == s)
      return;
  w->syms = tcc_realloc(w->syms, sizeof(Sym *) * (w->nsyms + 1));
  w->syms[w->nsyms++] = s;
}

static void tir_vname(int32_t vreg, char *buf, int size)
{
  if (vreg < -1)
  {
    snprintf(buf, size, "vneg(%d)", -vreg - 1);
    return;
  }
  const char c = "?VTP????"[TCCIR_DECODE_VREG_TYPE(vreg) & 7];
  snprintf(buf, size, "%c%d", c, TCCIR_DECODE_VREG_POSITION(vreg));
}

/* Append C's spelling of the type T around the declarator INNER, without
 * extern/static/inline.  A function's, pointer's and array's parts are built
 * here: type_to_str cuts them at its buffers' size and spells a parameter's
 * enum by its name. */
static void tir_declarator(CType *t, const char *inner, CString *out)
{
  CType c = *t;
  c.t &= ~(VT_STORAGE | VT_INLINE);
  const int bt = c.t & VT_BTYPE;
  if ((bt == VT_FUNC || bt == VT_PTR) && c.ref)
  {
    CString d;
    cstr_new(&d);
    if (bt == VT_PTR && !(c.t & (VT_ARRAY | VT_VLA)))
    {
      cstr_printf(&d, "*%s%s%s%s", c.t & VT_CONSTANT ? "const " : "", c.t & VT_VOLATILE ? "volatile " : "",
                  c.t & VT_RODATA_REL ? "__rodata_relative " : "", inner);
    }
    else
    {
      cstr_printf(&d, *inner == '*' ? "(%s)" : "%s", inner);
      if (bt == VT_FUNC)
      {
        CString pb;
        cstr_new(&pb);
        int n = 0;
        cstr_ccat(&d, '(');
        for (Sym *p = sym_first(c.ref); p; p = p->next, n++)
        {
          cstr_reset(&pb);
          tir_declarator(&p->type, "", &pb);
          cstr_ccat(&pb, 0);
          cstr_printf(&d, "%s%s", n ? ", " : "", (char *)pb.data);
        }
        if (c.ref->f.func_type == FUNC_ELLIPSIS)
          cstr_printf(&d, "%s...", n ? ", " : "");
        else if (!n && c.ref->f.func_type != FUNC_OLD)
          cstr_printf(&d, "void");
        cstr_ccat(&d, ')');
        cstr_free(&pb);
      }
      else if (c.ref->c < 0)
        cstr_printf(&d, "[]"); /* a flexible array member */
      else
        cstr_printf(&d, "[%lld]", (long long)c.ref->c);
    }
    cstr_ccat(&d, 0);
    tir_declarator(&c.ref->type, d.data, out);
    cstr_free(&d);
    return;
  }
  if (IS_ENUM(c.t) && !(c.t & VT_BITFIELD))
    c.t &= ~VT_STRUCT_MASK; /* an enum as the integer it is: its name may be a typedef of an anonymous one */
  int size = 1024;
  if (bt == VT_STRUCT && c.ref)
    size += (int)strlen(get_tok_str(c.ref->v & ~SYM_STRUCT, NULL));
  char *base = tcc_malloc(size);
  type_to_str(base, size, &c, NULL);
  cstr_printf(out, "%s%s%s", base, *inner ? " " : "", inner);
  tcc_free(base);
}

/* C's spelling of the declaration of NAME (or of the type alone), into OUT */
static const char *tir_decl_str(CType *t, const char *name, CString *out)
{
  const int c_only = type_to_str_c_only;
  type_to_str_c_only = 1;
  cstr_reset(out);
  tir_declarator(t, name ? name : "", out);
  cstr_ccat(out, 0);
  type_to_str_c_only = c_only;
  return out->data;
}

static int tir_same_op(IROperand a, IROperand b)
{
  return !memcmp(&a, &b, sizeof a);
}

/* kind: 0 plain, 1 a condition, 2 a FUNCPARAMVAL encoding, 3 a FUNCCALL encoding */
static void tir_write_op(TirWriter *w, IROperand op, int kind)
{
  FILE *o = w->out;
  TirOp f;
  uint32_t pidx, cidx;
  char nb[64];
  tir_decode(w->ir, op, &f, &pidx, &cidx);
  if (!tir_same_op(tir_build(&f, pidx, cidx), op))
  {
    if (f.tag == IROP_TAG_I64 || f.tag == IROP_TAG_F64 || f.tag == IROP_TAG_SYMREF || f.btype == IROP_BTYPE_STRUCT)
    {
      fprintf(o, "/* unsupported operand */ none");
      w->unsupported++;
      return;
    }
    const unsigned char *b = (const unsigned char *)&op;
    fprintf(o, "raw(");
    for (size_t i = 0; i < sizeof op; i++)
      fprintf(o, "%s0x%02x", i ? ", " : "", b[i]);
    fprintf(o, ")");
    return;
  }
  if (f.tag == IROP_TAG_NONE)
  {
    fprintf(o, "none");
    return;
  }
  const int plain_imm = f.tag == IROP_TAG_IMM32 && f.vreg == -1 && !f.zvreg && !f.lval && f.btype == IROP_BTYPE_INT32 &&
                        !f.uns && !f.param && !f.cplx && !f.ldbl && !f.aux;
  if (plain_imm && kind == 1)
  {
    for (size_t i = 0; i < sizeof tir_conds / sizeof tir_conds[0]; i++)
      if (tir_conds[i].tok == f.val)
      {
        fprintf(o, "cond(%s)", tir_conds[i].name);
        return;
      }
  }
  if (plain_imm && kind == 2)
  {
    fprintf(o, "arg(%d, %d)", TCCIR_DECODE_CALL_ID(f.val), TCCIR_DECODE_PARAM_IDX(f.val));
    return;
  }
  if (plain_imm && kind == 3)
  {
    fprintf(o, "call(%d, %d)", TCCIR_DECODE_CALL_ID(f.val), TCCIR_DECODE_CALL_ARGC(f.val));
    return;
  }
  if (plain_imm)
  {
    fprintf(o, "%lld", (long long)f.val);
    return;
  }
  if (f.lval)
    fprintf(o, "*");
  char vb[80] = "";
  if (f.vreg != -1)
  {
    tir_vname(f.vreg, nb, sizeof nb);
    snprintf(vb, sizeof vb, ", %s", nb);
  }
  switch (f.tag)
  {
  case IROP_TAG_VREG:
    if (f.vreg != -1)
    {
      tir_vname(f.vreg, nb, sizeof nb);
      fprintf(o, "%s", nb);
      if (f.pin)
        fprintf(o, "!pin(%u)", f.pin);
    }
    else
      fprintf(o, "pin(%u)", f.pin);
    break;
  case IROP_TAG_IMM32:
    fprintf(o, "imm(%lld%s)", (long long)f.val, vb);
    break;
  case IROP_TAG_I64:
    fprintf(o, "i64(%lld%s)", (long long)f.val, vb);
    break;
  case IROP_TAG_F32:
    fprintf(o, "f32(0x%08x%s)", (unsigned)f.val, vb);
    break;
  case IROP_TAG_F64:
    fprintf(o, "f64(0x%016llx%s)", (unsigned long long)f.val, vb);
    break;
  case IROP_TAG_STACKOFF:
    fprintf(o, "stack(%lld%s)", (long long)f.val, vb);
    break;
  case IROP_TAG_SYMREF:
    if (!f.sym)
    {
      fprintf(o, "/* symref without a symbol */ none");
      w->unsupported++;
      return;
    }
    if (!tir_is_anon(f.sym))
      fprintf(o, "sym(%s", get_tok_str(f.sym->v, NULL));
    else
    {
      tir_sym_name(w, f.sym, nb, sizeof nb);
      fprintf(o, "sym(%s", nb);
    }
    if (f.val)
      fprintf(o, "%+lld", (long long)f.val);
    fprintf(o, "%s)", vb);
    break;
  }
  if (f.btype == IROP_BTYPE_STRUCT)
  {
    CString tb;
    cstr_new(&tb);
    fprintf(o, ":ctype(%s)", tir_decl_str(&f.ctype, NULL, &tb));
    cstr_free(&tb);
    if (f.uns)
      fprintf(o, "!u");
  }
  else
  {
    const char *tn = tir_types[f.btype][f.uns];
    if (tn)
      fprintf(o, ":%s", tn);
    else
      fprintf(o, ":%s!u", tir_types[f.btype][0]);
  }
  if (f.param)
    fprintf(o, "!p");
  if (f.cplx)
    fprintf(o, "!c");
  if (f.ldbl)
    fprintf(o, "!ld(%d)", f.ldbl);
  if (f.aux & IROP_AUX_NONVOLATILE)
    fprintf(o, "!nv");
  if (f.aux & IROP_AUX_ALIGN4_OK)
    fprintf(o, "!a4");
  if (f.aux & IROP_AUX_UNDERALIGN)
    fprintf(o, "!ua");
  if (f.aux & IROP_AUX_ALIAS_PTR)
    fprintf(o, "!ap");
  if (f.tag == IROP_TAG_SYMREF && f.symflags)
    fprintf(o, "!sf(%u)", f.symflags);
  if (f.zvreg)
    fprintf(o, "!z(%u)", f.zpos);
}

/* The struct types a type needs defined: by value first. */
static void tir_note_struct(TirWriter *w, CType *t);
static void tir_note_type(TirWriter *w, CType *t)
{
  int bt = t->t & VT_BTYPE;
  if (bt == VT_PTR || (t->t & VT_ARRAY))
  {
    if (t->ref)
      tir_note_type(w, &t->ref->type);
  }
  else if (bt == VT_FUNC)
  {
    if (!t->ref)
      return;
    tir_note_type(w, &t->ref->type);
    for (Sym *p = (t->t & VT_BTYPE) == VT_FUNC ? sym_first(t->ref) : t->ref->next; p; p = p->next)
      tir_note_type(w, &p->type);
  }
  else if (bt == VT_STRUCT)
    tir_note_struct(w, t);
}

static void tir_note_struct(TirWriter *w, CType *t)
{
  Sym *s = t->ref;
  if (!s)
    return;
  for (int i = 0; i < w->nstructs; i++)
    if (w->structs[i] == s)
      return;
  w->structs = tcc_realloc(w->structs, sizeof(Sym *) * (w->nstructs + 1));
  w->structs[w->nstructs++] = s;
  for (Sym *m = s->next; m; m = m->next)
    tir_note_type(w, &m->type);
}

static int tir_struct_index(TirWriter *w, Sym *s)
{
  for (int i = 0; i < w->nstructs; i++)
    if (w->structs[i] == s)
      return i;
  return -1;
}

static CType tir_struct_type(Sym *s)
{
  CType st = {0};
  st.t = (s->type.t & VT_BTYPE) == VT_STRUCT ? (s->type.t & (VT_STRUCT_MASK | VT_BTYPE)) : VT_STRUCT;
  st.ref = s;
  return st;
}

static int tir_struct_complete(Sym *s)
{
  return s->c >= 0;
}

/* Does C lay out the members as they are written?  1 yes, 0 no, -1 there are
 * bitfields: leave it to C. */
static int tir_struct_natural(Sym *s)
{
  const int is_union = IS_UNION(s->type.t);
  int cur = 0, maxa = 1;
  for (Sym *m = s->next; m; m = m->next)
  {
    int a = 1;
    if ((m->type.t & VT_BTYPE) == VT_VOID)
      continue;
    if (m->type.t & VT_BITFIELD)
      return -1;
    int sz = (int)type_size(&m->type, &a);
    if (sz < 0)
      sz = 0;
    if (a > maxa)
      maxa = a;
    if (is_union)
    {
      if (m->c != 0)
        return 0;
      if (sz > cur)
        cur = sz;
      continue;
    }
    int off = (cur + a - 1) & -a;
    if (off != (int)m->c)
      return 0;
    cur = off + sz;
  }
  return ((cur + maxa - 1) & -maxa) == (int)s->c && maxa == (int)s->r;
}

static void tir_emit_struct(TirWriter *w, int i)
{
  if (w->emitted[i])
    return;
  w->emitted[i] = 1;
  Sym *s = w->structs[i];
  /* what it holds by value first */
  for (Sym *m = s->next; m; m = m->next)
  {
    CType *mt = &m->type;
    while ((mt->t & VT_ARRAY) && mt->ref)
      mt = &mt->ref->type;
    if ((mt->t & VT_BTYPE) == VT_STRUCT)
    {
      int j = tir_struct_index(w, mt->ref);
      if (j >= 0)
        tir_emit_struct(w, j);
    }
  }
  CType st = tir_struct_type(s);
  if (!tir_struct_complete(s))
    return; /* the forward declaration is all there is */
  CString tb;
  cstr_new(&tb);
  tir_decl_str(&st, NULL, &tb);
  const int natural = tir_struct_natural(s);
  int pack = 0; /* bitfields under #pragma pack: C lays them out, under the same pragma */
  if (natural < 0)
  {
    int maxa = 1;
    for (Sym *m = s->next; m; m = m->next)
    {
      int a = 1;
      if ((m->type.t & VT_BTYPE) == VT_VOID)
        continue;
      CType mt = m->type;
      mt.t &= ~VT_STRUCT_MASK;
      type_size(&mt, &a);
      if (a > maxa)
        maxa = a;
    }
    if (s->r > 0 && (int)s->r < maxa)
      pack = s->r;
  }
  if (pack)
    fprintf(w->out, "#pragma pack(%d)\n", pack);
  fprintf(w->out, "%s\n{\n", (char *)tb.data);
  int nanon = 0, npad = 0, cur = 0, last_is_flex = 0;
  for (Sym *m = s->next; m; m = m->next)
  {
    char an[32];
    if ((m->type.t & VT_BTYPE) == VT_VOID)
      continue;
    last_is_flex = (m->type.t & VT_ARRAY) && m->type.ref && m->type.ref->c < 0;
    const int anon = (m->v & ~SYM_FIELD) >= SYM_FIRST_ANOM;
    snprintf(an, sizeof an, "__tir_m%d", nanon++);
    CType mt = m->type;
    int bits = 0, is_bf = 0;
    if (mt.t & VT_BITFIELD)
    {
      is_bf = 1;
      bits = BIT_SIZE(mt.t);
      mt.t &= ~(VT_STRUCT_MASK);
    }
    /* an anonymous member gets a name: its type has one now (__tir_sN);
       a zero-width bitfield stays unnamed. */
    CString mcs;
    cstr_new(&mcs);
    const char *mb =
        tir_decl_str(&mt, (is_bf && bits == 0) ? NULL : anon ? an : get_tok_str(m->v & ~SYM_FIELD, NULL), &mcs);
    if (!natural && !IS_UNION(s->type.t) && (int)m->c > cur)
      fprintf(w->out, "  char __tir_pad%d[%d];\n", npad++, (int)m->c - cur);
    if (is_bf)
      fprintf(w->out, "  %s : %d", mb, bits);
    else
      fprintf(w->out, "  %s", mb);
    cstr_free(&mcs);
    if (natural < 0)
    {
      /* C lays these out: the member's own attributes must be there */
      if (m->a.packed)
        fprintf(w->out, " __attribute__((packed))");
      if (m->a.aligned)
        fprintf(w->out, " __attribute__((aligned(%d)))", 1 << (m->a.aligned - 1));
    }
    fprintf(w->out, ";\n");
    if (!natural)
    {
      int a, sz = (int)type_size(&m->type, &a);
      cur = (int)m->c + (sz > 0 ? sz : 0);
    }
  }
  if (!natural)
  {
    /* packed, with the padding written out: each member where it was */
    if (IS_UNION(s->type.t))
      fprintf(w->out, "  char __tir_pad%d[%d];\n", npad++, (int)s->c);
    else if (!last_is_flex && (int)s->c > cur)
      fprintf(w->out, "  char __tir_pad%d[%d];\n", npad++, (int)s->c - cur);
    fprintf(w->out, "} __attribute__((packed, aligned(%d)));\n", s->r > 0 ? (int)s->r : 1);
  }
  else if (natural < 0)
  {
    fprintf(w->out, "}%s", s->a.packed ? " __attribute__((packed))" : "");
    if (s->r > 1)
      fprintf(w->out, " __attribute__((aligned(%d)))", (int)s->r);
    fprintf(w->out, ";\n");
  }
  else
    fprintf(w->out, "};\n");
  if (pack)
    fprintf(w->out, "#pragma pack()\n");
  /* s->c is a tcc_size_t: long long on a 64-bit target (x86_64-tcc) */
  fprintf(w->out, "_Static_assert(sizeof(%s) == %lld, \"tir: %s has another layout\");\n", (char *)tb.data,
          (long long)s->c, (char *)tb.data);
  cstr_free(&tb);
}

/* A vreg's facts as key=value. */
#define TIR_IV_FIELDS(X)                                                                                               \
  X(addr, addrtaken) X(float, is_float) X(double, is_double) X(llong, is_llong) X(complex, is_complex)                 \
  X(vfp, use_vfp) X(lvalue, is_lvalue) X(volatile, is_volatile) X(crosses, crosses_call) X(pinned, phi_pinned)         \
  X(stack, incoming_stack) X(struct, is_struct) X(nhome, nested_home) X(noremat, no_remat) X(remat, remat_kind)        \
  X(split, loop_split) X(reg0, incoming_reg0) X(reg1, incoming_reg1) X(off, original_offset) X(start, start)           \
  X(end, end) X(r0, allocation.r0) X(r1, allocation.r1) X(aoff, allocation.offset)

static int tir_iv_get(const IRLiveInterval *iv, int k)
{
  int i = 0;
#define X(n, f)                                                                                                        \
  if (k == i++)                                                                                                        \
    return (int)iv->f;
  TIR_IV_FIELDS(X)
#undef X
  return 0;
}

static int tir_iv_set(IRLiveInterval *iv, const char *name, int64_t v)
{
#define X(n, f)                                                                                                        \
  if (!strcmp(name, #n))                                                                                               \
  {                                                                                                                    \
    iv->f = v;                                                                                                         \
    return 1;                                                                                                          \
  }
  TIR_IV_FIELDS(X)
#undef X
  return 0;
}

static const char *tir_iv_name(int k)
{
  int i = 0;
#define X(n, f)                                                                                                        \
  if (k == i++)                                                                                                        \
    return #n;
  TIR_IV_FIELDS(X)
#undef X
  return NULL;
}

/* The function's facts besides its instructions. */
#define TIR_IR_FIELDS(X)                                                                                               \
  X(leaf, ir->leaffunc) X(nocoalesce, ir->prevent_coalescing) X(calls, ir->next_call_id)                               \
  X(argregbytes, ir->named_arg_reg_bytes) X(argstackbytes, ir->named_arg_stack_bytes)                                  \
  X(pushargregs, ir->push_arg_regs) X(pureforward, ir->pure_forward) X(tailonly, ir->tail_call_only)                   \
  X(ssp, ir->ssp) X(sspoff, ir->ssp_off) X(volatileaccess, ir->func_has_volatile_access)                               \
  X(volatilelocal, ir->func_has_volatile_local) X(vfpretbuf, ir->vfp_ret_buf) X(vfpretwords, ir->vfp_ret_words)        \
  X(irloc, ir->loc) X(loc, loc) X(backjumps, ir->check_for_backwards_jumps) X(needfp, tcc_state->need_frame_pointer)    \
  X(forcefp, tcc_state->force_frame_pointer) X(dynsp, tcc_state->func_dynamic_sp)                                      \
  X(forcelr, tcc_state->force_lr_save) X(applyargs, tcc_state->func_save_apply_args)                                   \
  X(applyoff, tcc_state->apply_args_offset) X(selfcalls, tcc_state->self_calls_seen)                                   \
  X(unrolledloads, ir->unrolled_table_loads) X(maxorig, ir->max_orig_index)                                  \
  X(maynotend, ir->may_not_end)

static int64_t tir_ir_get(TCCIRState *ir, int k)
{
  int i = 0;
#define X(n, f)                                                                                                        \
  if (k == i++)                                                                                                        \
    return (int64_t)(f);
  TIR_IR_FIELDS(X)
#undef X
  return 0;
}

static int tir_ir_set(TCCIRState *ir, const char *name, int64_t v)
{
#define X(n, f)                                                                                                        \
  if (!strcmp(name, #n))                                                                                               \
  {                                                                                                                    \
    f = v;                                                                                                             \
    return 1;                                                                                                          \
  }
  TIR_IR_FIELDS(X)
#undef X
  return 0;
}

static const char *tir_ir_name(int k)
{
  int i = 0;
#define X(n, f)                                                                                                        \
  if (k == i++)                                                                                                        \
    return #n;
  TIR_IR_FIELDS(X)
#undef X
  return NULL;
}

static void tir_write_ivs(TirWriter *w, IRLiveInterval *ivs, int n, int type)
{
  IRLiveInterval d;
  tcc_ir_vreg_interval_default(&d);
  char nb[32];
  for (int i = 0; i < n; i++)
  {
    int first = 1;
    for (int k = 0; tir_iv_name(k); k++)
    {
      int v = tir_iv_get(&ivs[i], k);
      if (v == tir_iv_get(&d, k))
        continue;
      if (first)
      {
        tir_vname(TCCIR_ENCODE_VREG(type, i), nb, sizeof nb);
        fprintf(w->out, "  .iv %s", nb);
        first = 0;
      }
      fprintf(w->out, " %s=%d", tir_iv_name(k), v);
    }
    if (!first)
      fprintf(w->out, ";\n");
  }
}

/* what a call's optimisation reads off a function's declaration */
static const char *tir_fn_attrs(CType *t)
{
  static char b[128];
  b[0] = 0;
  if ((t->t & VT_BTYPE) != VT_FUNC || !t->ref)
    return b;
  struct FuncAttr *f = &t->ref->f;
  if (f->func_noreturn)
    pstrcat(b, sizeof b, " __attribute__((noreturn))");
  if (f->func_pure)
    pstrcat(b, sizeof b, " __attribute__((pure))");
  if (f->func_const)
    pstrcat(b, sizeof b, " __attribute__((const))");
  return b;
}

/* The section of a data symbol this unit defines, NULL for a function or an
 * undefined one. */
static Section *tir_data_section(Sym *s)
{
  if ((s->type.t & VT_BTYPE) == VT_FUNC)
    return NULL;
  ElfSym *es = elfsym(s);
  if (!es || es->st_shndx == SHN_UNDEF || es->st_shndx >= tcc_state->nb_sections)
    return NULL;
  return tcc_state->sections[es->st_shndx];
}

static DeferredData *tir_deferred(Sym *s)
{
  for (int i = 0; i < tcc_state->nb_deferred_data; i++)
    if (tcc_state->deferred_data[i]->sym == s)
      return tcc_state->deferred_data[i];
  return NULL;
}

static void tir_write_bytes(FILE *o, Section *sec, unsigned long at, unsigned long n)
{
  for (unsigned long b = 0; b < n; b++)
  {
    unsigned v = 0;
    if (sec->sh_type != SHT_NOBITS && at + b < sec->data_offset)
      v = sec->data[at + b];
    fprintf(o, "%s%s0x%02x", b ? "," : "", b % 16 ? "" : "\n   ", v);
  }
}

/* .written: the data the unit may have changed after its initializer, so far
 * (global_init_prop folds a load of what it has not) */
static void tir_write_written(TirWriter *w, Sym *fsym)
{
  char nb[64];
  for (int i = 0; i < w->nsyms; i++)
  {
    Sym *s = w->syms[i];
    if (s == fsym || (s->type.t & VT_BTYPE) == VT_FUNC || !s->a.possibly_written)
      continue;
    if (!tir_is_anon(s))
      fprintf(w->out, "  .written %s;\n", get_tok_str(s->v, NULL));
    else
    {
      tir_sym_name(w, s, nb, sizeof nb);
      fprintf(w->out, "  .written %s;\n", nb);
    }
  }
}

/* .init: the bytes of the data the unit defines, and a note when relocations
 * (addresses) are among them: those are not written. */
static void tir_write_inits(TirWriter *w, Sym *fsym)
{
  for (int i = 0; i < w->nsyms; i++)
  {
    Sym *s = w->syms[i];
    Section *sec;
    if (s == fsym || tir_is_anon(s) || !(sec = tir_data_section(s)) || sec->sh_type == SHT_NOBITS)
      continue;
    ElfSym *es = elfsym(s);
    fprintf(w->out, "  .init %s {", get_tok_str(s->v, NULL));
    tir_write_bytes(w->out, sec, es->st_value, es->st_size);
    fprintf(w->out, "\n  };\n");
    if (sec->reloc)
    {
      ElfW_Rel *rel;
      for_each_elem(sec->reloc, 0, rel, ElfW_Rel)
      {
        if (rel->r_offset >= es->st_value && rel->r_offset < es->st_value + es->st_size)
        {
          fprintf(w->out, "  /* tir: %s holds addresses: they are not written */\n", get_tok_str(s->v, NULL));
          w->unsupported++;
          break;
        }
      }
    }
  }
}

static void tir_write_decls(TirWriter *w, Sym *fsym)
{
  FILE *o = w->out;
  tir_note_type(w, &fsym->type);
  for (int i = 0; i < w->nsyms; i++)
    tir_note_type(w, &w->syms[i]->type);
  for (int i = 0; i < w->ir->pool_ctype_count; i++)
    tir_note_type(w, &w->ir->pool_ctype[i]);
  w->emitted = tcc_mallocz(w->nstructs + 1);
  /* the anonymous ones get names while the file is written */
  w->anon_v = tcc_mallocz(sizeof(int) * (w->nstructs + 1));
  for (int i = 0; i < w->nstructs; i++)
  {
    Sym *s = w->structs[i];
    int dup = (s->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM;
    if (!dup)
    {
      for (int j = 0; j < i; j++)
        if (w->structs[j]->v == s->v)
        {
          dup = 1;
          break;
        }
    }
    if (dup)
    {
      char nb[32];
      snprintf(nb, sizeof nb, "__tir_s%d", i);
      w->anon_v[i] = s->v;
      s->v = tok_alloc_const(nb) | SYM_STRUCT;
    }
  }
  for (int i = 0; i < w->nstructs; i++)
  {
    CType st = tir_struct_type(w->structs[i]);
    CString tb;
    cstr_new(&tb);
    fprintf(o, "%s;\n", tir_decl_str(&st, NULL, &tb));
    cstr_free(&tb);
  }
  for (int i = 0; i < w->nstructs; i++)
    tir_emit_struct(w, i);
  CString dcs;
  cstr_new(&dcs);
  for (int i = 0; i < w->nsyms; i++)
  {
    Sym *s = w->syms[i];
    if (s == fsym || tir_is_anon(s))
      continue;
    if (IS_ASM_SYM(s))
      continue; /* a helper the compiler calls on its own (__aeabi_memmove): the loader makes it */
    tir_decl_str(&s->type, get_tok_str(s->v, NULL), &dcs);
    const char *db = dcs.data;
    Section *sec = tir_data_section(s);
    DeferredData *dd = sec ? NULL : tir_deferred(s);
    if (dd || (!sec && (s->type.t & VT_STATIC) && (s->type.t & VT_BTYPE) != VT_FUNC))
    {
      /* a static the optimiser defines at the end of the unit (defer_static_data):
         its initializer as written */
      fprintf(o, "static %s", db); /* not used: deferred here as well, addressed the same way */
      if (dd && dd->init)
      {
        const int *tp = tok_str_buf(dd->init);
        int t;
        CValue cv;
        fprintf(o, " =");
        for (;;)
        {
          tok_get(&t, &tp, &cv);
          if (t == TOK_EOF || t == 0 || t == ';')
            break;
          if (t == TOK_LINENUM)
            continue;
          fprintf(o, " %s", get_tok_str(t, &cv));
        }
      }
      fprintf(o, ";\n");
      continue;
    }
    if (!sec)
    {
      /* a static function is this module's: no R9 reload after a call (thumb_sym_in_this_module) */
      const int sfn = (s->type.t & VT_BTYPE) == VT_FUNC && (s->type.t & VT_STATIC);
      fprintf(o, "%s %s", sfn ? "static" : "extern", db);
      if (s->asm_label)
        fprintf(o, " __asm__(\"%s\")", get_tok_str(s->asm_label, NULL));
      fprintf(o, "%s;\n", tir_fn_attrs(&s->type));
      continue;
    }
    /* defined here: so it is in the IR file, its bytes by .init */
    ElfSym *es = elfsym(s);
    const char *std = sec->sh_type == SHT_NOBITS ? ".bss" : (sec->sh_flags & SHF_WRITE) ? ".data" : ".rodata";
    const int local = ELFW(ST_BIND)(es->st_info) == STB_LOCAL;
    /* used: an unused static is defined at the end of the unit (defer_static_data), after .init */
    fprintf(o, "%s%s", local ? "static " : "", db);
    if (s->asm_label)
      fprintf(o, " __asm__(\"%s\")", get_tok_str(s->asm_label, NULL));
    fprintf(o, "%s", local && sec->sh_type != SHT_NOBITS ? " __attribute__((used))" : "");
    if (strcmp(sec->name, std))
      fprintf(o, " __attribute__((section(\"%s\")))", sec->name);
    if (sec->sh_type == SHT_NOBITS)
    {
      fprintf(o, ";\n");
      continue;
    }
    /* an initialized flexible array member makes the object longer than its type */
    int al;
    const int tsz = (int)type_size(&s->type, &al);
    Sym *last = NULL;
    if ((s->type.t & VT_BTYPE) == VT_STRUCT && !IS_UNION(s->type.t) && (int)es->st_size > tsz)
      for (Sym *m = s->type.ref->next; m; m = m->next)
        last = m;
    if (last && (last->type.t & VT_ARRAY) && last->type.ref->c < 0)
    {
      int ea;
      const int esz = (int)type_size(&last->type.ref->type, &ea);
      const int n = esz > 0 ? ((int)es->st_size - (int)last->c + esz - 1) / esz : 0;
      fprintf(o, " = {.%s = {[%d] = 0}};\n", get_tok_str(last->v & ~SYM_FIELD, NULL), n - 1);
    }
    else
      fprintf(o, " = {0};\n");
  }
  cstr_free(&dcs);
}

static void tir_write_anon(TirWriter *w)
{
  FILE *o = w->out;
  for (int i = 0; i < w->nsyms; i++)
  {
    Sym *s = w->syms[i];
    if (!tir_is_anon(s))
      continue;
    ElfSym *es = elfsym(s);
    if (!es || es->st_shndx == SHN_UNDEF || es->st_shndx >= tcc_state->nb_sections)
    {
      fprintf(o, "  /* __tir_anon%d: an anonymous symbol with no data */\n", i);
      w->unsupported++;
      continue;
    }
    Section *sec = tcc_state->sections[es->st_shndx];
    fprintf(o, "  .anon __tir_anon%d \"%s\" %d {", i, sec->name, (int)sec->sh_addralign);
    tir_write_bytes(o, sec, es->st_value, es->st_size);
    fprintf(o, "\n  };\n");
  }
}

static FILE *tir_open(const char *dir, const char *func)
{
  char path[4096];
  mkdir(dir, 0777);
  snprintf(path, sizeof path, "%s/%s.c", dir, func);
  FILE *f = fopen(path, "w");
  if (!f)
    fprintf(stderr, "tir: %s: %s\n", path, strerror(errno));
  return f;
}

/* Two objects under one name (block-scope statics) get two names while the
 * file is written.  Returns the names to put back. */
static int *tir_rename_statics(TirWriter *w)
{
  int *own = tcc_mallocz(sizeof(int) * (w->nsyms + 1));
  for (int i = 0; i < w->nsyms; i++)
  {
    Sym *s = w->syms[i];
    if (tir_is_anon(s) || !(s->type.t & VT_STATIC) || (s->type.t & VT_BTYPE) == VT_FUNC)
      continue;
    for (int j = 0; j < w->nsyms; j++)
    {
      Sym *o = w->syms[j];
      if (j != i && o->v == s->v && (j < i || !(o->type.t & VT_STATIC)) && (!s->c || s->c != o->c))
      {
        char nb[32];
        snprintf(nb, sizeof nb, "__tir_static%d", i);
        own[i] = s->v;
        s->v = tok_alloc_const(nb);
        break;
      }
    }
  }
  return own;
}

void tcc_ir_tir_save(TCCIRState *ir, Sym *sym)
{
  const char *dir = tir_save_dir();
  if (!dir || !ir || tcc_state->nb_errors)
    return;
  const char *fname = get_tok_str(sym->v, NULL);
  if (tir_save_func() && strcmp(tir_save_func(), fname))
    return;
  TirWriter w = {0};
  w.ir = ir;
  /* the symbols, in order of appearance */
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    int n = irop_config[q->op].has_dest + irop_config[q->op].has_src1 + irop_config[q->op].has_src2 +
            (tir_slot3(q->op) ? 1 : 0);
    for (int k = 0; k < n; k++)
    {
      IROperand op = ir->iroperand_pool[q->operand_base + k];
      if (irop_get_tag(op) == IROP_TAG_SYMREF)
      {
        TirOp f;
        uint32_t p, c;
        tir_decode(ir, op, &f, &p, &c);
        tir_note_sym(&w, f.sym);
      }
    }
  }
  /* write to memory first on host; on YasOS open the target file directly
   * because its libc sysroot does not implement open_memstream. */
#ifdef TARGETOS_YasOS
  FILE *o = tir_open(dir, fname);
  if (!o)
  {
    tcc_free(w.syms);
    tcc_free(w.structs);
    tcc_free(w.emitted);
    return;
  }
  w.out = o;
#else
  char *buf = NULL;
  size_t len = 0;
  w.out = open_memstream(&buf, &len);
  FILE *o = w.out;
#endif
  fprintf(o, "/* tir: %s, the IR the frontend made, as the passes get it */\n", fname);
  int *own_names = tir_rename_statics(&w);
  tir_write_decls(&w, sym);
  /* the definition: parameters named p0.. */
  {
    CType *ft = &sym->type;
    CString d, pb;
    cstr_new(&d);
    cstr_new(&pb);
    int n = 0;
    cstr_printf(&d, "%s(", fname);
    for (Sym *p = sym_first(ft->ref); p; p = p->next, n++)
    {
      char pn[16];
      snprintf(pn, sizeof pn, "p%d", n);
      cstr_printf(&d, "%s%s", n ? ", " : "", tir_decl_str(&p->type, pn, &pb));
    }
    if (ft->ref->f.func_type == FUNC_ELLIPSIS)
      cstr_printf(&d, "%s...", n ? ", " : "");
    else if (!n)
      cstr_printf(&d, "void");
    cstr_printf(&d, ")");
    cstr_ccat(&d, 0);
    /* the return type goes around the name and its parameters */
    fprintf(o, "\n__attribute__((tcc_ir))%s %s\n{\n", tir_fn_attrs(ft), tir_decl_str(&ft->ref->type, d.data, &pb));
    cstr_free(&d);
    cstr_free(&pb);
  }
  if (ir->inline_asm_count || ir->func_has_label_addr || ir->has_static_chain || ir->num_switch_value_tables ||
      ir->label_count || ir->nb_self_exp)
  {
    fprintf(o, "  /* tir: inline asm, label addresses, nested functions and value tables are not written */\n");
    w.unsupported++;
  }
  tir_write_anon(&w);
  tir_write_inits(&w, sym);
  tir_write_written(&w, sym);
  fprintf(o, "  .counts %d, %d, %d;\n", ir->next_temporary_variable, ir->next_local_variable, ir->next_parameter);
  {
    int first = 1;
    for (int k = 0; tir_ir_name(k); k++)
    {
      int64_t v = tir_ir_get(ir, k);
      if (!v)
        continue;
      fprintf(o, "%s %s=%lld", first ? "  .ir" : "", tir_ir_name(k), (long long)v);
      first = 0;
    }
    if (!first)
      fprintf(o, ";\n");
  }
  tir_write_ivs(&w, ir->parameters_live_intervals, ir->next_parameter, TCCIR_VREG_TYPE_PARAM);
  tir_write_ivs(&w, ir->variables_live_intervals, ir->next_local_variable, TCCIR_VREG_TYPE_VAR);
  tir_write_ivs(&w, ir->temporary_variables_live_intervals, ir->next_temporary_variable, TCCIR_VREG_TYPE_TEMP);
  for (int i = 0; i < ir->parameters_count && ir->param_forms; i++)
  {
    IRParamForm *pf = &ir->param_forms[i];
    char nb[32];
    const int vt = pf->vreg >= 0 ? TCCIR_DECODE_VREG_TYPE(pf->vreg) : 0;
    if (vt >= TCCIR_VREG_TYPE_VAR && vt <= TCCIR_VREG_TYPE_PARAM)
      tir_vname(pf->vreg, nb, sizeof nb);
    else
      snprintf(nb, sizeof nb, "%d", (int)pf->vreg);
    fprintf(o, "  .pform %d, %d, %d, %s, %d, %d, %d, %d;\n", i, pf->kind, pf->reg_base, nb, pf->off, pf->words,
            pf->stack_off, pf->stack_words);
  }
  for (int i = 0; i < ir->frame_obj_count; i++)
  {
    int32_t *r = &ir->frame_objs[i * FRAME_OBJ_WORDS];
    fprintf(o, "  .fobj %d, %d, %d, %d, %d;\n", r[0], r[1], r[2], r[3], r[4]);
  }
  for (int i = 0; i < ir->frame_pad_count; i++)
  {
    int32_t *r = &ir->frame_pads[i * 3];
    fprintf(o, "  .fpad %d, %d {", r[0], r[1]);
    for (int b = 0; b < (r[1] + 7) / 8; b++)
      fprintf(o, "%s0x%02x", b ? "," : "", ir->frame_pad_bits[r[2] + b]);
    fprintf(o, "};\n");
  }
  for (int i = 0; i < ir->sret_calls_size; i++)
    if ((ir->sret_calls && ir->sret_calls[i]) || (ir->sret_calls_empty && ir->sret_calls_empty[i]))
      fprintf(o, "  .sret %d, %d, %d;\n", i, ir->sret_calls ? ir->sret_calls[i] : 0,
              ir->sret_calls_empty ? ir->sret_calls_empty[i] : 0);
  for (int t = 0; t < ir->num_switch_tables; t++)
  {
    TCCIRSwitchTable *tb = &ir->switch_tables[t];
    fprintf(o, "  .swtab %d, %lld, %lld, %d {", t, (long long)tb->min_val, (long long)tb->max_val, tb->default_target);
    for (int j = 0; j < tb->num_entries; j++)
      fprintf(o, "%s%d", j ? "," : "", tb->targets[j]);
    fprintf(o, "};\n");
  }
  for (int i = 0; i + 2 < ir->switch_heads_n; i += 3)
    fprintf(o, "  .swhead %d, %d, %d;\n", ir->switch_heads[i], ir->switch_heads[i + 1], ir->switch_heads[i + 2]);
  for (int i = 0; ir->fp_contract_bits && i < ir->fp_contract_len * 8; i++)
    if (ir->fp_contract_bits[i >> 3] & (1u << (i & 7)))
      fprintf(o, "  .fpc %d;\n", i);
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const char *name = tir_op_name(q->op);
    fprintf(o, "  %d: %s", i, name ? name : "?");
    if (!name)
      w.unsupported++;
    {
      int nf = 0;
#define TIR_FLAG(c, s)                                                                                                 \
  if (c)                                                                                                               \
    fprintf(o, "%s" s, nf++ ? ", " : " [");
      TIR_FLAG(q->is_jump_target, "target")
      TIR_FLAG(q->unreachable, "unreachable")
      TIR_FLAG(q->no_unroll, "nounroll")
      TIR_FLAG(q->align_target, "align")
#undef TIR_FLAG
      if (q->orig_index != i)
        fprintf(o, "%sorig=%d", nf++ ? ", " : " [", q->orig_index);
      if (q->line_num)
        fprintf(o, "%sline=%d", nf++ ? ", " : " [", (int)q->line_num);
      if (nf)
        fprintf(o, "]");
    }
    const IRRegistersConfig cfg = irop_config[q->op];
    int k = 0, slot = 0;
    const int has[3] = {cfg.has_dest, cfg.has_src1, cfg.has_src2};
    for (int s = 0; s < 3; s++)
    {
      if (!has[s])
        continue;
      int kind = 0;
      if (s == 1 && (q->op == TCCIR_OP_JUMPIF || q->op == TCCIR_OP_SETIF))
        kind = 1;
      if (s == 2 && q->op == TCCIR_OP_FUNCPARAMVAL)
        kind = 2;
      if (s == 2 && (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID))
        kind = 3;
      fprintf(o, "%s", k++ ? ", " : " ");
      tir_write_op(&w, ir->iroperand_pool[q->operand_base + slot++], kind);
    }
    if (tir_slot3(q->op))
    {
      fprintf(o, "%s", k++ ? ", " : " ");
      tir_write_op(&w, ir->iroperand_pool[q->operand_base + 3], 0);
    }
    fprintf(o, ";\n");
  }
  fprintf(o, "}\n");
  fclose(o);
  if (w.unsupported)
    fprintf(stderr, "tir: %s: %d things it cannot write (see the file)\n", fname, w.unsupported);
#ifndef TARGETOS_YasOS
  FILE *f = tir_open(dir, fname);
  if (f)
  {
    fwrite(buf, 1, len, f);
    fclose(f);
  }
  libc_free(buf); /* open_memstream's */
#endif
  for (int i = 0; i < w.nstructs; i++)
    if (w.anon_v && w.anon_v[i])
      w.structs[i]->v = w.anon_v[i];
  tcc_free(w.anon_v);
  for (int i = 0; i < w.nsyms; i++)
    if (own_names[i])
      w.syms[i]->v = own_names[i];
  tcc_free(own_names);
  tcc_free(w.syms);
  tcc_free(w.structs);
  tcc_free(w.emitted);
}

/* ------------------------------------------------------------------------ */
/* Reading */

typedef struct TirReader
{
  TCCIRState *ir;
  char **anon_names;
  Sym **anon_syms;
  int nanon;
  int line;
  uint8_t *iv_given[8]; /* by vreg type: the vregs a .iv line describes */
  int iv_given_n[8];
  int written; /* .counts: the writer's file, every fact in it */
} TirReader;

static const char *tir_tokstr(void)
{
  return get_tok_str(tok, &tokc);
}

static int tir_is(const char *s)
{
  return tok >= TOK_IDENT && !strcmp(get_tok_str(tok, NULL), s);
}

static NORETURN void tir_err(const char *what)
{
  tcc_error("tcc_ir body: %s, not '%s'", what, tir_tokstr());
}

static void tir_skip(int c)
{
  if (tok != c)
  {
    char m[32];
    snprintf(m, sizeof m, "'%c' expected", c);
    tir_err(m);
  }
  next();
}

static int tir_is_num(void)
{
  return tok == TOK_CINT || tok == TOK_CUINT || tok == TOK_CLLONG || tok == TOK_CULLONG || tok == TOK_CLONG ||
         tok == TOK_CULONG;
}

static int64_t tir_num(void)
{
  int neg = 0;
  if (tok == '-')
  {
    neg = 1;
    next();
  }
  else if (tok == '+')
    next();
  if (!tir_is_num())
    tir_err("a number expected");
  int64_t v = (int64_t)tokc.i;
  next();
  return neg ? -v : v;
}

static char *tir_ident(char *buf, int size)
{
  const char *s;
  if (tok < TOK_IDENT)
    tir_err("a name expected");
  s = get_tok_str(tok, NULL);
  if ((int)strlen(s) >= size)
    tir_err("name is too long");
  memcpy(buf, s, strlen(s) + 1);
  next();
  return buf;
}

/* T5, V0, P1, vneg(3) */
static int tir_try_vreg(const char *s, int32_t *vreg)
{
  int type = s[0] == 'T' ? TCCIR_VREG_TYPE_TEMP : s[0] == 'V' ? TCCIR_VREG_TYPE_VAR : s[0] == 'P' ? TCCIR_VREG_TYPE_PARAM : 0;
  if (!type || !s[1])
    return 0;
  for (const char *p = s + 1; *p; p++)
    if (*p < '0' || *p > '9')
      return 0;
  *vreg = TCCIR_ENCODE_VREG(type, atoi(s + 1));
  return 1;
}

static int32_t tir_vreg(void)
{
  char b[64];
  int32_t v;
  if (tir_is("vneg"))
  {
    next();
    tir_skip('(');
    int k = (int)tir_num();
    tir_skip(')');
    return -k - 1;
  }
  tir_ident(b, sizeof b);
  if (!tir_try_vreg(b, &v))
    tcc_error("tcc_ir body: '%s' is not a vreg", b);
  return v;
}

/* make sure the vreg exists */
static void tir_need_vreg(TirReader *r, int32_t vreg)
{
  if (vreg < 0)
    return;
  TCCIRState *ir = r->ir;
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  switch (TCCIR_DECODE_VREG_TYPE(vreg))
  {
  case TCCIR_VREG_TYPE_TEMP:
    while (ir->next_temporary_variable <= pos)
      tcc_ir_vreg_alloc_temp(ir);
    break;
  case TCCIR_VREG_TYPE_VAR:
    while (ir->next_local_variable <= pos)
      tcc_ir_vreg_alloc_var(ir);
    break;
  case TCCIR_VREG_TYPE_PARAM:
    while (ir->next_parameter <= pos)
      tcc_ir_vreg_alloc_param(ir);
    break;
  }
}

static Sym *tir_find_sym(TirReader *r, const char *name)
{
  for (int i = 0; i < r->nanon; i++)
    if (!strcmp(r->anon_names[i], name))
      return r->anon_syms[i];
  Sym *s = sym_find(tok_alloc_const(name));
  if (!s) /* a helper the compiler calls on its own (__aeabi_memmove, abort): untyped, like its own */
    s = external_helper_sym(tok_alloc_const(name));
  return s;
}

static void tir_read_type(TirOp *f)
{
  char b[64];
  if (tir_is("ctype"))
  {
    next();
    tir_skip('(');
    parse_type(&f->ctype);
    tir_skip(')');
    f->btype = IROP_BTYPE_STRUCT;
    return;
  }
  tir_ident(b, sizeof b);
  for (int bt = 0; bt < 8; bt++)
    for (int u = 0; u < 2; u++)
      if (tir_types[bt][u] && !strcmp(tir_types[bt][u], b))
      {
        f->btype = bt;
        f->uns = u;
        return;
      }
  tcc_error("tcc_ir body: '%s' is not a type", b);
}

static void tir_read_flags(TirOp *f)
{
  char b[32];
  while (tok == '!')
  {
    next();
    tir_ident(b, sizeof b);
    if (!strcmp(b, "u"))
      f->uns = 1;
    else if (!strcmp(b, "p"))
      f->param = 1;
    else if (!strcmp(b, "c"))
      f->cplx = 1;
    else if (!strcmp(b, "nv"))
      f->aux |= IROP_AUX_NONVOLATILE;
    else if (!strcmp(b, "a4"))
      f->aux |= IROP_AUX_ALIGN4_OK;
    else if (!strcmp(b, "ua"))
      f->aux |= IROP_AUX_UNDERALIGN;
    else if (!strcmp(b, "ap"))
      f->aux |= IROP_AUX_ALIAS_PTR;
    else if (!strcmp(b, "z"))
    {
      tir_skip('(');
      f->zpos = (uint32_t)tir_num();
      tir_skip(')');
      f->zvreg = 1;
      f->vreg = -1;
    }
    else if (!strcmp(b, "ld") || !strcmp(b, "sf") || !strcmp(b, "pin"))
    {
      tir_skip('(');
      int64_t v = tir_num();
      tir_skip(')');
      if (b[0] == 'l')
        f->ldbl = (int)v;
      else if (b[0] == 's')
        f->symflags = (uint32_t)v;
      else
        f->pin = (uint32_t)v;
    }
    else
      tcc_error("tcc_ir body: '!%s' is not an operand flag", b);
  }
}

/* `, vreg)` or `)` */
static void tir_opt_vreg(TirOp *f)
{
  if (tok == ',')
  {
    next();
    f->vreg = tir_vreg();
  }
  tir_skip(')');
}

static IROperand tir_read_op(TirReader *r)
{
  TCCIRState *ir = r->ir;
  TirOp f;
  char b[256];
  memset(&f, 0, sizeof f);
  f.vreg = -1;
  f.tag = IROP_TAG_IMM32;
  if (tok == '-' || tok == '+' || tir_is_num())
  {
    f.val = tir_num();
    if (f.val < INT32_MIN || f.val > UINT32_MAX)
    {
      f.tag = IROP_TAG_I64;
      f.btype = IROP_BTYPE_INT64;
    }
  }
  else
  {
    if (tok == '*')
    {
      f.lval = 1;
      next();
    }
    if (tir_is("raw"))
    {
      IROperand op;
      unsigned char *p = (unsigned char *)&op;
      next();
      tir_skip('(');
      for (size_t i = 0; i < sizeof op; i++)
      {
        if (i)
          tir_skip(',');
        p[i] = (unsigned char)tir_num();
      }
      tir_skip(')');
      tir_need_vreg(r, irop_get_vreg(op));
      return op;
    }
    tir_ident(b, sizeof b);
    if (!strcmp(b, "none"))
      return IROP_NONE;
    if (tir_try_vreg(b, &f.vreg))
      f.tag = IROP_TAG_VREG;
    else if (!strcmp(b, "vneg"))
    {
      tir_skip('(');
      f.vreg = -(int)tir_num() - 1;
      tir_skip(')');
      f.tag = IROP_TAG_VREG;
    }
    else if (!strcmp(b, "pin"))
    {
      tir_skip('(');
      f.pin = (uint32_t)tir_num();
      tir_skip(')');
      f.tag = IROP_TAG_VREG;
    }
    else if (!strcmp(b, "imm") || !strcmp(b, "i64") || !strcmp(b, "f32") || !strcmp(b, "f64") ||
             !strcmp(b, "stack"))
    {
      tir_skip('(');
      f.val = tir_num();
      tir_opt_vreg(&f);
      f.tag = b[0] == 'i' && b[1] == 'm' ? IROP_TAG_IMM32
              : b[0] == 'i'              ? IROP_TAG_I64
              : b[0] == 's'              ? IROP_TAG_STACKOFF
              : b[1] == '3'              ? IROP_TAG_F32
                                         : IROP_TAG_F64;
      f.btype = f.tag == IROP_TAG_I64   ? IROP_BTYPE_INT64
                : f.tag == IROP_TAG_F32 ? IROP_BTYPE_FLOAT32
                : f.tag == IROP_TAG_F64 ? IROP_BTYPE_FLOAT64
                                        : IROP_BTYPE_INT32;
    }
    else if (!strcmp(b, "sym"))
    {
      char nb[256];
      tir_skip('(');
      tir_ident(nb, sizeof nb);
      f.sym = tir_find_sym(r, nb);
      if (tok == '+' || tok == '-')
        f.val = tir_num();
      tir_opt_vreg(&f);
      f.tag = IROP_TAG_SYMREF;
    }
    else if (!strcmp(b, "cond"))
    {
      char cb[16];
      tir_skip('(');
      tir_ident(cb, sizeof cb);
      tir_skip(')');
      size_t i;
      for (i = 0; i < sizeof tir_conds / sizeof tir_conds[0]; i++)
        if (!strcmp(tir_conds[i].name, cb))
          break;
      if (i == sizeof tir_conds / sizeof tir_conds[0])
        tcc_error("tcc_ir body: '%s' is not a condition", cb);
      f.val = tir_conds[i].tok;
    }
    else if (!strcmp(b, "arg") || !strcmp(b, "call"))
    {
      tir_skip('(');
      int id = (int)tir_num();
      tir_skip(',');
      int n = (int)tir_num();
      tir_skip(')');
      f.val = b[0] == 'a' ? TCCIR_ENCODE_PARAM(id, n) : TCCIR_ENCODE_CALL(id, n);
    }
    else
      tcc_error("tcc_ir body: '%s' is not an operand", b);
  }
  if (tok == ':')
  {
    next();
    tir_read_type(&f);
  }
  tir_read_flags(&f);
  tir_need_vreg(r, f.vreg);
  uint32_t pidx = 0, cidx = 0;
  if (f.tag == IROP_TAG_I64)
    pidx = tcc_ir_pool_add_i64(ir, f.val);
  else if (f.tag == IROP_TAG_F64)
    pidx = tcc_ir_pool_add_f64(ir, (uint64_t)f.val);
  else if (f.tag == IROP_TAG_SYMREF)
    pidx = tcc_ir_pool_add_symref(ir, f.sym, (int32_t)f.val, f.symflags);
  if (f.btype == IROP_BTYPE_STRUCT)
    cidx = tcc_ir_pool_add_ctype(ir, &f.ctype);
  return tir_build(&f, pidx, cidx);
}

static void tir_put(TCCIRState *ir, int op, IROperand *ops, int nops, int slot3)
{
  const int pos = ir->next_instruction_index;
  if (pos >= ir->compact_instructions_size)
  {
    ir->compact_instructions_size <<= 1;
    ir->compact_instructions =
        tcc_hot_realloc(ir->compact_instructions, sizeof(IRQuadCompact) * ir->compact_instructions_size);
  }
  IRQuadCompact *q = &ir->compact_instructions[pos];
  memset(q, 0, sizeof *q);
  q->op = op;
  q->orig_index = pos;
  if (pos > ir->max_orig_index)
    ir->max_orig_index = pos;
  q->operand_base = ir->iroperand_pool_count;
  for (int i = 0; i < nops; i++)
    tcc_ir_pool_add(ir, ops[i]);
  (void)slot3;
  ir->next_instruction_index++;
}

static void tir_read_anon(TirReader *r)
{
  char nb[256];
  tir_ident(nb, sizeof nb);
  if (tok != TOK_STR)
    tir_err("a section name expected");
  char secname[256];
  snprintf(secname, sizeof secname, "%s", (char *)tokc.str.data);
  next();
  int align = (int)tir_num();
  unsigned char *bytes = NULL;
  int n = 0;
  tir_skip('{');
  while (tok != '}')
  {
    if (n)
      tir_skip(',');
    if (tok == '}')
      break;
    bytes = tcc_realloc(bytes, n + 1);
    bytes[n++] = (unsigned char)tir_num();
  }
  tir_skip('}');
  Section *sec = find_section(tcc_state, secname);
  if (align < 1)
    align = 1;
  size_t off = section_add(sec, n ? n : 1, align);
  if (sec->sh_type != SHT_NOBITS && n)
    memcpy(sec->data + off, bytes, n);
  CType t = {0};
  t.t = VT_BYTE;
  Sym *s = get_sym_ref(&t, sec, off, n);
  r->anon_names = tcc_realloc(r->anon_names, sizeof(char *) * (r->nanon + 1));
  r->anon_syms = tcc_realloc(r->anon_syms, sizeof(Sym *) * (r->nanon + 1));
  r->anon_names[r->nanon] = tcc_strdup(nb);
  r->anon_syms[r->nanon++] = s;
  tcc_free(bytes);
}

static void tir_read_directive(TirReader *r)
{
  TCCIRState *ir = r->ir;
  char d[32];
  tir_ident(d, sizeof d);
  if (!strcmp(d, "counts"))
  {
    int t = (int)tir_num();
    tir_skip(',');
    int v = (int)tir_num();
    tir_skip(',');
    int p = (int)tir_num();
    if (t)
      tir_need_vreg(r, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_TEMP, t - 1));
    if (v)
      tir_need_vreg(r, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_VAR, v - 1));
    if (p)
      tir_need_vreg(r, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_PARAM, p - 1));
    /* the writer's file: what it does not say is the default */
    r->written = 1;
    for (int k = 0; tir_ir_name(k); k++)
      tir_ir_set(ir, tir_ir_name(k), 0);
    for (int i = 0; i < ir->next_parameter; i++)
      tcc_ir_vreg_interval_default(&ir->parameters_live_intervals[i]);
    for (int i = 0; i < ir->next_local_variable; i++)
      tcc_ir_vreg_interval_default(&ir->variables_live_intervals[i]);
    for (int i = 0; i < ir->next_temporary_variable; i++)
      tcc_ir_vreg_interval_default(&ir->temporary_variables_live_intervals[i]);
    for (int i = 0; i < ir->parameters_count && ir->param_forms; i++)
      memset(&ir->param_forms[i], 0, sizeof ir->param_forms[i]);
    ir->frame_pad_count = ir->frame_pad_bits_len = 0;
  }
  else if (!strcmp(d, "ir"))
  {
    char k[64];
    while (tok != ';')
    {
      tir_ident(k, sizeof k);
      tir_skip('=');
      if (!tir_ir_set(ir, k, tir_num()))
        tcc_error("tcc_ir body: '.ir %s' is not a fact", k);
    }
  }
  else if (!strcmp(d, "iv"))
  {
    char k[64];
    int32_t v = tir_vreg();
    tir_need_vreg(r, v);
    IRLiveInterval *iv = tcc_ir_vreg_live_interval(ir, v);
    int type = TCCIR_DECODE_VREG_TYPE(v), pos = TCCIR_DECODE_VREG_POSITION(v);
    if (pos >= r->iv_given_n[type])
    {
      int n = pos + 64;
      r->iv_given[type] = tcc_realloc(r->iv_given[type], n);
      memset(r->iv_given[type] + r->iv_given_n[type], 0, n - r->iv_given_n[type]);
      r->iv_given_n[type] = n;
    }
    r->iv_given[type][pos] = 1;
    while (tok != ';')
    {
      tir_ident(k, sizeof k);
      tir_skip('=');
      if (!tir_iv_set(iv, k, tir_num()))
        tcc_error("tcc_ir body: '.iv %s' is not a vreg fact", k);
    }
  }
  else if (!strcmp(d, "pform"))
  {
    int i = (int)tir_num();
    if (i < 0 || i >= ir->parameters_count || !ir->param_forms)
      tcc_error("tcc_ir body: .pform %d: the function has %d parameters", i, ir->parameters_count);
    IRParamForm *pf = &ir->param_forms[i];
    tir_skip(',');
    pf->kind = (uint8_t)tir_num();
    tir_skip(',');
    pf->reg_base = (int8_t)tir_num();
    tir_skip(',');
    pf->vreg = (tok == '-' || tir_is_num()) ? (int32_t)tir_num() : tir_vreg();
    tir_skip(',');
    pf->off = (int32_t)tir_num();
    tir_skip(',');
    pf->words = (int32_t)tir_num();
    tir_skip(',');
    pf->stack_off = (int32_t)tir_num();
    tir_skip(',');
    pf->stack_words = (int32_t)tir_num();
  }
  else if (!strcmp(d, "fobj"))
  {
    int32_t w[FRAME_OBJ_WORDS];
    for (int i = 0; i < FRAME_OBJ_WORDS; i++)
    {
      if (i)
        tir_skip(',');
      w[i] = (int32_t)tir_num();
    }
    if (ir->frame_obj_count >= ir->frame_obj_cap)
    {
      ir->frame_obj_cap = ir->frame_obj_cap ? 2 * ir->frame_obj_cap : 32;
      ir->frame_objs = tcc_realloc(ir->frame_objs, sizeof(int32_t) * FRAME_OBJ_WORDS * ir->frame_obj_cap);
    }
    memcpy(&ir->frame_objs[ir->frame_obj_count++ * FRAME_OBJ_WORDS], w, sizeof w);
  }
  else if (!strcmp(d, "fpad"))
  {
    int start = (int)tir_num();
    tir_skip(',');
    int nbytes = (int)tir_num();
    int words = (nbytes + 7) / 8;
    if (ir->frame_pad_count >= ir->frame_pad_cap)
    {
      ir->frame_pad_cap = ir->frame_pad_cap ? 2 * ir->frame_pad_cap : 8;
      ir->frame_pads = tcc_realloc(ir->frame_pads, sizeof(int32_t) * 3 * ir->frame_pad_cap);
    }
    if (ir->frame_pad_bits_len + words > ir->frame_pad_bits_cap)
    {
      ir->frame_pad_bits_cap = 2 * (ir->frame_pad_bits_len + words) + 16;
      ir->frame_pad_bits = tcc_realloc(ir->frame_pad_bits, ir->frame_pad_bits_cap);
    }
    int32_t *rec = &ir->frame_pads[3 * ir->frame_pad_count++];
    rec[0] = start;
    rec[1] = nbytes;
    rec[2] = ir->frame_pad_bits_len;
    tir_skip('{');
    for (int b = 0; b < words; b++)
    {
      if (b)
        tir_skip(',');
      ir->frame_pad_bits[ir->frame_pad_bits_len++] = (uint8_t)tir_num();
    }
    tir_skip('}');
  }
  else if (!strcmp(d, "sret"))
  {
    int id = (int)tir_num();
    tir_skip(',');
    int size = (int)tir_num();
    tir_skip(',');
    int empty = (int)tir_num();
    tcc_ir_frame_note_sret_call(id, empty ? 0 : size);
  }
  else if (!strcmp(d, "swtab"))
  {
    int t = (int)tir_num();
    if (t != ir->num_switch_tables)
      tcc_error("tcc_ir body: .swtab %d: the tables go in order", t);
    if (ir->num_switch_tables >= ir->switch_tables_capacity)
    {
      ir->switch_tables_capacity = ir->switch_tables_capacity ? 2 * ir->switch_tables_capacity : 4;
      ir->switch_tables = tcc_realloc(ir->switch_tables, sizeof(TCCIRSwitchTable) * ir->switch_tables_capacity);
    }
    TCCIRSwitchTable *tb = &ir->switch_tables[ir->num_switch_tables++];
    memset(tb, 0, sizeof *tb);
    tir_skip(',');
    tb->min_val = tir_num();
    tir_skip(',');
    tb->max_val = tir_num();
    tir_skip(',');
    tb->default_target = (int)tir_num();
    tir_skip('{');
    while (tok != '}')
    {
      if (tb->num_entries)
        tir_skip(',');
      tb->targets = tcc_realloc(tb->targets, sizeof(int) * (tb->num_entries + 1));
      tb->targets[tb->num_entries++] = (int)tir_num();
    }
    tir_skip('}');
  }
  else if (!strcmp(d, "swhead"))
  {
    if (ir->switch_heads_n + 3 > ir->switch_heads_cap)
    {
      ir->switch_heads_cap = ir->switch_heads_cap * 2 + 24;
      ir->switch_heads = tcc_realloc(ir->switch_heads, sizeof(int) * ir->switch_heads_cap);
    }
    for (int i = 0; i < 3; i++)
    {
      if (i)
        tir_skip(',');
      ir->switch_heads[ir->switch_heads_n++] = (int)tir_num();
    }
  }
  else if (!strcmp(d, "fpc"))
  {
    tcc_ir_set_fp_contract(ir, (int)tir_num());
  }
  else if (!strcmp(d, "anon"))
    tir_read_anon(r);
  else if (!strcmp(d, "written"))
  {
    char nb[256];
    tir_ident(nb, sizeof nb);
    tir_find_sym(r, nb)->a.possibly_written = 1;
  }
  else if (!strcmp(d, "init"))
  {
    char nb[256];
    tir_ident(nb, sizeof nb);
    Sym *s = tir_find_sym(r, nb);
    ElfSym *es = elfsym(s);
    Section *sec = es && es->st_shndx != SHN_UNDEF && es->st_shndx < tcc_state->nb_sections
                       ? tcc_state->sections[es->st_shndx]
                       : NULL;
    if (!sec || sec->sh_type == SHT_NOBITS)
      tcc_error("tcc_ir body: .init %s: define it with an initializer (= {0}), and if it is static, "
                "__attribute__((used)): the optimiser defines an unused static at the end of the unit",
                nb);
    unsigned long n = 0;
    tir_skip('{');
    while (tok != '}')
    {
      if (n)
        tir_skip(',');
      int v = (int)tir_num();
      if (n >= es->st_size)
        tcc_error("tcc_ir body: .init %s: more than its %lu bytes", nb, (unsigned long)es->st_size);
      sec->data[es->st_value + n++] = (unsigned char)v;
    }
    tir_skip('}');
  }
  else
    tcc_error("tcc_ir body: '.%s' is not a directive", d);
  tir_skip(';');
}

static int tir_given(TirReader *r, int32_t v)
{
  if (v < 0)
    return 1;
  int type = TCCIR_DECODE_VREG_TYPE(v), pos = TCCIR_DECODE_VREG_POSITION(v);
  return pos < r->iv_given_n[type] && r->iv_given[type][pos];
}

/* The vreg facts tcc_ir_put derives, for the vregs no .iv line describes: a
 * body written by hand. */
static void tir_infer_ivs(TirReader *r)
{
  TCCIRState *ir = r->ir;
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    IROperand d = tcc_ir_op_get_dest(ir, q);
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    const int store = q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC;
    if (irop_config[q->op].has_dest && !store)
    {
      int32_t v = irop_get_vreg(d);
      if (!tir_given(r, v))
      {
        if (d.btype == IROP_BTYPE_FLOAT32 || d.btype == IROP_BTYPE_FLOAT64)
          tcc_ir_vreg_type_set_fp(ir, v, 1, d.btype == IROP_BTYPE_FLOAT64);
        else if (d.btype == IROP_BTYPE_INT64)
          tcc_ir_vreg_type_set_64bit(ir, v);
        if (d.is_complex)
          tcc_ir_vreg_type_set_complex(ir, v);
      }
    }
    if (q->op == TCCIR_OP_LEA && irop_config[q->op].has_src1)
    {
      int32_t v = irop_get_vreg(s1);
      if (!tir_given(r, v))
        tcc_ir_vreg_flag_addrtaken_set(ir, v);
    }
    if (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID)
      ir->leaffunc = 0;
    /* data stored to, or whose address is taken, may change (the frontend's
       possibly_written): global_init_prop would fold its loads otherwise */
    const int nops = irop_config[q->op].has_dest + irop_config[q->op].has_src1 + irop_config[q->op].has_src2;
    for (int k = 0; k < nops; k++)
    {
      IROperand o = ir->iroperand_pool[q->operand_base + k];
      if (irop_get_tag(o) != IROP_TAG_SYMREF)
        continue;
      Sym *sy = irop_get_sym_ex(ir, o);
      const int is_dest = k == 0 && irop_config[q->op].has_dest;
      if (sy && (sy->type.t & VT_BTYPE) != VT_FUNC && (!o.is_lval || is_dest))
        sy->a.possibly_written = 1;
    }
  }
}

/* The body of a function with __attribute__((tcc_ir)), at its '{': read it
 * into ir in place of what the parameters' setup put there.  Leaves the '}'. */
int tcc_ir_tir_load(TCCIRState *ir, Sym *sym)
{
  TirReader r = {0};
  (void)sym;
  r.ir = ir;
  if (tok != '{')
    tir_err("'{' expected");
  next();
  ir->next_instruction_index = 0;
  ir->iroperand_pool_count = 0;
  ir->frame_obj_count = 0;
  ir->leaffunc = 1;
  while (tok != '}')
  {
    if (tok == TOK_EOF)
      tir_err("'}' expected");
    if (tok == '.')
    {
      next();
      tir_read_directive(&r);
      continue;
    }
    /* [index:] OP [flags] operands ; */
    if (tir_is_num())
    {
      int64_t idx = tir_num();
      if (idx != ir->next_instruction_index)
        tcc_error("tcc_ir body: instruction %lld is number %d", (long long)idx, ir->next_instruction_index);
      tir_skip(':');
    }
    char name[64];
    tir_ident(name, sizeof name);
    int op = tir_op_lookup(name);
    if (op < 0)
      tcc_error("tcc_ir body: '%s' is not an IR op", name);
    int target = 0, unreachable = 0, nounroll = 0, align = 0, line = 0, orig = -1;
    if (tok == '[')
    {
      next();
      while (tok != ']')
      {
        char fl[32];
        tir_ident(fl, sizeof fl);
        if (!strcmp(fl, "target"))
          target = 1;
        else if (!strcmp(fl, "unreachable"))
          unreachable = 1;
        else if (!strcmp(fl, "nounroll"))
          nounroll = 1;
        else if (!strcmp(fl, "align"))
          align = 1;
        else if (!strcmp(fl, "line") || !strcmp(fl, "orig"))
        {
          tir_skip('=');
          int v = (int)tir_num();
          if (fl[0] == 'l')
            line = v;
          else
            orig = v;
        }
        else
          tcc_error("tcc_ir body: '%s' is not an instruction flag", fl);
        if (tok == ',')
          next();
      }
      next();
    }
    const IRRegistersConfig cfg = irop_config[op];
    const int want = cfg.has_dest + cfg.has_src1 + cfg.has_src2;
    const int slot3 = tir_slot3(op);
    IROperand ops[4];
    int n = 0;
    while (tok != ';')
    {
      if (n)
        tir_skip(',');
      if (n == 4)
        tir_err("too many operands");
      ops[n++] = tir_read_op(&r);
    }
    next();
    if (n != want + slot3)
      tcc_error("tcc_ir body: %s takes %d operands, not %d", name, want + slot3, n);
    if (slot3 && want != 3)
      tcc_error("tcc_ir body: %s: a fourth operand after fewer than three", name);
    tir_put(ir, op, ops, n, slot3);
    IRQuadCompact *q = &ir->compact_instructions[ir->next_instruction_index - 1];
    q->is_jump_target = target;
    q->unreachable = unreachable;
    q->no_unroll = nounroll;
    q->align_target = align;
    q->line_num = line;
    if (orig >= 0)
    {
      q->orig_index = orig;
      if (orig > ir->max_orig_index)
        ir->max_orig_index = orig;
    }
  }
  if (!r.written)
    tir_infer_ivs(&r);
  for (int i = 0; i < r.nanon; i++)
    tcc_free(r.anon_names[i]);
  tcc_free(r.anon_names);
  tcc_free(r.anon_syms);
  for (int i = 0; i < 8; i++)
    tcc_free(r.iv_given[i]);
  return 0;
}

#endif
