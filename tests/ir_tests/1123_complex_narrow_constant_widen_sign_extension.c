/* Separate from the complex temporary-slot report: signed parts must be
 * extended when a constant _Complex short is widened to _Complex int. */
#include <stdio.h>
int main(void){
  _Complex int c = (_Complex int)(_Complex short)(-1 - 2i);
  printf("widen %d %d\n", __real__ c, __imag__ c);
  return 0;
}
