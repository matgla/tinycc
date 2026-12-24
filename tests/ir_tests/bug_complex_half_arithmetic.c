/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* _Complex _Float16 arithmetic: gen_op's component code took the operands for
 * integer pairs (the element is no is_float type), so both parts of the result
 * were wrong.  They compute in float now, as a scalar half does. */
#include <stdio.h>

typedef _Complex _Float16 ch;
#define NI __attribute__((noinline))

static void show(const char *n, _Complex float z)
{
  printf("%s %d %d\n", n, (int)(100 * __real__ z), (int)(100 * __imag__ z));
}

ch g = 1.5f16 + 2.0if16;
_Float16 h = 0.5f16;
_Complex float cf = 0.25f + 4.0if;

NI ch add(ch a, ch b) { return a + b; }
NI ch sub(ch a, ch b) { return a - b; }
NI ch mul(ch a, ch b) { return a * b; }
NI ch quot(ch a, ch b) { return a / b; }
NI ch add_real(ch a, _Float16 b) { return a + b; }
NI ch real_sub(_Float16 a, ch b) { return a - b; }
NI ch mul_int(ch a, int b) { return a * b; }
NI _Complex float mixed(ch a, _Complex float b) { return a * b; }
NI _Complex double wide(ch a, double b) { return a + b; }
NI int eq(ch a, ch b) { return a == b; }

int main(void)
{
  ch l = g;
  show("copy", l);
  show("global", g + g);
  show("add", add(g, g));
  show("sub", sub(g, add_real(g, h)));
  show("mul", mul(g, g));
  show("div", quot(mul(g, g), g));
  show("add_real", add_real(g, h));
  show("real_sub", real_sub(h, g));
  show("mul_int", mul_int(g, 3));
  show("mixed", mixed(g, cf));
  show("wide", wide(g, 0.25));
  l += g;
  show("+=", l);
  l *= h;
  show("*=", l);
  l -= 1;
  show("-=", l);
  ch pz = 0.0f16, nz = -pz;
  printf("%d %d %d\n", eq(g, g), eq(g, l), eq(pz, nz));
  return 0;
}
