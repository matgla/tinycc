static inline _Bool digit(char c) { return c >= '0' && c <= '9'; }
int d(const char *p) { int n = 0; while (digit(p[n])) n++; return n; }

int g(int);
int plain(const char *p) { char c = *p; if (c == 'a') return g(1); if (c == 'b') return g(2); return 0; }
