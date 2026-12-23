/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A member's aligned(N) below its natural alignment lowered it without packed. */
#include <stdio.h>
#include <stddef.h>
struct A { char c; int x __attribute__((aligned(2))); };
struct A1 { char c; int x __attribute__((aligned(1))); };
struct B { char c; int x __attribute__((aligned(8))); };
struct C { char c; int x __attribute__((packed, aligned(2))); };
struct __attribute__((packed)) D { char c; int x __attribute__((aligned(2))); };
typedef int __attribute__((aligned(2))) int2;
struct E { char c; int2 x; };
#pragma pack(4)
struct F { char c; int x __attribute__((aligned(2))); };
#pragma pack()
#define P(T) printf("%u %u %u\n", (unsigned)sizeof(struct T), (unsigned)offsetof(struct T, x), (unsigned)_Alignof(struct T))
int main(void)
{
  P(A); P(A1); P(B); P(C); P(D); P(E); P(F);
  return 0;
}
