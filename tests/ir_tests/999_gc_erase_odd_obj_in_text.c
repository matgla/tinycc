/* gc_unreferenced_statics must not let an erased dead object at an odd
 * offset in an executable section start one byte early: the range then
 * reached into the live object before it and the tail copy overwrote its
 * last byte (sym_section_addr masked bit 0 for every symbol of an
 * executable section, not only code symbols). */
#include <stdio.h>

static const unsigned char pad[1] __attribute__((section(".text"))) = { 0 };
static const unsigned char live[4] __attribute__((section(".text"))) = { 'a', 'b', 'c', 'd' };
static const unsigned char dead[8] __attribute__((section(".text"))) = { 1, 2, 3, 4, 5, 6, 7, 8 };
static const unsigned char tail_pad[1] __attribute__((section(".text"))) = { 0 };

__attribute__((noinline)) static int dead_sum(void) { return dead[0] + dead[7]; }
__attribute__((noinline)) static int rd(int i) { return live[i]; }

/* neighbouring case: dead size 9, so shift (8) < size and the tail lands
 * one byte later — correct even before the fix; must stay correct. */
static const unsigned char pad2[1] __attribute__((section(".text"))) = { 0 };
static const unsigned char live2[4] __attribute__((section(".text"))) = { 'w', 'x', 'y', 'z' };
static const unsigned char dead2[9] __attribute__((section(".text"))) = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
static const unsigned char tail_pad2[1] __attribute__((section(".text"))) = { 0 };
__attribute__((noinline)) static int dead2_sum(void) { return dead2[0] + dead2[8]; }
__attribute__((noinline)) static int rd2(int i) { return live2[i]; }

int main(void)
{
  printf("%d\n", rd(0));
  printf("%d\n", rd(3));
  printf("%d\n", dead_sum());
  printf("%d\n", rd2(0));
  printf("%d\n", rd2(3));
  printf("%d\n", dead2_sum());
  return 0;
}