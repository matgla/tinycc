#include <stdio.h>
#include <stddef.h>
#include <stdint.h>

/* Report reproducer (docs/bugs/alignas-last-specifier-wins-not-strictest.md):
   C11 6.7.5p6 - the strictest of several _Alignas applies, _Alignas(0) has no
   effect. gcc/clang: "16 16"; the unfixed compiler prints "4 1". */
struct S { char c; _Alignas(16) _Alignas(4) char d; };
struct T { char c; _Alignas(16) _Alignas(0) char d; };

/* Neighbouring cases the fix must keep */
struct U { char c; _Alignas(4) _Alignas(16) char d; };      /* stricter last */
struct V { char c; _Alignas(4) _Alignas(16) _Alignas(8) char d; }; /* strictest anywhere */
struct W { char c; _Alignas(0) char d; };                   /* 0 alone: no effect */
_Alignas(16) _Alignas(4) char g[4];                         /* global placement */

int main(void) {
    printf("%d %d\n", (int)offsetof(struct S, d), (int)offsetof(struct T, d));
    printf("%d %d\n", (int)offsetof(struct U, d), (int)offsetof(struct V, d));
    printf("%d\n", (int)offsetof(struct W, d));
    printf("%d\n", (int)((((uintptr_t)g & 15u) == 0)));
    return 0;
}