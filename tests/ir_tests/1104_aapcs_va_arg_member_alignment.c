/* AAPCS va_arg must use the same nested-member alignment as calls. */
#include <stdio.h>
#include <stdarg.h>

typedef struct { int a; } __attribute__((aligned(8))) A;
struct S { A a; };

__attribute__((noinline)) void v(int n, ...)
{
  va_list ap;
  va_start(ap, n);
  int first = va_arg(ap, int);
  int second = va_arg(ap, int);
  struct S s = va_arg(ap, struct S);
  int k = va_arg(ap, int);
  printf("%d %d %d %d %d\n", n, first, second, s.a.a, k);
  va_end(ap);
}

#ifdef __x86_64__
void call_v(void)
{
  struct S s = {{5}};
  v(1, 9, 10, s, 77);
}
#else
void call_v(void);
__asm__(".syntax unified\n.thumb\n.global call_v\n.thumb_func\n"
        "call_v:\npush {lr}\nsub sp, sp, #12\n"
        "movs r0, #1\nmovs r1, #9\nmovs r2, #10\n"
        "movs r3, #5\nstr r3, [sp]\n"
        "movs r3, #0\nstr r3, [sp, #4]\n"
        "movs r3, #77\nstr r3, [sp, #8]\n"
        "bl v\nadd sp, sp, #12\npop {pc}\n");
#endif

int main(void)
{
  call_v();
  return 0;
}
