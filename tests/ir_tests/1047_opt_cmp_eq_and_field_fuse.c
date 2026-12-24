#include <stdio.h>

#define NI __attribute__((noinline))

static volatile int eq_sink = 0;
NI static void hit_branch(int k)
{
  eq_sink += k;
}

NI static int test_barrel_cmp_zero(unsigned int x, unsigned int a)
{
  unsigned int z = a ^ a;
  if (z != (x >> 1))
  {
    hit_branch(1);
    return 10;
  }
  if (x == 0u)
  {
    hit_branch(2);
    return 20;
  }
  return 30;
}

struct CmpW
{
  unsigned v;
};

NI int cf_shift_mismatch(struct CmpW p, struct CmpW q)
{
  unsigned x = p.v, y = q.v;
  if ((x & 0xffffff00u) != (y >> 8) || (x & 0xffu) != (y & 0xffu) || x == 5)
    return 0;
  return 1;
}

NI int cf_slot_reuse(struct CmpW p, struct CmpW q)
{
  unsigned x = p.v, y = q.v;
  if ((x & 0xffffu) != (y & 0xffffu) || x != y || x == 5)
    return 0;
  return 1;
}

int main(void)
{
  struct CmpW a, b;
  printf("%d %d\n", test_barrel_cmp_zero(1u, 5u), test_barrel_cmp_zero(0u, 5u));
  a.v = 0x12345600u;
  b.v = 0x12345600u;
  printf("%d ", cf_shift_mismatch(a, b));
  a.v = 0x00123400u;
  b.v = 0x12340000u;
  printf("%d\n", cf_shift_mismatch(a, b));

  a.v = 0x12345678u;
  b.v = 0x12345678u;
  printf("%d ", cf_slot_reuse(a, b));
  b.v = 0x12355678u;
  printf("%d ", cf_slot_reuse(a, b));
  a.v = 0;
  b.v = 0;
  printf("%d\n", cf_slot_reuse(a, b));
  return 0;
}
