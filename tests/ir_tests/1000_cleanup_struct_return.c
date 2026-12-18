/* docs/bugs/cleanup-struct-return-gets-no-result-buffer.md: a cleanup
 * function that returns a struct in memory must be called with a result
 * buffer.  gcc/clang allow any return type for cleanup functions and discard
 * the value; tcc emitted a one-argument call, so &var landed in r0 where the
 * callee expects the result pointer, and the callee read its parameter from
 * r1 and wrote the struct over the variable and what followed. */
#include <stdio.h>

struct R { int a, b, c; };

static int seen;
__attribute__((noinline)) struct R done(int *p) { seen += *p; struct R r = {1, 2, 3}; return r; }
__attribute__((noinline)) void run(int v) { int x __attribute__((cleanup(done))) = v; x++; printf("x=%d\n", x); }

/* Neighbouring shapes that were already correct and must stay correct:
 * a void cleanup (the normal shape) and a scalar-returning cleanup (value
 * returned in a register, discarded by the caller). */
static int vseen, sseen;
__attribute__((noinline)) void vdone(int *p) { vseen += *p; }
__attribute__((noinline)) int sdone(int *p) { sseen += *p; return 7; }
__attribute__((noinline)) void run_plain(int v)
{
  int x __attribute__((cleanup(vdone))) = v;
  int y __attribute__((cleanup(sdone))) = v + 1;
  x += 2;
  y += 3;
  printf("p=%d %d\n", x, y);
}

int main(void)
{
  run(41);
  run_plain(10);
  printf("%d %d %d\n", seen, vseen, sseen);
  return 0;
}