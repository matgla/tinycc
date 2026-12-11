static inline _Bool ident(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
int f(const char *p, int n) { int i = 0; while (i < n && ident(p[i])) i++; return i; }
