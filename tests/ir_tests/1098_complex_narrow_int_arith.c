#include <stdio.h>

#define NI __attribute__((noinline))

/* The report's original reproducer, kept verbatim in shape. */
__attribute__((noinline)) short _Complex f(short _Complex a, short _Complex b) { return a + b; }

NI short _Complex s_add(short _Complex a, short _Complex b) { return a + b; }
NI short _Complex s_sub(short _Complex a, short _Complex b) { return a - b; }
NI short _Complex s_mul(short _Complex a, short _Complex b) { return a * b; }
NI short _Complex s_div(short _Complex a, short _Complex b) { return a / b; }

NI signed char _Complex c_add(signed char _Complex a, signed char _Complex b) { return a + b; }
NI signed char _Complex c_sub(signed char _Complex a, signed char _Complex b) { return a - b; }
NI signed char _Complex c_mul(signed char _Complex a, signed char _Complex b) { return a * b; }
NI signed char _Complex c_div(signed char _Complex a, signed char _Complex b) { return a / b; }
NI unsigned char _Complex uc_add(unsigned char _Complex a, unsigned char _Complex b) { return a + b; }

NI int _Complex mix_si(short _Complex a, int _Complex b) { return a + b; }
NI int _Complex mix_is(int _Complex a, short _Complex b) { return a + b; }
NI int _Complex mix_si_sub(short _Complex a, int _Complex b) { return a - b; }
NI int _Complex mix_is_sub(int _Complex a, short _Complex b) { return a - b; }
NI short _Complex mix_si_narrow(short _Complex a, int _Complex b) { return a + b; }
NI short _Complex mix_si_sub_narrow(short _Complex a, int _Complex b) { return a - b; }

NI int _Complex i_add(int _Complex a, int _Complex b) { return a + b; }
NI int _Complex i_sub(int _Complex a, int _Complex b) { return a - b; }
NI int _Complex i_mul(int _Complex a, int _Complex b) { return a * b; }
NI int _Complex i_div(int _Complex a, int _Complex b) { return a / b; }
NI long _Complex l_add(long _Complex a, long _Complex b) { return a + b; }
NI long _Complex l_sub(long _Complex a, long _Complex b) { return a - b; }
NI long _Complex l_mul(long _Complex a, long _Complex b) { return a * b; }
NI long _Complex l_div(long _Complex a, long _Complex b) { return a / b; }
NI long long _Complex ll_add(long long _Complex a, long long _Complex b) { return a + b; }
NI long long _Complex ll_div(long long _Complex a, long long _Complex b) { return a / b; }

NI void conv_ci_cd(_Complex int *a, _Complex double *o) { *o = *a; }
NI void conv_cs_cd(short _Complex *a, _Complex double *o) { *o = *a; }
NI void conv_cll_cd(_Complex long long *a, _Complex double *o) { *o = *a; }

int main(void)
{
  short _Complex a, b;
  __real__ a = -5; __imag__ a = 30; __real__ b = -1; __imag__ b = 20;
  short _Complex report_r = f(a, b);
  printf("report %d %d\n", (int)__real__ report_r, (int)__imag__ report_r);
  short _Complex r = s_add(a, b);
  printf("s_add %d %d\n", (int)__real__ r, (int)__imag__ r);
  r = s_sub(a, b); printf("s_sub %d %d\n", (int)__real__ r, (int)__imag__ r);
  r = s_mul(a, b); printf("s_mul %d %d\n", (int)__real__ r, (int)__imag__ r);
  __real__ a = 1; __imag__ a = 7; __real__ b = 1; __imag__ b = 1;
  r = s_div(a, b); printf("s_div %d %d\n", (int)__real__ r, (int)__imag__ r);

  signed char _Complex ca, cb;
  __real__ ca = 5; __imag__ ca = 6; __real__ cb = 7; __imag__ cb = 8;
  signed char _Complex cr = c_add(ca, cb);
  printf("c_add %d %d\n", (int)__real__ cr, (int)__imag__ cr);
  cr = c_sub(ca, cb); printf("c_sub %d %d\n", (int)__real__ cr, (int)__imag__ cr);
  cr = c_mul(ca, cb); printf("c_mul %d %d\n", (int)__real__ cr, (int)__imag__ cr);
  __real__ ca = 1; __imag__ ca = 7; __real__ cb = 1; __imag__ cb = 1;
  cr = c_div(ca, cb); printf("c_div %d %d\n", (int)__real__ cr, (int)__imag__ cr);
  __real__ ca = -5; __imag__ ca = 30; __real__ cb = -1; __imag__ cb = 20;
  cr = c_add(ca, cb); printf("c_add_neg %d %d\n", (int)__real__ cr, (int)__imag__ cr);

  unsigned char _Complex ua, ub;
  __real__ ua = 200; __imag__ ua = 200; __real__ ub = 100; __imag__ ub = 100;
  unsigned char _Complex ur = uc_add(ua, ub);
  printf("uc_add %u %u\n", (unsigned)__real__ ur, (unsigned)__imag__ ur);

  short _Complex ms; int _Complex mi;
  __real__ ms = 1; __imag__ ms = 2; __real__ mi = 3; __imag__ mi = 4;
  int _Complex mr = mix_si(ms, mi);
  printf("mix_si %d %d\n", (int)__real__ mr, (int)__imag__ mr);
  mr = mix_is(mi, ms); printf("mix_is %d %d\n", (int)__real__ mr, (int)__imag__ mr);
  mr = mix_si_sub(ms, mi); printf("mix_si_sub %d %d\n", (int)__real__ mr, (int)__imag__ mr);
  mr = mix_is_sub(mi, ms); printf("mix_is_sub %d %d\n", (int)__real__ mr, (int)__imag__ mr);
  short _Complex mnr = mix_si_narrow(ms, mi);
  printf("mix_narrow %d %d\n", (int)__real__ mnr, (int)__imag__ mnr);
  mnr = mix_si_sub_narrow(ms, mi);
  printf("mix_sub_narrow %d %d\n", (int)__real__ mnr, (int)__imag__ mnr);
  __real__ ms = -5; __imag__ ms = 30; __real__ mi = 1000; __imag__ mi = 2000;
  mr = mix_si(ms, mi); printf("mix_large %d %d\n", (int)__real__ mr, (int)__imag__ mr);
  mr = mix_si_sub(ms, mi); printf("mix_large_sub %d %d\n", (int)__real__ mr, (int)__imag__ mr);

  int _Complex ia, ib; __real__ ia = 100; __imag__ ia = 200; __real__ ib = 3; __imag__ ib = 4;
  int _Complex ir = i_add(ia, ib); printf("i_add %d %d\n", (int)__real__ ir, (int)__imag__ ir);
  ir = i_sub(ia, ib); printf("i_sub %d %d\n", (int)__real__ ir, (int)__imag__ ir);
  ir = i_mul(ia, ib); printf("i_mul %d %d\n", (int)__real__ ir, (int)__imag__ ir);
  int _Complex ida, idb;
  __real__ ida = 1; __imag__ ida = 7; __real__ idb = 1; __imag__ idb = 1;
  ir = i_div(ida, idb); printf("i_div %d %d\n", (int)__real__ ir, (int)__imag__ ir);
  long _Complex la, lb, lr; __real__ la = 100; __imag__ la = 200; __real__ lb = 3; __imag__ lb = 4;
  lr = l_add(la, lb); printf("l_add %d %d\n", (int)__real__ lr, (int)__imag__ lr);
  lr = l_sub(la, lb); printf("l_sub %d %d\n", (int)__real__ lr, (int)__imag__ lr);
  lr = l_mul(la, lb); printf("l_mul %d %d\n", (int)__real__ lr, (int)__imag__ lr);
  long _Complex lda, ldb;
  __real__ lda = 1; __imag__ lda = 7; __real__ ldb = 1; __imag__ ldb = 1;
  lr = l_div(lda, ldb); printf("l_div %d %d\n", (int)__real__ lr, (int)__imag__ lr);
  long long _Complex lla, llb, llr; __real__ lla = 100; __imag__ lla = 200; __real__ llb = 3; __imag__ llb = 4;
  llr = ll_add(lla, llb); printf("ll_add %d %d\n", (int)__real__ llr, (int)__imag__ llr);
  long long _Complex llda, lldb;
  __real__ llda = 1; __imag__ llda = 7; __real__ lldb = 1; __imag__ lldb = 1;
  llr = ll_div(llda, lldb); printf("ll_div %d %d\n", (int)__real__ llr, (int)__imag__ llr);

  _Complex double od[3];
  conv_ci_cd(&ib, &od[0]);
  conv_cs_cd(&ms, &od[1]);
  conv_cll_cd(&lla, &od[2]);
  printf("conv %d %d %d %d %d %d\n", (int)__real__ od[0], (int)__imag__ od[0],
         (int)__real__ od[1], (int)__imag__ od[1], (int)__real__ od[2], (int)__imag__ od[2]);
  return 0;
}
