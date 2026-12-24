/* docs/bugs/asm-input-memory-source-rejects-spilled-pointer.md:
 * an "m"(*q) operand whose address temp is replaced by another vreg that
 * register allocation spills must still read the object, not a dead saved
 * SValue read through an uninitialized register. */
/* expect: 123 456 */
#include <stdio.h>

struct pair { int a, b; };

#if defined(__arm__)
#define RD(r, m) __asm__ volatile("ldr %0, %1" : "=r"(r) : "m"(m))
#else
#define RD(r, m) __asm__ volatile("movl %1, %0" : "=r"(r) : "m"(m))
#endif

__attribute__((noinline)) int sink(int x) { return x + 1; }

__attribute__((noinline)) int test_spilled(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j) {
    struct pair s = { a, b };
    int *p = &s.b;
    int *q = p;
    int v1 = sink(c);
    int v2 = sink(d);
    int v3 = sink(e);
    int v4 = sink(f);
    int v5 = sink(g);
    int v6 = sink(h);
    int v7 = sink(i);
    int v8 = sink(j);
    int out;
    RD(out, *q);
    return out + v1 + v2 + v3 + v4 + v5 + v6 + v7 + v8 - (c+d+e+f+g+h+i+j+8) + (*p - b);
}

/* neighbour: the same shape with the pointer kept in a register (fewer live
 * values), which already worked and must stay right */
__attribute__((noinline)) int test_unspilled(int a, int b) {
    struct pair s = { a, b };
    int *q = &s.b;
    int out;
    RD(out, *q);
    return out;
}

int main(void) {
    printf("%d %d\n", test_spilled(100, 123, 1,2,3,4,5,6,7,8), test_spilled(200, 456, 1,2,3,4,5,6,7,8));
    printf("%d\n", test_unspilled(100, 789));
    return 0;
}