/* mrs/msr special-register names must match a register name exactly.
 * thumb_parse_special_register() matched with strstr(), so any identifier
 * merely *containing* a register name assembled as that register: `mspx`
 * read MSP, `foo_control_bar` read CONTROL, `xpsr_junk` read xPSR, and
 * `apsr_nzcvq_junk` took the apsr encoding with its mask.  GNU as rejects
 * all of them; so must tcc (docs/bugs/asm-special-register-substring-match.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#if defined MRS_MSPX

__attribute__((noinline)) unsigned mrs_mspx(void)
{
  unsigned v;
  __asm__ volatile("mrs %0, mspx" : "=r"(v));
  return v;
}

#elif defined MRS_FOO_CONTROL_BAR

__attribute__((noinline)) unsigned mrs_foo_control_bar(void)
{
  unsigned v;
  __asm__ volatile("mrs %0, foo_control_bar" : "=r"(v));
  return v;
}

#elif defined MRS_XPSR_JUNK

__attribute__((noinline)) unsigned mrs_xpsr_junk(void)
{
  unsigned v;
  __asm__ volatile("mrs %0, xpsr_junk" : "=r"(v));
  return v;
}

#elif defined MSR_MSPX

__attribute__((noinline)) void msr_mspx(unsigned v)
{
  __asm__ volatile("msr mspx, %0" :: "r"(v));
}

#elif defined MSR_FOO_CONTROL_BAR

__attribute__((noinline)) void msr_foo_control_bar(unsigned v)
{
  __asm__ volatile("msr foo_control_bar, %0" :: "r"(v));
}

#elif defined MSR_APSR_NZCVQ_JUNK

__attribute__((noinline)) void msr_apsr_nzcvq_junk(unsigned v)
{
  __asm__ volatile("msr apsr_nzcvq_junk, %0" :: "r"(v));
}

#endif

/* Without any of the tags above the file is inert; the sentinel belongs to the
 * cases only, so that the harness's code-size pass still compiles it. */
#if defined MRS_MSPX || defined MRS_FOO_CONTROL_BAR || defined MRS_XPSR_JUNK || \
    defined MSR_MSPX || defined MSR_FOO_CONTROL_BAR || defined MSR_APSR_NZCVQ_JUNK
int special_register_error_sentinel(void)
{
  int after = ; /* the second, independent error: a compiler that crashes or
                   stops at the first one never prints this line */
  return after;
}
#endif

int main(void) { return 0; }
