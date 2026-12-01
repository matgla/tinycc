/* <iso646.h> (C23 7.9): alternative spellings of operators.  tcc's own
   header: in yasc the words are operators (`#pragma tcc iso646`), as C++ has
   them -- not macros, so nothing rewrites them where they are not meant as
   operators' spellings; in C, the macros. */
#ifndef _ISO646_H
#define _ISO646_H

#ifndef __cplusplus
#if defined(__YASC__) && defined(__TINYC__)
#pragma tcc iso646
#else
#define and &&
#define and_eq &=
#define bitand &
#define bitor |
#define compl ~
#define not !
#define not_eq !=
#define or ||
#define or_eq |=
#define xor ^
#define xor_eq ^=
#endif
#endif

#endif /* _ISO646_H */
