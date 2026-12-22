/* Regression test: folding a big-endian scalar_storage_order const array
 * element must byte-swap the initializer bytes.  The inline-eval fold in
 * indir() copied the raw section bytes in native order, so `get_a1()` was
 * folded to 0x02000000 instead of 2 at -O1/-O2/-Os (the -O0 / dynamic
 * accesses load and swap correctly).  Neighbouring cases that were already
 * right pin the fix: a scalar member, a plain const array and a
 * little-endian const array. */
#include <stdio.h>

struct __attribute__((scalar_storage_order("big-endian"))) BE
{
  int a[3];
  short h[2];
  unsigned long long ll[2];
  int scalar;
  unsigned int u[2];
};

static const struct BE s = {{1, 2, 3}, {0x0102, -3}, {0x0102030405060708ULL, 0x1112131415161718ULL}, 0x11223344,
                            {0x01020304u, 0x05060708u}};

static inline int get_a0(void) { return s.a[0]; }
static inline int get_a1(void) { return s.a[1]; }
static inline int get_a2(void) { return s.a[2]; }
static inline short get_h0(void) { return s.h[0]; }
static inline short get_h1(void) { return s.h[1]; }
static inline unsigned long long get_ll0(void) { return s.ll[0]; }
static inline unsigned long long get_ll1(void) { return s.ll[1]; }
static inline int get_scalar(void) { return s.scalar; }
static inline unsigned int get_u0(void) { return s.u[0]; }
static inline unsigned int get_u1(void) { return s.u[1]; }

__attribute__((noinline)) static int dyn_a(int i) { return s.a[i]; }
__attribute__((noinline)) static short dyn_h(int i) { return s.h[i]; }
__attribute__((noinline)) static unsigned int dyn_u(int i) { return s.u[i]; }

struct Plain
{
  int a[3];
};
static const struct Plain p = {{1, 2, 3}};
static inline int plain_get_a1(void) { return p.a[1]; }

struct __attribute__((scalar_storage_order("little-endian"))) LE
{
  int a[3];
};
static const struct LE le = {{1, 2, 3}};
static inline int le_get_a1(void) { return le.a[1]; }

int main(void)
{
  printf("be a: %d %d %d\n", get_a0(), get_a1(), get_a2());
  printf("be dyn a: %d %d %d\n", dyn_a(0), dyn_a(1), dyn_a(2));
  printf("be h: %d %d\n", (int)get_h0(), (int)get_h1());
  printf("be dyn h: %d %d\n", (int)dyn_h(0), (int)dyn_h(1));
  printf("be ll: %llx %llx\n", get_ll0(), get_ll1());
  printf("be scalar: %x\n", get_scalar());
  printf("be u: %x %x\n", get_u0(), get_u1());
  printf("be dyn u: %x %x\n", dyn_u(0), dyn_u(1));
  printf("plain: %d\n", plain_get_a1());
  printf("le: %d\n", le_get_a1());
  return 0;
}
