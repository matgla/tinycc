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
