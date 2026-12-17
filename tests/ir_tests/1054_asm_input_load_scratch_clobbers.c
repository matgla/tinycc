/* docs/bugs/asm-input-load-scratch-clobbers-earlier-input.md:
 * tcc_gen_mach_load_to_reg materializes a MACH_OP_SYMBOL deref, a
 * MACH_OP_CHAIN_REL base or a large stack offset through an unsaved scratch
 * register that excludes only the destination, clobbering another inline-asm
 * "r" input register that asm_gen_code's loads[] loop has already loaded or
 * is still waiting to read.  Expected: 306 885 507 125 160 1105 */
#include <stdio.h>

int g1 = 100, g2 = 200, g3 = 300, g4 = 400;
struct S { int pad[3]; int x; };
struct S gs = { {1, 2, 3}, 555 };
struct Big { int pad[1100]; int x; };
struct Big gb = { {0}, 777 };

/* Report repro 1: MACH_OP_SYMBOL (needs_deref) — &g1/&g2/&gs.x/&gb.x are
 * materialized through a scratch that collides with an earlier input. */
__attribute__((noinline))
int test_sym_clobber_1(int a, int b, int c)
{
    int r;
#ifdef __arm__
    __asm__ volatile(
        "adds %0, %1, %2\n\t"
        "adds %0, %0, %3\n\t"
        "adds %0, %0, %4\n\t"
        "adds %0, %0, %5"
        : "=&r"(r)
        : "r"(a), "r"(b), "r"(c), "r"(g1), "r"(g2)
        : "cc"
    );
#else
    r = a + b + c + g1 + g2;
#endif
    return r;
}

__attribute__((noinline))
int test_sym_clobber_2(int a, int b)
{
    int r;
#ifdef __arm__
    __asm__ volatile(
        "adds %0, %1, %2\n\t"
        "adds %0, %0, %3\n\t"
        "adds %0, %0, %4"
        : "=&r"(r)
        : "r"(a), "r"(b), "r"(gs.x), "r"(g3)
        : "cc"
    );
#else
    r = a + b + gs.x + g3;
#endif
    return r;
}

__attribute__((noinline))
int test_sym_addr_and_val(int a)
{
    int *p;
    int v;
#ifdef __arm__
    __asm__ volatile(
        "mov %0, %2\n\t"
        "adds %1, %3, %4"
        : "=&r"(p), "=&r"(v)
        : "r"(&g4), "r"(a), "r"(g1)
        : "cc"
    );
#else
    p = &g4;
    v = a + g1;
#endif
    return *p + v;
}

/* Report repro 2: MACH_OP_CHAIN_REL (chain_depth > 1) — resolve_chain_base
 * picks a scratch that holds another input. */
__attribute__((noinline))
int outer(int x)
{
    int a = x + 10;
    __attribute__((noinline)) int mid(int y)
    {
        int b = y + 20;
        __attribute__((noinline)) int inner(int p, int q, int r)
        {
            int res;
#ifdef __arm__
            __asm__ volatile(
                "add %0, %1, %2\n\t"
                "add %0, %0, %3\n\t"
                "add %0, %0, %4\n\t"
                "add %0, %0, %5"
                : "=&r"(res)
                : "r"(p), "r"(q), "r"(r), "r"(a), "r"(b)
            );
#else
            res = p + q + r + a + b;
#endif
            return res;
        }
        return inner(1, 2, 3);
    }
    return mid(80);
}

/* Report repro 3: MACH_OP_PARAM_STACK with a >4095 frame offset —
 * load_from_base -> th_offset_to_reg_ex clobbers an earlier input. */
__attribute__((noinline))
int test_large_frame_4in(int p0, int p1, int p2, int p3, int p4)
{
    volatile int big[1200];
    big[0] = 10;
    big[1199] = 20;
    int s = 0;
#ifdef __arm__
    __asm__ volatile(
        "adds %0, %1, %2\n\t"
        "adds %0, %0, %3\n\t"
        "adds %0, %0, %4\n\t"
        "adds %0, %0, %5"
        : "=&r"(s)
        : "r"(p0), "r"(p1), "r"(p2), "r"(p3), "r"(p4)
        : "cc"
    );
#else
    s = p0 + p1 + p2 + p3 + p4;
#endif
    return s + big[0] + big[1199];
}

/* Sibling variant: a symbol deref whose addend exceeds imm12 (4400) takes
 * load_from_base's offset-to-register fallback, which must also not take a
 * scratch that another asm input register lives in. */
__attribute__((noinline))
int test_sym_big_addend(int a, int b)
{
    int r;
#ifdef __arm__
    __asm__ volatile(
        "adds %0, %1, %2\n\t"
        "adds %0, %0, %3\n\t"
        "adds %0, %0, %4"
        : "=&r"(r)
        : "r"(a), "r"(b), "r"(gb.x), "r"(g3)
        : "cc"
    );
#else
    r = a + b + gb.x + g3;
#endif
    return r;
}

int main(void)
{
    printf("%d %d %d %d %d %d\n",
           test_sym_clobber_1(1, 2, 3),
           test_sym_clobber_2(10, 20),
           test_sym_addr_and_val(7),
           outer(9),
           test_large_frame_4in(10, 20, 30, 40, 30),
           test_sym_big_addend(8, 20));
    return 0;
}
