/* docs/bugs/builtin-return-in-inlined-body-returns-from-caller.md:
 * __builtin_return(result) returns from the function that contains it, so a
 * body that uses it must never be expanded into another function.  The
 * auto-inline gate (inline_body_has_apply_args) did not list TOK_builtin_return
 * (nor TOK_builtin_apply): the small static inline `forward` below is expanded
 * into `entry` at -O2/-Os, and its __builtin_return returns from `entry`,
 * skipping the printf and the + 1000.  The always_inline route has the same
 * hole -- it never consults inline_body_has_apply_args -- so `forward_ai` is
 * expanded into `entry_ai` at -O1 and up.
 *
 * The report's reproducer guards __builtin_return with `if (go)`; host gcc 16
 * at -O2/-Os itself miscompiles that branch shape (it returns 0 from entry),
 * so the guard is dropped here -- the bug is in the body's tokens, not in a
 * branch.  The host gcc refuses to compile an always_inline body that uses
 * __builtin_return at all, so the .expect register_test.py writes comes from
 * the #else branch, which computes the same result with a plain call; the
 * report states the expected lines (GCC semantics, agreeing with tcc -O0).
 * `neighbor` keeps ordinary inlining honest: a static inline without frame
 * builtins is still expanded. */
#include <stdio.h>

__attribute__((noinline)) int twice(int x) { return 2 * x; }

static inline int forward(void *args)
{
  void *r = __builtin_apply((void (*)())twice, args, 16);
  __builtin_return(r);
  return 0; /* unreachable; keeps a return statement in the body */
}

__attribute__((noinline)) int entry(int x)
{
  void *a = __builtin_apply_args();
  int r = forward(a);
  printf("after %d\n", r);
  return r + 1000;
}

#ifdef __TINYC__
__attribute__((always_inline)) static inline int forward_ai(void *args)
{
  void *r = __builtin_apply((void (*)())twice, args, 16);
  __builtin_return(r);
  return 0; /* unreachable; keeps a return statement in the body */
}

__attribute__((noinline)) int entry_ai(int x)
{
  void *a = __builtin_apply_args();
  int r = forward_ai(a);
  printf("ai after %d\n", r);
  return r + 1000;
}
#else
__attribute__((noinline)) int entry_ai(int x)
{
  int r = twice(x);
  printf("ai after %d\n", r);
  return r + 1000;
}
#endif

static inline int add7(int x) { return x + 7; }

__attribute__((noinline)) int neighbor(int x)
{
  int r = add7(x);
  printf("nb %d\n", r);
  return r;
}

int main(void)
{
  printf("%d\n", entry(21));
  printf("%d\n", entry_ai(21));
  printf("%d\n", neighbor(100));
  return 0;
}