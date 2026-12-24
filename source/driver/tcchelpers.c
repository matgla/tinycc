/*
 *  tcchelpers.c - small helpers libtcc needs that the tcc driver used to own
 *
 *  The little-endian byte access used by the object and debug writers, and
 *  tcc_is_64bit_operand for the code generators.  They lived in tcctools.c and
 *  tcc.c, which only the tcc executable compiles, so libtcc did not link on its
 *  own (as a shared library it had undefined symbols).
 *
 *  Not compiled on its own: libtcc.c #includes it, and the unit tests that
 *  compile tcc.c / tcctools.c directly #include it beside them.
 *
 *  Copyright (c) 2001-2004 Fabrice Bellard
 *  Copyright (c) 2007 Timppa
 *  Copyright (c) 2026 Mateusz Stadnik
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

#include "tcc.h"

uint16_t read16le(unsigned char *p)
{
  return p[0] | (uint16_t)p[1] << 8;
}

void write16le(unsigned char *p, uint16_t x)
{
  p[0] = x & 255;
  p[1] = x >> 8 & 255;
}

uint32_t read32le(unsigned char *p)
{
  return read16le(p) | (uint32_t)read16le(p + 2) << 16;
}

void write32le(unsigned char *p, uint32_t x)
{
  write16le(p, x);
  write16le(p + 2, x >> 16);
}

void add32le(unsigned char *p, int32_t x)
{
  write32le(p, read32le(p) + x);
}

uint64_t read64le(unsigned char *p)
{
  return read32le(p) | (uint64_t)read32le(p + 4) << 32;
}

void write64le(unsigned char *p, uint64_t x)
{
  write32le(p, x);
  write32le(p + 4, x >> 32);
}

ST_FUNC int tcc_is_64bit_operand(SValue *sv)
{
  int vt = 0;
  if (sv == NULL)
  {
    return 0;
  }

  vt = sv->type.t & VT_BTYPE;
  if ((vt == VT_LLONG) || (vt == VT_DOUBLE) || (vt == VT_LDOUBLE))
  {
    return 1;
  }
  return 0;
}
