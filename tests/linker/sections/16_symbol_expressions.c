/* Script symbols assigned from other script symbols (16_symbol_expressions.ld):
 * test_linker.py checks each against the address layout gave its operands.
 */
int data_words[3] = {1, 2, 3};
char bss_bytes[37];

extern char end[], heap_size[], heap_dot_size[], end_aligned[], forward[], _end[], _edata[], _etext[];

int _start(void)
{
  return data_words[0] + bss_bytes[1] + (int)end + (int)heap_size + (int)heap_dot_size + (int)end_aligned +
         (int)forward + (int)_end + (int)_edata + (int)_etext;
}
