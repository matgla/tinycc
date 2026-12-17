#include <stdio.h>

#ifdef __arm__
#define JMP_INSN "b.w %l0"
#else
#define JMP_INSN "jmp %l0"
#endif

__attribute__((noinline)) int biv_f(int n, int k)
{
  int s = 0, i = 20;
  if (k)
    asm goto(JMP_INSN : : : : mid);
  i = 0;
  if (i < n)
    do
    {
      s += 2;
    mid:
      if (i < n)
        s += 1;
      else
        s += 100;
      i++;
    } while (i < n);
  return s;
}

__attribute__((noinline)) int biv_g(int n, int k)
{
  int s = 0, i = 20;
  if (k)
    asm goto(JMP_INSN : : : : mid);
  i = 0;
  do
  {
    s += 2;
  mid:
    if (i < 8)
      s += 1;
    else
      s += 100;
    i++;
  } while (i < 8);
  return s;
}

__attribute__((noinline)) static void write_u(unsigned int *p)
{
  *p = 0xdeadbeefu;
}

__attribute__((noinline)) static int bf_param_addrtaken(unsigned int x)
{
  unsigned int a = (x >> 4) & 0x0fu;
  write_u(&x);
  unsigned int b = (x << 24) >> 28;
  return a == b;
}

static volatile int g_sink = 0;
__attribute__((noinline)) static void hit_branch(int k)
{
  g_sink += k;
}

__attribute__((noinline)) static int test_barrel_cmp_zero_eq(unsigned int x, unsigned int a)
{
  unsigned int z = a ^ a;
  if (z == (x >> 1))
  {
    if (x == 0u)
    {
      hit_branch(4);
      return 20;
    }
    hit_branch(8);
    return 30;
  }
  return 10;
}

struct BsmS
{
  unsigned char a, b, c, d;
};
static struct BsmS bsm_s;

__attribute__((noinline)) static void bsm_f(int k)
{
  int dead = k * 3;
  void *t = &&L;
  if (k)
    goto *t;
  bsm_s.a = 5;
L:
  bsm_s.b = 6;
  bsm_s.c = 7;
  bsm_s.d = (unsigned char)(8 + (dead & 0));
}

int main(void)
{
  printf("%d %d %d %d\n", biv_f(3, 0), biv_f(3, 1), biv_g(3, 0), biv_g(3, 1));
  printf("%d\n", bf_param_addrtaken(0x12345678u));
  printf("%d %d %d\n", test_barrel_cmp_zero_eq(1u, 5u),
         test_barrel_cmp_zero_eq(0u, 5u),
         test_barrel_cmp_zero_eq(2u, 5u));
  bsm_s = (struct BsmS){0, 0, 0, 0};
  bsm_f(0);
  printf("%d %d %d %d\n", bsm_s.a, bsm_s.b, bsm_s.c, bsm_s.d);
  bsm_s = (struct BsmS){0, 0, 0, 0};
  bsm_f(1);
  printf("%d %d %d %d\n", bsm_s.a, bsm_s.b, bsm_s.c, bsm_s.d);
  return 0;
}
