/* __builtin_dynamic_object_size of a const pointer from malloc(n) across a
 * goto back edge (docs/bugs/dy-objsize-const-ptr-back-edge.md).
 *
 * The allocation's size is n as it was at the malloc; a store to n after the
 * use must not be read by a later pass through the label.  A compiler may
 * answer the true size or (size_t)-1 (unknown, type 0) / 0 (unknown lower
 * bound, type 2), but never the later value of n.  Each function counts how
 * many of its passes give an acceptable answer. */
#include <stdio.h>
#include <stdlib.h>

#define UNKNOWN ((size_t)-1)
#define GOOD0(v, orig) ((v) == (size_t)(orig) || (v) == UNKNOWN)
#define GOOD2(v, orig) ((v) == (size_t)(orig) || (v) == 0)

__attribute__((noinline)) int goto_const(int n)
{
  void *const p = malloc(n);
  int orig = n, good = 0, i = 0;
L:
  if (GOOD0(__builtin_dynamic_object_size(p, 0), orig))
    good++;
  n = 100;
  if (++i < 3)
    goto L;
  free(p);
  return good;
}

__attribute__((noinline)) int goto_const_type2(int n)
{
  void *const p = malloc(n);
  int orig = n, good = 0, i = 0;
L:
  if (GOOD2(__builtin_dynamic_object_size(p, 2), orig))
    good++;
  n = 100;
  if (++i < 3)
    goto L;
  free(p);
  return good;
}

__attribute__((noinline)) int goto_calloc_const(int n)
{
  void *const p = calloc(n, 4);
  int orig = n, good = 0, i = 0;
L:
  if (GOOD0(__builtin_dynamic_object_size(p, 0), orig * 4))
    good++;
  n = 100;
  if (++i < 3)
    goto L;
  free(p);
  return good;
}

__attribute__((noinline)) int goto_nonconst(int n)
{
  void *p = malloc(n);
  int orig = n, good = 0, i = 0;
L:
  if (GOOD0(__builtin_dynamic_object_size(p, 0), orig))
    good++;
  n = 100;
  if (++i < 3)
    goto L;
  free(p);
  return good;
}

/* a constant size does not depend on n: the label must not lose it */
__attribute__((noinline)) int goto_const_constsize(int n)
{
  void *const p = malloc(7);
  int good = 0, i = 0;
L:
  if (__builtin_dynamic_object_size(p, 0) == 7)
    good++;
  n = 100;
  if (++i < 3)
    goto L;
  free(p);
  return good;
}

__attribute__((noinline)) int straight_const(int n)
{
  void *const p = malloc(n);
  int good = GOOD0(__builtin_dynamic_object_size(p, 0), n) ? 1 : 0;
  free(p);
  return good;
}

__attribute__((noinline)) int fwd_const(int n)
{
  void *const p = malloc(n);
  int good;
  goto L;
  n = 100;
L:
  good = GOOD0(__builtin_dynamic_object_size(p, 0), n) ? 1 : 0;
  free(p);
  return good;
}

int main(void)
{
  printf("goto_const %d\n", goto_const(7));
  printf("goto_const_type2 %d\n", goto_const_type2(7));
  printf("goto_calloc_const %d\n", goto_calloc_const(7));
  printf("goto_nonconst %d\n", goto_nonconst(7));
  printf("goto_const_constsize %d\n", goto_const_constsize(7));
  printf("straight_const %d\n", straight_const(7));
  printf("fwd_const %d\n", fwd_const(7));
  return 0;
}
