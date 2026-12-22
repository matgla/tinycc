#include <stdio.h>

int x = 11, y = 22, z = 33;

struct S { int a; int *p; };

/* Report reproducer: [0].a after [0].p / [1].p must not clear p's relocs. */
static struct S s[2] = { [0].p = &x, [1].p = &y, [0].a = 5 };

/* Control: .a written first. */
static struct S ctl[2] = { [0].a = 5, [0].p = &x, [1].p = &y };

/* Re-initializing the same field must still replace its reloc. */
static struct S same[2] = { [0].p = &x, [0].p = &y };

/* Last member: [0].b at offset 8 must not delete [1].p at offset 12+. */
struct T { int a; int *p; int b; };
static struct T t[2] = { [0].p = &x, [1].p = &y, [0].a = 7, [0].b = 9 };

/* Nested field after index: [0].inner.a must not clear inner.p. */
struct Outer { struct S inner; int q; };
static struct Outer o[2] = { [0].inner.p = &x, [1].inner.p = &y, [0].inner.a = 3, [0].q = 4 };

/* No index: .a after .p already worked, keep it working. */
static struct S one = { .p = &x, .a = 6 };

/* Field then index: [0].arr[1] after [0].p / [1].p (last step is an index). */
struct A { int arr[3]; int *p; };
static struct A a[2] = { [0].p = &x, [1].p = &y, [0].arr[1] = 44 };

int main(void)
{
  printf("%d %d %d\n", s[0].a, s[0].p ? *s[0].p : -1, *s[1].p);
  printf("%d %d %d\n", ctl[0].a, *ctl[0].p, *ctl[1].p);
  printf("%d %d\n", same[0].a, *same[0].p);
  printf("%d %d %d %d\n", t[0].a, *t[0].p, t[0].b, *t[1].p);
  printf("%d %d %d %d\n", o[0].inner.a, *o[0].inner.p, o[0].q, *o[1].inner.p);
  printf("%d %d\n", one.a, *one.p);
  printf("%d %d %d\n", a[0].arr[1], *a[0].p, *a[1].p);
  return 0;
}
