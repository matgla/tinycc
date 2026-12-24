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

/* C11 _Thread_local was refused. A YasOS process has one thread, so there it
 * is static storage, at file and block scope, under each of its spellings. */
#include <stdio.h>

_Thread_local int file_scope = 5;
static _Thread_local int internal;
extern _Thread_local int later;
_Thread_local int later = 9;
static __thread int gnu_spelling = 2;
static _Thread_local struct
{
  char name[4];
  long long wide;
} record = {"abc", 1LL << 40};

static int next(void)
{
  static _Thread_local int counter;
  _Thread_local static int reversed = 100;
  return ++counter + ++reversed;
}

static int through_extern(void)
{
  extern _Thread_local int file_scope;
  return file_scope;
}

int main(void)
{
  int *p = &file_scope;
  *p += 1;
  internal += 3;
  int a = next();
  int b = next();
  printf("%d %d %d %d\n", through_extern(), internal, later, gnu_spelling);
  printf("%d %d\n", a, b);
  printf("%s %d\n", record.name, (int)(record.wide >> 40));
  return 0;
}
