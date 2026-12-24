#pragma yasc
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

static __attribute__((noreturn)) void die(void)
{
  abort();
  while (1)
  {
  }
}

static __attribute__((noinline)) !int may_fail(int x)
{
  if (x < 0)
    return error.Bad;
  return x;
}

#define DEBUG 0
static __attribute__((noinline)) int dead_catch(int x)
{
  if (DEBUG)
  {
    int v = may_fail(x) catch die();
    int w = may_fail(x) catch __builtin_unreachable();
    @discard(printf("%d %d\n", v, w));
  }
  return x;
}

__attribute__((noinline)) static uint32_t bs_u32(int a, int b)
{
  uint32_t u = cast<int(uint32_t)>(a > b);
  return @bswap(u);
}

__attribute__((noinline)) static int32_t bs_i32(int a, int b)
{
  return @bswap(a > b);
}

int main(void)
{
  @discard(printf("%d\n", dead_catch(4)));
  @discard(printf("%x %x %x %x\n", cast<as(unsigned)>(bs_u32(1, 2)), cast<int(unsigned)>(bs_i32(1, 2)),
                  cast<as(unsigned)>(bs_u32(2, 1)), cast<int(unsigned)>(bs_i32(2, 1))));
  return 0;
}
