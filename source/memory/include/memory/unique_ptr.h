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

#pragma once

void tcc_unique_ptr_cleanup(void *owner);
void *tcc_unique_ptr_release(void *owner);
void tcc_unique_ptr_reset(void *owner, void *value);
void tcc_unique_ptr_move(void *destination, void *source);

#define unique_ptr(type) type *__attribute__((cleanup(tcc_unique_ptr_cleanup)))
#define unique_ptr_release(owner) ((__typeof__(owner))tcc_unique_ptr_release(&(owner)))
#define unique_ptr_reset(owner, value) tcc_unique_ptr_reset(&(owner), (value))
#define unique_ptr_move(destination, source) tcc_unique_ptr_move(&(destination), &(source))

