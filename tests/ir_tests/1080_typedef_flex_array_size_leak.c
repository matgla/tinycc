#include <stdio.h>
typedef int A[];
struct S { int n; A a; };
struct T { int n; int a[]; };
static struct S g = { sizeof((A){1}), {5, 6, 7, 8} };
static struct T h = { sizeof((int[]){1}), {5, 6, 7, 8} };
static struct S g2 = { sizeof((A){1, 2}), {1, 2, 3} };
static struct S g3 = { 0, { sizeof((A){1, 2}), 2, 3 } };
int main(void)
{
    printf("%d %d %d %d %d %d %d %d %d\n",
           g.n, h.n, (int)sizeof((A){1}),
           g2.n, g2.a[2], h.a[3], (int)sizeof((A){1, 2, 3}),
           g3.a[0], g3.a[2]);
    return 0;
}
