/* A word read once as float bits (memcpy) and again as an integer for
 * (float)(int32_t)/(float)(uint32_t): load_cse replaced the integer operand
 * with the earlier load's vreg and dropped the operand's signedness, so the
 * signed conversion of 0xffffffff gave 4294967296.0f instead of -1.0f.  On
 * x86_64 the float-typed vreg is also read out of an xmm register, where movd
 * zero-extends (421_fp_conformance). */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define NI __attribute__((noinline))

typedef struct { uint32_t op, a, b; } V;

static float f_from_bits(uint32_t b) { float f; memcpy(&f, &b, 4); return f; }
static uint32_t f_to_bits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }

NI uint32_t run(const V *v, int n)
{
  uint32_t r = 0;
  for (int i = 0; i < n; i++) {
    const V *p = &v[i];
    float a = f_from_bits(p->a);
    float b = f_from_bits(p->b);
    uint32_t got;
    switch (p->op) {
    case 0: got = f_to_bits(a + b); break;
    case 1: got = f_to_bits(a - b); break;
    case 2: got = f_to_bits((float)(int32_t)p->a); break;
    case 3: got = f_to_bits((float)p->a); break;
    case 4: got = (uint32_t)(int32_t)a; break;
    case 5: got = (uint32_t)a; break;
    default: got = 0;
    }
    r += got;
  }
  return r;
}

int main(void)
{
  static const V t[] = {{2, 0xffffffffu, 0}, {3, 0xffffffffu, 0}, {2, 0x80000000u, 0}, {3, 0x80000000u, 0}};
  for (int i = 0; i < 4; i++)
    printf("%08x ", (unsigned)run(&t[i], 1));
  printf("\n");
  return 0;
}
