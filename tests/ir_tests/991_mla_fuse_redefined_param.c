#include <stdio.h>
__attribute__((noinline)) int f(int v, int n){
  int t = v; int s = 0;
  do { s += t*3; v += n; s ^= v; n--; } while (n > 0);
  return s;
}
int main(void){ printf("%d\n", f(3,5)); return 0; }
