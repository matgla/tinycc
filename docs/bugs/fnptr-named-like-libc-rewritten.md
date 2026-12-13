# A call through a function pointer named like a library function is rewritten as that function

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `unary_funcall_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The by-name screens take the name of `vtop->sym` without asking whether that symbol is a function. A function
pointer variable or parameter called `printf`, `sqrt`, `strlen`, `sprintf`, `fputs`, ... is folded or replaced as if
it were the library function, and the pointer is never called.

## Reproducer
`out/fp_name2.c` (judge: o0; hosts `8 7`, tcc -O0, -O1, -O2, -Os `4 2`):

```c
#include <stdio.h>
#include <stddef.h>
static double half(double x) { return x / 2; }
static size_t seven(const char *s) { return 7; }
__attribute__((noinline)) double run(double (*sqrt)(double)) { return sqrt(16.0); }
__attribute__((noinline)) int run2(size_t (*strlen)(const char *)) { return (int)strlen("ab"); }
int main(void)
{
  int a = (int)run(half);
  int b = run2(seven);
  printf("%d %d\n", a, b);
  return 0;
}
```

`out/fp_local.c` (judge: o0; hosts `q 11`): parameters `sprintf` and `fputs`. tcc -O0 prints `abc 0`; -O1, -O2 and
-Os fault (HardFault: the real `fwrite` gets the program's null second argument as its stream).

`out/fp_name.c` (judge: hit; host `calls=3`; -O0 agrees; -O1, -O2, -Os print `hello\nxcalls=0`):

```c
#include <stdio.h>
static int calls;
static int my_printf(const char *f, ...) { calls++; return 100 + calls; }
__attribute__((noinline)) void dump(int (*printf)(const char *, ...))
{
  printf("hello\n");
  printf("x");
  printf("");
}
int main(void)
{
  dump(my_printf);
  printf("calls=%d\n", calls);
  return 0;
}
```

All levels were run on QEMU (`tcc_run`).

## Root cause
`source/frontend/gen/builtin/call.c: unary_funcall_body`, lines 1852-1903 (and 1953, `pf`): `call_name_tok` comes from
`call_func_sym->v` for any symbol. `libcall_by_name_ok` (1870-1872) only rejects `VT_STATIC` and `-fno-builtin`. `regpair_callee`
and `dflt_fn` (lines 1562-1575) do test for a direct call of a function; the name screens do not.

Missing condition: a by-name fold or rewrite needs a direct call of a function symbol, not a variable that holds one.

## Regression lock
none

## Likely fix
Set `call_name_tok` only when `(call_func_sym->type.t & VT_BTYPE) == VT_FUNC` and vtop is that symbol's constant
address (the test already used for `dflt_fn`).

**Fix complexity:** S
