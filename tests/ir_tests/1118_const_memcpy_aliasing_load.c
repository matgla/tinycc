#include <stdio.h>

struct S{int a[8];};

/* docs/bugs/const-memcpy-stores-before-aliasing-load.md:
   const_memcpy_to_dest puts the destination stores of a struct copy into the
   slots of the last fills, which may lie BEFORE a load that may read the
   destination.  When e == d the load reads the new value instead of the old. */
__attribute__((noinline)) void f(struct S*d, struct S*e, int *out){
  struct S b;
  b.a[0]=11;b.a[1]=12;b.a[2]=13;b.a[3]=14;b.a[4]=15;b.a[5]=16;b.a[6]=17;b.a[7]=18;
  int x = e->a[0];
  int same = (e == &b);   /* the address compare keeps sra and memmove_to_indexed_stores away */
  *d = b;
  *out = x + same;
}

/* Neighbour the fix must keep: the load lies before the fills, so all new
   stores are still after it. */
__attribute__((noinline)) void h(struct S*d, struct S*e, int *out){
  int x = e->a[0];
  struct S b;
  b.a[0]=11;b.a[1]=12;b.a[2]=13;b.a[3]=14;b.a[4]=15;b.a[5]=16;b.a[6]=17;b.a[7]=18;
  int same = (e == &b);
  *d = b;
  *out = x + same;
}

/* Neighbour the fix must keep: no load in the fill region at all. */
__attribute__((noinline)) void g(struct S*d){
  struct S b;
  b.a[0]=1;b.a[1]=2;b.a[2]=3;b.a[3]=4;b.a[4]=5;b.a[5]=6;b.a[6]=7;b.a[7]=8;
  *d = b;
}

int main(){
  struct S s={{1,2,3,4,5,6,7,8}};
  int o;
  f(&s,&s,&o);
  printf("%d %d %d %d\n", o, s.a[0], s.a[1], s.a[2]);
  struct S t={{1,2,3,4,5,6,7,8}};
  int p;
  h(&t,&t,&p);
  printf("%d %d %d %d\n", p, t.a[0], t.a[1], t.a[2]);
  struct S u;
  g(&u);
  printf("%d %d %d %d\n", u.a[0], u.a[3], u.a[5], u.a[7]);
  return 0;
}