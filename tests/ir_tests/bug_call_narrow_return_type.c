/*
 *  TCC - Tiny C Compiler
 *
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

/* A call of a char/short/_Bool function had type int: unary_funcall
   overwrote the result's type instead of keeping the function's. */
#include <stdio.h>

typedef unsigned char byte;

__attribute__((noinline)) byte uc(int v) { return v; }
__attribute__((noinline)) signed char sc(int v) { return v; }
__attribute__((noinline)) unsigned short us(int v) { return v; }
__attribute__((noinline)) short ss(int v) { return v; }
__attribute__((noinline)) _Bool bo(int v) { return v; }
static inline byte inl(int v) { return v; }
byte (*volatile fp)(int) = uc;

#define KIND(e)                                                                \
  _Generic((e), unsigned char: "uchar", signed char: "schar",                  \
      unsigned short: "ushort", short: "short", _Bool: "bool", int: "int",     \
      default: "other")

int main(void) {
  volatile int big = 0x1ff, neg = -1;

  printf("sizes %d %d %d %d %d %d %d\n", (int)sizeof(uc(0)),
         (int)sizeof(sc(0)), (int)sizeof(us(0)), (int)sizeof(ss(0)),
         (int)sizeof(bo(0)), (int)sizeof(inl(0)), (int)sizeof(fp(0)));
  printf("kinds %s %s %s %s %s %s %s\n", KIND(uc(0)), KIND(sc(0)), KIND(us(0)),
         KIND(ss(0)), KIND(bo(0)), KIND(inl(0)), KIND(fp(0)));
  __typeof__(uc(0)) kept = uc(big);
  printf("typeof %d %d\n", (int)sizeof(kept), kept);

  /* the value still arrives truncated and extended by the return type */
  printf("values %d %d %d %d %d %d %d\n", uc(big), sc(neg), us(neg), ss(neg),
         bo(big), inl(big), fp(neg));
  /* and still promotes to int in arithmetic */
  printf("promoted %s %d %d %d %d\n", KIND(uc(0) + 0), uc(0) - 1, ~uc(0),
         sc(neg) * 1000, us(neg) + 1);
  printf("compare %d %d %d\n", uc(neg) == 255, sc(255) < 0, ss(0x8000) < 0);
  long long wide = sc(neg);
  unsigned long long uwide = uc(neg);
  float f = ss(neg);
  printf("converted %lld %llu %d\n", wide, uwide, (int)f);
  return 0;
}
