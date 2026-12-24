/* atexit handlers, last registered first.  On x86_64 glibc keeps atexit in
 * libc_nonshared.a, whose objects type .note.GNU-stack PROGBITS while
 * Fedora's crt1.o types it NOTE: tcc's linker stopped at the "section type
 * conflict" and no program calling atexit linked. */
#include <stdio.h>
#include <stdlib.h>

static void first(void)
{
  printf("first registered, last run\n");
}

static void second(void)
{
  printf("second registered, first run\n");
}

int main(void)
{
  if (atexit(first) || atexit(second))
    return 1;
  printf("main\n");
  return 0;
}
