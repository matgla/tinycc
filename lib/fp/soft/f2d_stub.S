/*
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

.syntax unified
.thumb

/*
 * Provide the standard EABI entrypoint name without reimplementing the logic.
 * In soft-float ABI, the float argument is passed in r0 as its raw 32-bit bits.
 * We tail-branch to the bits-based implementation.
 * Use b.w (32-bit branch) for larger range than b.n (16-bit).
 */

.global __aeabi_f2d
.type __aeabi_f2d, %function
__aeabi_f2d:
  b.w __aeabi_f2d_bits
