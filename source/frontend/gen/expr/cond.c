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

/* cond.c -- Short-circuit && / || and the ternary conditional.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* Assuming vtop is a value used in a conditional context
   (i.e. compared with zero) return 0 if it's false, 1 if
   true and -1 if it can't be statically determined.  */
static int condition_3way(void)
{
  int c = -1;
  if (tcc_ir_codegen_cond_nonconst())
    gv(RC_INT);
  else if ((vtop->r & (VT_VALMASK | VT_LVAL)) == VT_CONST && (!(vtop->r & VT_SYM) || !vtop->sym->a.weak))
  {
    vdup();
    gen_cast_s(VT_BOOL);
    c = vtop->c.i;
    vpop();
  }
  return c;
}

void expr_landor(int op)
{
  if (objsize_ab_watch)
    objsize_branch(); /* -Warray-bounds in loops (builtin/objsize.c) */
  int t = 0, cc = 1, f = 0, i = op == TOK_LAND, c;

  /* In classic (non-IR) codegen, jump-chain sentinel is 0.
     In IR mode, jump-chain sentinel is -1 (see tcc_ir_backpatch). */
  if (tcc_state->ir != NULL)
    t = -1;

  /* Standard branch-based evaluation */
  for (;;)
  {
    c = f ? i : condition_3way();
    if (c < 0)
    {
      cc = 0;
    }
    // save_regs(1), cc = 0;
    else if (c != i)
      nocode_wanted++, f = 1;
    if (tok != op)
      break;
    if (c < 0)
    {
      // t = gvtst(i, t);
      t = tcc_ir_codegen_test_gen(tcc_state->ir, i, t);
    }
    else
      vpop();
    next();
    {
      int saved_nocode = nocode_wanted;
      /* -Wparentheses: `a || b && c` */
      if ((expr_landor_next(op)) == TOK_LAND && op == TOK_LOR)
        check_parentheses(TOK_LOR, 0, TOK_LAND);
      nocode_wanted = saved_nocode;
    }
  }

  if (cc || f)
  {
    vpop();
    vpushi(i ^ f);
    if (tcc_state->ir == NULL)
    {
      gsym(t);
    }
    else
    {
      tcc_ir_backpatch_to_here(tcc_state->ir, t);
    }
    nocode_wanted -= f;
  }
  else if (tcc_state->ir != NULL && (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
  {
    /* IR mode: the last operand is a compile-time constant but earlier
     * operands were runtime values (cc=0, f=0).
     *
     * gvtst_set() would create a synthetic VT_CMP with no real CMP
     * instruction, so whatever reads it -- a SETIF materialising the value
     * or the next JUMPIF -- takes stale flags from a prior comparison.
     *
     * The constant is the operator's neutral element here (a false one
     * sets f above), so the result is decided by the chain alone:
     *   ||  't' holds "jump-when-true" entries  -> VT_JMP
     *   &&  't' holds "jump-when-false" entries -> VT_JMPI
     *
     * && used to go through gvtst_set on the theory that the stale flags
     * happen to say "true" on the fallthrough path.  They do only when the
     * previous operand's jump was on EQ: after `!x`, whose jump is on NE,
     * the fallthrough flags say EQ and `a && !x && 1` came out 0.  The
     * self-hosted tcc hit it in frame_record's `guard` (tcc_bounds_checking
     * is the constant 0), dropping the guard byte from every frame object.
     */
    int const_val = condition_3way(); /* -0.0f is false, its bits are not */
    vpop();
    if (const_val == i)
    {
      vseti(i ? VT_JMPI : VT_JMP, t);
    }
    else
    {
      /* Not reached: a constant that decides the result sets f. */
      vpushi(const_val);
      tcc_ir_backpatch_to_here(tcc_state->ir, t);
    }
  }
  else
  {
    gvtst_set(i, t);
    // vset_VT_JMP();
  }
}

static int is_cond_bool(SValue *sv)
{
  /* Only return true for actual comparison results (VT_CMP).
   * Previously this also returned true for constants 0/1, but that caused
   * incorrect code generation for ternary expressions like `x == 0 ? 1 : 0`
   * because the optimization path would generate SETIF instructions that
   * depend on stale condition flags after unconditional branches. */
  if (sv->r == VT_CMP)
    return 1;
  return 0;
}


/* SV, an arm of a conditional, is an owned value of its own: not read from
   a variable or a member (an lvalue), nor a conditional of those */
static int cond_owned_result(const SValue *sv)
{
  return (type_yasc((CType *)&sv->type) & YASC_OWNED) && !(sv->r & VT_LVAL) && !yasc_cond_borrowed(sv);
}

/* Whether a complex conditional result must be selected as an object rather
   * than as its element scalar.  The 8-byte _Complex float can use the value
   * path; integer complex and wider floating complex cannot. */
static int cond_complex_needs_object(const CType *type)
{
  int align;
  return (type->t & VT_COMPLEX) &&
         (!is_float(type->t) || type_size(type, &align) > 8);
}

/* Store the complex constant on vtop into a fresh temp local and leave
   that local as the (lvalue) vtop, so the address-select path below can
   take its address.  vstore() unpacks a complex constant component-wise. */
/* A VLA arm decays to the pointer its frame slot holds, not to the slot's
 * address (gv's array decay takes the address of the object, which is right
 * for an array whose storage is the slot).  The same load a[i] and a cleanup
 * argument use. */
static void cond_vla_decay(void)
{
  if (!(vtop->type.t & VT_VLA) || !(vtop->r & VT_LVAL))
    return;
  SValue dest;
  svalue_init(&dest);
  dest.type = vtop->type.ref ? vtop->type.ref->type : vtop->type; /* element type */
  mk_pointer(&dest.type);                                         /* -> element pointer */
  dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
  dest.r = 0;
  tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, vtop, NULL, &dest);
  *vtop = dest;
}

static void cond_complex_const_to_temp(CType *type)
{
  int sz, al, vr, loc;
  sz = type_size(type, &al);
  loc = get_temp_local_var(sz, al > 8 ? 8 : al, &vr);
  SValue dst;
  svalue_init(&dst);
  dst.type = *type;
  dst.r = VT_LOCAL | VT_LVAL;
  dst.vr = vr;
  dst.c.i = loc;
  vpushv(&dst);
  vswap();
  vstore();
  vpop();
  vpushv(&dst);
}

/* Ternary conditional (?:) handler - extracted from expr_cond() to reduce
   stack frame size on the recursive path. Called after '?' has been seen
   and next() consumed it. */
__attribute__((noinline)) void expr_cond_ternary(void)
{
  int tt, u, r1, r2, rc, t1, t2, islv, c, g;
  SValue sv;
  CType type;
  unsigned long long false_max = 0, false_strlen = 0, true_max = 0, true_strlen = 0;
  int false_max_valid = 0, false_strlen_valid = 0, true_max_valid = 0, true_strlen_valid = 0;

  c = condition_3way();
  g = (tok == ':' && gnu_ext);
  /* -Wformat: inside a format argument each arm is a format (attr_checks.c) */
  void *fmt_arms = attr_format_capturing() ? attr_format_cond_begin() : NULL;
  tt = -1; /* -1 = no chain */
  if (!g)
  {
    if (c < 0)
    {
      tt = tcc_ir_codegen_test_gen(tcc_state->ir, 1, -1);
    }
    else
    {
      vpop();
    }
  }
  else if (c < 0)
  {
    /* needed to avoid having different registers saved in
       each branch.  A compare (or a `||` jump chain) is its value only once
       materialized as 0/1: duplicated as is, the copy named no symbol
       (`b || c < 0 ? : c`, pr68249). */
    tcc_ir_codegen_cmp_jmp_set(tcc_state->ir);
    gv_dup();
    tt = tcc_ir_codegen_test_gen(tcc_state->ir, 0, -1);
  }

  if (c == 0)
    nocode_wanted++;
  if (!g)
    gexpr();

  if ((vtop->type.t & VT_BTYPE) == VT_FUNC)
    mk_pointer(&vtop->type);
  cond_vla_decay();
  if (fmt_arms)
    attr_format_cond_arm(fmt_arms, c != 0);
  sv = *vtop; /* save value to handle it later */
  /* yasc: an arm that is an owned result (`make()`), not an owned variable,
     member or conditional of them, which the result then only borrows */
  int owned_arm = tcc_state->yasc && cond_owned_result(vtop);
  /* builtin/objsize.c: what each arm points into, for a store of the result */
  ObjHeap os_true, os_false;
  const int os_true_known = objsize_value_heap(&sv, &os_true);
  vtop--;     /* no vpop so that FP stack is not flushed */
  print_vstack("expr_cond");

  if (g)
  {
    u = tt;
  }
  else if (c < 0)
  {
    u = gjmp(-1); /* -1 = no chain */
    tcc_ir_backpatch_to_here(tcc_state->ir, tt);
  }
  else
    u = -1; /* -1 = no chain */

  if (c == 0)
    nocode_wanted--;
  if (c == 1)
    nocode_wanted++;
  skip(':');
  expr_cond();
  if (fmt_arms)
    attr_format_cond_arm(fmt_arms, c != 1);
  fe_narrow_pend_begin(&sv); /* -Wconversion: both arms, as gcc */

  if ((vtop->type.t & VT_BTYPE) == VT_FUNC)
    mk_pointer(&vtop->type);
  cond_vla_decay();
  const int os_false_known = os_true_known && objsize_value_heap(vtop, &os_false);
  if (tcc_state->yasc)
    owned_arm |= cond_owned_result(vtop);

  if (tcc_state->yasc)
    yasc_null_pair(&sv, vtop); /* `c ? p : 0`: nullptr */
  /* cast operands to correct type according to ISOC rules */
  if (!combine_types(&type, &sv, vtop, '?'))
    type_incompatibility_error(&sv.type, &vtop->type, "type mismatch in conditional expression (have '%s' and '%s')");

  if (c < 0 && is_cond_bool(vtop) && is_cond_bool(&sv))
  {
    /* optimize "if (f ? a > b : c || d) ..." for example, where normally
       "a < b" and "c || d" would be forced to "(int)0/1" first, whereas
       this code jumps directly to the if's then/else branches. */
    t1 = tcc_ir_codegen_test_gen(tcc_state->ir, 0, -1);
    t2 = gjmp(-1); /* -1 = no chain */
    tcc_ir_backpatch_to_here(tcc_state->ir, u);
    vpushv(&sv);
    /* combine jump targets of 2nd op with VT_CMP of 1st op */
    gvtst_set(0, t1);
    gvtst_set(1, t2);
    gen_cast(&type);
    //  tcc_warning("two conditions expr_cond");
    attr_format_cond_end(fmt_arms);
    return;
  }

  /* keep structs lvalue by transforming `(expr ? a : b)` to `*(expr ? &a :
    &b)` so that `(expr ? a : b).mem` does not error with "lvalue expected".
    If the condition is statically false (c == 0), the expression reduces to
    the selected operand and is already a proper lvalue, so skip this
    transformation (otherwise we'd call indir() on a non-pointer). */
  /* Complex operands that cannot be selected as one scalar take the same
   * address-select path as structs: gv() below loads only the element type,
   * so a value-select would drop the other part (or the other words) before
   * the result is copied.  The 8-byte _Complex float keeps the value path;
   * wider floating complex and integer complex use whole-object selection.
   * A constant arm has no address yet; it is materialized to a temp local in
   * the per-arm handling below. */
  {
    int cplx_obj = cond_complex_needs_object(&type);
    int false_sel = (vtop->r & VT_LVAL) ||
                    (cplx_obj && (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST);
    int true_sel = (sv.r & VT_LVAL) ||
                   (cplx_obj && (sv.r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST);
    islv = (c != 0) && false_sel && true_sel &&
           (VT_STRUCT == (type.t & VT_BTYPE) || cplx_obj);
  }

  if (c != 0)
  {
    /* Arrays must decay to pointers BEFORE gen_cast overwrites the type.
       gen_cast converts array type to pointer type but doesn't compute the
       address. If we don't decay here, the VT_ARRAY flag is lost and later
       gv() won't recognize it needs to call gaddrof().

       Note: Local arrays are stored without VT_LVAL in the symbol table
       (they decay to pointers immediately). So we check for VT_ARRAY
       regardless of VT_LVAL for locals. */
    int is_local_array = ((vtop->r & VT_VALMASK) == VT_LOCAL) && (vtop->type.t & VT_ARRAY);
    int is_lval_array = (vtop->r & VT_LVAL) && (vtop->type.t & VT_ARRAY);
    if (is_lval_array || is_local_array)
    {
      /* For local arrays without VT_LVAL, temporarily set it for gaddrof */
      if (is_local_array && !(vtop->r & VT_LVAL))
        vtop->r |= VT_LVAL;
      gaddrof();
      vtop->type.t &= ~VT_ARRAY;
    }
    gen_cast(&type);
    if (islv)
    {
      if (cond_complex_needs_object(&type) &&
          (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
        cond_complex_const_to_temp(&type);
      mk_pointer(&vtop->type);
      gaddrof();
    }
    else if (VT_STRUCT == (vtop->type.t & VT_BTYPE))
      gaddrof();
  }
  else
  {
    /* Even if the condition is a compile-time constant, the conditional
       operator's result type is determined from both operands.
       Do not reduce `0 ? a : b` to just `b`'s type; this breaks sizeof/_Generic.
       Cast the selected (false) operand to the combined result type.
       Keep struct lvalues untouched (no &/ * transformation) in this case. */
    /* Arrays must decay here too */
    if ((vtop->r & VT_LVAL) && (vtop->type.t & VT_ARRAY))
    {
      gaddrof();
      vtop->type.t &= ~VT_ARRAY;
    }
    gen_cast(&type);
  }

  /* Address-select results are pointers even when the selected object is
   * floating complex; load those addresses in the integer class. */
  rc = islv ? RC_INT : RC_TYPE(type.t);

  tt = r2 = 0;
  int false_vreg = 0; /* Save false branch vreg for IR mode */
  if (c < 0)
  {
    false_max_valid = svalue_get_conservative_max_u64(vtop, &false_max);
    false_strlen_valid = svalue_get_conservative_string_bytes_u64(vtop, &false_strlen);
    r2 = gv(rc);
    /* The true arm is copied into this vreg at the merge: it must be a
     * temporary, not a variable the arm assigned (`c ? x : (b = v)`). */
    if (tcc_state->ir && vtop->vr != -1 && TCCIR_DECODE_VREG_TYPE(vtop->vr) != TCCIR_VREG_TYPE_TEMP)
    {
      SValue copy;
      svalue_init(&copy);
      copy.type = vtop->type;
      copy.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
      if (is_float(copy.type.t))
        tcc_ir_set_float_type(tcc_state->ir, copy.vr, 1,
                              (copy.type.t & VT_BTYPE) == VT_DOUBLE || (copy.type.t & VT_BTYPE) == VT_LDOUBLE);
      else if ((copy.type.t & VT_BTYPE) == VT_LLONG)
        tcc_ir_set_llong_type(tcc_state->ir, copy.vr);
      tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, vtop, NULL, &copy);
      vtop->vr = copy.vr;
      vtop->r = 0;
    }
    false_vreg = vtop->vr; /* Save the false branch's vreg */
    tt = gjmp(-1);         /* -1 = no chain */
  }
  tcc_ir_backpatch_to_here(tcc_state->ir, u);
  if (c == 1)
    nocode_wanted--;

  /* this is horrible, but we must also convert first
     operand */
  if (c != 0)
  {
    *vtop = sv;
    /* Arrays must decay to pointers BEFORE gen_cast overwrites the type.
       Same logic as for the false branch - handle local arrays without VT_LVAL. */
    int is_local_array = ((vtop->r & VT_VALMASK) == VT_LOCAL) && (vtop->type.t & VT_ARRAY);
    int is_lval_array = (vtop->r & VT_LVAL) && (vtop->type.t & VT_ARRAY);
    if (is_lval_array || is_local_array)
    {
      /* For local arrays without VT_LVAL, temporarily set it for gaddrof */
      if (is_local_array && !(vtop->r & VT_LVAL))
        vtop->r |= VT_LVAL;
      gaddrof();
      vtop->type.t &= ~VT_ARRAY;
    }
    gen_cast(&type);
    if (islv)
    {
      if (cond_complex_needs_object(&type) &&
          (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
        cond_complex_const_to_temp(&type);
      mk_pointer(&vtop->type);
      gaddrof();
    }
    else if (VT_STRUCT == (vtop->type.t & VT_BTYPE))
      gaddrof();
  }

  if (c < 0)
  {
    true_max_valid = svalue_get_conservative_max_u64(vtop, &true_max);
    true_strlen_valid = svalue_get_conservative_string_bytes_u64(vtop, &true_strlen);
    r1 = gv(rc);
    /* For IR mode: after both branches are materialized, we need to ensure
     * they converge to the same vreg at the merge point.
     * Generate ASSIGN from true_vreg to false_vreg (which is used at merge). */
    int true_vreg = vtop->vr;
    int true_vreg_valid =
        (true_vreg != -1) && (TCCIR_DECODE_VREG_TYPE(true_vreg) >= 1) && (TCCIR_DECODE_VREG_TYPE(true_vreg) <= 3);
    int false_vreg_valid =
        (false_vreg != -1) && (TCCIR_DECODE_VREG_TYPE(false_vreg) >= 1) && (TCCIR_DECODE_VREG_TYPE(false_vreg) <= 3);
    if (tcc_state->ir && true_vreg_valid && false_vreg_valid && true_vreg != false_vreg)
    {
      /* Copy true branch result to false branch's vreg so both paths use same vreg */
      SValue src, dest;
      svalue_init(&src);
      svalue_init(&dest);
      src.vr = true_vreg;
      src.type = vtop->type;
      dest.vr = false_vreg;
      dest.type = vtop->type;
      tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, &src, NULL, &dest);
      vtop->vr = false_vreg;
    }
    if (!tcc_state->ir)
    {
      move_reg(r2, r1, islv ? VT_PTR : type.t);
      vtop->r = r2;
    }

    objsize_vreg_fact_record(tcc_state ? tcc_state->ir : NULL, vtop->vr, true_max_valid && false_max_valid,
                             true_max > false_max ? true_max : false_max, true_strlen_valid && false_strlen_valid,
                             true_strlen > false_strlen ? true_strlen : false_strlen);
    if (os_false_known)
      objsize_cond_result(&os_true, &os_false);

    tcc_ir_backpatch_to_here(tcc_state->ir, tt);
  }

  if (islv)
  {
    indir();
    /* C11 6.5.15: ?: with struct operands yields an rvalue (temporary copy),
       not an lvalue into the original.  Copy to a stack temporary so that
       stores through the result don't modify the originals. */
    int sz, al, tvr, tloc;
    CType st = vtop->type;
    sz = type_size(&st, &al);
    if (sz > 0)
    {
      /* Mark the slot as a cond slot: if a member access takes the
       * result's address, unary_member() pins it, so the next struct
       * `?:` in the same full expression cannot reuse the slot while a
       * pointer to this copy is still live.  Unmarked, a later
       * get_temp_local_var() would hand it out again once the LEA vreg
       * replaces the VT_LOCAL entry on the vstack. */
      tloc = get_cond_temp_local_var(sz, al > 8 ? 8 : al, &tvr);
      SValue dst;
      svalue_init(&dst);
      dst.type = st;
      dst.r = VT_LOCAL | VT_LVAL;
      dst.vr = tvr;
      dst.c.i = tloc;
      vpushv(&dst);
      vswap();
      vstore();
      vpop();
      vpushv(&dst);
    }
  }
  if (tcc_state->yasc && !owned_arm && (vtop->type.t & (VT_BTYPE | VT_ARRAY)) == VT_PTR &&
      (type_yasc(&vtop->type) & YASC_OWNED))
  {
    yasc_cond_borrow_value = *vtop;
    yasc_cond_borrow_at = vtop;
  }
  fe_narrow_pend_end();
  attr_format_cond_end(fmt_arms);
}
