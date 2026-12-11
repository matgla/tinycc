/* ssa:load_cse forwards the value of `out[k] = v` into a later `out[k]` read
 * through the same PARAM base and index: the base's STORE_INDEXED is a read
 * of it, not a definition (which made the PARAM "unstable" and turned the
 * forward and every LOAD_INDEXED CSE on it off). */
int fwd(int *out, int d0, int n)
{
  int r = 0;
  for (int i = 0; i < n; i++)
  {
    out[i & 7] = d0 + i;
    r += d0 * 3 + out[i & 7];
  }
  return r;
}

/* a store through another pointer in between may hit out[i & 7]: reload */
int kept(int *out, int *other, int n)
{
  int r = 0;
  for (int i = 0; i < n; i++)
  {
    out[i & 7] = i;
    other[i & 3] = r;
    r += out[i & 7];
  }
  return r;
}
