/*
 * arm_acle.h -- ARM C Language Extensions: the DSP, SIMD32 and saturation
 * intrinsics of an ARMv7E-M / ARMv8-M Mainline core with the DSP extension
 * (Cortex-M4/M7/M33/M55), for TinyCC.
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
 *
 * The names, argument and result types are ACLE's (section 9, "Data-processing
 * intrinsics"), as gcc's and clang's arm_acle.h give them and CMSIS-DSP calls
 * them.  Each one is a single instruction, written as inline asm in an
 * always_inline function: the asm reads and writes registers only (no memory,
 * no flags but Q), so it is neither volatile nor a memory clobber.  The
 * packed types -- int16x2_t, uint8x4_t and kin -- are 32-bit integers, as
 * ACLE defines them.  tcc inlines them from -O1 up; at -O0 each is a call to
 * a local copy of the function.
 *
 * __ssat, __usat, __ssat16 and __usat16 take their saturation position as an
 * integer constant expression, like gcc's builtins; they are macros so the
 * constant reaches the instruction at every optimisation level.
 *
 * Available when tcc predefines the feature macro: __ARM_FEATURE_SAT for
 * __ssat/__usat, __ARM_FEATURE_DSP for the Q arithmetic and halfword
 * multiplies, __ARM_FEATURE_SIMD32 for the packed 8/16-bit operations (all
 * three on -march=armv7e-m, armv8-m.main and armv8.1-m.main, tcc's default).
 */

/* C header of yasc module arm_acle (arm_acle.yc), written by tcc -fmodule-header.
   Do not edit: it is written again when the module's interface changes. */
#ifndef YASC_MODULE_ARM_ACLE_H
#define YASC_MODULE_ARM_ACLE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define __TCC_ACLE_FN static __inline__ __attribute__((__always_inline__, __unused__))

#if defined(__ARM_FEATURE_SAT)
/* Saturate to a signed (1..32 bit) / unsigned (0..31 bit) range. */
#define __ssat(x, sat)                                                         \
  __extension__({                                                              \
    int32_t __acle_r;                                                          \
    __asm__("ssat %0, %1, %2" : "=r"(__acle_r) : "i"(sat), "r"((int32_t)(x))); \
    __acle_r;                                                                  \
  })
#define __usat(x, sat)                                                         \
  __extension__({                                                              \
    uint32_t __acle_r;                                                         \
    __asm__("usat %0, %1, %2" : "=r"(__acle_r) : "i"(sat), "r"((int32_t)(x))); \
    __acle_r;                                                                  \
  })
#endif

#if defined(__ARM_FEATURE_SIMD32) || defined(__ARM_FEATURE_DSP)
typedef int32_t int8x4_t;
typedef int32_t int16x2_t;
typedef uint32_t uint8x4_t;
typedef uint32_t uint16x2_t;
#endif

/* name(a, b) = insn a, b */
#define __TCC_ACLE_2(name, insn, rt, t1, t2)                                   \
  __TCC_ACLE_FN rt name(t1 __a, t2 __b)                                        \
  {                                                                            \
    rt __r;                                                                    \
    __asm__(insn " %0, %1, %2" : "=r"(__r) : "r"(__a), "r"(__b));              \
    return __r;                                                                \
  }
/* name(a, b, c) = insn a, b, c (c the accumulator) */
#define __TCC_ACLE_3(name, insn, rt, t1, t2, t3)                               \
  __TCC_ACLE_FN rt name(t1 __a, t2 __b, t3 __c)                                \
  {                                                                            \
    rt __r;                                                                    \
    __asm__(insn " %0, %1, %2, %3" : "=r"(__r) : "r"(__a), "r"(__b), "r"(__c)); \
    return __r;                                                                \
  }
/* name(a, b, acc) with a 64-bit accumulator in a RdLo/RdHi pair */
#define __TCC_ACLE_L(name, insn)                                               \
  __TCC_ACLE_FN int64_t name(int16x2_t __a, int16x2_t __b, int64_t __acc)      \
  {                                                                            \
    uint32_t __lo = (uint32_t)(uint64_t)__acc;                                 \
    uint32_t __hi = (uint32_t)((uint64_t)__acc >> 32);                         \
    __asm__(insn " %0, %1, %2, %3" : "+r"(__lo), "+r"(__hi) : "r"(__a), "r"(__b)); \
    return (int64_t)(((uint64_t)__hi << 32) | __lo);                           \
  }

#if defined(__ARM_FEATURE_DSP)
/* Saturating 32-bit arithmetic (sets Q on saturation).  QADD and QSUB take
 * their sources as Rd, Rm, Rn: __qsub(a, b) = a - b. */
__TCC_ACLE_FN int32_t __qadd(int32_t __a, int32_t __b)
{
  int32_t __r;
  __asm__("qadd %0, %1, %2" : "=r"(__r) : "r"(__a), "r"(__b));
  return __r;
}
__TCC_ACLE_FN int32_t __qsub(int32_t __a, int32_t __b)
{
  int32_t __r;
  __asm__("qsub %0, %1, %2" : "=r"(__r) : "r"(__a), "r"(__b));
  return __r;
}
__TCC_ACLE_FN int32_t __qdbl(int32_t __a)
{
  int32_t __r;
  __asm__("qadd %0, %1, %1" : "=r"(__r) : "r"(__a));
  return __r;
}

/* 16x16 -> 32 multiplies of the bottom (b) / top (t) halves, and
 * 32x16 -> top 32 bits of 48 (w); the smla forms add an accumulator. */
__TCC_ACLE_2(__smulbb, "smulbb", int32_t, int32_t, int32_t)
__TCC_ACLE_2(__smulbt, "smulbt", int32_t, int32_t, int32_t)
__TCC_ACLE_2(__smultb, "smultb", int32_t, int32_t, int32_t)
__TCC_ACLE_2(__smultt, "smultt", int32_t, int32_t, int32_t)
__TCC_ACLE_3(__smlabb, "smlabb", int32_t, int32_t, int32_t, int32_t)
__TCC_ACLE_3(__smlabt, "smlabt", int32_t, int32_t, int32_t, int32_t)
__TCC_ACLE_3(__smlatb, "smlatb", int32_t, int32_t, int32_t, int32_t)
__TCC_ACLE_3(__smlatt, "smlatt", int32_t, int32_t, int32_t, int32_t)
__TCC_ACLE_2(__smulwb, "smulwb", int32_t, int32_t, int32_t)
__TCC_ACLE_2(__smulwt, "smulwt", int32_t, int32_t, int32_t)
__TCC_ACLE_3(__smlawb, "smlawb", int32_t, int32_t, int32_t, int32_t)
__TCC_ACLE_3(__smlawt, "smlawt", int32_t, int32_t, int32_t, int32_t)
#endif /* __ARM_FEATURE_DSP */

#if defined(__ARM_FEATURE_SIMD32)
#define __ssat16(x, sat)                                                       \
  __extension__({                                                              \
    int16x2_t __acle_r;                                                        \
    __asm__("ssat16 %0, %1, %2" : "=r"(__acle_r) : "i"(sat), "r"((int16x2_t)(x))); \
    __acle_r;                                                                  \
  })
#define __usat16(x, sat)                                                       \
  __extension__({                                                              \
    uint16x2_t __acle_r;                                                       \
    __asm__("usat16 %0, %1, %2" : "=r"(__acle_r) : "i"(sat), "r"((int16x2_t)(x))); \
    __acle_r;                                                                  \
  })

/* Packed 8-bit and 16-bit add / subtract: s, q (saturating), sh (signed
 * halving), u, uq, uh; asx = add top / subtract bottom (with the halves of
 * b exchanged), sax the other way round.  s and u set the GE flags __sel reads. */
__TCC_ACLE_2(__sadd8, "sadd8", int8x4_t, int8x4_t, int8x4_t)
__TCC_ACLE_2(__ssub8, "ssub8", int8x4_t, int8x4_t, int8x4_t)
__TCC_ACLE_2(__sadd16, "sadd16", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__ssub16, "ssub16", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__sasx, "sasx", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__ssax, "ssax", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__qadd8, "qadd8", int8x4_t, int8x4_t, int8x4_t)
__TCC_ACLE_2(__qsub8, "qsub8", int8x4_t, int8x4_t, int8x4_t)
__TCC_ACLE_2(__qadd16, "qadd16", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__qsub16, "qsub16", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__qasx, "qasx", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__qsax, "qsax", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__shadd8, "shadd8", int8x4_t, int8x4_t, int8x4_t)
__TCC_ACLE_2(__shsub8, "shsub8", int8x4_t, int8x4_t, int8x4_t)
__TCC_ACLE_2(__shadd16, "shadd16", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__shsub16, "shsub16", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__shasx, "shasx", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__shsax, "shsax", int16x2_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__uadd8, "uadd8", uint8x4_t, uint8x4_t, uint8x4_t)
__TCC_ACLE_2(__usub8, "usub8", uint8x4_t, uint8x4_t, uint8x4_t)
__TCC_ACLE_2(__uadd16, "uadd16", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__usub16, "usub16", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__uasx, "uasx", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__usax, "usax", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__uqadd8, "uqadd8", uint8x4_t, uint8x4_t, uint8x4_t)
__TCC_ACLE_2(__uqsub8, "uqsub8", uint8x4_t, uint8x4_t, uint8x4_t)
__TCC_ACLE_2(__uqadd16, "uqadd16", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__uqsub16, "uqsub16", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__uqasx, "uqasx", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__uqsax, "uqsax", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__uhadd8, "uhadd8", uint8x4_t, uint8x4_t, uint8x4_t)
__TCC_ACLE_2(__uhsub8, "uhsub8", uint8x4_t, uint8x4_t, uint8x4_t)
__TCC_ACLE_2(__uhadd16, "uhadd16", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__uhsub16, "uhsub16", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__uhasx, "uhasx", uint16x2_t, uint16x2_t, uint16x2_t)
__TCC_ACLE_2(__uhsax, "uhsax", uint16x2_t, uint16x2_t, uint16x2_t)

/* Pick each byte from a or b by the GE flags of the last s/u add8/sub8. */
__TCC_ACLE_2(__sel, "sel", uint8x4_t, uint8x4_t, uint8x4_t)

/* Sum of absolute byte differences (+ accumulator). */
__TCC_ACLE_2(__usad8, "usad8", uint32_t, uint8x4_t, uint8x4_t)
__TCC_ACLE_3(__usada8, "usada8", uint32_t, uint8x4_t, uint8x4_t, uint32_t)

/* Bytes 0 and 2 extended to two halfwords (+ a packed accumulator). */
__TCC_ACLE_FN int16x2_t __sxtb16(int8x4_t __a)
{
  int16x2_t __r;
  __asm__("sxtb16 %0, %1" : "=r"(__r) : "r"(__a));
  return __r;
}
__TCC_ACLE_FN uint16x2_t __uxtb16(uint8x4_t __a)
{
  uint16x2_t __r;
  __asm__("uxtb16 %0, %1" : "=r"(__r) : "r"(__a));
  return __r;
}
__TCC_ACLE_2(__sxtab16, "sxtab16", int16x2_t, int16x2_t, int8x4_t)
__TCC_ACLE_2(__uxtab16, "uxtab16", uint16x2_t, uint16x2_t, uint8x4_t)

/* Dual 16x16 multiplies: ad = sum of the two products, sd = bottom minus
 * top, x = halves of b exchanged; the smla/smls forms add an accumulator,
 * the l forms a 64-bit one. */
__TCC_ACLE_2(__smuad, "smuad", int32_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__smuadx, "smuadx", int32_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__smusd, "smusd", int32_t, int16x2_t, int16x2_t)
__TCC_ACLE_2(__smusdx, "smusdx", int32_t, int16x2_t, int16x2_t)
__TCC_ACLE_3(__smlad, "smlad", int32_t, int16x2_t, int16x2_t, int32_t)
__TCC_ACLE_3(__smladx, "smladx", int32_t, int16x2_t, int16x2_t, int32_t)
__TCC_ACLE_3(__smlsd, "smlsd", int32_t, int16x2_t, int16x2_t, int32_t)
__TCC_ACLE_3(__smlsdx, "smlsdx", int32_t, int16x2_t, int16x2_t, int32_t)
__TCC_ACLE_L(__smlald, "smlald")
__TCC_ACLE_L(__smlaldx, "smlaldx")
__TCC_ACLE_L(__smlsld, "smlsld")
__TCC_ACLE_L(__smlsldx, "smlsldx")
#endif /* __ARM_FEATURE_SIMD32 */

#undef __TCC_ACLE_2
#undef __TCC_ACLE_3
#undef __TCC_ACLE_L
#undef __TCC_ACLE_FN

#ifdef __cplusplus
}
#endif

#ifdef __YASC__
#pragma yasc import arm_acle
#else
#endif

#endif
