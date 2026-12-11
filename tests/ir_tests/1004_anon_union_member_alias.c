/* A member reached through an anonymous union must carry the union_member
 * mark, or ir/gen/put.c marks the store of the other member as a non-pointer
 * write and ssa:licm_field_ptr hoists the load of the pointer member over it
 * (docs/bugs/anon-union-member-not-marked-union.md).  The report's reproducer
 * prints 2640; -O1/-O2/-Os printed 315 (every iteration read the pointer the
 * union held before the loop). */
#include <stdio.h>
#include <stdint.h>

#define NI __attribute__((noinline))

/* The report's reproducer, unchanged: w->u and w->p are members of one
 * anonymous union; each trip stores the other member, so the load of w->p
 * may not be hoisted. */
struct A { int tag; union { int *p; uintptr_t u; }; };
NI int f(struct A *w, int *a, int *b, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++) {
    w->u = (uintptr_t)((i & 1) ? a : b);
    s += *w->p * (i + 1);
  }
  return s;
}

/* The same pattern through a NAMED union member: correct before the fix
 * (the access chain crosses a union it sees), must stay correct. */
struct B { int tag; union { int *p; uintptr_t u; } un; };
NI int g(struct B *w, int *a, int *b, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++) {
    w->un.u = (uintptr_t)((i & 1) ? a : b);
    s += *w->un.p * (i + 1);
  }
  return s;
}

/* An anonymous union inside an anonymous struct: the store's and the load's
 * chains both cross the anonymous union, at two levels down. */
struct C { int tag; struct { union { int *p; uintptr_t u; }; } outer; };
NI int h(struct C *w, int *a, int *b, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++) {
    w->outer.u = (uintptr_t)((i & 1) ? a : b);
    s += *w->outer.p * (i + 1);
  }
  return s;
}

/* An anonymous struct inside an anonymous union: the load's chain goes
 * through the anonymous union and on into the anonymous struct member. */
struct D { int tag; union { struct { int *p; } inner; uintptr_t u; }; };
NI int k(struct D *w, int *a, int *b, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++) {
    w->u = (uintptr_t)((i & 1) ? a : b);
    s += *w->inner.p * (i + 1);
  }
  return s;
}

/* A plain struct, no union: the store to tag and the load of p are of
 * different objects, so the load stays hoistable (it is invariant here). */
struct E { int tag; int *p; };
NI int m(struct E *w, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++) {
    w->tag = i;
    s += *w->p * (i + 1);
  }
  return s;
}

int main(void)
{
  int a[1] = {7}, b[1] = {100};
  struct A an;
  an.tag = 0;
  an.p = a;
  printf("%d\n", f(&an, a, b, 9));
  struct B bn;
  bn.tag = 0;
  bn.un.p = a;
  printf("%d\n", g(&bn, a, b, 9));
  struct C cn;
  cn.tag = 0;
  cn.outer.p = a;
  printf("%d\n", h(&cn, a, b, 9));
  struct D dn;
  dn.tag = 0;
  dn.inner.p = a;
  printf("%d\n", k(&dn, a, b, 9));
  struct E en;
  en.p = a;
  printf("%d\n", m(&en, 9));
  return 0;
}