/* docs/bugs/asm-output-sso-big-endian-internal-error.md: an inline asm
 * "=r"/"+r" output to a member of a scalar_storage_order("big-endian")
 * struct must not reach the IR as an unswapped lvalue.  The asm writes a
 * native-order register value; storing it into the member has to byte-swap.
 * Host gcc cannot assemble ARM "mov", so the non-ARM branch computes the
 * same values in C and the .expect comes from it. */
#include <stdio.h>

#ifdef __arm__
#define MOV(o, i) __asm__ volatile("mov %0, %1" : "=r"(o) : "r"(i))
#define MOV_RW(o, i) __asm__ volatile("mov %0, %1" : "+r"(o) : "r"(i))
#else
#define MOV(o, i) ((o) = (i))
#define MOV_RW(o, i) ((o) = (i))
#endif

struct __attribute__((scalar_storage_order("big-endian"))) BE {
    int x;
    short s;
};

struct Plain {
    int x;
};

static struct BE g_be;

__attribute__((noinline))
static int write_local_be(int v) {
    struct BE s = { 0 };
    MOV(s.x, v);
    return s.x;
}

__attribute__((noinline))
static int write_local_be_rw(int v) {
    struct BE s = { 0 };
    MOV_RW(s.x, v);
    return s.x;
}

__attribute__((noinline))
static int write_local_be_short(int v) {
    struct BE s = { 0 };
    MOV(s.s, (short)v);
    return (unsigned)s.s;
}

__attribute__((noinline))
static int write_local_plain(int v) {
    struct Plain s = { 0 };
    MOV(s.x, v);
    return s.x;
}

__attribute__((noinline))
static int write_through_ptr(struct BE *p, int v) {
    MOV(p->x, v);
    return p->x;
}

__attribute__((noinline))
static int write_global_be(int v) {
    MOV(g_be.x, v);
    return g_be.x;
}

__attribute__((noinline))
static int read_local_be(int v) {
    struct BE s;
    s.x = v;
    int out;
    MOV(out, s.x);
    return out;
}

int main(void) {
    struct BE s = { 0 };
    printf("0x%x\n", (unsigned)write_local_be(0x11223344));
    printf("0x%x\n", (unsigned)write_local_be_rw(0x55667788));
    printf("0x%x\n", (unsigned)write_local_be_short(0x1234));
    printf("0x%x\n", (unsigned)write_local_plain(0x99aabbcc));
    printf("0x%x\n", (unsigned)write_through_ptr(&s, 0xcafebabe));
    printf("0x%x\n", (unsigned)write_global_be(0x0badf00d));
    printf("0x%x\n", (unsigned)read_local_be(0x01020304));
    return 0;
}
