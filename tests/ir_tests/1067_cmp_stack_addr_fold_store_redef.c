/* docs/bugs/cmp-stack-addr-fold-ignores-store-redefinition.md
 *
 * A STORE that redefines a local pointer (`V <-- x [STORE]`, the inlined
 * pointer shape) must count as a definition of it, so `p == x` is not folded
 * from the earlier `p = x`. */
#include <stdio.h>

/* Redefinition through a double pointer: p becomes q, so p != x -> 20 */
__attribute__((noinline)) int g_redef(int *q)
{
    int x[2] = {0, 0};
    int *p = x;
    int **pp = &p;
    *pp = q;
    if (p == x)
        return 10 + x[0];
    return 20;
}

/* No redefinition: the fold must still fire, p == x -> 1 */
__attribute__((noinline)) int g_no_redef(void)
{
    int x[2] = {0, 0};
    int *p = x;
    if (p == x)
        return 1;
    return 2;
}

/* A write through p to the memory it names leaves p itself alone -> 3 */
__attribute__((noinline)) int g_write_through(int *q)
{
    int x[2] = {0, 0};
    int *p = x;
    p[0] = q ? 5 : 6;
    if (p == x)
        return 3;
    return 4;
}

/* Redefinition by direct assignment after the init (the shape the pass
 * already handled) -> 20 */
__attribute__((noinline)) int g_reassign(int *q)
{
    int x[2] = {0, 0};
    int *p = x;
    p = q;
    if (p == x)
        return 10 + x[0];
    return 20;
}

int main(void)
{
    int y[2] = {0, 0};
    printf("%d\n", g_redef(y));
    printf("%d\n", g_no_redef());
    printf("%d\n", g_write_through(y));
    printf("%d\n", g_reassign(y));
    return 0;
}
