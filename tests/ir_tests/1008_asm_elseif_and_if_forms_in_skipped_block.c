#include <stdio.h>

/* docs/bugs/asm-elseif-and-other-if-forms-misassembled-in-skipped-block.md:
 * asm_skip_conditional counted only `.if`/`.ifdef`/`.ifndef` as nested openers,
 * so inside a skipped block a nested `.ifeq`/`.ifne`/`.ifc`/... did not raise
 * the depth and its `.endif` closed the outer block instead; `.elseif` was
 * invisible, so the `.else` branch was assembled.  Outside a skipped block the
 * directives were not recognised at all.  Every expected value is GNU as
 * behaviour, written by the host build of the same conditional assembly:
 * `.syntax unified`/`.thumb` are ARM spellings and are the only part of the
 * reproducers that is guarded.
 *
 * The cases marked "base:" are the ones the unfixed compiler gets wrong; the
 * others are the neighbouring cases the fix must keep.  Where a `.elseif`
 * branch is the one to assemble, the unfixed compiler skips it and assembles
 * the `.else` branch instead, which is why the `.ifeq`/`.ifne` cases below sit
 * in a `.elseif` branch: that is the text the unfixed compiler skips over. */

/* the report's reproducer e.c, unchanged: the `.elseif 1` branch is the one to
 * assemble, so tab_e is 2 followed by the 9 after the block.
 * base: assembles the `.else` branch and prints 3 9. */
__asm__(
#ifdef __arm__
        ".syntax unified\n"
        ".thumb\n"
#endif
        ".data\n"
        ".global tab_e\n"
        "tab_e:\n"
        ".if 0\n"
        ".long 1\n"
        ".elseif 1\n"
        ".long 2\n"
        ".else\n"
        ".long 3\n"
        ".endif\n"
        ".long 9\n"
        ".text\n");
extern int tab_e[];

/* the report's reproducer f.c, unchanged: the nested `.ifeq`/`.endif` is one
 * block inside the skipped text, so `.long 1` stays out and only 9 and 10 are
 * emitted.  base: ends the outer block at the inner `.endif` and prints 1 9. */
__asm__(
#ifdef __arm__
        ".syntax unified\n"
        ".thumb\n"
#endif
        ".data\n"
        ".global tab_f\n"
        "tab_f:\n"
        ".ifdef not_defined_anywhere\n"
        ".ifeq 0\n"
        ".endif\n"
        ".long 1\n"
        ".endif\n"
        ".long 9\n"
        ".long 10\n"
        ".text\n");
extern int tab_f[];

__asm__(
        ".data\n"
        /* a taken branch keeps its text, the `.else` branch is skipped */
        ".global g_if_taken\n"
        "g_if_taken:\n"
        ".if 1\n"
        ".long 1\n"
        ".else\n"
        ".long 2\n"
        ".endif\n"
        /* a skipped branch ends at the `.else`, whose branch is assembled */
        ".global g_if_else\n"
        "g_if_else:\n"
        ".if 0\n"
        ".long 1\n"
        ".else\n"
        ".long 2\n"
        ".endif\n"
        /* a nested `.if` inside the skipped text must not eat the `.else` */
        ".global g_nested_then_else\n"
        "g_nested_then_else:\n"
        ".if 0\n"
        ".if 1\n"
        ".long 1\n"
        ".endif\n"
        ".long 2\n"
        ".else\n"
        ".long 3\n"
        ".endif\n"
        /* skipping walks on past a `.elseif` whose condition is false */
        ".global g_chain_else\n"
        "g_chain_else:\n"
        ".if 0\n"
        ".long 1\n"
        ".elseif 0\n"
        ".long 2\n"
        ".else\n"
        ".long 3\n"
        ".endif\n"
        /* ... and on to the branch whose condition is true.
         * base: takes the `.else` branch and prints 4. */
        ".global g_chain_third\n"
        "g_chain_third:\n"
        ".if 0\n"
        ".long 1\n"
        ".elseif 0\n"
        ".long 2\n"
        ".elseif 1\n"
        ".long 3\n"
        ".else\n"
        ".long 4\n"
        ".endif\n"
        /* `.elseif` inside a nested conditional of a skipped branch is not a
         * boundary of the outer one */
        ".global g_nested_elseif\n"
        "g_nested_elseif:\n"
        ".if 0\n"
        ".if 0\n"
        ".long 1\n"
        ".elseif 1\n"
        ".long 2\n"
        ".endif\n"
        ".long 3\n"
        ".else\n"
        ".long 4\n"
        ".endif\n"
        /* the branches of one conditional are exclusive: the first is taken, so
         * the `.elseif` and `.else` branches are skipped.  base: skips the whole
         * outer block, printing nothing here. */
        ".global g_chain_exclusive\n"
        "g_chain_exclusive:\n"
        ".if 0\n"
        ".elseif 1\n"
        ".if 1\n"
        ".long 51\n"
        ".elseif 0\n"
        ".long 52\n"
        ".else\n"
        ".long 53\n"
        ".endif\n"
        ".endif\n"
        /* `.ifeq`/`.ifne` state their condition, in the branch the `.elseif`
         * selects.  base: assembles the `.else` branches below (12, 22). */
        ".global g_ifeq_taken\n"
        "g_ifeq_taken:\n"
        ".if 0\n"
        ".long 1\n"
        ".elseif 1\n"
        ".ifeq 0\n"
        ".long 11\n"
        ".else\n"
        ".long 12\n"
        ".endif\n"
        ".endif\n"
        ".global g_ifne_taken\n"
        "g_ifne_taken:\n"
        ".if 0\n"
        ".long 1\n"
        ".elseif 1\n"
        ".ifne 5\n"
        ".long 21\n"
        ".else\n"
        ".long 22\n"
        ".endif\n"
        ".endif\n"
        ".global g_ifeq_skipped\n"
        "g_ifeq_skipped:\n"
        ".if 0\n"
        ".elseif 1\n"
        ".ifeq 3\n"
        ".long 31\n"
        ".else\n"
        ".long 32\n"
        ".endif\n"
        ".endif\n"
        /* `.ifdef`/`.ifndef` on a symbol that is and is not defined */
        ".global have_sym\n"
        "have_sym:\n"
        ".long 7\n"
        ".global g_ifdef_have\n"
        "g_ifdef_have:\n"
        ".ifdef have_sym\n"
        ".long 1\n"
        ".else\n"
        ".long 2\n"
        ".endif\n"
        ".global g_ifndef_missing\n"
        "g_ifndef_missing:\n"
        ".ifndef not_defined_anywhere\n"
        ".long 1\n"
        ".else\n"
        ".long 2\n"
        ".endif\n"
        /* every `.ifXX` form raises the depth of a skipped block: the nested
         * `.endif` closes the nested block, not the outer one.  base: emits the
         * `.long 2` that is still inside the outer block (2 3). */
        ".global g_skip_ifne\n"
        "g_skip_ifne:\n"
        ".ifdef not_defined_anywhere\n"
        ".ifne 1\n"
        ".long 1\n"
        ".endif\n"
        ".long 2\n"
        ".endif\n"
        ".long 3\n"
        ".global g_skip_ifc\n"
        "g_skip_ifc:\n"
        ".if 0\n"
        ".ifc \"foo\",foo\n"
        ".long 1\n"
        ".endif\n"
        ".long 2\n"
        ".endif\n"
        ".long 3\n"
        /* a nested conditional's `.elsec` is not a boundary of the outer one */
        ".global g_skip_elsec\n"
        "g_skip_elsec:\n"
        ".if 0\n"
        ".if 0\n"
        ".long 1\n"
        ".elsec\n"
        ".long 2\n"
        ".endif\n"
        ".long 3\n"
        ".else\n"
        ".long 4\n"
        ".endif\n"
        ".text\n");
extern int g_if_taken, g_if_else, g_nested_then_else, g_chain_else, g_chain_third, g_nested_elseif;
extern int g_chain_exclusive, g_ifeq_taken, g_ifne_taken, g_ifeq_skipped;
extern int g_ifdef_have, g_ifndef_missing, g_skip_ifne, g_skip_ifc, g_skip_elsec;

int main(void)
{
  printf("%d %d\n", tab_e[0], tab_e[1]);
  printf("%d %d\n", tab_f[0], tab_f[1]);
  printf("%d\n", g_if_taken);
  printf("%d\n", g_if_else);
  printf("%d\n", g_nested_then_else);
  printf("%d\n", g_chain_else);
  printf("%d\n", g_chain_third);
  printf("%d\n", g_nested_elseif);
  printf("%d\n", g_chain_exclusive);
  printf("%d %d %d\n", g_ifeq_taken, g_ifne_taken, g_ifeq_skipped);
  printf("%d %d\n", g_ifdef_have, g_ifndef_missing);
  printf("%d %d\n", g_skip_ifne, g_skip_ifc);
  printf("%d\n", g_skip_elsec);
  return 0;
}
