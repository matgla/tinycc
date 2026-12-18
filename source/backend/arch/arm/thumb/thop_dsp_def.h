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

/* thop_dsp_def.h -- the DSP-extension instructions thop_dsp.c encodes
 * through one descriptor table: TH_DSP_DEF(id, mnemonic, form, T32 base).
 * Every base was checked against arm-none-eabi-as -march=armv8-m.main+dsp
 * (tests/thumb/armv8m/test_dsp_*.S).  No include guard: included with
 * different TH_DSP_DEF definitions. */

TH_DSP_DEF(SADD8, "sadd8", REG3, 0xfa80f000)
TH_DSP_DEF(SADD16, "sadd16", REG3, 0xfa90f000)
TH_DSP_DEF(SASX, "sasx", REG3, 0xfaa0f000)
TH_DSP_DEF(SSUB8, "ssub8", REG3, 0xfac0f000)
TH_DSP_DEF(SSUB16, "ssub16", REG3, 0xfad0f000)
TH_DSP_DEF(SSAX, "ssax", REG3, 0xfae0f000)
TH_DSP_DEF(QADD8, "qadd8", REG3, 0xfa80f010)
TH_DSP_DEF(QADD16, "qadd16", REG3, 0xfa90f010)
TH_DSP_DEF(QASX, "qasx", REG3, 0xfaa0f010)
TH_DSP_DEF(QSUB8, "qsub8", REG3, 0xfac0f010)
TH_DSP_DEF(QSUB16, "qsub16", REG3, 0xfad0f010)
TH_DSP_DEF(QSAX, "qsax", REG3, 0xfae0f010)
TH_DSP_DEF(SHADD8, "shadd8", REG3, 0xfa80f020)
TH_DSP_DEF(SHADD16, "shadd16", REG3, 0xfa90f020)
TH_DSP_DEF(SHASX, "shasx", REG3, 0xfaa0f020)
TH_DSP_DEF(SHSUB8, "shsub8", REG3, 0xfac0f020)
TH_DSP_DEF(SHSUB16, "shsub16", REG3, 0xfad0f020)
TH_DSP_DEF(SHSAX, "shsax", REG3, 0xfae0f020)
TH_DSP_DEF(UADD8, "uadd8", REG3, 0xfa80f040)
TH_DSP_DEF(UADD16, "uadd16", REG3, 0xfa90f040)
TH_DSP_DEF(UASX, "uasx", REG3, 0xfaa0f040)
TH_DSP_DEF(USUB8, "usub8", REG3, 0xfac0f040)
TH_DSP_DEF(USUB16, "usub16", REG3, 0xfad0f040)
TH_DSP_DEF(USAX, "usax", REG3, 0xfae0f040)
TH_DSP_DEF(UQADD8, "uqadd8", REG3, 0xfa80f050)
TH_DSP_DEF(UQADD16, "uqadd16", REG3, 0xfa90f050)
TH_DSP_DEF(UQASX, "uqasx", REG3, 0xfaa0f050)
TH_DSP_DEF(UQSUB8, "uqsub8", REG3, 0xfac0f050)
TH_DSP_DEF(UQSUB16, "uqsub16", REG3, 0xfad0f050)
TH_DSP_DEF(UQSAX, "uqsax", REG3, 0xfae0f050)
TH_DSP_DEF(UHADD8, "uhadd8", REG3, 0xfa80f060)
TH_DSP_DEF(UHADD16, "uhadd16", REG3, 0xfa90f060)
TH_DSP_DEF(UHASX, "uhasx", REG3, 0xfaa0f060)
TH_DSP_DEF(UHSUB8, "uhsub8", REG3, 0xfac0f060)
TH_DSP_DEF(UHSUB16, "uhsub16", REG3, 0xfad0f060)
TH_DSP_DEF(UHSAX, "uhsax", REG3, 0xfae0f060)
TH_DSP_DEF(QADD, "qadd", QARITH, 0xfa80f080)
TH_DSP_DEF(QDADD, "qdadd", QARITH, 0xfa80f090)
TH_DSP_DEF(QSUB, "qsub", QARITH, 0xfa80f0a0)
TH_DSP_DEF(QDSUB, "qdsub", QARITH, 0xfa80f0b0)
TH_DSP_DEF(SMULBB, "smulbb", REG3, 0xfb10f000)
TH_DSP_DEF(SMLABB, "smlabb", REG4, 0xfb100000)
TH_DSP_DEF(SMLALBB, "smlalbb", LONG, 0xfbc00080)
TH_DSP_DEF(SMULBT, "smulbt", REG3, 0xfb10f010)
TH_DSP_DEF(SMLABT, "smlabt", REG4, 0xfb100010)
TH_DSP_DEF(SMLALBT, "smlalbt", LONG, 0xfbc00090)
TH_DSP_DEF(SMULTB, "smultb", REG3, 0xfb10f020)
TH_DSP_DEF(SMLATB, "smlatb", REG4, 0xfb100020)
TH_DSP_DEF(SMLALTB, "smlaltb", LONG, 0xfbc000a0)
TH_DSP_DEF(SMULTT, "smultt", REG3, 0xfb10f030)
TH_DSP_DEF(SMLATT, "smlatt", REG4, 0xfb100030)
TH_DSP_DEF(SMLALTT, "smlaltt", LONG, 0xfbc000b0)
TH_DSP_DEF(SMULWB, "smulwb", REG3, 0xfb30f000)
TH_DSP_DEF(SMLAWB, "smlawb", REG4, 0xfb300000)
TH_DSP_DEF(SMULWT, "smulwt", REG3, 0xfb30f010)
TH_DSP_DEF(SMLAWT, "smlawt", REG4, 0xfb300010)
TH_DSP_DEF(SMUAD, "smuad", REG3, 0xfb20f000)
TH_DSP_DEF(SMLAD, "smlad", REG4, 0xfb200000)
TH_DSP_DEF(SMUSD, "smusd", REG3, 0xfb40f000)
TH_DSP_DEF(SMLSD, "smlsd", REG4, 0xfb400000)
TH_DSP_DEF(SMLALD, "smlald", LONG, 0xfbc000c0)
TH_DSP_DEF(SMLSLD, "smlsld", LONG, 0xfbd000c0)
TH_DSP_DEF(SMUADX, "smuadx", REG3, 0xfb20f010)
TH_DSP_DEF(SMLADX, "smladx", REG4, 0xfb200010)
TH_DSP_DEF(SMUSDX, "smusdx", REG3, 0xfb40f010)
TH_DSP_DEF(SMLSDX, "smlsdx", REG4, 0xfb400010)
TH_DSP_DEF(SMLALDX, "smlaldx", LONG, 0xfbc000d0)
TH_DSP_DEF(SMLSLDX, "smlsldx", LONG, 0xfbd000d0)
TH_DSP_DEF(SMMUL, "smmul", REG3, 0xfb50f000)
TH_DSP_DEF(SMMLA, "smmla", REG4, 0xfb500000)
TH_DSP_DEF(SMMLS, "smmls", REG4, 0xfb600000)
TH_DSP_DEF(SMMULR, "smmulr", REG3, 0xfb50f010)
TH_DSP_DEF(SMMLAR, "smmlar", REG4, 0xfb500010)
TH_DSP_DEF(SMMLSR, "smmlsr", REG4, 0xfb600010)
TH_DSP_DEF(USAD8, "usad8", REG3, 0xfb70f000)
TH_DSP_DEF(USADA8, "usada8", REG4, 0xfb700000)
TH_DSP_DEF(SSAT16, "ssat16", SAT16, 0xf3200000)
TH_DSP_DEF(USAT16, "usat16", SAT16, 0xf3a00000)
TH_DSP_DEF(SXTB16, "sxtb16", EXTEND16, 0xfa2ff080)
TH_DSP_DEF(SXTAB16, "sxtab16", EXTADD16, 0xfa20f080)
TH_DSP_DEF(UXTB16, "uxtb16", EXTEND16, 0xfa3ff080)
TH_DSP_DEF(UXTAB16, "uxtab16", EXTADD16, 0xfa30f080)
/* the word / halfword extend-and-add siblings: Rd = Rn +/- extend-and-add of
 * Rm (byte or halfword, signed or unsigned), optional ROR #0/8/16/24. */
TH_DSP_DEF(SXTAH, "sxtah", EXTADD16, 0xfa00f080)
TH_DSP_DEF(UXTAH, "uxtah", EXTADD16, 0xfa10f080)
TH_DSP_DEF(SXTAB, "sxtab", EXTADD16, 0xfa40f080)
TH_DSP_DEF(UXTAB, "uxtab", EXTADD16, 0xfa50f080)
