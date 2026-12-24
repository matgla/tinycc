/* C header of yasc module stdarg (stdarg.yc), written by tcc -fmodule-header.
   Do not edit: it is written again when the module's interface changes. */
#ifndef YASC_MODULE_STDARG_H
#define YASC_MODULE_STDARG_H

#define va_start __builtin_va_start
#define va_arg(ap, type) __builtin_va_arg(ap, type)
#define va_copy __builtin_va_copy
#define va_end __builtin_va_end
/* glibc's libio.h tests it, and takes __gnuc_va_list for its own */
#define _VA_LIST_DEFINED
#define __STDC_VERSION_STDARG_H__ 202311L

#ifdef __YASC__
#pragma yasc import stdarg
#else
typedef __builtin_va_list va_list;
typedef __builtin_va_list __gnuc_va_list;
#endif

#endif
