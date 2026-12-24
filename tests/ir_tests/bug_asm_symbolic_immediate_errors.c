#if defined ASM_UND_ADD
int und_add(int a)
{
  int r;
  __asm__ volatile("add %0, %1, #UNDEF_NAME" : "=&r"(r) : "r"(a));
  return r;
}
#elif defined ASM_UND_LDR
int und_ldr(int *p)
{
  int r;
  __asm__ volatile("ldr %0, [%1, #UNDEF_NAME]" : "=r"(r) : "r"(p) : "memory");
  return r;
}
#elif defined ASM_UND_SVC
void und_svc(void)
{
  __asm__ volatile("svc #UNDEF_NAME");
}
#elif defined ASM_FWD_MOVT
void fwd_movt(void)
{
  __asm__ volatile("movt r0, #FWD_M\n\t.set FWD_M, 4");
}
#elif defined ASM_FWD_SHIFT
int fwd_shift(int a, int b)
{
  int r;
  __asm__ volatile("add %0, %1, %2, lsl #FWD_S\n\t.set FWD_S, 2" : "=r"(r) : "r"(a), "r"(b));
  return r;
}
#endif

#if defined ASM_UND_ADD || defined ASM_UND_LDR || defined ASM_UND_SVC || defined ASM_FWD_MOVT || defined ASM_FWD_SHIFT
int symbolic_imm_error_sentinel(void)
{
  int after = ;
  return after;
}
#else
int main(void) { return 0; }
#endif
