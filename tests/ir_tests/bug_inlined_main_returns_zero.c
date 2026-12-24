/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* An inlined `main` loses its implicit `return 0` */
#include <stdio.h>
int main(int argc, char **argv);
__attribute__((noinline)) int call(int k) { return main(k, 0); }
__attribute__((constructor)) static void t(void) { printf("%d\n", call(99)); printf("%d\n", call(7)); }
int main(int argc, char **argv)
{
  if (argc == 99)
    return 3;
}
