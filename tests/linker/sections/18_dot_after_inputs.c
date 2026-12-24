/* 18_dot_after_inputs.ld moves '.' after input sections: test_linker.py checks
 * the symbols against GNU ld and that nothing is placed in the gaps.
 */
char zeroed[0x200];
char aligned_zeroed[3] __attribute__((section(".noinit")));
int words[4] = {1, 2, 3, 4};
char tail[3] __attribute__((section(".tail"))) = {4, 5, 6};

int _start(void)
{
  return zeroed[0] + words[1] + tail[2] + aligned_zeroed[1];
}
