#include <stdint.h>
#include <stdio.h>

__attribute__((noinline)) float neg_t(float a)
{
  float r;
  __asm__ volatile("vneg.f32 %0, %1" : "=t"(r) : "t"(a));
  return r;
}

__attribute__((noinline)) float add_t(float a, float b)
{
  float r;
  __asm__ volatile("vadd.f32 %0, %1, %2" : "=t"(r) : "t"(a), "t"(b));
  return r;
}

__attribute__((noinline)) float live_across_t(float x, float y)
{
  float r;
  float keep0 = x + 1.0f;
  float keep1 = y + 2.0f;
  __asm__ volatile("vneg.f32 %0, %1" : "=&t"(r) : "t"(x) : "s0", "s1");
  return r + keep0 + keep1;
}

__attribute__((noinline)) float rw_and_ptr_t(float *out, const float *in)
{
  float x = *in;
  __asm__ volatile("vadd.f32 %0, %0, %1" : "+t"(x) : "t"(1.5f));
  __asm__ volatile("vneg.f32 %0, %1" : "=t"(*out) : "t"(x));
  return x;
}

static volatile double g_d_out;

__attribute__((noinline)) double copy_d_w(double a)
{
  double r;
  double slot;
  __asm__ volatile("vstr %1, [%2]\n\tvldr %0, [%2]" : "=&w"(r) : "w"(a), "r"(&slot) : "memory");
  return r;
}

__attribute__((noinline)) double swap_w(double a, double b)
{
  double ra, rb;
  double tmp[2];
  /* Two live 'w' inputs + two 'w' outputs + "d0" clobber + live double across. */
  double live_d = a + 10.0;
  __asm__ volatile(
      "vstr %2, [%4]\n\t"
      "vstr %3, [%4, #8]\n\t"
      "vldr %0, [%4, #8]\n\t"
      "vldr %1, [%4]"
      : "=&w"(ra), "=&w"(rb)
      : "w"(a), "w"(b), "r"(tmp)
      : "d0", "memory");
  return ra * 2.0 + rb + live_d;
}

__attribute__((noinline)) void ptr_and_global_w(double *out, const double *in)
{
  double slot;
  double v = *in;
  __asm__ volatile("vstr %1, [%2]\n\tvldr %0, [%2]" : "=w"(*out) : "w"(v), "r"(&slot) : "memory");
  __asm__ volatile("vstr %1, [%2]\n\tvldr %0, [%2]" : "=w"(g_d_out) : "w"(v + 1.0), "r"(&slot) : "memory");
}

int main(void)
{
  float fp_out = 0.0f;
  float fp_in = 3.25f;
  float rw = rw_and_ptr_t(&fp_out, &fp_in);

  double d_out = 0.0;
  double d_in = 7.5;
  ptr_and_global_w(&d_out, &d_in);

  printf("%.2f %.2f %.2f\n", (double)neg_t(2.5f), (double)add_t(1.25f, 2.75f), (double)live_across_t(4.0f, 5.0f));
  printf("%.2f %.2f\n", (double)rw, (double)fp_out);
  printf("%.2f %.2f %.2f %.2f\n", copy_d_w(-3.75), swap_w(1.5, 2.25), d_out, (double)g_d_out);
  return 0;
}
