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

#pragma once

#include <stdint.h>

#include "thumb.h"

thumb_opcode th_uadd8(uint16_t rd, uint16_t rn, uint16_t rm);
thumb_opcode th_usub8(uint16_t rd, uint16_t rn, uint16_t rm);
thumb_opcode th_sel(uint16_t rd, uint16_t rn, uint16_t rm);
thumb_opcode th_pkhbt(uint32_t rd, uint32_t rn, uint32_t rm, thumb_shift shift);

/* The rest of the DSP extension (ARMv7E-M / ARMv8-M Mainline + DSP), by one
 * descriptor table (thop_dsp_def.h): TH_DSP_* names an instruction, th_dsp_lookup finds it by
 * mnemonic (for the assembler), th_dsp_shape says which operands it takes. */
typedef enum th_dsp_op
{
  /* the rows of thop_dsp_def.h, in order */
  TH_DSP_SADD8, TH_DSP_SADD16, TH_DSP_SASX, TH_DSP_SSUB8, TH_DSP_SSUB16, TH_DSP_SSAX,
  TH_DSP_QADD8, TH_DSP_QADD16, TH_DSP_QASX, TH_DSP_QSUB8, TH_DSP_QSUB16, TH_DSP_QSAX,
  TH_DSP_SHADD8, TH_DSP_SHADD16, TH_DSP_SHASX, TH_DSP_SHSUB8, TH_DSP_SHSUB16, TH_DSP_SHSAX,
  TH_DSP_UADD8, TH_DSP_UADD16, TH_DSP_UASX, TH_DSP_USUB8, TH_DSP_USUB16, TH_DSP_USAX,
  TH_DSP_UQADD8, TH_DSP_UQADD16, TH_DSP_UQASX, TH_DSP_UQSUB8, TH_DSP_UQSUB16, TH_DSP_UQSAX,
  TH_DSP_UHADD8, TH_DSP_UHADD16, TH_DSP_UHASX, TH_DSP_UHSUB8, TH_DSP_UHSUB16, TH_DSP_UHSAX,
  TH_DSP_QADD, TH_DSP_QDADD, TH_DSP_QSUB, TH_DSP_QDSUB, TH_DSP_SMULBB, TH_DSP_SMLABB,
  TH_DSP_SMLALBB, TH_DSP_SMULBT, TH_DSP_SMLABT, TH_DSP_SMLALBT, TH_DSP_SMULTB, TH_DSP_SMLATB,
  TH_DSP_SMLALTB, TH_DSP_SMULTT, TH_DSP_SMLATT, TH_DSP_SMLALTT, TH_DSP_SMULWB, TH_DSP_SMLAWB,
  TH_DSP_SMULWT, TH_DSP_SMLAWT, TH_DSP_SMUAD, TH_DSP_SMLAD, TH_DSP_SMUSD, TH_DSP_SMLSD,
  TH_DSP_SMLALD, TH_DSP_SMLSLD, TH_DSP_SMUADX, TH_DSP_SMLADX, TH_DSP_SMUSDX, TH_DSP_SMLSDX,
  TH_DSP_SMLALDX, TH_DSP_SMLSLDX, TH_DSP_SMMUL, TH_DSP_SMMLA, TH_DSP_SMMLS, TH_DSP_SMMULR,
  TH_DSP_SMMLAR, TH_DSP_SMMLSR, TH_DSP_USAD8, TH_DSP_USADA8, TH_DSP_SSAT16, TH_DSP_USAT16,
  TH_DSP_SXTB16, TH_DSP_SXTAB16, TH_DSP_UXTB16, TH_DSP_UXTAB16,
  TH_DSP_SXTAH, TH_DSP_UXTAH, TH_DSP_SXTAB, TH_DSP_UXTAB,
  TH_DSP_COUNT
} th_dsp_op;

/* Operand layout of a TH_DSP_* instruction. */
typedef enum th_dsp_form
{
  TH_DSP_FORM_REG3,     /* Rd, Rn, Rm                  */
  TH_DSP_FORM_QARITH,   /* Rd, Rm, Rn (QADD family)    */
  TH_DSP_FORM_REG4,     /* Rd, Rn, Rm, Ra              */
  TH_DSP_FORM_LONG,     /* RdLo, RdHi, Rn, Rm          */
  TH_DSP_FORM_SAT16,    /* Rd, #sat, Rn                */
  TH_DSP_FORM_EXTEND16, /* Rd, Rm {, ROR #n}           */
  TH_DSP_FORM_EXTADD16, /* Rd, Rn, Rm {, ROR #n}       */
} th_dsp_form;

/* -1 when `name` is not a TH_DSP_* mnemonic. */
int th_dsp_lookup(const char *name);
th_dsp_form th_dsp_form_of(th_dsp_op op);
const char *th_dsp_name(th_dsp_op op);

/* Rd, Rn, Rm (QARITH: Rn is the second source in the encoding, so callers
 * pass the operands in ARM ARM order -- rn = the register in bits [19:16]). */
thumb_opcode th_dsp_reg3(th_dsp_op op, uint32_t rd, uint32_t rn, uint32_t rm);
thumb_opcode th_dsp_reg4(th_dsp_op op, uint32_t rd, uint32_t rn, uint32_t rm, uint32_t ra);
thumb_opcode th_dsp_long(th_dsp_op op, uint32_t rdlo, uint32_t rdhi, uint32_t rn, uint32_t rm);
/* sat as written: 1..16 for SSAT16, 0..15 for USAT16. */
thumb_opcode th_dsp_sat16(th_dsp_op op, uint32_t rd, uint32_t sat, uint32_t rn);
/* rn is ignored for the SXTB16/UXTB16 forms; ror is 0, 8, 16 or 24. */
thumb_opcode th_dsp_extend16(th_dsp_op op, uint32_t rd, uint32_t rn, uint32_t rm, uint32_t ror);
