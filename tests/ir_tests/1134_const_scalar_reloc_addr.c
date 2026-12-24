#include <stdio.h>
#include <stdint.h>
int x = 7;
int y = 42;
static const uintptr_t ax = (uintptr_t)&x;
static const uintptr_t ay = (uintptr_t)&y;
static const int plain = 123;
static const unsigned int uplain = 456;
static const float fplain = 2.5f;
static const long long llplain = 9876543210LL;
int main(void)
{
    printf("%d\n", ax == (uintptr_t)&x);
    printf("%d\n", *(int *)ax);
    printf("%d\n", ay == (uintptr_t)&y);
    printf("%d\n", *(int *)ay);
    printf("%d\n", plain);
    printf("%d\n", uplain);
    printf("%f\n", fplain);
    printf("%lld\n", llplain);
    return 0;
}
