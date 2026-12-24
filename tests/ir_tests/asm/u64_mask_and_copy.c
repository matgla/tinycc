/* ra:and64_test_half -- a 64-bit mask test with a zero word reads one word;
   ra:tmp_into_var -- `m <<= 1` on a 64-bit variable needs no copy. */
typedef unsigned long long u64;
int bit52(u64 x) { return (x & (1ull << 52)) != 0; }
int bit3(u64 x) { return (x & 8) == 0; }
u64 norm(u64 m, int *e)
{
  int k = 0;
  while (m < (1ull << 55))
  {
    m <<= 1;
    k--;
  }
  *e = k;
  return m;
}
