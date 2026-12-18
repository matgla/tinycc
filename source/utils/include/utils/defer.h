/*
 *  TCC Utilities - Scope-exit defer
 *
 *  Copyright (c) 2026 Mateusz Stadnik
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

#pragma once

typedef void (*tcc_defer_callback)(void);

static inline void tcc_defer_invoke(tcc_defer_callback *slot)
{
  if (*slot) {
    (*slot)();
  }
}

#define TCC_DEFER_CONCAT_(prefix, suffix) prefix##suffix
#define TCC_DEFER_CONCAT(prefix, suffix) TCC_DEFER_CONCAT_(prefix, suffix)

/* Runs callback() at the end of the enclosing scope, in reverse (LIFO) order. */
#define defer(callback)                                                          \
  __attribute__((cleanup(tcc_defer_invoke)))                                     \
      tcc_defer_callback TCC_DEFER_CONCAT(tcc_defer_slot_, __COUNTER__) = (callback)
