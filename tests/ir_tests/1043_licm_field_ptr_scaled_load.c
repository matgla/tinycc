/* ssa:licm_field_ptr: Form A `T <- B [LOAD_INDEXED #idx, #scale]` must
 * apply `<< scale` when computing the hoisted byte offset (fuzz seeds
 * 616/839/956). */
#include <stdint.h>
#include <stdio.h>

#define NI __attribute__((noinline))

NI static uint32_t mix32(uint32_t a, uint32_t b)
{
  return a * 42u + b;
}

NI uint32_t loop_u32_idx2(const uint32_t *p, uint32_t n)
{
  uint32_t s = 0x12345678u;
  for (uint32_t i = 0; i < n; i++) {
    s ^= mix32(s, i);
    s += p[2] * 42u + i;
  }
  return s;
}

NI uint32_t loop_u16_idx3(const uint16_t *p, uint32_t n)
{
  uint32_t s = 17u;
  for (uint32_t i = 0; i < n; i++) {
    s = s * 33u + p[3] + i;
  }
  return s;
}

NI uint32_t loop_u32_neg1(const uint32_t *p, uint32_t n)
{
  uint32_t s = 9u;
  for (uint32_t i = 0; i < n; i++) {
    s = s * 13u + p[-1] + i;
  }
  return s;
}

int main(void)
{
  uint32_t a[8] = {
      0x11112222u, 0x33334444u, 0x55556666u, 0x77778888u,
      0x9999aaaau, 0xbbbbccccu, 0xddddeeeeu, 0xffff0001u,
  };
  uint16_t b[8] = {10, 20, 30, 0x4567, 50, 60, 70, 80};
  printf("%08lx %08lx %08lx %08lx\n",
         (unsigned long)loop_u32_idx2(a, 6),
         (unsigned long)loop_u32_idx2(a, 0),
         (unsigned long)loop_u16_idx3(b, 5),
         (unsigned long)loop_u32_neg1(a + 4, 4));
  return 0;
}
