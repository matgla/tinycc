#include <stdio.h>
#include <string.h>

/* 1. pp-assertion-treated-as-macro */
#define __foo__ 1
#define arm 1
static int check_assert(int x) {
  int a = 0, b = 0;
#if #cpu(foo)
  a = 1;
#endif
#if #cpu(arm) || #cpu(x86_64) || #cpu(i386) || #cpu(aarch64)
  b = 1;
#endif
  return a * 10 + b + x * 0;
}

/* 2. pp-digit-separator-rejected */
static int check_sep(void) {
  int i = 1'000'000;
  int h = 0xff'ff;
  int b = 0b1010'0101;
  double f = 1'2.5'0e+0'1;
  return (i == 1000000) + (h == 65535) + (b == 0xa5) + (f == 125.0);
}

/* 3. pp-elifdef-elifndef-ignored */
#define ELIF_B 1
static int check_elifdef(void) {
  int r1 = 0, r2 = 0, r3 = 0;
#ifdef ELIF_A
  r1 = 1;
#elifdef ELIF_B
  r1 = 2;
#else
  r1 = 3;
#endif
#if 0
  r2 = 4;
#elifndef ELIF_A
  r2 = 5;
#endif
#ifdef ELIF_B
  r3 = 6;
#elifdef ELIF_A
  r3 = 7;
#elifndef ELIF_A
  r3 = 8;
#else
  r3 = 9;
#endif
  return r1 * 100 + r2 * 10 + r3;
}

/* 4. pp-hex-octal-constant-over-int-max-unsigned */
static int check_if_unsigned(void) {
  int r = 0;
#if -1 < 0x80000000
  r += 1;
#endif
#if -1 < 037777777777
  r += 2;
#endif
#if 0xffffffff - 0x100000000 < 0
  r += 4;
#endif
#if 0xffffffffffffffffU < 0
  r += 8;
#endif
  return r;
}

/* 5. pp-skipped-error-line-comment-not-lexed */
static int check_skip_err_comment(void) {
  int r = 1;
#if 0
#error no /*
#else
  r = 2;
#endif
#if 0
*/
#endif
  return r;
}

/* 6. pp-line-filename-directory-prepended & 7. pp-line-macro-filename-off-by-one */
#define LINE_F "s.c"
static void check_line_dir(void) {
#line 10 "gen.y"
  printf("lf=%s:%d\n", __FILE__, __LINE__);
#line 300 LINE_F
  int l1 = __LINE__;
  int l2 = __LINE__;
  printf("lm=%s:%d:%d\n", __FILE__, l1, l2);
}

int main(void) {
  printf("assert=%d\n", check_assert(5));
  printf("sep=%d\n", check_sep());
  printf("elif=%d\n", check_elifdef());
  printf("uns=%d\n", check_if_unsigned());
  printf("skip=%d\n", check_skip_err_comment());
  check_line_dir();
  return 0;
}
