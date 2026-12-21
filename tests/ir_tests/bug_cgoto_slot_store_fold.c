/* ra:struct_arg_split takes the stores above a label that `goto *p` jumps to for the only writers of a by-value struct argument. */
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif
struct sl { const char *p; unsigned n; };
__attribute__((noinline)) unsigned use(struct sl s, unsigned k) { return s.n * 1000u + (unsigned)(unsigned char)s.p[0] + k; }

__attribute__((noinline)) unsigned loop(const char *a, const char *b, unsigned n)
{
  struct sl s;
  unsigned r = 0, i = 0;
  void *t = &&L;
  s = (struct sl){a, n};
L:
  r += use(s, i);
  if (++i < 3) { s = (struct sl){b, n + i}; goto *t; }
  return r;
}
int main(void)
{
  printf("%u\n", loop("A", "B", 4));
  return 0;
}
