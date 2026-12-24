/* <iso646.h> (C23 7.9): alternative spellings of operators.  tcc's own
   header: in yasc the words are operators (`#pragma tcc iso646`), as C++ has
   them -- not macros, so nothing rewrites them where they are not meant as
   operators' spellings; in C, the macros.

   Copyright (c) 2026 Mateusz Stadnik

   This library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2 of the License, or (at your option) any later version.

   This library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public
   License along with this library; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */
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
