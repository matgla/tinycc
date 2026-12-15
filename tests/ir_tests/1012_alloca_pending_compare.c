/* docs/bugs/alloca-pending-compare-not-materialized.md:
 * __builtin_alloca(a < b) / (a && b) must pass the materialized 0/1 as the
 * byte count, not the raw comparison operand left pending on vtop.
 * Also: at file scope (tcc_state->ir == NULL) __builtin_alloca must still
 * have type void * (the report's _Generic selector test). */
#include <stdio.h>

/* file-scope unevaluated context: __builtin_alloca must still have type
 * void * so the _Generic selector takes the void * branch (1, not 0).
 * The report shows this as a _Static_assert; a constant initializer keeps
 * the unfixed compiler's failure observable as a wrong value (a failed
 * _Static_assert would be a compile error, not a test failure). */
int alloca_generic_sel = _Generic(__builtin_alloca(1), void *: 1, default: 0);

__attribute__((noinline)) int f(int a, int b) {
    volatile char *p = __builtin_alloca(a < b);
    p[0] = 42;
    return p[0];
}
__attribute__((noinline)) int g(int a, int b) {
    volatile char *p = __builtin_alloca(a && b);
    p[0] = 7;
    return p[0];
}
/* neighbouring case: a plain dynamic size must keep working */
__attribute__((noinline)) int h(int n) {
    volatile char *p = __builtin_alloca(n);
    p[0] = 9;
    return p[0] + n;
}

int main(void) {
    printf("%d %d\n", f(100000000, 200000000), g(1, 100000000));
    printf("%d %d\n", alloca_generic_sel, h(3));
    return 0;
}