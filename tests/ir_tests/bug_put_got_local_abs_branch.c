/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `put_got_entry` emits `R_RELATIVE` into `.got` for `STB_LOCAL` `R_JMP_SLOT`, failing `fill_local_got_entries` */
// expect: 42
#include <stdio.h>

__asm__(
    ".text\n"
    ".balign 2\n"
    ".globl helper\n"
    ".thumb_func\n"
    "helper:\n"
    "  mov r0, #0\n"
    "  cmp r0, #1\n"
    "  bne 1f\n"
    "  bl local_abs\n"
    "1:\n"
    "  mov r0, #42\n"
    "  bx lr\n"
    ".type local_abs, %function\n"
    ".set local_abs, 0x10001001\n"
);

extern int helper(void);

int main(void) {
    printf("%d\n", helper());
    return 0;
}
