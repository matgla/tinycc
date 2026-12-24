#include <stdio.h>

typedef int T;
typedef unsigned int UT;
typedef int __attribute__((mode(QI))) qi_t;
typedef unsigned int __attribute__((mode(QI))) uqi_t;

int __attribute__((mode(QI))) g_qi = -1;

__attribute__((noinline)) int f_spec_int(int v) { int __attribute__((mode(QI))) q = v; return q; }
__attribute__((noinline)) int f_spec_int_before(int v) { __attribute__((mode(QI))) int q = v; return q; }
__attribute__((noinline)) int f_post_int(int v) { int q __attribute__((mode(QI))) = v; return q; }
__attribute__((noinline)) int f_spec_uint(int v) { unsigned int __attribute__((mode(QI))) q = v; return q; }
__attribute__((noinline)) int f_post_uint(int v) { unsigned int q __attribute__((mode(QI))) = v; return q; }
__attribute__((noinline)) int f_spec_signed(int v) { signed int __attribute__((mode(QI))) q = v; return q; }
__attribute__((noinline)) int f_spec_long(int v) { long __attribute__((mode(QI))) q = v; return q; }
__attribute__((noinline)) int f_spec_short(int v) { short __attribute__((mode(QI))) q = v; return q; }
__attribute__((noinline)) int f_typedef_int(int v) { __attribute__((mode(QI))) T q = v; return q; }
__attribute__((noinline)) int f_typedef_int_after(int v) { T __attribute__((mode(QI))) q = v; return q; }
__attribute__((noinline)) int f_typedef_uint(int v) { __attribute__((mode(QI))) UT q = v; return q; }
__attribute__((noinline)) int f_char_spec(int v) { char __attribute__((mode(QI))) q = v; return q; }
__attribute__((noinline)) int f_char_post(int v) { char q __attribute__((mode(QI))) = v; return q; }
__attribute__((noinline)) int f_char_before(int v) { __attribute__((mode(QI))) char q = v; return q; }
__attribute__((noinline)) int f_signed_char(int v) { signed char __attribute__((mode(QI))) q = v; return q; }
__attribute__((noinline)) int f_unsigned_char(int v) { unsigned char __attribute__((mode(QI))) q = v; return q; }
__attribute__((noinline)) int f_param(int __attribute__((mode(QI))) q) { return q; }
__attribute__((noinline)) int f_param_post(int q __attribute__((mode(QI))) ) { return q; }
struct S { int __attribute__((mode(QI))) a; unsigned int __attribute__((mode(QI))) b;
           char __attribute__((mode(QI))) c; int d __attribute__((mode(QI))); };
__attribute__((noinline)) int f_struct(int v) {
    struct S s; s.a = v; s.b = v; s.c = v; s.d = v;
    return s.a * 1000000 + s.b * 10000 + s.c * 100 + s.d;
}

int main(void) {
    printf("g_qi %d\n", (int)g_qi);
    printf("spec_int %d\n", f_spec_int(-1));
    printf("spec_int_before %d\n", f_spec_int_before(-1));
    printf("post_int %d\n", f_post_int(-1));
    printf("spec_uint %d\n", f_spec_uint(-1));
    printf("post_uint %d\n", f_post_uint(-1));
    printf("spec_signed %d\n", f_spec_signed(-1));
    printf("spec_long %d\n", f_spec_long(-1));
    printf("spec_short %d\n", f_spec_short(-1));
    printf("typedef_int %d\n", f_typedef_int(-1));
    printf("typedef_int_after %d\n", f_typedef_int_after(-1));
    printf("typedef_uint %d\n", f_typedef_uint(-1));
    { qi_t q = -1; uqi_t u = -1; printf("typedef_def %d %d\n", (int)q, (int)u); }
    printf("char_spec %d\n", f_char_spec(-1));
    printf("char_post %d\n", f_char_post(-1));
    printf("char_before %d\n", f_char_before(-1));
    printf("signed_char %d\n", f_signed_char(-1));
    printf("unsigned_char %d\n", f_unsigned_char(-1));
    printf("param %d\n", f_param(-1));
    printf("param_post %d\n", f_param_post(-1));
    printf("struct %d\n", f_struct(-1));
    return 0;
}
