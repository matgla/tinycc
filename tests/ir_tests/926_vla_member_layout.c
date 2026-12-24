/* Layout of struct members whose type is a VLA of VLAs: they align as the
 * innermost element (the VLA type itself is a pointer to type_size, and an
 * `int[n][n]` member took a pointer's alignment: 8 on LP64).  pr41935. */
#include <stdio.h>
#include <stddef.h>

static long probe(int n, int i, int j, long *size, long *ob, long *oc)
{
  typedef int T[n];
  typedef char C[n];
  struct S { char a; T b[n]; char c; C d[n]; } s;
  /* every member written, then read back: none overlaps another */
  s.a = 'A';
  s.c = 'C';
  for (int x = 0; x < n; x++)
    for (int y = 0; y < n; y++)
      s.b[x][y] = x * 10 + y, s.d[x][y] = (char)('a' + x + y);
  long sum = 0;
  for (int x = 0; x < n; x++)
    for (int y = 0; y < n; y++)
      sum += s.b[x][y] + s.d[x][y];
  printf("%c%c %ld ", s.a, s.c, sum);
  *size = sizeof s;
  *ob = offsetof(struct S, b);
  *oc = offsetof(struct S, d);
  return offsetof(struct S, b[i][j]);
}

int main(void)
{
  for (int n = 1; n <= 5; n += 2)
  {
    long size, ob, od;
    long o = probe(n, n / 2, n - 1, &size, &ob, &od);
    printf("%d: b[i][j] %ld size %ld b %ld d %ld\n", n, o, size, ob, od);
  }
  return 0;
}
