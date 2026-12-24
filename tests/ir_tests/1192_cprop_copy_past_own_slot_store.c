/* ssa:cprop forwarded the copy `T = n` past the store `n = T + 1` into n's own
 * slot, which its scan took for a store through a pointer.  Once inlined,
 * `marks[(*nmarks)++] = idx` wrote marks[n + 1] (the native tcc's jump
 * threading did, and then cleared a byte at a garbage index). */
#include <stdio.h>
#include <stdlib.h>
#define MAXM 204
typedef struct { int next[16]; int kind[16]; int n; } IR;
__attribute__((noinline)) int skip(IR *ir, int i) { while (i < ir->n && ir->kind[i] == 2) i++; return i; }
static int follow(IR *ir, int idx, unsigned char *visited, int *marks, int *nmarks)
{
  int n = ir->n, hops = 0;
  while (idx < n && hops < 100 && *nmarks < MAXM) {
    if (visited[idx]) break;
    visited[idx] = 1;
    marks[(*nmarks)++] = idx;
    int k = ir->kind[idx];
    if (k == 2) { idx = skip(ir, idx); continue; }
    if (k != 1) break;
    int t = ir->next[idx];
    if (t < 0) break;
    if (t > n) break;
    hops++;
    idx = t;
  }
  return idx;
}
__attribute__((noinline)) int run(IR *ir)
{
  int sum = 0;
  unsigned char *visited = calloc(ir->n, 1);
  for (int i = 0; i < ir->n; i++) {
    int target = ir->next[i];
    if (target < 0 || target >= ir->n) continue;
    int marks[MAXM];
    int nmarks = 0;
    int t = follow(ir, target, visited, marks, &nmarks);
    for (int k = 0; k < nmarks; k++) { sum = sum * 7 + marks[k]; visited[marks[k]] = 0; }
    sum += t;
  }
  free(visited);
  return sum;
}
int main(void)
{
  static IR ir = {{3, -1, 4, 5, 1, 0, 2, 1}, {1, 0, 2, 1, 1, 1, 2, 1}, 8};
  printf("%d\n", run(&ir));
  return 0;
}
