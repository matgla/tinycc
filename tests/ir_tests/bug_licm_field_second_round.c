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

/* ssa:licm_field_ptr ran once: a header that loaded `c->len` was not a bare
 * test until that load had left it, so `c->line`, read only once the test
 * passes, stayed in the loop. A second round hoists it behind a copy of the
 * test. A store to the field must still keep the load in the loop, and a loop
 * that does not run must not read through `d`. */
#include <stdio.h>

typedef struct
{
  const char *line;
  int len;
} C;

__attribute__((noinline)) int find_space(const C *c, int i)
{
  while (i < c->len && c->line[i] != ' ')
    i++;
  return i;
}

__attribute__((noinline)) int find_other(const C *c, const C *d, int i)
{
  while (i < c->len && d->line[i] != ' ')
    i++;
  return i;
}

/* writes c->line through q, which may be &c->line */
__attribute__((noinline)) int walk(const C *c, const char **q, const char *next, int i)
{
  while (i < c->len && c->line[i] != ' ')
  {
    *q = next;
    i++;
  }
  return i;
}

int main(void)
{
  C c = {"ab cd", 5};
  C empty = {0, 0};
  const char *other = 0;

  printf("%d %d %d\n", find_space(&c, 0), find_space(&c, 3), find_space(&empty, 0));
  printf("%d %d\n", find_other(&c, &c, 0), find_other(&empty, 0, 0));
  printf("%d\n", walk(&c, &other, "xxxxx", 0));
  printf("%d\n", walk(&c, &c.line, "xyz w", 0));
  return 0;
}
