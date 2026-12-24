/*
 * TinyCC Type Traits and Utilities
 *
 * This file provides common type checking and manipulation utilities
 * used across the compiler.
 *
 * Copyright (c) 2025 Mateusz Stadnik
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

#ifndef TCCTYPE_H
#define TCCTYPE_H

#include <stdint.h>

/* Forward declarations to avoid circular dependencies */
#ifndef VT_BTYPE
/* If VT_BTYPE is not defined, this header is included too early.
 * These definitions should come from tcc.h */
#endif

/**
 * Check if a type is 64-bit (long long, double, or long double)
 *
 * @param t Type value (typically from CType.t or SValue.type.t)
 * @return Non-zero if type is 64-bit, zero otherwise
 */
static inline int tcc_is_64bit_type(int t)
{
  int bt = t & VT_BTYPE;
  return (bt == VT_DOUBLE || bt == VT_LDOUBLE || bt == VT_LLONG);
}

/**
 * Check if a type is a floating point type
 *
 * @param t Type value
 * @return Non-zero if type is float/double/ldouble, zero otherwise
 */
static inline int tcc_is_float_type(int t)
{
  int bt = t & VT_BTYPE;
  return (bt == VT_FLOAT || bt == VT_DOUBLE || bt == VT_LDOUBLE);
}

/**
 * Check if a type is a complex type
 * DONE: Phase 1
 *
 * @param t Type value
 * @return Non-zero if type is float _Complex or double _Complex, zero otherwise
 */
static inline int tcc_is_complex_type(int t)
{
  return (t & VT_COMPLEX) != 0;
}

/**
 * Check if a type is float _Complex
 * DONE: Phase 1
 */
static inline int tcc_is_complex_float(int t)
{
  return (t & (VT_COMPLEX | VT_BTYPE)) == (VT_COMPLEX | VT_FLOAT);
}

/**
 * Check if a type is double _Complex
 * DONE: Phase 1
 */
static inline int tcc_is_complex_double(int t)
{
  return (t & (VT_COMPLEX | VT_BTYPE)) == (VT_COMPLEX | VT_DOUBLE);
}

/**
 * Get the base type of a complex type (real component type)
 * DONE: Phase 1
 */
static inline int tcc_complex_base_type(int t)
{
  if (t & VT_COMPLEX)
    return t & VT_BTYPE;  /* Returns VT_FLOAT or VT_DOUBLE */
  return t & VT_BTYPE;
}

/**
 * Check if a type is an integer type
 *
 * @param t Type value
 * @return Non-zero if type is an integer, zero otherwise
 */
static inline int tcc_is_integer_type(int t)
{
  int bt = t & VT_BTYPE;
  return (bt == VT_INT || bt == VT_BYTE || bt == VT_SHORT ||
          bt == VT_LLONG || bt == VT_BOOL || bt == VT_LONG);
}

/**
 * Check if a type is a pointer type
 *
 * @param t Type value
 * @return Non-zero if type is a pointer, zero otherwise
 */
static inline int tcc_is_pointer_type(int t)
{
  return (t & VT_BTYPE) == VT_PTR;
}

/**
 * Check if a type is a struct or union
 *
 * @param t Type value
 * @return Non-zero if type is struct/union, zero otherwise
 */
static inline int tcc_is_struct_type(int t)
{
  int bt = t & VT_BTYPE;
  return (bt == VT_STRUCT);
}

/**
 * Get the size of a basic type in bytes
 *
 * @param t Type value
 * @return Size in bytes, or -1 for unknown/complex types
 */
static inline int tcc_get_basic_type_size(int t)
{
  int bt = t & VT_BTYPE;
  switch (bt)
  {
  case VT_BYTE:
  case VT_BOOL:
    return 1;
  case VT_SHORT:
  case VT_HALF:
  case VT_BF16:
    return 2;
  case VT_INT:
  case VT_FLOAT:
  case VT_PTR:
  case VT_FUNC:
    return 4;
  case VT_LLONG:
  case VT_DOUBLE:
  case VT_LDOUBLE:
    return 8;
  case VT_STRUCT:
    return -1; /* Size must be computed from Sym */
  default:
    return -1;
  }
}

/**
 * Get the size of a type in bytes, handling complex types
 * DONE: Phase 1
 */
static inline int tcc_get_complex_type_size(int t)
{
  int bt = t & VT_BTYPE;
  
  /* Handle complex types */
  if (t & VT_COMPLEX)
  {
    if (bt == VT_FLOAT)
      return 8;   /* float _Complex: 2 x 4 bytes */
    if (bt == VT_DOUBLE || bt == VT_LDOUBLE)
      return 16; /* double _Complex: 2 x 8 bytes (ldouble is 8 on ARM) */
  }
  
  /* Use basic type size for non-complex */
  return tcc_get_basic_type_size(t);
}

/**
 * Check if a type requires 8-byte alignment
 *
 * @param t Type value
 * @return Non-zero if 8-byte alignment required, zero otherwise
 */
static inline int tcc_requires_8byte_align(int t)
{
  return tcc_is_64bit_type(t);
}

#endif /* TCCTYPE_H */
