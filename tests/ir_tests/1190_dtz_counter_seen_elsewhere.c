/* decrement_to_zero must leave a counter alone that something else still sees:
 * a nested function through the static chain, or a read after the loop. */
#include <stdio.h>
volatile int g;
__attribute__((noinline)) int nested_read(int k)
{ int i = 0, s = 0;
  __attribute__((noinline)) int get_i(void) { return i; }
  if (k) s += 1;
  if (i < 100) { B: s += get_i(); ++i; if (i < 100) goto B; }
  return s; }
__attribute__((noinline)) int nested_write(int k)
{ int i = 0, s = k;
  __attribute__((noinline)) void bump(void) { i++; }
  if (i < 100) { B: bump(); s++; ++i; if (i < 100) goto B; }
  return s; }
__attribute__((noinline)) int cond_redef(int k, int c)
{ int i = 0, s = 0;
  if (k) s += 1;
  if (i < 100) { B: g++; ++i; if (i < 100) goto B; }
  if (c) i = 5;
  return s + i; }
__attribute__((noinline)) int cond_add_redef(int k, int c)
{ int i = 0, s = 0;
  if (k) s += 1;
  if (i < 100) { B: g++; ++i; if (i < 100) goto B; }
  if (c) i = k + 5;
  return s + i; }
__attribute__((noinline)) int self_add(int k)
{ int i = 0, s = 0;
  if (k) s += 1;
  if (i < 100) { B: g++; ++i; if (i < 100) goto B; }
  i = i + 1;
  return s + i; }
__attribute__((noinline)) int mac_after(int k, int m)
{ int i = 0;
  if (i < 100) { B: g++; ++i; if (i < 100) goto B; }
  return k * m + i; }
int main(void)
{ printf("%d\n", nested_read(0)); printf("%d\n", nested_write(3));
  printf("%d\n", cond_redef(0, 0)); printf("%d\n", cond_redef(1, 1));
  printf("%d\n", cond_add_redef(0, 0)); printf("%d\n", cond_add_redef(1, 1));
  printf("%d\n", self_add(0)); printf("%d\n", mac_after(3, 7));
  return 0; }
