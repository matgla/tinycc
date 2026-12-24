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

/* A postfix ++/-- copied the old value into an `int` temporary. On a 64-bit
 * target the optimizer believed that width and folded a `long long`,
 * `unsigned long` or pointer constant at 32 bits (x86_64, -O1 up). */
#include <stdio.h>

static inline long long sll(long long a)
{
  long long o = a++;
  return o ^ (a << 1);
}

static inline unsigned long long ull(unsigned long long a)
{
  unsigned long long o = a--;
  return o + (a << 1);
}

static inline long long ptr(char *p)
{
  char *o = p++;
  return (long long)(__UINTPTR_TYPE__)o + (long long)(__UINTPTR_TYPE__)p;
}

__attribute__((noinline)) long long k1(void)
{
  return sll(0x80000000LL);
}

__attribute__((noinline)) unsigned long long k2(void)
{
  return ull(0x190000000ULL);
}

__attribute__((noinline)) long long k3(void)
{
  return ptr((char *)0x90000000UL);
}

int main(void)
{
  printf("%llx\n", (unsigned long long)k1());
  printf("%llx\n", k2());
  printf("%d\n", (int)(k3() >> 4));
  return 0;
}
