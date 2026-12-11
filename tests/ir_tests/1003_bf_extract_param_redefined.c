/* docs/bugs/bf-extract-param-base-redefined.md: ssa:branch's
 * ssa_cmp_values_bitfield called two compared values equal when both are
 * extracts of the same base vreg, but a PARAM (or unpromoted local) vreg is
 * one vreg redefined in place, so an extract before and one after such a
 * redefinition read different values. */
#include <stdio.h>

/* The report's reproducer, unchanged. */
int __attribute__((noinline)) bf_var(unsigned x, unsigned y) {
  unsigned a = (x >> 8) & 15u;
  x = y - x;
  unsigned b = (x >> 8) & 15u;
  return a == b;
}
int __attribute__((noinline)) bf_var_ne(unsigned x, unsigned y) {
  unsigned a = x & 15u;
  x = y - x;
  unsigned b = x & 15u;
  return a != b;
}

/* Same fault, other shapes: the decided CMP feeds two SETIFs
 * (p = (a == b); q = (a != b);). */
int __attribute__((noinline)) two_setif_consumers(unsigned x, unsigned y) {
  unsigned a = (x >> 8) & 15u;
  x = y - x;
  unsigned b = (x >> 8) & 15u;
  int p = (a == b);
  int q = (a != b);
  return p + 10 * q;
}

/* Same fault via a SELECT consumer: (a == b) ? 3 : 4, then another consumer. */
int __attribute__((noinline)) select_then_consumer(unsigned x, unsigned y) {
  unsigned a = (x >> 8) & 15u;
  x = y - x;
  unsigned b = (x >> 8) & 15u;
  int s = (a == b) ? 3 : 4;
  int t = (a == b) ? 10 : 20;
  return s + t;
}

/* Neighbouring cases the fix must keep: the reflexive-extract fold is still
 * valid when nothing redefines the base between the two extracts. */

/* No redefinition at all: both extracts read the one parameter value. */
int __attribute__((noinline)) no_redef_between(unsigned x) {
  unsigned a = (x >> 8) & 15u;
  unsigned b = (x >> 8) & 15u;
  return a == b;
}

/* The redefinition happens after both extracts. */
int __attribute__((noinline)) redef_after_extracts(unsigned x, unsigned y) {
  unsigned a = (x >> 8) & 15u;
  unsigned b = (x >> 8) & 15u;
  x = y - x;
  return (a == b) + (x != 0u);
}

/* The base is a single-definition SSA TEMP (the redefinition hits the
 * parameter, not the base the extracts read). */
int __attribute__((noinline)) temp_base_extract(unsigned x, unsigned y) {
  unsigned t = x >> 8;
  x = y - x;
  unsigned a = (t >> 4) & 15u;
  unsigned b = (t >> 4) & 15u;
  return a == b;
}

int main(void) {
  printf("%d\n", bf_var(0x300u, 5u));
  printf("%d\n", bf_var_ne(3u, 5u));
  printf("%d\n", two_setif_consumers(0x300u, 5u));
  printf("%d\n", select_then_consumer(0x300u, 5u));
  printf("%d\n", no_redef_between(0x300u));
  printf("%d\n", redef_after_extracts(0x300u, 5u));
  printf("%d\n", temp_base_extract(0x300u, 5u));
  return 0;
}