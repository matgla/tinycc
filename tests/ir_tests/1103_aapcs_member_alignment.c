/* AAPCS member alignment: a struct argument whose doubleword alignment comes
 * only from a nested member type carrying aligned(8), or from a long long
 * bitfield, must be passed from an even register (with the following int on
 * the stack), not from the next free register.  The asm callees read `b`
 * exactly where gcc's AAPCS layout puts it; on x86_64 hosts they are plain
 * C functions returning b, so the .expect file is host-generated. */
#include <stdio.h>

typedef struct { int a; } __attribute__((aligned(8))) A1;
struct S1 { A1 a; };

struct S2 { int a; struct { int b; } __attribute__((aligned(8))) in; };

struct S3 { long long x : 3; };

struct Plain { int a; };

struct LL { long long v; };

#ifdef __x86_64__
__attribute__((noinline)) int callee1(int a, struct S1 s, int b) { (void)a; (void)s; return b; }
__attribute__((noinline)) int callee2(int a, struct S2 s, int b) { (void)a; (void)s; return b; }
__attribute__((noinline)) int callee3(int a, struct S3 s, int b) { (void)a; (void)s; return b; }
__attribute__((noinline)) int callee_plain(int a, struct Plain s, int b) { (void)a; (void)s; return b; }
__attribute__((noinline)) int callee_ll(int a, struct LL s, int b) { (void)a; (void)s; return b; }
#else
int callee1(int a, struct S1 s, int b);
int callee2(int a, struct S2 s, int b);
int callee3(int a, struct S3 s, int b);
int callee_plain(int a, struct Plain s, int b);
int callee_ll(int a, struct LL s, int b);

__asm__(".syntax unified\n.thumb\n.global callee1\n.thumb_func\ncallee1:\nldr r0, [sp]\nbx lr\n");
__asm__(".syntax unified\n.thumb\n.global callee2\n.thumb_func\ncallee2:\nldr r0, [sp, #8]\nbx lr\n");
__asm__(".syntax unified\n.thumb\n.global callee3\n.thumb_func\ncallee3:\nldr r0, [sp]\nbx lr\n");
__asm__(".syntax unified\n.thumb\n.global callee_plain\n.thumb_func\ncallee_plain:\nmov r0, r2\nbx lr\n");
__asm__(".syntax unified\n.thumb\n.global callee_ll\n.thumb_func\ncallee_ll:\nldr r0, [sp]\nbx lr\n");
#endif

__attribute__((noinline)) int run1(int a, int b) { struct S1 s = {{5}}; return callee1(a, s, b); }
__attribute__((noinline)) int run2(int a, int b) { struct S2 s = {{7}, {9}}; return callee2(a, s, b); }
__attribute__((noinline)) int run3(int a, int b) { struct S3 s = {1}; return callee3(a, s, b); }
__attribute__((noinline)) int run_plain(int a, int b) { struct Plain s = {3}; return callee_plain(a, s, b); }
__attribute__((noinline)) int run_ll(int a, int b) { struct LL s = {11}; return callee_ll(a, s, b); }

int main(void)
{
  printf("%d %d %d %d %d\n", run1(1, 77), run2(1, 78), run3(1, 79), run_plain(1, 80), run_ll(1, 81));
  return 0;
}
