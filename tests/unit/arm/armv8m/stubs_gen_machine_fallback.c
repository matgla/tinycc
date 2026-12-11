/*
 *  stubs_gen_machine_fallback.c - arm-thumb-gen.c fallbacks for the main UT
 *  binary only
 *
 *  tcc_gen_machine_number_of_registers()/tcc_get_abi_softcall_name() are
 *  real, non-static functions defined in arm-thumb-gen.c. The main
 *  run_unit_tests binary doesn't link arm-thumb-gen.c (see
 *  UT_COVERAGE_ONLY_SRCS in the Makefile), so it needs fakes here. The
 *  backend/ binary (build_backend/run_unit_tests_backend) links the REAL
 *  arm-thumb-gen.c instead -- this file must NOT be part of that binary's
 *  sources, or both would define these two symbols (multiple definition).
 */

#include <stddef.h>

/* From arm-thumb-gen.c — allocator init/shutdown. */
int tcc_gen_machine_number_of_registers(void)
{
  return 16;
}

/* From arm-thumb-gen.c — soft-float helper names; unit tests don't lower calls. */
struct SValue;

const char *tcc_get_abi_softcall_name(struct SValue *src1, struct SValue *src2,
                                       struct SValue *dest, int op)
{
  (void)src1; (void)src2; (void)dest; (void)op;
  return NULL;
}

/* From arm-thumb-gen.c — DWARF frame base of a frame-pointer function. */
int tcc_gen_machine_frame_top_offset(void)
{
  return 0;
}

/* From arm-thumb-emit.c — AAPCS-VFP HFA classification; the optimizer asks it
 * before turning a by-value struct argument into words (struct_arg_split.c).
 * The unit tests build no hard-float call, so nothing is an HFA. */
struct CType;

int gfunc_hfa(struct CType *type, int *base_size)
{
  (void)type;
  *base_size = 4;
  return 0;
}

/* From arm-thumb-call.c — paired/chunked copy of an interleaved one-base word
 * run.  0 = no plan, so codegen keeps its word-at-a-time copy. */
int tcc_gen_machine_interleaved_word_copy(int base, int src_off, int dst_off, int nwords,
                                          unsigned word_regs, int start_idx, int end_idx)
{
  (void)base; (void)src_off; (void)dst_off; (void)nwords;
  (void)word_regs; (void)start_idx; (void)end_idx;
  return 0;
}

/* From arm-thumb-emit.c — does the immediate fit the instruction?  0 = no, so
 * cmp_imm_swap.c leaves every comparison as it is. */
int tcc_gen_machine_alu_takes_imm(int op, int value)
{
  (void)op; (void)value;
  return 0;
}
