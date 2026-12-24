#include <stdio.h>
/* docs/bugs/const-string-fold-redirects-user-posix-named-functions.md:
 * the program's own strchr with a non-library prototype, called with
 * constant strings; ssa:const_string_fold still folds it to the
 * library's result (-O1 up; -O0 runs the program's function). */
__attribute__((noinline)) size_t strchr(const char *s, int c) { return s[1]; }
int main(void) { printf("%d\n", (int)strchr("abc", 98)); return 0; }