// tcc: no-ccompat
#include <stdio.h>
__asm__(".data\nx:\n.long 5\n.text\n");
extern char x[];
int main(void)
{
  printf("%d\n", x[0]);
  return 0;
}
