/* __builtin_dynamic_object_size of a const pointer from malloc(n) in a loop
 * body (docs/bugs/dy-objsize-const-ptr-loop-back-edge.md): the structured-loop
 * form of dy-objsize-const-ptr-back-edge.md.  A compiler may answer the true
 * size or (size_t)-1 (unknown, type 0), but never the later value of n.  Each
 * function counts how many of its passes give an acceptable answer. */
#include <stdio.h>
#include <stdlib.h>

#define UNKNOWN ((size_t)-1)
#define GOOD0(v, orig) ((v) == (size_t)(orig) || (v) == UNKNOWN)

__attribute__((noinline)) int while_const(int n)
{
  void *const p = malloc(n);
  int orig = n, good = 0, i = 0;
  while (i < 3)
  {
    if (GOOD0(__builtin_dynamic_object_size(p, 0), orig))
      good++;
    n = 100;
    ++i;
  }
  free(p);
  return good;
}

__attribute__((noinline)) int while_nonconst(int n)
{
  void *p = malloc(n);
  int orig = n, good = 0, i = 0;
  while (i < 3)
  {
    if (GOOD0(__builtin_dynamic_object_size(p, 0), orig))
      good++;
    n = 100;
    ++i;
  }
  free(p);
  return good;
}

/* a constant size does not depend on n: the loop must not lose it */
__attribute__((noinline)) int while_const_constsize(int n)
{
  void *const p = malloc(7);
  int good = 0, i = 0;
  while (i < 3)
  {
    if (__builtin_dynamic_object_size(p, 0) == 7)
      good++;
    n = 100;
    ++i;
  }
  free(p);
  return good;
}

int main(void)
{
  printf("while_const %d\n", while_const(7));
  printf("while_nonconst %d\n", while_nonconst(7));
  printf("while_const_constsize %d\n", while_const_constsize(7));
  return 0;
}
