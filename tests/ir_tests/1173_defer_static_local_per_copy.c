/* A `static` local in a defer body is one object, however many exit paths
 * replay the body (docs/bugs/defer-static-local-per-copy.md): the copies
 * must share the object, and its initializer must run once.  Neighbouring
 * cases that were already right stay right: two defers using the same
 * name, a static in an inner block, a defer in a loop, and a plain
 * static outside any defer. */
#pragma yasc
extern int printf(const char *, ...);

__attribute__((noinline)) int f(int a)
{
  defer { static int cnt; cnt++; printf("cnt %d\n", cnt); }
  if (a)
    return 1;
  return 2;
}

__attribute__((noinline)) int g(int a)
{
  defer { static int base = 10; base += 1; printf("base %d\n", base); }
  if (a)
    return 1;
  return 2;
}

__attribute__((noinline)) int h(int a)
{
  defer
  {
    static int n;
    static int arr[2] = {100, 200};
    n++;
    arr[0] += n;
    printf("h %d %d %d\n", n, arr[0], arr[1]);
  }
  if (a)
    return 1;
  return 2;
}

__attribute__((noinline)) void two(int a)
{
  defer { static int cnt; cnt++; printf("first %d\n", cnt); }
  defer { static int cnt; cnt++; printf("second %d\n", cnt); }
  if (a)
    return;
}

__attribute__((noinline)) void nested(int a)
{
  defer
  {
    defer { static int x; x++; printf("nested %d\n", x); }
    printf("outer defer\n");
  }
  if (a)
    return;
}

__attribute__((noinline)) void inner_block(int a)
{
  defer
  {
    {
      static int y;
      y++;
      printf("y %d\n", y);
    }
  }
  if (a)
    return;
}

__attribute__((noinline)) void loop_defer(void)
{
  for (int i = 0; i < 3; i++)
  {
    defer { static int k; k++; printf("loop %d %d\n", i, k); }
  }
}

__attribute__((noinline)) void single(void)
{
  defer { static int s; s++; printf("single %d\n", s); }
}

__attribute__((noinline)) void plain(void)
{
  static int c;
  c++;
  printf("plain %d\n", c);
}

int main(void)
{
  f(1);
  f(0);
  f(1);
  g(1);
  g(0);
  g(1);
  h(1);
  h(0);
  two(1);
  two(0);
  nested(1);
  nested(0);
  nested(1);
  inner_block(1);
  inner_block(0);
  loop_defer();
  single();
  single();
  plain();
  plain();
  return 0;
}
