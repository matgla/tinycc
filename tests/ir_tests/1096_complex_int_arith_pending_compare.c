#include <stdio.h>

__attribute__((noinline)) static _Complex int
mul_pending_bool(_Complex int z, int a, int b)
{
    return z * (a && b);
}

__attribute__((noinline)) static _Complex long long
div_pending_cmp(_Complex long long z, int a, int b)
{
    return z / (a < b);
}

__attribute__((noinline)) static _Complex int
mul_pending_cmp(_Complex int z, int a, int b)
{
    return z * (a < b);
}

int main(void)
{
    _Complex int zero = mul_pending_bool(2 + 3i, 0, 7);
    _Complex int one = mul_pending_bool(2 + 3i, 2, 7);
    _Complex int less = mul_pending_cmp(2 + 3i, 4, 7);
    _Complex long long quotient = div_pending_cmp(6LL + 8LLi, 4, 7);

    printf("%d %d | %d %d | %d %d | %lld %lld\n",
           __real__ zero, __imag__ zero,
           __real__ one, __imag__ one,
           __real__ less, __imag__ less,
           __real__ quotient, __imag__ quotient);
    return 0;
}
