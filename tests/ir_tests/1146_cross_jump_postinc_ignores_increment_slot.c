#include <stdio.h>

__attribute__((noinline)) int test_load_rm(int k, int *p) {
    int a, b;
    switch (k) {
    case 1: a = *p; p += 1; b = *p; return a + b + 100;
    case 2: a = *p; p += 2; b = *p; return a + b + 100;
    case 3: return 300;
    case 4: return 400;
    default: return -1;
    }
}

__attribute__((noinline)) int test_load_cj(int k, int *p, int *out) {
    int a = 0, b = 0;
    if (k == 1) { a = *p; p += 1; b = *p; *out = a + b; }
    else if (k == 2) { a = *p; p += 2; b = *p; *out = a + b; }
    else { *out = -1; }
    return *out + 1;
}

__attribute__((noinline)) int test_load_same(int k, int *p) {
    int a, b;
    if (k == 1) { a = *p; p += 1; b = *p; return a + b + 100; }
    else if (k == 2) { a = *p; p += 1; b = *p; return a + b + 100; }
    return -1;
}

__attribute__((noinline)) int test_store_rm(int k, int *arr) {
    int *p = arr;
    switch (k) {
    case 1: *p = 10; p += 1; *p = 20; break;
    case 2: *p = 10; p += 2; *p = 20; break;
    default: return -1;
    }
    return arr[1] * 10 + arr[2];
}

__attribute__((noinline)) int test_store_cj(int k, int *arr) {
    int *p = arr;
    if (k == 1) { *p = 10; p += 1; *p = 20; }
    else if (k == 2) { *p = 10; p += 2; *p = 20; }
    else return -1;
    return arr[1] * 10 + arr[2];
}

int main(void) {
    int arr[4] = { 1, 2, 4, 8 };
    int o1 = 0, o2 = 0;
    printf("%d %d\n", test_load_rm(1, arr), test_load_rm(2, arr));
    printf("%d %d\n", test_load_cj(1, arr, &o1), test_load_cj(2, arr, &o2));
    printf("%d %d\n", test_load_same(1, arr), test_load_same(2, arr));
    {
        int a1[3] = { 0, 0, 0 }, a2[3] = { 0, 0, 0 };
        printf("%d %d\n", test_store_rm(1, a1), test_store_rm(2, a2));
    }
    {
        int a1[3] = { 0, 0, 0 }, a2[3] = { 0, 0, 0 };
        printf("%d %d\n", test_store_cj(1, a1), test_store_cj(2, a2));
    }
    return 0;
}
