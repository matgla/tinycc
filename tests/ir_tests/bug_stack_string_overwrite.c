/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `ir_opt_eval_stack_const_string` ignores non-NUL byte overwrites in the prologue, folding `strcpy` to the unmodified `.rodata` string */
#include <stdio.h>
#include <string.h>

__attribute__((noinline))
void f(void) {
  char dst[32];
  char tmp[32];
  memcpy(tmp, "hello world!", 13);
  tmp[0] = 'J';
  strcpy(dst, tmp);
  printf("%s\n", dst);
}

int main(void) {
  f();
  return 0;
}
