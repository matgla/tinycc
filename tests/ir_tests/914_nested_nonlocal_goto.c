/* Non-local goto from nested functions to the parent's __label__: from the
 * child, from a child called by a sibling (the goto three frames down), and a
 * child called through a trampoline that takes no goto.  The jmp_buf holds
 * x86_64's rbx rbp r12-r15 rsp + resume (10 words of PTR_SIZE). */
#include <stdio.h>
__attribute__((noinline)) void call(void (*f)(int), int v) { f(v); }
__attribute__((noinline)) int find(const int *a, int n, int want) {
  __label__ found;
  int idx = -1, steps = 0;
  long long keep = 0x1122334455667788LL;
  void probe(int i) { steps++; if (a[i] == want) { idx = i; goto found; } }
  void two(int i) {
    void inner(void) { if (i == 3) probe(5); }   /* a sibling's goto, two frames down */
    inner();
  }
  for (int i = 0; i < n; i++) { probe(i); two(i); }
  return -1;
found:
  printf("found at %d after %d steps keep=%llx\n", idx, steps, keep);
  call(probe, 0);              /* through the trampoline: no goto taken unless a[0]==want */
  return idx;
}
int main(void) {
  int a[] = {4, 8, 15, 16, 23, 42};
  printf("%d\n", find(a, 6, 23));
  printf("%d\n", find(a, 6, 99));
  printf("%d\n", find(a, 6, 42));
  return 0;
}
