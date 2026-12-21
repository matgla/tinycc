/* ra:redundant_cmp deletes the CMP at a label reached by a computed goto (`goto *p`). */
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b, int w) {
  void *arr[2] = { &&other, &&mid };
  if (w > 10) goto *arr[w & 1];
other:
  if (a < b) goto skip;
mid:
  if (a < b) return 2;
skip:
  return 3;
}
int main(void) {
  printf("%d %d %d\n", f(1, 2, 0), f(1, 2, 11), f(5, 2, 11));
  return 0;
}
