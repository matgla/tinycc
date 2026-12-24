/* docs/bugs: positional-after-nested-designator-skips-subobject,
 * range-designator-followed-by-designator-rejected; and a brace-elided
 * aggregate took the enclosing list's designators */
#include <stdio.h>
int g[2][3] = { [0][1] = 5, 6, 7 };
struct S { int a[3]; int z; };
struct S s = { .a[0] = 1, 2 };
struct S s2 = { .a[1] = 1, 2, 3, .z = 9 };
struct A { struct { int x, y; } in; int z; };
struct A a = { 1, .z = 3 };
int arr[3][2] = { 1, [2] = 7 };
struct D { struct { int a[2]; int b; } m; int t; };
struct D d = { .m.a[0] = 1, 2, 3, 4 };
struct D d2 = { .m.a[1] = 1, 2, 3 };
struct P { int a, b; };
static struct P q[3] = { [0 ... 2].b = 5 };
int m[2][3] = { [0 ... 1][1] = 9 };
int m3[3][4] = { [0 ... 1][1 ... 2] = 4, [2][3] = 8 };
static int x = 7;
static struct R { int *p; char c; int bf : 3, bg : 4; } r[3] = { { 0, 'k' }, [0 ... 2].p = &x, [0 ... 2].bf = 2 };
struct P over[3] = { {1,2}, {3,4}, {5,6}, [0 ... 2].a = 8 };
int flex[] = { [0 ... 3] = 1 };
struct Q { struct P p[2]; int k; } qq[] = { [1].p[0].b = 4, 5, 6, 7 };
union U { struct P p; long long l; } u = { .p.a = 1, 2 };
typedef struct { int n; int v[3]; } V;
V vv[2] = { [0].v = 1, 2, 3, [1].n = 4, 5 };
static __attribute__((noinline)) void run(int v) {
  struct P p[4] = { [0 ... 3].b = v };
  int lm[2][3] = { [0 ... 1][1] = v + 1 };
  struct S ls = { .a[0] = v, v + 2 };
  int lg[2][3] = { [0][1] = v, v + 1, v + 2 };
  struct R lr[3] = { [0 ... 2].bf = 3, [0 ... 2].c = 'z', [1].bg = v };
  struct D ld = { .m.a[1] = v, v, v };
  for (int i = 0; i < 4; i++) printf("%d %d; ", p[i].a, p[i].b);
  printf("\n%d %d %d %d\n", lm[0][1], lm[1][1], lm[1][0], lm[0][2]);
  printf("%d %d %d %d\n", ls.a[0], ls.a[1], ls.a[2], ls.z);
  printf("%d %d %d %d %d\n", lg[0][0], lg[0][1], lg[0][2], lg[1][0], lg[1][1]);
  for (int i = 0; i < 3; i++) printf("%d %d %c %d; ", !!lr[i].p, lr[i].bf, lr[i].c, lr[i].bg);
  printf("\n%d %d %d %d\n", ld.m.a[0], ld.m.a[1], ld.m.b, ld.t);
}
int main(void) {
  printf("%d %d %d %d %d\n", g[0][1], g[0][2], g[1][0], g[1][1], g[0][0]);
  printf("%d %d %d %d\n", s.a[1], s.z, s2.a[2], s2.z); printf("%d %d %d %d\n", s2.a[0], s2.a[1], a.z, a.in.y);
  printf("%d %d %d %d\n", arr[0][0], arr[2][0], arr[1][0], arr[0][1]);
  printf("%d %d %d %d | %d %d %d %d\n", d.m.a[0], d.m.a[1], d.m.b, d.t, d2.m.a[1], d2.m.b, d2.t, d2.m.a[0]);
  printf("%d %d %d | %d %d\n", q[0].b, q[2].b, q[1].a, m[1][1], m[0][0]);
  for (int i = 0; i < 12; i++) printf("%d", m3[i/4][i%4]);
  printf("\n");
  for (int i = 0; i < 3; i++) printf("%d %c %d %d; ", *r[i].p, r[i].c ? r[i].c : '-', r[i].bf, r[i].bg);
  printf("\n");
  for (int i = 0; i < 3; i++) printf("%d %d; ", over[i].a, over[i].b);
  printf("\n%d %d %d\n", (int)(sizeof flex / 4), flex[0], flex[3]);
  printf("%d %d %d %d %d %d %d\n", (int)(sizeof qq / sizeof qq[0]), qq[1].p[0].a, qq[1].p[0].b, qq[1].p[1].a, qq[1].p[1].b, qq[1].k, qq[0].k);
  printf("%d %d\n", u.p.a, u.p.b);
  printf("%d %d %d %d %d %d\n", vv[0].v[0], vv[0].v[1], vv[0].v[2], vv[1].n, vv[1].v[0], vv[0].n);
  run(20);
  return 0; }
