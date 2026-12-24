/* docs/bugs: full-width-bitfield-ignores-pragma-pack-and-trailing-packed, packed-64-bit-full-width-bitfield-rejected */
#include <stdio.h>
#include <string.h>
#include <stddef.h>

#pragma pack(push, 1)
struct A { int a : 4; char b : 8; int c : 4; };
struct A7 { int a : 4; char b : 7; int c : 4; };
struct L { char c; unsigned long long x : 64; char d; };
#pragma pack(pop)
#pragma pack(push, 2)
struct P2 { char c; int x : 32; short y : 16; };
struct P2L { char c; long long x : 64; };
#pragma pack(pop)
struct B { int a : 4; int b : 32; int c : 4; } __attribute__((packed));
struct __attribute__((packed)) B2 { int a : 4; int b : 32; int c : 4; };
struct __attribute__((packed)) S { char c; unsigned long long x : 64; };
struct T { char c; unsigned long long x : 64; } __attribute__((packed));
struct M { char c; unsigned long long x : 64 __attribute__((packed)); };
union __attribute__((packed)) U { unsigned long long x : 64; char c : 8; };
enum E { E0, E1 = 100000 };
struct En { char c : 3; enum E e : 32; short s : 16; } __attribute__((packed));
struct Plain { char c; int x : 32; short y : 16; };

static void dump(const void *p, int n)
{
  const unsigned char *b = p;
  for (int i = 0; i < n; i++)
    printf("%02x", b[i]);
  printf("\n");
}
#define SHOW(T, ...)                                                                                                   \
  do                                                                                                                   \
  {                                                                                                                    \
    T v;                                                                                                               \
    memset(&v, 0, sizeof v);                                                                                           \
    __VA_ARGS__;                                                                                                       \
    printf("%d %d ", (int)sizeof(T), (int)_Alignof(T));                                                                \
    dump(&v, sizeof v);                                                                                                \
  } while (0)

int main(void)
{
  SHOW(struct A, v.a = 5; v.b = 0x7f; v.c = 6);
  SHOW(struct A7, v.a = 5; v.b = 0x3f; v.c = 6);
  SHOW(struct L, v.c = 1; v.x = 0x1122334455667788ull; v.d = 2);
  SHOW(struct P2, v.c = 1; v.x = 0x11223344; v.y = 0x5566);
  SHOW(struct P2L, v.c = 1; v.x = 0x1122334455667788ll);
  SHOW(struct B, v.a = 5; v.b = 0x12345678; v.c = 6);
  SHOW(struct B2, v.a = 5; v.b = 0x12345678; v.c = 6);
  SHOW(struct S, v.c = 1; v.x = 5);
  SHOW(struct T, v.c = 1; v.x = 0x1122334455667788ull);
  SHOW(struct M, v.c = 1; v.x = 7);
  SHOW(union U, v.x = 0x1122334455667788ull);
  SHOW(struct En, v.c = 2; v.e = E1; v.s = -2);
  SHOW(struct Plain, v.c = 1; v.x = 3; v.y = 4);
  struct __attribute__((packed)) S s = {1, 5};
  struct B b = {1, -5, 2};
  printf("%llu %d %d %d\n", (unsigned long long)s.x, b.a, b.b, b.c);
  return 0;
}
