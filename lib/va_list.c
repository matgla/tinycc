/* va_list.c - tinycc support for va_list on X86_64 */

#if defined __x86_64__

/* Avoid include files, they may not be available when cross compiling */
extern void abort(void);

/* This should be in sync with our include/stdarg.h */
enum __va_arg_type
{
  __va_gen_reg,
  __va_float_reg,
  __va_stack,
  __va_struct_reg /* | sse_mask << 2: a struct of <= 16 bytes SysV passes in registers */
};

/* GCC compatible definition of va_list. */
/*predefined by TCC (tcc_predefs.h):
typedef struct {
    unsigned int gp_offset;
    unsigned int fp_offset;
    union {
        unsigned int overflow_offset;
        char *overflow_arg_area;
    };
    char *reg_save_area;
} __builtin_va_list[1];
*/

extern void *memcpy(void *dest, const void *src, unsigned long n);

/* A struct whose eightbytes came in registers (all of them, or none: then it
 * is in the overflow area).  Its INTEGER eightbytes are adjacent in the GPR
 * part of the save area, its SSE ones 16 bytes apart in the xmm part: when
 * they are not adjacent, they are gathered into the first consumed xmm slot
 * (16 bytes, consumed now), which is returned. */
static void *va_struct(__builtin_va_list ap, int sse, int size)
{
  const int n = (size + 7) / 8;
  int ngp = 0, nsse = 0;
  for (int e = 0; e < n; e++)
    (sse >> e) & 1 ? nsse++ : ngp++;
  if (ap->gp_offset + 8 * ngp > 48 || ap->fp_offset + 16 * nsse > 176)
    return 0;
  char *gp = ap->reg_save_area + ap->gp_offset, *fp = ap->reg_save_area + ap->fp_offset;
  ap->gp_offset += 8 * ngp;
  ap->fp_offset += 16 * nsse;
  if (!nsse)
    return gp;
  if (n == 1)
    return fp;
  /* fp is a 16-byte slot: eightbyte 0 at +0, eightbyte 1 at +8 */
  char e0[8], e1[8];
  memcpy(e0, sse & 1 ? fp : gp, 8);
  memcpy(e1, sse & 2 ? fp + (sse & 1 ? 16 : 0) : gp + (sse & 1 ? 0 : 8), 8);
  memcpy(fp, e0, 8);
  memcpy(fp + 8, e1, 8);
  return fp;
}

void *__va_arg(__builtin_va_list ap, int arg_type, int size, int align)
{
  if ((arg_type & 3) == __va_struct_reg)
  {
    void *p = va_struct(ap, arg_type >> 2, size);
    if (p)
      return p;
    arg_type = __va_stack;
  }
  size = (size + 7) & ~7;
  align = (align + 7) & ~7;
  switch ((enum __va_arg_type)arg_type)
  {
  case __va_gen_reg:
    if (ap->gp_offset + size <= 48)
    {
      ap->gp_offset += size;
      return ap->reg_save_area + ap->gp_offset - size;
    }
    goto use_overflow_area;

  case __va_float_reg:
    if (ap->fp_offset < 128 + 48)
    {
      ap->fp_offset += 16;
      if (size == 8)
        return ap->reg_save_area + ap->fp_offset - 16;
      if (ap->fp_offset < 128 + 48)
      {
        memcpy(ap->reg_save_area + ap->fp_offset - 8, ap->reg_save_area + ap->fp_offset, 8);
        ap->fp_offset += 16;
        return ap->reg_save_area + ap->fp_offset - 32;
      }
    }
    goto use_overflow_area;

  case __va_stack:
  use_overflow_area:
    ap->overflow_arg_area += size;
    ap->overflow_arg_area = (char *)((long long)(ap->overflow_arg_area + align - 1) & -align);
    return ap->overflow_arg_area - size;

  default: /* should never happen */
    abort();
    return 0;
  }
}
#endif

#if defined __arm__
/* ARM EABI va_list: pointer-based (GCC-compatible ABI).
 *
 * va_list is typedef char *__builtin_va_list — a simple pointer that
 * advances through a contiguous area of register-saved + stack arguments.
 *
 * The prologue pushes r0-r3 so they are contiguous with caller stack args.
 *
 * There are no runtime helpers left: va_start and va_arg are both compiler
 * intrinsics (TOK_builtin_va_start / TOK_builtin_va_arg).
 *
 *   va_start  materializes the address of the first anonymous argument
 *             directly — the backend knows the prologue's push set and the
 *             named-argument byte counts exactly.  __tcc_va_start used to
 *             rediscover it at runtime from three metadata words the prologue
 *             stored at FP-20/-24/-28; those stores are gone, so reviving that
 *             helper would read garbage.
 *   va_arg    emits the pointer bump inline: align up to max(align,4), take the
 *             pointer, advance by (size+3)&~3.  `ap` is invariantly word
 *             aligned, so the align step only survives for 8-byte types.
 *             Inlining it keeps `ap` in a register (its address is no longer
 *             taken) and replaces a 4-instruction call sequence per va_arg.
 */
#endif
