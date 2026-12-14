/* A variably sized struct through varargs (caller side), see vla.c. */
void vla_print(int, ...);
int main(void)
{
  for (int z = 1; z <= 9; z += 4)
  {
    struct { char a[z]; } x, y, w;
    for (int i = 0; i < z; i++)
      x.a[i] = 'a' + i, y.a[i] = 'A' + i, w.a[i] = '0' + i;
    vla_print(z, x, 1, y, 2, w, 3);
  }
  return 0;
}
