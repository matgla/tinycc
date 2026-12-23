/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A backtick is a preprocessing token: it is an error only if it survives
 * into what the parser sees.  Stringized, or in a skipped group, it is fine
 * (gcc, clang); the lexer rejected it at once. */
#include <stdio.h>

#define S(x) #x
#define T(x) S(x)

const char *s = S(`);
const char *t = T(a ` b);

#if 0
` skipped `
#endif

int main(void)
{
  printf("%s|%s\n", s, t);
  return 0;
}
