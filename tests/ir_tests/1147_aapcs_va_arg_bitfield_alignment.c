/* AAPCS va_arg must give a demoted long long bitfield its declared alignment. */
#include <stdio.h>
#include <stdarg.h>

struct S { long long x : 3; };
int got[5];

__attribute__((noinline)) void v(int n, ...)
{
  va_list ap;
  va_start(ap, n);
  int first = va_arg(ap, int);
  int second = va_arg(ap, int);
  struct S s = va_arg(ap, struct S);
  int k = va_arg(ap, int);
  got[0] = n;
  got[1] = first;
  got[2] = second;
  got[3] = s.x;
  got[4] = k;
  va_end(ap);
}

#ifdef __x86_64__
void call_v(void)
{
  struct S s = {1};
  v(1, 9, 10, s, 77);
}
#else
void call_v(void);
__asm__(".syntax unified\n.thumb\n.global call_v\n.thumb_func\n"
        "call_v:\npush {lr}\nsub sp, sp, #12\n"
        "movs r0, #1\nmovs r1, #9\nmovs r2, #10\n"
        "movs r3, #1\nstr r3, [sp]\n"
        "movs r3, #0\nstr r3, [sp, #4]\n"
        "movs r3, #77\nstr r3, [sp, #8]\n"
        "bl v\nadd sp, sp, #12\npop {pc}\n");
#endif

int main(void)
{
  call_v();
  printf("%d %d %d %d %d\n", got[0], got[1], got[2], got[3], got[4]);
  return 0;
}
