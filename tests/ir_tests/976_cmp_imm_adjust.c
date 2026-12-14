/* ra:cmp_imm_adjust: a compare constant the target cannot encode moves one
 * step to a neighbour it can (x <=u 0xffff -> x <u 0x10000, x < 4097 ->
 * x <= 4096, x <= -32769 -> x < -32768), rewriting every flag reader: branch,
 * SETIF and SELECT, signed and unsigned.  The constants whose neighbour would
 * wrap (signed INT_MAX, INT_MIN) must keep their relation; EQ/NE readers keep
 * the constant.  Each function is checked at C-1, C, C+1 and the extremes. */
#include <stdio.h>
#include <limits.h>

#define N __attribute__((noinline))

N int ule_ffff(unsigned x) { return x <= 0xffffu; }
N int ugt_ffff(unsigned x) { return x > 0xffffu ? 7 : 3; }
N int sle_7fff(int x) { if (x <= 32767) return 1; return 2; }
N int sgt_7fff(int x) { return x > 32767; }
N int slt_1001(int x) { return x < 4097 ? 10 : 20; }
N int sge_1001(int x) { if (x >= 4097) return 5; return 6; }
N int ult_1001(unsigned x) { return x < 4097u; }
N int uge_1001(unsigned x) { return x >= 4097u ? 4 : 9; }
N int sle_neg(int x) { return x <= -32769; }
N int sgt_neg(int x) { return x > -32769 ? 1 : 0; }
N int ule_7fffffff(unsigned x) { return x <= 0x7fffffffu; }
N int sle_intmax(int x) { return x <= INT_MAX - 0; }
N int slt_intmin_p1(int x) { return x < INT_MIN + 1; }
N int sge_7ffffffe(int x) { return x >= 0x7ffffffe; }
/* Two readers of one compare, and an EQ reader that blocks the move. */
N int two_readers(int x, int a, int b) { int lt = x <= 0xffff; return (x <= 0xffff ? a : b) + lt; }
N int eq_blocks(unsigned x) { return x == 0xffffu ? 1 : (x <= 0xffffu ? 2 : 3); }
/* The saturation of gsm's GSM_ADD. */
N int gsm_add(int a, int b)
{
  int t = a + b;
  return (unsigned)(t + 32768) > 65535u ? (t > 0 ? 32767 : -32768) : t;
}

static const unsigned uv[] = {0, 1, 4095, 4096, 4097, 4098, 0xfffe, 0xffff, 0x10000, 0x10001,
                              0x7ffffffe, 0x7fffffff, 0x80000000u, 0x80000001u, 0xfffe7fffu,
                              0xffff7ffeu, 0xffff7fffu, 0xffff8000u, 0xfffffffeu, 0xffffffffu};

int main(void)
{
  unsigned h = 0;
  for (unsigned k = 0; k < sizeof uv / sizeof uv[0]; k++) {
    unsigned u = uv[k];
    int s = (int)u;
    int r[] = {ule_ffff(u), ugt_ffff(u), sle_7fff(s), sgt_7fff(s), slt_1001(s), sge_1001(s), ult_1001(u),
               uge_1001(u), sle_neg(s), sgt_neg(s), ule_7fffffff(u), sle_intmax(s), slt_intmin_p1(s),
               sge_7ffffffe(s), two_readers(s, 100, 200), eq_blocks(u)};
    printf("%08x:", u);
    for (unsigned j = 0; j < sizeof r / sizeof r[0]; j++) {
      printf(" %d", r[j]);
      h = h * 31 + (unsigned)r[j];
    }
    printf("\n");
  }
  int g = 0;
  for (int a = -40000; a <= 40000; a += 7919)
    for (int b = -40000; b <= 40000; b += 6007)
      g = g * 3 + gsm_add(a, b);
  printf("hash %u gsm %d\n", h, g);
  return 0;
}
