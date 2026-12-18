/*
 *  TCC Memory Utilities - Scope-owned pointers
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

#include "memory/unique_ptr.h"

#include "tcc.h"

#include <string.h>

static void *tcc_unique_ptr_load(const void *owner)
{
  void *value;

  memcpy(&value, owner, sizeof(value));
  return value;
}

static void tcc_unique_ptr_store(void *owner, void *value)
{
  memcpy(owner, &value, sizeof(value));
}

void *tcc_unique_ptr_release(void *owner)
{
  void *value = tcc_unique_ptr_load(owner);

  tcc_unique_ptr_store(owner, NULL);
  return value;
}

void tcc_unique_ptr_reset(void *owner, void *value)
{
  void *old_value = tcc_unique_ptr_load(owner);

  if (old_value == value) {
    return;
  }

  tcc_unique_ptr_store(owner, value);
  tcc_free(old_value);
}

void tcc_unique_ptr_move(void *destination, void *source)
{
  void *value;

  if (destination == source) {
    return;
  }

  value = tcc_unique_ptr_release(source);
  tcc_unique_ptr_reset(destination, value);
}

void tcc_unique_ptr_cleanup(void *owner)
{
  tcc_free(tcc_unique_ptr_release(owner));
}
