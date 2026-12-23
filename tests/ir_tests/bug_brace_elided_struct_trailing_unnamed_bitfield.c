/*
 *  TCC IR tests - brace-elided array of structs with a trailing unnamed bit-field
 *
 *  Pass: front end (decl_initializer, init/alloc.c).  After one element of a
 *  brace-elided struct the loop stopped only when the member list ran out;
 *  a trailing unnamed bit-field is still a member, so the next value went to
 *  the same struct and failed with "too many initializers".  Unnamed
 *  bit-fields take no initializer: the struct ends after its last named
 *  member.
 */

#include <stdio.h>

struct S { int a; int : 4; };
struct Z { int a; int : 0; };
struct M { int a; int : 4; int b; int : 3; };

struct S x[2] = {1, 2};
struct Z z[] = {3, 4, 5};
struct M m[2] = {1, 2, 3, 4};
struct S one = {7};

int main(void)
{
  struct S l[3] = {8, 9, 10};
  struct M lm[] = {5, 6, 7, 8};
  printf("%d %d\n", x[0].a, x[1].a);
  printf("%d %d %d %d\n", z[0].a, z[1].a, z[2].a, (int)(sizeof z / sizeof z[0]));
  printf("%d %d %d %d\n", m[0].a, m[0].b, m[1].a, m[1].b);
  printf("%d\n", one.a);
  printf("%d %d %d\n", l[0].a, l[1].a, l[2].a);
  printf("%d %d %d %d\n", lm[0].a, lm[0].b, lm[1].a, (int)(sizeof lm / sizeof lm[0]));
  return 0;
}
