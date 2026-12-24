typedef struct { const char *ptr; unsigned len; } W;
int cmp(const char *, const char *, unsigned);
int f(const W *a, unsigned n, const char *w, unsigned len) {
  for (unsigned i = 0; i < n; ++i) if (a[i].len == len && cmp(a[i].ptr, w, len) == 0) return 1;
  return 0;
}
int any(char c, const char *s, unsigned n) { for (unsigned i = 0; i < n; ++i) if (s[i] == c) return 1; return 0; }
static inline _Bool in(char c, const char *s, unsigned n) { for (unsigned i = 0; i < n; ++i) if (s[i] == c) return 1; return 0; }
int count(const char *p, int n, const char *s, unsigned m) { int r = 0; for (int i = 0; i < n; i++) if (in(p[i], s, m)) r++; return r; }
int g(int);
int calls(const int *a, unsigned n) { for (unsigned i = 0; i < n; ++i) if (g(a[i])) return 1; return 0; }
