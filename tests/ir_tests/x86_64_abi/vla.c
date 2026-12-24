/* A variably sized struct through varargs (callee side): gcc passes it by
 * hidden reference, va_arg reads the pointer and copies the struct. */
#include <stdarg.h>
#include <stdio.h>
void vla_print(int size, ...)
{
  struct { char x[size]; } d;
  va_list ap;
  va_start(ap, size);
  for (int k = 0; k < 3; k++)
  {
    d = va_arg(ap, typeof(d));
    for (int i = 0; i < size; i++)
      putchar(d.x[i]);
    printf(" %d|", va_arg(ap, int));
  }
  putchar('\n');
  va_end(ap);
}
