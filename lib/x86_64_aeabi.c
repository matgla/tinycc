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

/* The ARM run-time ABI's floating-point helpers, for x86_64.
 *
 * Generic code (frontend/gen/builtin/fp.c: __builtin_isunordered and
 * friends) and ARM-minded programs call these by name; on x86_64 each is
 * the SSE operation itself (docs/plans/x86_64_target.md). */

int __aeabi_dcmpun(double a, double b) { return a != a || b != b; }
int __aeabi_fcmpun(float a, float b) { return a != a || b != b; }
int __aeabi_dcmpeq(double a, double b) { return a == b; }
int __aeabi_fcmpeq(float a, float b) { return a == b; }
int __aeabi_dcmplt(double a, double b) { return a < b; }
int __aeabi_fcmplt(float a, float b) { return a < b; }
int __aeabi_dcmple(double a, double b) { return a <= b; }
int __aeabi_fcmple(float a, float b) { return a <= b; }
int __aeabi_dcmpgt(double a, double b) { return a > b; }
int __aeabi_fcmpgt(float a, float b) { return a > b; }
int __aeabi_dcmpge(double a, double b) { return a >= b; }
int __aeabi_fcmpge(float a, float b) { return a >= b; }

double __aeabi_dadd(double a, double b) { return a + b; }
double __aeabi_dsub(double a, double b) { return a - b; }
double __aeabi_drsub(double a, double b) { return b - a; }
double __aeabi_dmul(double a, double b) { return a * b; }
double __aeabi_ddiv(double a, double b) { return a / b; }
double __aeabi_dneg(double a) { return -a; }
float __aeabi_fadd(float a, float b) { return a + b; }
float __aeabi_fsub(float a, float b) { return a - b; }
float __aeabi_frsub(float a, float b) { return b - a; }
float __aeabi_fmul(float a, float b) { return a * b; }
float __aeabi_fdiv(float a, float b) { return a / b; }
float __aeabi_fneg(float a) { return -a; }

double __aeabi_f2d(float a) { return a; }
float __aeabi_d2f(double a) { return (float)a; }
int __aeabi_d2iz(double a) { return (int)a; }
int __aeabi_f2iz(float a) { return (int)a; }
double __aeabi_i2d(int a) { return a; }
float __aeabi_i2f(int a) { return (float)a; }
long long __aeabi_d2lz(double a) { return (long long)a; }
long long __aeabi_f2lz(float a) { return (long long)a; }
double __aeabi_l2d(long long a) { return (double)a; }
float __aeabi_l2f(long long a) { return (float)a; }

unsigned __aeabi_d2uiz(double a) { return (unsigned)a; }
unsigned __aeabi_f2uiz(float a) { return (unsigned)a; }
double __aeabi_ui2d(unsigned a) { return a; }
float __aeabi_ui2f(unsigned a) { return (float)a; }
double __aeabi_ul2d(unsigned long long a) { return (double)a; }
float __aeabi_ul2f(unsigned long long a) { return (float)a; }
unsigned long long __aeabi_d2ulz(double a) { return (unsigned long long)a; }
unsigned long long __aeabi_f2ulz(float a) { return (unsigned long long)a; }

/* The memory helpers (n bytes; the 4/8 forms promise aligned pointers). */
void *memmove(void *, const void *, unsigned long);
void *memcpy(void *, const void *, unsigned long);
void *memset(void *, int, unsigned long);
void __aeabi_memmove(void *d, const void *s, unsigned long n) { memmove(d, s, n); }
void __aeabi_memmove4(void *d, const void *s, unsigned long n) { memmove(d, s, n); }
void __aeabi_memmove8(void *d, const void *s, unsigned long n) { memmove(d, s, n); }
void __aeabi_memcpy(void *d, const void *s, unsigned long n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, unsigned long n) { memcpy(d, s, n); }
void __aeabi_memcpy8(void *d, const void *s, unsigned long n) { memcpy(d, s, n); }
void __aeabi_memset(void *d, unsigned long n, int c) { memset(d, c, n); }
void __aeabi_memset4(void *d, unsigned long n, int c) { memset(d, c, n); }
void __aeabi_memset8(void *d, unsigned long n, int c) { memset(d, c, n); }
void __aeabi_memclr(void *d, unsigned long n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, unsigned long n) { memset(d, 0, n); }
void __aeabi_memclr8(void *d, unsigned long n) { memset(d, 0, n); }
