// tcc: no-ccompat
#pragma yasc
// expect: 15
/* The hidden reproducer needs the yasc dialect and an address-taken view
 * variable to reach dead_local_slot as an lval VAR argument. */
int printf(const char *fmt, ...);
__attribute__((noinline)) static int sum2(const int *view p)
{
  return p[0] + p[1];
}
__attribute__((noinline)) static int f(int k)
{
  int a[2] = undefined;
  a[0] = k;
  a[1] = 2 * k;
  const int *view q = &a[0];
  const int *view *pp = &q;
  (void)pp;
  return sum2(q);
}
int main(void)
{
  printf("%d\n", f(5));
  return 0;
}
