/*
 * Tail recursion with an accumulator (tcc_ir_opt_tail_recursion): each
 * function returns the same as its recursive form, the refused shapes too.
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */

#include <stdio.h>

__attribute__((noinline)) int fact(int n)
{
  if (n <= 1)
    return 1;
  return n * fact(n - 1);
}

/* A read through a pointer after the call: fine, nothing writes memory */
__attribute__((noinline)) unsigned sum(const unsigned *a, unsigned n)
{
  if (!n)
    return 0;
  return a[0] + sum(a + 1, n - 1);
}

/* the same read, but the function writes memory: the read must stay after the call */
static unsigned log_[16];
__attribute__((noinline)) unsigned sum_logged(unsigned *a, unsigned n)
{
  if (!n)
    return 0;
  a[n - 1] += 1;
  return a[0] + sum_logged(a + 1, n - 1);
}

/* a plain tail call */
__attribute__((noinline)) int gcd(int a, int b)
{
  if (b == 0)
    return a;
  return gcd(b, a % b);
}

/* two tail sites */
__attribute__((noinline)) int steps(int n)
{
  if (n <= 0)
    return n;
  if (n & 1)
    return 3 + steps(n - 1);
  return -5 + steps(n - 2);
}

__attribute__((noinline)) unsigned xors(unsigned n)
{
  if (n == 0)
    return 0x5a5a;
  return (n * 2654435761u) ^ xors(n - 1);
}

__attribute__((noinline)) unsigned ands(unsigned n)
{
  if (n == 0)
    return ~0u;
  return (~(1u << (n & 31))) & ands(n - 1);
}

__attribute__((noinline)) unsigned ors(unsigned n)
{
  if (n == 0)
    return 0;
  return (1u << (n % 29)) | ors(n - 3 > n ? 0 : n - 3);
}

/* mixed operators: refused, still right */
__attribute__((noinline)) int mixed(int n)
{
  if (n <= 0)
    return 1;
  if (n & 1)
    return n + mixed(n - 1);
  return n * mixed(n - 1);
}

/* a parameter whose address is taken: refused */
static int *seen;
__attribute__((noinline)) int addr(int n)
{
  seen = &n;
  if (n <= 0)
    return *seen;
  return 7 + addr(n - 1);
}

/* not a tail position: the subtraction is not associative */
__attribute__((noinline)) int sub(int n)
{
  if (n <= 0)
    return 0;
  return n - sub(n - 1);
}

static int fib(int n)
{
  if (n <= 1)
    return n;
  return fib(n - 1) + fib(n - 2);
}

volatile int vn = 12;

int main(void)
{
  unsigned a[10];
  for (int i = 0; i < 10; i++)
    a[i] = (unsigned)(i * 7 + 3);
  printf("fact %d\n", fact(vn - 2));
  printf("sum %u\n", sum(a, 10));
  for (int i = 0; i < 10; i++)
    log_[i] = a[i];
  printf("sum_logged %u\n", sum_logged(log_, 10));
  printf("gcd %d %d\n", gcd(1071, 462), gcd(vn * 17, vn * 5));
  printf("steps %d %d\n", steps(vn + 7), steps(vn));
  printf("xors %08x\n", xors(vn * 3));
  printf("ands %08x\n", ands(vn));
  printf("ors %08x\n", ors(vn * 5));
  printf("mixed %d\n", mixed(vn));
  printf("addr %d\n", addr(vn));
  printf("sub %d\n", sub(vn));
  printf("fib %d\n", fib(vn + 8));
  return 0;
}
