/* tcc_ir_opt_tail_recursion: loops for the first three, calls for the rest. */
int fact(int n)
{
  if (n <= 1)
    return 1;
  return n * fact(n - 1);
}

int gcd(int a, int b)
{
  if (b == 0)
    return a;
  return gcd(b, a % b);
}

int steps(int n)
{
  if (n <= 0)
    return n;
  if (n & 1)
    return 3 + steps(n - 1);
  return -5 + steps(n - 2);
}

int mixed(int n)
{
  if (n <= 0)
    return 1;
  if (n & 1)
    return n + mixed(n - 1);
  return n * mixed(n - 1);
}

int *seen;
int addr(int n)
{
  seen = &n;
  if (n <= 0)
    return *seen;
  return 7 + addr(n - 1);
}

/* the tail call loops at the top, the other one expands one level and that
   copy's own tail call loops too: one call left */
int fib(int n)
{
  if (n <= 1)
    return n;
  return fib(n - 1) + fib(n - 2);
}
