/* docs/bugs/aligned-attribute-repeated-last-wins.md: repeated aligned
 * attributes must keep the largest alignment, not the last one. */
#include <stdio.h>
#include <stddef.h>

/* the report's reproducer: largest (16) wins over the later 4 */
__attribute__((aligned(16), aligned(4))) char v;

/* neighbouring cases the fix must keep */
__attribute__((aligned(4), aligned(16))) char w; /* raising: 16 either way */
__attribute__((aligned(8))) char x;              /* single attribute: 8 */
__attribute__((aligned(4))) char y;              /* single attribute: 4 */
__attribute__((aligned(16))) __attribute__((aligned(4))) char z; /* two lists: 16 */

struct S {
    char a;
    __attribute__((aligned(8), aligned(2))) char b; /* member: 8 */
};

int main(void) {
    printf("%d %d %d %d %d\n", (int)__alignof__(v), (int)__alignof__(w), (int)__alignof__(x), (int)__alignof__(y),
           (int)__alignof__(z));
    printf("%d %d\n", (int)sizeof(struct S), (int)offsetof(struct S, b));
    return 0;
}