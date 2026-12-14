/* ssa:loop_addr_hoist parks global addresses (and pool constants) in
 * registers for a loop: outermost loop first by containment, the function
 * entry as the preheader of a loop headed by the first block, and as many as
 * the loop's live values leave registers for -- across calls in callee-saved
 * registers.  Values are checked; the shapes are the ones the placement and
 * the budget must get right. */
#include <stdio.h>

#define NN 24
#define NONE 9999
struct node { int dist, prev; };
int adj[NN][NN];
struct node nodes[NN];
int qi, qcost, qnode, qdist, enq_count;
struct hh { int n; int dup[8]; int sdup[8]; char sc[8][4]; } hdr = {3, {1, 2, 3}, {4, 5, 6}, {"ab", "cd", "ef"}};
int defdup = 2;
unsigned K[4] = {0x5a827999u, 0x6ed9eba1u, 0x8f1bbcdcu, 0xca62c1d6u};

__attribute__((noinline)) void enqueue(int n, int d, int p)
{
  enq_count += n + d + p;
}

/* dijkstra's relaxation: six globals in a loop that calls on its cold path */
__attribute__((noinline)) void relax(void)
{
  for (qi = 0; qi < NN; qi++) {
    if ((qcost = adj[qnode][qi]) != NONE) {
      if (NONE == nodes[qi].dist || nodes[qi].dist > qcost + qdist) {
        nodes[qi].dist = qdist + qcost;
        nodes[qi].prev = qnode;
        enqueue(qi, qdist + qcost, qnode);
      }
    }
  }
}

/* ispell's ichartostr: a rotated loop whose fast path re-enters at the top,
 * the addresses only on the cold path, with an inner loop there */
__attribute__((noinline)) int expand(char *out, const short *in, int outlen, int canonical)
{
  int ch;
  while (--outlen > 0 && (ch = *in++) != 0) {
    if (ch < 128)
      *out++ = (char)ch;
    else {
      ch -= 128;
      if (!canonical)
        for (int i = hdr.n; --i >= 0;)
          if (hdr.dup[i] == defdup && hdr.sdup[i] == ch) {
            ch = i;
            break;
          }
      const char *s = hdr.sc[ch & 7];
      while ((*out++ = *s++) != '\0')
        ;
      out--;
    }
  }
  *out = '\0';
  return outlen <= 0;
}

/* nested loops, the inner one conditional, constants from the pool */
__attribute__((noinline)) unsigned mix(const unsigned *w, int n)
{
  unsigned a = 1, b = 2;
  for (int r = 0; r < 4; r++)
    for (int i = 0; i < n; i++) {
      a = (a << 5 | a >> 27) + w[i] + K[r] + 0x10325476u;
      if (a & 1)
        for (int j = 0; j < 3; j++)
          b += a ^ K[j] ^ 0x98badcfeu;
    }
  return a ^ b;
}

/* a loop at the very top of the function (its header is the entry block) */
__attribute__((noinline)) int top_loop(int n)
{
again:
  qdist += nodes[n & 7].dist + adj[1][n & 7];
  if (--n > 0)
    goto again;
  return qdist;
}

/* stores through hoisted addresses, interleaved with a pointer that aliases one of them */
__attribute__((noinline)) int alias_loop(int *p, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++) {
    qcost = i;
    *p += qcost;      /* p == &qdist on one call */
    s += qdist + qcost + nodes[i & 7].prev;
    nodes[i & 7].prev = s & 255;
  }
  return s;
}

int main(void)
{
  for (int i = 0; i < NN; i++)
    for (int j = 0; j < NN; j++)
      adj[i][j] = ((i * 7 + j * 13) % 11 == 0) ? NONE : (i * 3 + j * 5) % 17 + 1;
  for (int i = 0; i < NN; i++)
    nodes[i].dist = nodes[i].prev = NONE;
  nodes[0].dist = 0;
  for (qnode = 0; qnode < NN; qnode++) {
    qdist = nodes[qnode].dist == NONE ? 0 : nodes[qnode].dist;
    relax();
  }
  unsigned h = 0;
  for (int i = 0; i < NN; i++)
    h = h * 31 + (unsigned)nodes[i].dist * 7 + (unsigned)nodes[i].prev;
  printf("relax %u %d %d\n", h, enq_count, qi);

  char out[64];
  short in1[] = {'h', 'i', 130, 'x', 129, 0};
  int r = expand(out, in1, 64, 0);
  printf("expand %d %s", r, out);
  r = expand(out, in1, 64, 1);
  printf(" %d %s", r, out);
  r = expand(out, in1, 3, 0);
  printf(" %d %s\n", r, out);

  unsigned w[5] = {1, 22, 333, 4444, 55555};
  printf("mix %08x %08x\n", mix(w, 5), mix(w, 0));
  qdist = 0;
  r = top_loop(9);
  printf("top %d\n", r);
  qdist = 3;
  int a = alias_loop(&qdist, 6);
  int c = 0;
  int b = alias_loop(&c, 6);
  printf("alias %d %d %d %d\n", a, b, qdist, c);
  return 0;
}
