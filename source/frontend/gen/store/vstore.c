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

/* vstore.c -- Assignment lowering (vstore).
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* Most chunks a small aggregate copy may take inline before it stays a
 * __aeabi_memmove call (see small_aggregate_copy_plan).  Re-measured on the
 * Zig compiler's C (70 MB) once codegen began fusing frame-slot word copies
 * into LDM/STM (94b95514), which the 2 this was first measured at predates:
 * -O2 .text 5,194,592 at 2, 5,171,632 at 3, 5,169,236 at 4 and 5,169,572 at
 * 6; -O1 5,157,884 -> 5,133,380 at 4.  Over tinycc's own 360 translation
 * units it is a wash (1,329,510 -> 1,329,470), so 4 costs nothing where the
 * copies are few and pays where they are not.  Swept again once the codegen
 * began fusing these batched runs into LDM/STM too (2e7508a0), in case that
 * was what held the ceiling down: it is not.  zig.c -O2 .text 5,015,252 at 4,
 * 5,015,268 at 5, 5,015,576 at 6, 5,018,536 at 8 -- past four words the run
 * rarely finds that many free registers, and the loads and stores it falls
 * back to are bigger than the call they replaced. */
TCC_DBG_ENV_INT(small_aggregate_copy_max_chunks, "TCC_SMALL_COPY_CHUNKS", 4)

int fe_expr_assign_depth;

/* Whether copying an object of type `t` reads or writes volatile memory: the
 * type itself, or a member or element of it, is volatile-qualified. */
static int type_has_volatile(CType *t, int depth)
{
  if (t->t & VT_VOLATILE)
    return 1;
  /* Deeper than any real type (by-value nesting cannot cycle); still errs to
   * volatile.  It was 8, which Zig's nested types exceed: every such copy then
   * marked its word accesses volatile and armed the function's volatile gate,
   * declining LDRD/STRD pairing across whole Sema functions of zig.c. */
  if (depth > 64)
    return 1;
  const int bt = t->t & VT_BTYPE;
  if (bt == VT_STRUCT && t->ref)
  {
    for (Sym *f = sym_first(t->ref); f; f = f->next)
      if (type_has_volatile(&f->type, depth + 1))
        return 1;
    return 0;
  }
  if (bt == VT_PTR && (t->t & VT_ARRAY) && t->ref)
    return type_has_volatile(&t->ref->type, depth + 1);
  return 0;
}

static int vstore_dst_may_alias(const SValue *dst)
{
  if ((dst->r & (VT_VALMASK | VT_LVAL | VT_SYM)) != (VT_LOCAL | VT_LVAL))
    return 1;
  if (dst->volatile_access || (dst->type.t & VT_VOLATILE) || type_has_volatile((CType *)&dst->type, 0))
    return 1;
  if (dst->sym)
  {
    if (dst->sym->a.addrtaken)
      return 1;
    if (dst->vr >= 0 && tcc_state->ir && tcc_ir_vreg_flag_addrtaken_get(tcc_state->ir, dst->vr))
      return 1;
    return 0;
  }
  if (dst->vr < 0)
    return 1;
  if (tcc_state->ir && tcc_ir_vreg_flag_addrtaken_get(tcc_state->ir, dst->vr))
    return 1;
  return 0;
}

static void vstore_emit_memmove_copy(SValue *dst_lval, SValue *src_lval, int size, int align, int underaligned)
{
  vpushv(dst_lval);
  vtop->type.t = VT_PTR;
  gaddrof();
  vpushv(src_lval);
  vtop->type.t = VT_PTR;
  gaddrof();
  vpushi(size);
#ifdef TCC_ARM_EABI
  if (!(align & 7) && !underaligned)
    vpush_helper_func(TOK_memmove8);
  else if (!(align & 3) && !underaligned)
    vpush_helper_func(TOK_memmove4);
  else
#endif
    vpush_helper_func(TOK_memmove);
  {
    SValue param_num;
    const int call_id = tcc_state->ir ? tcc_state->ir->next_call_id++ : 0;
    svalue_init(&param_num);
    param_num.vr = -1;
    param_num.r = VT_CONST;
    param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 0);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-3], &param_num, NULL);
    param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 1);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-2], &param_num, NULL);
    param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 2);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-1], &param_num, NULL);
    SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, 3);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &vtop[0], &call_id_sv, NULL);
    vtop -= 4;
  }
}

/* Copy aggregate lvalue *src_slot into a fresh private temporary local and
 * replace *src_slot with that temporary so later calls or aliasing writes
 * through the original lvalue cannot mutate an assignment expression's result. */
static __attribute__((noinline)) void vstore_snapshot_aggregate(SValue *src_slot, const CType *type)
{
  int align = 1;
  int size = type_size((CType *)type, &align);
  if (size <= 0 || !tcc_state->ir || nocode_wanted || NOEVAL_WANTED)
    return;

  SValue src = *src_slot;
  int tmp_align = align < 4 ? 4 : align;
  int tmp_vr;
  int tmp_loc = get_temp_local_var(size, tmp_align, &tmp_vr);

  SValue tmp_dst;
  svalue_init(&tmp_dst);
  tmp_dst.type = *type;
  tmp_dst.type.t &= ~(VT_VOLATILE | VT_CONSTANT);
  tmp_dst.r = VT_LOCAL | VT_LVAL;
  tmp_dst.vr = tmp_vr;
  tmp_dst.c.i = tmp_loc;

  const int src_kind = src.r & VT_VALMASK;
  const int src_slot_lval = (src.r & (VT_VALMASK | VT_LVAL)) == (VT_LOCAL | VT_LVAL) ||
                            (src.r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_CONST | VT_LVAL | VT_SYM);
  const int src_reg_deref = (src.r & VT_LVAL) && src_kind < VT_CONST && src.vr >= 0;

  if (!NOEVAL_WANTED && size > 0 && size <= SMALL_AGGREGATE_COPY_MAX && (src_slot_lval || src_reg_deref))
  {
    unsigned char covered[SMALL_AGGREGATE_COPY_MAX];
    int w = 0;
    int chunks = small_aggregate_copy_plan(type, size, align, src_slot_lval ? (int)src.c.i : -1, tmp_loc, &w, covered);
    if (chunks > 0 && chunks <= (w == 1 ? 8 : small_aggregate_copy_max_chunks()))
    {
      ir_emit_small_aggregate_copy(&src, src_reg_deref, &tmp_dst, 0, size, w, covered);
      *src_slot = tmp_dst;
      return;
    }
    if (!src.volatile_access && !type_has_volatile((CType *)type, 0))
    {
      chunks = small_unaligned_copy_plan(type, size, align, &w, covered);
      if (chunks > 0 && chunks <= small_aggregate_copy_max_chunks())
      {
        ir_emit_small_unaligned_copy(&src, src_reg_deref, &tmp_dst, 0, size, covered);
        *src_slot = tmp_dst;
        return;
      }
    }
  }

  if (size <= 32 && !(size & 3) && !(align & 3) && !src.underaligned && (src_slot_lval || src_reg_deref))
  {
    CType word_type = {.t = VT_INT, .ref = NULL};
    SValue src_base;
    svalue_init(&src_base);
    src_base.type.t = VT_PTR;
    src_base.vr = src.vr;
    src_base.r = 0;

    for (int off = 0; off < size; off += 4)
    {
      SValue s, tmp, d;
      svalue_init(&s);
      s.type = word_type;
      s.volatile_access = src.volatile_access;
      if (src_reg_deref && off != 0)
      {
        SValue off_imm, src_ptr;
        svalue_init(&off_imm);
        off_imm.type.t = VT_INT;
        off_imm.r = VT_CONST;
        off_imm.vr = -1;
        off_imm.c.i = off;
        svalue_init(&src_ptr);
        src_ptr.type.t = VT_PTR;
        src_ptr.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        src_ptr.r = 0;
        tcc_ir_put(tcc_state->ir, TCCIR_OP_ADD, &src_base, &off_imm, &src_ptr);
        s.r = VT_LVAL;
        s.vr = src_ptr.vr;
      }
      else
      {
        s.r = src.r;
        s.vr = src.vr;
        s.sym = src.sym;
        s.c.i = src.c.i + off;
      }
      svalue_init(&tmp);
      tmp.type = word_type;
      tmp.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
      tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, &s, NULL, &tmp);

      svalue_init(&d);
      d.type = word_type;
      d.r = VT_LOCAL | VT_LVAL;
      d.vr = tmp_vr;
      d.c.i = tmp_loc + off;
      tcc_ir_put(tcc_state->ir, TCCIR_OP_STORE, &tmp, NULL, &d);
    }
  }
  else
  {
    vstore_emit_memmove_copy(&tmp_dst, &src, size, align, src.underaligned);
  }

  *src_slot = tmp_dst;
}

static void vstore_value(void);

/* Emit a scalar/complex assignment or store from *src into *dst.
 * When keep_rvalue is set (assignment expression into a possibly aliased local),
 * prevent coalescing a TEMP rvalue into dst's variable vreg so later side effects
 * (e.g. a call through &dst) cannot mutate what the assignment evaluates to. */
static void vstore_put_assign_or_store(int op, SValue *src, SValue *dst, int keep_rvalue)
{
  int saved_prevent = 0;
  keep_rvalue = keep_rvalue && op == TCCIR_OP_ASSIGN;
  if (keep_rvalue && tcc_state->ir)
  {
    saved_prevent = tcc_state->ir->prevent_coalescing;
    tcc_state->ir->prevent_coalescing = 1;
  }
  tcc_ir_put(tcc_state->ir, op, src, NULL, dst);
  if (keep_rvalue && tcc_state->ir)
    tcc_state->ir->prevent_coalescing = saved_prevent;
  if (op == TCCIR_OP_ASSIGN && !keep_rvalue)
  {
    src->vr = dst->vr;
    src->r = 0;
  }
}

/* store vtop in lvalue pushed on stack */
/* the register type's w1c fields (each word of it), or a w1c field itself,
   of the store about to be made (vtop[-1] the destination); or a register
   struct copied into ordinary memory (vread).  NULL none.  On the heap:
   vstore is on the parser's recursion (tests/selfhost/test_parser_stack_frames.py) */
static __attribute__((noinline)) IRW1cNote *vstore_w1c_begin(void)
{
  const int dvol = (vtop[-1].type.t & VT_VOLATILE) || vtop[-1].volatile_access;
  const int svol = (vtop->r & VT_LVAL) && ((vtop->type.t & VT_VOLATILE) || vtop->volatile_access);
  if ((!dvol && !(svol && (vtop->type.t & VT_BTYPE) == VT_STRUCT)) || !tcc_warn_wanted(warn_register_access))
    return NULL;
  IRW1cNote *w = tcc_mallocz(sizeof *w);
  int a, size = type_size(&vtop[-1].type, &a), any = 0;
  w->nw = size > 4 * IR_W1C_WORDS ? IR_W1C_WORDS : size <= 4 ? 1 : (size + 3) / 4;
  for (int k = 0; k < w->nw; k++)
  {
    uint32_t fb[8];
    int ft[8], fn = 0;
    w->wmask[k] = yasc_reg_w1c_mask(&vtop[-1].type, 4 * k, fb, ft, &fn);
    for (int f = 0; f < fn && w->nf < IR_W1C_WORDS; f++)
      w->fword[w->nf] = k, w->fbits[w->nf] = fb[f], w->ftok[w->nf++] = ft[f];
    any |= w->wmask[k] != 0;
  }
  if (dvol)
  {
    uint32_t fb[8];
    int ft[8], fn = 0;
    uint32_t mb = yasc_w1c_member_of(vtop - 1, fb, ft, &fn);
    w->wmask[0] |= mb;
    for (int f = 0; f < fn && w->nf < IR_W1C_WORDS; f++)
      w->fword[w->nf] = 0, w->fbits[w->nf] = fb[f], w->ftok[w->nf++] = ft[f];
    any |= mb != 0;
  }
  else
    w->vread = 1; /* a register struct read into a local */
  if (!any)
  {
    tcc_free(w);
    return NULL;
  }
  return w;
}

static __attribute__((noinline)) void vstore_w1c_end(IRW1cNote *w, int from)
{
  TCCIRState *ir = tcc_state->ir;
  w->from = from, w->to = ir->next_instruction_index, w->line = file ? file->line_num : 0;
  tcc_ir_note_w1c(ir, w);
  tcc_free(w);
}

/* yasc, for the lifetime check: LT_RO_LOCAL when D is a plain local pointer
   (a view, not owned, regular C or a parameter) whose target is not const --
   it may take a read-only value; LT_RO_CONSTDEST when a read-only value may
   go there and nothing is ever written through it: D is memory (not a
   variable) of a pointer type whose target is const, or D is not a pointer
   at all -- what is stored there is a value, no level of which to write
   through; else 0 */
static int vstore_ro_kind(SValue *d)
{
  int is_var, q;
  if (!(d->r & VT_LVAL))
    return 0;
  is_var = (d->r & VT_VALMASK) == VT_LOCAL && d->vr >= 0 && TCCIR_DECODE_VREG_TYPE(d->vr) == TCCIR_VREG_TYPE_VAR;
  if ((d->type.t & (VT_BTYPE | VT_ARRAY)) != VT_PTR || !d->type.ref)
    return is_var ? 0 : LT_RO_CONSTDEST;
  q = type_yasc(&d->type);
  if (is_var)
    return (q & YASC_VIEW) && !(q & (YASC_OWNED | YASC_UNCHECKED)) && !(d->type.ref->type.t & VT_CONSTANT) ? LT_RO_LOCAL
                                                                                                         : 0;
  return (d->type.ref->type.t & VT_CONSTANT) ? LT_RO_CONSTDEST : 0;
}

ST_FUNC void vstore(void)
{
  /* -Wlifetime: a store into an owned pointer in memory moves what it stores
     (lifetime.c); what this store emits is recorded for it */
  TCCIRState *ir = tcc_state->ir;
  if (yasc_pp_live)
    yasc_pp_store(vtop - 1, vtop); /* a plain pointer parameter kept (plain_param.c) */
  if (yasc_sentinel_live)
    yasc_sentinel_store(); /* s[s.len] of a [:0] slice holds its zero (yasc_slices.c) */
  if (yasc_ntagged && tcc_state->yasc)
    yasc_tag_store_note(vtop - 1, vtop); /* `enum vkind k = v->k;`: switch (k) is on the tag */
  /* yasc: a borrowing struct stored where it outlives the function (a
     global, through a pointer) must be bound to static storage: another
     global, or a result that borrows(static) */
  if (tcc_state->yasc && yasc_borrowing_struct(&vtop[-1].type) && (vtop[-1].r & VT_LVAL) &&
      (vtop[-1].r & VT_VALMASK) != VT_LOCAL && (vtop[-1].r & VT_VALMASK) != VT_LLOCAL &&
      !((vtop->r & (VT_VALMASK | VT_SYM | VT_LVAL)) == (VT_CONST | VT_SYM | VT_LVAL)) && vtop->sym != &yasc_static_bound)
    tcc_yasc_rule(
        "a 'struct %s' borrows: stored here it outlives the function (it must borrow static storage)",
        get_tok_str(vtop[-1].type.ref->v & ~SYM_STRUCT, NULL));
  int owned_dst = ir && ir->lt_on &&
                  ((type_yasc(&vtop[-1].type) & YASC_OWNED) ||
                   (!yasc_borrowing_struct(&vtop[-1].type) &&
                    tcc_ir_lt_type_has_owned(&vtop[-1].type)));
  /* yasc: a register store with w1c bits -- what it writes back is checked
     (ir/regaccess.c); out of line, its fields on the heap: vstore is on the
     parser's recursion (tests/selfhost/test_parser_stack_frames.py) */
  IRW1cNote *w1c = ir && yasc_nreg && tcc_state->yasc && !nocode_wanted ? vstore_w1c_begin() : NULL;
  int field = ir && ir->lt_on ? type_borrows_field(&vtop[-1].type) : -1;
  int from = ir ? ir->next_instruction_index : 0;
  /* yasc: a read-only value into a plain local is followed, not refused; a
     store into memory whose pointer is to const may take one.  Decided by
     the dialect of the body being read: a yasc body inlined into a C caller
     (whose IR checks no lifetimes) takes it as in its own compile, where the
     check followed it */
  int ro_kind = !pp_in_c() && tcc_ir_lt_active() ? vstore_ro_kind(vtop - 1) : 0;
  const int saved_ro_ok = yasc_ro_local_ok, saved_ro_dropped = yasc_ro_dropped;
  yasc_ro_local_ok = ro_kind == LT_RO_LOCAL, yasc_ro_dropped = 0;
  vstore_value();
  if (!ro_kind || !ir->lt_on)
    ;
  else if (ro_kind == LT_RO_LOCAL && yasc_ro_dropped)
    tcc_ir_lt_note_ro(ir, from, ir->next_instruction_index, LT_RO_LOCAL);
  else if (ro_kind == LT_RO_CONSTDEST)
    tcc_ir_lt_note_ro(ir, from, ir->next_instruction_index, LT_RO_CONSTDEST);
  yasc_ro_local_ok = saved_ro_ok, yasc_ro_dropped = saved_ro_dropped;
  if (w1c)
    vstore_w1c_end(w1c, from);
  if (owned_dst)
    tcc_ir_lt_note_owned_store(ir, from, ir->next_instruction_index);
  /* ... and a store into a borrows(member) member, checked against it */
  if (field >= 0)
    tcc_ir_lt_note_field_store(ir, from, ir->next_instruction_index, field);
}

/* A local-to-local copy's snapshot of the source's constant initializer
   (vstore_value_1), freed by vstore_value.  Not a 256-byte buffer in
   vstore_value_1's frame: every store is at the deepest point of its
   expression's parse, an initializer's under the parser's recursion. */
static unsigned char *vstore_cid;

static __attribute__((noinline)) void vstore_cplx_to_cplx(int ft, int copy_underaligned, const SValue *orig_dst)
{
    int src_bt = vtop->type.t & VT_BTYPE;
    int dst_bt = ft & VT_BTYPE;
    int src_is_const = (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST;
    int dst_aliased = fe_expr_assign_depth > 0 && vstore_dst_may_alias(orig_dst);
    int dst_volatile = orig_dst->volatile_access || (orig_dst->type.t & VT_VOLATILE);
    SValue pre_temp;
    svalue_init(&pre_temp);

    /* Constant complex float/double: materialize to a temp local first,
     * then let the memcpy path below copy it to the destination.
     * We can't gaddrof() a VT_CONST complex directly.
     *
     * Fast path: when the destination is a stack local AND base types
     * match, materialize the constant directly into the destination
     * slots — skips the temp + copy entirely. */
    if (src_is_const && is_float(src_bt))
    {
      long double src_real = 0.0, src_imag = 0.0;
      int src_elem_size = CPLX_FP_ELEM_SIZE(src_bt);
      int src_total = src_elem_size * 2;

      /* Extract components from constant */
      if (src_bt == VT_FLOAT)
      {
        union
        {
          float f;
          uint32_t u;
        } r, im;
        r.u = (uint32_t)(vtop->c.i & 0xFFFFFFFF);
        im.u = (uint32_t)(vtop->c.i >> 32);
        src_real = r.f;
        src_imag = im.f;
      }
      else
        cplx_const_get(&vtop->c, src_bt, &src_real, &src_imag);

      if (src_bt == dst_bt && tcc_state->ir && !NOEVAL_WANTED && !dst_aliased &&
          (vtop[-1].r & (VT_VALMASK | VT_LVAL)) == (VT_LOCAL | VT_LVAL))
      {
        /* Direct materialization into dst — emit two scalar stores and skip
         * the convert/memcpy path entirely. */
        SValue dst_save = vtop[-1];
        vpop();        /* pop constant */
        vtop--;        /* drop dst from the stack (we own it via dst_save) */

        CType elem_type;
        elem_type.t = src_bt;
        elem_type.ref = NULL;

        /* Store real part to dst */
        {
          SValue elem_dst = dst_save;
          elem_dst.type = elem_type;
          vpushv(&elem_dst);
          CValue cv;
          memset(&cv, 0, sizeof(cv));
          if (src_bt == VT_FLOAT)
            cv.f = (float)src_real;
          else
            { if (TYPE_IS_X87_LDOUBLE(src_bt)) cv.ld = src_real; else cv.d = (double)src_real; }
          vsetc(&elem_type, VT_CONST, &cv);
          vstore();
          vpop();
        }

        /* Store imag part to dst + elem_size */
        {
          SValue elem_dst = dst_save;
          elem_dst.type = elem_type;
          elem_dst.c.i = dst_save.c.i + src_elem_size;
          vpushv(&elem_dst);
          CValue cv;
          memset(&cv, 0, sizeof(cv));
          if (src_bt == VT_FLOAT)
            cv.f = (float)src_imag;
          else
            { if (TYPE_IS_X87_LDOUBLE(src_bt)) cv.ld = src_imag; else cv.d = (double)src_imag; }
          vsetc(&elem_type, VT_CONST, &cv);
          vstore();
          vpop();
        }

        /* Push dst back as the assignment expression result */
        vpushv(&dst_save);
        return;
      }

      /* Save the constant's own complex type before the pop: afterwards
       * vtop is the destination, whose signedness may differ from the
       * source's. */
      CType src_type = vtop->type;

      /* Allocate a temp local to hold the complex constant */
      int tmp_vr;
      int tmp_loc = get_temp_local_var(src_total, src_elem_size, &tmp_vr);

      /* Replace vtop (the constant) with two scalar stores into the temp */
      vpop(); /* remove the complex constant */

      /* Store real part to temp */
      {
        CType elem_type;
        elem_type.t = src_bt;
        elem_type.ref = NULL;
        SValue tmp_dst;
        memset(&tmp_dst, 0, sizeof(tmp_dst));
        tmp_dst.type = elem_type;
        tmp_dst.r = VT_LOCAL | VT_LVAL;
        tmp_dst.vr = tmp_vr;
        tmp_dst.c.i = tmp_loc;
        vpushv(&tmp_dst);
        CValue cv;
        memset(&cv, 0, sizeof(cv));
        if (src_bt == VT_FLOAT)
          cv.f = (float)src_real;
        else
          { if (TYPE_IS_X87_LDOUBLE(src_bt)) cv.ld = src_real; else cv.d = (double)src_real; }
        vsetc(&elem_type, VT_CONST, &cv);
        vstore();
        vpop();
      }

      /* Store imag part to temp+offset */
      {
        CType elem_type;
        elem_type.t = src_bt;
        elem_type.ref = NULL;
        SValue tmp_dst;
        memset(&tmp_dst, 0, sizeof(tmp_dst));
        tmp_dst.type = elem_type;
        tmp_dst.r = VT_LOCAL | VT_LVAL;
        tmp_dst.vr = tmp_vr;
        tmp_dst.c.i = tmp_loc + src_elem_size;
        vpushv(&tmp_dst);
        CValue cv;
        memset(&cv, 0, sizeof(cv));
        if (src_bt == VT_FLOAT)
          cv.f = (float)src_imag;
        else
          { if (TYPE_IS_X87_LDOUBLE(src_bt)) cv.ld = src_imag; else cv.d = (double)src_imag; }
        vsetc(&elem_type, VT_CONST, &cv);
        vstore();
        vpop();
      }

      /* Push temp local as the new source (complex lvalue) */
      {
        SValue src_sv;
        memset(&src_sv, 0, sizeof(src_sv));
        src_sv.type = src_type; /* the constant's own complex type, saved
                                 * before the pop: the conversion below
                                 * reads the source signedness from it */
        src_sv.r = VT_LOCAL | VT_LVAL;
        src_sv.vr = tmp_vr;
        src_sv.c.i = tmp_loc;
        pre_temp = src_sv;
        vpushv(&src_sv);
      }
      /* Fall through to the memcpy path below with the temp as source */
    }

    /* Constant complex integer: materialize to a temp local first,
     * then let the memcpy path below copy it to the destination.
     * We can't gaddrof() a VT_CONST integer complex directly. */
    if (src_is_const && !is_float(src_bt))
    {
      int src_elem_size = btype_size(src_bt);
      int src_total = src_elem_size * 2;
      int shift = src_elem_size * 8;
      uint64_t packed = vtop->c.i;
      uint64_t mask = (src_bt == VT_LLONG) ? 0xFFFFFFFFFFFFFFFFULL : ((1ULL << shift) - 1);
      int64_t src_real = (int64_t)(packed & mask);
      /* A 64-bit element's imaginary part is not in the 64-bit packed value
       * (a real constant converted to complex: it is 0).  `packed >> 64` is UB
       * and on an x86 host shifted by 0, copying the real part into it. */
      int64_t src_imag = shift >= 64 ? 0 : (int64_t)((packed >> shift) & mask);

      /* Save the constant's own complex type before the pop: afterwards
       * vtop is the destination, whose signedness may differ from the
       * source's. */
      CType src_type = vtop->type;

      /* Allocate a temp local to hold the complex constant */
      int tmp_vr;
      int tmp_loc = get_temp_local_var(src_total, src_elem_size, &tmp_vr);

      /* Replace vtop (the constant) with two scalar stores into the temp */
      vpop(); /* remove the complex constant */

      /* Store real part to temp */
      {
        CType elem_type;
        elem_type.t = src_bt;
        elem_type.ref = NULL;
        SValue tmp_dst;
        memset(&tmp_dst, 0, sizeof(tmp_dst));
        tmp_dst.type = elem_type;
        tmp_dst.r = VT_LOCAL | VT_LVAL;
        tmp_dst.vr = tmp_vr;
        tmp_dst.c.i = tmp_loc;
        vpushv(&tmp_dst);
        CValue cv;
        memset(&cv, 0, sizeof(cv));
        cv.i = src_real;
        vsetc(&elem_type, VT_CONST, &cv);
        vstore();
        vpop();
      }

      /* Store imag part to temp+offset */
      {
        CType elem_type;
        elem_type.t = src_bt;
        elem_type.ref = NULL;
        SValue tmp_dst;
        memset(&tmp_dst, 0, sizeof(tmp_dst));
        tmp_dst.type = elem_type;
        tmp_dst.r = VT_LOCAL | VT_LVAL;
        tmp_dst.vr = tmp_vr;
        tmp_dst.c.i = tmp_loc + src_elem_size;
        vpushv(&tmp_dst);
        CValue cv;
        memset(&cv, 0, sizeof(cv));
        cv.i = src_imag;
        vsetc(&elem_type, VT_CONST, &cv);
        vstore();
        vpop();
      }

      /* Push temp local as the new source (complex lvalue) */
      {
        SValue src_sv;
        memset(&src_sv, 0, sizeof(src_sv));
        src_sv.type = src_type; /* the constant's own complex type, saved
                                 * before the pop: the conversion below
                                 * reads the source signedness from it */
        src_sv.r = VT_LOCAL | VT_LVAL;
        src_sv.vr = tmp_vr;
        src_sv.c.i = tmp_loc;
        pre_temp = src_sv;
        vpushv(&src_sv);
      }
      /* Fall through to the memcpy path below with the temp as source */
    }

    /* Non-lvalue complex vreg source (computed expression, e.g., a + b):
     * The value lives in a register pair, not in memory. We can't take
     * its address for memcpy. Generate a direct STORE/ASSIGN instead.
     * The backend's STORE handler already supports 64-bit pair stores. */
    if (!(vtop->r & VT_LVAL) && !src_is_const && is_float(src_bt) && src_bt == dst_bt)
    {
      int op = TCCIR_OP_STORE;
      if ((vtop[-1].r & VT_VALMASK) == VT_LOCAL && vtop[-1].vr != -1)
        op = TCCIR_OP_ASSIGN;

      /* Ensure destination type matches for a complex pair store. */
      vtop[-1].type.t = (vtop[-1].type.t & ~VT_BTYPE) | src_bt;

      vstore_put_assign_or_store(op, vtop, &vtop[-1], dst_aliased);
      vswap();
      vtop--; /* remove destination, keep assignment result */
      return;
    }

    /* If base types differ, convert component-wise into a temp first */
    if (src_bt != dst_bt)
    {
      /* Integer complex types have integer-sized parts: a `_Complex short`
       * destination put its imaginary part at offset 4, past the object. */
      int src_elem_size = is_float(src_bt) ? CPLX_FP_ELEM_SIZE(src_bt) : btype_size(src_bt);
      int dst_elem_size = is_float(dst_bt) ? CPLX_FP_ELEM_SIZE(dst_bt) : btype_size(dst_bt);
      int dst_total = dst_elem_size * 2;

      CType src_elem_type;
      src_elem_type.t = (vtop->type.t & ~VT_BTYPE & ~VT_COMPLEX) | src_bt;
      src_elem_type.ref = vtop->type.ref;

      CType dst_elem_type;
      dst_elem_type.t = (ft & ~VT_BTYPE & ~VT_COMPLEX) | dst_bt;
      dst_elem_type.ref = vtop[-1].type.ref;

      CType dst_complex_type;
      dst_complex_type.t = (ft & ~VT_BTYPE) | dst_bt; /* keeps VT_COMPLEX */
      dst_complex_type.ref = vtop[-1].type.ref;

      /* Allocate temporary for the converted complex value */
      int res_vr;
      int res_loc = get_temp_local_var(dst_total, dst_elem_size, &res_vr);

      /* Save original source */
      SValue orig_src = *vtop;
      vpop();

      /* Convert real part */
      vpushv(&orig_src);
      vtop->type = src_elem_type;
      gen_cast(&dst_elem_type);
      {
        SValue tmp_dst;
        memset(&tmp_dst, 0, sizeof(tmp_dst));
        tmp_dst.type = dst_elem_type;
        tmp_dst.r = VT_LOCAL | VT_LVAL;
        tmp_dst.vr = res_vr;
        tmp_dst.c.i = res_loc;
        vpushv(&tmp_dst);
        vswap();
        vstore();
        vpop();
      }

      /* Convert imag part */
      vpushv(&orig_src);
      {
        const int valmask = vtop->r & VT_VALMASK;
        if (valmask != VT_LOCAL && valmask != VT_CONST)
        {
          /* Register-held address or VT_LLOCAL: advance pointer to imag element */
          gaddrof();
          vtop->type = char_pointer_type;
          vpushi(src_elem_size);
          gen_op('+');
          vtop->type = src_elem_type;
          mk_pointer(&vtop->type);
          indir();
        }
        else
        {
          vtop->type = src_elem_type;
          vtop->c.i += src_elem_size;
        }
      }
      gen_cast(&dst_elem_type);
      {
        SValue tmp_dst;
        memset(&tmp_dst, 0, sizeof(tmp_dst));
        tmp_dst.type = dst_elem_type;
        tmp_dst.r = VT_LOCAL | VT_LVAL;
        tmp_dst.vr = res_vr;
        tmp_dst.c.i = res_loc + dst_elem_size;
        vpushv(&tmp_dst);
        vswap();
        vstore();
        vpop();
      }

      /* Replace source with the converted temp */
      SValue conv_src;
      memset(&conv_src, 0, sizeof(conv_src));
      conv_src.type = dst_complex_type;
      conv_src.r = VT_LOCAL | VT_LVAL;
      conv_src.vr = res_vr;
      conv_src.c.i = res_loc;
      pre_temp = conv_src;
      vpushv(&conv_src);
      /* Fall through: now src and dst have the same base type,
       * use the struct-copy path below. */
    }

    /* Same base type: use memcpy (struct-copy path).
     * Complex types are laid out as {real, imag} in memory, so
     * a byte-for-byte copy is correct. */
    {
      int complex_size, complex_align;
      complex_size = type_size(&vtop->type, &complex_align);
      if (dst_aliased && dst_volatile && pre_temp.r == 0)
      {
        CType ctype = vtop[-1].type;
        ctype.t = (ctype.t & ~VT_VOLATILE) | VT_COMPLEX;
        vstore_snapshot_aggregate(vtop, &ctype);
        pre_temp = *vtop;
      }
      /* As for structs below: the word copies are typed VT_INT, so a volatile
       * side reaches them only through the sticky bit. */
      if (type_has_volatile(&vtop[0].type, 0))
        vtop[0].volatile_access = 1;
      if (type_has_volatile(&vtop[-1].type, 0))
        vtop[-1].volatile_access = 1;
      if (tcc_state->ir && (vtop[0].volatile_access || vtop[-1].volatile_access))
        tcc_state->ir->func_has_volatile_access = 1;

      /* For small, word-aligned complex copies between stack locals,
       * expand to individual word LOAD/STORE pairs in the IR — mirrors
       * the small-struct optimization in the VT_STRUCT branch.  Skipping
       * the memmove call exposes the stores to store-load forwarding and
       * DCE, which is critical for eliminating dead complex assignments
       * (e.g. `_Complex float z = test_add(x,y);` when z is unused). */
      if (tcc_state->ir && complex_size <= 32 && !(complex_size & 3) &&
          !(complex_align & 3) &&
          (vtop[0].r & (VT_VALMASK | VT_LVAL)) == (VT_LOCAL | VT_LVAL) &&
          (vtop[-1].r & (VT_VALMASK | VT_LVAL)) == (VT_LOCAL | VT_LVAL) &&
          !NOEVAL_WANTED)
      {
        CType saved_complex_type = vtop->type;
        SValue src = vtop[0];
        SValue dst = vtop[-1];
        vtop--; /* pop src; vtop = dst (kept as result lvalue) */

        /* NRVO same-slot fast-path: when the source and destination refer
         * to the same stack slot (e.g. NRVO redirected a call's sret
         * buffer into the destination), the copy is a no-op.  Skip it. */
        if (src.c.i == dst.c.i)
        {
          vtop->type = saved_complex_type;
          if (dst_aliased)
          {
            if (pre_temp.r != 0)
              *vtop = pre_temp;
            else
              vstore_snapshot_aggregate(vtop, &saved_complex_type);
          }
          return;
        }

        CType word_type;
        word_type.t = VT_INT;
        word_type.ref = NULL;

        for (int off = 0; off < complex_size; off += 4)
        {
          SValue s, d, tmp;
          svalue_init(&s);
          s.type = word_type;
          s.r = VT_LOCAL | VT_LVAL;
          s.vr = src.vr;
          s.c.i = src.c.i + off;
          s.volatile_access = src.volatile_access;
          /* A chunk typed by the word hides the packed chain the side came
           * through; without the sticky bit svalue_to_iroperand would re-derive
           * ALIGN4_OK from the word type and unlock LDRD/STRD/LDM/STM. */
          s.underaligned = src.underaligned || ((src.c.i + off) & 3);

          svalue_init(&tmp);
          tmp.type = word_type;
          tmp.r = 0;
          tmp.vr = tcc_ir_get_vreg_temp(tcc_state->ir);

          tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, &s, NULL, &tmp);

          svalue_init(&d);
          d.type = word_type;
          d.r = VT_LOCAL | VT_LVAL;
          d.vr = dst.vr;
          d.c.i = dst.c.i + off;
          d.volatile_access = dst.volatile_access;
          d.underaligned = dst.underaligned || ((dst.c.i + off) & 3);

          tcc_ir_put(tcc_state->ir, TCCIR_OP_STORE, &tmp, NULL, &d);
        }

        vtop->type = saved_complex_type;
        if (dst_aliased)
        {
          if (pre_temp.r != 0)
            *vtop = pre_temp;
          else
            vstore_snapshot_aggregate(vtop, &saved_complex_type);
        }
        return;
      }

      /* destination */
      vpushv(vtop - 1);
      vtop->type.t = VT_PTR;
      gaddrof();
      /* source */
      vswap();
      vtop->type.t = VT_PTR;
      gaddrof();
      /* size */
      vpushi(complex_size);
#ifdef TCC_ARM_EABI
      if (!(complex_align & 3) && !copy_underaligned)
        vpush_helper_func(TOK_memmove4);
      else
#endif
        vpush_helper_func(TOK_memmove);
      {
        SValue param_num;
        const int call_id = tcc_state->ir ? tcc_state->ir->next_call_id++ : 0;
        svalue_init(&param_num);
        param_num.vr = -1;
        param_num.r = VT_CONST;

        param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 0);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-3], &param_num, NULL);
        param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 1);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-2], &param_num, NULL);
        param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 2);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-1], &param_num, NULL);

        SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, 3);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &vtop[0], &call_id_sv, NULL);
        vtop -= 4;
      }
      if (dst_aliased)
      {
        if (pre_temp.r != 0)
          *vtop = pre_temp;
        else
        {
          CType ctype = vtop->type;
          ctype.t = (ctype.t & ~VT_BTYPE & ~VT_VOLATILE) | dst_bt | VT_COMPLEX;
          vstore_snapshot_aggregate(vtop, &ctype);
        }
      }
    }
}

/* vstore_value_1's word copy to or from a register deref: SIZE bytes from
 * vtop[0] to vtop[-1], the source popped.  Out of line: its SValues would
 * otherwise sit in the frame of every nested store (the parser recursion
 * budget of tests/selfhost/test_parser_stack_frames.py). */
static __attribute__((noinline)) void vstore_copy_words_deref(int size, int dst_slot_lval)
{
  SValue src = vtop[0];
  SValue dst = vtop[-1];
  vtop--; /* pop src; vtop = dst (kept as result lvalue) */

  CType word_type;
  word_type.t = VT_INT;
  word_type.ref = NULL;

  /* Snapshot the destination pointer in its own vreg so we can compute
   * dst_ptr + off via ADD for non-zero offsets without disturbing the
   * caller's view of vtop[-1] (which we keep around as the assignment
   * result).  At off == 0 we use dst.vr directly.
   *
   * The codegen for VT_LVAL register-deref ignores c.i (it's not a
   * frame offset like VT_LOCAL).  For non-zero offsets we MUST compute
   * the address explicitly with ADD — both for src and dst when they
   * are register-deref lvalues. */
  int src_is_reg_deref = ((src.r & VT_VALMASK) < VT_CONST);

  SValue dst_base;
  memset(&dst_base, 0, sizeof(dst_base));
  dst_base.type.t = VT_PTR;
  dst_base.vr = dst.vr;
  dst_base.r = 0;

  SValue src_base;
  memset(&src_base, 0, sizeof(src_base));
  src_base.type.t = VT_PTR;
  src_base.vr = src.vr;
  src_base.r = 0;

  /* Emit all LOADs first, then all STOREs.  An interleaved LOAD/STORE
   * pattern lets a subsequent STORE through *dst_base act as an alias
   * barrier and stop store-forwarding from reaching the second LOAD
   * from the source (e.g. parameter spill slot).  Front-loading the
   * LOADs lets each load see the param/spill stores cleanly. */
  int n_words = size / 4;
  int tmp_vregs[32 / 4];
  for (int i = 0; i < n_words; ++i)
  {
    int off = i * 4;
    SValue s, tmp;
    svalue_init(&s);
    s.type = word_type;
    s.volatile_access = src.volatile_access;

    if (src_is_reg_deref && off != 0)
    {
      /* Compute src_base + off via ADD; LOAD through the new vreg.
       * c.i on a register-deref lvalue is not honored by the codegen. */
      SValue off_imm;
      svalue_init(&off_imm);
      off_imm.type.t = VT_INT;
      off_imm.r = VT_CONST;
      off_imm.vr = -1;
      off_imm.c.i = off;

      SValue src_ptr;
      svalue_init(&src_ptr);
      src_ptr.type.t = VT_PTR;
      src_ptr.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
      src_ptr.r = 0;

      tcc_ir_put(tcc_state->ir, TCCIR_OP_ADD, &src_base, &off_imm, &src_ptr);

      s.r = VT_LVAL;
      s.vr = src_ptr.vr;
      s.underaligned = src.underaligned;
    }
    else
    {
      s.r = src.r;
      s.vr = src.vr;
      s.sym = src.sym;
      s.c.i = src.c.i + off;
      s.underaligned = src.underaligned || ((src.c.i + off) & 3);
    }

    svalue_init(&tmp);
    tmp.type = word_type;
    tmp.r = 0;
    tmp.vr = tcc_ir_get_vreg_temp(tcc_state->ir);

    tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, &s, NULL, &tmp);
    tmp_vregs[i] = tmp.vr;
  }

  for (int i = 0; i < n_words; ++i)
  {
    int off = i * 4;
    SValue tmp;
    svalue_init(&tmp);
    tmp.type = word_type;
    tmp.r = 0;
    tmp.vr = tmp_vregs[i];

    SValue store_dst;
    svalue_init(&store_dst);
    store_dst.type = word_type;
    store_dst.volatile_access = dst.volatile_access;

    if (dst_slot_lval)
    {
      /* Frame slot / global: the offset rides in c.i, exactly as the
       * LOCAL/GLOBAL word-copy path above emits it.  No address
       * arithmetic, and the slot stays visible to store-load
       * forwarding and DSE. */
      store_dst.r = dst.r;
      store_dst.vr = dst.vr;
      store_dst.sym = dst.sym;
      store_dst.c.i = dst.c.i + off;
      store_dst.underaligned = dst.underaligned || ((dst.c.i + off) & 3);
    }
    else
    {
      SValue dst_ptr;
      if (off == 0)
      {
        dst_ptr = dst_base;
      }
      else
      {
        SValue off_imm;
        svalue_init(&off_imm);
        off_imm.type.t = VT_INT;
        off_imm.r = VT_CONST;
        off_imm.vr = -1;
        off_imm.c.i = off;

        svalue_init(&dst_ptr);
        dst_ptr.type.t = VT_PTR;
        dst_ptr.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        dst_ptr.r = 0;

        tcc_ir_put(tcc_state->ir, TCCIR_OP_ADD, &dst_base, &off_imm, &dst_ptr);
      }

      store_dst.r = VT_LVAL;
      store_dst.vr = dst_ptr.vr;
      store_dst.underaligned = dst.underaligned;
    }

    tcc_ir_put(tcc_state->ir, TCCIR_OP_STORE, &tmp, NULL, &store_dst);
  }
}

static __attribute__((noinline)) void vstore_value_1(void);

static void vstore_value(void)
{
  unsigned char *outer = vstore_cid; /* a store vstore_value_1 makes nests */
  vstore_cid = NULL;
  vstore_value_1();
  tcc_free(vstore_cid);
  vstore_cid = outer;
}

static __attribute__((noinline)) void vstore_value_1(void)
{
  int sbt, dbt, ft, r, size, align, bit_size, bit_pos, delayed_cast;
  if (vtop[-1].type.t & VT_RODATA_REL)
    rodata_rel_store_error();
  /* -fsanitize=null,alignment handlers: the check of the destination's
     pointer reports a store */
  if (tcc_state->sanitize & (SAN_NULL | SAN_ALIGN))
    ubsan_access_kind(&vtop[-1], UBSAN_STORE);
#ifdef CONFIG_TCC_BCHECK
  /* -b: a scalar's destination and source are checked here (a struct copy
     checks both before it takes their addresses, below) */
  if ((vtop[-1].type.t & VT_BTYPE) != VT_STRUCT)
  {
    if (vtop->r & VT_MUSTBOUND)
      gbound();
    if (vtop[-1].r & VT_MUSTBOUND)
    {
      vswap();
      gbound();
      vswap();
    }
  }
#endif
  /* A byte-reversed (big-endian scalar_storage_order) member is read through
     gv() and written by sso_store_reversed(), never copied as raw memory. */
  if ((vtop->r & VT_LVAL) && vtop->sso_reversed)
    gv(RC_TYPE(vtop->type.t));
  if ((vtop[-1].r & VT_LVAL) && vtop[-1].sso_reversed)
  {
    sso_store_reversed();
    return;
  }
  SValue orig_src = *vtop;
  SValue orig_dst = vtop[-1];
  /* Either side reached through a packed member (or a misaligned offset) may
   * sit at any address, whatever its type's alignment says: such a copy must
   * not name the word-aligned __aeabi_memmove4/8, whose contract -- and the
   * backend's inline LDM/STM expansion of it -- needs aligned pointers. */
  const int copy_underaligned = orig_src.underaligned || orig_dst.underaligned;
  (void)copy_underaligned; /* read by the TCC_ARM_EABI memmove4/8 choice only */

  /* Eagerly snapshot source const_init_data before gaddrof in the memmove
   * path invalidates it.  Used at vstore_done to propagate through struct
   * copies. */
  /* The snapshot is on the heap only when taken (vstore_cid), and vstore_value
   * frees it whichever way this returns: vstore has many early-return /
   * branch exits (complex, bitfield, scalar, void) that bypass the
   * vstore_done consumer below.  Both consumers -- the memcpy into
   * dst_sym->const_init_data and attach_const_init_to_temp -- copy the bytes
   * rather than retain the pointer. */
  int vstore_src_cid_size = 0;
  if ((orig_src.r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_LOCAL | VT_LVAL) &&
      (orig_dst.r & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_LOCAL | VT_LVAL))
  {
    int src_size = type_size(&vtop->type, &(int){0});
    unsigned char *sd = find_sv_const_init(&orig_src, src_size);
    if (sd && src_size > 0 && src_size <= 256)
    {
      vstore_cid = tcc_malloc(src_size);
      memcpy(vstore_cid, sd, src_size);
      vstore_src_cid_size = src_size;
    }
  }

  /* Invalidate captured const_init_data for any tracked local sym whose
   * frame range overlaps the destination of this store. Catches direct
   * writes like `m[3] = x`; writes through derived pointers are not
   * tracked here, so const_init_data must be consumed eagerly by callers
   * before the variable's address escapes. */
  if ((vtop[-1].r & (VT_VALMASK | VT_LVAL)) == (VT_LOCAL | VT_LVAL))
  {
    int dst_off = (int)vtop[-1].c.i;
    int dst_align;
    int dst_size = type_size(&vtop[-1].type, &dst_align);
    Sym *s;
    for (s = local_stack; s; s = s->prev)
    {
      SymLocalFacts *f = sym_facts_peek(s);
      if (!f || !f->const_init_data || !f->const_init_valid)
        continue;
      if (f->const_init_in_progress)
        continue;
      int base = (int)s->c;
      if (dst_off + dst_size > base && dst_off < base + f->const_init_size)
      {
        f->const_init_valid = 0;
      }
    }
  }

  /* Track writes to static-storage globals so that inline-eval can decide
   * whether `*&g` in a callee body may fold to the initializer. Two cases
   * poison a sym g for future folds:
   *   (a) a direct store whose lvalue still carries VT_SYM → g
   *   (b) &g is stored into a non-const pointer lvalue — the pointer
   *       could later be used to write g indirectly. */
  if (!nocode_wanted)
  {
    if ((vtop[-1].r & VT_SYM) && vtop[-1].sym && (vtop[-1].r & VT_VALMASK) == VT_CONST)
      vtop[-1].sym->a.possibly_written = 1;
    if ((vtop->r & (VT_VALMASK | VT_SYM | VT_LVAL)) == (VT_CONST | VT_SYM) && vtop->sym &&
        (vtop[-1].type.t & VT_BTYPE) == VT_PTR)
    {
      CType *pointed = pointed_type(&vtop[-1].type);
      if (pointed && !(pointed->t & VT_CONSTANT))
        vtop->sym->a.possibly_written = 1;
    }
  }

  ft = vtop[-1].type.t;
  sbt = vtop->type.t & VT_BTYPE;
  dbt = ft & VT_BTYPE;

  if (IS_BITINT_WIDE(vtop->type.t))
    wide_bitint_materialize();
  verify_assign_cast(&vtop[-1].type);
  if (IS_BITINT_WIDE(vtop->type.t) || IS_BITINT_WIDE(vtop[-1].type.t))
  {
    /* A wide conversion changes the value category (scalar <-> aggregate).
     * Do it before selecting the store path; sbt/dbt were captured above. */
    gen_cast(&vtop[-1].type);
    ft = vtop[-1].type.t;
    sbt = vtop->type.t & VT_BTYPE;
    dbt = ft & VT_BTYPE;
  }

  /* If destination is complex but source is not, cast source to complex first
   * so the complex store path below handles both components (real + imag). */
  if ((ft & VT_COMPLEX) && !(vtop->type.t & VT_COMPLEX))
    gen_cast(&vtop[-1].type);

  /* Complex-to-complex assignment: outlined so `vstore_value_1` keeps its
   * stack frame under the parser recursion budget. */
  if ((ft & VT_COMPLEX) && (vtop->type.t & VT_COMPLEX))
  {
    vstore_cplx_to_cplx(ft, copy_underaligned, &orig_dst);
    return;
  }

  if (sbt == VT_STRUCT)
  {
    /* if structure, only generate pointer */
    /* structure assignment : generate memcpy */
    int has_vla = struct_has_vla_member(&vtop->type);
    CType saved_struct_type = vtop->type; /* save before gaddrof destroys it */
    int struct_dst_aliased = fe_expr_assign_depth > 0 && !has_vla && vstore_dst_may_alias(&orig_dst);
    int struct_dst_volatile = (orig_dst.type.t & VT_VOLATILE) || orig_dst.volatile_access ||
                              type_has_volatile(&vtop[-1].type, 0);
    SValue struct_pre_temp;
    svalue_init(&struct_pre_temp);
    if (struct_dst_aliased && struct_dst_volatile)
    {
      vstore_snapshot_aggregate(vtop, &saved_struct_type);
      struct_pre_temp = *vtop;
    }
    size = type_size(&vtop->type, &align);
    /* The inline copies below lower the struct to word LOADs/STOREs typed by
     * the WORD, which says nothing about volatility; a volatile side (the
     * struct qualified, or holding a volatile member) has to reach every one of
     * them through the sticky bit, or `struct S t = *vs; return t.a;` keeps
     * only the word it uses.  Copying a volatile object accesses all of it. */
    if (type_has_volatile(&vtop[0].type, 0))
      vtop[0].volatile_access = 1;
    if (type_has_volatile(&vtop[-1].type, 0))
      vtop[-1].volatile_access = 1;
    /* A copy that becomes a memmove call has no volatile lvalue operand to arm
     * the per-function gate (func_has_volatile_access) -- arm it here, or every
     * pass asking about the call's arguments hears "not volatile". */
    if (tcc_state->ir && (vtop[0].volatile_access || vtop[-1].volatile_access))
      tcc_state->ir->func_has_volatile_access = 1;
#ifdef CONFIG_TCC_BCHECK
    /* -b: both sides checked for the whole struct (gbound: __bound_check, or
       a __bound_ptr_indirN of its size) before any of the copies below */
    if (vtop->r & VT_MUSTBOUND)
      gbound();
    if (vtop[-1].r & VT_MUSTBOUND)
    {
      vswap();
      gbound();
      vswap();
    }
#endif

    /* Self-copy elision: source and destination are the same register-deref
     * lvalue (same address vreg, same offset).  This is the post-call copy of
     * a register-deref NRVO claim (`local.field = sret_call(...)`), where the
     * call already wrote its result directly through the destination address —
     * making the copy a no-op.  Also catches genuine struct self-assignment.
     * Placed before the size-gated inline-copy paths so it applies to any
     * struct size. */
    if (tcc_state->ir && !NOEVAL_WANTED &&
        (vtop[0].r & VT_LVAL) && (vtop[0].r & VT_VALMASK) < VT_CONST &&
        (vtop[-1].r & VT_LVAL) && (vtop[-1].r & VT_VALMASK) < VT_CONST &&
        vtop[0].vr >= 0 && vtop[0].vr == vtop[-1].vr &&
        vtop[0].c.i == vtop[-1].c.i)
    {
      vtop--; /* pop src; vtop = dst (kept as result lvalue) */
      vtop->type = saved_struct_type;
      goto vstore_done;
    }

    if (tcc_state->ir && !has_vla && !NOEVAL_WANTED &&
        ir_emit_small_padded_local_copy(&vtop[0], &vtop[-1], &saved_struct_type, size, align))
    {
      vtop--;
      vtop->type = saved_struct_type;
      goto vstore_done;
    }

    /* For small struct copies between stack locals/globals, expand to scalar
     * LOAD/STORE pairs in the IR.  This makes the stores visible to the
     * optimizer (store-load forwarding, constant propagation, DCE) instead of
     * hiding them behind an opaque memmove call.  Keep the existing word-copy
     * case, and only add a narrow path for packed 2-byte single-field
     * local-to-local wrappers; broader non-word copies can perturb
     * return-in-register and global bitfield cases where later passes still
     * prefer the memmove form. */
#define IS_GLOBAL_LVAL(r) \
  (((r) & (VT_VALMASK | VT_LVAL | VT_SYM)) == (VT_CONST | VT_LVAL | VT_SYM))
#define IS_LOCAL_LVAL(r) \
  (((r) & (VT_VALMASK | VT_LVAL)) == (VT_LOCAL | VT_LVAL))
    int is_vec_small = (vtop->type.t & VT_VECTOR) && (size == 1 || size == 2);
    /* Single-element vector results from gen_op_vector are rvalues in a
     * vreg.  Accept them as a source here so we can emit a direct STORE
     * to the dst lvalue without spilling through a temp slot. */
    int src_is_vec_rvalue = is_vec_small &&
                            (vtop[0].r & VT_LVAL) == 0 &&
                            ((vtop[0].r & VT_VALMASK) < VT_CONST) &&
                            vtop[0].vr >= 0;
    int is_local_copy = (IS_LOCAL_LVAL(vtop[0].r) || src_is_vec_rvalue) &&
                         IS_LOCAL_LVAL(vtop[-1].r);
    int is_global_copy = IS_GLOBAL_LVAL(vtop[0].r) && IS_GLOBAL_LVAL(vtop[-1].r);
    /* Mixed global<->local word copies (`struct y = global;` and the reverse)
     * are the dominant struct-init idiom.  Expanding them to scalar LOAD/STORE
     * (instead of an opaque memmove) exposes the bytes to store-load forwarding
     * and DSE, which lets the optimizer fold a copied-then-field-read aggregate
     * directly into the field access.  Restricted to the word-aligned path
     * below (the size==1/2 narrow paths stay local-only). */
    int is_mixed_copy =
        (IS_GLOBAL_LVAL(vtop[0].r) && IS_LOCAL_LVAL(vtop[-1].r)) ||
        (IS_LOCAL_LVAL(vtop[0].r) && IS_GLOBAL_LVAL(vtop[-1].r));
    /* Mixed copies are only a win when the inline LOAD/STOREs are no larger
     * than the memmove call they replace (~4 insns) AND/OR the optimizer can
     * forward+DCE them.  Beyond two words the inline form just bloats code
     * that a memmove handled in one call (e.g. structret's 24-byte structs),
     * so cap mixed copies at 8 bytes.  Local/global copies keep their
     * previously-tuned wider limits. */
    int mixed_limit = struct_has_bitfield_member(&vtop->type) ? 16 : 4;
    int size_limit = is_local_copy ? 64 : (is_mixed_copy ? mixed_limit : 32);
    if (tcc_state->ir && !has_vla && size > 0 && size <= size_limit &&
        ((!(size & 3) && !(align & 3)) ||
         (size == 2 && (align == 1 || is_vec_small) &&
          (struct_is_single_2byte_scalar_member(&vtop->type) || is_vec_small) &&
          !((vtop[0].c.i | vtop[-1].c.i) & 1) &&
          is_local_copy) ||
         /* Packed all-bitfield struct that fits one 2- or 4-byte storage unit:
          * copy as a single (possibly unaligned) halfword/word whose width
          * matches how the bitfields are read back.  Allow mixed global<->local
          * (the `struct y = global;` init and the identity-`retme` round-trip
          * in the 20040709 bitfield idiom): exposing the value to store-load
          * forwarding is what lets the downstream bitfield insert/extract fold
          * collapse the whole copy.  Offsets must be aligned to the access
          * width so the half/word access stays in-bounds of its slot. */
         (size == 2 && align == 1 &&
          struct_is_small_bitfield_word(&vtop->type) &&
          !((vtop[0].c.i | vtop[-1].c.i) & 1) &&
          (is_local_copy || is_mixed_copy)) ||
         (size == 4 && align == 1 &&
          struct_is_small_bitfield_word(&vtop->type) &&
          !((vtop[0].c.i | vtop[-1].c.i) & 3) &&
          (is_local_copy || is_mixed_copy)) ||
         (size == 1 && align == 1 &&
          (struct_is_single_1byte_scalar_member(&vtop->type) || is_vec_small) &&
          is_local_copy)) &&
        (is_local_copy || is_global_copy || is_mixed_copy) &&
        !NOEVAL_WANTED)
    {
      SValue src = vtop[0];
      SValue dst = vtop[-1];
      vtop--; /* pop src; vtop = dst (kept as result lvalue) */

      /* NRVO same-slot fast-path (locals only): src and dst at the
       * same stack offset means the call already wrote into dst. */
      if ((src.r & VT_VALMASK) == VT_LOCAL &&
          (dst.r & VT_VALMASK) == VT_LOCAL && src.c.i == dst.c.i)
      {
        vtop->type = saved_struct_type;
        goto vstore_done;
      }

      if ((size == 1 || size == 2) && align == 1)
      {
        SValue d, tmp;
        CType copy_type;

        copy_type.ref = NULL;
        copy_type.t = (size == 1 ? VT_BYTE : VT_SHORT) | VT_UNSIGNED;

        svalue_init(&tmp);
        tmp.type = copy_type;
        tmp.r = 0;

        if (src_is_vec_rvalue)
        {
          /* Value already in src.vr — emit STORE directly. */
          tmp.vr = src.vr;
        }
        else
        {
          SValue s;
          svalue_init(&s);
          s.type = copy_type;
          s.r = src.r;
          s.vr = src.vr;
          s.sym = src.sym;
          s.c.i = src.c.i;
          s.volatile_access = src.volatile_access;
          tmp.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
          tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, &s, NULL, &tmp);
        }

        svalue_init(&d);
        d.type = copy_type;
        d.r = dst.r;
        d.vr = dst.vr;
        d.sym = dst.sym;
        d.c.i = dst.c.i;
        d.volatile_access = dst.volatile_access;

        tcc_ir_put(tcc_state->ir, TCCIR_OP_STORE, &tmp, NULL, &d);
      }
      else
      {
        CType word_type;
        word_type.t = VT_INT;
        word_type.ref = NULL;

        for (int off = 0; off < size; off += 4)
        {
          SValue s, d, tmp;
          svalue_init(&s);
          s.type = word_type;
          s.r = src.r;
          s.vr = src.vr;
          s.sym = src.sym;
          s.c.i = src.c.i + off;
          s.volatile_access = src.volatile_access;
          /* Same sticky-mark rule as small_copy_lval: the word-typed chunk must
           * not let a packed-derived side re-derive ALIGN4_OK by its type. */
          s.underaligned = src.underaligned || ((src.c.i + off) & 3);

          svalue_init(&tmp);
          tmp.type = word_type;
          tmp.r = 0;
          tmp.vr = tcc_ir_get_vreg_temp(tcc_state->ir);

          tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, &s, NULL, &tmp);

          svalue_init(&d);
          d.type = word_type;
          d.r = dst.r;
          d.vr = dst.vr;
          d.sym = dst.sym;
          d.c.i = dst.c.i + off;
          d.volatile_access = dst.volatile_access;
          d.underaligned = dst.underaligned || ((dst.c.i + off) & 3);

          tcc_ir_put(tcc_state->ir, TCCIR_OP_STORE, &tmp, NULL, &d);
        }
      }

      vtop->type = saved_struct_type;
      goto vstore_done;
    }

    /* Parallel inline path: source is a LOCAL or GLOBAL lvalue, destination is
     * a deref-through-vreg lvalue (e.g. the LHS of `u.z = sret_call(...)` has
     * had its address captured into a vreg before the call).  Word-copy
     * through explicit ADDs on the destination vreg — like the complex sret
     * return inline copy — avoids a memmove for small word-aligned struct
     * assignments. */
#define IS_REG_DEREF_LVAL(r) \
  (((r) & VT_LVAL) && ((r) & VT_VALMASK) < VT_CONST)
/* A register deref's address is its vreg alone: svalue_to_iroperand drops
 * c.i for a vreg lvalue, as the memmove path below does.  c.i may be nonzero
 * all the same -- `*p` for a pointer loaded from a local keeps that local's
 * frame offset -- which is no displacement, so it does not keep such a copy
 * off the chunked path.  Zig's C backend reads every array through a pointer
 * local (`t20 = (T *)p; t21 = *t20;`, a [4]u8 per std.mem.readInt). */
    /* Up to 16 bytes, the point where an LDM/STM pair stops fitting the
     * scratch budget, for every shape.  A frame-slot or global SOURCE into a
     * register-deref destination used to stop at 8: an earlier store to the
     * source's own storage, at a different width than these LOADs, was
     * mis-narrowed by store forwarding (pr92618's 16-byte vector literal
     * built from scalar components) and fed stale zero-init bytes to the
     * copy.  pr92618 passes at 16 now, and the shape is zig's commonest copy:
     * `return t;` of a local 12-byte error union into the caller's sret
     * buffer, 146 __aeabi_memmove4 calls in a std.debug.print hello.
     * Only when optimizing: the word LOAD/STOREs pay off because forwarding
     * folds them; at -O0 they stay, and three of them plus their address
     * arithmetic outweigh the call (zig.c at -O0 grew 118 KB). */
    int src_reg_deref_lval = IS_REG_DEREF_LVAL(vtop[0].r);
    int dst_reg_deref_lval = IS_REG_DEREF_LVAL(vtop[-1].r);
    int dst_slot_lval = IS_LOCAL_LVAL(vtop[-1].r) || IS_GLOBAL_LVAL(vtop[-1].r);
    int slot_from_deref = dst_slot_lval && src_reg_deref_lval;
    int inline_copy_max = (TCC_OPT(tcc_state, optimize) > 0 || (dst_reg_deref_lval && src_reg_deref_lval) || slot_from_deref) ? 16 : 8;
    if (tcc_state->ir && !has_vla && size > 0 && size <= inline_copy_max &&
        !(size & 3) && !(align & 3) && !NOEVAL_WANTED &&
        ((dst_reg_deref_lval &&
          (IS_LOCAL_LVAL(vtop[0].r) || IS_GLOBAL_LVAL(vtop[0].r) ||
           src_reg_deref_lval)) ||
         slot_from_deref))
    {
      vstore_copy_words_deref(size, dst_slot_lval);

      vtop->type = saved_struct_type;
      goto vstore_done;
    }

    /* Member-wise copy for a small packed struct that holds a bitfield in a
     * 1/2/4-byte storage unit (the 20040709 idiom: `struct y = global;` and the
     * identity-`retme` round-trip).  Packed structs have align 1, so they miss
     * every word-aligned scalar-expansion path above and would memmove — which
     * hides the value from store-load forwarding.  Copy each storage unit at
     * its natural access width instead, so the copied bitfield word forwards
     * into the later read and the insert/extract fold collapses the copy.
     * Restricted to local<->local and mixed global<->local copies with a
     * word-aligned base offset (so each chunk lands naturally aligned), and to
     * structs where every member access fits a single <=4-byte unit
     * (struct_member_copy_safe — a correctness guard against partial-forwarding
     * a wider read; pure 64-bit-unit/straddling-bitfield structs stay memmove). */
    if (tcc_state->ir && !has_vla && !NOEVAL_WANTED && size > 0 && size <= 16 &&
        (align & 3) && struct_member_copy_safe(&saved_struct_type) &&
        (is_local_copy || is_mixed_copy) &&
        !((vtop[0].c.i | vtop[-1].c.i) & 3))
    {
      SValue src = vtop[0];
      SValue dst = vtop[-1];
      vtop--; /* pop src; vtop = dst (kept as result lvalue) */

      if ((src.r & VT_VALMASK) == VT_LOCAL && (dst.r & VT_VALMASK) == VT_LOCAL &&
          src.c.i == dst.c.i)
      {
        vtop->type = saved_struct_type;
        goto vstore_done;
      }

      ir_emit_struct_unit_copy(&src, &dst, &saved_struct_type, size);
      vtop->type = saved_struct_type;
      goto vstore_done;
    }
    /* Any other small aggregate between frame slots, globals and register
     * derefs: copy it as width-uniform LOAD/STORE chunks rather than a
     * __aeabi_memmove call (see small_aggregate_copy_plan).  Zig's C backend is
     * the heavy user -- every `!void` result is a 2-byte struct copied through
     * a local, and error unions and slices are written through out-pointers. */
    if (tcc_state->ir && !has_vla && !NOEVAL_WANTED && size > 0 && size <= SMALL_AGGREGATE_COPY_MAX)
    {
      int src_deref = IS_REG_DEREF_LVAL(vtop[0].r) && vtop[0].vr >= 0;
      int dst_deref = IS_REG_DEREF_LVAL(vtop[-1].r) && vtop[-1].vr >= 0;
      int src_slot = IS_LOCAL_LVAL(vtop[0].r) || IS_GLOBAL_LVAL(vtop[0].r);
      int dst_slot = IS_LOCAL_LVAL(vtop[-1].r) || IS_GLOBAL_LVAL(vtop[-1].r);
      unsigned char covered[SMALL_AGGREGATE_COPY_MAX];
      int w = 0, chunks = 0;
      if ((src_deref || src_slot) && (dst_deref || dst_slot))
        chunks = small_aggregate_copy_plan(&saved_struct_type, size, align, src_slot ? (int)vtop[0].c.i : -1,
                                           dst_slot ? (int)vtop[-1].c.i : -1, &w, covered);
      /* A byte-tiled copy (w == 1, so the type is align(1) and no wider tile
       * fits) may take up to eight chunks where a word-tiled one stays at the
       * swept ceiling above: these chunks are the Zig C backend's spelling of
       * an unaligned load (mem.readInt/eqlBytes, `t29 = (*t27)` on a u8[8]),
       * a local that exists only to be read back byte-wise.  The pieces are
       * same-width store-to-load forwardable (slfwd_post_unroll) and then
       * load_combine fuses the readback into one wide load of the SOURCE --
       * an opaque __aeabi_memmove call is never forwarded (the SSA copy_fwd
       * availability walk sees the frame slot reused by every sibling copy
       * in the loop and declines), and the kernel's streaming Wyhash paid
       * one call plus a stack round-trip per input word.  The wider ceiling
       * is still wrong for word tiles: nothing fuses those back (zig.c -O2
       * .text +4.6k at 8; at 8 bytes the byte tiles instead measured
       * kernel.c -60 B with 11 of 20 memmove sites dissolved). */
      if (chunks > 0 && chunks <= (w == 1 ? 8 : small_aggregate_copy_max_chunks()))
      {
        SValue src = vtop[0];
        SValue dst = vtop[-1];
        vtop--; /* pop src; vtop = dst (kept as result lvalue) */
        if (!(IS_LOCAL_LVAL(src.r) && IS_LOCAL_LVAL(dst.r) && src.c.i == dst.c.i))
          ir_emit_small_aggregate_copy(&src, src_deref, &dst, dst_deref, size, w, covered);
        vtop->type = saved_struct_type;
        goto vstore_done;
      }
      if ((src_deref || src_slot) && (dst_deref || dst_slot) && !vtop[0].volatile_access && !vtop[-1].volatile_access &&
          !type_has_volatile(&vtop[0].type, 0) && !type_has_volatile(&vtop[-1].type, 0))
      {
        chunks = small_unaligned_copy_plan(&saved_struct_type, size, align, &w, covered);
        if (chunks > 0 && chunks <= small_aggregate_copy_max_chunks())
        {
          SValue src = vtop[0];
          SValue dst = vtop[-1];
          vtop--; /* pop src; vtop = dst (kept as result lvalue) */
          if (!(IS_LOCAL_LVAL(src.r) && IS_LOCAL_LVAL(dst.r) && src.c.i == dst.c.i))
            ir_emit_small_unaligned_copy(&src, src_deref, &dst, dst_deref, size, covered);
          vtop->type = saved_struct_type;
          goto vstore_done;
        }
      }
    }
    /* A copy of a frame slot onto itself: `t = f();` returns f's struct through
     * the hidden result pointer straight into t's slot, then the store copies
     * t onto t -- a 96-byte __aeabi_memmove per Wyhash.hash call in Zig's
     * compiler.  The small-aggregate path above already skips this. */
    if (tcc_state->ir && !has_vla && IS_LOCAL_LVAL(vtop[0].r) && IS_LOCAL_LVAL(vtop[-1].r) &&
        vtop[0].c.i == vtop[-1].c.i && vtop[0].vr == vtop[-1].vr)
    {
      vtop--; /* pop src; vtop = dst (kept as result lvalue) */
      vtop->type = saved_struct_type;
      goto vstore_done;
    }
#undef IS_REG_DEREF_LVAL
#undef IS_LOCAL_LVAL
#undef IS_GLOBAL_LVAL

    /* Neither side volatile: the copy's source operand says so (below), and
     * ssa:copy_fwd may read the source later than the copy itself did. */
    const int copy_volatile = vtop[0].volatile_access || vtop[-1].volatile_access ||
                              type_has_volatile(&vtop[0].type, 0) || type_has_volatile(&vtop[-1].type, 0);
    /* destination, keep on stack() as result */
    vpushv(vtop - 1);
#ifdef CONFIG_TCC_BCHECK
    if (vtop->r & VT_MUSTBOUND)
      gbound(); /* check would be wrong after gaddrof() */
#endif
    if (has_vla && (vtop->r & VT_VALMASK) == VT_LOCAL)
    {
      /* VLA struct stored via pointer indirection: the stack slot
         contains a pointer to the actual data.  We load that pointer
         instead of computing its address.
         Works whether VT_LVAL is already set (normal variable reference)
         or not (e.g. from declaration context). */
      vtop->type.t = VT_PTR;
      vtop->r |= VT_LVAL;
    }
    else
    {
      vtop->type.t = VT_PTR;
      gaddrof();
    }
    /* source */
    vswap();
#ifdef CONFIG_TCC_BCHECK
    if (vtop->r & VT_MUSTBOUND)
      gbound();
#endif
    if (has_vla && (vtop->r & VT_VALMASK) == VT_LOCAL)
    {
      vtop->type.t = VT_PTR;
      vtop->r |= VT_LVAL;
    }
    else
    {
      vtop->type.t = VT_PTR;
      gaddrof();
    }

#ifdef TCC_TARGET_NATIVE_STRUCT_COPY
    if (1 && !has_vla
#ifdef CONFIG_TCC_BCHECK
        && !tcc_state->do_bounds_check
#endif
    )
    {
      gen_struct_copy(size);
    }
    else
#endif
    {
      /* type size */
      if (has_vla)
        vpush_type_size(&saved_struct_type, &align);
      else
        vpushi(size);
      /* Use memmove, rather than memcpy, as dest and src may be same: */
#ifdef TCC_ARM_EABI
      if (!(align & 7) && !copy_underaligned)
        vpush_helper_func(TOK_memmove8);
      else if (!(align & 3) && !copy_underaligned)
        vpush_helper_func(TOK_memmove4);
      else
#endif
        vpush_helper_func(TOK_memmove);
      {
        /* Stack is now: dest_lval, dest_ptr, src_ptr, size, func
         * IR uses 0-based parameter indices. */
        SValue param_num;
        const int call_id = tcc_state->ir ? tcc_state->ir->next_call_id++ : 0;
        svalue_init(&param_num);
        param_num.vr = -1;

        param_num.r = VT_CONST;
        /* memmove(dest, src, size) */
        param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 0);
        LOG_CODEGEN("FUNCPARAMVAL push: site=memmove call_id=%d param_idx=%d vtop_r=0x%x vtop_vr=%d", call_id,
                    TCCIR_DECODE_PARAM_IDX((uint32_t)param_num.c.i), vtop[-3].r, vtop[-3].vr);
        const int dst_param = tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-3], &param_num, NULL);
        param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 1);
        LOG_CODEGEN("FUNCPARAMVAL push: site=memmove call_id=%d param_idx=%d vtop_r=0x%x vtop_vr=%d", call_id,
                    TCCIR_DECODE_PARAM_IDX((uint32_t)param_num.c.i), vtop[-2].r, vtop[-2].vr);
        const int src_param = tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-2], &param_num, NULL);
        /* Both sides, so sra may still split a copy-out in a function whose
         * volatile gate is armed (Zig's relaxed atomics are volatile accesses). */
        const int copy_params[2] = {dst_param, src_param};
        for (int k = 0; k < 2 && !copy_volatile; k++)
        {
          const int pi = copy_params[k];
          if (pi < 0 || pi >= tcc_state->ir->next_instruction_index ||
              tcc_state->ir->compact_instructions[pi].op != TCCIR_OP_FUNCPARAMVAL)
            continue;
          IROperand a = tcc_ir_op_get_src1(tcc_state->ir, &tcc_state->ir->compact_instructions[pi]);
          a.aux |= IROP_AUX_NONVOLATILE;
          tcc_ir_set_src1(tcc_state->ir, pi, a);
        }
        param_num.c.i = TCCIR_ENCODE_PARAM(call_id, 2);
        LOG_CODEGEN("FUNCPARAMVAL push: site=memmove call_id=%d param_idx=%d vtop_r=0x%x vtop_vr=%d", call_id,
                    TCCIR_DECODE_PARAM_IDX((uint32_t)param_num.c.i), vtop[-1].r, vtop[-1].vr);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-1], &param_num, NULL);

        SValue call_id_sv = tcc_ir_svalue_call_id_argc(call_id, 3);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &vtop[0], &call_id_sv, NULL);
        /* Pop func + 3 args; keep the saved destination lvalue as result */
        vtop -= 4;
      }
    }
  vstore_done:
    if (struct_dst_aliased)
    {
      if (struct_pre_temp.r != 0)
        *vtop = struct_pre_temp;
      else
        vstore_snapshot_aggregate(vtop, &saved_struct_type);
    }
    /* A copy may sit under control flow (or in dead code), so it only
     * invalidates the destination's const_init_data (the overlap loop above).
     * The exception is a local's own initializer (`v4 t = a;`), which runs
     * exactly where it is parsed. */
    if (vstore_cid && !nocode_wanted)
    {
      int dst_addr = (int)orig_dst.c.i;
      for (Sym *s = local_stack; s; s = s->prev)
      {
        SymLocalFacts *f = sym_facts_peek(s);
        if (f && f->const_init_in_progress && f->const_init_data && (int)s->c == dst_addr &&
            f->const_init_size == vstore_src_cid_size)
        {
          memcpy(f->const_init_data, vstore_cid, vstore_src_cid_size);
          f->const_init_valid = 1;
          break;
        }
      }
      /* vstore_value frees vstore_cid */
    }
    ;
  }
  else if (ft & VT_BITFIELD)
  {
    /* bitfield store handling: the field's conversion was checked above;
       the stores of its storage unit below are the compiler's own */
    fe_conv_quiet++;

    /* The value of an assignment is the value stored (C11 6.5.16p3).  For an
     * ordinary field the lvalue stands in for it -- re-reading the field is
     * harmless and folds away -- but a volatile field must not be read again:
     * `REG->f = 3;` is one read-modify-write, and the statement-level discard
     * (gv_discarded_volatile) would otherwise load the lvalue left here.  Keep
     * the source instead, evaluated once, and narrow it to the field below. */
    const int bf_is_volatile =
        (ft & VT_VOLATILE) || orig_dst.volatile_access ||
        (orig_dst.sym && (orig_dst.sym->type.t & VT_VOLATILE));
    const int bf_value_from_src = !nocode_wanted && !NOEVAL_WANTED;
    /* yasc: that read-modify-write is the bug of register code -- a W1C
       flag read as 1 is written back and cleared, a write-only register is
       read, an interrupt between the two is lost.  Said once it is written
       out: read the unit into a local, change it there, store it back. */
    if (bf_is_volatile && !nocode_wanted && tcc_state->yasc && tcc_warn_wanted(warn_volatile_bitfield))
      tcc_warning_once(warn_volatile_bitfield,
                       "a bit-field store to volatile memory reads and writes back the whole unit: copy it to a "
                       "local, change it there, store it back");
    if (bf_value_from_src)
    {
      if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) != VT_CONST)
        gv(RC_TYPE(vtop->type.t));
      vdup(), vrott(3); /* src dst src */
    }
    else
      /* save lvalue as expression result (example: s.b = s.a = n;) */
      vdup(), vtop[-1] = vtop[-2];

    bit_pos = BIT_POS(ft);
    bit_size = BIT_SIZE(ft);
    const Sym *bf = vtop[-1].type.ref;
    /* remove bit field info to avoid loops */
    vtop[-1].type.t = ft & ~VT_STRUCT_MASK;

    if (dbt == VT_BOOL)
    {
      gen_cast(&vtop[-1].type);
      vtop[-1].type.t = (vtop[-1].type.t & ~VT_BTYPE) | (VT_BYTE | VT_UNSIGNED);
    }
    r = adjust_bf(vtop - 1, bit_pos, bit_size);
    /* a big-endian scalar_storage_order unit: the read-modify-write below
       loads and stores it byte-reversed */
    if (bf && bf->a.sso_be && sso_scalar_size(&vtop[-1].type))
      vtop[-1].sso_reversed = 1;
    if (dbt != VT_BOOL)
    {
      gen_cast(&vtop[-1].type);
      dbt = vtop[-1].type.t & VT_BTYPE;
    }
    if (r == VT_STRUCT)
    {
      store_packed_bf(bit_pos, bit_size);
    }
    else
    {
      unsigned long long mask = (1ULL << bit_size) - 1;
      if (dbt != VT_BOOL)
      {
        /* mask source */
        if (dbt == VT_LLONG)
          vpushll(mask);
        else
          vpushi((unsigned)mask);
        gen_op('&');
      }
      /* shift source */
      vpushi(bit_pos);
      gen_op(TOK_SHL);
      vswap();
      /* duplicate destination */
      vdup();
      vrott(3);
      /* load destination, mask and or with source */
      if (dbt == VT_LLONG)
        vpushll(~(mask << bit_pos));
      else
        vpushi(~((unsigned)mask << bit_pos));
      gen_op('&');
      gen_op('|');
      /* store result */
      vstore();
      /* ... and discard */
      vpop();
    }
    if (bf_value_from_src)
    {
      /* the kept source, as the field holds it: converted, then truncated to
       * bit_size bits and sign- or zero-extended */
      if ((ft & VT_BTYPE) == VT_BOOL)
      {
        CType bool_type = {.t = VT_BOOL};
        gen_cast(&bool_type);
      }
      else
      {
        const int is_ll = (ft & VT_BTYPE) == VT_LLONG;
        CType value_type = {.t = (is_ll ? VT_LLONG : VT_INT) | (ft & VT_UNSIGNED)};
        const int sh = (is_ll ? 64 : 32) - bit_size;
        gen_cast(&value_type);
        if (sh > 0)
        {
          vpushi(sh), gen_op(TOK_SHL);
          vpushi(sh), gen_op((ft & VT_UNSIGNED) ? TOK_SHR : TOK_SAR);
        }
      }
    }
    fe_conv_quiet--;
  }
  else if (dbt == VT_VOID)
  {
    --vtop;
    print_vstack("vstore: void");
  }
  else
  {
    /* If the source is a bitfield lvalue in IR mode, extract the bitfield
       value (SHL/SAR shifts) now — before the delayed-cast or gen_cast paths
       overwrite vtop->type with the destination type, which loses VT_BITFIELD
       and the bit position/size information needed for the extraction. */
    if (tcc_state->ir && (vtop->type.t & VT_BITFIELD))
    {
      gv(RC_INT);
      /* After extraction, vtop is a plain int value; recompute sbt. */
      sbt = vtop->type.t & VT_BTYPE;
    }

    /* optimize char/short casts.  Only a narrowing one: the delayed cast
     * later treats the value as an int (force_charshort_cast), which a
     * narrower source still in memory or in a narrow vreg is not -- a
     * `unsigned short v = uchar;` read the byte back sign-extended. */
    delayed_cast = 0;
    /* not for a bit-precise destination: the store truncates to the container,
       which is wider than the type, and the delayed cast would stop the value
       being reduced to N bits (docs/bugs/bitint-up-to-64.md) */
    if ((dbt == VT_BYTE || dbt == VT_SHORT) && is_integer_btype(sbt) &&
        !IS_BITINT(ft) &&
        !(tcc_state->ir && btype_size(sbt) < btype_size(dbt)))
    {
      if ((vtop->r & (VT_MUSTCAST | (VT_MUSTCAST << 1))) && btype_size(dbt) > btype_size(sbt))
        force_charshort_cast();
      delayed_cast = 1;
    }
    else
    {
      gen_cast(&vtop[-1].type);
    }

    // gv(RC_TYPE(dbt)); /* generate value */

    if (delayed_cast)
    {
      /* The source may still be an unloaded lvalue: its LOAD below is built
       * from the destination type, so keep the qualifier that says it is
       * volatile (as gen_cast does at `done:`). */
      if (vtop->type.t & VT_VOLATILE)
        vtop->volatile_access = 1;
      vtop->r |= BFVAL(VT_MUSTCAST, (sbt == VT_LLONG) + 1);
      // tcc_warning("deley cast %x -> %x", sbt, dbt);
      vtop->type.t = ft & VT_TYPE;
    }

    /* if lvalue was saved on stack, must read it */
    if ((vtop[-1].r & VT_VALMASK) == VT_LLOCAL)
    {
      if (tcc_state->ir)
      {
        /* IR mode: load the saved pointer value into a vreg, and keep the
         * destination as a dereferenced address (***DEREF***).
         */
        SValue ptr_location;
        memset(&ptr_location, 0, sizeof(ptr_location));
        ptr_location.type.t = VT_PTRDIFF_T;
        ptr_location.r = VT_LOCAL | VT_LVAL;
        ptr_location.c.i = vtop[-1].c.i;

        SValue loaded_ptr;
        memset(&loaded_ptr, 0, sizeof(loaded_ptr));
        loaded_ptr.type.t = VT_PTRDIFF_T;
        loaded_ptr.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, &ptr_location, NULL, &loaded_ptr);

        vtop[-1].r &= ~VT_VALMASK;
        vtop[-1].r |= VT_LVAL;
        vtop[-1].vr = loaded_ptr.vr;
        vtop[-1].c.i = 0;
        vtop[-1].sym = NULL;
      }
      else
      {
        if (!nocode_wanted)
          tcc_error("IR-only: VT_LLOCAL reload requires IR");
      }
    }

    r = vtop->r & VT_VALMASK;
    /* two word case handling :
       store second register at word + 4 (or +8 for x86-64)  */
    /* On 32-bit systems, doubles are 64-bit and need two-word handling like long long */
    int is_64bit_type = (PTR_SIZE == 4 && (dbt == VT_DOUBLE || dbt == VT_LDOUBLE || dbt == VT_LLONG)) ||
                        (PTR_SIZE == 8 && dbt == VT_LLONG);
    if (is_64bit_type)
    {
      /* IR generation: handle long long as a single 64-bit value, and always
       * emit IR STORE/ASSIGN instead of calling the backend store() twice.
       *
       * Calling backend store() here is unsafe in IR mode because register
       * allocation/spilling can turn the low bits (VT_VALMASK) into VT_LOCAL
       * (0x32), which is not a physical register.
       */
      if (tcc_state->ir)
      {
        int op = TCCIR_OP_STORE;

        /* Keep the original destination type for a 64-bit store.  The bare
         * basic type drops VT_VOLATILE, so record it on the operand first. */
        if (vtop[-1].type.t & VT_VOLATILE)
          vtop[-1].volatile_access = 1;
        vtop[-1].type.t = dbt;

        /* Match the single-word behavior: local vreg destinations use ASSIGN. */
        if ((vtop[-1].r & VT_VALMASK) == VT_LOCAL && vtop[-1].vr != -1)
          op = TCCIR_OP_ASSIGN;

        /* If source is an lvalue (memory reference), emit LOAD first to get
         * the value, so STORE doesn't try to store memory-to-memory.
         */
        if (vtop->r & VT_LVAL)
        {
          SValue load_dest;
          load_dest.type = vtop->type;
          load_dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
          load_dest.r = 0;
          load_dest.c.i = 0;
          tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, vtop, NULL, &load_dest);
          vtop->vr = load_dest.vr;
          vtop->r = 0;
        }

        tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
        vstore_put_assign_or_store(op, vtop, &vtop[-1],
                                   fe_expr_assign_depth > 0 && vstore_dst_may_alias(&orig_dst));
        /* The single-word path's bookkeeping, for integers: a size_t is a
         * long long here on LP64, and the _chk folds need its bound
         * (builtins/memmove-chk: `l` at most 4 after the loop). */
        if (dbt == VT_LLONG)
        {
          update_local_scalar_max_bound(&orig_dst, &orig_src);
          objsize_store(&orig_dst, &orig_src);
          if (objsize_ab_watch)
            objsize_ab_store(&orig_dst, &orig_src);
        }
      }
    }
    else
    {
      /* single word */
      // store(r, vtop - 1);
      int op = TCCIR_OP_STORE;
      /* Use ASSIGN only for VT_LOCAL destinations that have a valid vreg.
       * Array elements initialized via init_putv have vr=-1 and need STORE. */
      if ((vtop[-1].r & VT_VALMASK) == VT_LOCAL && vtop[-1].vr != -1)
      {
        op = TCCIR_OP_ASSIGN;
      }
      /* If source is an lvalue (memory reference), emit LOAD first to get the value.
       * This is required for correctness when both source and destination live
       * in memory (e.g. range initializer replication copies element[lo] into
       * element[lo+1..hi]).
       *
       * Previously we skipped VT_LOCAL lvalues, assuming the backend would
       * handle it implicitly; that loses the load and can store garbage/zero. */
      if (vtop->r & VT_LVAL)
      {
        /* Save the delayed char/short cast bits before clearing r.
         * BFVAL(VT_MUSTCAST, 2) uses bit 0x0200 (for long long source)
         * in addition to 0x0100 (for int source), so preserve both. */
        int saved_mustcast = vtop->r & (VT_MUSTCAST | (VT_MUSTCAST << 1));

        /* When delayed_cast is active, vtop->type was already changed to
         * the destination type (e.g. unsigned short) while the actual
         * memory being loaded is still the original source type (e.g.
         * unsigned char).  The LOAD source operand must carry the original
         * type so the backend selects the correct load width (LDRB vs
         * LDRH vs LDR).  Temporarily restore the original source type for
         * the LOAD instruction, then switch back. */
        CType saved_type;
        int restore_type = 0;
        if (delayed_cast && (sbt & VT_BTYPE) != (vtop->type.t & VT_BTYPE))
        {
          saved_type = vtop->type;
          vtop->type.t = (vtop->type.t & ~(VT_BTYPE | VT_UNSIGNED)) | (sbt & (VT_BTYPE | VT_UNSIGNED));
          restore_type = 1;
        }

        SValue load_dest;
        load_dest.type = vtop->type;
        load_dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
        load_dest.r = 0;
        load_dest.c.i = 0;
        tcc_ir_put(tcc_state->ir, TCCIR_OP_LOAD, vtop, NULL, &load_dest);

        if (restore_type)
          vtop->type = saved_type;

        vtop->vr = load_dest.vr;
        vtop->r = saved_mustcast; /* no longer an lvalue; keep delayed char/short cast */
      }
      /* If source is a VT_CMP (comparison result stored in flags), we need to
       * materialize it as a 0/1 value before storing. */
      tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
      /* In IR mode, ASSIGN is vreg-to-vreg with no implicit truncation
       * (unlike STORE which uses strb/strh).  If a delayed char/short cast
       * is pending (VT_MUSTCAST), resolve it now — after comparison results
       * have been materialized — so the vreg carries the correctly
       * wrapped value (e.g. unsigned char 0x18+0xe8 → 0x00, not 0x100).
       * Note: MUSTCAST=2 (from long long) stores in the bit above VT_MUSTCAST,
       * so check both bits. */
      /* A parameter's vreg is a register too, though the op is STORE. */
      if ((op == TCCIR_OP_ASSIGN || (vtop[-1].vr != -1 && TCCIR_DECODE_VREG_TYPE(vtop[-1].vr) == TCCIR_VREG_TYPE_PARAM)) &&
          (vtop->r & (VT_MUSTCAST | (VT_MUSTCAST << 1))))
        force_charshort_cast();
      vstore_put_assign_or_store(op, vtop, &vtop[-1],
                                 fe_expr_assign_depth > 0 && vstore_dst_may_alias(&orig_dst));

      update_local_scalar_max_bound(&orig_dst, &orig_src);
      objsize_store(&orig_dst, &orig_src); /* the allocation tracker */
      if (objsize_ab_watch)
        objsize_ab_store(&orig_dst, &orig_src); /* -Warray-bounds in loops */
    }
    vswap();
    vtop--; /* NOT vpop() because on x86 it would flush the fp stack */
    print_vstack("vstore: store");
  }
}
