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

/*
 * ARM VFPv4 Single-Precision Conversions
 * Float to/from integer conversions using hardware
 */

#include "../../fp_abi.h"

/* Convert float to signed integer (round toward zero) */
int __aeabi_f2iz(float a)
{
  int32_t result;
  __asm__ volatile("vmov    s0, %1        \n\t"
                   "vcvt.s32.f32 s0, s0   \n\t" /* Convert float to int32 */
                   "vmov    %0, s0        \n\t"
                   : "=r"(result)
                   : "r"(a));
  return result;
}

/* Convert float to unsigned integer */
unsigned int __aeabi_f2uiz(float a)
{
  uint32_t result;
  __asm__ volatile("vmov    s0, %1        \n\t"
                   "vcvt.u32.f32 s0, s0   \n\t" /* Convert float to uint32 */
                   "vmov    %0, s0        \n\t"
                   : "=r"(result)
                   : "r"(a));
  return result;
}

/* Convert signed integer to float */
float __aeabi_i2f(int a)
{
  float result;
  __asm__ volatile("vmov    s0, %1        \n\t"
                   "vcvt.f32.s32 s0, s0   \n\t" /* Convert int32 to float */
                   "vmov    %0, s0        \n\t"
                   : "=r"(result)
                   : "r"(a));
  return result;
}

/* Convert unsigned integer to float */
float __aeabi_ui2f(unsigned int a)
{
  float result;
  __asm__ volatile("vmov    s0, %1        \n\t"
                   "vcvt.f32.u32 s0, s0   \n\t" /* Convert uint32 to float */
                   "vmov    %0, s0        \n\t"
                   : "=r"(result)
                   : "r"(a));
  return result;
}

