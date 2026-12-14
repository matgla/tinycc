/*
 *  ssp.c - tcc's -fstack-protector run time: the canary and its check.
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

/* The runtime of tcc's -fstack-protector[-strong|-all]: the canary every
 * protected frame copies and what its epilogue calls when the copy changed
 * (backend/arch/arm/thumb/arm-thumb-frame.c ssp_sym makes both references, so
 * no header has to declare them for the compiler's sake).
 *
 * YasOS has no entropy source for user programs yet, so the guard is mixed at
 * startup (crt1 calls __stack_chk_init before the constructors) from what
 * differs between runs: the monotonic clock and where the kernel put argv.
 * Its low byte stays 0, as glibc's does: a string overrun copying up to a
 * NUL cannot write the canary back unchanged.
 *
 * The C library's entry points are declared here rather than included, as
 * builtin.c does: libtcc1.a is compiled before there is a C library to read
 * the headers of, and these signatures are the kernel's and the ABI's, not a
 * particular library's. */

/* <stdint.h> is the C library's too: the compiler's own type */
typedef __UINTPTR_TYPE__ uintptr_t;

/* <sys/time.h>'s struct and clock id (the kernel's ABI for both). */
struct timespec {
  long tv_sec;
  long tv_nsec;
};

#define CLOCK_MONOTONIC 2

extern int clock_gettime(int clock_id, struct timespec *res);
extern long write(int fd, const void *buf, unsigned long n);
extern void abort(void) __attribute__((noreturn));

uintptr_t __stack_chk_guard = 0xff0a0d00u;

void __stack_chk_init(void *seed)
{
  struct timespec ts = {0, 0};
  uintptr_t g = __stack_chk_guard;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  g ^= (uintptr_t)ts.tv_nsec * 2654435761u;
  g ^= (uintptr_t)ts.tv_sec << 16;
  g ^= (uintptr_t)seed * 40503u;
  g &= ~(uintptr_t)0xff;
  if (!(g >> 8))
    g = 0xff0a0d00u;
  __stack_chk_guard = g;
}

/* Weak like __chk_fail: a program's or a C library's own report wins. */
__attribute__((weak, noreturn)) void __stack_chk_fail(void)
{
  static const char msg[] = "*** stack smashing detected ***: terminated\n";
  write(2, msg, sizeof msg - 1);
  abort();
}
