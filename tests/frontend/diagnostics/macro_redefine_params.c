/* The same body with another parameter list is a different macro (C11 6.10.3p2). */
#define D(x) 7
#define D(x, y) 7
int f(void) { return D(1, 2); }
