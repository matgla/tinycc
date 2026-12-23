/* The parameter spelling is part of the definition too. */
#define E(a) a
#define E(b) b
int f(void) { return E(1); }
