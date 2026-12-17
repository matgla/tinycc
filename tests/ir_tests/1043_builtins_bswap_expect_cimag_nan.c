#include <stdio.h>
#include <string.h>

#define NI __attribute__((noinline))

NI unsigned f6(int a, int b)
{
  return __builtin_bswap32(a < b) ^ __builtin_bswap32(a || b);
}

NI unsigned h6(int a, int b)
{
  unsigned x = __builtin_bswap32(a && b);
  return x;
}

NI unsigned long long g7(int a, int b)
{
  return __builtin_bswap64((unsigned)(a > b));
}

NI unsigned bs16_f(float a)
{
  return __builtin_bswap16(a);
}

NI unsigned bs32_f(float a)
{
  return __builtin_bswap32(a);
}

NI unsigned pre_sc(signed char *p)
{
  return __builtin_bswap16(--*p);
}

NI unsigned asg_sc(signed char *p, int x)
{
  return __builtin_bswap16(*p = x);
}

NI unsigned cmpd_sc(signed char *p, int x)
{
  return __builtin_bswap16(*p += x);
}

NI unsigned inc_uc(unsigned char *p)
{
  return __builtin_bswap16(++*p);
}

NI unsigned bswap_csc(_Complex signed char z)
{
  return __builtin_bswap16(z);
}

NI void ex(double d)
{
  printf("%d %d %d\n", __builtin_expect(d, 0) ? 1 : 0,
         (int)(sizeof(__builtin_expect((signed char)1, 0)) == sizeof(long)),
         (int)(sizeof(__builtin_expect(1LL, 0)) == sizeof(long)));
}

NI void cm(_Complex double *p, _Complex float *q)
{
  printf("%g %g %g %g\n", __builtin_creal(*p), __builtin_cimag(*p),
         (double)__builtin_crealf(*q), (double)__builtin_cimagf(*q));
}

#define PAYLOAD "0x"
static double s_nan = __builtin_nan(PAYLOAD "12");

NI int nan_rt(const char *s)
{
  double d = __builtin_nan(s);
  return d != d;
}

NI int nanf_rt(const char *s)
{
  float f = __builtin_nanf(s);
  return f != f;
}

int main(void)
{
  signed char a = -128, b = 0, c = 127;
  unsigned char u = 255;
  _Complex signed char z;
  __real__ z = -3;
  __imag__ z = 5;

  printf("%x %x %llx\n", f6(1, 2), h6(1, 2), g7(2, 1));
  printf("%u %u\n", bs16_f(258.0f), bs32_f(258.0f));
  printf("%x %x %x %x %x\n", pre_sc(&a), asg_sc(&b, 0x17f), cmpd_sc(&c, 1), inc_uc(&u), bswap_csc(z));
  ex(0.5);

  _Complex double d = __builtin_complex(1.0, 2.0);
  _Complex float f = __builtin_complex(3.0f, 4.0f);
  cm(&d, &f);

  double dnan = __builtin_nan(PAYLOAD "12");
  unsigned long long u1 = 0, u2 = 0;
  memcpy(&u1, &dnan, sizeof(u1));
  memcpy(&u2, &s_nan, sizeof(u2));
  printf("%llx %llx %d %d\n", u1, u2, nan_rt(""), nanf_rt(""));
  return 0;
}
