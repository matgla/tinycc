/* ra:load_postinc / ra:store_postinc fuses over a label that only `goto *p` reaches. */
#include <stdio.h>
__attribute__((noinline)) int f(const int *p,int c){
  int a=0; void *t=&&L;
  if(c) goto *t;
  a=*p;
 L:
  p+=1;
  return a*10+*p;
}
int main(void){int v[4]={1,2,3,4};
 printf("%d\n",f(v,0)); printf("%d\n",f(v,1)); return 0;}
