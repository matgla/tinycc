#include <stdio.h>

struct BF {
    unsigned int a : 8;
    unsigned int b : 8;
    unsigned int c : 16;
    int *p;
};

struct BF G = {1, 2, 3, 0};
int arr[4] = {10, 20, 30, 40};
int other[4] = {100, 200, 300, 400};
int sink;

__attribute__((noinline))
int peek(struct BF *p) {
    return p->p != 0;
}

__attribute__((noinline))
void bump(void) {
    sink++;
}

/* The report's original reproducer. */
__attribute__((noinline))
int test_csf_ptr_store_idx(int k) {
    G.a = 1; G.b = 2; G.c = 3; G.p = arr;
    struct BF x = G;
    G.a += (unsigned)k;
    G.p = other;
    x.p[2] = 777;
    if (x.p != G.p)
        return arr[2];
    return -1;
}

__attribute__((noinline))
int test_csf_self_and(int k) {
    G.a = 0x12; G.b = 0x34; G.c = 0x5678;
    struct BF x = G;
    G.a = (unsigned char)k;
    unsigned int v = x.a;
    v = v & 0xffu;
    if (v != G.a)
        return (int)v;
    return -1;
}

/* Keep the copied object address-visible so earlier slot forwarding cannot
 * hide the copy-source decision.  This is the failing neighbouring shape. */
__attribute__((noinline))
int test_csf_ptr_store_idx_escape(int k) {
    G.a = 1; G.b = 2; G.c = 3; G.p = arr;
    struct BF x = G;
    int kept = peek(&x);
    G.a += (unsigned)k;
    G.p = other;
    x.p[2] = 777;
    if (x.p != G.p)
        return arr[2] + kept - 1;
    return -1;
}

/* Neighbouring self-modifying-read shape, with the same address escape. */
__attribute__((noinline))
int test_csf_self_and_escape(int k) {
    G.a = 0x12; G.b = 0x34; G.c = 0x5678; G.p = arr;
    bump();
    struct BF x = G;
    int kept = peek(&x);
    G.a = (unsigned char)k;
    unsigned int v = x.a;
    v = v & 0xffu;
    if (v != G.a)
        return (int)v + kept - 1;
    return -1;
}

int main(void) {
    printf("%d %d\n", test_csf_ptr_store_idx(5), test_csf_self_and(99));
    arr[2] = 30;
    other[2] = 300;
    printf("%d\n", test_csf_ptr_store_idx_escape(5));
    printf("%d\n", test_csf_self_and_escape(99));
    return 0;
}
