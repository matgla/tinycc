/* docs/bugs: a typedef's aligned, noreturn on a shared function type, and
   what parentheses lose. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
int g;
typedef int A __attribute__((aligned(16)));
struct P { char c; A *p; };
struct F { char c; A (*f)(void); };
struct M { char c; A m; };
struct Q { char c; A q[2]; };
typedef A B;
typedef A C __attribute__((aligned(8)));
typedef int *PA __attribute__((aligned(16)));
struct R { char c; PA r; };
struct U { char c; PA *u; };
A g_after __attribute__((aligned(4))) = 7;
__attribute__((aligned(4))) A g_before = 9;
A g_a1 __attribute__((aligned(1))) = 11;
A g_plain = 1;
A arr[3];
A *ptr;
static void typedef_aligned(void)
{
  printf("%d %d\n", (int)sizeof(struct P), (int)offsetof(struct P, p));
  printf("%d %d\n", (int)sizeof(struct F), (int)offsetof(struct F, f));
  printf("%d %d %d\n", (int)offsetof(struct M, m), (int)offsetof(struct Q, q), (int)offsetof(struct R, r));
  printf("%d\n", (int)offsetof(struct U, u));
  printf("%d %d %d %d %d\n", (int)__alignof__(g_after), (int)__alignof__(g_before), (int)__alignof__(g_a1),
         (int)__alignof__(g_plain), g_after + g_before + g_a1);
  printf("%d %d %d %d\n", (int)__alignof__(B), (int)__alignof__(C), (int)__alignof__(A *), (int)__alignof__(A));
  printf("%d %d %d\n", (int)__alignof__(arr), (int)__alignof__(ptr), (int)_Alignof(A[2]));
}

static const int ca[4] = {10, 20, 30, 40};
static const int *p1 = &(ca[2]);
static const int *p2 = &(*(ca + 3));
static const int *p3 = &__extension__ ca[2];
static const int *p4 = &_Generic(0, int: ca[3]);
static const int *p5 = &__builtin_choose_expr(1, ca[1], ca[0]);
static const int *p6 = &ca[ca[0] - 9];
int (a[2])[3];
int *(b[2])[3];
int (*(c[2])[3]);
int ((d[2])[3])[4];
int ((*e))[3];
#define NAME(x) (x)
static int NAME(tab[2])[3] = {{1, 2, 3}, {4, 5, 6}};
struct msg { int n; char d[2]; };
#define DATA(p) ((p)->d)
__attribute__((noinline)) int get(struct msg *p, int i) { return DATA(p)[i]; }
static void parentheses(void)
{
  printf("%d %d %d %d %d %d\n", *p1, *p2, *p3, *p4, *p5, *p6);
  printf("%d %d\n", (int)(sizeof a / sizeof a[0]), (int)(sizeof a[0] / sizeof(int)));
  printf("%d %d\n", (int)(sizeof b / sizeof b[0]), (int)(sizeof b[0] / sizeof b[0][0]));
  printf("%d %d\n", (int)(sizeof c / sizeof c[0]), (int)(sizeof c[0] / sizeof c[0][0]));
  printf("%d %d %d\n", (int)(sizeof d / sizeof d[0]), (int)(sizeof d[0] / sizeof d[0][0]), (int)(sizeof d[0][0] / sizeof(int)));
  printf("%d %d %d\n", (int)(sizeof(e) / sizeof(void *)), (int)(sizeof(*e) / sizeof(int)), tab[1][2]);
  struct msg *p = malloc(sizeof *p + 16);
  for (int i = 0; i < 16; i++)
    p->d[i] = (char)(i + 1);
  printf("%d\n", get(p, 5));
  free(p);
}

void spin(void) { g = 1; for (;;) { g = g + 1; } }
__attribute__((noinline)) void other(void) { g = 5; }
__attribute__((noinline)) void run(int c)
{
  (c ? other : spin)();
  printf("after: %d\n", g);
}
__attribute__((noinline)) void run2(void)
{
  __typeof__(&spin) p = other;
  p();
  printf("after other %d\n", g);
  __typeof__(spin) *q = other;
  q();
  printf("r=%d g=%d\n", 3, g);
}
static void noreturn_found(void)
{
  run(1);
  run2();
}

typedef void F(int);
F die;
F work;
__attribute__((noreturn)) F die;
extern __typeof__(work) die2 __attribute__((noreturn));
void die(int x) { printf("die %d\n", x); exit(0); }
void die2(int x) { die(x); }
void work(int x) { g += x; }
__attribute__((noinline)) int run_nr(int a) { work(a); printf("after %d\n", g); return g + 1; }
static void noreturn_declared(void) { g = 0; printf("%d\n", run_nr(3)); die2(g); }

int main(void)
{
  typedef_aligned();
  parentheses();
  noreturn_found();
  noreturn_declared();
}
