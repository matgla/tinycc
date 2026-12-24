/*
 *  TCC IR tests - -ffortify leaves a sprintf with another asm label alone
 *
 *  Pass: front end (chk_implicit_call).  The implicit sprintf / vsprintf
 *  fortification looked at the C name only; `sprintf(...) __asm__("mys")`
 *  names the program's own function mys, yet the call became the checked
 *  C library sprintf.
 */
#pragma comment(option, "-ffortify")

#include <stdio.h>

int mys(char *d, const char *f, ...)
{
  d[0] = 'q';
  d[1] = 0;
  return 1;
}

int sprintf(char *, const char *, ...) __asm__("mys");

__attribute__((noinline)) int f(int x)
{
  char b[2];
  int n = sprintf(b, "%d", x);
  return n + b[0];
}

int main(void)
{
  printf("%d\n", f(1));
  printf("%d\n", f(123456));
  return 0;
}
