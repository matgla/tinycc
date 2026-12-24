/* docs/bugs: string-calls-ignores-asm-label (the front end's redirect) */
#include <stdio.h>
extern int strcmp(const char *, const char *) __asm__("my_cmp");
__attribute__((noinline)) int my_cmp(const char *a, const char *b) { return a[0] + b[0]; }
__attribute__((noinline)) int run(const char *a, const char *b) { return strcmp(a, b); }
int main(int c, char **v) { printf("%d\n", run("a", "b")); return 0; }
