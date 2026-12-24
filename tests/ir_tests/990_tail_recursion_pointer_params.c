/* Tail recursion that swaps pointer parameters: tcc_ir_opt_tail_recursion
 * rewrites `return f(b, a, ...)` into new parameter values and a jump.  The
 * values went through 32-bit temporaries, so on LP64 the swapped pointers
 * came back truncated (x86_64 -O2: gcc.c-torture 20020406-1 crashed). */
#include <stdio.h>

typedef struct node
{
  int deg;
  int val;
} node;

static int calls;

__attribute__((noinline)) node *pick(node **out_a, node **out_b, node *f, node *g)
{
  calls++;
  if (f->deg < g->deg)
    return pick(out_b, out_a, g, f); /* every pointer argument swapped */
  *out_a = f;
  *out_b = g;
  return f;
}

/* an accumulator next to pointer parameters */
__attribute__((noinline)) int walk(const int *p, const int *end, int acc)
{
  if (p == end)
    return acc;
  return walk(p + 1, end, acc + *p);
}

/* char *, long and int parameters mixed, rotated on each call */
__attribute__((noinline)) long rot(char *s, long n, int k, char *t)
{
  if (k == 0)
    return (long)(s[0] - 'a') * 100 + (t[0] - 'a') + n;
  return rot(t, n + 1, k - 1, s);
}

int main(void)
{
  node a = {2, 20}, b = {5, 50};
  node *x = 0, *y = 0;
  node *r = pick(&x, &y, &a, &b);
  printf("%d %d %d %d\n", r->val, x->val, y->val, calls);
  int v[6] = {1, 2, 3, 4, 5, 6};
  printf("%d\n", walk(v, v + 6, 100));
  printf("%ld %ld\n", rot("abc", 0, 3, "xyz"), rot("abc", 10, 4, "xyz"));
  return 0;
}
