#include <stdio.h>

/* C23 [[gnu::...]] attributes must be applied like __attribute__((...)):
 * the report's reproducer (packed struct, aligned struct, aligned global),
 * with the __attribute__ spelling as the reference, and a repeated
 * aligned() (the largest wins, as gcc). */
struct __attribute__((packed)) P_ref { char c; int i; };
struct [[gnu::packed]] P { char c; int i; };

struct __attribute__((aligned(16))) A_ref { char c; };
struct [[gnu::aligned(16)]] A { char c; };

int g3 [[gnu::aligned(512)]] = 7;
int g4 __attribute__((aligned(512))) = 7;

struct [[gnu::aligned(4), gnu::aligned(32)]] B { char c; int i; };
struct __attribute__((aligned(4), aligned(32))) B_ref { char c; int i; };

int main(void) {
  printf("%d %d\n", (int)sizeof(struct P), (int)sizeof(struct P_ref));
  printf("%d %d\n", (int)sizeof(struct A), (int)sizeof(struct A_ref));
  printf("%d %d\n", (int)__alignof__(g3), (int)__alignof__(g4));
  printf("%d %d\n", (int)sizeof(struct B), (int)sizeof(struct B_ref));
  printf("%d %d\n", g3, g4);
  return 0;
}