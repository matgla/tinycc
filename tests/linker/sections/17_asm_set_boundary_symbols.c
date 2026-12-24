/* Boundary symbols the program defines itself with .set keep their values:
 * the linker provides _edata and friends only where nobody defined them. */
__asm__(".globl _edata\n"
        ".set _edata, 0x1234\n"
        ".globl __text_end__\n"
        ".set __text_end__, 0x5678\n");

int data = 1;
extern char _edata[], __text_end__[], __data_end__[];

int entry(void)
{
  return data + (int)_edata + (int)__text_end__ + (int)__data_end__;
}
