#include <stdio.h>
static int order[8], n;

/* Definition order is scrambled against priority: 300, 101, 200, 128,
   150 (priority on the prototype only), then a plain constructor. */
__attribute__((constructor(300))) static void c300(void) { order[n++] = 5; }
__attribute__((constructor(101))) static void c101(void) { order[n++] = 1; }
__attribute__((constructor(200))) static void c200(void) { order[n++] = 4; }
__attribute__((constructor(1 << 7))) static void c128(void) { order[n++] = 2; }
__attribute__((constructor(150))) static void c150(void);
static void c150(void) { order[n++] = 3; }
__attribute__((constructor)) static void cplain(void) { order[n++] = 6; }

/* Destructors run in reverse array order: the plain one first, then
   descending priority. */
__attribute__((destructor(200))) static void d200(void) { printf("d2\n"); }
__attribute__((destructor(101))) static void d101(void) { printf("d1\n"); }
__attribute__((destructor(300))) static void d300(void) { printf("d3\n"); }
__attribute__((destructor)) static void dplain(void) { printf("d0\n"); }

int main(void)
{
  printf("%d %d %d %d %d %d\n", order[0], order[1], order[2], order[3], order[4], order[5]);
  return 0;
}
