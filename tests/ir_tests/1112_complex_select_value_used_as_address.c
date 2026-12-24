#include <stdio.h>
#define P(z) do{double _r=__real__(z),_i=__imag__(z);printf("%g %g\n",_r,_i);}while(0)
#define NI __attribute__((noinline))
NI void g_mul(_Complex float a,_Complex float b,int c){ P((c?a:b)*b); }
NI void g_add(_Complex float a,_Complex float b,int c){ P((c?a:b)+b); }
NI void g_mul_rhs(_Complex float a,_Complex float b,int c){ P(b*(c?a:b)); }
NI void g_add_rhs(_Complex float a,_Complex float b,int c){ P(b+(c?a:b)); }
NI void g_lvalue(_Complex float a,_Complex float b,int c){ _Complex float z = c ? a : b; P(z * b); P(z + b); }
int main(void){
  g_mul(1+2i,3+4i,1); g_mul(1+2i,3+4i,0);
  g_add(1+2i,3+4i,1); g_add(1+2i,3+4i,0);
  g_mul_rhs(1+2i,3+4i,1); g_mul_rhs(1+2i,3+4i,0);
  g_add_rhs(1+2i,3+4i,1); g_add_rhs(1+2i,3+4i,0);
  g_lvalue(1+2i,3+4i,1); g_lvalue(1+2i,3+4i,0);
  return 0;
}
