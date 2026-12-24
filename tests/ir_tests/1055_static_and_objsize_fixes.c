#ifdef __TINYC__
#pragma comment(option, "-fsigned-char")
#endif

#include <limits.h>
#include <stdio.h>
#include <string.h>

/* 1. pragma-signed-char-stale-char-unsigned */
__attribute__((noinline)) static int check_pragma_schar(int x) {
  char c = x;
  return (c < 0) == (CHAR_MIN < 0);
}

/* 2. static-fprintf-chk-rewritten-as-fwrite-by-name */
static int fchk_calls;
static int __fprintf_chk(FILE *f, int flag, const char *fmt, ...) {
  (void)f;
  (void)flag;
  (void)fmt;
  fchk_calls++;
  return 2;
}
__attribute__((noinline)) static int run_fchk(void) {
  __fprintf_chk(stdout, 1, "AB");
  return fchk_calls;
}

/* 3. static-init-compound-literal-into-bitfield-copies-whole-bytes */
struct SBF { unsigned a : 3; unsigned b : 5; unsigned c : 8; };
static struct SBF sbf = { (int){2}, (int){3}, (int){4} };
static struct { char c; int v : 9; int w : 7; } sbf2 = { 'a', (int){100}, 5 };

/* 4. static-init-override-keeps-earlier-bytes */
struct SOver { int a, b, c; };
struct TOver { char s[8]; };
static struct SOver g_over[1] = { [0] = {1, 2, 3}, [0] = {4} };
static struct TOver t_over = { .s = "abcdef", .s = "x" };

/* 5. static-init-pointer-negative-offset-not-constant */
static int arr_neg[8] = {10, 11, 12, 13, 14, 15, 16, 17};
static int *p_neg1 = &arr_neg[3] + -1;
static int *p_neg2 = -2 + &arr_neg[6];
static int *p_neg3 = &arr_neg[5] - -1;

/* 6. static-inline-ctor-dtor-never-registered */
static int ctor_g = 5;
static inline __attribute__((constructor)) void si_ctor(void) { ctor_g += 10; }
static inline __attribute__((destructor)) void si_dtor(void) { ctor_g += 1; }

/* 7. objsize-vreg-facts-survive-ir-free */
static int obj_chk_hits;
void *__memcpy_chk(void *d, const void *s, size_t n, size_t os) {
  if (n > os) { obj_chk_hits++; return d; }
  unsigned char *p = d; const unsigned char *q = s;
  for (size_t i = 0; i < n; i++) p[i] = q[i];
  return d;
}
struct ObjS { char a[8]; char rest[56]; };
static struct ObjS obj_g;
static char obj_src[64] = "abcdefghijklmnopqrstuvwxyz0123456789";
static __attribute__((noinline)) int obj_pick(int c) { return c ? 2 : 3; }
static __attribute__((noinline)) void obj_copy(int n) {
  __builtin___memcpy_chk(obj_g.a, obj_src, (size_t)(n + 1), __builtin_object_size(obj_g.a, 1));
}

int main(void) {
  printf("schar=%d\n", check_pragma_schar(-1));
  printf("fchk=%d\n", run_fchk());
  printf("bf=%u %u %u %d %d %d\n", sbf.a, sbf.b, sbf.c, sbf2.c, sbf2.v, sbf2.w);
  printf("over=%d %d %d %d %d %d\n", g_over[0].a, g_over[0].b, g_over[0].c, t_over.s[0], t_over.s[1], t_over.s[2]);
  printf("pneg=%d %d %d\n", *p_neg1, *p_neg2, *p_neg3);
  printf("ctor=%d\n", ctor_g);
  int pval = obj_pick(1);
  obj_copy(20);
  printf("obj=%d %d %d\n", pval, obj_chk_hits, (int)obj_g.a[0]);
  return 0;
}
