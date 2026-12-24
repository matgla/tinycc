#include <stdio.h>

/* docs/bugs/string-calls-redirects-user-posix-named-functions.md:
 * a program's own function with a POSIX/BSD string name must keep its
 * name at every -O level, whatever its declared prototype. */

/* later.c shape: bcopy declared, called, then defined after the caller */
int bcopy(int a, int b);
__attribute__((noinline)) int run_bcopy(int a, int b) { return bcopy(a, b); }
__attribute__((noinline)) int bcopy(int a, int b) { return a * 100 + b; }

/* arity.c shape: stpncpy with a single int parameter */
__attribute__((noinline)) int stpncpy(int a) { return a + 7; }
__attribute__((noinline)) int run_stpncpy(void) { return stpncpy(30); }

/* idx.c shape: index defined before the caller (frontend redirect at every -O) */
__attribute__((noinline)) int index(int a, int b) { return a * 10 + b; }
__attribute__((noinline)) int run_index(int a, int b) { return index(a, b); }

/* stp.c shape: stpcpy declared, called, defined after the caller */
__attribute__((noinline)) int stpcpy(int a, int b);
__attribute__((noinline)) int run_stpcpy(void) { return stpcpy(30, 4); }
__attribute__((noinline)) int stpcpy(int a, int b) { return a - b; }

/* neighbours that must keep working: a correctly declared library call and
 * an implicitly declared strlen still give the library's value */
size_t strlen(const char *s);
__attribute__((noinline)) int run_strlen(const char *s) { return (int)strlen(s); }
__attribute__((noinline)) int run_implicit_strlen(void) { return (int)strlen("hello"); }

int main(void) {
  printf("%d\n", run_bcopy(3, 4));
  printf("%d\n", run_stpncpy());
  printf("%d\n", run_index(3, 4));
  printf("%d\n", run_stpcpy());
  printf("%d\n", run_strlen("abc"));
  printf("%d\n", run_implicit_strlen());
  return 0;
}