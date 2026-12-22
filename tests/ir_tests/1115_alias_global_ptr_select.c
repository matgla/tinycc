#include <stdio.h>

unsigned int tgt[8];
extern unsigned int ali[8] __attribute__((alias("tgt")));

__attribute__((noinline))
static unsigned int side(unsigned int x)
{
    return (x * 13u) ^ 0x7cu;
}

__attribute__((noinline))
unsigned int f(unsigned int c, unsigned int n)
{
    unsigned int v0 = n + 1u, v1 = n + 2u, v2 = n + 3u, v3 = n + 4u;
    unsigned int v4 = n + 5u, v5 = n + 6u, v6 = n + 7u, v7 = n + 8u;
    unsigned int v8 = n + 9u, v9 = n + 10u, v10 = n + 11u, v11 = n + 12u;
    unsigned int *volatile p = c ? ali : tgt;
    unsigned int s = 0u;
    for (unsigned int i = 0u; i < n; i++) {
        unsigned int k = i & 3u;
        s += p[k] + tgt[k] + ali[k] + side(v0 + v1 + v2);
    }
    *p = s + v3;
    return s + tgt[0] + ali[0] + v11;
}

__attribute__((noinline))
static unsigned int select_variant(unsigned int c)
{
    unsigned int *volatile p = c ? tgt : ali;
    unsigned int s = p[1] + tgt[2] + ali[3];
    *p = s + 7u;
    return s + p[0] + ali[4];
}

int main(void)
{
    for (unsigned int k = 0u; k < 8u; k++) { tgt[k] = 10u + k; }
    unsigned int r1 = f(1u, 3u), x1 = tgt[0], y1 = ali[0];
    for (unsigned int k = 0u; k < 8u; k++) { tgt[k] = 10u + k; }
    unsigned int r2 = f(0u, 3u), x2 = tgt[0], y2 = ali[0];
    printf("%u %u %u %u %u %u\n", r1, r2, x1, y1, x2, y2);

    for (unsigned int k = 0u; k < 8u; k++) { tgt[k] = 10u + k; }
    unsigned int z1 = f(1u, 0u), z2 = f(0u, 0u);
    unsigned int v1 = select_variant(1u), v2 = select_variant(0u);
    printf("%u %u %u %u %u %u\n", z1, z2, v1, v2, tgt[0], ali[0]);
    return 0;
}
