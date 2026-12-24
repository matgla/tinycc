/* A redefinition that changes only the kind (object-like vs function-like)
   keeps the body, so macro_is_equal said "same macro" and no diagnostic. */
#define B 1
#define B() 1
int f(void) { return B(); }
