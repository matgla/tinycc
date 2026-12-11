/* The QEMU harness copies initialized data in custom sections at boot, not
   only .data: orphan sections sit after .data in the same load segment.
   2026-12-10: boot.S copied [__data_start__, __data_end__) only, so every
   program with section(".foo") data read zeros (false o0 verdicts). */
#include <stdio.h>

int a __attribute__((section(".foo"))) = 5;
int b __attribute__((section("my_sec"))) = 7;
static long long c __attribute__((section(".myN.data"))) = 0x123456789LL;
int z __attribute__((section(".zz")));

int main(void)
{
    printf("%d %d %llx %d\n", a, b, c, z);
    a++; b += 2;
    printf("%d %d\n", a, b);
    return !(a == 6 && b == 9 && c == 0x123456789LL && z == 0);
}
