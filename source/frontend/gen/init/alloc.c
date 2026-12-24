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

/* alloc.c -- Initializer storage allocation and the initialized-object driver.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

/* the element size of a string literal token */
static int literal_width(int t)
{
  return t == TOK_STR ? 1 : t == TOK_STR16 ? 2 : t == TOK_STR32 ? 4 : (int)sizeof(nwchar_t);
}

/* The widest element of the adjacent string literals starting at the current
   token, which stays current (C11 6.4.5p5: any wide piece makes it wide) */
static int str_run_width(void)
{
  TokenString *run = tok_str_alloc();
  int width = 1;
  while (TOK_IS_STR(tok))
  {
    if (literal_width(tok) > width)
      width = literal_width(tok);
    tok_str_add_tok(run);
    next();
  }
  if (tok != TOK_EOF)
    tok_str_add_tok(run);
  tok_str_add(run, 0);
  begin_macro(run, 1);
  next();
  return width;
}

/* Append the current string literal token to `initstr`, for an array of
 * elements of SIZE1 bytes; returns its length without the terminator.  Out of
 * line: decl_initializer is on the recursive parse path. */
static __attribute__((noinline)) int str_piece_append(int size1)
{
  int len = 0;
  if (literal_width(tok) == size1)
  {
    len += tokc.str.size / literal_width(tok) - 1;
    cstr_cat(&initstr, tokc.str.data, tokc.str.size);
  }
  else if (size1 == 2 && tok == TOK_STR)
  {
    const unsigned char *np = (const unsigned char *)tokc.str.data;
    len += tokc.str.size - 1;
    for (int z = 0; z < tokc.str.size; z++)
    {
      const uint16_t u = np[z];
      cstr_cat(&initstr, (const char *)&u, 2);
    }
  }
  else if (size1 == (int)sizeof(nwchar_t) && tok == TOK_STR)
  {
    /* Mixing a narrow piece into a wide initializer (C permits e.g.
     * `L"a" "é"`): decode UTF-8 multibyte characters to nwchar_t
     * elements instead of widening each byte separately. */
    const unsigned char *np = (const unsigned char *)tokc.str.data;
    int z = 0;
    while (z < tokc.str.size)
    {
      unsigned int cp = np[z];
      if (cp >= 0xc2 && cp <= 0xdf && z + 1 < tokc.str.size && (np[z + 1] & 0xc0) == 0x80)
      {
        cp = ((cp & 0x1f) << 6) | (np[z + 1] & 0x3f);
        z += 2;
      }
      else if (cp >= 0xe0 && cp <= 0xef && z + 2 < tokc.str.size &&
               (np[z + 1] & 0xc0) == 0x80 && (np[z + 2] & 0xc0) == 0x80)
      {
        cp = ((cp & 0x0f) << 12) | ((np[z + 1] & 0x3f) << 6) | (np[z + 2] & 0x3f);
        z += 3;
      }
      else if (cp >= 0xf0 && cp <= 0xf4 && z + 3 < tokc.str.size &&
               (np[z + 1] & 0xc0) == 0x80 && (np[z + 2] & 0xc0) == 0x80 && (np[z + 3] & 0xc0) == 0x80)
      {
        cp = ((cp & 0x07) << 18) | ((np[z + 1] & 0x3f) << 12) |
             ((np[z + 2] & 0x3f) << 6) | (np[z + 3] & 0x3f);
        z += 4;
      }
      else
        z++;
      cstr_wccat(&initstr, (nwchar_t)cp);
      len++;
    }
    len--; /* exclude trailing NUL */
  }
  else
  {
    /* A wide piece in a narrow (char) array is not representable. */
    tcc_error("unhandled string literal merging");
  }
  return len;
}

/* 't' contains the type and storage info. 'c' is the offset of the
   object in section 'sec'. If 'sec' is NULL, it means stack based
   allocation. 'flags & DIF_FIRST' is true if array '{' must be read (multi
   dimension implicit array init handling). 'flags & DIF_SIZE_ONLY' is true if
   size only evaluation is wanted (only for arrays). */
void decl_initializer(init_params *p, CType *type, unsigned long c, int flags, int vreg)
{
  int len, n, no_oblock, i;
  int size1, align1;
  Sym *s, *f;
  Sym indexsym;
  CType *t1;

  /* generate line number info */
  if (debug_modes && !(flags & DIF_SIZE_ONLY) && !p->sec)
    tcc_debug_line(tcc_state), tcc_tcov_check_line(tcc_state, 1);

  if (!(flags & DIF_HAVE_ELEM) && tok != '{' &&
      /* In case of strings we have special handling for arrays, so
         don't consume them as initializer value (which would commit them
         to some anonymous symbol).  */
      !TOK_IS_STR(tok) &&
      (!(flags & DIF_SIZE_ONLY)
       /* a struct may be initialized from a struct of same type, as in
               struct {int x,y;} a = {1,2}, b = {3,4}, c[] = {a,b};
          In that case we need to parse the element in order to check
         it for compatibility below.  Likewise, an array may be
         initialized from a compound-literal expression such as
         '(const unsigned short[]){ ... }'. */
       || (type->t & VT_ARRAY) || (type->t & VT_BTYPE) == VT_STRUCT))
  {
    int ncw_prev = nocode_wanted;
    if ((flags & DIF_SIZE_ONLY) && !p->sec)
      ++nocode_wanted;
    parse_init_elem(!p->sec ? EXPR_ANY : EXPR_CONST);
    nocode_wanted = ncw_prev;
    flags |= DIF_HAVE_ELEM;
  }

  if (type->t & VT_ARRAY)
  {
    if ((flags & DIF_HAVE_ELEM) && is_compatible_unqualified_types(type, &vtop->type))
    {
      if ((flags & DIF_SIZE_ONLY) && type->ref->c < 0 && (vtop->type.t & VT_ARRAY) && vtop->type.ref->c > 0)
        decl_design_flex(p, type->ref, vtop->type.ref->c - 1);
      goto one_elem;
    }

    no_oblock = 1;
    if (((flags & DIF_FIRST) && !TOK_IS_STR(tok)) || tok == '{')
    {
      skip('{');
      no_oblock = 0;
      init_brace_depth++;
    }

    s = type->ref;
    n = s->c;
    t1 = pointed_type(type);
    size1 = type_size(t1, &align1);

    /* only parse strings here if correct type (otherwise: handle
       them as ((w)char *) expressions */
    if ((tok == TOK_LSTR &&
#ifdef TCC_TARGET_PE
         (t1->t & VT_BTYPE) == VT_SHORT && (t1->t & VT_UNSIGNED)
#else
         (t1->t & VT_BTYPE) == VT_INT
#endif
             ) ||
        (tok == TOK_STR16 && (t1->t & VT_BTYPE) == VT_SHORT) || (tok == TOK_STR32 && (t1->t & VT_BTYPE) == VT_INT) ||
        (tok == TOK_STR && (t1->t & VT_BTYPE) == VT_BYTE) ||
        /* a wide array's literal whose first piece is narrow */
        (tok == TOK_STR && (size1 == 2 || size1 == 4) && is_integer_btype(t1->t & VT_BTYPE) &&
         str_run_width() == size1))
    {
      len = 0;
      cstr_reset(&initstr);
      const int first_tok = tok;
      if (size1 != literal_width(tok) && tok != TOK_STR)
        tcc_error("unhandled string literal merging");
      while (TOK_IS_STR(tok))
      {
        if (initstr.size)
          initstr.size -= size1;
        len += str_piece_append(size1);
        next();
      }
      if (tok != ')' && tok != '}' && tok != ',' && tok != ';' && tok != TOK_EOF)
      {
        /* Not a lone literal but part of a bigger expression.  */
        unget_tok(first_tok);
        tokc.str.size = initstr.size;
        tokc.str.data = initstr.data;
        goto do_init_array;
      }

      decl_design_flex(p, s, len);
      if (!(flags & DIF_SIZE_ONLY))
      {
        n = s->c; /* re-read after flex array expansion */
        int nb = n, ch;
        if (len < nb)
          nb = len;
        if (len > nb)
          tcc_warning_once_always("initializer-string for array is too long");
        /* in order to go faster for common case (char
           string in global variable, we handle it
           specifically */
        if (p->sec && size1 == 1)
        {
          init_assert(p, c + nb);
          if (!NOSTATIC_WANTED)
            memcpy(p->sec->data + c, initstr.data, nb);
        }
        else if (tcc_state->ir && size1 == 1 && nb >= 8 && !NOSTATIC_WANTED)
        {
          /* Bulk copy string literal from .rodata instead of byte-by-byte stores.
           * Matches GCC: memcpy(dest, .rodata, str_len) + memset(trailing, 0, rem) */
          int copy_len = (nb < n) ? nb + 1 : nb;
          addr_t rodata_off = section_add(rodata_section, copy_len, 4);
          unsigned char *rodata_ptr = rodata_section->data + rodata_off;
          memcpy(rodata_ptr, initstr.data, copy_len);

          Sym *rodata_sym = get_sym_ref(&char_type, rodata_section, rodata_off, copy_len);

          SValue args[3];

          svalue_init(&args[0]);
          args[0].type = char_pointer_type;
          args[0].r = VT_LOCAL;
          args[0].c.i = c;
          args[0].vr = -1;

          svalue_init(&args[1]);
          args[1].type = char_pointer_type;
          args[1].r = VT_CONST | VT_SYM;
          args[1].sym = rodata_sym;
          args[1].c.i = 0;
          args[1].vr = -1;

          svalue_init(&args[2]);
          args[2].type.t = VT_INT;
          args[2].type.ref = NULL;
          args[2].r = VT_CONST;
          args[2].c.i = copy_len;
          args[2].vr = -1;

          gen_ir_void_call_args(args, 3, TOK_memcpy);
          /* The bulk copy bypasses init_putv's constant capture. */
          if (p->const_init_sym)
            sym_facts_peek(p->const_init_sym)->const_init_valid = 0;

          int remaining = n - copy_len;
          if (remaining > 0 && !(flags & DIF_CLEAR))
            init_putz(p, c + copy_len, remaining);
        }
        else
        {
          for (i = 0; i < n; i++)
          {
            if (i >= nb)
            {
              /* only add trailing zero if enough storage (no
                 warning in this case since it is standard) */
              if (flags & DIF_CLEAR)
                break;
              if (n - i >= 4)
              {
                init_putz(p, c + i * size1, (n - i) * size1);
                break;
              }
              ch = 0;
            }
            else if (size1 == 1)
              ch = ((unsigned char *)initstr.data)[i];
            else if (size1 == 2)
              ch = ((uint16_t *)initstr.data)[i];
            else
              ch = ((nwchar_t *)initstr.data)[i];
            vpushi(ch);
            init_putv(p, t1, c + i * size1, vreg);
          }
        }
      }
    }
    else
    {

    do_init_array:
      indexsym.c = 0;
      f = &indexsym;

    do_init_list:
      /* zero memory once in advance */
      if (!(flags & (DIF_CLEAR | DIF_SIZE_ONLY)))
      {
        init_putz(p, c, n * size1);
        flags |= DIF_CLEAR;
      }

      len = 0;
      /* GNU extension: if the initializer is empty for a flex array,
         it's size is zero.  We won't enter the loop, so set the size
         now.  decl_design_flex takes an element index, so len - 1
         (no element yet) sets an unsized array's count to zero.  */
      decl_design_flex(p, s, len - 1);
      while (tok != '}' || (flags & DIF_HAVE_ELEM))
      {
        len = decl_designator(p, type, c, &f, flags, len);
        flags &= ~DIF_HAVE_ELEM;
        if (type->t & VT_ARRAY)
        {
          ++indexsym.c;
          /* special test for multi dimensional arrays (may not
             be strictly correct if designators are used at the
             same time) */
          if (no_oblock && len >= n * size1)
            break;
        }
        else
        {
          if (s->type.t == VT_UNION)
            f = NULL;
          else
            f = f->next;
          /* unnamed bit-fields take no initializer (decl_designator skips
             them): a trailing one does not keep a brace-elided struct open */
          while (f && (f->v & SYM_FIRST_ANOM) && is_integer_btype(f->type.t & VT_BTYPE))
            f = f->next;
          if (no_oblock && f == NULL)
            break;
        }

        if (tok == '}')
          break;
        skip(',');
        /* a designator names a member of the braced list's own object, not of
           an aggregate whose braces were left out */
        if (no_oblock && at_designator())
        {
          unget_tok(',');
          break;
        }
      }
    }
    if (!no_oblock)
    {
      skip('}');
      init_brace_depth--;
    }
  }
  else if ((flags & DIF_HAVE_ELEM)
           /* Use i_c_parameter_t, to strip toplevel qualifiers.
              The source type might have VT_CONSTANT set, which is
              of course assignable to non-const elements.  */
           && is_compatible_unqualified_types(type, &vtop->type))
  {
    goto one_elem;
  }
  else if ((type->t & VT_BTYPE) == VT_STRUCT && (type->t & VT_VECTOR))
  {
    /* GCC vector type: initialise element-wise, reusing the VT_ARRAY path.
     * Build a temporary fake array CType with the same element type and
     * element count, then recurse so the brace-enclosed list is processed
     * element by element (including designators and DIF_CLEAR handling). */
    CType elem_type, arr_type;
    Sym arr_sym;
    int elem_align_dummy, elem_sz, n_elems;

    elem_type = type->ref->type;
    elem_sz = type_size(&elem_type, &elem_align_dummy);
    n_elems = type->ref->c / elem_sz;

    memset(&arr_sym, 0, sizeof(arr_sym));
    arr_sym.type = elem_type; /* element type (pointed-to for VT_PTR|VT_ARRAY) */
    arr_sym.c = n_elems;      /* element count */

    arr_type.t = VT_PTR | VT_ARRAY;
    arr_type.ref = &arr_sym;

    decl_initializer(p, &arr_type, c, flags, vreg);
  }
  else if ((type->t & VT_BTYPE) == VT_STRUCT && !IS_BITINT_WIDE(type->t))
  {
    no_oblock = 1;
    if ((flags & DIF_FIRST) || tok == '{')
    {
      skip('{');
      no_oblock = 0;
      init_brace_depth++;
    }
    s = type->ref;
    f = sym_first(s);
    n = s->c;
    size1 = 1;
    goto do_init_list;
  }
  else if (tok == '{')
  {
    if (flags & DIF_HAVE_ELEM)
      skip(';');
    next();
    init_brace_depth++;
    decl_initializer(p, type, c, flags & ~DIF_HAVE_ELEM, vreg);
    skip('}');
    init_brace_depth--;
  }
  else
  one_elem:
    if ((flags & DIF_SIZE_ONLY))
    {
      /* If we supported only ISO C we wouldn't have to accept calling
         this on anything than an array if DIF_SIZE_ONLY (and even then
         only on the outermost level, so no recursion would be needed),
         because initializing a flex array member isn't supported.
         But GNU C supports it, so we need to recurse even into
         subfields of structs and arrays when DIF_SIZE_ONLY is set.  */
      /* just skip expression */
      if (flags & DIF_HAVE_ELEM)
        vpop();
      else
        skip_or_save_block(NULL);
    }
    else
    {
      if (!(flags & DIF_HAVE_ELEM))
      {
        /* This should happen only when we haven't parsed
           the init element above for fear of committing a
           string constant to memory too early.  */
        if (!TOK_IS_STR(tok))
          expect("string constant");
        parse_init_elem(!p->sec ? EXPR_ANY : EXPR_CONST);
      }
      /* yasc: null into a pointer that is not '?' -- a member, or a
         static object (an automatic pointer's own is the flow check's) */
      if (tcc_state->yasc && (type->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR && (p->sec || !(flags & DIF_FIRST)) &&
          !(flags & DIF_SIZE_ONLY))
        yasc_init_null(type, p->sec != NULL, !(flags & DIF_FIRST));
      if (!p->sec && (flags & DIF_CLEAR) /* container was already zero'd */
          && (vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST && vtop->c.i == 0 &&
          btype_size(type->t & VT_BTYPE) /* not for fp constants */
      )
      {
        if ((type->t & VT_BTYPE) == VT_PTR)
          yasc_null_spelling(vtop); /* `= {0}`: nullptr, or `= {}` */
        vpop();
      }
      else
      {
        int align;
        int size = type_size(type, &align);
        /* yasc: a member's value the lifetime check looks at (not null) */
        const int flow_tok = tcc_state->yasc && !p->sec && !(flags & DIF_FIRST) &&
                                     (type->t & (VT_BTYPE | VT_ARRAY)) == VT_PTR
                                 ? yasc_init_flow_tok(type)
                                 : -1;
        const int flow_from = flow_tok >= 0 ? tcc_state->ir->next_instruction_index : 0;
        /* Don't try to store empty structs (size 0) */
        if (size > 0)
          init_putv(p, type, c, vreg);
        else
          vpop(); /* pop the empty struct value */
        if (flow_tok >= 0)
          tcc_ir_lt_note_init_store(tcc_state->ir, flow_from, tcc_state->ir->next_instruction_index, flow_tok);
      }
    }
}

/* RELRO support (-share-rodata): a const object can only acquire a relocation
   (and therefore must stay in the per-process writable data segment rather than
   the shared, read-only .rodata) if its initializer stores an address — which
   requires a pointer somewhere in its type. Returns 1 if 'type' contains a
   pointer, recursing through array element types and struct/union members.
   Sound: every relocation into a const object originates from a pointer-typed
   sub-object, so a type with no pointer can never be relocated.
   Written with explicit branches (no folded ternaries) — this code runs under
   the armv8m self-host, which has historically miscompiled compact forms. */
static int type_contains_pointer(CType *type)
{
  CType *tp = type;
  int bt;
  /* Strip array dimensions: an array is VT_BTYPE==VT_PTR with VT_ARRAY set;
     its element type is reached through ref->type. */
  while ((tp->t & VT_ARRAY) && (tp->t & VT_BTYPE) == VT_PTR)
  {
    tp = &tp->ref->type;
  }
  bt = tp->t & VT_BTYPE;
  if (bt == VT_PTR)
  {
    /* A real pointer (arrays were stripped above).  A __rodata_relative one
       is an offset the linker fills in: nothing to relocate at load time. */
    if (tp->t & VT_RODATA_REL)
    {
      return 0;
    }
    return 1;
  }
  /* a yasc slice: its low word is a pointer */
  if (MAYBE_ERRUNION(tp) && type_is_slice(tp))
  {
    return 1;
  }
  if (bt == VT_STRUCT)
  {
    Sym *f;
    for (f = sym_first(tp->ref); f; f = f->next)
    {
      if (type_contains_pointer(&f->type))
      {
        return 1;
      }
    }
    return 0;
  }
  return 0;
}

/* parse an initializer for type 't' if 'has_init' is non zero, and
   allocate space in local or global data space ('r' is either
   VT_LOCAL or VT_CONST). If 'v' is non zero, then an associated
   variable 'v' of scope 'scope' is declared before initializers
   are parsed. If 'v' is zero, then a reference to the new object
   is put in the value stack. If 'has_init' is 2, a special parsing
   is done to handle string constants. */
/* A definition's storage: the bytes its tentative declaration already took,
 * when they fit -- same section, same size, suitably aligned.  Zig's C
 * declares every static first and defines it further down, so without this
 * each object is laid out twice. */
static int tentative_storage_reuse(Sym *sym, int has_init, Section *sec, int size, int align, int *addr)
{
  if (!sym || !has_init || !sym->a.tentative || !sym->c)
    return 0;
  ElfSym *esym = elfsym(sym);
  if (!esym || esym->st_shndx != sec->sh_num || esym->st_size != (addr_t)size || (esym->st_value & (align - 1)))
    return 0;
  *addr = (int)esym->st_value;
  return 1;
}

/* The end of the TU: every definition has been seen.  A tentative definition
 * none of them initialized is a zero-filled one (C11 6.9.2p2); if it waits in
 * COMMON it is placed in .bss, unless a non-static object may stay common
 * (-fcommon).  Runs before the deferred bodies are generated, so they see
 * every object where it stays. */
ST_FUNC void finalize_tentative_definitions(TCCState *s1)
{
  /* File scope, whatever the last body generated here left behind (a body
   * ending in unreachable code leaves code, and so data, switched off). */
  const int saved_nocode_wanted = nocode_wanted;
  nocode_wanted = DATA_ONLY_WANTED;
  for (int i = 0; i < s1->nb_tentative_syms; i++)
  {
    Sym *sym = s1->tentative_syms[i];
    sym->a.tentative = 0;
    ElfSym *esym = sym->c ? elfsym(sym) : NULL;
    if (!esym || sym->a.tu_unused)
      continue;
    unsigned long size;
    int align;
    if (esym->st_shndx == SHN_UNDEF)
    {
      /* Incomplete file-scope tentative definition (C11 6.9.2p2):
         completed struct/union takes its completed size; unsized array
         becomes a one-element array. */
      if ((sym->type.t & VT_ARRAY) && sym->type.ref && sym->type.ref->c < 0)
      {
        int esz = type_size(&sym->type.ref->type, &align);
        if (esz < 0)
          tcc_error("array '%s' has incomplete element type", get_tok_str(sym->v, NULL));
        sym->type.ref->c = 1;
        size = (unsigned long)esz;
      }
      else
      {
        int ssz = type_size(&sym->type, &align);
        if (ssz < 0)
          tcc_error("storage size of '%s' isn't known", get_tok_str(sym->v, NULL));
        size = (unsigned long)ssz;
      }
      sym->type.t &= ~VT_EXTERN;
      if (!(sym->type.t & VT_STATIC) && !s1->nocommon)
      {
        put_extern_sym(sym, common_section, align, size);
        continue;
      }
    }
    else if (esym->st_shndx == SHN_COMMON)
    {
      if (!(sym->type.t & VT_STATIC) && !s1->nocommon)
        continue;
      size = esym->st_size;
      align = (int)esym->st_value;
    }
    else
      continue;
    Section *sec = bss_section;
#ifdef TCC_TARGET_ARM
    /* Const tentative objects reached by __rodata_relative pointers
       (R_ARM_RODATA_OFF) must live in zero-filled .rodata, not .bss. */
    for (int si = 1; si < s1->nb_sections && sec == bss_section; si++)
    {
      Section *sr = s1->sections[si];
      ElfW(Rel) * rel;
      if (sr->sh_type != SHT_RELX)
        continue;
      for_each_elem(sr, 0, rel, ElfW(Rel))
      {
        if (ELFW(R_TYPE)(rel->r_info) == R_ARM_RODATA_OFF &&
            ELFW(R_SYM)(rel->r_info) == sym->c)
        {
          sec = rodata_section;
          break;
        }
      }
    }
#endif
    unsigned long off = section_add(sec, size, align);
    if (sec == rodata_section && size)
      memset(sec->data + off, 0, size);
    put_extern_sym(sym, sec, off, size);
  }
  nocode_wanted = saved_nocode_wanted;
  free_tentative_definitions(s1);
}

ST_FUNC void free_tentative_definitions(TCCState *s1)
{
  tcc_free(s1->tentative_syms);
  s1->tentative_syms = NULL;
  s1->nb_tentative_syms = 0;
}

/* A local array of more than 256 bytes with a brace initializer: probe the
 * initializer into a throwaway template and, when it is constant and dense
 * enough, copy the template from .rodata instead of storing per element.
 * 1 when it did (the initializer has been read); 0 with the token stream
 * rewound to the initializer.  Out of line: its init_params and memcpy
 * arguments would otherwise sit in decl_initializer_alloc's frame, which the
 * parser's recursion through initializers stacks (no frame growth on the
 * recursive parse path, tests/selfhost/test_parser_stack_frames.py). */
static __attribute__((noinline)) int decl_init_template(init_params *p, CType *type, TokenString **pinit_str, int addr,
                                                        int size, int align)
{
  int templated = 0;
  TokenString *saved = *pinit_str;
  if (!saved)
  {
    skip_or_save_block(&saved);
    unget_tok(0);
    begin_macro(saved, 1);
    next();
    *pinit_str = saved; /* so the no_alloc cleanup pops the macro */
  }
  /* A statement expression (`({ ... })`), increment/decrement, or comma
     expression inside an initializer may have side effects that the
     nocode_wanted template probe would silently drop even when the element's
     final value is constant.  Skip templating and take the per-element path. */
  if (saved)
  {
    const int *tp = tok_str_buf(saved);
    int prev_t = 0, paren_depth = 0;
    while (*tp != TOK_EOF && *tp != 0)
    {
      CValue dummy_cv;
      int t;
      tok_get(&t, &tp, &dummy_cv);
      if ((prev_t == '(' && t == '{') || t == TOK_INC || t == TOK_DEC || (paren_depth > 0 && t == ','))
        return 0;
      if (t == '(')
        paren_depth++;
      else if (t == ')' && paren_depth > 0)
        paren_depth--;
      prev_t = t;
    }
  }
  /* Probe the initializer into a host-side template buffer under
   * nocode_wanted (so runtime initializer expressions emit no code and
   * the fall-back reparse stays clean).  const_probe_failed is set if any
   * element is not a plain load-time-constant integer/pointer. */
  unsigned char *tmpl_buf = tcc_mallocz(size);
  init_params pp = {0};
  pp.const_probe = 1;
  pp.const_probe_data = tmpl_buf;
  pp.const_probe_base = addr;
  pp.const_probe_size = size;
  pp.flex_array_ref = p->flex_array_ref;
  pp.flex_array_bounded = p->flex_array_bounded;
  pp.flex_array_max = p->flex_array_max;
  Sym *saved_glstk = global_label_stack;
  nocode_wanted++;
  decl_initializer(&pp, type, addr, DIF_FIRST, -1);
  nocode_wanted--;
  /* Discard labels defined inside statement expressions during the probe so
     the real pass does not reject them as duplicate labels. */
  label_discard(&global_label_stack, saved_glstk);
  /* the probe reported what the designators override: the per-element
     pass below, if it runs, parses the same list again */
  const int probe_checked = pp.ovr != NULL;
  init_ovr_free(&pp);
  /* Density gate: the per-element path costs ~memset + a store per
   * non-zero element, while the template costs a fixed memcpy plus the
   * full initializer in .rodata.  Only template when enough of the array
   * is non-zero — otherwise a sparse initializer (e.g. `int t[1025] =
   * { 1024 }`) would bloat code and defeat dead-store elimination. */
  int nz = 0;
  if (!pp.const_probe_failed)
  {
    for (int bi = 0; bi < size; bi++)
      if (tmpl_buf[bi])
        nz++;
  }
  if (!pp.const_probe_failed && nz >= 16 && nz * 4 >= size)
  {
    /* Commit the template to .rodata and emit memcpy(&local, &tmpl, size). */
    int tmpl_off = section_add(rodata_section, size, align);
    if (!NODATA_WANTED)
      memcpy(rodata_section->data + tmpl_off, tmpl_buf, size);
    Sym *tmpl_sym = get_sym_ref(&char_type, rodata_section, tmpl_off, size);
    SValue cargs[3];

    svalue_init(&cargs[0]);
    cargs[0].type = char_pointer_type;
    cargs[0].r = VT_LOCAL;
    cargs[0].c.i = addr;
    cargs[0].vr = -1;

    svalue_init(&cargs[1]);
    cargs[1].type = char_pointer_type;
    cargs[1].r = VT_CONST | VT_SYM;
    cargs[1].sym = tmpl_sym;
    cargs[1].c.i = 0;
    cargs[1].vr = -1;

    svalue_init(&cargs[2]);
    cargs[2].type.t = VT_INT;
    cargs[2].type.ref = NULL;
    cargs[2].r = VT_CONST;
    cargs[2].c.i = size;
    cargs[2].vr = -1;

    int copy_tok = TOK_memcpy;
#ifdef TCC_ARM_EABI
    /* Local and template share the type's alignment: a word-aligned
     * copy the backend expands inline (thumb_inline_aligned_copy_call). */
    if (align >= 4 && !(size & 3))
      copy_tok = TOK_memmove4;
#endif
    gen_ir_void_call_args(cargs, 3, copy_tok);
    templated = 1;
  }
  else
  {
    /* Not all-constant: rewind the macro for a normal per-element pass. */
    macro_ptr = tok_str_buf(saved);
    next();
    if (probe_checked)
      init_ovr_quiet(p);
  }
  tcc_free(tmpl_buf);
  return templated;
}

#if PTR_SIZE == 8
/* A local array past 1 GB without an initializer is allocated at run time,
 * as a VLA of constant size: frame offsets stay 32-bit (x86_64 addresses
 * the frame with disp32).  A new array Sym: the old one may be a typedef's. */
static void huge_local_to_vla(CType *type, tcc_size_t size)
{
  int align;
  CType elem = type->ref->type;
  loc -= type_size(vla_size_ctype(), &align);
  loc &= -align;
  const int slot = loc;
  vset(vla_size_ctype(), VT_LOCAL | VT_LVAL, slot);
  vpushll(size);
  vstore();
  vpop();
  type->ref = sym_push(SYM_FIELD, &elem, 0, slot);
  type->t = (type->t & ~VT_ARRAY) | VT_VLA;
}
#endif

/* The alignment a frame slot gets by itself: the stack's at a call. */
#define FRAME_SLOT_ALIGN (PTR_SIZE == 8 ? 16 : 8)

/* `vtop` names a frame buffer ALIGN - 1 bytes longer than the object in it,
 * which begins at the first aligned address there: make vtop that lvalue,
 * `*(T *)((&buffer + align - 1) & -align)`. */
static void overaligned_lvalue(int align)
{
  CType ptr = vtop->type;
  mk_pointer(&ptr);
  /* the buffer's address, taken as `&` does (a captured one comes through the
     static chain) */
  vtop->type = char_type;
  vtop->r = VT_LOCAL | VT_LVAL;
  vtop->sym = NULL;
  vtop->vr = -1;
  mk_pointer(&vtop->type);
  gaddrof_user();
  vpushs(align - 1);
  gen_op('+');
  gen_cast_s(VT_SIZE_T);
  vpushs(-(addr_t)align);
  gen_op('&');
  vtop->type = ptr;
  indir();
}

/* `vtop` is the over-aligned automatic object `s` (VT_LLOCAL) as vset from the
 * symbol: make it the object's lvalue. */
void overaligned_local_lvalue(Sym *s)
{
  overaligned_lvalue(1 << (s->a.aligned - 1));
  vtop->sym = s; /* the object itself: __alignof__ reads its alignment */
}

/* Declare `v`, an automatic object aligned past what a frame slot gives: its
 * buffer, and an initializer's staging slot (the address the ordinary
 * initialization then fills).  Out of line: no frame growth on
 * the recursive parse path. */
static __attribute__((noinline)) Sym *overaligned_local_declare(int v, CType *type, AttributeDef *ad, int size,
                                                                int align, int has_init)
{
  loc = tcc_ir_frame_alloc(loc, size + align - 1, -FRAME_SLOT_ALIGN);
  Sym *sym = sym_push(v, type, VT_LLOCAL | VT_LVAL, loc);
  sym->a = ad->a;
  int log2 = 1;
  while ((1 << (log2 - 1)) < align)
    log2++;
  sym->a.aligned = log2;
  check_shadow(sym);
  /* the staging slot is the last allocation: the caller reads it from `loc` */
  if (has_init)
    loc = tcc_ir_frame_alloc(loc, size, -FRAME_SLOT_ALIGN);
  else if (ad->cleanup_func)
  {
    Sym *cls = sym_push2(&all_cleanups, SYM_FIELD | ++cur_scope->cl.n, 0, 0);
    cls->prev_tok = sym;
    cls->cleanup_func = ad->cleanup_func;
    cls->next = cur_scope->cl.s;
    cur_scope->cl.s = cls;
  }
  return sym;
}

/* copies the slot at `staging` into the object vtop, and pops it */
static void overaligned_fill(int staging, int size)
{
  mk_pointer(&vtop->type);
  gaddrof();
  vset(&char_pointer_type, VT_LOCAL, staging);
  vpushs(size);
  gen_builtin_libcall(TOK_memcpy, 3, VT_PTR);
  vpop();
}

/* The initializer of `s` filled the slot at `staging`: copy it into the object
 * if `s` is an over-aligned one.  Called for every declaration and testing
 * itself, so that decl_initializer_alloc keeps no state for it. */
static __attribute__((noinline)) void overaligned_local_init_copy(Sym *s, int staging, int size)
{
  if (!s || (s->r & (VT_VALMASK | VT_LVAL | VT_SYM)) != (VT_LLOCAL | VT_LVAL) || (s->type.t & VT_VLA) ||
      !s->a.aligned || (1 << (s->a.aligned - 1)) <= FRAME_SLOT_ALIGN)
    return;
  CType type = s->type;
  vset(&type, VT_LOCAL | VT_LVAL, s->c);
  overaligned_local_lvalue(s);
  overaligned_fill(staging, size);
}

/* `vtop` is a block-scope compound literal, its declared type aligned to
 * ALIGNED (as Sym.a.aligned, 0 none): past what a frame slot gives, make it the
 * lvalue of an aligned copy. */
__attribute__((noinline)) void overaligned_literal(int aligned)
{
  int align;
  const int size = type_size(&vtop->type, &align);
  CType type = vtop->type;
  if (aligned && (1 << (aligned - 1)) > align)
    align = 1 << (aligned - 1);
  if (align <= FRAME_SLOT_ALIGN || size <= 0 || (vtop->r & (VT_VALMASK | VT_SYM)) != VT_LOCAL || NODATA_WANTED)
    return;
  const int staging = vtop->c.i;
  vpop();
  loc = tcc_ir_frame_alloc(loc, size + align - 1, -FRAME_SLOT_ALIGN);
  vset(&type, VT_LOCAL | VT_LVAL, loc);
  overaligned_lvalue(align);
  vpushv(vtop);
  overaligned_fill(staging, size);
}

/* x86_64's va_list: an array of one `struct __va_list_tag` (tccdefs.h),
   which va_start fills -- no initializer to ask for */
static int type_is_va_list_array(CType *type)
{
  if (!(type->t & VT_ARRAY) || !type->ref)
    return 0;
  CType *e = &type->ref->type;
  return (e->t & VT_BTYPE) == VT_STRUCT && e->ref && (e->ref->v & ~SYM_STRUCT) >= TOK_IDENT &&
         !strcmp(get_tok_str(e->ref->v & ~SYM_STRUCT, NULL), "__va_list_tag");
}

int vla_zero_init;

/* The stack pointer a scope nested in this one comes back to: a slot of its
   own, so that a later alloca can move it below its block (builtin/fp.c)
   without moving the VLA's address. */
static int vla_new_restore_point(void)
{
  const int slot = (loc -= PTR_SIZE);
  if (tcc_state->ir)
    tcc_ir_gen_vla_sp_save(tcc_state->ir, slot);
  else
    gen_vla_sp_save(slot);
  return slot;
}

void decl_initializer_alloc(CType *type, AttributeDef *ad, int r, int has_init, int v, int global)
{
  tcc_size_t size; /* 64-bit on LP64 */
  int align, addr;
  TokenString *init_str = NULL;
  int vreg = -1;
  Section *sec;
  Sym *flexible_array;
  Sym *flex_orig_ref = NULL;
  Sym *union_flex = NULL;
  Sym *sym = NULL;
  /* A __attribute__((cleanup)) entry held back until the initializer has been
     parsed (registered at the no_alloc label below). */
  Sym *deferred_cleanup = NULL;
  Sym *deferred_cleanup_sym = NULL;
  struct scope *deferred_cleanup_scope = NULL;
  int saved_nocode_wanted = nocode_wanted;
#ifdef CONFIG_TCC_BCHECK
  int bcheck = tcc_state->do_bounds_check && !NODATA_WANTED;
#endif
  init_params p = {0};

  /* A `static` local in a defer body, in a copy after the first: bind the
   * first copy's Sym instead of allocating a second object, and skip the
   * initializer the first copy already laid out. */
  if (v && !global && local_stack && (r & VT_VALMASK) == VT_CONST && defer_body_active() && defer_static_rebind(v, type))
  {
    if (has_init)
      skip_or_save_block(NULL);
    return;
  }

  /* Always allocate static or global variables */
  if (v && (r & VT_VALMASK) == VT_CONST)
    nocode_wanted |= DATA_ONLY_WANTED;

  flexible_array = NULL;
  size = type_size(type, &align);

  /* exactly one flexible array may be initialized, either the
     toplevel array or the last member of the toplevel struct */

  if (size < 0)
  {
    // error out except for top-level incomplete arrays
    // (arrays of incomplete types are handled in array parsing)
    if (!(type->t & VT_ARRAY))
      tcc_error("initialization of incomplete type");

    /* If the base type itself was an array type of unspecified size
       (like in 'typedef int arr[]; arr x = {1};') then we will
       overwrite the unknown size by the real one for this decl.
       We need to unshare the ref symbol holding that size. */
    type->ref = sym_push(SYM_FIELD, &type->ref->type, 0, type->ref->c);
    p.flex_array_ref = type->ref;
  }
  else if (has_init && (type->t & VT_BTYPE) == VT_STRUCT)
  {
    Sym *field = sym_first(type->ref);
    if (field)
    {
      while (field->next)
        field = field->next;
      if (field->type.t & VT_ARRAY && field->type.ref->c < 0)
      {
        flexible_array = field;
        /* Unshare the member's array Sym, as for a top-level array above:
           a typedef'd flexible member (typedef int A[]; struct S { A a; })
           shares its Sym with the typedef, so the dry-run's element count
           would otherwise leak into the typedef and size compound literals
           of it in the real parse.  Point the field at a private copy for
           the duration of this declaration (restored at no_alloc); the
           typedef's own Sym stays incomplete. */
        flex_orig_ref = field->type.ref;
        field->type.ref = sym_push(SYM_FIELD, &flex_orig_ref->type, 0, flex_orig_ref->c);
        p.flex_array_ref = field->type.ref;
        size = -1;
      }
    }
    /* For unions: if any member is a struct with a flexible array
       member, set flex_array_ref so the FAM can be initialized.
       The union already provides backing storage, so no dry-run
       size computation is needed, but the elements must fit in it.
       The array Sym is the struct definition's own: its size is
       put back after the initializer (union_flex). */
    if (!flexible_array && IS_UNION(type->ref->type.t))
    {
      Sym *member;
      for (member = sym_first(type->ref); member; member = member->next)
      {
        if ((member->type.t & VT_BTYPE) == VT_STRUCT)
        {
          Sym *mf = sym_first(member->type.ref);
          if (mf)
          {
            while (mf->next)
              mf = mf->next;
            if (mf->type.t & VT_ARRAY && mf->type.ref->c < 0)
            {
              int esize = pointed_size(&mf->type);
              union_flex = mf->type.ref;
              p.flex_array_ref = union_flex;
              p.flex_array_bounded = 1;
              p.flex_array_max = esize > 0 ? (size - member->c - mf->c) / esize : 0;
              break;
            }
          }
        }
      }
    }
  }

  if (size < 0)
  {
    /* If unknown size, do a dry-run 1st pass */
    if (!has_init)
      tcc_error("unknown type size");
    if (has_init == 2)
    {
      /* only get strings */
      init_str = tok_str_alloc();
      int wide = 0;
      while (TOK_IS_STR(tok))
      {
        if (tok != TOK_STR && !wide)
          wide = tok;
        tok_str_add_tok(init_str);
        next();
      }
      tok_str_add(init_str, TOK_EOF);
      /* a narrow first piece, a wide one later: the literal is wide (its
         type, made of the first, is this literal's own) */
      if (wide && (type->t & VT_ARRAY) && (type->ref->type.t & VT_BTYPE) == VT_BYTE)
      {
        const int cv = type->ref->type.t & VT_CONSTANT;
        type->ref->type.t = cv | (wide == TOK_STR16   ? VT_SHORT | VT_UNSIGNED
                                  : wide == TOK_STR32 ? VT_INT | VT_UNSIGNED
                                  : sizeof(nwchar_t) == 2 ? VT_SHORT | VT_UNSIGNED
                                                          : VT_INT);
      }
    }
    else
      skip_or_save_block(&init_str);
    unget_tok(0);

    /* compute size */
    begin_macro(init_str, 1);
    next();
    Sym *saved_glstk = global_label_stack;
    decl_initializer(&p, type, 0, DIF_FIRST | DIF_SIZE_ONLY, vreg);
    label_discard(&global_label_stack, saved_glstk);
    /* prepare second initializer parsing */
    macro_ptr = tok_str_buf(init_str);
    next();

    /* if still unknown size, error */
    size = type_size(type, &align);
    if (size < 0)
      tcc_error("unknown type size");

    /* If there's a flex member and it was used in the initializer
       adjust size.  */
    if (flexible_array && flexible_array->type.ref->c > 0)
      size += flexible_array->type.ref->c * pointed_size(&flexible_array->type);
  }

  /* take into account specified alignment if bigger */
  if (ad->a.aligned)
  {
    int speca = 1 << (ad->a.aligned - 1);
    if (speca > align)
      align = speca;
  }
  /* packed on a variable does not lower its alignment; only struct members/types pack. */

  if (!v && (NODATA_WANTED || (tcc_state->check_only && (r & VT_VALMASK) == VT_CONST)))
  {
    size = 0, align = 1;
  }

  if ((r & VT_VALMASK) == VT_LOCAL)
  {
    sec = NULL;
    if (tcc_state->stack_protector)
      ssp_note_local(type);
    /* A slot is only as aligned as the frame: past that, the object is found
       inside a longer buffer at run time. */
    if (v && align > FRAME_SLOT_ALIGN && size > 0 && !(type->t & VT_VLA) && !struct_has_vla_member(type) &&
        !ad->asm_label && !NODATA_WANTED)
    {
      sym = overaligned_local_declare(v, type, ad, size, align, has_init);
      vreg = sym->vreg;
      addr = has_init ? loc : 0;
      p.local_offset = addr + size;
      if (has_init && ad->cleanup_func)
      {
        deferred_cleanup = ad->cleanup_func;
        deferred_cleanup_sym = sym;
        deferred_cleanup_scope = cur_scope;
      }
      goto local_done;
    }
#ifdef CONFIG_TCC_BCHECK
    if (bcheck && v)
    {
      /* add padding between stack variables for bound checking */
      loc -= align;
    }
#endif
#if PTR_SIZE == 8
    if (!has_init && v && (type->t & VT_ARRAY) && !(type->t & VT_VLA) && size > (1 << 30) && !NODATA_WANTED)
    {
      huge_local_to_vla(type, size);
      r |= VT_LVAL; /* a VLA's slot holds its data pointer (decl.c gives arrays none) */
    }
#endif
    if (type->t & VT_VLA)
    {
      /* VLA types need a pointer-sized slot for the alloca'd data pointer.
       * The VLA byte-size was already stored in a separate slot allocated
       * during type parsing (post_type); do not reuse that slot. */
      loc = (loc - PTR_SIZE) & -PTR_SIZE;
    }
    else if (!v || !((r & VT_LVAL) && ((type->t & VT_BTYPE) != VT_STRUCT) && !(type->t & VT_COMPLEX) &&
                     !TYPE_IS_X87_LDOUBLE(type->t)))
    {
      // allocate stack for variables that are not register allocation
      // candidates (an x87 long double is 16 bytes in memory, as a complex
      // double).  Complex types need explicit stack allocation since
      // they are too large for single vregs and use offset-based access
      // via __real__/__imag__.  An anonymous object (a compound literal,
      // !v) gets no vreg either: a scalar one without a slot sat at `loc`,
      // on top of the local allocated last.
      // VLA structs allocate a pointer slot instead of
      // the full struct — the actual data is VLA_ALLOC'd later.
      if (struct_has_vla_member(type))
        loc = (loc - PTR_SIZE) & -PTR_SIZE;
      else
      {
        /* Floor the SLOT alignment of word-or-larger aggregates at 4, whatever
         * the type says.  `align` is the C type's alignment, which a packed
         * aggregate's type drives to 1, so a
         * `& -1` leaves the local wherever the running `loc` happened to land
         * — odd offsets included.  The backend then cannot use LDRD/LDM to
         * marshal it by value (both fault on unaligned addresses on Cortex-M
         * regardless of UNALIGN_TRP) and falls back to one LDR per word.
         *
         * Packing controls the layout of fields WITHIN the object; it does not
         * require the object itself to be misaligned, so raising the slot's
         * alignment is standards-neutral.  It costs at most 3 bytes of frame
         * per such local and also spares every plain word access the unaligned
         * penalty. */
        int slot_align = align;
        if (size >= 4 && slot_align < 4 && (type->t & VT_BTYPE) == VT_STRUCT)
          slot_align = 4;
        loc = tcc_ir_frame_alloc(loc, size, -slot_align);
        tcc_ir_frame_note_type(loc, type);
      }
    }
    addr = loc;
    p.local_offset = addr + size;
#ifdef CONFIG_TCC_BCHECK
    if (bcheck && v)
    {
      /* add padding between stack variables for bound checking */
      loc -= align;
    }
#endif
    if (v)
    {
      /* local variable */
      sym = sym_push(v, type, r, addr);
#ifdef CONFIG_TCC_BCHECK
      if (bcheck)
        bcheck_local_decl(sym);
#endif
      if (yasc_pp_binding)
        yasc_pp_local_bind(sym); /* its plain pointer, followed (plain_param.c) */
      /* -Wlifetime: owned pointers and handles inside a local struct or array */
      if (tcc_state->ir && tcc_state->ir->lt_on && tcc_state->yasc && !(type->t & VT_VLA) &&
          ((type->t & VT_ARRAY) || (type->t & VT_BTYPE) == VT_STRUCT))
        tcc_ir_lt_note_slot(tcc_state->ir, addr, type, v, ad->yobj_dealloc);
      check_shadow(sym);
      vreg = sym->vreg;
      /* -W[maybe-]uninitialized: declared here with no value */
      if (!has_init && vreg >= 0 && tcc_ir_un_wanted())
        tcc_ir_un_add_var(tcc_state->ir, vreg, sym);
      /* yasc enforces initialization: the flow check follows a scalar
         (lifetime.c, un_check), not what is stored in an array, a struct or
         a complex value later -- those need a value here, or `= undefined` */
      else if (!has_init && vreg < 0 && !yasc_decl_undefined && tcc_state->yasc && tcc_ir_lt_active() &&
               !type_is_va_list_array(type))
      {
        const char *what = (type->t & VT_VLA)                      ? "a variable length array"
                           : (type->t & VT_ARRAY)                  ? "an array"
                           : (type->t & VT_BTYPE) == VT_STRUCT     ? (IS_UNION(type->t) ? "a union" : "a struct")
                                                                   : "this object";
        if (type->t & VT_VLA)
          tcc_warning_once(warn_lifetime, "'%s' has no value: yasc does not follow what is stored in %s later: write '= undefined'",
                           get_tok_str(v, NULL), what);
        else
          tcc_warning_once(warn_lifetime,
                           "'%s' has no value: yasc does not follow what is stored in %s later: initialize it, or write '= undefined'",
                           get_tok_str(v, NULL), what);
      }
      /* `= undefined`: followed until something is written to it (un_agg_check) */
      else if (!has_init && vreg < 0 && yasc_decl_undefined && tcc_state->yasc && tcc_ir_lt_active() &&
               !(type->t & VT_VLA))
        tcc_ir_un_add_agg(tcc_state->ir, addr, size, sym);
#ifdef CONFIG_TCC_ASM
      /* `register T x __asm("rN")`: x is an ordinary local whose value is
       * placed in rN only where it is an asm operand.  Record rN in sym->r
       * after sym_push, which gives register-candidate locals their vreg only
       * while the value mask still says VT_LOCAL -- recording it before left x
       * without a vreg, so its uses went to a stack slot that was never
       * allocated and aliased the previous local. */
      if (ad->asm_label)
      {
        int reg = asm_parse_regvar(ad->asm_label);
        if (reg >= 0)
          sym->r = (sym->r & ~VT_VALMASK) | reg;
      }
#endif
      if (ad->cleanup_func)
      {
        if (has_init)
        {
          /* Hold the cleanup entry back until the initializer has been parsed
             (it is linked into cur_scope->cl.s at the no_alloc label below).
             The object only comes into scope once its initializer completes,
             but registering it here would let a jump out of the initializer --
             a return / continue / break / goto inside a statement expression --
             walk cur_scope->cl.s and run the cleanup on an object whose
             initialization never finished.  GCC and clang run it only once the
             declaration is complete.
             See docs/bugs/cleanup-runs-on-variable-whose-initializer-jumped-out.md */
          deferred_cleanup = ad->cleanup_func;
          deferred_cleanup_sym = sym;
          deferred_cleanup_scope = cur_scope;
        }
        else
        {
          /* No initializer: the object is in scope as of this declaration, so
             there is no initializer that could jump out and run the cleanup
             early.  Register it now, as before. */
          Sym *cls = sym_push2(&all_cleanups, SYM_FIELD | ++cur_scope->cl.n, 0, 0);
          cls->prev_tok = sym;
          cls->cleanup_func = ad->cleanup_func;
          cls->next = cur_scope->cl.s;
          cur_scope->cl.s = cls;
        }
      }

      sym->a = ad->a;
      /* An explicit alignment on the declaration (or carried by a typedef)
       * must survive into register allocation: the home slot of a scalar
       * local is assigned there, not by the frame allocation above. */
      if (ad->a.aligned && vreg >= 0 && tcc_state->ir)
        tcc_ir_vreg_align_set(tcc_state->ir, vreg, 1 << (ad->a.aligned - 1));

      /* For small local arrays/vectors with an initializer, allocate a
       * buffer where init_putv will capture constant scalar values.
       * Lets later passes (e.g. __builtin_shuffle) treat the variable
       * as having compile-time-known contents when it is read-only. */
      if (has_init && size > 0 && size <= 256 && ((type->t & VT_ARRAY) || (type->t & VT_VECTOR)) &&
          !(type->t & VT_VLA))
      {
        SymLocalFacts *f = sym_facts(sym);
        f->const_init_data = tcc_mallocz(size);
        f->const_init_size = size;
        f->const_init_valid = 1;
        f->const_init_in_progress = 1;
        p.const_init_sym = sym;
        p.const_init_base = addr;
      }
    }
    else
    {
      /* push local reference */
      vset(type, r, addr);
      /* Anonymous compound literals (v==0): set up const_init_data tracking
       * via a dummy Sym so vector constant folding can read the data. */
      if (has_init && size > 0 && size <= 256 && ((type->t & VT_ARRAY) || (type->t & VT_VECTOR)) &&
          !(type->t & VT_VLA))
      {
        Sym *anon = sym_push2(&local_stack, SYM_FIRST_ANOM, type->t, addr);
        anon->type.ref = type->ref;
        SymLocalFacts *f = sym_facts(anon);
        f->const_init_data = tcc_mallocz(size);
        f->const_init_size = size;
        f->const_init_valid = 1;
        f->const_init_in_progress = 1;
        p.const_init_sym = anon;
        p.const_init_base = addr;
      }
    }
  local_done:;
  }
  else
  {
    sym = NULL;
    /* A file-scope object without an initializer is a tentative definition
     * (C11 6.9.2): the definition may still follow, or it is zero-filled at
     * the end of the TU (finalize_tentative_definitions). */
    const int tentative = v && global && !has_init
#ifdef CONFIG_TCC_BCHECK
                          && !bcheck
#endif
        ;
    if (v && global)
    {
      /* see if the symbol was already defined */
      sym = sym_find(v);
      if (sym)
      {
        if (p.flex_array_ref && (sym->type.t & type->t & VT_ARRAY) && sym->type.ref->c > type->ref->c)
        {
          /* flex array was already declared with explicit size
                  extern int arr[10];
                  int arr[] = { 1,2,3 }; */
          type->ref->c = sym->type.ref->c;
          size = type_size(type, &align);
        }
        patch_storage(sym, ad, type);
        /* The placement alignment follows the largest `aligned` declared
         * for the name across all its declarations (merge_symattr keeps
         * the maximum), not only the current declaration's: a tentative
         * object waits in COMMON with the alignment in its symbol value,
         * so a re-declaration with a larger one must raise the alignment
         * the object is placed with. */
        if (sym->a.aligned)
        {
          int syma = 1 << (sym->a.aligned - 1);
          if (syma > align)
            align = syma;
        }
        /* we accept several definitions of the same global variable. */
        if (!has_init && sym->c && elfsym(sym)->st_shndx != SHN_UNDEF)
        {
          ElfSym *esym = elfsym(sym);
          /* A tentative re-declaration skips re-allocation, but must
           * still raise the COMMON alignment when the merged aligned is
           * larger: finalize_tentative_definitions places the object in
           * .bss with the alignment recorded in its COMMON symbol value. */
          if (esym->st_shndx == SHN_COMMON && (int)esym->st_value < align)
            esym->st_value = align;
          if (!ad->section || esym->st_shndx == ad->section->sh_num)
            goto no_alloc;
        }
      }
    }

    /* allocate symbol in corresponding section */
    CType *tp = type;
    sec = ad->section;
    while ((tp->t & (VT_BTYPE | VT_ARRAY)) == (VT_PTR | VT_ARRAY))
      tp = &tp->ref->type;
    /* a variable the program writes makes its __attribute__((section))
     * section writable, as gcc marks it (find_section creates every named
     * section read-only).  Not tcc's own sections: string literals are
     * char[] placed in .rodata this way, and a writable .rodata stops the
     * string builtins folding over them. */
    if (sec && !(tp->t & VT_CONSTANT) && sec != rodata_section && sec != data_section &&
        sec != bss_section && !(sec->sh_flags & SHF_EXECINSTR))
      sec->sh_flags |= SHF_WRITE;
    if (!sec)
    {
      /* A tentative one waits in COMMON, const or not (below): the
       * definition that may follow is placed where it belongs, and one
       * nothing refers to is dropped (prune_unused_statics). */
      if ((tp->t & VT_CONSTANT) && !tentative)
      {
        /* RELRO: with -share-rodata, a const object whose type contains a
           pointer can hold a relocation, so it must live in the writable
           per-process data segment (GOTOFF-addressed, like .data) — leaving
           .rodata pure-const and shareable read-only across processes. */
        if (tcc_state->share_rodata && type_contains_pointer(type))
        {
          sec = data_section;
        }
        else
        {
          sec = rodata_section;
        }
      }
      else if (has_init)
      {
        sec = data_section;
        /*if (tcc_state->g_debug & 4)
            tcc_warning("rw data: %s", get_tok_str(v, 0));*/
      }
      /* A tentative one waits in COMMON: its definition would move it to
       * .data, leaving the .bss bytes it took unused. */
      else if (tcc_state->nocommon && !tentative)
        sec = bss_section;
    }

    /* A static object of a function parsed for its diagnostics only. */
    if (sec && tcc_state->check_only)
      sec = tcc_state->check_scratch;
    if (sec)
    {
      if (!tentative_storage_reuse(sym, has_init, sec, size, align, &addr))
        addr = section_add(sec, size, align);
#ifdef CONFIG_TCC_BCHECK
      /* add padding if bound check */
      if (bcheck)
        section_add(sec, 1, 1);
#endif
    }
    else
    {
      addr = align; /* SHN_COMMON is special, symbol value is align */
      sec = common_section;
    }

    if (v)
    {
      if (!sym)
      {
        sym = sym_push(v, type, r | VT_SYM, 0);
        vreg = sym->vreg;
        patch_storage(sym, ad, NULL);
        if (local_stack) /* a static local */
          check_shadow(sym);
      }
      /* update symbol definition */
      put_extern_sym(sym, sec, addr, size);
      if (sym->a.used && local_stack && sym->c > 0)
      {
        TCCState *s1 = tcc_state;
        s1->gc_used_syms = tcc_realloc(s1->gc_used_syms, (s1->nb_gc_used_syms + 1) * sizeof *s1->gc_used_syms);
        s1->gc_used_syms[s1->nb_gc_used_syms++] = sym->c;
      }
      if (tentative && !sym->a.tentative)
      {
        sym->a.tentative = 1;
        dynarray_add(&tcc_state->tentative_syms, &tcc_state->nb_tentative_syms, sym);
      }
      else if (!tentative)
        sym->a.tentative = 0;
    }
    else
    {
      /* push global reference */
      vpush_ref(type, sec, addr, size);
      sym = vtop->sym;
      vtop->r |= r;
    }

#ifdef CONFIG_TCC_BCHECK
    /* handles bounds now because the symbol must be defined
       before for the relocation */
    if (bcheck)
    {
      addr_t *bounds_ptr;

      greloca(bounds_section, sym, bounds_section->data_offset, R_DATA_PTR, 0);
      /* then add global bound info */
      bounds_ptr = section_ptr_add(bounds_section, 2 * sizeof(addr_t));
      bounds_ptr[0] = 0; /* relocated */
      bounds_ptr[1] = size;
    }
#endif
  }

  /* A `static` local in a defer body: remember it for the later copies,
   * but only a real allocation (a CODE_OFF / check-only first copy got
   * no ELF symbol, and the next copy must allocate for real). */
  if (v && !global && local_stack && defer_body_active())
    defer_static_remember(sym, v, type);

  if ((type->t & VT_VLA) || ((r & VT_VALMASK) == VT_LOCAL && struct_has_vla_member(type)))
  {
    if ((tcc_state->warn_vla & WARN_ON) && diag_stack_site())
    {
      if (v && v < SYM_FIRST_ANOM)
        tcc_warning_c(warn_vla)("%i:variable length array '%s' is used", file->line_num, get_tok_str(v, NULL));
      else
        tcc_warning_c(warn_vla)("%i:variable length array is used", file->line_num);
    }
  }
  if (type->t & VT_VLA)
  {
    int a;

    if (NODATA_WANTED)
      goto no_alloc;

    if (tcc_state->ir)
      tcc_state->force_frame_pointer = 1;

    /* save before-VLA stack pointer if needed */
    if (cur_scope->vla.num == 0)
    {
      if (cur_scope->prev && cur_scope->prev->vla.num)
      {
        cur_scope->vla.locorig = cur_scope->prev->vla.loc;
      }
      else
      {
        /* No outer VLA active: lazily allocate a slot and save the current SP
         * as the "before VLA" restore point for VLAs introduced in this scope. */
        loc -= PTR_SIZE;
        if (tcc_state->ir)
        {
          tcc_ir_gen_vla_sp_save(tcc_state->ir, loc);
        }
        else
        {
          gen_vla_sp_save(loc);
        }
        cur_scope->vla.locorig = loc;
      }
    }

    vpush_type_size(type, &a);
    if (ad->a.aligned && (1 << (ad->a.aligned - 1)) > a)
      a = 1 << (ad->a.aligned - 1); /* aligned(N) on the variable raises the allocation's alignment */
#ifdef CONFIG_TCC_BCHECK
    /* -b: a byte more, so the VLA's one-past-the-end address is not the next
       object's (bcheck_vla registers its own size) */
    if (bcheck && v)
    {
      vpushi(1);
      gen_op('+');
    }
#endif
    if (tcc_state->ir)
    {
      /* vtop holds the runtime allocation size (bytes). Emit an IR op that
       * adjusts SP and aligns it. */
      SValue size_sv = *vtop;
      tcc_ir_gen_vla_alloc(tcc_state->ir, &size_sv, a);
      vpop();
    }
    else
    {
      gen_vla_alloc(type, a);
    }
#if defined TCC_TARGET_PE && defined TCC_TARGET_X86_64
    /* on _WIN64, because of the function args scratch area, the
       result of alloca differs from RSP and is returned in RAX.  */
    gen_vla_result(addr), addr = (loc -= PTR_SIZE);
#endif

    if (tcc_state->ir)
    {
      tcc_ir_gen_vla_sp_save(tcc_state->ir, addr);
    }
    else
    {
      gen_vla_sp_save(addr);
    }
#ifdef CONFIG_TCC_BCHECK
    if (bcheck && v)
      bcheck_vla(sym, type, addr);
#endif
    if (vla_zero_init)
    {
      vla_zero_init = 0;
      init_vla_zero(type, addr);
    }
    cur_scope->vla.loc = vla_new_restore_point();
    cur_scope->vla.num++;
  }
  else if ((r & VT_VALMASK) == VT_LOCAL && struct_has_vla_member(type) && !NODATA_WANTED)
  {
    /* The struct contains VLA member(s) stored inline.  Allocate the
       entire struct (fixed + VLA portions) dynamically via VLA_ALLOC.
       The struct is accessed indirectly through a pointer stored at addr. */
    int a;

    if (tcc_state->ir)
      tcc_state->force_frame_pointer = 1;

    /* save before-VLA stack pointer if needed */
    if (cur_scope->vla.num == 0)
    {
      if (cur_scope->prev && cur_scope->prev->vla.num)
      {
        cur_scope->vla.locorig = cur_scope->prev->vla.loc;
      }
      else
      {
        loc -= PTR_SIZE;
        if (tcc_state->ir)
        {
          tcc_ir_gen_vla_sp_save(tcc_state->ir, loc);
        }
        else
        {
          gen_vla_sp_save(loc);
        }
        cur_scope->vla.locorig = loc;
      }
    }

    /* Compute total runtime struct size: fixed_component + sum of VLA sizes */
    vpush_type_size(type, &a);
    if (ad->a.aligned && (1 << (ad->a.aligned - 1)) > a)
      a = 1 << (ad->a.aligned - 1); /* aligned(N) on the variable raises the allocation's alignment */
#ifdef CONFIG_TCC_BCHECK
    if (bcheck && v)
    {
      vpushi(1);
      gen_op('+');
    }
#endif

    if (tcc_state->ir)
    {
      SValue size_sv = *vtop;
      tcc_ir_gen_vla_alloc(tcc_state->ir, &size_sv, a);
      vpop();
    }
    else
    {
      gen_vla_alloc(type, a);
    }

    /* Save the allocated address (current SP after VLA_ALLOC) to the
       struct's addr slot, which was already reserved by loc -= PTR_SIZE
       at declaration time (addr already points to a PTR_SIZE slot). */
    if (tcc_state->ir)
    {
      tcc_ir_gen_vla_sp_save(tcc_state->ir, addr);
    }
    else
    {
      gen_vla_sp_save(addr);
    }
#ifdef CONFIG_TCC_BCHECK
    if (bcheck && v)
      bcheck_vla(sym, type, addr);
#endif
    cur_scope->vla.loc = vla_new_restore_point();
    cur_scope->vla.num++;
  }
  else if (has_init)
  {
    p.sec = sec;

    /* NRVO: for a local _Complex initializer, hint that the first
     * sret-returning call inside the initializer expression may write
     * directly to this variable's slot instead of a fresh temp.
     *
     * Limited to VT_COMPLEX for now: VT_STRUCT locals are sometimes
     * placed at offsets that don't match the addr computed here (they
     * may be spilled later by the register allocator), so the NRVO
     * pointer would point at the wrong slot. */
    int saved_nrvo_active = tcc_state->nrvo_target_active;
    int saved_nrvo_loc = tcc_state->nrvo_target_loc;
    int saved_nrvo_vreg = tcc_state->nrvo_target_vreg;
    int saved_nrvo_size = tcc_state->nrvo_target_size;
    int saved_nrvo_align = tcc_state->nrvo_target_align;
    int saved_nrvo_ptr_vreg = tcc_state->nrvo_target_ptr_vreg;
    if (!sec && tcc_state->ir &&
        ((type->t & VT_BTYPE) == VT_STRUCT || (type->t & VT_COMPLEX)) && nrvo_rhs_is_direct_call())
    {
      int nrvo_size, nrvo_align;
      nrvo_size = type_size(type, &nrvo_align);
      tcc_state->nrvo_target_active = 1;
      tcc_state->nrvo_target_loc = addr;
      tcc_state->nrvo_target_vreg = vreg;
      tcc_state->nrvo_target_size = nrvo_size;
      tcc_state->nrvo_target_align = nrvo_align;
      tcc_state->nrvo_target_ptr_vreg = -1;
    }

    /* Large constant local array: lower as a single memcpy from a .rodata
     * template (matching GCC) instead of memset + a store per non-zero
     * element.  Probe the initializer into a throwaway template; only if it
     * is entirely load-time-constant do we emit the memcpy and skip the
     * per-element path.  Otherwise rewind and fall through to normal init. */
    int templated = 0;
    if (!sec && tcc_state->ir && has_init && !NOSTATIC_WANTED && (type->t & VT_ARRAY) && !(type->t & VT_VLA) &&
        !(type->t & VT_COMPLEX) && size > 256)
    {
      /* Both paths leave the live token at the start of the initializer:
       * the unknown-size path has reset the macro to its start, and the
       * known-size path is reading the live stream.  Only divert brace
       * initializers (strings are already bulk-copied elsewhere). */
      if (tok == '{')
        templated = decl_init_template(&p, type, &init_str, addr, size, align);
    }

    /* The const_init buffer only records a brace list (or string literal)
     * element by element; an expression initializer (`v4 t = a;`) leaves its
     * bytes unknown. */
    if (p.const_init_sym && tok != '{' && !TOK_IS_STR(tok))
      sym_facts_peek(p.const_init_sym)->const_init_valid = 0;

    if (!templated)
    {
      /* -Wuninitialized: a named local's initializer reading it (parse_init_elem,
         init_self_ir).  The enclosing one's state waits on a static stack: no
         frame growth on the recursive parse path. */
      if (!sec && v && !(type->t & VT_VLA) && size > 0)
        init_self_push(addr, size, v, vreg);
      else
        init_self_push(0, 0, 0, -1);
      decl_initializer(&p, type, addr, DIF_FIRST, vreg);
      init_self_pop();
    }
    init_ovr_free(&p);
    overaligned_local_init_copy(sym, addr, size);

    if (p.const_init_sym)
      sym_facts_peek(p.const_init_sym)->const_init_in_progress = 0;

    tcc_state->nrvo_target_ptr_vreg = saved_nrvo_ptr_vreg;
    tcc_state->nrvo_target_active = saved_nrvo_active;
    tcc_state->nrvo_target_loc = saved_nrvo_loc;
    tcc_state->nrvo_target_vreg = saved_nrvo_vreg;
    tcc_state->nrvo_target_size = saved_nrvo_size;
    tcc_state->nrvo_target_align = saved_nrvo_align;

    /* patch flexible array member size back to -1, */
    /* for possible subsequent similar declarations */
    if (flexible_array)
      flexible_array->type.ref->c = -1;
  }

no_alloc:
  /* The initializer (if any) has been parsed by the time control reaches here
     (the two 'goto no_alloc' above are a re-declared global and a VLA under
     NODATA_WANTED, neither of which parses an initializer), so a cleanup held
     back at the declaration is now safe to register: the declaration is
     complete, and a jump out of the initializer will not have seen it. */
  if (deferred_cleanup)
  {
    struct scope *sc = deferred_cleanup_scope;
    Sym *cls = sym_push2(&all_cleanups, SYM_FIELD | ++sc->cl.n, 0, 0);
    cls->prev_tok = deferred_cleanup_sym;
    cls->cleanup_func = deferred_cleanup;
    cls->next = sc->cl.s;
    sc->cl.s = cls;
  }
  if (union_flex)
    union_flex->c = -1;
  if (flexible_array && flex_orig_ref)
    flexible_array->type.ref = flex_orig_ref;
  /* restore parse state if needed */
  if (init_str)
  {
    end_macro_to(init_str);
    next();
  }

  nocode_wanted = saved_nocode_wanted;
}
