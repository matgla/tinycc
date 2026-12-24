/* C header of yasc module stddef (stddef.yc), written by tcc -fmodule-header.
   Do not edit: it is written again when the module's interface changes. */
#ifndef YASC_MODULE_STDDEF_H
#define YASC_MODULE_STDDEF_H

#ifndef NULL
#define NULL ((void *)0)
#endif
#undef offsetof
#define offsetof(type, member) ((size_t) & ((type *)0)->member)
#if !defined(__YASC__) && defined(__STDC_VERSION__) && __STDC_VERSION__ > 201710L
#define unreachable() __builtin_unreachable()
#endif
#ifndef _WINT_T
#define _WINT_T
#endif
#define __STDC_VERSION_STDDEF_H__ 202311L

#ifdef __YASC__
#pragma yasc import stddef
#else
typedef __SIZE_TYPE__ size_t;
typedef __PTRDIFF_TYPE__ ptrdiff_t;
typedef __WCHAR_TYPE__ wchar_t;
typedef __WINT_TYPE__ wint_t;
#ifndef __yasc_def_stddef_max_align_t
#define __yasc_def_stddef_max_align_t
typedef union {
  long long __ll;
  long double __ld;
} max_align_t;
#endif
#if defined ( __STDC_VERSION__ ) && __STDC_VERSION__ > 201710L
typedef typeof (nullptr) nullptr_t;
#endif
#endif

#endif
