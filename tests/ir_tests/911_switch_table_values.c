/* Jump tables and value tables (switch_to_data): fallthrough, a direct
 * return, holes going to default, negative and unsigned table words, and
 * results that must stay off a 32-bit value table on LP64 (long long,
 * pointers).  The loop keeps values live across the dispatch. */
#include <stdio.h>
static const char *names[] = {"a","b","c","d","e","f","g","h"};
__attribute__((noinline)) int f(int x) {
  int r = 0;
  switch (x) {
  case 0: r = 10; break;
  case 1: r = 11;
  case 2: r += 12; break;
  case 3: r = x * 7; break;
  case 4: return -4;
  case 5: r = 15; break;
  case 6: r = 99; break;
  case 7: r = 3; break;
  case 9: r = 19; break;
  default: r = -1;
  }
  return r + 1;
}
__attribute__((noinline)) int g(unsigned char c) {   /* constant arms: switch_to_data */
  int v;
  switch (c) { case 'a': v = 1; break; case 'b': v = -2; break; case 'c': v = 3; break;
               case 'd': v = -400000; break; case 'e': v = 5; break; case 'f': v = 6; break;
               default: v = 0; }
  return v;
}
__attribute__((noinline)) unsigned u(int c) {
  unsigned v;
  switch (c) { case 0: v = 0x80000000u; break; case 1: v = 0xffffffffu; break; case 2: v = 7; break;
               case 3: v = 9; break; case 4: v = 0xdeadbeefu; break; default: v = 1; }
  return v;
}
__attribute__((noinline)) long long l(int c) {
  long long v;
  switch (c) { case 0: v = -1; break; case 1: v = 0x7fffffffLL; break; case 2: v = -7; break;
               case 3: v = 9; break; case 4: v = 0x80000000LL; break; default: v = 1; }
  return v;
}
__attribute__((noinline)) const char *p(int c) {
  const char *v;
  switch (c) { case 0: v = names[1]; break; case 1: v = "x"; break; case 2: v = "y"; break;
               case 3: v = "z"; break; case 4: v = names[6]; break; default: v = "?"; }
  return v;
}
__attribute__((noinline)) long long loop(int n) {     /* index loaded from a loop, values live across */
  long long s = 0, k = 3;
  for (int i = -3; i < n; i++) {
    switch (i & 15) {
    case 0: s += k; break; case 1: s ^= 5; break; case 2: s *= 3; break; case 3: s -= i; break;
    case 4: k++; break; case 5: s += 100; break; case 6: s >>= 1; break; case 7: s += i * k; break;
    case 8: s = -s; break; case 9: s += 9; break; case 11: s |= 1; break;
    default: s += 1;
    }
  }
  return s + k;
}
int main(void) {
  for (int i = -2; i < 12; i++) printf("%d ", f(i));
  printf("\n");
  for (int c = 'Z'; c < 'h'; c++) printf("%d ", g(c));
  printf("\n");
  for (int i = -1; i < 6; i++) printf("%u %lld %s\n", u(i), l(i), p(i));
  printf("%lld\n", loop(1000));
  return 0;
}
