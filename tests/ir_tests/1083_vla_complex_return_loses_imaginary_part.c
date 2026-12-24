#include <stdio.h>

__attribute__((noinline)) _Complex double c_vla(int n, int i)
{
  _Complex double v[n];
  for (int k = 0; k < n; k++)
    v[k] = k + 1.5 + (k + 2) * 1.0i;
  return v[i];
}

__attribute__((noinline)) _Complex double c_fixed(int i)
{
  _Complex double v[4];
  for (int k = 0; k < 4; k++)
    v[k] = k + 1.5 + (k + 2) * 1.0i;
  return v[i];
}

__attribute__((noinline)) _Complex float cf_vla(int n, int i)
{
  _Complex float v[n];
  for (int k = 0; k < n; k++)
    v[k] = k + 1.5f + (k + 2) * 1.0fi;
  return v[i];
}

__attribute__((noinline)) double d_vla(int n, int i)
{
  double v[n];
  for (int k = 0; k < n; k++)
    v[k] = k + 1.5 + (k + 2) / 4.0;
  return v[i];
}

__attribute__((noinline)) int i_vla(int n, int i)
{
  int v[n];
  for (int k = 0; k < n; k++)
    v[k] = k * 3 + 1;
  return v[i];
}

int main(void)
{
  _Complex double z = c_vla(4, 1);
  printf("%f %f\n", __real__ z, __imag__ z);
  z = c_vla(6, 4);
  printf("%f %f\n", __real__ z, __imag__ z);
  z = c_fixed(2);
  printf("%f %f\n", __real__ z, __imag__ z);
  _Complex float f = cf_vla(4, 2);
  printf("%f %f\n", (double)__real__ f, (double)__imag__ f);
  printf("%f\n", d_vla(5, 3));
  printf("%d\n", i_vla(5, 2));
  return 0;
}
