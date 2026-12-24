/* GNU as accepts barrier options (`dmb ish`, `dmb st`, `dsb ishst`, ...);
 * armv8m-tcc consumed only the token `sy`/`SY` and hard-wired option 0xf, so
 * any other option stayed in the token stream and the statement failed with
 * "end of line expected".  See docs/bugs/asm-barrier-option-ish-rejected.md.
 * Case 1 is the report's reproducer; cases 2-6 are the neighbouring forms the
 * fix must keep working (the already-accepted option and no-option forms
 * included). */
#include <stdio.h>
#ifdef __arm__

/* case 1: the report's reproducer, unchanged */
__attribute__((noinline)) int f(int x)
{
  __asm__ volatile("dmb ish" ::: "memory");
  return x + 1;
}

/* case 2: dsb with the ishst option */
__attribute__((noinline)) int g(int x)
{
  __asm__ volatile("dsb ishst" ::: "memory");
  return x + 2;
}

/* case 3: dmb with the st option */
__attribute__((noinline)) int h(int x)
{
  __asm__ volatile("dmb st" ::: "memory");
  return x + 3;
}

/* case 4: the sy option was already accepted, in upper case too */
__attribute__((noinline)) int p(int x)
{
  __asm__ volatile("dmb SY" ::: "memory");
  return x + 4;
}

/* case 5: bare dmb, no option: still encodes as sy */
__attribute__((noinline)) int b(int x)
{
  __asm__ volatile("dmb" ::: "memory");
  return x + 5;
}

/* case 6: isb with the sy option */
__attribute__((noinline)) int s(int x)
{
  __asm__ volatile("isb sy" ::: "memory");
  return x + 6;
}

#else
int f(int x) { return x + 1; }
int g(int x) { return x + 2; }
int h(int x) { return x + 3; }
int p(int x) { return x + 4; }
int b(int x) { return x + 5; }
int s(int x) { return x + 6; }
#endif

int main(void)
{
  printf("%d %d %d %d %d %d\n", f(41), g(41), h(41), p(41), b(41), s(41));
  return 0;
}