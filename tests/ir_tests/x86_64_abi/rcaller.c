#include "ret.h"
#include <stdio.h>
int main(void) {
  { S_c1 v = r_c1(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("c1 %u\n", h); }
  { S_sc v = r_sc(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("sc %u\n", h); }
  { S_i1 v = r_i1(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("i1 %u\n", h); }
  { S_i2 v = r_i2(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("i2 %u\n", h); }
  { S_i3 v = r_i3(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("i3 %u\n", h); }
  { S_l2 v = r_l2(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("l2 %u\n", h); }
  { S_d1 v = r_d1(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("d1 %u\n", h); }
  { S_f2 v = r_f2(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("f2 %u\n", h); }
  { S_f3 v = r_f3(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("f3 %u\n", h); }
  { S_d2 v = r_d2(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("d2 %u\n", h); }
  { S_dl v = r_dl(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("dl %u\n", h); }
  { S_ld v = r_ld(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("ld %u\n", h); }
  { S_fi v = r_fi(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("fi %u\n", h); }
  { S_a3 v = r_a3(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("a3 %u\n", h); }
  { S_a7 v = r_a7(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("a7 %u\n", h); }
  { S_a13 v = r_a13(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("a13 %u\n", h); }
  { S_if_ v = r_if_(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("if_ %u\n", h); }
  { S_nest v = r_nest(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("nest %u\n", h); }
  { S_big v = r_big(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("big %u\n", h); }
  { S_pk v = r_pk(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("pk %u\n", h); }
  { S_fd v = r_fd(3); unsigned char *p = (unsigned char *)&v; unsigned h = 0; for (unsigned i = 0; i < sizeof v; i++) h = h * 131 + p[i]; printf("fd %u\n", h); }
  return 0; }
