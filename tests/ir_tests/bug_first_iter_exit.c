/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* first_iter_exit proved a branch from values that calls, narrow stores and a
 * second setjmp return change, or deleted flags that are still read. */
#include <setjmp.h>
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define main main_0
#define s s_0
#define NI __attribute__((noinline))
#ifdef __TINYC__
NI int f(int n){ int v = 0; void s(void){ v = n; } s(); int c=0; while (v > 0) { c++; v--; } return c; }
#else
static NI void s(int *v, int n){ *v = n; }
NI int f(int n){ int v = 0; s(&v, n); int c=0; while (v > 0) { c++; v--; } return c; }
#endif
int main(void){ printf("%d\n", f(4)); return 0; }
#undef f
#undef main
#undef s

#define f f_1
#define g g_1
#define main main_1
__attribute__((noinline)) void f(float x) {
  int k, t = 0, c = 0;
  int *p = &k;
  *p = 0;
  while (t = (k == 0), x > 1.0f) { c++; x -= 1.0f; }
  printf("%d %d\n", t, c);
}
__attribute__((noinline)) void g(double x) {
  int k, t = 0, c = 0;
  int *p = &k;
  *p = 3;
  while (t = (k != 3), x > 1.0) { c++; x -= 1.0; }
  printf("%d %d\n", t, c);
}
int main(void) { f(4.5f); g(3.5); return 0; }
#undef f
#undef g
#undef main

#define f f_2
#define main main_2
#define NI __attribute__((noinline))
NI int f(int n){ int v = 0x100; unsigned char *p = (unsigned char*)&v; *p = 0; int c=0; while (v != 0) { c++; v >>= 1; if (c > n) break; } return c; }
int main(void){ printf("%d\n", f(100)); return 0; }
#undef f
#undef main

#define buf buf_3
#define f f_3
#define main main_3
static jmp_buf buf;
__attribute__((noinline)) void f(int k) {
  volatile int n = 0;
  setjmp(buf);
  while (n == 1) { printf("body\n"); n = 2; }
  if (n == 0) { n = k; longjmp(buf, 1); }
  printf("n=%d\n", (int)n);
}
int main(void) { f(1); return 0; }
#undef buf
#undef f
#undef main

#define f f_4
#define gp gp_4
#define main main_4
#define setg setg_4
int *gp;
__attribute__((noinline)) void setg(void) { *gp = 7; }
__attribute__((noinline)) int f(int x) {
  int v = 0, c = 0, s = 0;
  s += x * 1 + (x ^ 8);
  s += x * 2 + (x ^ 15);
  s += x * 3 + (x ^ 22);
  s += x * 4 + (x ^ 29);
  s += x * 5 + (x ^ 36);
  s += x * 6 + (x ^ 43);
  s += x * 7 + (x ^ 50);
  s += x * 8 + (x ^ 57);
  s += x * 9 + (x ^ 64);
  s += x * 10 + (x ^ 71);
  s += x * 11 + (x ^ 78);
  s += x * 12 + (x ^ 85);
  s += x * 13 + (x ^ 92);
  s += x * 14 + (x ^ 99);
  s += x * 15 + (x ^ 106);
  s += x * 16 + (x ^ 113);
  s += x * 17 + (x ^ 120);
  s += x * 18 + (x ^ 127);
  s += x * 19 + (x ^ 134);
  s += x * 20 + (x ^ 141);
  s += x * 21 + (x ^ 148);
  s += x * 22 + (x ^ 155);
  s += x * 23 + (x ^ 162);
  s += x * 24 + (x ^ 169);
  s += x * 25 + (x ^ 176);
  s += x * 26 + (x ^ 183);
  s += x * 27 + (x ^ 190);
  s += x * 28 + (x ^ 197);
  s += x * 29 + (x ^ 204);
  s += x * 30 + (x ^ 211);
  s += x * 31 + (x ^ 218);
  s += x * 32 + (x ^ 225);
  s += x * 33 + (x ^ 232);
  s += x * 34 + (x ^ 239);
  s += x * 35 + (x ^ 246);
  s += x * 36 + (x ^ 253);
  s += x * 37 + (x ^ 260);
  s += x * 38 + (x ^ 267);
  s += x * 39 + (x ^ 274);
  s += x * 40 + (x ^ 281);
  s += x * 41 + (x ^ 288);
  s += x * 42 + (x ^ 295);
  s += x * 43 + (x ^ 302);
  s += x * 44 + (x ^ 309);
  s += x * 45 + (x ^ 316);
  s += x * 46 + (x ^ 323);
  s += x * 47 + (x ^ 330);
  s += x * 48 + (x ^ 337);
  s += x * 49 + (x ^ 344);
  s += x * 50 + (x ^ 351);
  s += x * 51 + (x ^ 358);
  s += x * 52 + (x ^ 365);
  s += x * 53 + (x ^ 372);
  s += x * 54 + (x ^ 379);
  s += x * 55 + (x ^ 386);
  s += x * 56 + (x ^ 393);
  s += x * 57 + (x ^ 400);
  s += x * 58 + (x ^ 407);
  s += x * 59 + (x ^ 414);
  s += x * 60 + (x ^ 421);
  s += x * 61 + (x ^ 428);
  s += x * 62 + (x ^ 435);
  s += x * 63 + (x ^ 442);
  s += x * 64 + (x ^ 449);
  s += x * 65 + (x ^ 456);
  s += x * 66 + (x ^ 463);
  s += x * 67 + (x ^ 470);
  s += x * 68 + (x ^ 477);
  s += x * 69 + (x ^ 484);
  s += x * 70 + (x ^ 491);
  s += x * 71 + (x ^ 498);
  s += x * 72 + (x ^ 505);
  s += x * 73 + (x ^ 512);
  s += x * 74 + (x ^ 519);
  s += x * 75 + (x ^ 526);
  s += x * 76 + (x ^ 533);
  s += x * 77 + (x ^ 540);
  s += x * 78 + (x ^ 547);
  s += x * 79 + (x ^ 554);
  s += x * 80 + (x ^ 561);
  s += x * 81 + (x ^ 568);
  s += x * 82 + (x ^ 575);
  s += x * 83 + (x ^ 582);
  s += x * 84 + (x ^ 589);
  s += x * 85 + (x ^ 596);
  s += x * 86 + (x ^ 603);
  s += x * 87 + (x ^ 610);
  s += x * 88 + (x ^ 617);
  s += x * 89 + (x ^ 624);
  s += x * 90 + (x ^ 631);
  s += x * 91 + (x ^ 638);
  s += x * 92 + (x ^ 645);
  s += x * 93 + (x ^ 652);
  s += x * 94 + (x ^ 659);
  s += x * 95 + (x ^ 666);
  s += x * 96 + (x ^ 673);
  s += x * 97 + (x ^ 680);
  s += x * 98 + (x ^ 687);
  s += x * 99 + (x ^ 694);
  s += x * 100 + (x ^ 701);
  s += x * 101 + (x ^ 708);
  s += x * 102 + (x ^ 715);
  s += x * 103 + (x ^ 722);
  s += x * 104 + (x ^ 729);
  s += x * 105 + (x ^ 736);
  s += x * 106 + (x ^ 743);
  s += x * 107 + (x ^ 750);
  s += x * 108 + (x ^ 757);
  s += x * 109 + (x ^ 764);
  s += x * 110 + (x ^ 771);
  s += x * 111 + (x ^ 778);
  s += x * 112 + (x ^ 785);
  s += x * 113 + (x ^ 792);
  s += x * 114 + (x ^ 799);
  s += x * 115 + (x ^ 806);
  s += x * 116 + (x ^ 813);
  s += x * 117 + (x ^ 820);
  s += x * 118 + (x ^ 827);
  s += x * 119 + (x ^ 834);
  s += x * 120 + (x ^ 841);
  s += x * 121 + (x ^ 848);
  s += x * 122 + (x ^ 855);
  s += x * 123 + (x ^ 862);
  s += x * 124 + (x ^ 869);
  s += x * 125 + (x ^ 876);
  s += x * 126 + (x ^ 883);
  s += x * 127 + (x ^ 890);
  s += x * 128 + (x ^ 897);
  s += x * 129 + (x ^ 904);
  s += x * 130 + (x ^ 911);
  s += x * 131 + (x ^ 918);
  s += x * 132 + (x ^ 925);
  s += x * 133 + (x ^ 932);
  s += x * 134 + (x ^ 939);
  s += x * 135 + (x ^ 946);
  s += x * 136 + (x ^ 953);
  s += x * 137 + (x ^ 960);
  s += x * 138 + (x ^ 967);
  s += x * 139 + (x ^ 974);
  s += x * 140 + (x ^ 981);
  s += x * 141 + (x ^ 988);
  s += x * 142 + (x ^ 995);
  s += x * 143 + (x ^ 1002);
  s += x * 144 + (x ^ 1009);
  s += x * 145 + (x ^ 1016);
  s += x * 146 + (x ^ 1023);
  s += x * 147 + (x ^ 1030);
  s += x * 148 + (x ^ 1037);
  s += x * 149 + (x ^ 1044);
  s += x * 150 + (x ^ 1051);
  s += x * 151 + (x ^ 1058);
  s += x * 152 + (x ^ 1065);
  s += x * 153 + (x ^ 1072);
  s += x * 154 + (x ^ 1079);
  s += x * 155 + (x ^ 1086);
  s += x * 156 + (x ^ 1093);
  s += x * 157 + (x ^ 1100);
  s += x * 158 + (x ^ 1107);
  s += x * 159 + (x ^ 1114);
  s += x * 160 + (x ^ 1121);
  s += x * 161 + (x ^ 1128);
  s += x * 162 + (x ^ 1135);
  s += x * 163 + (x ^ 1142);
  s += x * 164 + (x ^ 1149);
  s += x * 165 + (x ^ 1156);
  s += x * 166 + (x ^ 1163);
  s += x * 167 + (x ^ 1170);
  s += x * 168 + (x ^ 1177);
  s += x * 169 + (x ^ 1184);
  s += x * 170 + (x ^ 1191);
  s += x * 171 + (x ^ 1198);
  s += x * 172 + (x ^ 1205);
  s += x * 173 + (x ^ 1212);
  s += x * 174 + (x ^ 1219);
  s += x * 175 + (x ^ 1226);
  s += x * 176 + (x ^ 1233);
  s += x * 177 + (x ^ 1240);
  s += x * 178 + (x ^ 1247);
  s += x * 179 + (x ^ 1254);
  s += x * 180 + (x ^ 1261);
  s += x * 181 + (x ^ 1268);
  s += x * 182 + (x ^ 1275);
  s += x * 183 + (x ^ 1282);
  s += x * 184 + (x ^ 1289);
  s += x * 185 + (x ^ 1296);
  s += x * 186 + (x ^ 1303);
  s += x * 187 + (x ^ 1310);
  s += x * 188 + (x ^ 1317);
  s += x * 189 + (x ^ 1324);
  s += x * 190 + (x ^ 1331);
  s += x * 191 + (x ^ 1338);
  s += x * 192 + (x ^ 1345);
  s += x * 193 + (x ^ 1352);
  s += x * 194 + (x ^ 1359);
  s += x * 195 + (x ^ 1366);
  s += x * 196 + (x ^ 1373);
  s += x * 197 + (x ^ 1380);
  s += x * 198 + (x ^ 1387);
  s += x * 199 + (x ^ 1394);
  s += x * 200 + (x ^ 1401);
  s += x * 201 + (x ^ 1408);
  s += x * 202 + (x ^ 1415);
  s += x * 203 + (x ^ 1422);
  s += x * 204 + (x ^ 1429);
  s += x * 205 + (x ^ 1436);
  s += x * 206 + (x ^ 1443);
  s += x * 207 + (x ^ 1450);
  s += x * 208 + (x ^ 1457);
  s += x * 209 + (x ^ 1464);
  s += x * 210 + (x ^ 1471);
  s += x * 211 + (x ^ 1478);
  s += x * 212 + (x ^ 1485);
  s += x * 213 + (x ^ 1492);
  s += x * 214 + (x ^ 1499);
  s += x * 215 + (x ^ 1506);
  s += x * 216 + (x ^ 1513);
  s += x * 217 + (x ^ 1520);
  s += x * 218 + (x ^ 1527);
  s += x * 219 + (x ^ 1534);
  s += x * 220 + (x ^ 1541);
  s += x * 221 + (x ^ 1548);
  s += x * 222 + (x ^ 1555);
  s += x * 223 + (x ^ 1562);
  s += x * 224 + (x ^ 1569);
  s += x * 225 + (x ^ 1576);
  s += x * 226 + (x ^ 1583);
  s += x * 227 + (x ^ 1590);
  s += x * 228 + (x ^ 1597);
  s += x * 229 + (x ^ 1604);
  s += x * 230 + (x ^ 1611);
  s += x * 231 + (x ^ 1618);
  s += x * 232 + (x ^ 1625);
  s += x * 233 + (x ^ 1632);
  s += x * 234 + (x ^ 1639);
  s += x * 235 + (x ^ 1646);
  s += x * 236 + (x ^ 1653);
  s += x * 237 + (x ^ 1660);
  s += x * 238 + (x ^ 1667);
  s += x * 239 + (x ^ 1674);
  s += x * 240 + (x ^ 1681);
  s += x * 241 + (x ^ 1688);
  s += x * 242 + (x ^ 1695);
  s += x * 243 + (x ^ 1702);
  s += x * 244 + (x ^ 1709);
  s += x * 245 + (x ^ 1716);
  s += x * 246 + (x ^ 1723);
  s += x * 247 + (x ^ 1730);
  s += x * 248 + (x ^ 1737);
  s += x * 249 + (x ^ 1744);
  s += x * 250 + (x ^ 1751);
  s += x * 251 + (x ^ 1758);
  s += x * 252 + (x ^ 1765);
  s += x * 253 + (x ^ 1772);
  s += x * 254 + (x ^ 1779);
  s += x * 255 + (x ^ 1786);
  s += x * 256 + (x ^ 1793);
  s += x * 257 + (x ^ 1800);
  s += x * 258 + (x ^ 1807);
  s += x * 259 + (x ^ 1814);
  s += x * 260 + (x ^ 1821);
  s += x * 261 + (x ^ 1828);
  s += x * 262 + (x ^ 1835);
  s += x * 263 + (x ^ 1842);
  s += x * 264 + (x ^ 1849);
  s += x * 265 + (x ^ 1856);
  s += x * 266 + (x ^ 1863);
  s += x * 267 + (x ^ 1870);
  s += x * 268 + (x ^ 1877);
  s += x * 269 + (x ^ 1884);
  s += x * 270 + (x ^ 1891);
  s += x * 271 + (x ^ 1898);
  s += x * 272 + (x ^ 1905);
  s += x * 273 + (x ^ 1912);
  s += x * 274 + (x ^ 1919);
  s += x * 275 + (x ^ 1926);
  s += x * 276 + (x ^ 1933);
  s += x * 277 + (x ^ 1940);
  s += x * 278 + (x ^ 1947);
  s += x * 279 + (x ^ 1954);
  s += x * 280 + (x ^ 1961);
  s += x * 281 + (x ^ 1968);
  s += x * 282 + (x ^ 1975);
  s += x * 283 + (x ^ 1982);
  s += x * 284 + (x ^ 1989);
  s += x * 285 + (x ^ 1996);
  s += x * 286 + (x ^ 2003);
  s += x * 287 + (x ^ 2010);
  s += x * 288 + (x ^ 2017);
  s += x * 289 + (x ^ 2024);
  s += x * 290 + (x ^ 2031);
  s += x * 291 + (x ^ 2038);
  s += x * 292 + (x ^ 2045);
  s += x * 293 + (x ^ 2052);
  s += x * 294 + (x ^ 2059);
  s += x * 295 + (x ^ 2066);
  s += x * 296 + (x ^ 2073);
  s += x * 297 + (x ^ 2080);
  s += x * 298 + (x ^ 2087);
  s += x * 299 + (x ^ 2094);
  s += x * 300 + (x ^ 2101);
  gp = &v;
  setg();
  while (v > 0) { c++; v--; }
  return c + (s & 0);
}
int main(void) { printf("%d\n", f(3)); return 0; }
#undef f
#undef gp
#undef main
#undef setg

int main(void) {
  main_0();
  main_1();
  main_2();
  main_3();
  main_4();
  return 0;
}
