/* A fatal error inside a struct/enum body ends the parse through the recovery
 * points; the heap state a definition pushed on the cleanup stack must be
 * freed through the registered pointer: stk_push records the ADDRESS OF THE
 * VARIABLE THAT HOLDS a buffer, and every cleanup frees *that address.  The
 * first version of the stack-shrink fix registered the buffer itself, so an
 * error in a packed enum's body freed its first words (SIGSEGV) and an error
 * in a plain enum's body leaked it
 * (docs/bugs/struct-nesting-overflows-stack.md, review finding).
 *
 * Each case carries a second, independent error after it: a compiler that dies
 * in the first case's cleanup never reports the second, so the test fails
 * there and passes once the cleanup frees the definition itself.
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#if defined PACKED_ENUM_ERROR
enum __attribute__((packed)) E { X = 1/0 };
enum Second { Y = 1/0 };
#elif defined PLAIN_ENUM_ERROR
enum E { X = 1/0 };
enum Second { Y = 1/0 };
#endif

int main(void) { return 0; }