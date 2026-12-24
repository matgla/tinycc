#include <stdio.h>
#include <stdint.h>

char pad = 1;
long long v __attribute__((packed)) = 5;
double d __attribute__((packed)) = 2.5;
int arr[3] __attribute__((packed)) = { 1, 2, 3 };
long long aligned_packed __attribute__((packed, aligned(16))) = 7;

struct __attribute__((packed)) Packed {
  char c;
  int i;
};
struct Plain {
  char c;
  int i;
};
struct Plain plain_packed __attribute__((packed)) = { 'a', 9 };
struct MemberPacked {
  char c;
  int __attribute__((packed)) i;
  char d;
};
struct MemberPacked member_packed = { 'b', 11, 'c' };
struct {
  char c;
  int i;
} __attribute__((packed)) inline_packed = { 'x', 42 };

__attribute__((noinline)) int mis(void *p) { return (int)((uintptr_t)p & 7); }
__attribute__((noinline)) int mis16(void *p) { return (int)((uintptr_t)p & 15); }
__attribute__((noinline)) long long rd(long long *p) { return p[0] + 1; }

__attribute__((noinline)) int local_packed(void)
{
  char c = 1;
  long long w __attribute__((packed)) = c;
  return mis(&w) * 100 + (int)rd(&w);
}

int main(void)
{
  char c = 1;
  long long w __attribute__((packed)) = c;
  printf("%d\n", mis(&v));
  printf("%d\n", mis(&d));
  printf("%d\n", mis(arr));
  printf("%d\n", mis16(&aligned_packed));
  printf("%d\n", mis(&plain_packed));
  printf("%d\n", mis(&w));
  printf("%d\n", local_packed());
  printf("%lld\n", rd(&v) + rd(&w));
  printf("%d %d %d\n", arr[0], arr[1], arr[2]);
  printf("%d\n", (int)sizeof(struct Packed));
  printf("%d\n", (int)sizeof(struct Plain));
  printf("%c %d\n", plain_packed.c, plain_packed.i);
  printf("%d\n", (int)sizeof(struct MemberPacked));
  printf("%c %d %c\n", member_packed.c, member_packed.i, member_packed.d);
  printf("%d\n", (int)sizeof(inline_packed));
  printf("%c %d\n", inline_packed.c, inline_packed.i);
  return 0;
}
