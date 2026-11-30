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

#include "thop_dsp.h"
#include "thumb.h"

#include <string.h>

/* ═══════════════════════════════════════════════════════════════════
 *  DSP and SIMD instructions
 * ═══════════════════════════════════════════════════════════════════ */

/* ───── UADD8 / USUB8 / SEL (T32 only, ARMv7E-M / v8-M) ───── */

TH_TABLE(TH_UADD8, "uadd8", {THOP_SHAPE_DSP_REG3, 0xfa80f040, 0});
TH_TABLE(TH_USUB8, "usub8", {THOP_SHAPE_DSP_REG3, 0xfac0f040, 0});
TH_TABLE(TH_SEL, "sel", {THOP_SHAPE_DSP_REG3, 0xfaa0f080, 0});

/* ───── PKHBT (T32 only) ───── */

thumb_opcode pkhbt_emit(uint32_t base, const thop_args *a)
{
  uint32_t shift_n = a->shift.value;
  uint32_t tb = (a->shift.type == THUMB_SHIFT_ASR) ? 1 : 0;
  uint32_t op = base | (a->rd << 8) | (a->rn << 16) | (a->rm << 0) |
                ((shift_n & 3) << 6) | (((shift_n >> 2) & 7) << 12) | (tb << 5);
  return (thumb_opcode){.size = 4, .opcode = op};
}

TH_TABLE(TH_PKHBT, "pkhbt", {THOP_SHAPE_PKH, 0xeac00000, THOP_CUSTOM_pkhbt_emit});

/* ───── The rest of the DSP extension: one descriptor table ─────
 *
 * Parallel add/subtract, saturating arithmetic, the halfword / dual / word
 * multiplies, USAD8, SSAT16/USAT16 and the dual-byte extends.  Names live in
 * fixed arrays, not behind pointers, so the table needs no relocation (on
 * YasOS a pointer table lands in every compiler process's RAM). */

typedef struct th_dsp_desc
{
  char name[8];
  uint8_t form;
  uint32_t base;
} th_dsp_desc;

static const th_dsp_desc th_dsp_descs[] = {
#define TH_DSP_DEF(id, nm, form, base) [TH_DSP_##id] = {nm, TH_DSP_FORM_##form, base},
#include "thop_dsp_def.h"
#undef TH_DSP_DEF
};
_Static_assert(sizeof(th_dsp_descs) / sizeof(th_dsp_descs[0]) == TH_DSP_COUNT, "thop_dsp_def.h and th_dsp_op");

int th_dsp_lookup(const char *name)
{
  for (int i = 0; i < TH_DSP_COUNT; i++)
    if (!strcmp(th_dsp_descs[i].name, name))
      return i;
  return -1;
}

th_dsp_form th_dsp_form_of(th_dsp_op op)
{
  return (th_dsp_form)th_dsp_descs[op].form;
}

const char *th_dsp_name(th_dsp_op op)
{
  return th_dsp_descs[op].name;
}

static thumb_opcode th_dsp_emit(th_dsp_op op, int shape, thop_args a)
{
  const thop_variant v[1] = {{shape, th_dsp_descs[op].base, 0}};
  return thop_emit(th_dsp_descs[op].name, v, 1, a);
}

thumb_opcode th_dsp_reg3(th_dsp_op op, uint32_t rd, uint32_t rn, uint32_t rm)
{
  return th_dsp_emit(op, THOP_SHAPE_DSP_REG3, (thop_args){.rd = rd, .rn = rn, .rm = rm});
}

thumb_opcode th_dsp_reg4(th_dsp_op op, uint32_t rd, uint32_t rn, uint32_t rm, uint32_t ra)
{
  return th_dsp_emit(op, THOP_SHAPE_DSP_MLA, (thop_args){.rd = rd, .rn = rn, .rm = rm, .ra = ra});
}

thumb_opcode th_dsp_long(th_dsp_op op, uint32_t rdlo, uint32_t rdhi, uint32_t rn, uint32_t rm)
{
  return th_dsp_emit(op, THOP_SHAPE_DSP_LONG, (thop_args){.rd = rdhi, .rn = rn, .rm = rm, .ra = rdlo});
}

thumb_opcode th_dsp_sat16(th_dsp_op op, uint32_t rd, uint32_t sat, uint32_t rn)
{
  if (op == TH_DSP_SSAT16)
  {
    if (sat < 1 || sat > 16)
      return (thumb_opcode){0, 0};
    sat -= 1;
  }
  return th_dsp_emit(op, THOP_SHAPE_DSP_SAT16, (thop_args){.rd = rd, .rn = rn, .imm = sat});
}

thumb_opcode th_dsp_extend16(th_dsp_op op, uint32_t rd, uint32_t rn, uint32_t rm, uint32_t ror)
{
  thumb_shift shift = {0, 0};
  if (ror)
  {
    shift.type = THUMB_SHIFT_ROR;
    shift.value = ror;
  }
  if (th_dsp_form_of(op) == TH_DSP_FORM_EXTEND16)
    rn = 15; /* Rn = 0b1111 is already in the base */
  return th_dsp_emit(op, THOP_SHAPE_DSP_EXTEND16, (thop_args){.rd = rd, .rn = rn, .rm = rm, .imm = ror, .shift = shift});
}

/* ═══════════════════════════════════════════════════════════════════
 *  Public wrappers
 * ═══════════════════════════════════════════════════════════════════ */

thumb_opcode th_uadd8(uint16_t rd, uint16_t rn, uint16_t rm)
{
  return thop_emit_table(&TH_UADD8, (thop_args){.rd = rd, .rn = rn, .rm = rm});
}

thumb_opcode th_usub8(uint16_t rd, uint16_t rn, uint16_t rm)
{
  return thop_emit_table(&TH_USUB8, (thop_args){.rd = rd, .rn = rn, .rm = rm});
}

thumb_opcode th_sel(uint16_t rd, uint16_t rn, uint16_t rm)
{
  return thop_emit_table(&TH_SEL, (thop_args){.rd = rd, .rn = rn, .rm = rm});
}

thumb_opcode th_pkhbt(uint32_t rd, uint32_t rn, uint32_t rm, thumb_shift shift)
{
  return thop_emit_table(&TH_PKHBT, (thop_args){.rd = rd, .rn = rn, .rm = rm, .shift = shift});
}
