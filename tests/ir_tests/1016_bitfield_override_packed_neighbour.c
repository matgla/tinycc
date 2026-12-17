/* docs/bugs/bitfield-override-deletes-packed-neighbour-reloc.md: initializing a
   packed bit-field with a designator after a pointer member deleted that
   pointer's relocation (decl_designator removed relocations over the whole
   type_size of the bit-field's type, not over the bytes its bits occupy). */
#include <stdio.h>

int x = 11;

/* The report's reproducer, unchanged. */
struct __attribute__((packed)) S { int a : 3; int *p; };
static struct S s = { .p = &x, .a = 1 };
__attribute__((noinline)) int get(struct S *q) { return q->p ? *q->p : -1; }

/* The report's control: .a written first. */
static struct S s2 = { .a = 1, .p = &x };

/* Unpacked: the bit-field's storage unit ends before the pointer. */
struct T { int a : 3; int *p; };
static struct T t = { .p = &x, .a = 1 };
__attribute__((noinline)) int getT(struct T *q) { return q->p ? *q->p : -1; }

/* Two bit-fields sharing one storage unit, then a packed pointer. */
struct __attribute__((packed)) U { int a : 3; int b : 5; int *p; };
static struct U u = { .p = &x, .a = 1, .b = 2 };
__attribute__((noinline)) int getU(struct U *q) { return q->p ? *q->p : -1; }

/* A pointer re-initialized with a plain constant after the bit-field: the
   deletion must still happen for the non-bit-field element. */
static struct S s3 = { .p = &x, .a = 1, .p = 0 };

int main(void) {
  printf("%d\n", s.a);
  printf("%d\n", get(&s));
  printf("%d\n", s2.a);
  printf("%d\n", get(&s2));
  printf("%d\n", t.a);
  printf("%d\n", getT(&t));
  printf("%d\n", u.a);
  printf("%d\n", u.b);
  printf("%d\n", getU(&u));
  printf("%d\n", s3.a);
  printf("%d\n", get(&s3));
  return 0;
}