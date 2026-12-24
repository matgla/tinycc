/*
 *  TCC IR - Type Helpers Implementation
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

/* ============================================================================
 * Type Classification
 * ============================================================================ */

/* Returns true if type is float */
int tcc_ir_type_is_float(int t)
{
  int bt = t & VT_BTYPE;
  return bt == VT_FLOAT || bt == VT_DOUBLE || bt == VT_LDOUBLE || bt == VT_QFLOAT;
}

/* Returns true if type is double */
int tcc_ir_type_is_double(int t)
{
  int bt = t & VT_BTYPE;
  return bt == VT_DOUBLE || bt == VT_LDOUBLE;
}

/* Returns true if type is 64-bit (double, ldouble, or long long) */
int tcc_ir_type_is_64bit(int t)
{
  int bt = t & VT_BTYPE;
  /* Phase 3: Complex types based on float/double are 64-bit (8 bytes) or larger */
  if (t & VT_COMPLEX)
  {
    /* float _Complex = 8 bytes (2 x 4), double _Complex = 16 bytes (2 x 8) */
    return bt == VT_FLOAT || bt == VT_DOUBLE || bt == VT_LDOUBLE;
  }
  return bt == VT_DOUBLE || bt == VT_LDOUBLE || bt == VT_LLONG;
}

/* Returns true if type is floating point */
int tcc_ir_type_is_fp(int t)
{
  int bt = t & VT_BTYPE;
  return bt == VT_FLOAT || bt == VT_DOUBLE || bt == VT_LDOUBLE || bt == VT_QFLOAT;
}

/* Returns true if type is integer */
int tcc_ir_type_is_int(int t)
{
  return !tcc_ir_type_is_fp(t);
}

/* Returns true if type is pointer */
int tcc_ir_type_is_ptr(int t)
{
  return (t & VT_BTYPE) == VT_PTR;
}

/* Returns true if type is struct */
int tcc_ir_type_is_struct(int t)
{
  return (t & VT_BTYPE) == VT_STRUCT;
}

/* Returns true if type is void */
int tcc_ir_type_is_void(int t)
{
  return (t & VT_BTYPE) == VT_VOID;
}

/* Returns true if type is unsigned */
int tcc_ir_type_is_unsigned(int t)
{
  return (t & VT_UNSIGNED) != 0;
}

/* Returns true if type is signed */
int tcc_ir_type_is_signed(int t)
{
  return !tcc_ir_type_is_unsigned(t) && !tcc_ir_type_is_fp(t);
}

/* Returns true if type is boolean (from comparison) */
int tcc_ir_type_is_bool(int t)
{
  return (t & VT_CMP) != 0;
}

/* ============================================================================
 * SValue Type Helpers
 * ============================================================================ */

/* Check if an SValue operand is spilled (in memory) */
int tcc_ir_type_spilled(SValue *sv)
{
  return (sv->pr0_reg == PREG_REG_NONE) || sv->pr0_spilled;
}

/* Returns true if type is 64-bit */
int tcc_ir_type_64bit(int t)
{
  return tcc_ir_type_is_64bit(t);
}

/* ============================================================================
 * Legacy API (for compatibility during migration)
 * ============================================================================ */

/* Check if an SValue operand is spilled (in memory) - legacy name */
int tcc_ir_is_spilled(SValue *sv)
{
  return tcc_ir_type_spilled(sv);
}

/* Returns true if type is 64-bit (double, ldouble, or long long) - legacy name */
int tcc_ir_is_64bit(int t)
{
  return tcc_ir_type_is_64bit(t);
}

/* ============================================================================
 * FPU Operation Detection
 * ============================================================================ */

/* Returns true if operation requires FPU */
int tcc_ir_type_op_needs_fpu(TccIrOp op)
{
  return ir_op_has(op, IROP_A_FP);
}

/* ============================================================================
 * Operand Dereference Detection
 * ============================================================================ */

/* Check if an SValue operand needs dereferencing to get the actual value. */
bool tcc_ir_operand_needs_dereference(SValue *sv)
{
  const int val_loc = sv->r & VT_VALMASK;
  switch (val_loc)
  {
  case VT_CONST:
  case VT_LOCAL:
    /* VT_CONST with VT_LVAL means we're loading through a global symbol address.
     * For example: a.x where 'a' is a static struct - the address is a constant
     * (global symbol) but we need to dereference it to get the value. */
    return (sv->r & VT_LVAL) != 0;
  case VT_LLOCAL:
  case VT_CMP:
  case VT_JMP:
  case VT_JMPI:
    return false;
  default: /* must be temporary vreg */
    /* Register parameters (VT_PARAM without VT_LOCAL) have VT_LVAL set to allow
     * taking their address (&param), but the register holds the VALUE directly,
     * not a pointer. So VT_LVAL does NOT mean dereference for these. */
    if ((sv->r & VT_PARAM) && !(sv->r & VT_LOCAL))
      return false;
    return (sv->r & VT_LVAL) != 0;
  }
}
