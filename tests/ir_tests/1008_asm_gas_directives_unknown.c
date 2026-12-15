/* docs/bugs/asm-common-gas-directives-unknown.md: `.zero`, `.2byte`, `.4byte`,
 * `.comm`, `.local`, `.equ` and the other common GNU directives had no token,
 * so they were read as instructions or labels and refused ("known instruction
 * expected"), and `gcc -S` output could not be assembled.
 *
 * Case 1 is the report's reproducer, unchanged.  The rest are the directives
 * the report lists, each read back from C, plus the spellings that already
 * worked (`.skip`, `.short`, `.long`, `.set`) so a fix that drops one of them
 * shows too. */
#include <stdio.h>

#ifdef __arm__

/* case 1: the report's reproducer (out/m.c), unchanged */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab\n"
        "tab: .zero 4\n"
        ".text\n");
extern unsigned char tab[];

/* case 2: `.zero` in a data section, and the `.skip`/.space spellings it is
 * an alias of: `.skip 4, 0xaa` fills with 0xaa, `.space 3` zeroes. */
__asm__(".data\n"
        ".global z4, s4, s3\n"
        "z4: .zero 4\n"
        "s4: .skip 4, 0xaa\n"
        "s3: .space 3\n"
        ".text\n");
extern unsigned char z4[], s4[], s3[];

/* case 3: the digit-spelled sizes.  `.2byte` is `.short`, `.4byte` is `.long`. */
__asm__(".data\n"
        ".global d2, d4\n"
        "d2: .2byte 0x1234, 0xffff\n"
        "d4: .4byte 0x89abcdef, 1\n"
        /* the short forms the aliases must keep working */
        ".global d_sh, d_ln\n"
        "d_sh: .short 0x1234\n"
        "d_ln: .long 0x89abcdef\n"
        ".text\n");
extern unsigned char d2[], d4[], d_sh[], d_ln[];

/* case 4: `.equ` is `.set`. */
__asm__(".equ K_eq, 12\n"
        ".set S_eq, 30\n"
        ".data\n"
        ".global d_eq\n"
        "d_eq: .4byte K_eq + S_eq\n"
        ".text\n");
extern unsigned int d_eq[];

/* case 5: `.comm` (the report's out/v_comm.c) and `.lcomm`: space in .bss. */
__asm__(".comm buf_v, 16, 4\n"
        ".lcomm lbuf_v, 8, 4\n");
extern int buf_v[4], lbuf_v[2];

/* case 6: `.local` before its label (the report's out/v_local.c). */
__asm__(".data\n"
        ".local loc_v\n"
        "loc_v: .4byte 0x5a\n"
        ".text\n");
extern unsigned int loc_v;

/* case 7: `.even` pads to an even address with a zero byte; the byte before
 * the symbol is that padding.  A fresh section starts at 0, `.balign 4` keeps
 * the section 4-aligned so the parity below means something. */
__asm__(".pushsection .bug_even_data,\"aw\"\n"
        ".balign 4\n"
        ".global d_even\n"
        ".byte 0x11\n"
        ".even\n"
        "d_even: .byte 0x22\n"
        ".popsection\n");
extern unsigned char d_even[];

/* case 8: `.float` / `.single` write IEEE-754 single-precision values. */
__asm__(".data\n"
        ".global d_flt, d_sgl\n"
        "d_flt: .float 1.5, -2.0\n"
        "d_sgl: .single 0.5\n"
        ".text\n");
extern unsigned char d_flt[], d_sgl[];

/* case 9: `.sleb128` writes the signed LEB128 encoding of each value. */
__asm__(".data\n"
        ".global d_sleb\n"
        "d_sleb: .sleb128 -128, 63, 150, -300\n"
        ".text\n");
extern unsigned char d_sleb[];

/* case 10: `.octa` writes 16 bytes, sign-extended. */
__asm__(".data\n"
        ".global d_octa, d_octm\n"
        "d_octa: .octa 0x1122334455667788\n"
        "d_octm: .octa -1\n"
        ".text\n");
extern unsigned char d_octa[], d_octm[];

/* case 11: `.inst` picks the 16- or 32-byte encoding from the value, `.inst.n`
 * and `.inst.w` force it.  The 0x77 byte right after each shows the size the
 * directive actually wrote. */
__asm__(".data\n"
        ".global d_i16, d_i32, d_in, d_iw\n"
        "d_i16: .inst 0xbf00\n"
        "  .byte 0x77\n"
        "d_i32: .inst 0x8000bf00\n"
        "  .byte 0x77\n"
        "d_in: .inst.n 0x1234\n"
        "  .byte 0x77\n"
        "d_iw: .inst.w 0x1234\n"
        "  .byte 0x77\n"
        ".text\n");
extern unsigned char d_i16[], d_i32[], d_in[], d_iw[];

/* case 12: `.thumb_set` is `.set` for a Thumb function symbol: the alias is
 * callable and keeps the Thumb bit. */
__asm__(".text\n"
        ".global tf_real\n"
        ".thumb_func\n"
        "tf_real:\n"
        " mov r0, #21\n"
        " bx lr\n"
        ".thumb_set tf_alias, tf_real\n");
int tf_real(void);
int tf_alias(void);

/* case 13: `.irp` assembles its body once per value, with `\idx` replaced. */
__asm__(".data\n"
        ".global d_irp\n"
        "d_irp:\n"
        ".irp idx, 1, 2, 3\n"
        " .byte \\idx * 10\n"
        ".endr\n"
        ".text\n");
extern unsigned char d_irp[];

/* case 14: the ARM attributes and unwind directives, and the literal-pool
 * pseudo-ops: recognised, and each one's arguments are skipped. */
__asm__(".eabi_attribute 27, 1\n"
        ".eabi_attribute 28, 1\n"
        ".text\n"
        ".fnstart\n"
        ".save {r4, lr}\n"
        ".setfp r4, sp, #0\n"
        ".cantunwind\n"
        ".fnend\n"
        ".ltorg\n"
        ".pool\n");

#else /* host: what the directives must produce */

unsigned char tab[4];
unsigned char z4[4], s4[4] = {0xaa, 0xaa, 0xaa, 0xaa}, s3[3];
unsigned char d2[4] = {0x34, 0x12, 0xff, 0xff};
unsigned char d4[8] = {0xef, 0xcd, 0xab, 0x89, 1, 0, 0, 0};
unsigned char d_sh[2] = {0x34, 0x12}, d_ln[4] = {0xef, 0xcd, 0xab, 0x89};
unsigned int d_eq[1] = {42};
int buf_v[4], lbuf_v[2];
unsigned int loc_v = 0x5a;
/* `.byte 0x11`, `.even` (one zero pad byte), then d_even at an even address */
static _Alignas(4) unsigned char even_buf[3] = {0x11, 0x00, 0x22};
#define d_even (even_buf + 2)
static const union {
  float f[3];
  unsigned char b[12];
} fl = {{1.5f, -2.0f, 0.5f}};
#define d_flt (fl.b)
#define d_sgl (fl.b + 8)
unsigned char d_sleb[7] = {0x80, 0x7f, 0x3f, 0x96, 0x01, 0xd4, 0x7d};
unsigned char d_octa[16] = {0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
unsigned char d_octm[16] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                            0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
unsigned char d_i16[3] = {0x00, 0xbf, 0x77};
unsigned char d_i32[5] = {0x00, 0xbf, 0x00, 0x80, 0x77};
unsigned char d_in[3] = {0x34, 0x12, 0x77};
unsigned char d_iw[5] = {0x34, 0x12, 0x00, 0x00, 0x77};
int tf_real(void) { return 21; }
int tf_alias(void) { return 21; }
unsigned char d_irp[3] = {10, 20, 30};

#endif

static void hex(const unsigned char *p, int n)
{
  int i;
  for (i = 0; i < n; i++)
    printf(i ? " %d" : "%d", (int)p[i]);
  printf("\n");
}

int main(void)
{
  /* case 1: the report's reproducer */
  printf("%d\n", tab[3]);

  /* case 2 */
  hex(z4, 4);
  hex(s4, 4);
  hex(s3, 3);

  /* case 3 */
  hex(d2, 4);
  hex(d4, 8);
  hex(d_sh, 2);
  hex(d_ln, 4);

  /* case 4 */
  printf("%u\n", d_eq[0]);

  /* case 5 */
  printf("%d %d\n", buf_v[0], buf_v[3]);
  printf("%d %d\n", lbuf_v[0], lbuf_v[1]);

  /* case 6 */
  printf("%u\n", loc_v);

  /* case 7: the padding byte before d_even is zero and d_even is even */
  printf("%d %d %d\n", (int)d_even[-1], (int)d_even[0], (int)((size_t)d_even & 1));

  /* case 8 */
  hex(d_flt, 8);
  hex(d_sgl, 4);

  /* case 9 */
  hex(d_sleb, 7);

  /* case 10 */
  hex(d_octa, 16);
  hex(d_octm, 16);

  /* case 11 */
  hex(d_i16, 3);
  hex(d_i32, 5);
  hex(d_in, 3);
  hex(d_iw, 5);

  /* case 12 */
  printf("%d %d\n", tf_real(), tf_alias());

  /* case 13 */
  hex(d_irp, 3);

  return 0;
}
