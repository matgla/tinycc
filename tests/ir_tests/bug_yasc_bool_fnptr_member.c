/*
 *  TCC Tests - yasc struct member `bool (*f)(...)` is a field, not a method
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* decl/method.c ms_feed took `bool (` for a method named bool: bool is an
 * identifier btype.c reads as a type.  It is a type name there now, like a
 * typedef name; methods returning bool stay methods. */
#pragma yasc
extern int printf(const char *, ...);

static bool is_pos(int x) { return x > 0; }
static int twice(int x) { return 2 * x; }

typedef struct
{
  bool (*check)(int x);
  int (*count)(int x);
  bool flag;
} Table;

struct T
{
  bool (*check)(int x);
  int k;

  bool over(const struct T *self, int x) { return x > self->k; }
};

int main(void)
{
  Table t = {is_pos, twice, true};
  struct T s = {is_pos, 3};
  printf("table %d %d %d %d\n", t.check(5), t.check(-1), t.count(4), t.flag);
  printf("tagged %d %d\n", s.check(2), s.check(0));
  printf("method %d %d\n", s.over(4), s.over(3));
  printf("sizes %d %d\n", (int)(sizeof(Table) == 3 * sizeof t.check), (int)(sizeof(struct T) == 2 * sizeof s.check));
  return 0;
}
