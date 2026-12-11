/* The late LICM takes the invariant product out of a loop's MLA:
 * `r += d0 * 7 + a[i]` keeps only an ADD in the loop, `d0 * 7` once before. */
int prod(const int *a, int d0, int n)
{
  int r = 0;
  for (int i = 0; i < n; i++)
    r += d0 * 7 + a[i];
  return r;
}
