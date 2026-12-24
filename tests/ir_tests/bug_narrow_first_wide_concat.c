/* docs/bugs: narrow-first-wide-concat-rejected */
#include <stdio.h>
#include <stddef.h>
typedef __CHAR16_TYPE__ c16;
typedef __CHAR32_TYPE__ c32;
static wchar_t gw[] = "gh" L"i";
__attribute__((noinline)) static void f(const wchar_t *p, int n) { for (int i = 0; i < n; i++) printf("%d ", (int)p[i]); printf("\n"); }
int main(void) {
  wchar_t w[] = "a" L"b";
  wchar_t w2[8] = "cd" "e" L"f";
  c16 u[] = "x" u"y";
  c32 v[] = "p" "q" U"r";
  const wchar_t *p = "s" L"t" "u";
  char n[] = "no" "rmal";
  printf("%d %d %d\n", (int)(sizeof w / sizeof w[0]), (int)w[0], (int)w[1]);
  f(w2, 5); f(gw, 4);
  f("a" L"b", 3);
  f(p, 4);
  printf("%d %d %d %d %d\n", (int)sizeof("a" L"b"), (int)(sizeof u / 2), u[0] + u[1], (int)(sizeof v / 4), (int)(v[0] + v[2]));
  printf("%s %d\n", n, (int)sizeof("ab" "cd"));
  return 0; }
