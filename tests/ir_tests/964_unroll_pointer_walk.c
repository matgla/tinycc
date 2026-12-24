/* ssa:loop_unroll_partial: pointer-walking loops -- `p < end`, `p != end`,
 * `p <= last`, copies `*d++ = *s++`, a step that does not divide the
 * distance, byte and 16-byte strides, a downward walk -- over lengths around
 * the unroll factors.  The pointers' values after the loop are part of the
 * result. */
#include <stdio.h>

int a[1100], b[1100];
signed char ca[1100], cb[1100];
struct s16 { int x, y, z, w; } sa[300];
struct s12 { int x, y, z; } sb[300];
const int *left_p;

__attribute__((noinline)) int walk_lt(const int *p, const int *e) { int s = 0; for (; p < e; p++) s += *p; left_p = p; return s; }
__attribute__((noinline)) int walk_ne(const int *p, const int *e) { unsigned s = 0; while (p != e) s = s * 3 + *p++; left_p = p; return s; }
__attribute__((noinline)) void copy_ne(int *d, const int *s, const int *e) { while (s != e) *d++ = *s++; }
__attribute__((noinline)) int step2_lt(const int *p, const int *e) { int s = 0; for (; p < e; p += 2) s += *p; left_p = p; return s; }
__attribute__((noinline)) int walk_le(const int *p, const int *last) { int s = 0; for (; p <= last; p++) s ^= *p; return s; }
__attribute__((noinline)) int bytes_lt(const signed char *p, const signed char *e) { int s = 0; while (p < e) s += *p++; return s; }
__attribute__((noinline)) int s16_walk(const struct s16 *p, const struct s16 *e) { int s = 0; for (; p != e; p++) s += p->x - p->w; return s; }
__attribute__((noinline)) int s12_walk(const struct s12 *p, const struct s12 *e) { int s = 0; for (; p < e; p++) s += p->y; return s; }
__attribute__((noinline)) int down_walk(const int *lo, const int *p) { unsigned s = 0; while (p > lo) s = s * 7 + *--p; left_p = p; return s; }
__attribute__((noinline)) void cp(signed char *d, const signed char *s, int n) { while (n-- > 0) *d++ = *s++; }
__attribute__((noinline)) void cp_u(signed char *d, const signed char *s, unsigned n) { while (n--) *d++ = *s++; }
__attribute__((noinline)) void fill_ne(int *p, int *e, int v) { while (p != e) *p++ = v++; }
__attribute__((noinline)) int idx_ptr(const int *a0, int n) { int s = 0; for (const int *p = a0; p < a0 + n; p++) s += *p * 2; return s; }

static unsigned long long sum(const int *x, int n) { unsigned long long h = 0; for (int i = 0; i < n; i++) h = h * 31 + (unsigned)x[i]; return h; }
static unsigned long long csum(const signed char *x, int n) { unsigned long long h = 0; for (int i = 0; i < n; i++) h = h * 31 + (unsigned char)x[i]; return h; }

int main(void)
{
  for (int i = 0; i < 1100; i++) { a[i] = i * 7 - 300; ca[i] = (signed char)(i * 5 + 1); }
  for (int i = 0; i < 300; i++) { sa[i].x = i; sa[i].w = i * 3; sb[i].y = i * 11; }
  int ns[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 100, 1001};
  unsigned long long h = 0;
  for (unsigned k = 0; k < sizeof ns / sizeof ns[0]; k++)
  {
    int n = ns[k], m = n < 290 ? n : 290;
    long long r[16];
    r[0] = walk_lt(a, a + n); r[1] = left_p - a;
    r[2] = walk_ne(a + 1, a + 1 + n); r[3] = left_p - a;
    for (int i = 0; i < 1100; i++) b[i] = -1;
    copy_ne(b + 2, a, a + n); r[4] = (long long)sum(b, n + 4);
    r[5] = step2_lt(a, a + n); r[6] = left_p - a;
    r[7] = n ? walk_le(a + 3, a + 2 + n) : 0;
    r[8] = bytes_lt(ca, ca + n);
    r[9] = s16_walk(sa, sa + m) + s12_walk(sb, sb + m);
    r[10] = down_walk(a, a + n); r[11] = left_p - a;
    for (int i = 0; i < 1100; i++) cb[i] = 0;
    cp(cb + 1, ca, n); cp(cb + 1050, ca, -n); r[12] = (long long)csum(cb, n + 3);
    cp_u(cb, ca + 3, n); r[13] = (long long)csum(cb, n + 3);
    fill_ne(b, b + n, n); r[14] = (long long)sum(b, n + 1);
    r[15] = idx_ptr(a + 5, n);
    printf("n=%d", n);
    for (int x = 0; x < 16; x++) printf(" %lld", r[x]);
    printf("\n");
    for (int x = 0; x < 16; x++) h = h * 1000003u + (unsigned long long)r[x];
  }
  /* overlapping copies: the copies run in order, so a forward copy smears */
  for (int i = 0; i < 40; i++) b[i] = i;
  copy_ne(b + 1, b, b + 37);
  cp(cb + 2, cb, 33);
  printf("%llu %llu\n", sum(b, 40), csum(cb, 40));
  printf("%llu\n", h);
  return 0;
}
