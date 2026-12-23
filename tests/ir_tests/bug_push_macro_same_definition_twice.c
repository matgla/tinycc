/*
 *  TCC Tests - #pragma push_macro twice on one definition
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* push_macro marked the macro's Sym with one flag, so a second push with no
 * #define/#undef in between saved nothing new: the second pop found no
 * mark ("unbalanced #pragma pop_macro") and left the current definition. */
#include <stdio.h>

#define X 1
#pragma push_macro("X")
#pragma push_macro("X")
#pragma pop_macro("X")
#undef X
#define X 3
#pragma pop_macro("X")
int a = X;

#define Y 10
#pragma push_macro("Y")
#undef Y
#define Y 20
#pragma push_macro("Y")
#pragma push_macro("Y")
#undef Y
#define Y 30
#pragma pop_macro("Y")
int ya = Y;
#pragma pop_macro("Y")
int yb = Y;
#pragma pop_macro("Y")
int yc = Y;

/* a macro undefined at the push is undefined again after the pop */
#undef Z
#pragma push_macro("Z")
#pragma push_macro("Z")
#define Z 7
#pragma pop_macro("Z")
#ifdef Z
int z1 = 1;
#else
int z1 = 0;
#endif
#define Z 8
#pragma pop_macro("Z")
#ifdef Z
int z2 = 1;
#else
int z2 = 0;
#endif

int main(void)
{
  printf("%d\n", a);
  printf("%d %d %d\n", ya, yb, yc);
  printf("%d %d\n", z1, z2);
  return 0;
}
