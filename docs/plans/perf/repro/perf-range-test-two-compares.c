int f(int c) { return c >= 'a' && c <= 'z'; }
int g(int);
int h(int c) { if (c >= '0' && c <= '9') return g(c); return 0; }
