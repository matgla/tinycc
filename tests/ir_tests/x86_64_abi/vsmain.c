#include <stdio.h>
typedef struct { int a, b, c; } I3;
typedef struct { double x, y; } D2;
typedef struct { long l; double d; } LD;
typedef struct { float f; float g; float h; } F3;
typedef struct { long a, b, c; } BIG;
double vsum(int n, ...);
int main(void) {
  I3 i = {1, 2, 3}; D2 d = {1.5, 2.5}; LD l = {4, 0.25}; F3 f = {1, 2, 3}; BIG b = {5, 6, 7};
  printf("%.6f\n", vsum(14, 0, i, 1, d, 2, l, 3, f, 4, b, 5, 9.5, 1, d, 2, l, 1, d, 0, i, 1, d, 3, f, 2, l, 1, d));
  return 0;
}
