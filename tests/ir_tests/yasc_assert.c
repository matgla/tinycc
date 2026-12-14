/* @assert(EXPR) and `alias void NAME(bool e) = @assert;` (builtin/misc.c):
 * C's assert as a yasc builtin.  A failure calls __assert_fail(expr, file,
 * line, func) -- the text as written, macros unexpanded -- and with NDEBUG
 * defined where @assert is written the operand is checked, not evaluated.
 * This __assert_fail jumps back instead of aborting, so one run sees each. */
#include <setjmp.h>
extern int printf(const char *, ...);

static jmp_buf back;

/* the file name without its directories (the build passes a full path) */
static const char *base(const char *p)
{
  const char *b = p;
  for (; *p; p++)
    if (*p == '/')
      b = p + 1;
  return b;
}

void __assert_fail(const char *expr, const char *file, unsigned int line, const char *func)
{
  printf("fail [%s] %s:%u %s\n", expr, base(file), line, func);
  longjmp(back, 1);
}

#pragma yasc

#define LIMIT 4
constexpr int FLOOR = 0;

static int calls;
static int count(void)
{
  return ++calls;
}

alias void expect(bool e) = @assert;

static void in_range(int n)
{
  @assert(n < LIMIT && n >= FLOOR);
  printf("in range %d\n", n);
}

static int deref(int *?p)
{
  @assert(p != nullptr); /* narrows p: no "may be null" below */
  return *p;
}

int main(void)
{
  int v = 7, *?q = &v;

  if (!setjmp(back))
    in_range(2);
  if (!setjmp(back))
    in_range(9);
  if (!setjmp(back))
    printf("deref %d\n", deref(q));
  if (!setjmp(back))
  {
    /* over lines, a call, a comma inside parentheses */
    expect(count() == 1 &&
           (v, count()) == 3);
    printf("not reached\n");
  }
  printf("calls %d\n", calls);
#define NDEBUG
  @assert(count() > 100); /* not evaluated */
  expect(count() > 100);
#undef NDEBUG
  printf("calls %d\n", calls);
  return 0;
}
