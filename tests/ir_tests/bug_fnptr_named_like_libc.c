/*
 *  TCC Tests - a function pointer named like a libc function is called
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* unary_funcall_body took the callee's name from vtop->sym for any symbol, so
 * a parameter or variable of function-pointer type called `sqrt`, `strlen`,
 * `printf`, `sprintf` or `fputs` was folded or rewritten as the library
 * function and the pointer was never called. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static double half(double x) { return x / 2; }
static size_t seven(const char *s)
{
  (void)s;
  return 7;
}
static int calls;
static int my_printf(const char *f, ...)
{
  (void)f;
  calls++;
  return 100 + calls;
}
static int my_sprintf(char *b, const char *f, ...)
{
  (void)f;
  b[0] = 'q';
  b[1] = 0;
  return 11;
}
static int my_fputs(const char *s, FILE *f)
{
  (void)s;
  (void)f;
  return 55;
}

__attribute__((noinline)) double run(double (*sqrt)(double)) { return sqrt(16.0); }
__attribute__((noinline)) int run2(size_t (*strlen)(const char *)) { return (int)strlen("ab"); }
__attribute__((noinline)) void dump(int (*printf)(const char *, ...))
{
  printf("hello\n");
  printf("x");
  printf("");
}
__attribute__((noinline)) int run3(int (*sprintf)(char *, const char *, ...), char *buf) { return sprintf(buf, "abc"); }
__attribute__((noinline)) int run4(int (*fputs)(const char *, FILE *)) { return fputs("zz", NULL); }

int main(void)
{
  char buf[8] = "?";
  printf("%d %d\n", (int)run(half), run2(seven));
  dump(my_printf);
  printf("calls=%d\n", calls);
  printf("%d %s\n", run3(my_sprintf, buf), buf);
  printf("%d\n", run4(my_fputs));
  return 0;
}
