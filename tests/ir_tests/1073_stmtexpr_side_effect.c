#include <stdio.h>
int g;
__attribute__((noinline)) void bump(int x) { g += x; }
static inline int f_compound(int x) { return ({ g += x; 7; }); }
static inline int f_plain(int x) { return ({ g = x; 7; }); }
static inline int f_call(int x) { return ({ bump(x); 7; }); }
static inline int f_for(int x) { return ({ int i; for (i = 0; i < x; i++) g += i; 7; }); }
static inline int f_goto(int x) { return ({ goto l; 0; l: g = x; 7; }); }
struct S { int a; int b; };
static inline int f_complit(int x) { return (struct S){ g += x, 7 }.b; }
static inline int f_pure(int x) { return ({ int y = x + 1; y * 2; }); }
static inline int f_top(int x) { g += x; return 7; }
static inline int f_decl(int x) { int y = x + 1; return y * 2; }
__attribute__((noinline)) void run(void)
{
  printf("%d\n", f_compound(5));
  printf("%d\n", g);
  g = 0;
  printf("%d\n", f_plain(5));
  printf("%d\n", g);
  g = 0;
  printf("%d\n", f_call(5));
  printf("%d\n", g);
  g = 0;
  printf("%d\n", f_for(4));
  printf("%d\n", g);
  g = 0;
  printf("%d\n", f_goto(5));
  printf("%d\n", g);
  g = 0;
  printf("%d\n", f_complit(5));
  printf("%d\n", g);
  printf("%d\n", f_pure(5));
  printf("%d\n", f_top(3));
  printf("%d\n", g);
  printf("%d\n", f_decl(5));
}
int main(void) { run(); return 0; }
