/* <yasc_src.h> - yasc_src, the type of @src(): where the code is.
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

/* C header of yasc module yasc_src (yasc_src.yc), written by tcc -fmodule-header.
   Do not edit: it is written again when the module's interface changes. */
#ifndef YASC_MODULE_YASC_SRC_H
#define YASC_MODULE_YASC_SRC_H

#ifdef __TINYC__

#define YASC_SRC (@src())
#define YASC_SRC_FILE(at) ((at).file)
#define YASC_SRC_FUNC(at) ((at).func)
#define YASC_SRC_MODULE(at) ((at).module)

#else

/* The same layout: each name in the header is its distance from its own
   word. */
struct __yasc_src_fn
{
  __INTPTR_TYPE__ file, func, module;
};

struct __yasc_src
{
  const struct __yasc_src_fn *__fn;
  unsigned line;
};

#define __yasc_src_name(w) ((const char *)&(w) + (w))
#define YASC_SRC_FILE(at) __yasc_src_name((at).__fn->file)
#define YASC_SRC_FUNC(at) __yasc_src_name((at).__fn->func)
#define YASC_SRC_MODULE(at) __yasc_src_name((at).__fn->module)

static inline const struct __yasc_src_fn *__yasc_src_fn_set(struct __yasc_src_fn *h, const char *file,
                                                            const char *func)
{
  h->file = (__INTPTR_TYPE__)file - (__INTPTR_TYPE__)&h->file;
  h->func = (__INTPTR_TYPE__)func - (__INTPTR_TYPE__)&h->func;
  h->module = (__INTPTR_TYPE__)"" - (__INTPTR_TYPE__)&h->module;
  return h;
}

/* A distance between two objects is no constant for a C compiler: the
   header is filled in where it is passed. */
#define YASC_SRC                                                                                                       \
  (__extension__({                                                                                                     \
    static struct __yasc_src_fn __yasc_src_here;                                                                       \
    (struct __yasc_src){__yasc_src_fn_set(&__yasc_src_here, __FILE__, __func__), __LINE__};                            \
  }))

#endif

#ifdef __YASC__
#pragma yasc import yasc_src
#else
typedef struct __yasc_src yasc_src;
#endif

#endif
