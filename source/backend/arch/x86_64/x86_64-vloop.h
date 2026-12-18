/*
 *  TCC IR - x86_64 loop vectorizer: the vector loop descriptor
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

/* The vectorizer (opt/flat/loop/vectorize.c) puts, in front of a counted
 * loop, a call to __tcc_vloop whose symbol addend indexes one of these;
 * the x86_64 call emitter expands it in place into an SSE2 loop over the
 * whole vectors of [i, bound), leaving the rest to the scalar loop.
 *
 *   arguments   0: i (int)  1: bound (int)  2..: bases, invariants
 *               (VL_TRIP_COUNT: 0 the count; VL_TRIP_PTR: 0 p, 1 end)
 *   result      without a reduction: the new i (int), or the elements done;
 *               with one: (that << 32) | the lanes' reduction (low word)
 *
 * The emitter's GPRs: rdi/rsi (i, bound) become free after the set-up,
 * rax the element index, r11 the vector end, r10 a temporary; the bases
 * stay in rdx, rcx, r8, r9 (the arguments are ordered i, bound, bases, int
 * values, FP values; values past the registers are on the stack, read
 * before the loop: no call is made, so at [rsp + their offset]).  xmm13-15 are the ops' temporaries;
 * every node lives in its `reg`, chosen by the vectorizer (FP invariants in
 * their argument registers, splatted in place). */

#ifndef TCC_VLOOP_H
#define TCC_VLOOP_H

#include <stdint.h>

enum
{
  VL_I32, /* int / unsigned, 4 lanes */
  VL_F32, /* float, 4 lanes */
  VL_F64, /* double, 2 lanes */
  VL_I8,  /* char lanes, 16: only + - & | ^ (exact in the low bits) */
  VL_I16  /* short lanes, 8: also * and << */
};

enum
{
  VN_LOAD,     /* [arg + idx*size + imm]: the lanes' elements */
  VN_LOAD_UNI, /* [arg + imm]: one element, in every lane */
  VN_SPLAT,    /* argument `arg`, in every lane */
  VN_CONST,    /* imm (an int, or the FP bits), in every lane */
  VN_IOTA,     /* lane l: i + imm + l (a running index vector) */
  VN_BIN,      /* op(a, b): TCCIR_OP_ADD .. FDIV */
  VN_NEG,      /* -a (int or FP) */
  VN_CVT,      /* a converted: int -> float (type F32), float -> int (I32) */
  VN_STORE,    /* [arg + idx*size + imm] <- a */
  VN_CMP,      /* all ones where a > b (imm 4: a == b; 2: unsigned; 1: the
                * opposite); imm 8: FP, cmpps predicate imm >> 4 */
  VN_ANDN,     /* ~a & b (masks) */
  VN_SEL       /* m ? a : b, lane by lane (m a mask) */
};

typedef struct
{
  uint8_t kind, type, op;
  int8_t arg;  /* argument index (LOAD / LOAD_UNI / SPLAT / STORE) */
  int8_t reg;  /* the xmm holding the value, -1 for a store */
  uint8_t uni; /* the same in every iteration: computed before the loop */
  int16_t a, b;
  int16_t m; /* VN_SEL's mask, else -1 */
  int64_t imm;
} TCCVNode;

/* A range to keep apart from a store's: the vector part of an access
 * (stride 1: [arg + i*size + off, arg + end*size + off)) or one element
 * (stride 0: [arg + off, arg + off + size)). */
typedef struct
{
  int8_t sarg, aarg;
  uint8_t ssize, asize, astride;
  int32_t soff, aoff;
} TCCVCheck;

#define TCC_VL_MAX_NODES 48
#define TCC_VL_MAX_ARGS 16
#define TCC_VL_MAX_CHECKS 8

/* how the trip count comes from arguments 0 / 1 */
enum
{
  VL_TRIP_LT,    /* i < bound: elements i .. bound-1, the index absolute */
  VL_TRIP_COUNT, /* a count-down counter: arg 0 elements from index 0 */
  VL_TRIP_PTR    /* p < end (or !=): (end - p) >> trip_shift from index 0 */
};

typedef struct
{
  int trip, trip_shift, trip_w64, trip_signed; /* (signed: a count <= 0 is none) */
  int nnodes, lanes;
  int red;    /* the node accumulated, -1 for none */
  int red_op; /* TCCIR_OP_ADD / XOR / OR / AND / MUL */
  int red_reg;
  int iota_step; /* the CONST node of the lane count added each iteration */
  int nargs;
  uint8_t arg_kind[TCC_VL_MAX_ARGS]; /* 0 GPR (ptr / int), 1 float, 2 double */
  int8_t arg_reg[TCC_VL_MAX_ARGS];   /* its ABI register: a GPR or an xmm; -1: */
  int16_t arg_stk[TCC_VL_MAX_ARGS];  /* at [rsp + arg_stk] (read before the loop) */
  int nchecks;
  TCCVCheck checks[TCC_VL_MAX_CHECKS];
  TCCVNode n[TCC_VL_MAX_NODES];
} TCCVLoop;

/* the loop of a __tcc_vloop call (its symbol addend) */
const TCCVLoop *tcc_vloop_get(int idx);

#endif
