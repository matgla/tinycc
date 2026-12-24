/*
 * Copyright (c) 2026 Mateusz Stadnik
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

/*
 * -Wlifetime: yasc ownership flow, checked on the raw IR.
 *
 * The frontend records what the IR cannot say: which locals and parameters
 * are owned pointers (by vreg), where their scopes end, and which parameters
 * of each call take ownership.  Once the body is parsed, before any pass
 * touches it, one forward dataflow over the CFG follows each owned variable:
 *
 *   uninitialised -> owns (a call's result, any value) or null (0)
 *   owns -> moved (into another owned variable, an owned parameter, an owned
 *           return, owned memory -- `n->next = p` where next is owned), with
 *           "freed" when the parameter is `drop`
 *
 * and reports a moved variable read or moved again (double free), and one
 * that still owns memory when it is assigned again, when its scope ends or
 * at a return.  The state is per path: a join ORs the states, so "owns on one
 * path, moved on another" reads as "may still own".  A branch on `p == 0`
 * takes ownership out of the zero edge, so `if (p) free(p);` is clean.
 *
 * Maybe variables are followed for null the same way, and so are `T * maybe`
 * struct members reached through a pointer variable (`q->next`): each
 * (base, member offset) is one more variable in the dataflow (see "maybe
 * members" below for what sets and forgets one).
 *
 * It runs before the passes so that the diagnostics do not depend on -O:
 * the inliner (-O1+) only adds bodies whose variables are "silent" (their
 * function reports them when it is compiled itself), and an argument bound
 * to an inlined owned parameter is a move like any other.  It reads the IR
 * and changes nothing.
 */

#define USING_GLOBALS
#include "ir.h"
#include "cfg.h"
#include "ssa.h"

/* per-variable state bits; a join ORs them.  Ownership (owned variables): */
#define LT_UNINIT 1
#define LT_OWN 2
#define LT_MOVED 4
#define LT_NULL 8
#define LT_OWNBITS 15
/* nullness (maybe variables, and every pointer value) */
#define LT_N_NULL 16 /* may be null */
#define LT_N_SET 32  /* may be a pointer */
#define LT_NULLBITS (LT_N_NULL | LT_N_SET)
/* out parameters: has *p been written */
#define LT_W_NO 64   /* may still be unwritten */
#define LT_W_YES 128 /* may be written */
#define LT_WBITS (LT_W_NO | LT_W_YES)

int tcc_ir_lt_active(void)
{
  /* -w hides warnings, not the strict lifetime errors */
  return tcc_state->yasc && tcc_state->ir && (tcc_state->warn_lifetime & WARN_ON) &&
         (!tcc_state->warn_none || tcc_state->strict_lifetime);
}

/* Called when a function's IR starts: in yasc with -Wlifetime its pointer
   variables are recorded and the body checked. */
void tcc_ir_lt_begin(TCCIRState *ir)
{
  ir->lt_on = tcc_ir_lt_active();
  tcc_ir_taint_begin(ir);
  tcc_ir_capi_begin(ir);
  tcc_ir_ab_begin(ir);
}

/* grow a record array by doubling when its count reaches a power of two */
static void lt_sobj_pmask(CType *t, int off, uint64_t *mask, int depth);

static void *lt_grow(void *p, int n, int size)
{
  if (n & (n - 1))
    return p;
  return tcc_realloc(p, (n ? 2 * n : 4) * size);
}

/* Recursively record owned pointer/handle members of a `drop struct T *` parameter. */
static void lt_add_drop_members(TCCIRState *ir, int32_t vreg, const CType *stype, int base_off, const char *prefix,
                                int depth)
{
  if (!stype || !stype->ref || depth > 8)
    return;
  for (Sym *f = sym_first(stype->ref); f; f = f->next)
  {
    int fq = type_yasc(&f->type), fh = type_is_handle(&f->type);
    if ((f->type.t & VT_BITFIELD) || (f->v & ~SYM_FIELD) >= SYM_FIRST_ANOM)
      continue;
    if ((f->type.t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT)
    {
      char sub[256];
      const char *fn = get_tok_str(f->v & ~SYM_FIELD, NULL);
      snprintf(sub, sizeof sub, prefix[0] ? "%s.%s" : "%s%s", prefix, fn);
      lt_add_drop_members(ir, vreg, &f->type, base_off + f->c, sub, depth + 1);
      continue;
    }
    if (!(fq & YASC_OWNED) || (fq & YASC_UNCHECKED) || ((f->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR && !fh))
      continue;
    ir->lt_dmembers = lt_grow(ir->lt_dmembers, ir->lt_nb_dmembers, sizeof(IRLtMember));
    IRLtMember *m = &ir->lt_dmembers[ir->lt_nb_dmembers++];
    m->vreg = vreg;
    m->offset = m->foff = base_off + f->c;
    m->tok = f->v & ~SYM_FIELD;
    m->owned = LT_MEMBER_OWNED | ((fq & YASC_MAYBE) ? 0 : LT_MEMBER_NOTMAYBE) | (fh ? LT_MEMBER_HANDLE : 0);
    m->esize = 0;
    if (prefix[0])
    {
      char full[300];
      snprintf(full, sizeof full, "%s.%s", prefix, get_tok_str(m->tok, NULL));
      m->ntok = tok_alloc_const(full);
    }
    else
      m->ntok = 0;
  }
}

/* a struct (*esize 0), or an array of structs (*esize: an element's size) */
static int lt_struct_or_array(CType *t, int *esize)
{
  int al;
  *esize = 0;
  if ((t->t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT)
    return 1;
  if ((t->t & VT_ARRAY) && !(t->t & VT_VLA) && t->ref && (t->ref->type.t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT)
    return (*esize = type_size(&t->ref->type, &al)) > 0;
  return 0;
}

/* a pointer local or parameter: owned ones are followed for ownership,
   maybe ones for null, and plain ones may never hold null */
void tcc_ir_lt_add_var(TCCIRState *ir, int32_t vreg, Sym *sym)
{
  IRLtVar *v;
  int q = type_yasc(&sym->type), handle = type_is_handle(&sym->type);
  /* a local struct, or array of them: their maybe members are followed
     (`s.next`, `a[1].next`) */
  int esize;
  /* a local array or struct: its name, for messages about its memory */
  if (((sym->type.t & VT_ARRAY) || (sym->type.t & VT_BTYPE) == VT_STRUCT) && (sym->r & VT_VALMASK) == VT_LOCAL &&
      !(sym->v & SYM_FIELD) && (sym->v & ~SYM_STRUCT) < SYM_FIRST_ANOM && ir->lt_nb_fnames < 256)
  {
    ir->lt_fnames = lt_grow(ir->lt_fnames, 2 * ir->lt_nb_fnames, sizeof(int32_t));
    ir->lt_fnames[2 * ir->lt_nb_fnames] = (int32_t)sym->c;
    ir->lt_fnames[2 * ir->lt_nb_fnames + 1] = sym->v;
    ir->lt_nb_fnames++;
  }
  if (lt_struct_or_array(&sym->type, &esize) && (sym->r & VT_VALMASK) == VT_LOCAL && ((sym->r & VT_LVAL) || esize) &&
      !(sym->v & SYM_FIELD) && (sym->v & ~SYM_STRUCT) < SYM_FIRST_ANOM)
  {
    int align, size = type_size(&sym->type, &align);
    if (size > 0)
    {
      ir->lt_fobjs = lt_grow(ir->lt_fobjs, ir->lt_nb_fobjs, 5 * sizeof(int));
      int *o = &ir->lt_fobjs[5 * ir->lt_nb_fobjs++];
      o[0] = (int)sym->c, o[1] = size, o[2] = sym->v, o[3] = tcc_state->in_inline_expansion != 0, o[4] = esize;
    }
    return;
  }
  /* an int local or parameter: its name, should it index an array (`a[i]`) */
  {
    int bt = sym->type.t & VT_BTYPE;
    if (vreg >= 0 && !handle && !(sym->type.t & VT_ARRAY) &&
        (bt == VT_BYTE || bt == VT_SHORT || bt == VT_INT || bt == VT_LLONG || bt == VT_BOOL) &&
        (sym->v & ~SYM_STRUCT) < SYM_FIRST_ANOM && ir->lt_nb_inames < 256)
    {
      ir->lt_inames = lt_grow(ir->lt_inames, 2 * ir->lt_nb_inames, sizeof(int32_t));
      ir->lt_inames[2 * ir->lt_nb_inames] = vreg;
      ir->lt_inames[2 * ir->lt_nb_inames + 1] = sym->v;
      ir->lt_nb_inames++;
    }
  }
  if (vreg < 0 || ((sym->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR && !handle))
    return;
  ir->lt_vars = lt_grow(ir->lt_vars, ir->lt_nb_vars, sizeof(IRLtVar));
  v = &ir->lt_vars[ir->lt_nb_vars++];
  memset(v, 0, sizeof *v); /* lt_grow's memory is whatever was there */
  v->vreg = vreg;
  v->tok = sym->v;
  v->line = file ? file->line_num : 0;
  v->silent = tcc_state->in_inline_expansion != 0;
  v->untracked = 0;
  v->implicit_view = 0;
  /* a pointer declared in regular C (no owned or view: yasc forbids that) is
     unchecked: a view nothing is checked on (docs/yasc/modules.md, "Legacy
     C"); without the mark (a unit with no yasc file), `view maybe` */
  if (q & YASC_UNCHECKED)
    q |= YASC_VIEW;
  else if (!(q & (YASC_OWNED | YASC_VIEW)) && !handle)
  {
    q |= YASC_VIEW | YASC_MAYBE;
    /* in a yasc unit a plain pointer was an error already (error recovery
       goes on after it): nothing more is said of it */
    if (tcc_yasc_unit(tcc_state))
      v->silent = 1;
  }
  v->outarg = ((q | (sym->type.ref ? type_yasc(&sym->type.ref->type) : 0)) & YASC_OUT) != 0;
  v->out_maybe = 0;
  v->out_len = 0;
  /* out: *p must be written, and not read first -- `out T **p` too, whose
     out sits on the pointer p points at (the first '*' parsed) */
  v->kind = (q & YASC_OWNED ? LTV_OWNED : 0) | (q & YASC_MAYBE ? LTV_MAYBE : 0) |
            ((q & YASC_OUT) || (v->outarg && TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM) ? LTV_OUT : 0) |
            ((q & (YASC_OWNED | YASC_TAKEN)) == (YASC_OWNED | YASC_TAKEN) && !(q & YASC_UNCHECKED) ? LTV_TAKEN : 0) |
            (handle ? LTV_HANDLE : 0) |
            (sym->type.ref && !(sym->type.ref->type.t & VT_CONSTANT) ? LTV_MUT : 0);
  /* `inout T *p` as declared: a view (not owned, out, drop or regular C)
     whose target is not const -- yasc_param_access makes an `in` one const */
  v->inout = TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM && !v->silent && !handle && !v->outarg &&
             tcc_yasc_unit(tcc_state) && (sym->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && sym->type.ref &&
             (type_yasc(&sym->type) & (YASC_VIEW | YASC_OWNED | YASC_UNCHECKED | YASC_OUT | YASC_DROP)) == YASC_VIEW &&
             !(sym->type.ref->type.t & VT_CONSTANT) && (sym->type.ref->type.t & VT_BTYPE) != VT_FUNC &&
             !type_pointee_owned(&sym->type);
  /* 2: a struct or union -- one member written, another read, is not out */
  if (v->inout && (sym->type.ref->type.t & VT_BTYPE) == VT_STRUCT)
    v->inout = 2;
  v->arg_report = 0;
  v->arg_index = -1;
  v->arg_drop = 0;
  v->arg_callee = 0;
  v->dealloc = type_dealloc(&sym->type);
  v->no_leak = 0;
  /* -fyasc-facts: an exclusive parameter (O4) */
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM && !v->silent && tcc_state->yasc_facts &&
      tcc_state->strict_lifetime && tcc_state->optimize && ir->yf_nb_excl < 8 &&
      (sym->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && !(type_yasc(&sym->type) & YASC_UNCHECKED) &&
      ((type_yasc(&sym->type) & (YASC_RESTRICT | YASC_VIEW)) == (YASC_RESTRICT | YASC_VIEW) ||
       (type_yasc(&sym->type) & YASC_OWNED)))
    ir->yf_excl[ir->yf_nb_excl++] = vreg;
  /* a checked `struct T * view` parameter: its struct's owned members are
     checked where the function returns; `drop`: they must be released.  A
     read-only one (in, the default, or const) too: it cannot give a member
     a new value, so a member freed or moved through it is left dangling. */
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM && !v->silent && sym->type.ref &&
      (sym->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && (q & YASC_VIEW) &&
      !(type_yasc(&sym->type) & (YASC_UNCHECKED | YASC_OWNED | YASC_OUT)) && (type_yasc(&sym->type) & YASC_VIEW) &&
      (((sym->type.ref->type.t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT && !type_pointee_owned(&sym->type)) ||
       ((sym->type.ref->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR &&
        (type_yasc(&sym->type.ref->type) & YASC_OWNED) && !(type_yasc(&sym->type.ref->type) & YASC_UNCHECKED))))
  {
    int drop = (type_yasc(&sym->type) & YASC_DROP) != 0;
    int ro = (sym->type.ref->type.t & VT_CONSTANT) != 0;
    ir->lt_selfp = lt_grow(ir->lt_selfp, ir->lt_nb_selfp, 2 * sizeof(int32_t));
    ir->lt_selfp[2 * ir->lt_nb_selfp] = vreg;
    ir->lt_selfp[2 * ir->lt_nb_selfp + 1] = drop | ro << 1; /* bit 1: its target is read-only */
    ir->lt_nb_selfp++;
    if (drop && (sym->type.ref->type.t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT && sym->type.ref->type.ref)
      lt_add_drop_members(ir, vreg, &sym->type.ref->type, 0, "", 0);
  }
  /* a restrict local: its borrow is checked while it is in use */
  if ((type_yasc(&sym->type) & YASC_RESTRICT) && TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR && !v->silent)
  {
    ir->lt_rlocals = lt_grow(ir->lt_rlocals, 2 * ir->lt_nb_rlocals, sizeof(int32_t));
    ir->lt_rlocals[2 * ir->lt_nb_rlocals] = vreg;
    ir->lt_rlocals[2 * ir->lt_nb_rlocals + 1] = sym->v;
    ir->lt_nb_rlocals++;
  }
}

static void lt_add_event(TCCIRState *ir, int var, int line)
{
  IRLtEvent *e;
  ir->lt_events = lt_grow(ir->lt_events, ir->lt_nb_events, sizeof(IRLtEvent));
  e = &ir->lt_events[ir->lt_nb_events++];
  e->idx = ir->next_instruction_index;
  e->var = var;
  e->line = line;
}

/* the jump about to be emitted is a `return` */
void tcc_ir_lt_return(TCCIRState *ir, int line)
{
  lt_add_event(ir, LT_EV_RETURN, line);
}

/* `!T`: the RETURNVALUE just emitted is an error exit */
/* the return just emitted, in a function whose result a parameter chooses:
   KIND (TCC_SEL_RET_*) of value, PVREG that parameter (lt_sel_return) */
void tcc_ir_lt_sel_return(TCCIRState *ir, int kind, int32_t pvreg)
{
  int i = ir->next_instruction_index - 1;
  if (i < 0 || ir->compact_instructions[i].op != TCCIR_OP_RETURNVALUE)
    return;
  ir->lt_selrets = tcc_realloc(ir->lt_selrets, 3 * (ir->lt_nb_selrets + 1) * sizeof(int32_t)); /* a few per function */
  int32_t *r = &ir->lt_selrets[3 * ir->lt_nb_selrets++];
  r[0] = i, r[1] = kind, r[2] = pvreg;
}

void tcc_ir_lt_error_return(TCCIRState *ir)
{
  int i = ir->next_instruction_index - 1;
  if (i < 0 || ir->compact_instructions[i].op != TCCIR_OP_RETURNVALUE)
    return;
  ir->lt_errrets = lt_grow(ir->lt_errrets, ir->lt_nb_errrets, sizeof(int32_t));
  ir->lt_errrets[ir->lt_nb_errrets++] = i;
}

/* the frontend's mark: &x, or captured by a nested function, which may
   read or set it behind the analysis */
static int lt_vreg_addrtaken(TCCIRState *ir, int32_t vreg)
{
  IRLiveInterval *iv = tcc_ir_try_get_live_interval(ir, vreg);
  return iv && iv->addrtaken;
}

static int lt_var_by_vreg(const TCCIRState *ir, int32_t vreg)
{
  for (int i = 0; i < ir->lt_nb_vars; i++)
    if (ir->lt_vars[i].vreg == vreg)
      return i;
  return -1;
}

static int lt_self_kind(Sym *pa);

/* yasc: the local of VREG, a `view maybe` while its body was parsed, is a
   plain pointer the body owns, an error already (plain_param.c): nothing
   more is said of it */
void tcc_ir_lt_silence(TCCIRState *ir, int32_t vreg)
{
  int v = ir && ir->lt_on && vreg >= 0 ? lt_var_by_vreg(ir, vreg) : -1;
  if (v >= 0)
    ir->lt_vars[v].silent = 1;
}

/* the local of VREG is a yasc local whose pointer said nothing: a view that
   is never null.  Null stored into it says `* maybe`. */
void tcc_ir_lt_implicit_view(TCCIRState *ir, int32_t vreg)
{
  int v = ir && ir->lt_on && vreg >= 0 ? lt_var_by_vreg(ir, vreg) : -1;
  if (v >= 0)
    ir->lt_vars[v].implicit_view = 1;
}


/* An inlined callee's parameter: what the body does with it is the callee's
   to report; the argument stored into it is the caller's, as for a call. */
void tcc_ir_lt_inline_param(TCCIRState *ir, int32_t vreg, Sym *callee, int index)
{
  int v = vreg >= 0 ? lt_var_by_vreg(ir, vreg) : -1;
  /* the outermost inlined call's parameters, for its borrowing-struct result */
  if (!tcc_state->in_inline_expansion && index >= 0 && index < YASC_BORROWS_MAX_PARAMS)
    ir->lt_ip_var[index] = v;
  if (v < 0)
    return;
  ir->lt_vars[v].silent = 1;
  ir->lt_vars[v].arg_index = index;
  ir->lt_vars[v].arg_callee = callee ? callee->v : 0;
  ir->lt_vars[v].arg_drop = 0;
  /* a self parameter: binding the argument is the handing over */
  if (callee && index >= 0 && (callee->type.t & VT_BTYPE) == VT_FUNC && callee->type.ref)
  {
    Sym *pa = sym_first(callee->type.ref);
    for (int k = 0; pa && k < index; k++)
      pa = pa->next;
    int sk = pa ? lt_self_kind(pa) : 0;
    ir->lt_vars[v].arg_drop = pa && (type_yasc(&pa->type) & YASC_DROP) != 0;
    if (pa && (pa->yasc & YASC_PARAM_OUTMAYBE) && ir->lt_vars[v].outarg)
      ir->lt_vars[v].out_maybe = 1; /* binding the argument may leave it unwritten */
    if (pa && !ir->lt_vars[v].outarg && !(pa->yasc & YASC_PARAM_OUTMAYBE) && !type_pointee_owned(&pa->type))
    {
      int pq = type_yasc(&pa->type);
      if ((pq & YASC_VIEW) && !(pq & (YASC_UNCHECKED | YASC_OWNED | YASC_DROP | YASC_OUT)) &&
          (pa->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR)
        ir->lt_vars[v].yread_arg = 1;
    }
    if (sk)
    {
      ir->lt_iself = lt_grow(ir->lt_iself, ir->lt_nb_iself, 3 * sizeof(int32_t));
      ir->lt_iself[3 * ir->lt_nb_iself] = vreg;
      ir->lt_iself[3 * ir->lt_nb_iself + 1] = sk;
      ir->lt_iself[3 * ir->lt_nb_iself + 2] = callee->v;
      ir->lt_nb_iself++;
    }
  }
  /* the call is itself in an inlined body: that body's function reports it */
  ir->lt_vars[v].arg_report = !tcc_state->in_inline_expansion;
}

/* the result variable of an inlined call: a silent pointer variable */
static int lt_result_var(TCCIRState *ir, int32_t vreg, int kind)
{
  IRLtVar *v;
  ir->lt_vars = lt_grow(ir->lt_vars, ir->lt_nb_vars, sizeof(IRLtVar));
  v = &ir->lt_vars[ir->lt_nb_vars++];
  memset(v, 0, sizeof *v);
  v->vreg = vreg;
  v->silent = 1;
  v->kind = kind;
  v->arg_index = -1;
  return ir->lt_nb_vars - 1;
}

/* An inlined call's result variable (-O1+, outermost), at the end of the
   body: a `T * maybe` result may be null where the caller uses it, whatever
   the body returned, and a view result borrows what the parameters it
   borrows from (`borrows(s)`, or all of them) were bound to -- as for a call
   that is not inlined, so that the diagnostics do not depend on -O.  It is
   silent; its value dereferenced is reported as a value with no name. */
void tcc_ir_lt_inline_result(TCCIRState *ir, int32_t vreg, Sym *ftype)
{
  int rq, bw, var = -1, n = 0;
  if (!ir || !ir->lt_on || vreg < 0 || !ftype || (ftype->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR)
    return;
  rq = type_yasc(&ftype->type);
  if (rq & YASC_UNCHECKED)
    return;
  if ((rq & YASC_MAYBE) || (rq & YASC_OWNED) || !(rq & (YASC_OWNED | YASC_VIEW)))
  {
    var = lt_result_var(ir, vreg,
                        ((rq & YASC_OWNED) ? LTV_OWNED : 0) | ((rq & YASC_MAYBE) || !(rq & (YASC_OWNED | YASC_VIEW)) ? LTV_MAYBE : 0) |
                            LTV_RESULT);
    lt_add_event(ir, LT_EV_RESULT(var), file ? file->line_num : 0);
  }
  if (var >= 0 && ((rq & YASC_MAYBE) || !(rq & (YASC_OWNED | YASC_VIEW))))
  {
    int k = 0;
    for (Sym *pa = sym_first(ftype); pa && k < YASC_BORROWS_MAX_PARAMS; pa = pa->next, k++)
    {
      int pq = type_yasc(&pa->type);
      int ip = ir->lt_ip_var[k];
      if (ip >= 0 && (pq & (YASC_OWNED | YASC_TAKEN)) == (YASC_OWNED | YASC_TAKEN) && !(pq & YASC_UNCHECKED))
      {
        ir->lt_itakes = lt_grow(ir->lt_itakes, ir->lt_nb_itakes, 2 * sizeof(int32_t));
        ir->lt_itakes[2 * ir->lt_nb_itakes] = ip;
        ir->lt_itakes[2 * ir->lt_nb_itakes + 1] = var;
        ir->lt_nb_itakes++;
      }
    }
  }
  bw = (rq & YASC_VIEW) ? (int)(type_borrows(&ftype->type) & YASC_BORROWS_ARGS) : 0;
  if (!bw)
    return;
  if (var < 0)
    var = lt_result_var(ir, vreg, 0);
  ir->lt_pres = lt_grow(ir->lt_pres, ir->lt_nb_pres, (2 + YASC_BORROWS_MAX_PARAMS) * sizeof(int32_t));
  int32_t *r = &ir->lt_pres[(2 + YASC_BORROWS_MAX_PARAMS) * ir->lt_nb_pres++];
  r[0] = var;
  for (int k = 0; k < YASC_BORROWS_MAX_PARAMS; k++)
    if ((bw >> k) & 1)
      r[2 + n++] = ir->lt_ip_var[k];
  r[1] = n;
}


/* An inlined call's result (-O1+, outermost) at frame offset LOC, of
   function type FTYPE: a borrowing struct borrows what the parameters its
   type names (`struct T borrows(src)`) were bound to -- as the call's result
   would, so that the diagnostics do not depend on -O.  The result's place
   is followed as a local struct (silent: it has no name). */
void tcc_ir_lt_inline_sresult(TCCIRState *ir, int loc, Sym *ftype, Sym *callee)
{
  int code, n = 0, k;
  int32_t *r;
  if (!ftype || !callee || !yasc_borrowing_struct(&ftype->type) || (code = yasc_struct_result_code(callee->v)) <= 0)
    return;
  code &= YASC_BORROWS_ARGS;
  for (k = 0; k < ir->lt_nb_sobjs && ir->lt_sobjs[k].off != loc; k++)
    ;
  if (k == ir->lt_nb_sobjs)
  {
    int al, size = type_size(&ftype->type, &al);
    uint64_t mask = 0;
    if (size <= 0 || size > 256 || ir->lt_nb_sobjs >= 32)
      return;
    lt_sobj_pmask(&ftype->type, 0, &mask, 0);
    if (!mask)
      return;
    ir->lt_sobjs = lt_grow(ir->lt_sobjs, ir->lt_nb_sobjs, sizeof(IRLtSobj));
    IRLtSobj *o = &ir->lt_sobjs[ir->lt_nb_sobjs++];
    o->off = loc, o->size = size, o->tok = 0, o->pmask = mask, o->silent = 1;
    o->member_of = o->member_size = 0;
  }
  ir->lt_sres = lt_grow(ir->lt_sres, ir->lt_nb_sres, 7 * sizeof(int32_t));
  r = &ir->lt_sres[7 * ir->lt_nb_sres++];
  r[0] = ir->next_instruction_index;
  r[1] = loc;
  for (k = 0; k < YASC_BORROWS_MAX_PARAMS; k++)
    if ((code >> k) & 1)
    {
      if (n == 4)
      {
        n = -1;
        break;
      }
      r[3 + n++] = ir->lt_ip_var[k];
    }
  r[2] = n;
}

/* The scope that declared the symbols from `top` down to `bottom` (not
   included) ends here, or is left by break/continue. */
void tcc_ir_lt_scope_end(TCCIRState *ir, Sym *top, Sym *bottom)
{
  if (!ir || !ir->lt_nb_vars)
    return;
  for (Sym *s = top; s && s != bottom; s = s->prev)
  {
    int var;
    if (s->vreg >= 0 && (var = lt_var_by_vreg(ir, s->vreg)) >= 0)
      lt_add_event(ir, var, file ? file->line_num : 0);
  }
}

static IRLtCall *lt_call(TCCIRState *ir, int call_id)
{
  if (call_id < 0)
    return NULL;
  if (call_id >= ir->lt_nb_calls)
  {
    int n = call_id + 16;
    ir->lt_calls = tcc_realloc(ir->lt_calls, n * sizeof(IRLtCall));
    memset(ir->lt_calls + ir->lt_nb_calls, 0, (n - ir->lt_nb_calls) * sizeof(IRLtCall));
    ir->lt_nb_calls = n;
  }
  return &ir->lt_calls[call_id];
}

/* -fyasc-facts (S4).  From the callee's declared yasc parameter types --
 * the contract the view-escape check holds its body to in the safe default:
 * a `view` (or borrows) parameter does not escape the call unless the
 * result says it points into it (borrows(...), a borrowing struct). */
/* The IR keeps 16 bits of a call id (TCCIR_ENCODE_CALL / _PARAM): past
   that, a decoded id names an earlier call too, so a function with more
   calls than that takes no facts (yf_lookup) */
#define YF_CALL_ID_MAX 0xFFFF

static const IRYfCall *yf_lookup(const TCCIRState *ir, int call_id)
{
  if (call_id < 0 || call_id >= ir->yf_nb_calls || ir->next_call_id > YF_CALL_ID_MAX + 1 ||
      !ir->yf_calls[call_id].noted)
    return NULL;
  return &ir->yf_calls[call_id];
}

void tcc_ir_yf_note_call(TCCIRState *ir, int call_id, Sym *ftype)
{
  uint32_t noescape = 0, readonly = 0, through_result = 0, drop = 0;
  int i = 0, rq = type_yasc(&ftype->type);
  if (call_id < 0 || call_id > YF_CALL_ID_MAX)
    return;
  if ((rq & YASC_VIEW) && !(rq & YASC_UNCHECKED))
    through_result = (uint32_t)type_borrows(&ftype->type) & YASC_BORROWS_ARGS;
  if (yasc_borrowing_struct(&ftype->type))
    through_result = ~0u; /* a borrowing struct result: what it borrows is not said here */
  for (Sym *pa = sym_first(ftype); pa && i < 32; pa = pa->next, i++)
  {
    int q = type_yasc(&pa->type);
    if ((pa->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && (q & (YASC_OWNED | YASC_DROP)) == (YASC_OWNED | YASC_DROP) &&
        !(q & YASC_UNCHECKED) && !(q & YASC_TAKEN))
      drop |= 1u << i;
    if ((pa->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !(q & YASC_VIEW) || (q & (YASC_OWNED | YASC_UNCHECKED)) ||
        ((through_result >> i) & 1))
      continue;
    noescape |= 1u << i;
    if (pa->type.ref && (pa->type.ref->type.t & VT_CONSTANT))
      readonly |= 1u << i;
  }
  if (call_id >= ir->yf_nb_calls)
  {
    int n = call_id + 16;
    ir->yf_calls = tcc_realloc(ir->yf_calls, n * sizeof(IRYfCall));
    memset(ir->yf_calls + ir->yf_nb_calls, 0, (n - ir->yf_nb_calls) * sizeof(IRYfCall));
    ir->yf_nb_calls = n;
  }
  ir->yf_calls[call_id].noescape = noescape;
  ir->yf_calls[call_id].readonly = readonly;
  ir->yf_calls[call_id].drop = drop;
  /* an owned result is new memory; takes(p) hands back what p owned */
  ir->yf_calls[call_id].fresh = (ftype->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && (rq & YASC_OWNED) &&
                                !(rq & YASC_UNCHECKED) && !(rq & YASC_TAKEN);
  ir->yf_calls[call_id].noted = 1;
}

int tcc_ir_yf_param(const TCCIRState *ir, int call_id, int pidx, int *readonly)
{
  const IRYfCall *y = yf_lookup(ir, call_id);
  if (!y)
    return 0;
  /* the struct-return buffer is IR parameter 0 */
  if (call_id < ir->sret_calls_size && ir->sret_calls[call_id])
    pidx--;
  if (pidx < 0 || pidx >= 32 || !((y->noescape >> pidx) & 1))
    return 0;
  if (readonly)
    *readonly = (y->readonly >> pidx) & 1;
  return 1;
}

int tcc_ir_yf_param_drop(const TCCIRState *ir, int call_id, int pidx)
{
  const IRYfCall *y = yf_lookup(ir, call_id);
  if (!y)
    return 0;
  if (call_id < ir->sret_calls_size && ir->sret_calls[call_id])
    pidx--;
  return pidx >= 0 && pidx < 32 && ((y->drop >> pidx) & 1);
}

int tcc_ir_yf_result_fresh(const TCCIRState *ir, int call_id)
{
  const IRYfCall *y = yf_lookup(ir, call_id);
  return y && y->fresh;
}

/* ---- -fyasc-facts (S4, O4 and O2): exclusive parameters, fresh results -----
 *
 * A `T * restrict view` or `T * owned` parameter P: nothing else the caller
 * has reaches what P points to while this call runs (the caller's S3 checks,
 * the move).  Inside the function, the pointers into that object are the
 * values derived from P (copies, P + n) -- as long as none of them leaves:
 * every use of such a value must be a memory access through it, a
 * comparison, a parameter that does not escape (tcc_ir_yf_param) or another
 * derivation; otherwise the fact is dropped for the function.  Flow-
 * insensitive over the flat IR (vars and params have several defs):
 *   m: may be derived from P (any def derives from it),
 *   d: is derived from P (every def derives from d; P's entry value is).
 * A load through a base in d and a store through a base not in m (or the
 * other way round) cannot touch the same memory.
 *
 * O2: a call's `owned` result is the same kind of root -- new memory that
 * nothing older points into -- and handing it to a `drop` parameter (free)
 * is a use that keeps it in: the callee destroys it, and the lifetime check
 * forbids using it after. */
typedef struct YfAlias
{
  int n;          /* exclusive parameters kept */
  uint8_t *m[8], *d[8];
  int nvar, ntemp, nparam;
} YfAlias;

static int yfa_idx(const YfAlias *a, int32_t vr)
{
  if (vr < 0)
    return -1;
  int t = TCCIR_DECODE_VREG_TYPE(vr), p = TCCIR_DECODE_VREG_POSITION(vr);
  if (t == TCCIR_VREG_TYPE_VAR)
    return p < a->nvar ? p : -1;
  if (t == TCCIR_VREG_TYPE_TEMP)
    return p < a->ntemp ? a->nvar + p : -1;
  if (t == TCCIR_VREG_TYPE_PARAM)
    return p < a->nparam ? a->nvar + a->ntemp + p : -1;
  return -1;
}

static int yfa_derives(int op)
{
  return op == TCCIR_OP_ASSIGN || op == TCCIR_OP_LEA || op == TCCIR_OP_ADD || op == TCCIR_OP_SUB;
}

/* operand O read as a value (not memory through it) */
static int yfa_val(const YfAlias *a, IROperand o)
{
  /* a VREG operand, or a variable's own slot named in place (lval STACKOFF:
     irop_is_vreg_value); a frame address has no vreg */
  if (irop_is_none(o) || !irop_is_vreg_value(o))
    return -1;
  return yfa_idx(a, irop_get_vreg(o));
}

/* every phi (SSA: a VAR's values meet at joins in IRSSAState.block_phis,
   outside the instruction array; flat IR: none) */
#define YFA_FOR_PHI(ssa, ph)                                                                                         \
  for (int b_ = 0; (ssa) && b_ < (ssa)->cfg->num_blocks; b_++)                                                       \
    for (IRPhiNode *ph = (ssa)->block_phis[b_]; ph; ph = ph->next)

static void yfa_build(TCCIRState *ir, struct IRSSAState *ssa, YfAlias *a)
{
  int n = ir->next_instruction_index;
  memset(a, 0, sizeof *a);
  a->nvar = ir->next_local_variable, a->ntemp = ir->next_temporary_variable, a->nparam = ir->next_parameter;
  if (ssa && ssa->cfg && TCCIR_DECODE_VREG_POSITION(ssa->next_ssa_vreg) > a->ntemp)
    a->ntemp = TCCIR_DECODE_VREG_POSITION(ssa->next_ssa_vreg);
  if (ssa && (!ssa->cfg || !ssa->block_phis))
    ssa = NULL;
  int nv = a->nvar + a->ntemp + a->nparam + 1;
  /* the roots: exclusive parameters (O4), then fresh owned call results (O2:
     new memory nothing older points into), 8 at most */
  int32_t root[8];
  int root_def[8], nroot = 0;
  for (int e = 0; e < ir->yf_nb_excl && nroot < 8; e++)
    root[nroot] = ir->yf_excl[e], root_def[nroot++] = -1;
  for (int i = 0; i < n && nroot < 8; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_FUNCCALLVAL ||
        !tcc_ir_yf_result_fresh(ir, TCCIR_DECODE_CALL_ID((uint32_t)tcc_ir_op_src2_imm(ir, q))))
      continue;
    IROperand dst = tcc_ir_op_get_dest(ir, q);
    if (!dst.is_lval && irop_dest_defines_vreg(dst) && irop_get_vreg(dst) >= 0)
      root[nroot] = irop_get_vreg(dst), root_def[nroot++] = i;
  }
  for (int e = 0; e < nroot; e++)
  {
    int pi = yfa_idx(a, root[e]), ok = 1;
    if (pi < 0)
      continue;
    uint8_t *m = tcc_mallocz(nv), *d;
    m[pi] = 1;
    /* m: closure over copies and arithmetic */
    for (int changed = 1; changed;)
    {
      changed = 0;
      for (int i = 0; i < n; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        if (!yfa_derives(q->op) || !irop_config[q->op].has_dest)
          continue;
        IROperand dst = tcc_ir_op_get_dest(ir, q);
        int di = irop_dest_defines_vreg(dst) ? yfa_idx(a, irop_get_vreg(dst)) : -1, s1, s2;
        if (di < 0 || m[di])
          continue;
        s1 = yfa_val(a, tcc_ir_op_get_src1(ir, q));
        s2 = irop_config[q->op].has_src2 ? yfa_val(a, tcc_ir_op_get_src2(ir, q)) : -1;
        if ((s1 >= 0 && m[s1]) || (s2 >= 0 && m[s2]))
          m[di] = 1, changed = 1;
      }
      /* a phi with an operand in m may be that operand */
      YFA_FOR_PHI(ssa, ph)
      {
        int di = yfa_idx(a, ph->dest_vreg);
        if (di < 0 || m[di])
          continue;
        for (int k = 0; k < ph->num_operands; k++)
        {
          int si = yfa_idx(a, ph->operands[k].vreg);
          if (si >= 0 && m[si])
          {
            m[di] = 1, changed = 1;
            break;
          }
        }
      }
    }
    /* every use of a value in m keeps it in */
    for (int i = 0; i < n && ok; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *rc = &irop_config[q->op];
      IROperand ops[3] = {rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none(),
                          rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none(),
                          rc->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none()};
      if (q->op == TCCIR_OP_NOP)
        continue;
      if (tcc_ir_op_has_value_slot3(q->op) || q->op == TCCIR_OP_SELECT || q->op == TCCIR_OP_LOAD_INDEXED ||
          q->op == TCCIR_OP_STORE_INDEXED)
      {
        /* the fourth operand (an index, an accumulator, a select arm) */
        IROperand x = ir->iroperand_pool[q->operand_base + (rc->has_dest + rc->has_src1 + rc->has_src2)];
        int xi = yfa_idx(a, irop_get_vreg(x));
        if (xi >= 0 && m[xi] && irop_is_vreg_value(x))
          ok = 0;
      }
      for (int k = 0; k < 3 && ok; k++)
      {
        IROperand o = ops[k];
        int vi = irop_is_none(o) ? -1 : yfa_idx(a, irop_get_vreg(o)), ro = 0;
        if (vi < 0 || !m[vi])
          continue;
        if (o.is_lval && !irop_is_vreg_value(o))
          continue; /* memory through it */
        if (k == 0 && irop_dest_defines_vreg(o))
          continue; /* its definition */
        if ((q->op == TCCIR_OP_LOAD_INDEXED && k == 1) || (q->op == TCCIR_OP_STORE_INDEXED && k == 0))
          continue; /* an indexed access's base */
        if (q->op == TCCIR_OP_CMP || q->op == TCCIR_OP_TEST_ZERO)
          continue;
        if (yfa_derives(q->op) && k > 0)
          continue; /* derives the dest, which is in m */
        if (q->op == TCCIR_OP_FUNCPARAMVAL && k == 1)
        {
          /* a parameter that does not escape it, or one that destroys it */
          uint32_t enc = (uint32_t)tcc_ir_op_src2_imm(ir, q);
          if (tcc_ir_yf_param(ir, TCCIR_DECODE_CALL_ID(enc), TCCIR_DECODE_PARAM_IDX(enc), &ro) ||
              tcc_ir_yf_param_drop(ir, TCCIR_DECODE_CALL_ID(enc), TCCIR_DECODE_PARAM_IDX(enc)))
            continue;
        }
        ok = 0;
      }
    }
    if (!ok)
    {
      tcc_free(m);
      continue;
    }
    /* d: the members of m every def of which derives from d */
    d = tcc_malloc(nv);
    memcpy(d, m, nv);
    for (int changed = 1; changed;)
    {
      changed = 0;
      for (int i = 0; i < n; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        if (!irop_config[q->op].has_dest || q->op == TCCIR_OP_NOP)
          continue;
        IROperand dst = tcc_ir_op_get_dest(ir, q);
        int di = irop_dest_defines_vreg(dst) ? yfa_idx(a, irop_get_vreg(dst)) : -1, s1, s2;
        if (di < 0 || !d[di] || i == root_def[e])
          continue; /* (the root's own call defines it) */
        s1 = irop_config[q->op].has_src1 ? yfa_val(a, tcc_ir_op_get_src1(ir, q)) : -1;
        s2 = irop_config[q->op].has_src2 ? yfa_val(a, tcc_ir_op_get_src2(ir, q)) : -1;
        if (!yfa_derives(q->op) || !((s1 >= 0 && d[s1]) || (s2 >= 0 && d[s2])))
          d[di] = 0, changed = 1;
      }
      /* a phi is in d when every operand is */
      YFA_FOR_PHI(ssa, ph)
      {
        int di = yfa_idx(a, ph->dest_vreg);
        if (di < 0 || !d[di])
          continue;
        for (int k = 0; k < ph->num_operands; k++)
        {
          int si = yfa_idx(a, ph->operands[k].vreg);
          if (si < 0 || !d[si])
          {
            d[di] = 0, changed = 1;
            break;
          }
        }
      }
    }
    a->m[a->n] = m, a->d[a->n] = d, a->n++;
  }
}

static void yfa_free(YfAlias *a)
{
  for (int k = 0; k < a->n; k++)
    tcc_free(a->m[k]), tcc_free(a->d[k]);
  a->n = 0;
}

/* can memory through bases X and Y not be the same (one derived from an
   exclusive parameter, the other not)? */
int tcc_ir_yf_alias_apart(const struct YfAlias *a, int32_t x, int32_t y)
{
  int xi = yfa_idx(a, x), yi = yfa_idx(a, y);
  if (!a || xi < 0 || yi < 0)
    return 0;
  for (int k = 0; k < a->n; k++)
    if ((a->d[k][xi] && !a->m[k][yi]) || (a->d[k][yi] && !a->m[k][xi]))
      return 1;
  return 0;
}

/* The exclusive-parameter alias facts for other passes (LICM, opt.h). */
struct YfAlias *tcc_ir_yf_alias_new(TCCIRState *ir, struct IRSSAState *ssa)
{
  YfAlias *a;
  if (!ir->yf_nb_excl && !ir->yf_calls)
    return NULL;
  a = tcc_malloc(sizeof *a);
  yfa_build(ir, ssa, a);
  if (!a->n)
  {
    tcc_free(a);
    return NULL;
  }
  return a;
}

void tcc_ir_yf_alias_delete(struct YfAlias *a)
{
  if (a)
    yfa_free(a), tcc_free(a);
}

/* 1 + k when every value of VR derives from exclusive parameter k, 0 none */
int tcc_ir_yf_alias_excl(const struct YfAlias *a, int32_t vr)
{
  int i = a ? yfa_idx(a, vr) : -1;
  for (int k = 0; i >= 0 && k < a->n; k++)
    if (a->d[k][i])
      return k + 1;
  return 0;
}

/* may a value of VR derive from exclusive parameter EXCL - 1 (an unknown
   vreg: yes) */
int tcc_ir_yf_alias_may(const struct YfAlias *a, int excl, int32_t vr)
{
  int i = yfa_idx(a, vr);
  return i < 0 || a->m[excl - 1][i];
}

/* how many pointer levels T has; *base the type under the last one */
static int lt_ptr_depth(const CType *t, const CType **base)
{
  int n = 0;
  while ((t->t & VT_BTYPE) == VT_PTR && t->ref && n < 16)
    t = &t->ref->type, n++;
  *base = t;
  return n;
}

/* the borrowed parameters of `ftype` a level deeper than its result: the
   result points where the argument points (`char *borrows(c) f(char **c)`),
   not into it.  A `void *` result may be the argument itself: none. */
static uint32_t lt_borrows_deref(Sym *ftype, uint32_t borrows)
{
  const CType *rb, *pb;
  uint32_t m = 0;
  int rd = lt_ptr_depth(&ftype->type, &rb), i = 0;
  if (!borrows || !rd || (rb->t & VT_BTYPE) == VT_VOID)
    return 0;
  for (Sym *pa = sym_first(ftype); pa && i < 32; pa = pa->next, i++)
    if (((borrows >> i) & 1) && lt_ptr_depth(&pa->type, &pb) > rd)
      m |= 1u << i;
  return m;
}

/* the parameters of the function type `ftype` that take ownership */
/* parameter pa as a method's self: 1 a checked `T * view` to memory that is
   not const, 2 a const one, 3 `drop struct T * view`; 0 none (owned, out,
   unchecked, an object owned as a whole) */
static int lt_self_kind(Sym *pa)
{
  int q = type_yasc(&pa->type);
  if (!(q & YASC_VIEW) || (q & (YASC_UNCHECKED | YASC_OWNED | YASC_OUT)) ||
      (pa->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !pa->type.ref || type_pointee_owned(&pa->type))
    return 0;
  if (q & YASC_DROP)
    return (pa->type.ref->type.t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT ? 3 : 0;
  return (pa->type.ref->type.t & VT_CONSTANT) ? 2 : 1;
}

static int lt_is_owned_item(CType *t)
{
  int q = type_yasc(t);
  return (((t->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR) || type_is_handle(t)) && (q & YASC_OWNED) && !(q & YASC_UNCHECKED);
}

/* T is or holds an owned item */
static int lt_holds_owned(CType *t)
{
  if (lt_is_owned_item(t))
    return 1;
  if ((t->t & VT_ARRAY) && t->ref)
    return lt_holds_owned(&t->ref->type);
  if ((t->t & VT_BTYPE) == VT_STRUCT && t->ref)
    for (Sym *f = sym_first(t->ref); f; f = f->next)
      if (!(f->type.t & VT_BITFIELD) && lt_holds_owned(&f->type))
        return 1;
  return 0;
}

/* the struct pointer type T points at, NULL */
static Sym *lt_struct_ptr(CType *t)
{
  return (t->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && (t->ref->type.t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT ? t->ref->type.ref
                                                                                                             : NULL;
}

/* an inlined callee's self parameter (lt_self_kind), *tok its callee */
static int lt_iself_of(const TCCIRState *ir, int32_t vreg, int *tok)
{
  for (int k = 0; vreg >= 0 && k < ir->lt_nb_iself; k++)
    if (ir->lt_iself[3 * k] == vreg)
    {
      *tok = ir->lt_iself[3 * k + 2];
      return ir->lt_iself[3 * k + 1];
    }
  return 0;
}

void tcc_ir_lt_note_call(TCCIRState *ir, int call_id, Sym *ftype, Sym *callee)
{
  IRLtCall *c;
  uint32_t owned = 0, drop = 0, nonnull = 0, keep = 0, nonnull_attr = 0;
  int drop_dealloc = 0;
  uint32_t taken = 0, handles = 0, restricts = 0, outown = 0, outown_out = 0, outown_maybe = 0, dropobj = 0, objout = 0;
  uint32_t vmem = 0, dropmem = 0, tborrow = 0, tbsrc = 0, out = 0, yread = 0, outmaybe = 0;
  int dropobj_dealloc = 0, outown_dealloc = 0, outown_dealloc_k = -1;
  int i = 0;
  for (Sym *pa = sym_first(ftype); pa && i < 32; pa = pa->next, i++)
  {
    int q = type_yasc(&pa->type);
    /* `out T * borrows(s) * view p`: the callee writes a pointer into s there */
    uint32_t tb = (uint32_t)type_target_borrows(&pa->type) & YASC_BORROWS_ARGS;
    if (tb && !(q & YASC_UNCHECKED))
      tborrow |= 1u << i, tbsrc |= tb;
    /* the callee cannot write through this argument: maybe members of what
       it points to stay as they were tested */
    if ((pa->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !pa->type.ref || (pa->type.ref->type.t & VT_CONSTANT))
      keep |= 1u << i;
    if (q & YASC_OWNED)
      owned |= 1u << i;
    if ((q & YASC_DROP) && !drop)
      drop_dealloc = type_dealloc(&pa->type);
    if ((q & (YASC_OWNED | YASC_TAKEN)) == (YASC_OWNED | YASC_TAKEN) && !(q & YASC_UNCHECKED))
      taken |= 1u << i;
    if (type_is_handle(&pa->type))
      handles |= 1u << i;
    if ((q & YASC_RESTRICT) && !(q & YASC_UNCHECKED))
      restricts |= 1u << i;
    /* `out T * p`; `out T * owned * view p` says it on the pointer p points at */
    if (!(q & YASC_UNCHECKED) && (pa->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR &&
        ((q & YASC_OUT) || (pa->type.ref && (type_yasc(&pa->type.ref->type) & YASC_OUT))))
    {
      /* `?out`: never read first, but maybe not written -- neither */
      if (pa->yasc & YASC_PARAM_OUTMAYBE)
        outmaybe |= 1u << i;
      else
        out |= 1u << i;
    }
    /* a pointer declared in yasc that is not `out` (in, inout): the callee
       may read what it points at -- an `= undefined` object needs a value */
    else if ((q & YASC_VIEW) && !(q & (YASC_UNCHECKED | YASC_OWNED | YASC_DROP)) &&
             (pa->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR)
      yread |= 1u << i;
    /* `out T owned(release) * view p` writes such an object, `drop` releases it */
    if (type_pointee_owned(&pa->type))
    {
      if (q & YASC_DROP)
      {
        if (!dropobj)
          dropobj_dealloc = type_pointee_owned(&pa->type);
        dropobj |= 1u << i;
      }
      else
      {
        outown |= 1u << i;
        objout |= 1u << i;
        if (q & YASC_OUT)
          outown_out |= 1u << i;
      }
    }
    /* `char * owned maybe * view lineptr`, `out void * owned maybe * view p` */
    else if ((pa->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && pa->type.ref)
    {
      CType *pt = &pa->type.ref->type;
      int tq = type_yasc(pt);
      /* (`char * owned const * view`: the callee cannot replace it, only read it) */
      if ((tq & YASC_OWNED) && !(tq & YASC_UNCHECKED) && !(pt->t & VT_CONSTANT) &&
          ((pt->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR || type_is_handle(pt)))
      {
        outown |= 1u << i;
        if ((tq | q) & YASC_OUT)
          outown_out |= 1u << i;
        if (tq & YASC_MAYBE)
          outown_maybe |= 1u << i;
        if (outown_dealloc_k < 0 && type_dealloc(pt))
          outown_dealloc = type_dealloc(pt), outown_dealloc_k = i;
      }
    }
    if (q & YASC_DROP)
      drop |= 1u << i;
    /* a checked `T * view` (a method's self): the owned members of what it
       points at stay valid; `drop struct T * view` releases them */
    if (!((outown >> i) & 1))
    {
      int sk = lt_self_kind(pa);
      if (sk == 3)
        dropmem |= 1u << i;
      else if (sk)
        vmem |= 1u << i;
    }
    /* declared in yasc (owned or view) without maybe: never null; an
       unchecked pointer from regular C takes anything */
    if ((q & (YASC_OWNED | YASC_VIEW)) && !(q & YASC_MAYBE))
      nonnull |= 1u << i;
    /* __attribute__((nonnull)) (a regular-C header): not maybe either,
       unless yasc says maybe */
    else if (pa->a.nonnull && (pa->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR &&
             !((q & YASC_MAYBE) && (q & (YASC_OWNED | YASC_VIEW)) && !(q & YASC_UNCHECKED)))
      nonnull |= 1u << i, nonnull_attr |= 1u << i;
  }
  /* a result that may be null: maybe -- not an unchecked pointer from regular
     C, which says nothing (a malloc attribute makes it `owned maybe`) */
  int rq = type_yasc(&ftype->type);
  int ret_maybe = ((ftype->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && !(rq & YASC_UNCHECKED) &&
                   ((rq & YASC_MAYBE) || !(rq & (YASC_OWNED | YASC_VIEW)))) ||
                  (type_is_handle(&ftype->type) && (rq & YASC_MAYBE));
  /* every call is recorded: which arguments it may write through */
  if (!(c = lt_call(ir, call_id)))
    return;
  c->keep = keep;
  /* which globals it cannot write: a direct call only, and no callback */
  c->gkeep = 0;
  if (callee)
  {
    int fnptr = 0;
    for (Sym *pa = sym_first(ftype); pa && !fnptr; pa = pa->next)
      fnptr = (pa->type.t & VT_BTYPE) == VT_FUNC ||
              ((pa->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && pa->type.ref &&
               (pa->type.ref->type.t & VT_BTYPE) == VT_FUNC);
    c->gkeep = ftype->f.func_leaf ? LT_GKEEP_LEAF : ftype->f.func_sys_decl && !fnptr ? LT_GKEEP_SYS : 0;
  }
  c->nparams = i;
  c->noted = 1;
  c->ret_maybe = ret_maybe;
  c->ret_err = type_is_errunion(&ftype->type);
  c->ret_status = 0;
  for (Sym *pa = sym_first(ftype); pa; pa = pa->next)
    if (pa->yasc & (YASC_PARAM_OK0 | YASC_PARAM_OKGE))
      c->ret_status = pa->yasc & YASC_PARAM_OK0 ? 1 : 2;
  c->nonnull = nonnull;
  c->nonnull_attr = nonnull_attr;
  c->selnn = 0;
  c->selfwd = 0;
  if (nonnull)
    ir->lt_nonnull_calls = 1;
  if (ret_maybe)
    ir->lt_maybe_calls = 1;
  c->callee = callee ? callee->v : 0;
  c->in_inline = tcc_state->in_inline_expansion != 0;
  c->owned = owned;
  c->drop = drop;
  c->known = 1;
  c->ret_dealloc = type_dealloc(&ftype->type);
  c->drop_dealloc = drop_dealloc;
  c->taken = taken;
  c->handles = handles;
  c->restricts = restricts;
  c->out = out;
  c->outmaybe = outmaybe;
  /* __attribute__((access(write_only, i))) from regular C: it only writes there */
  if (callee)
  {
    const SymLocalFacts *f = sym_facts_peek(callee);
    for (int j = 0; f && j < f->fort_n; j++)
      if (f->fort_access[j][0] == ATTR_ACCESS_WRITE && f->fort_access[j][1] >= 1 && f->fort_access[j][1] <= 32)
        yread &= ~(1u << (f->fort_access[j][1] - 1));
  }
  /* a pointer at an owned pointer (getline's lineptr) is followed as one the
     callee may replace, not here */
  c->yread = yread & ~outown;
  c->outown = outown;
  c->outown_out = outown_out;
  c->outown_maybe = outown_maybe;
  c->outown_dealloc = outown_dealloc;
  c->outown_dealloc_k = outown_dealloc_k;
  c->dropobj = dropobj;
  c->objout = objout;
  c->vmem = vmem;
  c->dropmem = dropmem;
  c->dropobj_dealloc = dropobj_dealloc;
  c->borrows = (rq & YASC_VIEW) && !(rq & YASC_UNCHECKED) ? (uint32_t)type_borrows(&ftype->type) & YASC_BORROWS_ARGS : 0;
  c->frame = (rq & YASC_VIEW) && !(rq & YASC_UNCHECKED) && (type_borrows(&ftype->type) & YASC_BORROWS_FRAME);
  c->bself = 0;
  if (c->borrows && lt_struct_ptr(&ftype->type) && lt_holds_owned(&ftype->type.ref->type))
  {
    int j = 0;
    for (Sym *pa = sym_first(ftype); pa && j < 32; pa = pa->next, j++)
      if (((c->borrows >> j) & 1) && lt_struct_ptr(&pa->type) == lt_struct_ptr(&ftype->type))
        c->bself |= 1u << j;
  }
  c->bderef = lt_borrows_deref(ftype, c->borrows);
  c->tborrow = tborrow;
  c->tbsrc = tbsrc;
  c->sborrows = 0;
  c->ssize = 0;
  c->spmask = 0;
  if (yasc_borrowing_struct(&ftype->type))
  {
    int code = callee ? yasc_struct_result_code(callee->v) : -1, al, size = type_size(&ftype->type, &al);
    c->sborrows = code > 0 ? (uint32_t)code & YASC_BORROWS_ARGS : 0;
    if (size > 0 && size <= 256)
    {
      c->ssize = size;
      lt_sobj_pmask(&ftype->type, 0, &c->spmask, 0);
    }
  }
}

/* The call's argument K chose a borrowed result (YASC_PARAM_SEL, not
   nullptr): the result points into it, owns nothing; PROVE: a '?' pointer,
   which must be tested where it is passed */
void tcc_ir_lt_call_select(TCCIRState *ir, int call_id, int k, int prove)
{
  IRLtCall *c;
  if (call_id < 0 || call_id >= ir->lt_nb_calls || !(c = &ir->lt_calls[call_id])->noted || k >= 32)
    return;
  /* given the caller's own choosing parameter: the declared result stands,
     and goes back as it is (lt_selfwd_check) */
  if (prove == 2)
  {
    c->selfwd = 1;
    return;
  }
  c->borrows = 1u << k;
  c->bderef = 0;
  c->ret_dealloc = 0;
  if (prove)
    c->selnn |= 1u << k;
}

/* A builtin redirected call FROM to the helper call TO: the helper call
   stands for the declared one -- its result may be null as that one's, and
   its arguments may not be where that one's may not */
void tcc_ir_lt_copy_call(TCCIRState *ir, int from, int to)
{
  IRLtCall rec, *c;
  tcc_ir_capi_copy_call(ir, from, to); /* -Wyasc-c-api: the same */
  if (from < 0 || from >= ir->lt_nb_calls || !ir->lt_calls[from].noted)
    return;
  rec = ir->lt_calls[from];
  if ((c = lt_call(ir, to)))
    *c = rec;
}

/* The instructions [from, to) stored a value into an owned pointer in memory
   (vstore: `n->text = text` with text a `char * owned` member): an owned
   variable stored there moves into it. */
/* unsafe_suppress(leak, x): x's leaks are not reported (the latest variable
   with x's vreg: a name declared again in a nested block has its own) */
void tcc_ir_lt_suppress_leak(TCCIRState *ir, int32_t vreg)
{
  if (!ir->lt_on || vreg < 0)
    return;
  for (int i = ir->lt_nb_vars; i-- > 0;)
    if (ir->lt_vars[i].vreg == vreg)
    {
      ir->lt_vars[i].no_leak = 1;
      return;
    }
}

/* True if struct/array type t contains any checked owned pointer/handle member. */
static int lt_type_has_owned_rec(const CType *t, int depth)
{
  if (!t || depth > 8)
    return 0;
  int bt = t->t & (VT_BTYPE | VT_ARRAY);
  if (bt == (VT_ARRAY | VT_PTR))
    return t->ref ? lt_type_has_owned_rec(&t->ref->type, depth + 1) : 0;
  if (bt != VT_STRUCT || !t->ref)
    return 0;
  for (Sym *f = sym_first(t->ref); f; f = f->next)
  {
    if ((f->type.t & VT_BITFIELD) || (f->v & ~SYM_FIELD) >= SYM_FIRST_ANOM)
      continue;
    int fq = type_yasc(&f->type), fh = type_is_handle(&f->type);
    if ((fq & YASC_OWNED) && !(fq & YASC_UNCHECKED) &&
        ((f->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR || fh))
      return 1;
    if (lt_type_has_owned_rec(&f->type, depth + 1))
      return 1;
  }
  return 0;
}

int tcc_ir_lt_type_has_owned(const CType *t)
{
  return lt_type_has_owned_rec(t, 0);
}

void tcc_ir_lt_note_owned_store(TCCIRState *ir, int from, int to)
{
  if (to <= from)
    return;
  ir->lt_ostores = lt_grow(ir->lt_ostores, ir->lt_nb_ostores, 2 * sizeof(int));
  ir->lt_ostores[2 * ir->lt_nb_ostores] = from;
  ir->lt_ostores[2 * ir->lt_nb_ostores + 1] = to;
  ir->lt_nb_ostores++;
}

void tcc_ir_lt_note_ro(TCCIRState *ir, int from, int to, int kind)
{
  /* nothing emitted: the store went into the instruction before (a call's
     result stored straight into the variable) */
  if (to <= from)
    from = to - 1;
  if (from < 0)
    return;
  ir->lt_rostores = lt_grow(ir->lt_rostores, ir->lt_nb_rostores, 3 * sizeof(int));
  ir->lt_rostores[3 * ir->lt_nb_rostores] = from;
  ir->lt_rostores[3 * ir->lt_nb_rostores + 1] = to;
  ir->lt_rostores[3 * ir->lt_nb_rostores + 2] = kind;
  ir->lt_nb_rostores++;
}

/* move(p) handed to a regular-C (unchecked) parameter or stored in a
   regular-C place: temp `vreg` holds it, and p moves where the temp is
   passed or stored */
void tcc_ir_lt_note_moved_temp(TCCIRState *ir, int32_t vreg)
{
  if (!ir->lt_on || vreg < 0 || TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_TEMP)
    return;
  ir->lt_mtemps = lt_grow(ir->lt_mtemps, ir->lt_nb_mtemps, sizeof(int32_t));
  ir->lt_mtemps[ir->lt_nb_mtemps++] = vreg;
}

static int lt_moved_temp(const TCCIRState *ir, IROperand op)
{
  int32_t v = irop_is_none(op) || op.is_lval ? -1 : irop_get_vreg(op);
  for (int k = 0; v >= 0 && k < ir->lt_nb_mtemps; k++)
    if (ir->lt_mtemps[k] == v)
      return 1;
  return 0;
}

/* `->`/`.` reached a `T * maybe` member: `vreg`, a temp, holds its address */
void tcc_ir_lt_note_member(TCCIRState *ir, int32_t vreg, int offset, int tok, int ntok, int owned, int esize)
{
  IRLtMember *m;
  ir->lt_members = lt_grow(ir->lt_members, ir->lt_nb_members, sizeof(IRLtMember));
  m = &ir->lt_members[ir->lt_nb_members++];
  m->vreg = vreg;
  m->offset = offset;
  m->tok = tok;
  m->ntok = ntok;
  m->owned = owned;
  m->foff = offset;
  m->esize = esize;
}

/* `g.next`: a maybe member of a global struct, used in place */
void tcc_ir_lt_note_gmember(TCCIRState *ir, Sym *sym, int offset, int tok, int ntok, int owned, int foff, int esize)
{
  for (int k = 0; k < ir->lt_nb_gmembers; k++)
    if (ir->lt_gm_syms[k] == sym && ir->lt_gmembers[k].offset == offset)
      return;
  ir->lt_gmembers = lt_grow(ir->lt_gmembers, ir->lt_nb_gmembers, sizeof(IRLtMember));
  ir->lt_gm_syms = lt_grow(ir->lt_gm_syms, ir->lt_nb_gmembers, sizeof(Sym *));
  ir->lt_gm_syms[ir->lt_nb_gmembers] = sym;
  IRLtMember *m = &ir->lt_gmembers[ir->lt_nb_gmembers++];
  m->vreg = -1;
  m->offset = offset;
  m->tok = tok;
  m->ntok = ntok;
  m->owned = owned;
  m->foff = foff;
  m->esize = esize;
}

/* an inlined body (or a cleanup) starts or ends: the globals it touches are
   not followed there, as a call does not change them */
void tcc_ir_lt_inline_mark(TCCIRState *ir, int begin)
{
  if (ir->ab_on)
    tcc_ir_ab_inline_mark(ir, begin);
  if (!ir->lt_on)
    return;
  if (begin)
  {
    ir->lt_inl = lt_grow(ir->lt_inl, ir->lt_nb_inl, 2 * sizeof(int));
    ir->lt_inl[2 * ir->lt_nb_inl] = ir->next_instruction_index;
    ir->lt_inl[2 * ir->lt_nb_inl + 1] = INT32_MAX;
    ir->lt_nb_inl++;
  }
  else if (ir->lt_nb_inl)
    ir->lt_inl[2 * ir->lt_nb_inl - 1] = ir->next_instruction_index;
}

void tcc_ir_lt_inline_bound(TCCIRState *ir)
{
  ir->lt_ibound = lt_grow(ir->lt_ibound, ir->lt_nb_ibound, sizeof(int));
  ir->lt_ibound[ir->lt_nb_ibound++] = ir->next_instruction_index;
}

static int lt_owned_store(const TCCIRState *ir, int i)
{
  for (int k = 0; k < ir->lt_nb_ostores; k++)
    if (i >= ir->lt_ostores[2 * k] && i < ir->lt_ostores[2 * k + 1])
      return 1;
  return 0;
}

void tcc_ir_lt_note_implicit(TCCIRState *ir, int call_id)
{
  if (call_id < ir->lt_nb_calls)
    ir->lt_calls[call_id].implicit++;
}

/* the lifetime records; tcc_ir_lt_free (from tcc_ir_free) drops both kinds */
/* a LOAD gave temp VREG a pointer */
void tcc_ir_lt_note_pointer(TCCIRState *ir, int vreg)
{
  int pos, w;
  if (vreg < 0 || TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_TEMP)
    return;
  pos = TCCIR_DECODE_VREG_POSITION(vreg);
  w = pos / 32;
  if (w >= ir->lt_ptr_temps_words)
  {
    int n = w + 64;
    ir->lt_ptr_temps = tcc_realloc(ir->lt_ptr_temps, n * sizeof(uint32_t));
    memset(ir->lt_ptr_temps + ir->lt_ptr_temps_words, 0, (n - ir->lt_ptr_temps_words) * sizeof(uint32_t));
    ir->lt_ptr_temps_words = n;
  }
  ir->lt_ptr_temps[w] |= 1u << (pos % 32);
}

static int lt_ptr_temp(TCCIRState *ir, int32_t vreg)
{
  int pos;
  if (vreg < 0 || TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  pos = TCCIR_DECODE_VREG_POSITION(vreg);
  return pos / 32 < ir->lt_ptr_temps_words && (ir->lt_ptr_temps[pos / 32] >> (pos % 32)) & 1;
}

/* the owned items of a local of TYPE at frame offset OFF, named NAME */
typedef struct LtElem
{
  int esize, idx, nelem, pre, suf; /* see IRLtSlot */
} LtElem;

/* the most followed per function, per array, and how deep in nested types */
#define LT_MAX_SLOTS 16384
#define LT_MAX_ELEMS 4096
#define LT_MAX_DEPTH 16

/* 0: more of them than is followed */
static int lt_slot_items(TCCIRState *ir, int base, int base_size, int off, CType *t, const char *name, int depth,
                          const LtElem *el)
{
  int al;
  if (depth > LT_MAX_DEPTH)
    return !lt_holds_owned(t);
  if (lt_is_owned_item(t))
  {
    int q = type_yasc(t);
    IRLtSlot *s;
    if (ir->lt_nb_slots >= LT_MAX_SLOTS)
      return 0;
    ir->lt_slots = lt_grow(ir->lt_slots, ir->lt_nb_slots, sizeof(IRLtSlot));
    s = &ir->lt_slots[ir->lt_nb_slots++];
    memset(s, 0, sizeof *s);
    s->off = off;
    s->base = base;
    s->base_size = base_size;
    s->dealloc = type_dealloc(t);
    s->kind = LTV_OWNED | (q & YASC_MAYBE ? LTV_MAYBE : 0) | (type_is_handle(t) ? LTV_HANDLE : 0);
    s->silent = tcc_state->in_inline_expansion != 0;
    snprintf(s->name, sizeof s->name, "%s", name);
    if (el && el->suf < (int)sizeof s->name - 1 && el->suf <= (int)strlen(s->name))
    {
      s->esize = el->esize, s->idx = el->idx, s->nelem = el->nelem;
      s->pre = el->pre, s->suf = el->suf;
    }
    return 1;
  }
  if ((t->t & VT_BTYPE) == VT_STRUCT && !(t->t & VT_ARRAY) && t->ref)
  {
    for (Sym *f = sym_first(t->ref); f; f = f->next)
    {
      char sub[40];
      if (f->type.t & VT_BITFIELD)
        continue;
      snprintf(sub, sizeof sub, "%s.%s", name, get_tok_str(f->v & ~SYM_FIELD, NULL));
      if (!lt_slot_items(ir, base, base_size, off + f->c, &f->type, sub, depth + 1, el))
        return 0;
    }
  }
  else if ((t->t & VT_ARRAY) && t->ref && t->ref->c > 0 && lt_holds_owned(&t->ref->type))
  {
    if (t->ref->c > LT_MAX_ELEMS)
      return 0;
    int esize = type_size(&t->ref->type, &al);
    for (int i = 0; esize > 0 && i < t->ref->c; i++)
    {
      char sub[40];
      LtElem e;
      snprintf(sub, sizeof sub, "%s[%d]", name, i);
      e.esize = esize, e.idx = i, e.nelem = t->ref->c;
      e.pre = (int)strlen(name), e.suf = (int)strlen(sub);
      if (!lt_slot_items(ir, base, base_size, off + i * esize, &t->ref->type, sub, depth + 1, &e))
        return 0;
    }
  }
  return 1;
}

/* the words of a value of type T at OFF that hold a pointer */
static void lt_sobj_pmask(CType *t, int off, uint64_t *mask, int depth)
{
  int al;
  if (depth > 4 || off < 0 || off >= 256)
    return;
  if ((t->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR)
    *mask |= 1ull << (off >> 2);
  else if ((t->t & VT_BTYPE) == VT_STRUCT && !(t->t & VT_ARRAY) && t->ref)
  {
    for (Sym *f = sym_first(t->ref); f; f = f->next)
      if (!(f->type.t & VT_BITFIELD))
        lt_sobj_pmask(&f->type, off + f->c, mask, depth + 1);
  }
  else if ((t->t & VT_ARRAY) && t->ref && t->ref->c > 0)
  {
    int esize = type_size(&t->ref->type, &al);
    for (int i = 0; esize > 0 && i < t->ref->c && off + i * esize < 256; i++)
      lt_sobj_pmask(&t->ref->type, off + i * esize, mask, depth + 1);
  }
}

/* an entry per view pointer member of the local struct at ADDR, named
   `v.member`; kept below the cap, which borrowing structs need too */
static void lt_member_views(TCCIRState *ir, int addr, int size, CType *t, int off, const char *name, int depth)
{
  if (depth > 3 || !t->ref || (t->t & (VT_BTYPE | VT_ARRAY)) != VT_STRUCT)
    return;
  for (Sym *f = sym_first(t->ref); f; f = f->next)
  {
    char sub[40];
    int q = type_yasc(&f->type);
    if (f->type.t & VT_BITFIELD)
      continue;
    snprintf(sub, sizeof sub, "%s.%s", name, get_tok_str(f->v & ~SYM_FIELD, NULL));
    if ((f->type.t & VT_BTYPE) == VT_STRUCT)
      lt_member_views(ir, addr, size, &f->type, off + f->c, sub, depth + 1);
    else if ((f->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && !(q & (YASC_OWNED | YASC_UNCHECKED)) &&
             (f->type.ref->type.t & VT_BTYPE) != VT_FUNC && ir->lt_nb_sobjs < 24)
    {
      IRLtSobj *o;
      ir->lt_sobjs = lt_grow(ir->lt_sobjs, ir->lt_nb_sobjs, sizeof(IRLtSobj));
      o = &ir->lt_sobjs[ir->lt_nb_sobjs++];
      memset(o, 0, sizeof *o);
      o->off = addr + off + f->c, o->size = PTR_SIZE, o->pmask = 1;
      o->tok = tok_alloc_const(sub);
      o->silent = tcc_state->in_inline_expansion != 0;
      o->member_of = addr, o->member_size = size;
    }
  }
}

void tcc_ir_lt_note_slot(TCCIRState *ir, int addr, CType *type, int tok, int obj_dealloc)
{
  int al, size = type_size(type, &al);
  if (size <= 0)
    return;
  /* a struct whose values borrow (the flow check follows it by frame offset) */
  if (yasc_borrowing_struct(type) && size <= 256 && ir->lt_nb_sobjs < 32)
  {
    IRLtSobj *o;
    uint64_t mask = 0;
    lt_sobj_pmask(type, 0, &mask, 0);
    if (mask)
    {
      ir->lt_sobjs = lt_grow(ir->lt_sobjs, ir->lt_nb_sobjs, sizeof(IRLtSobj));
      o = &ir->lt_sobjs[ir->lt_nb_sobjs++];
      o->off = addr, o->size = size, o->tok = tok, o->pmask = mask;
      o->silent = tcc_state->in_inline_expansion != 0;
      o->member_of = o->member_size = 0;
    }
  }
  if (!yasc_borrowing_struct(type) && !obj_dealloc)
    lt_member_views(ir, addr, size, type, 0, get_tok_str(tok, NULL), 0);
  if (obj_dealloc && (type->t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT && ir->lt_nb_slots < LT_MAX_SLOTS)
  {
    /* `regex_t owned(regfree) re`: the whole object is one owned item */
    IRLtSlot *s;
    ir->lt_slots = lt_grow(ir->lt_slots, ir->lt_nb_slots, sizeof(IRLtSlot));
    s = &ir->lt_slots[ir->lt_nb_slots++];
    memset(s, 0, sizeof *s);
    s->off = s->base = addr;
    s->base_size = size;
    s->dealloc = obj_dealloc;
    s->kind = LTV_OWNED | LTV_OBJECT;
    s->silent = tcc_state->in_inline_expansion != 0;
    snprintf(s->name, sizeof s->name, "%s", get_tok_str(tok, NULL));
    return;
  }
  int nb = ir->lt_nb_slots;
  if ((obj_dealloc && (type->t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT) ||
      !lt_slot_items(ir, addr, size, addr, type, get_tok_str(tok, NULL), 0, NULL))
  {
    /* none of it, not a part */
    ir->lt_nb_slots = nb;
    if (!tcc_state->in_inline_expansion)
      tcc_warning_c(warn_lifetime)("'%s' owns more than the lifetime check follows (%d items in a function, %d elements "
                                   "in an array, %d types deep): what it owns is not checked",
                                   get_tok_str(tok, NULL), LT_MAX_SLOTS, LT_MAX_ELEMS, LT_MAX_DEPTH);
  }
}

void tcc_ir_lt_note_field_store(TCCIRState *ir, int from, int to, int entry)
{
  if (to <= from)
    return;
  ir->lt_fstores = lt_grow(ir->lt_fstores, ir->lt_nb_fstores, 3 * sizeof(int));
  ir->lt_fstores[3 * ir->lt_nb_fstores] = from;
  ir->lt_fstores[3 * ir->lt_nb_fstores + 1] = to;
  ir->lt_fstores[3 * ir->lt_nb_fstores + 2] = entry;
  ir->lt_nb_fstores++;
}

void tcc_ir_lt_note_field_src(TCCIRState *ir, int vreg, int entry)
{
  ir->lt_fsrcs = lt_grow(ir->lt_fsrcs, ir->lt_nb_fsrcs, 2 * sizeof(int));
  ir->lt_fsrcs[2 * ir->lt_nb_fsrcs] = vreg;
  ir->lt_fsrcs[2 * ir->lt_nb_fsrcs + 1] = entry;
  ir->lt_nb_fsrcs++;
}

/* temp VREG holds the address of a member entry E borrows from */
static int ve_fsrc(TCCIRState *ir, int32_t vreg, int e)
{
  for (int k = 0; vreg >= 0 && k < ir->lt_nb_fsrcs; k++)
    if (ir->lt_fsrcs[2 * k] == vreg && ir->lt_fsrcs[2 * k + 1] == e)
      return 1;
  return 0;
}

void tcc_ir_lt_note_field_load(TCCIRState *ir, int vreg, int entry)
{
  ir->lt_floads = lt_grow(ir->lt_floads, ir->lt_nb_floads, 2 * sizeof(int));
  ir->lt_floads[2 * ir->lt_nb_floads] = vreg;
  ir->lt_floads[2 * ir->lt_nb_floads + 1] = entry;
  ir->lt_nb_floads++;
}

/* instructions [from, to) are an initializer's store into a member (TOK; 0:
   an array element) that is not '?' (frontend: init/alloc.c); TOK -1: an
   automatic object's zeroing before its initializer (init_putz), no store
   of null to say */
void tcc_ir_lt_note_init_store(TCCIRState *ir, int from, int to, int tok)
{
  if (to <= from)
    return;
  ir->lt_istores = lt_grow(ir->lt_istores, ir->lt_nb_istores, 3 * sizeof(int));
  ir->lt_istores[3 * ir->lt_nb_istores] = from;
  ir->lt_istores[3 * ir->lt_nb_istores + 1] = to;
  ir->lt_istores[3 * ir->lt_nb_istores + 2] = tok;
  ir->lt_nb_istores++;
}

/* instructions [from, to) store `a[i] = v` (DEREF 0) or `*p = v` (DEREF 1)
   into a pointer that is not '?' (frontend: expr/infix.c), TOK the name the
   left side starts from, 0 for none */
void tcc_ir_lt_note_assign_store(TCCIRState *ir, int from, int to, int tok, int deref)
{
  if (to <= from)
    return;
  ir->lt_astores = lt_grow(ir->lt_astores, ir->lt_nb_astores, 4 * sizeof(int));
  ir->lt_astores[4 * ir->lt_nb_astores] = from;
  ir->lt_astores[4 * ir->lt_nb_astores + 1] = to;
  ir->lt_astores[4 * ir->lt_nb_astores + 2] = tok;
  ir->lt_astores[4 * ir->lt_nb_astores + 3] = deref;
  ir->lt_nb_astores++;
}

static void lt_free_records(TCCIRState *ir)
{
  tcc_free(ir->lt_istores);
  ir->lt_istores = NULL;
  ir->lt_nb_istores = 0;
  tcc_free(ir->lt_astores);
  ir->lt_astores = NULL;
  ir->lt_nb_astores = 0;
  tcc_free(ir->lt_sres);
  ir->lt_sres = NULL;
  ir->lt_nb_sres = 0;
  tcc_free(ir->lt_pres);
  ir->lt_pres = NULL;
  ir->lt_nb_pres = 0;
  tcc_free(ir->lt_sobjs);
  ir->lt_sobjs = NULL;
  ir->lt_nb_sobjs = 0;
  tcc_free(ir->lt_slots);
  ir->lt_slots = NULL;
  ir->lt_nb_slots = 0;
  tcc_free(ir->lt_inames);
  ir->lt_inames = NULL;
  ir->lt_nb_inames = 0;
  tcc_free(ir->lt_floads);
  ir->lt_floads = NULL;
  ir->lt_nb_floads = 0;
  tcc_free(ir->lt_fsrcs);
  ir->lt_fsrcs = NULL;
  ir->lt_nb_fsrcs = 0;
  tcc_free(ir->lt_fstores);
  ir->lt_fstores = NULL;
  ir->lt_nb_fstores = 0;
  tcc_free(ir->lt_ptr_temps);
  ir->lt_ptr_temps = NULL;
  ir->lt_ptr_temps_words = 0;
  tcc_free(ir->lt_vars);
  tcc_free(ir->lt_events);
  tcc_free(ir->lt_errrets);
  tcc_free(ir->lt_selrets);
  ir->lt_selrets = NULL;
  ir->lt_nb_selrets = 0;
  tcc_free(ir->lt_calls);
  tcc_free(ir->lt_ostores);
  tcc_free(ir->lt_rostores);
  tcc_free(ir->lt_mtemps);
  ir->lt_mtemps = NULL;
  ir->lt_nb_mtemps = 0;
  tcc_free(ir->lt_rlocals);
  ir->lt_rlocals = NULL;
  ir->lt_nb_rlocals = 0;
  tcc_free(ir->lt_rmem);
  ir->lt_rmem = NULL;
  ir->lt_nb_rmem = 0;
  tcc_free(ir->lt_selfp);
  ir->lt_selfp = NULL;
  ir->lt_nb_selfp = 0;
  tcc_free(ir->lt_dmembers);
  ir->lt_dmembers = NULL;
  ir->lt_nb_dmembers = 0;
  tcc_free(ir->lt_iself);
  ir->lt_iself = NULL;
  ir->lt_nb_iself = 0;
  tcc_free(ir->lt_itakes);
  ir->lt_itakes = NULL;
  ir->lt_nb_itakes = 0;
  tcc_free(ir->lt_fnames);
  ir->lt_fnames = NULL;
  ir->lt_nb_fnames = 0;
  tcc_free(ir->lt_members);
  ir->lt_members = NULL;
  ir->lt_nb_members = 0;
  tcc_free(ir->lt_gmembers);
  tcc_free(ir->lt_gm_syms);
  ir->lt_gmembers = NULL;
  ir->lt_gm_syms = NULL;
  ir->lt_nb_gmembers = 0;
  tcc_free(ir->lt_fobjs);
  ir->lt_fobjs = NULL;
  ir->lt_nb_fobjs = 0;
  tcc_free(ir->lt_inl);
  ir->lt_inl = NULL;
  ir->lt_nb_inl = 0;
  tcc_free(ir->lt_ibound);
  ir->lt_ibound = NULL;
  ir->lt_nb_ibound = 0;
  ir->lt_ostores = NULL;
  ir->lt_nb_ostores = 0;
  ir->lt_rostores = NULL;
  ir->lt_nb_rostores = 0;
  ir->lt_vars = NULL;
  ir->lt_events = NULL;
  ir->lt_errrets = NULL;
  ir->lt_nb_errrets = 0;
  ir->lt_calls = NULL;
  ir->lt_nb_vars = ir->lt_nb_events = ir->lt_nb_calls = 0;
}

static void un_free_records(TCCIRState *ir)
{
  tcc_free(ir->un_inparam);
  ir->un_inparam = NULL;
  ir->un_nb_inparam = 0;
  tcc_free(ir->dp_names);
  ir->dp_names = NULL;
  ir->dp_nb_names = 0;
  tcc_free(ir->dp_fnames);
  ir->dp_fnames = NULL;
  ir->dp_nb_fnames = 0;
  tcc_free(ir->dp_vscopes);
  ir->dp_vscopes = NULL;
  ir->dp_nb_vscopes = 0;
  tcc_free(ir->dp_alloca_slots);
  ir->dp_alloca_slots = NULL;
  ir->dp_nb_alloca_slots = 0;
  tcc_free(ir->un_vars);
  tcc_free(ir->un_events);
  tcc_free(ir->un_outparam);
  ir->un_outparam = NULL;
  ir->un_outparam_words = 0;
  ir->un_vars = NULL;
  ir->un_events = NULL;
  ir->un_nb_vars = ir->un_nb_events = 0;
  tcc_free(ir->un_aggs);
  ir->un_aggs = NULL;
  ir->un_nb_aggs = 0;
}

void tcc_ir_lt_free(TCCIRState *ir)
{
  lt_free_records(ir);
  un_free_records(ir);
  tcc_ir_ab_free(ir);
  /* the notes the flow checks free as they go: a body with an error, or an
     error that leaves the function, never reaches them */
  tcc_free(ir->tag_notes), ir->tag_notes = NULL, ir->nb_tag_notes = 0;
  tcc_ir_w1c_free(ir);
}

/* ------------------------------------------------------------------------ */

typedef struct LtCtx
{
  TCCIRState *ir;
  IRCFG *cfg;
  int nv, n;
  int32_t *map_var, *map_param; /* vreg position -> variable, -1 none */
  int nmap_var, nmap_param;
  int32_t *alias;     /* temp position -> variable whose value it copied */
  int32_t *palias;    /* temp position -> variable it points into (a copy, p + n) */
  uint8_t *tnull;     /* temp position -> nullness of its value */
  uint32_t *alias_gen; /* valid when == gen */
  int nalias;
  uint32_t gen;
  uint8_t *cur;       /* [nv]: the state walking a block */
  uint8_t *scratch;   /* [(max successors + 1) * nv]: edges in the reporting walk */
  int *move_line;     /* [nv] */
  uint8_t *move_drop; /* [nv] */
  int binds_drop;     /* the instruction binds an inlined call's `drop` parameter */
  uint8_t *arg_bound; /* [nv]: an inlined parameter's binding was looked at (reporting walk) */
  int32_t *borrow;    /* [nv]: the owned variable a pointer that owns nothing borrows from;
                         -1 none, -2 several (a row below, or not followed) */
  /* A pointer that owns nothing borrowing from several owners (`v = c ? p :
     q`, p on one path and q on another), LT_MAX_BOWN at most, and a global
     temp whose definitions point into different owners (the `?:` join): a
     row of state entries, one per owner (bbase + brow_at[row] + j):
     LT_OWN "may borrow from it now", LT_MOVED "... and it is gone", LT_UNINIT
     "may not".  The owners are found in the collect walk. */
  int32_t *vbset;     /* [nvars * LT_MAX_BOWN] */
  uint8_t *vbcnt;     /* [nvars]: owners found, LT_MAX_BOWN + 1 too many; LT_BOWN_VIA through a temp */
  uint8_t *vbsaid;    /* [nvars]: "more than LT_MAX_BOWN owners" said */
  int32_t *gbset;     /* [nglob * LT_MAX_BOWN] */
  uint8_t *gbcnt;     /* [nglob] */
  int32_t *vbrow, *gbrow; /* -> row, -1 none */
  int32_t *brow_own;  /* [nbrow * LT_MAX_BOWN] */
  uint8_t *brow_n;    /* [nbrow]: its owners */
  int32_t *brow_at;   /* [nbrow]: its first state entry, from bbase (rows are brow_n long) */
  int nbrow, bbase;
  /* local structs whose values borrow (ir->lt_sobjs), followed by frame
     offset: a row each, as a pointer borrowing from several owners */
  int nsobj, nso_calls;
  uint8_t *so_untracked; /* [nsobj]: its address goes somewhere not followed */
  int32_t *so_tfa;    /* temp position -> the frame offset it holds (a temp defined once), LT_NOADDR */
  int32_t *so_tld;    /* temp position -> the object a word of which it was loaded from, -1 */
  int32_t *so_tjoin;  /* temp position -> the nameless object that is what the address it holds points at (`c ? a : b`), -1 */
  int32_t *so_sret;   /* call_id -> the object its result is written into, -1 */
  int32_t *sbset;     /* [nsobj * LT_MAX_BOWN] */
  uint8_t *sbcnt;     /* [nsobj] */
  int32_t *sbrow;     /* [nsobj] -> row, -1 */
  int32_t *so_tcw;    /* temp position -> 2 * call_id + word: a word of a borrowing struct returned in registers, -1 */
  int32_t *so_cown;   /* call_id -> the owned variables passed where its struct result borrows from (4) */
  int8_t *so_ncown;   /* call_id -> how many, -1 too many */
  int32_t *bind_owner; /* [nvars] an inlined call's parameter: the owner its argument points into, -1; -3 unbound */
  int *sres_first;    /* [n + 2]: inlined results before instruction i: sres_first[i]..sres_first[i+1] */
  int collect;        /* the walk that fills borrow[] */
  int *ev_first;      /* [n + 2]: events before instruction i are ev_first[i]..ev_first[i+1] */
  IRLtEvent *ev;      /* sorted by idx */
  int report;
  uint8_t *io;        /* [nv]: an inout parameter's target, as the reporting walk saw it (LT_IO_*) */
  int ret_owned;
  int ret_plain_ptr; /* returns a pointer that is not '?' */
  int ret_err;       /* returns an error union (`!T`) */
  int ret_status;    /* `int takes(p, ok: 0)` (1) or `ok: >= 0` (2) */
  int ret_mut;       /* returns a pointer whose target is not const: a read-only value may not go there */
  uint8_t *rok;      /* [n]: LT_RO_* of each instruction (tcc_ir_lt_note_ro) */
  int32_t *tro;      /* temp position -> the local whose read-only value it holds (or nvars: a
                        read-only value of no variable), -1 */
  int32_t *call_ro;  /* [ncall_bsrc]: a call's view result borrows a read-only value: as tro */
  int end_line;
  /* maybe members (paths): path k is state index nvars + k, `base->member`,
     base a variable or another path */
  int nvars;          /* the variables; nv = nvars + room for paths */
  int npaths, pcap;
  int32_t *pbase;     /* [pcap] */
  int32_t *poff;      /* [pcap]: the member's offset */
  int32_t *dalias;    /* [nvars]: single-def plain copy of a drop struct param -> that param, else -1 */
  char **pname;       /* [pcap]: "q->next" */
  uint8_t *pmark;     /* [pcap]: lt_forget's scratch */
  uint8_t *pwhole;    /* [pcap]: a global followed whole (LT_MEMBER_WHOLE): for ownership only --
                         a global's nullness is not followed, as no other global's is */
  int32_t *trec;      /* temp position -> its lt_members record, -1 none */
  int32_t *tbase;     /* temp position -> the variable or path whose pointer value it holds plus ... */
  int32_t *toff;      /* ... this constant offset; tbase -1 none */
  int32_t *taddr;     /* temp position -> the path whose address it holds, -1 none */
  /* an element at a variable index (`a[i].next`): a path per (base, member
     offset, index variable), forgotten when the index is written; a temp's
     value base + i * scale + offset (xidx -1 none), xat where i was read */
  int32_t *pidx;      /* [pcap]: the index variable's vreg, -1 a constant offset */
  int32_t *xbase, *xoff, *xidx, *xsc, *xat;
  int nixpaths;
  int32_t *pend;      /* (call_id, state index, with itself) per argument whose paths a call forgets */
  int32_t *rarg;      /* (call_id, argument, source, line) of a call with restrict parameters (reporting walk) */
  int nrarg, rargcap;
  int npend, pendcap;
  int32_t *call_at;   /* call_id -> the call's instruction, -1 none */
  int ncall_at;
  /* takes(p) with a maybe result: p may have moved until the result is
     tested -- valid: it did; null: it did not */
  int32_t *take_call; /* [nv]: the call that may have taken v, -1 */
  int32_t *taken_by;  /* [nv]: the variable holding that call's result, -1 */
  int32_t *tcall;     /* temp position -> the call whose result it holds */
  uint32_t *tcall_gen;
  int32_t *terr;      /* temp position -> the `!T` call whose error word it holds */
  uint32_t *terr_gen;
  /* `getline(&line, ...)`: a temp holding a variable's address, passed only to
     parameters that point at an owned pointer -- the variable stays followed */
  int32_t *tout;      /* temp position -> the variable, -1 */
  int32_t *out_call;  /* [nv]: the call that wrote it through its address, its result a status; -1 */
  /* Temps used in another block than the one defining them (the `?:` join,
     a member loaded before a branch): what a temp's definition says about it
     (alias, palias, tbase/toff, taddr, tcall) is kept per global temp, joined
     over its definitions in a walk (they agree, or the field is unknown), and
     its nullness is a state entry (gslot + index) so that it follows paths. */
  int32_t *tglob;     /* temp position -> global temp index, -1 block-local */
  int nglob, gslot;
  int32_t *g_alias, *g_palias, *g_tbase, *g_toff, *g_taddr, *g_tcall, *g_line;
  uint8_t *g_known;   /* [nglob]: a definition was seen in this walk */
  uint8_t *g_move;    /* [nglob]: copied into an owned variable (`o = c ? move(p->a) : move(*q)`):
                         each definition moves what it copies, where it is */
  int32_t *g_mp;      /* [2 * nglob]: the paths those definitions moved, -1 none, -2 more */
  int32_t *tline;     /* temp position -> the line of its definition (global temps) */
  int32_t *tderiv;    /* temp position -> the temp it is an offset from (`find(k)->next`), -1 */
  int32_t *tdeep;     /* temp position -> the inout parameter whose deeper level its value points
                         into (`*pp`, `pp[i]`, offsets of them), or a call's view result borrowing
                         it (call_io): a write through it writes the parameter (-Wparam-access), -1 */
  int32_t *vdeep;     /* the same for a local variable (by its vreg position, [nvdeep]), once
                         given such a value on any path */
  int nvdeep;
  int32_t *out_alias; /* local pointer variable -> out parameter it is a plain copy of, -1 */
  int ctx_dropped; /* 1: predicates exist, but context budget dropped ctxmax to 1 */
  int unnamed_lines[8]; /* the last lines a value with no name was reported at: once per line */
  int nunnamed;
  /* a call whose result borrows from an argument (`borrows(s)`): the owned
     variable passed there; -1 none, -2 several */
  int32_t *call_bsrc;
  int32_t *call_bset; /* [ncall_bsrc * LT_MAX_BOWN]: all owned variables passed where the result borrows */
  uint8_t *call_bcnt; /* [ncall_bsrc]: count in call_bset */
  int ncall_bsrc;
  int32_t *call_io; /* [ncall_bsrc]: the inout parameter a call's view result may point into (an
                       argument it borrows is that parameter's pointer, or reaches into it): a
                       write through the result writes it (-Wparam-access, tdeep); -1 */
  /* `out T * borrows(s) * view p` (call->tborrow): per call, the variable
     whose address went there (-1 none, -2 several) and the owned variable
     passed for s (call_bsrc's rules); [ncall_bsrc] each */
  int32_t *call_tvar, *call_tsrc;
  /* a local defined once, by a call's result (`int r = posix_memalign(&p,
     ...)`): VAR position -> the call, -1; vdefs: its definitions */
  int32_t *vcall;
  uint8_t *vdefs;
  int nvcall;
  /* ... assigned more than once: the call whose result it holds is followed
     per path, a state entry each (sbase + row): bit j "may hold call j's
     result" (stcalls[row * LT_STAT_CALLS + j]), LT_STAT_OTHER anything else */
  int32_t *vstat;     /* [nvcall] VAR position -> row, -1 */
  int32_t *stcalls;
  int nstat, sbase;   /* sbase -1 before the entries exist */
  /* `int ok = p != NULL;`: a local holding a null test of a pointer variable
     (cl_x, cl_pol: nonzero means not null) tells about it when tested, while
     neither changed; a state entry each (clbase + row), LT_N_NULL "broken" */
  int32_t *cl_var;    /* [nvcall] VAR position -> row, -1 */
  int32_t *cl_x;
  uint8_t *cl_pol;
  int nclink, clbase;
  /* `n = q->next`: a variable whose every copy of a maybe member is of the
     same path is linked to it; a test of one tells about the other while
     neither changed.  link: [nvars] the path, -1 none, -2 several (found in
     the collect walk); lslot: [nvars] its state entry (lbase + index), whose
     LT_N_NULL bit says "may no longer hold the path's value" */
  int32_t *link, *lslot;
  /* a join moved into v (`o = c ? move(p->a) : move(q->b)`): link2 the second
     arm's path; ljoin: a test of v tells only about the arm's path that was
     moved on the way there */
  int32_t *link2;
  uint8_t *ljoin;
  int nlink, lbase;
  /* bases of maybe members that are not pointer variables: base index
     LT_OBJ(j) for object j -- a local struct (s.next), a global struct
     (g.next), a global pointer's value (gp->next).  They hold no state;
     their paths do. */
  int nobj, objcap;
  uint8_t *okind;     /* LT_OK_* */
  Sym **osym;         /* the global */
  int32_t *ooff;      /* frame: its offset; global pointer: the addend */
  int32_t *osize;     /* frame: its size */
  int32_t *otok;      /* its name */
  uint8_t *osilent;   /* declared in an inlined body */
  int32_t *oesize;    /* an array of structs: an element's size; 0 a struct */
  uint8_t *inl;       /* [n]: the instruction is in an inlined body (globals not followed); NULL none */
  uint8_t *ibound;    /* [n + 1]: an inlined call's argument bindings end before it; NULL none */
  int32_t *bpend;     /* (state index, with itself, line) per inout parameter bound, forgotten there */
  int nbpend, bpendcap;
  int cur_inl;
  /* Path conditions: a predicate is `local == K` (K = 0 for a truth test) on
     a local or parameter whose address is not taken, tested more than once,
     or tested and assigned a constant.  Each block's state is a set of up
     to c->nctx contexts, each knowing the value of some predicates (bit i of
     known / val) with its own state vector; a test whose value a context
     knows sends it down one edge only. */
  int npred;
  int32_t pr_vreg[32];
  int64_t pr_k[32];
  uint8_t pr_kind[32]; /* 0 `local == K`, 1 `local < K` (a status's sign: takes(p, ok: ...)),
                          2 `local < K` (a loop's bound, the local set to a constant) */
  uint32_t pk, pv;     /* walking a block: the predicates known, their values */
  uint32_t *eknown, *eval; /* [max successors + 1]: what each edge out of the block knows */
  uint8_t *efeas;      /* [max successors + 1]: the edge can be taken */
  /* takes(p) at a return reached by several contexts (lt_takes_return) */
  int has_taken, take_mode;
  uint8_t *take_exit, *take_bad; /* [nvars] */
  const uint8_t *exit_join; /* reporting a joined block: the state leaving the function, */
  int exit_mode;       /* 1 use exit_join, 2 no context leaves there, 3 leave nothing; 0 the block's own */
} LtCtx;

#define LT_MAX_BOWN 8
#define LT_BOWN_VIA 0x80

/* owner O found for a borrower whose set is SET / *CNT */
static void lt_bset_add(int32_t *set, uint8_t *cnt, int32_t o, int via)
{
  int n = *cnt & ~LT_BOWN_VIA;
  if (via)
    *cnt |= LT_BOWN_VIA;
  if (n > LT_MAX_BOWN)
    return;
  for (int j = 0; j < n; j++)
    if (set[j] == o)
      return;
  if (n < LT_MAX_BOWN)
    set[n] = o;
  *cnt = (*cnt & LT_BOWN_VIA) | (n + 1);
}

/* what a drop does to v: an int handle (a variable, or a member path:
   `c->fd`) is released, memory freed */
static const char *lt_freed(LtCtx *c, int v)
{
  return v < c->nvars + c->npaths && (c->ir->lt_vars[v].kind & LTV_HANDLE) ? "released" : "freed";
}

static const char *lt_name(LtCtx *c, int v)
{
  if (v >= c->nvars)
    return c->pname[v - c->nvars];
  return get_tok_str(c->ir->lt_vars[v].tok, NULL);
}

/* the plain local V is given null: the note and fix-it for the error that
   follows say `* maybe` where it is declared */
static void lt_maybe_fixit(LtCtx *c, int v)
{
  static char note[160], word[72], text[80];
  const char *name = lt_name(c, v);
  const int line = c->ir->lt_vars[v].line;
  if (!line || !tcc_warn_wanted(warn_lifetime))
    return;
  snprintf(note, sizeof note, "a local's pointer is never null unless it says '?': write '*?%s'", name);
  tcc_fixit_next(line, "*", FIXIT_AFTER, "?", note);
  snprintf(word, sizeof word, "*%s", name);
  snprintf(text, sizeof text, "*?%s", name);
  tcc_fixit_next_alt(word, FIXIT_REPLACE, text);
}

static int lt_silent(LtCtx *c, int v)
{
  return !c->report || c->ir->lt_vars[v].silent;
}

static int lt_owned(LtCtx *c, int v)
{
  return c->ir->lt_vars[v].kind & LTV_OWNED;
}

static int lt_maybe(LtCtx *c, int v)
{
  return c->ir->lt_vars[v].kind & LTV_MAYBE;
}

static int lt_out(LtCtx *c, int v)
{
  return c->ir->lt_vars[v].kind & LTV_OUT;
}

/* -Wparam-access: what an inout parameter's target went through */
#define LT_IO_RBW 1     /* read while it may not have been written yet */
#define LT_IO_WRITTEN 2 /* written (or handed where it may be) */
#define LT_IO_EXIT 4    /* left the function maybe not written */
#define LT_IO_EXITW 8   /* `?out`: left the function maybe written */
static int lt_inout(LtCtx *c, int v)
{
  return v >= 0 && v < c->nvars && c->ir->lt_vars[v].inout;
}

/* Is what lt_instr recorded for temp POS valid here?  Set in this block, or
   a global temp defined in another one: then its joined facts are loaded. */
static int lt_tpos_valid(LtCtx *c, int pos)
{
  int g;
  if (pos < 0 || pos >= c->nalias)
    return 0;
  if (c->alias_gen[pos] == c->gen)
    return 1;
  if (!c->tglob || (g = c->tglob[pos]) < 0 || !c->g_known[g])
    return 0;
  c->alias[pos] = c->g_alias[g];
  c->palias[pos] = c->g_palias[g];
  c->tbase[pos] = c->g_tbase[g];
  c->toff[pos] = c->g_toff[g];
  c->taddr[pos] = c->g_taddr[g];
  c->tnull[pos] = LT_N_SET; /* read from the state entry */
  c->tcall[pos] = c->g_tcall[g];
  c->tcall_gen[pos] = c->g_tcall[g] >= 0 ? c->gen : 0;
  c->tline[pos] = c->g_line[g];
  c->tderiv[pos] = -1;
  if (c->xidx)
    c->xidx[pos] = -1;
  c->alias_gen[pos] = c->gen;
  return 1;
}

/* where *op is reported: a global temp's pointer where it was computed (a
   switch's value is loaded at the dispatch, after the body) */
static int lt_deref_line(LtCtx *c, IROperand op, int line)
{
  int32_t vreg = irop_get_vreg(op);
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  if (!c->tglob || vreg < 0 || TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_TEMP || pos >= c->nalias ||
      c->tglob[pos] < 0 || !lt_tpos_valid(c, pos))
    return line;
  return c->tline[pos];
}

/* the call whose result temp POS holds (through copies), -1 */
static int lt_tcall(LtCtx *c, int pos)
{
  if (!lt_tpos_valid(c, pos) || c->tcall_gen[pos] != c->gen)
    return -1;
  return c->tcall[pos];
}

/* the `!T` call whose error word temp POS holds (`r >> 32`, copies), -1 */
static int lt_terr(LtCtx *c, int pos)
{
  if (!lt_tpos_valid(c, pos) || c->terr_gen[pos] != c->gen)
    return -1;
  return c->terr[pos];
}

/* a temp's value: may it be null (a global temp's on this path) */
static int lt_tnull(LtCtx *c, int pos)
{
  int g = c->tglob ? c->tglob[pos] : -1;
  return g >= 0 ? c->cur[c->gslot + g] : c->tnull[pos];
}

static int lt_map(LtCtx *c, int32_t vreg)
{
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  switch (TCCIR_DECODE_VREG_TYPE(vreg))
  {
  case TCCIR_VREG_TYPE_VAR:
    return pos < c->nmap_var ? c->map_var[pos] : -1;
  case TCCIR_VREG_TYPE_PARAM:
    return pos < c->nmap_param ? c->map_param[pos] : -1;
  case TCCIR_VREG_TYPE_TEMP:
    return lt_tpos_valid(c, pos) ? c->alias[pos] : -1;
  }
  return -1;
}

/* &V: the operand is the variable's address, not its value */
static int lt_is_addr(IROperand op)
{
  return irop_get_tag(op) == IROP_TAG_STACKOFF && irop_is_local(op) && !op.is_lval && !irop_is_llocal(op);
}

/* LEA dest, x: x's address -- x is a frame slot or a variable's home */
static int lt_lea_of_local(const IRQuadCompact *q, IROperand src1)
{
  return q->op == TCCIR_OP_LEA && !irop_is_none(src1) && irop_get_tag(src1) == IROP_TAG_STACKOFF &&
         irop_is_local(src1) && !irop_is_llocal(src1);
}

/* StackLoc[off] as memory: a frame slot read or written in place.  A register
   local or parameter's operand (V0) has that shape too, but it is the
   variable: with no slot of its own its offset is where the object declared
   before it starts (`move(page.file)` into it, an alloca slot) */
static int lt_frame_mem(IROperand op)
{
  return !irop_is_none(op) && irop_get_tag(op) == IROP_TAG_STACKOFF && op.is_lval && irop_get_vreg(op) < 0;
}

/* a load of a slot alloca keeps its pointer in (builtin/fp.c): an address in
   this frame, as &x is, until the function returns */
static int lt_alloca_load(const TCCIRState *ir, IROperand op)
{
  int32_t off;
  if (!ir->dp_nb_alloca_slots || !lt_frame_mem(op))
    return 0;
  off = irop_get_stack_offset(op);
  for (int i = 0; i < ir->dp_nb_alloca_slots; i++)
    if (ir->dp_alloca_slots[i] == off)
      return 1;
  return 0;
}

/* The call records, kept for the checks after tcc_ir_lifetime_check (which
   frees them): the return-local and dangling checks follow a frame address
   through a call whose result borrows from an argument. */
typedef struct LtCalls
{
  IRLtCall *v;
  int n;
} LtCalls;

/* a call instruction's (or argument's) encoded src2: the call's id, -1 none */
static int lt_call_id(const TCCIRState *ir, const LtCalls *calls, IROperand enc_op)
{
  int id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, enc_op));
  return id >= 0 && id < calls->n && calls->v[id].noted ? id : -1;
}

/* FUNCPARAMVAL's src2: the call's id when its view result points into this
   argument (borrows(...), or the elision), else -1 */
static int lt_borrowed_arg(const TCCIRState *ir, const LtCalls *calls, IROperand enc_op)
{
  int id = lt_call_id(ir, calls, enc_op), k = TCCIR_DECODE_PARAM_IDX(irop_get_imm64_ex(ir, enc_op));
  const IRLtCall *call = id >= 0 ? &calls->v[id] : NULL;
  if (!call || !call->borrows)
    return -1;
  k -= call->implicit;
  return k >= 0 && k < YASC_BORROWS_MAX_PARAMS && ((call->borrows >> k) & 1) ? id : -1;
}

/* a borrowed argument the call's result is a level below (IRLtCall.bderef) */
static int lt_borrowed_deref(const TCCIRState *ir, const LtCalls *calls, IROperand enc_op)
{
  int id = lt_call_id(ir, calls, enc_op), k = TCCIR_DECODE_PARAM_IDX(irop_get_imm64_ex(ir, enc_op));
  const IRLtCall *call = id >= 0 ? &calls->v[id] : NULL;
  k -= call ? call->implicit : 0;
  return call && k >= 0 && k < 32 && ((call->bderef >> k) & 1);
}

/* ---- a variable index: `a[i]`, the address base + i * scale -------------
 *
 * The raw IR computes an element's address again at each use: `T1 <- i SHL
 * #2` (or MUL #12), `T2 <- &a ADD T1`.  The index is followed by the int
 * local or parameter it is (address not taken), looked up through the temps'
 * definitions in the same block, a few instructions back; a write to it in
 * between makes the address another element's. */

#define IX_REACH 16

/* the instruction in [from, at) that last defines vreg v, -1 none (looked at
   up to IX_REACH instructions back) */
static int ix_def(TCCIRState *ir, int from, int at, int32_t v)
{
  for (int j = at - 1; j >= from && j >= at - IX_REACH; j--)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (irop_config[q->op].has_dest)
    {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      if (!irop_is_none(d) && irop_dest_defines_vreg(d) && irop_get_vreg(d) == v)
        return j;
    }
  }
  return -1;
}

/* is vreg v written in [from, at)?  Too far apart counts as written. */
static int ix_written(TCCIRState *ir, int from, int at, int32_t v)
{
  if (at - from > 4 * IX_REACH)
    return 1;
  for (int j = from; j < at; j++)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (irop_config[q->op].has_dest)
    {
      IROperand d = tcc_ir_op_get_dest(ir, q);
      if (!irop_is_none(d) && irop_dest_defines_vreg(d) && irop_get_vreg(d) == v)
        return 1;
    }
  }
  return 0;
}

/* The int local or parameter whose value op is at instruction at (its block
   starts at from): itself, or a temp copy or widening of it made with no
   write to it since; -1 none, or its address is taken. */
static int32_t ix_var(TCCIRState *ir, int from, int at, IROperand op)
{
  int32_t v;
  int j = at;
  if (irop_is_none(op) || !irop_is_vreg_value(op) || lt_is_addr(op) || (v = irop_get_vreg(op)) < 0)
    return -1;
  for (int depth = 0; TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP; depth++)
  {
    IRQuadCompact *q;
    IROperand s;
    if (depth == 6 || (j = ix_def(ir, from, j, v)) < 0)
      return -1;
    q = &ir->compact_instructions[j];
    if (q->op == TCCIR_OP_SAR)
    {
      /* LP64: an int index widened to a 64-bit offset is `(zext i SHL 32) SAR
       * 32`: see through the pair to the ZEXT. */
      IROperand k = tcc_ir_op_get_src2(ir, q), x = tcc_ir_op_get_src1(ir, q);
      int32_t xv;
      int jx;
      if (!irop_is_immediate(k) || k.is_lval || irop_get_imm64_ex(ir, k) != 32 || irop_is_none(x) ||
          !irop_is_vreg_value(x) || (xv = irop_get_vreg(x)) < 0 || TCCIR_DECODE_VREG_TYPE(xv) != TCCIR_VREG_TYPE_TEMP ||
          (jx = ix_def(ir, from, j, xv)) < 0)
        return -1;
      q = &ir->compact_instructions[jx];
      k = tcc_ir_op_get_src2(ir, q);
      if (q->op != TCCIR_OP_SHL || !irop_is_immediate(k) || k.is_lval || irop_get_imm64_ex(ir, k) != 32)
        return -1;
      j = jx;
    }
    else if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD && q->op != TCCIR_OP_ZEXT)
      return -1;
    s = tcc_ir_op_get_src1(ir, q);
    if (irop_is_none(s) || !irop_is_vreg_value(s) || lt_is_addr(s) || (v = irop_get_vreg(s)) < 0)
      return -1;
  }
  if (TCCIR_DECODE_VREG_TYPE(v) != TCCIR_VREG_TYPE_VAR && TCCIR_DECODE_VREG_TYPE(v) != TCCIR_VREG_TYPE_PARAM)
    return -1;
  if (lt_vreg_addrtaken(ir, v) || (j < at && ix_written(ir, j + 1, at, v)))
    return -1;
  return v;
}

/* The int local or parameter i such that op's value at instruction at is
   i + *delta: as ix_var, or a temp `i + c` / `i - c` / `c + i` (c a
   constant) made with no write to i since; -1 none. */
static int32_t ix_var_delta(TCCIRState *ir, int from, int at, IROperand op, int *delta)
{
  int32_t t, v;
  int j;
  *delta = 0;
  if (!irop_is_none(op) && irop_is_vreg_value(op) && irop_get_tag(op) == IROP_TAG_VREG && (t = irop_get_vreg(op)) >= 0 &&
      TCCIR_DECODE_VREG_TYPE(t) == TCCIR_VREG_TYPE_TEMP && (j = ix_def(ir, from, at, t)) >= 0)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
    {
      IROperand a = tcc_ir_op_get_src1(ir, q), b = tcc_ir_op_get_src2(ir, q);
      int64_t d;
      if (q->op == TCCIR_OP_ADD && irop_is_immediate(a) && !a.is_lval)
      {
        IROperand x = a;
        a = b, b = x;
      }
      if (!irop_is_immediate(b) || b.is_lval)
        return -1;
      d = irop_get_imm64_ex(ir, b);
      if (q->op == TCCIR_OP_SUB)
        d = -d;
      if (d < -65536 || d > 65536 || (v = ix_var(ir, from, j, a)) < 0 || ix_written(ir, j + 1, at, v))
        return -1;
      *delta = (int)d;
      return v;
    }
  }
  return ix_var(ir, from, at, op);
}

/* op (a temp) holds (i + *delta) * scale at instruction at: i, *scale and
   *delta; -1 none */
static int32_t ix_scaled_d(TCCIRState *ir, int from, int at, IROperand op, int *scale, int *delta)
{
  int32_t t, v;
  int j;
  IRQuadCompact *q;
  IROperand k;
  int64_t kv;
  *delta = 0;
  if (irop_is_none(op) || !irop_is_vreg_value(op) || irop_get_tag(op) != IROP_TAG_VREG || (t = irop_get_vreg(op)) < 0 ||
      TCCIR_DECODE_VREG_TYPE(t) != TCCIR_VREG_TYPE_TEMP || (j = ix_def(ir, from, at, t)) < 0)
    return -1;
  q = &ir->compact_instructions[j];
  if (q->op != TCCIR_OP_SHL && q->op != TCCIR_OP_MUL)
    return -1;
  k = tcc_ir_op_get_src2(ir, q);
  if (!irop_is_immediate(k) || k.is_lval)
    return -1;
  kv = irop_get_imm64_ex(ir, k);
  if (q->op == TCCIR_OP_SHL ? kv < 1 || kv > 16 : kv < 2 || kv > 65536)
    return -1;
  *scale = q->op == TCCIR_OP_SHL ? 1 << kv : (int)kv;
  if ((v = ix_var_delta(ir, from, j, tcc_ir_op_get_src1(ir, q), delta)) < 0 || ix_written(ir, j + 1, at, v))
    return -1;
  return v;
}

/* op (a temp) holds i * scale at instruction at: i, and *scale; -1 none */
static int32_t ix_scaled(TCCIRState *ir, int from, int at, IROperand op, int *scale)
{
  int delta;
  int32_t v = ix_scaled_d(ir, from, at, op, scale, &delta);
  return delta ? -1 : v;
}

/* the name of an index variable, 0 none */
static int ix_name(TCCIRState *ir, int32_t v)
{
  for (int k = 0; k < ir->lt_nb_inames; k++)
    if (ir->lt_inames[2 * k] == v)
      return ir->lt_inames[2 * k + 1];
  return 0;
}

/* The tracked variable an operand reads -- its value, or memory through it
   (`*p`) -- or -1. */
static int lt_read_var(LtCtx *c, IROperand op)
{
  int32_t vreg;
  if (irop_is_none(op) || (vreg = irop_get_vreg(op)) < 0 || lt_is_addr(op))
    return -1;
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP && !irop_is_vreg_value(op))
    return -1;
  return lt_map(c, vreg);
}

static int lt_temp_valid(LtCtx *c, int32_t vreg)
{
  return TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP && lt_tpos_valid(c, TCCIR_DECODE_VREG_POSITION(vreg));
}

/* the variable whose pointee an operand's pointer value points into */
static int lt_pointer_var(LtCtx *c, IROperand op)
{
  int32_t vreg = irop_get_vreg(op);
  if (vreg < 0)
    return -1;
  if (lt_temp_valid(c, vreg))
    return c->palias[TCCIR_DECODE_VREG_POSITION(vreg)];
  return TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP ? -1 : lt_map(c, vreg);
}

/* *op: memory read or written through a pointer held in a vreg */
static int lt_deref_var(LtCtx *c, IROperand op)
{
  if (irop_is_none(op) || irop_get_tag(op) != IROP_TAG_VREG || !op.is_lval)
    return -1;
  return lt_pointer_var(c, op);
}

/* -Wparam-access: the inout parameter whose deeper level the pointer held
   in OP's vreg points into (tdeep / vdeep), -1 */
static int lt_deep_ptr(LtCtx *c, IROperand op)
{
  int32_t vreg = irop_is_none(op) || !(irop_is_vreg_value(op) || irop_get_tag(op) == IROP_TAG_VREG) ? -1 : irop_get_vreg(op);
  int v;
  if (vreg < 0 || !c->tdeep)
    return -1;
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
    return lt_temp_valid(c, vreg) ? c->tdeep[TCCIR_DECODE_VREG_POSITION(vreg)] : -1;
  v = TCCIR_DECODE_VREG_POSITION(vreg);
  return TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR && v < c->nvdeep ? c->vdeep[v] : -1;
}

/* yasc: a plain local may hold a read-only value (vstore lets it take one):
   LT_RO in its state -- the write bits, which only an out / inout
   parameter uses otherwise */
#define LT_RO LT_W_YES
/* A path's W bit: what it holds is garbage, never owned memory -- the
   member of an `out` parameter's target, of a fresh allocation (`p =
   malloc(...)`).  Assigning it is its initialization.  (W bits are a
   variable's; a path never uses them otherwise.) */
#define LT_P_FRESH LT_W_NO

static int lt_ro_var(LtCtx *c, int v)
{
  if (v < 0 || v >= c->nvars)
    return 0;
  const IRLtVar *lv = &c->ir->lt_vars[v];
  return TCCIR_DECODE_VREG_TYPE(lv->vreg) == TCCIR_VREG_TYPE_VAR && !lv->inout && !lv->outarg && !(lv->kind & LTV_OUT);
}

/* the local whose read-only value the pointer held in OP's vreg is (nvars:
   one of no variable), -1 */
static int lt_ro_ptr(LtCtx *c, IROperand op)
{
  int32_t vreg = irop_is_none(op) || !(irop_is_vreg_value(op) || irop_get_tag(op) == IROP_TAG_VREG) ? -1 : irop_get_vreg(op);
  if (vreg < 0 || !c->tro)
    return -1;
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
    return lt_temp_valid(c, vreg) ? c->tro[TCCIR_DECODE_VREG_POSITION(vreg)] : -1;
  int v = lt_map(c, vreg);
  return lt_ro_var(c, v) && (c->cur[v] & LT_RO) ? v : -1;
}

/* ... OP's value: that pointer, or what is read through it (read-only all
   the way down) */
static int lt_ro_value(LtCtx *c, IROperand op)
{
  return lt_ro_ptr(c, op);
}

static const char *lt_ro_name(LtCtx *c, int r)
{
  return r >= 0 && r < c->nvars ? lt_name(c, r) : "a read-only value";
}

/* ... and the one OP's value points into: read through an inout parameter
   whose target is a pointer (`*pp`: not a struct's member, which its const
   leaves writable), or through such a deeper pointer, or a copy of one */
static int lt_deep_value(LtCtx *c, IROperand op)
{
  if (irop_is_none(op) || !(irop_is_vreg_value(op) || irop_get_tag(op) == IROP_TAG_VREG))
    return -1;
  if (op.is_lval && irop_get_tag(op) == IROP_TAG_VREG)
  {
    int dv = lt_pointer_var(c, op);
    if (lt_inout(c, dv) && c->ir->lt_vars[dv].inout != 2)
      return dv;
  }
  return lt_deep_ptr(c, op);
}

/* ---- maybe members --------------------------------------------------------
 *
 * A `T * maybe` member read or written through a followed pointer is a path:
 * (base, offset), where the base is a pointer variable or, for `a->b->c`,
 * another path.  The frontend records the temp holding the member's address
 * (tcc_ir_lt_note_member); here each temp's value is known as "the pointer
 * value of base, plus a constant", and a recorded address of that shape is
 * the path.  A path is one more maybe variable in the same dataflow:
 *
 *   - a load of it gives the loaded value its state (it starts as "may be
 *     null"), and that value dereferenced checks the path's state;
 *   - a null test of the loaded value, or of the member in place, refines
 *     the path on each edge, as for a variable;
 *   - a store to the member through the same base sets it from the stored
 *     value; any other store that hits (base, offset) forgets it;
 *   - assigning the base again, or the end of its scope, forgets every path
 *     of that base (and the paths based on those);
 *   - a call forgets the paths of a pointer passed to a parameter that points
 *     to memory that is not const (directly, or a pointer derived from it;
 *     `&q->next` forgets q->next itself), and so does binding it to such a
 *     parameter of an inlined callee: `const T * view` keeps them.  Past the
 *     declared parameters (varargs, no prototype) everything is forgotten.
 *     Every call, and the start of every inlined body (so that -O does not
 *     matter), forgets the paths of the global objects below.
 *   - A store to a member forgets the same member (offset and name) through
 *     every other base: two pointers may reach one struct.  A store through
 *     a pointer whose base is not known changes nothing.
 *   - The base may also be an object (LT_OBJ): a local struct (`s.next`,
 *     its frame offset range from the frontend), a global struct (`g.next`,
 *     the symbol plus offset used in place) or a global pointer's value
 *     (`gp->next`, a load of the global).  A store into the object sets or
 *     forgets the paths it covers; storing to the global pointer forgets
 *     its paths.  Globals are not followed inside an inlined body, and any
 *     call or inlined body forgets them, so the result does not depend on -O.
 *   - An `owned maybe` member is followed for ownership too: passed to an
 *     owned parameter (`free(q->next)`) or moved into an owned variable, it
 *     is moved, and read or freed again is reported.  A store gives it a new
 *     value; it never leaks on its own (its struct owns it).
 *
 * "Forgotten" is "may be null": the member must be tested again.  A temp
 * used in another block than its definition (`c ? q->next->v : 0`, the join
 * of `?:`) keeps what its definitions agree on, and its nullness per path
 * (the global temps of LtCtx). */

/* path k changes value: the variables linked to it no longer hold it */
static void lt_unlink(LtCtx *c, int k)
{
  if (!c->nlink)
    return;
  for (int v = 0; v < c->nvars; v++)
    if (c->lslot[v] >= 0 && c->link[v] == k)
      c->cur[c->lslot[v]] |= LT_N_NULL;
}

static void lt_path_reset(LtCtx *c, int k)
{
  lt_unlink(c, k);
  /* forgotten (a call that may write it, its base assigned): whatever it
     holds now is not known to own memory -- the call may have released it
     (`s_free(p); p->f = nullptr;`), so assigning it is no leak */
  c->cur[k] = (c->cur[k] & ~(LT_NULLBITS | LT_OWNBITS)) | LT_UNINIT | LT_N_NULL | LT_N_SET | LT_P_FRESH;
}

/* Base b (a variable or a path) changed: every path of it, and every path
   based on those, may be null again; `self` forgets the path b itself too. */
static void lt_forget(LtCtx *c, int b, int self)
{
  if (b == -1 || !c->npaths)
    return;
  if (self && b >= c->nvars)
    lt_path_reset(c, b);
  memset(c->pmark, 0, c->npaths);
  /* a path's base was found before it: one pass in order */
  for (int k = 0; k < c->npaths; k++)
  {
    int pb = c->pbase[k];
    if (pb == b || (pb >= c->nvars && c->pmark[pb - c->nvars]))
    {
      c->pmark[k] = 1;
      lt_path_reset(c, c->nvars + k);
    }
  }
}

/* path k was written: the same member through another base may be the same
   memory (two pointers to one struct), so those paths are forgotten -- the
   same member is the same offset and member name */
static int lt_path_root(LtCtx *c, int k);
static int lt_frame_obj(LtCtx *c, int b);
static void lt_forget_aliases(LtCtx *c, int k)
{
  int tok = c->ir->lt_vars[k].tok, off = c->poff[k - c->nvars], b = c->pbase[k - c->nvars];
  int32_t ix = c->pidx[k - c->nvars];
  /* a struct of this frame named in place: only a local pointer can point
     into it, never a parameter or a global (on entry it did not exist) */
  int frame = lt_frame_obj(c, b);
  for (int p = 0; p < c->npaths; p++)
  {
    if (c->nvars + p == k || c->ir->lt_vars[c->nvars + p].tok != tok)
      continue;
    if (c->pbase[p] == b)
    {
      /* same base: two constant-index paths stay distinct, but if either
         index is a variable and they are not the same variable, they may
         name the same element */
      if (c->pidx[p] == ix || (c->pidx[p] < 0 && ix < 0))
        continue;
      lt_forget(c, c->nvars + p, 1);
      continue;
    }
    if (c->poff[p] == off)
    {
      int r = frame ? lt_path_root(c, c->nvars + p) : 0;
      if (frame && (r < 0 || TCCIR_DECODE_VREG_TYPE(c->ir->lt_vars[r].vreg) == TCCIR_VREG_TYPE_PARAM))
        continue;
      lt_forget(c, c->nvars + p, 1);
    }
  }
}

/* ---- objects: bases that are not pointer variables ---- */
#define LT_STAT_CALLS 7
#define LT_STAT_OTHER 0x80
#define LT_MAX_STAT 32
#define LT_MAX_CLINK 32

/* Instruction i sets a local from a null test of vreg *x (`ok = p != 0`,
   `z = !p`): CMP x,#0 or TEST_ZERO x, then SETIF.  *pol: 1 when the local
   is nonzero for a pointer that is not null. */
static int lt_setif_test(TCCIRState *ir, int i, int32_t *x, int *pol)
{
  IRQuadCompact *q = &ir->compact_instructions[i], *t;
  int cond;
  if (q->op != TCCIR_OP_SETIF || i == 0)
    return 0;
  t = &ir->compact_instructions[i - 1];
  cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, q));
  if (cond != TOK_EQ && cond != TOK_NE)
    return 0;
  if (t->op == TCCIR_OP_CMP)
  {
    IROperand b = tcc_ir_op_get_src2(ir, t);
    if (!irop_is_immediate(b) || b.is_lval || irop_get_imm64_ex(ir, b) != 0)
      return 0;
  }
  else if (t->op != TCCIR_OP_TEST_ZERO)
    return 0;
  IROperand a = tcc_ir_op_get_src1(ir, t);
  if (irop_is_none(a) || !irop_is_vreg_value(a) || lt_is_addr(a) || (*x = irop_get_vreg(a)) < 0)
    return 0;
  *pol = cond == TOK_NE;
  return 1;
}

#define LT_OBJ(j) (-2 - (j))
#define LT_OK_FRAME 0  /* a local struct */
#define LT_OK_GLOBAL 1 /* a global struct */
#define LT_OK_GPTR 2   /* the value of a global pointer */
#define LT_MAX_OBJ 256

static int lt_obj_new(LtCtx *c, int kind, Sym *sym, int off, int size, int tok, int silent, int esize)
{
  if (c->nobj >= c->objcap)
  {
    if (c->objcap >= LT_MAX_OBJ)
      return -1;
    c->objcap = c->objcap ? 2 * c->objcap : 8;
    c->okind = tcc_realloc(c->okind, c->objcap);
    c->osilent = tcc_realloc(c->osilent, c->objcap);
    c->osym = tcc_realloc(c->osym, c->objcap * sizeof(Sym *));
    c->ooff = tcc_realloc(c->ooff, c->objcap * sizeof(int32_t));
    c->osize = tcc_realloc(c->osize, c->objcap * sizeof(int32_t));
    c->otok = tcc_realloc(c->otok, c->objcap * sizeof(int32_t));
    c->oesize = tcc_realloc(c->oesize, c->objcap * sizeof(int32_t));
  }
  int j = c->nobj++;
  c->okind[j] = kind, c->osym[j] = sym, c->ooff[j] = off, c->osize[j] = size, c->otok[j] = tok;
  c->osilent[j] = silent;
  c->oesize[j] = esize;
  return LT_OBJ(j);
}

/* a call, or an inlined body (the same at every -O): the globals' members
   may have changed */
static void lt_forget_globals(LtCtx *c)
{
  for (int j = 0; j < c->nobj; j++)
    if (c->okind[j] == LT_OK_GLOBAL || c->okind[j] == LT_OK_GPTR)
      lt_forget(c, LT_OBJ(j), 0);
}

/* the global SYM may change in a call whose IRLtCall.gkeep is GKEEP */
int tcc_ir_call_writes_global(int gkeep, Sym *sym)
{
  if (!sym)
    return 1;
  if (gkeep == LT_GKEEP_SYS)
    return tcc_sys_global(sym->v); /* libc writes its own: errno, stdout */
  if (gkeep == LT_GKEEP_LEAF)
    return !(sym->type.t & VT_STATIC); /* a leaf cannot reach this unit's statics */
  return 1;
}

/* the globals CALL (NULL: not recorded) cannot write (LT_GKEEP_*) */
static int lt_call_gkeep(const IRLtCall *call)
{
  return call && call->noted && !call->galias ? call->gkeep : 0;
}

/* FUNCPARAMVAL i hands op to argument k of CALL (k past the hidden ones): a
   libc or leaf callee may write a global through it unless it cannot write
   through it (const, no pointer), takes ownership of it, or op is a local's
   address or a constant -- followed through copies and offsets in the block */
static void lt_arg_galias(TCCIRState *ir, IRCFG *cfg, int i, IRLtCall *call, int k, IROperand op)
{
  if (!call || !call->noted || !call->gkeep || call->galias || k < 0)
    return;
  if (k < 32 && k < call->nparams && (((call->keep | call->owned) >> k) & 1))
    return;
  int from = cfg->blocks[cfg->instr_to_block[i]].start_idx;
  for (int d = 0, at = i; d < 6 && !irop_is_none(op); d++)
  {
    if (lt_is_addr(op) || irop_is_plain_imm(op))
      return;
    int32_t vr = irop_get_vreg(op);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || op.is_lval)
      break;
    int j = ix_def(ir, from, at, vr);
    if (j < 0)
      break;
    IRQuadCompact *q = &ir->compact_instructions[j];
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    if (lt_lea_of_local(q, s1))
      return;
    if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB)
      break;
    IROperand s2 = irop_config[q->op].has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    /* the pointer side of an addition */
    op = (q->op == TCCIR_OP_ADD && !irop_is_none(s2) && lt_is_addr(s2) && !lt_is_addr(s1)) ? s2 : s1;
    at = j;
  }
  call->galias = 1;
}

/* ... a call CALL (NULL: not recorded) */
static void lt_forget_globals_call(LtCtx *c, const IRLtCall *call)
{
  const int gkeep = lt_call_gkeep(call);
  for (int j = 0; j < c->nobj; j++)
    if ((c->okind[j] == LT_OK_GLOBAL || c->okind[j] == LT_OK_GPTR) && tcc_ir_call_writes_global(gkeep, c->osym[j]))
      lt_forget(c, LT_OBJ(j), 0);
}

/* a global (struct, or pointer at sym + off): not followed in an inlined body */
static int lt_gobj(LtCtx *c, int kind, Sym *sym, int off)
{
  if (c->cur_inl || !sym)
    return -1;
  for (int j = 0; j < c->nobj; j++)
    if (c->okind[j] == kind && c->osym[j] == sym && (kind != LT_OK_GPTR || c->ooff[j] == off))
      return LT_OBJ(j);
  int esize = 0;
  if (kind == LT_OK_GLOBAL)
    lt_struct_or_array(&sym->type, &esize);
  return lt_obj_new(c, kind, sym, off, 0, sym->v, 0, esize);
}

/* the local struct holding frame offset fo; *rel its offset in it */
static int lt_fobj(LtCtx *c, int fo, int *rel)
{
  for (int j = 0; j < c->nobj; j++)
    if (c->okind[j] == LT_OK_FRAME && fo >= c->ooff[j] && fo < c->ooff[j] + c->osize[j])
    {
      *rel = fo - c->ooff[j];
      return LT_OBJ(j);
    }
  return -1;
}

/* a global owned pointer followed whole (LT_MEMBER_WHOLE) */
static int lt_whole_global(const TCCIRState *ir, Sym *sym)
{
  for (int k = 0; k < ir->lt_nb_gmembers; k++)
    if (ir->lt_gm_syms[k] == sym && (ir->lt_gmembers[k].owned & LT_MEMBER_WHOLE))
      return 1;
  return 0;
}

/* memory named in place: a local struct's (StackLoc[off]) or a global's
   (sym + off); its base and the offset in it, -1 none */
static int lt_direct_base(LtCtx *c, IROperand op, int *off)
{
  if (irop_is_none(op) || !op.is_lval)
    return -1;
  if (lt_frame_mem(op) && irop_is_local(op) && !irop_is_llocal(op) && !op.is_param && c->nobj)
    return lt_fobj(c, irop_get_stack_offset(op), off);
  if (irop_get_tag(op) == IROP_TAG_SYMREF && c->ir->lt_nb_gmembers)
  {
    IRPoolSymref *r = irop_get_symref_ex(c->ir, op);
    int es;
    if (!r || !r->sym || (!lt_struct_or_array(&r->sym->type, &es) && !lt_whole_global(c->ir, r->sym)))
      return -1;
    *off = r->addend;
    return lt_gobj(c, LT_OK_GLOBAL, r->sym, 0);
  }
  return -1;
}

/* an address in place: &s (+ off), &g (+ off); its base and offset, -1 none */
static int lt_obj_addr(LtCtx *c, const IRQuadCompact *q, IROperand op, int *off)
{
  if (irop_is_none(op))
    return -1;
  if (irop_get_tag(op) == IROP_TAG_STACKOFF && (lt_is_addr(op) || (q && lt_lea_of_local(q, op))) && !op.is_param && c->nobj)
    return lt_fobj(c, irop_get_stack_offset(op), off);
  if (irop_get_tag(op) == IROP_TAG_SYMREF && !op.is_lval && c->ir->lt_nb_gmembers)
  {
    IRPoolSymref *r = irop_get_symref_ex(c->ir, op);
    int es;
    if (!r || !r->sym || (!lt_struct_or_array(&r->sym->type, &es) && !lt_whole_global(c->ir, r->sym)))
      return -1;
    *off = r->addend;
    return lt_gobj(c, LT_OK_GLOBAL, r->sym, 0);
  }
  return -1;
}

/* The member (base b, offset off) of record rec, when the offset is the
   member's: in place (`q->next`, `s.next`), or in an element at a constant
   index (`a[1].next` of a local or global array, `p[1].next` through a
   pointer).  *idx the index, -1 none. */
static int lt_member_at(LtCtx *c, int b, int off, const IRLtMember *rec, int *idx)
{
  int j = b <= -2 ? -2 - b : -1;
  *idx = -1;
  if (rec->owned & LT_MEMBER_INNER_IX)
    return 0; /* at a variable index (lt_path_ix) */
  if (j >= 0 && c->okind[j] != LT_OK_GPTR && c->oesize[j] > 0)
  {
    /* an array object: off is from its start */
    if (off < 0 || off % c->oesize[j] != rec->foff)
      return 0;
    *idx = off / c->oesize[j];
    return 1;
  }
  if (off == rec->offset)
    return 1;
  /* through a pointer: element k of what it points at */
  if ((j < 0 || c->okind[j] == LT_OK_GPTR) && rec->offset == rec->foff && rec->esize > 0 && off > rec->foff &&
      (off - rec->foff) % rec->esize == 0)
  {
    *idx = (off - rec->foff) / rec->esize;
    return 1;
  }
  return 0;
}

/* the path (b, off), made when `make`; -1 none (or no room); idx >= 0: an
   array element's member, named `a[idx].m` */
static int lt_path(LtCtx *c, int b, int off, int tok, int ntok, int owned, int idx)
{
  if (b >= 0 && b < c->nvars && c->dalias && c->dalias[b] >= 0)
    b = c->dalias[b];
  for (int k = 0; k < c->npaths; k++)
    if (c->pbase[k] == b && c->poff[k] == off && c->pidx[k] < 0)
      return c->nvars + k;
  if (!tok || c->npaths >= c->pcap)
    return -1;
  int k = c->npaths++, v = c->nvars + k, j = b <= -2 ? -2 - b : -1;
  c->pidx[k] = -1;
  const char *mn;
  char bn[256];
  /* lt_name and get_tok_str may share a buffer: copy the base's name */
  pstrcpy(bn, sizeof bn, j >= 0 ? get_tok_str(c->otok[j], NULL) : lt_name(c, b));
  if (idx >= 0)
    snprintf(bn + strlen(bn), sizeof bn - strlen(bn), "[%d]", idx);
  mn = get_tok_str(ntok ? ntok : tok, NULL);
  c->pbase[k] = b;
  c->poff[k] = off;
  c->pname[k] = tcc_malloc(strlen(bn) + strlen(mn) + 3);
  if (c->pwhole)
    c->pwhole[k] = (owned & LT_MEMBER_WHOLE) != 0;
  if (owned & LT_MEMBER_WHOLE)
    strcpy(c->pname[k], bn); /* the global itself */
  else if (tok == '*')
    sprintf(c->pname[k], "*%s", bn);
  else
    sprintf(c->pname[k], "%s%s%s", bn, idx >= 0 || (j >= 0 && c->okind[j] != LT_OK_GPTR) ? "." : "->", mn);
  /* a path is a maybe variable; an inlined body's are its callee's to report */
  IRLtVar *pv = &c->ir->lt_vars[v];
  memset(pv, 0, sizeof *pv);
  pv->vreg = -1;
  pv->tok = tok;
  pv->kind = ((owned & LT_MEMBER_NOTMAYBE) ? 0 : LTV_MAYBE) | ((owned & LT_MEMBER_OWNED) ? LTV_OWNED : 0) |
             ((owned & LT_MEMBER_HANDLE) ? LTV_HANDLE : 0);
  pv->silent = j >= 0 ? c->osilent[j] : c->ir->lt_vars[b].silent;
  pv->arg_index = -1;
  return v;
}

/* the path of member offset off in the element at index variable ix of
   base b (`a[i].next`, `p[i].next`), made when tok; -1 none */
static int lt_path_ix(LtCtx *c, int b, int off, int32_t ix, int tok, int ntok, int owned)
{
  for (int k = 0; k < c->npaths; k++)
    if (c->pbase[k] == b && c->poff[k] == off && c->pidx[k] == ix)
      return c->nvars + k;
  int in = ix_name(c->ir, ix);
  if (!tok || !in || c->npaths >= c->pcap)
    return -1;
  int k = c->npaths++, v = c->nvars + k, j = b <= -2 ? -2 - b : -1;
  char bn[256];
  pstrcpy(bn, sizeof bn, j >= 0 ? get_tok_str(c->otok[j], NULL) : lt_name(c, b));
  const char *mn = get_tok_str(ntok ? ntok : tok, NULL), *at;
  if ((owned & LT_MEMBER_INNER_IX) && (at = strstr(mn, "[]")))
  {
    /* in an array member: `v->arr[i].p` */
    pstrcat(bn, sizeof bn, j >= 0 && c->okind[j] != LT_OK_GPTR ? "." : "->");
    snprintf(bn + strlen(bn), sizeof bn - strlen(bn), "%.*s[%s]", (int)(at - mn), mn, get_tok_str(in, NULL));
    mn = get_tok_str(ntok, NULL) + (at - mn) + 2;
  }
  else
    snprintf(bn + strlen(bn), sizeof bn - strlen(bn), "[%s].", get_tok_str(in, NULL));
  c->pbase[k] = b;
  c->poff[k] = off;
  c->pidx[k] = ix;
  c->pname[k] = tcc_malloc(strlen(bn) + strlen(mn) + 1);
  sprintf(c->pname[k], "%s%s", bn, mn);
  c->nixpaths++;
  IRLtVar *pv = &c->ir->lt_vars[v];
  memset(pv, 0, sizeof *pv);
  pv->vreg = -1;
  pv->tok = tok;
  pv->kind = ((owned & LT_MEMBER_NOTMAYBE) ? 0 : LTV_MAYBE) | ((owned & LT_MEMBER_OWNED) ? LTV_OWNED : 0) |
             ((owned & LT_MEMBER_HANDLE) ? LTV_HANDLE : 0);
  pv->silent = j >= 0 ? c->osilent[j] : c->ir->lt_vars[b].silent;
  pv->arg_index = -1;
  return v;
}

/* op's value as a pointer: the variable or path whose pointer value it is,
   plus *off; -1 when it is not one */
static int lt_addr_base(LtCtx *c, IROperand op, int *off)
{
  int32_t vreg;
  *off = 0;
  if (irop_is_none(op) || !irop_is_vreg_value(op) || lt_is_addr(op) || (vreg = irop_get_vreg(op)) < 0)
    return -1;
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
  {
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    if (!lt_temp_valid(c, vreg))
      return -1;
    *off = c->toff[pos];
    return c->tbase[pos];
  }
  return lt_map(c, vreg);
}

/* the path a temp's value is the address of, -1 none */
static int lt_temp_path(LtCtx *c, IROperand op)
{
  int32_t vreg = irop_get_vreg(op);
  if (vreg < 0 || !lt_temp_valid(c, vreg))
    return -1;
  return c->taddr[TCCIR_DECODE_VREG_POSITION(vreg)];
}

/* *T, T holding a path's address: the member read or written in place */
static int lt_deref_path(LtCtx *c, IROperand op)
{
  int b, off;
  if (irop_is_none(op) || !op.is_lval)
    return -1;
  if (irop_get_tag(op) == IROP_TAG_VREG)
    return lt_temp_path(c, op);
  /* a local or global struct's member named in place (`g.next`) */
  if (!c->pcap || (b = lt_direct_base(c, op, &off)) == -1)
    return -1;
  if (c->okind[-2 - b] == LT_OK_GLOBAL)
    for (int r = 0; r < c->ir->lt_nb_gmembers; r++)
      if (c->ir->lt_gm_syms[r] == c->osym[-2 - b] && c->ir->lt_gmembers[r].offset == off)
      {
        const IRLtMember *gm = &c->ir->lt_gmembers[r];
        int idx = c->oesize[-2 - b] > 0 ? (off - gm->foff) / c->oesize[-2 - b] : -1;
        return lt_path(c, b, off, gm->tok, gm->ntok, gm->owned, idx);
      }
  return lt_path(c, b, off, 0, 0, 0, -1);
}

/* what a store through dest (not a path's own store) overwrites: a path
   (base, offset) reached without the member's record */
static int lt_store_hits_path(LtCtx *c, IROperand dest)
{
  int off, b;
  if (!c->npaths || irop_is_none(dest) || irop_get_tag(dest) != IROP_TAG_VREG || !dest.is_lval)
    return -1;
  IROperand val = dest;
  val.is_lval = 0;
  if ((b = lt_addr_base(c, val, &off)) == -1)
    return -1;
  return lt_path(c, b, off, 0, 0, 0, -1);
}

/* An argument handed to a parameter that may write through it: what the
   call forgets -- the state index (a variable or path) whose paths go, and
   whether that index itself goes (`&q->next`: the path).  -1 nothing. */
static int lt_arg_target(LtCtx *c, IROperand op, int *self)
{
  int k;
  *self = 0;
  if (!c->npaths || irop_is_none(op))
    return -1;
  /* the member's value itself (q->next passed): what it points to */
  if ((k = lt_deref_path(c, op)) >= 0)
    return k;
  if (irop_get_tag(op) == IROP_TAG_VREG && op.is_lval)
    return -1; /* some other memory's value: not followed */
  if ((k = lt_temp_path(c, op)) >= 0)
  {
    *self = 1;
    return k;
  }
  /* &s, &g, or into them: every maybe member of the object */
  if ((k = lt_pointer_var(c, op)) >= 0)
    return k;
  {
    int off, b = lt_addr_base(c, op, &off);
    if (b <= -2)
      return b;
    if (b == -1 && (b = lt_obj_addr(c, NULL, op, &off)) <= -2)
      return b;
  }
  return -1;
}

static void lt_note_move(LtCtx *c, int v);

/* a member named tok of a tagged union (the variants): what it owns is the
   tag check's (tcc_ir_tag_check), live only while the tag selects it */
static int lt_tagged_tok(int tok)
{
  for (int t = 0; t < yasc_ntagged; t++)
    if (yasc_tagged_member(&yasc_tagged[t], tok) >= 0)
      return 1;
  return 0;
}

/* T (lt_arg_target) handed to a `T * view` parameter of call (a method's
   self): the owned members of it must be valid there -- the callee may read
   or replace them, and a `drop` one frees them.  A local struct's are the
   slot check's. */
static void lt_members_handed(LtCtx *c, int t, const IRLtCall *call, int line)
{
  if (t == -1 || (t <= -2 && c->okind[-2 - t] == LT_OK_FRAME))
    return;
  for (int k = 0; k < c->npaths; k++)
  {
    int v = c->nvars + k;
    uint8_t st = c->cur[v] & LT_OWNBITS;
    if (c->pbase[k] != t || c->pidx[k] >= 0 || !lt_owned(c, v) || lt_silent(c, v) || !(st & LT_MOVED) ||
        (lt_maybe(c, v) && (c->cur[v] & LT_NULLBITS) == LT_N_NULL) || lt_tagged_tok(c->ir->lt_vars[v].tok))
      continue;
    char bn[128];
    pstrcpy(bn, sizeof bn, t >= 0 ? lt_name(c, t) : get_tok_str(c->otok[-2 - t], NULL));
    if (call->callee)
      tcc_warning_c(warn_lifetime)("%i:'%s' %s %s when '%s' is handed to '%s': give it a new value first", line,
                                   lt_name(c, v), st == LT_MOVED ? "is" : "may be",
                                   c->move_drop[v] ? lt_freed(c, v) : "moved", bn, get_tok_str(call->callee, NULL));
    else
      tcc_warning_c(warn_lifetime)("%i:'%s' %s %s when '%s' is handed to a call: give it a new value first", line,
                                   lt_name(c, v), st == LT_MOVED ? "is" : "may be",
                                   c->move_drop[v] ? lt_freed(c, v) : "moved", bn);
    lt_note_move(c, v);
  }
}

/* the call happened: what it may have written is forgotten (flags & 1: T
   itself too); flags & 2, a `drop struct T * view` parameter: T's owned
   members are released */
static void lt_forget_call(LtCtx *c, int t, int flags, int line)
{
  lt_forget(c, t, flags & 1);
  if (!(flags & 2) || (t <= -2 && c->okind[-2 - t] == LT_OK_FRAME))
    return;
  for (int k = 0; k < c->npaths; k++)
  {
    int v = c->nvars + k;
    if (c->pbase[k] != t || c->pidx[k] >= 0 || !lt_owned(c, v))
      continue;
    c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | LT_MOVED;
    c->move_line[v] = line;
    c->move_drop[v] = 1;
  }
}

/* an inlined call's inout parameter bound to T: forgotten when its
   bindings end (lt_bind_flush) */
static void lt_bind_pend(LtCtx *c, int t, int flags, int line)
{
  if (c->nbpend == c->bpendcap)
  {
    c->bpendcap = c->bpendcap ? 2 * c->bpendcap : 8;
    c->bpend = tcc_realloc(c->bpend, c->bpendcap * 3 * sizeof(int32_t));
  }
  c->bpend[3 * c->nbpend] = t;
  c->bpend[3 * c->nbpend + 1] = flags;
  c->bpend[3 * c->nbpend + 2] = line;
  c->nbpend++;
}

static void lt_bind_flush(LtCtx *c)
{
  for (int k = 0; k < c->nbpend; k++)
    lt_forget_call(c, c->bpend[3 * k], c->bpend[3 * k + 1], c->bpend[3 * k + 2]);
  c->nbpend = 0;
}

/* lt_read_var, and a maybe member read in place (`*T`, T its address) */
static int lt_read_value(LtCtx *c, IROperand op)
{
  int v = lt_read_var(c, op);
  return v >= 0 ? v : lt_deref_path(c, op);
}

/* v, a global followed whole: its nullness is not followed (c->pwhole) */
static int lt_whole(LtCtx *c, int v)
{
  return v >= c->nvars && c->pwhole && c->pwhole[v - c->nvars];
}

/* Is a value that may be null in op?  A maybe variable or member says so by
   its state, a temp by what defined it, the constant 0 always; anything else
   -- a plain pointer, other memory, arithmetic -- is taken to be a pointer. */
static int lt_value_null(LtCtx *c, IROperand op)
{
  int v;
  int32_t vreg;
  if (irop_is_none(op))
    return LT_N_SET;
  if (irop_is_immediate(op) && !op.is_lval)
    return irop_get_imm64_ex(c->ir, op) == 0 ? LT_N_NULL : LT_N_SET;
  if ((v = lt_read_var(c, op)) >= 0)
    return lt_maybe(c, v) && !lt_whole(c, v) ? c->cur[v] & LT_NULLBITS : LT_N_SET;
  vreg = irop_get_vreg(op);
  if (vreg >= 0 && irop_is_vreg_value(op) && lt_temp_valid(c, vreg))
    return lt_tnull(c, TCCIR_DECODE_VREG_POSITION(vreg));
  /* a maybe member read in place (one that is never null: not null) */
  if ((v = lt_deref_path(c, op)) >= 0)
    return lt_maybe(c, v) && !lt_whole(c, v) ? c->cur[v] & LT_NULLBITS : LT_N_SET;
  return LT_N_SET;
}

/* a '?' argument that chooses a borrowed result: proven not null here --
   an address, a tracked variable or member tested, a temp known set.
   Anything the flow does not follow is not proven (*var: the variable) */
static int lt_sel_proven(LtCtx *c, IROperand op, int *var)
{
  int v;
  int32_t vreg;
  *var = -1;
  if (irop_is_none(op))
    return 0;
  if (lt_is_addr(op))
    return 1;
  if (irop_is_immediate(op) && !op.is_lval)
    return irop_get_imm64_ex(c->ir, op) != 0;
  if ((v = lt_read_var(c, op)) >= 0)
  {
    *var = v;
    return !lt_maybe(c, v) || (c->cur[v] & LT_NULLBITS) == LT_N_SET;
  }
  vreg = irop_get_vreg(op);
  if (vreg >= 0 && irop_is_vreg_value(op) && lt_temp_valid(c, vreg))
    return lt_tnull(c, TCCIR_DECODE_VREG_POSITION(vreg)) == LT_N_SET;
  if ((v = lt_deref_path(c, op)) >= 0)
  {
    *var = v;
    return !lt_maybe(c, v) || (c->cur[v] & LT_NULLBITS) == LT_N_SET;
  }
  return 0;
}

static const char *lt_null_what(int st)
{
  return st == LT_N_NULL ? "a null pointer" : "a pointer that may be null";
}

/* v (a variable, or a member path: `c->fd`) holds an int handle */
static int lt_handle(LtCtx *c, int v)
{
  return v >= 0 && v < c->nvars + c->npaths && (c->ir->lt_vars[v].kind & LTV_HANDLE);
}

/* an int handle's value: invalid (< 0), valid, or either */
static int lt_handle_null(LtCtx *c, IROperand op)
{
  int v;
  if (irop_is_none(op))
    return LT_N_SET;
  if (irop_is_immediate(op) && !op.is_lval)
    return irop_get_imm64_ex(c->ir, op) < 0 ? LT_N_NULL : LT_N_SET;
  if ((v = lt_read_var(c, op)) >= 0 && lt_handle(c, v))
    return lt_maybe(c, v) ? c->cur[v] & LT_NULLBITS : LT_N_SET;
  if (v >= 0)
    return LT_N_SET;
  {
    int st = lt_value_null(c, op);
    return (st & LT_N_NULL) ? st : LT_N_SET;
  }
}

/* argument K (from 0) of CALLEE, a parameter that may not be null, gets a
   value that may be */
static void lt_null_arg(LtCtx *c, int st, int k, int callee, int line)
{
  if (callee)
    tcc_warning_c(warn_lifetime)("%i:%s is passed as argument %d of '%s', which is not '?'", line,
                                 lt_null_what(st), k + 1, get_tok_str(callee, NULL));
  else
    tcc_warning_c(warn_lifetime)("%i:%s is passed as argument %d, which is not '?'", line, lt_null_what(st), k + 1);
}

/* a value with no name dereferenced where it may be null, once per line */
static void lt_report_unnamed(LtCtx *c, int st, int line)
{
  if (!c->report || c->cur_inl)
    return;
  for (int k = 0; k < 8 && k < c->nunnamed; k++)
    if (c->unnamed_lines[k] == line)
      return;
  c->unnamed_lines[c->nunnamed++ % 8] = line;
  tcc_warning_c(warn_lifetime)("%i:%s is dereferenced", line, lt_null_what(st));
}

/* *p where p is maybe */
static void lt_deref(LtCtx *c, int v, int line)
{
  uint8_t st = c->cur[v] & LT_NULLBITS;
  if (!lt_maybe(c, v) || !(st & LT_N_NULL))
    return;
  if (c->ir->lt_vars[v].kind & LTV_RESULT)
  {
    /* an inlined call's result: a value with no name, as the call's */
    lt_report_unnamed(c, st, line);
  }
  else if (!lt_silent(c, v))
    tcc_warning_c(warn_lifetime)("%i:'%s' %s null where it is dereferenced", line, lt_name(c, v),
                                 st == LT_N_NULL ? "is" : "may be");
  /* reported once: past here it was not */
  c->cur[v] = (c->cur[v] & ~LT_NULLBITS) | LT_N_SET;
}

/* *T, T a temp holding a value with no name that may be null: a call's
   result (`find(k)->v`), the join of `?:` (`(c ? p : q)->v`).  A value
   copied from a variable or member is that one's to report (lt_deref). */
static void lt_deref_value(LtCtx *c, IROperand op, int line)
{
  int32_t vreg;
  int pos, g, st;
  if (irop_is_none(op) || irop_get_tag(op) != IROP_TAG_VREG || !op.is_lval || (vreg = irop_get_vreg(op)) < 0 ||
      !lt_temp_valid(c, vreg))
    return;
  pos = TCCIR_DECODE_VREG_POSITION(vreg);
  if (c->palias[pos] >= 0 || c->alias[pos] >= 0)
    return;
  /* a member of it (`find(k)->next`): the value it is an offset from */
  if (c->tderiv[pos] >= 0)
  {
    pos = c->tderiv[pos];
    if (!lt_tpos_valid(c, pos) || c->palias[pos] >= 0 || c->alias[pos] >= 0)
      return;
  }
  st = lt_tnull(c, pos) & LT_NULLBITS;
  if (!(st & LT_N_NULL))
    return;
  lt_report_unnamed(c, st, lt_deref_line(c, op, line));
  /* reported once */
  g = c->tglob ? c->tglob[pos] : -1;
  if (g >= 0)
    c->cur[c->gslot + g] = LT_N_SET;
  else
    c->tnull[pos] = LT_N_SET;
}

/* the out parameter a plain copy variable stands for, else v itself */
static int lt_out_of(LtCtx *c, int v)
{
  return v >= 0 && v < c->nvars && c->out_alias && c->out_alias[v] >= 0 ? c->out_alias[v] : v;
}

/* *p of an out parameter: read before it was written? */
static void lt_out_read(LtCtx *c, int v, int line)
{
  uint8_t st = c->cur[v] & LT_WBITS;
  if (lt_inout(c, v))
  {
    if ((st & LT_W_NO) && c->report && c->io)
      c->io[v] |= LT_IO_RBW;
    return;
  }
  if (!lt_out(c, v) || !(st & LT_W_NO))
    return;
  if (c->ir->lt_vars[v].out_maybe && c->report && c->io)
    c->io[v] |= LT_IO_RBW; /* reported here: -Wparam-access says nothing more */
  if (!lt_silent(c, v))
    tcc_warning_c(warn_lifetime)("%i:'*%s' %s read before it is written", line, lt_name(c, v),
                                 st == LT_W_NO ? "is" : "may be");
  c->cur[v] = (c->cur[v] & ~LT_WBITS) | LT_W_YES;
}

/* *p written -- or p handed somewhere that may write it */
static void lt_out_write(LtCtx *c, int v)
{
  if (lt_inout(c, v))
  {
    c->cur[v] = (c->cur[v] & ~LT_WBITS) | LT_W_YES;
    if (c->report && c->io)
      c->io[v] |= LT_IO_WRITTEN;
  }
  else if (v >= 0 && lt_out(c, v))
    c->cur[v] = (c->cur[v] & ~LT_WBITS) | LT_W_YES;
}

/* Q passes its argument to a read-only (`in` / `const`) parameter: never writes it */
static int lt_outkeep_arg(LtCtx *c, IRQuadCompact *q, IROperand src2)
{
  int64_t enc;
  int call_id, k;
  IRLtCall *call;
  if (q->op != TCCIR_OP_FUNCPARAMVAL)
    return 0;
  enc = irop_get_imm64_ex(c->ir, src2);
  call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
  call = call_id >= 0 && call_id < c->ir->lt_nb_calls ? &c->ir->lt_calls[call_id] : NULL;
  return call && call->known && (k -= call->implicit) >= 0 && k < 32 && k < call->nparams &&
         !(((call->out | call->outmaybe) >> k) & 1) && ((call->keep >> k) & 1);
}

/* Q passes its argument to a `?out` parameter: never read there, maybe not written */
static int lt_outmaybe_arg(LtCtx *c, IRQuadCompact *q, IROperand src2)
{
  int64_t enc;
  int call_id, k;
  IRLtCall *call;
  if (q->op != TCCIR_OP_FUNCPARAMVAL)
    return 0;
  enc = irop_get_imm64_ex(c->ir, src2);
  call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
  call = call_id >= 0 && call_id < c->ir->lt_nb_calls ? &c->ir->lt_calls[call_id] : NULL;
  return call && call->known && (k -= call->implicit) >= 0 && k < 32 && k < call->nparams &&
         ((call->outmaybe >> k) & 1);
}

/* Q binds its value to an inlined callee's `?out` parameter */
static int lt_outmaybe_bind(LtCtx *c, IRQuadCompact *q, IROperand dest)
{
  int32_t dv;
  int d;
  if ((q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_STORE) || irop_is_none(dest) || !irop_dest_defines_vreg(dest) ||
      (dv = irop_get_vreg(dest)) < 0 ||
      TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_VAR || (d = lt_map(c, dv)) < 0 || d >= c->nvars)
    return 0;
  return c->ir->lt_vars[d].out_maybe && c->ir->lt_vars[d].arg_index >= 0;
}

/* an inout parameter's pointer handed on (Q: a call's argument, a store, a
   return): an `out` parameter of the callee writes the target, an `in` one
   (const target, or no pointer) reads it, anything else may do both */
static void lt_inout_pass(LtCtx *c, int v, IRQuadCompact *q, IROperand src2, int line)
{
  int rd = 1, wr = 1;
  if (q->op == TCCIR_OP_FUNCPARAMVAL)
  {
    int64_t enc = irop_get_imm64_ex(c->ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
    IRLtCall *call = call_id >= 0 && call_id < c->ir->lt_nb_calls ? &c->ir->lt_calls[call_id] : NULL;
    if (call && call->known && (k -= call->implicit) >= 0 && k < 32 && k < call->nparams)
    {
      if (((call->out | call->outmaybe) >> k) & 1)
        rd = 0;
      else if ((call->keep >> k) & 1)
        wr = 0;
    }
  }
  if (rd)
    lt_out_read(c, v, line);
  if (wr)
    lt_out_write(c, v);
}

static void lt_note_move(LtCtx *c, int v)
{
  tcc_note("%i:'%s' was %s here", c->move_line[v], lt_name(c, v), c->move_drop[v] ? lt_freed(c, v) : "moved");
}

/* borrower row R holds, on this path, a pointer into owner O (an owned
   variable; -1 none) in state OST, or what row SR holds (-1 none) */
static void lt_brow_set_st(LtCtx *c, int r, int o, uint8_t ost, int sr)
{
  uint8_t *e = c->cur + c->bbase + c->brow_at[r];
  for (int j = 0; j < c->brow_n[r]; j++)
  {
    int32_t oj = c->brow_own[r * LT_MAX_BOWN + j];
    uint8_t s = oj == o ? ost : LT_UNINIT;
    for (int k = 0; sr >= 0 && s == LT_UNINIT && k < c->brow_n[sr]; k++)
      if (c->brow_own[sr * LT_MAX_BOWN + k] == oj && (c->cur[c->bbase + c->brow_at[sr] + k] & LT_OWNBITS))
        s = c->cur[c->bbase + c->brow_at[sr] + k] & LT_OWNBITS;
    e[j] = (e[j] & ~LT_OWNBITS) | s;
  }
}

static void lt_brow_set(LtCtx *c, int r, int o, int sr)
{
  lt_brow_set_st(c, r, o, LT_OWN, sr);
}

/* row R (named NAME) read: any owner it may borrow from gone is reported,
   once -- from there on it borrows nothing known */
static void lt_brow_use(LtCtx *c, int r, const char *name, int silent, int line)
{
  uint8_t *e = c->cur + c->bbase + c->brow_at[r];
  for (int j = 0; j < c->brow_n[r]; j++)
    if (e[j] & LT_MOVED)
    {
      int o = c->brow_own[r * LT_MAX_BOWN + j];
      if (!silent && c->report && !(c->ctx_dropped && (e[j] & LT_OWNBITS) != LT_MOVED))
      {
        tcc_warning_c(warn_lifetime)("%i:'%s' %s used after '%s', which it %s from, was %s", line, name,
                                     (e[j] & LT_OWNBITS) == LT_MOVED ? "is" : "may be", lt_name(c, o),
                                     (e[j] & LT_UNINIT) ? "may borrow" : "borrows", c->move_drop[o] ? "freed" : "moved");
        lt_note_move(c, o);
      }
      for (int k = 0; k < c->brow_n[r]; k++)
        e[k] = (e[k] & ~LT_OWNBITS) | LT_UNINIT;
      break;
    }
}

/* the global temp a pointer value is read from (a copy of the temp, or an
   offset from it), -1 none */
static int lt_src_glob(LtCtx *c, const IRQuadCompact *q, IROperand src1, IROperand src2, int is_copy)
{
  if (!c->tglob || (!is_copy && q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB))
    return -1;
  for (int k = 0; k < 1 + (q->op == TCCIR_OP_ADD); k++)
  {
    IROperand o = k ? src2 : src1;
    int32_t vr = irop_is_none(o) ? -1 : irop_get_vreg(o);
    int pos;
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || !irop_is_vreg_value(o) || o.is_lval ||
        (pos = TCCIR_DECODE_VREG_POSITION(vr)) >= c->nalias || c->tglob[pos] < 0)
      continue;
    return c->tglob[pos];
  }
  return -1;
}

/* ... its row, -1 none */
static int lt_src_bvar(LtCtx *c, const IRQuadCompact *q, IROperand src1, IROperand src2, int is_copy);

static int lt_src_brow(LtCtx *c, const IRQuadCompact *q, IROperand src1, IROperand src2, int is_copy)
{
  int g = c->gbrow ? lt_src_glob(c, q, src1, src2, is_copy) : -1, v;
  if (g >= 0)
    return c->gbrow[g];
  /* a variable borrowing from several owners */
  if (c->vbrow && (v = lt_src_bvar(c, q, src1, src2, is_copy)) >= 0)
    return c->vbrow[v];
  return -1;
}

/* a read of v that does not move it */
static void lt_use(LtCtx *c, int v, int line)
{
  uint8_t st = c->cur[v] & LT_OWNBITS;
  if (c->vbrow && v < c->nvars && c->vbrow[v] >= 0)
  {
    lt_brow_use(c, c->vbrow[v], lt_name(c, v), lt_silent(c, v), line);
    return;
  }
  if (!(st & LT_MOVED))
    return;
  if (!lt_owned(c, v))
  {
    /* a borrowing pointer whose owner was moved or freed */
    int o = c->borrow[v];
    if (!lt_silent(c, v) && o >= 0 && !(c->ctx_dropped && (st & (LT_OWN | LT_UNINIT))))
    {
      tcc_warning_c(warn_lifetime)("%i:'%s' %s used after '%s', which it borrows from, was %s", line, lt_name(c, v),
                                   (st & (LT_OWN | LT_UNINIT)) ? "may be" : "is", lt_name(c, o),
                                   c->move_drop[o] ? lt_freed(c, o) : "moved");
      lt_note_move(c, o);
    }
    c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | LT_UNINIT;
    return;
  }
  if (!lt_silent(c, v) && !(c->ctx_dropped && st != LT_MOVED))
  {
    if (c->binds_drop && c->move_drop[v])
      tcc_warning_c(warn_lifetime)("%i:'%s' %s %s twice", line, lt_name(c, v), st == LT_MOVED ? "is" : "may be",
                                   lt_freed(c, v));
    else
      tcc_warning_c(warn_lifetime)("%i:'%s' %s used after it was %s", line, lt_name(c, v),
                                   st == LT_MOVED ? "is" : "may be", c->move_drop[v] ? lt_freed(c, v) : "moved");
    lt_note_move(c, v);
  }
  /* reported once: from here on nothing is known about it (a member: not
     that it owns memory either, when it is assigned again) */
  c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | LT_UNINIT | (v >= c->nvars ? LT_P_FRESH : 0);
}

/* o was moved or freed: what borrows from it now points at what it no longer owns */
static void lt_owner_gone(LtCtx *c, int o)
{
  for (int v = 0; v < c->nv; v++)
    if (c->borrow[v] == o && (c->cur[v] & LT_OWN))
      c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | LT_MOVED;
  for (int r = 0; r < c->nbrow; r++)
    for (int j = 0; j < c->brow_n[r]; j++)
      if (c->brow_own[r * LT_MAX_BOWN + j] == o)
      {
        uint8_t *e = c->cur + c->bbase + c->brow_at[r] + j;
        if (*e & LT_OWN)
          *e = (*e & ~LT_OWN) | LT_MOVED;
      }
}

/* v handed on: into an owned parameter (`drop`: freed) or returned */
static void lt_move(LtCtx *c, int v, int drop, int line)
{
  uint8_t st = c->cur[v] & LT_OWNBITS;
  if ((st & LT_MOVED) && !lt_silent(c, v) && !(c->ctx_dropped && st != LT_MOVED))
  {
    if (drop && c->move_drop[v])
      tcc_warning_c(warn_lifetime)("%i:'%s' %s %s twice", line, lt_name(c, v), st == LT_MOVED ? "is" : "may be",
                                   lt_freed(c, v));
    else
      tcc_warning_c(warn_lifetime)("%i:'%s' %s used after it was %s", line, lt_name(c, v),
                                   st == LT_MOVED ? "is" : "may be", c->move_drop[v] ? lt_freed(c, v) : "moved");
    lt_note_move(c, v);
  }
  c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | LT_MOVED;
  c->move_line[v] = line;
  c->move_drop[v] = drop;
  lt_owner_gone(c, v);
}

/* v still owns memory where it is about to be lost */
static void lt_leak(LtCtx *c, int v, int line, const char *where)
{
  uint8_t st = c->cur[v] & LT_OWNBITS;
  /* a member's memory belongs to its struct: it leaks with it, if at all */
  if (!lt_owned(c, v) || !(st & LT_OWN) || lt_silent(c, v) || v >= c->nvars || c->ir->lt_vars[v].no_leak)
    return;
  if (c->ctx_dropped && st != LT_OWN)
    return;
  tcc_warning_c(warn_lifetime)("%i:'%s' leaks: it %s %s %s", line, lt_name(c, v),
                               st == LT_OWN ? "still owns" : "may still own",
                               v < c->nvars && (c->ir->lt_vars[v].kind & LTV_HANDLE) ? "a handle" : "memory", where);
}

/* base b is a struct object of this frame */
static int lt_frame_obj(LtCtx *c, int b)
{
  return b <= -2 && c->okind[-2 - b] == LT_OK_FRAME;
}

/* path k's root: the variable or object its chain of bases starts at */
static int lt_path_root(LtCtx *c, int k)
{
  int b = k;
  while (b >= c->nvars)
    b = c->pbase[b - c->nvars];
  return b;
}

/* Path k, an owned member reached through a pointer, an alias or a global,
   is assigned again: what it held, unless released first, leaks.  On entry
   (and after a call forgot it) it may hold owned memory: valid unless out
   or fresh.  A local struct's own member is the slot check's (sc_leak). */
static void lt_path_overwrite(LtCtx *c, int k, int line)
{
  uint8_t st = c->cur[k] & LT_OWNBITS;
  int root;
  if (!lt_owned(c, k) || lt_silent(c, k) || c->cur_inl || (c->cur[k] & LT_P_FRESH) || !(c->cur[k] & LT_N_SET))
    return;
  if (lt_tagged_tok(c->ir->lt_vars[k].tok))
    return; /* a variant's: the tag check's (live only while the tag selects it) */
  /* a local struct's member is the slot check's; a view parameter's target
     is read-only (an owned one's members start LT_P_FRESH: lt_entry_state) */
  root = lt_path_root(c, k);
  if (root <= -2 ? lt_frame_obj(c, root)
                 : root < 0 || (TCCIR_DECODE_VREG_TYPE(c->ir->lt_vars[root].vreg) == TCCIR_VREG_TYPE_PARAM &&
                                !lt_inout(c, root) && !lt_out(c, root) && !c->ir->lt_vars[root].out_maybe &&
                                !lt_owned(c, root)))
    return;
  if (st & LT_UNINIT)
    st = (st & ~LT_UNINIT) | LT_OWN;
  if (!(st & LT_OWN) || (c->ctx_dropped && st != LT_OWN))
    return;
  tcc_warning_c(warn_lifetime)("%i:'%s' leaks: it %s %s when it is assigned again", line, lt_name(c, k),
                               st == LT_OWN ? "still owns" : "may still own",
                               (c->ir->lt_vars[k].kind & LTV_HANDLE) ? "a handle" : "memory");
}

static void lt_events_at(LtCtx *c, int i)
{
  for (int k = c->ev_first[i]; k < c->ev_first[i + 1]; k++)
  {
    int v = c->ev[k].var;
    if (v <= LT_EV_RESULT(0))
    {
      /* an inlined body's result: as maybe as its type says */
      v = LT_EV_RESULT(0) - v;
      if (!c->ir->lt_vars[v].untracked)
        c->cur[v] = (c->cur[v] & ~LT_NULLBITS) | LT_N_NULL | LT_N_SET;
      continue;
    }
    if (v == LT_EV_RETURN || c->ir->lt_vars[v].untracked)
      continue;
    lt_leak(c, v, c->ev[k].line, "at the end of its scope");
    c->cur[v] = LT_UNINIT | LT_N_SET | (c->cur[v] & LT_WBITS);
    for (int row = 0; row < c->nclink && c->clbase >= 0; row++)
      if (c->cl_x[row] == v)
        c->cur[c->clbase + row] = LT_N_NULL;
    if (c->nlink && v < c->nvars && c->lslot[v] >= 0)
      c->cur[c->lslot[v]] |= LT_N_NULL;
    lt_forget(c, v, 0);
  }
}

static int lt_ends_flow(TCCIRState *ir, IRQuadCompact *q)
{
  switch (q->op)
  {
  case TCCIR_OP_JUMP:
  case TCCIR_OP_RETURNVALUE:
  case TCCIR_OP_RETURNVOID:
  case TCCIR_OP_IJUMP:
  case TCCIR_OP_SWITCH_TABLE:
    return 1;
  default:
    return tcc_ir_cfg_instr_ends_flow(ir, q);
  }
}

/* V, an inlined call's view result variable: the owner the parameters its
   result borrows from were bound to (one, the same for all), -1 none; -2 V
   is no such variable */
static int lt_pres_owner(LtCtx *c, int v)
{
  const TCCIRState *ir = c->ir;
  for (int e = 0; e < ir->lt_nb_pres; e++)
  {
    const int32_t *r = &ir->lt_pres[(2 + YASC_BORROWS_MAX_PARAMS) * e];
    int o = -1;
    if (r[0] != v)
      continue;
    for (int j = 0; j < r[1]; j++)
    {
      int b = r[2 + j] >= 0 && r[2 + j] < c->nvars ? c->bind_owner[r[2 + j]] : -1;
      if (b >= 0 && o >= 0 && b != o)
        return -1; /* several: as a call's, not followed */
      if (b >= 0)
        o = b;
    }
    return r[1] < 0 ? -1 : o;
  }
  return -2;
}

/* OP, a call's result in a temp: the owned variable passed where that
   call's result borrows from, -1 */
static int lt_call_result_owner(LtCtx *c, IROperand op)
{
  int32_t vr = irop_is_none(op) || op.is_lval || !irop_is_vreg_value(op) ? -1 : irop_get_vreg(op);
  int bc;
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    return -1;
  bc = lt_tcall(c, TCCIR_DECODE_VREG_POSITION(vr));
  return bc >= 0 && bc < c->ncall_bsrc ? c->call_bsrc[bc] : -1;
}

/* the owned variable (or owned member path) a pointer value computed by Q
   points into: a copy of it, an offset from it, the result of a call that
   borrows from it (strchr(b, c)); -1 none.  SELF: the variable assigned. */
static int lt_borrow_from(LtCtx *c, const IRQuadCompact *q, IROperand src1, IROperand src2, int is_copy, int self)
{
  int from = -1, bc = -1;
  if (is_copy && !(irop_get_tag(src1) == IROP_TAG_VREG && src1.is_lval))
    from = lt_pointer_var(c, src1);
  else if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
    from = lt_pointer_var(c, src1) >= 0 ? lt_pointer_var(c, src1) : lt_pointer_var(c, src2);
  /* the result of a call that borrows from an owned argument (strchr(b, c)) */
  if (q->op == TCCIR_OP_FUNCCALLVAL)
    bc = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(c->ir, src2));
  else if (from < 0 && (is_copy || q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB))
    for (int k = 0; k < 1 + (q->op != TCCIR_OP_SUB && !is_copy) && bc < 0; k++)
    {
      IROperand o = k ? src2 : src1;
      if (!irop_is_none(o) && irop_is_vreg_value(o) && !o.is_lval && irop_get_vreg(o) >= 0 &&
          TCCIR_DECODE_VREG_TYPE(irop_get_vreg(o)) == TCCIR_VREG_TYPE_TEMP)
        bc = lt_tcall(c, TCCIR_DECODE_VREG_POSITION(irop_get_vreg(o)));
    }
  if (from < 0 && bc >= 0 && bc < c->ncall_bsrc && c->call_bsrc[bc] >= 0)
    from = c->call_bsrc[bc];
  /* an inlined call's view result (-O1+): what its declared result borrows,
     whatever the body returned -- a call's result at -O0 */
  if (c->bind_owner && c->ir->lt_nb_pres)
  {
    int r = self >= 0 && self < c->nvars ? lt_pres_owner(c, self) : -2;
    if (r != -2)
      from = r;
    /* a copy of (or an offset from) such a result: what it borrows */
    else if (from >= 0 && from < c->nvars && !lt_owned(c, from) && lt_pres_owner(c, from) != -2)
      from = c->borrow[from] >= 0 ? c->borrow[from] : -1;
  }
  /* a copy of (or an offset from) a pointer borrowing from one owner: that
     owner (several owners: lt_src_bvar) */
  if (from >= 0 && from < c->nvars && from != self && !lt_owned(c, from) && c->borrow[from] >= 0)
    from = c->borrow[from];
  if (from >= 0 && (from == self || !lt_owned(c, from)))
    from = -1;
  return from;
}

/* the variable a pointer value is read from (a copy, or an offset from it)
   when it borrows from several owners (more than LT_MAX_BOWN too: the copy
   is not followed either, and says so), -1 none */
static int lt_src_bvar(LtCtx *c, const IRQuadCompact *q, IROperand src1, IROperand src2, int is_copy)
{
  int v = -1;
  if (is_copy && !(irop_get_tag(src1) == IROP_TAG_VREG && src1.is_lval))
    v = lt_pointer_var(c, src1);
  else if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
    v = lt_pointer_var(c, src1) >= 0 ? lt_pointer_var(c, src1) : lt_pointer_var(c, src2);
  if (v < 0 || v >= c->nvars || lt_owned(c, v) ||
      !(c->borrow[v] == -2 || (c->collect && c->vbcnt && (c->vbcnt[v] & LT_BOWN_VIA))) || !c->vbcnt ||
      (c->vbcnt[v] & ~LT_BOWN_VIA) < 1)
    return -1;
  return v;
}

/* `out T * borrows(s) * view p` written at a call: V, whose address went
   there, now points into FROM (the owned variable passed for s, -1 none
   known) -- as when a call's view result is assigned to it */
static void lt_out_borrows(LtCtx *c, int v, int from)
{
  if (v < 0 || v >= c->nvars || lt_owned(c, v) || c->ir->lt_vars[v].untracked)
    return;
  if (from >= 0 && (from == v || from >= c->nvars || !lt_owned(c, from)))
    from = -1;
  if (c->collect && from >= 0)
    c->borrow[v] = c->borrow[v] == -1 || c->borrow[v] == from ? from : -2;
  if (c->collect && c->vbcnt && from >= 0)
    lt_bset_add(c->vbset + v * LT_MAX_BOWN, &c->vbcnt[v], from, 0);
  lt_forget(c, v, 0);
  c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | (from >= 0 && c->borrow[v] == from ? LT_OWN : LT_UNINIT);
  if (c->vbrow && c->vbrow[v] >= 0)
    lt_brow_set(c, c->vbrow[v], from, -1);
}

/* ---- local structs whose values borrow ----------------------------------
 *
 * `struct tokenizer t = tok_init(buf);` -- t borrows what tok_init's result
 * borrows (`struct T borrows(src) f(...)`): the owned variable passed there.
 * Followed by frame offset: the call writing its result into t (the hidden
 * first argument), a copy of another such local (word by word: a temp loaded
 * from it stored into t), a pointer stored into one of t's pointer members
 * (it borrows what that pointer points into: an owned variable, or the one a
 * borrowing pointer borrows from -- the inlined body of tok_init at -O1+).
 * A pointer member of t read after that owner was freed or moved is
 * reported.  Its address passed to a parameter that only reads is a read; to
 * any other parameter, t forgets what it borrows; anywhere else (stored,
 * assigned) t is not followed. */
#define LT_NOADDR INT32_MIN

/* the object frame offset OFF is in (WORD: the word in it), -1 */
static int lt_so_at(LtCtx *c, int32_t off, int *word)
{
  const IRLtSobj *so = c->ir->lt_sobjs;
  for (int k = 0; k < c->nsobj; k++)
    if (!c->so_untracked[k] && off >= so[k].off && off < so[k].off + so[k].size)
    {
      *word = (off - so[k].off) >> 2;
      return k;
    }
  return -1;
}

static int lt_so_tpos(LtCtx *c, IROperand op)
{
  int32_t vr = irop_is_none(op) ? -1 : irop_get_vreg(op);
  int pos;
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || (pos = TCCIR_DECODE_VREG_POSITION(vr)) >= c->nalias)
    return -1;
  return pos;
}

/* the frame address an operand's value is (not dereferenced), LT_NOADDR */
static int32_t lt_so_addr(LtCtx *c, const IRQuadCompact *q, IROperand op, int first)
{
  int pos;
  if (irop_is_none(op))
    return LT_NOADDR;
  if ((lt_is_addr(op) || (first && lt_lea_of_local(q, op))) && irop_get_vreg(op) < 0)
    return (int32_t)irop_get_imm64_ex(c->ir, op);
  if (!op.is_lval && irop_get_tag(op) == IROP_TAG_VREG && (pos = lt_so_tpos(c, op)) >= 0)
    return c->so_tfa[pos];
  return LT_NOADDR;
}

/* the frame address memory operand OP reads or writes, LT_NOADDR */
static int32_t lt_so_mem(LtCtx *c, IROperand op)
{
  int pos;
  if (irop_is_none(op) || !op.is_lval)
    return LT_NOADDR;
  if (irop_get_tag(op) == IROP_TAG_STACKOFF && irop_is_local(op) && irop_get_vreg(op) < 0)
    return (int32_t)irop_get_imm64_ex(c->ir, op);
  if (irop_get_tag(op) == IROP_TAG_VREG && (pos = lt_so_tpos(c, op)) >= 0)
    return c->so_tfa[pos];
  return LT_NOADDR;
}

static int lt_so_word_ptr(LtCtx *c, int k, int w)
{
  return w >= 0 && w < 64 && ((c->ir->lt_sobjs[k].pmask >> w) & 1);
}

/* object K now holds pointers into the N owners OWN (all of them, -1
   entries none; N -1 too many: nothing known) */
static void lt_so_set_list(LtCtx *c, int k, const int32_t *own, int n)
{
  if (n < 0)
  {
    if (c->collect)
      c->sbcnt[k] = LT_MAX_BOWN + 1;
    n = 0;
  }
  for (int j = 0; c->collect && j < n; j++)
    if (own[j] >= 0)
      lt_bset_add(c->sbset + k * LT_MAX_BOWN, &c->sbcnt[k], own[j], 0);
  if (c->sbrow && c->sbrow[k] >= 0)
  {
    int r = c->sbrow[k];
    uint8_t *e = c->cur + c->bbase + c->brow_at[r];
    for (int j = 0; j < c->brow_n[r]; j++)
    {
      uint8_t st = LT_UNINIT;
      for (int m = 0; m < n; m++)
        if (own[m] >= 0 && own[m] == c->brow_own[r * LT_MAX_BOWN + j])
          st = LT_OWN;
      e[j] = (e[j] & ~LT_OWNBITS) | st;
    }
  }
}

/* object K now holds what owner O (state OST; -1 none) or object SK (-1
   none) holds; in the collect walk, the owners it may borrow from */
static void lt_so_set(LtCtx *c, int k, int o, uint8_t ost, int sk)
{
  if (c->collect)
  {
    if (o >= 0)
      lt_bset_add(c->sbset + k * LT_MAX_BOWN, &c->sbcnt[k], o, 0);
    else if (sk >= 0 && sk != k)
    {
      int n = c->sbcnt[sk] & ~LT_BOWN_VIA;
      if (n > LT_MAX_BOWN)
        c->sbcnt[k] = LT_MAX_BOWN + 1;
      for (int j = 0; j < n && j < LT_MAX_BOWN; j++)
        lt_bset_add(c->sbset + k * LT_MAX_BOWN, &c->sbcnt[k], c->sbset[sk * LT_MAX_BOWN + j], 0);
    }
  }
  if (c->sbrow && c->sbrow[k] >= 0 && sk != k)
    lt_brow_set_st(c, c->sbrow[k], o, ost, sk >= 0 ? c->sbrow[sk] : -1);
}

static void lt_so_use(LtCtx *c, int k, int line)
{
  if (c->sbrow && c->sbrow[k] >= 0)
    lt_brow_use(c, c->sbrow[k], get_tok_str(c->ir->lt_sobjs[k].tok, NULL), c->ir->lt_sobjs[k].silent || !c->report,
                line);
}

static void lt_sobj_instr(LtCtx *c, int i, IRQuadCompact *q, IROperand dest, IROperand src1, IROperand src2,
                          int defines)
{
  TCCIRState *ir = c->ir;
  int w, k;
  int32_t off;
  /* one of several objects' address: what that object holds now */
  if (defines && c->so_tjoin && (w = lt_so_tpos(c, dest)) >= 0 && (k = c->so_tjoin[w]) >= 0)
  {
    int sp = src1.is_lval ? -1 : lt_so_tpos(c, src1), sk = sp >= 0 ? c->so_tjoin[sp] : -1;
    if (sk < 0 && (off = lt_so_addr(c, q, src1, 1)) != LT_NOADDR)
      sk = lt_so_at(c, off, &w);
    if (sk != k)
      lt_so_set(c, k, -1, 0, sk);
  }
  /* reads of a pointer member */
  for (int n = 0; n < 2; n++)
  {
    IROperand o = n ? src2 : src1;
    if ((off = lt_so_mem(c, o)) != LT_NOADDR && (k = lt_so_at(c, off, &w)) >= 0 && lt_so_word_ptr(c, k, w))
      lt_so_use(c, k, q->line_num);
  }
  /* a write */
  if (!defines && (off = lt_so_mem(c, dest)) != LT_NOADDR && (k = lt_so_at(c, off, &w)) >= 0)
  {
    int sp = (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_ASSIGN) && !src1.is_lval ? lt_so_tpos(c, src1) : -1;
    int sk = sp >= 0 ? c->so_tld[sp] : -1;
    if (sp >= 0 && c->so_tcw[sp] >= 0)
    {
      /* a word of a call's result returned in registers */
      int cid = c->so_tcw[sp] >> 1;
      lt_so_set_list(c, k, c->so_cown + cid * 4, c->so_ncown[cid]);
    }
    else if (sk >= 0)
      lt_so_set(c, k, -1, 0, sk); /* a copy of another such local */
    else if (lt_so_word_ptr(c, k, w))
    {
      /* a pointer stored into a pointer member: what it points into */
      int o = -1;
      uint8_t ost = LT_OWN;
      if (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_ASSIGN)
      {
        o = lt_borrow_from(c, q, src1, irop_make_none(), 1, -1);
        if (o < 0)
        {
          int bw = src1.is_lval ? -1 : lt_pointer_var(c, src1);
          if (bw >= 0 && bw < c->nvars && !lt_owned(c, bw) && c->borrow[bw] >= 0 &&
              (c->collect || (c->cur[bw] & LT_OWNBITS & ~LT_UNINIT)))
            o = c->borrow[bw], ost = c->collect ? LT_OWN : c->cur[bw] & LT_OWNBITS;
        }
      }
      lt_so_set(c, k, o, ost, -1);
    }
  }
  if (q->op == TCCIR_OP_FUNCPARAMVAL && (off = lt_so_addr(c, q, src1, 0)) != LT_NOADDR &&
      (k = lt_so_at(c, off, &w)) >= 0)
  {
    int64_t enc = irop_get_imm64_ex(ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), pk = TCCIR_DECODE_PARAM_IDX(enc);
    IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call_id >= 0 && call_id < c->nso_calls && c->so_sret[call_id] == k && pk == 0)
      ; /* the call writes its result here */
    else if (call && call->noted && (pk -= call->implicit) >= 0 && pk < call->nparams && ((call->keep >> pk) & 1))
      lt_so_use(c, k, q->line_num);
    else if (lt_so_word_ptr(c, k, w))
      lt_so_set(c, k, -1, 0, -1);
  }
  /* an argument where a call's struct result borrows from: the owner it
     points into (found in the collect walk; the same on every walk) */
  if (q->op == TCCIR_OP_FUNCPARAMVAL && c->collect)
  {
    int64_t enc = irop_get_imm64_ex(ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), pk = TCCIR_DECODE_PARAM_IDX(enc);
    IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call && call->sborrows && call_id < c->nso_calls && (pk -= call->implicit) >= 0 &&
        pk < 32 && ((call->sborrows >> pk) & 1) && c->so_ncown[call_id] >= 0)
    {
      int o = lt_borrow_from(c, q, src1, irop_make_none(), 1, -1), n = c->so_ncown[call_id], j;
      for (j = 0; o >= 0 && j < n && c->so_cown[call_id * 4 + j] != o; j++)
        ;
      if (o >= 0 && j == n)
      {
        if (n == 4)
          c->so_ncown[call_id] = -1;
        else
          c->so_cown[call_id * 4 + n] = o, c->so_ncown[call_id] = n + 1;
      }
    }
  }
  if ((q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && irop_config[q->op].has_src2)
  {
    int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
    if (call_id >= 0 && call_id < c->nso_calls && (k = c->so_sret[call_id]) >= 0 && !c->so_untracked[k])
      lt_so_set_list(c, k, c->so_cown + call_id * 4, c->so_ncown[call_id]);
  }
}

/* before instruction I: inlined calls' borrowing-struct results */
static void lt_sres_at(LtCtx *c, int i)
{
  for (int e = c->sres_first[i]; e < c->sres_first[i + 1]; e++)
  {
    const int32_t *r = &c->ir->lt_sres[7 * e];
    int32_t own[4];
    int w, k = lt_so_at(c, r[1], &w);
    if (k < 0)
      continue;
    for (int j = 0; j < r[2]; j++)
      own[j] = r[3 + j] >= 0 && r[3 + j] < c->nvars && c->bind_owner[r[3 + j]] >= 0 ? c->bind_owner[r[3 + j]] : -1;
    lt_so_set_list(c, k, own, r[2]);
  }
}

/* a nameless object of SIZE bytes at frame offset OFF (LT_NOADDR: nowhere) */
static int lt_sobj_nameless(TCCIRState *ir, int32_t off, int size, uint64_t pmask)
{
  IRLtSobj *o;
  if (ir->lt_nb_sobjs >= 64)
    return -1;
  ir->lt_sobjs = lt_grow(ir->lt_sobjs, ir->lt_nb_sobjs, sizeof(IRLtSobj));
  o = &ir->lt_sobjs[ir->lt_nb_sobjs];
  memset(o, 0, sizeof *o);
  o->off = off, o->size = size, o->pmask = pmask, o->silent = 1;
  return ir->lt_nb_sobjs++;
}

static int lt_sobj_has(TCCIRState *ir, int32_t off)
{
  for (int k = 0; k < ir->lt_nb_sobjs; k++)
    if (off >= ir->lt_sobjs[k].off && off < ir->lt_sobjs[k].off + ir->lt_sobjs[k].size)
      return 1;
  return 0;
}

/* `c ? a : b` of structs: a temp defined in each arm with one's address, only
   read through (NDEF: how often each temp is defined).  It gets a nameless
   object, set in each arm to what a or b holds; the temporary the result is
   copied into gets one per word. */
static void lt_sobj_joins(LtCtx *c, const uint8_t *ndef)
{
  TCCIRState *ir = c->ir;
  uint8_t *addr = NULL, *bad;
  int any = 0, changed = 1;
  for (int i = 0; i < c->n && !any; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA)
    {
      int pos = lt_so_tpos(c, tcc_ir_op_get_dest(ir, q));
      any = pos >= 0 && ndef[pos] > 1 && lt_so_addr(c, q, tcc_ir_op_get_src1(ir, q), 1) != LT_NOADDR;
    }
  }
  if (!any)
    return;
  /* addr: defined only with addresses of locals; bad: used but to read there */
  addr = tcc_malloc(2 * (c->nalias + 1));
  bad = addr + c->nalias + 1;
  memset(addr, 1, c->nalias + 1);
  memset(bad, 0, c->nalias + 1);
  while (changed)
  {
    changed = 0;
    for (int i = 0; i < c->n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *cfg = &irop_config[q->op];
      IROperand d = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      IROperand s1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
      IROperand s2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
      int defs = !irop_is_none(d) && irop_dest_defines_vreg(d), dp = lt_so_tpos(c, d);
      int p1 = lt_so_tpos(c, s1), p2 = lt_so_tpos(c, s2);
      int copy = defs && dp >= 0 && !s1.is_lval &&
                 (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA ||
                  ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && irop_is_immediate(s2) && !s2.is_lval));
      int from = copy && (p1 >= 0 ? addr[p1] : lt_so_addr(c, q, s1, 1) != LT_NOADDR);
      if (defs && dp >= 0 && addr[dp] && !from)
        addr[dp] = 0, changed = 1;
      if (!defs && dp >= 0 && !bad[dp])
        bad[dp] = 1, changed = 1;
      if (p1 >= 0 && !bad[p1] &&
          !(copy ? !bad[dp] : s1.is_lval && (q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ASSIGN)))
        bad[p1] = 1, changed = 1;
      if (p2 >= 0 && !bad[p2])
        bad[p2] = 1, changed = 1;
    }
  }
  c->so_tjoin = tcc_malloc((c->nalias + 1) * sizeof(int32_t));
  memset(c->so_tjoin, 0xff, (c->nalias + 1) * sizeof(int32_t));
  for (int p = 0; p < c->nalias; p++)
    if (ndef[p] > 1 && addr[p] && !bad[p])
      c->so_tjoin[p] = lt_sobj_nameless(ir, LT_NOADDR, 0, 0);
  tcc_free(addr);
  for (int i = 0; i < c->n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_FUNCPARAMVAL)
    {
      /* an arm that is a call: where it writes its result */
      int64_t enc = irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
      int cid = TCCIR_DECODE_CALL_ID(enc);
      const IRLtCall *call = cid >= 0 && cid < ir->lt_nb_calls ? &ir->lt_calls[cid] : NULL;
      int32_t off = lt_so_addr(c, q, tcc_ir_op_get_src1(ir, q), 0);
      if (call && call->implicit && call->ssize && TCCIR_DECODE_PARAM_IDX(enc) == 0 && off != LT_NOADDR &&
          !lt_sobj_has(ir, off))
        lt_sobj_nameless(ir, off, call->ssize, call->spmask);
      continue;
    }
    if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD && q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB &&
        q->op != TCCIR_OP_STORE)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q), s1 = tcc_ir_op_get_src1(ir, q);
    int dp = lt_so_tpos(c, d), p1 = lt_so_tpos(c, s1), k;
    if (p1 < 0)
      continue;
    if (irop_dest_defines_vreg(d))
    {
      /* the address itself, or a word read through it */
      if (dp >= 0 && ndef[dp] == 1 && (k = c->so_tjoin[p1]) >= 0)
        *(s1.is_lval ? &c->so_tld[dp] : &c->so_tjoin[dp]) = k;
    }
    else if (q->op == TCCIR_OP_STORE && !s1.is_lval && c->so_tld[p1] >= 0 && VR_IS_TEMP_LOCAL(irop_get_vreg(d)) &&
             lt_so_mem(c, d) != LT_NOADDR)
    {
      int32_t off = lt_so_mem(c, d);
      int size = irop_get_btype(d) == IROP_BTYPE_INT64 ? 8 : PTR_SIZE;
      if (!lt_sobj_has(ir, off))
        lt_sobj_nameless(ir, off, size, size == 8 ? 3 : 1);
    }
  }
}

/* Before the walks: which temps hold an object's address, which were loaded
   from one, which calls write their result into one, and which objects have
   an address going somewhere else (not followed). */
static void lt_sobj_prepare(LtCtx *c)
{
  TCCIRState *ir = c->ir;
  uint8_t *ndef = tcc_mallocz(c->nalias + 1);
  int w;
  c->nsobj = ir->lt_nb_sobjs;
  c->so_untracked = tcc_mallocz(c->nsobj);
  c->so_tfa = tcc_malloc((c->nalias + 1) * sizeof(int32_t));
  c->so_tld = tcc_malloc((c->nalias + 1) * sizeof(int32_t));
  for (int p = 0; p <= c->nalias; p++)
    c->so_tfa[p] = LT_NOADDR, c->so_tld[p] = -1;
  c->nso_calls = ir->next_call_id;
  c->so_sret = tcc_malloc((c->nso_calls + 1) * sizeof(int32_t));
  memset(c->so_sret, 0xff, (c->nso_calls + 1) * sizeof(int32_t));
  c->sbset = tcc_malloc((c->nsobj * LT_MAX_BOWN + 1) * sizeof(int32_t));
  c->sbcnt = tcc_mallocz(c->nsobj + 1);
  c->so_cown = tcc_malloc((c->nso_calls * 4 + 1) * sizeof(int32_t));
  c->so_ncown = tcc_mallocz(c->nso_calls + 1);
  c->sres_first = tcc_mallocz((c->n + 2) * sizeof(int));
  for (int e = 0; e < ir->lt_nb_sres; e++)
    c->sres_first[(ir->lt_sres[7 * e] < c->n ? ir->lt_sres[7 * e] : c->n) + 1]++;
  for (int i = 0; i <= c->n; i++)
    c->sres_first[i + 1] += c->sres_first[i];
  c->so_tcw = tcc_malloc((c->nalias + 1) * sizeof(int32_t));
  memset(c->so_tcw, 0xff, (c->nalias + 1) * sizeof(int32_t));
  for (int i = 0; i < c->n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    IROperand d = irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    int pos = !irop_is_none(d) && irop_dest_defines_vreg(d) ? lt_so_tpos(c, d) : -1;
    if (pos >= 0 && ndef[pos] < 2)
      ndef[pos]++;
  }
  /* a borrowing struct returned in registers (4 bytes, or a static callee
     at -O1+): the temps holding its words, and where they are stored -- a
     place followed as a local struct (silent: it has no name) */
  for (int i = 0; i < c->n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand d = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand s1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand s2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    int pos = !irop_is_none(d) && irop_dest_defines_vreg(d) ? lt_so_tpos(c, d) : -1;
    int sp = !irop_is_none(s1) && !s1.is_lval && irop_is_vreg_value(s1) ? lt_so_tpos(c, s1) : -1;
    if (pos >= 0 && ndef[pos] == 1)
    {
      if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2)
      {
        int cid = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, s2));
        if (cid >= 0 && cid < ir->lt_nb_calls && cid < c->nso_calls && ir->lt_calls[cid].ssize &&
            !ir->lt_calls[cid].implicit)
          c->so_tcw[pos] = 2 * cid;
      }
      else if (sp >= 0 && c->so_tcw[sp] >= 0 && (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD))
        c->so_tcw[pos] = c->so_tcw[sp];
      else if (sp >= 0 && c->so_tcw[sp] >= 0 && !(c->so_tcw[sp] & 1) && q->op == TCCIR_OP_SHR &&
               irop_is_immediate(s2) && irop_get_imm64_ex(ir, s2) == 32)
        c->so_tcw[pos] = c->so_tcw[sp] | 1;
    }
    else if (q->op == TCCIR_OP_STORE && sp >= 0 && c->so_tcw[sp] >= 0 && !irop_is_none(d) && d.is_lval &&
             irop_get_tag(d) == IROP_TAG_STACKOFF && irop_is_local(d) && irop_get_vreg(d) < 0)
    {
      const IRLtCall *call = &ir->lt_calls[c->so_tcw[sp] >> 1];
      int32_t base = (int32_t)irop_get_imm64_ex(ir, d) - 4 * (c->so_tcw[sp] & 1);
      int k, w;
      for (k = 0; k < ir->lt_nb_sobjs; k++)
        if (base >= ir->lt_sobjs[k].off && base < ir->lt_sobjs[k].off + ir->lt_sobjs[k].size)
          break;
      if (k == ir->lt_nb_sobjs && ir->lt_nb_sobjs < 32)
      {
        IRLtSobj *o;
        ir->lt_sobjs = lt_grow(ir->lt_sobjs, ir->lt_nb_sobjs, sizeof(IRLtSobj));
        o = &ir->lt_sobjs[ir->lt_nb_sobjs++];
        o->off = base, o->size = call->ssize, o->tok = 0, o->pmask = call->spmask, o->silent = 1;
        o->member_of = o->member_size = 0;
      }
      (void)w;
    }
  }
  lt_sobj_joins(c, ndef);
  c->nsobj = ir->lt_nb_sobjs;
  c->so_untracked = tcc_realloc(c->so_untracked, c->nsobj + 1);
  memset(c->so_untracked, 0, c->nsobj + 1);
  c->sbset = tcc_realloc(c->sbset, (c->nsobj * LT_MAX_BOWN + 1) * sizeof(int32_t));
  c->sbcnt = tcc_realloc(c->sbcnt, c->nsobj + 1);
  memset(c->sbcnt, 0, c->nsobj + 1);
  for (int i = 0; i < c->n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand ops[3];
    int has[3] = {cfg->has_dest, cfg->has_src1, cfg->has_src2};
    ops[0] = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    ops[1] = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    ops[2] = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    int dpos = has[0] && !irop_is_none(ops[0]) && irop_dest_defines_vreg(ops[0]) ? lt_so_tpos(c, ops[0]) : -1;
    int once = dpos >= 0 && ndef[dpos] == 1;
    for (int n = 0; n < 3; n++)
    {
      int32_t a;
      int k;
      if (!has[n] || irop_is_none(ops[n]) || (n == 0 && dpos >= 0))
        continue;
      /* a load from an object: the temp is a copy of a word of it */
      if (n == 1 && once && (q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ASSIGN) &&
          (a = lt_so_mem(c, ops[1])) != LT_NOADDR && (k = lt_so_at(c, a, &w)) >= 0)
        c->so_tld[dpos] = k;
      if ((a = lt_so_addr(c, q, ops[n], n == 1)) == LT_NOADDR || (n == 1 && c->so_tjoin && dpos >= 0 && c->so_tjoin[dpos] >= 0))
        continue;
      /* an object's address: into a temp (a copy, plus a constant), or an
         argument -- anything else and the object is not followed */
      if (n == 1 && once && (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA))
      {
        c->so_tfa[dpos] = a;
        continue;
      }
      if (n == 1 && once && (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && irop_is_immediate(ops[2]) &&
          !ops[2].is_lval)
      {
        int64_t dlt = irop_get_imm64_ex(ir, ops[2]);
        c->so_tfa[dpos] = a + (int32_t)(q->op == TCCIR_OP_ADD ? dlt : -dlt);
        continue;
      }
      /* a member's object's address going anywhere else: the member may be
         written through it */
      for (k = 0; k < c->nsobj; k++)
        if (a >= ir->lt_sobjs[k].member_of && a < ir->lt_sobjs[k].member_of + ir->lt_sobjs[k].member_size)
          c->so_untracked[k] = 1;
      if ((k = lt_so_at(c, a, &w)) < 0)
        continue;
      if (n == 1 && q->op == TCCIR_OP_FUNCPARAMVAL)
      {
        int64_t enc = irop_get_imm64_ex(ir, ops[2]);
        int call_id = TCCIR_DECODE_CALL_ID(enc);
        IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
        if (TCCIR_DECODE_PARAM_IDX(enc) == 0 && call && call->implicit && call_id < c->nso_calls)
        {
          /* the hidden result pointer: the call writes the whole object */
          if (a != ir->lt_sobjs[k].off || (c->so_sret[call_id] >= 0 && c->so_sret[call_id] != k))
            c->so_untracked[k] = 1;
          else
            c->so_sret[call_id] = k;
        }
      }
      else
        c->so_untracked[k] = 1;
    }
  }
  tcc_free(ndef);
  /* an inlined call's result: what the body did with it is overridden by
     what the call's type says, at its end */
  for (int e = 0; e < ir->lt_nb_sres; e++)
    for (int k = 0; k < c->nsobj; k++)
      if (ir->lt_sobjs[k].off == ir->lt_sres[7 * e + 1])
        c->so_untracked[k] = 0;
}

/* ---- restrict parameters (S3) -------------------------------------------
 *
 * A call with `T * restrict view` parameters: no other argument may point
 * into the object a restrict argument points into.  An argument's object: the
 * variable whose pointer value (or a pointer into whose memory) it is -- for a
 * pointer that owns nothing, the owner it borrows from -- or the local frame
 * object whose address it is, through copies and offsets in its block.
 * Checked in the reporting walk; 0 when not known. */
static int lt_arg_source(LtCtx *c, int i, IROperand op)
{
  TCCIRState *ir = c->ir;
  int v = irop_is_none(op) ? -1 : lt_pointer_var(c, op), from = c->cfg->blocks[c->cfg->instr_to_block[i]].start_idx;
  if (v >= 0 && v < c->nvars)
  {
    if (!lt_owned(c, v) && c->borrow[v] >= 0)
      v = c->borrow[v];
    return 1 + v;
  }
  for (int d = 0, at = i; d < 6 && !irop_is_none(op); d++)
  {
    int32_t vr = irop_get_vreg(op);
    if (lt_is_addr(op) && vr < 0)
    {
      int32_t off = (int32_t)irop_get_imm64_ex(ir, op);
      for (int k = 0; k < ir->frame_obj_count; k++)
      {
        const int32_t *o = &ir->frame_objs[FRAME_OBJ_WORDS * k];
        if (o[0] <= off && off < o[0] + (o[1] > 0 ? o[1] : 1))
          return -2 - k;
      }
      return 0;
    }
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      return 0;
    int j = ix_def(ir, from, at, vr);
    if (j < 0)
      return 0;
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LEA && q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB)
      return 0;
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    IROperand s2 = irop_config[q->op].has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    /* the pointer side of an addition */
    op = (q->op == TCCIR_OP_ADD && !irop_is_none(s2) && lt_is_addr(s2) && !lt_is_addr(s1)) ? s2 : s1;
    at = j;
  }
  return 0;
}

static const char *lt_source_name(LtCtx *c, int key, char *buf, int size)
{
  if (key > 0)
    return lt_name(c, key - 1);
  if (key <= -2)
  {
    const int32_t *o = &c->ir->frame_objs[FRAME_OBJ_WORDS * (-2 - key)];
    for (int k = 0; k < c->ir->lt_nb_fnames; k++)
      if (c->ir->lt_fnames[2 * k] == o[0])
      {
        snprintf(buf, size, "%s", get_tok_str(c->ir->lt_fnames[2 * k + 1], NULL));
        return buf;
      }
  }
  return "the same object";
}

/* the call's arguments recorded: a restrict one sharing its object with
   another is reported */
static void lt_restrict_call(LtCtx *c, int call_id, IRLtCall *call, int line)
{
  for (int a = 0; a < c->nrarg; a++)
  {
    int32_t *ra = &c->rarg[4 * a];
    if (ra[0] != call_id || ra[2] == 0 || !((call->restricts >> ra[1]) & 1))
      continue;
    for (int b = 0; b < c->nrarg; b++)
    {
      int32_t *rb = &c->rarg[4 * b];
      if (b == a || rb[0] != call_id || rb[2] != ra[2] || (((call->restricts >> rb[1]) & 1) && b < a))
        continue;
      char nb[64];
      const char *what = lt_source_name(c, ra[2], nb, sizeof nb);
      tcc_warning_c(warn_lifetime)("%i:argument %d of '%s' is restrict, but argument %d points into %s%s%s too", line,
                                   ra[1] + 1, call->callee ? get_tok_str(call->callee, NULL) : "the function", rb[1] + 1,
                                   ra[2] != 0 && strcmp(what, "the same object") ? "'" : "", what,
                                   ra[2] != 0 && strcmp(what, "the same object") ? "'" : "");
      break;
    }
  }
  /* this call's entries are done */
  int n = 0;
  for (int a = 0; a < c->nrarg; a++)
    if (c->rarg[4 * a] != call_id)
      memmove(&c->rarg[4 * n++], &c->rarg[4 * a], 4 * sizeof(int32_t));
  c->nrarg = n;
}

/* instruction i zeroes an automatic object before its initializer */
static int lt_in_clear(LtCtx *c, int i)
{
  for (int k = 0; k < c->ir->lt_nb_istores; k++)
    if (c->ir->lt_istores[3 * k + 2] < 0 && i >= c->ir->lt_istores[3 * k] && i < c->ir->lt_istores[3 * k + 1])
      return 1;
  return 0;
}

static __attribute__((noinline)) void lt_init_store(LtCtx *c, int i, IROperand src1, int line)
{
  for (int k = 0; k < c->ir->lt_nb_istores; k++)
  {
    const int *r = &c->ir->lt_istores[3 * k];
    if (i < r[0] || i >= r[1] || r[2] < 0)
      continue;
    const int st = lt_value_null(c, src1);
    if (!(st & LT_N_NULL))
      return;
    if (r[2])
    {
      tcc_warning_c(warn_lifetime)("%i:%s initializes '%s', which is not '?'", line, lt_null_what(st & LT_NULLBITS),
                                   get_tok_str(r[2], NULL));
      tcc_note("%i:a member's pointer is never null unless it says '?': write '*?' in its declaration", line);
    }
    else
    {
      tcc_warning_c(warn_lifetime)("%i:%s initializes an element that is not '?'", line,
                                   lt_null_what(st & LT_NULLBITS));
      tcc_note("%i:an element's pointer is never null unless it says '?': write '*?' in the element type", line);
    }
    return;
  }
}

/* Q stores into a global's or static's own pointer (or an element of an
   array of them) that is not '?': `char *g;` in yasc, a view */
static int lt_notmaybe_global(TCCIRState *ir, const IRQuadCompact *q, IROperand dest)
{
  Sym *gs;
  CType *gt;
  int y;
  if (q->op != TCCIR_OP_STORE || irop_is_none(dest) || irop_get_tag(dest) != IROP_TAG_SYMREF || !dest.is_lval ||
      !(gs = irop_get_sym_ex(ir, dest)) || gs->v < TOK_UIDENT)
    return 0;
  gt = &gs->type;
  if ((gt->t & VT_ARRAY) && gt->ref)
    gt = &gt->ref->type;
  if ((gt->t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !gt->ref)
    return 0;
  y = type_yasc(gt);
  return (y & (YASC_VIEW | YASC_OWNED)) && !(y & (YASC_MAYBE | YASC_UNCHECKED));
}

/* the function stores into such a global: the walk has a check to make
   though it follows no variable */
static int lt_stores_notmaybe_global(TCCIRState *ir)
{
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_STORE && irop_config[q->op].has_dest && lt_notmaybe_global(ir, q, tcc_ir_op_get_dest(ir, q)))
      return 1;
  }
  return 0;
}

/* `a[i] = v` / `*p = v` at instruction I (tcc_ir_lt_note_assign_store):
   null into a pointer that is not '?' */
static __attribute__((noinline)) void lt_assign_store(LtCtx *c, int i, IROperand src1, int line)
{
  for (int k = 0; k < c->ir->lt_nb_astores; k++)
  {
    const int *r = &c->ir->lt_astores[4 * k];
    if (i < r[0] || i >= r[1])
      continue;
    const int st = lt_value_null(c, src1);
    if (!(st & LT_N_NULL))
      return;
    const char *what = lt_null_what(st & LT_NULLBITS);
    if (r[3])
    {
      if (r[2])
        tcc_warning_c(warn_lifetime)("%i:%s is stored where '%s' points, which is not '?'", line, what,
                                     get_tok_str(r[2], NULL));
      else
        tcc_warning_c(warn_lifetime)("%i:%s is stored through a pointer at one that is not '?'", line, what);
      tcc_note("%i:a pointer's target pointer is never null unless it says '?': write '*?' at that level of its type",
               line);
    }
    else
    {
      if (r[2])
        tcc_warning_c(warn_lifetime)("%i:%s is stored in an element of '%s', which is not '?'", line, what,
                                     get_tok_str(r[2], NULL));
      else
        tcc_warning_c(warn_lifetime)("%i:%s is stored in an element that is not '?'", line, what);
      tcc_note("%i:an element's pointer is never null unless it says '?': write '*?' in the element type", line);
    }
    return;
  }
}

/* the temp ROP holds only results of calls given the function's own choosing
   parameter (IRLtCall.selfwd), nullptr, or PARAM_VR itself, straight or
   through multi-def merges (`?:`) */
static int lt_sel_forwarded(LtCtx *c, IROperand rop, int i, int32_t param_vr)
{
  TCCIRState *ir = c->ir;
  int32_t start = irop_get_vreg(rop);
  int32_t stack[64], seen[64];
  int sp = 0, nseen = 0;
  if (start < 0 || TCCIR_DECODE_VREG_TYPE(start) != TCCIR_VREG_TYPE_TEMP)
    return 0;
  stack[sp++] = start;
  seen[nseen++] = start;
  while (sp > 0)
  {
    int32_t want = stack[--sp];
    int found = 0;
    for (int j = i - 1; j >= 0; j--)
    {
      IRQuadCompact *q = &ir->compact_instructions[j];
      const IRRegistersConfig *cfg = &irop_config[q->op];
      IROperand d = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      if (irop_is_none(d) || !irop_dest_defines_vreg(d) || irop_get_vreg(d) != want)
        continue;
      found = 1;
      if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && cfg->has_src1)
      {
        IROperand s1 = tcc_ir_op_get_src1(ir, q);
        if (!irop_is_none(s1) && irop_is_immediate(s1) && !s1.is_lval && irop_get_imm64_ex(ir, s1) == 0)
          continue;
        int32_t sv = irop_get_vreg(s1);
        if (sv >= 0 && sv == param_vr)
          continue;
        if (sv < 0 || TCCIR_DECODE_VREG_TYPE(sv) != TCCIR_VREG_TYPE_TEMP)
          return 0;
        int dup = 0;
        for (int k = 0; k < nseen; k++)
          if (seen[k] == sv)
          {
            dup = 1;
            break;
          }
        if (!dup)
        {
          if (nseen >= 64 || sp >= 64)
            return 0;
          seen[nseen++] = sv;
          stack[sp++] = sv;
        }
        continue;
      }
      if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2)
      {
        int id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q)));
        if (id >= 0 && id < ir->lt_nb_calls && ir->lt_calls[id].selfwd)
          continue;
      }
      return 0;
    }
    if (!found)
      return 0;
  }
  return 1;
}

/* a return of a function whose result a parameter chooses
   (tcc_ir_lt_sel_return): an owned value only where the parameter is null,
   a borrow of it (or anything that is not owned) only where it is not --
   the parameter itself and nullptr are right either way */
static void lt_sel_return(LtCtx *c, int i, IROperand rop, int line)
{
  TCCIRState *ir = c->ir;
  for (int e = 0; e < ir->lt_nb_selrets; e++)
  {
    const int32_t *r = &ir->lt_selrets[3 * e];
    int kind = r[1], v, st;
    const char *pn;
    if (r[0] != i)
      continue;
    if (kind == TCC_SEL_RET_NULL || kind == TCC_SEL_RET_BORROW ||
        (kind == TCC_SEL_RET_OWNED && lt_sel_forwarded(c, rop, i, r[2])))
      return;
    v = lt_map(c, r[2]);
    st = v < 0 ? LT_N_NULL | LT_N_SET : lt_maybe(c, v) ? c->cur[v] & LT_NULLBITS : LT_N_SET;
    pn = v >= 0 ? lt_name(c, v) : "its parameter";
    if (st == LT_N_NULL)
    {
      if (kind == TCC_SEL_RET_OTHER && c->ret_owned)
        tcc_warning_c(warn_lifetime)("%i:'%s' returns a pointer that owns nothing where '%s' is null: the result "
                                     "must be owned",
                                     line, funcname, pn);
    }
    else if (st == LT_N_SET)
      tcc_warning_c(warn_lifetime)("%i:'%s' returns %s where '%s' is not null: the result must borrow '%s'", line,
                                   funcname, kind == TCC_SEL_RET_OWNED ? "an owned value" : "another pointer", pn, pn);
    else
      tcc_warning_c(warn_lifetime)("%i:'%s' cannot tell whether '%s' is null at this return (a null '%s' gets %s, "
                                   "any other a borrow of it): test '%s' first",
                                   line, funcname, pn, pn, c->ret_owned ? "an owned result" : "static storage", pn);
    return;
  }
}

static void lt_check_moved_members(LtCtx *c, int v, int line, const char *how)
{
  if (!c->report || v < 0 || v >= c->nvars || lt_silent(c, v))
    return;
  for (int k = 0; k < c->npaths; k++)
  {
    int pv = c->nvars + k;
    uint8_t st = c->cur[pv] & LT_OWNBITS;
    if (c->pbase[k] != v || !lt_owned(c, pv) || lt_silent(c, pv) ||
        lt_tagged_tok(c->ir->lt_vars[pv].tok) || !(st & LT_MOVED) || !c->move_drop[pv] ||
        (lt_maybe(c, pv) && (c->cur[pv] & LT_NULLBITS) == LT_N_NULL))
      continue;
    tcc_warning_c(warn_lifetime)("%i:'%s' %s %s where '%s' %s", line, lt_name(c, pv),
                                 st == LT_MOVED ? "is" : "may be",
                                 c->move_drop[pv] ? lt_freed(c, pv) : "moved", lt_name(c, v), how);
    lt_note_move(c, pv);
  }
}

static void lt_instr(LtCtx *c, int i)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  const IRRegistersConfig *cfg = &irop_config[q->op];
  const int line = q->line_num;
  IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
  IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
  IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
  int defines = !irop_is_none(dest) && irop_dest_defines_vreg(dest);
  int moved = -1; /* src1's variable, when this instruction moves it */
  int said = 0;   /* a null stored here is said (a member's, a global's) */
  int v;

  c->binds_drop = defines && (v = lt_map(c, irop_get_vreg(dest))) >= 0 && v < c->nvars && ir->lt_vars[v].arg_drop;
  c->cur_inl = c->inl ? c->inl[i] : 0;
  /* an initializer's value for a member that is not '?' (a null constant
     is the frontend's: yasc_init_null) */
  if (q->op == TCCIR_OP_STORE && ir->lt_nb_istores && c->report && !c->cur_inl)
    lt_init_store(c, i, src1, line);
  /* an inlined body starts: what a call would have changed */
  if (c->cur_inl && (i == 0 || !c->inl[i - 1]) && c->npaths)
    lt_forget_globals(c);
  if (c->nsobj)
  {
    if (c->sres_first[i] != c->sres_first[i + 1])
      lt_sres_at(c, i);
    lt_sobj_instr(c, i, q, dest, src1, src2, defines);
  }

  /* memory through a maybe pointer; an out parameter's target read or written */
  if ((v = lt_deref_var(c, src1)) >= 0)
    lt_deref(c, v, lt_deref_line(c, src1, line)), lt_out_read(c, lt_out_of(c, v), line);
  if ((v = lt_deref_var(c, src2)) >= 0)
    lt_deref(c, v, lt_deref_line(c, src2, line)), lt_out_read(c, lt_out_of(c, v), line);
  if (!defines && (v = lt_deref_var(c, dest)) >= 0)
    lt_deref(c, v, lt_deref_line(c, dest, line)), lt_out_write(c, lt_out_of(c, v));
  /* -Wparam-access: a deeper level of an inout parameter written (`**pp = x`),
     or handed to a parameter that may write it */
  if (c->report && c->io)
  {
    int dv = -1;
    if (!defines && dest.is_lval && irop_get_tag(dest) == IROP_TAG_VREG)
      dv = lt_deep_ptr(c, dest);
    else if (q->op == TCCIR_OP_FUNCPARAMVAL && (dv = lt_deep_value(c, src1)) >= 0)
    {
      int64_t enc = irop_get_imm64_ex(ir, src2);
      int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
      IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
      if (call && call->known && (k -= call->implicit) >= 0 && k < 32 && k < call->nparams && ((call->keep >> k) & 1) &&
          !((call->out >> k) & 1))
        dv = -1;
    }
    if (dv >= 0 && dv < c->nvars)
      c->io[dv] |= LT_IO_WRITTEN;
  }
  /* yasc: a read-only value written through, or handed where it may be */
  if (c->tro)
  {
    int r;
    if (!defines && dest.is_lval && irop_get_tag(dest) == IROP_TAG_VREG && (r = lt_ro_ptr(c, dest)) >= 0)
    {
      if (c->report)
        tcc_warning_c(warn_lifetime)("%i:writing through '%s', which may hold a read-only value (a const one was "
                                     "stored in it)",
                                     line, lt_ro_name(c, r));
    }
    else if (q->op == TCCIR_OP_FUNCPARAMVAL && (r = lt_ro_value(c, src1)) >= 0)
    {
      int64_t enc = irop_get_imm64_ex(ir, src2);
      int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
      IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
      int kk = call ? k - call->implicit : -1;
      if (call && kk >= 0 && kk < 32 && ((call->borrows >> kk) & 1) && call_id < c->ncall_bsrc)
        c->call_ro[call_id] = r;
      if (call && call->known && kk >= 0 && kk < 32 && kk < call->nparams && !((call->keep >> kk) & 1) && c->report)
        tcc_warning_c(warn_lifetime)("%i:'%s' may hold a read-only value: parameter %d of '%s' may write through it",
                                     line, lt_ro_name(c, r), kk + 1,
                                     call->callee ? get_tok_str(call->callee, NULL) : "the function");
    }
    else if (q->op == TCCIR_OP_RETURNVALUE && c->ret_mut && (r = lt_ro_value(c, src1)) >= 0)
    {
      if (c->report)
        tcc_warning_c(warn_lifetime)("%i:'%s' may hold a read-only value: the function's result may be written "
                                     "through",
                                     line, lt_ro_name(c, r));
    }
    else if (q->op == TCCIR_OP_STORE && !defines && !(c->rok && (c->rok[i] & LT_RO_CONSTDEST)) &&
             (r = lt_ro_value(c, src1)) >= 0 && !src1.is_lval)
    {
      if (c->report)
        tcc_warning_c(warn_lifetime)("%i:'%s' may hold a read-only value: stored where it may be written through",
                                     line, lt_ro_name(c, r));
    }
  }
  /* a variable given a pointer into a deeper level: so are its copies; and
     one given a pointer into an inout parameter's own target (`p = &s->head`,
     `p = s + n`: a temp would carry it in palias, a variable keeps only its
     own name): a write through it, or a call that may write it, writes the
     parameter */
  if (defines && c->vdeep && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) == TCCIR_VREG_TYPE_VAR &&
      (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_FUNCCALLVAL ||
       q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB))
  {
    int dpos = TCCIR_DECODE_VREG_POSITION(irop_get_vreg(dest)), from = -1;
    if (q->op == TCCIR_OP_FUNCCALLVAL)
    {
      if (c->call_io)
      {
        int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
        from = call_id >= 0 && call_id < c->ncall_bsrc ? c->call_io[call_id] : -1;
      }
    }
    else
      for (int k = 0; k < (q->op == TCCIR_OP_ADD ? 2 : 1) && from < 0; k++)
      {
        IROperand op = k ? src2 : src1;
        int pv;
        if (q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB)
          from = lt_deep_value(c, op);
        if (from < 0 && !op.is_lval && irop_get_tag(op) == IROP_TAG_VREG && lt_inout(c, pv = lt_pointer_var(c, op)) &&
            (TCCIR_DECODE_VREG_TYPE(irop_get_vreg(op)) == TCCIR_VREG_TYPE_TEMP ||
             ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) &&
              TCCIR_DECODE_VREG_TYPE(irop_get_vreg(op)) == TCCIR_VREG_TYPE_PARAM)))
          from = pv;
      }
    if (dpos < c->nvdeep && from >= 0)
      c->vdeep[dpos] = from;
  }
  lt_deref_value(c, src1, line);
  lt_deref_value(c, src2, line);
  if (!defines)
    lt_deref_value(c, dest, line);
  /* an out parameter's pointer passed on, stored or returned: whoever gets it
     may write the target (an `out` parameter of the callee certainly does);
     so may a variable given an offset of an out one (`q = buf + 2`; an
     inout one's offsets -Wparam-access follows itself) */
  IROperand hand = src1;
  if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && defines &&
      TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) != TCCIR_VREG_TYPE_TEMP)
  {
    int p1 = irop_is_vreg_value(src1) && !src1.is_lval ? lt_pointer_var(c, src1) : -1;
    int p2 = irop_is_vreg_value(src2) && !src2.is_lval ? lt_pointer_var(c, src2) : -1;
    if (q->op == TCCIR_OP_ADD && p1 < 0 && p2 >= 0)
      hand = src2, p1 = p2, p2 = -1;
    /* no pointer, or two subtracted (an integer), or not an out parameter's */
    if (p1 < 0 || p2 >= 0 || lt_inout(c, p1) || !lt_out(c, p1))
      hand = irop_make_none();
  }
  else if (!(q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_RETURNVALUE ||
             ((q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && !irop_is_none(dest) &&
              TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) != TCCIR_VREG_TYPE_TEMP)))
    hand = irop_make_none();
  if (!irop_is_none(hand))
    if (irop_is_vreg_value(hand) || irop_get_tag(hand) == IROP_TAG_VREG)
      if (!hand.is_lval || (q->op == TCCIR_OP_FUNCPARAMVAL && irop_is_vreg_value(hand)))
      {
        int pv = lt_pointer_var(c, hand);
        int opv = lt_out_of(c, pv);
        /* `s = s + 1`: an inout or out parameter's own pointer moved, not
           handed on */
        if (pv >= 0 && defines && q->op != TCCIR_OP_LOAD &&
            TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) == TCCIR_VREG_TYPE_PARAM &&
            lt_map(c, irop_get_vreg(dest)) == pv)
          ;
        /* `int *q = x;` where q is tracked as a plain copy of x (out_alias) */
        else if (pv >= 0 && defines && (q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) &&
                 c->out_alias && lt_map(c, irop_get_vreg(dest)) >= 0 &&
                 lt_map(c, irop_get_vreg(dest)) < c->nvars &&
                 c->out_alias[lt_map(c, irop_get_vreg(dest))] == opv)
          ;
        else if (lt_inout(c, pv))
          lt_inout_pass(c, pv, q, src2, line);
        else if (opv >= 0 && lt_out(c, opv) && lt_outkeep_arg(c, q, src2))
          ; /* read-only callee cannot write *x */
        else if (opv >= 0 && lt_out(c, opv) && (lt_outmaybe_arg(c, q, src2) || lt_outmaybe_bind(c, q, dest)))
          c->cur[opv] |= LT_W_YES; /* `?out`: it may still be unwritten */
        else
          lt_out_write(c, opv);
      }
  /* an inout parameter given another value: what it points at is no longer
     the caller's, -Wparam-access says nothing of it -- unless the value
     still points into the caller's target (`s++`, `s += n`, `s = s - 1`):
     moving the pointer writes nothing */
  if (defines && c->report && c->io && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) == TCCIR_VREG_TYPE_PARAM)
  {
    int dv = lt_map(c, irop_get_vreg(dest)), from = -1;
    if (lt_inout(c, dv))
    {
      if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE) && !src1.is_lval)
        from = lt_pointer_var(c, src1);
      else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && !src1.is_lval && !src2.is_lval)
      {
        int p1 = lt_pointer_var(c, src1), p2 = q->op == TCCIR_OP_ADD ? lt_pointer_var(c, src2) : -1;
        from = p1 >= 0 && p2 >= 0 ? -1 : p1 >= 0 ? p1 : p2;
      }
      if (from != dv)
        c->io[dv] |= LT_IO_RBW | LT_IO_WRITTEN;
    }
  }

  /* getline(&line, ...): the callee may replace the owned pointer in line
     (it is still line's after the call); out: it writes one, whatever was
     there before is lost */
  if (q->op == TCCIR_OP_FUNCPARAMVAL && c->tout)
  {
    int32_t sv = irop_is_none(src1) ? -1 : irop_get_vreg(src1);
    int sp = sv >= 0 && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(sv) : -1;
    int ov = sp >= 0 && sp < ir->next_temporary_variable ? c->tout[sp] : -1;
    if (ov >= 0)
    {
      int64_t enc = irop_get_imm64_ex(ir, src2);
      int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
      IRLtCall *call = call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
      if (call && call->known && (k -= call->implicit) >= 0 && k < 32 && ((call->tborrow >> k) & 1))
      {
        /* out T * borrows(s) * view: written at the call (lt_out_borrows) */
        if (call_id < c->ncall_bsrc)
          c->call_tvar[call_id] = c->call_tvar[call_id] == -1 || c->call_tvar[call_id] == ov ? ov : -2;
      }
      else if (call && call->known && k >= 0 && k < 32 && !((call->outown >> k) & 1))
        lt_use(c, ov, line); /* a parameter that only reads: the callee reads v */
      else if (call && call->known && k >= 0 && k < 32 && lt_owned(c, ov))
      {
        uint8_t st = c->cur[ov] & LT_OWNBITS;
        if ((call->outown_out >> k) & 1)
          lt_leak(c, ov, line, "when it is written through its address");
        else if ((st & LT_MOVED) && !lt_silent(c, ov))
        {
          tcc_warning_c(warn_lifetime)("%i:'%s' %s used after it was %s", line, lt_name(c, ov),
                                       st == LT_MOVED ? "is" : "may be", c->move_drop[ov] ? lt_freed(c, ov) : "moved");
          lt_note_move(c, ov);
        }
        c->cur[ov] = (c->cur[ov] & ~(LT_OWNBITS | LT_NULLBITS | LT_WBITS)) | LT_OWN |
                     (((call->outown_maybe >> k) & 1) ? LT_N_NULL | LT_N_SET : LT_N_SET);
        lt_forget(c, ov, 0);
        /* out, the result a status (posix_memalign, getaddrinfo): written only
           on success -- the result's test decides (0 / >= 0: success) */
        if (((call->outown_out >> k) & 1) && !call->ret_maybe)
        {
          c->cur[ov] |= LT_NULL;
          c->out_call[ov] = call_id;
        }
      }
    }
  }
  /* -Wparam-access: an inout parameter (or what it reaches) passed where
     the result borrows from: the result writes it when written through */
  if (q->op == TCCIR_OP_FUNCPARAMVAL && c->call_io)
  {
    int64_t enc = irop_get_imm64_ex(ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
    IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call && call->borrows && call_id < c->ncall_bsrc && (k -= call->implicit) >= 0 && k < 32 &&
        ((call->borrows >> k) & 1) && !lt_is_addr(src1))
    {
      int o = src1.is_lval ? -1 : lt_pointer_var(c, src1);
      if (!lt_inout(c, o))
        o = lt_deep_value(c, src1);
      if (o >= 0)
        c->call_io[call_id] = o;
    }
  }
  if (q->op == TCCIR_OP_FUNCPARAMVAL && c->call_bsrc)
  {
    /* an owned variable (or a borrow of one) passed where the result borrows from */
    int64_t enc = irop_get_imm64_ex(ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc), o;
    IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call && call->borrows && call_id < c->ncall_bsrc && (k -= call->implicit) >= 0 && k < 32 &&
        ((call->borrows >> k) & 1) && !lt_is_addr(src1) && irop_get_vreg(src1) >= 0 &&
        (TCCIR_DECODE_VREG_TYPE(irop_get_vreg(src1)) != TCCIR_VREG_TYPE_TEMP || irop_is_vreg_value(src1)))
    {
      int pv = lt_pointer_var(c, src1);
      o = pv;
      if (o >= 0 && o < c->nvars && !lt_owned(c, o) && c->borrow[o] >= 0)
        o = c->borrow[o];
      if (o < 0)
        o = lt_call_result_owner(c, src1);
      if (o >= 0 && o < c->nvars && lt_owned(c, o))
      {
        c->call_bsrc[call_id] = c->call_bsrc[call_id] == -1 || c->call_bsrc[call_id] == o ? o : -2;
        if (c->call_bset && c->call_bcnt)
          lt_bset_add(c->call_bset + call_id * LT_MAX_BOWN, &c->call_bcnt[call_id], o, 0);
      }
      else if (c->call_bset && c->call_bcnt && c->vbcnt && pv >= 0 && pv < c->nvars && !lt_owned(c, pv))
      {
        int n = c->vbcnt[pv] & ~LT_BOWN_VIA;
        if (n > LT_MAX_BOWN)
          c->call_bcnt[call_id] = LT_MAX_BOWN + 1;
        for (int j = 0; j < n && j < LT_MAX_BOWN; j++)
        {
          int32_t oj = c->vbset[pv * LT_MAX_BOWN + j];
          lt_bset_add(c->call_bset + call_id * LT_MAX_BOWN, &c->call_bcnt[call_id], oj, 0);
          c->call_bsrc[call_id] = c->call_bsrc[call_id] == -1 || c->call_bsrc[call_id] == oj ? oj : -2;
        }
      }
    }
    /* ... where an out parameter's target borrows from */
    k = TCCIR_DECODE_PARAM_IDX(enc) - (call ? call->implicit : 0);
    if (call && call->tbsrc && call_id < c->ncall_bsrc && k >= 0 && k < 32 && ((call->tbsrc >> k) & 1) &&
        !lt_is_addr(src1) && irop_get_vreg(src1) >= 0 &&
        (TCCIR_DECODE_VREG_TYPE(irop_get_vreg(src1)) != TCCIR_VREG_TYPE_TEMP || irop_is_vreg_value(src1)) &&
        ((o = lt_pointer_var(c, src1)) >= 0 || (o = lt_call_result_owner(c, src1)) >= 0) && o < c->nvars &&
        lt_owned(c, o))
      c->call_tsrc[call_id] = c->call_tsrc[call_id] == -1 || c->call_tsrc[call_id] == o ? o : -2;
  }
  if (q->op == TCCIR_OP_FUNCPARAMVAL && c->report)
  {
    /* a '?' argument choosing a borrowed result: proven tested, or the
       call might allocate behind the caller's back */
    int64_t enc = irop_get_imm64_ex(ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc), var;
    IRLtCall *call = call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call && !call->in_inline && (k -= call->implicit) >= 0 && k < 32 && ((call->selnn >> k) & 1) &&
        !lt_sel_proven(c, src1, &var))
    {
      const char *fn = call->callee ? get_tok_str(call->callee, NULL) : "the function";
      if (var >= 0)
        tcc_warning_c(warn_lifetime)("%i:cannot prove argument %d of '%s' ('%s') is not null: '%s' allocates its "
                                     "result for a null one and borrows any other; test it first, pass a buffer the "
                                     "compiler proves non-null, or write nullptr for argument %d to get an owned "
                                     "result to free",
                                     line, k + 1, fn, lt_name(c, var), fn, k + 1);
      else
        tcc_warning_c(warn_lifetime)("%i:cannot prove argument %d of '%s' is not null: '%s' allocates its result for "
                                     "a null one and borrows any other; test it first, pass a buffer the compiler "
                                     "proves non-null, or write nullptr for argument %d to get an owned result to free",
                                     line, k + 1, fn, fn, k + 1);
    }
  }
  if (q->op == TCCIR_OP_FUNCPARAMVAL && c->report)
  {
    /* a value that may be null for a parameter that may not be */
    int64_t enc = irop_get_imm64_ex(ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
    IRLtCall *call = call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call && !call->in_inline && (k -= call->implicit) >= 0 && k < 32 && (call->nonnull & (1u << k)))
    {
      int handle = (call->handles >> k) & 1;
      int st = handle ? lt_handle_null(c, src1) : lt_value_null(c, src1);
      if ((st & LT_N_NULL) && handle && call->callee)
        tcc_warning_c(warn_lifetime)("%i:%s is passed as argument %d of '%s', which is not '?'", line,
                                     st == LT_N_NULL ? "an invalid handle" : "a handle that may be invalid", k + 1,
                                     get_tok_str(call->callee, NULL));
      else if ((call->nonnull_attr >> k) & 1)
      {
        /* a null constant is -Wnonnull's */
        if ((st & LT_N_NULL) && !(irop_is_immediate(src1) && !src1.is_lval))
        {
          if (call->callee)
            tcc_warning_c(warn_lifetime)("%i:%s is passed as argument %d of '%s', which is declared nonnull", line,
                                         lt_null_what(st), k + 1, get_tok_str(call->callee, NULL));
          else
            tcc_warning_c(warn_lifetime)("%i:%s is passed as argument %d, which is declared nonnull", line,
                                         lt_null_what(st), k + 1);
        }
      }
      else if (st & LT_N_NULL)
        lt_null_arg(c, st, k, call->callee, line);
    }
  }
  if (q->op == TCCIR_OP_FUNCPARAMVAL && c->npaths)
  {
    /* an argument the callee may write through: its maybe members are
       forgotten -- at the call, which comes after the other arguments (they
       may read the members first) */
    int64_t enc = irop_get_imm64_ex(ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc), self, t;
    IRLtCall *call = call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call)
      k -= call->implicit;
    lt_arg_galias(ir, c->cfg, i, call, k, src1);
    int keep = call && call->noted && k >= 0 && k < call->nparams && ((call->keep >> k) & 1);
    int dropm = call && call->noted && k >= 0 && k < 32 && ((call->dropmem >> k) & 1);
    if (call && call->noted && !call->in_inline && k >= 0 && k < 32 && (((call->vmem | call->dropmem) >> k) & 1) &&
        c->report && (t = lt_arg_target(c, src1, &self)) != -1)
      lt_members_handed(c, t, call, line);
    if (!keep && (t = lt_arg_target(c, src1, &self)) != -1)
    {
      self |= dropm ? 2 : 0;
      int at = call_id < c->ncall_at ? c->call_at[call_id] : -1;
      if (at >= 0 && c->cfg->instr_to_block[at] == c->cfg->instr_to_block[i] && at > i)
      {
        if (c->npend + 1 > c->pendcap)
        {
          c->pendcap = c->pendcap ? 2 * c->pendcap : 16;
          c->pend = tcc_realloc(c->pend, c->pendcap * 3 * sizeof(int32_t));
        }
        c->pend[3 * c->npend] = call_id;
        c->pend[3 * c->npend + 1] = t;
        c->pend[3 * c->npend + 2] = self;
        c->npend++;
      }
      else
        lt_forget_call(c, t, self, line); /* the call is in another block */
    }
  }
  /* restrict parameters: each argument's object (reporting walk) */
  if (c->report && q->op == TCCIR_OP_FUNCPARAMVAL)
  {
    int64_t enc = irop_get_imm64_ex(ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
    IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call && call->restricts && !call->in_inline && (k -= call->implicit) >= 0 && k < 32)
    {
      if (c->nrarg == c->rargcap)
        c->rargcap = c->rargcap ? 2 * c->rargcap : 16, c->rarg = tcc_realloc(c->rarg, c->rargcap * 4 * sizeof(int32_t));
      int32_t *ra = &c->rarg[4 * c->nrarg++];
      ra[0] = call_id, ra[1] = k, ra[2] = lt_arg_source(c, i, src1), ra[3] = line;
    }
  }
  if (c->report && c->nrarg && (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && cfg->has_src2)
  {
    int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
    if (call_id >= 0 && call_id < ir->lt_nb_calls && ir->lt_calls[call_id].restricts)
      lt_restrict_call(c, call_id, &ir->lt_calls[call_id], line);
  }
  /* a call may change any global's members (not those a libc or leaf callee cannot reach) */
  if ((q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && c->npaths)
  {
    int call_id = cfg->has_src2 ? TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2)) : -1;
    lt_forget_globals_call(c, call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL);
  }
  if ((q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && c->npend && cfg->has_src2)
  {
    int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
    for (int k = 0; k < c->npend; k++)
      if (c->pend[3 * k] == call_id)
      {
        lt_forget_call(c, c->pend[3 * k + 1], c->pend[3 * k + 2], line);
        c->pend[3 * k] = -1;
      }
  }
  /* `out T * borrows(s) * view p`: the variable whose address went there
     points into what was passed for s from here on */
  if ((q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && cfg->has_src2 && c->call_tvar)
  {
    int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
    if (call_id >= 0 && call_id < c->ncall_bsrc && c->call_tvar[call_id] >= 0)
      lt_out_borrows(c, c->call_tvar[call_id], c->call_tsrc[call_id]);
  }
  /* move(p) passed to a regular-C parameter: p moves into the callee */
  if (q->op == TCCIR_OP_FUNCPARAMVAL && ir->lt_nb_mtemps && lt_moved_temp(ir, src1) &&
      (v = lt_read_value(c, src1)) >= 0 && lt_owned(c, v))
  {
    lt_move(c, v, 0, line);
    moved = v;
  }
  else if (q->op == TCCIR_OP_FUNCPARAMVAL && (v = lt_read_value(c, src1)) >= 0 && lt_owned(c, v))
  {
    int64_t enc = irop_get_imm64_ex(ir, src2);
    int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
    IRLtCall *call = call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call && call->known)
    {
      k -= call->implicit;
      if (k >= 0 && k < 32 && (call->owned & (1u << k)))
      {
        uint8_t was = c->cur[v] & LT_OWNBITS;
        if (!((call->drop >> k) & 1))
          lt_check_moved_members(c, v, line, "is handed on");
        lt_move(c, v, (call->drop >> k) & 1, line);
        moved = v;
        /* takes(p), the result maybe: p is the caller's again if it is null;
           `!T`: if it is an error.  A null p too (`realloc(nullptr, n)`, a
           loop's first trip): given back as it was, null */
        if ((call->taken & (1u << k)) && (call->ret_maybe || call->ret_err || call->ret_status) &&
            ((was & (LT_OWN | LT_NULL)) || (v >= c->nvars && (was & LT_UNINIT))))
        {
          c->cur[v] |= (was & (LT_OWN | LT_NULL)) ? (was & (LT_OWN | LT_NULL)) : LT_OWN;
          c->take_call[v] = call_id;
        }
      }
    }
  }
  else if (q->op == TCCIR_OP_RETURNVALUE)
  {
    int st = c->ret_plain_ptr ? lt_value_null(c, src1) : LT_N_SET;
    if (c->report && ir->lt_nb_selrets)
      lt_sel_return(c, i, src1, line);
    if ((st & LT_N_NULL) && c->report)
      tcc_warning_c(warn_lifetime)("%i:%s is returned from '%s', whose result is not '?'", line, lt_null_what(st),
                                   funcname);
    if (c->ret_owned && (v = lt_read_value(c, src1)) >= 0 && lt_owned(c, v))
    {
      lt_check_moved_members(c, v, line, "is returned");
      lt_move(c, v, 0, line);
      moved = v;
    }
  }

  /* move(p) stored in a regular-C place: p moves there -- also when the
     place is a variable that owns nothing: a temp is noted moved only for a
     regular-C destination, and a regular-C callee's parameter is such a
     variable where the call is inlined (-O1 up), which must not change the
     result */
  if (moved < 0 && q->op == TCCIR_OP_STORE && ir->lt_nb_mtemps && lt_moved_temp(ir, src1) &&
      (!defines || (v = lt_map(c, irop_get_vreg(dest))) < 0 || !lt_owned(c, v)) && (v = lt_read_value(c, src1)) >= 0 &&
      lt_owned(c, v))
  {
    lt_check_moved_members(c, v, line, "is stored");
    lt_move(c, v, 0, line);
    moved = v;
  }

  /* a store into owned memory moves the owned variable stored */
  if (moved < 0 && q->op == TCCIR_OP_STORE && !defines && !src1.is_lval && (v = lt_read_var(c, src1)) >= 0 &&
      lt_owned(c, v) && lt_owned_store(ir, i))
  {
    lt_check_moved_members(c, v, line, "is stored");
    lt_move(c, v, 0, line);
    moved = v;
  }

  /* reads: the sources, and a destination that is memory through a pointer */
  if (moved < 0 && (v = lt_read_value(c, src1)) >= 0)
    lt_use(c, v, line);
  if ((v = lt_read_value(c, src2)) >= 0)
    lt_use(c, v, line);
  if (!irop_is_none(dest) && !defines && (v = lt_read_var(c, dest)) >= 0)
    lt_use(c, v, line);

  /* a store into a maybe member through its base sets it from the value;
     any other write there forgets it */
  /* (a global's object is made on its first use: `g.p = v` may be it) */
  int direct = !irop_is_none(dest) && irop_get_tag(dest) != IROP_TAG_VREG && dest.is_lval &&
               (c->nobj || (irop_get_tag(dest) == IROP_TAG_SYMREF && ir->lt_nb_gmembers));
  /* (a direct store makes its member's path: `g.p = v` may be the first) */
  if ((!defines || direct) && (c->npaths || direct))
  {
    int k = lt_deref_path(c, dest), db, doff;
    if (k >= 0 && q->op == TCCIR_OP_STORE)
    {
      int st = lt_value_null(c, src1);
      /* a member that is not '?' never gets null (`struct s { char *p; }`:
         a view, `char * owned p`) */
      if ((st & LT_N_NULL) && !lt_maybe(c, k) && !lt_handle(c, k) && !lt_silent(c, k) && !lt_in_clear(c, i))
      {
        said = 1;
        tcc_warning_c(warn_lifetime)("%i:%s is stored in '%s', which is not '?'", line, lt_null_what(st & LT_NULLBITS),
                                     lt_name(c, k));
        tcc_note("%i:a member's pointer is never null unless it says '?': write '*?' in its declaration", line);
      }
      lt_path_overwrite(c, k, line);
      lt_forget(c, k, 0);
      lt_unlink(c, k);
      lt_forget_aliases(c, k);
      c->cur[k] = (c->cur[k] & ~(LT_NULLBITS | LT_OWNBITS | LT_P_FRESH)) | (st == LT_N_NULL ? LT_NULL : LT_UNINIT) | st;
    }
    else if (k >= 0 || (k = lt_store_hits_path(c, dest)) >= 0)
    {
      lt_forget(c, k, 1);
      lt_forget_aliases(c, k);
    }
    else if (direct && (db = lt_direct_base(c, dest, &doff)) != -1)
    {
      /* a struct's other member, or all of it: the paths it covers */
      int sz = irop_get_btype(dest) == IROP_BTYPE_STRUCT ? INT32_MAX
               : irop_get_btype(dest) == IROP_BTYPE_INT64 || irop_get_btype(dest) == IROP_BTYPE_FLOAT64 ? 8 : 4;
      for (int p = 0; p < c->npaths; p++)
        if (c->pbase[p] == db && c->pidx[p] < 0 && c->poff[p] >= doff && c->poff[p] - doff < sz)
        {
          lt_forget(c, c->nvars + p, 1);
          lt_forget_aliases(c, c->nvars + p);
        }
    }
  }
  /* a global's or static's pointer that is not '?' never gets null:
     `char *g;` / `char *tab[2];` in yasc is a view (declarator.c) */
  if (c->report && lt_notmaybe_global(ir, q, dest))
  {
    Sym *gs = irop_get_sym_ex(ir, dest);
    said = 1;
    {
      int st = lt_value_null(c, src1);
      if (st & LT_N_NULL)
      {
        tcc_warning_c(warn_lifetime)("%i:%s is stored in '%s', which is not '?'", line,
                                     lt_null_what(st & LT_NULLBITS), get_tok_str(gs->v, NULL));
        tcc_note("%i:a global's or static's pointer is never null unless it says '?': write '*?' in its "
                 "declaration",
                 line);
      }
    }
  }
  /* `a[i] = v`, `*p = v`: an element or a target pointer that is not '?'
     (a member or a global said above) */
  if (!said && q->op == TCCIR_OP_STORE && ir->lt_nb_astores && c->report && !c->cur_inl)
    lt_assign_store(c, i, src1, line);
  /* a global pointer assigned: its members are not the ones tested */
  if (!irop_is_none(dest) && irop_get_tag(dest) == IROP_TAG_SYMREF && dest.is_lval && c->nobj)
  {
    IRPoolSymref *r = irop_get_symref_ex(ir, dest);
    for (int j = 0; r && r->sym && j < c->nobj; j++)
      if (c->okind[j] == LT_OK_GPTR && c->osym[j] == r->sym)
        lt_forget(c, LT_OBJ(j), 0);
  }

  if (!defines)
    return;
  int32_t vreg = irop_get_vreg(dest);
  /* an index variable written: its elements' members are other elements' */
  if (c->nixpaths && TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_TEMP)
    for (int k = 0; k < c->npaths; k++)
      if (c->pidx[k] == vreg)
        lt_forget(c, c->nvars + k, 1);
  /* a predicate's local assigned: a constant decides it, anything else not */
  for (int k = 0; k < c->npred; k++)
    if (c->pr_vreg[k] == vreg)
    {
      int known = (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE) && irop_is_immediate(src1) && !src1.is_lval;
      int64_t val = known ? irop_get_imm64_ex(ir, src1) : 0;
      int bt = irop_get_btype(dest);
      if (known && (bt == IROP_BTYPE_INT8 || bt == IROP_BTYPE_INT16) && (val < 0 || val >= (bt == IROP_BTYPE_INT8 ? 128 : 32768)))
        known = 0;
      if (known && bt == IROP_BTYPE_INT32 && val != (int32_t)val)
        known = 0;
      if (known)
      {
        c->pk |= 1u << k;
        c->pv = (c->pv & ~(1u << k)) | ((uint32_t)(c->pr_kind[k] ? val < c->pr_k[k] : val == c->pr_k[k]) << k);
      }
      else
        c->pk &= ~(1u << k), c->pv &= ~(1u << k);
    }
  /* a STORE into a variable's home is an assignment too (the inliner binds
     arguments to parameters that way) */
  /* ZEXT too: the same value widened -- a pointer becoming an error union's
     payload (`return p;` in a `!T *` function) */
  int is_copy = q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_ZEXT;
  int copy = is_copy ? lt_read_value(c, src1) : -1;
  int null_in = LT_N_SET;
  if (is_copy)
    null_in = lt_value_null(c, src1);
  else if (q->op == TCCIR_OP_FUNCCALLVAL)
  {
    int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
    if (call_id < ir->lt_nb_calls && ir->lt_calls[call_id].ret_maybe)
      null_in = LT_N_NULL | LT_N_SET;
  }
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
  {
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    if (pos < c->nalias)
    {
      /* the call whose result it holds (takes(p)), through copies too */
      int32_t s1v = irop_is_none(src1) ? -1 : irop_get_vreg(src1);
      int s1p = s1v >= 0 && TCCIR_DECODE_VREG_TYPE(s1v) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(s1v) : -1;
      if (q->op == TCCIR_OP_FUNCCALLVAL)
        c->tcall[pos] = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2)), c->tcall_gen[pos] = c->gen;
      else if (is_copy && s1p >= 0 && irop_is_vreg_value(src1) && lt_tcall(c, s1p) >= 0)
        c->tcall[pos] = c->tcall[s1p], c->tcall_gen[pos] = c->gen;
      else
        c->tcall_gen[pos] = 0;
      /* `!T`: the error word of a call's result (try, catch test it) */
      {
        IROperand s2 = tcc_ir_op_get_src2(ir, q);
        int tc = s1p >= 0 ? lt_tcall(c, s1p) : -1;
        if (q->op == TCCIR_OP_SHR && tc >= 0 && tc < ir->lt_nb_calls && ir->lt_calls[tc].ret_err &&
            irop_is_immediate(s2) && !s2.is_lval && irop_get_imm64_ex(ir, s2) == 32)
          c->terr[pos] = tc, c->terr_gen[pos] = c->gen;
        else if (is_copy && s1p >= 0 && irop_is_vreg_value(src1) && lt_terr(c, s1p) >= 0)
          c->terr[pos] = c->terr[s1p], c->terr_gen[pos] = c->gen;
        else
          c->terr_gen[pos] = 0;
      }
      int into = is_copy ? lt_pointer_var(c, src1) : -1;
      if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
      {
        /* `*T + n` points where the value loaded through T points (a
           member's value: into its path), not into what T points to */
        for (int k = 0; k < 2 && into < 0; k++)
        {
          IROperand o = k ? src2 : src1;
          if (k && q->op == TCCIR_OP_SUB)
            break;
          if (!irop_is_none(o) && irop_get_tag(o) == IROP_TAG_VREG && o.is_lval)
            into = lt_deref_path(c, o);
          else if (!irop_is_none(o))
            into = lt_pointer_var(c, o);
        }
      }
      if (is_copy && irop_get_tag(src1) == IROP_TAG_VREG && src1.is_lval)
        into = -1; /* loaded through the pointer, not a copy of it */
      /* maybe members: the pointer value it holds (a base plus a constant),
         a maybe member's value loaded (a copy of the path), or the address
         of one the frontend recorded (the path itself) */
      int tb = -1, to = 0, lp = is_copy ? lt_deref_path(c, src1) : -1, ta = -1;
      if (lp >= 0)
        copy = into = tb = lp;
      else if (is_copy)
        tb = lt_addr_base(c, src1, &to);
      else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && irop_is_immediate(src2) && !src2.is_lval &&
               (tb = lt_addr_base(c, src1, &to)) != -1)
      {
        int64_t d = irop_get_imm64_ex(ir, src2);
        to += (int)(q->op == TCCIR_OP_ADD ? d : -d);
      }
      /* &s, &g; gp's value (a global pointer loaded) */
      if (tb == -1 && lp < 0 && (is_copy || q->op == TCCIR_OP_LEA) && c->pcap)
      {
        tb = lt_obj_addr(c, q, src1, &to);
        if (tb == -1 && is_copy && irop_get_tag(src1) == IROP_TAG_SYMREF && src1.is_lval && c->trec)
        {
          IRPoolSymref *r = irop_get_symref_ex(ir, src1);
          if (r && r->sym && !r->addend && (r->sym->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR)
            tb = lt_gobj(c, LT_OK_GPTR, r->sym, 0), to = 0;
        }
      }
      int idx;
      if (tb != -1 && c->trec && c->trec[pos] >= 0 && lt_member_at(c, tb, to, &ir->lt_members[c->trec[pos]], &idx))
        {
          const IRLtMember *rec = &ir->lt_members[c->trec[pos]];
          ta = lt_path(c, tb, to, rec->tok, rec->ntok, rec->owned, idx);
        }
      /* an element at a variable index: &a + i * scale (+ a constant) */
      if (c->xidx)
      {
        int32_t xb = -1, xo = 0, xi = -1, xs = 0, xa = i;
        if (q->op == TCCIR_OP_ADD && tb == -1 && lp < 0 && !irop_is_immediate(src2))
        {
          int bs = c->cfg->blocks[c->cfg->instr_to_block[i]].start_idx;
          if ((xb = lt_addr_base(c, src1, &xo)) == -1 && (xb = lt_obj_addr(c, q, src1, &xo)) == -1 &&
              !irop_is_none(src1) && irop_get_tag(src1) == IROP_TAG_SYMREF && !src1.is_lval && !c->cur_inl)
          {
            /* a global array of structs, whether or not a constant index named it,
               or a global struct's array member (`g.arr[i].p`) */
            IRPoolSymref *r = irop_get_symref_ex(ir, src1);
            int es;
            if (r && r->sym && lt_struct_or_array(&r->sym->type, &es) &&
                (es || (c->trec && c->trec[pos] >= 0 && (ir->lt_members[c->trec[pos]].owned & LT_MEMBER_INNER_IX))))
              xb = lt_gobj(c, LT_OK_GLOBAL, r->sym, 0), xo = r->addend;
          }
          if (xb == -1 || (xi = ix_scaled(ir, bs, i, src2, &xs)) < 0)
            xb = -1, xi = -1;
        }
        else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB || q->op == TCCIR_OP_ASSIGN) && s1p >= 0 &&
                 irop_is_vreg_value(src1) && !src1.is_lval && lt_tpos_valid(c, s1p) && c->xidx[s1p] >= 0 &&
                 (q->op == TCCIR_OP_ASSIGN || (irop_is_immediate(src2) && !src2.is_lval)))
        {
          int64_t d = q->op == TCCIR_OP_ASSIGN ? 0 : irop_get_imm64_ex(ir, src2);
          xb = c->xbase[s1p], xi = c->xidx[s1p], xs = c->xsc[s1p], xa = c->xat[s1p];
          xo = c->xoff[s1p] + (int)(q->op == TCCIR_OP_SUB ? -d : d);
        }
        c->xbase[pos] = xb, c->xoff[pos] = xo, c->xidx[pos] = xi, c->xsc[pos] = xs, c->xat[pos] = xa;
        if (ta == -1 && xi >= 0 && c->trec && c->trec[pos] >= 0 && !ix_written(ir, xa + 1, i, xi))
        {
          const IRLtMember *rec = &ir->lt_members[c->trec[pos]];
          int j = xb <= -2 ? -2 - xb : -1;
          int es = (rec->owned & LT_MEMBER_INNER_IX) ? rec->esize
                   : j >= 0 && c->okind[j] != LT_OK_GPTR ? c->oesize[j]
                   : rec->offset == rec->foff ? rec->esize
                                              : 0;
          if (es > 0 && xs == es && xo == rec->foff)
            ta = lt_path_ix(c, xb, xo, xi, rec->tok, rec->ntok, rec->owned);
        }
      }
      c->tbase[pos] = tb;
      c->toff[pos] = to;
      c->taddr[pos] = ta;
      /* an owned member reached through a call's result has no path (a new
         value per call): said, not followed silently */
      if (ta == -1 && tb == -1 && c->report && c->trec && c->trec[pos] >= 0 && (ir->lt_members[c->trec[pos]].owned & LT_MEMBER_OWNED) &&
          !c->cur_inl && (q->op == TCCIR_OP_FUNCCALLVAL || (s1p >= 0 && lt_tcall(c, s1p) >= 0)))
        tcc_warning_c(warn_lifetime)("%i:'%s' of a call's result is owned and the lifetime check does not follow it: "
                                     "store the result in a variable",
                                     line, get_tok_str(ir->lt_members[c->trec[pos]].tok, NULL));
      /* an offset from a temp's value that may be null (a member's address,
         an element's), or a copy of one */
      c->tderiv[pos] = -1;
      if (is_copy && s1p >= 0 && irop_is_vreg_value(src1) && !src1.is_lval && lt_tpos_valid(c, s1p))
        c->tderiv[pos] = c->tderiv[s1p];
      else if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
        for (int k = 0; k < 1 + (q->op == TCCIR_OP_ADD) && c->tderiv[pos] < 0; k++)
        {
          IROperand o = k ? src2 : src1;
          int32_t ov = irop_is_none(o) ? -1 : irop_get_vreg(o);
          int op_ = ov >= 0 && TCCIR_DECODE_VREG_TYPE(ov) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(ov) : -1;
          if (op_ < 0 || !irop_is_vreg_value(o) || o.is_lval || !lt_tpos_valid(c, op_))
            continue;
          int r = c->tderiv[op_] >= 0 ? c->tderiv[op_] : op_;
          if (lt_tpos_valid(c, r) && (lt_tnull(c, r) & LT_N_NULL))
            c->tderiv[pos] = r;
        }
      /* -Wparam-access: a value read through an inout parameter's target
         points at a deeper level of it (an in one's is const all the way
         down: `**pp = x` needs inout); copies and offsets of it too */
      /* a read-only value (a local holding one, read through it, a call's
         view result borrowing one): so is this */
      c->tro[pos] = -1;
      if (q->op == TCCIR_OP_FUNCCALLVAL)
      {
        int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
        if (call_id >= 0 && call_id < c->ncall_bsrc)
          c->tro[pos] = c->call_ro[call_id];
      }
      else if (is_copy || q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
      {
        c->tro[pos] = lt_ro_value(c, src1);
        if (c->tro[pos] < 0 && q->op == TCCIR_OP_ADD)
          c->tro[pos] = lt_ro_value(c, src2);
      }
      c->tdeep[pos] = -1;
      if (q->op == TCCIR_OP_FUNCCALLVAL && c->call_io)
      {
        int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
        if (call_id >= 0 && call_id < c->ncall_bsrc)
          c->tdeep[pos] = c->call_io[call_id];
      }
      else if (q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
      {
        c->tdeep[pos] = lt_deep_value(c, src1);
        if (c->tdeep[pos] < 0 && q->op == TCCIR_OP_ADD)
          c->tdeep[pos] = lt_deep_value(c, src2);
      }
      int g = c->tglob ? c->tglob[pos] : -1;
      if (g >= 0 && c->g_move && c->g_move[g] && is_copy && copy >= 0 && lt_owned(c, copy))
      {
        /* one arm of a join moved into an owned variable: it moves here,
           the join copies nothing */
        lt_move(c, copy, 0, line);
        if (c->collect && copy >= c->nvars)
        {
          int32_t *mp = &c->g_mp[2 * g];
          if (mp[0] == -1 || mp[0] == copy)
            mp[0] = copy;
          else if (mp[1] == -1 || mp[1] == copy)
            mp[1] = copy;
          else
            mp[0] = mp[1] = -2;
        }
        copy = -1;
      }
      c->alias[pos] = copy;
      c->palias[pos] = into;
      c->tnull[pos] = null_in;
      c->alias_gen[pos] = c->gen;
      if (g >= 0 && (c->gbcnt || c->gbrow))
      {
        /* the owners its definitions point into (the `?:` join) */
        int bo = lt_borrow_from(c, q, src1, src2, is_copy, -1);
        int sg = bo < 0 ? lt_src_glob(c, q, src1, src2, is_copy) : -1;
        if (c->collect && bo >= 0)
          lt_bset_add(c->gbset + g * LT_MAX_BOWN, &c->gbcnt[g], bo, 0);
        else if (c->collect && sg >= 0 && sg != g && (c->gbcnt[sg] & ~LT_BOWN_VIA))
        {
          int n = c->gbcnt[sg] & ~LT_BOWN_VIA;
          if (n > LT_MAX_BOWN)
            c->gbcnt[g] = LT_MAX_BOWN + 1;
          for (int j = 0; j < n && j < LT_MAX_BOWN; j++)
            lt_bset_add(c->gbset + g * LT_MAX_BOWN, &c->gbcnt[g], c->gbset[sg * LT_MAX_BOWN + j], 0);
        }
        if (c->gbrow && c->gbrow[g] >= 0)
          lt_brow_set(c, c->gbrow[g], bo, sg >= 0 && sg != g ? c->gbrow[sg] : -1);
      }
      if (g >= 0)
      {
        int tc = c->tcall_gen[pos] == c->gen ? c->tcall[pos] : -1;
        c->cur[c->gslot + g] = null_in;
        c->tline[pos] = line;
        if (!c->g_known[g])
        {
          c->g_known[g] = 1;
          c->g_line[g] = line;
          c->g_alias[g] = copy, c->g_palias[g] = into, c->g_tbase[g] = tb, c->g_toff[g] = to;
          c->g_taddr[g] = ta, c->g_tcall[g] = tc;
        }
        else
        {
          /* another definition: what they do not agree on is unknown */
          if (c->g_alias[g] != copy)
            c->g_alias[g] = -1;
          if (c->g_palias[g] != into)
            c->g_palias[g] = -1;
          if (c->g_tbase[g] != tb || c->g_toff[g] != to)
            c->g_tbase[g] = -1;
          if (c->g_taddr[g] != ta)
            c->g_taddr[g] = -1;
          if (c->g_tcall[g] != tc)
            c->g_tcall[g] = -1;
        }
      }
    }
    return;
  }
  if (c->vcall && TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR && TCCIR_DECODE_VREG_POSITION(vreg) < c->nvcall)
  {
    int vp = TCCIR_DECODE_VREG_POSITION(vreg), vc = -1;
    int32_t s1v = irop_is_none(src1) ? -1 : irop_get_vreg(src1);
    if (q->op == TCCIR_OP_FUNCCALLVAL)
      vc = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
    else if (is_copy && s1v >= 0 && TCCIR_DECODE_VREG_TYPE(s1v) == TCCIR_VREG_TYPE_TEMP && irop_is_vreg_value(src1))
      vc = lt_tcall(c, TCCIR_DECODE_VREG_POSITION(s1v));
    if (c->vdefs[vp] == 1)
      c->vcall[vp] = vc;
    /* assigned more than once: which call's result it holds on this path */
    if (c->vstat && c->vstat[vp] >= 0 && c->sbase >= 0)
    {
      int row = c->vstat[vp];
      uint8_t bits = LT_STAT_OTHER;
      for (int j = 0; j < LT_STAT_CALLS && vc >= 0; j++)
        if (c->stcalls[row * LT_STAT_CALLS + j] == vc)
          bits = 1u << j;
      c->cur[c->sbase + row] = bits;
    }
    /* `ok = p != 0`: linked to p's test, any other value breaks it */
    if (c->cl_var && c->cl_var[vp] >= 0 && c->clbase >= 0)
    {
      int row = c->cl_var[vp], pol;
      int32_t xv;
      c->cur[c->clbase + row] = lt_setif_test(ir, i, &xv, &pol) && lt_map(c, xv) == c->cl_x[row] && pol == c->cl_pol[row]
                                    ? 0
                                    : LT_N_NULL;
    }
  }
  if ((v = lt_map(c, vreg)) < 0)
    return;
  /* a pointer variable assigned: what a local said about its test is old */
  for (int row = 0; row < c->nclink && c->clbase >= 0; row++)
    if (c->cl_x[row] == v)
      c->cur[c->clbase + row] = LT_N_NULL;
  /* assigned again: a status tested from here on is not about this value */
  if (c->out_call[v] >= 0)
    c->out_call[v] = -1;

  /* given a value of its own: a takes(p) call's result says nothing of it
     any more (`if (q) p = nullptr;` -- a later test of q must not make the
     null moved again) */
  c->taken_by[v] = -1;
  /* takes(p): the variable holding the call's result decides for p */
  if (q->op == TCCIR_OP_FUNCCALLVAL)
  {
    int cid = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
    for (int p = 0; p < c->nvars + c->npaths; p++)
      if (c->take_call[p] == cid)
        c->taken_by[p] = v;
  }
  else if (is_copy && !irop_is_none(src1) && irop_is_vreg_value(src1))
  {
    int32_t s1v = irop_get_vreg(src1);
    int s1p = s1v >= 0 && TCCIR_DECODE_VREG_TYPE(s1v) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(s1v) : -1;
    int tc = s1p >= 0 ? lt_tcall(c, s1p) : -1;
    if (tc >= 0)
      for (int p = 0; p < c->nvars + c->npaths; p++)
        if (c->take_call[p] == tc)
          c->taken_by[p] = v;
  }
  else if (is_copy && copy >= 0 && copy < c->nvars && lt_silent(c, copy) && (ir->lt_vars[copy].kind & LTV_RESULT))
  {
    for (int p = 0; p < c->nvars + c->npaths; p++)
      if (c->taken_by[p] == copy)
        c->taken_by[p] = v;
  }

  /* a copy of a maybe member links v to it */
  if (v < c->nvars && c->link)
  {
    int pk = copy >= c->nvars ? copy : -1, pk2 = -1;
    /* ... or of a join whose arms moved members into it */
    int32_t s1v = is_copy && !irop_is_none(src1) && irop_is_vreg_value(src1) ? irop_get_vreg(src1) : -1;
    int s1p = s1v >= 0 && TCCIR_DECODE_VREG_TYPE(s1v) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(s1v) : -1;
    int jg = pk < 0 && s1p >= 0 && s1p < c->nalias && c->tglob && c->g_mp ? c->tglob[s1p] : -1;
    if (jg >= 0 && c->g_move[jg] && c->g_mp[2 * jg] >= 0)
    {
      pk = c->g_mp[2 * jg], pk2 = c->g_mp[2 * jg + 1];
      if (c->collect)
      {
        c->link2[v] = c->link2[v] == -1 || c->link2[v] == pk2 ? pk2 : -2;
        c->ljoin[v] = 1;
      }
    }
    if (c->collect && pk >= 0)
      c->link[v] = c->link[v] == -1 || c->link[v] == pk ? pk : -2;
    if (c->lslot[v] >= 0)
      c->cur[c->lslot[v]] = pk >= 0 && pk == c->link[v] && (pk2 < 0 || pk2 == c->link2[v]) ? 0 : LT_N_NULL;
  }

  /* assigned again: its maybe members are not the ones tested.  An inlined
     callee's parameter that may write through the argument forgets the
     argument's, as the call would. */
  lt_forget(c, v, 0);
  if (c->npaths)
  {
    /* an owned pointer given a call's result: a fresh allocation, its
       members garbage; given another owner's object (`m = move(n)`): what
       its members hold is that maker's (lt_forget marked v's paths) */
    int fresh = 0;
    if (v < c->nvars && lt_owned(c, v))
      fresh = 1;
    /* an element at a variable index (`e = &tab[n++]`): which one, and
       whether what it holds is live, is not followed (a[i]) */
    else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) &&
             !((!irop_is_none(src1) && irop_is_immediate(src1) && !src1.is_lval) ||
               (!irop_is_none(src2) && irop_is_immediate(src2) && !src2.is_lval)))
      fresh = 1;
    /* a pointer into a struct of this frame (`p = &l`): its members are
       l's, as l's paths say -- or, not followed there, not known to own */
    int ob = -1, ooff = 0;
    if (!fresh && v < c->nvars && !lt_owned(c, v) && !irop_is_none(src1) &&
        (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE || q->op == TCCIR_OP_LEA))
    {
      ob = lt_addr_base(c, src1, &ooff);
      if (ob == -1)
        ob = lt_obj_addr(c, q, src1, &ooff);
      if (!lt_frame_obj(c, ob))
        ob = -1;
    }
    for (int k = 0; k < c->npaths; k++)
    {
      uint8_t *pk = &c->cur[c->nvars + k];
      if (!c->pmark[k])
        continue;
      *pk = (*pk & ~LT_P_FRESH) | (fresh || ob != -1 ? LT_P_FRESH : 0);
      if (ob != -1 && c->pbase[k] == v && c->pidx[k] < 0)
        for (int j = 0; j < c->npaths; j++)
          if (c->pbase[j] == ob && c->pidx[j] < 0 && c->poff[j] == ooff + c->poff[k])
          {
            *pk = (*pk & ~(LT_OWNBITS | LT_NULLBITS | LT_P_FRESH)) | (c->cur[c->nvars + j] & (LT_OWNBITS | LT_NULLBITS));
            break;
          }
    }
  }
  {
    /* an inlined method's self: the handing over, as at a call */
    int itok = 0, ik = ir->lt_nb_iself ? lt_iself_of(ir, ir->lt_vars[v].vreg, &itok) : 0;
    if (ik && c->report && !c->arg_bound[v])
    {
      int self, t = lt_arg_target(c, src1, &self);
      IRLtCall fake;
      memset(&fake, 0, sizeof fake);
      fake.callee = itok;
      lt_members_handed(c, t, &fake, line);
    }
    if (ir->lt_vars[v].arg_index >= 0 && (ir->lt_vars[v].kind & LTV_MUT))
    {
      /* forgotten where the bindings end: the arguments after this one may
         read the members first (`check(e, e->current)`) */
      int self, t = lt_arg_target(c, src1, &self);
      if (c->ibound)
        lt_bind_pend(c, t, self | (ik == 3 ? 2 : 0), line);
      else
        lt_forget_call(c, t, self | (ik == 3 ? 2 : 0), line);
    }
  }

  /* an int handle: a constant (-1, ...) owns nothing; invalid when < 0 */
  if (lt_handle(c, v))
    null_in = is_copy ? lt_handle_null(c, src1) : null_in;
  /* yasc: a plain local given a read-only value holds one (vstore let it
     take it); given anything else, it does not */
  if (lt_ro_var(c, v))
  {
    int ro = c->rok && (c->rok[i] & LT_RO_LOCAL);
    if (!ro && q->op == TCCIR_OP_FUNCCALLVAL)
    {
      int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
      ro = call_id >= 0 && call_id < c->ncall_bsrc && c->call_ro[call_id] >= 0;
    }
    else if (!ro && (is_copy || q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB))
      ro = lt_ro_value(c, src1) >= 0 || (q->op == TCCIR_OP_ADD && lt_ro_value(c, src2) >= 0);
    c->cur[v] = (c->cur[v] & ~LT_RO) | (ro ? LT_RO : 0);
  }
  /* nullness: a maybe variable takes the value's; any other must not get null */
  if (lt_maybe(c, v))
    c->cur[v] = (c->cur[v] & ~LT_NULLBITS) | null_in;
  else if ((null_in & LT_N_NULL) && !lt_silent(c, v))
  {
    /* a plain local: the fix-it says maybe where it is declared */
    if (ir->lt_vars[v].implicit_view)
      lt_maybe_fixit(c, v);
    tcc_warning_c(warn_lifetime)("%i:%s is stored in '%s', which is not '?'", line, lt_null_what(null_in),
                                 lt_name(c, v));
  }
  else if ((null_in & LT_N_NULL) && c->report && ir->lt_vars[v].arg_report && !c->arg_bound[v])
    /* an inlined callee's parameter bound to its argument: the call's check */
    lt_null_arg(c, null_in, ir->lt_vars[v].arg_index, ir->lt_vars[v].arg_callee, line);
  if (c->report && ir->lt_vars[v].arg_index >= 0)
    c->arg_bound[v] = 1;

  if (!lt_owned(c, v))
  {
    /* a pointer that owns nothing: does it borrow from an owned variable now
       (a copy of it, or into what it owns: p + n) */
    int from = lt_borrow_from(c, q, src1, src2, is_copy, v);
    int bc = -1;
    if (q->op == TCCIR_OP_FUNCCALLVAL)
      bc = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
    else if (from < 0 && (is_copy || q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB))
      for (int k = 0; k < 1 + (q->op != TCCIR_OP_SUB && !is_copy) && bc < 0; k++)
      {
        IROperand o = k ? src2 : src1;
        if (!irop_is_none(o) && irop_is_vreg_value(o) && !o.is_lval && irop_get_vreg(o) >= 0 &&
            TCCIR_DECODE_VREG_TYPE(irop_get_vreg(o)) == TCCIR_VREG_TYPE_TEMP)
          bc = lt_tcall(c, TCCIR_DECODE_VREG_POSITION(irop_get_vreg(o)));
      }
    /* more owners than a row holds: said, not followed silently */
    if (c->report && c->vbcnt && v < c->nvars && (c->vbcnt[v] & ~LT_BOWN_VIA) > LT_MAX_BOWN && !lt_silent(c, v) &&
        !c->vbsaid[v] &&
        (from >= 0 || lt_src_glob(c, q, src1, src2, is_copy) >= 0 || lt_src_bvar(c, q, src1, src2, is_copy) >= 0 ||
         (bc >= 0 && bc < c->ncall_bsrc && c->call_bcnt && (c->call_bcnt[bc] & ~LT_BOWN_VIA))) &&
        (c->vbsaid[v] = 1))
      tcc_warning_c(warn_lifetime)("%i:'%s' may borrow from more than %d owners: the lifetime check does not follow it",
                                   line, lt_name(c, v), LT_MAX_BOWN);
    if (c->collect && from >= 0)
      c->borrow[v] = c->borrow[v] == -1 || c->borrow[v] == from ? from : -2;
    /* an inlined call's parameter bound to its argument (its first value) */
    if (c->collect && c->bind_owner && v < c->nvars && c->bind_owner[v] == -3 && ir->lt_vars[v].arg_index >= 0)
      c->bind_owner[v] = from;
    if (c->collect && c->vbcnt && v < c->nvars)
    {
      /* the owners it may borrow from: directly, or through a global temp */
      int sg = from < 0 ? lt_src_glob(c, q, src1, src2, is_copy) : -1;
      int sv = from < 0 && sg < 0 ? lt_src_bvar(c, q, src1, src2, is_copy) : -1;
      if (from >= 0)
        lt_bset_add(c->vbset + v * LT_MAX_BOWN, &c->vbcnt[v], from, 0);
      else if (sv >= 0 && sv != v)
      {
        /* a copy of a pointer borrowing from several owners: all of them
           (too many there: too many here) */
        int n = c->vbcnt[sv] & ~LT_BOWN_VIA;
        if (n > LT_MAX_BOWN)
          c->vbcnt[v] = (c->vbcnt[v] & LT_BOWN_VIA) | (LT_MAX_BOWN + 1);
        for (int j = 0; j < n && j < LT_MAX_BOWN; j++)
          lt_bset_add(c->vbset + v * LT_MAX_BOWN, &c->vbcnt[v], c->vbset[sv * LT_MAX_BOWN + j], 0);
        c->borrow[v] = -2;
      }
      else if (sg >= 0 && (c->gbcnt[sg] & ~LT_BOWN_VIA))
      {
        int n = c->gbcnt[sg] & ~LT_BOWN_VIA;
        if (n > LT_MAX_BOWN)
          c->vbcnt[v] = LT_BOWN_VIA | (LT_MAX_BOWN + 1);
        for (int j = 0; j < n && j < LT_MAX_BOWN; j++)
          lt_bset_add(c->vbset + v * LT_MAX_BOWN, &c->vbcnt[v], c->gbset[sg * LT_MAX_BOWN + j], 1);
      }
      else if (bc >= 0 && bc < c->ncall_bsrc && c->call_bcnt && (c->call_bcnt[bc] & ~LT_BOWN_VIA))
      {
        int n = c->call_bcnt[bc] & ~LT_BOWN_VIA;
        if (n > LT_MAX_BOWN)
          c->vbcnt[v] = (c->vbcnt[v] & LT_BOWN_VIA) | (LT_MAX_BOWN + 1);
        for (int j = 0; j < n && j < LT_MAX_BOWN; j++)
          lt_bset_add(c->vbset + v * LT_MAX_BOWN, &c->vbcnt[v], c->call_bset[bc * LT_MAX_BOWN + j], 0);
        if (n > 1)
          c->borrow[v] = -2;
      }
      else if (c->bind_owner && ir->lt_nb_pres)
      {
        for (int e = 0; e < ir->lt_nb_pres; e++)
        {
          const int32_t *r = &ir->lt_pres[(2 + YASC_BORROWS_MAX_PARAMS) * e];
          if (r[0] != v)
            continue;
          for (int j = 0; j < r[1]; j++)
          {
            int b = r[2 + j] >= 0 && r[2 + j] < c->nvars ? c->bind_owner[r[2 + j]] : -1;
            if (b >= 0)
              lt_bset_add(c->vbset + v * LT_MAX_BOWN, &c->vbcnt[v], b, 0);
          }
          if ((c->vbcnt[v] & ~LT_BOWN_VIA) > 1)
            c->borrow[v] = -2;
          break;
        }
      }
    }
    c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | (from >= 0 && c->borrow[v] == from ? LT_OWN : LT_UNINIT);
    if (c->vbrow && v < c->nvars && c->vbrow[v] >= 0)
    {
      int sr = from < 0 ? lt_src_brow(c, q, src1, src2, is_copy) : -1;
      lt_brow_set(c, c->vbrow[v], from, sr);
      if (from < 0 && sr < 0 && bc >= 0 && bc < c->ncall_bsrc && c->call_bcnt && (c->call_bcnt[bc] & ~LT_BOWN_VIA))
      {
        int r = c->vbrow[v], n = c->call_bcnt[bc] & ~LT_BOWN_VIA;
        uint8_t *e = c->cur + c->bbase + c->brow_at[r];
        for (int j = 0; j < c->brow_n[r]; j++)
        {
          int32_t oj = c->brow_own[r * LT_MAX_BOWN + j];
          for (int m = 0; m < n && m < LT_MAX_BOWN; m++)
            if (c->call_bset[bc * LT_MAX_BOWN + m] == oj)
            {
              e[j] = (e[j] & ~LT_OWNBITS) | LT_OWN;
              break;
            }
        }
      }
      else if (from < 0 && sr < 0 && c->bind_owner && ir->lt_nb_pres)
      {
        for (int pe = 0; pe < ir->lt_nb_pres; pe++)
        {
          const int32_t *pr = &ir->lt_pres[(2 + YASC_BORROWS_MAX_PARAMS) * pe];
          if (pr[0] != v)
            continue;
          int r = c->vbrow[v];
          uint8_t *e = c->cur + c->bbase + c->brow_at[r];
          for (int j = 0; j < c->brow_n[r]; j++)
          {
            int32_t oj = c->brow_own[r * LT_MAX_BOWN + j];
            for (int m = 0; m < pr[1]; m++)
            {
              int b = pr[2 + m] >= 0 && pr[2 + m] < c->nvars ? c->bind_owner[pr[2 + m]] : -1;
              if (b == oj)
              {
                e[j] = (e[j] & ~LT_OWNBITS) | LT_OWN;
                break;
              }
            }
          }
          break;
        }
      }
    }
    return;
  }
  lt_leak(c, v, line, "when it is assigned again");
  uint8_t nb = c->cur[v] & ~LT_OWNBITS;
  if (copy >= 0 && copy != v && lt_owned(c, copy))
  {
    /* owned = owned: the value moves */
    uint8_t from = c->cur[copy] & LT_OWNBITS;
    /* a member not followed yet holds what its struct owned: v owns it, as
       when moved out of a global (takes(v) and leaks need that) */
    if (copy >= c->nvars && (from & LT_UNINIT))
      from = (from & ~LT_UNINIT) | LT_OWN;
    c->cur[copy] = (c->cur[copy] & ~LT_OWNBITS) | LT_MOVED;
    c->move_line[copy] = line;
    c->move_drop[copy] = v < c->nvars && ir->lt_vars[v].arg_drop; /* an inlined drop_it(p) */
    lt_owner_gone(c, copy);
    c->cur[v] = nb | ((from & (LT_OWN | LT_NULL)) ? from & (LT_OWN | LT_NULL) : LT_UNINIT);
    /* an inlined `takes(p)` call whose result may be null: as for a call,
       p stays owned too until the result variable is checked or returned */
    if (v < c->nvars && copy < c->nvars && (from & (LT_OWN | LT_NULL)))
      for (int k = 0; k < ir->lt_nb_itakes; k++)
        if (ir->lt_itakes[2 * k] == v)
        {
          c->cur[copy] |= from & (LT_OWN | LT_NULL);
          c->taken_by[copy] = ir->lt_itakes[2 * k + 1];
          break;
        }
  }
  else if (null_in == LT_N_NULL || (lt_handle(c, v) && is_copy && irop_is_immediate(src1) && !src1.is_lval))
    c->cur[v] = nb | LT_NULL;
  else
    c->cur[v] = nb | LT_OWN;
}

/* Leaving the function in state c->cur: what still owns memory leaks, and an
   out parameter's target must have been written. */
static void lt_exit(LtCtx *c, int at_end, int line)
{
  for (int v = 0; v < c->nv; v++)
  {
    uint8_t w = c->cur[v] & LT_WBITS;
    if (c->ir->lt_vars[v].untracked)
      continue;
    lt_leak(c, v, line, at_end ? "at the end of the function" : "at return");
    if (lt_inout(c, v) && (w & LT_W_NO) && c->report && c->io)
      c->io[v] |= LT_IO_EXIT;
    if (c->ir->lt_vars[v].out_maybe)
    {
      if (c->report && c->io)
        c->io[v] |= ((w & LT_W_NO) ? LT_IO_EXIT : 0) | ((w & LT_W_YES) ? LT_IO_EXITW : 0);
    }
    else if (lt_out(c, v) && (w & LT_W_NO) && !lt_silent(c, v) && !(c->ctx_dropped && w != LT_W_NO))
      tcc_warning_c(warn_lifetime)("%i:'*%s' %s written when '%s' returns", line, lt_name(c, v),
                                   w == LT_W_NO ? "is not" : "may not be", funcname);
  }
  /* a `struct T * view` parameter's owned members (the method self rules):
     none may be left freed -- the caller's struct still owns them; `drop`:
     every one must be released (or null) */
  for (int k = 0; k < c->npaths && c->ir->lt_nb_selfp; k++)
  {
    int v = c->nvars + k, b = c->pbase[k], drop = -1;
    if (b < 0 || b >= c->nvars || !lt_owned(c, v) || lt_silent(c, v) ||
        lt_tagged_tok(c->ir->lt_vars[v].tok) || c->ir->lt_vars[b].no_leak)
      continue;
    for (int s = 0; s < c->ir->lt_nb_selfp; s++)
      if (c->ir->lt_selfp[2 * s] == c->ir->lt_vars[b].vreg)
        drop = c->ir->lt_selfp[2 * s + 1];
    if (drop < 0)
      continue;
    int ro = drop >> 1;
    drop &= 1;
    uint8_t st = c->cur[v] & LT_OWNBITS;
    char bn[128];
    pstrcpy(bn, sizeof bn, lt_name(c, b));
    /* a `?` drop parameter that is null on this path owns nothing */
    if (drop && lt_maybe(c, b) && (c->cur[b] & LT_NULLBITS) == LT_N_NULL)
      continue;
    /* moved out but null there (`n = move(q->next); if (!n) ...`): owns nothing */
    int null = lt_maybe(c, v) && (c->cur[v] & LT_NULLBITS) == LT_N_NULL;
    if (!drop && (st & LT_MOVED) && !null && ro)
    {
      /* through a read-only parameter: nothing can give it a new value */
      tcc_warning_c(warn_lifetime)("%i:'%s' %s %s when '%s' returns: '%s' still owns it, and its target is "
                                   "read-only -- say inout to give it a new value%s",
                                   line, lt_name(c, v), st == LT_MOVED ? "is" : "may be",
                                   c->move_drop[v] ? lt_freed(c, v) : "moved", funcname, bn,
                                   lt_maybe(c, v) ? " or null" : "");
      lt_note_move(c, v);
    }
    else if (!drop && (st & LT_MOVED) && !null)
    {
      tcc_warning_c(warn_lifetime)("%i:'%s' %s %s when '%s' returns: '%s' still owns it -- give it a new value%s",
                                   line, lt_name(c, v), st == LT_MOVED ? "is" : "may be",
                                   c->move_drop[v] ? lt_freed(c, v) : "moved", funcname, bn,
                                   lt_maybe(c, v) ? " or null" : "");
      lt_note_move(c, v);
    }
    else if (drop && (st & (LT_UNINIT | LT_OWN)) && !null)
      tcc_warning_c(warn_lifetime)("%i:'%s' %s %s when '%s' returns, which drops '%s'", line, lt_name(c, v),
                                   (st & (LT_MOVED | LT_NULL)) ? "may not be" : "is not", lt_freed(c, v), funcname, bn);
  }
  /* a global's owned pointer (or a global struct's owned member) left moved
     or freed: the global still holds it for the next function to use or
     free -- the self rule for the program's state */
  for (int k = 0; k < c->npaths; k++)
  {
    int v = c->nvars + k, b = c->pbase[k];
    uint8_t st = c->cur[v] & LT_OWNBITS;
    if (b > -2 || c->okind[-2 - b] != LT_OK_GLOBAL || !lt_owned(c, v) || lt_silent(c, v) ||
        lt_tagged_tok(c->ir->lt_vars[v].tok) || !(st & LT_MOVED) ||
        (lt_maybe(c, v) && (c->cur[v] & LT_NULLBITS) == LT_N_NULL))
      continue;
    tcc_warning_c(warn_lifetime)("%i:'%s' %s %s when '%s' returns: the global still holds it -- give it a new value%s",
                                 line, lt_name(c, v), st == LT_MOVED ? "is" : "may be",
                                 c->move_drop[v] ? lt_freed(c, v) : "moved", funcname,
                                 lt_maybe(c, v) ? " or null" : "");
    lt_note_move(c, v);
  }
}

static void lt_entry_state(LtCtx *c, uint8_t *in)
{
  /* a maybe member nothing has tested may be null; a global temp holds
     nothing yet */
  for (int v = c->nvars; v < c->nv; v++)
    in[v] = v >= c->gslot ? 0 : LT_UNINIT | LT_N_NULL | LT_N_SET;
  /* an `out` parameter's target is garbage: its members are written, not
     replaced.  An owned one is a whole object handed over: what its members
     hold is its maker's (`n->next = move(l->head)` pushes n) */
  for (int k = 0; k < c->npaths; k++)
  {
    int r = lt_path_root(c, c->nvars + k);
    if (r >= 0 && TCCIR_DECODE_VREG_TYPE(c->ir->lt_vars[r].vreg) == TCCIR_VREG_TYPE_PARAM &&
        (lt_out(c, r) || c->ir->lt_vars[r].out_maybe || lt_owned(c, r)))
      in[c->nvars + k] |= LT_P_FRESH;
  }
  for (int row = 0; row < c->nclink && c->clbase >= 0; row++)
    in[c->clbase + row] = LT_N_NULL;
  for (int v = 0; v < c->nvars; v++)
  {
    int param = TCCIR_DECODE_VREG_TYPE(c->ir->lt_vars[v].vreg) == TCCIR_VREG_TYPE_PARAM;
    in[v] = (param && lt_owned(c, v) ? LT_OWN : LT_UNINIT) |
            (param && lt_maybe(c, v) ? LT_N_NULL | LT_N_SET : LT_N_SET) |
            (param && (lt_out(c, v) || lt_inout(c, v)) ? LT_W_NO : 0);
  }
}

/* The tracked variable a test at instruction t (CMP / TEST_ZERO, operand a)
   tests: the one a reads, or the one the instruction before it (from `first`
   on) just stored a's temp in -- `if (!(p = f()))`, `while ((p = next()) !=
   0)` on a parameter or a member store compare the stored value, `p <-- T;
   CMP T,#0` -- or -1. */
static int lt_test_var(LtCtx *c, int first, int t, IROperand a, int *also)
{
  TCCIRState *ir = c->ir;
  int v = lt_read_var(c, a);
  int32_t av;
  *also = -1;
  if (t <= first || irop_is_none(a) || !irop_is_vreg_value(a) || a.is_lval || (av = irop_get_vreg(a)) < 0 ||
      TCCIR_DECODE_VREG_TYPE(av) != TCCIR_VREG_TYPE_TEMP)
    return v;
  IRQuadCompact *sq = &ir->compact_instructions[t - 1];
  if (sq->op != TCCIR_OP_STORE && sq->op != TCCIR_OP_ASSIGN)
    return v;
  IROperand d = tcc_ir_op_get_dest(ir, sq), s = tcc_ir_op_get_src1(ir, sq);
  int32_t dv;
  if (irop_is_none(d) || !irop_dest_defines_vreg(d) || (dv = irop_get_vreg(d)) < 0 ||
      (TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_VAR && TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_PARAM))
    return v;
  if (irop_is_none(s) || !irop_is_vreg_value(s) || s.is_lval || irop_get_vreg(s) != av)
    return v;
  int sv = lt_map(c, dv);
  if (v < 0)
    return sv;
  /* the temp read from one variable and stored in another: `if (!(s =
     f(s)))` with f inlined reads f's result variable, and s holds it too */
  if (sv >= 0 && sv != v)
    *also = sv;
  return v;
}

/* A signed compare against *K as `local < K'`: *K becomes K', *TAKEN what
   the jump taken says of it; 0 for any other condition (or K' past int32) */
static int lt_cond_lt(int cond, int64_t *k, int *taken)
{
  if (cond == TOK_LT || cond == TOK_GE)
  {
    *taken = cond == TOK_LT;
    return 1;
  }
  if ((cond == TOK_LE || cond == TOK_GT) && *k < INT32_MAX)
  {
    ++*k; /* i <= K is i < K + 1 */
    *taken = cond == TOK_LE;
    return 1;
  }
  return 0;
}

/* The predicate a block's last jump tests, its value on the taken edge in
   *taken_val; -1 none */
static int lt_pred_test(LtCtx *c, int last, int *taken_val)
{
  TCCIRState *ir = c->ir;
  IRQuadCompact *lq = &ir->compact_instructions[last], *tq;
  if (!c->npred || lq->op != TCCIR_OP_JUMPIF || last == 0)
    return -1;
  tq = &ir->compact_instructions[last - 1];
  if (tq->op != TCCIR_OP_TEST_ZERO && tq->op != TCCIR_OP_CMP)
    return -1;
  int cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, lq));
  IROperand a = tcc_ir_op_get_src1(ir, tq);
  int64_t k = 0, kl = 0; /* kl is read only when lt is set; gcc -O2 cannot tell */
  int kind = cond == TOK_LT || cond == TOK_GE, taken = 0, lt = 0;
  if (tq->op == TCCIR_OP_CMP)
  {
    IROperand b = tcc_ir_op_get_src2(ir, tq);
    if (!irop_is_immediate(b) || b.is_lval)
      return -1;
    k = irop_get_imm64_ex(ir, b);
    kl = k;
    lt = lt_cond_lt(cond, &kl, &taken); /* a loop bound (kind 2) */
  }
  if (cond != TOK_EQ && cond != TOK_NE && !kind && !lt)
    return -1;
  if (irop_is_none(a) || !irop_is_vreg_value(a) || lt_is_addr(a))
    return -1;
  int32_t vr = irop_get_vreg(a);
  for (int p = 0; p < c->npred; p++)
  {
    if (c->pr_vreg[p] != vr)
      continue;
    if (c->pr_kind[p] == 2 ? lt && c->pr_k[p] == kl : c->pr_k[p] == k && c->pr_kind[p] == kind)
    {
      *taken_val = c->pr_kind[p] == 2 ? taken : kind ? cond == TOK_LT : cond == TOK_EQ;
      return p;
    }
  }
  return -1;
}

/* What each edge out of block bb knows, and whether a context can take it:
   a test of a predicate the context knows goes one way only. */
static void lt_edges(LtCtx *c, IRBasicBlock *bb, int last)
{
  IRQuadCompact *lq = &c->ir->compact_instructions[last];
  int tv, p = lt_pred_test(c, last, &tv);
  int target = (int)tcc_ir_op_dest_imm(c->ir, lq);
  int taken_block = p >= 0 && target >= 0 && target < c->n ? c->cfg->instr_to_block[target] : -1;
  /* both edges into one block: nothing to tell apart */
  if (p >= 0 && bb->end_idx < c->n && target >= 0 && target < c->n &&
      c->cfg->instr_to_block[target] == c->cfg->instr_to_block[bb->end_idx])
    p = -1;
  for (int s = 0; s <= bb->num_succs; s++)
  {
    c->eknown[s] = c->pk, c->eval[s] = c->pv, c->efeas[s] = 1;
    if (p < 0)
      continue;
    int taken = s < bb->num_succs ? bb->succs[s] == taken_block : target >= c->n;
    uint32_t val = taken ? tv : !tv;
    if (((c->pk >> p) & 1) && ((c->pv >> p) & 1) != val)
      c->efeas[s] = 0;
    c->eknown[s] |= 1u << p;
    c->eval[s] = (c->eval[s] & ~(1u << p)) | (val << p);
  }
}

/* takes(p) in the callee, at `return r`: a null result leaves p to the caller
   -- it must still be there, and does not leak here; a valid one took it.
   The result of a takes(p) call returned as it is (`return realloc(move(p),
   n);`, or through the local holding it) hands p over either way: null, p is
   the caller's again, as ours says; valid, it took p.  A result that may be
   null otherwise must not have lost p on any path (a double free at the
   caller).  Collecting (take_mode 1) joins one context's verdict into
   take_exit / take_bad; reporting a return reached by several contexts
   (take_mode 2) uses what they found together, as their join forgets which
   null went with which state of p. */
/* takes(p, ok: 0) (OKST 1) / ok: >= 0 (2): is status VAL ok */
static int lt_status_ok(int okst, int64_t val)
{
  return okst == 1 ? (int32_t)val == 0 : (int32_t)val >= 0;
}

/* `return r` in a takes(p, ok: ...) function (instruction IDX): 1 ok, 0 a
   failure, -1 not known here -- a constant, or a local whose test on this
   path decided it (`if (r < 0) return r;`).  *FWD: the takes call whose
   status it is as it came (`return push(move(p));`, `r = push(...); return r;`) */
static int lt_status_class(LtCtx *c, IROperand rop, int idx, int *fwd)
{
  TCCIRState *ir = c->ir;
  int32_t vr = irop_is_none(rop) || !irop_is_vreg_value(rop) ? -1 : irop_get_vreg(rop);
  *fwd = -1;
  if (irop_is_immediate(rop) && !rop.is_lval)
    return lt_status_ok(c->ret_status, irop_get_imm64_ex(ir, rop));
  if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP)
  {
    int tc = lt_tcall(c, TCCIR_DECODE_VREG_POSITION(vr));
    if (tc >= 0 && tc < ir->lt_nb_calls && ir->lt_calls[tc].ret_status == c->ret_status)
      *fwd = tc;
    /* `return r;` reads r into a temp just before */
    IRQuadCompact *dq = idx > 0 ? &ir->compact_instructions[idx - 1] : NULL;
    IROperand dd = dq && (dq->op == TCCIR_OP_LOAD || dq->op == TCCIR_OP_ASSIGN) && irop_config[dq->op].has_dest
                       ? tcc_ir_op_get_dest(ir, dq)
                       : irop_make_none();
    if (!irop_is_none(dd) && irop_get_vreg(dd) == vr)
    {
      IROperand s1 = tcc_ir_op_get_src1(ir, dq);
      if (irop_is_immediate(s1) && !s1.is_lval)
        return lt_status_ok(c->ret_status, irop_get_imm64_ex(ir, s1));
      vr = irop_is_none(s1) || !irop_is_vreg_value(s1) || lt_is_addr(s1) ? -1 : irop_get_vreg(s1);
    }
    else
      vr = -1;
  }
  if (vr < 0 || (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR && TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_PARAM))
    return -1;
  if (*fwd < 0 && c->vcall && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR &&
      TCCIR_DECODE_VREG_POSITION(vr) < c->nvcall)
  {
    int tc = c->vcall[TCCIR_DECODE_VREG_POSITION(vr)];
    if (tc >= 0 && tc < ir->lt_nb_calls && ir->lt_calls[tc].ret_status == c->ret_status)
      *fwd = tc;
  }
  /* what this path's tests said of it */
  for (int p = 0; p < c->npred; p++)
  {
    if (c->pr_vreg[p] != vr || !((c->pk >> p) & 1))
      continue;
    int yes = (c->pv >> p) & 1;
    if (c->pr_kind[p] == 0 && yes)
      return lt_status_ok(c->ret_status, c->pr_k[p]);
    if (c->pr_kind[p] == 0 && !yes && c->pr_k[p] == 0 && c->ret_status == 1)
      return 0;
    if (c->pr_kind[p] == 1 && yes)
      return 0;
    if (c->pr_kind[p] == 1 && !yes && c->ret_status == 2)
      return 1;
  }
  return -1;
}

#define LT_TB_NULL 1  /* returns null with p gone */
#define LT_TB_MAYBE 2 /* may return null with p gone */
#define LT_TB_PART 4  /* ... gone on some paths only */
#define LT_TB_ERR 8   /* `!T`: returns an error with p gone */
#define LT_TB_FAIL 16 /* takes(p, ok: ...): returns a failure with p gone */
#define LT_TB_UNKNOWN 32 /* ... returns a status not known to be ok or a failure */
static void lt_takes_return(LtCtx *c, IROperand rop, int idx, int line, const char *funcname)
{
  if (!c->has_taken)
    return;
  if (c->take_mode != 2 && c->ret_err)
  {
    /* `!T`: the frontend says which returns are error exits (return
       error.X, return e, a failing try, the error arm of return eu) */
    int err = 0;
    for (int k = 0; k < c->ir->lt_nb_errrets && !err; k++)
      err = c->ir->lt_errrets[k] == idx;
    for (int v = 0; v < c->nvars && err; v++)
    {
      if (!(c->ir->lt_vars[v].kind & LTV_TAKEN))
        continue;
      uint8_t st = c->cur[v] & LT_OWNBITS;
      uint8_t bad = st & LT_MOVED ? LT_TB_ERR | (st != LT_MOVED ? LT_TB_PART : 0) : 0;
      if (c->take_mode == 1)
      {
        c->take_exit[v] |= LT_UNINIT;
        c->take_bad[v] |= bad;
        continue;
      }
      c->take_bad[v] = bad;
      c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | LT_UNINIT;
    }
    /* a normal exit: p must have gone (the usual leak at return) */
    for (int v = 0; v < c->nvars && !err; v++)
      if (c->ir->lt_vars[v].kind & LTV_TAKEN)
      {
        if (c->take_mode == 1)
          c->take_exit[v] |= c->cur[v] & LT_OWNBITS;
        else
          c->take_bad[v] = 0;
      }
    if (c->take_mode == 1)
      return;
  }
  else if (c->take_mode != 2 && c->ret_status)
  {
    int fwd, cls = lt_status_class(c, rop, idx, &fwd);
    for (int v = 0; v < c->nvars; v++)
    {
      if (!(c->ir->lt_vars[v].kind & LTV_TAKEN))
        continue;
      uint8_t st = c->cur[v] & LT_OWNBITS, bad = 0;
      if (fwd >= 0 && c->take_call[v] == fwd && (st & LT_OWN) && (st & LT_MOVED))
        st = LT_UNINIT; /* the status of the call that took it: handed over either way */
      else if (cls == 0)
      {
        bad = st & LT_MOVED ? LT_TB_FAIL | (st != LT_MOVED ? LT_TB_PART : 0) : 0;
        st = LT_UNINIT;
      }
      else if (cls < 0)
        bad = LT_TB_UNKNOWN, st = LT_UNINIT;
      if (c->take_mode == 1)
      {
        c->take_exit[v] |= st;
        c->take_bad[v] |= bad;
        continue;
      }
      c->take_bad[v] = bad;
      c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | st;
    }
    if (c->take_mode == 1)
      return;
  }
  else if (c->take_mode != 2)
  {
    int rs = lt_value_null(c, rop);
    int32_t rv = irop_is_none(rop) || !irop_is_vreg_value(rop) ? -1 : irop_get_vreg(rop);
    int rcall =
        rv >= 0 && TCCIR_DECODE_VREG_TYPE(rv) == TCCIR_VREG_TYPE_TEMP ? lt_tcall(c, TCCIR_DECODE_VREG_POSITION(rv)) : -1;
    int rvar = rcall < 0 ? lt_read_var(c, rop) : -1;
    for (int v = 0; v < c->nvars; v++)
    {
      if (!(c->ir->lt_vars[v].kind & LTV_TAKEN))
        continue;
      uint8_t st = c->cur[v] & LT_OWNBITS, bad = 0;
      if ((st & LT_MOVED) && (st & LT_OWN) && (rcall >= 0 || rvar >= 0) &&
          (rcall >= 0 ? c->take_call[v] == rcall : c->taken_by[v] == rvar && v != rvar))
        st = LT_UNINIT;
      else if ((rs & LT_N_NULL) && !(rs & LT_N_SET))
      {
        bad = st & LT_MOVED ? LT_TB_NULL : 0;
        st = LT_UNINIT;
      }
      else if ((rs & LT_N_NULL) && (st & LT_MOVED))
        bad = LT_TB_MAYBE;
      if (bad && (c->cur[v] & LT_OWNBITS) != LT_MOVED)
        bad |= LT_TB_PART;
      if (c->take_mode == 1)
      {
        c->take_exit[v] |= st;
        c->take_bad[v] |= bad;
        continue;
      }
      c->take_bad[v] = bad;
      c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | st;
    }
    if (c->take_mode == 1)
      return;
  }
  for (int v = 0; v < c->nvars; v++)
  {
    uint8_t bad = c->take_bad[v];
    if (!(c->ir->lt_vars[v].kind & LTV_TAKEN))
      continue;
    if (c->take_mode == 2)
      c->cur[v] = (c->cur[v] & ~LT_OWNBITS) | c->take_exit[v];
    if ((bad & LT_TB_UNKNOWN) && !lt_silent(c, v))
      tcc_warning_c(warn_lifetime)("%i:'%s' returns a status that may be ok or a failure here: takes(%s, ok: %s) "
                                   "cannot tell whether it took '%s' (return a constant, or a status tested first)",
                                   line, funcname, lt_name(c, v), c->ret_status == 1 ? "0" : ">= 0", lt_name(c, v));
    else if (bad && !lt_silent(c, v))
      tcc_warning_c(warn_lifetime)("%i:'%s' %s but '%s' %s %s: takes(%s) leaves it to the caller", line, funcname,
                                   bad & LT_TB_ERR    ? "returns an error"
                                   : bad & LT_TB_FAIL ? "returns a failure"
                                   : bad & LT_TB_NULL ? "returns null"
                                                      : "may return null",
                                   lt_name(c, v), bad & LT_TB_PART ? "may have been" : "was",
                                   c->move_drop[v] ? "freed" : "moved", lt_name(c, v));
  }
}

/* Walk block b from state `in`, and write what each successor receives in
   out[0..num_succs-1], and what leaves the function in out[num_succs]. */
static void lt_block(LtCtx *c, int b, const uint8_t *in, uint8_t *out)
{
  TCCIRState *ir = c->ir;
  IRBasicBlock *bb = &c->cfg->blocks[b];
  int last = bb->end_idx - 1;
  IRQuadCompact *lq = &ir->compact_instructions[last];

  memcpy(c->cur, in, c->nv);
  c->gen++;
  c->npend = 0;
  c->nbpend = 0;
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    if (c->nbpend && c->ibound[i])
      lt_bind_flush(c);
    lt_events_at(c, i);
    lt_instr(c, i);
  }
  lt_bind_flush(c); /* bindings that end the block */
  if (!out)
    out = c->scratch;
  for (int s = 0; s <= bb->num_succs; s++)
    memcpy(out + s * c->nv, c->cur, c->nv);
  lt_edges(c, bb, last);

  /* `if (p)` / `if (p == 0)`: the zero edge owns nothing */
  int target = (lq->op == TCCIR_OP_JUMP || lq->op == TCCIR_OP_JUMPIF) ? (int)tcc_ir_op_dest_imm(ir, lq) : -1;
  int zero_v = -1, zero_taken = 0;
  /* the variable lt_test_var found and the one the tested temp was also
     stored in: both hold the value tested */
  int tested_v = -1, zero_also = -1;
  if (lq->op == TCCIR_OP_JUMPIF && last > bb->start_idx)
  {
    IRQuadCompact *tq = &ir->compact_instructions[last - 1];
    int cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, lq));
    IROperand a1 =
        tq->op == TCCIR_OP_TEST_ZERO || tq->op == TCCIR_OP_CMP ? tcc_ir_op_get_src1(ir, tq) : irop_make_none();
    int handle_test = 0;
    if (tq->op == TCCIR_OP_TEST_ZERO)
    {
      zero_v = tested_v = lt_test_var(c, bb->start_idx, last - 1, a1, &zero_also);
      if (zero_v >= 0 && lt_handle(c, zero_v))
        zero_v = -1; /* fd 0 is a valid handle */
    }
    else if (tq->op == TCCIR_OP_CMP)
    {
      IROperand b2 = tcc_ir_op_get_src2(ir, tq);
      int hv = tested_v = lt_test_var(c, bb->start_idx, last - 1, a1, &zero_also);
      /* ... or a handle member tested in place: `if (c->fd >= 0)` */
      if (hv < 0 && irop_is_immediate(b2))
      {
        int pv = lt_deref_path(c, a1);
        if (pv >= 0 && lt_handle(c, pv))
          hv = pv;
      }
      if (hv >= 0 && lt_handle(c, hv) && irop_is_immediate(b2))
      {
        /* fd < 0, fd >= 0, fd == -1, fd != -1, fd <= -1, fd > -1: which edge
           holds an invalid handle (as the zero edge of a pointer) */
        int64_t k = irop_get_imm64_ex(ir, b2);
        int inv = -1; /* 1: the taken edge is invalid, 0: valid */
        if ((k == 0 && cond == TOK_LT) || (k == -1 && (cond == TOK_EQ || cond == TOK_LE)))
          inv = 1;
        else if ((k == 0 && cond == TOK_GE) || (k == -1 && (cond == TOK_NE || cond == TOK_GT)))
          inv = 0;
        if (inv >= 0)
          zero_v = hv, handle_test = 1, zero_taken = inv;
        a1 = irop_make_none();
      }
      else if (irop_is_immediate(b2) && irop_get_imm64_ex(ir, b2) == 0 && !(hv >= 0 && lt_handle(c, hv)))
        zero_v = hv;
      else
        a1 = irop_make_none();
    }
    else
      a1 = irop_make_none();
    /* a maybe member tested in place: `if (q->next)` */
    if (zero_v < 0 && (tq->op == TCCIR_OP_TEST_ZERO || tq->op == TCCIR_OP_CMP))
      zero_v = lt_deref_path(c, a1);
    if (!handle_test && cond != TOK_EQ && cond != TOK_NE)
      zero_v = -1;
    if (!handle_test)
      zero_taken = cond == TOK_EQ;
    /* `if (ok)`, ok holding p's null test: a test of p */
    if (zero_v < 0 && c->nclink && c->clbase >= 0 && (cond == TOK_EQ || cond == TOK_NE) &&
        (tq->op == TCCIR_OP_TEST_ZERO ||
         (tq->op == TCCIR_OP_CMP && irop_is_immediate(tcc_ir_op_get_src2(ir, tq)) &&
          irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, tq)) == 0)))
    {
      IROperand t1 = tcc_ir_op_get_src1(ir, tq);
      int32_t tv = irop_is_none(t1) || !irop_is_vreg_value(t1) ? -1 : irop_get_vreg(t1);
      int tp = tv >= 0 && TCCIR_DECODE_VREG_TYPE(tv) == TCCIR_VREG_TYPE_VAR ? TCCIR_DECODE_VREG_POSITION(tv) : -1;
      int row = tp >= 0 && tp < c->nvcall ? c->cl_var[tp] : -1;
      if (row >= 0 && c->cur[c->clbase + row] == 0)
      {
        zero_v = c->cl_x[row];
        zero_taken = c->cl_pol[row] ? cond == TOK_EQ : cond == TOK_NE;
      }
    }
    /* both edges into one block: nothing to tell apart */
    if (target >= 0 && target < c->n && bb->end_idx < c->n &&
        c->cfg->instr_to_block[target] == c->cfg->instr_to_block[bb->end_idx])
      zero_v = -1;
  }
  if (zero_v < 0 || zero_v != tested_v)
    zero_also = -1;
  for (int zi = 0; zi < 2; zi++)
  {
    int zv = zi ? zero_also : zero_v;
    if (zv < 0)
      continue;
    int taken_block = target >= 0 && target < c->n ? c->cfg->instr_to_block[target] : -1;
    /* out[num_succs]: the edge out of the function, when the jump leaves it */
    for (int s = 0; s <= bb->num_succs; s++)
    {
      int taken = s < bb->num_succs ? bb->succs[s] == taken_block : target >= c->n;
      uint8_t *st = &out[s * c->nv + zv];
      uint8_t own = *st & LT_OWNBITS;
      uint8_t w = *st & LT_WBITS;
      if (!lt_handle(c, zv) && lt_maybe(c, zv) &&
          (*st & LT_NULLBITS) == (taken == zero_taken ? LT_N_SET : LT_N_NULL))
        c->efeas[s] = 0;
      if (taken == zero_taken)
      {
        /* (a member not followed yet: null, it owns nothing either) */
        uint8_t held = LT_OWN | (zv >= c->nvars ? LT_UNINIT : 0);
        own = (own & held) ? (own & ~held) | LT_NULL : own;
        /* a null out parameter has nothing to write */
        *st = own | LT_N_NULL | (w ? LT_W_YES : 0);
      }
      else
      {
        if ((own & LT_NULL) && own != LT_NULL)
          own &= ~LT_NULL;
        *st = own | LT_N_SET | w;
      }
      /* takes(p): the result null, p is still the caller's; valid, it moved */
      for (int p = 0; p < c->nvars + c->npaths; p++)
        if (c->taken_by[p] == zv && p != zv)
        {
          uint8_t *ps = &out[s * c->nv + p];
          if (taken == zero_taken)
            *ps = (*ps & (LT_OWN | LT_NULL)) ? (*ps & ~LT_OWNBITS) | (*ps & (LT_OWN | LT_NULL)) : *ps;
          else
            *ps = (*ps & LT_OWNBITS) ? (*ps & ~LT_OWNBITS) | LT_MOVED : *ps;
        }
    }
  }

  /* the variable linked to the path tested, or the path of the variable
     tested: refined the same way while they hold the same value */
  if (zero_v >= 0 && c->nlink && !lt_handle(c, zero_v))
  {
    int taken_block = target >= 0 && target < c->n ? c->cfg->instr_to_block[target] : -1;
    for (int v = 0; v < c->nvars; v++)
    {
      int partner[2] = {-1, -1};
      if (c->lslot[v] < 0 || (c->cur[c->lslot[v]] & LT_N_NULL))
        continue;
      if (v == zero_v)
        partner[0] = c->link[v], partner[1] = c->ljoin[v] ? c->link2[v] : -1;
      else if (c->link[v] == zero_v || (c->ljoin[v] && c->link2[v] == zero_v))
        partner[0] = v;
      for (int pi = 0; pi < 2; pi++)
        for (int s = 0; partner[pi] >= 0 && s <= bb->num_succs; s++)
        {
          int taken = s < bb->num_succs ? bb->succs[s] == taken_block : target >= c->n;
          uint8_t *st = &out[s * c->nv + partner[pi]];
          /* a join's arm (`o = c ? move(p->a) : move(q->b)`): the member
             moved on the way here held o's value -- null, it owned nothing.
             The other arm's member kept its own (its state stays). */
          if (v == zero_v && c->ljoin[v])
          {
            if ((*st & LT_MOVED) && taken == zero_taken)
              *st = (*st & ~LT_MOVED) | LT_NULL;
            continue;
          }
          if ((*st & LT_NULLBITS) == (taken == zero_taken ? LT_N_SET : LT_N_NULL))
            c->efeas[s] = 0;
          *st = (*st & ~LT_NULLBITS) | (taken == zero_taken ? LT_N_NULL : LT_N_SET);
        }
    }
  }

  /* an out parameter's status tested: `if (posix_memalign(&p, ...)) return;` */
  if (lq->op == TCCIR_OP_JUMPIF && last > bb->start_idx && c->out_call)
  {
    IRQuadCompact *tq = &ir->compact_instructions[last - 1];
    int cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, lq));
    IROperand a1 = tq->op == TCCIR_OP_TEST_ZERO || tq->op == TCCIR_OP_CMP ? tcc_ir_op_get_src1(ir, tq) : irop_make_none();
    int32_t av = irop_is_none(a1) ? -1 : irop_get_vreg(a1);
    int ap = av >= 0 && TCCIR_DECODE_VREG_TYPE(av) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(av) : -1;
    int64_t k0 = tq->op == TCCIR_OP_CMP && irop_is_immediate(tcc_ir_op_get_src2(ir, tq))
                     ? irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, tq))
                     : (tq->op == TCCIR_OP_TEST_ZERO ? 0 : 1);
    int fail_taken = -1;
    if (k0 == 0 && (cond == TOK_NE || cond == TOK_LT))
      fail_taken = 1;
    else if (k0 == 0 && (cond == TOK_EQ || cond == TOK_GE))
      fail_taken = 0;
    int tc = ap >= 0 ? lt_tcall(c, ap) : -1;
    /* ... or through a local holding the status: `int r = ...; if (r)` */
    if (tc < 0 && av >= 0 && c->vcall && TCCIR_DECODE_VREG_TYPE(av) == TCCIR_VREG_TYPE_VAR &&
        TCCIR_DECODE_VREG_POSITION(av) < c->nvcall)
      tc = c->vcall[TCCIR_DECODE_VREG_POSITION(av)];
    /* ... assigned more than once: the calls whose result it may hold here
       (on each path the one that wrote; nothing else) */
    int tcs[LT_STAT_CALLS], ntc = 0;
    if (tc >= 0)
      tcs[ntc++] = tc;
    else if (av >= 0 && c->vstat && c->sbase >= 0 && TCCIR_DECODE_VREG_TYPE(av) == TCCIR_VREG_TYPE_VAR &&
             TCCIR_DECODE_VREG_POSITION(av) < c->nvcall && c->vstat[TCCIR_DECODE_VREG_POSITION(av)] >= 0)
    {
      int row = c->vstat[TCCIR_DECODE_VREG_POSITION(av)];
      uint8_t bits = c->cur[c->sbase + row];
      for (int j = 0; j < LT_STAT_CALLS && !(bits & LT_STAT_OTHER); j++)
        if (bits & (1u << j))
          tcs[ntc++] = c->stcalls[row * LT_STAT_CALLS + j];
    }
    if (ntc && fail_taken >= 0)
    {
      int taken_block = target >= 0 && target < c->n ? c->cfg->instr_to_block[target] : -1;
      for (int v = 0; v < c->nvars; v++)
      {
        int hit = 0;
        for (int k = 0; k < ntc; k++)
          hit |= c->out_call[v] == tcs[k];
        if (hit)
          for (int s = 0; s <= bb->num_succs; s++)
          {
            int taken = s < bb->num_succs ? bb->succs[s] == taken_block : target >= c->n;
            uint8_t *st = &out[s * c->nv + v];
            if (!(*st & (LT_OWN | LT_NULL)))
              continue;
            *st = (*st & ~LT_OWNBITS) | (taken == fail_taken ? LT_NULL : LT_OWN);
          }
      }
    }
    /* `!T` takes(p): a call's error word tested (try, catch) -- an error,
       p is the caller's again; none, the call took it */
    int ec = ap >= 0 ? lt_terr(c, ap) : -1;
    if (ec >= 0 && fail_taken >= 0)
    {
      int taken_block = target >= 0 && target < c->n ? c->cfg->instr_to_block[target] : -1;
      for (int v = 0; v < c->nvars + c->npaths; v++)
        if (c->take_call[v] == ec)
          for (int s = 0; s <= bb->num_succs; s++)
          {
            int taken = s < bb->num_succs ? bb->succs[s] == taken_block : target >= c->n;
            uint8_t *st = &out[s * c->nv + v];
            if (!(*st & (LT_OWN | LT_NULL)) || !(*st & LT_MOVED))
              continue;
            *st = (*st & ~LT_OWNBITS) | (taken == fail_taken ? *st & (LT_OWN | LT_NULL) : LT_MOVED);
          }
    }
    /* takes(p, ok: 0 | >= 0): the status tested -- ok, the call took p; a
       failure, p is the caller's again; a test that does not tell (`r != 0`
       for ok: >= 0) leaves that edge as it was */
    int simm = tq->op == TCCIR_OP_TEST_ZERO ||
               (tq->op == TCCIR_OP_CMP && irop_is_immediate(tcc_ir_op_get_src2(ir, tq)) &&
                !tcc_ir_op_get_src2(ir, tq).is_lval);
    for (int k = 0; k < ntc && simm; k++)
    {
      int okst = tcs[k] >= 0 && tcs[k] < ir->lt_nb_calls ? ir->lt_calls[tcs[k]].ret_status : 0;
      int on_taken = -1, on_fall = -1;
      if (!okst)
        continue;
      if (cond == TOK_EQ)
        on_taken = lt_status_ok(okst, k0), on_fall = k0 == 0 && okst == 1 ? 0 : -1;
      else if (cond == TOK_NE)
        on_fall = lt_status_ok(okst, k0), on_taken = k0 == 0 && okst == 1 ? 0 : -1;
      else if (k0 == 0 && cond == TOK_LT)
        on_taken = 0, on_fall = okst == 2 ? 1 : -1;
      else if (k0 == 0 && cond == TOK_GE)
        on_fall = 0, on_taken = okst == 2 ? 1 : -1;
      int taken_block = target >= 0 && target < c->n ? c->cfg->instr_to_block[target] : -1;
      for (int v = 0; v < c->nvars + c->npaths; v++)
        if (c->take_call[v] == tcs[k])
          for (int s = 0; s <= bb->num_succs; s++)
          {
            int taken = s < bb->num_succs ? bb->succs[s] == taken_block : target >= c->n;
            int ok = taken ? on_taken : on_fall;
            uint8_t *st = &out[s * c->nv + v];
            if (ok < 0 || !(*st & (LT_OWN | LT_NULL)) || !(*st & LT_MOVED))
              continue;
            *st = (*st & ~LT_OWNBITS) | (ok ? LT_MOVED : *st & (LT_OWN | LT_NULL));
          }
    }
  }

  /* `out T p[n]`, n tested against 0: where it is 0, p has no element to
     write */
  if (lq->op == TCCIR_OP_JUMPIF && last > bb->start_idx)
  {
    IRQuadCompact *zq = &ir->compact_instructions[last - 1];
    int cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, lq));
    int zero = zq->op == TCCIR_OP_TEST_ZERO;
    if (zq->op == TCCIR_OP_CMP)
    {
      IROperand k = tcc_ir_op_get_src2(ir, zq);
      zero = irop_is_immediate(k) && !k.is_lval && !irop_get_imm64_ex(ir, k);
    }
    if (zero && (cond == TOK_EQ || cond == TOK_NE))
    {
      IROperand a = tcc_ir_op_get_src1(ir, zq);
      int32_t zvr = irop_is_none(a) || !irop_is_vreg_value(a) || lt_is_addr(a) ? 0 : irop_get_vreg(a);
      int target = (int)tcc_ir_op_dest_imm(ir, lq);
      int taken_block = target >= 0 && target < c->n ? c->cfg->instr_to_block[target] : -1;
      for (int v = 0; zvr > 0 && v < c->nvars; v++)
      {
        /* not a ?out one: what its returns write is -Wparam-access's */
        if (ir->lt_vars[v].out_len != zvr || !lt_out(c, v) || ir->lt_vars[v].out_maybe)
          continue;
        for (int s = 0; s <= bb->num_succs; s++)
        {
          int taken = s < bb->num_succs ? bb->succs[s] == taken_block : target >= c->n;
          uint8_t *st = &out[s * c->nv + v];
          if (taken == (cond == TOK_EQ) && (*st & LT_WBITS))
            *st = (*st & ~LT_WBITS) | LT_W_YES;
        }
      }
    }
  }

  /* Leaving the function.  A return checks what still owns memory; falling
     off the end, or a jump past the last instruction that is no return (the
     join of an if at the end), first ends the outermost scopes. */
  int exit_kind = 0; /* 1 return, 2 end of the function */
  int exit_state = 0, exit_line = lq->line_num;
  if (lq->op == TCCIR_OP_RETURNVALUE || lq->op == TCCIR_OP_RETURNVOID)
    exit_kind = 1;
  else if (lq->op == TCCIR_OP_JUMP && target >= c->n)
  {
    exit_kind = 2;
    for (int k = c->ev_first[last]; k < c->ev_first[last + 1]; k++)
      if (c->ev[k].var == LT_EV_RETURN)
        exit_kind = 1, exit_line = c->ev[k].line;
  }
  else if (lq->op == TCCIR_OP_JUMPIF && target >= c->n)
    exit_kind = 2, exit_state = bb->num_succs;
  else if (bb->end_idx == c->n && !lt_ends_flow(ir, lq))
    exit_kind = 2, exit_state = bb->num_succs;
  /* a context that cannot leave there; a joined block's report uses the
     state of the contexts that can */
  if (exit_kind && (!c->efeas[exit_state] || c->exit_mode == 3 ||
                    (exit_state == bb->num_succs && exit_kind == 2 && c->exit_mode == 2)))
    exit_kind = 0;
  if (exit_kind && exit_state == bb->num_succs && exit_kind == 2 && c->exit_mode == 1)
    memcpy(out + exit_state * c->nv, c->exit_join, c->nv);
  if (exit_kind)
  {
    uint8_t *save = c->cur;
    c->cur = out + exit_state * c->nv;
    if (exit_kind == 2)
      lt_events_at(c, c->n);
    if (lq->op == TCCIR_OP_RETURNVALUE)
      lt_takes_return(c, tcc_ir_op_get_src1(ir, lq), last, exit_line, funcname);
    lt_exit(c, exit_kind == 2, exit_kind == 2 ? c->end_line : exit_line);
    c->cur = save;
  }
}

/* a walk over the blocks starts: global temps are joined over its definitions */
static void lt_walk_begin(LtCtx *c)
{
  if (c->nglob)
    memset(c->g_known, 0, c->nglob);
}

static void lt_sort_events(IRLtEvent *ev, int n)
{
  for (int i = 1; i < n; i++)
  {
    IRLtEvent e = ev[i];
    int j = i;
    for (; j > 0 && ev[j - 1].idx > e.idx; j--)
      ev[j] = ev[j - 1];
    ev[j] = e;
  }
}

#define LT_MAX_CTX 8
#define LT_CTX_BUDGET (1u << 20)
#define LT_CTX_ITERS 24
#define LT_CTX_TOTAL 16384 /* contexts in a function, at most */

/* Merge a context (known k, values v, state st) into a block's contexts:
   the one knowing the same, a new one, or -- when there are `max` -- the
   one sharing most known values, keeping only what both know.  1 when the
   block's states changed. */
static int lt_ctx_merge(uint8_t *bs, uint32_t *bk, uint32_t *bv, uint8_t *bn, int max, int nv, uint32_t k, uint32_t v,
                        const uint8_t *st)
{
  int m, best = 0, bestn = -1, changed = 0;
  v &= k;
  for (m = 0; m < *bn; m++)
    if (bk[m] == k && bv[m] == v)
      break;
  if (m == *bn && *bn < max)
  {
    memcpy(bs + (size_t)m * nv, st, nv);
    bk[m] = k, bv[m] = v;
    (*bn)++;
    return 1;
  }
  if (m == *bn)
  {
    for (int j = 0; j < *bn; j++)
    {
      int n = __builtin_popcount(k & bk[j] & ~(v ^ bv[j]));
      if (n > bestn)
        bestn = n, best = j;
    }
    m = best;
    uint32_t nk = k & bk[m] & ~(v ^ bv[m]);
    if (nk != bk[m])
      bk[m] = nk, bv[m] &= nk, changed = 1;
  }
  uint8_t *d = bs + (size_t)m * nv;
  for (int i = 0; i < nv; i++)
    if ((d[i] | st[i]) != d[i])
      d[i] |= st[i], changed = 1;
  /* a context that now knows what another does: one */
  for (int j = 0; j < *bn; j++)
    if (j != m && bk[j] == bk[m] && bv[j] == bv[m])
    {
      for (int i = 0; i < nv; i++)
        d[i] |= bs[(size_t)j * nv + i];
      int last = --(*bn);
      if (j != last)
      {
        memcpy(bs + (size_t)j * nv, bs + (size_t)last * nv, nv);
        bk[j] = bk[last], bv[j] = bv[last];
        if (m == last)
          m = j, d = bs + (size_t)m * nv;
      }
      j = -1; /* again from the start */
      changed = 1;
    }
  return changed;
}

/* a block's contexts joined into one that knows what they all agree on */
static int lt_ctx_collapse(uint8_t *bs, uint32_t *bk, uint32_t *bv, uint8_t *bn, int nv)
{
  if (*bn <= 1)
    return 0;
  for (int m = 1; m < *bn; m++)
  {
    for (int i = 0; i < nv; i++)
      bs[i] |= bs[(size_t)m * nv + i];
    bk[0] &= bk[m] & ~(bv[m] ^ bv[0]);
    bv[0] &= bk[0];
  }
  *bn = 1;
  return 1;
}

/* the block's edge out[num_succs] leaves the function past its last
   instruction (a jump there, or falling off the end) */
static int lt_leaves_past_end(LtCtx *c, IRBasicBlock *bb)
{
  IRQuadCompact *lq = &c->ir->compact_instructions[bb->end_idx - 1];
  if (lq->op == TCCIR_OP_JUMPIF && (int)tcc_ir_op_dest_imm(c->ir, lq) >= c->n)
    return 1;
  return bb->end_idx == c->n && !lt_ends_flow(c->ir, lq);
}

/* Path conditions: the locals and parameters (address not taken) tested
   against a constant more than once, or tested and assigned a constant --
   not in an inlined body, whose tests are its own -- become predicates. */
static void lt_find_preds(LtCtx *c)
{
  TCCIRState *ir = c->ir;
  int32_t cvr[64];
  int64_t cvk[64];
  uint8_t ntest[64], nconst[64], cvkind[64];
  int nc = 0, loop_preds = 0;
  /* loop bounds only where they decide something: an out parameter's target
     written in a loop that runs at least once */
  for (int v = 0; v < c->nvars && !loop_preds; v++)
    loop_preds = lt_out(c, v) && !ir->lt_vars[v].out_maybe;
  for (int i = 1; i < c->n; i++)
  {
    IRQuadCompact *lq = &ir->compact_instructions[i], *tq = &ir->compact_instructions[i - 1];
    if (lq->op != TCCIR_OP_JUMPIF || (tq->op != TCCIR_OP_TEST_ZERO && tq->op != TCCIR_OP_CMP) || (c->inl && c->inl[i]))
      continue;
    int cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, lq));
    IROperand a = tcc_ir_op_get_src1(ir, tq);
    int64_t k = 0;
    int32_t vr;
    int kind = 0, taken;
    /* a status's sign, in a takes(p, ok: ...) function: `if (r < 0)`; a
       loop's bound, where an out parameter's target must be written:
       `for (i = 0; i < 8; i++)` */
    if (cond != TOK_EQ && cond != TOK_NE)
    {
      if (c->ret_status && (cond == TOK_LT || cond == TOK_GE))
        kind = 1;
      else if (loop_preds && tq->op == TCCIR_OP_CMP && lt_cond_lt(cond, &k, &taken))
        kind = 2;
      else
        continue;
    }
    if (tq->op == TCCIR_OP_CMP)
    {
      IROperand b = tcc_ir_op_get_src2(ir, tq);
      if (!irop_is_immediate(b) || b.is_lval)
        continue;
      k = irop_get_imm64_ex(ir, b);
    }
    if (kind == 1 && k)
    {
      if (!loop_preds || tq->op != TCCIR_OP_CMP)
        continue;
      kind = 2;
    }
    if (kind == 2 && !lt_cond_lt(cond, &k, &taken))
      continue;
    if (irop_is_none(a) || !irop_is_vreg_value(a) || lt_is_addr(a) || (vr = irop_get_vreg(a)) < 0 ||
        (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR && TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_PARAM) ||
        irop_get_btype(a) == IROP_BTYPE_FLOAT32 || irop_get_btype(a) == IROP_BTYPE_FLOAT64 ||
        irop_get_btype(a) == IROP_BTYPE_STRUCT || lt_vreg_addrtaken(ir, vr))
      continue;
    int j;
    for (j = 0; j < nc; j++)
      if (cvr[j] == vr && cvk[j] == k && cvkind[j] == kind)
        break;
    if (j == nc)
    {
      if (nc == 64)
        continue;
      cvr[nc] = vr, cvk[nc] = k, cvkind[nc] = kind, ntest[nc] = nconst[nc] = 0, nc++;
    }
    if (ntest[j] < 2)
      ntest[j]++;
  }
  /* takes(p): a local returned is tested by the caller (null: p is its own
     again), so `if (q) free(p); return q;` keeps q's test apart */
  for (int v = 0; v < c->nvars && !c->has_taken; v++)
    c->has_taken = (ir->lt_vars[v].kind & LTV_TAKEN) != 0;
  for (int i = 0; i < c->n && c->has_taken; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_RETURNVALUE || (c->inl && c->inl[i]))
      continue;
    IROperand a = tcc_ir_op_get_src1(ir, q);
    int32_t vr = irop_is_none(a) || !irop_is_vreg_value(a) ? -1 : irop_get_vreg(a);
    /* `return q;` reads q into a temp just before */
    if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && i > 0)
    {
      IRQuadCompact *dq = &ir->compact_instructions[i - 1];
      IROperand dd = (dq->op == TCCIR_OP_LOAD || dq->op == TCCIR_OP_ASSIGN) && irop_config[dq->op].has_dest
                         ? tcc_ir_op_get_dest(ir, dq)
                         : irop_make_none();
      if (!irop_is_none(dd) && irop_get_vreg(dd) == vr)
        a = tcc_ir_op_get_src1(ir, dq), vr = irop_is_none(a) || !irop_is_vreg_value(a) ? -1 : irop_get_vreg(a);
    }
    if (vr < 0 || lt_is_addr(a) || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR || lt_vreg_addrtaken(ir, vr))
      continue;
    int j;
    for (j = 0; j < nc; j++)
      if (cvr[j] == vr && cvk[j] == 0 && cvkind[j] == 0)
        break;
    if (j == nc)
    {
      if (nc == 64)
        continue;
      cvr[nc] = vr, cvk[nc] = 0, cvkind[nc] = 0, ntest[nc] = nconst[nc] = 0, nc++;
    }
    /* ... and so is every other test of it (`if (r < 0) return r;`) */
    for (int k2 = 0; k2 < nc; k2++)
      if (cvr[k2] == vr && ntest[k2] < 2)
        ntest[k2]++;
  }
  if (!nc)
    return;
  for (int i = 0; i < c->n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cf = &irop_config[q->op];
    if ((q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_STORE) || !cf->has_dest || !cf->has_src1)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q), s1 = tcc_ir_op_get_src1(ir, q);
    if (irop_is_none(d) || !irop_dest_defines_vreg(d) || !irop_is_immediate(s1) || s1.is_lval)
      continue;
    for (int j = 0; j < nc; j++)
      if (cvr[j] == irop_get_vreg(d))
        nconst[j] = 1;
  }
  for (int j = 0; j < nc && c->npred < 32; j++)
    if ((ntest[j] >= 2 || nconst[j]) && (cvkind[j] != 2 || nconst[j]))
    {
      c->pr_vreg[c->npred] = cvr[j];
      c->pr_k[c->npred] = cvk[j];
      c->pr_kind[c->npred] = cvkind[j];
      c->npred++;
    }
}

/* -Wparam-access: FUNC hands back a pointer the caller may write through
   that may point into what parameter TOK points at (`char *f(inout char *s)
   { return strchr(s, c); }`) -- inout then says what the caller may do */
static int lt_result_writes_through(Sym *func, int tok)
{
  CType *rt = func && func->type.ref ? &func->type.ref->type : NULL;
  int rq, k = 0;
  if (!rt || (rt->t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !rt->ref || (rt->ref->type.t & VT_CONSTANT))
    return 0;
  rq = type_yasc(rt);
  if (rq & YASC_OWNED)
    return 0;
  if (!(rq & YASC_VIEW) || (rq & YASC_UNCHECKED))
    return 1;
  for (Sym *pa = sym_first(func->type.ref); pa; pa = pa->next, k++)
    if ((pa->v & ~SYM_FIELD) == tok)
      return k >= YASC_BORROWS_MAX_PARAMS || ((type_borrows(rt) >> k) & 1);
  return 1;
}

/* -Wparam-access: parameter TOK of FUNC is `unused` (yasc) or
   __attribute__((unused)): its signature is someone else's (a callback) */
static int lt_param_chooses(Sym *func, int tok)
{
  for (Sym *pa = func && func->type.ref ? sym_first(func->type.ref) : NULL; pa; pa = pa->next)
    if ((pa->v & ~SYM_FIELD) == tok)
      return (pa->yasc & YASC_PARAM_SEL) != 0;
  return 0;
}

static int lt_param_marked_unused(Sym *func, int tok)
{
  for (Sym *pa = func && func->type.ref ? sym_first(func->type.ref) : NULL; pa; pa = pa->next)
    if ((pa->v & ~SYM_FIELD) == tok)
      return (pa->ymod & SYM_UNUSED_OK) != 0;
  return 0;
}

static void lt_param_access_unwritten(TCCIRState *ir, Sym *func, int v)
{
  IRLtVar *lv = &ir->lt_vars[v];
  if (!lt_param_marked_unused(func, lv->tok) && !lt_result_writes_through(func, lv->tok))
    tcc_warning_c(warn_param_access)("%i:'%s' is inout, but '%s' writes nothing through it: drop inout", lv->line,
                                     get_tok_str(lv->tok, NULL), funcname);
}

/* Does an instruction of IR assign the parameter VR (not store through it)? */
static int lt_param_assigned(TCCIRState *ir, int32_t vr)
{
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op == TCCIR_OP_NOP || !irop_config[q->op].has_dest || q->op == TCCIR_OP_FUNCPARAMVAL ||
        q->op == TCCIR_OP_FUNCPARAMVOID || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (!(q->op == TCCIR_OP_STORE && d.is_lval && !irop_is_local(d)) && irop_get_vreg(d) == vr)
      return 1;
  }
  return 0;
}

/* The size parameter of the `T p[n]` parameter named TOK of FUNC, as fortify
   keeps it (access(mode, p, n)): its vreg, when the body never assigns it and
   takes no address of it; else 0. */
static int32_t lt_out_len(TCCIRState *ir, Sym *func, int tok)
{
  const SymLocalFacts *f = func && func->a.attr_facts ? sym_facts_peek(func) : NULL;
  if (!f || !func->type.ref)
    return 0;
  int ref = 1;
  Sym *pa = sym_first(func->type.ref);
  for (; pa && (pa->v & ~SYM_FIELD) != tok; pa = pa->next)
    ref++;
  for (int j = 0; pa && j < f->fort_n; j++)
  {
    if (f->fort_access[j][1] != ref || !f->fort_access[j][2])
      continue;
    Sym *size = sym_first(func->type.ref);
    for (int k = 1; size && k < f->fort_access[j][2]; k++)
      size = size->next;
    for (int i = 0; size && i < ir->lt_nb_inames; i++)
    {
      int32_t vr = ir->lt_inames[2 * i];
      if (ir->lt_inames[2 * i + 1] == (size->v & ~SYM_FIELD) &&
          TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_PARAM)
        return lt_vreg_addrtaken(ir, vr) || lt_param_assigned(ir, vr) ? 0 : vr;
    }
  }
  return 0;
}

void tcc_ir_lifetime_check(TCCIRState *ir, Sym *func)
{
  int end_line = ir->lt_end_line;
  LtCtx c;
  int nv = ir->lt_nb_vars;
  int ret_plain_ptr = func && func->type.ref && (func->type.ref->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR &&
                      !(type_yasc(&func->type.ref->type) & YASC_MAYBE);
  if (!nv && !ret_plain_ptr && !ir->lt_nonnull_calls && !ir->lt_maybe_calls && !ir->lt_nb_members && !ir->lt_nb_gmembers &&
      !ir->lt_nb_astores && !(tcc_state->yasc && lt_stores_notmaybe_global(ir)))
  {
    lt_free_records(ir);
    return;
  }
  /* `?out` parameters: the function's type says it, by name */
  for (int v = 0; v < nv; v++)
  {
    IRLtVar *lv = &ir->lt_vars[v];
    if (lv->outarg && TCCIR_DECODE_VREG_TYPE(lv->vreg) == TCCIR_VREG_TYPE_PARAM && !lv->silent)
      for (Sym *pa = func && func->type.ref ? sym_first(func->type.ref) : NULL; pa; pa = pa->next)
        if ((pa->v & ~SYM_FIELD) == lv->tok)
        {
          lv->out_maybe = (pa->yasc & YASC_PARAM_OUTMAYBE) != 0;
          lv->out_len = lt_out_len(ir, func, lv->tok);
          break;
        }
  }
  if (!ir->next_instruction_index)
  {
    /* an empty body leaves at once: only the parameters can be wrong -- a
       `drop struct T *` one's owned members too, never freed here */
    uint8_t *st;
    memset(&c, 0, sizeof c);
    c.ir = ir;
    c.nv = c.nvars = nv;
    c.report = 1;
    if (ir->lt_nb_dmembers)
    {
      c.pcap = ir->lt_nb_dmembers;
      ir->lt_vars = tcc_realloc(ir->lt_vars, (nv + c.pcap) * sizeof(IRLtVar));
      memset(ir->lt_vars + nv, 0, c.pcap * sizeof(IRLtVar));
      c.pbase = tcc_malloc(c.pcap * sizeof(int32_t));
      c.poff = tcc_malloc(c.pcap * sizeof(int32_t));
      c.pidx = tcc_malloc(c.pcap * sizeof(int32_t));
      c.pname = tcc_mallocz(c.pcap * sizeof(char *));
      for (int k = 0; k < ir->lt_nb_dmembers; k++)
        for (int b = 0; b < nv; b++)
          if (ir->lt_vars[b].vreg == ir->lt_dmembers[k].vreg && !ir->lt_vars[b].untracked)
          {
            lt_path(&c, b, ir->lt_dmembers[k].offset, ir->lt_dmembers[k].tok, 0, ir->lt_dmembers[k].owned, -1);
            break;
          }
      c.nv = nv + c.npaths;
    }
    c.gslot = c.nv; /* no globals */
    st = tcc_malloc(c.nv + 1);
    c.cur = st;
    lt_entry_state(&c, st);
    tcc_state->diag_noabort++;
    lt_exit(&c, 1, end_line);
    /* -Wparam-access: nothing is written through an inout parameter */
    for (int v = 0; v < nv; v++)
      if (ir->lt_vars[v].inout && !ir->lt_vars[v].untracked)
        lt_param_access_unwritten(ir, func, v);
    tcc_state->diag_noabort--;
    tcc_free(st);
    for (int k = 0; k < c.npaths; k++)
      tcc_free(c.pname[k]);
    tcc_free(c.pname);
    tcc_free(c.pbase);
    tcc_free(c.poff);
    tcc_free(c.pidx);
    lt_free_records(ir);
    return;
  }
  memset(&c, 0, sizeof c);
  c.ir = ir;
  c.nv = c.nvars = nv;
  c.n = ir->next_instruction_index;
  c.end_line = end_line;
  {
    /* an owned result, or an error union (!T) whose payload is one */
    CType *rt = func && func->type.ref ? &func->type.ref->type : NULL;
    if (rt && (rt->t & VT_BTYPE) == VT_LLONG && rt->ref && (rt->ref->yasc & YASC_ERRUNION))
      rt = &rt->ref->type;
    c.ret_owned = rt && (type_yasc(rt) & YASC_OWNED);
    c.ret_mut = rt && (rt->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && rt->ref && !(rt->ref->type.t & VT_CONSTANT);
  }
  c.ret_plain_ptr = ret_plain_ptr;
  c.ret_err = func && func->type.ref && type_is_errunion(&func->type.ref->type);
  if (func && func->type.ref)
    for (Sym *pa = sym_first(func->type.ref); pa; pa = pa->next)
      if (pa->yasc & (YASC_PARAM_OK0 | YASC_PARAM_OKGE))
        c.ret_status = pa->yasc & YASC_PARAM_OK0 ? 1 : 2;
  if (ir->lt_nb_rostores)
  {
    c.rok = tcc_mallocz(c.n + 1);
    for (int k = 0; k < ir->lt_nb_rostores; k++)
      for (int j = ir->lt_rostores[3 * k]; j < ir->lt_rostores[3 * k + 1] && j < c.n; j++)
        if (j >= 0)
          c.rok[j] |= ir->lt_rostores[3 * k + 2];
  }

  /* vreg -> variable */
  for (int v = 0; v < nv; v++)
  {
    int32_t vreg = ir->lt_vars[v].vreg;
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR && pos >= c.nmap_var)
      c.nmap_var = pos + 1;
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM && pos >= c.nmap_param)
      c.nmap_param = pos + 1;
  }
  c.map_var = tcc_malloc((c.nmap_var + c.nmap_param + 1) * sizeof(int32_t));
  c.map_param = c.map_var + c.nmap_var;
  memset(c.map_var, 0xff, (c.nmap_var + c.nmap_param + 1) * sizeof(int32_t));
  /* &v passed to an owned out-parameter only (getline(&line, ...)): every
     address of v taken goes straight into such an argument */
  c.out_call = tcc_malloc((nv + 1) * sizeof(int32_t));
  memset(c.out_call, 0xff, (nv + 1) * sizeof(int32_t));
  c.tout = tcc_malloc((ir->next_temporary_variable + 1) * sizeof(int32_t));
  memset(c.tout, 0xff, (ir->next_temporary_variable + 1) * sizeof(int32_t));
  uint8_t *outok = tcc_mallocz(nv + 1); /* 1: some address taken that way; 2: some other way */
  int *escline = tcc_mallocz((nv + 1) * sizeof(int)); /* where an address went some other way */
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < c.n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *cfg = &irop_config[q->op];
      IROperand d = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      IROperand s1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
      IROperand s2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
      int32_t dv = irop_is_none(d) ? -1 : irop_get_vreg(d), sv = irop_is_none(s1) ? -1 : irop_get_vreg(s1);
      if (pass == 0 && (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA) && dv >= 0 &&
          TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP &&
          TCCIR_DECODE_VREG_POSITION(dv) < ir->next_temporary_variable && sv >= 0 &&
          (lt_is_addr(s1) || lt_lea_of_local(q, s1)) && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_VAR)
      {
        int v = lt_var_by_vreg(ir, sv);
        if (v >= 0)
          c.tout[TCCIR_DECODE_VREG_POSITION(dv)] = v;
      }
      if (pass == 1 && sv >= 0 && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP &&
          TCCIR_DECODE_VREG_POSITION(sv) < ir->next_temporary_variable && c.tout[TCCIR_DECODE_VREG_POSITION(sv)] >= 0)
      {
        int v = c.tout[TCCIR_DECODE_VREG_POSITION(sv)], ok = 0;
        if (q->op == TCCIR_OP_FUNCPARAMVAL && irop_is_vreg_value(s1))
        {
          int64_t enc = irop_get_imm64_ex(ir, s2);
          int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
          IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
          ok = call && call->known && (k -= call->implicit) >= 0 && k < 32 &&
               (((call->outown | call->tborrow) >> k) & 1);
          /* ... or to a parameter that only reads (`const T * view`) */
          if (!ok && call && call->noted && k >= 0 && k < call->nparams && ((call->keep >> k) & 1))
            ok = 1;
        }
        /* the same bound to an inlined callee's read-only parameter */
        else if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE) && irop_is_vreg_value(s1) && !s1.is_lval &&
                 dv >= 0 && irop_dest_defines_vreg(d) && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR)
        {
          int pv = lt_var_by_vreg(ir, dv);
          ok = pv >= 0 && ir->lt_vars[pv].arg_index >= 0 &&
               (!(ir->lt_vars[pv].kind & LTV_MUT) || ir->lt_vars[pv].outarg);
        }
        outok[v] |= ok ? 1 : 2;
        if (!ok && !escline[v])
          escline[v] = q->line_num;
        if (!ok)
          c.tout[TCCIR_DECODE_VREG_POSITION(sv)] = -1;
      }
    }
  for (int v = 0; v < nv; v++)
  {
    int32_t vreg = ir->lt_vars[v].vreg;
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    if (lt_vreg_addrtaken(ir, vreg) && outok[v] != 1)
    {
      ir->lt_vars[v].untracked = 1;
      /* an owned or out variable the check stops following: said, not silent */
      if (((ir->lt_vars[v].kind & LTV_OWNED) || (ir->lt_vars[v].outarg && !ir->lt_vars[v].out_maybe)) &&
          !ir->lt_vars[v].silent && !(ir->lt_vars[v].kind & LTV_RESULT))
      {
        const char *name = get_tok_str(ir->lt_vars[v].tok, NULL);
        tcc_state->diag_noabort++;
        tcc_warning_c(warn_lifetime)("%i:the address of '%s' goes where it may be written: the lifetime check does not "
                                     "follow '%s'",
                                     escline[v] ? escline[v] : ir->lt_vars[v].line, name, name);
        tcc_state->diag_noabort--;
      }
    }
    else if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR)
      c.map_var[pos] = v;
    else if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM)
      c.map_param[pos] = v;
    else
      ir->lt_vars[v].untracked = 1;
  }

  /* a variable whose address is taken can change behind the analysis */
  for (int i = 0; i < c.n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand ops[3];
    int nops = 0;
    if (cfg->has_dest)
      ops[nops++] = tcc_ir_op_get_dest(ir, q);
    if (cfg->has_src1)
      ops[nops++] = tcc_ir_op_get_src1(ir, q);
    if (cfg->has_src2)
      ops[nops++] = tcc_ir_op_get_src2(ir, q);
    for (int k = 0; k < nops; k++)
    {
      int32_t vreg = irop_get_vreg(ops[k]);
      int v;
      int addr = lt_is_addr(ops[k]) || (k == nops - 1 - cfg->has_src2 && cfg->has_src1 && lt_lea_of_local(q, ops[k]));
      if (!irop_is_none(ops[k]) && vreg >= 0 && addr && TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_TEMP &&
          (v = lt_map(&c, vreg)) >= 0 && outok[v] != 1)
        ir->lt_vars[v].untracked = 1;
    }
  }
  tcc_free(outok);
  tcc_free(escline);
  for (int v = 0; v < nv; v++)
    if (ir->lt_vars[v].untracked)
    {
      int32_t vreg = ir->lt_vars[v].vreg;
      int pos = TCCIR_DECODE_VREG_POSITION(vreg);
      if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR)
        c.map_var[pos] = -1;
      else if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM)
        c.map_param[pos] = -1;
    }

  c.cfg = tcc_ir_cfg_build(ir);
  if (!c.cfg)
  {
    tcc_free(c.map_var);
    lt_free_records(ir);
    return;
  }
  tcc_ir_cfg_compute_rpo(c.cfg);
  int nb = c.cfg->num_blocks, maxs = 1;
  for (int b = 0; b < nb; b++)
    if (c.cfg->blocks[b].num_succs > maxs)
      maxs = c.cfg->blocks[b].num_succs;

  c.nalias = ir->next_temporary_variable;
  /* maybe members: room for as many paths as there are records (each finds
     at most one), as state entries after the variables, and as lt_vars
     entries for their names and kind; trimmed to those found below */
  if (ir->lt_nb_members + ir->lt_nb_gmembers + ir->lt_nb_dmembers)
  {
    c.pcap = ir->lt_nb_members + ir->lt_nb_gmembers + ir->lt_nb_dmembers;
    ir->lt_vars = tcc_realloc(ir->lt_vars, (nv + c.pcap) * sizeof(IRLtVar));
    memset(ir->lt_vars + nv, 0, c.pcap * sizeof(IRLtVar));
    c.pbase = tcc_malloc(c.pcap * sizeof(int32_t));
    c.poff = tcc_malloc(c.pcap * sizeof(int32_t));
    c.pidx = tcc_malloc(c.pcap * sizeof(int32_t));
    c.xbase = tcc_malloc(5 * (c.nalias + 1) * sizeof(int32_t));
    c.xoff = c.xbase + (c.nalias + 1);
    c.xidx = c.xoff + (c.nalias + 1);
    c.xsc = c.xidx + (c.nalias + 1);
    c.xat = c.xsc + (c.nalias + 1);
    memset(c.xidx, 0xff, (c.nalias + 1) * sizeof(int32_t));
    c.pname = tcc_mallocz(c.pcap * sizeof(char *));
    c.pmark = tcc_malloc(c.pcap);
    c.pwhole = tcc_mallocz(c.pcap);
    c.trec = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
    memset(c.trec, 0xff, (c.nalias + 1) * sizeof(int32_t));
    for (int r = ir->lt_nb_members - 1; r >= 0; r--)
    {
      int32_t vreg = ir->lt_members[r].vreg;
      int pos = TCCIR_DECODE_VREG_POSITION(vreg);
      if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP && pos < c.nalias)
        c.trec[pos] = r;
    }
    /* each call's instruction: an argument's members are forgotten there */
    c.ncall_at = ir->next_call_id;
    c.call_at = tcc_malloc((c.ncall_at + 1) * sizeof(int32_t));
    memset(c.call_at, 0xff, (c.ncall_at + 1) * sizeof(int32_t));
    for (int i = 0; i < c.n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if ((q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && irop_config[q->op].has_src2)
      {
        int id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q)));
        if (id >= 0 && id < c.ncall_at)
          c.call_at[id] = i;
      }
    }
    c.nv = nv + c.pcap;
  }
  /* global temps: defined in more than one block, or used in a block that
     does not define them */
  {
    int32_t *tdef = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
    memset(tdef, 0xff, (c.nalias + 1) * sizeof(int32_t));
    c.tglob = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
    memset(c.tglob, 0xff, (c.nalias + 1) * sizeof(int32_t));
    for (int pass = 0; pass < 2; pass++)
      for (int i = 0; i < c.n; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        const IRRegistersConfig *cfg = &irop_config[q->op];
        int b = c.cfg->instr_to_block[i];
        IROperand ops[3];
        int nops = 0, def = -1;
        if (cfg->has_dest)
        {
          IROperand d = tcc_ir_op_get_dest(ir, q);
          if (!irop_is_none(d) && irop_dest_defines_vreg(d))
            def = nops;
          ops[nops++] = d;
        }
        if (cfg->has_src1)
          ops[nops++] = tcc_ir_op_get_src1(ir, q);
        if (cfg->has_src2)
          ops[nops++] = tcc_ir_op_get_src2(ir, q);
        for (int k = 0; k < nops; k++)
        {
          int32_t vr = irop_is_none(ops[k]) ? -1 : irop_get_vreg(ops[k]);
          int pos;
          if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP ||
              (pos = TCCIR_DECODE_VREG_POSITION(vr)) >= c.nalias)
            continue;
          if (pass == 0 && k == def)
          {
            if (tdef[pos] == -1)
              tdef[pos] = b;
            else if (tdef[pos] != b)
              tdef[pos] = -2;
          }
          else if (pass == 1 && k != def && tdef[pos] != b && tdef[pos] != -1)
            tdef[pos] = -2;
        }
      }
    for (int pos = 0; pos < c.nalias; pos++)
      if (tdef[pos] == -2)
        c.tglob[pos] = c.nglob++;
    tcc_free(tdef);
    if (!c.nglob)
    {
      tcc_free(c.tglob);
      c.tglob = NULL;
    }
    else
    {
      c.g_alias = tcc_malloc(7 * c.nglob * sizeof(int32_t));
      c.g_line = c.g_alias + 6 * c.nglob;
      c.tline = tcc_mallocz((c.nalias + 1) * sizeof(int32_t));
      c.g_palias = c.g_alias + c.nglob;
      c.g_tbase = c.g_palias + c.nglob;
      c.g_toff = c.g_tbase + c.nglob;
      c.g_taddr = c.g_toff + c.nglob;
      c.g_tcall = c.g_taddr + c.nglob;
      c.g_known = tcc_mallocz(c.nglob);
      c.g_move = tcc_mallocz(c.nglob);
      c.g_mp = tcc_malloc(2 * c.nglob * sizeof(int32_t));
      memset(c.g_mp, 0xff, 2 * c.nglob * sizeof(int32_t));
      for (int i = 0; i < c.n; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_STORE)
          continue;
        IROperand d = tcc_ir_op_get_dest(ir, q), s1 = tcc_ir_op_get_src1(ir, q);
        int32_t dv = irop_is_none(d) || !irop_dest_defines_vreg(d) ? -1 : irop_get_vreg(d);
        int32_t sv = irop_is_none(s1) || !irop_is_vreg_value(s1) || s1.is_lval ? -1 : irop_get_vreg(s1);
        int dp = dv >= 0 ? TCCIR_DECODE_VREG_POSITION(dv) : -1, sp, v = -1;
        if (sv < 0 || TCCIR_DECODE_VREG_TYPE(sv) != TCCIR_VREG_TYPE_TEMP ||
            (sp = TCCIR_DECODE_VREG_POSITION(sv)) >= c.nalias || c.tglob[sp] < 0)
          continue;
        if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR && dp < c.nmap_var)
          v = c.map_var[dp];
        else if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_PARAM && dp < c.nmap_param)
          v = c.map_param[dp];
        if (v >= 0 && v < nv && lt_owned(&c, v))
          c.g_move[c.tglob[sp]] = 1;
      }
      ir->lt_vars = tcc_realloc(ir->lt_vars, (c.nv + c.nglob) * sizeof(IRLtVar));
      memset(ir->lt_vars + c.nv, 0, c.nglob * sizeof(IRLtVar));
      for (int g = 0; g < c.nglob; g++)
        ir->lt_vars[c.nv + g].untracked = 1, ir->lt_vars[c.nv + g].vreg = -1;
    }
    c.gslot = c.nv;
    c.nv += c.nglob;
  }
  /* the local structs, and where the inlined bodies are */
  if (c.pcap)
  {
    for (int k = 0; k < ir->lt_nb_fobjs; k++)
    {
      int *o = &ir->lt_fobjs[5 * k];
      lt_obj_new(&c, LT_OK_FRAME, NULL, o[0], o[1], o[2], o[3], o[4]);
    }
    /* a `drop struct T * view` parameter: every owned member of its struct is
       a path from the start, whether the body names it or not */
    for (int k = 0; k < ir->lt_nb_dmembers; k++)
    {
      const IRLtMember *m = &ir->lt_dmembers[k];
      int b = lt_map(&c, m->vreg);
      if (b >= 0)
        lt_path(&c, b, m->offset, m->tok, m->ntok, m->owned, -1);
    }
  }
  if (ir->lt_nb_inl)
  {
    c.inl = tcc_mallocz(c.n + 1);
    for (int k = 0; k < ir->lt_nb_inl; k++)
      for (int i = ir->lt_inl[2 * k]; i < ir->lt_inl[2 * k + 1] && i < c.n; i++)
        c.inl[i] = 1;
  }
  if (ir->lt_nb_ibound)
  {
    c.ibound = tcc_mallocz(c.n + 1);
    for (int k = 0; k < ir->lt_nb_ibound; k++)
      if (ir->lt_ibound[k] >= 0 && ir->lt_ibound[k] <= c.n)
        c.ibound[ir->lt_ibound[k]] = 1;
  }
  c.tbase = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.toff = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.taddr = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.alias = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.tcall = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.tcall_gen = tcc_mallocz((c.nalias + 1) * sizeof(uint32_t));
  c.terr = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.terr_gen = tcc_mallocz((c.nalias + 1) * sizeof(uint32_t));
  c.palias = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.tnull = tcc_malloc(c.nalias + 1);
  c.tderiv = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.tdeep = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.tro = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
  c.nvdeep = ir->next_local_variable > 0 ? ir->next_local_variable : 0;
  c.vdeep = tcc_malloc((c.nvdeep + 1) * sizeof(int32_t));
  memset(c.vdeep, 0xff, (c.nvdeep + 1) * sizeof(int32_t));
  c.alias_gen = tcc_mallocz((c.nalias + 1) * sizeof(uint32_t));
  c.gen = 1; /* 0 is "never set" in the *_gen tables: the scans before the first block map temps too */
  c.cur = tcc_malloc(c.nv + 1);
  c.move_line = tcc_mallocz((c.nv + 1) * sizeof(int));
  c.move_drop = tcc_mallocz(c.nv + 1);
  c.arg_bound = tcc_mallocz(c.nv + 1);
  c.io = tcc_mallocz(c.nv + 1);
  c.borrow = tcc_malloc((c.nv + 1) * sizeof(int32_t));
  memset(c.borrow, 0xff, (c.nv + 1) * sizeof(int32_t));
  /* locals defined once (a status kept in a variable) */
  c.nvcall = ir->next_local_variable;
  if (c.nvcall > 0)
  {
    c.vcall = tcc_malloc(c.nvcall * sizeof(int32_t));
    memset(c.vcall, 0xff, c.nvcall * sizeof(int32_t));
    c.vdefs = tcc_mallocz(c.nvcall);
    for (int i = 0; i < c.n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      IROperand d = irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      int32_t dv = irop_is_none(d) ? -1 : irop_get_vreg(d);
      if (dv >= 0 && irop_dest_defines_vreg(d) && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR &&
          TCCIR_DECODE_VREG_POSITION(dv) < c.nvcall && c.vdefs[TCCIR_DECODE_VREG_POSITION(dv)] < 2)
        c.vdefs[TCCIR_DECODE_VREG_POSITION(dv)]++;
    }
    for (int p = 0; p < c.nvcall; p++)
      if (lt_vreg_addrtaken(ir, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_VAR, p)))
        c.vdefs[p] = 3;
    /* locals assigned more than once, some value an owned out-parameter's
       status (the call's result, or a temp holding it); locals holding a
       pointer variable's null test */
    int32_t *tc0 = tcc_malloc((c.nalias + 1) * sizeof(int32_t));
    memset(tc0, 0xff, (c.nalias + 1) * sizeof(int32_t));
    c.sbase = c.clbase = -1;
    for (int i = 0; i < c.n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *cf = &irop_config[q->op];
      IROperand d = cf->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      IROperand s1 = cf->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
      int32_t dv = irop_is_none(d) || !irop_dest_defines_vreg(d) ? -1 : irop_get_vreg(d);
      int32_t sv = irop_is_none(s1) ? -1 : irop_get_vreg(s1), xv;
      int cid = -1, pol, p;
      if (dv < 0)
        continue;
      if (q->op == TCCIR_OP_FUNCCALLVAL && cf->has_src2)
        cid = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q)));
      if (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP)
      {
        if (cid >= 0 && TCCIR_DECODE_VREG_POSITION(dv) < c.nalias)
          tc0[TCCIR_DECODE_VREG_POSITION(dv)] = cid;
        continue;
      }
      if (TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_VAR || (p = TCCIR_DECODE_VREG_POSITION(dv)) >= c.nvcall ||
          c.vdefs[p] == 3)
        continue;
      if (cid < 0 && (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_STORE ||
                      q->op == TCCIR_OP_ZEXT) &&
          sv >= 0 && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP && irop_is_vreg_value(s1) && !s1.is_lval &&
          TCCIR_DECODE_VREG_POSITION(sv) < c.nalias)
        cid = tc0[TCCIR_DECODE_VREG_POSITION(sv)];
      if (c.vdefs[p] == 2 && cid >= 0 && cid < ir->lt_nb_calls && ir->lt_calls[cid].known &&
          ir->lt_calls[cid].outown_out && !ir->lt_calls[cid].ret_maybe)
      {
        if (!c.vstat)
        {
          c.vstat = tcc_malloc(c.nvcall * sizeof(int32_t));
          memset(c.vstat, 0xff, c.nvcall * sizeof(int32_t));
          c.stcalls = tcc_malloc(LT_MAX_STAT * LT_STAT_CALLS * sizeof(int32_t));
          memset(c.stcalls, 0xff, LT_MAX_STAT * LT_STAT_CALLS * sizeof(int32_t));
        }
        if (c.vstat[p] < 0 && c.nstat < LT_MAX_STAT)
          c.vstat[p] = c.nstat++;
        for (int j = 0, row = c.vstat[p]; row >= 0 && j < LT_STAT_CALLS; j++)
          if (c.stcalls[row * LT_STAT_CALLS + j] == cid || c.stcalls[row * LT_STAT_CALLS + j] < 0)
          {
            c.stcalls[row * LT_STAT_CALLS + j] = cid;
            break;
          }
      }
      if (lt_setif_test(ir, i, &xv, &pol) && (TCCIR_DECODE_VREG_TYPE(xv) == TCCIR_VREG_TYPE_VAR ||
                                              TCCIR_DECODE_VREG_TYPE(xv) == TCCIR_VREG_TYPE_PARAM))
      {
        int x = lt_map(&c, xv);
        if (x < 0 || lt_handle(&c, x))
          continue;
        if (!c.cl_var)
        {
          c.cl_var = tcc_malloc(c.nvcall * sizeof(int32_t));
          memset(c.cl_var, 0xff, c.nvcall * sizeof(int32_t));
          c.cl_x = tcc_malloc(LT_MAX_CLINK * sizeof(int32_t));
          c.cl_pol = tcc_malloc(LT_MAX_CLINK);
        }
        if (c.cl_var[p] >= 0)
        {
          /* linked twice: to the same test, or to none */
          if (c.cl_x[c.cl_var[p]] != x || c.cl_pol[c.cl_var[p]] != pol)
            c.cl_x[c.cl_var[p]] = -1;
        }
        else if (c.nclink < LT_MAX_CLINK)
        {
          c.cl_var[p] = c.nclink++;
          c.cl_x[c.cl_var[p]] = x;
          c.cl_pol[c.cl_var[p]] = pol;
        }
      }
    }
    tcc_free(tc0);
  }
  if (ir->lt_nb_dmembers > 0 && c.nvars > 0)
  {
    int *ndef = tcc_mallocz(c.nvars * sizeof(int));
    int32_t *src = tcc_malloc(c.nvars * sizeof(int32_t));
    memset(src, 0xff, c.nvars * sizeof(int32_t));
    for (int i = 0; i < ir->next_instruction_index; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *rc = &irop_config[q->op];
      IROperand d = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      if (irop_is_none(d) || !irop_dest_defines_vreg(d))
        continue;
      int v = lt_map(&c, irop_get_vreg(d));
      if (v < 0 || v >= c.nvars)
        continue;
      ndef[v]++;
      IROperand s1 = rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
      if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && !irop_is_none(s1) && irop_is_vreg_value(s1) &&
          !s1.is_lval)
        src[v] = lt_map(&c, irop_get_vreg(s1));
      else
        src[v] = -1;
    }
    c.dalias = tcc_malloc(c.nvars * sizeof(int32_t));
    memset(c.dalias, 0xff, c.nvars * sizeof(int32_t));
    for (int v = 0; v < c.nvars; v++)
    {
      if (ndef[v] != 1 || lt_owned(&c, v))
        continue;
      int cur = src[v];
      for (int hop = 0; hop < 8 && cur >= 0 && cur < c.nvars; hop++)
      {
        int is_drop = 0;
        for (int s = 0; s < ir->lt_nb_selfp; s++)
          if (ir->lt_selfp[2 * s] == ir->lt_vars[cur].vreg && (ir->lt_selfp[2 * s + 1] & 1))
          {
            is_drop = 1;
            break;
          }
        if (is_drop)
        {
          c.dalias[v] = cur;
          break;
        }
        if (ndef[cur] != 1 || lt_owned(&c, cur))
          break;
        cur = src[cur];
      }
    }
    tcc_free(ndef);
    tcc_free(src);
  }
  /* plain local copies of an `out` parameter (`int *q = x;`): every
     definition of q copies the same out parameter, and q's address is not
     taken -- writes/reads through q then count as writes/reads of *x */
  {
    int any_out = 0;
    for (int v = 0; v < c.nvars; v++)
      if (lt_out(&c, v) && !lt_inout(&c, v) && !ir->lt_vars[v].untracked)
      {
        any_out = 1;
        break;
      }
    if (any_out && c.nvars > 0)
    {
      int *ndef = tcc_mallocz(c.nvars * sizeof(int));
      int32_t *src = tcc_malloc(c.nvars * sizeof(int32_t));
      memset(src, 0xff, c.nvars * sizeof(int32_t));
      for (int i = 0; i < c.n; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        const IRRegistersConfig *rc = &irop_config[q->op];
        IROperand d = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
        if (irop_is_none(d) || !irop_dest_defines_vreg(d))
          continue;
        int dv = lt_map(&c, irop_get_vreg(d));
        if (dv < 0 || dv >= c.nvars)
          continue;
        ndef[dv]++;
        IROperand s1 = rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
        if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_STORE) && !irop_is_none(s1) &&
            irop_is_vreg_value(s1) && !s1.is_lval)
        {
          int sv = lt_map(&c, irop_get_vreg(s1));
          if (ndef[dv] == 1)
            src[dv] = sv;
          else if (src[dv] != sv)
            src[dv] = -1;
        }
        else
          src[dv] = -1;
      }
      c.out_alias = tcc_malloc(c.nvars * sizeof(int32_t));
      memset(c.out_alias, 0xff, c.nvars * sizeof(int32_t));
      for (int v = 0; v < c.nvars; v++)
      {
        int32_t vr = ir->lt_vars[v].vreg;
        if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR || ir->lt_vars[v].untracked ||
            lt_vreg_addrtaken(ir, vr) || lt_out(&c, v) || ndef[v] < 1)
          continue;
        int cur = src[v];
        for (int hop = 0; hop < 8 && cur >= 0 && cur < c.nvars; hop++)
        {
          if (lt_out(&c, cur) && !lt_inout(&c, cur) && !ir->lt_vars[cur].untracked)
          {
            c.out_alias[v] = cur;
            break;
          }
          if (TCCIR_DECODE_VREG_TYPE(ir->lt_vars[cur].vreg) != TCCIR_VREG_TYPE_VAR ||
              ir->lt_vars[cur].untracked || lt_vreg_addrtaken(ir, ir->lt_vars[cur].vreg) || ndef[cur] < 1)
            break;
          cur = src[cur];
        }
      }
      tcc_free(ndef);
      tcc_free(src);
    }
  }
  c.ncall_bsrc = ir->next_call_id;
  c.call_bsrc = tcc_malloc((c.ncall_bsrc + 1) * sizeof(int32_t));
  memset(c.call_bsrc, 0xff, (c.ncall_bsrc + 1) * sizeof(int32_t));
  c.call_bset = tcc_malloc((c.ncall_bsrc * LT_MAX_BOWN + 1) * sizeof(int32_t));
  c.call_bcnt = tcc_mallocz(c.ncall_bsrc + 1);
  c.call_io = tcc_malloc((c.ncall_bsrc + 1) * sizeof(int32_t));
  memset(c.call_io, 0xff, (c.ncall_bsrc + 1) * sizeof(int32_t));
  c.call_ro = tcc_malloc((c.ncall_bsrc + 1) * sizeof(int32_t));
  memset(c.call_ro, 0xff, (c.ncall_bsrc + 1) * sizeof(int32_t));
  c.call_tvar = tcc_malloc(2 * (c.ncall_bsrc + 1) * sizeof(int32_t));
  memset(c.call_tvar, 0xff, 2 * (c.ncall_bsrc + 1) * sizeof(int32_t));
  c.call_tsrc = c.call_tvar + c.ncall_bsrc + 1;
  if (c.npaths || c.pcap)
  {
    c.link = tcc_malloc((nv + 1) * sizeof(int32_t));
    c.lslot = tcc_malloc((nv + 1) * sizeof(int32_t));
    c.link2 = tcc_malloc((nv + 1) * sizeof(int32_t));
    c.ljoin = tcc_mallocz(nv + 1);
    memset(c.link2, 0xff, (nv + 1) * sizeof(int32_t));
    memset(c.link, 0xff, (nv + 1) * sizeof(int32_t));
    memset(c.lslot, 0xff, (nv + 1) * sizeof(int32_t));
  }
  c.take_call = tcc_malloc((c.nv + 1) * sizeof(int32_t));
  c.taken_by = tcc_malloc((c.nv + 1) * sizeof(int32_t));
  memset(c.take_call, 0xff, (c.nv + 1) * sizeof(int32_t));
  memset(c.taken_by, 0xff, (c.nv + 1) * sizeof(int32_t));

  /* scope ends, sorted by position (records keep their order for one index) */
  for (int k = 0; k < ir->lt_nb_events; k++)
    if (ir->lt_events[k].idx > c.n)
      ir->lt_events[k].idx = c.n;
  lt_sort_events(ir->lt_events, ir->lt_nb_events);
  c.ev = ir->lt_events;
  c.ev_first = tcc_mallocz((c.n + 2) * sizeof(int));
  for (int k = 0; k < ir->lt_nb_events; k++)
    c.ev_first[c.ev[k].idx + 1]++;
  for (int i = 0; i <= c.n; i++)
    c.ev_first[i + 1] += c.ev_first[i];

  c.eknown = tcc_malloc((maxs + 1) * sizeof(uint32_t));
  c.eval = tcc_malloc((maxs + 1) * sizeof(uint32_t));
  c.efeas = tcc_malloc(maxs + 1);
  lt_find_preds(&c);
  c.take_exit = tcc_mallocz(c.nvars + 1);
  c.take_bad = tcc_mallocz(c.nvars + 1);
  uint8_t *in = tcc_mallocz(c.nv + 1);
  uint8_t *reached = tcc_mallocz(nb);
  uint8_t *out = tcc_malloc((maxs + 1) * c.nv + 1);
  c.scratch = tcc_malloc((maxs + 1) * c.nv + 1);
  lt_entry_state(&c, in);
  /* which owned variable each pointer borrows from, and which maybe members
     there are: one walk in source order, its states thrown away.  What it
     finds depends on each block's instructions only, never on the state. */
  /* what each inlined call's parameter was bound to: for its borrowing
     struct or view pointer result */
  if (ir->lt_nb_sobjs || ir->lt_nb_pres)
  {
    c.bind_owner = tcc_malloc((c.nvars + 1) * sizeof(int32_t));
    for (int v = 0; v <= c.nvars; v++)
      c.bind_owner[v] = -3;
  }
  if (ir->lt_nb_sobjs)
    lt_sobj_prepare(&c);
  c.vbset = tcc_malloc((c.nvars * LT_MAX_BOWN + 1) * sizeof(int32_t));
  c.vbcnt = tcc_mallocz(c.nvars + 1);
  c.vbsaid = tcc_mallocz(c.nvars + 1);
  if (c.nglob)
  {
    c.gbset = tcc_malloc((c.nglob * LT_MAX_BOWN + 1) * sizeof(int32_t));
    c.gbcnt = tcc_mallocz(c.nglob + 1);
  }
  c.collect = 1;
  lt_walk_begin(&c);
  for (int b = 0; b < nb; b++)
    lt_block(&c, b, in, out);
  c.collect = 0;
  reached[0] = 1;
  c.gslot = nv + c.npaths;
  c.nv = c.gslot + c.nglob;
  c.pcap = c.npaths;
  /* the linked variables get a state entry each, after the global temps */
  c.lbase = c.nv;
  if (c.link)
    for (int v = 0; v < nv; v++)
      if (c.link[v] >= 0 && lt_maybe(&c, v) && !lt_handle(&c, v))
        c.lslot[v] = c.lbase + c.nlink++;
  /* ... then the status locals, then the locals holding a null test, then
     the rows of what borrows from several owners: a global temp whose
     definitions disagree (one owner agreed on is the temp's palias), a
     variable with several owners or owners through such a temp */
  c.sbase = c.lbase + c.nlink;
  c.clbase = c.sbase + c.nstat;
  c.bbase = c.clbase + c.nclink;
  for (int g = 0; g < c.nglob; g++)
    if ((c.gbcnt[g] & ~LT_BOWN_VIA) >= 1 && (c.gbcnt[g] & ~LT_BOWN_VIA) <= LT_MAX_BOWN &&
        ((c.gbcnt[g] & ~LT_BOWN_VIA) > 1 || c.g_palias[g] < 0))
    {
      if (!c.gbrow)
      {
        c.gbrow = tcc_malloc(c.nglob * sizeof(int32_t));
        memset(c.gbrow, 0xff, c.nglob * sizeof(int32_t));
      }
      c.gbrow[g] = c.nbrow++;
    }
  for (int v = 0; v < c.nvars; v++)
  {
    int n = c.vbcnt[v] & ~LT_BOWN_VIA;
    if (n > LT_MAX_BOWN)
      c.borrow[v] = -2; /* too many: not followed */
    else if (n >= 1 && (c.borrow[v] == -2 || ((c.vbcnt[v] & LT_BOWN_VIA) && c.gbrow)))
    {
      if (!c.vbrow)
      {
        c.vbrow = tcc_malloc(c.nvars * sizeof(int32_t));
        memset(c.vbrow, 0xff, c.nvars * sizeof(int32_t));
      }
      c.vbrow[v] = c.nbrow++;
      c.borrow[v] = -2;
    }
  }
  /* ... and the local structs that borrow */
  for (int k = 0; k < c.nsobj; k++)
    if (!c.so_untracked[k] && (c.sbcnt[k] & ~LT_BOWN_VIA) >= 1 && (c.sbcnt[k] & ~LT_BOWN_VIA) <= LT_MAX_BOWN)
    {
      if (!c.sbrow)
      {
        c.sbrow = tcc_malloc(c.nsobj * sizeof(int32_t));
        memset(c.sbrow, 0xff, c.nsobj * sizeof(int32_t));
      }
      c.sbrow[k] = c.nbrow++;
    }
  if (c.nbrow)
  {
    c.brow_own = tcc_malloc(c.nbrow * LT_MAX_BOWN * sizeof(int32_t));
    c.brow_n = tcc_malloc(c.nbrow);
    c.brow_at = tcc_malloc(c.nbrow * sizeof(int32_t));
    for (int g = 0; c.gbrow && g < c.nglob; g++)
      if (c.gbrow[g] >= 0)
      {
        c.brow_n[c.gbrow[g]] = c.gbcnt[g] & ~LT_BOWN_VIA;
        memcpy(c.brow_own + c.gbrow[g] * LT_MAX_BOWN, c.gbset + g * LT_MAX_BOWN, LT_MAX_BOWN * sizeof(int32_t));
      }
    for (int v = 0; c.vbrow && v < c.nvars; v++)
      if (c.vbrow[v] >= 0)
      {
        c.brow_n[c.vbrow[v]] = c.vbcnt[v] & ~LT_BOWN_VIA;
        memcpy(c.brow_own + c.vbrow[v] * LT_MAX_BOWN, c.vbset + v * LT_MAX_BOWN, LT_MAX_BOWN * sizeof(int32_t));
      }
    for (int k = 0; c.sbrow && k < c.nsobj; k++)
      if (c.sbrow[k] >= 0)
      {
        c.brow_n[c.sbrow[k]] = c.sbcnt[k] & ~LT_BOWN_VIA;
        memcpy(c.brow_own + c.sbrow[k] * LT_MAX_BOWN, c.sbset + k * LT_MAX_BOWN, LT_MAX_BOWN * sizeof(int32_t));
      }
  }
  /* each row as long as its owners: a block's state holds every row */
  int nbent = 0;
  for (int r = 0; r < c.nbrow; r++)
    c.brow_at[r] = nbent, nbent += c.brow_n[r];
  int nextra = c.nlink + c.nstat + c.nclink + nbent;
  if (nextra)
  {
    /* the per-variable arrays sized by c.nv grow with them */
    ir->lt_vars = tcc_realloc(ir->lt_vars, (c.nv + nextra) * sizeof(IRLtVar));
    c.move_line = tcc_realloc(c.move_line, (c.nv + nextra + 1) * sizeof(int));
    c.move_drop = tcc_realloc(c.move_drop, c.nv + nextra + 1);
    c.arg_bound = tcc_realloc(c.arg_bound, c.nv + nextra + 1);
    c.borrow = tcc_realloc(c.borrow, (c.nv + nextra + 1) * sizeof(int32_t));
    c.take_call = tcc_realloc(c.take_call, (c.nv + nextra + 1) * sizeof(int32_t));
    c.taken_by = tcc_realloc(c.taken_by, (c.nv + nextra + 1) * sizeof(int32_t));
    c.cur = tcc_realloc(c.cur, c.nv + nextra + 1);
    for (int k = c.nv; k < c.nv + nextra + 1; k++)
      c.move_line[k] = 0, c.move_drop[k] = 0, c.arg_bound[k] = 0, c.borrow[k] = -1, c.take_call[k] = -1,
      c.taken_by[k] = -1;
    c.nv += nextra;
    tcc_free(out);
    tcc_free(c.scratch);
    out = tcc_malloc((maxs + 1) * c.nv + 1);
    c.scratch = tcc_malloc((maxs + 1) * c.nv + 1);
  }
  for (int g = 0; g < c.nglob + nextra; g++)
  {
    memset(&ir->lt_vars[c.gslot + g], 0, sizeof(IRLtVar));
    ir->lt_vars[c.gslot + g].untracked = 1, ir->lt_vars[c.gslot + g].vreg = -1;
  }
  tcc_free(in);
  in = NULL;
  nv = c.nv;

  /* Each block's state: up to `nctx` contexts (path conditions), stride
     `ctxmax`; without predicates one, as a plain join.  At most LT_CTX_TOTAL
     contexts in all, and LT_CTX_BUDGET bytes of states beyond one per block. */
  int ctxmax = c.npred ? LT_MAX_CTX : 1;
  /* a big function: fewer contexts per block (the walks cost one block
     walk per context) */
  if (ctxmax > LT_CTX_TOTAL / nb)
    ctxmax = LT_CTX_TOTAL / nb > 1 ? LT_CTX_TOTAL / nb : 1;
  if (ctxmax > 1 && (size_t)nb * nv * ctxmax > LT_CTX_BUDGET)
  {
    ctxmax = (int)(LT_CTX_BUDGET / ((size_t)nb * nv + 1));
    if (ctxmax < 2)
      ctxmax = 1;
  }
  c.ctx_dropped = c.npred && ctxmax == 1;
  int nctx = ctxmax;
  uint8_t *cst = tcc_mallocz((size_t)nb * ctxmax * nv + 1);
  uint32_t *ck = tcc_mallocz((size_t)nb * ctxmax * sizeof(uint32_t) + 1);
  uint32_t *cv = tcc_mallocz((size_t)nb * ctxmax * sizeof(uint32_t) + 1);
  uint8_t *cn = tcc_mallocz(nb + 1);
  uint8_t *snap = tcc_malloc((size_t)ctxmax * nv + 1);
  uint32_t snk[LT_MAX_CTX], snv[LT_MAX_CTX];
  lt_entry_state(&c, cst);
  cn[0] = 1;

  /* forward to a fixpoint: states only gain bits, contexts only lose known
     predicates (past LT_CTX_ITERS walks each block's contexts are joined) */
  for (int changed = 1, iter = 0; changed; iter++)
  {
    changed = 0;
    if (iter == LT_CTX_ITERS && nctx > 1)
    {
      for (int b = 0; b < nb; b++)
        changed |= lt_ctx_collapse(cst + (size_t)b * ctxmax * nv, ck + b * ctxmax, cv + b * ctxmax, &cn[b], nv);
      nctx = 1;
    }
    lt_walk_begin(&c);
    for (int r = 0; r < c.cfg->rpo_count; r++)
    {
      int b = c.cfg->rpo_order[r];
      IRBasicBlock *bb = &c.cfg->blocks[b];
      int nm = cn[b];
      if (!reached[b])
        continue;
      /* the contexts as they are now: merging may change a self loop's */
      memcpy(snap, cst + (size_t)b * ctxmax * nv, (size_t)nm * nv);
      memcpy(snk, ck + b * ctxmax, nm * sizeof(uint32_t));
      memcpy(snv, cv + b * ctxmax, nm * sizeof(uint32_t));
      for (int m = 0; m < nm; m++)
      {
        c.pk = snk[m], c.pv = snv[m];
        lt_block(&c, b, snap + (size_t)m * nv, out);
        for (int s = 0; s < bb->num_succs; s++)
        {
          int t = bb->succs[s];
          if (!c.efeas[s])
            continue;
          changed |= lt_ctx_merge(cst + (size_t)t * ctxmax * nv, ck + t * ctxmax, cv + t * ctxmax, &cn[t], nctx, nv,
                                  c.eknown[s], c.eval[s], out + (size_t)s * nv);
          if (!reached[t])
            reached[t] = 1, changed = 1;
        }
      }
    }
  }

  /* then once more, in source order, saying what was found; -Werror=lifetime
     fails the compile but still shows every finding and its notes.  A block
     reached by several contexts reports on their join (what each knows in
     common); leaving the function past its last jump takes the contexts
     that can. */
  uint8_t *joined = tcc_malloc(nv + 1), *xjoin = tcc_malloc(nv + 1);
  c.report = 1;
  tcc_state->diag_noabort++;
  lt_walk_begin(&c);
  for (int b = 0; b < nb; b++)
  {
    IRBasicBlock *bb = &c.cfg->blocks[b];
    uint8_t *bs = cst + (size_t)b * ctxmax * nv;
    uint32_t *bk = ck + b * ctxmax, *bv = cv + b * ctxmax;
    if (!reached[b] || !cn[b])
      continue;
    memcpy(joined, bs, nv);
    c.pk = bk[0], c.pv = bv[0];
    for (int m = 1; m < cn[b]; m++)
    {
      for (int v = 0; v < nv; v++)
        joined[v] |= bs[(size_t)m * nv + v];
      c.pk &= bk[m] & ~(bv[m] ^ c.pv);
      c.pv &= c.pk;
    }
    c.exit_mode = 0;
    if (cn[b] > 1 && lt_leaves_past_end(&c, bb))
    {
      int any = 0;
      c.report = 0;
      c.exit_mode = 3;
      for (int m = 0; m < cn[b]; m++)
      {
        uint32_t jk = c.pk, jv = c.pv;
        c.pk = bk[m], c.pv = bv[m];
        lt_block(&c, b, bs + (size_t)m * nv, out);
        c.pk = jk, c.pv = jv;
        if (!c.efeas[bb->num_succs])
          continue;
        for (int v = 0; v < nv; v++)
          xjoin[v] = (any ? xjoin[v] : 0) | out[(size_t)bb->num_succs * nv + v];
        any = 1;
      }
      c.report = 1;
      c.exit_mode = any ? 1 : 2;
      c.exit_join = xjoin;
    }
    /* a return of a takes(p) function: each context's verdict, together */
    IRQuadCompact *bq = bb->end_idx > bb->start_idx ? &ir->compact_instructions[bb->end_idx - 1] : NULL;
    if (cn[b] > 1 && c.has_taken && bq && bq->op == TCCIR_OP_RETURNVALUE)
    {
      uint32_t jk = c.pk, jv = c.pv;
      int saved_mode = c.exit_mode;
      c.report = 0;
      c.exit_mode = 0;
      c.take_mode = 1;
      memset(c.take_exit, 0, c.nvars);
      memset(c.take_bad, 0, c.nvars);
      for (int m = 0; m < cn[b]; m++)
      {
        c.pk = bk[m], c.pv = bv[m];
        lt_block(&c, b, bs + (size_t)m * nv, out);
      }
      c.pk = jk, c.pv = jv;
      c.report = 1;
      c.exit_mode = saved_mode;
      c.take_mode = 2;
    }
    lt_block(&c, b, joined, NULL);
    c.exit_mode = 0;
    c.take_mode = 0;
  }
  /* -Wparam-access: an inout parameter wider than its body */
  for (int v = 0; v < c.nvars; v++)
  {
    IRLtVar *lv = &ir->lt_vars[v];
    const char *name = get_tok_str(lv->tok, NULL);
    if (!lv->inout || lv->untracked || !tcc_warn_wanted(warn_param_access))
      continue;
    if (!(c.io[v] & LT_IO_WRITTEN))
      lt_param_access_unwritten(ir, func, v);
    else if (!(c.io[v] & (LT_IO_RBW | LT_IO_EXIT)) && lv->inout != 2 && !lt_param_marked_unused(func, lv->tok))
      tcc_warning_c(warn_param_access)("%i:'%s' is inout, but '*%s' is written before it is read: say out", lv->line,
                                       name, name);
  }
  /* -Wparam-access: a `?out` parameter every return writes, or none */
  for (int v = 0; v < c.nvars; v++)
  {
    IRLtVar *lv = &ir->lt_vars[v];
    const char *name = get_tok_str(lv->tok, NULL);
    if (!lv->out_maybe || lv->silent || lv->untracked || !c.io[v] || (c.io[v] & LT_IO_RBW) ||
        !tcc_warn_wanted(warn_param_access) ||
        lt_param_marked_unused(func, lv->tok))
      continue;
    /* the parameter that chooses the result: null on some returns, never written there */
    if (!(c.io[v] & LT_IO_EXIT) && lt_param_chooses(func, lv->tok))
      continue;
    if (!(c.io[v] & LT_IO_EXIT))
      tcc_warning_c(warn_param_access)("%i:'%s' is ?out, but every return of '%s' writes '*%s': say out", lv->line,
                                       name, funcname, name);
    else if (!(c.io[v] & LT_IO_EXITW))
      tcc_warning_c(warn_param_access)("%i:'%s' is ?out, but '%s' writes nothing through it", lv->line, name,
                                       funcname);
  }
  tcc_state->diag_noabort--;

  tcc_free(joined);
  tcc_free(xjoin);
  tcc_free(cst);
  tcc_free(ck);
  tcc_free(cv);
  tcc_free(cn);
  tcc_free(snap);
  tcc_free(c.eknown);
  tcc_free(c.eval);
  tcc_free(c.efeas);
  tcc_free(c.take_exit);
  tcc_free(c.take_bad);
  tcc_free(reached);
  tcc_free(out);
  tcc_free(c.scratch);
  tcc_free(c.ev_first);
  tcc_free(c.move_line);
  tcc_free(c.move_drop);
  tcc_free(c.arg_bound);
  tcc_free(c.io);
  tcc_free(c.borrow);
  tcc_free(c.vbset);
  tcc_free(c.vbcnt);
  tcc_free(c.vbsaid);
  tcc_free(c.gbset);
  tcc_free(c.gbcnt);
  tcc_free(c.vbrow);
  tcc_free(c.gbrow);
  tcc_free(c.brow_own);
  tcc_free(c.brow_n);
  tcc_free(c.brow_at);
  tcc_free(c.so_untracked);
  tcc_free(c.so_tfa);
  tcc_free(c.so_tld);
  tcc_free(c.so_tjoin);
  tcc_free(c.so_sret);
  tcc_free(c.sbset);
  tcc_free(c.sbcnt);
  tcc_free(c.sbrow);
  tcc_free(c.so_tcw);
  tcc_free(c.so_cown);
  tcc_free(c.so_ncown);
  tcc_free(c.bind_owner);
  tcc_free(c.sres_first);
  tcc_free(c.take_call);
  tcc_free(c.taken_by);
  tcc_free(c.call_bsrc);
  tcc_free(c.call_bset);
  tcc_free(c.call_bcnt);
  tcc_free(c.call_io);
  tcc_free(c.call_ro);
  tcc_free(c.tro);
  tcc_free(c.rok);
  tcc_free(c.call_tvar);
  tcc_free(c.vcall);
  tcc_free(c.vdefs);
  tcc_free(c.vstat);
  tcc_free(c.stcalls);
  tcc_free(c.cl_var);
  tcc_free(c.cl_x);
  tcc_free(c.cl_pol);
  tcc_free(c.link);
  tcc_free(c.link2);
  tcc_free(c.ljoin);
  tcc_free(c.lslot);
  tcc_free(c.okind);
  tcc_free(c.osilent);
  tcc_free(c.osym);
  tcc_free(c.ooff);
  tcc_free(c.osize);
  tcc_free(c.otok);
  tcc_free(c.oesize);
  tcc_free(c.inl);
  tcc_free(c.ibound);
  tcc_free(c.bpend);
  tcc_free(c.tcall);
  tcc_free(c.tcall_gen);
  tcc_free(c.terr);
  tcc_free(c.terr_gen);
  tcc_free(c.tout);
  tcc_free(c.out_call);
  tcc_free(c.cur);
  tcc_free(c.alias);
  tcc_free(c.palias);
  tcc_free(c.tnull);
  tcc_free(c.tderiv);
  tcc_free(c.tdeep);
  tcc_free(c.vdeep);
  tcc_free(c.out_alias);
  tcc_free(c.alias_gen);
  tcc_free(c.tbase);
  tcc_free(c.toff);
  tcc_free(c.taddr);
  tcc_free(c.trec);
  tcc_free(c.call_at);
  tcc_free(c.pend);
  tcc_free(c.rarg);
  tcc_free(c.tglob);
  tcc_free(c.g_alias);
  tcc_free(c.g_known);
  tcc_free(c.g_move);
  tcc_free(c.g_mp);
  tcc_free(c.tline);
  for (int k = 0; k < c.npaths; k++)
    tcc_free(c.pname[k]);
  tcc_free(c.pname);
  tcc_free(c.pbase);
  tcc_free(c.poff);
  tcc_free(c.dalias);
  tcc_free(c.pidx);
  tcc_free(c.xbase);
  tcc_free(c.pmark);
  tcc_free(c.pwhole);
  tcc_free(c.map_var);
  tcc_ir_cfg_free(c.cfg);
  lt_free_records(ir);
}

/* ------------------------------------------------------------------------ */
/* -Wuninitialized / -Wmaybe-uninitialized: a local declared without a value,
 * read on a path where nothing stored it.  The same raw IR and CFG as the
 * lifetime check, so the same answer at every -O level.  Variables go 32 at a
 * time, two bits each per block (may be uninitialised, may be set): the memory
 * stays a few bytes per block whatever the function's size. */

int tcc_ir_un_wanted(void)
{
  return tcc_state->ir && ((((tcc_state->warn_uninitialized | tcc_state->warn_maybe_uninitialized) & WARN_ON) &&
                            !tcc_state->warn_none) ||
                           tcc_ir_lt_active());
}

void tcc_ir_un_add_var(TCCIRState *ir, int32_t vreg, Sym *sym)
{
  IRLtVar *v;
  IRLtEvent *e;
  if (TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_VAR)
    return;
  ir->un_vars = lt_grow(ir->un_vars, ir->un_nb_vars, sizeof(IRLtVar));
  v = &ir->un_vars[ir->un_nb_vars];
  memset(v, 0, sizeof *v);
  v->vreg = vreg;
  v->tok = sym->v;
  v->line = file ? file->line_num : 0;
  v->silent = tcc_state->in_inline_expansion != 0;
  v->arg_index = -1;
  /* yasc enforces initialization: the reads are errors (under -Wlifetime),
     and a variable whose address is taken is followed too */
  v->yinit = tcc_ir_lt_active();
  v->yundef = v->yinit && yasc_decl_undefined;
  ir->un_events = lt_grow(ir->un_events, ir->un_nb_events, sizeof(IRLtEvent));
  e = &ir->un_events[ir->un_nb_events++];
  e->idx = ir->next_instruction_index;
  e->var = ir->un_nb_vars++;
  e->line = v->line;
  e->after_label = (ir->un_label_idx_plus1 == ir->next_instruction_index + 1);
}

/* yasc: an array, struct or union declared `= undefined` (no value): the
   flow check follows its frame slot until something is written to it */
void tcc_ir_un_add_agg(TCCIRState *ir, int off, int size, Sym *sym)
{
  IRUnAgg *a;
  if (!ir || size <= 0)
    return;
  ir->un_aggs = lt_grow(ir->un_aggs, ir->un_nb_aggs, sizeof(IRUnAgg));
  a = &ir->un_aggs[ir->un_nb_aggs++];
  a->off = off;
  a->size = size;
  a->tok = sym->v;
  a->line = file ? file->line_num : 0;
  a->idx = ir->next_instruction_index;
  a->silent = tcc_state->in_inline_expansion != 0;
  a->after_label = (ir->un_label_idx_plus1 == ir->next_instruction_index + 1);
}

typedef struct UnCtx
{
  TCCIRState *ir;
  IRCFG *cfg;
  int32_t *map; /* VAR position -> variable */
  int nmap;
  int base;     /* first variable of the chunk */
  int *ev_first;
  int report;
  uint32_t u, s; /* walking a block: may be uninitialised / may be set */
  /* yasc's enforced initialization follows a variable whose address is taken */
  const LtCalls *calls;
  int32_t *tvar; /* temp position -> the yasc variable whose address it holds, -1 */
  uint8_t *tuse; /* ... 1: it only goes to `out` parameters, 2: somewhere else too */
  int ntemp;
} UnCtx;

/* the chunk bit of the variable an operand names, 0 if none */
static uint32_t un_bit(UnCtx *c, IROperand op, int *var)
{
  int32_t vreg;
  int pos, v;
  if (irop_is_none(op) || (vreg = irop_get_vreg(op)) < 0 || TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_VAR)
    return 0;
  pos = TCCIR_DECODE_VREG_POSITION(vreg);
  if (pos >= c->nmap || (v = c->map[pos]) < 0 || v < c->base || v >= c->base + 32)
    return 0;
  *var = v;
  return 1u << (v - c->base);
}

/* v's address is taken (yasc): whatever gets it may read it, so it must have
   a value already -- unless it said `= undefined`.  From here on it counts
   as set. */
static void un_addr(UnCtx *c, uint32_t bit, int v, int line)
{
  const IRLtVar *var = &c->ir->un_vars[v];
  if (!(c->u & bit))
    return;
  if (c->report && !var->silent && !var->yundef)
    tcc_warning_c(warn_lifetime)("%i:the address of '%s' is taken where it may have no value: set it first, "
                                 "pass it to an 'out' parameter, or declare it '= undefined'",
                                 line, get_tok_str(var->tok, NULL));
  c->u &= ~bit;
  c->s |= bit;
}

static void un_read(UnCtx *c, IROperand op, int line)
{
  int v;
  uint32_t bit = un_bit(c, op, &v);
  if (!bit)
    return;
  if (lt_is_addr(op))
  {
    if (c->ir->un_vars[v].yinit)
      un_addr(c, bit, v, line);
    return;
  }
  if (!(c->u & bit))
    return;
  if (c->report && !c->ir->un_vars[v].silent)
  {
    const char *name = get_tok_str(c->ir->un_vars[v].tok, NULL);
    /* yasc enforces initialization: an error in the safe default, at every
       -O level (the raw IR), which only unsafe { } lowers */
    if (c->ir->un_vars[v].yinit)
      tcc_warning_c(warn_lifetime)(c->s & bit ? "%i:'%s' may be used uninitialized: yasc wants a value on every path"
                                              : "%i:'%s' is used uninitialized",
                                   line, name);
    else if (c->s & bit)
      tcc_warning_c(warn_maybe_uninitialized)("%i:'%s' may be used uninitialized", line, name);
    else
      tcc_warning_c(warn_uninitialized)("%i:'%s' is used uninitialized", line, name);
  }
  /* once: from here on it counts as set */
  c->u &= ~bit;
  c->s |= bit;
}

/* FUNCPARAMVAL q passes its argument to an `out T *` parameter */
static int un_out_arg(UnCtx *c, IRQuadCompact *q)
{
  int64_t enc;
  int id, k;
  const IRLtCall *call;
  if (q->op != TCCIR_OP_FUNCPARAMVAL || !c->calls)
    return 0;
  enc = irop_get_imm64_ex(c->ir, tcc_ir_op_get_src2(c->ir, q));
  id = TCCIR_DECODE_CALL_ID(enc);
  k = TCCIR_DECODE_PARAM_IDX(enc);
  call = id >= 0 && id < c->calls->n ? &c->calls->v[id] : NULL;
  return call && call->noted && (k -= call->implicit) >= 0 && k < 32 && k < call->nparams && ((call->out >> k) & 1);
}

/* FUNCPARAMVAL q's parameter: 1 `out` (the callee writes it), 2 a pointer
   declared in yasc that is not `out` (in, inout: the callee may read what it
   points at), 3 `?out` (never read, maybe written), 0 anything else -- regular C, varargs, through an unnoted
   call.  *callee and *argno say which, for a report. */
static int un_param_kind(TCCIRState *ir, const LtCalls *calls, IRQuadCompact *q, int *callee, int *argno)
{
  int64_t enc;
  int id, k;
  const IRLtCall *call;
  if (q->op != TCCIR_OP_FUNCPARAMVAL || !calls)
    return 0;
  enc = irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
  id = TCCIR_DECODE_CALL_ID(enc);
  k = TCCIR_DECODE_PARAM_IDX(enc);
  call = id >= 0 && id < calls->n ? &calls->v[id] : NULL;
  if (!call || !call->noted || (k -= call->implicit) < 0 || k >= 32 || k >= call->nparams)
    return 0;
  *callee = call->callee;
  *argno = k + 1;
  return (call->out >> k) & 1 ? 1 : (call->outmaybe >> k) & 1 ? 3 : (call->yread >> k) & 1 ? 2 : 0;
}

/* NAME, declared `= undefined`, goes to a parameter that may read it while
   it may have no value */
static void un_report_param(const char *name, int may, int line, int callee, int argno)
{
  tcc_warning_c(warn_lifetime)("%i:'%s' %s no value yet where it goes to parameter %d of '%s', which may read "
                               "it: write it first, or the parameter should say 'out'",
                               line, name, may ? "may have" : "has", argno,
                               callee ? get_tok_str(callee, NULL) : "the function");
}

/* ASSIGN / STORE q binds its src1 to an inlined callee's `out` parameter
   (MAYBE 0), or its `?out` one (MAYBE 1): un_outparam has two bits a VAR */
static int un_bind_kind(UnCtx *c, IRQuadCompact *q, IROperand dest, int maybe)
{
  int32_t dv;
  int pos;
  if ((q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_STORE) || !c->ir->un_outparam || irop_is_none(dest) ||
      !irop_dest_defines_vreg(dest) || (dv = irop_get_vreg(dest)) < 0 || TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_VAR)
    return 0;
  pos = 2 * TCCIR_DECODE_VREG_POSITION(dv) + maybe;
  return pos < c->ir->un_outparam_words * 32 && ((c->ir->un_outparam[pos >> 5] >> (pos & 31)) & 1);
}

static int un_out_bind(UnCtx *c, IRQuadCompact *q, IROperand dest)
{
  return un_bind_kind(c, q, dest, 0);
}

/* ASSIGN / STORE q binds its src1 to an inlined callee's yasc parameter that
   may read it: returns 2 (like un_param_kind) with *callee and *argno set,
   else 0. */
static int un_inparam_kind(TCCIRState *ir, IRQuadCompact *q, IROperand dest, int *callee, int *argno)
{
  int32_t dv;
  if ((q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_STORE) || !ir->un_nb_inparam || irop_is_none(dest) ||
      !irop_dest_defines_vreg(dest) || (dv = irop_get_vreg(dest)) < 0 ||
      TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_VAR)
    return 0;
  for (int p = 0; p < ir->un_nb_inparam; p++)
    if (ir->un_inparam[3 * p] == dv && ir->un_inparam[3 * p + 2] > 0)
    {
      *callee = ir->un_inparam[3 * p + 1];
      *argno = ir->un_inparam[3 * p + 2];
      return 2;
    }
  return 0;
}

/* the yasc variable (any chunk) whose address OP is, directly (&v, or LEA's
   src1 when LEA is set) or through a temp that holds it; -1 none */
static int un_addr_var(UnCtx *c, IRQuadCompact *q, IROperand op, int lea)
{
  int32_t vreg;
  int pos, v;
  if (irop_is_none(op) || (vreg = irop_get_vreg(op)) < 0)
    return -1;
  pos = TCCIR_DECODE_VREG_POSITION(vreg);
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
    return c->tvar && pos < c->ntemp && !op.is_lval ? c->tvar[pos] : -1;
  if (TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_VAR || pos >= c->nmap || (v = c->map[pos]) < 0 ||
      !c->ir->un_vars[v].yinit)
    return -1;
  return lt_is_addr(op) || (lea && lt_lea_of_local(q, op)) ? v : -1;
}

/* the chunk bit of variable v, 0 if it is in another chunk */
static uint32_t un_var_bit(UnCtx *c, int v)
{
  return v >= c->base && v < c->base + 32 ? 1u << (v - c->base) : 0;
}

/* yasc: an instruction that takes a variable's address -- or passes it to an
   `out` parameter, which sets it.  1 when it handled the instruction. */
static int un_addr_insn(UnCtx *c, IRQuadCompact *q, IROperand dest, IROperand src1)
{
  int v, callee = 0, argno = 0;
  uint32_t bit;
  if (!c->tvar)
    return 0;
  /* t = &v: an address only for `out` parameters waits for them */
  if ((q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ASSIGN) && !irop_is_none(dest) && irop_dest_defines_vreg(dest) &&
      irop_get_vreg(dest) >= 0 && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) == TCCIR_VREG_TYPE_TEMP)
  {
    int t = TCCIR_DECODE_VREG_POSITION(irop_get_vreg(dest));
    if (t >= c->ntemp || (v = c->tvar[t]) < 0 || un_addr_var(c, q, src1, q->op == TCCIR_OP_LEA) != v)
      return 0;
    /* an address that only goes to `out` / `?out` parameters (or is stored
       through) needs no value; an `= undefined` one that only goes to
       parameters is checked where it goes */
    if ((bit = un_var_bit(c, v)))
    {
      if (c->tuse[t] & (c->ir->un_vars[v].yundef ? 2 : ~(1 | 8)))
      {
        const IRLtVar *var = &c->ir->un_vars[v];
        if (var->yundef)
        {
          if ((c->u & bit) && c->report && !var->silent)
            tcc_warning_c(warn_lifetime)("%i:the address of '%s' is taken where it may have no value: set it first or "
                                         "pass it to an 'out' parameter",
                                         q->line_num, get_tok_str(var->tok, NULL));
          c->u &= ~bit;
          c->s |= bit;
        }
        else
          un_addr(c, bit, v, q->line_num);
      }
      else if (c->ir->un_vars[v].yundef && (c->tuse[t] & 16))
        c->u &= ~bit, c->s |= bit;
    }
    return 1;
  }
  /* p = &v (direct to a pointer variable): an `= undefined` v escaped without
     going to a yasc parameter */
  if ((q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ASSIGN) && !irop_is_none(dest) && irop_dest_defines_vreg(dest) &&
      irop_get_vreg(dest) >= 0 && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) == TCCIR_VREG_TYPE_VAR &&
      !un_out_bind(c, q, dest) && !un_bind_kind(c, q, dest, 1) &&
      un_inparam_kind(c->ir, q, dest, &callee, &argno) != 2 && (v = un_addr_var(c, q, src1, q->op == TCCIR_OP_LEA)) >= 0)
  {
    if ((bit = un_var_bit(c, v)))
    {
      const IRLtVar *var = &c->ir->un_vars[v];
      if (var->yundef)
      {
        if ((c->u & bit) && c->report && !var->silent)
          tcc_warning_c(warn_lifetime)("%i:the address of '%s' is taken where it may have no value: set it first or "
                                       "pass it to an 'out' parameter",
                                       q->line_num, get_tok_str(var->tok, NULL));
        c->u &= ~bit;
        c->s |= bit;
      }
      else
        un_addr(c, bit, v, q->line_num);
    }
    return 1;
  }
  /* *t = value with t = &v (__builtin_add_overflow's result): a store to v */
  if (q->op == TCCIR_OP_STORE && !irop_is_none(dest) && dest.is_lval && (v = un_addr_var(c, q, dest, 0)) < 0 &&
      irop_get_vreg(dest) >= 0 && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) == TCCIR_VREG_TYPE_TEMP &&
      TCCIR_DECODE_VREG_POSITION(irop_get_vreg(dest)) < c->ntemp &&
      (v = c->tvar[TCCIR_DECODE_VREG_POSITION(irop_get_vreg(dest))]) >= 0)
  {
    un_read(c, src1, q->line_num);
    if ((bit = un_var_bit(c, v)))
    {
      c->u &= ~bit;
      c->s |= bit;
    }
    return 1;
  }
  /* &v to a parameter that may read it: an `= undefined` v needs a value by now */
  if ((un_param_kind(c->ir, c->calls, q, &callee, &argno) == 2 ||
       un_inparam_kind(c->ir, q, dest, &callee, &argno) == 2) &&
      (v = un_addr_var(c, q, src1, 0)) >= 0)
  {
    if ((bit = un_var_bit(c, v)))
    {
      const IRLtVar *var = &c->ir->un_vars[v];
      if (!var->yundef)
        un_addr(c, bit, v, q->line_num);
      else
      {
        if ((c->u & bit) && c->report && !var->silent)
          un_report_param(get_tok_str(var->tok, NULL), (c->s & bit) != 0, q->line_num, callee, argno);
        c->u &= ~bit;
        c->s |= bit;
      }
    }
    return 1;
  }
  /* &v to a `?out` parameter: never read, maybe set -- v needs no value
     before it and may still have none after it */
  if ((un_param_kind(c->ir, c->calls, q, &callee, &argno) == 3 || un_bind_kind(c, q, dest, 1)) &&
      (v = un_addr_var(c, q, src1, 0)) >= 0)
  {
    if ((bit = un_var_bit(c, v)))
      c->s |= bit;
    return q->op == TCCIR_OP_FUNCPARAMVAL;
  }
  /* &v to an `out` parameter (a call's, or an inlined callee's): set */
  if ((un_out_arg(c, q) || un_out_bind(c, q, dest)) && (v = un_addr_var(c, q, src1, 0)) >= 0)
  {
    if ((bit = un_var_bit(c, v)))
    {
      c->u &= ~bit;
      c->s |= bit;
    }
    return q->op == TCCIR_OP_FUNCPARAMVAL;
  }
  return 0;
}

/* declarations before instruction i: those variables are uninitialised
   (again, for one declared in a loop body).  When after_only is set (a
   backward or self edge), apply only declarations written after the target
   block's label so a variable declared before a loop header keeps its writes. */
static void un_declare(UnCtx *c, int i, int after_only, uint32_t *u, uint32_t *s)
{
  for (int k = c->ev_first[i]; k < c->ev_first[i + 1]; k++)
  {
    int ev = c->ir->un_events[k].var;
    if (ev >= c->base && ev < c->base + 32 && (!after_only || c->ir->un_events[k].after_label))
    {
      *u |= 1u << (ev - c->base);
      *s &= ~(1u << (ev - c->base));
    }
  }
}

/* The declarations at a block's first instruction are applied on the edges
   into it from code written before them (un_edge), not here: a loop header
   right after `int x;` would otherwise forget, on every back edge, what the
   body stored. */
static void un_block(UnCtx *c, int b)
{
  TCCIRState *ir = c->ir;
  IRBasicBlock *bb = &c->cfg->blocks[b];
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    int v;
    uint32_t bit;
    if (i > bb->start_idx)
      un_declare(c, i, 0, &c->u, &c->s);
    if (un_addr_insn(c, q, dest, cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none()))
      continue;
    if (cfg->has_src1)
      un_read(c, tcc_ir_op_get_src1(ir, q), q->line_num);
    if (cfg->has_src2)
      un_read(c, tcc_ir_op_get_src2(ir, q), q->line_num);
    if (irop_is_none(dest))
      continue;
    if (!irop_dest_defines_vreg(dest))
      un_read(c, dest, q->line_num);
    else if ((bit = un_bit(c, dest, &v)))
    {
      c->u &= ~bit;
      c->s |= bit;
    }
  }
}

/* before the lifetime check frees its variables: which VARs are inlined
   callees' `out` parameters (&v bound to one sets v), and `?out` ones (may) */
static void un_note_outparams(TCCIRState *ir)
{
  int any = 0;
  for (int v = 0; v < ir->un_nb_vars && !any; v++)
    any = ir->un_vars[v].yinit;
  if (!any && !ir->un_nb_aggs)
    return;
  for (int i = 0; i < ir->lt_nb_vars; i++)
  {
    const IRLtVar *lv = &ir->lt_vars[i];
    int pos;
    if (lv->arg_index < 0 || TCCIR_DECODE_VREG_TYPE(lv->vreg) != TCCIR_VREG_TYPE_VAR)
      continue;
    if (lv->arg_report)
    {
      ir->un_inparam = lt_grow(ir->un_inparam, ir->un_nb_inparam, 3 * sizeof(int32_t));
      ir->un_inparam[3 * ir->un_nb_inparam] = lv->vreg;
      ir->un_inparam[3 * ir->un_nb_inparam + 1] = lv->arg_callee;
      ir->un_inparam[3 * ir->un_nb_inparam + 2] = lv->yread_arg ? lv->arg_index + 1 : -1;
      ir->un_nb_inparam++;
    }
    if (!any || !lv->outarg)
      continue;
    pos = 2 * TCCIR_DECODE_VREG_POSITION(lv->vreg) + (lv->out_maybe != 0);
    if (pos >= ir->un_outparam_words * 32)
    {
      int words = pos / 32 + 1;
      ir->un_outparam = tcc_realloc(ir->un_outparam, words * sizeof(uint32_t));
      memset(ir->un_outparam + ir->un_outparam_words, 0, (words - ir->un_outparam_words) * sizeof(uint32_t));
      ir->un_outparam_words = words;
    }
    ir->un_outparam[pos >> 5] |= 1u << (pos & 31);
  }
}

static void un_check(TCCIRState *ir, const LtCalls *calls)
{
  UnCtx c;
  int nv = ir->un_nb_vars, n = ir->next_instruction_index;
  memset(&c, 0, sizeof c);
  c.ir = ir;
  c.calls = calls;
  if (!n)
    goto done;

  for (int v = 0; v < nv; v++)
  {
    int pos = TCCIR_DECODE_VREG_POSITION(ir->un_vars[v].vreg);
    if (pos >= c.nmap)
      c.nmap = pos + 1;
  }
  c.map = tcc_malloc((c.nmap + 1) * sizeof(int32_t));
  memset(c.map, 0xff, (c.nmap + 1) * sizeof(int32_t));
  for (int v = 0; v < nv; v++)
    if (ir->un_vars[v].yinit || !lt_vreg_addrtaken(ir, ir->un_vars[v].vreg))
      c.map[TCCIR_DECODE_VREG_POSITION(ir->un_vars[v].vreg)] = v;

  /* a variable whose address is taken may be set through it -- in yasc it
     must have a value where its address is taken (un_addr), unless the
     address only goes to `out` parameters */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand ops[3];
    int nops = 0;
    if (cfg->has_dest)
      ops[nops++] = tcc_ir_op_get_dest(ir, q);
    if (cfg->has_src1)
      ops[nops++] = tcc_ir_op_get_src1(ir, q);
    if (cfg->has_src2)
      ops[nops++] = tcc_ir_op_get_src2(ir, q);
    for (int k = 0; k < nops; k++)
    {
      int32_t vreg = irop_get_vreg(ops[k]);
      int pos;
      int addr = lt_is_addr(ops[k]) || (k == nops - 1 - cfg->has_src2 && cfg->has_src1 && lt_lea_of_local(q, ops[k]));
      if (!irop_is_none(ops[k]) && vreg >= 0 && addr && TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR &&
          (pos = TCCIR_DECODE_VREG_POSITION(vreg)) < c.nmap && c.map[pos] >= 0 && !ir->un_vars[c.map[pos]].yinit)
        c.map[pos] = -1;
    }
  }

  /* yasc: the temps holding a variable's address, and where they go */
  for (int v = 0; v < nv && !c.tvar; v++)
    if (ir->un_vars[v].yinit && c.map[TCCIR_DECODE_VREG_POSITION(ir->un_vars[v].vreg)] == v)
    {
      c.ntemp = ir->next_temporary_variable;
      c.tvar = tcc_malloc((c.ntemp + 1) * sizeof(int32_t));
      memset(c.tvar, 0xff, (c.ntemp + 1) * sizeof(int32_t));
      c.tuse = tcc_mallocz(c.ntemp + 1);
    }
  if (c.tvar)
  {
    uint8_t *ndef = tcc_mallocz(c.ntemp + 1);
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *cfg = &irop_config[q->op];
      IROperand d = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      int32_t dv;
      int t, v;
      if (irop_is_none(d) || !irop_dest_defines_vreg(d) || (dv = irop_get_vreg(d)) < 0 ||
          TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_TEMP || (t = TCCIR_DECODE_VREG_POSITION(dv)) >= c.ntemp)
        continue;
      if (ndef[t] < 2)
        ndef[t]++;
      if ((q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ASSIGN) && cfg->has_src1 &&
          (v = un_addr_var(&c, q, tcc_ir_op_get_src1(ir, q), q->op == TCCIR_OP_LEA)) >= 0)
        c.tvar[t] = v;
    }
    for (int t = 0; t < c.ntemp; t++)
      if (ndef[t] > 1)
        c.tvar[t] = -1;
    tcc_free(ndef);
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *cfg = &irop_config[q->op];
      IROperand d = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      IROperand ops[3];
      int nops = 0;
      if (cfg->has_src1)
        ops[nops++] = tcc_ir_op_get_src1(ir, q);
      if (cfg->has_src2)
        ops[nops++] = tcc_ir_op_get_src2(ir, q);
      if (!irop_is_none(d) && !irop_dest_defines_vreg(d))
        ops[nops++] = d;
      for (int k = 0; k < nops; k++)
      {
        int32_t vr = irop_is_none(ops[k]) ? -1 : irop_get_vreg(ops[k]);
        int t;
        if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || (t = TCCIR_DECODE_VREG_POSITION(vr)) >= c.ntemp ||
            c.tvar[t] < 0)
          continue;
        int callee, argno;
        /* 1: it only goes to `out` parameters, or is stored through; 4: to a
           parameter that may read it (checked there for an `= undefined` one);
           8: to a `?out` one (maybe set there); 16: to a varargs or regular C
           parameter (where `= undefined` vouches) */
        c.tuse[t] |= (k == 0 && cfg->has_src1 && !ops[k].is_lval && (un_out_arg(&c, q) || un_out_bind(&c, q, d))) ||
                             (k == nops - 1 && q->op == TCCIR_OP_STORE && !irop_is_none(d) && !irop_dest_defines_vreg(d) &&
                              ops[k].is_lval)
                         ? 1
                     : k == 0 && cfg->has_src1 && !ops[k].is_lval &&
                             (un_param_kind(ir, calls, q, &callee, &argno) == 2 ||
                              un_inparam_kind(ir, q, d, &callee, &argno) == 2)
                         ? 4
                     : k == 0 && cfg->has_src1 && !ops[k].is_lval &&
                             (un_param_kind(ir, calls, q, &callee, &argno) == 3 || un_bind_kind(&c, q, d, 1))
                         ? 8
                     : k == 0 && cfg->has_src1 && !ops[k].is_lval && q->op == TCCIR_OP_FUNCPARAMVAL
                         ? 16
                         : 2;
      }
    }
  }

  c.cfg = tcc_ir_cfg_build(ir);
  if (!c.cfg)
    goto done;
  tcc_ir_cfg_compute_rpo(c.cfg);
  int nb = c.cfg->num_blocks;

  for (int k = 0; k < ir->un_nb_events; k++)
    if (ir->un_events[k].idx > n)
      ir->un_events[k].idx = n;
  lt_sort_events(ir->un_events, ir->un_nb_events);
  c.ev_first = tcc_mallocz((n + 2) * sizeof(int));
  for (int k = 0; k < ir->un_nb_events; k++)
    c.ev_first[ir->un_events[k].idx + 1]++;
  for (int i = 0; i <= n; i++)
    c.ev_first[i + 1] += c.ev_first[i];

  uint32_t *in_u = tcc_malloc(nb * sizeof(uint32_t)), *in_s = tcc_malloc(nb * sizeof(uint32_t));
  uint8_t *reached = tcc_malloc(nb);
  tcc_state->diag_noabort++;
  for (c.base = 0; c.base < nv; c.base += 32)
  {
    memset(in_u, 0, nb * sizeof(uint32_t));
    memset(in_s, 0, nb * sizeof(uint32_t));
    memset(reached, 0, nb);
    reached[0] = 1;
    un_declare(&c, c.cfg->blocks[0].start_idx, 0, &in_u[0], &in_s[0]);
    c.report = 0;
    for (int changed = 1; changed;)
    {
      changed = 0;
      for (int r = 0; r < c.cfg->rpo_count; r++)
      {
        int b = c.cfg->rpo_order[r];
        IRBasicBlock *bb = &c.cfg->blocks[b];
        if (!reached[b])
          continue;
        c.u = in_u[b];
        c.s = in_s[b];
        un_block(&c, b);
        for (int k = 0; k < bb->num_succs; k++)
        {
          int t = bb->succs[k];
          uint32_t eu = c.u, es = c.s;
          /* a forward edge passes all declarations at the target's start; a
             backward/self edge passes only those written after its label */
          un_declare(&c, c.cfg->blocks[t].start_idx, c.cfg->blocks[t].start_idx <= bb->start_idx, &eu, &es);
          uint32_t nu = in_u[t] | eu, ns = in_s[t] | es;
          if (nu != in_u[t] || ns != in_s[t] || !reached[t])
            in_u[t] = nu, in_s[t] = ns, reached[t] = 1, changed = 1;
        }
      }
    }
    c.report = 1;
    for (int b = 0; b < nb; b++)
      if (reached[b])
      {
        c.u = in_u[b];
        c.s = in_s[b];
        un_block(&c, b);
      }
  }
  tcc_state->diag_noabort--;
  tcc_free(in_u);
  tcc_free(in_s);
  tcc_free(reached);
  tcc_ir_cfg_free(c.cfg);
done:
  tcc_free(c.ev_first);
  tcc_free(c.map);
  tcc_free(c.tvar);
  tcc_free(c.tuse);
  un_free_records(ir);
}

/* ------------------------------------------------------------------------ */
/* yasc: arrays, structs and unions declared `= undefined`.  A store into one
 * (an element, a member, the whole of it), or its address to an `out`
 * parameter, writes it; a load from it, or its address to a parameter that
 * may read it (in, inout), before anything was written there is an error.
 * Any write counts for the whole object: which bytes are set is not followed,
 * and only a definite case is reported -- nothing written on any path there.
 * A "may" would be every array a counted loop fills (`for (i = 0; i < N;
 * i++) a[i] = ...`: the flow sees the path that skips the loop).
 * Where the address goes anywhere else (a regular-C function, varargs, a
 * variable, memory), the check stops following it, as for a scalar. */

typedef struct UnAggCtx
{
  TCCIRState *ir;
  const LtCalls *calls;
  int base, n;    /* the objects of this chunk: [base, base + n) */
  int32_t *tagg;  /* temp position -> the object whose address (+ offset) it holds, -1 */
  int ntemp;
  int report;
  uint32_t u, s;  /* may have no value yet / may have one */
} UnAggCtx;

/* the object (of any chunk) whose frame slot holds frame offset fo, -1 none */
static int ua_of_off(const TCCIRState *ir, int fo)
{
  for (int a = 0; a < ir->un_nb_aggs; a++)
    if (ir->un_aggs[a].size > 0 && fo >= ir->un_aggs[a].off && fo < ir->un_aggs[a].off + ir->un_aggs[a].size)
      return a;
  return -1;
}

static int ua_stackoff(IROperand op)
{
  return !irop_is_none(op) && irop_get_tag(op) == IROP_TAG_STACKOFF && irop_is_local(op) && !irop_is_llocal(op) &&
         !op.is_param && irop_get_vreg(op) < 0;
}

/* memory of an object named in place (StackLoc[off]), or through a temp
   holding its address (*t); -1 none */
static int ua_mem(UnAggCtx *c, IROperand op)
{
  int32_t vr;
  int t;
  if (irop_is_none(op) || !op.is_lval)
    return -1;
  if (ua_stackoff(op))
    return ua_of_off(c->ir, irop_get_stack_offset(op));
  vr = irop_get_vreg(op);
  if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && (t = TCCIR_DECODE_VREG_POSITION(vr)) < c->ntemp)
    return c->tagg[t];
  return -1;
}

/* an object's address: &s (+ off) in place, LEA of it, or a temp holding it; -1 none */
static int ua_addr(UnAggCtx *c, const IRQuadCompact *q, IROperand op)
{
  int32_t vr;
  int t;
  if (irop_is_none(op))
    return -1;
  if (ua_stackoff(op) && (lt_is_addr(op) || (q && lt_lea_of_local(q, op))))
    return ua_of_off(c->ir, irop_get_stack_offset(op));
  vr = irop_get_vreg(op);
  if (!op.is_lval && vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP &&
      (t = TCCIR_DECODE_VREG_POSITION(vr)) < c->ntemp)
    return c->tagg[t];
  return -1;
}

static uint32_t ua_bit(UnAggCtx *c, int a)
{
  return a >= c->base && a < c->base + c->n ? 1u << (a - c->base) : 0;
}

static void ua_set(UnAggCtx *c, int a)
{
  uint32_t bit = ua_bit(c, a);
  c->u &= ~bit;
  c->s |= bit;
}

/* read where nothing was written to it on any path? reported once, then it
   counts as set */
static void ua_read(UnAggCtx *c, int a, int line)
{
  uint32_t bit = ua_bit(c, a);
  if (!bit)
    return;
  if ((c->u & bit) && !(c->s & bit) && c->report && !c->ir->un_aggs[a].silent)
    tcc_warning_c(warn_lifetime)("%i:'%s' is read before anything is written to it (it is declared '= undefined')",
                                 line, get_tok_str(c->ir->un_aggs[a].tok, NULL));
  ua_set(c, a);
}

/* the declarations before instruction i: those objects have no value (again).
   When after_only is set (a backward or self edge), apply only declarations
   written after the target block's label. */
static void ua_declare(UnAggCtx *c, int i, int after_only, uint32_t *u, uint32_t *s)
{
  for (int a = c->base; a < c->base + c->n; a++)
    if (c->ir->un_aggs[a].idx == i && c->ir->un_aggs[a].size > 0 && (!after_only || c->ir->un_aggs[a].after_label))
    {
      *u |= 1u << (a - c->base);
      *s &= ~(1u << (a - c->base));
    }
}

/* q derives temp dest from an object's address (t = &s, t = u + k): no event */
static int ua_derives(UnAggCtx *c, const IRQuadCompact *q, IROperand dest)
{
  int32_t vr;
  int t;
  if (irop_is_none(dest) || !irop_dest_defines_vreg(dest) || (vr = irop_get_vreg(dest)) < 0 ||
      TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || (t = TCCIR_DECODE_VREG_POSITION(vr)) >= c->ntemp)
    return 0;
  return c->tagg[t] >= 0 && (q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_ADD ||
                             q->op == TCCIR_OP_SUB);
}

static void ua_block(UnAggCtx *c, const IRCFG *cfg, int b)
{
  TCCIRState *ir = c->ir;
  const IRBasicBlock *bb = &cfg->blocks[b];
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *rc = &irop_config[q->op];
    IROperand dest = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src[2];
    int a, callee = 0, argno = 0;
    src[0] = rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    src[1] = rc->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    if (i > bb->start_idx)
      ua_declare(c, i, 0, &c->u, &c->s);
    /* its address as an argument: `out` writes it, a parameter that may read
       it needs a value, anything else stops following it */
    if (q->op == TCCIR_OP_FUNCPARAMVAL && (a = ua_addr(c, q, src[0])) >= 0)
    {
      int kind = un_param_kind(ir, c->calls, q, &callee, &argno);
      uint32_t bit = ua_bit(c, a);
      if (kind == 2 && bit && (c->u & bit) && !(c->s & bit) && c->report && !ir->un_aggs[a].silent)
        un_report_param(get_tok_str(ir->un_aggs[a].tok, NULL), 0, q->line_num, callee, argno);
      ua_set(c, a);
      continue;
    }
    /* binding its address to an inlined callee's parameter: as for a call */
    if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE) && ir->un_nb_inparam && !irop_is_none(dest) &&
        irop_dest_defines_vreg(dest) && (a = ua_addr(c, q, src[0])) >= 0)
    {
      int32_t dv = irop_get_vreg(dest);
      for (int p = 0; p < ir->un_nb_inparam; p++)
        if (ir->un_inparam[3 * p] == dv)
        {
          uint32_t bit = ua_bit(c, a);
          int pno = ir->un_inparam[3 * p + 2];
          if (pno > 0 && bit && (c->u & bit) && !(c->s & bit) && c->report && !ir->un_aggs[a].silent)
            un_report_param(get_tok_str(ir->un_aggs[a].tok, NULL), 0, q->line_num, ir->un_inparam[3 * p + 1], pno);
          ua_set(c, a);
          goto next_insn;
        }
    }
    if (ua_derives(c, q, dest))
      continue;
    /* A difference of two addresses is an integer: it neither derives an
     * address nor lets either object escape. */
    if (q->op == TCCIR_OP_SUB && ua_addr(c, NULL, src[0]) >= 0 && ua_addr(c, NULL, src[1]) >= 0)
      continue;
    for (int k = 0; k < 2; k++)
    {
      if ((a = ua_mem(c, src[k])) >= 0)
        ua_read(c, a, q->line_num);
      else if ((a = ua_addr(c, q, src[k])) >= 0)
        ua_set(c, a); /* the address goes somewhere this does not follow */
    }
    if (irop_is_none(dest) || irop_dest_defines_vreg(dest))
      continue;
    /* a store into it writes it */
    if ((a = ua_mem(c, dest)) >= 0)
      ua_set(c, a);
  next_insn:;
  }
}

static void un_agg_check(TCCIRState *ir, const LtCalls *calls)
{
  UnAggCtx c;
  IRCFG *cfg;
  int n = ir->next_instruction_index, na = ir->un_nb_aggs;
  memset(&c, 0, sizeof c);
  c.ir = ir;
  c.calls = calls;
  if (!n)
    goto done;
  /* two objects in one slot (sibling scopes): neither is followed */
  for (int a = 0; a < na; a++)
    for (int b = a + 1; b < na; b++)
      if (ir->un_aggs[a].off < ir->un_aggs[b].off + ir->un_aggs[b].size &&
          ir->un_aggs[b].off < ir->un_aggs[a].off + ir->un_aggs[a].size)
        ir->un_aggs[a].size = ir->un_aggs[b].size = 0;
  for (int a = 0; a < na; a++)
    if (ir->un_aggs[a].idx > n)
      ir->un_aggs[a].idx = n;

  /* the temps holding an object's address, plus an offset: each defined once */
  c.ntemp = ir->next_temporary_variable;
  c.tagg = tcc_malloc((c.ntemp + 1) * sizeof(int32_t));
  memset(c.tagg, 0xff, (c.ntemp + 1) * sizeof(int32_t));
  {
    uint8_t *ndef = tcc_mallocz(c.ntemp + 1);
    for (int pass = 0; pass < 2; pass++)
      for (int i = 0; i < n; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        const IRRegistersConfig *rc = &irop_config[q->op];
        IROperand d = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
        int32_t dv;
        int t, a = -1;
        if (irop_is_none(d) || !irop_dest_defines_vreg(d) || (dv = irop_get_vreg(d)) < 0 ||
            TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_TEMP || (t = TCCIR_DECODE_VREG_POSITION(dv)) >= c.ntemp)
          continue;
        if (!pass && ndef[t] < 2)
          ndef[t]++;
        if ((q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ASSIGN) && rc->has_src1)
          a = ua_addr(&c, q, tcc_ir_op_get_src1(ir, q));
        else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && rc->has_src1 && rc->has_src2)
        {
          int a1 = ua_addr(&c, NULL, tcc_ir_op_get_src1(ir, q));
          int a2 = ua_addr(&c, NULL, tcc_ir_op_get_src2(ir, q));
          a = a1 >= 0 && a2 < 0 ? a1 : (q->op == TCCIR_OP_ADD && a2 >= 0 && a1 < 0) ? a2 : -1;
        }
        if (a >= 0 && ndef[t] == 1)
          c.tagg[t] = a;
      }
    tcc_free(ndef);
  }

  cfg = tcc_ir_cfg_build(ir);
  if (!cfg)
    goto done;
  tcc_ir_cfg_compute_rpo(cfg);
  {
    int nb = cfg->num_blocks;
    uint32_t *in_u = tcc_malloc(nb * sizeof(uint32_t)), *in_s = tcc_malloc(nb * sizeof(uint32_t));
    uint8_t *reached = tcc_malloc(nb);
    tcc_state->diag_noabort++;
    for (c.base = 0; c.base < na; c.base += 32)
    {
      c.n = na - c.base < 32 ? na - c.base : 32;
      memset(in_u, 0, nb * sizeof(uint32_t));
      memset(in_s, 0, nb * sizeof(uint32_t));
      memset(reached, 0, nb);
      reached[0] = 1;
      ua_declare(&c, cfg->blocks[0].start_idx, 0, &in_u[0], &in_s[0]);
      c.report = 0;
      for (int changed = 1; changed;)
      {
        changed = 0;
        for (int r = 0; r < cfg->rpo_count; r++)
        {
          int b = cfg->rpo_order[r];
          const IRBasicBlock *bb = &cfg->blocks[b];
          if (!reached[b])
            continue;
          c.u = in_u[b];
          c.s = in_s[b];
          ua_block(&c, cfg, b);
          for (int k = 0; k < bb->num_succs; k++)
          {
            int t = bb->succs[k];
            uint32_t eu = c.u, es = c.s;
            /* a forward edge passes all declarations at the target's start; a
               backward/self edge passes only those written after its label */
            ua_declare(&c, cfg->blocks[t].start_idx, cfg->blocks[t].start_idx <= bb->start_idx, &eu, &es);
            uint32_t nu = in_u[t] | eu, ns = in_s[t] | es;
            if (nu != in_u[t] || ns != in_s[t] || !reached[t])
              in_u[t] = nu, in_s[t] = ns, reached[t] = 1, changed = 1;
          }
        }
      }
      c.report = 1;
      for (int b = 0; b < nb; b++)
        if (reached[b])
        {
          c.u = in_u[b];
          c.s = in_s[b];
          ua_block(&c, cfg, b);
        }
    }
    tcc_state->diag_noabort--;
    tcc_free(in_u);
    tcc_free(in_s);
    tcc_free(reached);
  }
  tcc_ir_cfg_free(cfg);
done:
  tcc_free(c.tagg);
  tcc_free(ir->un_aggs);
  ir->un_aggs = NULL;
  ir->un_nb_aggs = 0;
}

/* ------------------------------------------------------------------------ */
/* -Wreturn-local-addr: `return &x;`, `return buf;`, `return &s.m;`,
 * `return &a[2];`, a compound literal -- an address in this call's frame,
 * gone when it returns.  The frontend has already put &x into a temp, so this
 * reads the raw IR: one walk, a temp holding a frame address (that address
 * plus an offset too, or the result of a call that borrows from an argument
 * given one: `return f(buf);`) reaching RETURNVALUE.  A pointer variable
 * holding one is lt_dangling_check's. */

static void lt_return_local_check(TCCIRState *ir, const LtCalls *calls)
{
  int n = ir->next_instruction_index, nt = ir->next_temporary_variable;
  int32_t *frame;
  uint8_t *callfr;
  if (!n)
    return;
  /* temp position -> holds a frame address: 1 straight, 2 + call id through
     that call's result */
  frame = tcc_mallocz((nt + 1) * sizeof(int32_t));
  callfr = tcc_mallocz(calls->n + 1); /* call id -> an argument its result borrows from is one */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    int f1 = 0, f2 = 0, id;
    for (int k = 0; k < 2; k++)
    {
      IROperand op = k ? src2 : src1;
      int32_t vreg;
      int f = 0;
      if (irop_is_none(op))
        continue;
      if (lt_is_addr(op) || (!k && lt_lea_of_local(q, op)) || (!k && lt_alloca_load(ir, op)))
        f = 1;
      else if ((vreg = irop_get_vreg(op)) >= 0 && TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP &&
               irop_is_vreg_value(op) && TCCIR_DECODE_VREG_POSITION(vreg) < nt)
        f = frame[TCCIR_DECODE_VREG_POSITION(vreg)];
      if (k)
        f2 = f;
      else
        f1 = f;
    }
    if (q->op == TCCIR_OP_RETURNVALUE && f1 == 1)
      tcc_warning_c(warn_return_local_addr)("%i:'%s' returns the address of a local variable", q->line_num,
                                            funcname);
    else if (q->op == TCCIR_OP_RETURNVALUE && f1 >= 2)
    {
      int callee = calls->v[f1 - 2].callee;
      tcc_warning_c(warn_return_local_addr)("%i:'%s' returns the address of a local variable (through the result of "
                                            "%s%s%s)", q->line_num, funcname, callee ? "'" : "",
                                            callee ? get_tok_str(callee, NULL) : "a call", callee ? "'" : "");
    }
    if (q->op == TCCIR_OP_FUNCPARAMVAL && f1 && (id = lt_borrowed_arg(ir, calls, src2)) >= 0)
      callfr[id] = 1;
    if (!irop_is_none(dest) && irop_dest_defines_vreg(dest) &&
        TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) == TCCIR_VREG_TYPE_TEMP &&
        TCCIR_DECODE_VREG_POSITION(irop_get_vreg(dest)) < nt)
    {
      int f = 0;
      if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA || (q->op == TCCIR_OP_LOAD && lt_alloca_load(ir, src1)))
        f = f1;
      else if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
        f = f1 ? f1 : q->op == TCCIR_OP_ADD ? f2 : 0;
      else if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2 && (id = lt_call_id(ir, calls, src2)) >= 0 &&
               (callfr[id] || calls->v[id].frame))
        f = 2 + id;
      {
        int32_t dp = TCCIR_DECODE_VREG_POSITION(irop_get_vreg(dest));
        /* Keep any frame-address provenance across ternary merge arms. */
        if (f && (!frame[dp] || f == 1))
          frame[dp] = f;
      }
    }
  }
  tcc_free(frame);
  tcc_free(callfr);
}

/* ------------------------------------------------------------------------ */
/* -Wdangling-pointer, and -Wreturn-local-addr through a variable: a pointer
 * variable holding an address in this call's frame -- `p = &x;`, `p = buf;`
 * -- returned, or stored into a global or through a parameter, where it
 * outlives the function.  A bit per such variable (may hold a frame address),
 * forward over the raw-IR CFG, 32 variables at a time. */

int tcc_ir_dp_wanted(void)
{
  TCCState *s1 = tcc_state;
  return tcc_state->ir && !s1->warn_none && ((s1->warn_dangling_pointer | s1->warn_return_local_addr) & WARN_ON);
}

void tcc_ir_dp_add_frame_name(TCCIRState *ir, Sym *sym)
{
  if ((sym->v & SYM_FIELD) || (sym->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM || ir->dp_nb_fnames >= 1024)
    return;
  ir->dp_fnames = lt_grow(ir->dp_fnames, 2 * ir->dp_nb_fnames, sizeof(int32_t));
  ir->dp_fnames[2 * ir->dp_nb_fnames] = (int32_t)sym->c;
  ir->dp_fnames[2 * ir->dp_nb_fnames + 1] = sym->v;
  ir->dp_nb_fnames++;
}

void tcc_ir_dp_scope_vars(TCCIRState *ir, Sym *top, Sym *bottom, int start, int end)
{
  if (!ir || start < 0 || end <= start || end >= (1 << 26))
    return;
  for (Sym *s = top; s && s != bottom; s = s->prev)
  {
    if (s->vreg < 0 || TCCIR_DECODE_VREG_TYPE(s->vreg) != TCCIR_VREG_TYPE_VAR)
      continue;
    if ((s->v & SYM_FIELD) || (s->v & ~SYM_STRUCT) >= SYM_FIRST_ANOM || ir->dp_nb_vscopes >= 1024)
      continue;
    ir->dp_vscopes = lt_grow(ir->dp_vscopes, 4 * ir->dp_nb_vscopes, sizeof(int32_t));
    ir->dp_vscopes[4 * ir->dp_nb_vscopes] = s->vreg;
    ir->dp_vscopes[4 * ir->dp_nb_vscopes + 1] = s->v;
    ir->dp_vscopes[4 * ir->dp_nb_vscopes + 2] = start;
    ir->dp_vscopes[4 * ir->dp_nb_vscopes + 3] = end;
    ir->dp_nb_vscopes++;
  }
}

void tcc_ir_dp_add_alloca_slot(TCCIRState *ir, int32_t off)
{
  ir->dp_alloca_slots = lt_grow(ir->dp_alloca_slots, ir->dp_nb_alloca_slots, sizeof(int32_t));
  ir->dp_alloca_slots[ir->dp_nb_alloca_slots++] = off;
}

void tcc_ir_dp_add_name(TCCIRState *ir, int32_t vreg, Sym *sym)
{
  IRLtVar *v;
  ir->dp_names = lt_grow(ir->dp_names, ir->dp_nb_names, sizeof(IRLtVar));
  v = &ir->dp_names[ir->dp_nb_names++];
  memset(v, 0, sizeof *v);
  v->vreg = vreg;
  v->tok = sym->v;
  v->silent = tcc_state->in_inline_expansion != 0;
}

static const IRLtVar *dp_name(TCCIRState *ir, int32_t vreg)
{
  for (int i = 0; i < ir->dp_nb_names; i++)
    if (ir->dp_names[i].vreg == vreg)
      return &ir->dp_names[i];
  return NULL;
}

/* temp flags, block-local: a kind, and in bits 8.. an index */
#define DP_FRAME 1  /* a frame address, straight from &x / an array */
#define DP_VIA 2    /* a frame address read from a followed variable (index: the variable) */
#define DP_PARAM 4  /* a parameter's pointer, or into what it points at (index: its position) */
#define DP_KIND 7
#define DP_OFVAR 0x10 /* with DP_FRAME: &v of a followed variable (index: the variable) */
#define DP_INDEX(f) ((f) >> 8)

/* Memory written with a frame address, followed like a variable: a global, or
   what a parameter points at -- reported when one may still be there as the
   function returns (`g = &x; use(); g = 0;` is fine) -- and a slot of this
   frame (`s.p = &x`), which only carries the address. */
enum
{
  DPL_NONE,
  DPL_GLOBAL,
  DPL_PARAM,
  DPL_SLOT,
  DPL_VAR,
};
#define DP_ANY_OFF INT32_MIN /* `garr[i]`: somewhere in the object */

typedef struct DpLoc
{
  uint8_t kind; /* DPL_* */
  uint8_t reported;
  Sym *sym;     /* DPL_GLOBAL */
  int32_t base; /* DPL_PARAM: its position; DPL_SLOT: the slot */
  int32_t off;  /* DPL_GLOBAL, DPL_PARAM: the offset, or DP_ANY_OFF */
  int line;     /* the store that left the frame address (reporting walk) */
} DpLoc;

typedef struct DpCtx
{
  TCCIRState *ir;
  IRCFG *cfg;
  int32_t *vars; /* the followed variables' vregs; then the globals (locs) */
  int nv, base, report;
  DpLoc *locs;
  int nlocs;
  uint32_t f;    /* walking a block: may hold a frame address */
  int ne_succ;   /* after a block: the successor where `p != &x` holds (-1 none) */
  uint32_t ne_clear; /* ... and the bit it clears there */
  uint32_t *tflag; /* temp position -> DP_* | var << 8 */
  uint32_t *tgen;
  uint32_t gen;
  int ntemps;
  const LtCalls *calls;
  uint32_t *callv; /* call id -> a frame address passed where its result borrows from (DP_* | var << 8) */
  Sym *func;
  int is_main;    /* its frame lasts as long as the program */
  DpLoc *taddr;   /* temp position -> the memory it points at (one def only) */
  int64_t *tkey;  /* temp position -> the object whose address it is (dp_key), 0 */
  int64_t *vkey;  /* followed item -> the one object it may point at: 0 none, -1 many */
  uint8_t *tvia;  /* followed item, a temp -> given a variable's value (`k ? p : q`) */
  int32_t *vparam; /* variable position -> 1 + the parameter it copies, -1 other values too */
  int nvparam;
  uint8_t *pdef; /* parameter position -> assigned somewhere */
  int npdef;
} DpCtx;

static int dp_var(DpCtx *c, int32_t vreg)
{
  for (int i = 0; i < c->nv; i++)
    if (c->vars[i] == vreg)
      return i;
  return -1;
}

static int dp_frame_source(const IRQuadCompact *q, IROperand op, int first)
{
  return !irop_is_none(op) && (lt_is_addr(op) || (first && lt_lea_of_local(q, op)));
}

/* a parameter's value: DP_PARAM with its position */
static uint32_t dp_param(int32_t vreg)
{
  return DP_PARAM | ((uint32_t)TCCIR_DECODE_VREG_POSITION(vreg) << 8);
}

static int dp_loc(DpCtx *c, IROperand dest, int add);

/* which object a frame address operand is the address of */
static int64_t dp_key(IROperand op)
{
  int32_t vreg = irop_get_vreg(op);
  return vreg >= 0 ? ((int64_t)1 << 40) + vreg : ((int64_t)2 << 40) + (uint32_t)irop_get_stack_offset(op);
}

static int dp_temp(const DpCtx *c, int32_t vreg)
{
  if (vreg < 0 || TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_TEMP)
    return -1;
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  return pos < c->ntemps ? pos : -1;
}

/* the position of the variable, or -1 */
static int dp_varpos(const DpCtx *c, int32_t vreg)
{
  if (vreg < 0 || TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_VAR)
    return -1;
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  return pos < c->nvparam ? pos : -1;
}

/* what an operand's value is: DP_* flags (| var << 8 for DP_VIA) */
static uint32_t dp_value(DpCtx *c, const IRQuadCompact *q, IROperand op, int first)
{
  int32_t vreg;
  int v;
  if (irop_is_none(op))
    return 0;
  if (first && lt_alloca_load(c->ir, op))
    return DP_FRAME;
  if (dp_frame_source(q, op, first))
  {
    /* &v of a followed variable (its address taken): which one */
    vreg = irop_get_vreg(op);
    v = vreg >= 0 && TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR ? dp_var(c, vreg) : -1;
    return v >= 0 ? DP_FRAME | DP_OFVAR | ((uint32_t)v << 8) : DP_FRAME;
  }
  if (op.is_lval)
  {
    /* followed memory that may hold a frame address */
    int l = dp_loc(c, op, 0);
    if (l >= c->base && l < c->base + 32 && (c->f & (1u << (l - c->base))))
      return DP_VIA | ((uint32_t)l << 8);
  }
  if ((vreg = irop_get_vreg(op)) < 0 || !irop_is_vreg_value(op))
    return 0;
  switch (TCCIR_DECODE_VREG_TYPE(vreg))
  {
  case TCCIR_VREG_TYPE_TEMP:
  {
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    /* one set on the way here (`k ? &x : &y`) is followed like a variable */
    v = dp_var(c, vreg);
    if (v >= c->base && v < c->base + 32 && (c->f & (1u << (v - c->base))))
      return DP_VIA | ((uint32_t)v << 8);
    return pos < c->ntemps && c->tgen[pos] == c->gen ? c->tflag[pos] : 0;
  }
  case TCCIR_VREG_TYPE_PARAM:
    return dp_param(vreg);
  case TCCIR_VREG_TYPE_VAR:
    v = dp_var(c, vreg);
    if (v >= c->base && v < c->base + 32 && (c->f & (1u << (v - c->base))))
      return DP_VIA | ((uint32_t)v << 8);
    v = dp_varpos(c, vreg);
    return v >= 0 && c->vparam[v] > 0 ? DP_PARAM | ((uint32_t)(c->vparam[v] - 1) << 8) : 0;
  }
  return 0;
}


/* the memory a destination operand writes: through a parameter's pointer, a
   global's -- or neither (0) */
static int dp_lasting_dest(DpCtx *c, IROperand dest, const char **what, int32_t *who)
{
  int32_t vreg;
  if (irop_is_none(dest) || irop_dest_defines_vreg(dest))
    return 0;
  if (irop_get_tag(dest) == IROP_TAG_SYMREF && dest.is_lval)
  {
    Sym *sym = irop_get_sym_ex(c->ir, dest);
    *what = sym ? get_tok_str(sym->v, NULL) : "?";
    return 1;
  }
  if (irop_get_tag(dest) == IROP_TAG_VREG && dest.is_lval && (vreg = irop_get_vreg(dest)) >= 0)
  {
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM)
    {
      *who = vreg;
      return 2;
    }
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(vreg);
      if (pos < c->ntemps && c->tgen[pos] == c->gen && (c->tflag[pos] & DP_KIND) == DP_PARAM)
      {
        *who = TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_PARAM, DP_INDEX(c->tflag[pos]));
        return 2;
      }
    }
  }
  return 0;
}

/* the memory the operand OP reads or writes, when it is one to follow */
static DpLoc dp_target(DpCtx *c, IROperand op)
{
  DpLoc t = {0};
  int32_t vreg;
  int pos;
  if (irop_is_none(op) || !op.is_lval)
    return t;
  if (irop_get_tag(op) == IROP_TAG_SYMREF)
  {
    IRPoolSymref *ref = irop_get_symref_ex(c->ir, op);
    if ((t.sym = irop_get_sym_ex(c->ir, op)))
    {
      t.kind = DPL_GLOBAL;
      t.off = ref ? ref->addend : 0;
    }
  }
  else if (lt_frame_mem(op) && !irop_is_llocal(op))
  {
    t.kind = DPL_SLOT;
    t.base = irop_get_stack_offset(op);
  }
  else if (irop_get_tag(op) == IROP_TAG_VREG && (vreg = irop_get_vreg(op)) >= 0)
  {
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM)
    {
      t.kind = DPL_PARAM;
      t.base = TCCIR_DECODE_VREG_POSITION(vreg);
    }
    else if ((pos = dp_temp(c, vreg)) >= 0)
      t = c->taddr[pos];
  }
  /* a parameter assigned in the body no longer names one object */
  if (t.kind == DPL_PARAM && (t.off == DP_ANY_OFF || (t.base < c->npdef && c->pdef[t.base])))
    t.kind = DPL_NONE;
  if ((t.kind == DPL_PARAM || t.kind == DPL_GLOBAL) && c->is_main)
    t.kind = DPL_NONE;
  return t;
}

/* the followed memory OP names (its item index: nv + location), or -1 */
static int dp_loc(DpCtx *c, IROperand op, int add)
{
  const DpLoc t = dp_target(c, op);
  if (t.kind == DPL_NONE)
    return -1;
  for (int i = 0; i < c->nlocs; i++)
    if (c->locs[i].kind == t.kind && c->locs[i].sym == t.sym && c->locs[i].base == t.base && c->locs[i].off == t.off)
      return c->nv + i;
  if (!add)
    return -1;
  c->locs = lt_grow(c->locs, c->nlocs, sizeof(DpLoc));
  c->locs[c->nlocs] = t;
  return c->nv + c->nlocs++;
}

/* what the temp a single instruction defines points at */
static DpLoc dp_addr_of(DpCtx *c, const IRQuadCompact *q, IROperand src1, IROperand src2)
{
  DpLoc t = {0};
  int32_t vreg;
  int pos;
  if (irop_is_none(src1))
    return t;
  if (q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD)
  {
    if ((lt_is_addr(src1) || lt_lea_of_local(q, src1)) && irop_get_vreg(src1) < 0)
    {
      t.kind = DPL_SLOT;
      t.base = irop_get_stack_offset(src1);
      return t;
    }
    if (irop_get_tag(src1) == IROP_TAG_SYMREF && !src1.is_lval)
    {
      IRPoolSymref *ref = irop_get_symref_ex(c->ir, src1);
      if ((t.sym = irop_get_sym_ex(c->ir, src1)))
      {
        t.kind = DPL_GLOBAL;
        t.off = ref ? ref->addend : 0;
      }
      return t;
    }
  }
  if ((vreg = irop_get_vreg(src1)) < 0)
  {
    /* `sym + i*4` */
    if (q->op == TCCIR_OP_ADD && irop_get_tag(src1) == IROP_TAG_SYMREF && !src1.is_lval &&
        (t.sym = irop_get_sym_ex(c->ir, src1)))
    {
      t.kind = DPL_GLOBAL;
      t.off = irop_is_immediate(src2) && !src2.is_lval ? (int32_t)irop_get_imm64_ex(c->ir, src2) : DP_ANY_OFF;
    }
    return t;
  }
  if ((pos = dp_temp(c, vreg)) >= 0 && !src1.is_lval)
    t = c->taddr[pos];
  else if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM && !src1.is_lval)
  {
    t.kind = DPL_PARAM;
    t.base = TCCIR_DECODE_VREG_POSITION(vreg);
  }
  else if ((pos = dp_varpos(c, vreg)) >= 0 && c->vparam[pos] > 0)
  {
    t.kind = DPL_PARAM;
    t.base = c->vparam[pos] - 1;
  }
  if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
  {
    if (t.kind == DPL_NONE || t.off == DP_ANY_OFF)
      return t;
    if (!irop_is_immediate(src2) || src2.is_lval)
      t.off = DP_ANY_OFF;
    else
    {
      const int32_t k = (int32_t)irop_get_imm64_ex(c->ir, src2);
      const int32_t d = q->op == TCCIR_OP_ADD ? k : -k;
      if (t.kind == DPL_SLOT)
        t.base += d;
      else
        t.off += d;
    }
    if (t.kind == DPL_SLOT && t.off == DP_ANY_OFF)
      t.kind = DPL_NONE;
  }
  else if (q->op != TCCIR_OP_LEA && q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD)
    t.kind = DPL_NONE;
  return t;
}

static const char *dp_var_name(DpCtx *c, int v)
{
  if (v >= c->nv)
  {
    /* a slot: the object declared at or below it */
    const DpLoc *l = &c->locs[v - c->nv];
    int best = INT32_MIN, tok = 0;
    for (int i = 0; l->kind == DPL_SLOT && i < c->ir->dp_nb_fnames; i++)
    {
      const int off = c->ir->dp_fnames[2 * i];
      if (off <= l->base && off > best)
        best = off, tok = c->ir->dp_fnames[2 * i + 1];
    }
    return tok ? get_tok_str(tok, NULL) : "a local object";
  }
  const IRLtVar *n = dp_name(c->ir, c->vars[v]);
  return n ? get_tok_str(n->tok, NULL) : "a pointer";
}

static void dp_block(DpCtx *c, int b)
{
  TCCIRState *ir = c->ir;
  IRBasicBlock *bb = &c->cfg->blocks[b];
  c->gen++;
  c->ne_succ = -1;
  c->ne_clear = 0;
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    uint32_t v1 = dp_value(c, q, src1, 1), v2 = dp_value(c, q, src2, 0);
    int id;

    if (q->op == TCCIR_OP_RETURNVALUE && (v1 & DP_KIND) == DP_VIA && c->report)
    {
      const int item = DP_INDEX(v1);
      /* `return k ? &x : &y;` is reported where the address is taken */
      if (item < c->nv && TCCIR_DECODE_VREG_TYPE(c->vars[item]) == TCCIR_VREG_TYPE_TEMP)
      {
        if (c->tvia[item])
          tcc_warning_c(warn_return_local_addr)("%i:'%s' may return the address of a local variable", q->line_num,
                                                funcname);
      }
      else if (item < c->nv || c->locs[item - c->nv].kind == DPL_SLOT)
        tcc_warning_c(warn_return_local_addr)("%i:'%s' may return the address of a local variable (held in '%s')",
                                              q->line_num, funcname, dp_var_name(c, item));
    }
    /* a straight frame address is reported with the first chunk, a variable's
       with its own */
    if (q->op == TCCIR_OP_STORE && c->report &&
        ((v1 & DP_KIND) == DP_VIA || ((v1 & DP_KIND) == DP_FRAME && c->base == 0)))
    {
      const char *what = NULL;
      int32_t who = -1;
      int kind = dp_lasting_dest(c, dest, &what, &who);
      /* one followed to the function's end is reported there */
      if (kind == 2 && dp_target(c, dest).kind == DPL_NONE)
      {
        const IRLtVar *n = who >= 0 ? dp_name(ir, who) : NULL;
        if (n)
          tcc_warning_c(warn_dangling_pointer)("%i:the address of a local variable is stored through '%s', which "
                                               "outlives '%s'", q->line_num, get_tok_str(n->tok, NULL), funcname);
        else
          tcc_warning_c(warn_dangling_pointer)("%i:the address of a local variable is stored through a parameter, "
                                               "which outlives '%s'", q->line_num, funcname);
      }
    }

    /* a store into a followed global: it holds a frame address from here, or not */
    if (q->op == TCCIR_OP_STORE)
    {
      int l = dp_loc(c, dest, 0);
      if (l >= c->base && l < c->base + 32)
      {
        uint32_t bit = 1u << (l - c->base);
        if ((v1 & DP_KIND) == DP_FRAME || (v1 & DP_KIND) == DP_VIA)
        {
          c->f |= bit;
          if (c->report)
            c->locs[l - c->nv].line = q->line_num;
        }
        else
          c->f &= ~bit;
      }
    }

    /* an argument the call's view result points into: the result is what it
       was.  One the result is a level below points at it: the result is
       what it points at -- for &v, what v may hold (a call that may write
       through &v leaves that as it was, as a global's); otherwise a load
       through it, which is not followed (as `*pp`) */
    if (q->op == TCCIR_OP_FUNCPARAMVAL && ((v1 & DP_KIND) == DP_FRAME || (v1 & DP_KIND) == DP_VIA) &&
        (id = lt_borrowed_arg(ir, c->calls, src2)) >= 0 && (c->callv[id] & DP_KIND) != DP_VIA)
    {
      if (!lt_borrowed_deref(ir, c->calls, src2))
        c->callv[id] = v1;
      else if ((v1 & DP_OFVAR) && DP_INDEX(v1) >= (uint32_t)c->base && DP_INDEX(v1) < (uint32_t)c->base + 32 &&
               (c->f & (1u << (DP_INDEX(v1) - c->base))))
        c->callv[id] = DP_VIA | (DP_INDEX(v1) << 8);
    }

    /* a call, or a store through some other pointer, may rewrite a slot */
    if (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID || q->op == TCCIR_OP_INLINE_ASM ||
        q->op == TCCIR_OP_BLOCK_COPY || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC ||
        (q->op == TCCIR_OP_STORE && !irop_dest_defines_vreg(dest) && dp_target(c, dest).kind == DPL_NONE))
      for (int l = 0; l < c->nlocs; l++)
      {
        const int item = c->nv + l;
        if (c->locs[l].kind == DPL_SLOT && item >= c->base && item < c->base + 32)
          c->f &= ~(1u << (item - c->base));
      }

    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
      continue;
    int32_t vreg = irop_get_vreg(dest);
    uint32_t val = 0;
    if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_STORE)
    {
      /* a load through a pointer is what it points at, not the pointer -- but
         for memory that is followed (a slot, `*param`) */
      if (!(q->op == TCCIR_OP_LOAD && src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG) ||
          ((v1 & DP_KIND) == DP_VIA && dp_loc(c, src1, 0) >= 0))
        val = v1;
    }
    else if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
    {
      val = (v1 & DP_KIND) ? v1 : (q->op == TCCIR_OP_ADD ? v2 : 0);
      /* past &v: no longer v's own address */
      if (val & DP_OFVAR)
        val = DP_FRAME;
    }
    else if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2 && (id = lt_call_id(ir, c->calls, src2)) >= 0)
    {
      val = c->calls->v[id].frame ? DP_FRAME : c->callv[id];
      c->callv[id] = 0;
    }
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(vreg);
      if (pos < c->ntemps)
      {
        c->tflag[pos] = val;
        c->tgen[pos] = c->gen;
      }
    }
    int v = dp_var(c, vreg);
    if (v < c->base || v >= c->base + 32)
      continue;
    if ((val & DP_KIND) == DP_FRAME || (val & DP_KIND) == DP_VIA)
      c->f |= 1u << (v - c->base);
    else
      c->f &= ~(1u << (v - c->base));
  }

  /* `if (p == &x)`: where they differ, p does not hold x's address */
  if (bb->end_idx - bb->start_idx >= 2 && bb->num_succs == 2)
  {
    IRQuadCompact *jq = &ir->compact_instructions[bb->end_idx - 1], *cq = jq - 1;
    if (jq->op == TCCIR_OP_JUMPIF && cq->op == TCCIR_OP_CMP)
    {
      IROperand a = tcc_ir_op_get_src1(ir, cq), b2 = tcc_ir_op_get_src2(ir, cq);
      int cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, jq));
      int target = (int)tcc_ir_op_dest_imm(ir, jq);
      /* one side a followed variable holding a frame address (or a temp
         read from it), the other a frame address */
      uint32_t fa = dp_value(c, cq, a, 0), fb = dp_value(c, cq, b2, 0);
      int v = -1;
      IROperand frame_op = b2;
      if ((fa & DP_KIND) == DP_VIA && (fb & DP_KIND) == DP_FRAME)
        v = DP_INDEX(fa);
      else if ((fb & DP_KIND) == DP_VIA && (fa & DP_KIND) == DP_FRAME)
        v = DP_INDEX(fb), frame_op = a;
      /* only the address of the one object p may point at tells the paths apart */
      if (v >= 0)
      {
        const int pos = dp_temp(c, irop_get_vreg(frame_op));
        const int64_t key = dp_frame_source(cq, frame_op, 0) ? dp_key(frame_op) : pos >= 0 ? c->tkey[pos] : 0;
        if (v >= c->nv || !key || c->vkey[v] != key)
          v = -1;
      }
      if (v >= c->base && v < c->base + 32 && (cond == TOK_EQ || cond == TOK_NE) && target >= 0 &&
          target < c->cfg->num_instrs && bb->end_idx < c->cfg->num_instrs)
      {
        int taken = c->cfg->instr_to_block[target], fall = c->cfg->instr_to_block[bb->end_idx];
        if (taken != fall)
        {
          c->ne_succ = cond == TOK_NE ? taken : fall;
          c->ne_clear = 1u << (v - c->base);
        }
      }
    }
  }

  /* leaving the function (not by a noreturn call or a trap): a followed
     global that may hold a frame address keeps it past the frame */
  if (c->report && bb->num_succs == 0 && bb->end_idx > bb->start_idx)
  {
    IRQuadCompact *lq = &ir->compact_instructions[bb->end_idx - 1];
    if (lq->op == TCCIR_OP_IJUMP || lq->op == TCCIR_OP_SWITCH_TABLE || tcc_ir_cfg_instr_ends_flow(ir, lq))
      return;
    for (int l = 0; l < c->nlocs; l++)
    {
      int item = c->nv + l;
      DpLoc *loc = &c->locs[l];
      if (loc->kind == DPL_SLOT || item < c->base || item >= c->base + 32 || !(c->f & (1u << (item - c->base))) ||
          loc->reported)
        continue;
      loc->reported = 1;
      if (loc->kind == DPL_GLOBAL)
        tcc_warning_c(warn_dangling_pointer)("%i:the address of a local variable is stored in global '%s', which "
                                             "outlives '%s'",
                                             loc->line, get_tok_str(loc->sym->v, NULL), funcname);
      else
      {
        const IRLtVar *n = dp_name(ir, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_PARAM, loc->base));
        if (n)
          tcc_warning_c(warn_dangling_pointer)("%i:the address of a local variable is stored through '%s', which "
                                               "outlives '%s'", loc->line, get_tok_str(n->tok, NULL), funcname);
        else
          tcc_warning_c(warn_dangling_pointer)("%i:the address of a local variable is stored through a parameter, "
                                               "which outlives '%s'", loc->line, funcname);
      }
    }
  }
}

/* The facts that hold everywhere: which parameters are assigned, where a
   temp with one definition points, which variables only copy a parameter.
   Returns the temps set on one path and used past it (or set on several):
   those are followed like variables. */
static uint8_t *dp_prepare(DpCtx *c)
{
  TCCIRState *ir = c->ir;
  const int n = ir->next_instruction_index;
  uint8_t *followed = tcc_mallocz(c->ntemps + 1);
  uint8_t *ndef = tcc_mallocz(c->ntemps + 1);
  int *defblk = tcc_mallocz((c->ntemps + 1) * sizeof(int));
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand ops[3] = {cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none(),
                        cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none(),
                        cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none()};
    const int defines = !irop_is_none(ops[2]) && irop_dest_defines_vreg(ops[2]);
    const int blk = c->cfg->instr_to_block[i];
    for (int k = 0; k < 3; k++)
    {
      const int pos = dp_temp(c, irop_get_vreg(ops[k]));
      if (pos >= 0 && !(k == 2 && defines) && (!ndef[pos] || defblk[pos] != blk))
        followed[pos] = 1;
    }
    if (!defines)
      continue;
    const int32_t dv = irop_get_vreg(ops[2]);
    const int pos = dp_temp(c, dv);
    if (pos >= 0)
    {
      if (ndef[pos])
        followed[pos] = 1;
      if (ndef[pos] < 2)
        ndef[pos]++;
      defblk[pos] = blk;
    }
    else if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_PARAM &&
             TCCIR_DECODE_VREG_POSITION(dv) < c->npdef)
      c->pdef[TCCIR_DECODE_VREG_POSITION(dv)] = 1;
  }
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    /* a variable whose address is taken may be changed through it */
    int v = dp_varpos(c, irop_get_vreg(src1));
    if (v >= 0 && (lt_is_addr(src1) || q->op == TCCIR_OP_LEA))
      c->vparam[v] = -1;
    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
      continue;
    const int32_t dv = irop_get_vreg(dest);
    const int pos = dp_temp(c, dv);
    if (pos >= 0)
    {
      if (ndef[pos] == 1)
      {
        c->taddr[pos] = dp_addr_of(c, q, src1, src2);
        if (dp_frame_source(q, src1, 1))
          c->tkey[pos] = dp_key(src1);
      }
    }
    else if ((v = dp_varpos(c, dv)) >= 0)
    {
      const DpLoc t = q->op == TCCIR_OP_FUNCCALLVAL ? (DpLoc){0} : dp_addr_of(c, q, src1, src2);
      const int from = t.kind == DPL_PARAM ? t.base + 1 : -1;
      c->vparam[v] = !c->vparam[v] || c->vparam[v] == from ? from : -1;
    }
  }
  tcc_free(ndef);
  tcc_free(defblk);
  return followed;
}

/* the one object each followed variable may point at (for `p == &x`) */
static void dp_keys(DpCtx *c)
{
  TCCIRState *ir = c->ir;
  c->vkey = tcc_mallocz((c->nv + 1) * sizeof(int64_t));
  c->tvia = tcc_mallocz(c->nv + 1);
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
      continue;
    const int v = dp_var(c, irop_get_vreg(dest));
    if (v < 0)
      continue;
    const int32_t sv = irop_get_vreg(src1);
    const int pos = dp_temp(c, sv);
    const int from = dp_var(c, sv);
    if (from >= 0 && (TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_VAR || c->tvia[from]))
      c->tvia[v] = 1;
    int64_t key = 0;
    if (dp_frame_source(q, src1, 1))
      key = dp_key(src1);
    else if (pos >= 0)
      key = c->tkey[pos] ? c->tkey[pos] : (c->tflag[pos] & DP_FRAME) ? -1 : 0;
    else if (q->op != TCCIR_OP_FUNCCALLVAL && (dp_var(c, sv) >= 0 || lt_alloca_load(ir, src1)))
      key = -1;
    if (key)
      c->vkey[v] = !c->vkey[v] || c->vkey[v] == key ? key : -1;
  }
}

static void lt_dangling_check(TCCIRState *ir, Sym *func, const LtCalls *calls)
{
  DpCtx c;
  int n = ir->next_instruction_index;
  memset(&c, 0, sizeof c);
  c.ir = ir;
  c.calls = calls;
  if (!n)
    return;
  /* the variables ever given a frame address (a linear look is enough to
     find them: the dataflow decides where they hold one) */
  c.ntemps = ir->next_temporary_variable;
  c.tflag = tcc_mallocz((c.ntemps + 1) * sizeof(uint32_t));
  c.tgen = tcc_mallocz((c.ntemps + 1) * sizeof(uint32_t));
  c.callv = tcc_mallocz((calls->n + 1) * sizeof(uint32_t));
  c.vars = NULL;
  c.gen = 1;
  c.taddr = tcc_mallocz((c.ntemps + 1) * sizeof(DpLoc));
  c.tkey = tcc_mallocz((c.ntemps + 1) * sizeof(int64_t));
  c.nvparam = ir->next_local_variable;
  c.vparam = tcc_mallocz((c.nvparam + 1) * sizeof(int32_t));
  c.npdef = ir->next_parameter;
  c.pdef = tcc_mallocz(c.npdef + 1);
  c.is_main = func && !strcmp(get_tok_str(func->v, NULL), "main");
  c.cfg = tcc_ir_cfg_build(ir);
  uint8_t *followed = c.cfg ? dp_prepare(&c) : NULL;
  for (int i = 0; followed && i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    const int aload = lt_alloca_load(ir, src1);
    int frame = dp_frame_source(q, src1, 1) || aload;
    int32_t sv = irop_get_vreg(src1);
    int id;
    if (!frame && sv >= 0 && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP && irop_is_vreg_value(src1) &&
        TCCIR_DECODE_VREG_POSITION(sv) < c.ntemps)
      frame = c.tflag[TCCIR_DECODE_VREG_POSITION(sv)] & DP_FRAME;
    if (!frame && sv >= 0 && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_VAR && irop_is_vreg_value(src1) &&
        dp_var(&c, sv) >= 0)
      frame = DP_FRAME;
    if (!frame && !irop_is_none(src1) && src1.is_lval && dp_loc(&c, src1, 0) >= 0)
      frame = DP_FRAME;
    /* the result of a call that borrows from an argument given one */
    if (q->op == TCCIR_OP_FUNCPARAMVAL && frame && (id = lt_borrowed_arg(ir, calls, tcc_ir_op_get_src2(ir, q))) >= 0)
      c.callv[id] = DP_FRAME;
    if (q->op == TCCIR_OP_FUNCCALLVAL)
      frame = cfg->has_src2 && (id = lt_call_id(ir, calls, tcc_ir_op_get_src2(ir, q))) >= 0 &&
              (c.callv[id] || calls->v[id].frame);
    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
    {
      /* followed memory given a frame address, or a value that may be one (a
         variable, a temp) */
      if (q->op == TCCIR_OP_STORE && (frame || sv >= 0))
        dp_loc(&c, dest, 1);
      continue;
    }
    int32_t dv = irop_get_vreg(dest);
    if (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP)
    {
      if (TCCIR_DECODE_VREG_POSITION(dv) < c.ntemps)
        c.tflag[TCCIR_DECODE_VREG_POSITION(dv)] =
            (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB ||
             q->op == TCCIR_OP_FUNCCALLVAL || (q->op == TCCIR_OP_LOAD && (aload || (src1.is_lval && dp_loc(&c, src1, 0) >= 0)))) &&
                    frame
                ? DP_FRAME
                : 0;
      if (followed[TCCIR_DECODE_VREG_POSITION(dv)] && frame && dp_var(&c, dv) < 0)
      {
        c.vars = lt_grow(c.vars, c.nv, sizeof(int32_t));
        c.vars[c.nv++] = dv;
      }
      continue;
    }
    /* (its address taken too: a call given &v may leave it as it was) */
    if (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR && frame && dp_var(&c, dv) < 0)
    {
      c.vars = lt_grow(c.vars, c.nv, sizeof(int32_t));
      c.vars[c.nv++] = dv;
    }
  }
  memset(c.callv, 0, (calls->n + 1) * sizeof(uint32_t));
  /* the followed memory comes after the variables: items nv .. nv + nlocs - 1
     (dp_loc numbers them from the final nv) */
  if (!c.cfg)
    goto done;
  dp_keys(&c);
  tcc_ir_cfg_compute_rpo(c.cfg);
  int nb = c.cfg->num_blocks;
  uint32_t *in = tcc_malloc(nb * sizeof(uint32_t));
  uint8_t *reached = tcc_malloc(nb);
  tcc_state->diag_noabort++;
  int nitems = c.nv + c.nlocs;
  for (c.base = 0; c.base == 0 || c.base < nitems; c.base += 32)
  {
    memset(in, 0, nb * sizeof(uint32_t));
    memset(reached, 0, nb);
    reached[0] = 1;
    c.report = 0;
    for (int changed = nitems > 0; changed;)
    {
      changed = 0;
      for (int r = 0; r < c.cfg->rpo_count; r++)
      {
        int b = c.cfg->rpo_order[r];
        IRBasicBlock *bb = &c.cfg->blocks[b];
        if (!reached[b])
          continue;
        c.f = in[b];
        dp_block(&c, b);
        for (int k = 0; k < bb->num_succs; k++)
        {
          int t = bb->succs[k];
          uint32_t m = in[t] | (t == c.ne_succ ? c.f & ~c.ne_clear : c.f);
          if (m != in[t] || !reached[t])
            in[t] = m, reached[t] = 1, changed = 1;
        }
      }
    }
    /* the stores of a frame address straight into lasting memory are
       reported once: with the first chunk */
    c.report = 1;
    for (int b = 0; b < nb; b++)
      if (reached[b] || !nitems)
      {
        c.f = in[b];
        dp_block(&c, b);
      }
    if (!nitems)
      break;
  }
  tcc_state->diag_noabort--;
  tcc_free(in);
  tcc_free(reached);
  tcc_ir_cfg_free(c.cfg);
done:
  tcc_free(followed);
  tcc_free(c.taddr);
  tcc_free(c.tkey);
  tcc_free(c.vkey);
  tcc_free(c.tvia);
  tcc_free(c.vparam);
  tcc_free(c.pdef);
  tcc_free(c.vars);
  tcc_free(c.locs);
  tcc_free(c.tflag);
  tcc_free(c.tgen);
  tcc_free(c.callv);
}

/* ------------------------------------------------------------------------ */
/* -Wdangling-pointer: a pointer into a block's array or struct used after
 * the block -- `{ char buf[8]; q = buf; } use(q);`, through a call whose
 * result borrows from it too (`q = getcwd(buf, n)`).  One object at a time:
 * which followed variables may hold its address while the block runs (live)
 * and after it was left (dead).  Leaving the block's instructions
 * [start, end) by any edge, or falling out of them, turns live into dead;
 * a dead one dereferenced, passed, returned or stored is reported.  The way
 * back into the block around a loop is not followed (nothing said there). */
#define BS_LIVE 1
#define BS_DEAD 2

typedef struct BsCtx
{
  TCCIRState *ir;
  IRCFG *cfg;
  const LtCalls *calls;
  int32_t lo, hi;      /* the object's frame bytes */
  int32_t target_vreg; /* >= 0 when checking a block-scope scalar VAR */
  int start, end;      /* its block's instructions */
  int oname;       /* its name */
  int32_t *vars;   /* the variables followed: their vregs */
  int nv, base, report;
  DpLoc *locs;     /* followed memory cells (globals, *param, frame slots): items nv..nv+nlocs-1 */
  int nlocs;
  DpLoc *taddr;    /* single-def temp -> the memory it points at (incl. DPL_VAR) */
  int32_t *varp;   /* VAR position -> 1 + DPL_VAR vreg it uniquely points at, -1 mixed */
  int32_t *vparam; /* VAR position -> 1 + param pos it copies, -1 mixed */
  int nvparam;
  uint8_t *pdef;   /* PARAM position -> assigned somewhere */
  int npdef;
  uint32_t live, dead;
  uint8_t *tflag;  /* temp position -> BS_*; tvar: the variable it was read from + 1 */
  int32_t *tvar;
  uint32_t *tgen;
  uint32_t gen;
  int ntemps;
  uint8_t *callv;  /* call id -> BS_* of an argument its result borrows from */
  uint8_t *said;   /* item -> reported */
} BsCtx;

static int bs_in(const BsCtx *c, int i)
{
  return i >= c->start && i < c->end;
}

static int bs_var(const BsCtx *c, int32_t vreg)
{
  for (int i = 0; i < c->nv; i++)
    if (c->vars[i] == vreg)
      return i;
  return -1;
}

/* what a vreg holds: BS_* (*var: the followed variable it came from, or -1) */
static int bs_vreg(BsCtx *c, int32_t vreg, int *var)
{
  int v;
  *var = -1;
  if (vreg < 0)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
  {
    v = bs_var(c, vreg);
    if (v >= 0)
    {
      if (v < c->base || v >= c->base + 32)
        return 0;
      *var = v;
      return (c->dead >> (v - c->base)) & 1 ? BS_DEAD : (c->live >> (v - c->base)) & 1 ? BS_LIVE : 0;
    }
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    if (pos >= c->ntemps || c->tgen[pos] != c->gen)
      return 0;
    *var = c->tvar[pos] - 1;
    return c->tflag[pos];
  }
  if (TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_VAR || (v = bs_var(c, vreg)) < c->base || v >= c->base + 32)
    return 0;
  *var = v;
  return (c->dead >> (v - c->base)) & 1 ? BS_DEAD : (c->live >> (v - c->base)) & 1 ? BS_LIVE : 0;
}

static DpLoc bs_addr_of(const BsCtx *c, const IRQuadCompact *q, IROperand src1, IROperand src2)
{
  DpLoc t = {0};
  int32_t vreg;
  if (irop_is_none(src1))
    return t;
  if (q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD)
  {
    vreg = irop_get_vreg(src1);
    if ((lt_is_addr(src1) || lt_lea_of_local(q, src1)) && vreg < 0)
    {
      t.kind = DPL_SLOT;
      t.base = irop_get_stack_offset(src1);
      return t;
    }
    if ((lt_is_addr(src1) || lt_lea_of_local(q, src1)) && vreg >= 0 &&
        TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR)
    {
      t.kind = DPL_VAR;
      t.base = vreg;
      return t;
    }
    if (irop_get_tag(src1) == IROP_TAG_SYMREF && !src1.is_lval)
    {
      IRPoolSymref *ref = irop_get_symref_ex(c->ir, src1);
      if ((t.sym = irop_get_sym_ex(c->ir, src1)))
      {
        t.kind = DPL_GLOBAL;
        t.off = ref ? ref->addend : 0;
      }
      return t;
    }
  }
  if ((vreg = irop_get_vreg(src1)) < 0)
  {
    if (q->op == TCCIR_OP_ADD && irop_get_tag(src1) == IROP_TAG_SYMREF && !src1.is_lval &&
        (t.sym = irop_get_sym_ex(c->ir, src1)))
    {
      t.kind = DPL_GLOBAL;
      t.off = irop_is_immediate(src2) && !src2.is_lval ? (int32_t)irop_get_imm64_ex(c->ir, src2) : DP_ANY_OFF;
    }
    return t;
  }
  if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP && irop_is_vreg_value(src1))
  {
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    if (pos < c->ntemps)
      t = c->taddr[pos];
  }
  else if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM && irop_is_vreg_value(src1))
  {
    t.kind = DPL_PARAM;
    t.base = TCCIR_DECODE_VREG_POSITION(vreg);
  }
  else if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR && irop_is_vreg_value(src1))
  {
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    if (pos < c->nvparam && c->varp[pos] > 0)
    {
      t.kind = DPL_VAR;
      t.base = c->varp[pos] - 1;
    }
    else if (pos < c->nvparam && c->vparam[pos] > 0)
    {
      t.kind = DPL_PARAM;
      t.base = c->vparam[pos] - 1;
    }
  }
  if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
  {
    if (t.kind == DPL_NONE || t.off == DP_ANY_OFF || t.kind == DPL_VAR)
    {
      if (t.kind == DPL_VAR)
        t.kind = DPL_NONE;
      return t;
    }
    if (!irop_is_immediate(src2) || src2.is_lval)
      t.off = DP_ANY_OFF;
    else
    {
      const int32_t k = (int32_t)irop_get_imm64_ex(c->ir, src2);
      const int32_t d = q->op == TCCIR_OP_ADD ? k : -k;
      if (t.kind == DPL_SLOT)
        t.base += d;
      else
        t.off += d;
    }
    if (t.kind == DPL_SLOT && t.off == DP_ANY_OFF)
      t.kind = DPL_NONE;
  }
  else if (q->op != TCCIR_OP_LEA && q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD)
    t.kind = DPL_NONE;
  return t;
}

static DpLoc bs_target(const BsCtx *c, IROperand op)
{
  DpLoc t = {0};
  int32_t vreg;
  if (irop_is_none(op) || !op.is_lval)
    return t;
  if (irop_get_tag(op) == IROP_TAG_SYMREF)
  {
    IRPoolSymref *ref = irop_get_symref_ex(c->ir, op);
    if ((t.sym = irop_get_sym_ex(c->ir, op)))
    {
      t.kind = DPL_GLOBAL;
      t.off = ref ? ref->addend : 0;
    }
  }
  else if (lt_frame_mem(op) && !irop_is_llocal(op))
  {
    t.kind = DPL_SLOT;
    t.base = irop_get_stack_offset(op);
  }
  else if (irop_get_tag(op) == IROP_TAG_VREG && (vreg = irop_get_vreg(op)) >= 0)
  {
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM)
    {
      t.kind = DPL_PARAM;
      t.base = TCCIR_DECODE_VREG_POSITION(vreg);
    }
    else if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(vreg);
      if (pos < c->ntemps)
        t = c->taddr[pos];
    }
    else if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(vreg);
      if (pos < c->nvparam && c->varp[pos] > 0)
      {
        t.kind = DPL_VAR;
        t.base = c->varp[pos] - 1;
      }
    }
  }
  if (t.kind == DPL_PARAM && (t.off == DP_ANY_OFF || (t.base < c->npdef && c->pdef[t.base])))
    t.kind = DPL_NONE;
  return t;
}

static int bs_loc(BsCtx *c, IROperand op, int add)
{
  const DpLoc t = bs_target(c, op);
  if (t.kind == DPL_NONE)
    return -1;
  if (t.kind == DPL_VAR)
    return bs_var(c, t.base);
  for (int i = 0; i < c->nlocs; i++)
    if (c->locs[i].kind == t.kind && c->locs[i].sym == t.sym && c->locs[i].base == t.base && c->locs[i].off == t.off)
      return c->nv + i;
  if (!add)
    return -1;
  c->locs = lt_grow(c->locs, c->nlocs, sizeof(DpLoc));
  c->locs[c->nlocs] = t;
  return c->nv + c->nlocs++;
}

static void bs_prepare_mem(BsCtx *c)
{
  TCCIRState *ir = c->ir;
  const int n = ir->next_instruction_index;
  uint8_t *ndef = tcc_mallocz(c->ntemps + 1);
  c->taddr = tcc_mallocz((c->ntemps + 1) * sizeof(DpLoc));
  c->nvparam = ir->next_local_variable;
  c->varp = tcc_mallocz((c->nvparam + 1) * sizeof(int32_t));
  c->vparam = tcc_mallocz((c->nvparam + 1) * sizeof(int32_t));
  c->npdef = ir->next_parameter;
  c->pdef = tcc_mallocz(c->npdef + 1);
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *rc = &irop_config[q->op];
    IROperand dest = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
      continue;
    int32_t dv = irop_get_vreg(dest);
    if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(dv);
      if (pos < c->ntemps && ndef[pos] < 2)
        ndef[pos]++;
    }
    else if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_PARAM)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(dv);
      if (pos < c->npdef)
        c->pdef[pos] = 1;
    }
  }
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *rc = &irop_config[q->op];
    IROperand dest = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = rc->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    int32_t sv = irop_get_vreg(src1);
    if (sv >= 0 && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_VAR && (lt_is_addr(src1) || q->op == TCCIR_OP_LEA))
    {
      int pos = TCCIR_DECODE_VREG_POSITION(sv);
      if (pos < c->nvparam)
        c->vparam[pos] = -1;
    }
    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
      continue;
    int32_t dv = irop_get_vreg(dest);
    if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(dv);
      if (pos < c->ntemps && ndef[pos] == 1)
        c->taddr[pos] = bs_addr_of(c, q, src1, src2);
    }
    else if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(dv);
      if (pos < c->nvparam)
      {
        const DpLoc t = q->op == TCCIR_OP_FUNCCALLVAL ? (DpLoc){0} : bs_addr_of(c, q, src1, src2);
        const int pfrom = t.kind == DPL_PARAM ? t.base + 1 : -1;
        c->vparam[pos] = !c->vparam[pos] || c->vparam[pos] == pfrom ? pfrom : -1;
        const int vfrom = t.kind == DPL_VAR ? t.base + 1 : -1;
        c->varp[pos] = !c->varp[pos] || c->varp[pos] == vfrom ? vfrom : -1;
      }
    }
  }
  tcc_free(ndef);
}

/* an operand's value (not memory it names) */
static int bs_value(BsCtx *c, const IRQuadCompact *q, IROperand op, int first, int *var)
{
  *var = -1;
  if (irop_is_none(op))
    return 0;
  if (c->target_vreg >= 0)
  {
    if ((lt_is_addr(op) || (first && lt_lea_of_local(q, op))) && irop_get_vreg(op) == c->target_vreg)
      return BS_LIVE;
  }
  else if (lt_is_addr(op) || (first && lt_lea_of_local(q, op)))
  {
    int32_t off = irop_get_stack_offset(op);
    return off >= c->lo && off < c->hi ? BS_LIVE : 0;
  }
  if (op.is_lval)
  {
    int l = bs_loc(c, op, 0);
    if (l >= c->base && l < c->base + 32)
    {
      *var = l;
      return (c->dead >> (l - c->base)) & 1 ? BS_DEAD : (c->live >> (l - c->base)) & 1 ? BS_LIVE : 0;
    }
  }
  if (!irop_is_vreg_value(op))
    return 0;
  return bs_vreg(c, irop_get_vreg(op), var);
}

static void bs_report(BsCtx *c, int var, int line)
{
  const char *o = get_tok_str(c->oname, NULL);
  const char *pname = NULL;
  if (!c->report)
    return;
  if (var >= 0)
  {
    if (c->said[var])
      return;
    c->said[var] = 1;
    if (var < c->nv)
    {
      const IRLtVar *n = dp_name(c->ir, c->vars[var]);
      if (n)
        pname = get_tok_str(n->tok, NULL);
      else if (c->ir->lt_on)
      {
        int lv = lt_var_by_vreg(c->ir, c->vars[var]);
        if (lv >= 0)
          pname = get_tok_str(c->ir->lt_vars[lv].tok, NULL);
      }
    }
    else
    {
      const DpLoc *l = &c->locs[var - c->nv];
      if (l->kind == DPL_GLOBAL)
        pname = get_tok_str(l->sym->v, NULL);
    }
  }
  if (c->ir->lt_on)
  {
    if (pname)
      tcc_warning_c(warn_lifetime)("%i:'%s' is used after '%s', whose scope has ended", line, pname, o);
    else
      tcc_warning_c(warn_lifetime)("%i:a pointer is used after '%s', whose scope has ended", line, o);
    return;
  }
  if (pname)
    tcc_warning_c(warn_dangling_pointer)("%i:'%s' points into '%s', whose scope has ended", line, pname, o);
  else
    tcc_warning_c(warn_dangling_pointer)("%i:a pointer into '%s' is used after its scope has ended", line, o);
}

/* a memory operand through a pointer that is dead */
static void bs_deref(BsCtx *c, IROperand op, int line)
{
  int var;
  if (!irop_is_none(op) && op.is_lval && irop_get_tag(op) == IROP_TAG_VREG &&
      bs_vreg(c, irop_get_vreg(op), &var) == BS_DEAD)
    bs_report(c, var, line);
}

static void bs_kill(BsCtx *c)
{
  c->dead |= c->live;
  c->live = 0;
}

static void bs_block(BsCtx *c, int b)
{
  TCCIRState *ir = c->ir;
  IRBasicBlock *bb = &c->cfg->blocks[b];
  c->gen++;
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    int var1, var2, id;
    int v1, v2;
    if (i > bb->start_idx && bs_in(c, i - 1) && !bs_in(c, i))
      bs_kill(c);
    v1 = bs_value(c, q, src1, 1, &var1);
    v2 = bs_value(c, q, src2, 0, &var2);
    bs_deref(c, src1, q->line_num);
    bs_deref(c, src2, q->line_num);
    bs_deref(c, dest, q->line_num);
    /* passed on, returned, stored: used */
    if ((q->op == TCCIR_OP_FUNCPARAMVAL || q->op == TCCIR_OP_RETURNVALUE ||
         (q->op == TCCIR_OP_STORE && (irop_is_none(dest) || !irop_dest_defines_vreg(dest)))) &&
        v1 == BS_DEAD)
      bs_report(c, var1, q->line_num);
    if (q->op == TCCIR_OP_FUNCPARAMVAL && v1 == BS_LIVE && (id = lt_borrowed_arg(ir, c->calls, src2)) >= 0 &&
        !lt_borrowed_deref(ir, c->calls, src2))
      c->callv[id] = BS_LIVE;

    /* a store into followed memory updates its state */
    if (q->op == TCCIR_OP_STORE && (irop_is_none(dest) || !irop_dest_defines_vreg(dest)))
    {
      int l = bs_loc(c, dest, 0);
      if (l >= c->base && l < c->base + 32)
      {
        uint32_t bit = 1u << (l - c->base);
        c->live &= ~bit;
        c->dead &= ~bit;
        if (v1 == BS_LIVE)
          c->live |= bit;
        else if (v1 == BS_DEAD)
          c->dead |= bit;
      }
    }
    /* a call, or a store through some other pointer, may rewrite a slot */
    if (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID || q->op == TCCIR_OP_INLINE_ASM ||
        q->op == TCCIR_OP_BLOCK_COPY || q->op == TCCIR_OP_STORE_INDEXED || q->op == TCCIR_OP_STORE_POSTINC ||
        (q->op == TCCIR_OP_STORE && !irop_dest_defines_vreg(dest) && bs_target(c, dest).kind == DPL_NONE))
      for (int l = 0; l < c->nlocs; l++)
      {
        const int item = c->nv + l;
        if (c->locs[l].kind == DPL_SLOT && item >= c->base && item < c->base + 32)
        {
          uint32_t bit = 1u << (item - c->base);
          c->live &= ~bit;
          c->dead &= ~bit;
        }
      }

    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
      continue;
    int32_t vreg = irop_get_vreg(dest);
    int val = 0, from = -1;
    if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_STORE ||
        (q->op == TCCIR_OP_LOAD &&
         (!(src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG) || bs_loc(c, src1, 0) >= 0)))
      val = v1, from = var1;
    else if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
    {
      if (v1)
        val = v1, from = var1;
      else if (q->op == TCCIR_OP_ADD)
        val = v2, from = var2;
    }
    else if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2 && (id = lt_call_id(ir, c->calls, src2)) >= 0)
    {
      val = c->callv[id];
      c->callv[id] = 0;
    }
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(vreg);
      if (pos < c->ntemps)
      {
        c->tflag[pos] = (uint8_t)val;
        c->tvar[pos] = from + 1;
        c->tgen[pos] = c->gen;
      }
    }
    int v = (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR ||
             TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP)
                ? bs_var(c, vreg)
                : -1;
    if (v < c->base || v >= c->base + 32)
      continue;
    uint32_t bit = 1u << (v - c->base);
    c->live &= ~bit;
    c->dead &= ~bit;
    if (val == BS_LIVE)
      c->live |= bit;
    else if (val == BS_DEAD)
      c->dead |= bit;
  }
}

/* the result of a call given the function's own choosing parameter
   (IRLtCall.selfwd) is that buffer or an allocation, as the function's own
   result is: it goes back as it is, never kept, freed or passed */
static void lt_selfwd_check(TCCIRState *ir, const LtCalls *calls)
{
  int n = ir->next_instruction_index, nt = ir->next_temporary_variable, any = 0;
  int32_t *fwd; /* temp position -> call id + 1 of the forwarded result it holds */
  for (int k = 0; k < calls->n && !any; k++)
    any = calls->v[k].noted && calls->v[k].selfwd;
  if (!any || !n)
    return;
  fwd = tcc_mallocz((nt + 1) * sizeof(int32_t));
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand d = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand ops[2] = {cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none(),
                        cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none()};
    int32_t dv = !irop_is_none(d) && irop_dest_defines_vreg(d) ? irop_get_vreg(d) : -1;
    int dtemp = dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(dv) < nt;
    int id;
    for (int s = 0; s < 2; s++)
    {
      int32_t sv = irop_is_none(ops[s]) ? -1 : irop_get_vreg(ops[s]);
      if (q->op == TCCIR_OP_FUNCCALLVAL || sv < 0 || TCCIR_DECODE_VREG_TYPE(sv) != TCCIR_VREG_TYPE_TEMP ||
          TCCIR_DECODE_VREG_POSITION(sv) >= nt || !fwd[TCCIR_DECODE_VREG_POSITION(sv)])
        continue;
      if (q->op == TCCIR_OP_RETURNVALUE && !s)
        continue;
      if (q->op == TCCIR_OP_ASSIGN && !s && dtemp)
      {
        fwd[TCCIR_DECODE_VREG_POSITION(dv)] = fwd[TCCIR_DECODE_VREG_POSITION(sv)];
        continue;
      }
      {
        int callee = calls->v[fwd[TCCIR_DECODE_VREG_POSITION(sv)] - 1].callee;
        tcc_warning_c(warn_lifetime)("%i:the result of '%s' is either the buffer '%s' was given or an allocation: "
                                     "'%s' returns it as it is, or tests the buffer before the call",
                                     q->line_num, callee ? get_tok_str(callee, NULL) : "the call", funcname, funcname);
      }
      fwd[TCCIR_DECODE_VREG_POSITION(sv)] = 0;
    }
    if (q->op == TCCIR_OP_FUNCCALLVAL && dv >= 0 && cfg->has_src2 && (id = lt_call_id(ir, calls, ops[1])) >= 0 &&
        calls->v[id].selfwd)
    {
      if (dtemp)
        fwd[TCCIR_DECODE_VREG_POSITION(dv)] = id + 1;
      else
        tcc_warning_c(warn_lifetime)("%i:the result of '%s' is either the buffer '%s' was given or an allocation: "
                                     "'%s' returns it as it is, or tests the buffer before the call",
                                     q->line_num, calls->v[id].callee ? get_tok_str(calls->v[id].callee, NULL)
                                                                       : "the call",
                                     funcname, funcname);
    }
    else if (dtemp && q->op != TCCIR_OP_ASSIGN)
      fwd[TCCIR_DECODE_VREG_POSITION(dv)] = 0;
  }
  tcc_free(fwd);
}

/* Temps defined more than once or read outside their defining block (e.g. `?:`). */
static uint8_t *bs_multiblock_temps(TCCIRState *ir, const IRCFG *cfg, int ntemps)
{
  const int n = ir->next_instruction_index;
  uint8_t *mtemp = tcc_mallocz(ntemps + 1);
  uint8_t *ndef = tcc_mallocz(ntemps + 1);
  int *defblk = tcc_mallocz((ntemps + 1) * sizeof(int));
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *rc = &irop_config[q->op];
    IROperand ops[3] = {rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none(),
                        rc->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none(),
                        rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none()};
    const int defines = !irop_is_none(ops[2]) && irop_dest_defines_vreg(ops[2]);
    const int blk = cfg->instr_to_block[i];
    for (int k = 0; k < 3; k++)
    {
      const int32_t vr = irop_get_vreg(ops[k]);
      if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || (k == 2 && defines))
        continue;
      const int pos = TCCIR_DECODE_VREG_POSITION(vr);
      if (pos < ntemps && (!ndef[pos] || defblk[pos] != blk))
        mtemp[pos] = 1;
    }
    if (!defines)
      continue;
    const int32_t dv = irop_get_vreg(ops[2]);
    if (dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP)
    {
      const int pos = TCCIR_DECODE_VREG_POSITION(dv);
      if (pos < ntemps)
      {
        if (ndef[pos])
          mtemp[pos] = 1;
        if (ndef[pos] < 2)
          ndef[pos]++;
        defblk[pos] = blk;
      }
    }
  }
  tcc_free(ndef);
  tcc_free(defblk);
  return mtemp;
}

static void lt_block_scope_check(TCCIRState *ir, const LtCalls *calls)
{
  BsCtx c;
  int n = ir->next_instruction_index;
  uint8_t *mtemp = NULL;
  if (!n || ((!ir->dp_nb_fnames || !ir->frame_obj_count) && !ir->dp_nb_vscopes))
    return;
  memset(&c, 0, sizeof c);
  c.ir = ir;
  c.calls = calls;
  c.ntemps = ir->next_temporary_variable;
  int ntargets = ir->frame_obj_count + ir->dp_nb_vscopes;
  for (int k = 0; k < ntargets; k++)
  {
    if (k < ir->frame_obj_count)
    {
      const int32_t *o = &ir->frame_objs[FRAME_OBJ_WORDS * k];
      int e = o[3] >> 4, name = 0;
      if (!o[4] || !e || e >= (1 << 26) || e - 1 >= n || o[4] - 1 >= e - 1 || o[2] <= 0)
        continue;
      for (int f = 0; f < ir->dp_nb_fnames; f++)
        if (ir->dp_fnames[2 * f] == o[0])
          name = ir->dp_fnames[2 * f + 1];
      if (!name)
        continue;
      c.target_vreg = -1;
      c.lo = o[0], c.hi = o[0] + o[2];
      c.start = o[4] - 1, c.end = e - 1;
      c.oname = name;
    }
    else
    {
      const int32_t *vs = &ir->dp_vscopes[4 * (k - ir->frame_obj_count)];
      if (vs[2] < 0 || vs[3] >= n || vs[2] >= vs[3])
        continue;
      c.target_vreg = vs[0];
      c.lo = c.hi = 0;
      c.start = vs[2], c.end = vs[3];
      c.oname = vs[1];
    }
    if (!c.cfg)
    {
      c.cfg = tcc_ir_cfg_build(ir);
      if (!c.cfg)
        break;
      tcc_ir_cfg_compute_rpo(c.cfg);
      mtemp = bs_multiblock_temps(ir, c.cfg, c.ntemps);
      bs_prepare_mem(&c);
    }
    /* the variables that may be given its address: a linear look, twice
       for copies between them (the dataflow decides where) */
    if (!c.tflag)
    {
      c.tflag = tcc_mallocz(c.ntemps + 1);
      c.tvar = tcc_mallocz((c.ntemps + 1) * sizeof(int32_t));
      c.tgen = tcc_mallocz((c.ntemps + 1) * sizeof(uint32_t));
      c.callv = tcc_mallocz(calls->n + 1);
    }
    c.nv = 0;
    c.nlocs = 0;
    for (int pass = 0; pass < 2; pass++)
    {
      memset(c.tflag, 0, c.ntemps + 1);
      memset(c.callv, 0, calls->n + 1);
      for (int i = 0; i < n; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        const IRRegistersConfig *cfg = &irop_config[q->op];
        IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
        IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
        IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
        int has = 0, id;
        for (int s = 0; s < 2 && !has; s++)
        {
          IROperand op = s ? src2 : src1;
          int32_t sv;
          if (irop_is_none(op))
            continue;
          if (lt_is_addr(op) || (!s && lt_lea_of_local(q, op)))
            has = c.target_vreg >= 0 ? irop_get_vreg(op) == c.target_vreg
                                     : irop_get_stack_offset(op) >= c.lo && irop_get_stack_offset(op) < c.hi;
          else if (op.is_lval && bs_loc(&c, op, 0) >= 0)
            has = 1;
          else if (irop_is_vreg_value(op) && (sv = irop_get_vreg(op)) >= 0)
            has = TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP
                      ? (TCCIR_DECODE_VREG_POSITION(sv) < c.ntemps && c.tflag[TCCIR_DECODE_VREG_POSITION(sv)]) ||
                            bs_var(&c, sv) >= 0
                      : bs_var(&c, sv) >= 0;
          if (s && q->op != TCCIR_OP_ADD)
            has = 0;
        }
        if (q->op == TCCIR_OP_FUNCPARAMVAL && has && (id = lt_borrowed_arg(ir, calls, src2)) >= 0)
          c.callv[id] = 1;
        if (q->op == TCCIR_OP_FUNCCALLVAL)
          has = cfg->has_src2 && (id = lt_call_id(ir, calls, src2)) >= 0 && c.callv[id];
        else if (!(q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_ADD ||
                   q->op == TCCIR_OP_SUB || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_STORE))
          has = 0;
        if (!has || irop_is_none(dest))
          continue;
        if (!irop_dest_defines_vreg(dest))
        {
          if (q->op == TCCIR_OP_STORE)
            bs_loc(&c, dest, 1);
          continue;
        }
        int32_t dv = irop_get_vreg(dest);
        if (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP)
        {
          int pos = TCCIR_DECODE_VREG_POSITION(dv);
          if (pos < c.ntemps)
            c.tflag[pos] = 1;
          if (pos < c.ntemps && mtemp[pos] && bs_var(&c, dv) < 0)
          {
            c.vars = lt_grow(c.vars, c.nv, sizeof(int32_t));
            c.vars[c.nv++] = dv;
          }
        }
        else if (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR && bs_var(&c, dv) < 0)
        {
          c.vars = lt_grow(c.vars, c.nv, sizeof(int32_t));
          c.vars[c.nv++] = dv;
        }
      }
    }
    int nitems = c.nv + c.nlocs;
    if (!nitems)
      continue;
    int nb = c.cfg->num_blocks;
    uint32_t *in_l = tcc_malloc(nb * sizeof(uint32_t)), *in_d = tcc_malloc(nb * sizeof(uint32_t));
    uint8_t *reached = tcc_malloc(nb);
    c.said = tcc_mallocz(nitems);
    tcc_state->diag_noabort++;
    for (c.base = 0; c.base < nitems; c.base += 32)
    {
      memset(in_l, 0, nb * sizeof(uint32_t));
      memset(in_d, 0, nb * sizeof(uint32_t));
      memset(reached, 0, nb);
      memset(c.callv, 0, calls->n + 1);
      reached[0] = 1;
      c.report = 0;
      for (int changed = 1; changed;)
      {
        changed = 0;
        for (int r = 0; r < c.cfg->rpo_count; r++)
        {
          int b = c.cfg->rpo_order[r];
          IRBasicBlock *bb = &c.cfg->blocks[b];
          if (!reached[b])
            continue;
          c.live = in_l[b];
          c.dead = in_d[b];
          bs_block(&c, b);
          int leaves = bb->end_idx > bb->start_idx && bs_in(&c, bb->end_idx - 1);
          for (int s = 0; s < bb->num_succs; s++)
          {
            int t = bb->succs[s];
            uint32_t l = c.live, d = c.dead;
            if (leaves && !bs_in(&c, c.cfg->blocks[t].start_idx))
              d |= l, l = 0;
            if ((in_l[t] | l) != in_l[t] || (in_d[t] | d) != in_d[t] || !reached[t])
              in_l[t] |= l, in_d[t] |= d, reached[t] = 1, changed = 1;
          }
        }
      }
      c.report = 1;
      for (int b = 0; b < nb; b++)
        if (reached[b])
        {
          c.live = in_l[b];
          c.dead = in_d[b];
          bs_block(&c, b);
        }
    }
    tcc_state->diag_noabort--;
    tcc_free(c.said);
    c.said = NULL;
    tcc_free(in_l);
    tcc_free(in_d);
    tcc_free(reached);
  }
  if (c.cfg)
    tcc_ir_cfg_free(c.cfg);
  tcc_free(mtemp);
  tcc_free(c.vars);
  tcc_free(c.locs);
  tcc_free(c.taddr);
  tcc_free(c.varp);
  tcc_free(c.vparam);
  tcc_free(c.pdef);
  tcc_free(c.tflag);
  tcc_free(c.tvar);
  tcc_free(c.tgen);
  tcc_free(c.callv);
}


/* ------------------------------------------------------------------------ */
/* -Wlifetime: a view does not escape (docs/static_analysis_todo.md, "`view`
 * does not escape").  A bit per view parameter, at its declared position:
 * the values that may point into what it points at -- the parameter, its
 * copies, p + n -- forward over the raw-IR CFG.  Reported where such a value
 * is returned from a function whose result does not borrow from that
 * parameter (borrows(...), or the elision: a view result borrows from every
 * view parameter), and where it is stored into a global or through a
 * parameter, which outlive the call. */

#define VE_ARGS YASC_BORROWS_ARGS
#define SC_NOADDR INT32_MIN /* not a frame address (the slot and dealloc checks) */
#define VE_PARAM (1ull << 63)
#define VE_FRAME_BASE (-0x7ffffff0) /* the base of an address in this frame (StackLoc) */
#define VE_BASE_LENIENT (-2)        /* copied from a local whose origin is not known: not reported */
#define VE_OFF_ANY INT32_MIN        /* somewhere past the base: an index that is not constant */
/* an owned variable's own value, not a view of it (bit 62); the owned
   variables are bits 32..61 */
#define VE_DIRECT (1ull << 62)
#define VE_OWNED_SHIFT 32
#define VE_MAX_OWNED 30
#define VE_OWNED (((1ull << VE_MAX_OWNED) - 1) << VE_OWNED_SHIFT)
#define VE_SRC (VE_ARGS | VE_OWNED) /* points into what some parameter points at: a lasting destination */
/* an address of, or a pointer read from, storage that outlives the call: a
   global, or what a parameter reaches */
#define VE_LAST (1ull << 31)

#define VE_NPATH 64
typedef struct VeCtx
{
  TCCIRState *ir;
  IRCFG *cfg;
  int32_t *vars; /* the followed variables' vregs */
  int nv;
  uint64_t *cur; /* [nv] walking a block */
  uint64_t *tmask;
  uint32_t *tgen;
  uint8_t *tmulti; /* a temp given its value in more than one place (`c ? a : b`): followed like a variable */
  int32_t *tmo_rec; /* 6 words/entry: (vreg, is_const, ab, ao, lb, lo) per def of a tmulti temp */
  int nb_tmo;
  uint32_t gen;
  int ntemps;
  int ptok[YASC_BORROWS_MAX_PARAMS]; /* a view parameter's name, by position */
  /* `out T * borrows(s) * view p`: what may be stored through each
     parameter (the positions its target borrows from) */
  uint64_t ptb[YASC_BORROWS_MAX_PARAMS];
  uint64_t allowed;                  /* the result's sources; ~0 when the result is no view */
  int report;
  int32_t *done; /* reported: line * 32 + position */
  int ndone;
  uint64_t *callarg; /* call_id -> the bits of its arguments the result borrows from */
  int ncalls;
  /* owned variables as sources: a view of one stored where it outlives the
     function, unless the variable itself moves somewhere lasting */
  int32_t ovreg[VE_MAX_OWNED];
  int otok[VE_MAX_OWNED], no;
  uint64_t moved;  /* owned variables handed on: into an owned destination, an owned parameter, the result */
  int *cand;       /* (line, owned index, where kind, where token, instruction) per view of one stored */
  int ncand;
  int *oev;        /* (instruction, owned index, 1 dropped / 0 moved or reassigned) */
  int noev;
  const char *limit; /* a table that does not hold the function: said once */
  int ret_owned;   /* the function's result is owned */
  /* borrows(member) members: per temp, block-local, the address it holds
     (base vreg + offset) and, for a pointer loaded from memory, where from */
  int32_t *tab, *tao, *tlb, *tlo, *tla; /* tla: the address a loaded pointer came from */
  /* an address at a variable index (tao VE_OFF_ANY): base + tco + var * tis,
     tix the variable (-1 none, -2 not one variable); an index value:
     (txv + txa) * txs */
  int32_t *tix, *tco, *tis, *txv, *txa, *txs;
  /* a pointer loaded with arithmetic folded in (`T <- p***DEREF*** ADD x`):
     the added part, tfo a constant, or tfx an index variable (-1 none, -2
     not one variable) plus tfc */
  int32_t *tfo, *tfx, *tfc;
  uint8_t *ltframe; /* per lt_vars entry: a pointer local that only ever holds addresses in this frame */
  /* the state past the followed variables (nw slots in all): for each local
     variable a borrows(member) store reads, where its value came from (two
     slots: a loaded pointer's origin, an address's) */
  int nw;
  int32_t ovar[16];
  int nov;
  /* borrows(member) members whose source member was freed or changed: a
     bit per (base, the object's start from it, entry), in the slot past the
     origins (nv + 2 * nov) */
  int32_t ibase[64], istart[64], ient[64];
  int32_t iidx[64]; /* the element's index variable: -1 none (a constant offset), -2 not known */
  int32_t icause[64]; /* killed only as what another item may be: that item (VE_ALIAS) */
  int ikline[64]; /* where each first went dead */
  int nitems;
  int fent[16], nfent; /* the entries this function stores or reads */
  /* a source member handed to a drop parameter dies after the call: per
     pending call (block-local), its object's base and offset */
  int32_t pk_call[16], pk_base[16], pk_off[16], pk_addr[16], pk_ix[16], pk_ic[16];
  /* the objects a pending call gets (block-local): call, base */
  int32_t pa_call[32], pa_base[32];
  int npa;
  /* a pointer loaded from (pb, po) -- `z->in` -- is a base of its own: id
     VE_PATH0 - k; ptk its member's name */
  int32_t pb[VE_NPATH], po[VE_NPATH], pix[VE_NPATH]; /* pix: an index variable, -1 none, -2 one of its own */
  int ptk[VE_NPATH], np;
  int overflow; /* more items or paths than the tables hold: said once */
  int npk;
  uint64_t *callall; /* call_id -> the view parameters its arguments point into */
  const char *fname;
  int32_t *idone; /* member reports at a call / a way out: (line * 64 + item) * 2 + kind */
  int nidone;
} VeCtx;

static int ve_item(VeCtx *c, int32_t base, int32_t start, int e, int32_t idx)
{
  for (int i = 0; i < c->nitems; i++)
    if (c->ibase[i] == base && c->istart[i] == start && c->ient[i] == e && c->iidx[i] == idx)
      return i;
  if (c->nitems == 64)
  {
    c->overflow = 1;
    return -1;
  }
  c->ibase[c->nitems] = base, c->istart[c->nitems] = start, c->ient[c->nitems] = e, c->iidx[c->nitems] = idx;
  return c->nitems++;
}

static int ve_base_alias(VeCtx *c, int32_t a, int32_t b, int depth);
static int ve_path_uses(VeCtx *c, int32_t base, int32_t v);

/* items I and J may be the same member of the same element: one of them is
   at a variable index (or one not known), or their objects are reached
   through pointers at indexes that may be equal (`o->in[i]`, `o->in[j]`) */
static int ve_item_alias(VeCtx *c, int i, int j)
{
  if (i == j || c->ient[i] != c->ient[j])
    return 0;
  if (c->ibase[i] != c->ibase[j])
    return ve_base_alias(c, c->ibase[i], c->ibase[j], 0) &&
           ((c->istart[i] == c->istart[j] && c->iidx[i] == c->iidx[j]) ||
            ((c->iidx[i] != -1 || c->iidx[j] != -1) &&
             !(c->iidx[i] == c->iidx[j] && c->istart[i] != c->istart[j] && c->iidx[i] >= 0)));
  return (c->iidx[i] != -1 || c->iidx[j] != -1) &&
         !(c->iidx[i] == c->iidx[j] && c->istart[i] != c->istart[j] && c->iidx[i] >= 0);
}

/* the temp VREG holds a borrows(member) member's address: its entry */
static int ve_fload(TCCIRState *ir, int32_t vreg)
{
  for (int k = 0; k < ir->lt_nb_floads; k++)
    if (ir->lt_floads[2 * k] == vreg)
      return ir->lt_floads[2 * k + 1];
  return -1;
}

/* the source member at (base, off) is freed or changed (at LINE): the
   members that borrow from it are dead */
#define VE_DEAD(c) ((c)->cur[(c)->nv + 2 * (c)->nov])
/* of them, those killed through a member's address the frontend named as a
   source (not just any store at that offset): the way-out and call rules */
#define VE_SURE(c) ((c)->cur[(c)->nv + 2 * (c)->nov + 1])
/* set to null or static storage: a change of its source leaves it alone */
#define VE_DET(c) ((c)->cur[(c)->nv + 2 * (c)->nov + 2])
/* dead, and its base pointer or index variable changed since: no store
   names it again */
#define VE_LOST(c) ((c)->cur[(c)->nv + 2 * (c)->nov + 3])
/* dead only because an item it may be was killed (icause): back with it */
#define VE_ALIAS(c) ((c)->cur[(c)->nv + 2 * (c)->nov + 4])

/* CAUSE: the item whose kill this is an alias of (-1: killed itself) */
static void ve_kill_item(VeCtx *c, int it, int line, int sure, int cause)
{
  if (it < 0 || ((VE_DET(c) >> it) & 1))
    return;
  if (!c->ikline[it])
    c->ikline[it] = line;
  if (cause < 0)
    VE_ALIAS(c) &= ~(1ull << it);
  else if (!((VE_DEAD(c) >> it) & 1))
    VE_ALIAS(c) |= 1ull << it, c->icause[it] = cause;
  VE_DEAD(c) |= 1ull << it;
  if (sure)
    VE_SURE(c) |= 1ull << it;
}

/* the source member at (base, off) -- off VE_OFF_ANY: at base + ic + ix *
   scale -- is freed or changed (at LINE, through the address in AV): the
   members that borrow from it are dead, and what an index may make the same */
static void ve_kill_sources(VeCtx *c, int32_t base, int32_t off, int line, int32_t av, int32_t ix, int32_t ic)
{
  if (base == -1 || base == VE_BASE_LENIENT)
    return;
  for (int f = 0; f < c->nfent; f++)
  {
    YascFieldBorrows *e = yasc_field_borrows(c->fent[f]);
    int sure = ve_fsrc(c->ir, av, c->fent[f]);
    for (int k = 0; e && k < e->nsrc; k++)
      if (e->src_off[k] >= 0)
      {
        int it;
        if (off != VE_OFF_ANY)
          it = ve_item(c, base, off - e->src_off[k], c->fent[f], -1);
        else if (ix >= 0)
          it = ve_item(c, base, ic - e->src_off[k], c->fent[f], ix);
        else if (sure)
          it = ve_item(c, base, VE_OFF_ANY, c->fent[f], -2); /* some element */
        else
          continue;
        ve_kill_item(c, it, line, sure, -1);
        if (it >= 0 && (c->iidx[it] == -2 || ve_path_uses(c, c->ibase[it], -2)))
          VE_LOST(c) |= 1ull << it;
        for (int j = 0; it >= 0 && j < c->nitems; j++)
          if (ve_item_alias(c, it, j))
            ve_kill_item(c, j, line, sure, it);
      }
  }
}

/* the index part of the address temp VR holds (none: *IX -1) */
static void ve_addr_ix(VeCtx *c, int32_t vr, int32_t *ix, int32_t *ic)
{
  int pos = vr >= 0 ? TCCIR_DECODE_VREG_POSITION(vr) : 0;
  *ix = -1, *ic = 0;
  if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && pos < c->ntemps && c->tgen[pos] == c->gen)
    *ix = c->tix[pos], *ic = c->tco[pos];
}

#define VE_PATH0 (-0x40000000)
#define VE_IS_PATH(b) ((b) <= VE_PATH0 && (b) > VE_PATH0 - VE_NPATH)

/* the pointer loaded from BASE + OFF (+ IDX * scale): its path */
static int ve_path(VeCtx *c, int32_t base, int32_t off, int32_t idx, int tok)
{
  for (int k = 0; k < c->np; k++)
    if (c->pb[k] == base && c->po[k] == off && c->pix[k] == idx)
      return VE_PATH0 - k;
  if (c->np == VE_NPATH)
  {
    c->overflow = 1;
    return -1;
  }
  c->pb[c->np] = base, c->po[c->np] = off, c->pix[c->np] = idx, c->ptk[c->np] = tok;
  return VE_PATH0 - c->np++;
}

/* bases A and B: 2 the same object, 1 maybe (paths through indexes that
   may be equal), 0 not as far as the check knows */
static int ve_base_alias(VeCtx *c, int32_t a, int32_t b, int depth)
{
  if (a == b)
    return 2;
  if (!VE_IS_PATH(a) || !VE_IS_PATH(b) || depth > 32)
    return 0;
  int ka = VE_PATH0 - a, kb = VE_PATH0 - b;
  if (!ve_base_alias(c, c->pb[ka], c->pb[kb], depth + 1))
    return 0;
  if (c->pix[ka] == c->pix[kb] && c->pix[ka] != -2)
    return c->po[ka] == c->po[kb] ? 1 : 0; /* the same index, another offset: another element */
  return 1;
}

/* path P (or one it is reached through) is at index variable V */
static int ve_path_uses(VeCtx *c, int32_t base, int32_t v)
{
  for (int d = 0; VE_IS_PATH(base) && d < VE_NPATH; d++)
  {
    if (c->pix[VE_PATH0 - base] == v)
      return 1;
    base = c->pb[VE_PATH0 - base];
  }
  return 0;
}

/* the member noted at the address in temp VR: its name */
static int ve_member_tok(TCCIRState *ir, int32_t vr)
{
  for (int k = 0; vr >= 0 && k < ir->lt_nb_members; k++)
    if (ir->lt_members[k].vreg == vr)
      return ir->lt_members[k].ntok ? ir->lt_members[k].ntok : ir->lt_members[k].tok;
  return 0;
}

static void ve_resolve_addr(VeCtx *c, int32_t vr, int32_t *base, int32_t *off, int32_t *ix, int32_t *ic, int depth);

/* temp T (this block's) holds a loaded pointer */
static int ve_loaded(VeCtx *c, int32_t t)
{
  int pos = t >= 0 ? TCCIR_DECODE_VREG_POSITION(t) : 0;
  return t >= 0 && TCCIR_DECODE_VREG_TYPE(t) == TCCIR_VREG_TYPE_TEMP && pos < c->ntemps && c->tgen[pos] == c->gen &&
         c->tab[pos] == -1 && c->tla[pos] >= 0;
}

/* the pointer temp T loaded (before any arithmetic folded into the load):
   the path of the place it came from (`z->in`, `o->in[i]`) -- the same at
   every load; a place at an index that is not one variable is a path of
   its own, the same only at that load */
static int32_t ve_loaded_path(VeCtx *c, int32_t t, int depth)
{
  int pos = TCCIR_DECODE_VREG_POSITION(t);
  int32_t la = c->tla[pos], b, off, ix, ic, idx = -1;
  ve_resolve_addr(c, la, &b, &off, &ix, &ic, depth + 1);
  if (b == -1 || b == VE_BASE_LENIENT)
    return t;
  if (off == VE_OFF_ANY)
  {
    if (ix >= 0)
      idx = ix, off = ic;
    else
      idx = -2, off = la;
  }
  int32_t id = ve_path(c, b, off, idx, ve_member_tok(c->ir, la));
  return id == -1 ? t : id;
}

/* the address in vreg VR as an object's base and an offset (VE_OFF_ANY:
   *IX an index variable plus *IC, or -2): a pointer loaded from a known
   place is that place's path */
static void ve_resolve_addr(VeCtx *c, int32_t vr, int32_t *base, int32_t *off, int32_t *ix, int32_t *ic, int depth)
{
  int pos = vr >= 0 ? TCCIR_DECODE_VREG_POSITION(vr) : 0;
  *base = vr, *off = 0, *ix = -1, *ic = 0;
  if (vr < 0 || depth > 8 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || pos >= c->ntemps ||
      c->tgen[pos] != c->gen)
    return;
  if (c->tab[pos] != -1)
  {
    /* an address computed from a base: the base may itself be a loaded pointer */
    int32_t b = c->tab[pos];
    if (ve_loaded(c, b))
    {
      int32_t lp = ve_loaded_path(c, b, depth + 1), bp = TCCIR_DECODE_VREG_POSITION(b);
      /* arithmetic folded into that load comes first */
      if (c->tfx[bp] != -1 || c->tao[pos] == VE_OFF_ANY)
      {
        *base = lp, *off = VE_OFF_ANY;
        if (c->tfx[bp] >= 0 && c->tix[pos] < 0 && c->tao[pos] != VE_OFF_ANY)
          *ix = c->tfx[bp], *ic = c->tfc[bp] + c->tao[pos];
        else if (c->tfx[bp] == -1 && c->tix[pos] >= 0)
          *ix = c->tix[pos], *ic = c->tco[pos] + c->tfo[bp];
        else
          *ix = -2;
        return;
      }
      *base = lp, *off = c->tao[pos] + c->tfo[bp];
      return;
    }
    *base = b, *off = c->tao[pos], *ix = c->tix[pos], *ic = c->tco[pos];
    return;
  }
  if (c->tla[pos] >= 0)
  {
    /* a loaded pointer, maybe with arithmetic folded in */
    *base = ve_loaded_path(c, vr, depth + 1);
    if (c->tfx[pos] == -1)
      *off = c->tfo[pos];
    else
      *off = VE_OFF_ANY, *ix = c->tfx[pos], *ic = c->tfc[pos];
  }
}


/* the variable or parameter a base (a path's too) starts from */
static int32_t ve_root(VeCtx *c, int32_t base)
{
  for (int d = 0; VE_IS_PATH(base) && d < VE_NPATH; d++)
    base = c->pb[VE_PATH0 - base];
  return base;
}

/* BASE is path P, or reached through it */
static int ve_under(VeCtx *c, int32_t base, int32_t p)
{
  for (int d = 0; VE_IS_PATH(base) && d < VE_NPATH; d++)
  {
    if (base == p)
      return 1;
    base = c->pb[VE_PATH0 - base];
  }
  return 0;
}

/* an index value: a variable or parameter, or a temp holding (var + a) * s */
static int ve_index(VeCtx *c, IROperand op, int32_t *v, int32_t *a, int32_t *sc)
{
  int32_t r = irop_is_none(op) || !irop_is_vreg_value(op) ? -1 : irop_get_vreg(op);
  int pos;
  if (r < 0)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(r) == TCCIR_VREG_TYPE_VAR || TCCIR_DECODE_VREG_TYPE(r) == TCCIR_VREG_TYPE_PARAM)
  {
    *v = r, *a = 0, *sc = 1;
    return 1;
  }
  pos = TCCIR_DECODE_VREG_POSITION(r);
  if (TCCIR_DECODE_VREG_TYPE(r) == TCCIR_VREG_TYPE_TEMP && pos < c->ntemps && c->tgen[pos] == c->gen &&
      c->txv[pos] >= 0)
  {
    *v = c->txv[pos], *a = c->txa[pos], *sc = c->txs[pos];
    return 1;
  }
  return 0;
}

#define VE_ORIGIN_NONE 0ull     /* nothing reached this point yet */
#define VE_ORIGIN_UNKNOWN (~0ull) /* paths disagree, or not a followed origin */
#define VE_ORIGIN_NOTHING (1ull << 32) /* known to have none of that kind (a loaded pointer is no member's address) */

static uint64_t ve_origin(int32_t base, int32_t off)
{
  uint64_t o = ((uint64_t)(uint32_t)base << 32) | (uint32_t)off;
  return base == -1 || o == VE_ORIGIN_NONE || o == VE_ORIGIN_UNKNOWN ? VE_ORIGIN_UNKNOWN : o;
}

static uint64_t ve_origin_join(uint64_t a, uint64_t b)
{
  return a == VE_ORIGIN_NONE ? b : b == VE_ORIGIN_NONE || a == b ? a : VE_ORIGIN_UNKNOWN;
}

static int ve_ovar(VeCtx *c, int32_t vreg)
{
  for (int i = 0; i < c->nov; i++)
    if (c->ovar[i] == vreg)
      return i;
  return -1;
}


/* the address operand vreg VR holds: a base and an offset */
static void ve_addr(VeCtx *c, int32_t vr, int32_t *base, int32_t *off)
{
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && pos < c->ntemps && c->tgen[pos] == c->gen &&
      c->tab[pos] != -1)
  {
    *base = c->tab[pos];
    *off = c->tao[pos];
    return;
  }
  *base = vr;
  *off = 0;
}

/* like ve_addr, also accepting a single-def temp from an earlier block
   (e.g. a ternary's destination or arm address computed before the branch) */
static void ve_addr_s(VeCtx *c, int32_t vr, int32_t *base, int32_t *off)
{
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && pos < c->ntemps && !c->tmulti[pos] && c->tgen[pos] &&
      c->tab[pos] != -1)
  {
    *base = c->tab[pos];
    *off = c->tao[pos];
    return;
  }
  ve_addr(c, vr, base, off);
}

/* instruction I stores into a borrows(member) member: its entry, or -1 */
static int ve_fstore(TCCIRState *ir, int i)
{
  for (int k = 0; k < ir->lt_nb_fstores; k++)
    if (i >= ir->lt_fstores[3 * k] && i < ir->lt_fstores[3 * k + 1])
      return ir->lt_fstores[3 * k + 2];
  return -1;
}

/* VR is the result of `c ? a : b` read after the arms' blocks: where it
   points is not known here */
static int ve_joined(const VeCtx *c, int32_t vr)
{
  int pos = TCCIR_DECODE_VREG_POSITION(vr);
  return vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && pos < c->ntemps && c->tmulti[pos] &&
         c->tgen[pos] != c->gen;
}

static int ve_origin_ok(YascFieldBorrows *e, int32_t db, int32_t doff, int32_t ab, int32_t ao, int32_t lb, int32_t lo)
{
  if (lb == VE_BASE_LENIENT && ab == VE_BASE_LENIENT)
    return 1;
  if (doff == VE_OFF_ANY)
    return 1; /* the member's own address is not known exactly */
  for (int k = 0; k < e->nsrc; k++)
  {
    int arr = e->src_off[k] < 0, so = arr ? ~e->src_off[k] : e->src_off[k];
    /* an array member: anywhere in it (or just past it); a pointer member:
       what was loaded from it, plus anything */
    /* copied from a local whose origin of that kind is not known: not reported */
    if ((arr && ab == VE_BASE_LENIENT) || (!arr && lb == VE_BASE_LENIENT))
      return 1;
    if (arr && ab == db &&
        (ao == VE_OFF_ANY || (ao - doff >= so - e->self_off && ao - doff <= so - e->self_off + e->src_size[k])))
      return 1;
    if (!arr && lb == db && lo - doff == so - e->self_off)
      return 1;
  }
  return 0;
}

static void ve_tmo_record(VeCtx *c, int32_t vreg, const IRQuadCompact *q, IROperand src1, IROperand src2, int32_t ab,
                          int32_t ao, int32_t lb, int32_t lo)
{
  int pos = TCCIR_DECODE_VREG_POSITION(vreg);
  if (!c->ir->lt_nb_fstores || c->report || TCCIR_DECODE_VREG_TYPE(vreg) != TCCIR_VREG_TYPE_TEMP || pos >= c->ntemps ||
      !c->tmulti[pos])
    return;
  int is_const = (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && irop_is_none(src2) &&
                 (irop_is_none(src1) || (!irop_is_vreg_value(src1) &&
                                         !(src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG)));
  for (int k = 0; k < c->nb_tmo; k++)
  {
    const int32_t *r = &c->tmo_rec[6 * k];
    if (r[0] == vreg && r[1] == is_const && r[2] == ab && r[3] == ao && r[4] == lb && r[5] == lo)
      return;
  }
  c->tmo_rec = lt_grow(c->tmo_rec, c->nb_tmo, 6 * sizeof(int32_t));
  int32_t *r = &c->tmo_rec[6 * c->nb_tmo++];
  r[0] = vreg, r[1] = is_const, r[2] = ab, r[3] = ao, r[4] = lb, r[5] = lo;
}

/* the value stored into member entry E at address (db, doff) points into a
   member it names, of the same object (or is null / static) */
static int ve_field_ok(VeCtx *c, YascFieldBorrows *e, IROperand val, int32_t db, int32_t doff)
{
  int32_t vr = irop_is_none(val) ? -1 : irop_get_vreg(val), pos;
  if (irop_is_none(val) || !irop_is_vreg_value(val) || vr < 0)
    return 1; /* a constant: null, or an address of static storage */
  if (ve_joined(c, vr))
  {
    for (int k = 0; k < c->nb_tmo; k++)
    {
      const int32_t *r = &c->tmo_rec[6 * k];
      if (r[0] != vr)
        continue;
      if (!r[1] && !ve_origin_ok(e, db, doff, r[2], r[3], r[4], r[5]))
        return 0;
    }
    return 1;
  }
  pos = TCCIR_DECODE_VREG_POSITION(vr);
  int32_t ab, ao, lb, lo;
  if (TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR)
  {
    /* a local variable: where its value came from, on every path here */
    int k = ve_ovar(c, vr);
    uint64_t lo64 = k >= 0 ? c->cur[c->nv + 2 * k] : VE_ORIGIN_UNKNOWN,
             ao64 = k >= 0 ? c->cur[c->nv + 2 * k + 1] : VE_ORIGIN_UNKNOWN;
    lb = lo64 == VE_ORIGIN_NOTHING ? -1 : lo64 == VE_ORIGIN_UNKNOWN || lo64 == VE_ORIGIN_NONE ? VE_BASE_LENIENT
                                                                                              : (int32_t)(lo64 >> 32);
    lo = (int32_t)(uint32_t)lo64;
    ab = ao64 == VE_ORIGIN_NOTHING ? -1 : ao64 == VE_ORIGIN_UNKNOWN || ao64 == VE_ORIGIN_NONE ? VE_BASE_LENIENT
                                                                                              : (int32_t)(ao64 >> 32);
    ao = (int32_t)(uint32_t)ao64;
  }
  else if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || pos >= c->ntemps || c->tgen[pos] != c->gen)
    return 0;
  else
    ab = c->tab[pos], ao = c->tao[pos], lb = c->tlb[pos], lo = c->tlo[pos];
  return ve_origin_ok(e, db, doff, ab, ao, lb, lo);
}

static int ve_owned(VeCtx *c, int32_t vreg)
{
  for (int i = 0; i < c->no; i++)
    if (c->ovreg[i] == vreg)
      return i;
  return -1;
}

/* instruction I is part of a store into an owned pointer (vstore's record) */
static int ve_ostore(TCCIRState *ir, int i)
{
  for (int k = 0; k < ir->lt_nb_ostores; k++)
    if (i >= ir->lt_ostores[2 * k] && i < ir->lt_ostores[2 * k + 1])
      return 1;
  return 0;
}

static void ve_candidate(VeCtx *c, int line, uint64_t m, int kind, int tok, int at)
{
  for (int j = 0; j < c->no; j++)
    if (m & (1ull << (VE_OWNED_SHIFT + j)))
    {
      c->cand = lt_grow(c->cand, c->ncand, 5 * sizeof(int));
      c->cand[5 * c->ncand] = line;
      c->cand[5 * c->ncand + 1] = j;
      c->cand[5 * c->ncand + 2] = kind;
      c->cand[5 * c->ncand + 3] = tok;
      c->cand[5 * c->ncand + 4] = at;
      c->ncand++;
    }
}

static void ve_owner_event(VeCtx *c, uint64_t m, int at, int dropped)
{
  for (int j = 0; j < c->no; j++)
    if (m & (1ull << (VE_OWNED_SHIFT + j)))
    {
      c->oev = lt_grow(c->oev, c->noev, 3 * sizeof(int));
      c->oev[3 * c->noev] = at;
      c->oev[3 * c->noev + 1] = j;
      c->oev[3 * c->noev + 2] = dropped;
      c->noev++;
    }
}

/* Is owner J, a view of which is stored at instruction AT, dropped on some
   path from there -- before it is moved on or given another object? */
static int ve_dropped_after(VeCtx *c, int at, int j)
{
  const int nb = c->cfg->num_blocks;
  uint8_t *seen = tcc_mallocz(nb);
  int *work = tcc_malloc((nb + 1) * sizeof(int));
  int top = 0, found = 0, b = c->cfg->instr_to_block[at], i = at + 1;
  for (;;)
  {
    const IRBasicBlock *bb = &c->cfg->blocks[b];
    int stop = 0;
    for (; i < bb->end_idx && !stop && !found; i++)
      for (int e = 0; e < c->noev; e++)
        if (c->oev[3 * e] == i && c->oev[3 * e + 1] == j)
        {
          if (c->oev[3 * e + 2])
            found = 1;
          else
            stop = 1;
        }
    if (found)
      break;
    if (!stop)
      for (int k = 0; k < bb->num_succs; k++)
        if (!seen[bb->succs[k]])
          seen[bb->succs[k]] = 1, work[top++] = bb->succs[k];
    if (!top)
      break;
    b = work[--top];
    i = c->cfg->blocks[b].start_idx;
  }
  tcc_free(seen);
  tcc_free(work);
  return found;
}

/* a temp or a variable that holds a pointer */
static int ve_ptr_dest(VeCtx *c, int32_t vreg)
{
  if (vreg >= 0 && TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR)
  {
    for (int i = 0; i < c->ir->lt_nb_vars; i++)
      if (c->ir->lt_vars[i].vreg == vreg)
        return 1;
    return 0;
  }
  return lt_ptr_temp(c->ir, vreg);
}

/* the bits of a pointer read through an address whose value is V */
static uint64_t ve_through(uint64_t v)
{
  return (v & VE_SRC) | (v & (VE_PARAM | VE_LAST) ? VE_LAST : 0);
}

/* the call an argument or a call instruction belongs to, its record */
static IRLtCall *ve_call(VeCtx *c, IROperand enc_op, int *call_id, int *k)
{
  int64_t enc = irop_get_imm64_ex(c->ir, enc_op);
  *call_id = TCCIR_DECODE_CALL_ID(enc);
  *k = TCCIR_DECODE_PARAM_IDX(enc);
  return *call_id >= 0 && *call_id < c->ir->lt_nb_calls && *call_id < c->ncalls ? &c->ir->lt_calls[*call_id] : NULL;
}

static int ve_var(VeCtx *c, int32_t vreg)
{
  for (int i = 0; i < c->nv; i++)
    if (c->vars[i] == vreg)
      return i;
  return -1;
}

/* a vreg's value: the bits of the view parameters it may point into */
static uint64_t ve_vreg(VeCtx *c, int32_t vreg)
{
  int v;
  switch (TCCIR_DECODE_VREG_TYPE(vreg))
  {
  case TCCIR_VREG_TYPE_TEMP:
  {
    int pos = TCCIR_DECODE_VREG_POSITION(vreg);
    if (pos < c->ntemps && c->tmulti[pos] && (v = ve_var(c, vreg)) >= 0)
      return c->cur[v];
    return pos < c->ntemps && c->tgen[pos] == c->gen ? c->tmask[pos] : 0;
  }
  case TCCIR_VREG_TYPE_PARAM:
  case TCCIR_VREG_TYPE_VAR:
    if ((v = ve_owned(c, vreg)) >= 0)
      return (1ull << (VE_OWNED_SHIFT + v)) | VE_DIRECT |
             (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM ? VE_PARAM : 0);
    if ((v = ve_var(c, vreg)) >= 0)
      return c->cur[v];
    return TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM ? VE_PARAM : 0;
  }
  return 0;
}

static uint64_t ve_value(VeCtx *c, IROperand op)
{
  int32_t vreg;
  if (!irop_is_none(op) && irop_get_tag(op) == IROP_TAG_SYMREF)
    return VE_LAST;
  if (irop_is_none(op) || (vreg = irop_get_vreg(op)) < 0 || !irop_is_vreg_value(op))
    return 0;
  return ve_vreg(c, vreg);
}

/* NOTE: WHERE is a parameter whose target borrows from nothing: suggest borrows */
static void ve_report(VeCtx *c, int line, uint64_t m, const char *how, const char *where, int note)
{
  for (int k = 0; k < YASC_BORROWS_MAX_PARAMS; k++)
  {
    int key = line * 32 + k, seen = 0;
    if (!(m & (1ull << k)) || !c->ptok[k])
      continue;
    for (int i = 0; i < c->ndone && !seen; i++)
      seen = c->done[i] == key;
    if (seen)
      continue;
    c->done = lt_grow(c->done, c->ndone, sizeof(int32_t));
    c->done[c->ndone++] = key;
    tcc_warning_c(warn_lifetime)("%i:'%s' is a view: it cannot leave the function (%s%s%s)", line,
                                 get_tok_str(c->ptok[k], NULL), how, where ? where : "", where ? "'" : "");
    /* through a parameter: what it points at (a view by default) may
       borrow from this one instead */
    if (note)
    {
      const char *src = get_tok_str(c->ptok[k], NULL);
      tcc_note("%i:when what '%s' points at comes from '%s', say so: '*borrows(%s) *%s'", line, where, src, src,
               where);
    }
  }
}

/* item IT's object, by its base pointer (its name, a token, in *TOK):
   0 dies with the function or is not followed; 1 outlives it (a view
   parameter, a pointer local that may point past this frame): a dead member
   is said at a way out and at a call; 2 is owned here (an owned parameter
   or local): said where the object leaves, handed to a call, stored or
   returned */
static int ve_item_outlives(VeCtx *c, int it, int *tok)
{
  int32_t base = ve_root(c, c->ibase[it]);
  if (base < 0 || (TCCIR_DECODE_VREG_TYPE(base) != TCCIR_VREG_TYPE_PARAM &&
                   TCCIR_DECODE_VREG_TYPE(base) != TCCIR_VREG_TYPE_VAR))
    return 0;
  for (int i = 0; i < c->ir->lt_nb_vars; i++)
  {
    IRLtVar *lv = &c->ir->lt_vars[i];
    if (lv->vreg == base)
    {
      *tok = lv->tok;
      if (lv->silent || lv->untracked)
        return 0;
      if (lv->kind & LTV_OWNED)
        return 2;
      return c->ltframe && c->ltframe[i] ? 0 : 1;
    }
  }
  return 0;
}

static const char *ve_int_name(TCCIRState *ir, int32_t vreg)
{
  for (int k = 0; k < ir->lt_nb_inames; k++)
    if (ir->lt_inames[2 * k] == vreg)
      return get_tok_str(ir->lt_inames[2 * k + 1], NULL);
  return "?";
}

/* argument K (past the hidden ones) of CALL goes to a deallocator's
   `drop void *` parameter: the block is freed, what is in it never read */
static int ve_dealloc_arg(IRLtCall *call, int k)
{
  Sym *f, *pa;
  if (!call || !call->known || k < 0 || k >= 32 || !((call->drop >> k) & 1) || !call->callee ||
      !(f = sym_find(call->callee)) || (f->type.t & VT_BTYPE) != VT_FUNC || !f->type.ref)
    return 0;
  pa = sym_first(f->type.ref);
  for (int i = 0; pa && i < k; i++)
    pa = pa->next;
  return pa && (pa->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && pa->type.ref &&
         (pa->type.ref->type.t & VT_BTYPE) == VT_VOID;
}

/* per lt_vars entry: a pointer local whose every value is an address in
   this frame (`struct s *p = &local;`): its object dies with the function */
static uint8_t *ve_frame_locals(TCCIRState *ir)
{
  const int n = ir->next_instruction_index, nl = ir->lt_nb_vars;
  uint8_t *fr = tcc_mallocz(nl + 1), *other = tcc_mallocz(nl + 1);
  for (int round = 0; round < 3; round++)
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *cfg = &irop_config[q->op];
      IROperand d = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      IROperand s1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
      int32_t dv, sv;
      int li = -1, si = -1;
      if (irop_is_none(d) || !irop_dest_defines_vreg(d) || (dv = irop_get_vreg(d)) < 0 ||
          TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_VAR)
        continue;
      for (int k = 0; k < nl && li < 0; k++)
        if (ir->lt_vars[k].vreg == dv)
          li = k;
      if (li < 0)
        continue;
      /* an address in this frame (`p = &local`, whatever op takes it) */
      if (!irop_is_none(s1) && irop_get_tag(s1) == IROP_TAG_STACKOFF && !s1.is_lval)
        fr[li] |= 1;
      else if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && irop_is_vreg_value(s1) &&
               (sv = irop_get_vreg(s1)) >= 0)
      {
        for (int k = 0; k < nl && si < 0; k++)
          if (ir->lt_vars[k].vreg == sv)
            si = k;
        if (si >= 0 && fr[si] && !other[si])
          fr[li] |= 1;
        else
          other[li] = 1;
      }
      else
        other[li] = 1;
    }
  for (int k = 0; k < nl; k++)
    fr[k] = fr[k] && !other[k];
  tcc_free(other);
  return fr;
}

static int ve_iseen(VeCtx *c, int key)
{
  for (int i = 0; i < c->nidone; i++)
    if (c->idone[i] == key)
      return 1;
  c->idone = lt_grow(c->idone, c->nidone, sizeof(int32_t));
  c->idone[c->nidone++] = key;
  return 0;
}

/* a dead member reached through a view parameter, at a call that may read
   it (CALLEE: the call's name, NULL at a way out of the function) */
static void ve_item_report(VeCtx *c, int it, int line, const char *callee)
{
  int ptok = 0, kind;
  YascFieldBorrows *e = yasc_field_borrows(c->ient[it]);
  /* a way out: an object owned here is freed or leaves (said there) */
  if (!e || !(kind = ve_item_outlives(c, it, &ptok)) || (!callee && kind != 1) ||
      ve_iseen(c, (line * 64 + it) * 2 + (callee != NULL)))
    return;
  int k = 0;
  while (k < e->nsrc && e->src_off[k] < 0)
    k++;
  char pn[64], base[96], bn[128], on[128];
  /* the root's name, then each loaded member: `z->in` */
  {
    int32_t chain[VE_NPATH];
    int nc = 0;
    for (int32_t b = c->ibase[it]; VE_IS_PATH(b) && nc < VE_NPATH; b = c->pb[VE_PATH0 - b])
      chain[nc++] = VE_PATH0 - b;
    pstrcpy(pn, sizeof pn, get_tok_str(ptok, NULL));
    while (nc--)
    {
      int k = chain[nc];
      /* a member (`->in`), or an element of what the path so far points at (`[i]`) */
      if (c->ptk[k])
      {
        pstrcat(pn, sizeof pn, "->");
        pstrcat(pn, sizeof pn, get_tok_str(c->ptk[k], NULL));
      }
      else if (c->pix[k] == -1)
        pstrcat(pn, sizeof pn, c->po[k] ? "->?" : "[0]");
      if (c->pix[k] >= 0)
      {
        pstrcat(pn, sizeof pn, "[");
        pstrcat(pn, sizeof pn, ve_int_name(c->ir, c->pix[k]));
        pstrcat(pn, sizeof pn, "]");
      }
      else if (c->pix[k] == -2)
        pstrcat(pn, sizeof pn, "[?]");
    }
  }
  if (c->iidx[it] == -1)
    snprintf(base, sizeof base, "%s->", pn);
  else if (c->iidx[it] == -2)
    snprintf(base, sizeof base, "%s[?].", pn);
  else
    snprintf(base, sizeof base, "%s[%s].", pn, ve_int_name(c->ir, c->iidx[it]));
  pstrcpy(bn, sizeof bn, base);
  pstrcat(bn, sizeof bn, get_tok_str(e->self_tok, NULL));
  pstrcpy(on, sizeof on, base);
  pstrcat(on, sizeof on, k < e->nsrc ? get_tok_str(e->src_tok[k], NULL) : "?");
  if (callee)
    tcc_warning_c(warn_lifetime)("%i:'%s' borrows from '%s', which was freed or changed at line %d: set '%s' "
                                 "again (or to nullptr) before %s",
                                 line, bn, on, c->ikline[it], bn, callee);
  else
    tcc_warning_c(warn_lifetime)("%i:'%s' borrows from '%s', which is freed or changed here: set '%s' again "
                                 "(or to nullptr) before '%s' returns",
                                 line, bn, on, bn, c->fname);
  if (c->iidx[it] == -2 || ve_path_uses(c, c->ibase[it], -2))
    tcc_note("%i:an element at an index that is not one variable is never the same twice: put the index in a "
             "variable",
             line);
}

static void ve_block(VeCtx *c, int b)
{
  TCCIRState *ir = c->ir;
  IRBasicBlock *bb = &c->cfg->blocks[b];
  c->gen++;
  c->npk = 0;
  c->npa = 0;
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    uint64_t v1 = ve_value(c, src1), v2 = ve_value(c, src2);
    int call_id, k;
    IRLtCall *call;

    /* the view parameters a call's arguments point into, and the owned
       variables it gets (not a deallocator's `drop void *`: it frees the
       block without reading what is in it) */
    if (q->op == TCCIR_OP_FUNCPARAMVAL && c->nfent && (call = ve_call(c, src2, &call_id, &k)))
    {
      int dealloc = ve_dealloc_arg(call, k - call->implicit);
      int32_t av = irop_is_none(src1) || !irop_is_vreg_value(src1) ? -1 : irop_get_vreg(src1), ab2, ao2;
      c->callall[call_id] |= v1 & (VE_ARGS | (dealloc ? 0 : VE_OWNED));
      /* the object the argument points at, by its base (`z`, `z->in`) */
      if (av >= 0 && !dealloc && c->npa < 32)
      {
        int32_t ax2, ac2;
        ve_resolve_addr(c, av, &ab2, &ao2, &ax2, &ac2, 0);
        c->pa_call[c->npa] = call_id, c->pa_base[c->npa++] = ab2;
      }
    }
    /* a call: a dead member of a caller's object it may read (it gets the
       object, or is not a system header's -- the object may be reachable
       from elsewhere); then what its drop arguments freed */
    if ((q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && cfg->has_src2 && c->nfent)
    {
      call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
      call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
      uint64_t dead = VE_SURE(c), args = call_id >= 0 && call_id < c->ncalls ? c->callall[call_id] : 0;
      for (int it = 0; c->report && dead && it < c->nitems; it++)
      {
        int v, ptok, kind;
        if (!((dead >> it) & 1) || !(kind = ve_item_outlives(c, it, &ptok)))
          continue;
        int32_t root = ve_root(c, c->ibase[it]);
        uint64_t mine = kind == 2 ? ((v = ve_owned(c, root)) >= 0 ? 1ull << (VE_OWNED_SHIFT + v) : 0)
                        : (v = ve_var(c, root)) >= 0 ? c->cur[v] & VE_ARGS
                                                      : 0;
        /* the call gets the object: a pointer into it, from its base or
           from one it is reached through */
        int gets = (args & mine) != 0;
        for (int p = 0; !gets && p < c->npa; p++)
          gets = c->pa_call[p] == call_id &&
                 (c->pa_base[p] == c->ibase[it] || c->pa_base[p] == root || ve_under(c, c->ibase[it], c->pa_base[p]));
        if (gets || (kind == 1 && lt_call_gkeep(call) != LT_GKEEP_SYS))
        {
          char callee[64];
          if (call && call->callee)
            snprintf(callee, sizeof callee, "calling '%s'", get_tok_str(call->callee, NULL));
          else
            snprintf(callee, sizeof callee, "this call");
          ve_item_report(c, it, q->line_num, callee);
        }
      }
      for (int p = 0; p < c->npk; p++)
        if (c->pk_call[p] == call_id)
        {
          ve_kill_sources(c, c->pk_base[p], c->pk_off[p], q->line_num, c->pk_addr[p], c->pk_ix[p], c->pk_ic[p]);
          c->pk_call[p] = -1;
        }
      if (call_id >= 0 && call_id < c->ncalls)
        c->callall[call_id] = 0;
    }

    /* an owned object leaves with a dead member: returned, or stored */
    if (c->report && c->nfent && VE_SURE(c) && (v1 & VE_OWNED) &&
        (q->op == TCCIR_OP_RETURNVALUE ||
         (q->op == TCCIR_OP_STORE && !irop_is_none(dest) && dest.is_lval && !irop_dest_defines_vreg(dest))))
      for (int it = 0; it < c->nitems; it++)
      {
        int v, ptok;
        if (((VE_SURE(c) >> it) & 1) && ve_item_outlives(c, it, &ptok) == 2 &&
            (v = ve_owned(c, ve_root(c, c->ibase[it]))) >= 0 && (v1 & (1ull << (VE_OWNED_SHIFT + v))))
        {
          char how[64];
          snprintf(how, sizeof how, "%s '%s'", q->op == TCCIR_OP_RETURNVALUE ? "returning" : "storing",
                   get_tok_str(ptok, NULL));
          ve_item_report(c, it, q->line_num, how);
        }
      }

    /* borrows(member) members going dead and read while dead */
    for (int so = 0; so < 2 && c->nfent; so++)
    {
      /* a read through the member's address (an operand, not a store's target) */
      IROperand mo = so ? src2 : src1;
      int32_t mb, moff, mv;
      int fe;
      YascFieldBorrows *e;
      if (irop_is_none(mo) || !mo.is_lval || irop_get_tag(mo) != IROP_TAG_VREG || (mv = irop_get_vreg(mo)) < 0 ||
          (fe = ve_fload(ir, mv)) < 0 || !(e = yasc_field_borrows(fe)))
        continue;
      int32_t rix, ric;
      ve_resolve_addr(c, mv, &mb, &moff, &rix, &ric, 0);
      int it = moff != VE_OFF_ANY ? ve_item(c, mb, moff - e->self_off, fe, -1)
               : rix >= 0         ? ve_item(c, mb, ric - e->self_off, fe, rix)
                                  : -1;
      int dead = it >= 0 && ((VE_DEAD(c) >> it) & 1);
      for (int j = 0; it >= 0 && !dead && j < c->nitems; j++)
        dead = ((VE_DEAD(c) >> j) & 1) && ve_item_alias(c, it, j);
      if (c->report && dead)
        tcc_warning_c(warn_lifetime)("%i:'%s' may be used after '%s', which it borrows from, was freed or changed",
                                     q->line_num, get_tok_str(e->self_tok, NULL), get_tok_str(e->src_tok[0], NULL));
    }
    {
      if (q->op == TCCIR_OP_STORE && !irop_is_none(dest) && dest.is_lval && irop_get_tag(dest) == IROP_TAG_VREG &&
          irop_get_vreg(dest) >= 0 && c->nfent)
      {
        int32_t db, doff;
        int se = ve_fstore(ir, i);
        YascFieldBorrows *se_e = se >= 0 ? yasc_field_borrows(se) : NULL;
        int32_t dix, dic;
        ve_resolve_addr(c, irop_get_vreg(dest), &db, &doff, &dix, &dic, 0);
        /* into a pointer an object is reached through (`z->in = w`): its
           dead members stay dead, detached ones may be another's now */
        for (int pk = 0; pk < c->np && doff != VE_OFF_ANY; pk++)
          if (c->pb[pk] == db && c->po[pk] == doff)
            for (int it2 = 0; it2 < c->nitems; it2++)
              if (ve_under(c, c->ibase[it2], VE_PATH0 - pk))
              {
                if ((VE_DEAD(c) >> it2) & 1)
                  VE_LOST(c) |= 1ull << it2;
                VE_DET(c) &= ~(1ull << it2);
              }
        /* into a source member: what borrows from it is dead */
        ve_kill_sources(c, db, doff, q->line_num, irop_get_vreg(dest), dix, dic);
        /* into the member itself: alive again through the same address, and
           detached when what it holds is null or static storage */
        int it = !se_e                ? -1
                 : doff != VE_OFF_ANY ? ve_item(c, db, doff - se_e->self_off, se, -1)
                 : dix >= 0           ? ve_item(c, db, dic - se_e->self_off, se, dix)
                                      : -1;
        if (it >= 0)
        {
          if (!((VE_LOST(c) >> it) & 1))
          {
            VE_DEAD(c) &= ~(1ull << it), VE_SURE(c) &= ~(1ull << it), VE_ALIAS(c) &= ~(1ull << it);
            /* what died only as what this may be: either it is this, alive
               again, or it was never touched */
            for (int j = 0; j < c->nitems; j++)
              if (((VE_ALIAS(c) & VE_DEAD(c)) >> j) & 1 && c->icause[j] == it && !((VE_LOST(c) >> j) & 1))
                VE_DEAD(c) &= ~(1ull << j), VE_SURE(c) &= ~(1ull << j), VE_ALIAS(c) &= ~(1ull << j);
          }
          if (!((VE_DEAD(c) >> it) & 1) &&
              (irop_is_none(src1) || irop_get_tag(src1) == IROP_TAG_IMM32 ||
               (irop_get_tag(src1) == IROP_TAG_SYMREF && !src1.is_lval)))
            VE_DET(c) |= 1ull << it;
          else
            VE_DET(c) &= ~(1ull << it);
        }
      }
      /* a source member handed to a drop parameter (freed) */
      if (q->op == TCCIR_OP_FUNCPARAMVAL && c->nfent && (call = ve_call(c, src2, &call_id, &k)) && call->known &&
          (k -= call->implicit) >= 0 && k < 32 && (call->drop & (1u << k)))
      {
        int32_t s1v = irop_is_none(src1) ? -1 : irop_get_vreg(src1), lb = -1, lo = 0, la = -1, pix, pic;
        if (s1v >= 0 && src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG)
          ve_addr(c, s1v, &lb, &lo), la = s1v; /* free(c->buf) with the load folded in */
        else if (s1v >= 0 && TCCIR_DECODE_VREG_TYPE(s1v) == TCCIR_VREG_TYPE_TEMP &&
                 TCCIR_DECODE_VREG_POSITION(s1v) < c->ntemps && c->tgen[TCCIR_DECODE_VREG_POSITION(s1v)] == c->gen)
          lb = c->tlb[TCCIR_DECODE_VREG_POSITION(s1v)], lo = c->tlo[TCCIR_DECODE_VREG_POSITION(s1v)],
          la = c->tla[TCCIR_DECODE_VREG_POSITION(s1v)];
        if (la >= 0)
          ve_resolve_addr(c, la, &lb, &lo, &pix, &pic, 0);
        else
          pix = -1, pic = 0;
        /* dead once the call has freed it */
        if (c->npk < 16)
          c->pk_call[c->npk] = call_id, c->pk_base[c->npk] = lb, c->pk_off[c->npk] = lo, c->pk_addr[c->npk] = la,
          c->pk_ix[c->npk] = pix, c->pk_ic[c->npk++] = pic;
        else
          ve_kill_sources(c, lb, lo, q->line_num, la, pix, pic);
      }
    }

    /* a store into a borrows(member) member: what it stores points into the
       same object's member it names */
    if (c->report && q->op == TCCIR_OP_STORE && !irop_is_none(dest) && dest.is_lval &&
        irop_get_tag(dest) == IROP_TAG_VREG && irop_get_vreg(dest) >= 0)
    {
      int fe = ve_fstore(ir, i);
      YascFieldBorrows *e = fe >= 0 ? yasc_field_borrows(fe) : NULL;
      int32_t db, doff;
      if (e)
      {
        ve_addr_s(c, irop_get_vreg(dest), &db, &doff);
        if (!ve_field_ok(c, e, src1, db, doff))
          tcc_warning_c(warn_lifetime)("%i:'%s' borrows from '%s': it can hold only a pointer into the same "
                                       "object's '%s'",
                                       q->line_num, get_tok_str(e->self_tok, NULL), get_tok_str(e->src_tok[0], NULL),
                                       get_tok_str(e->src_tok[0], NULL));
      }
    }

    /* an argument the call's view result may point into (`id(s->name)`: a
       pointer read through the view) */
    if (q->op == TCCIR_OP_FUNCPARAMVAL && (call = ve_call(c, src2, &call_id, &k)) && call->borrows &&
        (k -= call->implicit) >= 0 && k < YASC_BORROWS_MAX_PARAMS && (call->borrows & (1u << k)))
    {
      uint64_t av = v1;
      if (!irop_is_none(src1) && src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG && irop_get_vreg(src1) >= 0)
        av = ve_through(ve_vreg(c, irop_get_vreg(src1)));
      c->callarg[call_id] |= av & VE_SRC;
    }
    /* an owned variable handed to an owned parameter that is not drop: it
       may live on in the callee */
    if (q->op == TCCIR_OP_FUNCPARAMVAL && c->report && (v1 & VE_DIRECT) && (call = ve_call(c, src2, &call_id, &k)) &&
        call->known && (k -= call->implicit) >= 0 && k < 32)
    {
      if ((call->owned & (1u << k)) && !(call->drop & (1u << k)))
        c->moved |= v1 & VE_OWNED, ve_owner_event(c, v1, i, 0);
      else if (call->drop & (1u << k))
        ve_owner_event(c, v1, i, 1);
    }
    if (c->report && q->op == TCCIR_OP_RETURNVALUE && c->ret_owned && (v1 & VE_DIRECT))
      c->moved |= v1 & VE_OWNED, ve_owner_event(c, v1, i, 0);

    if (c->report && q->op == TCCIR_OP_RETURNVALUE && (v1 & VE_ARGS & ~c->allowed))
      ve_report(c, q->line_num, v1 & VE_ARGS & ~c->allowed, "it is returned, and the result does not borrow from it",
                NULL, 0);
    if (c->report && q->op == TCCIR_OP_STORE && (v1 & VE_OWNED) && !irop_is_none(dest) &&
        !irop_dest_defines_vreg(dest) && dest.is_lval)
    {
      int32_t dv;
      /* into an owned pointer: a move (the owner itself, or what move()
         took out of it), never a view */
      if (ve_ostore(ir, i))
      {
        if (v1 & VE_DIRECT)
          c->moved |= v1 & VE_OWNED, ve_owner_event(c, v1, i, 0);
      }
      else if (irop_get_tag(dest) == IROP_TAG_SYMREF)
      {
        Sym *sym = irop_get_sym_ex(ir, dest);
        ve_candidate(c, q->line_num, v1 & VE_OWNED, 1, sym ? sym->v : 0, i);
      }
      else if (irop_get_tag(dest) == IROP_TAG_VREG && (dv = irop_get_vreg(dest)) >= 0 &&
               (ve_vreg(c, dv) & (VE_PARAM | VE_LAST)))
      {
        uint64_t dm = ve_vreg(c, dv);
        int k2 = 0;
        while (k2 < YASC_BORROWS_MAX_PARAMS && !((dm >> k2) & 1))
          k2++;
        ve_candidate(c, q->line_num, v1 & VE_OWNED & ~(dm & VE_OWNED), k2 < YASC_BORROWS_MAX_PARAMS || (dm & VE_PARAM) ? 2 : 3,
                     k2 < YASC_BORROWS_MAX_PARAMS ? c->ptok[k2] : 0, i);
      }
    }
    /* into an owned pointer: what move() took out of a parameter's member
       (`n->next = move(l->head)`) is that member's object, not a view of l */
    if (c->report && q->op == TCCIR_OP_STORE && (v1 & VE_ARGS) && !irop_is_none(dest) &&
        !irop_dest_defines_vreg(dest) && dest.is_lval && !ve_ostore(ir, i))
    {
      int32_t dv;
      if (irop_get_tag(dest) == IROP_TAG_SYMREF)
      {
        Sym *sym = irop_get_sym_ex(ir, dest);
        ve_report(c, q->line_num, v1 & VE_ARGS, "it is stored in global '", sym ? get_tok_str(sym->v, NULL) : "?", 0);
      }
      else if (irop_get_tag(dest) == IROP_TAG_VREG && (dv = irop_get_vreg(dest)) >= 0 &&
               (ve_vreg(c, dv) & (VE_PARAM | VE_LAST)))
      {
        /* through a view parameter: name it.  What points into the same
           object it is stored in (`s->peek = s->buf`) stays inside it, and
           what that parameter's target borrows from (`out T * borrows(s) *
           view p`: every pointer reached through p points into s) may go
           there -- through every parameter the destination may be in. */
        uint64_t dm = ve_vreg(c, dv) & VE_ARGS, m = v1 & VE_ARGS & ~dm, tb = VE_ARGS;
        int k = 0;
        for (int j = 0; j < YASC_BORROWS_MAX_PARAMS; j++)
          if ((dm >> j) & 1)
            tb &= c->ptb[j];
        if (dm)
          m &= ~tb;
        while (k < YASC_BORROWS_MAX_PARAMS && !((dm >> k) & 1))
          k++;
        if (m && k < YASC_BORROWS_MAX_PARAMS && c->ptok[k])
          ve_report(c, q->line_num, m, "it is stored through '", get_tok_str(c->ptok[k], NULL), !tb);
        else if (m)
          ve_report(c, q->line_num, m,
                    ve_vreg(c, dv) & VE_PARAM ? "it is stored through a parameter"
                                              : "it is stored where it outlives the function",
                    NULL, 0);
      }
    }

    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
      continue;
    int32_t vreg = irop_get_vreg(dest);
    uint64_t val = 0;
    if (c->report && ve_owned(c, vreg) >= 0)
      ve_owner_event(c, 1ull << (VE_OWNED_SHIFT + ve_owned(c, vreg)), i, 0);
    /* a base pointer or an index variable changes: a dead member it names
       stays dead (no store through the new value names the old object), a
       detached one may be another object's now */
    if (c->nfent && (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_VAR ||
                     TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_PARAM))
      for (int it = 0; it < c->nitems; it++)
        if (ve_root(c, c->ibase[it]) == vreg || c->iidx[it] == vreg || ve_path_uses(c, c->ibase[it], vreg))
        {
          if ((VE_DEAD(c) >> it) & 1)
            VE_LOST(c) |= 1ull << it;
          VE_DET(c) &= ~(1ull << it);
        }
    if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD)
    {
      /* a load through a pointer is what it points at: a pointer read
         through a view (`s->next`) points into what the view reaches */
      if (!(src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG))
        val = v1;
      else if (ve_ptr_dest(c, vreg))
        val = ve_through(ve_vreg(c, irop_get_vreg(src1)));
    }
    else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG)
      /* a load folded into the arithmetic: `s->name + 1` */
      val = ve_ptr_dest(c, vreg) ? ve_through(ve_vreg(c, irop_get_vreg(src1))) : 0;
    else if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
      /* the difference of two pointers is a length: it points nowhere */
      val = q->op == TCCIR_OP_SUB && (v2 & VE_SRC) ? 0
            : v1 & VE_SRC                          ? v1 & ~VE_DIRECT
            : q->op == TCCIR_OP_ADD && (v2 & VE_SRC) ? v2 & ~VE_DIRECT
                                                     : (v1 | v2) & VE_LAST;
    else if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2 && (call = ve_call(c, src2, &call_id, &k)))
    {
      val = c->callarg[call_id];
      c->callarg[call_id] = 0;
    }
    int v = ve_var(c, vreg);
    /* the address it holds, and where a loaded pointer came from */
    int32_t ab = -1, ao = 0, lb = -1, lo = 0, la = -1, aix = -1, aic = 0, ffo = 0, ffx = -1, ffc = 0,
            s1 = irop_is_none(src1) ? -1 : irop_get_vreg(src1), sp = -1;
    int s1temp = s1 >= 0 && TCCIR_DECODE_VREG_TYPE(s1) == TCCIR_VREG_TYPE_TEMP &&
                 (sp = TCCIR_DECODE_VREG_POSITION(s1)) < c->ntemps && c->tgen[sp] == c->gen;
    int s1ov = s1 >= 0 && TCCIR_DECODE_VREG_TYPE(s1) == TCCIR_VREG_TYPE_VAR ? ve_ovar(c, s1) : -1;
    if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB || q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) &&
        s1 >= 0 && src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG)
    {
      /* a pointer loaded from memory, maybe with arithmetic folded in */
      ve_addr(c, s1, &lb, &lo), la = s1;
      if (lb == s1 && TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP &&
          TCCIR_DECODE_VREG_POSITION(vreg) < c->ntemps && c->tmulti[TCCIR_DECODE_VREG_POSITION(vreg)])
        ve_addr_s(c, s1, &lb, &lo);
      if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
      {
        int32_t xv, xa, xs;
        if (irop_get_tag(src2) == IROP_TAG_IMM32)
        {
          int64_t imm = irop_get_imm64_ex(ir, src2);
          ffo = q->op == TCCIR_OP_ADD ? (int32_t)imm : -(int32_t)imm;
        }
        else if (q->op == TCCIR_OP_ADD && ve_index(c, src2, &xv, &xa, &xs))
          ffx = xv, ffc = xa * xs;
        else
          ffx = -2;
      }
    }
    else if (!irop_is_none(src1) && irop_get_tag(src1) == IROP_TAG_STACKOFF && !src1.is_lval)
    {
      /* an address in this frame: &local, a local struct's member */
      ab = VE_FRAME_BASE;
      ao = (int32_t)irop_get_imm64_ex(ir, src1);
    }
    else if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && s1ov >= 0 && irop_is_vreg_value(src1))
    {
      /* a copy of a followed local: its origins, or "not known" */
      uint64_t l64 = c->cur[c->nv + 2 * s1ov], a64 = c->cur[c->nv + 2 * s1ov + 1];
      int lk = l64 != VE_ORIGIN_UNKNOWN && l64 != VE_ORIGIN_NONE, ak = a64 != VE_ORIGIN_UNKNOWN && a64 != VE_ORIGIN_NONE;
      lb = l64 == VE_ORIGIN_NOTHING ? -1 : lk ? (int32_t)(l64 >> 32) : VE_BASE_LENIENT, lo = (int32_t)(uint32_t)l64;
      ab = a64 == VE_ORIGIN_NOTHING ? -1 : ak ? (int32_t)(a64 >> 32) : VE_BASE_LENIENT, ao = (int32_t)(uint32_t)a64;
    }
    else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && s1 >= 0 && irop_is_vreg_value(src1))
    {
      int32_t xv, xa, xs, pix, pic;
      ve_addr(c, s1, &ab, &ao);
      ve_addr_ix(c, s1, &pix, &pic);
      /* an element at a variable index: base + constant + var * scale */
      if (pix != -1 && irop_get_tag(src2) == IROP_TAG_IMM32)
      {
        int64_t imm = irop_get_imm64_ex(ir, src2);
        aix = pix, aic = pic + (q->op == TCCIR_OP_ADD ? (int32_t)imm : -(int32_t)imm);
      }
      else if (pix != -1)
        aix = -2;
      else if (q->op == TCCIR_OP_ADD && ao != VE_OFF_ANY && irop_get_tag(src2) != IROP_TAG_IMM32 &&
               ve_index(c, src2, &xv, &xa, &xs))
        aix = xv, aic = ao + xa * xs;
      else if (irop_get_tag(src2) != IROP_TAG_IMM32)
        aix = -2;
      if (irop_get_tag(src2) == IROP_TAG_IMM32 && ao != VE_OFF_ANY)
      {
        int64_t imm = irop_get_imm64_ex(ir, src2);
        ao += q->op == TCCIR_OP_ADD ? (int32_t)imm : -(int32_t)imm;
      }
      else
        ao = VE_OFF_ANY;
      if (s1temp)
        lb = c->tlb[sp], lo = c->tlo[sp] != VE_OFF_ANY && irop_get_tag(src2) == IROP_TAG_IMM32 ? c->tlo[sp] : VE_OFF_ANY;
    }
    else if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && s1 >= 0 && irop_is_vreg_value(src1) &&
             !ve_joined(c, s1))
    {
      /* a copy (a pointer local in its frame slot at -O0 is a load) */
      ve_addr(c, s1, &ab, &ao);
      ve_addr_ix(c, s1, &aix, &aic);
      if (s1temp)
        lb = c->tlb[sp], lo = c->tlo[sp];
    }
    ve_tmo_record(c, vreg, q, src1, src2, ab, ao, lb, lo);
    if (TCCIR_DECODE_VREG_TYPE(vreg) == TCCIR_VREG_TYPE_TEMP && v < 0)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(vreg);
      if (pos < c->ntemps)
      {
        int32_t xv = -1, xa = 0, xs = 1, k2;
        /* an index value: var, var + k, (var + k) << n, (var + k) * m */
        if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && ve_index(c, src1, &xv, &xa, &xs))
          ;
        else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && irop_get_tag(src2) == IROP_TAG_IMM32 &&
                 ve_index(c, src1, &xv, &xa, &xs) && xs == 1)
          k2 = (int32_t)irop_get_imm64_ex(ir, src2), xa += q->op == TCCIR_OP_ADD ? k2 : -k2;
        else if (q->op == TCCIR_OP_SHL && irop_get_tag(src2) == IROP_TAG_IMM32 && ve_index(c, src1, &xv, &xa, &xs) &&
                 (k2 = (int32_t)irop_get_imm64_ex(ir, src2)) >= 0 && k2 < 24)
          xs <<= k2;
        else if (q->op == TCCIR_OP_MUL && irop_get_tag(src2) == IROP_TAG_IMM32 && ve_index(c, src1, &xv, &xa, &xs))
          xs *= (int32_t)irop_get_imm64_ex(ir, src2);
        else
          xv = -1;
        c->txv[pos] = xv, c->txa[pos] = xa, c->txs[pos] = xs;
        c->tix[pos] = aix, c->tco[pos] = aic, c->tis[pos] = 0;
        c->tfo[pos] = ffo, c->tfx[pos] = ffx, c->tfc[pos] = ffc;
        c->tab[pos] = ab, c->tao[pos] = ao, c->tlb[pos] = lb, c->tlo[pos] = lo, c->tla[pos] = la;
        c->tmask[pos] = val;
        c->tgen[pos] = c->gen;
      }
      continue;
    }
    if (v >= 0)
      c->cur[v] = val & ~VE_DIRECT; /* a variable that is not owned holds a view */
    /* a local variable a borrows(member) store reads: where its value came from */
    int ov = ve_ovar(c, vreg);
    if (ov >= 0)
    {
      int lk = lb >= 0 || lb < VE_BASE_LENIENT, ak = ab >= 0 || ab < VE_BASE_LENIENT;
      /* one kind known: the other is known to be absent */
      c->cur[c->nv + 2 * ov] = lk ? ve_origin(lb, lo) : ak && lb == -1 ? VE_ORIGIN_NOTHING : VE_ORIGIN_UNKNOWN;
      c->cur[c->nv + 2 * ov + 1] = ak ? ve_origin(ab, ao) : lk && ab == -1 ? VE_ORIGIN_NOTHING : VE_ORIGIN_UNKNOWN;
    }
  }

  /* leaving the function (not by a noreturn call or a trap): a caller's
     object keeps no dead member */
  uint64_t dead = c->nfent ? VE_SURE(c) : 0;
  if (c->report && dead && bb->num_succs == 0 && bb->end_idx > bb->start_idx)
  {
    IRQuadCompact *lq = &ir->compact_instructions[bb->end_idx - 1];
    if (lq->op == TCCIR_OP_IJUMP || lq->op == TCCIR_OP_SWITCH_TABLE || tcc_ir_cfg_instr_ends_flow(ir, lq))
      return;
    for (int it = 0; it < c->nitems; it++)
      if ((dead >> it) & 1)
        ve_item_report(c, it, c->ikline[it], NULL);
  }
}

void tcc_ir_view_escape_check(TCCIRState *ir, Sym *func)
{
  VeCtx c;
  Sym *pa;
  uint64_t entry_bits = 0;
  int n = ir->next_instruction_index, k, nb;
  uint64_t *init = NULL;
  memset(&c, 0, sizeof c);
  c.ir = ir;
  if (!n || !func || !func->type.ref)
    return;
  /* the view parameters: the prototype's pointers that say view (or
     borrows), followed from their own variables */
  for (k = 0, pa = sym_first(func->type.ref); pa; pa = pa->next, k++)
  {
    int q = type_yasc(&pa->type);
    if (((pa->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR && !type_is_handle(&pa->type)) || !(q & YASC_VIEW) ||
        (q & YASC_UNCHECKED))
      continue;
    if (k >= YASC_BORROWS_MAX_PARAMS)
    {
      c.limit = "view parameters past the 27th";
      break;
    }
    c.ptb[k] = (uint64_t)(type_target_borrows(&pa->type) & YASC_BORROWS_ARGS);
    for (int i = 0; i < ir->lt_nb_vars; i++)
    {
      IRLtVar *lv = &ir->lt_vars[i];
      if (lv->tok == (pa->v & ~SYM_FIELD) && !lv->silent && !lv->untracked && lv->vreg >= 0 &&
          TCCIR_DECODE_VREG_TYPE(lv->vreg) == TCCIR_VREG_TYPE_PARAM && ve_var(&c, lv->vreg) < 0)
      {
        c.vars = lt_grow(c.vars, c.nv, sizeof(int32_t));
        init = lt_grow(init, c.nv, sizeof(uint64_t));
        init[c.nv] = (1ull << k) | VE_PARAM;
        c.vars[c.nv++] = lv->vreg;
        c.ptok[k] = lv->tok;
        entry_bits |= 1ull << k;
        break;
      }
    }
  }
  /* the owned variables: sources too */
  for (int i = 0; i < ir->lt_nb_vars; i++)
  {
    IRLtVar *lv = &ir->lt_vars[i];
    if ((lv->kind & LTV_OWNED) && !lv->silent && !lv->untracked && lv->vreg >= 0 && ve_owned(&c, lv->vreg) < 0 &&
        ve_var(&c, lv->vreg) < 0)
    {
      if (c.no >= VE_MAX_OWNED)
      {
        c.limit = "more than 30 owned variables";
        break;
      }
      c.ovreg[c.no] = lv->vreg;
      c.otok[c.no++] = lv->tok;
    }
  }
  if (!entry_bits && !c.no && !ir->lt_nb_fstores && !ir->lt_nb_floads && !ir->lt_nb_fsrcs && !c.limit)
    goto done;
  /* the borrows(member) entries the function stores or reads, or whose
     source member it touches */
  for (int i = 0; i < ir->lt_nb_fstores + ir->lt_nb_floads + ir->lt_nb_fsrcs; i++)
  {
    int e = i < ir->lt_nb_fstores                      ? ir->lt_fstores[3 * i + 2]
            : i < ir->lt_nb_fstores + ir->lt_nb_floads ? ir->lt_floads[2 * (i - ir->lt_nb_fstores) + 1]
                                                       : ir->lt_fsrcs[2 * (i - ir->lt_nb_fstores - ir->lt_nb_floads) + 1],
        seen = 0;
    for (int f = 0; f < c.nfent && !seen; f++)
      seen = c.fent[f] == e;
    if (!seen && c.nfent < 16)
      c.fent[c.nfent++] = e;
    else if (!seen)
      c.limit = "more than 16 borrowing members";
  }
  c.ret_owned = ((func->type.ref->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR || type_is_handle(&func->type.ref->type)) &&
                (type_yasc(&func->type.ref->type) & YASC_OWNED);
  {
    CType *rt = &func->type.ref->type;
    int rq = type_yasc(rt);
    c.allowed = (rt->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && (rq & YASC_VIEW) && !(rq & YASC_UNCHECKED)
                    ? (uint64_t)type_borrows(rt) & VE_ARGS
                    : ~0ull;
    /* the parameter that chooses the result: a borrow of it is the answer
       for a non-null one (lt_sel_return holds each return to that) */
    int k = 0;
    for (Sym *pa = sym_first(func->type.ref); pa && k < 64; pa = pa->next, k++)
      if (pa->yasc & YASC_PARAM_SEL)
        c.allowed |= 1ull << k;
  }
  /* the variables that may get such a value: copies of a followed variable
     or of a temp holding one, until no more appear */
  c.ntemps = ir->next_temporary_variable;
  c.tmask = tcc_mallocz((c.ntemps + 1) * sizeof(uint64_t));
  c.tgen = tcc_mallocz((c.ntemps + 1) * sizeof(uint32_t));
  c.tab = tcc_malloc((c.ntemps + 1) * 14 * sizeof(int32_t));
  int32_t *tsrc = tcc_malloc((c.ntemps + 1) * sizeof(int32_t));
  memset(tsrc, 0xff, (c.ntemps + 1) * sizeof(int32_t));
  c.tao = c.tab + c.ntemps + 1;
  c.tlb = c.tao + c.ntemps + 1;
  c.tlo = c.tlb + c.ntemps + 1;
  c.tla = c.tlo + c.ntemps + 1;
  c.tix = c.tla + c.ntemps + 1;
  c.tco = c.tix + c.ntemps + 1;
  c.tis = c.tco + c.ntemps + 1;
  c.txv = c.tis + c.ntemps + 1;
  c.txa = c.txv + c.ntemps + 1;
  c.txs = c.txa + c.ntemps + 1;
  c.tfo = c.txs + c.ntemps + 1;
  c.tfx = c.tfo + c.ntemps + 1;
  c.tfc = c.tfx + c.ntemps + 1;
  c.ltframe = ve_frame_locals(ir);
  c.ncalls = ir->lt_nb_calls;
  c.callarg = tcc_mallocz((c.ncalls + 1) * sizeof(uint64_t));
  c.callall = tcc_mallocz((c.ncalls + 1) * sizeof(uint64_t));
  c.fname = get_tok_str(func->v, NULL);
  c.tmulti = tcc_mallocz(c.ntemps + 1);
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    int32_t dv;
    if (!irop_is_none(dest) && irop_dest_defines_vreg(dest) && (dv = irop_get_vreg(dest)) >= 0 &&
        TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(dv) < c.ntemps &&
        c.tmulti[TCCIR_DECODE_VREG_POSITION(dv)] < 2)
      c.tmulti[TCCIR_DECODE_VREG_POSITION(dv)]++;
  }
  for (int i = 0; i <= c.ntemps; i++)
    c.tmulti[i] = c.tmulti[i] > 1;
  /* c.vars only grows, over the function's variables and temps: it ends */
  for (int grew = 1, round = 0; grew; round++)
  {
    grew = 0;
    memset(c.tmask, 0, (c.ntemps + 1) * sizeof(uint64_t));
    memset(c.callarg, 0, (c.ncalls + 1) * sizeof(uint64_t));
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *cfg = &irop_config[q->op];
      IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
      IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
      int carry = 0, call_id, k;
      IRLtCall *call;
      /* a local variable stored into a borrows(member) member, or copied to
         a temp that is (tsrc: temp -> the variable it copied) */
      if (round == 0 && !irop_is_none(src1) && irop_is_vreg_value(src1))
      {
        int32_t s1v = irop_get_vreg(src1), dv0 = irop_is_none(dest) ? -1 : irop_get_vreg(dest);
        if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && dv0 >= 0 &&
            TCCIR_DECODE_VREG_TYPE(dv0) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(dv0) < c.ntemps)
          tsrc[TCCIR_DECODE_VREG_POSITION(dv0)] = TCCIR_DECODE_VREG_TYPE(s1v) == TCCIR_VREG_TYPE_VAR ? s1v : -1;
        if (q->op == TCCIR_OP_STORE && ve_fstore(ir, i) >= 0)
        {
          int32_t var = TCCIR_DECODE_VREG_TYPE(s1v) == TCCIR_VREG_TYPE_VAR ? s1v
                        : TCCIR_DECODE_VREG_TYPE(s1v) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(s1v) < c.ntemps
                            ? tsrc[TCCIR_DECODE_VREG_POSITION(s1v)]
                            : -1;
          if (var >= 0 && ve_ovar(&c, var) < 0)
          {
            if (c.nov < 16)
              c.ovar[c.nov++] = var;
            else
              c.limit = "more than 16 variables stored into borrowing members";
          }
        }
      }
      if (q->op == TCCIR_OP_FUNCPARAMVAL && (call = ve_call(&c, src2, &call_id, &k)) && call->borrows)
      {
        int32_t sv = irop_get_vreg(src1);
        if (!irop_is_none(src1) && sv >= 0 && (irop_is_vreg_value(src1) || (src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG)) &&
            (TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP
                 ? TCCIR_DECODE_VREG_POSITION(sv) < c.ntemps &&
                       (c.tmask[TCCIR_DECODE_VREG_POSITION(sv)] || ve_var(&c, sv) >= 0)
                 : ve_var(&c, sv) >= 0 || ve_owned(&c, sv) >= 0))
          c.callarg[call_id] = 1;
        continue;
      }
      if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
        continue;
      if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2 && (call = ve_call(&c, src2, &call_id, &k)))
        carry = c.callarg[call_id] != 0;
      if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
        for (int s = 0; s < 2; s++)
        {
          IROperand op = s ? src2 : src1;
          int32_t sv = irop_get_vreg(op);
          int deref_ptr = !s && op.is_lval && irop_get_tag(op) == IROP_TAG_VREG && ve_ptr_dest(&c, irop_get_vreg(dest));
          /* a global's address, or the pointer it holds */
          if (!irop_is_none(op) && irop_get_tag(op) == IROP_TAG_SYMREF && (s == 0 || q->op == TCCIR_OP_ADD) &&
              (!op.is_lval || ve_ptr_dest(&c, irop_get_vreg(dest))))
            carry = 1;
          if (irop_is_none(op) || sv < 0 || (!irop_is_vreg_value(op) && !deref_ptr) || (s && q->op != TCCIR_OP_ADD))
            continue;
          if (TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP)
            carry |= TCCIR_DECODE_VREG_POSITION(sv) < c.ntemps &&
                     (c.tmask[TCCIR_DECODE_VREG_POSITION(sv)] || ve_var(&c, sv) >= 0);
          else
            carry |= ve_var(&c, sv) >= 0 || ve_owned(&c, sv) >= 0;
        }
      int32_t dv = irop_get_vreg(dest);
      int multi = TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(dv) < c.ntemps &&
                  c.tmulti[TCCIR_DECODE_VREG_POSITION(dv)];
      if (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP && !multi)
      {
        if (TCCIR_DECODE_VREG_POSITION(dv) < c.ntemps)
          c.tmask[TCCIR_DECODE_VREG_POSITION(dv)] = carry;
      }
      else if (carry && (multi || TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR) &&
               ve_var(&c, dv) < 0)
      {
        c.vars = lt_grow(c.vars, c.nv, sizeof(int32_t));
        init = lt_grow(init, c.nv, sizeof(uint64_t));
        init[c.nv] = 0;
        c.vars[c.nv++] = dv;
        grew = 1;
      }
    }
  }
  memset(c.tgen, 0, (c.ntemps + 1) * sizeof(uint32_t));
  memset(c.callarg, 0, (c.ncalls + 1) * sizeof(uint64_t));
  tcc_free(tsrc);
  c.gen = 1;

  c.cfg = tcc_ir_cfg_build(ir);
  if (!c.cfg)
    goto done;
  tcc_ir_cfg_compute_rpo(c.cfg);
  nb = c.cfg->num_blocks;
  {
    c.nw = c.nv + 2 * c.nov + 5; /* + the dead borrows(member) members, the sure ones, detached, lost, alias-only */
    uint64_t *in = tcc_mallocz((size_t)nb * c.nw * sizeof(uint64_t));
    uint8_t *reached = tcc_mallocz(nb);
    c.cur = tcc_malloc((c.nw + 1) * sizeof(uint64_t));
    /* the members and paths are found as the blocks are walked; what joins
       by AND (detached, alias-only) is only right with all of them known
       from the start: once more while new ones turn up */
    for (int round = 0; round < 8; round++)
    {
      const int items0 = c.nitems, paths0 = c.np;
      memset(in, 0, (size_t)nb * c.nw * sizeof(uint64_t));
      memset(reached, 0, nb);
    memcpy(in, init, c.nv * sizeof(uint64_t));
    reached[0] = 1;
    for (int changed = 1; changed;)
    {
      changed = 0;
      for (int r = 0; r < c.cfg->rpo_count; r++)
      {
        int b = c.cfg->rpo_order[r];
        IRBasicBlock *bb = &c.cfg->blocks[b];
        if (!reached[b])
          continue;
        memcpy(c.cur, in + (size_t)b * c.nw, c.nw * sizeof(uint64_t));
        ve_block(&c, b);
        for (int s = 0; s < bb->num_succs; s++)
        {
          int t = bb->succs[s];
          uint64_t *ti = in + (size_t)t * c.nw;
          for (int v = 0; v < c.nv; v++)
            if ((ti[v] | c.cur[v]) != ti[v])
              ti[v] |= c.cur[v], changed = 1;
          for (int v = c.nw - 5; v < c.nw; v++)
          {
            /* detached and alias-only on every path in; the others on any */
            int all = v == c.nw - 3 || v == c.nw - 1;
            uint64_t j = all ? (reached[t] ? ti[v] & c.cur[v] : c.cur[v]) : ti[v] | c.cur[v];
            if (j != ti[v])
              ti[v] = j, changed = 1;
          }
          for (int v = c.nv; v < c.nw - 5; v++)
          {
            uint64_t j = ve_origin_join(ti[v], c.cur[v]);
            if (j != ti[v])
              ti[v] = j, changed = 1;
          }
          if (!reached[t])
            reached[t] = 1, changed = 1;
        }
      }
    }
      if (c.nitems == items0 && c.np == paths0)
        break;
    }
    c.report = 1;
    tcc_state->diag_noabort++;
    for (int b = 0; b < nb; b++)
      if (reached[b])
      {
        memcpy(c.cur, in + (size_t)b * c.nw, c.nw * sizeof(uint64_t));
        ve_block(&c, b);
      }
    /* more than the tables hold: nothing past them is followed, so say so
       rather than pass it */
    if (c.limit)
      tcc_warning_c(warn_lifetime)("%i:'%s' is past what the view check follows (%s): split it",
                                   ir->compact_instructions[0].line_num, c.fname, c.limit);
    if (c.overflow && n)
      tcc_warning_c(warn_lifetime)("%i:'%s' names more borrowing members than the check follows (64 members, %d "
                                   "objects reached through pointers): split it",
                                   ir->compact_instructions[0].line_num, c.fname, VE_NPATH);
    /* a view of an owned variable that stays where it outlives the function,
       while the variable itself is freed or dropped there */
    for (int i = 0; i < c.ncand; i++)
    {
      int line = c.cand[5 * i], j = c.cand[5 * i + 1], kind = c.cand[5 * i + 2], tok = c.cand[5 * i + 3];
      int dup = 0;
      /* moved on, on every path that does not free it */
      if ((c.moved & (1ull << (VE_OWNED_SHIFT + j))) && !ve_dropped_after(&c, c.cand[5 * i + 4], j))
        continue;
      for (int k = 0; k < i && !dup; k++)
        dup = c.cand[5 * k] == line && c.cand[5 * k + 1] == j &&
              (!(c.moved & (1ull << (VE_OWNED_SHIFT + j))) || ve_dropped_after(&c, c.cand[5 * k + 4], j));
      if (dup)
        continue;
      if (kind == 1)
        tcc_warning_c(warn_lifetime)("%i:a view of '%s' is stored in global '%s', which outlives it", line,
                                     get_tok_str(c.otok[j], NULL), tok ? get_tok_str(tok, NULL) : "?");
      else if (kind == 3)
        tcc_warning_c(warn_lifetime)("%i:a view of '%s' is stored where it outlives it", line,
                                     get_tok_str(c.otok[j], NULL));
      else if (tok)
        tcc_warning_c(warn_lifetime)("%i:a view of '%s' is stored through '%s', which outlives it", line,
                                     get_tok_str(c.otok[j], NULL), get_tok_str(tok, NULL));
      else
        tcc_warning_c(warn_lifetime)("%i:a view of '%s' is stored through a parameter, which outlives it", line,
                                     get_tok_str(c.otok[j], NULL));
    }
    tcc_state->diag_noabort--;
    tcc_free(in);
    tcc_free(reached);
    tcc_free(c.cur);
  }
  tcc_ir_cfg_free(c.cfg);
done:
  tcc_free(init);
  tcc_free(c.vars);
  tcc_free(c.tmask);
  tcc_free(c.tgen);
  tcc_free(c.done);
  tcc_free(c.callarg);
  tcc_free(c.callall);
  tcc_free(c.idone);
  tcc_free(c.ltframe);
  tcc_free(c.tmulti);
  tcc_free(c.tmo_rec);
  tcc_free(c.cand);
  tcc_free(c.oev);
  tcc_free(c.tab);
}

/* ------------------------------------------------------------------------ */
/* -Wlifetime: `owned(dealloc)`.  An owned pointer is released by its own
 * deallocator: what `owned(fclose)` says, or `malloc(fclose, 1)` on the
 * allocator.  A plain `owned` variable takes on the deallocator of what it
 * holds (a call's result, another owned variable, what an out-parameter's
 * `owned(free)` pointer says the callee writes there); handed to a `drop`
 * parameter -- the parameter's own owned(...), else the callee's name -- of
 * another deallocator, it is reported.  A copy (`move(p)`: `T <-- V [LOAD]`)
 * carries the deallocator and the variable it was made from.  Plain `owned` says nothing and is
 * never compared.  One linear walk: a variable holds one kind of pointer. */
/* -Wlifetime: a `T * restrict view r` local (S3).  While r is still to be
 * used, what it borrows is reached through r only: a variable it was made
 * from (an owned pointer) or a local object whose address it holds, read or
 * written directly, is reported.  r's source comes from its definitions (all
 * must agree; several sources: not checked), through copies and offsets in
 * the block; liveness is r's own (a pointer derived from r and kept is not
 * followed).  Inlined bodies are their callee's. */
static int rs_frame_obj(TCCIRState *ir, int32_t off)
{
  for (int k = 0; k < ir->frame_obj_count; k++)
  {
    const int32_t *o = &ir->frame_objs[FRAME_OBJ_WORDS * k];
    if (o[0] <= off && off < o[0] + (o[1] > 0 ? o[1] : 1))
      return k;
  }
  return -1;
}

/* the object OP (at instruction I) points into: a variable's vreg (>= 0) or
   -2 - a frame object; -1 none.  CHAIN marks the instructions followed.  A
   value loaded from memory (`s->buf`) ends the chain: it points to whatever
   was stored there, not into the object it was read from. */
void tcc_ir_lt_note_rmember(TCCIRState *ir, int idx, int offset, int size)
{
  if (!ir || !ir->lt_on || size <= 0)
    return;
  ir->lt_rmem = lt_grow(ir->lt_rmem, ir->lt_nb_rmem, 3 * sizeof(int32_t));
  ir->lt_rmem[3 * ir->lt_nb_rmem] = idx;
  ir->lt_rmem[3 * ir->lt_nb_rmem + 1] = offset;
  ir->lt_rmem[3 * ir->lt_nb_rmem + 2] = size;
  ir->lt_nb_rmem++;
}

static int32_t rs_source(TCCIRState *ir, IRCFG *cfg, int i, IROperand op, uint8_t *chain, int32_t *out_off)
{
  int from = cfg->blocks[cfg->instr_to_block[i]].start_idx;
  int32_t delta = 0;
  int delta_unk = 0;
  if (out_off)
    *out_off = -1;
  for (int d = 0, at = i; d < 6 && !irop_is_none(op); d++)
  {
    int32_t vr = irop_get_vreg(op);
    if (lt_is_addr(op) && vr < 0)
    {
      int32_t off = (int32_t)irop_get_imm64_ex(ir, op);
      int k = rs_frame_obj(ir, off);
      if (k >= 0 && out_off && !delta_unk)
        *out_off = (off - ir->frame_objs[FRAME_OBJ_WORDS * k]) + delta;
      return k >= 0 ? -2 - k : -1;
    }
    if (vr < 0)
      return -1;
    /* a variable or parameter: its value (memory through it goes through a
       temp copy first in the raw IR) */
    if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      return vr;
    int j = ix_def(ir, from, at, vr);
    if (j < 0)
      return -1;
    IRQuadCompact *q = &ir->compact_instructions[j];
    if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LEA && q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB &&
        q->op != TCCIR_OP_LOAD)
      return -1;
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    if (q->op == TCCIR_OP_LOAD && !irop_is_vreg_value(s1))
      return -1;
    chain[j] = 1;
    IROperand s2 = irop_config[q->op].has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
    {
      int s2_imm = !irop_is_none(s2) && irop_is_immediate(s2) && !s2.is_lval;
      int s1_imm = q->op == TCCIR_OP_ADD && !irop_is_none(s1) && irop_is_immediate(s1) && !s1.is_lval;
      if (s2_imm)
        delta += q->op == TCCIR_OP_ADD ? (int32_t)irop_get_imm64_ex(ir, s2) : -(int32_t)irop_get_imm64_ex(ir, s2);
      else if (s1_imm)
        delta += (int32_t)irop_get_imm64_ex(ir, s1);
      else
        delta_unk = 1;
    }
    op = (q->op == TCCIR_OP_ADD && !irop_is_none(s2) && lt_is_addr(s2) && !lt_is_addr(s1)) ? s2 : s1;
    at = j;
  }
  return -1;
}

/* Follow a temp holding an address into a frame object through constant
   ADD/SUB/ASSIGN inside the block to find the accessed byte range [alo, ahi)
   relative to obj_start; returns 0 if it escapes or has a variable offset. */
static int rs_follow_addr(TCCIRState *ir, const IRBasicBlock *bb, int from_i, int32_t vr, int32_t delta, int depth,
                          int32_t *alo, int32_t *ahi)
{
  if (depth > 6)
    return 0;
  int found = 0;
  for (int j = from_i + 1; j < bb->end_idx; j++)
  {
    IRQuadCompact *q = &ir->compact_instructions[j];
    const IRRegistersConfig *rc = &irop_config[q->op];
    IROperand s1 = rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand s2 = rc->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    IROperand d = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    int u1 = !irop_is_none(s1) && irop_get_vreg(s1) == vr;
    int u2 = !irop_is_none(s2) && irop_get_vreg(s2) == vr;
    int ud = !irop_is_none(d) && !irop_dest_defines_vreg(d) && irop_get_vreg(d) == vr;
    if (!u1 && !u2 && !ud)
      continue;
    /* direct dereference of this address */
    if ((u1 && s1.is_lval && !u2 && !ud) || (ud && d.is_lval && !u1 && !u2))
    {
      if (!found || delta < *alo)
        *alo = delta;
      if (!found || delta + 1 > *ahi)
        *ahi = delta + 1;
      found = 1;
      continue;
    }
    /* constant offset / copy to another temp: follow it */
    if (!irop_is_none(d) && irop_dest_defines_vreg(d) && irop_get_vreg(d) >= 0 &&
        TCCIR_DECODE_VREG_TYPE(irop_get_vreg(d)) == TCCIR_VREG_TYPE_TEMP)
    {
      int32_t nd = delta;
      if (q->op == TCCIR_OP_ASSIGN && u1 && !s1.is_lval && !u2)
        ;
      else if (q->op == TCCIR_OP_ADD && u1 && !s1.is_lval && !u2 && !irop_is_none(s2) && irop_is_immediate(s2) &&
               !s2.is_lval)
        nd += (int32_t)irop_get_imm64_ex(ir, s2);
      else if (q->op == TCCIR_OP_ADD && u2 && !s2.is_lval && !u1 && !irop_is_none(s1) && irop_is_immediate(s1) &&
               !s1.is_lval)
        nd += (int32_t)irop_get_imm64_ex(ir, s1);
      else if (q->op == TCCIR_OP_SUB && u1 && !s1.is_lval && !u2 && !irop_is_none(s2) && irop_is_immediate(s2) &&
               !s2.is_lval)
        nd -= (int32_t)irop_get_imm64_ex(ir, s2);
      else
        return 0;
      int32_t c_lo = 0, c_hi = 0;
      if (!rs_follow_addr(ir, bb, j, irop_get_vreg(d), nd, depth + 1, &c_lo, &c_hi))
        return 0;
      if (!found || c_lo < *alo)
        *alo = c_lo;
      if (!found || c_hi > *ahi)
        *ahi = c_hi;
      found = 1;
      continue;
    }
    return 0;
  }
  return found;
}

/* does OP (at instruction I in BB) reach object KEY's borrowed range [rlo, rhi) directly */
static int rs_touches(TCCIRState *ir, const IRBasicBlock *bb, int i, IROperand op, int32_t key, int32_t rlo,
                      int32_t rhi)
{
  int32_t vr;
  if (irop_is_none(op))
    return 0;
  vr = irop_get_vreg(op);
  if (key >= 0)
    return vr == key;
  if (vr >= 0)
    return 0;
  if (lt_is_addr(op) || (irop_get_tag(op) == IROP_TAG_STACKOFF && irop_is_local(op)))
  {
    int32_t off = (int32_t)irop_get_imm64_ex(ir, op);
    int k = rs_frame_obj(ir, off);
    if (k != -2 - key)
      return 0;
    if (rlo < 0)
      return 1;
    int32_t ostart = ir->frame_objs[FRAME_OBJ_WORDS * k];
    int32_t rel = off - ostart;
    if (lt_is_addr(op))
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      IROperand d = irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      int32_t alo = 0, ahi = 0;
      if (!irop_is_none(d) && irop_dest_defines_vreg(d) && irop_get_vreg(d) >= 0 &&
          TCCIR_DECODE_VREG_TYPE(irop_get_vreg(d)) == TCCIR_VREG_TYPE_TEMP &&
          rs_follow_addr(ir, bb, i, irop_get_vreg(d), rel, 0, &alo, &ahi))
        return alo < rhi && rlo < ahi;
      return 1;
    }
    return rel < rhi && rlo < rel + 1;
  }
  return 0;
}

static int rs_in_inline(const TCCIRState *ir, int i)
{
  for (int k = 0; k < ir->lt_nb_inl; k++)
    if (i >= ir->lt_inl[2 * k] && i < ir->lt_inl[2 * k + 1])
      return 1;
  return 0;
}

static const char *rs_name(TCCIRState *ir, int32_t key, char *buf, int size)
{
  if (key >= 0)
  {
    for (int v = 0; v < ir->lt_nb_vars; v++)
      if (ir->lt_vars[v].vreg == key)
        return get_tok_str(ir->lt_vars[v].tok, NULL);
    return NULL;
  }
  const int32_t *o = &ir->frame_objs[FRAME_OBJ_WORDS * (-2 - key)];
  for (int k = 0; k < ir->lt_nb_fnames; k++)
    if (ir->lt_fnames[2 * k] == o[0])
    {
      snprintf(buf, size, "%s", get_tok_str(ir->lt_fnames[2 * k + 1], NULL));
      return buf;
    }
  return NULL;
}

void tcc_ir_restrict_check(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  IRCFG *cfg;
  if (!ir->lt_nb_rlocals || !n || !(cfg = tcc_ir_cfg_build(ir)))
    return;
  int nb = cfg->num_blocks;
  uint8_t *chain = tcc_mallocz(n + 1), *use = tcc_malloc(nb + 1), *def = tcc_malloc(nb + 1);
  uint8_t *lin = tcc_malloc(nb + 1), *lout = tcc_malloc(nb + 1);
  tcc_state->diag_noabort++;
  for (int r = 0; r < ir->lt_nb_rlocals; r++)
  {
    int32_t rv = ir->lt_rlocals[2 * r], key = -1, rlo = -1, rhi = -1;
    int ok = 1, ndef = 0, last_line = 0;
    memset(chain, 0, n + 1);
    /* the source: every definition's, the same */
    for (int i = 0; i < n && ok; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      IROperand d = irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      if (irop_is_none(d) || !irop_dest_defines_vreg(d) || irop_get_vreg(d) != rv)
        continue;
      IROperand s1 = irop_config[q->op].has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
      int32_t k = -1, off = -1;
      if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
      {
        IROperand s2 = irop_config[q->op].has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
        if ((!irop_is_none(s1) && irop_is_vreg_value(s1) && irop_get_vreg(s1) == rv) ||
            (q->op == TCCIR_OP_ADD && !irop_is_none(s2) && irop_is_vreg_value(s2) && irop_get_vreg(s2) == rv))
        {
          chain[i] = 1;
          continue;
        }
        k = rs_source(ir, cfg, i, s1, chain, &off);
        if (k == -1 && q->op == TCCIR_OP_ADD && !irop_is_none(s2))
          k = rs_source(ir, cfg, i, s2, chain, &off);
        if (k <= -2 && off >= 0)
        {
          if (!irop_is_none(s2) && irop_is_immediate(s2) && !s2.is_lval)
            off += q->op == TCCIR_OP_ADD ? (int32_t)irop_get_imm64_ex(ir, s2) : -(int32_t)irop_get_imm64_ex(ir, s2);
          else if (q->op == TCCIR_OP_ADD && !irop_is_none(s1) && irop_is_immediate(s1) && !s1.is_lval)
            off += (int32_t)irop_get_imm64_ex(ir, s1);
          else
            off = -1;
        }
      }
      else if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA ||
               (q->op == TCCIR_OP_LOAD && irop_is_vreg_value(s1)))
        k = rs_source(ir, cfg, i, s1, chain, &off);
      chain[i] = 1;
      if (k == -1 || (ndef && k != key))
        ok = 0;
      if (k <= -2 && off >= 0)
      {
        int32_t sz = -1;
        for (int m = ir->lt_nb_rmem; m-- > 0;)
          if ((ir->lt_rmem[3 * m] == i || ir->lt_rmem[3 * m] == i + 1) && ir->lt_rmem[3 * m + 1] == off)
          {
            sz = ir->lt_rmem[3 * m + 2];
            break;
          }
        if (sz > 0)
        {
          if (!ndef)
            rlo = off, rhi = off + sz;
          else if (rlo >= 0)
          {
            if (off < rlo)
              rlo = off;
            if (off + sz > rhi)
              rhi = off + sz;
          }
        }
        else
          rlo = rhi = -1;
      }
      else if (k <= -2)
        rlo = rhi = -1;
      key = k, ndef++;
    }
    if (!ok || !ndef || key == -1)
      continue;
    /* r's liveness: per block, then per instruction going back */
    for (int b = 0; b < nb; b++)
    {
      use[b] = def[b] = 0;
      for (int i = cfg->blocks[b].start_idx; i < cfg->blocks[b].end_idx; i++)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        const IRRegistersConfig *rc = &irop_config[q->op];
        IROperand s1 = rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
        IROperand s2 = rc->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
        IROperand d = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
        int reads = (!irop_is_none(s1) && irop_get_vreg(s1) == rv) || (!irop_is_none(s2) && irop_get_vreg(s2) == rv) ||
                    (!irop_is_none(d) && !irop_dest_defines_vreg(d) && irop_get_vreg(d) == rv);
        if (reads && !def[b])
          use[b] = 1;
        if (!irop_is_none(d) && irop_dest_defines_vreg(d) && irop_get_vreg(d) == rv)
          def[b] = 1;
      }
      lin[b] = use[b], lout[b] = 0;
    }
    for (int changed = 1; changed;)
    {
      changed = 0;
      for (int b = nb; b-- > 0;)
      {
        uint8_t o = 0;
        for (int s = 0; s < cfg->blocks[b].num_succs; s++)
          o |= lin[cfg->blocks[b].succs[s]];
        uint8_t in = use[b] | (o & !def[b]);
        if (o != lout[b] || in != lin[b])
          lout[b] = o, lin[b] = in, changed = 1;
      }
    }
    for (int b = 0; b < nb; b++)
    {
      int live = lout[b];
      for (int i = cfg->blocks[b].end_idx; i-- > cfg->blocks[b].start_idx;)
      {
        IRQuadCompact *q = &ir->compact_instructions[i];
        const IRRegistersConfig *rc = &irop_config[q->op];
        IROperand s1 = rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
        IROperand s2 = rc->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
        IROperand d = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
        int defs = !irop_is_none(d) && irop_dest_defines_vreg(d) && irop_get_vreg(d) == rv;
        int reads = (!irop_is_none(s1) && irop_get_vreg(s1) == rv) || (!irop_is_none(s2) && irop_get_vreg(s2) == rv) ||
                    (!irop_is_none(d) && !defs && irop_get_vreg(d) == rv);
        if (live && !chain[i] && !reads && q->line_num != last_line && !rs_in_inline(ir, i) &&
            (rs_touches(ir, &cfg->blocks[b], i, s1, key, rlo, rhi) ||
             rs_touches(ir, &cfg->blocks[b], i, s2, key, rlo, rhi) ||
             (!defs && rs_touches(ir, &cfg->blocks[b], i, d, key, rlo, rhi))))
        {
          char buf[64], rn[64];
          const char *what = rs_name(ir, key, buf, sizeof buf);
          last_line = q->line_num;
          pstrcpy(rn, sizeof rn, get_tok_str(ir->lt_rlocals[2 * r + 1], NULL));
          if (what)
            tcc_warning_c(warn_lifetime)("%i:'%s' is reached directly while '%s', a restrict borrow of it, is still in use",
                                         q->line_num, what, rn);
          else
            tcc_warning_c(warn_lifetime)("%i:what '%s' borrows is reached directly while '%s' is still in use",
                                         q->line_num, rn, rn);
        }
        if (defs)
          live = 0;
        if (reads)
          live = 1;
      }
    }
  }
  tcc_state->diag_noabort--;
  tcc_free(chain);
  tcc_free(use);
  tcc_free(def);
  tcc_free(lin);
  tcc_free(lout);
  tcc_ir_cfg_free(cfg);
}

void tcc_ir_dealloc_check(TCCIRState *ir)
{
  int n = ir->next_instruction_index, ntemps = ir->next_temporary_variable, nv = ir->lt_nb_vars;
  int *tdeal, *tdvar, *vdeal;
  if (!n || !ir->lt_nb_calls)
    return;
  /* per temp: the deallocator of its value, and 1 + the owned variable it
     is a copy of (0: none) */
  tdeal = tcc_mallocz(2 * (ntemps + 1) * sizeof(int));
  tdvar = tdeal + ntemps + 1;
  vdeal = tcc_mallocz((nv + 1) * sizeof(int));
  int32_t *tfa = tcc_malloc((ntemps + 1) * sizeof(int32_t));
  int *tav = tcc_mallocz((ntemps + 1) * sizeof(int)); /* 1 + the variable whose address a temp holds */
  for (int t = 0; t <= ntemps; t++)
    tfa[t] = SC_NOADDR;
  for (int i = 0; i < nv; i++)
    vdeal[i] = (ir->lt_vars[i].kind & LTV_OWNED) ? ir->lt_vars[i].dealloc : -1;
  tcc_state->diag_noabort++;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    int d = 0, var = -1;
    int32_t sv = irop_is_none(src1) ? -1 : irop_get_vreg(src1);
    /* the deallocator of src1's value, and the owned variable it is */
    if (sv >= 0 && irop_is_vreg_value(src1))
    {
      if (TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP)
      {
        if (TCCIR_DECODE_VREG_POSITION(sv) < ntemps)
          d = tdeal[TCCIR_DECODE_VREG_POSITION(sv)], var = tdvar[TCCIR_DECODE_VREG_POSITION(sv)] - 1;
      }
      else
        for (int k = 0; k < nv; k++)
          if (ir->lt_vars[k].vreg == sv && !ir->lt_vars[k].silent && vdeal[k] >= 0)
          {
            var = k, d = vdeal[k];
            break;
          }
    }
    if (d < 0)
      d = 0; /* several kinds: not followed */

    /* regcomp(&re, ...) with `regex_t re` not declared owned(regfree): what
       the callee hands over is never released */
    if (q->op == TCCIR_OP_FUNCPARAMVAL && !irop_is_none(src1) && !src1.is_lval)
    {
      int32_t off = SC_NOADDR, sv1 = irop_get_vreg(src1);
      if (lt_is_addr(src1) && sv1 < 0)
        off = (int32_t)irop_get_imm64_ex(ir, src1);
      else if (sv1 >= 0 && TCCIR_DECODE_VREG_TYPE(sv1) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(sv1) < ntemps)
        off = tfa[TCCIR_DECODE_VREG_POSITION(sv1)];
      if (off != SC_NOADDR)
      {
        int64_t enc = irop_get_imm64_ex(ir, src2);
        int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc), held = 0;
        IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
        if (call && call->known && !call->in_inline && (k -= call->implicit) >= 0 && k < 32 &&
            ((call->outown >> k) & 1) && ((call->outown_out >> k) & 1) && call->callee)
        {
          /* held: declared owned(...) as a whole -- an owned member of it
             (`regex_t`'s `__program`) is an item of its own, not that */
          for (int s2 = 0; s2 < ir->lt_nb_slots; s2++)
            if ((ir->lt_slots[s2].kind & LTV_OBJECT) && ir->lt_slots[s2].base <= off &&
                off < ir->lt_slots[s2].base + ir->lt_slots[s2].base_size)
              held = 1;
          if (!held && ((call->objout >> k) & 1))
            tcc_warning_c(warn_lifetime)("%i:what '%s' writes is owned, but the local it is written into is not "
                                         "declared owned(...): it is never released",
                                         q->line_num, get_tok_str(call->callee, NULL));
        }
      }
    }

    /* getline(&line, ...) with `char *?owned(free) *?lineptr`: the callee
       leaves a pointer released by free in line; inout, it may release what
       line held, so that must be one too */
    if (q->op == TCCIR_OP_FUNCPARAMVAL && sv >= 0 && irop_is_vreg_value(src1) &&
        TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(sv) < ntemps &&
        tav[TCCIR_DECODE_VREG_POSITION(sv)] > 0)
    {
      int64_t enc = irop_get_imm64_ex(ir, src2);
      int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
      int v = tav[TCCIR_DECODE_VREG_POSITION(sv)] - 1;
      IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
      IRLtVar *lv = &ir->lt_vars[v];
      if (call && call->known && !call->in_inline && call->outown_dealloc && (k -= call->implicit) >= 0 &&
          k == call->outown_dealloc_k && ((call->outown >> k) & 1) && !lv->silent && vdeal[v] >= 0)
      {
        int nd = call->outown_dealloc, out = (call->outown_out >> k) & 1;
        int held = lv->dealloc ? lv->dealloc : vdeal[v];
        if (held > 0 && held != nd && (lv->dealloc || !out))
          tcc_warning_c(warn_lifetime)("%i:'%s' is released by %s, not %s", q->line_num, get_tok_str(lv->tok, NULL),
                                       get_tok_str(held, NULL), get_tok_str(nd, NULL));
        if (!lv->dealloc)
          vdeal[v] = out || !vdeal[v] || vdeal[v] == nd ? nd : -2;
      }
    }

    if (q->op == TCCIR_OP_FUNCPARAMVAL && d > 0)
    {
      int64_t enc = irop_get_imm64_ex(ir, src2);
      int call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
      IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
      if (call && call->known && !call->in_inline && (k -= call->implicit) >= 0 && k < 32 &&
          (call->drop & (1u << k)))
      {
        int p = call->drop_dealloc ? call->drop_dealloc : yasc_dealloc_tok(call->callee);
        if (p && p != d)
        {
          if (var >= 0)
            tcc_warning_c(warn_lifetime)("%i:'%s' is released by %s, not %s", q->line_num,
                                         get_tok_str(ir->lt_vars[var].tok, NULL), get_tok_str(d, NULL),
                                         get_tok_str(p, NULL));
          else
            tcc_warning_c(warn_lifetime)("%i:a pointer released by %s is passed to %s", q->line_num,
                                         get_tok_str(d, NULL), get_tok_str(p, NULL));
        }
      }
      continue;
    }

    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
      continue;
    int32_t dv = irop_get_vreg(dest);
    if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2)
    {
      int call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
      d = call_id >= 0 && call_id < ir->lt_nb_calls ? ir->lt_calls[call_id].ret_dealloc : 0;
      var = -1;
    }
    else if (q->op != TCCIR_OP_ASSIGN && (q->op != TCCIR_OP_LOAD || !irop_is_vreg_value(src1)))
      d = 0, var = -1; /* not a copy of src1 */
    if (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP)
    {
      if (TCCIR_DECODE_VREG_POSITION(dv) < ntemps)
      {
        tdeal[TCCIR_DECODE_VREG_POSITION(dv)] = d;
        tdvar[TCCIR_DECODE_VREG_POSITION(dv)] = d ? var + 1 : 0;
        tfa[TCCIR_DECODE_VREG_POSITION(dv)] =
            (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA) && lt_is_addr(src1) && irop_get_vreg(src1) < 0
                ? (int32_t)irop_get_imm64_ex(ir, src1)
                : SC_NOADDR;
        tav[TCCIR_DECODE_VREG_POSITION(dv)] = 0;
        if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA) && lt_is_addr(src1) && sv >= 0 &&
            TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_VAR)
          for (int k = 0; k < nv; k++)
            if (ir->lt_vars[k].vreg == sv)
            {
              tav[TCCIR_DECODE_VREG_POSITION(dv)] = k + 1;
              break;
            }
      }
      continue;
    }
    /* an owned variable given a pointer: its deallocator from here */
    for (int k = 0; k < nv; k++)
    {
      IRLtVar *lv = &ir->lt_vars[k];
      if (lv->vreg != dv || lv->silent || vdeal[k] < 0 || !d)
        continue;
      if (lv->dealloc && lv->dealloc != d)
        tcc_warning_c(warn_lifetime)("%i:a pointer released by %s is stored in '%s', which is released by %s",
                                     q->line_num, get_tok_str(d, NULL), get_tok_str(lv->tok, NULL),
                                     get_tok_str(lv->dealloc, NULL));
      else if (!lv->dealloc)
        vdeal[k] = !vdeal[k] || vdeal[k] == d ? d : -2; /* -2: several kinds, not followed */
      break;
    }
  }
  tcc_state->diag_noabort--;
  tcc_free(tdeal);
  tcc_free(vdeal);
  tcc_free(tfa);
  tcc_free(tav);
}

/* ------------------------------------------------------------------------ */
/* -Wlifetime: the owned items of local structs and arrays (lt_slots: `b.buf`,
 * `arr[0]`, `fds[1]`).  They have no vreg, so this follows them by frame
 * offset: stores, reads (folded loads too), arguments, returns, the end of
 * the local's scope (frame_objs), and the address of the local passed to an
 * owned out-parameter (`pipe(fds)`, a status result's test deciding).  A
 * local whose address goes anywhere else is not followed.
 *
 * Elements at a variable index (`a[i]`, `b[i].buf`, `fds[i]`): the elements
 * of one innermost array, one member of each, are a class; per class and
 * index variable one more item (a vitem, named `a[i]`) stands for the element
 * at i while i is not written.  Writing i, or leaving the array's scope,
 * settles it: its state is joined into every element of the class (it may
 * have been any of them), which become vague (SC_VAGUE: only a definite state
 * is reported there).  Loops over i are summarised instead: in a loop whose
 * only write of i is `i += c` (c != 0) at the end of every trip (in the block
 * jumping back to the header, the header's only predecessor in the loop), and
 * which reaches the array only through elements at i, each trip has a new
 * element.  The element at i starts each trip as the elements were before
 * the loop, and the trips' results (a state entry, joined over the back edge)
 * go into the elements where the loop is left.  `for (i = C0; i < N; i++)`
 * (<=, and the same counting down) with C0 and the last value inside the
 * array, left only by its test, sets the elements it visits to that result:
 * `for (...) a[i] = malloc(...)` then `for (...) free(a[i])` is clean, and
 * without the second loop the elements leak (said once, as 'a[i]', "may").
 * Any other loop joins the result into every element (vague).  An index
 * variable plus a constant (`a[i + 1]`, `a[i - 1]`) has a vitem of its own
 * ('a[i + 1]'), and a loop over it visits the elements shifted by the
 * constant; a loop reaching the array at two offsets of i is not summarised.
 * Any other index that is not a variable (`a[i * 2]`, `a[f()]`) is not
 * followed: the array is not.  a[i] and a[j] are not assumed to be the same
 * element; an element at a constant index (a[1]) may be the one at i, so
 * reaching it settles a written a[i] first (outside a summarised loop), and
 * `fill(&a[i].p)` to a parameter that may replace the owned pointer writes
 * a[i].  An array indexed by two variables (or one at two
 * offsets) never says that a[i] leaks -- an element the loops left exact is
 * said by its own name ('a[3]').  A vitem not written since it was refreshed
 * is the element as it was: settling it changes nothing, and it reports
 * nothing of its own.  An exact loop's trip starts with the element at i as
 * the elements it visits are (not a constant element written before it). */

#define SC_UNINIT 1
#define SC_OWN 2
#define SC_MOVED 4
#define SC_NULL 8 /* owns nothing: null, an invalid handle, a constant */
#define SC_OWNBITS 15
#define SC_N_NULL 16 /* may be null / invalid */
#define SC_N_SET 32  /* may be set */
#define SC_STBITS 63
#define SC_VIA 64    /* set through a variable index: a leak is said once per class, by the index's name;
                        on a vitem: written since it was refreshed (else it is as the elements are) */
#define SC_VAGUE 128 /* joined from a variable index: only a definite state is reported */

#define SC_K_ITEM 0
#define SC_K_VIT 1
#define SC_K_RES 2
#define SC_MAX_VIT 16
#define SC_MAX_PV 16
#define SC_MAX_PAIR 16
#define SC_MAX_TOUCH 8192
#define SC_MAX_CAND 64 /* loops looked at in a function */

typedef struct ScPair
{
  int vit, res;      /* the vitem, the state entry of the trips' results */
  int hb, step;      /* the loop's header block, the instruction stepping i */
  int exact, lo, hi; /* exact: the elements lo..hi are visited, each once (1); a variable
                        bound n: those of lo..hi below n, each once (2) */
  int exit_b;        /* exact: the block the header's test leaves to */
  int rng;           /* exact 2: the state entry of the elements lo..n-1, shared by the
                        loops over the same range (class, lo, bound, test) */
  int32_t broot;     /* exact 2: the bound's value as a vreg the same in every loop, 0 none */
  int bcond;         /* exact 2: the test that stays in the loop */
  uint8_t *blk;      /* [blocks]: in the loop */
} ScPair;

typedef struct ScCtx
{
  TCCIRState *ir;
  IRCFG *cfg;
  int ni, n, nslot, nvit, at;
  IRLtSlot *it;               /* the frontend's items, the vitems, then the loops' results */
  uint8_t *cur, *untracked, *kind;
  int *end, *move_line, *cls; /* cls: an element's or vitem's class (its element 0's item), -1 */
  uint8_t *move_drop, *multi; /* multi [nslot]: the class is indexed by more than one variable */
  int32_t *out_call, *vivr;   /* vivr: a vitem's index variable */
  int32_t *vdelta;            /* a vitem's constant added to the index: `a[i + 1]` */
  int32_t *tfa, *titem, *tcid; /* temp -> frame address, the item loaded, the call whose result it is */
  int32_t *tix, *tisc, *txat;  /* ... an element at a variable index: the index, the scale, where it was read */
  int32_t *tdelta;             /* ... the constant added to the index */
  uint32_t *tgen, *ldone;      /* ldone [nslot]: the class's leak was said at this point (lgen) */
  uint32_t gen, lgen;
  ScPair *pair;
  int npair, ncand;
  int ntemps, report, ret_owned;
  int32_t *dg; /* i != j guards (sc_find_guards): i, j, the block the edge where they differ enters */
  int ndg;
  int32_t pv[2 * SC_MAX_PV]; /* pointer variables that only ever hold a local's address: which, what */
  int npv;
} ScCtx;

static int sc_item_at(ScCtx *c, int32_t off)
{
  for (int i = 0; i < c->nslot; i++)
    if (c->it[i].off == off && !c->untracked[i])
      return i;
  return -1;
}

static int lt_temp_dest(IROperand d, int ntemps)
{
  int32_t v = irop_get_vreg(d);
  return v >= 0 && TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(v) < ntemps
             ? TCCIR_DECODE_VREG_POSITION(v)
             : -1;
}

/* OP is a vreg's value (a variable's reads as its home slot), not what it
   points at nor its address */
static int sc_is_value(IROperand op)
{
  int tag = irop_get_tag(op);
  return (tag == IROP_TAG_VREG && !op.is_lval) || (tag == IROP_TAG_STACKOFF && op.is_lval && !irop_is_llocal(op));
}

/* the frame address OP, a pointer variable's value, is (sc_ptr_followed),
   SC_NOADDR */
static int32_t sc_ptrvar(const ScCtx *c, IROperand op)
{
  for (int k = 0; k < c->npv; k++)
    if (c->pv[2 * k] == irop_get_vreg(op) && sc_is_value(op))
      return c->pv[2 * k + 1];
  return SC_NOADDR;
}

/* `struct box *p = &b;`, B the frame address: 1 p is b by another name, 0 an
   owned item is reached through p (`p->buf`: the member paths follow it
   there), -1 it is written again or its own address is taken */
static int sc_ptr_followed(ScCtx *c, int32_t vr, int32_t a)
{
  TCCIRState *ir = c->ir;
  int32_t *at = tcc_malloc((c->ntemps + 1) * sizeof(int32_t));
  int ndef = 0, item = 0;
  for (int t = 0; t <= c->ntemps; t++)
    at[t] = SC_NOADDR;
  for (int i = 0; i < c->n && ndef < 2; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand ops[3] = {cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none(),
                        cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none(),
                        cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none()};
    int defs = !irop_is_none(ops[0]) && irop_dest_defines_vreg(ops[0]);
    int32_t from = SC_NOADDR;
    for (int k = 0; k < 3; k++)
    {
      int32_t v = irop_is_none(ops[k]) ? -1 : irop_get_vreg(ops[k]), fa = SC_NOADDR;
      if (v < 0)
        continue;
      if (v == vr)
      {
        fa = a;
        if ((k == 0 && defs) || (!ops[k].is_lval && !sc_is_value(ops[k])) || q->op == TCCIR_OP_LEA)
        {
          ndef += k == 0 && defs ? 1 : 2;
          continue;
        }
      }
      else if (!(k == 0 && defs) && TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP &&
               TCCIR_DECODE_VREG_POSITION(v) < c->ntemps)
        fa = at[TCCIR_DECODE_VREG_POSITION(v)];
      if (fa == SC_NOADDR)
        continue;
      if (!sc_is_value(ops[k]))
      {
        for (int x = 0; x < c->nslot; x++)
          item |= c->it[x].off == fa;
      }
      else if (k == 1)
        from = fa;
    }
    if (from != SC_NOADDR && defs && lt_temp_dest(ops[0], c->ntemps) >= 0)
    {
      if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && irop_get_tag(ops[2]) == IROP_TAG_IMM32)
        from += (q->op == TCCIR_OP_ADD ? 1 : -1) * (int32_t)irop_get_imm64_ex(ir, ops[2]);
      else if (q->op != TCCIR_OP_ASSIGN)
      {
        /* at a variable index: any element of an array with items */
        for (int x = 0; x < c->nslot; x++)
          item |= c->it[x].esize > 0 && c->it[x].off - c->it[x].idx * c->it[x].esize <= from &&
                  from < c->it[x].off + (c->it[x].nelem - c->it[x].idx) * c->it[x].esize;
        from = SC_NOADDR;
      }
      at[lt_temp_dest(ops[0], c->ntemps)] = from;
    }
  }
  tcc_free(at);
  return item ? 0 : ndef < 2 ? 1 : -1;
}

static int sc_temp(ScCtx *c, IROperand op)
{
  int32_t v = irop_is_none(op) ? -1 : irop_get_vreg(op);
  int pos;
  if (v < 0 || TCCIR_DECODE_VREG_TYPE(v) != TCCIR_VREG_TYPE_TEMP || (pos = TCCIR_DECODE_VREG_POSITION(v)) >= c->ntemps ||
      c->tgen[pos] != c->gen)
    return -1;
  return pos;
}

/* OP's value is a frame address (not one at a variable index): which */
static int sc_addr(ScCtx *c, IROperand op, int32_t *off)
{
  int pos;
  if (irop_is_none(op))
    return 0;
  if (lt_is_addr(op) && irop_get_vreg(op) < 0)
  {
    *off = (int32_t)irop_get_imm64_ex(c->ir, op);
    return 1;
  }
  if (!op.is_lval && (pos = sc_temp(c, op)) >= 0 && c->tfa[pos] != SC_NOADDR && c->tix[pos] < 0)
  {
    *off = c->tfa[pos];
    return 1;
  }
  if (c->npv && (*off = sc_ptrvar(c, op)) != SC_NOADDR)
    return 1;
  return 0;
}

/* the vitem of the element at fa + (ix + d) * isc: its class (an element at
   fa, element k adding k to d), index variable ix, constant d */
static int sc_vitem(ScCtx *c, int32_t fa, int isc, int32_t ix, int d)
{
  int e0 = -1;
  for (int x = 0; x < c->nslot && e0 < 0; x++)
    if (c->it[x].off == fa && c->it[x].esize == isc && c->cls[x] >= 0)
      e0 = c->cls[x], d += c->it[x].idx;
  for (int x = c->nslot; e0 >= 0 && x < c->nslot + c->nvit; x++)
    if (c->cls[x] == e0 && c->vivr[x] == ix && c->vdelta[x] == d && !c->untracked[x])
      return x;
  return -1;
}

static void sc_fold_ranges(ScCtx *c, uint8_t *st, int k);

/* element x reached at a constant index: whether it is below a loop's
   variable bound is not known, so the ranges go into the elements */
static void sc_flush(ScCtx *c, uint8_t *st, int v, uint8_t s);
static void sc_refresh(ScCtx *c, uint8_t *st, int v);
static int sc_const_elem(ScCtx *c, int x)
{
  if (x >= 0 && c->npair && c->cls[x] >= 0)
    sc_fold_ranges(c, c->cur, c->cls[x]);
  /* it may be the element at i: a[i] written settles first (its state goes
     into every element, vague), and stands for the element as they are now */
  for (int y = c->nslot; x >= 0 && c->cls[x] >= 0 && y < c->nslot + c->nvit; y++)
  {
    int p;
    if (c->cls[y] != c->cls[x] || c->untracked[y] || !(c->cur[y] & SC_VIA))
      continue;
    for (p = 0; p < c->npair && c->pair[p].vit != y; p++)
      ;
    if (p < c->npair)
      continue; /* a loop's: its trips are summarised */
    sc_flush(c, c->cur, y, c->cur[y]);
    sc_refresh(c, c->cur, y);
  }
  return x;
}

/* OP reads (or, as a store's target, writes) an item: which, -1 */
static int sc_access(ScCtx *c, IROperand op)
{
  int pos;
  if (irop_is_none(op) || !op.is_lval)
    return -1;
  if (irop_get_tag(op) == IROP_TAG_STACKOFF && irop_is_local(op) && irop_get_vreg(op) < 0)
    return sc_const_elem(c, sc_item_at(c, (int32_t)irop_get_imm64_ex(c->ir, op)));
  if (irop_get_tag(op) == IROP_TAG_VREG && (pos = sc_temp(c, op)) >= 0 && c->tfa[pos] != SC_NOADDR)
  {
    if (c->tix[pos] < 0)
      return sc_const_elem(c, sc_item_at(c, c->tfa[pos]));
    if (ix_written(c->ir, c->txat[pos] + 1, c->at, c->tix[pos]))
      return -1;
    int v = sc_vitem(c, c->tfa[pos], c->tisc[pos], c->tix[pos], c->tdelta[pos]), p;
    /* not written since its refresh: the element as the elements are now
       (a loop's trips start their own) */
    for (p = 0; v >= 0 && p < c->npair && c->pair[p].vit != v; p++)
      ;
    if (v >= 0 && p == c->npair && !(c->cur[v] & SC_VIA))
    {
      /* (moved where a[j], maybe the same element, was: sc_move -- kept) */
      uint8_t moved = c->cur[v] & SC_MOVED;
      int ml = c->move_line[v], md = c->move_drop[v];
      sc_refresh(c, c->cur, v);
      if (moved)
        c->cur[v] |= SC_MOVED, c->move_line[v] = ml, c->move_drop[v] = md;
    }
    return v;
  }
  return -1;
}

/* OP's value is the address of an element's item at a variable index (not
   written since): its vitem, -1 */
static int sc_ix_addr(ScCtx *c, IROperand op)
{
  int pos = irop_is_none(op) || op.is_lval ? -1 : sc_temp(c, op);
  if (pos < 0 || c->tfa[pos] == SC_NOADDR || c->tix[pos] < 0 || ix_written(c->ir, c->txat[pos] + 1, c->at, c->tix[pos]))
    return -1;
  return sc_vitem(c, c->tfa[pos], c->tisc[pos], c->tix[pos], c->tdelta[pos]);
}

/* OP's value is an item's: a temp loaded from one, or a folded read */
static int sc_value(ScCtx *c, IROperand op)
{
  int pos = op.is_lval ? -1 : sc_temp(c, op);
  if (pos >= 0)
    return c->titem[pos];
  return sc_access(c, op);
}

static const char *sc_freed(ScCtx *c, int x)
{
  return (c->it[x].kind & (LTV_HANDLE | LTV_OBJECT)) ? "released" : "freed";
}

static int sc_first_vit(ScCtx *c, int k)
{
  for (int x = c->nslot; x < c->nslot + c->nvit; x++)
    if (c->cls[x] == k)
      return x;
  return -1;
}

static const char *sc_what(ScCtx *c, int x)
{
  return (c->it[x].kind & LTV_HANDLE) ? "a handle" : (c->it[x].kind & LTV_OBJECT) ? "what it holds" : "memory";
}

/* X leaks.  agg: at a scope's end or a return, where the elements a variable
   index set are said once, by its name */
static void sc_leak_ex(ScCtx *c, int x, int line, const char *where, int agg)
{
  uint8_t full = c->cur[x], st = full & SC_OWNBITS;
  const char *name = c->it[x].name;
  int may = st != SC_OWN, k = c->cls[x];
  if (!c->report || c->it[x].silent || !(st & SC_OWN) || c->untracked[x] || c->kind[x] == SC_K_RES)
    return;
  if ((full & SC_VAGUE) && st != SC_OWN)
    return;
  if (c->kind[x] == SC_K_VIT || ((full & SC_VIA) && k >= 0 && agg))
  {
    /* indexed by two variables: an element the loops left exact is said by
       its own name, once */
    int own_name = c->multi[k] && c->kind[x] != SC_K_VIT && !(full & SC_VAGUE);
    if (c->multi[k] && !own_name)
      return;
    if (agg)
    {
      if (c->ldone[k] == c->lgen)
        return;
      c->ldone[k] = c->lgen;
    }
    if (own_name)
      ;
    else if (c->kind[x] != SC_K_VIT)
    {
      int v = sc_first_vit(c, k);
      if (v < 0)
        return;
      name = c->it[v].name;
      may = 1;
    }
    else
      may = 1;
  }
  tcc_warning_c(warn_lifetime)("%i:'%s' leaks: it %s %s %s", line, name, may ? "may still own" : "still owns",
                               sc_what(c, x), where);
}

static void sc_leak(ScCtx *c, int x, int line, const char *where)
{
  sc_leak_ex(c, x, line, where, 0);
}

static void sc_use(ScCtx *c, int x, int line)
{
  uint8_t st = c->cur[x] & SC_OWNBITS;
  if (c->report && !c->it[x].silent && (st & SC_MOVED) && !((c->cur[x] & SC_VAGUE) && st != SC_MOVED))
    tcc_warning_c(warn_lifetime)("%i:'%s' %s used after it was %s", line, c->it[x].name,
                                 st == SC_MOVED ? "is" : "may be", c->move_drop[x] ? sc_freed(c, x) : "moved");
}

/* OP is an int local or parameter's value, its address not taken: *v */
static int sc_guard_var(TCCIRState *ir, IROperand op, int32_t *v)
{
  int t;
  if (irop_is_none(op) || !irop_is_vreg_value(op) || lt_is_addr(op) || (*v = irop_get_vreg(op)) < 0)
    return 0;
  t = TCCIR_DECODE_VREG_TYPE(*v);
  return (t == TCCIR_VREG_TYPE_VAR || t == TCCIR_VREG_TYPE_PARAM) && !lt_vreg_addrtaken(ir, *v);
}

/* `if (i == j) return;`, `if (i != j) {...}`: a block CMP i, j + JUMPIF ==
   or != ends, whose edge where they differ is the only way into its target
   S.  Wherever S dominates, i != j -- unless i or j is written in a block
   S dominates (then the guard is dropped).  Two index variables of one
   array only. */
static void sc_find_guards(ScCtx *c)
{
  TCCIRState *ir = c->ir;
  IRCFG *cfg = c->cfg;
  int cap = 0, doms = 0;
  for (int b = 0; b < cfg->num_blocks; b++)
  {
    IRBasicBlock *bb = &cfg->blocks[b];
    int last = bb->end_idx - 1, s = -1;
    int32_t va, vb;
    if (last <= bb->start_idx || bb->num_succs != 2 || bb->succs[0] == bb->succs[1])
      continue;
    IRQuadCompact *lq = &ir->compact_instructions[last], *tq = &ir->compact_instructions[last - 1];
    if (lq->op != TCCIR_OP_JUMPIF || tq->op != TCCIR_OP_CMP)
      continue;
    int cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, lq));
    if ((cond != TOK_EQ && cond != TOK_NE) || !sc_guard_var(ir, tcc_ir_op_get_src1(ir, tq), &va) ||
        !sc_guard_var(ir, tcc_ir_op_get_src2(ir, tq), &vb) || va == vb)
      continue;
    int target = (int)tcc_ir_op_dest_imm(ir, lq);
    int tb = target >= 0 && target < c->n ? cfg->instr_to_block[target] : -1;
    for (int k = 0; k < 2; k++)
      if ((bb->succs[k] == tb) == (cond == TOK_NE))
        s = bb->succs[k];
    if (s < 0 || cfg->blocks[s].num_preds != 1)
      continue;
    if (!doms)
      tcc_ir_cfg_compute_dominators(cfg), doms = 1;
    int written = 0;
    for (int d = 0; d < cfg->num_blocks && !written; d++)
      if (tcc_ir_cfg_dominates(cfg, s, d))
        for (int i = cfg->blocks[d].start_idx; i < cfg->blocks[d].end_idx && !written; i++)
        {
          IRQuadCompact *q = &ir->compact_instructions[i];
          IROperand dst = irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
          written = !irop_is_none(dst) && irop_dest_defines_vreg(dst) &&
                    (irop_get_vreg(dst) == va || irop_get_vreg(dst) == vb);
        }
    if (written)
      continue;
    if (c->ndg == cap)
      cap = cap ? 2 * cap : 4, c->dg = tcc_realloc(c->dg, cap * 3 * sizeof(int32_t));
    c->dg[3 * c->ndg] = va, c->dg[3 * c->ndg + 1] = vb, c->dg[3 * c->ndg + 2] = s;
    c->ndg++;
  }
}

/* is i != j known at the instruction being walked */
static int sc_distinct(ScCtx *c, int32_t i, int32_t j)
{
  int b = c->cfg->instr_to_block[c->at];
  for (int k = 0; k < c->ndg; k++)
    if (((c->dg[3 * k] == i && c->dg[3 * k + 1] == j) || (c->dg[3 * k] == j && c->dg[3 * k + 1] == i)) &&
        tcc_ir_cfg_dominates(c->cfg, c->dg[3 * k + 2], b))
      return 1;
  return 0;
}

static void sc_move(ScCtx *c, int x, int drop, int line)
{
  uint8_t st = c->cur[x] & SC_OWNBITS;
  if (c->report && !c->it[x].silent && (st & SC_MOVED) && !((c->cur[x] & SC_VAGUE) && st != SC_MOVED))
  {
    if (drop && c->move_drop[x])
      tcc_warning_c(warn_lifetime)("%i:'%s' %s %s twice", line, c->it[x].name, st == SC_MOVED ? "is" : "may be",
                                   sc_freed(c, x));
    else
      sc_use(c, x, line);
  }
  c->cur[x] = (c->cur[x] & ~SC_OWNBITS) | SC_MOVED | (c->kind[x] == SC_K_VIT ? SC_VIA : 0);
  c->move_line[x] = line;
  c->move_drop[x] = drop;
  /* a[i] and a[j] may be the same element: the element at j may be moved
     too (read or released there, it is said).  Not written into the
     elements (no SC_VIA): j may no longer index the array.  a[i] and
     a[i + 1] are different elements, and so are a[i] and a[j] past a
     guard that says i != j (sc_find_guards). */
  if (c->kind[x] == SC_K_VIT)
    for (int w = c->nslot; w < c->nslot + c->nvit; w++)
      if (w != x && c->cls[w] == c->cls[x] && c->vivr[w] != c->vivr[x] && !c->untracked[w] &&
          (c->cur[w] & SC_OWNBITS) && !(c->cur[w] & SC_MOVED) &&
          (c->vdelta[w] != c->vdelta[x] || !sc_distinct(c, c->vivr[w], c->vivr[x])))
      {
        c->cur[w] |= SC_MOVED;
        c->move_line[w] = line;
        c->move_drop[w] = drop;
      }
}

/* X, an owned member of a local handed to a `T * view` parameter (a
   method's self): the callee takes it for valid, so it must be set and not
   freed (`drop`: freeing it again is sc_move's to say).  1 when a freed one
   was said. */
static int sc_handed(ScCtx *c, int x, const IRLtCall *call, int drop, int line)
{
  uint8_t st = c->cur[x] & SC_OWNBITS;
  const char *callee = call->callee ? get_tok_str(call->callee, NULL) : NULL;
  if (!c->report || c->it[x].silent || ((c->cur[x] & SC_VAGUE) && st != SC_UNINIT && st != SC_MOVED))
    return 0;
  if ((st & SC_MOVED) && !drop)
  {
    tcc_warning_c(warn_lifetime)("%i:'%s' %s %s when its struct is handed to %s%s%s: give it a new value first", line,
                                 c->it[x].name, st == SC_MOVED ? "is" : "may be",
                                 c->move_drop[x] ? sc_freed(c, x) : "moved", callee ? "'" : "a call",
                                 callee ? callee : "", callee ? "'" : "");
    return 1;
  }
  if ((st & SC_UNINIT) && !(st & SC_MOVED))
    tcc_warning_c(warn_lifetime)("%i:'%s' %s not set when its struct is handed to %s%s%s", line, c->it[x].name,
                                 st == SC_UNINIT ? "is" : "may be", callee ? "'" : "a call", callee ? callee : "",
                                 callee ? "'" : "");
  return 0;
}

/* &local (+ off) handed to a method's self (lt_self_kind sk): `drop`
   releases its owned members, a const view reads them, a view keeps them
   valid -- each owns what it did, or what the callee put there instead; a
   maybe one may be null now */
static void sc_self_arg(ScCtx *c, int32_t off, const IRLtCall *call, int sk, int line)
{
  for (int x = 0; x < c->ni; x++)
  {
    if (c->untracked[x] || c->kind[x] == SC_K_RES || c->it[x].base > off || off >= c->it[x].base + c->it[x].base_size)
      continue;
    if (c->it[x].kind & LTV_OBJECT)
    {
      sc_use(c, x, line);
      continue;
    }
    if (sk == 3)
    {
      sc_handed(c, x, call, 1, line);
      sc_move(c, x, 1, line);
      continue;
    }
    if (sc_handed(c, x, call, 0, line))
      continue; /* said: left as it was */
    sc_use(c, x, line);
    if (sk == 2)
      continue;
    c->cur[x] = (c->cur[x] & ~SC_STBITS) | SC_OWN |
                ((c->it[x].kind & LTV_MAYBE) ? SC_NULL | SC_N_NULL | SC_N_SET : SC_N_SET) |
                (c->kind[x] == SC_K_VIT ? SC_VIA : 0);
    c->out_call[x] = -1;
  }
}

/* may X be null, and is that to be said */
static int sc_null_said(ScCtx *c, int x)
{
  return (c->cur[x] & SC_N_NULL) && !(c->cur[x] & SC_MOVED) && !((c->cur[x] & SC_VAGUE) && (c->cur[x] & SC_N_SET));
}

/* ---- variable indexes: the vitems, the loops' results ---- */

/* the ranges of class k a loop with a variable bound left (state entries,
   see sc_find_loops) that may hold elements of lo..hi, but entry `except` */
static uint8_t sc_ranges(ScCtx *c, const uint8_t *st, int k, int lo, int hi, int except)
{
  uint8_t s = 0;
  for (int p = 0; p < c->npair; p++)
  {
    const ScPair *pr = &c->pair[p];
    if (pr->exact == 2 && c->cls[pr->vit] == k && pr->rng != except && pr->lo <= hi && pr->hi >= lo)
      s |= st[pr->rng];
  }
  return s & ~SC_VIA;
}

/* the elements of class k (those lo..hi of them) joined in state st */
static uint8_t sc_join_range(ScCtx *c, const uint8_t *st, int k, int lo, int hi)
{
  uint8_t s = 0;
  for (int x = 0; x < c->nslot; x++)
    if (c->cls[x] == k && c->it[x].idx >= lo && c->it[x].idx <= hi)
      s |= st[x];
  return (s & ~SC_VIA) | sc_ranges(c, st, k, lo, hi, -1);
}

/* the ranges of class k go into its elements: something other than a loop
   over the same range reaches them, and which elements are below the bound
   is not known */
static void sc_fold_ranges(ScCtx *c, uint8_t *st, int k)
{
  for (int p = 0; p < c->npair; p++)
  {
    ScPair *pr = &c->pair[p];
    uint8_t s;
    if (pr->exact != 2 || c->cls[pr->vit] != k || !(s = st[pr->rng]))
      continue;
    for (int x = 0; x < c->nslot; x++)
      if (c->cls[x] == k && c->it[x].idx >= pr->lo && c->it[x].idx <= pr->hi)
      {
        if ((s & SC_MOVED) && !(st[x] & SC_MOVED))
          c->move_drop[x] = c->move_drop[pr->rng];
        st[x] |= s | SC_VIA;
      }
    st[pr->rng] = 0;
  }
}

static uint8_t sc_join(ScCtx *c, const uint8_t *st, int k)
{
  return sc_join_range(c, st, k, 0, 0x7fff);
}

/* an exact loop's trip starts: the element at i is one of those it visits
   (a constant element written before the loop is not) */
static void sc_trip_start(ScCtx *c, uint8_t *st, const ScPair *pr)
{
  int k = c->cls[pr->vit];
  uint8_t s;
  /* a loop over a range an earlier one set: its elements are the range's */
  if (pr->exact == 2 && st[pr->rng])
  {
    s = (st[pr->rng] & ~SC_VIA) | sc_ranges(c, st, k, pr->lo, pr->hi, pr->rng);
    if (st[pr->rng] & SC_MOVED)
      c->move_drop[pr->vit] = c->move_drop[pr->rng];
  }
  else
    s = sc_join_range(c, st, k, pr->lo, pr->hi);
  if (s & SC_STBITS)
    st[pr->vit] = s;
}

/* state s of vitem v's element (any of its class) joined into the elements */
static void sc_flush(ScCtx *c, uint8_t *st, int v, uint8_t s)
{
  int k = c->cls[v];
  /* not written since its refresh: the element at i is as it was */
  if (!(s & SC_STBITS) || !(s & SC_VIA))
    return;
  for (int x = 0; x < c->nslot; x++)
    if (c->cls[x] == k && ((st[x] | s) & SC_STBITS) != (st[x] & SC_STBITS))
    {
      if ((s & SC_MOVED) && !(st[x] & SC_MOVED))
        c->move_drop[x] = c->move_drop[v];
      st[x] |= s | SC_VIA | SC_VAGUE;
    }
}

/* vitem v is a new element: as its class's elements are */
static void sc_refresh(ScCtx *c, uint8_t *st, int v)
{
  int k = c->cls[v];
  st[v] = sc_join(c, st, k);
  if (st[v] & SC_MOVED)
  {
    for (int x = 0; x < c->nslot; x++)
      if (c->cls[x] == k && (st[x] & SC_MOVED))
      {
        c->move_drop[v] = c->move_drop[x];
        return;
      }
    for (int p = 0; p < c->npair; p++)
      if (c->pair[p].exact == 2 && c->cls[c->pair[p].vit] == k && (st[c->pair[p].rng] & SC_MOVED))
      {
        c->move_drop[v] = c->move_drop[c->pair[p].rng];
        return;
      }
  }
}

/* instruction i writes vreg v: the elements it indexes are others now */
static void sc_index_written(ScCtx *c, int32_t v, int i)
{
  for (int x = c->nslot; x < c->nslot + c->nvit; x++)
  {
    int p;
    if (c->vivr[x] != v || c->untracked[x])
      continue;
    for (p = 0; p < c->npair; p++)
      if (c->pair[p].vit == x && c->pair[p].step == i)
        break;
    if (p < c->npair)
      c->cur[c->pair[p].res] = c->cur[x]; /* a loop's trip ends */
    else
      sc_flush(c, c->cur, x, c->cur[x]);
    sc_refresh(c, c->cur, x);
    if (p < c->npair && c->pair[p].exact)
      sc_trip_start(c, c->cur, &c->pair[p]);
  }
}

/* the edge from block b to t (-1: leaving the function), state st: entering
   or leaving a loop */
static void sc_loop_edge(ScCtx *c, int b, int t, uint8_t *st)
{
  for (int p = 0; p < c->npair; p++)
  {
    ScPair *pr = &c->pair[p];
    int v = pr->vit, k = c->cls[v];
    if (!pr->blk[b] && t == pr->hb)
    {
      st[pr->res] = 0;
      if (pr->exact && !(st[v] & SC_VIA))
        sc_trip_start(c, st, pr);
    }
    else if (pr->blk[b] && (t < 0 || !pr->blk[t]))
    {
      if (pr->exact == 2 && b == pr->hb && t == pr->exit_b)
      {
        /* a variable bound: the trips' results are the range's (the elements
           below the bound); trips that wrote nothing leave it */
        uint8_t r = st[pr->res];
        for (int w = c->nslot; w < c->nslot + c->nvit; w++)
          if (w != v && c->cls[w] == k)
            sc_flush(c, st, w, st[w]);
        if (r & SC_VIA)
        {
          if (r & SC_MOVED)
            c->move_drop[pr->rng] = c->move_drop[v];
          st[pr->rng] = r;
        }
        for (int w = c->nslot; w < c->nslot + c->nvit; w++)
          if (c->cls[w] == k)
            sc_refresh(c, st, w);
      }
      else if (pr->exact && b == pr->hb && t == pr->exit_b)
      {
        uint8_t r = st[pr->res];
        for (int w = c->nslot; w < c->nslot + c->nvit; w++)
          if (w != v && c->cls[w] == k)
            sc_flush(c, st, w, st[w]);
        sc_fold_ranges(c, st, k);
        /* trips that wrote nothing (r clean, not 0) leave the elements */
        for (int x = 0; x < c->nslot && (!r || (r & SC_VIA)); x++)
          if (c->cls[x] == k && c->it[x].idx >= pr->lo && c->it[x].idx <= pr->hi)
          {
            if (r & SC_MOVED)
              c->move_drop[x] = c->move_drop[v];
            st[x] = r ? r | SC_VIA : 0;
          }
        for (int w = c->nslot; w < c->nslot + c->nvit; w++)
          if (c->cls[w] == k)
            sc_refresh(c, st, w);
      }
      else
      {
        sc_flush(c, st, v, st[pr->res] | st[v]);
        sc_refresh(c, st, v);
      }
      st[pr->res] = 0;
    }
  }
}

/* is x's scope ending at sel (-1: it lasts to the function's end; -2: every
   item, when returning from the function) */
static int sc_sel(ScCtx *c, int x, int sel)
{
  if (sel == -2)
    return 1;
  return sel >= 0 ? c->end[x] == sel : c->end[x] < 0 || c->end[x] >= c->n;
}

/* the items whose scope ends at sel (-1: leaving the function) leak; reset:
   their scope is over */
static void sc_leak_point(ScCtx *c, int line, const char *where, int sel, int reset)
{
  c->lgen++;
  /* the loops' results and the elements at each index go into the elements */
  for (int p = 0; p < c->npair; p++)
  {
    ScPair *pr = &c->pair[p];
    if (sc_sel(c, pr->vit, sel) && c->cur[pr->res])
    {
      sc_flush(c, c->cur, pr->vit, c->cur[pr->res]);
      c->cur[pr->res] = 0;
    }
  }
  /* a range a loop left owning, said once per class by the first loop's
     index (whether any element is below the bound is not known: "may") */
  for (int p = 0; p < c->npair; p++)
  {
    ScPair *pr = &c->pair[p];
    int k = c->cls[pr->vit];
    if (pr->exact != 2 || !sc_sel(c, pr->vit, sel) || !c->cur[pr->rng])
      continue;
    if (c->report && (c->cur[pr->rng] & SC_OWN) && !c->it[pr->vit].silent && !c->untracked[pr->vit] &&
        c->ldone[k] != c->lgen)
    {
      c->ldone[k] = c->lgen;
      tcc_warning_c(warn_lifetime)("%i:'%s' leaks: it may still own %s %s", line, c->it[pr->vit].name,
                                   sc_what(c, pr->vit), where);
    }
    if (reset)
      c->cur[pr->rng] = 0;
  }
  /* (a vitem not written since its refresh says nothing of its own: the
     elements say it) */
  for (int x = c->nslot; x < c->nslot + c->nvit; x++)
    if (sc_sel(c, x, sel))
    {
      if (c->cur[x] & SC_VIA)
        sc_leak_ex(c, x, line, where, 1);
      sc_flush(c, c->cur, x, c->cur[x]);
      if (reset)
        c->cur[x] = SC_UNINIT | SC_N_SET;
    }
  for (int x = 0; x < c->nslot; x++)
    if (sc_sel(c, x, sel))
    {
      sc_leak_ex(c, x, line, where, 1);
      if (reset)
        c->cur[x] = SC_UNINIT | SC_N_SET;
    }
}

static void sc_block(ScCtx *c, int b, uint8_t *out)
{
  TCCIRState *ir = c->ir;
  IRBasicBlock *bb = &c->cfg->blocks[b];
  int last = bb->end_idx - 1;
  IRQuadCompact *lq = &ir->compact_instructions[last];
  c->gen++;
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    int line = q->line_num, x, call_id = -1, k = -1;
    IRLtCall *call = NULL;
    int32_t off;
    c->at = i;

    /* a local's scope ends here (at a block's start: its predecessors saw it) */
    if (i != bb->start_idx)
      for (x = 0; x < c->ni; x++)
        if (c->end[x] == i)
        {
          sc_leak_point(c, line, "at the end of its scope", i, 1);
          break;
        }

    /* an inlined method's self bound to &local: the handing over */
    if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE) && ir->lt_nb_iself && !irop_is_none(dest) &&
        sc_addr(c, src1, &off))
    {
      int itok = 0, ik = lt_iself_of(ir, irop_get_vreg(dest), &itok);
      if (ik)
      {
        IRLtCall fake;
        memset(&fake, 0, sizeof fake);
        fake.callee = itok;
        sc_self_arg(c, off, &fake, ik, line);
      }
    }
    if (q->op == TCCIR_OP_FUNCPARAMVAL)
    {
      int64_t enc = irop_get_imm64_ex(ir, src2);
      call_id = TCCIR_DECODE_CALL_ID(enc), k = TCCIR_DECODE_PARAM_IDX(enc);
      call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
      if (call && call->known && (k -= call->implicit) >= 0 && k < 32)
      {
        if (src1.btype == IROP_BTYPE_STRUCT && irop_get_tag(src1) == IROP_TAG_STACKOFF &&
            irop_is_local(src1) && irop_get_vreg(src1) < 0)
        {
          int32_t boff = (int32_t)irop_get_imm64_ex(ir, src1);
          CType *ct = irop_get_ctype(src1);
          int al, sz = ct ? type_size(ct, &al) : -1;
          for (x = 0; x < c->ni; x++)
            if (!c->untracked[x] && c->kind[x] != SC_K_RES && !(c->it[x].kind & LTV_OBJECT) &&
                (sz > 0 ? (boff <= c->it[x].off && c->it[x].off < boff + sz)
                        : (c->it[x].base <= boff && boff < c->it[x].base + c->it[x].base_size)))
              sc_move(c, x, 0, line);
        }
        else if ((x = sc_value(c, src1)) >= 0)
        {
          if ((call->owned >> k) & 1)
          {
            /* released: by the deallocator its type names (owned(fclose))? */
            int p = call->drop_dealloc ? call->drop_dealloc : yasc_dealloc_tok(call->callee);
            if (((call->drop >> k) & 1) && c->report && !c->it[x].silent && c->it[x].dealloc && p &&
                p != c->it[x].dealloc)
              tcc_warning_c(warn_lifetime)("%i:'%s' is released by %s, not %s", line, c->it[x].name,
                                           get_tok_str(c->it[x].dealloc, NULL), get_tok_str(p, NULL));
            sc_move(c, x, (call->drop >> k) & 1, line);
          }
          else
          {
            sc_use(c, x, line);
            if (c->report && !c->it[x].silent && ((call->nonnull >> k) & 1) && sc_null_said(c, x) && call->callee)
              tcc_warning_c(warn_lifetime)("%i:'%s' %s %s, and is passed as argument %d of '%s', which is not '?'",
                                           line, c->it[x].name, (c->cur[x] & SC_N_SET) ? "may be" : "is",
                                           (c->it[x].kind & LTV_HANDLE) ? "invalid" : "null", k + 1,
                                           get_tok_str(call->callee, NULL));
          }
        }
        else if (sc_addr(c, src1, &off) && ((call->dropobj >> k) & 1))
        {
          /* regfree(&re): the object is released -- by its own deallocator? */
          int p = call->dropobj_dealloc ? call->dropobj_dealloc : yasc_dealloc_tok(call->callee);
          for (x = 0; x < c->ni; x++)
            if (!c->untracked[x] && (c->it[x].kind & LTV_OBJECT) && c->it[x].base <= off &&
                off < c->it[x].base + c->it[x].base_size)
            {
              if (c->report && !c->it[x].silent && c->it[x].dealloc && p && p != c->it[x].dealloc)
                tcc_warning_c(warn_lifetime)("%i:'%s' is released by %s, not %s", line, c->it[x].name,
                                             get_tok_str(c->it[x].dealloc, NULL), get_tok_str(p, NULL));
              sc_move(c, x, 1, line);
            }
            else if (!c->untracked[x] && !(c->it[x].kind & LTV_OBJECT) && c->it[x].base <= off &&
                     off < c->it[x].base + c->it[x].base_size && (c->cur[x] & SC_OWN))
              sc_move(c, x, 1, line); /* what an owned member of it holds goes with it */
        }
        else if (sc_addr(c, src1, &off) && (((call->vmem | call->dropmem) >> k) & 1))
          sc_self_arg(c, off, call, ((call->dropmem >> k) & 1) ? 3 : ((call->keep >> k) & 1) ? 2 : 1, line);
        else if (sc_addr(c, src1, &off) && ((call->keep >> k) & 1) && !((call->outown >> k) & 1))
        {
          /* read through a pointer that cannot write: a use */
          for (x = 0; x < c->ni; x++)
            if (!c->untracked[x] && c->it[x].base <= off && off < c->it[x].base + c->it[x].base_size &&
                (c->it[x].kind & LTV_OBJECT))
              sc_use(c, x, line);
        }
        else if (((call->outown >> k) & 1) && (sc_addr(c, src1, &off) || sc_ix_addr(c, src1) >= 0))
        {
          /* the local's address to an owned out-parameter: its items are
             written (at a variable index: the element's vitem) */
          int vx = sc_addr(c, src1, &off) ? -1 : sc_ix_addr(c, src1);
          int exact_item = 0;
          if (vx < 0)
            for (x = 0; x < c->ni; x++)
              if (!c->untracked[x] && c->it[x].off == off && c->it[x].off != c->it[x].base)
              {
                exact_item = 1;
                break;
              }
          c->lgen++;
          for (x = vx >= 0 ? vx : 0; x < (vx >= 0 ? vx + 1 : c->ni); x++)
            if (!c->untracked[x] &&
                (vx >= 0 || (exact_item ? c->it[x].off == off
                                        : (c->it[x].base <= off && off < c->it[x].base + c->it[x].base_size))))
            {
              if ((call->outown_out >> k) & 1)
                sc_leak(c, x, line, "when it is written through its address");
              else
                sc_use(c, x, line);
              c->cur[x] = SC_OWN | (((call->outown_maybe >> k) & 1) ? SC_N_NULL | SC_N_SET : SC_N_SET);
              if (c->kind[x] == SC_K_VIT)
                c->cur[x] |= SC_VIA;
              c->out_call[x] = -1;
              if (((call->outown_out >> k) & 1) && !call->ret_maybe)
              {
                c->cur[x] |= SC_NULL;
                c->out_call[x] = call_id;
              }
            }
        }
      }
    }
    else if (q->op == TCCIR_OP_RETURNVALUE && (x = sc_value(c, src1)) >= 0)
    {
      if (c->ret_owned)
        sc_move(c, x, 0, line);
      else
        sc_use(c, x, line);
    }
    else if (q->op == TCCIR_OP_STORE)
    {
      int to = sc_access(c, dest), from = sc_value(c, src1);
      if (to >= 0)
      {
        uint8_t nb = SC_N_SET;
        int pos = sc_temp(c, src1);
        sc_leak(c, to, line, "when it is assigned again");
        if (irop_is_immediate(src1) && !src1.is_lval)
        {
          int64_t v = irop_get_imm64_ex(ir, src1);
          int inval = (c->it[to].kind & LTV_HANDLE) ? v < 0 : v == 0;
          c->cur[to] = SC_NULL | (inval ? SC_N_NULL : SC_N_SET);
        }
        else
        {
          uint8_t own = SC_OWN;
          if (from >= 0 && from != to)
          {
            uint8_t fo = c->cur[from] & SC_OWNBITS;
            if (fo & (SC_OWN | SC_NULL))
              own = fo & (SC_OWN | SC_NULL);
            nb = c->cur[from] & (SC_N_NULL | SC_N_SET);
            sc_move(c, from, 0, line);
          }
          else if (pos >= 0 && c->tcid[pos] >= 0 && c->tcid[pos] < ir->lt_nb_calls && ir->lt_calls[c->tcid[pos]].ret_maybe)
            nb = SC_N_NULL | SC_N_SET;
          c->cur[to] = own | nb;
        }
        if (c->kind[to] == SC_K_VIT)
          c->cur[to] |= SC_VIA;
      }
      else if (from >= 0 && ve_ostore(ir, i))
        sc_move(c, from, 0, line); /* into an owned pointer in memory */
    }
    else if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && (x = sc_value(c, src1)) >= 0 && !irop_is_none(dest) &&
             irop_dest_defines_vreg(dest) && TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) != TCCIR_VREG_TYPE_TEMP)
    {
      /* into a variable: owned, it moves */
      int v = lt_var_by_vreg(ir, irop_get_vreg(dest));
      if (v >= 0 && (ir->lt_vars[v].kind & LTV_OWNED))
        sc_move(c, x, 0, line);
    }

    /* a pointer read from an item, dereferenced */
    for (int so = 0; so < 3; so++)
    {
      IROperand o = so == 0 ? src1 : so == 1 ? src2 : (q->op == TCCIR_OP_STORE ? dest : irop_make_none());
      int pos;
      if (irop_is_none(o) || !o.is_lval || irop_get_tag(o) != IROP_TAG_VREG || (pos = sc_temp(c, o)) < 0 ||
          (x = c->titem[pos]) < 0)
        continue;
      sc_use(c, x, line);
      if (c->report && !c->it[x].silent && sc_null_said(c, x) && !(c->it[x].kind & LTV_HANDLE))
        tcc_warning_c(warn_lifetime)("%i:'%s' %s null where it is dereferenced", line, c->it[x].name,
                                     (c->cur[x] & SC_N_SET) ? "may be" : "is");
    }

    /* temps: a frame address (at a variable index too), an item's value, a call's result */
    if (!irop_is_none(dest) && irop_dest_defines_vreg(dest) &&
        TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) == TCCIR_VREG_TYPE_TEMP)
    {
      int pos = TCCIR_DECODE_VREG_POSITION(irop_get_vreg(dest)), sp;
      if (pos < c->ntemps)
      {
        int32_t fa = SC_NOADDR, it = -1, cid = -1, ix = -1, isc = 0, xat = i, dl = 0;
        if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA) && sc_addr(c, src1, &off))
          fa = off;
        else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && sc_addr(c, src1, &off) &&
                 irop_get_tag(src2) == IROP_TAG_IMM32)
          fa = off + (q->op == TCCIR_OP_ADD ? 1 : -1) * (int32_t)irop_get_imm64_ex(ir, src2);
        else if (q->op == TCCIR_OP_ADD && c->nvit && sc_addr(c, src1, &off) &&
                 (ix = ix_scaled_d(ir, bb->start_idx, i, src2, &isc, &dl)) >= 0)
          fa = off;
        else if ((q->op == TCCIR_OP_ASSIGN ||
                  ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && irop_get_tag(src2) == IROP_TAG_IMM32)) &&
                 !src1.is_lval && (sp = sc_temp(c, src1)) >= 0 && c->tfa[sp] != SC_NOADDR && c->tix[sp] >= 0)
        {
          int32_t d = q->op == TCCIR_OP_ASSIGN ? 0 : (int32_t)irop_get_imm64_ex(ir, src2);
          fa = c->tfa[sp] + (q->op == TCCIR_OP_SUB ? -d : d);
          ix = c->tix[sp], isc = c->tisc[sp], xat = c->txat[sp], dl = c->tdelta[sp];
        }
        if (fa == SC_NOADDR)
          ix = -1;
        if (q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ASSIGN)
          it = (sp = sc_temp(c, src1)) >= 0 && !src1.is_lval ? c->titem[sp] : sc_access(c, src1);
        if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2)
          cid = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
        c->tfa[pos] = fa, c->titem[pos] = it, c->tcid[pos] = cid;
        c->tix[pos] = ix, c->tisc[pos] = isc, c->txat[pos] = xat, c->tdelta[pos] = dl;
        c->tgen[pos] = c->gen;
      }
    }
    /* an index variable written */
    else if (c->nvit && !irop_is_none(dest) && irop_dest_defines_vreg(dest))
      sc_index_written(c, irop_get_vreg(dest), i);
  }

  /* a scope that ends right after this block: checked before paths join */
  if (bb->end_idx < c->n)
    for (int x = 0; x < c->ni; x++)
      if (c->end[x] == bb->end_idx)
      {
        sc_leak_point(c, ir->compact_instructions[bb->end_idx].line_num, "at the end of its scope", bb->end_idx, 1);
        break;
      }
  for (int s = 0; s <= bb->num_succs; s++)
    memcpy(out + s * c->ni, c->cur, c->ni);

  /* `if (b.buf)`, `if (fds[0] < 0)`, `if (pipe(fds) < 0)`: what each edge holds */
  int target = (lq->op == TCCIR_OP_JUMP || lq->op == TCCIR_OP_JUMPIF) ? (int)tcc_ir_op_dest_imm(ir, lq) : -1;
  if (lq->op == TCCIR_OP_JUMPIF && last > bb->start_idx)
  {
    IRQuadCompact *tq = &ir->compact_instructions[last - 1];
    int cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, lq));
    IROperand a1 = tq->op == TCCIR_OP_TEST_ZERO || tq->op == TCCIR_OP_CMP ? tcc_ir_op_get_src1(ir, tq) : irop_make_none();
    int64_t k0 = tq->op == TCCIR_OP_CMP && irop_is_immediate(tcc_ir_op_get_src2(ir, tq))
                     ? irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, tq))
                     : (tq->op == TCCIR_OP_TEST_ZERO ? 0 : 1 << 30);
    int x, ap;
    c->at = last - 1;
    x = irop_is_none(a1) ? -1 : sc_value(c, a1), ap = irop_is_none(a1) ? -1 : sc_temp(c, a1);
    int taken_block = target >= 0 && target < c->n ? c->cfg->instr_to_block[target] : -1;
    for (int s = 0; s <= bb->num_succs; s++)
    {
      int taken = s < bb->num_succs ? bb->succs[s] == taken_block : target >= c->n;
      int inv = -1; /* the edge holds null / an invalid handle (1), a value (0) */
      if (x >= 0 && !(c->it[x].kind & LTV_HANDLE) && k0 == 0 && (cond == TOK_EQ || cond == TOK_NE))
        inv = (taken == (cond == TOK_EQ));
      else if (x >= 0 && (c->it[x].kind & LTV_HANDLE))
      {
        int t_inv = (k0 == 0 && cond == TOK_LT) || (k0 == -1 && (cond == TOK_EQ || cond == TOK_LE)) ? 1
                    : (k0 == 0 && cond == TOK_GE) || (k0 == -1 && (cond == TOK_NE || cond == TOK_GT)) ? 0
                                                                                                    : -1;
        if (t_inv >= 0)
          inv = taken ? t_inv : !t_inv;
      }
      if (inv >= 0)
      {
        uint8_t *st = &out[s * c->ni + x];
        uint8_t own = *st & SC_OWNBITS, fl = *st & (SC_VIA | SC_VAGUE);
        if (inv)
          *st = ((own & SC_OWN) ? (own & ~SC_OWN) | SC_NULL : own) | SC_N_NULL | fl;
        else
          *st = ((own & SC_NULL) && own != SC_NULL ? own & ~SC_NULL : own) | SC_N_SET | fl;
      }
      /* an out-parameter's status: 0 / >= 0 success */
      int fail = -1;
      if (k0 == 0 && (cond == TOK_NE || cond == TOK_LT))
        fail = taken;
      else if (k0 == 0 && (cond == TOK_EQ || cond == TOK_GE))
        fail = !taken;
      if (ap >= 0 && c->tcid[ap] >= 0 && fail >= 0)
        for (int y = 0; y < c->ni; y++)
          if (c->out_call[y] == c->tcid[ap])
          {
            uint8_t *st = &out[s * c->ni + y];
            if (*st & (SC_OWN | SC_NULL))
              *st = (*st & ~SC_OWNBITS) | (fail ? SC_NULL : SC_OWN);
          }
    }
  }
  /* entering and leaving the loops over an index */
  if (c->npair)
    for (int s = 0; s < bb->num_succs; s++)
      sc_loop_edge(c, b, bb->succs[s], out + s * c->ni);

  /* leaving the scope of an item by jumping past its end (break, goto) */
  if (lq->op == TCCIR_OP_JUMP || lq->op == TCCIR_OP_JUMPIF)
  {
    for (int s = 0; s < bb->num_succs; s++)
    {
      int t = c->cfg->blocks[bb->succs[s]].start_idx;
      if (t <= bb->end_idx)
        continue;
      uint8_t *save = c->cur;
      c->cur = out + s * c->ni;
      for (int x = 0; x < c->ni; x++)
      {
        int ex = c->end[x];
        if (ex > last && ex < t)
        {
          int seen = 0;
          for (int y = 0; y < x; y++)
            if (c->end[y] == ex)
              seen = 1;
          if (!seen)
            sc_leak_point(c, lq->line_num, "at the end of its scope", ex, 1);
        }
      }
      c->cur = save;
    }
  }
  /* leaving the function */
  if (lq->op == TCCIR_OP_RETURNVALUE || lq->op == TCCIR_OP_RETURNVOID ||
      ((lq->op == TCCIR_OP_JUMP || lq->op == TCCIR_OP_JUMPIF) && target >= c->n) ||
      (bb->end_idx == c->n && bb->num_succs == 0))
  {
    uint8_t *save = c->cur;
    c->cur = out + bb->num_succs * c->ni;
    if (c->npair)
      sc_loop_edge(c, b, -1, c->cur);
    if (lq->op == TCCIR_OP_RETURNVALUE || lq->op == TCCIR_OP_RETURNVOID)
      sc_leak_point(c, lq->line_num, "at return", -2, 0);
    else
      sc_leak_point(c, ir->lt_end_line ? ir->lt_end_line : lq->line_num, "at the end of its scope", -2, 0);
    c->cur = save;
  }
}

/* A loop's variable bound v as a vreg holding the same value in every loop
   over it: a parameter never written, or a local written once with a copy
   of one (`int m = n;`); 0 when it may change. */
static int32_t sc_bound_root(TCCIRState *ir, int n, int32_t v)
{
  for (int depth = 0; depth < 4; depth++)
  {
    int nd = 0, di = -1;
    IRQuadCompact *q;
    IROperand s;
    if (lt_vreg_addrtaken(ir, v))
      return 0;
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *qi = &ir->compact_instructions[i];
      IROperand d = irop_config[qi->op].has_dest ? tcc_ir_op_get_dest(ir, qi) : irop_make_none();
      if (!irop_is_none(d) && irop_dest_defines_vreg(d) && irop_get_vreg(d) == v)
        nd++, di = i;
    }
    if (TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_PARAM)
      return nd ? 0 : v;
    if (TCCIR_DECODE_VREG_TYPE(v) != TCCIR_VREG_TYPE_VAR || nd != 1)
      return 0;
    q = &ir->compact_instructions[di];
    if (q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD)
      return 0;
    s = tcc_ir_op_get_src1(ir, q);
    if (irop_is_none(s) || !irop_is_vreg_value(s) || lt_is_addr(s) || (v = irop_get_vreg(s)) < 0 ||
        (TCCIR_DECODE_VREG_TYPE(v) != TCCIR_VREG_TYPE_VAR && TCCIR_DECODE_VREG_TYPE(v) != TCCIR_VREG_TYPE_PARAM))
      return 0;
  }
  return 0;
}

/* The loops summarised for vitem v (see above): a pair each, at most
   SC_MAX_PAIR.  touch: (instruction, local's base, vitem or -1) for every
   access to a followed local. */
static void sc_find_loops(ScCtx *c, int v, const int32_t *touch, int ntouch)
{
  TCCIRState *ir = c->ir;
  IRCFG *cfg = c->cfg;
  int nb = cfg->num_blocks, n = c->n;
  int32_t iv = c->vivr[v];
  int *work = NULL;
  for (int s = 0; s < n && c->npair < SC_MAX_PAIR; s++)
  {
    IRQuadCompact *q = &ir->compact_instructions[s];
    if (q->op != TCCIR_OP_ADD && q->op != TCCIR_OP_SUB)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q), s1 = tcc_ir_op_get_src1(ir, q), s2 = tcc_ir_op_get_src2(ir, q);
    if (irop_is_none(d) || !irop_dest_defines_vreg(d) || irop_get_vreg(d) != iv || !irop_is_immediate(s2) ||
        s2.is_lval)
      continue;
    int64_t step = irop_get_imm64_ex(ir, s2);
    if (q->op == TCCIR_OP_SUB)
      step = -step;
    int sb = cfg->instr_to_block[s];
    if (!step || step != (int32_t)step ||
        ix_var(ir, cfg->blocks[sb].start_idx, s, s1) != iv)
      continue;
    /* the trip's end: the block jumping back to the header */
    IRQuadCompact *lq = &ir->compact_instructions[cfg->blocks[sb].end_idx - 1];
    if (lq->op != TCCIR_OP_JUMP)
      continue;
    int target = (int)tcc_ir_op_dest_imm(ir, lq);
    if (target < 0 || target > s || target >= n)
      continue;
    int hb = cfg->instr_to_block[target];
    if (cfg->blocks[hb].start_idx != target || ++c->ncand > SC_MAX_CAND)
      continue;
    /* the loop: the blocks reaching the back edge without the header */
    uint8_t *blk = tcc_mallocz(nb + 1);
    int nw = 0, ok = 1;
    if (!work)
      work = tcc_malloc((nb + 1) * sizeof(int));
    blk[hb] = 1;
    if (!blk[sb])
      blk[sb] = 1, work[nw++] = sb;
    while (nw)
    {
      IRBasicBlock *bb = &cfg->blocks[work[--nw]];
      for (int p = 0; p < bb->num_preds; p++)
        if (!blk[bb->preds[p]])
          blk[bb->preds[p]] = 1, work[nw++] = bb->preds[p];
    }
    /* every trip ends with the step: the header's only predecessor in the loop */
    for (int p = 0; p < cfg->blocks[hb].num_preds; p++)
      if (blk[cfg->blocks[hb].preds[p]] && cfg->blocks[hb].preds[p] != sb)
        ok = 0;
    /* i written nowhere else in the loop; the array reached only at i; its
       scope does not end inside */
    for (int b = 0; b < nb && ok; b++)
      if (blk[b])
        for (int i = cfg->blocks[b].start_idx; i < cfg->blocks[b].end_idx && ok; i++)
        {
          IRQuadCompact *qi = &ir->compact_instructions[i];
          if (i != s && irop_config[qi->op].has_dest)
          {
            IROperand di = tcc_ir_op_get_dest(ir, qi);
            if (!irop_is_none(di) && irop_dest_defines_vreg(di) && irop_get_vreg(di) == iv)
              ok = 0;
          }
          if (c->end[v] == i)
            ok = 0;
        }
    for (int t = 0; t < ntouch && ok; t++)
      if (blk[cfg->instr_to_block[touch[3 * t]]] && touch[3 * t + 1] == c->it[v].base &&
          (touch[3 * t + 2] < 0 || c->vivr[touch[3 * t + 2]] != iv || c->vdelta[touch[3 * t + 2]] != c->vdelta[v] ||
           (cfg->instr_to_block[touch[3 * t]] == sb && touch[3 * t] > s)))
        ok = 0;
    if (!ok)
    {
      tcc_free(blk);
      continue;
    }
    ScPair *pr = &c->pair[c->npair++];
    memset(pr, 0, sizeof *pr);
    pr->vit = v;
    pr->hb = hb;
    pr->step = s;
    pr->blk = blk;
    /* exact: `for (i = C0; i < N; i++)` (or counting down), left only by its
       test, every element visited inside the array */
    IRBasicBlock *h = &cfg->blocks[hb];
    IRQuadCompact *q1 = &ir->compact_instructions[h->end_idx - 1];
    int t2 = q1->op == TCCIR_OP_JUMPIF ? (int)tcc_ir_op_dest_imm(ir, q1) : -1;
    /* the test's way out: a block, or the function's end (-1) */
    int e = -2, in = -1;
    if (h->num_succs == 2 && blk[h->succs[0]] != blk[h->succs[1]])
      e = blk[h->succs[0]] ? h->succs[1] : h->succs[0], in = blk[h->succs[0]] ? h->succs[0] : h->succs[1];
    else if (h->num_succs == 1 && t2 >= n && blk[h->succs[0]])
      e = -1, in = h->succs[0];
    if ((step == 1 || step == -1) && h->end_idx - h->start_idx == 2 && e != -2 && h->num_preds == 2)
    {
      IRQuadCompact *q0 = &ir->compact_instructions[h->start_idx];
      IROperand a = q0->op == TCCIR_OP_CMP ? tcc_ir_op_get_src1(ir, q0) : irop_make_none();
      IROperand nk = q0->op == TCCIR_OP_CMP ? tcc_ir_op_get_src2(ir, q0) : irop_make_none();
      int pre = h->preds[0] == sb ? h->preds[1] : h->preds[0];
      int32_t bv = -1;
      if (q1->op != TCCIR_OP_JUMPIF || irop_is_none(a) || !irop_is_vreg_value(a) || irop_get_vreg(a) != iv ||
          irop_is_none(nk) || blk[pre])
        continue;
      if (!irop_is_immediate(nk) || nk.is_lval)
      {
        /* a variable bound: a local or parameter the loop does not write */
        bv = ix_var(ir, h->start_idx, h->start_idx, nk);
        if (bv < 0 || bv == iv || step != 1)
          continue;
        for (int b = 0; b < nb && ok; b++)
          if (blk[b])
            for (int i = cfg->blocks[b].start_idx; i < cfg->blocks[b].end_idx && ok; i++)
            {
              IRQuadCompact *qi = &ir->compact_instructions[i];
              IROperand di = irop_config[qi->op].has_dest ? tcc_ir_op_get_dest(ir, qi) : irop_make_none();
              if (!irop_is_none(di) && irop_dest_defines_vreg(di) && irop_get_vreg(di) == bv)
                ok = 0;
            }
        if (!ok)
          continue;
      }
      int64_t nv = bv < 0 ? irop_get_imm64_ex(ir, nk) : 0, c0, lo, hi;
      int cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, q1));
      int taken = t2 >= n ? -1 : t2 >= 0 ? cfg->instr_to_block[t2] : -3;
      /* the condition that stays in the loop */
      if (taken == e)
        cond = cond == TOK_GE ? TOK_LT : cond == TOK_UGE ? TOK_ULT : cond == TOK_GT ? TOK_LE : cond == TOK_UGT ? TOK_ULE
             : cond == TOK_LT ? TOK_GE : cond == TOK_LE ? TOK_GT : 0;
      else if (taken != in)
        continue;
      /* left only by the header's test */
      for (int b = 0; b < nb && ok; b++)
      {
        IRBasicBlock *bb = &cfg->blocks[b];
        IRQuadCompact *bq;
        if (!blk[b])
          continue;
        bq = &ir->compact_instructions[bb->end_idx - 1];
        if (!bb->num_succs || bq->op == TCCIR_OP_RETURNVALUE || bq->op == TCCIR_OP_RETURNVOID ||
            ((bq->op == TCCIR_OP_JUMP || bq->op == TCCIR_OP_JUMPIF) && tcc_ir_op_dest_imm(ir, bq) >= n && b != hb))
          ok = 0;
        for (int k = 0; k < bb->num_succs; k++)
          if (!blk[bb->succs[k]] && !(b == hb && bb->succs[k] == e))
            ok = 0;
      }
      /* the start: a constant stored to i last before the loop */
      int i;
      for (i = cfg->blocks[pre].end_idx - 1; i >= cfg->blocks[pre].start_idx; i--)
      {
        IRQuadCompact *qi = &ir->compact_instructions[i];
        IROperand di = irop_config[qi->op].has_dest ? tcc_ir_op_get_dest(ir, qi) : irop_make_none();
        if (!irop_is_none(di) && irop_dest_defines_vreg(di) && irop_get_vreg(di) == iv)
          break;
      }
      if (!ok || i < cfg->blocks[pre].start_idx || ir->compact_instructions[i].op != TCCIR_OP_ASSIGN)
        continue;
      IROperand iv0 = tcc_ir_op_get_src1(ir, &ir->compact_instructions[i]);
      if (!irop_is_immediate(iv0) || iv0.is_lval)
        continue;
      c0 = irop_get_imm64_ex(ir, iv0);
      if (bv >= 0)
      {
        /* `for (i = C0; i < n; i++)`: the elements C0.. below n, n not known */
        if (cond != TOK_LT && cond != TOK_ULT && cond != TOK_LE && cond != TOK_ULE)
          continue;
        lo = c0 + c->vdelta[v], hi = c->it[c->cls[v]].nelem - 1;
        if (lo < 0 || lo > hi)
          continue;
        pr->exact = 2, pr->lo = (int)lo, pr->hi = (int)hi, pr->exit_b = e, pr->bcond = cond;
        pr->broot = sc_bound_root(ir, n, bv);
        continue;
      }
      if (step == 1 && (cond == TOK_LT || cond == TOK_ULT || cond == TOK_LE || cond == TOK_ULE))
        lo = c0, hi = cond == TOK_LT || cond == TOK_ULT ? nv - 1 : nv;
      else if (step == -1 && (cond == TOK_GE || cond == TOK_GT))
        hi = c0, lo = cond == TOK_GE ? nv : nv + 1;
      else
        continue;
      /* `a[i + d]` visits lo + d .. hi + d */
      lo += c->vdelta[v], hi += c->vdelta[v];
      if (lo < 0 || lo > hi || hi >= c->it[c->cls[v]].nelem)
        continue;
      pr->exact = 1, pr->lo = (int)lo, pr->hi = (int)hi, pr->exit_b = e;
    }

  }
  tcc_free(work);
}

/* the vitem of class element e0 at index variable ix plus dl, made when
   missing (room left, ix named); -1 none */
static int sc_make_vitem(ScCtx *c, int nslot, int e0, int32_t ix, int dl)
{
  int w = -1, in;
  for (int x = nslot; x < nslot + c->nvit; x++)
    if (c->cls[x] == e0 && c->vivr[x] == ix && c->vdelta[x] == dl)
      w = x;
  if (w < 0 && (in = ix_name(c->ir, ix)) && c->nvit < SC_MAX_VIT)
  {
    IRLtSlot *s = &c->it[w = nslot + c->nvit++];
    char dn[16] = "";
    *s = c->it[e0];
    if (dl)
      snprintf(dn, sizeof dn, " %c %d", dl < 0 ? '-' : '+', dl < 0 ? -dl : dl);
    snprintf(s->name, sizeof s->name, "%.*s[%s%s]%s", (int)c->it[e0].pre, c->it[e0].name, get_tok_str(in, NULL), dn,
             c->it[e0].name + c->it[e0].suf);
    s->idx = -1;
    c->cls[w] = e0;
    c->vivr[w] = ix;
    c->vdelta[w] = dl;
    c->kind[w] = SC_K_VIT;
  }
  return w;
}

/* item x of a local stops being followed because an element is reached at an
   index the check cannot follow (`a[i * 2]`, `&a[i]` handed on): said once
   per local, at the instruction that did it */
static void sc_escape_said(ScCtx *c, int x, int line)
{
  char name[40];
  int n = 0;
  for (int y = 0; y < c->nslot; y++)
    if (c->it[y].base == c->it[x].base && c->untracked[y])
      return; /* said for this local already */
  if (c->it[x].silent)
    return;
  while (c->it[x].name[n] && c->it[x].name[n] != '[' && c->it[x].name[n] != '.' && n < (int)sizeof name - 1)
    name[n] = c->it[x].name[n], n++;
  name[n] = 0;
  tcc_state->diag_noabort++;
  tcc_warning_c(warn_lifetime)("%i:'%s' is reached in a way the lifetime check does not follow: what it owns is not "
                               "checked",
                               line, name);
  tcc_state->diag_noabort--;
}

void tcc_ir_slot_check(TCCIRState *ir, Sym *func)
{
  ScCtx c;
  int n = ir->next_instruction_index, nb, nslot = ir->lt_nb_slots;
  if (!n || !nslot)
    return;
  memset(&c, 0, sizeof c);
  c.ir = ir;
  c.n = n;
  c.nslot = nslot;
  c.ntemps = ir->next_temporary_variable;
  c.cfg = tcc_ir_cfg_build(ir);
  if (!c.cfg)
    return;
  tcc_ir_cfg_compute_rpo(c.cfg);
  nb = c.cfg->num_blocks;
  /* the items, the vitems (SC_MAX_VIT) and the loops' results (SC_MAX_PAIR) */
  int cap = nslot + SC_MAX_VIT + 2 * SC_MAX_PAIR + 1;
  c.it = tcc_malloc(cap * sizeof(IRLtSlot));
  memcpy(c.it, ir->lt_slots, nslot * sizeof(IRLtSlot));
  c.untracked = tcc_mallocz(cap);
  c.kind = tcc_mallocz(cap);
  c.cls = tcc_malloc(cap * sizeof(int));
  c.vivr = tcc_malloc(cap * sizeof(int32_t));
  c.vdelta = tcc_mallocz(cap * sizeof(int32_t));
  c.multi = tcc_mallocz(nslot + 1);
  c.ldone = tcc_mallocz((nslot + 1) * sizeof(uint32_t));
  memset(c.vivr, 0xff, cap * sizeof(int32_t));
  /* each element's class: its array's element 0 */
  for (int x = 0; x < cap; x++)
    c.cls[x] = -1;
  for (int x = 0; x < nslot; x++)
    if (c.it[x].esize > 0)
      for (int y = 0; y < nslot; y++)
        if (c.it[y].esize == c.it[x].esize && c.it[y].idx == 0 && c.it[y].base == c.it[x].base &&
            c.it[y].off == c.it[x].off - c.it[x].idx * c.it[x].esize)
        {
          c.cls[x] = y;
          break;
        }
  /* a local's address that goes anywhere but an owned out-parameter, or an
     element at an index that is not a variable: its items are not followed.
     touch: what each instruction reaches of a followed local, for the loops */
  int32_t *touch = NULL;
  int ntouch = 0, tcap = 0;
  {
    int32_t *pfa = tcc_malloc((c.ntemps + 1) * 5 * sizeof(int32_t));
    int32_t *pix = pfa + (c.ntemps + 1), *pisc = pix + (c.ntemps + 1), *pxat = pisc + (c.ntemps + 1);
    int32_t *pdl = pxat + (c.ntemps + 1);
    uint8_t *pndef = tcc_mallocz(c.ntemps + 1);
    for (int t = 0; t <= c.ntemps; t++)
      pfa[t] = SC_NOADDR, pix[t] = -1;
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      IROperand d = irop_config[q->op].has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      int32_t dv = irop_is_none(d) || !irop_dest_defines_vreg(d) ? -1 : irop_get_vreg(d);
      int dp = dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(dv) : -1;
      if (dp >= 0 && dp < c.ntemps && pndef[dp] < 2)
        pndef[dp]++;
    }
#define SC_ESCAPE(a, say)                                                                                                \
  do                                                                                                                     \
  {                                                                                                                      \
    for (int x_ = 0; x_ < nslot; x_++)                                                                                   \
      if (c.it[x_].base <= (a) && (a) < c.it[x_].base + c.it[x_].base_size)                                              \
      {                                                                                                                  \
        if ((say) && !c.untracked[x_])                                                                                   \
          sc_escape_said(&c, x_, q->line_num);                                                                           \
        c.untracked[x_] = 1;                                                                                             \
      }                                                                                                                  \
  } while (0)
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *cfg = &irop_config[q->op];
      IROperand ops[3] = {cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none(),
                          cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none(),
                          cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none()};
      int32_t dv = irop_is_none(ops[0]) || !irop_dest_defines_vreg(ops[0]) ? -1 : irop_get_vreg(ops[0]);
      int dpos = dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(dv) : -1;
      int bs = c.cfg->blocks[c.cfg->instr_to_block[i]].start_idx;
      int32_t a = SC_NOADDR;
      int is_addr_src = 0, sp = -1;
      if (dpos >= c.ntemps)
        dpos = -1;
      /* src1's address value */
      if (!irop_is_none(ops[1]) && !ops[1].is_lval)
      {
        int32_t sv = irop_get_vreg(ops[1]);
        if (lt_is_addr(ops[1]) && sv < 0)
          a = (int32_t)irop_get_imm64_ex(ir, ops[1]), is_addr_src = 1;
        else if (sv >= 0 && TCCIR_DECODE_VREG_TYPE(sv) == TCCIR_VREG_TYPE_TEMP &&
                 TCCIR_DECODE_VREG_POSITION(sv) < c.ntemps && pfa[TCCIR_DECODE_VREG_POSITION(sv)] != SC_NOADDR)
          sp = TCCIR_DECODE_VREG_POSITION(sv), a = pfa[sp], is_addr_src = 1;
      }
      if (!is_addr_src && c.npv && !irop_is_none(ops[1]) && (a = sc_ptrvar(&c, ops[1])) != SC_NOADDR)
        is_addr_src = 1;
      /* what the instruction reads or writes of a followed local */
      for (int k = 0; k < 3; k++)
      {
        IROperand o = ops[k];
        int32_t fo, ov, w = -1, base = SC_NOADDR;
        int tp;
        if (irop_is_none(o) || !o.is_lval || (k == 0 && dv >= 0))
          continue;
        ov = irop_get_vreg(o);
        if (irop_get_tag(o) == IROP_TAG_STACKOFF && irop_is_local(o) && ov < 0)
          fo = (int32_t)irop_get_imm64_ex(ir, o);
        else if (irop_get_tag(o) == IROP_TAG_VREG && ov >= 0 && TCCIR_DECODE_VREG_TYPE(ov) == TCCIR_VREG_TYPE_TEMP &&
                 (tp = TCCIR_DECODE_VREG_POSITION(ov)) < c.ntemps && pfa[tp] != SC_NOADDR)
        {
          fo = pfa[tp];
          if (pix[tp] >= 0)
          {
            /* an element at a variable index (plus a constant): its class's
               vitem -- an element at fo, its index added to the constant */
            int e0 = -1, hit = 0, dl = pdl[tp];
            for (int x = 0; x < nslot && e0 < 0; x++)
              if (c.it[x].esize == pisc[tp] && c.it[x].off == fo && c.cls[x] >= 0)
                e0 = c.cls[x], dl += c.it[x].idx;
            if (ix_written(ir, pxat[tp] + 1, i, pix[tp]))
              hit = 1;
            else if (e0 >= 0)
            {
              if ((w = sc_make_vitem(&c, nslot, e0, pix[tp], dl)) < 0)
                hit = 1;
            }
            else
            {
              /* no class there: an owned item it may reach is not followed */
              for (int x = 0; x < nslot; x++)
                if (c.it[x].base <= fo && fo < c.it[x].base + c.it[x].base_size &&
                    (irop_get_btype(o) == IROP_BTYPE_STRUCT || (c.it[x].off - fo) % pisc[tp] == 0))
                  hit = 1;
              if (!hit)
                continue;
            }
            if (hit)
            {
              SC_ESCAPE(fo, 1);
              continue;
            }
          }
        }
        else
          continue;
        for (int x = 0; x < nslot; x++)
          if (c.it[x].base <= fo && fo < c.it[x].base + c.it[x].base_size)
            base = c.it[x].base;
        if (base == SC_NOADDR)
          continue;
        if (ntouch >= SC_MAX_TOUCH)
          continue;
        if (ntouch >= tcap)
        {
          tcap = tcap ? 2 * tcap : 64;
          touch = tcc_realloc(touch, tcap * 3 * sizeof(int32_t));
        }
        touch[3 * ntouch] = i, touch[3 * ntouch + 1] = base, touch[3 * ntouch + 2] = w;
        ntouch++;
      }
      if (dpos >= 0)
        pix[dpos] = -1;
      if (is_addr_src)
      {
        int escape = 1, ixsrc = sp >= 0 && pix[sp] >= 0, say = 0;
        if (dpos >= 0 && (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA))
        {
          if (pndef[dpos] > 1)
            say = 1; /* multi-def join (e.g. `c ? &x : &y`): escape every arm's address */
          else
          {
            pfa[dpos] = a, escape = 0;
            if (ixsrc)
              pix[dpos] = pix[sp], pisc[dpos] = pisc[sp], pxat[dpos] = pxat[sp], pdl[dpos] = pdl[sp];
          }
        }
        else if (dpos >= 0 && (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB))
        {
          int32_t iv;
          int sc, dl;
          if (irop_get_tag(ops[2]) == IROP_TAG_IMM32)
          {
            pfa[dpos] = a + (q->op == TCCIR_OP_ADD ? 1 : -1) * (int32_t)irop_get_imm64_ex(ir, ops[2]), escape = 0;
            if (ixsrc)
              pix[dpos] = pix[sp], pisc[dpos] = pisc[sp], pxat[dpos] = pxat[sp], pdl[dpos] = pdl[sp];
          }
          else if (!ixsrc && q->op == TCCIR_OP_ADD && (iv = ix_scaled_d(ir, bs, i, ops[2], &sc, &dl)) >= 0)
            pfa[dpos] = a, pix[dpos] = iv, pisc[dpos] = sc, pxat[dpos] = i, pdl[dpos] = dl, escape = 0;
          else
            say = 1; /* an index that is not a variable: escape (not followed), said */
        }
        else if ((q->op == TCCIR_OP_FUNCPARAMVAL ||
                  ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_STORE) && ir->lt_nb_iself)) && !ixsrc)
        {
          if (q->op != TCCIR_OP_FUNCPARAMVAL)
          {
            /* bound to an inlined method's self: as the call's argument */
            int itok;
            escape = !lt_iself_of(ir, irop_get_vreg(tcc_ir_op_get_dest(ir, q)), &itok);
          }
          else
          {
            int64_t enc = irop_get_imm64_ex(ir, ops[2]);
            int cid = TCCIR_DECODE_CALL_ID(enc), kk = TCCIR_DECODE_PARAM_IDX(enc);
            IRLtCall *call = cid >= 0 && cid < ir->lt_nb_calls ? &ir->lt_calls[cid] : NULL;
            say = call && (kk - call->implicit) >= 0 && kk - call->implicit < 32 && ((call->bself >> (kk - call->implicit)) & 1);
            escape = say || !(call && call->known && (kk -= call->implicit) >= 0 && kk < 32 &&
                       (((call->outown | call->dropobj | call->keep | call->vmem | call->dropmem) >> kk) & 1));
          }
          if (!escape && ntouch < SC_MAX_TOUCH)
          {
            /* the local reached through its address */
            int32_t base = SC_NOADDR;
            for (int x = 0; x < nslot; x++)
              if (c.it[x].base <= a && a < c.it[x].base + c.it[x].base_size)
                base = c.it[x].base;
            if (base != SC_NOADDR)
            {
              if (ntouch >= tcap)
              {
                tcap = tcap ? 2 * tcap : 64;
                touch = tcc_realloc(touch, tcap * 3 * sizeof(int32_t));
              }
              touch[3 * ntouch] = i, touch[3 * ntouch + 1] = base, touch[3 * ntouch + 2] = -1;
              ntouch++;
            }
          }
        }
        /* `fill(&a[i].p)`: an element's owned member at a variable index to a
           parameter that may replace it -- the call writes a[i]'s vitem */
        if (escape && ixsrc && q->op == TCCIR_OP_FUNCPARAMVAL && !ix_written(ir, pxat[sp] + 1, i, pix[sp]))
        {
          int64_t enc = irop_get_imm64_ex(ir, ops[2]);
          int cid = TCCIR_DECODE_CALL_ID(enc), kk = TCCIR_DECODE_PARAM_IDX(enc), e0 = -1, dl = pdl[sp], w = -1;
          IRLtCall *call = cid >= 0 && cid < ir->lt_nb_calls ? &ir->lt_calls[cid] : NULL;
          if (call && call->known && (kk -= call->implicit) >= 0 && kk < 32 && ((call->outown >> kk) & 1))
          {
            for (int x = 0; x < nslot && e0 < 0; x++)
              if (c.it[x].esize == pisc[sp] && c.it[x].off == a && c.cls[x] >= 0)
                e0 = c.cls[x], dl += c.it[x].idx;
            if (e0 >= 0 && (w = sc_make_vitem(&c, nslot, e0, pix[sp], dl)) >= 0)
            {
              escape = 0;
              if (ntouch < SC_MAX_TOUCH)
              {
                if (ntouch >= tcap)
                {
                  tcap = tcap ? 2 * tcap : 64;
                  touch = tcc_realloc(touch, tcap * 3 * sizeof(int32_t));
                }
                touch[3 * ntouch] = i, touch[3 * ntouch + 1] = c.it[e0].base, touch[3 * ntouch + 2] = w;
                ntouch++;
              }
            }
          }
        }
        /* the address going anywhere is said, but for the whole local's to a
           call (a method's self) */
        if (escape && (ixsrc || q->op != TCCIR_OP_FUNCPARAMVAL))
          say = 1;
        if (escape && !ixsrc && dv >= 0 && dpos < 0 &&
            (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LEA || q->op == TCCIR_OP_STORE))
        {
          int f = sc_ptr_followed(&c, dv, a);
          if (f == 1 && c.npv < SC_MAX_PV)
            c.pv[2 * c.npv] = dv, c.pv[2 * c.npv++ + 1] = a, escape = 0;
          say = f != 0;
        }
        if (escape)
          SC_ESCAPE(a, say);
      }
    }
#undef SC_ESCAPE
    tcc_free(pfa);
    tcc_free(pndef);
  }
  /* a vitem of a local not followed is not either; a class indexed by two
     variables never says a[i] leaks */
  for (int x = nslot; x < nslot + c.nvit; x++)
  {
    if (c.untracked[c.cls[x]])
      c.untracked[x] = 1;
    for (int y = nslot; y < x; y++)
      if (c.cls[y] == c.cls[x])
        c.multi[c.cls[x]] = 1;
  }
  for (int x = nslot; x < nslot + c.nvit; x++)
    if (c.multi[c.cls[x]])
    {
      sc_find_guards(&c);
      break;
    }
  /* each item's scope end: its local's frame object */
  c.ni = nslot + c.nvit;
  c.end = tcc_malloc(cap * sizeof(int));
  for (int x = 0; x < c.ni; x++)
  {
    c.end[x] = -1;
    for (int k = 0; k < ir->frame_obj_count; k++)
    {
      int32_t *o = &ir->frame_objs[FRAME_OBJ_WORDS * k];
      if (o[0] <= c.it[x].base && c.it[x].base < o[0] + (o[2] > 0 ? o[2] : 1))
      {
        int e = o[3] >> 4;
        c.end[x] = e && e < (1 << 26) ? e - 1 : -1;
        break;
      }
    }
  }
  /* the loops over each index; their results get a state entry each */
  if (c.nvit && ntouch < SC_MAX_TOUCH)
  {
    c.pair = tcc_mallocz(SC_MAX_PAIR * sizeof(ScPair));
    for (int x = nslot; x < nslot + c.nvit; x++)
      if (!c.untracked[x])
        sc_find_loops(&c, x, touch, ntouch);
    for (int p = 0; p < c.npair; p++)
    {
      int r = c.pair[p].res = c.ni++;
      memset(&c.it[r], 0, sizeof c.it[r]);
      c.kind[r] = SC_K_RES;
      c.cls[r] = c.cls[c.pair[p].vit];
      c.end[r] = c.end[c.pair[p].vit];
    }
    /* the ranges of the loops with a variable bound: one entry per class,
       first element, bound and test; a bound that may change has its own */
    for (int p = 0; p < c.npair; p++)
    {
      ScPair *pr = &c.pair[p];
      int q;
      if (pr->exact != 2)
        continue;
      for (q = 0; q < p; q++)
      {
        ScPair *o = &c.pair[q];
        if (o->exact == 2 && pr->broot && o->broot == pr->broot && c.cls[o->vit] == c.cls[pr->vit] &&
            o->lo == pr->lo && o->bcond == pr->bcond)
          break;
      }
      if (q < p)
        pr->rng = c.pair[q].rng;
      else
      {
        int r = pr->rng = c.ni++;
        memset(&c.it[r], 0, sizeof c.it[r]);
        c.kind[r] = SC_K_RES;
        c.cls[r] = c.cls[pr->vit];
        c.end[r] = c.end[pr->vit];
      }
    }
  }
  tcc_free(touch);
  c.move_line = tcc_mallocz((c.ni + 1) * sizeof(int));
  c.move_drop = tcc_mallocz(c.ni + 1);
  c.out_call = tcc_malloc((c.ni + 1) * sizeof(int32_t));
  memset(c.out_call, 0xff, (c.ni + 1) * sizeof(int32_t));
  c.tfa = tcc_malloc((c.ntemps + 1) * 7 * sizeof(int32_t));
  c.titem = c.tfa + c.ntemps + 1;
  c.tcid = c.titem + c.ntemps + 1;
  c.tix = c.tcid + c.ntemps + 1;
  c.tisc = c.tix + c.ntemps + 1;
  c.txat = c.tisc + c.ntemps + 1;
  c.tdelta = c.txat + c.ntemps + 1;
  c.tgen = tcc_mallocz((c.ntemps + 1) * sizeof(uint32_t));
  c.ret_owned = func && func->type.ref &&
                ((type_yasc(&func->type.ref->type) & YASC_OWNED) ||
                 tcc_ir_lt_type_has_owned(&func->type.ref->type));
  {
    int maxs = 1;
    for (int b = 0; b < nb; b++)
      if (c.cfg->blocks[b].num_succs + 1 > maxs)
        maxs = c.cfg->blocks[b].num_succs + 1;
    uint8_t *in = tcc_mallocz((size_t)nb * c.ni);
    uint8_t *out = tcc_malloc((size_t)maxs * c.ni + 1);
    uint8_t *reached = tcc_mallocz(nb);
    c.cur = tcc_malloc(c.ni + 1);
    for (int x = 0; x < c.ni; x++)
      in[x] = c.kind[x] == SC_K_RES ? 0 : SC_UNINIT | SC_N_SET;
    reached[0] = 1;
    for (int changed = 1; changed;)
    {
      changed = 0;
      for (int r = 0; r < c.cfg->rpo_count; r++)
      {
        int b = c.cfg->rpo_order[r];
        IRBasicBlock *bb = &c.cfg->blocks[b];
        if (!reached[b])
          continue;
        memcpy(c.cur, in + (size_t)b * c.ni, c.ni);
        sc_block(&c, b, out);
        for (int s = 0; s < bb->num_succs; s++)
        {
          int t = bb->succs[s];
          uint8_t *ti = in + (size_t)t * c.ni;
          for (int x = 0; x < c.ni; x++)
            if ((ti[x] | out[s * c.ni + x]) != ti[x] || !reached[t])
              ti[x] |= out[s * c.ni + x], changed = 1;
          reached[t] = 1;
        }
      }
    }
    c.report = 1;
    tcc_state->diag_noabort++;
    for (int b = 0; b < nb; b++)
      if (reached[b])
      {
        memcpy(c.cur, in + (size_t)b * c.ni, c.ni);
        sc_block(&c, b, out);
      }
    tcc_state->diag_noabort--;
    tcc_free(in);
    tcc_free(out);
    tcc_free(reached);
    tcc_free(c.cur);
  }
  tcc_ir_cfg_free(c.cfg);
  for (int p = 0; p < c.npair; p++)
    tcc_free(c.pair[p].blk);
  tcc_free(c.pair);
  tcc_free(c.dg);
  tcc_free(c.it);
  tcc_free(c.untracked);
  tcc_free(c.kind);
  tcc_free(c.cls);
  tcc_free(c.vivr);
  tcc_free(c.vdelta);
  tcc_free(c.multi);
  tcc_free(c.ldone);
  tcc_free(c.end);
  tcc_free(c.move_line);
  tcc_free(c.move_drop);
  tcc_free(c.out_call);
  tcc_free(c.tfa);
  tcc_free(c.tgen);
}

/* ------------------------------------------------------------------------ */

/* The checks of the raw IR of FUNC's body, before any pass. */
/* ------------------------------------------------------------------------ */
/* yasc tagged unions: `union(k) { long i when(V_INT); char * view s
 * when(V_STR); } u;` in a struct.  A member of u is used (read, written,
 * its address taken) only where k is known to select it: k compared with a
 * constant (if, switch, an early return) or a constant stored in it, on
 * every path to the use.  The state is, per tag (base, offset), the mask of
 * values it may hold (a bit per value the members name, YASC_TAG_OTHER for
 * any other); the edges of a compare narrow it, a store of a constant sets
 * it, a store of anything else, assigning the base again or handing it to
 * a call that may write through it forgets it (any call forgets a global's).
 * On the raw IR, before any pass: the same at every -O.  Bases: a pointer
 * variable or parameter, a local struct, a global struct; the tag tested
 * through the same base as the member is used.  Inlined bodies are their
 * callee's to report. */

void tcc_ir_note_tagged(TCCIRState *ir, int kind, int32_t vr, int32_t off, Sym *sym, int tu, int m, int line)
{
  ir->tag_notes = lt_grow(ir->tag_notes, ir->nb_tag_notes, sizeof(IRTagNote));
  IRTagNote *n = &ir->tag_notes[ir->nb_tag_notes++];
  n->at = ir->next_instruction_index;
  n->kind = kind, n->vr = vr, n->off = off, n->sym = sym;
  n->tu = tu, n->m = m, n->line = line;
}

typedef struct TgKey
{
  int kind;    /* 1 a pointer variable's value, 2 a frame object, 3 a symbol,
                  4 the value of a global pointer (`gp->k`: symbol + id) */
  int32_t id;  /* the variable's vreg, the frame object, the pointer's offset in its symbol */
  Sym *sym;
  int32_t off; /* from the variable's value / the frame / the symbol */
} TgKey;

/* temp position -> its only definition in the function, -1 none or several
   (a temp defined in another block: the switch's base pointer) */
static int32_t *tg_tdef;
static int tg_ntdef;

static int tg_def(TCCIRState *ir, int from, int at, int32_t vr)
{
  int j = ix_def(ir, from, at, vr);
  if (j >= 0)
    return j;
  int p = TCCIR_DECODE_VREG_POSITION(vr);
  return p < tg_ntdef ? tg_tdef[p] : -1;
}

static int tg_same_base(const TgKey *a, const TgKey *b)
{
  return a->kind == b->kind && a->id == b->id && a->sym == b->sym;
}

/* the address VR (a temp, before instruction AT) holds, plus ACC */
static int tg_vreg_addr(TCCIRState *ir, int from, int at, IROperand op, int32_t acc, TgKey *k)
{
  for (int d = 0; d < 8 && !irop_is_none(op); d++)
  {
    if (lt_is_addr(op))
    {
      int32_t fo = (int32_t)irop_get_imm64_ex(ir, op);
      k->kind = 2, k->sym = NULL, k->id = rs_frame_obj(ir, fo), k->off = fo + acc;
      return k->id >= 0;
    }
    if (irop_get_tag(op) == IROP_TAG_SYMREF)
    {
      IRPoolSymref *r = irop_get_symref_ex(ir, op);
      if (!r || !r->sym)
        return 0;
      if (op.is_lval) /* a pointer loaded from a global: its value is the base */
        k->kind = 4, k->id = r->addend, k->sym = r->sym, k->off = acc;
      else
        k->kind = 3, k->id = 0, k->sym = r->sym, k->off = r->addend + acc;
      return 1;
    }
    int32_t vr = irop_get_vreg(op);
    if (vr < 0 || op.is_lval)
      return 0;
    if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    {
      k->kind = 1, k->id = vr, k->sym = NULL, k->off = acc;
      return 1;
    }
    int j = tg_def(ir, from, at, vr);
    if (j < 0)
      return 0;
    IRQuadCompact *q = &ir->compact_instructions[j];
    IROperand s1 = tcc_ir_op_get_src1(ir, q);
    if (j < from)
      from = j; /* another block's: only its only definitions from here */
    IROperand s2 = irop_config[q->op].has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    if (q->op == TCCIR_OP_ASSIGN || (q->op == TCCIR_OP_LOAD && irop_get_tag(s1) == IROP_TAG_SYMREF && s1.is_lval))
      op = s1;
    else if (q->op == TCCIR_OP_LEA && !irop_is_none(s1) && irop_get_tag(s1) == IROP_TAG_STACKOFF && irop_is_local(s1))
    {
      int32_t fo = (int32_t)irop_get_imm64_ex(ir, s1);
      k->kind = 2, k->sym = NULL, k->id = rs_frame_obj(ir, fo), k->off = fo + acc;
      return k->id >= 0;
    }
    else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && !irop_is_none(s2) && irop_is_immediate(s2) &&
             !s2.is_lval)
    {
      int64_t v = irop_get_imm64_ex(ir, s2);
      acc += q->op == TCCIR_OP_ADD ? (int32_t)v : -(int32_t)v;
      op = s1;
    }
    else if (q->op == TCCIR_OP_ADD && !irop_is_none(s1) && irop_is_immediate(s1) && !s1.is_lval)
    {
      acc += (int32_t)irop_get_imm64_ex(ir, s1);
      op = s2;
    }
    else
      return 0;
    at = j;
  }
  return 0;
}

/* the memory operand OP (at instruction I) is at K */
static int tg_mem(TCCIRState *ir, IRCFG *cfg, int i, IROperand op, TgKey *k)
{
  if (irop_is_none(op) || !op.is_lval)
    return 0;
  IROperand a = op;
  a.is_lval = 0;
  return tg_vreg_addr(ir, cfg->blocks[cfg->instr_to_block[i]].start_idx, i, a, 0, k);
}

/* an address operand OP (at instruction I) is K */
static int tg_addr(TCCIRState *ir, IRCFG *cfg, int i, IROperand op, TgKey *k)
{
  if (irop_is_none(op) || op.is_lval)
    return 0;
  return tg_vreg_addr(ir, cfg->blocks[cfg->instr_to_block[i]].start_idx, i, op, 0, k);
}

typedef struct TgCtx
{
  TCCIRState *ir;
  IRCFG *cfg;
  TgKey *keys;
  int16_t *ktu; /* the tagged union whose value table a key's mask uses */
  int nkeys;
  int32_t *tkey; /* temp position -> the key it was loaded from, -1 none, -2 several */
  int ntemp;
  /* locals a tag is copied into (`enum vkind k = v->k;`): state entry
     nkeys + j holds the key + 1 that local j mirrors now, 0 none -- until
     the local or the tag changes; a join keeps it where all paths agree */
  int32_t *vl;
  int nvl;
  /* owned members (YascTagged.own_*): state entry nkeys + nvl + key holds a
     bit per owned item of that key's union that may still own memory */
  int32_t *titem; /* temp position -> key * YASC_TAG_MAXOWN + item + 1 it was loaded from, 0 none, -1 several */
  int report;     /* the reporting walk */
} TgCtx;

#define TG_OWN(t, st, x) ((st)[(t)->nkeys + (t)->nvl + (x)])
/* ... and after them a bit per owned item released here (freed, moved out)
   and not given a new value since: through a pointer or a global, the
   caller still sees the tag select it when the function returns */
#define TG_REL(t, st, x) ((st)[(t)->nkeys + (t)->nvl + (t)->nkeys + (x)])

/* owned item IT (key * YASC_TAG_MAXOWN + item + 1) handed on: owns nothing now */
static void tg_released(TgCtx *t, uint32_t *st, int it)
{
  const int x = (it - 1) / YASC_TAG_MAXOWN;
  const uint32_t bit = 1u << ((it - 1) % YASC_TAG_MAXOWN);
  TG_OWN(t, st, x) &= ~bit;
  TG_REL(t, st, x) |= bit;
}

static int tg_find(const TgCtx *t, const TgKey *k)
{
  for (int i = 0; i < t->nkeys; i++)
    if (tg_same_base(&t->keys[i], k) && t->keys[i].off == k->off)
      return i;
  return -1;
}

/* the bit of value V in tagged union TU's masks */
static uint32_t tg_bit(int tu, int64_t v)
{
  const YascTagged *y = &yasc_tagged[tu];
  for (int i = 0; i < y->nvals; i++)
    if (y->vals[i] == v)
      return 1u << i;
  return YASC_TAG_OTHER;
}

static int tg_negate(int cond)
{
  switch (cond)
  {
  case TOK_EQ: return TOK_NE;
  case TOK_NE: return TOK_EQ;
  case TOK_ULT: return TOK_UGE;
  case TOK_UGE: return TOK_ULT;
  case TOK_ULE: return TOK_UGT;
  case TOK_UGT: return TOK_ULE;
  case TOK_LT: return TOK_GE;
  case TOK_GE: return TOK_LT;
  case TOK_LE: return TOK_GT;
  case TOK_GT: return TOK_LE;
  }
  return 0;
}

static int tg_holds(int cond, int64_t x, int64_t c)
{
  uint32_t ux = (uint32_t)x, uc = (uint32_t)c;
  int32_t sx = (int32_t)x, sc = (int32_t)c;
  switch (cond)
  {
  case TOK_EQ: return ux == uc;
  case TOK_NE: return ux != uc;
  case TOK_ULT: return ux < uc;
  case TOK_UGE: return ux >= uc;
  case TOK_ULE: return ux <= uc;
  case TOK_UGT: return ux > uc;
  case TOK_LT: return sx < sc;
  case TOK_GE: return sx >= sc;
  case TOK_LE: return sx <= sc;
  case TOK_GT: return sx > sc;
  }
  return 1;
}

/* the values a tag of TU may hold where `tag COND c` holds */
static uint32_t tg_where(int tu, int cond, int64_t c)
{
  const YascTagged *y = &yasc_tagged[tu];
  uint32_t m = 0;
  if (!cond)
    return ~0u;
  for (int i = 0; i < y->nvals; i++)
    if (tg_holds(cond, y->vals[i], c))
      m |= 1u << i;
  /* another value: unless the values that hold are few and all named */
  int64_t lo = 0, hi = -1;
  if (cond == TOK_EQ)
    lo = hi = (uint32_t)c;
  else if (cond == TOK_ULT)
    hi = (int64_t)(uint32_t)c - 1;
  else if (cond == TOK_ULE)
    hi = (uint32_t)c;
  else
    return m | YASC_TAG_OTHER;
  if (hi - lo > 64)
    return m | YASC_TAG_OTHER;
  for (int64_t x = lo; x <= hi; x++)
    if (tg_bit(tu, x) == YASC_TAG_OTHER)
      return m | YASC_TAG_OTHER;
  return m;
}

/* the key the value of OP (at I) is a tag loaded from, -1 */
static int tg_vl(const TgCtx *t, int32_t vr)
{
  for (int j = 0; j < t->nvl; j++)
    if (t->vl[j] == vr)
      return j;
  return -1;
}

static int tg_value_key(TgCtx *t, const uint32_t *st, int i, IROperand op)
{
  TgKey k;
  if (irop_is_none(op))
    return -1;
  int32_t vr = irop_get_vreg(op);
  /* a local the tag was copied into (its home may be a frame slot), or a
     temp copied from one (a switch's dispatch value) */
  if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_PARAM &&
      (!op.is_lval || irop_get_tag(op) == IROP_TAG_STACKOFF))
  {
    int j = tg_vl(t, vr);
    if (j >= 0)
      return st[t->nkeys + j] ? (int)st[t->nkeys + j] - 1 : -1;
  }
  if (op.is_lval)
    return tg_mem(t->ir, t->cfg, i, op, &k) ? tg_find(t, &k) : -1;
  if (vr < 0)
    return -1;
  if (TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
  {
    int j = tg_vl(t, vr);
    return j >= 0 && st[t->nkeys + j] ? (int)st[t->nkeys + j] - 1 : -1;
  }
  int p = TCCIR_DECODE_VREG_POSITION(vr);
  return p < t->ntemp && t->tkey[p] >= 0 ? t->tkey[p] : -1;
}

/* forget every key of BASE (any offset) */
/* key X may have changed: what it held is unknown, a local copied from it
   no longer tells about it */
static void tg_unknown(TgCtx *t, uint32_t *st, int x)
{
  st[x] = ~0u;
  TG_OWN(t, st, x) = (1u << yasc_tagged[t->ktu[x]].nown) - 1;
  TG_REL(t, st, x) = 0; /* what the callee or the other pointer left is theirs */
  for (int j = 0; j < t->nvl; j++)
    if (st[t->nkeys + j] == (uint32_t)x + 1)
      st[t->nkeys + j] = 0;
}

static void tg_forget_base(TgCtx *t, uint32_t *st, const TgKey *base)
{
  for (int i = 0; i < t->nkeys; i++)
    if (tg_same_base(&t->keys[i], base))
      tg_unknown(t, st, i);
}

/* the owned items of key X that may still own memory and may be live */
static uint32_t tg_live_own(TgCtx *t, const uint32_t *st, int x)
{
  const YascTagged *y = &yasc_tagged[t->ktu[x]];
  uint32_t live = 0;
  for (int k = 0; k < y->nown; k++)
    if ((TG_OWN(t, st, x) >> k & 1) && (y->own_mask[k] & st[x]))
      live |= 1u << k;
  return live;
}

/* memory key K is owned item *ITEM of tag key (returned), -1 none */
static int tg_item_at(TgCtx *t, const uint32_t *st, const TgKey *k, int *item)
{
  for (int x = 0; x < t->nkeys; x++)
  {
    const YascTagged *y = &yasc_tagged[t->ktu[x]];
    int first = -1;
    if (!y->nown || !tg_same_base(&t->keys[x], k))
      continue;
    for (int j = 0; j < y->nown; j++)
      if (t->keys[x].off - y->tag_rel + y->own_off[j] == k->off)
      {
        if (st && (y->own_mask[j] & st[x]))
          return *item = j, x;
        if (first < 0)
          first = j;
      }
    if (first >= 0)
      return *item = first, x;
  }
  return -1;
}

/* the owned item (key * YASC_TAG_MAXOWN + item + 1) the value of OP at I was read from, 0 */
static int tg_value_item(TgCtx *t, const uint32_t *st, int i, IROperand op)
{
  TgKey k;
  int item, x;
  if (irop_is_none(op))
    return 0;
  if (op.is_lval)
    return tg_mem(t->ir, t->cfg, i, op, &k) && (x = tg_item_at(t, st, &k, &item)) >= 0 ? x * YASC_TAG_MAXOWN + item + 1 : 0;
  int32_t vr = irop_get_vreg(op);
  if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || !t->titem)
    return 0;
  int p = TCCIR_DECODE_VREG_POSITION(vr);
  return p < t->ntemp && t->titem[p] > 0 ? t->titem[p] : 0;
}

static void tg_own_said(TgCtx *t, uint32_t live, int x, int line, const char *fmt)
{
  const YascTagged *y = &yasc_tagged[t->ktu[x]];
  if (!t->report)
    return;
  for (int k = 0; k < y->nown; k++)
    if (live >> k & 1)
      tcc_warning_c(warn_lifetime)(fmt, line, y->own_name[k], get_tok_str(y->tag_tok, NULL));
}

/* a way out of the function (a block with no successor) after LINE: a
   member released here that the tag still selects dangles for the caller */
static void tg_exit(TgCtx *t, const uint32_t *st, int line)
{
  for (int x = 0; x < t->nkeys; x++)
  {
    const YascTagged *y = &yasc_tagged[t->ktu[x]];
    uint32_t dangling = 0;
    if (t->keys[x].kind == 2)
      continue;
    for (int k = 0; k < y->nown; k++)
      if ((TG_REL(t, st, x) >> k & 1) && (y->own_mask[k] & st[x]))
        dangling |= 1u << k;
    tg_own_said(t, dangling, x, line,
                "%i:'%s' is freed or moved out, and '%s' still selects it when the function returns: change the "
                "variant or give it a new value");
  }
}

static void tg_instr(TgCtx *t, uint32_t *st, int i)
{
  TCCIRState *ir = t->ir;
  IRQuadCompact *q = &ir->compact_instructions[i];
  const IRRegistersConfig *rc = &irop_config[q->op];
  IROperand d = rc->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
  IROperand s1 = rc->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
  TgKey k;
  if (q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID)
  {
    int call_id = irop_config[q->op].has_src2 ? TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q))) : -1;
    const IRLtCall *call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    const int gkeep = lt_call_gkeep(call);
    for (int j = 0; j < t->nkeys; j++)
      if (t->keys[j].kind >= 3 && tcc_ir_call_writes_global(gkeep, t->keys[j].sym))
        tg_unknown(t, st, j);
    return;
  }
  if (q->op == TCCIR_OP_FUNCPARAMVAL)
  {
    int64_t enc = irop_get_imm64_ex(ir, tcc_ir_op_get_src2(ir, q));
    int call_id = TCCIR_DECODE_CALL_ID(enc), pk = TCCIR_DECODE_PARAM_IDX(enc);
    IRLtCall *call = call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
    if (call)
      pk -= call->implicit;
    lt_arg_galias(ir, t->cfg, i, call, pk, s1);
    int keep = call && call->noted && pk >= 0 && pk < call->nparams && ((call->keep >> pk) & 1);
    /* free(v->u.s), take(move(v->u.s)): the owned item is released */
    int it = call && call->noted && pk >= 0 && pk < 32 && ((call->owned >> pk) & 1) ? tg_value_item(t, st, i, s1) : 0;
    if (it)
      tg_released(t, st, it);
    if (!keep && tg_addr(ir, t->cfg, i, s1, &k))
      tg_forget_base(t, st, &k);
    return;
  }
  /* a local struct's owned member left at return: the slot check says it
     (tcc_ir_slot_check follows the slot's value, whatever the tag).
     Through a pointer or a global, a member released here while the tag
     still selects it leaves the caller a dangling pointer */
  if (irop_is_none(d))
    return;
  if (irop_dest_defines_vreg(d))
  {
    int32_t vr = irop_get_vreg(d);
    /* `char * owned p = move(v->u.s);`: the local owns it now */
    if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_VAR && (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD))
    {
      int it = tg_value_item(t, st, i, s1);
      if (it)
        tg_released(t, st, it);
    }
    if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP && (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD))
    {
      int p = TCCIR_DECODE_VREG_POSITION(vr), it = tg_value_item(t, st, i, s1);
      if (t->titem && p < t->ntemp && it)
        t->titem[p] = it;
    }
    int jt = vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_TEMP ? tg_vl(t, vr) : -1;
    if (jt >= 0)
    {
      int x = q->op == TCCIR_OP_ASSIGN ? tg_value_key(t, st, i, s1) : -1;
      st[t->nkeys + jt] = x >= 0 ? (uint32_t)x + 1 : 0;
    }
    if (vr >= 0 && TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
    {
      k.kind = 1, k.id = vr, k.sym = NULL;
      tg_forget_base(t, st, &k);
      /* a local the tag is copied into, or anything else */
      int j = tg_vl(t, vr);
      if (j >= 0)
      {
        int x = (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) ? tg_value_key(t, st, i, s1) : -1;
        st[t->nkeys + j] = x >= 0 ? (uint32_t)x + 1 : 0;
      }
    }
    return;
  }
  /* a store */
  if (!tg_mem(ir, t->cfg, i, d, &k))
    return;
  int j = tg_find(t, &k), item;
  const int null_store = !irop_is_none(s1) && irop_is_immediate(s1) && !s1.is_lval && irop_get_imm64_ex(ir, s1) == 0;
  if (j >= 0)
  {
    /* the variant changes: what an owned member held is lost */
    tg_own_said(t, tg_live_own(t, st, j), j, q->line_num,
                "%i:'%s' may still own memory when '%s' changes: free or move it first");
    tg_unknown(t, st, j);
    TG_OWN(t, st, j) = 0;
    TG_REL(t, st, j) = 0;
    if (!irop_is_none(s1) && irop_is_immediate(s1) && !s1.is_lval)
      st[j] = tg_bit(t->ktu[j], irop_get_imm64_ex(ir, s1));
  }
  else if ((j = tg_item_at(t, st, &k, &item)) >= 0)
  {
    /* an owned member (or what shares its place) written over */
    tg_own_said(t, tg_live_own(t, st, j) & (1u << item), j, q->line_num,
                "%i:'%s' may still own memory: free or move it before it is written over");
    if (null_store || !(yasc_tagged[t->ktu[j]].own_mask[item] & st[j]))
      TG_OWN(t, st, j) &= ~(1u << item);
    else
      TG_OWN(t, st, j) |= 1u << item;
    TG_REL(t, st, j) &= ~(1u << item); /* a new value (null too: nothing to free twice) */
    return;
  }
  /* a global pointer stored to: what was known through it */
  if (k.kind == 3)
    for (int x = 0; x < t->nkeys; x++)
      if (t->keys[x].kind == 4 && t->keys[x].sym == k.sym && t->keys[x].id == k.off)
        tg_unknown(t, st, x);
  /* the same member through another base: two pointers may reach one struct */
  for (int x = 0; x < t->nkeys; x++)
    if (x != j && t->keys[x].off == k.off && !tg_same_base(&t->keys[x], &k))
      tg_unknown(t, st, x);
}

static char *tg_values(char *buf, int size, int tu, uint32_t mask)
{
  const YascTagged *y = &yasc_tagged[tu];
  int n = 0;
  buf[0] = 0;
  for (int i = 0; i < y->nvals; i++)
    if (mask & (1u << i))
    {
      int l = strlen(buf);
      if (y->vnames[i])
        snprintf(buf + l, size - l, "%s%s", n++ ? " or " : "", get_tok_str(y->vnames[i], NULL));
      else
        snprintf(buf + l, size - l, "%s%lld", n++ ? " or " : "", (long long)y->vals[i]);
    }
  return buf;
}

void tcc_ir_tag_check(TCCIRState *ir)
{
  int n = ir->next_instruction_index;
  IRCFG *cfg;
  if (!ir->nb_tag_notes)
    return;
  if (!n || !(cfg = tcc_ir_cfg_build(ir)))
  {
    tcc_free(ir->tag_notes), ir->tag_notes = NULL, ir->nb_tag_notes = 0;
    tcc_ir_w1c_free(ir);
    return;
  }
  TgCtx t;
  memset(&t, 0, sizeof t);
  t.ir = ir, t.cfg = cfg;
  int nn = ir->nb_tag_notes, nb = cfg->num_blocks;
  int32_t *nkey = tcc_malloc(nn * sizeof *nkey);
  t.keys = tcc_malloc(nn * sizeof *t.keys);
  t.ktu = tcc_malloc(nn * sizeof *t.ktu);
  tcc_state->diag_noabort++;
  /* each temp's only definition */
  tg_ntdef = 0;
  tg_tdef = NULL;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (!irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_is_none(d) || !irop_dest_defines_vreg(d))
      continue;
    int32_t vr = irop_get_vreg(d);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    int p = TCCIR_DECODE_VREG_POSITION(vr);
    if (p >= tg_ntdef)
    {
      int nt = p + 64;
      tg_tdef = tcc_realloc(tg_tdef, nt * sizeof *tg_tdef);
      for (int x = tg_ntdef; x < nt; x++)
        tg_tdef[x] = -2;
      tg_ntdef = nt;
    }
    tg_tdef[p] = tg_tdef[p] == -2 ? i : -1;
  }
  for (int x = 0; x < tg_ntdef; x++)
    if (tg_tdef[x] == -2)
      tg_tdef[x] = -1;
  /* the tag each access needs, as a key */
  for (int a = 0; a < nn; a++)
  {
    IRTagNote *no = &ir->tag_notes[a];
    TgKey k;
    int ok = 0;
    nkey[a] = -1;
    if (no->at >= n)
      continue;
    if (no->kind == 1)
    {
      k.kind = 2, k.sym = NULL, k.id = rs_frame_obj(ir, no->off), k.off = no->off;
      ok = k.id >= 0;
    }
    else if (no->kind == 2)
      k.kind = 3, k.id = 0, k.sym = no->sym, k.off = no->off, ok = 1;
    else
    {
      int from = cfg->blocks[cfg->instr_to_block[no->at > 0 ? no->at - 1 : 0]].start_idx;
      int j = ix_def(ir, from, no->at, no->vr);
      if (j >= 0)
      {
        IRQuadCompact *q = &ir->compact_instructions[j];
        IROperand dd = tcc_ir_op_get_dest(ir, q);
        ok = tg_vreg_addr(ir, from, j + 1, dd, 0, &k);
      }
    }
    if (!ok)
      continue;
    if (no->m >= 0)
      k.off += yasc_tagged[no->tu].tag_rel; /* a member's: the tag is beside it */
    int x = tg_find(&t, &k);
    if (x < 0)
      x = t.nkeys++, t.keys[x] = k, t.ktu[x] = no->tu;
    nkey[a] = x;
  }
  /* temps holding a tag's value */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (!irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_is_none(d) || !irop_dest_defines_vreg(d))
      continue;
    int32_t vr = irop_get_vreg(d);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
      continue;
    int p = TCCIR_DECODE_VREG_POSITION(vr);
    if (p >= t.ntemp)
    {
      int nt = p + 64;
      t.tkey = tcc_realloc(t.tkey, nt * sizeof *t.tkey);
      for (int x = t.ntemp; x < nt; x++)
        t.tkey[x] = -1;
      t.ntemp = nt;
    }
    TgKey k;
    int x = -2;
    if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && tg_mem(ir, cfg, i, tcc_ir_op_get_src1(ir, q), &k) &&
        (x = tg_find(&t, &k)) < 0)
      x = -2;
    t.tkey[p] = t.tkey[p] == -1 || t.tkey[p] == x ? x : -2;
  }
  /* locals a tag is copied into */
  for (int i = 0; i < n && t.nkeys; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if ((q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD) || !irop_config[q->op].has_dest)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q);
    if (irop_is_none(d) || !irop_dest_defines_vreg(d))
      continue;
    int32_t vr = irop_get_vreg(d);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_VAR || tg_vl(&t, vr) >= 0)
      continue;
    uint32_t none[1] = {0};
    if (tg_value_key(&t, none, i, tcc_ir_op_get_src1(ir, q)) < 0)
      continue;
    t.vl = tcc_realloc(t.vl, (t.nvl + 1) * sizeof *t.vl);
    t.vl[t.nvl++] = vr;
  }
  /* ... and temps copied from such a local (`switch (k)` copies k) */
  for (int i = 0, nvars_vl = t.nvl; i < n && nvars_vl; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    if (q->op != TCCIR_OP_ASSIGN)
      continue;
    IROperand d = tcc_ir_op_get_dest(ir, q), s1 = tcc_ir_op_get_src1(ir, q);
    if (irop_is_none(d) || !irop_dest_defines_vreg(d) || irop_is_none(s1))
      continue;
    int32_t vr = irop_get_vreg(d), sv = irop_get_vreg(s1);
    if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP || sv < 0 || tg_vl(&t, sv) < 0 ||
        tg_vl(&t, vr) >= 0)
      continue;
    t.vl = tcc_realloc(t.vl, (t.nvl + 1) * sizeof *t.vl);
    t.vl[t.nvl++] = vr;
  }
  /* temps holding an owned item's value */
  if (t.ntemp)
  {
    t.titem = tcc_mallocz(t.ntemp * sizeof *t.titem);
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      if ((q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD) || !irop_config[q->op].has_dest)
        continue;
      IROperand d = tcc_ir_op_get_dest(ir, q);
      if (irop_is_none(d) || !irop_dest_defines_vreg(d))
        continue;
      int32_t vr = irop_get_vreg(d);
      if (vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_TEMP)
        continue;
      int p = TCCIR_DECODE_VREG_POSITION(vr), it = tg_value_item(&t, NULL, i, tcc_ir_op_get_src1(ir, q));
      if (p < t.ntemp && it)
        t.titem[p] = t.titem[p] == 0 || t.titem[p] == it ? it : -1;
    }
  }
  /* the masks per block: entry knows nothing, a join is the union; the
     locals' links after them, kept where the paths agree; then the owned
     items, joined as the masks */
  const int own0 = t.nkeys + t.nvl, rel0 = own0 + t.nkeys;
  int nk = rel0 + t.nkeys > 0 ? rel0 + t.nkeys : 1;
  uint32_t *in = tcc_mallocz((size_t)nb * nk * sizeof *in), *cur = tcc_malloc(nk * sizeof *cur);
  uint32_t *edge = tcc_malloc(nk * sizeof *edge);
  uint8_t *seen = tcc_mallocz(nb), *queued = tcc_mallocz(nb);
  int *work = tcc_malloc((nb + 1) * sizeof *work), nw = 0;
  if (nb)
  {
    for (int x = 0; x < t.nkeys; x++)
    {
      in[x] = ~0u;
      /* a local struct starts owning nothing; through a pointer or a global,
         an owned member may hold something */
      in[own0 + x] = t.keys[x].kind == 2 ? 0 : (1u << yasc_tagged[t.ktu[x]].nown) - 1;
    }
    seen[0] = queued[0] = 1, work[nw++] = 0;
  }
  while (nw)
  {
    int b = work[--nw];
    queued[b] = 0;
    IRBasicBlock *bb = &cfg->blocks[b];
    memcpy(cur, in + (size_t)b * nk, nk * sizeof *cur);
    int last = bb->end_idx - 1, cond = 0, key = -1, target = -1;
    int64_t c = 0;
    for (int i = bb->start_idx; i < bb->end_idx; i++)
      tg_instr(&t, cur, i);
    /* `if (v->k == V_STR)`, a switch on v->k: the compare before the jump */
    if (last > bb->start_idx && ir->compact_instructions[last].op == TCCIR_OP_JUMPIF)
    {
      IRQuadCompact *lq = &ir->compact_instructions[last], *tq = &ir->compact_instructions[last - 1];
      if (tq->op == TCCIR_OP_CMP || tq->op == TCCIR_OP_TEST_ZERO)
      {
        IROperand b2 = tq->op == TCCIR_OP_CMP ? tcc_ir_op_get_src2(ir, tq) : irop_make_none();
        if (tq->op == TCCIR_OP_TEST_ZERO || (!irop_is_none(b2) && irop_is_immediate(b2) && !b2.is_lval))
        {
          key = tg_value_key(&t, cur, last - 1, tcc_ir_op_get_src1(ir, tq));
          c = tq->op == TCCIR_OP_CMP ? irop_get_imm64_ex(ir, b2) : 0;
          cond = (int)irop_get_imm64_ex(ir, tcc_ir_op_get_src1(ir, lq));
          target = (int)tcc_ir_op_dest_imm(ir, lq);
        }
      }
    }
    int ntaken = 0;
    for (int s = 0; s < bb->num_succs; s++)
      ntaken += cfg->blocks[bb->succs[s]].start_idx == target;
    for (int s = 0; s < bb->num_succs; s++)
    {
      int sb = bb->succs[s];
      memcpy(edge, cur, nk * sizeof *edge);
      /* the jump's target may be no block (the function's end): then the
         block that remains is the edge where it was not taken */
      if (key >= 0 && (ntaken == 1 || (ntaken == 0 && target >= 0)))
      {
        edge[key] &= tg_where(t.ktu[key], cfg->blocks[sb].start_idx == target ? cond : tg_negate(cond), c);
        /* an owned member of a variant the tag cannot be holds nothing */
        const YascTagged *y = &yasc_tagged[t.ktu[key]];
        for (int k = 0; k < y->nown; k++)
          if (!(y->own_mask[k] & edge[key]))
            edge[own0 + key] &= ~(1u << k), edge[rel0 + key] &= ~(1u << k);
      }
      uint32_t *si = in + (size_t)sb * nk;
      int changed = !seen[sb];
      for (int x = 0; x < t.nkeys; x++)
        if ((si[x] | edge[x]) != si[x])
          si[x] |= edge[x], changed = 1;
      for (int x = t.nkeys; x < t.nkeys + t.nvl; x++)
        if (!seen[sb])
          si[x] = edge[x];
        else if (si[x] && si[x] != edge[x])
          si[x] = 0, changed = 1;
      for (int x = own0; x < rel0 + t.nkeys; x++) /* owned and released bits: the union */
        if ((si[x] | edge[x]) != si[x])
          si[x] |= edge[x], changed = 1;
      seen[sb] = 1;
      if (changed && !queued[sb])
        queued[sb] = 1, work[nw++] = sb;
    }
  }
  /* the reporting walk of the owned members: each block once, from its fixed point */
  t.report = 1;
  for (int b = 0; b < nb; b++)
  {
    if (!seen[b])
      continue;
    memcpy(cur, in + (size_t)b * nk, nk * sizeof *cur);
    int last_line = 0;
    for (int i = cfg->blocks[b].start_idx; i < cfg->blocks[b].end_idx; i++)
    {
      t.report = !rs_in_inline(ir, i); /* an inlined body's are its callee's to say */
      tg_instr(&t, cur, i);
      if (ir->compact_instructions[i].op != TCCIR_OP_JUMP && ir->compact_instructions[i].op != TCCIR_OP_NOP)
        last_line = ir->compact_instructions[i].line_num;
    }
    if (!cfg->blocks[b].num_succs && cfg->blocks[b].end_idx > cfg->blocks[b].start_idx &&
        !rs_in_inline(ir, cfg->blocks[b].end_idx - 1))
    {
      t.report = 1;
      tg_exit(&t, cur, last_line);
    }
  }
  t.report = 0;
  /* each access, against the state before it */
  for (int a = 0; a < nn; a++)
  {
    IRTagNote *no = &ir->tag_notes[a];
    const YascTagged *y = &yasc_tagged[no->tu];
    char un[64], vals[256];
    if (no->m < 0 || no->at >= n || rs_in_inline(ir, no->at))
      continue; /* a tag's access: only a key */
    int b = cfg->instr_to_block[no->at];
    if (!seen[b])
      continue;
    snprintf(un, sizeof un, "%s.%s", get_tok_str(y->name_tok, NULL), get_tok_str(y->mtok[no->m], NULL));
    if (nkey[a] < 0)
    {
      tcc_warning_c(warn_lifetime)("%i:'%s' of a tagged union is used where its tag is not followed: test '%s' "
                                   "through the same pointer or variable first",
                                   no->line, un, get_tok_str(y->tag_tok, NULL));
      continue;
    }
    memcpy(cur, in + (size_t)b * nk, nk * sizeof *cur);
    for (int i = cfg->blocks[b].start_idx; i < no->at; i++)
      tg_instr(&t, cur, i);
    uint32_t m = cur[nkey[a]], allowed = y->mmask[no->m];
    if (m & ~allowed)
      tcc_warning_c(warn_lifetime)("%i:'%s' is used where '%s' may not be %s: test it first", no->line, un,
                                   get_tok_str(y->tag_tok, NULL), tg_values(vals, sizeof vals, no->tu, allowed));
  }
  tcc_state->diag_noabort--;
  tcc_free(in), tcc_free(cur), tcc_free(edge), tcc_free(seen), tcc_free(queued), tcc_free(work);
  tcc_free(nkey), tcc_free(t.keys), tcc_free(t.ktu), tcc_free(t.tkey), tcc_free(t.vl), tcc_free(t.titem);
  tcc_free(tg_tdef), tg_tdef = NULL, tg_ntdef = 0;
  tcc_free(ir->tag_notes), ir->tag_notes = NULL, ir->nb_tag_notes = 0;
  tcc_ir_cfg_free(cfg);
}

/* yasc `static T *?borrows(zfile) ztrans;` (declarator.c yasc_gborrows): a
 * global that points into what another global owns, and the borrows(member)
 * members of a global struct (`g.trans` borrows `g.file`).  The rule holds at
 * every function's boundary: on entry each such item points into its owners'
 * current memory, or is null.  Where an owner is freed, moved out or assigned
 * (a store into it, directly or through its address; an owned or drop
 * argument; an owned store or result made of its value), the items borrowing
 * from it are dead until they are stored again -- unless they were set to null
 * or static storage first (detached).  Read while dead, they are said, and so
 * they are where the function returns or calls something that may read them
 * (tcc_ir_call_writes_global).  A store into one takes a pointer into its
 * owners' memory, null, or static storage.  An owner's address may go to a
 * call only with its borrowers detached, and may not be stored or returned.
 *
 * An item is an address in a global: &g + off + idx * scale, idx a variable
 * or parameter (an element at a variable index, `arr[i].trans`) or none.  A
 * kill through one index kills what another index may name; only a store
 * through the same index brings an item back, and a dead one whose index
 * variable changes stays dead.  Values are followed flow-insensitively
 * through temps and pointer locals; a pointer loaded through memory or
 * returned by a call is not known. */

#define GB_MAX 64
#define GB_OMAX 60
#define GB_UNKNOWN (1ull << 63) /* an origin that is not known */
#define GB_PARAM (1ull << 62)   /* from a parameter: the view escape check says it */
#define GB_NAME 64
#define GB_IDX_NONE (-1)    /* a constant address */
#define GB_IDX_UNKNOWN (-2) /* an index that is not one variable (plus a constant) */

typedef struct GbAddr
{
  Sym *s;
  int32_t off, idx, scale;
} GbAddr;

/* an index temp: (var + add) * scale */
typedef struct GbIdx
{
  int32_t var, add, scale;
} GbIdx;

typedef struct GbCtx
{
  TCCIRState *ir;
  IRCFG *cfg;
  GbAddr ba[GB_MAX]; /* the borrowing items ... */
  uint64_t bown[GB_MAX]; /* ... their owners' bits */
  int nb;
  GbAddr oa[GB_OMAX];
  uint64_t obor[GB_OMAX]; /* an owner's own borrowers */
  uint64_t kmask[GB_OMAX]; /* the borrowers a change of the owner may kill (an aliasing index too) */
  int no;
  GbAddr walked[64]; /* the struct elements whose members were looked at */
  int nwalked;
  int overflow; /* more items than the tables hold: said once */
  char (*bnm)[GB_NAME], (*onm)[GB_NAME];
  GbAddr *tform; /* [ntemps] a temp holding an address in a global (s NULL: none) */
  GbIdx *tidx;   /* [ntemps] a temp holding an index (var -1: none) */
  uint64_t *torig; /* [ntemps] a pointer temp's origins (owner bits, GB_*) */
  uint64_t *taddr; /* [ntemps] owners whose address it may hold */
  int8_t *tload;   /* [ntemps] owner + 1 when the temp is that owner's value */
  int ntemps;
  int32_t *vvreg; /* pointer locals ... */
  uint64_t *vorig, *vaddr; /* ... their origins, the owners whose address they may hold */
  uint8_t *vown;   /* ... and which of them own (LTV_OWNED) */
  int nvv;
  uint64_t *callorig; /* [ncalls] a call's view result: its borrowed arguments' origins */
  uint64_t *pend;     /* [ncalls] owners its arguments release or may change (after the call) */
  int ncalls;
  /* walking a block: the dead borrowers, those set to null or static storage
     (a change of their owner leaves them alone), those whose index changed
     while dead (no store brings them back); where each went dead and why */
  uint64_t dead, detached, lost, alias;
  int kline[GB_MAX], kown[GB_MAX];
  int report, ret_owned;
  const char *fname;
  int32_t *done;
  int ndone;
} GbCtx;

static int gb_same(const GbAddr *a, const GbAddr *b)
{
  return a->s == b->s && a->off == b->off && a->idx == b->idx && (a->idx == GB_IDX_NONE || a->scale == b->scale);
}

/* A and B may be the same memory: the same offset, or with an index the
   same member of some element (the array's element size) */
static int gb_may_alias(const GbAddr *a, const GbAddr *b)
{
  int align, e;
  if (a->s != b->s)
    return 0;
  if (a->idx == GB_IDX_NONE && b->idx == GB_IDX_NONE)
    return a->off == b->off;
  if (!(a->s->type.t & VT_ARRAY) || !a->s->type.ref || (e = type_size(&a->s->type.ref->type, &align)) <= 0)
    return 1;
  int32_t d = a->off - b->off;
  return ((d % e) + e) % e == 0;
}

static int gb_borrower(GbCtx *c, const GbAddr *a)
{
  for (int j = 0; j < c->nb; j++)
    if (gb_same(&c->ba[j], a))
      return j;
  return -1;
}

static int gb_owner(GbCtx *c, const GbAddr *a)
{
  for (int o = 0; o < c->no; o++)
    if (gb_same(&c->oa[o], a))
      return o;
  return -1;
}

static int gb_temp_pos(GbCtx *c, int32_t v)
{
  int pos = v >= 0 && TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_TEMP ? TCCIR_DECODE_VREG_POSITION(v) : -1;
  return pos >= 0 && pos < c->ntemps ? pos : -1;
}

/* OP names memory in a global (a symbol, or an lvalue through a temp that
   holds such an address): where, in *A */
static int gb_ref(GbCtx *c, IROperand op, GbAddr *a)
{
  IRPoolSymref *r;
  int pos;
  if (irop_is_none(op))
    return 0;
  if (irop_get_tag(op) == IROP_TAG_SYMREF)
  {
    if (!(r = irop_get_symref_ex(c->ir, op)) || !r->sym)
      return 0;
    a->s = r->sym, a->off = r->addend, a->idx = GB_IDX_NONE, a->scale = 0;
    return 1;
  }
  if (irop_get_tag(op) == IROP_TAG_VREG && op.is_lval && (pos = gb_temp_pos(c, irop_get_vreg(op))) >= 0 &&
      c->tform[pos].s)
  {
    *a = c->tform[pos];
    return 1;
  }
  return 0;
}

static void gb_set_name(char *dst, const char *prefix, int tok)
{
  pstrcpy(dst, GB_NAME, prefix);
  if (tok)
  {
    pstrcat(dst, GB_NAME, ".");
    pstrcat(dst, GB_NAME, get_tok_str(tok, NULL));
  }
}

static int gb_add_owner(GbCtx *c, const GbAddr *a, int tok, const char *prefix);

static int gb_new_borrower(GbCtx *c, const GbAddr *a, int tok, const char *prefix)
{
  if (gb_borrower(c, a) >= 0)
    return -1;
  if (c->nb == GB_MAX)
  {
    c->overflow = 1;
    return -1;
  }
  int j = c->nb++;
  c->ba[j] = *a, c->bown[j] = 0;
  gb_set_name(c->bnm[j], prefix, tok);
  return j;
}

static void gb_add_borrower(GbCtx *c, Sym *s)
{
  const YascGlobalBorrows *e = yasc_gborrow_of(s);
  GbAddr a = {s, 0, GB_IDX_NONE, 0};
  int j;
  if (!e || (j = gb_new_borrower(c, &a, 0, get_tok_str(s->v, NULL))) < 0)
    return;
  for (int k = 0; k < e->nowner; k++)
  {
    GbAddr oa = {e->owner[k], 0, GB_IDX_NONE, 0};
    int o = gb_add_owner(c, &oa, 0, get_tok_str(e->owner[k]->v, NULL));
    if (o >= 0)
      c->bown[j] |= 1ull << o;
  }
}

/* an owner: every global that borrows from it, named in this function or
   not, may be left dead here (a member owner's borrowers are its struct's,
   added with it) */
static int gb_add_owner(GbCtx *c, const GbAddr *a, int tok, const char *prefix)
{
  int o = gb_owner(c, a);
  if (o >= 0)
    return o;
  if (c->no == GB_OMAX)
  {
    c->overflow = 1;
    return -1;
  }
  o = c->no++;
  c->oa[o] = *a;
  gb_set_name(c->onm[o], prefix, tok);
  if (!tok)
    for (int i = 0; i < yasc_ngborrows; i++)
      for (int k = 0; k < yasc_gborrows[i].nowner; k++)
        if (yasc_gborrows[i].owner[k] == a->s)
          gb_add_borrower(c, yasc_gborrows[i].self);
  return o;
}

/* a struct at BASE (the address of its start) in a global: its
   borrows(member) members and the members they name, nested ones included */
static void gb_walk_struct(GbCtx *c, CType *t, const GbAddr *base, const char *prefix)
{
  for (Sym *f = sym_first(t->ref); f; f = f->next)
  {
    GbAddr at = *base;
    int fe;
    YascFieldBorrows *e;
    at.off += (int32_t)f->c;
    if ((f->type.t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT && f->type.ref)
    {
      char sub[GB_NAME];
      gb_set_name(sub, prefix, (f->v & ~SYM_FIELD) < SYM_FIRST_ANOM ? f->v & ~SYM_FIELD : 0);
      gb_walk_struct(c, &f->type, &at, sub);
    }
    else if ((fe = type_borrows_field(&f->type)) >= 0 && (e = yasc_field_borrows(fe)))
    {
      int j = gb_new_borrower(c, &at, f->v & ~SYM_FIELD, prefix);
      for (int k = 0; j >= 0 && k < e->nsrc; k++)
        if (e->src_off[k] >= 0) /* a pointer member (an array one is part of the object) */
        {
          GbAddr oa = *base;
          oa.off += e->src_off[k];
          int o = gb_add_owner(c, &oa, e->src_tok[k], prefix);
          if (o >= 0)
            c->bown[j] |= 1ull << o;
        }
    }
  }
}

/* an int variable's name (lt_inames), for `arr[i]` */
static const char *gb_var_name(TCCIRState *ir, int32_t vreg)
{
  for (int k = 0; k < ir->lt_nb_inames; k++)
    if (ir->lt_inames[2 * k] == vreg)
      return get_tok_str(ir->lt_inames[2 * k + 1], NULL);
  return "?";
}

/* memory A in a global of a struct type, or an array of them: the members
   of the element it is in */
static void gb_walk(GbCtx *c, const GbAddr *a)
{
  CType *t = &a->s->type;
  GbAddr base = *a;
  char prefix[GB_NAME];
  int align, esize;
  if ((t->t & VT_ARRAY) && t->ref)
  {
    t = &t->ref->type;
    if ((t->t & (VT_BTYPE | VT_ARRAY)) != VT_STRUCT || !t->ref || (esize = type_size(t, &align)) <= 0)
      return;
    int32_t k = a->off >= 0 ? a->off / esize : -((-a->off + esize - 1) / esize);
    base.off = k * esize;
    if (a->idx != GB_IDX_NONE && a->idx != GB_IDX_UNKNOWN && a->scale != esize)
      base.idx = GB_IDX_UNKNOWN;
    if (base.idx == GB_IDX_NONE)
      snprintf(prefix, sizeof prefix, "%s[%d]", get_tok_str(a->s->v, NULL), k);
    else if (base.idx == GB_IDX_UNKNOWN)
      snprintf(prefix, sizeof prefix, "%s[?]", get_tok_str(a->s->v, NULL));
    else if (k)
      snprintf(prefix, sizeof prefix, "%s[%s%+d]", get_tok_str(a->s->v, NULL), gb_var_name(c->ir, base.idx), k);
    else
      snprintf(prefix, sizeof prefix, "%s[%s]", get_tok_str(a->s->v, NULL), gb_var_name(c->ir, base.idx));
  }
  else if ((t->t & (VT_BTYPE | VT_ARRAY)) == VT_STRUCT && t->ref && a->idx == GB_IDX_NONE)
  {
    base.off = 0;
    pstrcpy(prefix, sizeof prefix, get_tok_str(a->s->v, NULL));
  }
  else
    return;
  for (int i = 0; i < c->nwalked; i++)
    if (gb_same(&c->walked[i], &base))
      return;
  if (c->nwalked == 64)
  {
    c->overflow = 1;
    return;
  }
  c->walked[c->nwalked++] = base;
  gb_walk_struct(c, t, &base, prefix);
}

/* the type of what lies at OFF in a global of type T, else NULL */
static CType *gb_type_at(CType *t, int32_t off)
{
  int align, esize;
  if ((t->t & VT_ARRAY) && t->ref && (esize = type_size(&t->ref->type, &align)) > 0)
    return gb_type_at(&t->ref->type, ((off % esize) + esize) % esize);
  if ((t->t & (VT_BTYPE | VT_ARRAY)) != VT_STRUCT || !t->ref)
    return off == 0 ? t : NULL;
  for (Sym *f = sym_first(t->ref); f; f = f->next)
  {
    int sz = type_size(&f->type, &align);
    if (off >= (int32_t)f->c && off < (int32_t)f->c + (sz > 0 ? sz : 1))
      return gb_type_at(&f->type, off - (int32_t)f->c);
  }
  return NULL;
}

static int gb_var(GbCtx *c, int32_t vreg)
{
  for (int k = 0; k < c->nvv; k++)
    if (c->vvreg[k] == vreg)
      return k;
  return -1;
}

/* the value at A: where it may point */
static uint64_t gb_gval(GbCtx *c, const GbAddr *a)
{
  int o = gb_owner(c, a), j;
  CType *t;
  if (o >= 0)
    return 1ull << o;
  if ((j = gb_borrower(c, a)) >= 0)
    return c->bown[j];
  /* another owner's memory: not this one's; any other global points into
     what lives as long (a global's pointer is a view of lasting memory) */
  t = gb_type_at(&a->s->type, a->off);
  return t && (t->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && (type_yasc(t) & YASC_OWNED) ? GB_UNKNOWN : 0;
}

static uint64_t gb_value(GbCtx *c, IROperand op)
{
  GbAddr a;
  int pos, k;
  if (irop_is_none(op))
    return 0;
  int tag = irop_get_tag(op);
  if (op.is_lval && gb_ref(c, op, &a))
    return gb_gval(c, &a);
  if (tag == IROP_TAG_SYMREF)
    return 0; /* an address of static storage */
  int32_t v = irop_get_vreg(op);
  /* a variable's value, in a register or in its frame slot (-O0) */
  if (!irop_is_vreg_value(op))
  {
    if (tag == IROP_TAG_VREG && op.is_lval && (pos = gb_temp_pos(c, v)) >= 0 && c->taddr[pos])
      return c->taddr[pos]; /* loaded through an owner's address: its value */
    return tag == IROP_TAG_STACKOFF || (tag == IROP_TAG_VREG && op.is_lval && v >= 0)
               ? GB_UNKNOWN /* this frame, or loaded through a pointer */
               : 0;         /* a constant: null */
  }
  pos = TCCIR_DECODE_VREG_POSITION(v);
  switch (TCCIR_DECODE_VREG_TYPE(v))
  {
  case TCCIR_VREG_TYPE_TEMP:
    return pos < c->ntemps ? (c->tform[pos].s ? 0 : c->torig[pos]) : GB_UNKNOWN;
  case TCCIR_VREG_TYPE_VAR:
    return (k = gb_var(c, v)) >= 0 ? c->vorig[k] : 0; /* not a pointer local */
  case TCCIR_VREG_TYPE_PARAM:
    return GB_PARAM;
  }
  return GB_UNKNOWN;
}

/* the owners whose address the value OP may be */
static uint64_t gb_addr(GbCtx *c, IROperand op)
{
  GbAddr a;
  int pos, k, o;
  /* a variable in its frame slot (-O0) is an lvalue too */
  if (irop_is_none(op) || (op.is_lval && !irop_is_vreg_value(op)))
    return 0;
  if (irop_get_tag(op) == IROP_TAG_SYMREF)
    return gb_ref(c, op, &a) && (o = gb_owner(c, &a)) >= 0 ? 1ull << o : 0;
  int32_t v = irop_is_vreg_value(op) ? irop_get_vreg(op) : -1;
  if ((pos = gb_temp_pos(c, v)) >= 0)
  {
    if (c->tform[pos].s)
      return (o = gb_owner(c, &c->tform[pos])) >= 0 ? 1ull << o : 0;
    return c->taddr[pos];
  }
  if (v >= 0 && TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_VAR && (k = gb_var(c, v)) >= 0)
    return c->vaddr[k];
  return 0;
}

/* OP is owner O's own value (a load of it, folded in or in a temp): O, else -1 */
static int gb_owner_value(GbCtx *c, IROperand op)
{
  GbAddr a;
  if (irop_is_none(op))
    return -1;
  if (op.is_lval)
    return gb_ref(c, op, &a) ? gb_owner(c, &a) : -1;
  int32_t v = irop_is_vreg_value(op) ? irop_get_vreg(op) : -1;
  int pos = gb_temp_pos(c, v);
  return pos >= 0 ? c->tload[pos] - 1 : -1;
}

static IRLtCall *gb_call(GbCtx *c, IROperand enc_op, int *call_id, int *k)
{
  int64_t enc = irop_get_imm64_ex(c->ir, enc_op);
  *call_id = TCCIR_DECODE_CALL_ID(enc);
  *k = TCCIR_DECODE_PARAM_IDX(enc);
  return *call_id >= 0 && *call_id < c->ir->lt_nb_calls && *call_id < c->ncalls ? &c->ir->lt_calls[*call_id] : NULL;
}

/* an index value: a variable or parameter (scale 1), or a temp holding one */
static int gb_index(GbCtx *c, IROperand op, GbIdx *x)
{
  int32_t v = irop_is_vreg_value(op) ? irop_get_vreg(op) : -1;
  int pos;
  if (v < 0)
    return 0;
  if (TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_VAR || TCCIR_DECODE_VREG_TYPE(v) == TCCIR_VREG_TYPE_PARAM)
  {
    x->var = v, x->add = 0, x->scale = 1;
    return 1;
  }
  if ((pos = gb_temp_pos(c, v)) >= 0 && c->tidx[pos].var >= 0)
  {
    *x = c->tidx[pos];
    return 1;
  }
  return 0;
}

static int gb_imm(GbCtx *c, IROperand op, int32_t *k)
{
  if (irop_is_none(op) || irop_get_tag(op) != IROP_TAG_IMM32)
    return 0;
  *k = (int32_t)irop_get_imm64_ex(c->ir, op);
  return 1;
}

/* the addresses and indexes temps hold (temps are defined before they are
   used, in order) */
static void gb_forms(GbCtx *c)
{
  TCCIRState *ir = c->ir;
  const int n = ir->next_instruction_index;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    int pos, p1;
    int32_t k;
    GbIdx x;
    if (irop_is_none(dest) || !irop_dest_defines_vreg(dest) || (pos = gb_temp_pos(c, irop_get_vreg(dest))) < 0)
      continue;
    GbAddr *f = &c->tform[pos];
    IROperand other = src2;
    p1 = irop_is_vreg_value(src1) ? gb_temp_pos(c, irop_get_vreg(src1)) : -1;
    /* an address: &g, a copy, plus a constant, plus an index */
    if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ADD) &&
        irop_get_tag(src1) == IROP_TAG_SYMREF && !src1.is_lval)
      gb_ref(c, src1, f);
    else if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && p1 >= 0 &&
             c->tform[p1].s)
      *f = c->tform[p1];
    else if (q->op == TCCIR_OP_ADD && !irop_is_none(src2) && irop_get_tag(src2) == IROP_TAG_SYMREF &&
             !src2.is_lval)
    {
      gb_ref(c, src2, f);
      other = src1;
    }
    if (f->s && q->op != TCCIR_OP_ASSIGN && q->op != TCCIR_OP_LOAD)
    {
      if (gb_imm(c, other, &k))
        f->off += q->op == TCCIR_OP_SUB ? -k : k;
      else if (q->op == TCCIR_OP_ADD && f->idx == GB_IDX_NONE && gb_index(c, other, &x))
        f->idx = x.var, f->scale = x.scale, f->off += x.add * x.scale;
      else
        f->idx = GB_IDX_UNKNOWN;
      continue;
    }
    if (f->s)
      continue;
    /* an index: var, var + k, (var + k) << s, (var + k) * m */
    GbIdx *t = &c->tidx[pos];
    if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && gb_index(c, src1, &x))
      *t = x;
    else if ((q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB) && gb_index(c, src1, &x) && x.scale == 1 &&
             gb_imm(c, src2, &k))
      *t = x, t->add += q->op == TCCIR_OP_SUB ? -k : k;
    else if (q->op == TCCIR_OP_SHL && gb_index(c, src1, &x) && gb_imm(c, src2, &k) && k >= 0 && k < 24)
      *t = x, t->scale <<= k;
    else if (q->op == TCCIR_OP_MUL && gb_index(c, src1, &x) && gb_imm(c, src2, &k))
      *t = x, t->scale *= k;
  }
}

/* where every pointer temp and pointer local may point, and whose address
   it may hold, over the whole body */
static void gb_origins(GbCtx *c)
{
  TCCIRState *ir = c->ir;
  const int n = ir->next_instruction_index;
  for (int changed = 1; changed;)
  {
    changed = 0;
    for (int i = 0; i < n; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *cfg = &irop_config[q->op];
      IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
      IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
      int call_id, k;
      IRLtCall *call;
      if (q->op == TCCIR_OP_FUNCPARAMVAL && (call = gb_call(c, src2, &call_id, &k)) && call->borrows &&
          (k -= call->implicit) >= 0 && k < 32 && ((call->borrows >> k) & 1))
      {
        uint64_t o = gb_value(c, src1);
        if ((c->callorig[call_id] | o) != c->callorig[call_id])
          c->callorig[call_id] |= o, changed = 1;
      }
      IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
      if (irop_is_none(dest) || !irop_dest_defines_vreg(dest))
        continue;
      int32_t dv = irop_get_vreg(dest);
      int pos = gb_temp_pos(c, dv), kv = -1;
      if (pos >= 0)
      {
        if (c->tform[pos].s)
          continue; /* an address in a global: gb_addr */
        if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD)
        {
          int o = gb_owner_value(c, src1);
          if (o >= 0 && src1.is_lval)
            c->tload[pos] = (int8_t)(o + 1);
          /* loaded through a pointer that is one owner's address: its value */
          else if (src1.is_lval && irop_get_tag(src1) == IROP_TAG_VREG)
          {
            int ap = gb_temp_pos(c, irop_get_vreg(src1));
            uint64_t m = ap >= 0 ? c->taddr[ap] : 0;
            if (m && !(m & (m - 1)))
              for (int b = 0; b < c->no; b++)
                if (m == 1ull << b)
                  c->tload[pos] = (int8_t)(b + 1);
          }
        }
        /* an owner's address, whatever the temp's type says */
        if (!lt_ptr_temp(ir, dv))
        {
          uint64_t am = q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD || q->op == TCCIR_OP_ADD ||
                                q->op == TCCIR_OP_SUB
                            ? gb_addr(c, src1)
                            : 0;
          if ((c->taddr[pos] | am) != c->taddr[pos])
            c->taddr[pos] |= am, changed = 1;
          continue;
        }
      }
      else if (TCCIR_DECODE_VREG_TYPE(dv) != TCCIR_VREG_TYPE_VAR || (kv = gb_var(c, dv)) < 0)
        continue;
      uint64_t o, am;
      if (q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD)
        o = gb_value(c, src1), am = gb_addr(c, src1);
      else if (q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB)
      {
        /* pointer arithmetic: the pointer comes first (gen_op swaps it there) */
        o = gb_value(c, src1), am = gb_addr(c, src1);
        if (!o && !am && q->op == TCCIR_OP_ADD)
          o = gb_value(c, src2), am = gb_addr(c, src2);
      }
      else if (q->op == TCCIR_OP_FUNCCALLVAL && cfg->has_src2 && (call = gb_call(c, src2, &call_id, &k)))
        o = call->borrows ? c->callorig[call_id] : GB_UNKNOWN, am = 0;
      else
        o = GB_UNKNOWN, am = 0;
      uint64_t *slot = kv >= 0 ? &c->vorig[kv] : &c->torig[pos];
      uint64_t *aslot = kv >= 0 ? &c->vaddr[kv] : &c->taddr[pos];
      if ((*slot | o) != *slot)
        *slot |= o, changed = 1;
      if ((*aslot | am) != *aslot)
        *aslot |= am, changed = 1;
    }
  }
}

static int gb_seen(GbCtx *c, int key)
{
  for (int i = 0; i < c->ndone; i++)
    if (c->done[i] == key)
      return 1;
  c->done = lt_grow(c->done, c->ndone, sizeof(int32_t));
  c->done[c->ndone++] = key;
  return 0;
}

/* owner O is freed or changed at LINE: what may borrow from it is dead,
   unless it was set to null or static storage */
static void gb_kill_as(GbCtx *c, int o, int line, int only_alias)
{
  uint64_t m = c->kmask[o] & ~c->detached;
  for (int j = 0; j < c->nb; j++)
    if ((m >> j) & 1)
    {
      /* o is its owner, not one an index may make it */
      int own = !only_alias && ((c->bown[j] >> o) & 1) != 0;
      if (!((c->dead >> j) & 1))
      {
        c->kline[j] = line, c->kown[j] = o; /* where it went dead first */
        if (own)
          c->alias &= ~(1ull << j);
        else
          c->alias |= 1ull << j;
      }
      else if (own)
        c->alias &= ~(1ull << j);
    }
  c->dead |= m;
}

static void gb_kill(GbCtx *c, int o, int line)
{
  gb_kill_as(c, o, line, 0);
}

static void gb_read(GbCtx *c, IROperand op, int line)
{
  GbAddr a;
  if (!c->report || !op.is_lval || !c->dead || !gb_ref(c, op, &a))
    return;
  /* once, by the item read: the one at this address, else one it may be */
  int j = gb_borrower(c, &a), hit = -1;
  if (j >= 0 && ((c->dead >> j) & 1))
    hit = j;
  for (int k = 0; hit < 0 && k < c->nb; k++)
    if (((c->dead >> k) & 1) && gb_may_alias(&c->ba[k], &a))
      hit = k;
  if (hit < 0 || gb_seen(c, line * 8 + 7))
    return;
  tcc_warning_c(warn_lifetime)("%i:'%s' may be used after '%s', which it borrows from, was freed or changed "
                               "(line %d)",
                               line, c->bnm[j >= 0 ? j : hit], c->onm[c->kown[hit]], c->kline[hit]);
}

/* the address of owners M goes where it outlives the instruction (HOW) */
static void gb_escape(GbCtx *c, uint64_t m, int line, const char *how)
{
  for (int o = 0; c->report && o < c->no; o++)
    if (((m >> o) & 1) && c->obor[o] && !gb_seen(c, (line * GB_MAX + o) * 8 + 5))
    {
      int j = 0;
      while (j < c->nb && !((c->obor[o] >> j) & 1))
        j++;
      tcc_warning_c(warn_lifetime)("%i:the address of '%s' is %s: '%s', which borrows from it, can no longer be "
                                   "followed",
                                   line, c->onm[o], how, j < c->nb ? c->bnm[j] : "?");
    }
}

static void gb_block(GbCtx *c, int b)
{
  TCCIRState *ir = c->ir;
  IRBasicBlock *bb = &c->cfg->blocks[b];
  for (int i = bb->start_idx; i < bb->end_idx; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand dest = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    IROperand src1 = cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none();
    IROperand src2 = cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none();
    const int line = q->line_num;
    int call_id, k, o, j;
    IRLtCall *call;
    uint64_t am;
    GbAddr da;

    gb_read(c, src1, line);
    if (q->op != TCCIR_OP_FUNCPARAMVAL && q->op != TCCIR_OP_FUNCCALLVAL && q->op != TCCIR_OP_FUNCCALLVOID)
      gb_read(c, src2, line);

    /* a call that may read them sees them dead; then what its arguments
       released or changed */
    if ((q->op == TCCIR_OP_FUNCCALLVAL || q->op == TCCIR_OP_FUNCCALLVOID) && cfg->has_src2)
    {
      call_id = TCCIR_DECODE_CALL_ID(irop_get_imm64_ex(ir, src2));
      call = call_id >= 0 && call_id < ir->lt_nb_calls ? &ir->lt_calls[call_id] : NULL;
      for (j = 0; c->report && c->dead && j < c->nb; j++)
        if (((c->dead >> j) & 1) && tcc_ir_call_writes_global(lt_call_gkeep(call), c->ba[j].s) &&
            !gb_seen(c, (line * GB_MAX + j) * 8 + 1))
        {
          char callee[64];
          if (call && call->callee)
            snprintf(callee, sizeof callee, "calling '%s'", get_tok_str(call->callee, NULL));
          else
            snprintf(callee, sizeof callee, "this call");
          tcc_warning_c(warn_lifetime)("%i:'%s' borrows from '%s', which was freed or changed at line %d: set '%s' "
                                       "again (or to nullptr) before %s",
                                       line, c->bnm[j], c->onm[c->kown[j]], c->kline[j], c->bnm[j], callee);
        }
      if (call_id >= 0 && call_id < c->ncalls && c->pend[call_id])
      {
        for (o = 0; o < c->no; o++)
          if ((c->pend[call_id] >> o) & 1)
            gb_kill(c, o, line);
        c->pend[call_id] = 0;
      }
    }
    if (q->op == TCCIR_OP_FUNCPARAMVAL && (call = gb_call(c, src2, &call_id, &k)))
    {
      /* an owner handed to an owned (or drop) parameter: released by the call */
      if ((o = gb_owner_value(c, src1)) >= 0 && call->known && k - call->implicit >= 0 && k - call->implicit < 32 &&
          ((call->owned >> (k - call->implicit)) & 1))
        c->pend[call_id] |= 1ull << o;
      /* an owner's address: the callee may free or replace it, so what
         borrows from it is detached first */
      if ((am = gb_addr(c, src1)))
      {
        for (o = 0; o < c->no; o++)
          if ((am >> o) & 1)
          {
            uint64_t bad = c->kmask[o] & ~c->detached & ~c->dead;
            for (j = 0; c->report && j < c->nb; j++)
              if (((bad >> j) & 1) && !gb_seen(c, (line * GB_MAX + j) * 8 + 4))
                tcc_warning_c(warn_lifetime)("%i:'%s' points into '%s', whose address goes to %s%s%s: set it to "
                                             "nullptr (or static storage) first",
                                             line, c->bnm[j], c->onm[o], call->callee ? "'" : "a call",
                                             call->callee ? get_tok_str(call->callee, NULL) : "",
                                             call->callee ? "'" : "");
          }
        c->pend[call_id] |= am;
      }
    }
    /* moved out: into an owned destination, or returned as an owned result */
    if (ve_ostore(ir, i))
    {
      if ((o = gb_owner_value(c, src1)) >= 0)
        gb_kill(c, o, line);
      if ((o = gb_owner_value(c, src2)) >= 0)
        gb_kill(c, o, line);
    }
    if (q->op == TCCIR_OP_RETURNVALUE && c->ret_owned && (o = gb_owner_value(c, src1)) >= 0)
      gb_kill(c, o, line);
    if (q->op == TCCIR_OP_RETURNVALUE && (am = gb_addr(c, src1)))
      gb_escape(c, am, line, "returned");
    /* ... or into an owned local (`T *owned p = move(zfile);`) */
    if ((q->op == TCCIR_OP_ASSIGN || q->op == TCCIR_OP_LOAD) && !irop_is_none(dest) && irop_dest_defines_vreg(dest) &&
        TCCIR_DECODE_VREG_TYPE(irop_get_vreg(dest)) == TCCIR_VREG_TYPE_VAR && (j = gb_var(c, irop_get_vreg(dest))) >= 0 &&
        c->vown[j] && (o = gb_owner_value(c, src1)) >= 0)
      gb_kill(c, o, line);
    /* an index variable changes: a dead item it names stays dead (no store
       through the new value names the old element), a detached one may be
       another element now */
    if (!irop_is_none(dest) && irop_dest_defines_vreg(dest))
    {
      int32_t dv = irop_get_vreg(dest);
      if (TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR || TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_PARAM)
        for (j = 0; j < c->nb; j++)
          if (c->ba[j].idx == dv)
          {
            if ((c->dead >> j) & 1)
              c->lost |= 1ull << j;
            c->detached &= ~(1ull << j);
          }
    }
    if (q->op != TCCIR_OP_STORE || irop_is_none(dest) || !dest.is_lval)
      continue;
    /* a store: an owner's address stored away cannot be followed */
    if ((am = gb_addr(c, src1)))
      gb_escape(c, am, line, "stored where it outlives the call");
    /* through a pointer that may be an owner's address */
    if (irop_get_tag(dest) == IROP_TAG_VREG && !gb_ref(c, dest, &da))
    {
      int dp = gb_temp_pos(c, irop_get_vreg(dest));
      uint64_t m = dp >= 0 ? c->taddr[dp] : 0;
      int32_t dv = irop_get_vreg(dest);
      if (!m && dv >= 0 && TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_VAR && (k = gb_var(c, dv)) >= 0)
        m = c->vaddr[k];
      for (o = 0; o < c->no; o++)
        if ((m >> o) & 1)
          gb_kill(c, o, line);
      continue;
    }
    if (!gb_ref(c, dest, &da))
      continue;
    /* into an owner (its kmask holds what an index may make the same), or,
       when it is none named here, into what may be one */
    if ((o = gb_owner(c, &da)) >= 0)
      gb_kill(c, o, line);
    else
      for (o = 0; o < c->no; o++)
        if (gb_may_alias(&c->oa[o], &da))
          gb_kill_as(c, o, line, 1);
    /* into a borrower: alive again through the same address */
    if ((j = gb_borrower(c, &da)) >= 0)
    {
      uint64_t v = gb_value(c, src1);
      if (c->report && !(v & GB_PARAM) && (v & ~c->bown[j]) && !gb_seen(c, (line * GB_MAX + j) * 8 + 2))
      {
        int o0 = 0;
        while (o0 < c->no && !((c->bown[j] >> o0) & 1))
          o0++;
        if (o0 < c->no)
          tcc_warning_c(warn_lifetime)("%i:'%s' borrows from '%s': it can hold only a pointer into what '%s' owns, "
                                       "null or static storage",
                                       line, c->bnm[j], c->onm[o0], c->onm[o0]);
        else
          tcc_warning_c(warn_lifetime)("%i:'%s' borrows from its own object: it can hold only a pointer into it, "
                                       "null or static storage",
                                       line, c->bnm[j]);
      }
      /* through an index that is not one variable no store names it again */
      if (da.idx == GB_IDX_UNKNOWN)
        c->lost |= ((c->dead >> j) & 1) << j;
      if (!((c->lost >> j) & 1))
      {
        c->dead &= ~(1ull << j), c->alias &= ~(1ull << j);
        /* what died only as what this one's owner may be: either it is
           this one, alive again, or it was never touched */
        for (int k2 = 0; k2 < c->nb; k2++)
          if (((c->alias & c->dead) >> k2) & 1 && ((c->bown[j] >> c->kown[k2]) & 1) && !((c->lost >> k2) & 1) &&
              gb_may_alias(&c->ba[k2], &c->ba[j]))
            c->dead &= ~(1ull << k2), c->alias &= ~(1ull << k2);
      }
      /* null or static storage: its owners' changes leave it alone */
      if (!v && !((c->dead >> j) & 1))
        c->detached |= 1ull << j;
      else
        c->detached &= ~(1ull << j);
    }
  }

  /* leaving the function (not by a noreturn call or a trap) */
  if (c->report && c->dead && bb->num_succs == 0 && bb->end_idx > bb->start_idx)
  {
    IRQuadCompact *lq = &ir->compact_instructions[bb->end_idx - 1];
    if (lq->op == TCCIR_OP_IJUMP || lq->op == TCCIR_OP_SWITCH_TABLE || tcc_ir_cfg_instr_ends_flow(ir, lq))
      return;
    for (int j = 0; j < c->nb; j++)
      if (((c->dead >> j) & 1) && !gb_seen(c, (c->kline[j] * GB_MAX + j) * 8 + 3))
      {
        tcc_warning_c(warn_lifetime)("%i:'%s' borrows from '%s', which is freed or changed here: set '%s' again "
                                     "(or to nullptr) before '%s' returns",
                                     c->kline[j], c->bnm[j], c->onm[c->kown[j]], c->bnm[j], c->fname);
        if (c->ba[j].idx == GB_IDX_UNKNOWN || c->oa[c->kown[j]].idx == GB_IDX_UNKNOWN)
          tcc_note("%i:an element at an index that is not one variable is never the same twice: put the index in a "
                   "variable",
                   c->kline[j]);
      }
  }
}

/* per block on entry: dead, detached, lost, alias-only, then kline[], kown[] */
#define GB_W (4 + 2 * GB_MAX)

static void gb_load_state(GbCtx *c, const uint64_t *bi)
{
  c->dead = bi[0], c->detached = bi[1], c->lost = bi[2], c->alias = bi[3];
  for (int j = 0; j < GB_MAX; j++)
    c->kline[j] = (int)bi[4 + j], c->kown[j] = (int)bi[4 + GB_MAX + j];
}

static void gb_check(TCCIRState *ir, Sym *func)
{
  const int n = ir->next_instruction_index;
  if ((!yasc_ngborrows && !yasc_field_borrows(0)) || !n || !func)
    return;
  GbCtx c;
  memset(&c, 0, sizeof c);
  c.ir = ir;
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand d = cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none();
    int32_t dv;
    if (!irop_is_none(d) && irop_dest_defines_vreg(d) && (dv = irop_get_vreg(d)) >= 0 &&
        TCCIR_DECODE_VREG_TYPE(dv) == TCCIR_VREG_TYPE_TEMP && TCCIR_DECODE_VREG_POSITION(dv) >= c.ntemps)
      c.ntemps = TCCIR_DECODE_VREG_POSITION(dv) + 1;
  }
  c.tform = tcc_mallocz((c.ntemps + 1) * sizeof(GbAddr));
  c.tidx = tcc_malloc((c.ntemps + 1) * sizeof(GbIdx));
  for (int t = 0; t <= c.ntemps; t++)
    c.tidx[t].var = -1;
  c.bnm = tcc_malloc(GB_MAX * sizeof *c.bnm);
  c.onm = tcc_malloc(GB_OMAX * sizeof *c.onm);
  gb_forms(&c);
  /* the globals named here that borrow, or own what others borrow, and the
     struct elements named here */
  for (int i = 0; i < n; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *cfg = &irop_config[q->op];
    IROperand ops[3] = {cfg->has_dest ? tcc_ir_op_get_dest(ir, q) : irop_make_none(),
                        cfg->has_src1 ? tcc_ir_op_get_src1(ir, q) : irop_make_none(),
                        cfg->has_src2 ? tcc_ir_op_get_src2(ir, q) : irop_make_none()};
    /* the base of an address computation (`&arr + i * 8`) names no element:
       the temp it makes does, where it is used */
    const int base_op = q->op == TCCIR_OP_ADD || q->op == TCCIR_OP_SUB;
    for (int s = 0; s < 3; s++)
    {
      GbAddr a;
      int pos;
      if (s && base_op && !irop_is_none(ops[s]) && !ops[s].is_lval && irop_get_tag(ops[s]) == IROP_TAG_SYMREF &&
          !yasc_gborrow_of(irop_get_sym_ex(ir, ops[s])) && !yasc_gborrow_is_owner(irop_get_sym_ex(ir, ops[s])))
        continue;
      if (!gb_ref(&c, ops[s], &a))
      {
        /* an address value through a temp (`&arr[i].file` handed on) */
        if (irop_is_none(ops[s]) || ops[s].is_lval || !irop_is_vreg_value(ops[s]) ||
            (pos = gb_temp_pos(&c, irop_get_vreg(ops[s]))) < 0 || !c.tform[pos].s)
          continue;
        a = c.tform[pos];
      }
      if (yasc_gborrow_of(a.s))
        gb_add_borrower(&c, a.s);
      else if (yasc_gborrow_is_owner(a.s))
      {
        GbAddr w = {a.s, 0, GB_IDX_NONE, 0};
        gb_add_owner(&c, &w, 0, get_tok_str(a.s->v, NULL));
      }
      else if (yasc_field_borrows(0) && ((a.s->type.t & VT_BTYPE) == VT_STRUCT || (a.s->type.t & VT_ARRAY)))
        gb_walk(&c, &a);
    }
  }
  if (!c.nb)
    goto out;
  for (int j = 0; j < c.nb; j++)
    for (int o = 0; o < c.no; o++)
      if ((c.bown[j] >> o) & 1)
      {
        c.obor[o] |= 1ull << j;
        for (int o2 = 0; o2 < c.no; o2++)
          if (gb_may_alias(&c.oa[o2], &c.oa[o]))
            c.kmask[o2] |= 1ull << j;
      }
  for (int i = 0; i < ir->lt_nb_vars; i++)
  {
    IRLtVar *lv = &ir->lt_vars[i];
    if (lv->vreg >= 0 && TCCIR_DECODE_VREG_TYPE(lv->vreg) == TCCIR_VREG_TYPE_VAR && !(lv->kind & LTV_HANDLE) &&
        !lv->untracked && gb_var(&c, lv->vreg) < 0)
    {
      c.vvreg = lt_grow(c.vvreg, c.nvv, sizeof(int32_t));
      c.vown = lt_grow(c.vown, c.nvv, 1);
      c.vown[c.nvv] = (lv->kind & LTV_OWNED) != 0;
      c.vvreg[c.nvv++] = lv->vreg;
    }
  }
  c.torig = tcc_mallocz((c.ntemps + 1) * sizeof(uint64_t));
  c.taddr = tcc_mallocz((c.ntemps + 1) * sizeof(uint64_t));
  c.tload = tcc_mallocz(c.ntemps + 1);
  c.vorig = tcc_mallocz((c.nvv + 1) * sizeof(uint64_t));
  c.vaddr = tcc_mallocz((c.nvv + 1) * sizeof(uint64_t));
  c.ncalls = ir->lt_nb_calls;
  c.callorig = tcc_mallocz((c.ncalls + 1) * sizeof(uint64_t));
  c.pend = tcc_mallocz((c.ncalls + 1) * sizeof(uint64_t));
  c.ret_owned = func->type.ref && (type_yasc(&func->type.ref->type) & YASC_OWNED);
  c.fname = get_tok_str(func->v, NULL);
  gb_origins(&c);

  c.cfg = tcc_ir_cfg_build(ir);
  if (c.cfg)
  {
    tcc_ir_cfg_compute_rpo(c.cfg);
    const int nb = c.cfg->num_blocks;
    const int ncw = c.ncalls + 1;
    uint64_t *in = tcc_mallocz((size_t)nb * GB_W * sizeof(uint64_t));
    uint64_t *pend_in = tcc_mallocz((size_t)nb * ncw * sizeof(uint64_t));
    uint8_t *reached = tcc_mallocz(nb);
    reached[0] = 1;
    for (int changed = 1; changed;)
    {
      changed = 0;
      for (int r = 0; r < c.cfg->rpo_count; r++)
      {
        int b = c.cfg->rpo_order[r];
        IRBasicBlock *bb = &c.cfg->blocks[b];
        if (!reached[b])
          continue;
        gb_load_state(&c, in + (size_t)b * GB_W);
        memcpy(c.pend, pend_in + (size_t)b * ncw, (size_t)ncw * sizeof(uint64_t));
        gb_block(&c, b);
        for (int s = 0; s < bb->num_succs; s++)
        {
          int t = bb->succs[s];
          uint64_t *ti = in + (size_t)t * GB_W;
          uint64_t *tp = pend_in + (size_t)t * ncw;
          if (!reached[t])
          {
            /* the first path in: its state */
            ti[0] = c.dead, ti[1] = c.detached, ti[2] = c.lost, ti[3] = c.alias;
            for (int j = 0; j < GB_MAX; j++)
              ti[4 + j] = (uint64_t)c.kline[j], ti[4 + GB_MAX + j] = (uint64_t)c.kown[j];
            memcpy(tp, c.pend, (size_t)ncw * sizeof(uint64_t));
            reached[t] = 1, changed = 1;
            continue;
          }
          if ((ti[0] | c.dead) != ti[0])
            ti[0] |= c.dead, changed = 1;
          if ((ti[1] & c.detached) != ti[1])
            ti[1] &= c.detached, changed = 1;
          if ((ti[2] | c.lost) != ti[2])
            ti[2] |= c.lost, changed = 1;
          uint64_t ajoin = c.alias | ~c.dead;
          if ((ti[3] & ajoin) != ti[3])
            ti[3] &= ajoin, changed = 1;
          for (int j = 0; j < c.nb; j++)
            if (((c.dead >> j) & 1) && (uint64_t)c.kline[j] > ti[4 + j])
              ti[4 + j] = (uint64_t)c.kline[j], ti[4 + GB_MAX + j] = (uint64_t)c.kown[j], changed = 1;
          for (int id = 0; id < ncw; id++)
            if ((tp[id] | c.pend[id]) != tp[id])
              tp[id] |= c.pend[id], changed = 1;
        }
      }
    }
    c.report = 1;
    tcc_state->diag_noabort++;
    for (int b = 0; b < nb; b++)
      if (reached[b])
      {
        gb_load_state(&c, in + (size_t)b * GB_W);
        memcpy(c.pend, pend_in + (size_t)b * ncw, (size_t)ncw * sizeof(uint64_t));
        gb_block(&c, b);
      }
    /* nothing past the tables is followed: say so rather than pass it */
    if (c.overflow)
      tcc_warning_c(warn_lifetime)("%i:'%s' names more borrowing globals and members than the check follows (%d "
                                   "borrowers, %d owners, 64 elements): split it",
                                   ir->compact_instructions[0].line_num, c.fname, GB_MAX, GB_OMAX);
    tcc_state->diag_noabort--;
    tcc_free(in);
    tcc_free(pend_in);
    tcc_free(reached);
    tcc_ir_cfg_free(c.cfg);
  }
out:
  tcc_free(c.tform);
  tcc_free(c.tidx);
  tcc_free(c.torig);
  tcc_free(c.taddr);
  tcc_free(c.tload);
  tcc_free(c.vorig);
  tcc_free(c.vaddr);
  tcc_free(c.vvreg);
  tcc_free(c.vown);
  tcc_free(c.callorig);
  tcc_free(c.pend);
  tcc_free(c.done);
  tcc_free(c.bnm);
  tcc_free(c.onm);
}

void tcc_ir_flow_checks(TCCIRState *ir, Sym *func)
{
  /* once per function: a body compiled again (late re-optimisation at the
     end of the unit) said everything the first time */
  if (func && func->type.ref && func->type.ref->f.func_compiled)
  {
    tcc_ir_lt_free(ir);
    tcc_ir_taint_free(ir);
    tcc_ir_capi_free(ir);
    return;
  }
  /* the checks hold their scratch until they return: -fmax-errors stops
     the compile after them */
  tcc_max_errors_defer(tcc_state);
  if (ir->ab_on || ir->ab_uaf)
    tcc_ir_ab_check(ir);
  if (ir->taint_on)
    tcc_ir_taint_check(ir, func);
  if (ir->capi_on)
    tcc_ir_capi_check(ir, func);
  tcc_ir_w1c_check(ir); /* yasc register fields (regaccess.c); frees its records */
  LtCalls calls = {NULL, 0};
  if (ir->lt_on && ir->lt_nb_calls)
  {
    calls.v = tcc_malloc(ir->lt_nb_calls * sizeof(IRLtCall));
    memcpy(calls.v, ir->lt_calls, ir->lt_nb_calls * sizeof(IRLtCall));
    calls.n = ir->lt_nb_calls;
  }
  if (ir->lt_on)
  {
    /* before the lifetime check, which frees the variables' records */
    tcc_ir_view_escape_check(ir, func);
    gb_check(ir, func); /* globals that borrow from globals */
    tcc_ir_dealloc_check(ir);
    tcc_ir_restrict_check(ir);
    tcc_ir_tag_check(ir);
    tcc_ir_slot_check(ir, func);
    if (ir->un_nb_vars || ir->un_nb_aggs)
      un_note_outparams(ir);
    tcc_ir_lifetime_check(ir, func);
  }
  if (ir->un_nb_aggs)
    un_agg_check(ir, &calls);
  if (ir->un_nb_vars)
    un_check(ir, &calls);
  if ((tcc_state->warn_return_local_addr & WARN_ON) && !tcc_state->warn_none && func && func->type.ref &&
      (func->type.ref->type.t & VT_BTYPE) == VT_PTR)
    lt_return_local_check(ir, &calls);
  if (tcc_ir_dp_wanted())
    lt_dangling_check(ir, func, &calls);
  if (tcc_ir_dp_wanted() || ir->lt_on)
    lt_block_scope_check(ir, &calls);
  lt_selfwd_check(ir, &calls);
  tcc_free(calls.v);
  tcc_max_errors_stop(tcc_state);
}

/* Is any of them on?  Then a body nothing generates still wants a parse. */
int tcc_ir_flow_checks_wanted(void)
{
  TCCState *s1 = tcc_state;
  if (s1->warn_none)
    return 0;
  return ((s1->warn_lifetime & WARN_ON) && s1->nb_yasc_files) || tcc_ir_ab_active() ||
         ((s1->warn_uninitialized | s1->warn_maybe_uninitialized | s1->warn_return_local_addr |
           s1->warn_dangling_pointer | s1->warn_tainted_format) &
          WARN_ON);
}

/* ------------------------------------------------------------------------ */
/* -Wnull-dereference: memory read or written at a constant address below
 * 4096 -- null, or a member through null.  Checked twice: on the IR as the
 * frontend wrote it, where null plus an offset is still that (folded, it
 * looks like the MMIO idiom), and after optimisation, which proves more
 * pointers null.  A line is reported once. */

/* vreg -> the address it holds in the block being walked, when that is a
   null pointer plus an offset (0, &((struct S *)0)->m, ...) */
typedef struct NdMap
{
  int64_t *val;
  uint32_t *gen;
  int n[4]; /* by vreg type: VAR, TEMP, PARAM sizes */
  int base[4];
  uint32_t cur;
} NdMap;

static int nd_slot(NdMap *m, int32_t vreg)
{
  int t = TCCIR_DECODE_VREG_TYPE(vreg), pos = TCCIR_DECODE_VREG_POSITION(vreg);
  if (t < 1 || t > 3 || pos >= m->n[t])
    return -1;
  return m->base[t] + pos;
}

/* the null-based address an operand's value is: the constant 0, or a
   vreg the walk knows to hold null plus an offset */
static int nd_null(TCCIRState *ir, NdMap *m, IROperand op, int64_t *out)
{
  int32_t vreg;
  int slot;
  if (irop_is_none(op))
    return 0;
  if (irop_is_immediate(op) && !op.is_lval && irop_get_vreg(op) < 0)
  {
    *out = 0;
    return irop_get_imm64_ex(ir, op) == 0;
  }
  if ((vreg = irop_get_vreg(op)) < 0 || !irop_is_vreg_value(op) || (slot = nd_slot(m, vreg)) < 0 ||
      m->gen[slot] != m->cur)
    return 0;
  *out = m->val[slot];
  return 1;
}

void tcc_ir_null_deref_check(TCCIRState *ir)
{
  int total;
  NdMap m;
  IRCFG *cfg = tcc_ir_cfg_build(ir);
  if (!cfg)
    return;
  memset(&m, 0, sizeof m);
  m.n[TCCIR_VREG_TYPE_VAR] = ir->next_local_variable;
  m.n[TCCIR_VREG_TYPE_TEMP] = ir->next_temporary_variable;
  m.n[TCCIR_VREG_TYPE_PARAM] = ir->next_parameter;
  m.base[TCCIR_VREG_TYPE_TEMP] = m.n[TCCIR_VREG_TYPE_VAR];
  m.base[TCCIR_VREG_TYPE_PARAM] = m.base[TCCIR_VREG_TYPE_TEMP] + m.n[TCCIR_VREG_TYPE_TEMP];
  total = m.base[TCCIR_VREG_TYPE_PARAM] + m.n[TCCIR_VREG_TYPE_PARAM] + 1;
  m.val = tcc_malloc(total * sizeof(int64_t));
  m.gen = tcc_mallocz(total * sizeof(uint32_t));
  /* a variable whose address is taken can change through it (a call, a
     store): never followed */
  uint8_t *taken = tcc_mallocz(total);
  for (int i = 0; i < ir->next_instruction_index; i++)
  {
    IRQuadCompact *q = &ir->compact_instructions[i];
    const IRRegistersConfig *rc = &irop_config[q->op];
    IROperand ops[3];
    int nops = 0, slot;
    if (rc->has_dest)
      ops[nops++] = tcc_ir_op_get_dest(ir, q);
    if (rc->has_src1)
      ops[nops++] = tcc_ir_op_get_src1(ir, q);
    if (rc->has_src2)
      ops[nops++] = tcc_ir_op_get_src2(ir, q);
    for (int k = 0; k < nops; k++)
    {
      int32_t vreg = irop_get_vreg(ops[k]);
      int is_src1 = rc->has_src1 && k == rc->has_dest;
      if (!irop_is_none(ops[k]) && vreg >= 0 && (lt_is_addr(ops[k]) || (is_src1 && lt_lea_of_local(q, ops[k]))) &&
          (slot = nd_slot(&m, vreg)) >= 0)
        taken[slot] = 1;
    }
  }
  for (int v = 0; v < total - 1; v++)
    if (v < m.base[TCCIR_VREG_TYPE_TEMP] && lt_vreg_addrtaken(ir, TCCIR_ENCODE_VREG(TCCIR_VREG_TYPE_VAR, v)))
      taken[v] = 1;
  for (int b = 0; b < cfg->num_blocks; b++)
  {
    IRBasicBlock *bb = &cfg->blocks[b];
    m.cur++;
    for (int i = bb->start_idx; i < bb->end_idx; i++)
    {
      IRQuadCompact *q = &ir->compact_instructions[i];
      const IRRegistersConfig *rc = &irop_config[q->op];
      IROperand ops[3];
      int nops = 0, def = -1;
      if (q->op == TCCIR_OP_NOP)
        continue;
      if (rc->has_dest)
        ops[nops++] = tcc_ir_op_get_dest(ir, q);
      if (rc->has_src1)
        ops[nops++] = tcc_ir_op_get_src1(ir, q);
      if (rc->has_src2)
        ops[nops++] = tcc_ir_op_get_src2(ir, q);
      for (int k = 0; k < nops; k++)
      {
        IROperand op = ops[k];
        int64_t addr = 0;
        int32_t vreg;
        int slot, known = 0;
        if (irop_is_none(op) || !op.is_lval)
          continue;
        if (k == 0 && rc->has_dest && irop_dest_defines_vreg(op))
          continue;
        vreg = irop_get_vreg(op);
        /* a literal address: only 0 (any other is the MMIO idiom, *(T *)0x40) */
        if (vreg < 0 && (irop_get_tag(op) == IROP_TAG_IMM32 || irop_get_tag(op) == IROP_TAG_I64))
          addr = irop_get_imm64_ex(ir, op), known = addr == 0;
        else if (vreg >= 0 && irop_get_tag(op) == IROP_TAG_VREG && (slot = nd_slot(&m, vreg)) >= 0 &&
                 m.gen[slot] == m.cur)
          addr = m.val[slot], known = 1;
        int seen = 0;
        if (!known || addr < 0 || addr >= 4096)
          continue;
        for (int l = 0; l < ir->nd_nlines && l < 16; l++)
          seen |= ir->nd_lines[l] == (int)q->line_num;
        if (seen)
          continue;
        ir->nd_lines[ir->nd_nlines++ % 16] = q->line_num;
        tcc_warning_c(warn_null_dereference)("%i:a null pointer is dereferenced", q->line_num);
        break;
      }
      /* what the destination holds now */
      if (rc->has_dest && irop_dest_defines_vreg(ops[0]) && (def = nd_slot(&m, irop_get_vreg(ops[0]))) >= 0)
      {
        int64_t v, off;
        IROperand other = nops > 2 ? ops[2] : irop_make_none();
        if (q->op == TCCIR_OP_ASSIGN && rc->has_src1 && !taken[def] && nd_null(ir, &m, ops[1], &v))
        {
          m.val[def] = v;
          m.gen[def] = m.cur;
        }
        /* null + a constant offset: a member through null */
        else if (q->op == TCCIR_OP_ADD && rc->has_src1 && rc->has_src2 && !taken[def] && nd_null(ir, &m, ops[1], &v) &&
                 irop_is_immediate(other) && !other.is_lval && (off = irop_get_imm64_ex(ir, other)) >= 0 &&
                 off < 4096)
        {
          m.val[def] = v + off;
          m.gen[def] = m.cur;
        }
        else
          m.gen[def] = 0;
      }
    }
  }
  tcc_free(m.val);
  tcc_free(m.gen);
  tcc_free(taken);
  tcc_ir_cfg_free(cfg);
}
