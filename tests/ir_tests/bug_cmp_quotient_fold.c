/*
 *  TCC - Tiny C Compiler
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

/* `(x / d) <cmp> c` with a constant c is a compare of x against c*d, so an
 * unsigned quotient that is only compared needs no divide (ssa:cmp_offset_fold).
 * Every order, both operand sides, shifts, products that do not fit 32 bits
 * (left alone) and a variable divisor, at the values where they change. */
#include <stdio.h>

typedef unsigned U;
__attribute__((noinline)) int d3_lt_0(U x) { return (x / 3u) < 0u ? 3 : 5; }
__attribute__((noinline)) int rd3_lt_0(U x) { return 0u < (x / 3u); }
__attribute__((noinline)) int d3_lt_1(U x) { return (x / 3u) < 1u ? 3 : 5; }
__attribute__((noinline)) int rd3_lt_1(U x) { return 1u < (x / 3u); }
__attribute__((noinline)) int d3_lt_5(U x) { return (x / 3u) < 5u ? 3 : 5; }
__attribute__((noinline)) int rd3_lt_5(U x) { return 5u < (x / 3u); }
__attribute__((noinline)) int d3_lt_3(U x) { return (x / 3u) < 3u ? 3 : 5; }
__attribute__((noinline)) int rd3_lt_3(U x) { return 3u < (x / 3u); }
__attribute__((noinline)) int d3_lt_7(U x) { return (x / 3u) < 7u ? 3 : 5; }
__attribute__((noinline)) int rd3_lt_7(U x) { return 7u < (x / 3u); }
__attribute__((noinline)) int d3_ge_0(U x) { return (x / 3u) >= 0u ? 3 : 5; }
__attribute__((noinline)) int rd3_ge_0(U x) { return 0u >= (x / 3u); }
__attribute__((noinline)) int d3_ge_1(U x) { return (x / 3u) >= 1u ? 3 : 5; }
__attribute__((noinline)) int rd3_ge_1(U x) { return 1u >= (x / 3u); }
__attribute__((noinline)) int d3_ge_5(U x) { return (x / 3u) >= 5u ? 3 : 5; }
__attribute__((noinline)) int rd3_ge_5(U x) { return 5u >= (x / 3u); }
__attribute__((noinline)) int d3_ge_3(U x) { return (x / 3u) >= 3u ? 3 : 5; }
__attribute__((noinline)) int rd3_ge_3(U x) { return 3u >= (x / 3u); }
__attribute__((noinline)) int d3_ge_7(U x) { return (x / 3u) >= 7u ? 3 : 5; }
__attribute__((noinline)) int rd3_ge_7(U x) { return 7u >= (x / 3u); }
__attribute__((noinline)) int d3_le_0(U x) { return (x / 3u) <= 0u ? 3 : 5; }
__attribute__((noinline)) int rd3_le_0(U x) { return 0u <= (x / 3u); }
__attribute__((noinline)) int d3_le_1(U x) { return (x / 3u) <= 1u ? 3 : 5; }
__attribute__((noinline)) int rd3_le_1(U x) { return 1u <= (x / 3u); }
__attribute__((noinline)) int d3_le_5(U x) { return (x / 3u) <= 5u ? 3 : 5; }
__attribute__((noinline)) int rd3_le_5(U x) { return 5u <= (x / 3u); }
__attribute__((noinline)) int d3_le_3(U x) { return (x / 3u) <= 3u ? 3 : 5; }
__attribute__((noinline)) int rd3_le_3(U x) { return 3u <= (x / 3u); }
__attribute__((noinline)) int d3_le_7(U x) { return (x / 3u) <= 7u ? 3 : 5; }
__attribute__((noinline)) int rd3_le_7(U x) { return 7u <= (x / 3u); }
__attribute__((noinline)) int d3_gt_0(U x) { return (x / 3u) > 0u ? 3 : 5; }
__attribute__((noinline)) int rd3_gt_0(U x) { return 0u > (x / 3u); }
__attribute__((noinline)) int d3_gt_1(U x) { return (x / 3u) > 1u ? 3 : 5; }
__attribute__((noinline)) int rd3_gt_1(U x) { return 1u > (x / 3u); }
__attribute__((noinline)) int d3_gt_5(U x) { return (x / 3u) > 5u ? 3 : 5; }
__attribute__((noinline)) int rd3_gt_5(U x) { return 5u > (x / 3u); }
__attribute__((noinline)) int d3_gt_3(U x) { return (x / 3u) > 3u ? 3 : 5; }
__attribute__((noinline)) int rd3_gt_3(U x) { return 3u > (x / 3u); }
__attribute__((noinline)) int d3_gt_7(U x) { return (x / 3u) > 7u ? 3 : 5; }
__attribute__((noinline)) int rd3_gt_7(U x) { return 7u > (x / 3u); }
__attribute__((noinline)) int d3_eq_0(U x) { return (x / 3u) == 0u ? 3 : 5; }
__attribute__((noinline)) int rd3_eq_0(U x) { return 0u == (x / 3u); }
__attribute__((noinline)) int d3_eq_1(U x) { return (x / 3u) == 1u ? 3 : 5; }
__attribute__((noinline)) int rd3_eq_1(U x) { return 1u == (x / 3u); }
__attribute__((noinline)) int d3_eq_5(U x) { return (x / 3u) == 5u ? 3 : 5; }
__attribute__((noinline)) int rd3_eq_5(U x) { return 5u == (x / 3u); }
__attribute__((noinline)) int d3_eq_3(U x) { return (x / 3u) == 3u ? 3 : 5; }
__attribute__((noinline)) int rd3_eq_3(U x) { return 3u == (x / 3u); }
__attribute__((noinline)) int d3_eq_7(U x) { return (x / 3u) == 7u ? 3 : 5; }
__attribute__((noinline)) int rd3_eq_7(U x) { return 7u == (x / 3u); }
__attribute__((noinline)) int d3_ne_0(U x) { return (x / 3u) != 0u ? 3 : 5; }
__attribute__((noinline)) int rd3_ne_0(U x) { return 0u != (x / 3u); }
__attribute__((noinline)) int d3_ne_1(U x) { return (x / 3u) != 1u ? 3 : 5; }
__attribute__((noinline)) int rd3_ne_1(U x) { return 1u != (x / 3u); }
__attribute__((noinline)) int d3_ne_5(U x) { return (x / 3u) != 5u ? 3 : 5; }
__attribute__((noinline)) int rd3_ne_5(U x) { return 5u != (x / 3u); }
__attribute__((noinline)) int d3_ne_3(U x) { return (x / 3u) != 3u ? 3 : 5; }
__attribute__((noinline)) int rd3_ne_3(U x) { return 3u != (x / 3u); }
__attribute__((noinline)) int d3_ne_7(U x) { return (x / 3u) != 7u ? 3 : 5; }
__attribute__((noinline)) int rd3_ne_7(U x) { return 7u != (x / 3u); }
__attribute__((noinline)) int d12_lt_0(U x) { return (x / 12u) < 0u ? 3 : 5; }
__attribute__((noinline)) int rd12_lt_0(U x) { return 0u < (x / 12u); }
__attribute__((noinline)) int d12_lt_1(U x) { return (x / 12u) < 1u ? 3 : 5; }
__attribute__((noinline)) int rd12_lt_1(U x) { return 1u < (x / 12u); }
__attribute__((noinline)) int d12_lt_5(U x) { return (x / 12u) < 5u ? 3 : 5; }
__attribute__((noinline)) int rd12_lt_5(U x) { return 5u < (x / 12u); }
__attribute__((noinline)) int d12_lt_3(U x) { return (x / 12u) < 3u ? 3 : 5; }
__attribute__((noinline)) int rd12_lt_3(U x) { return 3u < (x / 12u); }
__attribute__((noinline)) int d12_lt_7(U x) { return (x / 12u) < 7u ? 3 : 5; }
__attribute__((noinline)) int rd12_lt_7(U x) { return 7u < (x / 12u); }
__attribute__((noinline)) int d12_ge_0(U x) { return (x / 12u) >= 0u ? 3 : 5; }
__attribute__((noinline)) int rd12_ge_0(U x) { return 0u >= (x / 12u); }
__attribute__((noinline)) int d12_ge_1(U x) { return (x / 12u) >= 1u ? 3 : 5; }
__attribute__((noinline)) int rd12_ge_1(U x) { return 1u >= (x / 12u); }
__attribute__((noinline)) int d12_ge_5(U x) { return (x / 12u) >= 5u ? 3 : 5; }
__attribute__((noinline)) int rd12_ge_5(U x) { return 5u >= (x / 12u); }
__attribute__((noinline)) int d12_ge_3(U x) { return (x / 12u) >= 3u ? 3 : 5; }
__attribute__((noinline)) int rd12_ge_3(U x) { return 3u >= (x / 12u); }
__attribute__((noinline)) int d12_ge_7(U x) { return (x / 12u) >= 7u ? 3 : 5; }
__attribute__((noinline)) int rd12_ge_7(U x) { return 7u >= (x / 12u); }
__attribute__((noinline)) int d12_le_0(U x) { return (x / 12u) <= 0u ? 3 : 5; }
__attribute__((noinline)) int rd12_le_0(U x) { return 0u <= (x / 12u); }
__attribute__((noinline)) int d12_le_1(U x) { return (x / 12u) <= 1u ? 3 : 5; }
__attribute__((noinline)) int rd12_le_1(U x) { return 1u <= (x / 12u); }
__attribute__((noinline)) int d12_le_5(U x) { return (x / 12u) <= 5u ? 3 : 5; }
__attribute__((noinline)) int rd12_le_5(U x) { return 5u <= (x / 12u); }
__attribute__((noinline)) int d12_le_3(U x) { return (x / 12u) <= 3u ? 3 : 5; }
__attribute__((noinline)) int rd12_le_3(U x) { return 3u <= (x / 12u); }
__attribute__((noinline)) int d12_le_7(U x) { return (x / 12u) <= 7u ? 3 : 5; }
__attribute__((noinline)) int rd12_le_7(U x) { return 7u <= (x / 12u); }
__attribute__((noinline)) int d12_gt_0(U x) { return (x / 12u) > 0u ? 3 : 5; }
__attribute__((noinline)) int rd12_gt_0(U x) { return 0u > (x / 12u); }
__attribute__((noinline)) int d12_gt_1(U x) { return (x / 12u) > 1u ? 3 : 5; }
__attribute__((noinline)) int rd12_gt_1(U x) { return 1u > (x / 12u); }
__attribute__((noinline)) int d12_gt_5(U x) { return (x / 12u) > 5u ? 3 : 5; }
__attribute__((noinline)) int rd12_gt_5(U x) { return 5u > (x / 12u); }
__attribute__((noinline)) int d12_gt_3(U x) { return (x / 12u) > 3u ? 3 : 5; }
__attribute__((noinline)) int rd12_gt_3(U x) { return 3u > (x / 12u); }
__attribute__((noinline)) int d12_gt_7(U x) { return (x / 12u) > 7u ? 3 : 5; }
__attribute__((noinline)) int rd12_gt_7(U x) { return 7u > (x / 12u); }
__attribute__((noinline)) int d12_eq_0(U x) { return (x / 12u) == 0u ? 3 : 5; }
__attribute__((noinline)) int rd12_eq_0(U x) { return 0u == (x / 12u); }
__attribute__((noinline)) int d12_eq_1(U x) { return (x / 12u) == 1u ? 3 : 5; }
__attribute__((noinline)) int rd12_eq_1(U x) { return 1u == (x / 12u); }
__attribute__((noinline)) int d12_eq_5(U x) { return (x / 12u) == 5u ? 3 : 5; }
__attribute__((noinline)) int rd12_eq_5(U x) { return 5u == (x / 12u); }
__attribute__((noinline)) int d12_eq_3(U x) { return (x / 12u) == 3u ? 3 : 5; }
__attribute__((noinline)) int rd12_eq_3(U x) { return 3u == (x / 12u); }
__attribute__((noinline)) int d12_eq_7(U x) { return (x / 12u) == 7u ? 3 : 5; }
__attribute__((noinline)) int rd12_eq_7(U x) { return 7u == (x / 12u); }
__attribute__((noinline)) int d12_ne_0(U x) { return (x / 12u) != 0u ? 3 : 5; }
__attribute__((noinline)) int rd12_ne_0(U x) { return 0u != (x / 12u); }
__attribute__((noinline)) int d12_ne_1(U x) { return (x / 12u) != 1u ? 3 : 5; }
__attribute__((noinline)) int rd12_ne_1(U x) { return 1u != (x / 12u); }
__attribute__((noinline)) int d12_ne_5(U x) { return (x / 12u) != 5u ? 3 : 5; }
__attribute__((noinline)) int rd12_ne_5(U x) { return 5u != (x / 12u); }
__attribute__((noinline)) int d12_ne_3(U x) { return (x / 12u) != 3u ? 3 : 5; }
__attribute__((noinline)) int rd12_ne_3(U x) { return 3u != (x / 12u); }
__attribute__((noinline)) int d12_ne_7(U x) { return (x / 12u) != 7u ? 3 : 5; }
__attribute__((noinline)) int rd12_ne_7(U x) { return 7u != (x / 12u); }
__attribute__((noinline)) int d4_lt_0(U x) { return (x / 4u) < 0u ? 3 : 5; }
__attribute__((noinline)) int rd4_lt_0(U x) { return 0u < (x / 4u); }
__attribute__((noinline)) int d4_lt_1(U x) { return (x / 4u) < 1u ? 3 : 5; }
__attribute__((noinline)) int rd4_lt_1(U x) { return 1u < (x / 4u); }
__attribute__((noinline)) int d4_lt_5(U x) { return (x / 4u) < 5u ? 3 : 5; }
__attribute__((noinline)) int rd4_lt_5(U x) { return 5u < (x / 4u); }
__attribute__((noinline)) int d4_lt_3(U x) { return (x / 4u) < 3u ? 3 : 5; }
__attribute__((noinline)) int rd4_lt_3(U x) { return 3u < (x / 4u); }
__attribute__((noinline)) int d4_lt_7(U x) { return (x / 4u) < 7u ? 3 : 5; }
__attribute__((noinline)) int rd4_lt_7(U x) { return 7u < (x / 4u); }
__attribute__((noinline)) int d4_ge_0(U x) { return (x / 4u) >= 0u ? 3 : 5; }
__attribute__((noinline)) int rd4_ge_0(U x) { return 0u >= (x / 4u); }
__attribute__((noinline)) int d4_ge_1(U x) { return (x / 4u) >= 1u ? 3 : 5; }
__attribute__((noinline)) int rd4_ge_1(U x) { return 1u >= (x / 4u); }
__attribute__((noinline)) int d4_ge_5(U x) { return (x / 4u) >= 5u ? 3 : 5; }
__attribute__((noinline)) int rd4_ge_5(U x) { return 5u >= (x / 4u); }
__attribute__((noinline)) int d4_ge_3(U x) { return (x / 4u) >= 3u ? 3 : 5; }
__attribute__((noinline)) int rd4_ge_3(U x) { return 3u >= (x / 4u); }
__attribute__((noinline)) int d4_ge_7(U x) { return (x / 4u) >= 7u ? 3 : 5; }
__attribute__((noinline)) int rd4_ge_7(U x) { return 7u >= (x / 4u); }
__attribute__((noinline)) int d4_le_0(U x) { return (x / 4u) <= 0u ? 3 : 5; }
__attribute__((noinline)) int rd4_le_0(U x) { return 0u <= (x / 4u); }
__attribute__((noinline)) int d4_le_1(U x) { return (x / 4u) <= 1u ? 3 : 5; }
__attribute__((noinline)) int rd4_le_1(U x) { return 1u <= (x / 4u); }
__attribute__((noinline)) int d4_le_5(U x) { return (x / 4u) <= 5u ? 3 : 5; }
__attribute__((noinline)) int rd4_le_5(U x) { return 5u <= (x / 4u); }
__attribute__((noinline)) int d4_le_3(U x) { return (x / 4u) <= 3u ? 3 : 5; }
__attribute__((noinline)) int rd4_le_3(U x) { return 3u <= (x / 4u); }
__attribute__((noinline)) int d4_le_7(U x) { return (x / 4u) <= 7u ? 3 : 5; }
__attribute__((noinline)) int rd4_le_7(U x) { return 7u <= (x / 4u); }
__attribute__((noinline)) int d4_gt_0(U x) { return (x / 4u) > 0u ? 3 : 5; }
__attribute__((noinline)) int rd4_gt_0(U x) { return 0u > (x / 4u); }
__attribute__((noinline)) int d4_gt_1(U x) { return (x / 4u) > 1u ? 3 : 5; }
__attribute__((noinline)) int rd4_gt_1(U x) { return 1u > (x / 4u); }
__attribute__((noinline)) int d4_gt_5(U x) { return (x / 4u) > 5u ? 3 : 5; }
__attribute__((noinline)) int rd4_gt_5(U x) { return 5u > (x / 4u); }
__attribute__((noinline)) int d4_gt_3(U x) { return (x / 4u) > 3u ? 3 : 5; }
__attribute__((noinline)) int rd4_gt_3(U x) { return 3u > (x / 4u); }
__attribute__((noinline)) int d4_gt_7(U x) { return (x / 4u) > 7u ? 3 : 5; }
__attribute__((noinline)) int rd4_gt_7(U x) { return 7u > (x / 4u); }
__attribute__((noinline)) int d4_eq_0(U x) { return (x / 4u) == 0u ? 3 : 5; }
__attribute__((noinline)) int rd4_eq_0(U x) { return 0u == (x / 4u); }
__attribute__((noinline)) int d4_eq_1(U x) { return (x / 4u) == 1u ? 3 : 5; }
__attribute__((noinline)) int rd4_eq_1(U x) { return 1u == (x / 4u); }
__attribute__((noinline)) int d4_eq_5(U x) { return (x / 4u) == 5u ? 3 : 5; }
__attribute__((noinline)) int rd4_eq_5(U x) { return 5u == (x / 4u); }
__attribute__((noinline)) int d4_eq_3(U x) { return (x / 4u) == 3u ? 3 : 5; }
__attribute__((noinline)) int rd4_eq_3(U x) { return 3u == (x / 4u); }
__attribute__((noinline)) int d4_eq_7(U x) { return (x / 4u) == 7u ? 3 : 5; }
__attribute__((noinline)) int rd4_eq_7(U x) { return 7u == (x / 4u); }
__attribute__((noinline)) int d4_ne_0(U x) { return (x / 4u) != 0u ? 3 : 5; }
__attribute__((noinline)) int rd4_ne_0(U x) { return 0u != (x / 4u); }
__attribute__((noinline)) int d4_ne_1(U x) { return (x / 4u) != 1u ? 3 : 5; }
__attribute__((noinline)) int rd4_ne_1(U x) { return 1u != (x / 4u); }
__attribute__((noinline)) int d4_ne_5(U x) { return (x / 4u) != 5u ? 3 : 5; }
__attribute__((noinline)) int rd4_ne_5(U x) { return 5u != (x / 4u); }
__attribute__((noinline)) int d4_ne_3(U x) { return (x / 4u) != 3u ? 3 : 5; }
__attribute__((noinline)) int rd4_ne_3(U x) { return 3u != (x / 4u); }
__attribute__((noinline)) int d4_ne_7(U x) { return (x / 4u) != 7u ? 3 : 5; }
__attribute__((noinline)) int rd4_ne_7(U x) { return 7u != (x / 4u); }
__attribute__((noinline)) int s8_lt_0(U x) { return (x >> 8) < 0u ? 3 : 5; }
__attribute__((noinline)) int rs8_lt_0(U x) { return 0u < (x >> 8); }
__attribute__((noinline)) int s8_lt_1(U x) { return (x >> 8) < 1u ? 3 : 5; }
__attribute__((noinline)) int rs8_lt_1(U x) { return 1u < (x >> 8); }
__attribute__((noinline)) int s8_lt_5(U x) { return (x >> 8) < 5u ? 3 : 5; }
__attribute__((noinline)) int rs8_lt_5(U x) { return 5u < (x >> 8); }
__attribute__((noinline)) int s8_lt_3(U x) { return (x >> 8) < 3u ? 3 : 5; }
__attribute__((noinline)) int rs8_lt_3(U x) { return 3u < (x >> 8); }
__attribute__((noinline)) int s8_lt_7(U x) { return (x >> 8) < 7u ? 3 : 5; }
__attribute__((noinline)) int rs8_lt_7(U x) { return 7u < (x >> 8); }
__attribute__((noinline)) int s8_ge_0(U x) { return (x >> 8) >= 0u ? 3 : 5; }
__attribute__((noinline)) int rs8_ge_0(U x) { return 0u >= (x >> 8); }
__attribute__((noinline)) int s8_ge_1(U x) { return (x >> 8) >= 1u ? 3 : 5; }
__attribute__((noinline)) int rs8_ge_1(U x) { return 1u >= (x >> 8); }
__attribute__((noinline)) int s8_ge_5(U x) { return (x >> 8) >= 5u ? 3 : 5; }
__attribute__((noinline)) int rs8_ge_5(U x) { return 5u >= (x >> 8); }
__attribute__((noinline)) int s8_ge_3(U x) { return (x >> 8) >= 3u ? 3 : 5; }
__attribute__((noinline)) int rs8_ge_3(U x) { return 3u >= (x >> 8); }
__attribute__((noinline)) int s8_ge_7(U x) { return (x >> 8) >= 7u ? 3 : 5; }
__attribute__((noinline)) int rs8_ge_7(U x) { return 7u >= (x >> 8); }
__attribute__((noinline)) int s8_le_0(U x) { return (x >> 8) <= 0u ? 3 : 5; }
__attribute__((noinline)) int rs8_le_0(U x) { return 0u <= (x >> 8); }
__attribute__((noinline)) int s8_le_1(U x) { return (x >> 8) <= 1u ? 3 : 5; }
__attribute__((noinline)) int rs8_le_1(U x) { return 1u <= (x >> 8); }
__attribute__((noinline)) int s8_le_5(U x) { return (x >> 8) <= 5u ? 3 : 5; }
__attribute__((noinline)) int rs8_le_5(U x) { return 5u <= (x >> 8); }
__attribute__((noinline)) int s8_le_3(U x) { return (x >> 8) <= 3u ? 3 : 5; }
__attribute__((noinline)) int rs8_le_3(U x) { return 3u <= (x >> 8); }
__attribute__((noinline)) int s8_le_7(U x) { return (x >> 8) <= 7u ? 3 : 5; }
__attribute__((noinline)) int rs8_le_7(U x) { return 7u <= (x >> 8); }
__attribute__((noinline)) int s8_gt_0(U x) { return (x >> 8) > 0u ? 3 : 5; }
__attribute__((noinline)) int rs8_gt_0(U x) { return 0u > (x >> 8); }
__attribute__((noinline)) int s8_gt_1(U x) { return (x >> 8) > 1u ? 3 : 5; }
__attribute__((noinline)) int rs8_gt_1(U x) { return 1u > (x >> 8); }
__attribute__((noinline)) int s8_gt_5(U x) { return (x >> 8) > 5u ? 3 : 5; }
__attribute__((noinline)) int rs8_gt_5(U x) { return 5u > (x >> 8); }
__attribute__((noinline)) int s8_gt_3(U x) { return (x >> 8) > 3u ? 3 : 5; }
__attribute__((noinline)) int rs8_gt_3(U x) { return 3u > (x >> 8); }
__attribute__((noinline)) int s8_gt_7(U x) { return (x >> 8) > 7u ? 3 : 5; }
__attribute__((noinline)) int rs8_gt_7(U x) { return 7u > (x >> 8); }
__attribute__((noinline)) int s8_eq_0(U x) { return (x >> 8) == 0u ? 3 : 5; }
__attribute__((noinline)) int rs8_eq_0(U x) { return 0u == (x >> 8); }
__attribute__((noinline)) int s8_eq_1(U x) { return (x >> 8) == 1u ? 3 : 5; }
__attribute__((noinline)) int rs8_eq_1(U x) { return 1u == (x >> 8); }
__attribute__((noinline)) int s8_eq_5(U x) { return (x >> 8) == 5u ? 3 : 5; }
__attribute__((noinline)) int rs8_eq_5(U x) { return 5u == (x >> 8); }
__attribute__((noinline)) int s8_eq_3(U x) { return (x >> 8) == 3u ? 3 : 5; }
__attribute__((noinline)) int rs8_eq_3(U x) { return 3u == (x >> 8); }
__attribute__((noinline)) int s8_eq_7(U x) { return (x >> 8) == 7u ? 3 : 5; }
__attribute__((noinline)) int rs8_eq_7(U x) { return 7u == (x >> 8); }
__attribute__((noinline)) int s8_ne_0(U x) { return (x >> 8) != 0u ? 3 : 5; }
__attribute__((noinline)) int rs8_ne_0(U x) { return 0u != (x >> 8); }
__attribute__((noinline)) int s8_ne_1(U x) { return (x >> 8) != 1u ? 3 : 5; }
__attribute__((noinline)) int rs8_ne_1(U x) { return 1u != (x >> 8); }
__attribute__((noinline)) int s8_ne_5(U x) { return (x >> 8) != 5u ? 3 : 5; }
__attribute__((noinline)) int rs8_ne_5(U x) { return 5u != (x >> 8); }
__attribute__((noinline)) int s8_ne_3(U x) { return (x >> 8) != 3u ? 3 : 5; }
__attribute__((noinline)) int rs8_ne_3(U x) { return 3u != (x >> 8); }
__attribute__((noinline)) int s8_ne_7(U x) { return (x >> 8) != 7u ? 3 : 5; }
__attribute__((noinline)) int rs8_ne_7(U x) { return 7u != (x >> 8); }
__attribute__((noinline)) int dbig_lt_0(U x) { return (x / 0x40000000u) < 0u ? 3 : 5; }
__attribute__((noinline)) int rdbig_lt_0(U x) { return 0u < (x / 0x40000000u); }
__attribute__((noinline)) int dbig_lt_1(U x) { return (x / 0x40000000u) < 1u ? 3 : 5; }
__attribute__((noinline)) int rdbig_lt_1(U x) { return 1u < (x / 0x40000000u); }
__attribute__((noinline)) int dbig_lt_5(U x) { return (x / 0x40000000u) < 5u ? 3 : 5; }
__attribute__((noinline)) int rdbig_lt_5(U x) { return 5u < (x / 0x40000000u); }
__attribute__((noinline)) int dbig_lt_3(U x) { return (x / 0x40000000u) < 3u ? 3 : 5; }
__attribute__((noinline)) int rdbig_lt_3(U x) { return 3u < (x / 0x40000000u); }
__attribute__((noinline)) int dbig_lt_7(U x) { return (x / 0x40000000u) < 7u ? 3 : 5; }
__attribute__((noinline)) int rdbig_lt_7(U x) { return 7u < (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ge_0(U x) { return (x / 0x40000000u) >= 0u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ge_0(U x) { return 0u >= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ge_1(U x) { return (x / 0x40000000u) >= 1u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ge_1(U x) { return 1u >= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ge_5(U x) { return (x / 0x40000000u) >= 5u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ge_5(U x) { return 5u >= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ge_3(U x) { return (x / 0x40000000u) >= 3u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ge_3(U x) { return 3u >= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ge_7(U x) { return (x / 0x40000000u) >= 7u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ge_7(U x) { return 7u >= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_le_0(U x) { return (x / 0x40000000u) <= 0u ? 3 : 5; }
__attribute__((noinline)) int rdbig_le_0(U x) { return 0u <= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_le_1(U x) { return (x / 0x40000000u) <= 1u ? 3 : 5; }
__attribute__((noinline)) int rdbig_le_1(U x) { return 1u <= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_le_5(U x) { return (x / 0x40000000u) <= 5u ? 3 : 5; }
__attribute__((noinline)) int rdbig_le_5(U x) { return 5u <= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_le_3(U x) { return (x / 0x40000000u) <= 3u ? 3 : 5; }
__attribute__((noinline)) int rdbig_le_3(U x) { return 3u <= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_le_7(U x) { return (x / 0x40000000u) <= 7u ? 3 : 5; }
__attribute__((noinline)) int rdbig_le_7(U x) { return 7u <= (x / 0x40000000u); }
__attribute__((noinline)) int dbig_gt_0(U x) { return (x / 0x40000000u) > 0u ? 3 : 5; }
__attribute__((noinline)) int rdbig_gt_0(U x) { return 0u > (x / 0x40000000u); }
__attribute__((noinline)) int dbig_gt_1(U x) { return (x / 0x40000000u) > 1u ? 3 : 5; }
__attribute__((noinline)) int rdbig_gt_1(U x) { return 1u > (x / 0x40000000u); }
__attribute__((noinline)) int dbig_gt_5(U x) { return (x / 0x40000000u) > 5u ? 3 : 5; }
__attribute__((noinline)) int rdbig_gt_5(U x) { return 5u > (x / 0x40000000u); }
__attribute__((noinline)) int dbig_gt_3(U x) { return (x / 0x40000000u) > 3u ? 3 : 5; }
__attribute__((noinline)) int rdbig_gt_3(U x) { return 3u > (x / 0x40000000u); }
__attribute__((noinline)) int dbig_gt_7(U x) { return (x / 0x40000000u) > 7u ? 3 : 5; }
__attribute__((noinline)) int rdbig_gt_7(U x) { return 7u > (x / 0x40000000u); }
__attribute__((noinline)) int dbig_eq_0(U x) { return (x / 0x40000000u) == 0u ? 3 : 5; }
__attribute__((noinline)) int rdbig_eq_0(U x) { return 0u == (x / 0x40000000u); }
__attribute__((noinline)) int dbig_eq_1(U x) { return (x / 0x40000000u) == 1u ? 3 : 5; }
__attribute__((noinline)) int rdbig_eq_1(U x) { return 1u == (x / 0x40000000u); }
__attribute__((noinline)) int dbig_eq_5(U x) { return (x / 0x40000000u) == 5u ? 3 : 5; }
__attribute__((noinline)) int rdbig_eq_5(U x) { return 5u == (x / 0x40000000u); }
__attribute__((noinline)) int dbig_eq_3(U x) { return (x / 0x40000000u) == 3u ? 3 : 5; }
__attribute__((noinline)) int rdbig_eq_3(U x) { return 3u == (x / 0x40000000u); }
__attribute__((noinline)) int dbig_eq_7(U x) { return (x / 0x40000000u) == 7u ? 3 : 5; }
__attribute__((noinline)) int rdbig_eq_7(U x) { return 7u == (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ne_0(U x) { return (x / 0x40000000u) != 0u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ne_0(U x) { return 0u != (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ne_1(U x) { return (x / 0x40000000u) != 1u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ne_1(U x) { return 1u != (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ne_5(U x) { return (x / 0x40000000u) != 5u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ne_5(U x) { return 5u != (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ne_3(U x) { return (x / 0x40000000u) != 3u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ne_3(U x) { return 3u != (x / 0x40000000u); }
__attribute__((noinline)) int dbig_ne_7(U x) { return (x / 0x40000000u) != 7u ? 3 : 5; }
__attribute__((noinline)) int rdbig_ne_7(U x) { return 7u != (x / 0x40000000u); }
__attribute__((noinline)) int v_lt_0(U x, U d) { return (x / d) < 0u ? 3 : 5; }
__attribute__((noinline)) int rv_lt_0(U x, U d) { return 0u < (x / d); }
__attribute__((noinline)) int v_lt_1(U x, U d) { return (x / d) < 1u ? 3 : 5; }
__attribute__((noinline)) int rv_lt_1(U x, U d) { return 1u < (x / d); }
__attribute__((noinline)) int v_lt_2(U x, U d) { return (x / d) < 2u ? 3 : 5; }
__attribute__((noinline)) int rv_lt_2(U x, U d) { return 2u < (x / d); }
__attribute__((noinline)) int v_ge_0(U x, U d) { return (x / d) >= 0u ? 3 : 5; }
__attribute__((noinline)) int rv_ge_0(U x, U d) { return 0u >= (x / d); }
__attribute__((noinline)) int v_ge_1(U x, U d) { return (x / d) >= 1u ? 3 : 5; }
__attribute__((noinline)) int rv_ge_1(U x, U d) { return 1u >= (x / d); }
__attribute__((noinline)) int v_ge_2(U x, U d) { return (x / d) >= 2u ? 3 : 5; }
__attribute__((noinline)) int rv_ge_2(U x, U d) { return 2u >= (x / d); }
__attribute__((noinline)) int v_le_0(U x, U d) { return (x / d) <= 0u ? 3 : 5; }
__attribute__((noinline)) int rv_le_0(U x, U d) { return 0u <= (x / d); }
__attribute__((noinline)) int v_le_1(U x, U d) { return (x / d) <= 1u ? 3 : 5; }
__attribute__((noinline)) int rv_le_1(U x, U d) { return 1u <= (x / d); }
__attribute__((noinline)) int v_le_2(U x, U d) { return (x / d) <= 2u ? 3 : 5; }
__attribute__((noinline)) int rv_le_2(U x, U d) { return 2u <= (x / d); }
__attribute__((noinline)) int v_gt_0(U x, U d) { return (x / d) > 0u ? 3 : 5; }
__attribute__((noinline)) int rv_gt_0(U x, U d) { return 0u > (x / d); }
__attribute__((noinline)) int v_gt_1(U x, U d) { return (x / d) > 1u ? 3 : 5; }
__attribute__((noinline)) int rv_gt_1(U x, U d) { return 1u > (x / d); }
__attribute__((noinline)) int v_gt_2(U x, U d) { return (x / d) > 2u ? 3 : 5; }
__attribute__((noinline)) int rv_gt_2(U x, U d) { return 2u > (x / d); }
__attribute__((noinline)) int v_eq_0(U x, U d) { return (x / d) == 0u ? 3 : 5; }
__attribute__((noinline)) int rv_eq_0(U x, U d) { return 0u == (x / d); }
__attribute__((noinline)) int v_eq_1(U x, U d) { return (x / d) == 1u ? 3 : 5; }
__attribute__((noinline)) int rv_eq_1(U x, U d) { return 1u == (x / d); }
__attribute__((noinline)) int v_eq_2(U x, U d) { return (x / d) == 2u ? 3 : 5; }
__attribute__((noinline)) int rv_eq_2(U x, U d) { return 2u == (x / d); }
__attribute__((noinline)) int v_ne_0(U x, U d) { return (x / d) != 0u ? 3 : 5; }
__attribute__((noinline)) int rv_ne_0(U x, U d) { return 0u != (x / d); }
__attribute__((noinline)) int v_ne_1(U x, U d) { return (x / d) != 1u ? 3 : 5; }
__attribute__((noinline)) int rv_ne_1(U x, U d) { return 1u != (x / d); }
__attribute__((noinline)) int v_ne_2(U x, U d) { return (x / d) != 2u ? 3 : 5; }
__attribute__((noinline)) int rv_ne_2(U x, U d) { return 2u != (x / d); }

static inline int span_end(U at, U n, U size, U end, U *out)
{
  if (at > end)
    return 0;
  if (n > (end - at) / size)
    return 0;
  *out = at + n * size;
  return 1;
}
__attribute__((noinline)) int names_end(U at, U prefix, U end)
{
  U o;
  if (!span_end(at, 1, prefix, end, &o))
    return -1;
  return (int)o;
}
/* the quotient is read a second time: the divide stays */
__attribute__((noinline)) U twice(U x, U d)
{
  U q = x / d;
  return q < 1 ? 100 : q;
}

static U sum_d3(U x)
{
  U h = 0;
  h = h * 31u + (U)d3_lt_0(x);
  h = h * 31u + (U)rd3_lt_0(x);
  h = h * 31u + (U)d3_lt_1(x);
  h = h * 31u + (U)rd3_lt_1(x);
  h = h * 31u + (U)d3_lt_5(x);
  h = h * 31u + (U)rd3_lt_5(x);
  h = h * 31u + (U)d3_lt_3(x);
  h = h * 31u + (U)rd3_lt_3(x);
  h = h * 31u + (U)d3_lt_7(x);
  h = h * 31u + (U)rd3_lt_7(x);
  h = h * 31u + (U)d3_ge_0(x);
  h = h * 31u + (U)rd3_ge_0(x);
  h = h * 31u + (U)d3_ge_1(x);
  h = h * 31u + (U)rd3_ge_1(x);
  h = h * 31u + (U)d3_ge_5(x);
  h = h * 31u + (U)rd3_ge_5(x);
  h = h * 31u + (U)d3_ge_3(x);
  h = h * 31u + (U)rd3_ge_3(x);
  h = h * 31u + (U)d3_ge_7(x);
  h = h * 31u + (U)rd3_ge_7(x);
  h = h * 31u + (U)d3_le_0(x);
  h = h * 31u + (U)rd3_le_0(x);
  h = h * 31u + (U)d3_le_1(x);
  h = h * 31u + (U)rd3_le_1(x);
  h = h * 31u + (U)d3_le_5(x);
  h = h * 31u + (U)rd3_le_5(x);
  h = h * 31u + (U)d3_le_3(x);
  h = h * 31u + (U)rd3_le_3(x);
  h = h * 31u + (U)d3_le_7(x);
  h = h * 31u + (U)rd3_le_7(x);
  h = h * 31u + (U)d3_gt_0(x);
  h = h * 31u + (U)rd3_gt_0(x);
  h = h * 31u + (U)d3_gt_1(x);
  h = h * 31u + (U)rd3_gt_1(x);
  h = h * 31u + (U)d3_gt_5(x);
  h = h * 31u + (U)rd3_gt_5(x);
  h = h * 31u + (U)d3_gt_3(x);
  h = h * 31u + (U)rd3_gt_3(x);
  h = h * 31u + (U)d3_gt_7(x);
  h = h * 31u + (U)rd3_gt_7(x);
  h = h * 31u + (U)d3_eq_0(x);
  h = h * 31u + (U)rd3_eq_0(x);
  h = h * 31u + (U)d3_eq_1(x);
  h = h * 31u + (U)rd3_eq_1(x);
  h = h * 31u + (U)d3_eq_5(x);
  h = h * 31u + (U)rd3_eq_5(x);
  h = h * 31u + (U)d3_eq_3(x);
  h = h * 31u + (U)rd3_eq_3(x);
  h = h * 31u + (U)d3_eq_7(x);
  h = h * 31u + (U)rd3_eq_7(x);
  h = h * 31u + (U)d3_ne_0(x);
  h = h * 31u + (U)rd3_ne_0(x);
  h = h * 31u + (U)d3_ne_1(x);
  h = h * 31u + (U)rd3_ne_1(x);
  h = h * 31u + (U)d3_ne_5(x);
  h = h * 31u + (U)rd3_ne_5(x);
  h = h * 31u + (U)d3_ne_3(x);
  h = h * 31u + (U)rd3_ne_3(x);
  h = h * 31u + (U)d3_ne_7(x);
  h = h * 31u + (U)rd3_ne_7(x);
  return h;
}

static U sum_d12(U x)
{
  U h = 0;
  h = h * 31u + (U)d12_lt_0(x);
  h = h * 31u + (U)rd12_lt_0(x);
  h = h * 31u + (U)d12_lt_1(x);
  h = h * 31u + (U)rd12_lt_1(x);
  h = h * 31u + (U)d12_lt_5(x);
  h = h * 31u + (U)rd12_lt_5(x);
  h = h * 31u + (U)d12_lt_3(x);
  h = h * 31u + (U)rd12_lt_3(x);
  h = h * 31u + (U)d12_lt_7(x);
  h = h * 31u + (U)rd12_lt_7(x);
  h = h * 31u + (U)d12_ge_0(x);
  h = h * 31u + (U)rd12_ge_0(x);
  h = h * 31u + (U)d12_ge_1(x);
  h = h * 31u + (U)rd12_ge_1(x);
  h = h * 31u + (U)d12_ge_5(x);
  h = h * 31u + (U)rd12_ge_5(x);
  h = h * 31u + (U)d12_ge_3(x);
  h = h * 31u + (U)rd12_ge_3(x);
  h = h * 31u + (U)d12_ge_7(x);
  h = h * 31u + (U)rd12_ge_7(x);
  h = h * 31u + (U)d12_le_0(x);
  h = h * 31u + (U)rd12_le_0(x);
  h = h * 31u + (U)d12_le_1(x);
  h = h * 31u + (U)rd12_le_1(x);
  h = h * 31u + (U)d12_le_5(x);
  h = h * 31u + (U)rd12_le_5(x);
  h = h * 31u + (U)d12_le_3(x);
  h = h * 31u + (U)rd12_le_3(x);
  h = h * 31u + (U)d12_le_7(x);
  h = h * 31u + (U)rd12_le_7(x);
  h = h * 31u + (U)d12_gt_0(x);
  h = h * 31u + (U)rd12_gt_0(x);
  h = h * 31u + (U)d12_gt_1(x);
  h = h * 31u + (U)rd12_gt_1(x);
  h = h * 31u + (U)d12_gt_5(x);
  h = h * 31u + (U)rd12_gt_5(x);
  h = h * 31u + (U)d12_gt_3(x);
  h = h * 31u + (U)rd12_gt_3(x);
  h = h * 31u + (U)d12_gt_7(x);
  h = h * 31u + (U)rd12_gt_7(x);
  h = h * 31u + (U)d12_eq_0(x);
  h = h * 31u + (U)rd12_eq_0(x);
  h = h * 31u + (U)d12_eq_1(x);
  h = h * 31u + (U)rd12_eq_1(x);
  h = h * 31u + (U)d12_eq_5(x);
  h = h * 31u + (U)rd12_eq_5(x);
  h = h * 31u + (U)d12_eq_3(x);
  h = h * 31u + (U)rd12_eq_3(x);
  h = h * 31u + (U)d12_eq_7(x);
  h = h * 31u + (U)rd12_eq_7(x);
  h = h * 31u + (U)d12_ne_0(x);
  h = h * 31u + (U)rd12_ne_0(x);
  h = h * 31u + (U)d12_ne_1(x);
  h = h * 31u + (U)rd12_ne_1(x);
  h = h * 31u + (U)d12_ne_5(x);
  h = h * 31u + (U)rd12_ne_5(x);
  h = h * 31u + (U)d12_ne_3(x);
  h = h * 31u + (U)rd12_ne_3(x);
  h = h * 31u + (U)d12_ne_7(x);
  h = h * 31u + (U)rd12_ne_7(x);
  return h;
}

static U sum_d4(U x)
{
  U h = 0;
  h = h * 31u + (U)d4_lt_0(x);
  h = h * 31u + (U)rd4_lt_0(x);
  h = h * 31u + (U)d4_lt_1(x);
  h = h * 31u + (U)rd4_lt_1(x);
  h = h * 31u + (U)d4_lt_5(x);
  h = h * 31u + (U)rd4_lt_5(x);
  h = h * 31u + (U)d4_lt_3(x);
  h = h * 31u + (U)rd4_lt_3(x);
  h = h * 31u + (U)d4_lt_7(x);
  h = h * 31u + (U)rd4_lt_7(x);
  h = h * 31u + (U)d4_ge_0(x);
  h = h * 31u + (U)rd4_ge_0(x);
  h = h * 31u + (U)d4_ge_1(x);
  h = h * 31u + (U)rd4_ge_1(x);
  h = h * 31u + (U)d4_ge_5(x);
  h = h * 31u + (U)rd4_ge_5(x);
  h = h * 31u + (U)d4_ge_3(x);
  h = h * 31u + (U)rd4_ge_3(x);
  h = h * 31u + (U)d4_ge_7(x);
  h = h * 31u + (U)rd4_ge_7(x);
  h = h * 31u + (U)d4_le_0(x);
  h = h * 31u + (U)rd4_le_0(x);
  h = h * 31u + (U)d4_le_1(x);
  h = h * 31u + (U)rd4_le_1(x);
  h = h * 31u + (U)d4_le_5(x);
  h = h * 31u + (U)rd4_le_5(x);
  h = h * 31u + (U)d4_le_3(x);
  h = h * 31u + (U)rd4_le_3(x);
  h = h * 31u + (U)d4_le_7(x);
  h = h * 31u + (U)rd4_le_7(x);
  h = h * 31u + (U)d4_gt_0(x);
  h = h * 31u + (U)rd4_gt_0(x);
  h = h * 31u + (U)d4_gt_1(x);
  h = h * 31u + (U)rd4_gt_1(x);
  h = h * 31u + (U)d4_gt_5(x);
  h = h * 31u + (U)rd4_gt_5(x);
  h = h * 31u + (U)d4_gt_3(x);
  h = h * 31u + (U)rd4_gt_3(x);
  h = h * 31u + (U)d4_gt_7(x);
  h = h * 31u + (U)rd4_gt_7(x);
  h = h * 31u + (U)d4_eq_0(x);
  h = h * 31u + (U)rd4_eq_0(x);
  h = h * 31u + (U)d4_eq_1(x);
  h = h * 31u + (U)rd4_eq_1(x);
  h = h * 31u + (U)d4_eq_5(x);
  h = h * 31u + (U)rd4_eq_5(x);
  h = h * 31u + (U)d4_eq_3(x);
  h = h * 31u + (U)rd4_eq_3(x);
  h = h * 31u + (U)d4_eq_7(x);
  h = h * 31u + (U)rd4_eq_7(x);
  h = h * 31u + (U)d4_ne_0(x);
  h = h * 31u + (U)rd4_ne_0(x);
  h = h * 31u + (U)d4_ne_1(x);
  h = h * 31u + (U)rd4_ne_1(x);
  h = h * 31u + (U)d4_ne_5(x);
  h = h * 31u + (U)rd4_ne_5(x);
  h = h * 31u + (U)d4_ne_3(x);
  h = h * 31u + (U)rd4_ne_3(x);
  h = h * 31u + (U)d4_ne_7(x);
  h = h * 31u + (U)rd4_ne_7(x);
  return h;
}

static U sum_s8(U x)
{
  U h = 0;
  h = h * 31u + (U)s8_lt_0(x);
  h = h * 31u + (U)rs8_lt_0(x);
  h = h * 31u + (U)s8_lt_1(x);
  h = h * 31u + (U)rs8_lt_1(x);
  h = h * 31u + (U)s8_lt_5(x);
  h = h * 31u + (U)rs8_lt_5(x);
  h = h * 31u + (U)s8_lt_3(x);
  h = h * 31u + (U)rs8_lt_3(x);
  h = h * 31u + (U)s8_lt_7(x);
  h = h * 31u + (U)rs8_lt_7(x);
  h = h * 31u + (U)s8_ge_0(x);
  h = h * 31u + (U)rs8_ge_0(x);
  h = h * 31u + (U)s8_ge_1(x);
  h = h * 31u + (U)rs8_ge_1(x);
  h = h * 31u + (U)s8_ge_5(x);
  h = h * 31u + (U)rs8_ge_5(x);
  h = h * 31u + (U)s8_ge_3(x);
  h = h * 31u + (U)rs8_ge_3(x);
  h = h * 31u + (U)s8_ge_7(x);
  h = h * 31u + (U)rs8_ge_7(x);
  h = h * 31u + (U)s8_le_0(x);
  h = h * 31u + (U)rs8_le_0(x);
  h = h * 31u + (U)s8_le_1(x);
  h = h * 31u + (U)rs8_le_1(x);
  h = h * 31u + (U)s8_le_5(x);
  h = h * 31u + (U)rs8_le_5(x);
  h = h * 31u + (U)s8_le_3(x);
  h = h * 31u + (U)rs8_le_3(x);
  h = h * 31u + (U)s8_le_7(x);
  h = h * 31u + (U)rs8_le_7(x);
  h = h * 31u + (U)s8_gt_0(x);
  h = h * 31u + (U)rs8_gt_0(x);
  h = h * 31u + (U)s8_gt_1(x);
  h = h * 31u + (U)rs8_gt_1(x);
  h = h * 31u + (U)s8_gt_5(x);
  h = h * 31u + (U)rs8_gt_5(x);
  h = h * 31u + (U)s8_gt_3(x);
  h = h * 31u + (U)rs8_gt_3(x);
  h = h * 31u + (U)s8_gt_7(x);
  h = h * 31u + (U)rs8_gt_7(x);
  h = h * 31u + (U)s8_eq_0(x);
  h = h * 31u + (U)rs8_eq_0(x);
  h = h * 31u + (U)s8_eq_1(x);
  h = h * 31u + (U)rs8_eq_1(x);
  h = h * 31u + (U)s8_eq_5(x);
  h = h * 31u + (U)rs8_eq_5(x);
  h = h * 31u + (U)s8_eq_3(x);
  h = h * 31u + (U)rs8_eq_3(x);
  h = h * 31u + (U)s8_eq_7(x);
  h = h * 31u + (U)rs8_eq_7(x);
  h = h * 31u + (U)s8_ne_0(x);
  h = h * 31u + (U)rs8_ne_0(x);
  h = h * 31u + (U)s8_ne_1(x);
  h = h * 31u + (U)rs8_ne_1(x);
  h = h * 31u + (U)s8_ne_5(x);
  h = h * 31u + (U)rs8_ne_5(x);
  h = h * 31u + (U)s8_ne_3(x);
  h = h * 31u + (U)rs8_ne_3(x);
  h = h * 31u + (U)s8_ne_7(x);
  h = h * 31u + (U)rs8_ne_7(x);
  return h;
}

static U sum_dbig(U x)
{
  U h = 0;
  h = h * 31u + (U)dbig_lt_0(x);
  h = h * 31u + (U)rdbig_lt_0(x);
  h = h * 31u + (U)dbig_lt_1(x);
  h = h * 31u + (U)rdbig_lt_1(x);
  h = h * 31u + (U)dbig_lt_5(x);
  h = h * 31u + (U)rdbig_lt_5(x);
  h = h * 31u + (U)dbig_lt_3(x);
  h = h * 31u + (U)rdbig_lt_3(x);
  h = h * 31u + (U)dbig_lt_7(x);
  h = h * 31u + (U)rdbig_lt_7(x);
  h = h * 31u + (U)dbig_ge_0(x);
  h = h * 31u + (U)rdbig_ge_0(x);
  h = h * 31u + (U)dbig_ge_1(x);
  h = h * 31u + (U)rdbig_ge_1(x);
  h = h * 31u + (U)dbig_ge_5(x);
  h = h * 31u + (U)rdbig_ge_5(x);
  h = h * 31u + (U)dbig_ge_3(x);
  h = h * 31u + (U)rdbig_ge_3(x);
  h = h * 31u + (U)dbig_ge_7(x);
  h = h * 31u + (U)rdbig_ge_7(x);
  h = h * 31u + (U)dbig_le_0(x);
  h = h * 31u + (U)rdbig_le_0(x);
  h = h * 31u + (U)dbig_le_1(x);
  h = h * 31u + (U)rdbig_le_1(x);
  h = h * 31u + (U)dbig_le_5(x);
  h = h * 31u + (U)rdbig_le_5(x);
  h = h * 31u + (U)dbig_le_3(x);
  h = h * 31u + (U)rdbig_le_3(x);
  h = h * 31u + (U)dbig_le_7(x);
  h = h * 31u + (U)rdbig_le_7(x);
  h = h * 31u + (U)dbig_gt_0(x);
  h = h * 31u + (U)rdbig_gt_0(x);
  h = h * 31u + (U)dbig_gt_1(x);
  h = h * 31u + (U)rdbig_gt_1(x);
  h = h * 31u + (U)dbig_gt_5(x);
  h = h * 31u + (U)rdbig_gt_5(x);
  h = h * 31u + (U)dbig_gt_3(x);
  h = h * 31u + (U)rdbig_gt_3(x);
  h = h * 31u + (U)dbig_gt_7(x);
  h = h * 31u + (U)rdbig_gt_7(x);
  h = h * 31u + (U)dbig_eq_0(x);
  h = h * 31u + (U)rdbig_eq_0(x);
  h = h * 31u + (U)dbig_eq_1(x);
  h = h * 31u + (U)rdbig_eq_1(x);
  h = h * 31u + (U)dbig_eq_5(x);
  h = h * 31u + (U)rdbig_eq_5(x);
  h = h * 31u + (U)dbig_eq_3(x);
  h = h * 31u + (U)rdbig_eq_3(x);
  h = h * 31u + (U)dbig_eq_7(x);
  h = h * 31u + (U)rdbig_eq_7(x);
  h = h * 31u + (U)dbig_ne_0(x);
  h = h * 31u + (U)rdbig_ne_0(x);
  h = h * 31u + (U)dbig_ne_1(x);
  h = h * 31u + (U)rdbig_ne_1(x);
  h = h * 31u + (U)dbig_ne_5(x);
  h = h * 31u + (U)rdbig_ne_5(x);
  h = h * 31u + (U)dbig_ne_3(x);
  h = h * 31u + (U)rdbig_ne_3(x);
  h = h * 31u + (U)dbig_ne_7(x);
  h = h * 31u + (U)rdbig_ne_7(x);
  return h;
}

static U sum_var(U x, U d)
{
  U h = 0;
  h = h * 31u + (U)v_lt_0(x, d);
  h = h * 31u + (U)rv_lt_0(x, d);
  h = h * 31u + (U)v_lt_1(x, d);
  h = h * 31u + (U)rv_lt_1(x, d);
  h = h * 31u + (U)v_lt_2(x, d);
  h = h * 31u + (U)rv_lt_2(x, d);
  h = h * 31u + (U)v_ge_0(x, d);
  h = h * 31u + (U)rv_ge_0(x, d);
  h = h * 31u + (U)v_ge_1(x, d);
  h = h * 31u + (U)rv_ge_1(x, d);
  h = h * 31u + (U)v_ge_2(x, d);
  h = h * 31u + (U)rv_ge_2(x, d);
  h = h * 31u + (U)v_le_0(x, d);
  h = h * 31u + (U)rv_le_0(x, d);
  h = h * 31u + (U)v_le_1(x, d);
  h = h * 31u + (U)rv_le_1(x, d);
  h = h * 31u + (U)v_le_2(x, d);
  h = h * 31u + (U)rv_le_2(x, d);
  h = h * 31u + (U)v_gt_0(x, d);
  h = h * 31u + (U)rv_gt_0(x, d);
  h = h * 31u + (U)v_gt_1(x, d);
  h = h * 31u + (U)rv_gt_1(x, d);
  h = h * 31u + (U)v_gt_2(x, d);
  h = h * 31u + (U)rv_gt_2(x, d);
  h = h * 31u + (U)v_eq_0(x, d);
  h = h * 31u + (U)rv_eq_0(x, d);
  h = h * 31u + (U)v_eq_1(x, d);
  h = h * 31u + (U)rv_eq_1(x, d);
  h = h * 31u + (U)v_eq_2(x, d);
  h = h * 31u + (U)rv_eq_2(x, d);
  h = h * 31u + (U)v_ne_0(x, d);
  h = h * 31u + (U)rv_ne_0(x, d);
  h = h * 31u + (U)v_ne_1(x, d);
  h = h * 31u + (U)rv_ne_1(x, d);
  h = h * 31u + (U)v_ne_2(x, d);
  h = h * 31u + (U)rv_ne_2(x, d);
  return h;
}

int main(void)
{
  static const U xs[] = {0, 1, 2, 3, 4, 11, 12, 13, 35, 36, 59, 60, 83, 84, 255, 256, 1279, 1280, 1791, 1792,
                         0x3fffffffu, 0x40000000u, 0x7fffffffu, 0x80000000u, 0xbfffffffu, 0xc0000000u, 0xfffffffeu, 0xffffffffu};
  static const U ds[] = {1, 2, 3, 12, 0x80000000u, 0xffffffffu};
  U h = 0;
  for (unsigned k = 0; k < sizeof(xs) / sizeof(*xs); k++)
  {
    U x = xs[k];
    h = h * 131u + sum_d3(x);
    h = h * 131u + sum_d12(x);
    h = h * 131u + sum_d4(x);
    h = h * 131u + sum_s8(x);
    h = h * 131u + sum_dbig(x);
    for (unsigned j = 0; j < sizeof(ds) / sizeof(*ds); j++)
      h = h * 131u + sum_var(x, ds[j]) + (U)names_end(x, ds[j], 0x80000001u) + twice(x, ds[j]);
    printf("%u %08x\n", k, h);
  }
  return 0;
}
