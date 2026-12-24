/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_eliminate deleted the IV's init and any `CMP iv; JUMPIF` ahead of the
 * loop, although a path may leave between them, the IV may be read there, and
 * the branch may be the program's own. The inits and compares stay. */
#include <stdio.h>
#define NI __attribute__((noinline))
/* a branch leaves between the init and the loop */
NI int a(int c) { int i = 0, s = 0; if (c) goto out; for (; i < 100; i++) s += 3; out: return s * 1000 + i; }
/* the IV is read between the init and the loop */
NI int b(int k) { int i = 0, s = 0; int x = i + k; for (; i < 100; i++) s += 3; return s + x; }
/* the compare is not a guard of the loop */
NI int c(int k) { int i = 0, r = 1; if (i < k) goto out; for (; i < 100; i++) {} r = 2; out: return r; }
int main(void) { printf("%d %d  %d  %d %d\n", a(0), a(1), b(5), c(5), c(-5)); return 0; }
