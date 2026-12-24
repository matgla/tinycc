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

/* size.c -- Type sizes, AAPCS natural alignment and pointer-target access.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

#ifdef TCC_TARGET_ARM
/* Compute AAPCS "natural alignment" for parameter passing.
 * For composites, this is the max alignment of fundamental data type
 * members.  Crucially, __attribute__((aligned)) on the struct does NOT
 * increase this, and __attribute__((packed)) DOES reduce member alignment
 * to 1.  This alignment determines whether register double-word alignment
 * (even-register rule) applies for function calls and va_arg. */
int compute_aapcs_natural_alignment(const CType *type)
{
  int bt = type->t & VT_BTYPE;
  if (IS_BITINT_WIDE(type->t))
  {
    int align;
    type_size(type, &align);
    return align > 0 ? align : 1;
  }
  if (bt != VT_STRUCT)
  {
    int align;
    type_size(type, &align);
    return align > 0 ? align : 1;
  }
  Sym *s = type->ref;
  if (!s)
    return 4;
  int max_align = 1;
  for (Sym *f = sym_first(s); f; f = f->next)
  {
    int member_align;
    if ((f->type.t & VT_BTYPE) == VT_STRUCT)
    {
      member_align = compute_aapcs_natural_alignment(&f->type);
      /* The nested struct's own alignment counts too: an aligned(N) on the
       * member's type (a typedef's, or on the struct definition) is in its
       * storage alignment, not in f->a.aligned, and the recursion above
       * ignores the top-level struct's attribute by design.  The packed
       * override below still reduces it to 1. */
      if (f->type.ref && !(f->type.t & VT_ARRAY))
      {
        int type_align;
        type_size(&f->type, &type_align);
        if (type_align > member_align)
          member_align = type_align;
      }
    }
    else if (f->type.t & VT_BITFIELD)
    {
      CType base_type = f->type;
      base_type.t &= ~VT_BITFIELD;
      if (sym_flag(f, SYMF_LLONG_BF))
        base_type.t = (base_type.t & ~VT_BTYPE) | VT_LLONG;
      type_size(&base_type, &member_align);
    }
    else
      type_size(&f->type, &member_align);
    if (f->a.packed || s->a.packed)
      member_align = 1;
    /* An alignment given on the member itself (_Alignas, aligned) counts,
     * packed or not: gcc's doubleword test reads each field's DECL_ALIGN,
     * which includes it.  Zig's C backend emits exactly that shape --
     * `zig_align(8) zig_packed(union {...}) payload` -- and gcc passed such
     * a struct from an even register while tcc used the next free one. */
    if (f->a.aligned && (1 << (f->a.aligned - 1)) > member_align)
      member_align = 1 << (f->a.aligned - 1);
    if (member_align > max_align)
      max_align = member_align;
  }
  return max_align;
}
#endif

/* return type size as known at compile time. Put alignment at 'a' */
ST_FUNC tcc_size_t type_size(const CType *type, int *a)
{
  Sym *s;
  int bt;

  bt = type->t & VT_BTYPE;

  /* DONE: Phase 1 - Handle complex types in type_size() */
  if (type->t & VT_COMPLEX)
  {
    if (bt == VT_FLOAT)
    {
      *a = 4;   /* Alignment of float */
      return 8; /* 2 x 4 bytes */
    }
    else if (TYPE_IS_X87_LDOUBLE(bt))
    {
      *a = LDOUBLE_ALIGN;
      return 2 * LDOUBLE_SIZE;
    }
    else if (bt == VT_DOUBLE || bt == VT_LDOUBLE)
    {
      *a = 8;    /* Alignment of double */
      return 16; /* 2 x 8 bytes */
    }
    else
    {
      /* Complex integer types (GCC extension): _Complex char/short/int/long long */
      int base_size, base_align;
      CType base_type;
      base_type.t = bt;
      base_type.ref = NULL;
      base_size = type_size(&base_type, &base_align);
      *a = base_align;
      return 2 * base_size;
    }
  }

  if (bt == VT_STRUCT)
  {
    /* struct/union */
    if (type->ref->c < 0) /* maybe another module's tag completes it */
      yasc_tag_complete((CType *)type);
    s = type->ref;
    *a = s->r;
    if (!*a && s->a.aligned)
      *a = 1 << (s->a.aligned - 1);
    return s->c;
  }
  else if (bt == VT_PTR)
  {
    if (type->t & VT_ARRAY)
    {
      tcc_size_t ts;
      s = type->ref;
      ts = type_size(&s->type, a);
      if (ts < 0 && s->c < 0)
        ts = -ts;
      return ts * s->c;
    }
    else
    {
      *a = PTR_SIZE;
      return PTR_SIZE;
    }
  }
  else if (IS_ENUM(type->t) && type->ref->c < 0)
  {
    *a = 0;
    return -1; /* incomplete enum */
  }
  else if (bt == VT_LDOUBLE)
  {
    *a = LDOUBLE_ALIGN;
    return LDOUBLE_SIZE;
  }
  else if (bt == VT_DOUBLE || bt == VT_LLONG)
  {
#if (defined TCC_TARGET_I386 && !defined TCC_TARGET_PE) || (defined TCC_TARGET_ARM && !defined TCC_ARM_EABI)
    *a = 4;
#else
    *a = 8;
#endif
    return 8;
  }
  else if (bt == VT_INT || bt == VT_FLOAT)
  {
    *a = 4;
    return 4;
  }
  else if (bt == VT_SHORT || bt == VT_HALF || bt == VT_BF16)
  {
    *a = 2;
    return 2;
  }
  else if (bt == VT_QLONG || bt == VT_QFLOAT)
  {
    *a = 8;
    return 16;
  }
  else
  {
    /* char, void, function, _Bool */
    *a = 1;
    return 1;
  }
  /* unreachable - all branches above return, but TCC's flow analysis
     needs an explicit return to avoid 'function might return no value' */
  return 0;
}

/* Alignment of the elements of VLA type `type`: those of its innermost
 * element type (`int[n][m]` aligns as int).  A VLA type itself is a pointer
 * to type_size, so a VLA of VLAs took the pointer's alignment. */
int vla_elem_align(CType *type)
{
  int a;
  while (type->t & VT_VLA)
    type = &type->ref->type;
  type_size(type, &a);
  return a;
}

static void vpush_align_up(int align)
{
  if (align > 1)
  {
    vpushi(align - 1);
    gen_op('+');
    vpushi(~(align - 1));
    gen_op('&');
  }
}

/* Push the byte offset of field `target` in a struct with VLA members, as
 * known at run time.  Up to the first member of run-time size the static
 * layout holds; from there the members are walked in order, each aligned and
 * its size added.  With target NULL it is the struct's size: past the last
 * field, aligned to the struct. */
void vpush_vla_struct_offset(CType *struct_type, Sym *target)
{
  Sym *f, *g;

  for (f = sym_first(struct_type->ref); f; f = f->next)
  {
    if (f == target)
    {
      vpushi(f->c);
      return;
    }
    if (target && vla_anon_member_holds(f, target))
    {
      /* an anonymous member: where it starts, plus the offset inside it */
      if (struct_type->ref->type.t != VT_UNION && vla_offset_is_variable(struct_type, f))
        vpush_vla_struct_offset(struct_type, f);
      else
        vpushi(f->c);
      vpush_vla_struct_offset(&f->type, target);
      gen_op('+');
      return;
    }
    if (struct_type->ref->type.t != VT_UNION && vla_member_is_variable(f))
      break;
  }
  if (!f)
  {
    vpushi(0);
    return;
  }

  vpushi(f->c);
  while (f)
  {
    int f_align, f_size = 0;

    if (f->type.t & VT_BITFIELD)
    {
      /* consecutive bit-fields share storage units: take the run as the
         static layout placed it */
      int start = -1, end = 0, align = 1, found = -1;
      for (g = f; g && (g->type.t & VT_BITFIELD); g = g->next)
      {
        const int bytes = (BIT_POS(g->type.t) + BIT_SIZE(g->type.t) + 7) / 8;
        if (!BIT_SIZE(g->type.t))
          continue;
        type_size(&g->type, &f_align);
        if (start < 0 || g->c < start)
          start = g->c, align = f_align;
        if (g->c + bytes > end)
          end = g->c + bytes;
        if (g == target)
          found = g->c;
      }
      if (start >= 0)
      {
        while (align > 1 && start % align)
          align >>= 1;
        vpush_align_up(align);
        if (found >= 0)
        {
          vpushi(found - start);
          gen_op('+');
          return;
        }
        vpushi(end - start);
        gen_op('+');
      }
      f = g;
      continue;
    }

    if (f->type.t & VT_VLA)
      f_align = vla_elem_align(&f->type);
    else
    {
      f_size = type_size(&f->type, &f_align);
      if (f_size < 0)
        f_size = 0;
    }
    /* honour explicit alignment attribute on the field */
    if (f->a.aligned)
    {
      int ea = 1 << (f->a.aligned - 1);
      if (ea > f_align)
        f_align = ea;
    }
    vpush_align_up(f_align);
    if (f == target)
      return;
    if (target && vla_anon_member_holds(f, target))
    {
      vpush_vla_struct_offset(&f->type, target);
      gen_op('+');
      return;
    }
    if (vla_member_is_variable(f))
    {
      int a;
      vpush_type_size(&f->type, &a);
    }
    else
      vpushi(f_size);
    gen_op('+');
    f = f->next;
  }
  if (struct_type->ref->r > 1) /* the struct's alignment (struct_layout) */
    vpush_align_up(struct_type->ref->r);
}

/* push type size as known at runtime time on top of value stack. Put
   alignment at 'a' */
void vpush_type_size(CType *type, int *a)
{
  if (type->t & VT_VLA)
  {
    *a = vla_elem_align(type);
    vset(vla_size_ctype(), VT_LOCAL | VT_LVAL, vla_size_slot(type->ref));
  }
  else if (struct_has_vla_member(type))
  {
    /* Struct with inline VLA member(s): its size at run time, the members
       laid out with their alignment and the tail padded (adding the VLA
       sizes to the fixed part missed both) */
    type_size(type, a);
    if (type->ref->type.t == VT_UNION)
    {
      /* a union: the largest member (fixed or VLA runtime size), rounded up to alignment */
      Sym *f;
      tcc_size_t max_fixed = 0;
      for (f = sym_first(type->ref); f; f = f->next)
      {
        if (!vla_member_is_variable(f))
        {
          int fa;
          tcc_size_t fs = type_size(&f->type, &fa);
          if (fs > max_fixed)
            max_fixed = fs;
        }
      }
      vpushs(max_fixed);
      gen_cast(vla_size_ctype());
      for (f = sym_first(type->ref); f; f = f->next)
        if (vla_member_is_variable(f))
        {
          /* Branchless max(cur, sz) = cur + (size_t)(sz > cur) * (sz - cur). */
          int fa;
          gv(RC_INT);
          vpush_type_size(&f->type, &fa);
          vpushv(vtop - 1);
          gen_op('-');
          vpushv(vtop - 1);
          vpush_type_size(&f->type, &fa);
          vswap();
          gen_op(TOK_GT);
          gen_cast(vla_size_ctype());
          gen_op('*');
          gen_op('+');
        }
      if (type->ref->r > 1)
      {
        vpushi(type->ref->r - 1);
        gen_op('+');
        vpushi(~(type->ref->r - 1));
        gen_op('&');
      }
    }
    else
      vpush_vla_struct_offset(type, NULL);
  }
  else
  {
    tcc_size_t size = type_size(type, a);
    if (size < 0)
      tcc_error("unknown type size");
    vpushs(size);
  }
}

/* return the pointed type of t */
CType *pointed_type(CType *type)
{
  return &type->ref->type;
}
