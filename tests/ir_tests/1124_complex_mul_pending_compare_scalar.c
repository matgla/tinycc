#include <stdio.h>
#define P(z) do{double _r=__real__(z),_i=__imag__(z);printf("%g ",_r);printf("%g\n",_i);}while(0)
#define NI __attribute__((noinline))

/* The report's reproducer: a pending compare/jump on the right of complex
 * multiplication must be materialised before it is pushed twice. */
NI void f(_Complex double z,int a,int b){ P(z*(a<b)); P(z*(a&&b)); P(z*!a); }
NI void g(_Complex float z,float a,float b){ P(z*(a<b)); P(z*(a||b)); }

/* Neighbouring right-operand comparisons and logical forms. */
NI void h(_Complex double z,int a,int b){
  P(z*(a==b)); P(z*(a!=b)); P(z*(a<=b)); P(z*(a>b)); P(z*(a>=b));
}
NI void j(_Complex float z,float a,float b){
  P(z*(a==b)); P(z*(a!=b)); P(z*(a&&b)); P(z*!a);
}

int main(void){
  f(3+4i,1,2); f(3+4i,0,2);
  g(3+4i,1,2); g(3+4i,2,0);
  h(3+4i,1,2); h(3+4i,2,2);
  j(3+4i,1,2); j(3+4i,0,2);
  return 0;
}
