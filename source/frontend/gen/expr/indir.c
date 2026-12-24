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

/* indir.c -- Indirection, typed parameter passing and builtin parameter parsing.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* indirection with full error checking and bound check */
ST_FUNC /* The inline-eval folds are sound only for objects that can never change:
 * possibly_written is parse-order and misses later writers and escaped
 * pointers.  Non-const statics are folded by global_init_prop at end of TU. */
int sym_is_const_object(Sym *sym)
{
  if (sym->type.t & VT_CONSTANT)
    return 1;
  return (sym->type.t & VT_ARRAY) && sym->type.ref && (sym->type.ref->type.t & VT_CONSTANT);
}

void indir(void)
{
  if ((vtop->type.t & VT_BTYPE) != VT_PTR)
  {
    if ((vtop->type.t & VT_BTYPE) == VT_FUNC)
      return;
    expect("pointer");
  }
  /* yasc: memory through a regular-C pointer only in unsafe (S2) */
  if (tcc_state->yasc && !(vtop->type.t & VT_ARRAY) && (type_yasc(&vtop->type) & YASC_UNCHECKED) &&
      tcc_warn_wanted(warn_unchecked))
    yasc_unchecked_deref();
  const int os_rec = objsize_ctx && objsize_rec_is(vtop);
  /* A byte-reversed pointer member (big-endian scalar_storage_order) is
   * loaded and swapped; what it points to is in native order.  (A pointer
   * still marked after this is an array member's address: its elements are
   * reversed too.) */
  if ((vtop->r & VT_LVAL) && vtop->sso_reversed)
    gv(RC_INT);
#ifdef CONFIG_TCC_BCHECK
  /* -b: a pointer read through a pointer is checked first */
  if (vtop->r & VT_MUSTBOUND)
    gbound();
#endif
  if (vtop->r & VT_LVAL)
  {
    SValue dest;
    svalue_init(&dest);
    /* The temp holds the pointer value (u32), not the dereferenced value.
     * Use vtop's pointer type so the ASSIGN's dest btype matches what the
     * register actually contains.  Earlier code used *pointed_type(), which
     * mis-typed pointer temps as their pointed-to type and forced the
     * codegen to emit a spurious u32→u64 zero-extension. */
    dest.type = vtop->type;
    dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_ASSIGN, vtop, NULL, &dest);
    vtop->vr = dest.vr;
    vtop->r = 0;
  }
  if ((tcc_state->sanitize & (SAN_NULL | SAN_ALIGN)) && !indir_keep_lvalue)
    ubsan_deref();
  /* yasc: `*r` where `r` points at an owned pointer (`inout char *?owned *r`,
     `out char *?owned *r`): record the dereference as the owned member at
     offset 0 of `*r` so lifetime.c follows its ownership like `s->p`. */
  if (tcc_state->ir && tcc_state->ir->lt_on && !nocode_wanted && !indir_keep_lvalue &&
      (vtop->r & VT_VALMASK) < VT_CONST && TCCIR_DECODE_VREG_TYPE(vtop->vr) == TCCIR_VREG_TYPE_TEMP)
  {
    const CType *pt = pointed_type(&vtop->type);
    int pq = pt ? type_yasc(pt) : 0;
    if (pt && !(pq & YASC_UNCHECKED) && (pq & YASC_OWNED) && (pt->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR)
    {
      int pkind = LT_MEMBER_OWNED | (type_is_handle(pt) ? LT_MEMBER_HANDLE : 0) |
                  (!(pq & YASC_MAYBE) ? LT_MEMBER_NOTMAYBE : 0);
      int palign, pesize = type_size(pt, &palign);
      tcc_ir_lt_note_member(tcc_state->ir, vtop->vr, 0, '*', 0, pkind, pesize);
    }
  }
  vtop->type = *pointed_type(&vtop->type);
  /* After pointer dereference, the result represents the pointed-to object,
   * not the original parameter.  Clear VT_PARAM so that a subsequent
   * gaddrof() (e.g. during c->field struct member access) does NOT emit
   * a spurious LEA of the parameter's stack slot.  Without this, code like
   * c->items[idx] (where c is a register-passed pointer parameter) would
   * compute the address of c's stack slot + field_offset instead of
   * loading c's value and adding the field offset. */
  vtop->r &= ~VT_PARAM;
  /* Arrays and functions are never lvalues */
  if (!(vtop->type.t & (VT_ARRAY | VT_VLA)) && (vtop->type.t & VT_BTYPE) != VT_FUNC)
  {
    vtop->r |= VT_LVAL;
    /* if bound checking, the referenced pointer must be checked */
#ifdef CONFIG_TCC_BCHECK
    if (tcc_state->do_bounds_check)
      vtop->r |= VT_MUSTBOUND;
#endif
  }

  /* Inline-eval fold: `*&g` where g is a static with a known initializer and
   * no observed writes becomes a VT_CONST of the initializer value. Applies
   * only under nocode_wanted (speculative try_inline_const_eval) so regular
   * code generation is unaffected. */
  /* Not for the operand of '&', which needs the address this lvalue names:
   * a folded `&arr[2]` in a static initializer became `&arr` (the restore in
   * unary() knows only the symbol).  Not for a word a relocation fills in
   * (a pointer, a __rodata_relative offset): its bytes are only the addend.
   * Nor a self-relative word (@src()): the distance means nothing alone.
   * Nor a byte-reversed element of a big-endian scalar_storage_order array:
   * its bytes are swapped in memory, so the raw copy below would fold the
   * unswapped word; the ordinary load swaps it. */
  if (nocode_wanted && !indir_keep_lvalue && !vtop->sso_reversed && (vtop->r & (VT_VALMASK | VT_SYM | VT_LVAL)) == (VT_CONST | VT_SYM | VT_LVAL) && vtop->sym &&
      sym_is_const_object(vtop->sym) && !(vtop->type.t & VT_VOLATILE) &&
      !vtop->sym->a.possibly_written && !vtop->sym->a.tentative && !(vtop->type.t & (VT_ARRAY | VT_VLA | VT_RODATA_REL | VT_SELF_REL)))
  {
    int btype = vtop->type.t & VT_BTYPE;
    if (btype == VT_BYTE || btype == VT_SHORT || btype == VT_INT || btype == VT_LLONG || btype == VT_BOOL ||
        btype == VT_PTR)
    {
      ElfSym *esym = elfsym(vtop->sym);
      if (esym && esym->st_shndx != SHN_UNDEF && esym->st_shndx != SHN_COMMON &&
          esym->st_shndx < tcc_state->nb_sections)
      {
        Section *sec = tcc_state->sections[esym->st_shndx];
        int align;
        int sz = type_size(&vtop->type, &align);
        unsigned long off = (unsigned long)(esym->st_value + (unsigned long long)vtop->c.i);
        int relocated = 0;
        if (sec && sec->reloc)
        {
          ElfW_Rel *rel;
          for_each_elem(sec->reloc, 0, rel, ElfW_Rel)
          {
            if (rel->r_offset + 4 > off && rel->r_offset < off + (unsigned long)sz)
            {
              relocated = 1;
              break;
            }
          }
        }
        if (sec && sec->data && sz > 0 && !relocated && !label_diff_pending(sec, off, sz) && off + (unsigned long)sz <= sec->data_offset)
        {
          const unsigned char *ptr = sec->data + off;
          int64_t val = 0;
          if (sz == 8)
            memcpy(&val, ptr, 8);
          else
          {
            memcpy(&val, ptr, sz);
            if (!(vtop->type.t & VT_UNSIGNED) && sz < 8)
            {
              int shift = (8 - sz) * 8;
              val = (int64_t)((uint64_t)val << shift) >> shift;
            }
          }
          /* Preserve sym so a later & operator can restore the lvalue form. */
          indir_folded.at = vtop;
          indir_folded.sym = vtop->sym;
          indir_folded.offset = vtop->c.i;
          indir_folded.type = vtop->type;
          vtop->c.i = val;
          vtop->r = VT_CONST;
        }
      }
    }
  }
  if (os_rec)
    objsize_after_indir(); /* builtin/objsize.c */
}

/* pass a parameter to a function and do type checking and casting */
void gfunc_param_typed(Sym *func, Sym *arg, Sym *callee)
{
  int func_type, argn = 0;
  CType type;

  /* An old-style call decays a local array argument without gen_assign_cast;
   * a prototyped one reaches gen_cast, which forgets it there.  Either way
   * the callee can write through the pointer. */
  const_init_forget_local_addr(vtop);

  if (arg)
  {
    Sym *p;
    argn = 1;
    for (p = sym_first(func); p && p != arg; p = p->next)
      argn++;
  }
  /* -Wnonnull: a null constant for a parameter __attribute__((nonnull)) names */
  if (arg && arg->a.nonnull && tcc_state->warn_nonnull && is_null_pointer(vtop))
    tcc_warning_once(warn_nonnull, "null passed as argument %d, which is declared nonnull", argn);

  /* If &g is being bound to a non-const pointer param, the callee may write
   * through it — poison g so inline-eval won't fold `*&g` to its initializer. */
  if (!nocode_wanted && arg && vtop->sym && (vtop->r & (VT_VALMASK | VT_SYM | VT_LVAL)) == (VT_CONST | VT_SYM) &&
      (arg->type.t & VT_BTYPE) == VT_PTR)
  {
    CType *pointed = pointed_type(&arg->type);
    if (pointed && !(pointed->t & VT_CONSTANT))
      vtop->sym->a.possibly_written = 1;
  }

  func_type = func->f.func_type;
  if (func_type == FUNC_OLD || (func_type == FUNC_ELLIPSIS && arg == NULL))
  {
    /* Handle struct/union arguments for unprototyped/variadic calls. */
    if ((vtop->type.t & VT_BTYPE) == VT_STRUCT)
    {
      /* VLA structs have runtime-determined size (type_size returns 0).
       * Pass by invisible reference: the VLA struct's stack slot already
       * contains a pointer to the VLA-allocated data.  Load that pointer
       * and pass it directly as a pointer argument. */
      if (struct_has_vla_member(&vtop->type))
      {
        if (nocode_wanted)
          return;
        /* vtop is VT_LOCAL pointing to the pointer slot.
         * Setting VT_LVAL makes the backend load the pointer value
         * stored in that slot, giving us the VLA data address. */
        vtop->type.t = VT_PTR;
        vtop->r |= VT_LVAL;
        return;
      }

      /* Any other struct goes by value whatever its size: AAPCS32 places it
       * in the free core registers and then on the stack, like a prototyped
       * argument (a variadic one is read back by value by va_arg). */
    }

    /* default casting : only need to convert float to double */
    /* Complex types are NOT promoted (treated like composites per AAPCS) */
    if ((vtop->type.t & VT_BTYPE) == VT_FLOAT && !(vtop->type.t & VT_COMPLEX))
    {
      gen_cast_s(VT_DOUBLE);
    }
    else if (vtop->type.t & VT_BITFIELD)
    {
      type.t = vtop->type.t & (VT_BTYPE | VT_UNSIGNED);
      type.ref = vtop->type.ref;
      gen_cast(&type);
    }
    else if ((vtop->r & (VT_MUSTCAST | (VT_MUSTCAST << 1))) && (vtop->r & VT_VALMASK) != VT_CONST)
    {
      /* never a constant's: there bit 0x200 is VT_NONCONST (type/cast.c) */
      force_charshort_cast();
    }
  }
  else if (arg == NULL)
  {
    tcc_error("too many arguments to function");
  }
  else
  {
    type = arg->type;
    type.t &= ~VT_CONSTANT; /* need to do that to avoid false warning */
    if (arg->a.transparent_union && type.ref)
      type.ref->a.transparent_union = 1;

    if (is_transparent_union_type(&type))
    {
      CType *member_type = find_assignable_transparent_union_member(&type);
      if (member_type)
      {
        gen_assign_cast(member_type);
        return;
      }
    }

    /* A struct or union of any size is passed by value (AAPCS32): the call
     * lowering copies it into the argument registers and stack, so no
     * temporary copy is made here.  (A pointer to a copy for composites over
     * 16 bytes is the AArch64 rule.) */
    yasc_argument = 1;
    yasc_argument_c = arg->yasc & YASC_PARAM_C;
    yasc_argument_qconst = arg->yasc & YASC_PARAM_QCONST;
    fe_arg_index = argn, fe_arg_callee = callee; /* named by conversion warnings */
    gen_assign_cast(&type);
    yasc_argument = yasc_argument_c = yasc_argument_qconst = 0;
    fe_arg_index = 0, fe_arg_callee = NULL;
  }
}

/* parse an expression and return its type without any side effect. */
int vla_sizeof_operands;

IndirFolded indir_folded;

void expr_type(CType *type, void (*expr_fn)(void))
{
  nocode_wanted++;
  unevaluated_operand++;
  expr_fn();
  *type = vtop->type;
  vpop();
  unevaluated_operand--;
  nocode_wanted--;
}

/* parse an expression of the form '(type)' or '(expr)' and return its
   type */
/* A parenthesized type name or expression, for typeof and _Atomic().  Returns
   the alignment the type name's specifiers declare (a typedef's aligned(N)),
   in AttributeDef form: it is no part of CType, so the declaration has to take
   it from here.  A declarator that adds a pointer or array leaves it behind. */
int parse_expr_type(CType *type)
{
  int n, aligned = 0;
  AttributeDef ad;

  skip('(');
  if (parse_btype(type, &ad, 0))
  {
    btype_no_auto(&ad);
    const CType base = *type;
    type_decl(type, &ad, &n, TYPE_ABSTRACT);
    if (type->t == base.t && type->ref == base.ref)
      aligned = ad.a.aligned;
  }
  else
  {
    expr_type(type, gexpr);
  }
  skip(')');
  return aligned;
}

void parse_type(CType *type)
{
  AttributeDef ad;
  int n;

  if (!parse_btype(type, &ad, 0))
  {
    expect("type");
  }
  btype_no_auto(&ad);
  type_decl(type, &ad, &n, TYPE_ABSTRACT);
}

void parse_builtin_params(int nc, const char *args)
{
  char c, sep = '(';
  CType type;
  if (nc)
    nocode_wanted++;
  next();
  if (*args == 0)
    skip(sep);
  while ((c = *args++))
  {
    skip(sep);
    sep = ',';
    if (c == 't')
    {
      parse_type(&type);
      vpush(&type);
      continue;
    }
    expr_eq();
    type.ref = NULL;
    type.t = 0;
    switch (c)
    {
    case 'e':
      /* Apply array-to-pointer and function-to-function-pointer decay */
      const_init_forget_local_addr(vtop);
      convert_parameter_type(&vtop->type);
      continue;
    case 'V':
      type.t = VT_CONSTANT;
    case 'v':
      type.t |= VT_VOID;
      mk_pointer(&type);
      break;
    case 'S':
      type.t = VT_CONSTANT;
    case 's':
      type.t |= char_type.t;
      mk_pointer(&type);
      break;
    case 'i':
      type.t = VT_INT;
      break;
    case 'l':
      type.t = VT_SIZE_T;
      break;
    default:
      break;
    }
    gen_assign_cast(&type);
  }
  skip(')');
  if (nc)
    nocode_wanted--;
}
