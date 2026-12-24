/* GNU VLA reports (docs/bugs/vla-*, nested-sizeof-parent-vla-garbage). */
#include <stdio.h>
#include <string.h>

enum { N = 2 };

/* vla-address-of-gives-slot-address */
__attribute__((noinline)) int t0_f(int n)
{
  int a[n];
  int (*p)[n] = &a;
  a[0] = 7;
  return (*p)[0];
}
static void t0_run(void) { printf("%d\n", t0_f(3));  }

/* vla-bound-evaluated-in-unevaluated-operand */
__attribute__((noinline)) int t1_f(int i)
{
  int s = 0 ? (int)sizeof(int[i++]) : 1;
  s += (int)sizeof(sizeof(int[i++]));
  s += (int)_Alignof(int[i++]);
  s += __builtin_choose_expr(1, 1, sizeof(int[i++]));
  return i * 100 + (s > 0);
}
static void t1_run(void) { printf("%d\n", t1_f(5));  }

/* vla-empty-initializer-rejected */
__attribute__((noinline)) int t2_f(int n)
{
  int a[n] = {};
  int s = 0;
  for (int i = 0; i < n; i++)
    s += a[i] + 1;
  return s;
}
static void t2_run(void)
{
  printf("%d\n", t2_f(5));
  
}

/* vla-param-bound-binds-later-parameter */
__attribute__((noinline)) int t3_f(int k, int a[][k + N], int N)
{
  return (int)sizeof(a[0]) * 100 + N;
}
static void t3_run(void)
{
  static int m[64];
  printf("%d\n", t3_f(1, (void *)m, 7));
  
}

/* vla-param-bound-side-effect-dropped-when-folded */
__attribute__((noinline)) int t4_f(int i, int a[0 * i++ + 3])
{
  return i * 10 + a[0];
}
static void t4_run(void)
{
  int m[3] = {1};
  printf("%d\n", t4_f(5, m));
  
}

/* vla-pointer-param-bound-never-evaluated */
__attribute__((noinline)) int t5_g(int n, int (*q)[n])
{
  return (int)sizeof *q;
}
static void t5_run(void) { static int m[64]; printf("%d\n", t5_g(3, (void *)m));  }

/* vla-pointer-param-row-size-slot-never-written */
static __attribute__((aligned(16))) int t6_sum_pvla(int n, int m, int (*q)[m])
{
    int s = 0;
    int i;
    int j;
    for (i = 0; i < n; i++)
        for (j = 0; j < m; j++)
            s = s + q[i][j];
    return s;
}

static __attribute__((aligned(16))) int t6_box_pvla(int n, int m, int (*q)[m])
{
    return q[1][2] * 1000 + q[n - 1][m - 1];
}
static void t6_run(void)
{
    int n = 3;
    int m = 5;
    int a[3][5];
    int i;
    int j;
    for (i = 0; i < n; i++)
        for (j = 0; j < m; j++)
            a[i][j] = i * 10 + j;
    printf("%d %d\n", t6_sum_pvla(n, m, a), t6_box_pvla(n, m, a));
    
}

/* vla-scope-exit-frees-alloca */
__attribute__((noinline)) void t7_clob(int x){ volatile char b[200]; for(int i=0;i<200;i++) b[i]=(char)x; }
__attribute__((noinline)) int t7_f(int n){
  int r=0;
  {
    char a[n]; a[0]=1;
    char *p=__builtin_alloca(64);
    memset(p,5,64);
    { char b[n]; b[0]=2; r+=b[0]; }
    t7_clob(9);
    for(int i=0;i<64;i++) r+=p[i];
    r+=a[0];
  }
  return r;
}
static void t7_run(void){ printf("%d\n",t7_f(16));  }

/* vla-struct-anonymous-member-offset */
__attribute__((noinline)) int t8_f(int n)
{
  struct { int a; struct { int x; int y; }; char v[n]; } s;
  memset(&s, 0, sizeof s);
  s.a = 1;
  s.x = 2;
  s.y = 3;
  unsigned char *b = (unsigned char *)&s.a;
  return (int)((unsigned char *)&s.y - b) * 1000 + s.a * 100 + s.x * 10 + s.y;
}
static void t8_run(void)
{
  printf("%d\n", t8_f(16));
  
}

/* vla-struct-bitfields-each-add-a-unit-at-runtime */
__attribute__((noinline)) void t9_f(int n)
{
  struct S { unsigned char a : 4, b : 4; char v[n]; char c; } s;
  printf("%d %d %d\n", (int)sizeof(s), (int)((char *)s.v - (char *)&s), (int)((char *)&s.c - (char *)&s));
}
__attribute__((noinline)) void t9_g(int n)
{
  struct T { int a : 3, b : 5, c : 7; char v[n]; char d; } t;
  printf("%d %d %d\n", (int)sizeof(t), (int)((char *)t.v - (char *)&t), (int)((char *)&t.d - (char *)&t));
}
static void t9_run(void) { t9_f(5); t9_g(5);  }

/* vla-struct-nested-member-static-size */
__attribute__((noinline)) void t10_f(int n)
{
  struct S { int a; char v[n]; };
  struct { struct S in; int w; } o;
  o.w = 1234;
  o.in.a = 42;
  for (int i = 0; i < n; i++)
    o.in.v[i] = 0;
  printf("%d %d\n", o.w, o.in.a);
}
static void t10_run(void)
{
  t10_f(8);
  
}

/* nested-sizeof-parent-vla-garbage */
__attribute__((noinline)) int nest_h2(int n)
{
  int a[n];
  int sz(void) { return (int)sizeof(a); }
  return sz();
}
__attribute__((noinline)) int nest_h(int n, int m)
{
  int a[n][m];
  typedef char T[n * 3];
  for (int i = 0; i < n; i++)
    for (int j = 0; j < m; j++)
      a[i][j] = i * 10 + j;
  int get(int i, int j) { return a[i][j]; }
  int tsz(void) { return (int)sizeof(T); }
  int two(void)
  {
    int deep(void) { return (int)(sizeof(a) + sizeof(a[0]) * 1000 + sizeof(T) * 100000) + a[n - 1][m - 1]; }
    return deep();
  }
  return get(n - 1, m - 1) * 1000000 + tsz() * 100000000 + two();
}
static void nest_run(void)
{
  printf("%d %d %d\n", nest_h2(5), nest_h(3, 4), nest_h(2, 5));
}

int main(void)
{
  t0_run();
  t1_run();
  t2_run();
  t3_run();
  t4_run();
  t5_run();
  t6_run();
  t7_run();
  t8_run();
  t9_run();
  t10_run();
  nest_run();
  return 0;
}
