/* ssa:dead_loop guarded arm: a narrow variable set to a constant in a
 * loop with a non-constant bound becomes a SELECT, but uses after the
 * loop kept the phi's narrow btype, so a word store to arr[] was emitted
 * as strb/strh and the upper bytes kept their old values.  The proven
 * arm (rewrite_loop_exit_phis) adopts the use-site width; the guarded
 * arm (rewrite_loop_exit_phis_guarded) did not. */
#include <stdio.h>

static unsigned arr[8];

__attribute__((noinline)) void f_uc(int n, int k)
{
  unsigned char a = 3;
  int i = 0;
  while (i < n) { a = 200; i = i + 1; }
  arr[k] = a;
}

__attribute__((noinline)) void f_sc(int n, int k)
{
  signed char a = 3;
  int i = 0;
  while (i < n) { a = -5; i = i + 1; }
  arr[k] = a;
}

__attribute__((noinline)) void f_sh(int n, int k)
{
  signed short a = 1;
  int i = 0;
  while (i < n) { a = -1000; i = i + 1; }
  arr[k] = a;
}

__attribute__((noinline)) void f_ush(int n, int k)
{
  unsigned short a = 1;
  int i = 0;
  while (i < n) { a = 60000; i = i + 1; }
  arr[k] = a;
}

__attribute__((noinline)) void f_bool(int n, int k)
{
  _Bool a = 0;
  int i = 0;
  while (i < n) { a = 1; i = i + 1; }
  arr[k] = a;
}

struct M { unsigned w; unsigned char c; };
static struct M m;

__attribute__((noinline)) void f_ptr(int n)
{
  struct M *p = &m;
  unsigned char a = 3;
  int i = 0;
  while (i < n) { a = 200; i = i + 1; }
  p->w = a;
}

/* Neighbour that was already correct: a genuine narrow store. */
static unsigned char buf[2];
__attribute__((noinline)) void f_narrow_store(int n, int k)
{
  unsigned char a = 3;
  int i = 0;
  while (i < n) { a = 200; i = i + 1; }
  buf[k] = a;
}

/* Neighbour that was already correct: the narrow value widened by an
 * arithmetic use before the word store. */
__attribute__((noinline)) void f_widened(int n, int k)
{
  unsigned char a = 3;
  int i = 0;
  while (i < n) { a = 200; i = i + 1; }
  arr[k] = (unsigned)a + 1;
}

int main(void)
{
  int j;
  for (j = 0; j < 8; j++) arr[j] = 0xaaaaaaaau;
  m.w = 0xaaaaaaaau;
  buf[0] = buf[1] = 0xaa;

  f_uc(0, 0);
  f_uc(3, 1);
  f_sc(0, 2);
  f_sc(3, 3);
  f_sh(0, 4);
  f_sh(3, 5);
  f_ush(0, 6);
  f_ush(3, 7);
  f_ptr(3);
  f_narrow_store(0, 0);
  f_narrow_store(3, 1);
  f_widened(3, 0);

  /* f_widened overwrote arr[0]; print the remaining slots first. */
  printf("%x %x %x %x %x %x %x\n", arr[1], arr[2], arr[3], arr[4],
         arr[5], arr[6], arr[7]);
  printf("%x %u %u\n", arr[0], buf[0], buf[1]);
  printf("%x\n", m.w);
  return 0;
}
