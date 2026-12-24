/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* strlen of a frame buffer folds to a constant although a pointer returned by strchr(buf, ..) writes the buffer later in the loop */
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) int t(int ch, int n) {
  char b[16];
  int total = 0;
  b[0]='a'; b[1]='b'; b[2]='c'; b[3]=0;
  for (int i = 0; i < n; i++) {
    total += (int)strlen(b);
    char *p = strchr(b, ch);
    if (p) *p = 0;
  }
  return total;
}
int main(void) { printf("%d\n", t('a', 2)); printf("%d\n", t('b', 3)); return 0; }
