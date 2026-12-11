/* A byte store through p followed by ++p: the post-RA post-increment fusion
 * (ra:store_postinc) made it STORE_POSTINC, which x86_64 has no addressing
 * mode for -- the compiler aborted there ("backend hook not implemented").
 * tcc's own initializer.c (the bit-field writer) has this loop. */
#include <stdio.h>

__attribute__((noinline)) void put(unsigned char *ptr, int bit_pos, int bit_size, unsigned char v, unsigned char m)
{
  int bits = 0, n = 1;
  unsigned char *p = ptr + (bit_pos >> 3);
  while (bit_size)
  {
    *p = (*p & ~m) | (v & m);
    bits += n, bit_size -= n, bit_pos = 0, ++p;
  }
}

__attribute__((noinline)) int rd(const unsigned short *p, int n)
{
  int s = 0;
  while (n--)
  {
    s = s * 7 + *p;
    ++p;
  }
  return s;
}

int main(void)
{
  unsigned char b[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  put(b, 8, 5, 0xa5, 0x3c);
  put(b, 0, 1, 0xff, 0x81);
  for (int i = 0; i < 8; i++)
    printf("%d ", b[i]);
  unsigned short s[6] = {9, 8, 7, 6, 5, 4};
  printf("%d\n", rd(s, 6));
  return 0;
}
