#include <stdio.h>
#include <string.h>

/* 1. c23-attribute-after-array-function-declarator-rejected */
int arr3[3] [[vendor::x]];
int arr4[2][3] [[vendor::x]];
int add1(int) [[vendor::x]];
int add1(int x) { return x + 1; }
int (*fp_c23)(int) [[vendor::x]] = add1;

/* 2. chk-builtin-variadic-args-no-default-promotion */
struct B_chk {
  int a : 5;
  unsigned b : 3;
};

static __attribute__((noinline)) void check_chk_va(float x, int y) {
  char buf[64];
  struct B_chk s = {y, (unsigned)y};
  __builtin___sprintf_chk(buf, 0, sizeof(buf), "%.2f %d", x, y);
  printf("va1=%s\n", buf);
  __builtin___snprintf_chk(buf, sizeof(buf), 0, sizeof(buf), "%d %d", s.a, s.b);
  printf("va2=%s\n", buf);
}

/* 3. chk-call-saved-arg-temp-slot-reused */
typedef int v4_chk __attribute__((vector_size(16)));

static __attribute__((noinline)) void check_chk_temp_reuse(v4_chk a, v4_chk c,
                                                          _Complex double z1,
                                                          _Complex double z2) {
  char buf[64];
  __builtin___sprintf_chk(buf, 0, (__SIZE_TYPE__)-1, "%d %d", (a + a)[0], (c + c)[0]);
  printf("vec=%s\n", buf);
  __builtin___sprintf_chk(buf, 0, (__SIZE_TYPE__)-1, "%.1f %.1f",
                          __real__(z1 * z1), __real__(z2 * z2));
  printf("cplx=%.1s %.1s %s\n", buf, buf + 4, buf);
}

/* 4. chk-mem-builtin-result-type-char-pointer */
static __attribute__((noinline)) void check_chk_ret_types(unsigned n) {
  char b[16];
  char src[16] = "abc";
  int t_memset = _Generic(__builtin___memset_chk(b, 0, n, sizeof(b)),
                          void *: 1, char *: 2, default: 3);
  int t_memcpy = _Generic(__builtin___memcpy_chk(b, src, n, sizeof(b)),
                          void *: 1, char *: 2, default: 3);
  int t_memmove = _Generic(__builtin___memmove_chk(b, src, n, sizeof(b)),
                           void *: 1, char *: 2, default: 3);
  int t_strcpy = _Generic(__builtin___strcpy_chk(b, src, sizeof(b)),
                          void *: 1, char *: 2, default: 3);
  printf("ret=%d %d %d %d\n", t_memset, t_memcpy, t_memmove, t_strcpy);
}

/* 5. chk-size-minus-one-aborts */
static __attribute__((noinline)) int check_chk_strcpy(char *d, const char *s,
                                                      unsigned long sz) {
  __builtin___strcpy_chk(d, s, sz);
  return (int)strlen(d);
}

static __attribute__((noinline)) int check_chk_strncat(char *d, const char *s,
                                                       unsigned long n,
                                                       unsigned long sz) {
  __builtin___strncat_chk(d, s, n, sz);
  return (int)strlen(d);
}

static __attribute__((noinline)) int check_chk_strncpy(char *d, const char *s,
                                                       unsigned long n,
                                                       unsigned long sz) {
  __builtin___strncpy_chk(d, s, n, sz);
  d[n] = '\0';
  return (int)strlen(d);
}

int main(void) {
  v4_chk a = {1, 2, 3, 4};
  v4_chk c = {10, 20, 30, 40};
  _Complex double z1 = __builtin_complex(2.0, 0.0);
  _Complex double z2 = __builtin_complex(3.0, 0.0);
  char buf[16] = "x";

  printf("c23=%d %d %d\n", (int)sizeof(arr3), (int)sizeof(arr4), fp_c23(2));
  check_chk_va(1.5f, 31);
  check_chk_temp_reuse(a, c, z1, z2);
  check_chk_ret_types(4);
  printf("m1=%d %d %d %d\n",
         check_chk_strcpy(buf, "hello", 16),
         check_chk_strncat(buf, "ab", 2, 16),
         check_chk_strcpy(buf, "world", (unsigned long)-1),
         check_chk_strncat(buf, "!", 1, (unsigned long)-1));
  printf("m1n=%d\n", check_chk_strncpy(buf, "xyz", 3, (unsigned long)-1));
  return 0;
}
