/* __builtin_alloca must convert its size argument to size_t.
 * Parsed with "e" (decay only), raw float/double bits reached VLA_ALLOC as
 * the size.  Reproducer from docs/bugs/alloca-size-not-converted.md, plus
 * the double variant and an integer-size control case the fix must keep. */
#include <stdio.h>
#include <string.h>

__attribute__((noinline)) int fl(float d){ char *p=__builtin_alloca(d); memset(p,1,(int)d); return p[0]+p[(int)d-1]; }
__attribute__((noinline)) int dl(double d){ char *p=__builtin_alloca(d); memset(p,2,(int)d); return p[0]+p[(int)d-1]; }
__attribute__((noinline)) int il(int n){ char *p=__builtin_alloca(n); memset(p,3,n); return p[0]+p[n-1]; }

int main(void){
    printf("%d\n",fl(24.0f));
    printf("%d\n",dl(6.0));
    printf("%d\n",il(5));
    return 0;
}