/* cg:or_flag -- the sticky bit is IT + ORR #1, not ITE + MOV #1 + MOV #0 + ORR. */
typedef unsigned long long u64;
u64 sticky_shift(u64 m, int n)
{
  if (n > 0 && n < 64)
    return (m >> n) | ((m << (64 - n)) != 0);
  return m;
}
unsigned or_ne32(unsigned x, unsigned a, unsigned b) { return x | (a != b); }
