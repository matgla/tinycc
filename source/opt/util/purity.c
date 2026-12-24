/*
 *  TCC IR - Helper-call purity tables
 *
 *  Copyright (c) 2025 Mateusz Stadnik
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

#define USING_GLOBALS

#include "ir.h"
#include "opt_utils.h"

int ir_opt_name_in(const char *name, const char *list)
{
  /* First characters first: these lists are asked about every call
   * instruction in several passes, and most names match no entry. */
  if (!name)
    return 0;
  for (const char *k = list; *k; k += strlen(k) + 1)
    if (k[0] == name[0] && strcmp(name, k) == 0)
      return 1;
  return 0;
}

int ir_opt_is_memcpy_or_memmove_name(const char *name)
{
  return name && ir_opt_name_in(name, "memcpy\0memmove\0__aeabi_memcpy\0__aeabi_memcpy4\0__aeabi_memcpy8\0"
                                      "__aeabi_memmove\0__aeabi_memmove4\0__aeabi_memmove8\0");
}

int ir_opt_memset_params(const char *name, int *size_idx, int *fill_idx)
{
  if (!name)
    return 0;
  if (strcmp(name, "memset") == 0)
  {
    *size_idx = 2;
    *fill_idx = 1;
    return 1;
  }
  if (strcmp(name, "__aeabi_memset") == 0 ||
      strcmp(name, "__aeabi_memset4") == 0 ||
      strcmp(name, "__aeabi_memset8") == 0)
  {
    *size_idx = 1;
    *fill_idx = 2;
    return 1;
  }
  return 0;
}

int tcc_ir_is_pure_aeabi(const char *name)
{
  if (!name || name[0] != '_' || name[1] != '_')
    return 0;
  if (strncmp(name, "__aeabi_", 8) == 0)
    return ir_opt_name_in(name + 8,
                          /* compares; div/mod trap only on a zero divisor, which is UB */
                          "lcmp\0ulcmp\0lmul\0ldivmod\0uldivmod\0lmod\0ulmod\0llsl\0llsr\0lasr\0"
                          "dadd\0dsub\0dmul\0ddiv\0fadd\0fsub\0fmul\0fdiv\0"
                          "dcmpeq\0dcmplt\0dcmple\0dcmpge\0dcmpgt\0dcmpun\0"
                          "fcmpeq\0fcmplt\0fcmple\0fcmpge\0fcmpgt\0fcmpun\0"
                          "f2d\0d2f\0i2d\0i2f\0ui2d\0ui2f\0d2iz\0d2uiz\0f2iz\0f2uiz\0l2d\0l2f\0ul2d\0ul2f\0"
                          "d2lz\0d2ulz\0f2lz\0f2ulz\0");
  return ir_opt_name_in(name + 2, "bswapsi2\0bswapdi3\0");
}

/* "const" helpers: touch no memory, so two calls with equal arguments are interchangeable. */
int ir_opt_is_pure_helper_name(const char *name)
{
  if (!name)
    return 0;

  return ir_opt_name_in(name, "isnan\0__isnan\0__isnanf\0__aeabi_f2d\0__aeabi_d2f\0");
}

/* Do the name tables above describe this callee?  They key on a NAME, and a name
 * they list is legal C for a function this unit defines: `static int isnan(int)`
 * when <math.h> was not included is one, and its body has no part in the contract. */
int ir_opt_sym_is_library_helper(Sym *sym)
{
  if (!sym)
    return 0;
  /* static or inline: the definition can only be in this unit. */
  if (sym->type.t & (VT_STATIC | VT_INLINE))
    return 0;
  /* An asm label naming another symbol means this is not the library helper. */
  if (sym->asm_label && strcmp(get_tok_str(sym->asm_label, NULL), get_tok_str(sym->v, NULL)) != 0)
    return 0;
  /* The library's helper has no symbol here, or an undefined one. */
  ElfSym *esym = elfsym(sym);
  if (!esym || esym->st_shndx == SHN_UNDEF)
    return 1;
  /* Defined here with external linkage.  A C library name is reserved there
   * (C11 7.1.3): a program may not define it, so it still means the library's
   * function, as with gcc (gcc.c-torture's builtins/ and 20030125-1 define a
   * weak floor or a checking memcpy and expect the library's meaning).  A
   * runtime helper's name (__aeabi_*, __tcc_*, __isnan) is defined by the
   * runtime's own sources, and there the body is the definition. */
  const char *name = get_tok_str(sym->v, NULL);
  return !(name && name[0] == '_' && name[1] == '_');
}

/* The callee's name, to look up in the helper tables; NULL when the callee is a
 * function of this unit, which the tables do not describe whatever its name.
 * Every lookup by name goes through here. */
const char *ir_opt_helper_table_name(Sym *sym)
{
  return ir_opt_sym_is_library_helper(sym) ? get_tok_str(sym->v, NULL) : NULL;
}

/* The name to fold a call by.  An asm label sends the call elsewhere, so it is
 * never renamed or merged; a call computed at compile time is no call at all,
 * and gcc folds those of a redirected string function too. */
const char *ir_opt_fold_name(Sym *sym)
{
  if (sym && !(sym->type.t & (VT_STATIC | VT_INLINE)) && sym->asm_label)
    return get_tok_str(sym->v, NULL);
  return ir_opt_helper_table_name(sym);
}

/* "pure" helpers: read memory through their pointer args, so only an unused result is dead. */
/* Never CSE two of these calls -- memory may have changed in between. */
int ir_opt_is_readonly_str_helper_name(const char *name)
{
  if (!name)
    return 0;

  return ir_opt_name_in(name, "__tcc_strcmp\0__tcc_strncmp\0__tcc_strlen\0__tcc_strnlen\0__tcc_strchr\0"
                              "__tcc_strrchr\0__tcc_strpbrk\0__tcc_strstr\0__tcc_strcspn\0");
}

int ir_opt_is_flag_cmp_helper_name(const char *name)
{
  if (!name)
    return 0;

  return strcmp(name, "__aeabi_cfcmple") == 0 || strcmp(name, "__aeabi_cdcmple") == 0;
}

int ir_opt_is_pure_fallthrough_instruction(TCCIRState *ir, int idx)
{
  IRQuadCompact *q;
  Sym *callee;
  const char *name;

  if (!ir || idx < 0 || idx >= ir->next_instruction_index)
    return 0;

  q = &ir->compact_instructions[idx];
  switch (q->op)
  {
  case TCCIR_OP_NOP:
  case TCCIR_OP_ASSIGN:
  case TCCIR_OP_OR:
  case TCCIR_OP_AND:
  case TCCIR_OP_XOR:
  case TCCIR_OP_BOOL_OR:
  case TCCIR_OP_BOOL_AND:
  case TCCIR_OP_FUNCPARAMVAL:
  case TCCIR_OP_FUNCPARAMVOID:
    return 1;
  case TCCIR_OP_FUNCCALLVAL:
    callee = tcc_ir_op_src1_sym(ir, q);
    if (!callee)
      return 0;
    name = ir_opt_helper_table_name(callee);
    return ir_opt_is_pure_helper_name(name);
  default:
    return 0;
  }
}

int ir_opt_op_reads_alu_values(TccIrOp op)
{
  switch (op)
  {
  case TCCIR_OP_ADD:
  case TCCIR_OP_SUB:
  case TCCIR_OP_MUL:
  case TCCIR_OP_DIV:
  case TCCIR_OP_UDIV:
  case TCCIR_OP_PDIV:
  case TCCIR_OP_UMOD:
  case TCCIR_OP_IMOD:
  case TCCIR_OP_AND:
  case TCCIR_OP_OR:
  case TCCIR_OP_XOR:
  case TCCIR_OP_SHL:
  case TCCIR_OP_SAR:
  case TCCIR_OP_SHR:
  case TCCIR_OP_ROR:
  case TCCIR_OP_CMP:
  case TCCIR_OP_TEST_ZERO:
  case TCCIR_OP_SETIF:
    return 1;
  default:
    return 0;
  }
}

int ir_opt_op_clobbers_non_store(TccIrOp op)
{
  switch (op)
  {
  case TCCIR_OP_FUNCCALLVAL:
  case TCCIR_OP_FUNCCALLVOID:
  case TCCIR_OP_STORE_INDEXED:
  case TCCIR_OP_STORE_POSTINC:
  case TCCIR_OP_BLOCK_COPY:
  case TCCIR_OP_TRAP:
  case TCCIR_OP_INLINE_ASM:
  case TCCIR_OP_ASM_INPUT:
  case TCCIR_OP_ASM_OUTPUT:
  case TCCIR_OP_SETJMP:
  case TCCIR_OP_LONGJMP:
  case TCCIR_OP_NL_SETJMP:
  case TCCIR_OP_NL_LONGJMP:
  case TCCIR_OP_BUILTIN_APPLY:
  case TCCIR_OP_BUILTIN_APPLY_ARGS:
  case TCCIR_OP_BUILTIN_RETURN:
  case TCCIR_OP_VLA_ALLOC:
    return 1;
  default:
    return 0;
  }
}

int ir_opt_op_is_call_asm_vla_or_nonlocal(TccIrOp op)
{
  switch (op)
  {
  case TCCIR_OP_FUNCCALLVAL:
  case TCCIR_OP_FUNCCALLVOID:
  case TCCIR_OP_CALLSEQ_BEGIN:
  case TCCIR_OP_CALLARG_REG:
  case TCCIR_OP_CALLARG_STACK:
  case TCCIR_OP_CALLSEQ_END:
  case TCCIR_OP_INLINE_ASM:
  case TCCIR_OP_ASM_INPUT:
  case TCCIR_OP_ASM_OUTPUT:
  case TCCIR_OP_SETJMP:
  case TCCIR_OP_LONGJMP:
  case TCCIR_OP_NL_SETJMP:
  case TCCIR_OP_NL_LONGJMP:
  case TCCIR_OP_BUILTIN_APPLY_ARGS:
  case TCCIR_OP_BUILTIN_APPLY:
  case TCCIR_OP_BUILTIN_RETURN:
  case TCCIR_OP_TRAP:
  case TCCIR_OP_VLA_ALLOC:
  case TCCIR_OP_VLA_SP_SAVE:
  case TCCIR_OP_VLA_SP_RESTORE:
    return 1;
  default:
    return 0;
  }
}
