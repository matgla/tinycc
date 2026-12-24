/* docs/bugs/cleanup-of-vla-gets-slot-address.md: the cleanup function of a
 * VLA must receive the address of the array (the base pointer loaded from
 * the VLA's frame slot), not the address of the slot itself.
 * run_call  -> try_call_scope_cleanup, noinline cleanup (call path, all -O)
 * run_inline-> small cleanup fn: auto-inline candidate (-O1+: the
 *              try_inline_cleanup_call path, -O0: the call path)
 * run_goto  -> cleanup on the leave_scope path (loop with continue)
 * run_plain -> a non-VLA local: the gaddrof path must keep working */
#include <stdio.h>

static int seen;

__attribute__((noinline)) void done_noinline(void *p) { seen += *(int *)p; }

static void done_inline(void *p) { seen += *(int *)p; }

__attribute__((noinline)) void run_call(int n)
{
  int a[n] __attribute__((cleanup(done_noinline)));
  a[0] = 42;
  a[n - 1] = n;
}

__attribute__((noinline)) void run_inline(int n)
{
  int a[n] __attribute__((cleanup(done_inline)));
  a[0] = 7;
}

__attribute__((noinline)) int run_goto(int n)
{
  int total = 0;
  for (int i = 0; i < n; i++)
  {
    int a[n] __attribute__((cleanup(done_noinline)));
    a[0] = i + 1;
    if (i == 1)
      continue; /* scope exit with a pending cleanup: try_call_cleanup_goto */
    total += a[0];
  }
  return total; /* 1 + 3: the i == 1 trip continues */
}

__attribute__((noinline)) void run_plain(void)
{
  int x __attribute__((cleanup(done_noinline))) = 5;
  (void)x;
}

int main(void)
{
  run_call(5);   /* seen += 42 */
  run_inline(3); /* seen += 7  */
  int t = run_goto(3); /* seen += 1 + 2 + 3, returns 4 */
  run_plain();   /* seen += 5 */
  printf("%d %d\n", seen, t);
  return 0;
}
