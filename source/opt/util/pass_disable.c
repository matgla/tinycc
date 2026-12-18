/*
 *  TCC IR - TCC_DISABLE_PASS lookup
 *
 *  Copyright (c) 2025 Mateusz Stadnik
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

#define USING_GLOBALS

#include <ctype.h>

#include "ir.h"
#include "opt_utils.h"

#if CONFIG_TCC_DEBUG_ENV

TCC_DBG_ENV_STR(pass_disable_list, "TCC_DISABLE_PASS")

/* Bisection helper: TCC_DISABLE_PASS is a comma/space separated pass-name list. */
int tcc_ir_opt_pass_disabled(const char *name)
{
  const char *disabled = pass_disable_list();
  if (!disabled || !name)
    return 0;
  const char *p = disabled;
  size_t nlen = strlen(name);
  while (*p) {
    while (*p == ',' || isspace((unsigned char)*p))
      p++;
    if (!*p)
      break;
    const char *start = p;
    while (*p && *p != ',' && !isspace((unsigned char)*p))
      p++;
    size_t len = p - start;
    if (len == nlen && strncmp(start, name, len) == 0)
      return 1;
  }
  return 0;
}

#endif /* CONFIG_TCC_DEBUG_ENV */
