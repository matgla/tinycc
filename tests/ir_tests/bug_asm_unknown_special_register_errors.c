/* Unknown mrs/msr special-register names must be diagnosed, including names
 * that merely contain a known register name.  The old parser returned 0xff
 * and the opcode wrappers emitted SYSm 0xff without an error. */

#if defined MRS_BOGUSREG

__attribute__((noinline)) unsigned f(void)
{
  unsigned v;
  __asm__ volatile("mrs %0, bogusreg" : "=r"(v));
  return v;
}

#elif defined MSR_BOGUSREG

__attribute__((noinline)) void f(unsigned v)
{
  __asm__ volatile("msr bogusreg, %0" :: "r"(v));
}

#elif defined MRS_CONTROL_SUBSTRING

__attribute__((noinline)) unsigned f(void)
{
  unsigned v;
  __asm__ volatile("mrs %0, foo_control_bar" : "=r"(v));
  return v;
}

#elif defined MSR_CONTROL_SUBSTRING

__attribute__((noinline)) void f(unsigned v)
{
  __asm__ volatile("msr foo_control_bar, %0" :: "r"(v));
}

#endif

/* Keep an independent error after the assembler error as a crash sentinel. */
#if defined MRS_BOGUSREG || defined MSR_BOGUSREG || \
    defined MRS_CONTROL_SUBSTRING || defined MSR_CONTROL_SUBSTRING
int special_register_error_sentinel(void)
{
  int after = ;
  return after;
}
#endif

int main(void) { return 0; }
