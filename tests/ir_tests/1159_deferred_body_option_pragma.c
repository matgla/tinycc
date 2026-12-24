#include <stdio.h>

#ifdef __TINYC__
#pragma comment(option, "-fsigned-char")
#endif
/* Deferred body (new-style definition): compiled at the end of the TU,
 * after the -funsigned-char pragma below. */
__attribute__((noinline)) int f_deferred(int k) { char c = (char)(k + 100); return c; }
#ifdef __TINYC__
#pragma comment(option, "-funsigned-char")
#endif

#ifdef __TINYC__
#pragma comment(option, "-fsigned-char")
#endif
/* Old-style definition: the look-ahead token after '}' is the next pragma,
 * so it runs before the body is compiled from its saved tokens. */
__attribute__((noinline)) int f_old(k) int k; { char c = (char)(k + 100); return c; }
#ifdef __TINYC__
#pragma comment(option, "-funsigned-char")
#endif
int after_old;

/* Defined under -funsigned-char, with a declaration between the body and
 * the next pragma: the look-ahead does not reach the pragma, so this one
 * was already right.  A fix must keep it unsigned. */
#ifdef __TINYC__
#pragma comment(option, "-funsigned-char")
#endif
__attribute__((noinline)) int f_unsigned(k) int k; { char c = (char)(k + 100); return c; }
int after_uns;
#ifdef __TINYC__
#pragma comment(option, "-fsigned-char")
#endif

static int g_late = 1;
/* Reads a non-const static: late re-optimization replays the saved body
 * after the whole file, under the -funsigned-char pragma below. */
__attribute__((noinline)) int f_late(k) int k; { char c = (char)(k + 100 * g_late); return c; }
int after_late;
#ifdef __TINYC__
#pragma comment(option, "-funsigned-char")
#endif

int main(void) {
    printf("deferred=%d\n", f_deferred(100));
    printf("old=%d\n", f_old(100));
    printf("unsigned=%d\n", f_unsigned(100));
    printf("late=%d\n", f_late(100));
    return 0;
}
