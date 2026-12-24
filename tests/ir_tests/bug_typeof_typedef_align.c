/* docs/bugs: typeof-typedef-loses-alignment */
#include <stdio.h>
#include <stddef.h>
typedef int A __attribute__((aligned(16)));
struct S { char c; __typeof__(A) m; };
struct V { char c; A m; };
struct P { char c; A *m; };
struct Q { char c; __typeof__(A) *m; };
struct R { char c; __typeof__(A *) m; };
struct U { char c; __typeof__(int __attribute__((aligned(8)))) m; };
struct W { char c; _Atomic(A) m; };
int main(void)
{
  printf("%d %d\n", (int)sizeof(struct S), (int)offsetof(struct S, m));
  printf("%d %d\n", (int)sizeof(struct V), (int)offsetof(struct V, m));
  printf("%d %d\n", (int)sizeof(struct P), (int)offsetof(struct P, m));
  printf("%d %d\n", (int)sizeof(struct Q), (int)offsetof(struct Q, m));
  printf("%d %d\n", (int)sizeof(struct R), (int)offsetof(struct R, m));
  printf("%d %d\n", (int)sizeof(struct U), (int)offsetof(struct U, m));
  printf("%d %d\n", (int)sizeof(struct W), (int)offsetof(struct W, m));
  printf("%d %d %d\n", (int)_Alignof(A), (int)_Alignof(__typeof__(A)), (int)__alignof__(__typeof__(A)));
  return 0;
}
