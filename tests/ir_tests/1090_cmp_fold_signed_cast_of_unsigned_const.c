#include <stdio.h>

/* CMP/SETIF fold must use the signedness stated by the SETIF condition,
 * not the unsigned flag carried by an operand that came from an unsigned
 * variable.  `(int)a < 1` with a == 0x80000000u is a signed compare:
 * -2147483648 < 1. */

__attribute__((noinline)) int lt_signed_cast(int k)
{
    unsigned a = 0x80000000u;
    return ((int)a < 1) + k;
}

__attribute__((noinline)) int gt_signed_cast(int k)
{
    unsigned a = 0x90000000u;
    return ((int)a > 0) + k;
}

__attribute__((noinline)) int lt_signed_cast_both(int k)
{
    unsigned a = 0x80000000u;
    unsigned b = 1u;
    return ((int)a < (int)b) + k;
}

__attribute__((noinline)) int ge_signed_cast(int k)
{
    unsigned a = 0x80000000u;
    return ((int)a >= 1) + k;
}

__attribute__((noinline)) int le_signed_cast(int k)
{
    unsigned a = 0x80000000u;
    return ((int)a <= 0) + k;
}

__attribute__((noinline)) int lt_unsigned_compare(int k)
{
    unsigned a = 0x80000000u;
    return (a < 1u) + k;
}

__attribute__((noinline)) int gt_unsigned_compare(int k)
{
    unsigned a = 0x90000000u;
    return (a > 0u) + k;
}

__attribute__((noinline)) int lt_signed_cast_small(int k)
{
    unsigned a = 5u;
    return ((int)a < 1) + k;
}

__attribute__((noinline)) int lt_signed_plain(int k)
{
    int a = -1;
    return (a < 1) + k;
}

__attribute__((noinline)) int lt_mixed_unsigned(int k)
{
    int a = -1;
    return (a < (unsigned)1) + k;
}

__attribute__((noinline)) int ge_unsigned_compare(int k)
{
    unsigned a = 0x80000000u;
    return (a >= 1u) + k;
}

int main(void)
{
    printf("%d\n", lt_signed_cast(1));
    printf("%d\n", gt_signed_cast(1));
    printf("%d\n", lt_signed_cast_both(1));
    printf("%d\n", ge_signed_cast(1));
    printf("%d\n", le_signed_cast(1));
    printf("%d\n", lt_unsigned_compare(1));
    printf("%d\n", gt_unsigned_compare(1));
    printf("%d\n", lt_signed_cast_small(1));
    printf("%d\n", lt_signed_plain(1));
    printf("%d\n", lt_mixed_unsigned(1));
    printf("%d\n", ge_unsigned_compare(1));
    return 0;
}
