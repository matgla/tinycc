/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ptr_iv_exit_subst: the pointer's init may not be read past a jump target,
 * also when the preheader itself is one. */
#include <stdio.h>
#include <stdio.h>

#define main main_0
#define run run_0
__attribute__((noinline)) int run(int c) {
  int m[2][8]; int i; int *V = m[0];
  if (c) { V = m[1]; }
  for (i = 0; i < 2; i++) { V++; m[0][i] = i; m[1][i] = i + 10; }
  return (int)(V - m[0]);
}
int main(void) { printf("%d\n", run(1)); printf("%d\n", run(0)); return 0; }
#undef main
#undef run

int main(void) {
  main_0();
  return 0;
}
