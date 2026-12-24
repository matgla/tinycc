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

/* atomic.c -- C11 atomic builtin parsing.
 * Split out of tccgen.c; see docs/plan_tccgen_split.md. */

#include "gen_priv.h"

static CType atomic_uint_type(int size);
static int atomic_needs_uint_type(CType *atom);

#define __ATOMIC_SEQ_CST_VALUE 5 /* the memory orders as <stdatomic.h> numbers them */

/* __atomic_load/__atomic_store of a 1-, 2- or 4-byte object, inline: a plain
 * LDR/STR of those sizes is single-copy atomic on ARMv7-M/ARMv8-M, and the
 * ordering is the standard C11 mapping for the architecture --
 *   load:  relaxed: ldr;  acquire/consume/seq_cst: lda    (v7-M: ldr; dmb)
 *   store: relaxed: str;  release/seq_cst: stl     (v7-M: dmb; str [; dmb])
 * with an order that is not a constant, or not valid for the access, taken
 * as seq_cst.  A relaxed access is a volatile one, so it is neither dropped,
 * merged nor moved out of a loop.  An ordered one is a call the backend
 * emits as that instruction where its operands are
 * (thumb_inline_atomic_call), which writes no register but the loaded value
 * and to every pass reads and writes memory: no pass merges it with another
 * access or hoists it.  Seq_cst as LDA/STL is the ARMv8 mapping gcc and
 * LLVM use; it is sound only because everything else agrees -- a seq_cst
 * read-modify-write is LDAEX/STLEX with no DMB (atomic_order_flags), an STL
 * followed by an LDA is never reordered, and the runtime's helpers fence on
 * both sides.  A volatile access would also make every pass treat each
 * unmarked access of the whole function (of any caller it is inlined into)
 * as possibly volatile -- Zig's InternPool accessors do an acquire load on
 * every lookup.
 * Read-modify-write stays a call unless -minline-atomics: an LDREX/STREX
 * loop never completes on the RP2350's PSRAM, so how to make it atomic is the
 * runtime's to decide (inline_atomic_rmw).
 * vtop holds the arguments the template left: [ptr, order] for a load,
 * [ptr, value, order] for a store.  Returns 0 to fall back to the call. */
static int inline_atomic_access(int atok, int size, CType *atom)
{
#if defined TCC_TARGET_ARM
  if (!tcc_state->ir || NOEVAL_WANTED || (size != 1 && size != 2 && size != 4) ||
      (atok != TOK___atomic_load && atok != TOK___atomic_load_n && atok != TOK___atomic_store))
    return 0;
  int order = __ATOMIC_SEQ_CST_VALUE;
  if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
    order = (int)vtop->c.i;
  vpop();
  const int load = atok == TOK___atomic_load || atok == TOK___atomic_load_n;
  if (load ? order != 0 && order != 1 && order != 2 : order != 0 && order != 3)
    order = __ATOMIC_SEQ_CST_VALUE;
  /* A struct, union, _Complex or floating object is accessed as the
   * unsigned integer of its size.  LDA/STL need a naturally aligned
   * address, so an ordered access to an object whose alignment is
   * below its size (a char-array or packed struct) takes the plain
   * volatile access below instead -- a plain LDR/STR does not fault
   * unaligned, and the volatile access keeps the compiler from
   * merging or hoisting it. */
  int atom_align;
  type_size(atom, &atom_align);
  CType eff = atomic_needs_uint_type(atom) ? atomic_uint_type(size) : *atom;
  if (order != 0 && atom_align >= size)
  {
    /* __tcc_ax_lda<size>_<flags> / __tcc_ax_stl<size>_<flags>, the flags as
     * a read-modify-write's (atomic_order_flags): 1 acquire, 2 release, and
     * 4 seq_cst, which only the ARMv7-M DMB mapping needs (a store's
     * trailing DMB). */
    char name[32];
    const int flags = (load ? 1 : 2) | (order == __ATOMIC_SEQ_CST_VALUE ? 4 : 0);
    if (load)
    {
      snprintf(name, sizeof(name), "__tcc_ax_lda%d_%d", size, flags);
      gen_internal_call(name, 1, &eff);
      return 1;
    }
    CType void_type = {.t = VT_VOID};
    snprintf(name, sizeof(name), "__tcc_ax_stl%d_%d", size, flags);
    gen_internal_call(name, 2, &void_type);
    vpop();
    return 1;
  }
  CType vol = eff;
  vol.t |= VT_VOLATILE;
  if (load)
  {
    mk_pointer(&vol);
    vtop->type = vol;
    indir();
    gv(RC_INT);
    return 1;
  }
  vswap();
  mk_pointer(&vol);
  vtop->type = vol;
  indir();
  vswap();
  vstore();
  vpop();
  return 1;
#else
  (void)atok;
  (void)size;
  (void)atom;
  return 0;
#endif
}

/* The memory order on top of the stack, popped: a constant, or seq_cst. */
/* used by the ARM inline expansions only (x86_64 calls the library) */
__attribute__((unused)) static int atomic_pop_order(void)
{
  int order = __ATOMIC_SEQ_CST_VALUE;
  if ((vtop->r & (VT_VALMASK | VT_LVAL | VT_SYM)) == VT_CONST)
    order = (int)vtop->c.i;
  vpop();
  return order < 0 || order > __ATOMIC_SEQ_CST_VALUE ? __ATOMIC_SEQ_CST_VALUE : order;
}

/* The ordering an inline read-modify-write needs, as the flags of its
 * helper's name (tcc_gen_machine_func_call_mop reads them back):
 *   1 acquire: LDAEX (consume, acquire, acq_rel, seq_cst)
 *   2 release: STLEX (release, acq_rel, seq_cst)
 *   4 seq_cst: nothing more on ARMv8-M, where a seq_cst load is LDA and a
 *     store STL (inline_atomic_access), and STLEX is never reordered with a
 *     later LDA; ARMv7-M's DMB mapping already fences both sides. */
/* used by the ARM inline expansions only (x86_64 calls the library) */
__attribute__((unused)) static int atomic_order_flags(int order)
{
  static const unsigned char flags[] = {0, 1, 1, 2, 3, 7};
  return flags[order];
}

/* Pops the value on top of the stack into a register and returns it. */
/* used by the ARM inline expansions only (x86_64 calls the library) */
__attribute__((unused)) static SValue atomic_pop_reg(void)
{
  gv(RC_INT);
  SValue v = *vtop;
  vpop();
  return v;
}

/* -minline-atomics: __atomic_compare_exchange, __atomic_exchange and the
 * fetch-and-op family on a 1-, 2- or 4-byte integer or pointer, inline.  The
 * frontend still emits a call -- to __tcc_ax_<op><size>_<flags>, with the
 * pointer in R0 and the operands in R1 (and R2) -- so every pass treats it
 * as one that reads and writes any memory; the ARM backend then emits an
 * LDREX/STREX loop in place of the BL that returns the old value in R0
 * (thumb_inline_atomic_call).  Off by default: an exclusive store to the
 * RP2350's PSRAM never succeeds, so only code that keeps its atomics in SRAM
 * -- the YasOS kernel -- may opt in; everything else calls the runtime.
 * vtop holds the arguments the template left: [ptr, expected-ptr, desired,
 * weak, success, failure] for a compare-exchange, [ptr, value, order] for the
 * rest (__atomic_exchange's result pointer is already off the stack).
 * Returns 0 to fall back to the call. */
/* used by the ARM inline expansions only (x86_64 calls the library) */
__attribute__((unused)) static int inline_atomic_rmw_ok(int atok, int size, CType *atom)
{
#if defined TCC_TARGET_ARM
  const int bt = atom->t & VT_BTYPE;
  return tcc_state->inline_atomics && tcc_state->ir && !NOEVAL_WANTED && (size == 1 || size == 2 || size == 4) &&
         atok >= TOK___atomic_exchange && atok <= TOK___atomic_nand_fetch &&
         (bt == VT_BYTE || bt == VT_SHORT || bt == VT_INT || bt == VT_BOOL || bt == VT_PTR);
#else
  (void)atok;
  (void)size;
  (void)atom;
  return 0;
#endif
}

/* A pointer argument the inline expansions dereference and nothing else:
 * the expected pointer of a compare-exchange (read, and written back on
 * failure), and the value pointer of an exchange, compare-exchange or store
 * (read once).  True when that expansion is inline, so parse_atomic may keep
 * its `&local` unmarked; a store's value is inline whatever
 * -minline-atomics says (inline_atomic_access), the rest only under it. */
static int atomic_ptr_arg_inline(char spec, int atok, int size, CType *atom)
{
#if defined TCC_TARGET_ARM
  if (spec == 'p')
    return atok == TOK___atomic_compare_exchange && inline_atomic_rmw_ok(atok, size, atom);
  if (spec == 'l')
    return inline_atomic_rmw_ok(atok, size, atom) ||
           (atok == TOK___atomic_store && tcc_state->ir && !NOEVAL_WANTED &&
            (size == 1 || size == 2 || size == 4));
#else
  (void)spec;
  (void)atok;
  (void)size;
  (void)atom;
#endif
  return 0;
}

/* OPTYPE: the type the operand is operated as when it is a pointer object
 * (unsigned int, so add/sub fetch stay unscaled), NULL otherwise. */
static int inline_atomic_rmw(int atok, int size, CType *atom, CType *ct, CType *optype)
{
#if defined TCC_TARGET_ARM
  static const char *const ops[] = {"xchg", "cas", "add", "sub", "or", "xor", "and", "nand",
                                    "add", "sub", "or", "xor", "and", "nand"};
  if (!inline_atomic_rmw_ok(atok, size, atom))
    return 0;
  char name[40];
  if (atok == TOK___atomic_compare_exchange)
  {
    int flags = atomic_order_flags(atomic_pop_order());
    flags |= atomic_order_flags(atomic_pop_order());
    vpop(); /* weak: a strong compare-exchange is a valid weak one */
    SValue desired = atomic_pop_reg();
    /* `&local` stays an address (parse_atomic kept the local unmarked):
     * *expected is then the variable itself. */
    SValue expected_ptr;
    if ((vtop->r & (VT_VALMASK | VT_LVAL)) == VT_LOCAL)
    {
      expected_ptr = *vtop;
      vpop();
    }
    else
      expected_ptr = atomic_pop_reg();
    SValue ptr = atomic_pop_reg();
    /* *expected is a plain object; tcc's _Atomic is VT_VOLATILE, which the
     * cast to the atomic's pointer type gave it. */
    vpushv(&expected_ptr);
    indir();
    vtop->type.t &= ~VT_VOLATILE;
    SValue expected = atomic_pop_reg();
    vpushv(&ptr);
    vpushv(&expected);
    vpushv(&desired);
    snprintf(name, sizeof(name), "__tcc_ax_cas%d_%d", size, flags);
    gen_internal_call(name, 3, atom);
    gen_cast(atom); /* the helper's zero extension, to compare with expected */
    SValue old = atomic_pop_reg();
    /* Success is old == expected; a failure closes the reservation the
     * loop's LDREX left open (thumb_inline_atomic_call: a successful STREX
     * already closed it) and writes old back to *expected. */
    vpushv(&old);
    vpushv(&expected);
    gen_op(TOK_EQ);
    SValue ok = atomic_pop_reg();
    vpushv(&old);
    vpushv(&expected);
    gen_op(TOK_NE);
    int skip = tcc_ir_codegen_test_gen(tcc_state->ir, 1, -1);
    CType void_type = {.t = VT_VOID};
    gen_internal_call("__tcc_mc_clrex", 0, &void_type);
    vpop();
    vpushv(&expected_ptr);
    indir();
    vtop->type.t &= ~VT_VOLATILE;
    vpushv(&old);
    vstore();
    vpop();
    tcc_ir_backpatch_to_here(tcc_state->ir, skip);
    vpushv(&ok);
    return 1;
  }
  const int flags = atomic_order_flags(atomic_pop_order());
  const int op_fetch = atok >= TOK___atomic_add_fetch;
  SValue value = atomic_pop_reg();
  SValue ptr = atomic_pop_reg();
  vpushv(&ptr);
  vpushv(&value);
  snprintf(name, sizeof(name), "__tcc_ax_%s%d_%d", ops[atok - TOK___atomic_exchange], size, flags);
  gen_internal_call(name, 2, optype ? optype : atom);
  if (op_fetch)
  {
    /* The new value, from the old one. The old value is cast to OPTYPE:
     * a pointer object is added/subtracted as an unsigned int, unscaled
     * (parse_atomic's 'a' case), so the op never scales by the pointee. */
    static const int arith[] = {'+', '-', '|', '^', '&', '&'};
    const int k = atok - TOK___atomic_add_fetch;
    gen_cast(optype ? optype : ct);
    vpushv(&value);
    gen_op(arith[k]);
    if (atok == TOK___atomic_nand_fetch)
    {
      vpushi(-1);
      gen_op('^');
    }
  }
  return 1;
#else
  (void)atok;
  (void)size;
  (void)atom;
  (void)ct;
  (void)optype;
  return 0;
#endif
}

/* A call of NAME taking the CALL_ARGC values on top of the stack as its
 * arguments.  Leaves the result, of type CT, on top: a constant 0 for a void
 * CT, else the returned register, narrow types marked for the extension the
 * helpers do not promise.  Also the call an inline asm of system instructions
 * becomes (tccasm.c). */
ST_FUNC void gen_internal_call(const char *name, int call_argc, CType *ct)
{
  const int stack_count = call_argc + 1;
  const int call_id = tcc_state->ir ? tcc_state->ir->next_call_id++ : 0;
  SValue param_num;
  SValue call_id_sv;
  int t;

  vpush_helper_func(tok_alloc_const(name));
  vrott(stack_count);

  svalue_init(&param_num);
  param_num.vr = -1;
  param_num.r = VT_CONST;
  for (t = 0; t < call_argc; ++t)
  {
    param_num.c.i = TCCIR_ENCODE_PARAM(call_id, t);
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVAL, &vtop[-call_argc + 1 + t], &param_num, NULL);
  }

  call_id_sv = tcc_ir_svalue_call_id_argc(call_id, call_argc);
  /* A call without arguments still needs its call site (as gfunc_call). */
  if (!call_argc)
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCPARAMVOID, NULL, &call_id_sv, NULL);
  if ((ct->t & VT_BTYPE) == VT_VOID)
  {
    tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVOID, &vtop[-call_argc], &call_id_sv, NULL);
    vtop -= stack_count;
    vpushi(0);
    vtop->type = *ct;
    vtop->r = VT_CONST;
    return;
  }

  SValue dest;
  svalue_init(&dest);
  dest.type = *ct;
  dest.r = 0;
  dest.vr = tcc_ir_get_vreg_temp(tcc_state->ir);
  tcc_ir_put(tcc_state->ir, TCCIR_OP_FUNCCALLVAL, &vtop[-call_argc], &call_id_sv, &dest);

  vtop -= stack_count;
  vpushi(0);
  vtop->type = *ct;
  vtop->vr = dest.vr;
  PUT_R_RET(vtop, ct->t);
  t = ct->t & VT_BTYPE;
  if (t == VT_BYTE || t == VT_SHORT || t == VT_BOOL)
  {
#ifdef PROMOTE_RET
    vtop->r |= BFVAL(VT_MUSTCAST, 1);
#else
    vtop->type.t = VT_INT;
#endif
  }
}

/* The unsigned integer type of an atomic object of `size` bytes: the
 * __atomic_*_N helpers take uintN_t, so a struct, _Complex or float value
 * operand is passed as its bits, not by its C type (an 8-byte struct of
 * alignment-4 members would otherwise go in r1:r2 instead of r2:r3, and a
 * _Complex short as its real half only). */
static CType atomic_uint_type(int size)
{
  CType t;
  t.t = (size == 1 ? VT_BYTE : size == 2 ? VT_SHORT : size == 4 ? VT_INT : VT_LLONG) | VT_UNSIGNED;
  t.ref = NULL;
  return t;
}

/* True when the atomic object is not an integer or a pointer, so its value
 * operands of a sized helper must be passed as that integer type.  A
 * _Complex keeps its element's btype with the VT_COMPLEX flag. */
static int atomic_needs_uint_type(CType *atom)
{
  if (atom->t & VT_COMPLEX)
    return 1;
  switch (atom->t & VT_BTYPE)
  {
  case VT_BYTE:
  case VT_SHORT:
  case VT_INT:
  case VT_LLONG:
  case VT_BOOL:
  case VT_PTR:
    return 0;
  default:
    return 1;
  }
}

void parse_atomic(int atok)
{
  int size, align, arg, save = 0;
  CType *atom, *atom_ptr, ct = {0};
  /* The type the operand is operated as when it is a pointer object: an
   * unsigned int, so add/sub fetch stay unscaled (parse_atomic's 'a' case). */
  CType ptr_op = {0};
  SValue store;
  char buf[40];
  static const char *const templates[] = {/*
                                           * Each entry consists of callback and function template.
                                           * The template represents argument types and return type.
                                           *
                                           * ? void (return-only)
                                           * b bool
                                           * a atomic
                                           * A read-only atomic
                                           * p pointer to memory
                                           * v value
                                           * l load pointer
                                           * s save pointer
                                           * m memory model
                                           */

                                          /* keep in order of appearance in tcctok.h: */
                                          /* __atomic_store */ "alm.?",
                                          /* __atomic_load */ "Asm.v",
                                          /* __atomic_load_n */ "Am.v",
                                          /* __atomic_exchange */ "alsm.v",
                                          /* __atomic_compare_exchange */ "aplbmm.b",
                                          /* __atomic_fetch_add */ "avm.v",
                                          /* __atomic_fetch_sub */ "avm.v",
                                          /* __atomic_fetch_or */ "avm.v",
                                          /* __atomic_fetch_xor */ "avm.v",
                                          /* __atomic_fetch_and */ "avm.v",
                                          /* __atomic_fetch_nand */ "avm.v",
                                          /* __atomic_and_fetch */ "avm.v",
                                          /* __atomic_sub_fetch */ "avm.v",
                                          /* __atomic_or_fetch */ "avm.v",
                                          /* __atomic_xor_fetch */ "avm.v",
                                          /* __atomic_and_fetch */ "avm.v",
                                          /* __atomic_nand_fetch */ "avm.v",
                                          /* __atomic_store_n */ "avm.?",
                                          /* __atomic_exchange_n */ "avm.v",
                                          /* __atomic_compare_exchange_n */ "apvbmm.b"};
  const char *template = templates[(atok - TOK___atomic_store)];
  /* The generic form of a value form (see below). */
  const int atok_n = atok == TOK___atomic_compare_exchange_n ? TOK___atomic_compare_exchange : atok;

  atom = atom_ptr = NULL;
  size = 0; /* pacify compiler */
  next();
  skip('(');
  for (arg = 0;;)
  {
    /* The pointer arguments an inline expansion dereferences and nothing
     * else (atomic_ptr_arg_inline): usually `&local`.  Taking the address
     * would keep the local in memory for good -- a Zig optional on the spin
     * lock's path stayed a stack round trip, its test a 0/1 value, and a
     * compare-exchange's desired did the same -- so the locals unary &
     * names here stay unmarked if the argument comes out as just their
     * address, with no code for it; anything else marks them. */
    const int defer = atomic_ptr_arg_inline(template[arg], atok_n, size, atom);
    const int insns_before = defer ? tcc_state->ir->next_instruction_index : 0;
    /* An atomic inside an atomic's argument: keep the outer argument's list. */
    const unsigned char outer_defer = tcc_state->defer_addrtaken, outer_nb = tcc_state->nb_deferred_addrtaken;
    Sym *outer_syms[4];
    memcpy(outer_syms, tcc_state->deferred_addrtaken, sizeof(outer_syms));
    tcc_state->defer_addrtaken = defer;
    tcc_state->nb_deferred_addrtaken = 0;
    expr_eq();
    if (defer)
    {
      /* Pure: one & of one local, whose address is the one instruction the
       * argument made -- its LEA, still in vtop.  Then the LEA goes and the
       * argument becomes the local's address again, never materialized. */
      TCCIRState *ir = tcc_state->ir;
      IRQuadCompact *lea = ir->next_instruction_index == insns_before + 1 ? &ir->compact_instructions[insns_before] : NULL;
      const int same_repr = (vtop->type.t & VT_BTYPE) != VT_PTR ||
                            ((pointed_type(&vtop->type)->t ^ tcc_state->deferred_addr_lval.type.t) &
                             (VT_BTYPE | VT_UNSIGNED)) == 0;
      const int pure = tcc_state->nb_deferred_addrtaken == 1 && lea && lea->op == TCCIR_OP_LEA &&
                       !(vtop->r & VT_LVAL) && (vtop->r & VT_VALMASK) != VT_CONST && vtop->vr >= 0 &&
                       irop_get_vreg(tcc_ir_op_get_dest(ir, lea)) == vtop->vr &&
                       tcc_state->deferred_addr_lval.sym == tcc_state->deferred_addrtaken[0] &&
                       same_repr;
      if (pure)
      {
        CType ptr_type = vtop->type;
        lea->op = TCCIR_OP_NOP;
        *vtop = tcc_state->deferred_addr_lval;
        vtop->r &= ~VT_LVAL;
        vtop->type = ptr_type;
      }
      else
        for (int k = 0; k < tcc_state->nb_deferred_addrtaken; k++)
        {
          tcc_state->deferred_addrtaken[k]->a.addrtaken = 1;
          tcc_ir_set_addrtaken(tcc_state->ir, tcc_state->deferred_addrtaken[k]->vreg);
        }
    }
    tcc_state->defer_addrtaken = outer_defer;
    tcc_state->nb_deferred_addrtaken = outer_nb;
    memcpy(tcc_state->deferred_addrtaken, outer_syms, sizeof(outer_syms));
    switch (template[arg])
    {
    case 'a':
    case 'A':
      atom_ptr = &vtop->type;
      if ((atom_ptr->t & VT_BTYPE) != VT_PTR)
        expect("pointer");
      atom = pointed_type(atom_ptr);
      size = type_size(atom, &align);
      if (size > 8 || (size & (size - 1)) ||
          (atok >= TOK___atomic_fetch_add && atok <= TOK___atomic_nand_fetch &&
           !(is_integer_btype(atom->t & VT_BTYPE) || (atom->t & VT_BTYPE) == VT_PTR)))
        expect("integral or integer-sized pointer target type");
      if ((atom->t & VT_BTYPE) == VT_PTR &&
          atok >= TOK___atomic_fetch_add && atok <= TOK___atomic_nand_fetch)
      {
        /* gcc and clang accept a pointer object for the add/sub fetch forms,
         * performing them "as if the operands were of the uintptr_t type":
         * the object is a pointer-sized unsigned integer, added/subtracted
         * unscaled, the result cast back to the pointer type. or/xor/and/nand
         * on a pointer stay an error (clang rejects them). */
        if (!(atok == TOK___atomic_fetch_add || atok == TOK___atomic_fetch_sub ||
              atok == TOK___atomic_add_fetch || atok == TOK___atomic_sub_fetch))
          expect("integral or integer-sized pointer target type");
        /* A pointer object is 4 bytes (size > 8 was rejected above). */
        ptr_op.t = VT_INT | VT_UNSIGNED;
      }
      /* GCC does not care either: */
      /* if (!(atom->t & VT_ATOMIC))
          tcc_warning("pointer target declaration is missing '_Atomic'"); */
      break;

    case 'p':
      if ((vtop->type.t & VT_BTYPE) != VT_PTR || type_size(pointed_type(&vtop->type), &align) != size)
        tcc_error("pointer target type mismatch in argument %d", arg + 1);
      gen_assign_cast(atom_ptr);
      break;
    case 'v':
      /* A pointer object's fetch operand: the value is the unsigned int
       * the object is operated as, not a pointer (parse_atomic's 'a'). */
      gen_assign_cast(ptr_op.t ? &ptr_op : atom);
      if (atomic_needs_uint_type(atom))
        vtop->type = atomic_uint_type(size);
      break;
    case 'l':
      indir();
      if (atomic_needs_uint_type(atom))
        vtop->type = atomic_uint_type(size);
      else
        gen_assign_cast(atom);
      break;
    case 's':
      save = 1;
      indir();
      store = *vtop;
      vpop();
      break;
    case 'm':
      gen_assign_cast(&int_type);
      break;
    case 'b':
      ct.t = VT_BOOL;
      gen_assign_cast(&ct);
      break;
    }
    if ('.' == template[++arg])
      break;
    skip(',');
  }
  skip(')');

  ct.t = VT_VOID;
  switch (template[arg + 1])
  {
  case 'b':
    ct.t = VT_BOOL;
    break;
  case 'v':
    ct = *atom;
    break;
  }

  /* A value form leaves the stack as its generic form does once the operand
   * is loaded: the same operation from here on, and the same helper. */
  if (atok == TOK___atomic_store_n)
    atok = TOK___atomic_store;
  else if (atok == TOK___atomic_exchange_n)
    atok = TOK___atomic_exchange;
  else if (atok == TOK___atomic_compare_exchange_n)
    atok = TOK___atomic_compare_exchange;

  /* A struct, union, _Complex or floating object has no value a return
   * register can hold: the helpers take and return its bits as the
   * unsigned integer of its size (as the 'l'/'v' operands already do).
   * Operate on that integer type throughout the call, then spill the
   * bits to a temp local and present it as an lvalue of the atomic's
   * type, so the store into *ret (or the caller's use of a _n result)
   * copies the object instead of treating the register value as its
   * address.  The temp is aligned to its size, so the integer store
   * is aligned even when the object itself is not. */
  const int needs_uint = atom && atomic_needs_uint_type(atom);
  CType uint_ct = needs_uint ? atomic_uint_type(size) : *atom;
  const int result_uint = needs_uint && (ct.t & VT_BTYPE) != VT_VOID && (ct.t & VT_BTYPE) != VT_BOOL;

  if (inline_atomic_access(atok, size, atom))
  {
    if ((ct.t & VT_BTYPE) == VT_VOID)
    {
      vpushi(0);
      vtop->type = ct;
      return;
    }
    goto result;
  }
  if (inline_atomic_rmw(atok, size, atom, &ct, ptr_op.t ? &ptr_op : NULL))
    goto result;

  /* __atomic_load_n is __atomic_load returning the value: same helper. */
  snprintf(buf, sizeof(buf), "%s_%d", get_tok_str(atok == TOK___atomic_load_n ? TOK___atomic_load : atok, 0), size);
  gen_internal_call(buf, arg - save, result_uint ? &uint_ct : &ct);
  if ((ct.t & VT_BTYPE) == VT_VOID)
    return;
result:
  if (result_uint)
  {
    int res_vr;
    int res_loc = get_temp_local_var(size, size > 8 ? 8 : size, &res_vr);
    SValue dst;
    memset(&dst, 0, sizeof(dst));
    dst.type = uint_ct;
    dst.r = VT_LOCAL | VT_LVAL;
    dst.vr = res_vr;
    dst.c.i = res_loc;
    vpushv(&dst);
    vswap();
    vstore();
    vpop();
    dst.type = *atom;
    vpushv(&dst);
  }
  else
    gen_cast(&ct);
  if (save)
  {
    vpush(&ct);
    *vtop = store;
    vswap();
    vstore();
  }
}
