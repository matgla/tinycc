/* A member access on a value that is not a struct or union is an error
 * ("struct or union expected"); tcc died of SIGSEGV in find_field, which read
 * type->ref of a scalar (docs/bugs/member-access-on-non-struct-segfault.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#if defined INT_DOT
int f(int o) { return o.v; }
#elif defined INT_PTR_ARROW
int f(int *o) { return o->v; }
#elif defined ATOMIC_BOOL_ARROW
int f(_Atomic _Bool *o) { return o->__val; }
#endif

int main(void) { return 0; }
