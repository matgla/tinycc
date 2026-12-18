/* <yasc.h> - errno and syscall glue for the yasc dialect's error unions.
 *
 * In a function returning `!T`:
 *   int fd = try_errno(open(path, O_RDONLY));  -- negative: return errno
 *   void *p = try_null(malloc(n));              -- NULL: return errno
 *   int n = try_neg(raw_syscall(...));          -- negative: return -result
 * error_name(e) (a builtin) gives an error's name, strerror(e) the message
 * of an errno value.  See tinycc docs/plans/yasc_errors.md.
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

/* C header of yasc module yasc (yasc.yc), written by tcc -fmodule-header.
   Do not edit: it is written again when the module's interface changes. */
#ifndef YASC_MODULE_YASC_H
#define YASC_MODULE_YASC_H

#ifndef __YASC__
#error "yasc.h is for the yasc dialect: -std=yasc or #pragma yasc"
#endif
/* yasc itself: its macros expand as yasc (error_from is a keyword) */
#pragma yasc

#include <errno.h>

#define try_errno(expr)                                                                                                \
  ({                                                                                                                   \
    __typeof__(expr) __yasc_r = (expr);                                                                                \
    if (__yasc_r < 0)                                                                                                  \
      return error_from(errno);                                                                                        \
    __yasc_r;                                                                                                          \
  })

#define try_null(expr)                                                                                                 \
  ({                                                                                                                   \
    __typeof__(expr) __yasc_p = (expr);                                                                                \
    if (!__yasc_p)                                                                                                     \
      return error_from(errno);                                                                                        \
    __yasc_p;                                                                                                          \
  })

#define try_neg(expr)                                                                                                  \
  ({                                                                                                                   \
    __typeof__(expr) __yasc_r = (expr);                                                                                \
    if (__yasc_r < 0)                                                                                                  \
      return error_from(-__yasc_r);                                                                                    \
    __yasc_r;                                                                                                          \
  })

#ifdef __YASC__
#pragma yasc import yasc
#else
#endif

#endif
