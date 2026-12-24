#include <stdio.h>

int e[] = {};

struct S
{
  int n;
  int a[];
};
struct S f = {1, {}};
struct S g = {2, {10, 20}};

int main(void)
{
  int l[] = {};
  int s[3] = {};
  int n[] = {1, 2, 3};
  char z[] = "";
  char ab[] = "ab";
  int m[][2] = {};
  int m2[][2] = {{1, 2}, {3, 4}};

  printf("%d %d %d %d %d %d %d %d %d %d %d %d %d\n", (int)sizeof e, (int)sizeof l, (int)sizeof s,
         (int)sizeof n, n[0] + n[1] + n[2], (int)sizeof z, (int)sizeof ab, (int)sizeof m, (int)sizeof m2,
         (int)sizeof f, f.n, (int)sizeof g, g.a[0] + g.a[1]);
  return 0;
}
