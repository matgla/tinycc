/* A switch whose cases are loops: switch_head lays the dispatch out in
 * front of the case bodies, so the first body directly follows the
 * SWITCH_TABLE.  ra:loop_split took that adjacency for a fall-through entry
 * edge and put its entry copy at the loop header's start; the table's target
 * moved past the copy with the header, so the loop read a register never
 * loaded (x86_64 -O1: the 7th argument, passed on the stack; ghostscript's
 * mem_true24_fill_rectangle). */
#include <stdio.h>
#include <string.h>

typedef unsigned char byte;

__attribute__((noinline)) int fill(byte *dest, int w, int h, int draster, byte r, byte g, byte b)
{
  if (w >= 5)
    memset(dest, r, w * 3);
  else if (h > 0)
    switch (w)
    {
    case 4:
      do
      {
        dest[9] = dest[6] = dest[3] = dest[0] = r;
        dest[10] = dest[7] = dest[4] = dest[1] = g;
        dest[11] = dest[8] = dest[5] = dest[2] = b;
        dest += draster;
      } while (--h);
      break;
    case 3:
      do
      {
        dest[6] = dest[3] = dest[0] = r;
        dest[7] = dest[4] = dest[1] = g;
        dest[8] = dest[5] = dest[2] = b;
        dest += draster;
      } while (--h);
      break;
    case 2:
      do
      {
        dest[3] = dest[0] = r;
        dest[4] = dest[1] = g;
        dest[5] = dest[2] = b;
        dest += draster;
      } while (--h);
      break;
    case 1:
      do
      {
        dest[0] = r, dest[1] = g, dest[2] = b;
        dest += draster;
      } while (--h);
      break;
    case 0:
    default:;
    }
  return 0;
}

int main(void)
{
  byte buf[64];
  for (int w = 0; w <= 5; w++)
  {
    memset(buf, '.', sizeof buf);
    fill(buf, w, 3, 16, 'r', 'g', 'b');
    printf("%d %.48s\n", w, buf);
  }
  return 0;
}
