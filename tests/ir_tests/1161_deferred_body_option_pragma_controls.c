#include <stdio.h>

#ifdef __TINYC__
#pragma comment(option, "-fsigned-char")
#endif
/* A deferred body must retain signed plain char when the pragma after it
 * changes the live option state before the end-of-TU replay. */
__attribute__((noinline)) int f_deferred(int k) { char c = (char)(k + 100); return c; }
int after_deferred;
#ifdef __TINYC__
#pragma comment(option, "-funsigned-char")
#endif

#ifdef __TINYC__
#pragma comment(option, "-fsigned-char")
#endif
/* The declaration between the body and the next pragma is the already-correct
 * look-ahead control: this body must remain signed as well. */
__attribute__((noinline)) int f_old_control(k) int k; { char c = (char)(k + 100); return c; }
int after_old_control;
#ifdef __TINYC__
#pragma comment(option, "-funsigned-char")
#endif

int main(void) {
    printf("deferred=%d\n", f_deferred(100));
    printf("old_control=%d\n", f_old_control(100));
    return 0;
}
