/* Regression for docs/bugs/auto-initializer-statement-expr-label-duplicate.md:
 * an `auto` / `__auto_type` declaration parses its initializer twice (once
 * unevaluated for the type, then for real).  A label defined inside a
 * statement expression of the initializer was pushed LABEL_DEFINED by the
 * first parse and the replay then rejected it as "duplicate label". */
#pragma yasc
extern int printf(const char *, ...);

/* the report's reproducer: the goto skips `r = 99` */
__attribute__((noinline)) int f(int k)
{
  __auto_type x = ({ int r = k; goto l; r = 99; l: r + 1; });
  return x;
}

/* two statement expressions, each defining its own label */
__attribute__((noinline)) int g(int k)
{
  __auto_type a = ({ int r = k; goto l1; r = 2; l1: r + 1; });
  __auto_type b = ({ int s = k; goto l2; s = 3; l2: s + 2; });
  return a + b;
}

/* nested statement expressions, each with its own label */
__attribute__((noinline)) int h(int k)
{
  __auto_type z = ({
    int inner = ({ int t = k; goto n; t = 0; n: t + 5; });
    int r = inner;
    goto m;
    r = 0;
    m: r;
  });
  return z;
}

/* a goto inside the initializer to a label defined after the declaration:
 * the forward reference must survive both parses */
__attribute__((noinline)) int i(int k)
{
  __auto_type x = ({ if (k) goto out; k + 1; });
out:
  return x;
}

/* C23 `auto` with the same shape as the reproducer */
__attribute__((noinline)) int j(int k)
{
  auto y = ({ int r = k; goto m; r = 7; m: r; });
  return y;
}

int main(void)
{
  printf("%d\n", f(4)); /* 5 */
  printf("%d\n", g(4)); /* 5 + 6 = 11 */
  printf("%d\n", h(4)); /* 9 */
  printf("%d\n", i(0)); /* 1, the goto not taken */
  printf("%d\n", j(4)); /* 4 */
  return 0;
}