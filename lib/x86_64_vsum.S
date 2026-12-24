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

/* x86_64: SSE2 sums for the reduction loops tcc's sum idiom recognizes
 * (source/opt/flat/loop/sum_idiom.c):
 *
 *     for (; i < bound; i++) acc += base[i];   ->   acc += __tcc_sum_T(base, i, bound);
 *
 * int __tcc_sum_T(const void *base, int i, int bound): the elements
 * base[i] .. base[bound - 1], each extended to int, added with int's
 * wrap-around (the order does not matter); 0 when i >= bound.
 *     u8 / s8     unsigned / signed char   (psadbw; signed via a 0x80 bias)
 *     u16 / s16   unsigned / signed short  (punpck / pmaddwd by ones)
 *     i32         int, unsigned            (paddd)
 * Arguments: rdi base, esi i, edx bound.  Unaligned loads throughout. */

        .text

/* rdi = &base[i] (element size SZ), rdx = bound - i; returns 0 when empty */
#define ENTER(SZ)               \
        xorl    %eax, %eax;     \
        cmpl    %edx, %esi;     \
        jge     9f;             \
        movslq  %esi, %rsi;     \
        movslq  %edx, %rdx;     \
        subq    %rsi, %rdx;     \
        leaq    (%rdi,%rsi,SZ), %rdi

/* eax += the four dwords of xmm0 */
#define HSUM_D                          \
        pshufd  $0x4e, %xmm0, %xmm1;    \
        paddd   %xmm1, %xmm0;           \
        pshufd  $0xb1, %xmm0, %xmm1;    \
        paddd   %xmm1, %xmm0;           \
        movd    %xmm0, %ecx;            \
        addl    %ecx, %eax

        .globl  __tcc_sum_u8
        .type   __tcc_sum_u8, @function
__tcc_sum_u8:
        ENTER(1)
        pxor    %xmm2, %xmm2
        pxor    %xmm0, %xmm0
        pxor    %xmm1, %xmm1
        cmpq    $32, %rdx
        jl      2f
1:      movdqu  (%rdi), %xmm3
        movdqu  16(%rdi), %xmm4
        psadbw  %xmm2, %xmm3
        psadbw  %xmm2, %xmm4
        paddq   %xmm3, %xmm0
        paddq   %xmm4, %xmm1
        addq    $32, %rdi
        subq    $32, %rdx
        cmpq    $32, %rdx
        jge     1b
2:      paddq   %xmm1, %xmm0
        cmpq    $16, %rdx
        jl      3f
        movdqu  (%rdi), %xmm3
        psadbw  %xmm2, %xmm3
        paddq   %xmm3, %xmm0
        addq    $16, %rdi
        subq    $16, %rdx
3:      pshufd  $0x4e, %xmm0, %xmm1
        paddq   %xmm1, %xmm0
        movq    %xmm0, %rax
        testq   %rdx, %rdx
        jle     9f
4:      movzbl  (%rdi), %ecx
        addl    %ecx, %eax
        incq    %rdi
        decq    %rdx
        jnz     4b
9:      ret
        .size   __tcc_sum_u8, .-__tcc_sum_u8

/* signed bytes: sum(x) = sum(x ^ 0x80) - 128 * count, the biased bytes
   summed unsigned by psadbw */
        .globl  __tcc_sum_s8
        .type   __tcc_sum_s8, @function
__tcc_sum_s8:
        ENTER(1)
        movq    %rdx, %r8               /* the count, for the bias */
        movl    $0x80808080, %ecx
        movd    %ecx, %xmm5
        pshufd  $0, %xmm5, %xmm5
        pxor    %xmm2, %xmm2
        pxor    %xmm0, %xmm0
        cmpq    $16, %rdx
        jl      3f
1:      movdqu  (%rdi), %xmm3
        pxor    %xmm5, %xmm3
        psadbw  %xmm2, %xmm3
        paddq   %xmm3, %xmm0
        addq    $16, %rdi
        subq    $16, %rdx
        cmpq    $16, %rdx
        jge     1b
3:      pshufd  $0x4e, %xmm0, %xmm1
        paddq   %xmm1, %xmm0
        movq    %xmm0, %rax
        subq    %rdx, %r8               /* bytes summed with the bias */
        shlq    $7, %r8
        subq    %r8, %rax
        testq   %rdx, %rdx
        jle     9f
4:      movsbl  (%rdi), %ecx
        addl    %ecx, %eax
        incq    %rdi
        decq    %rdx
        jnz     4b
9:      ret
        .size   __tcc_sum_s8, .-__tcc_sum_s8

        .globl  __tcc_sum_u16
        .type   __tcc_sum_u16, @function
__tcc_sum_u16:
        ENTER(2)
        pxor    %xmm2, %xmm2
        pxor    %xmm0, %xmm0
        cmpq    $8, %rdx
        jl      3f
1:      movdqu  (%rdi), %xmm3
        movdqa  %xmm3, %xmm4
        punpcklwd %xmm2, %xmm3
        punpckhwd %xmm2, %xmm4
        paddd   %xmm3, %xmm0
        paddd   %xmm4, %xmm0
        addq    $16, %rdi
        subq    $8, %rdx
        cmpq    $8, %rdx
        jge     1b
3:      HSUM_D
        testq   %rdx, %rdx
        jle     9f
4:      movzwl  (%rdi), %ecx
        addl    %ecx, %eax
        addq    $2, %rdi
        decq    %rdx
        jnz     4b
9:      ret
        .size   __tcc_sum_u16, .-__tcc_sum_u16

        .globl  __tcc_sum_s16
        .type   __tcc_sum_s16, @function
__tcc_sum_s16:
        ENTER(2)
        movl    $0x00010001, %ecx       /* pmaddwd by ones: pairs summed */
        movd    %ecx, %xmm5
        pshufd  $0, %xmm5, %xmm5
        pxor    %xmm0, %xmm0
        cmpq    $8, %rdx
        jl      3f
1:      movdqu  (%rdi), %xmm3
        pmaddwd %xmm5, %xmm3
        paddd   %xmm3, %xmm0
        addq    $16, %rdi
        subq    $8, %rdx
        cmpq    $8, %rdx
        jge     1b
3:      HSUM_D
        testq   %rdx, %rdx
        jle     9f
4:      movswl  (%rdi), %ecx
        addl    %ecx, %eax
        addq    $2, %rdi
        decq    %rdx
        jnz     4b
9:      ret
        .size   __tcc_sum_s16, .-__tcc_sum_s16

        .globl  __tcc_sum_i32
        .type   __tcc_sum_i32, @function
__tcc_sum_i32:
        ENTER(4)
        pxor    %xmm0, %xmm0
        pxor    %xmm2, %xmm2
        cmpq    $8, %rdx
        jl      2f
1:      movdqu  (%rdi), %xmm3
        movdqu  16(%rdi), %xmm4
        paddd   %xmm3, %xmm0
        paddd   %xmm4, %xmm2
        addq    $32, %rdi
        subq    $8, %rdx
        cmpq    $8, %rdx
        jge     1b
2:      paddd   %xmm2, %xmm0
        cmpq    $4, %rdx
        jl      3f
        movdqu  (%rdi), %xmm3
        paddd   %xmm3, %xmm0
        addq    $16, %rdi
        subq    $4, %rdx
3:      HSUM_D
        testq   %rdx, %rdx
        jle     9f
4:      addl    (%rdi), %eax
        addq    $4, %rdi
        decq    %rdx
        jnz     4b
9:      ret
        .size   __tcc_sum_i32, .-__tcc_sum_i32

/* unsigned long __tcc_strlen(const char *s): SSE2, aligned 16-byte blocks
 * (a block never crosses a page, so nothing past the string's page is
 * read); the bytes before s in its first block are shifted out of the mask.
 * The string builtins redirect strlen here (frontend/gen/builtin/string.c),
 * which also keeps a program's own strlen out of it. */
        .globl  __tcc_strlen
        .type   __tcc_strlen, @function
__tcc_strlen:
        movq    %rdi, %rax
        andq    $-16, %rax
        movl    %edi, %ecx
        andl    $15, %ecx
        pxor    %xmm0, %xmm0
        movdqa  (%rax), %xmm1
        pcmpeqb %xmm0, %xmm1
        pmovmskb %xmm1, %edx
        shrl    %cl, %edx
        testl   %edx, %edx
        jnz     2f
1:      addq    $16, %rax
        movdqa  (%rax), %xmm1
        pcmpeqb %xmm0, %xmm1
        pmovmskb %xmm1, %edx
        testl   %edx, %edx
        jz      1b
        bsfl    %edx, %edx
        addq    %rdx, %rax
        subq    %rdi, %rax
        ret
2:      bsfl    %edx, %eax
        ret
        .size   __tcc_strlen, .-__tcc_strlen

/* The memory helpers the string builtins bind memmove & co. to
 * (frontend/gen/builtin/string.c), which keeps a program's own memmove out
 * of them: SSE2, 16 bytes at a time, in the direction the overlap allows
 * (a chunk is loaded before any byte of it can be overwritten).  tcc itself
 * shifts its instruction arrays up with memmove all the time -- the byte loop
 * in builtin.c was 9% of a self-compile's instructions. */

/* void *__tcc_memmove(void *dst, const void *src, unsigned long n) */
        .globl  __tcc_memmove
        .type   __tcc_memmove, @function
__tcc_memmove:
        movq    %rdi, %rax
        movq    %rdi, %r8
        subq    %rsi, %r8               /* dst - src */
        cmpq    %rdx, %r8
        jb      2f                      /* dst inside (src, src + n): down */
        xorl    %ecx, %ecx
        cmpq    $16, %rdx
        jb      1f
0:      movdqu  (%rsi,%rcx), %xmm0
        movdqu  %xmm0, (%rdi,%rcx)
        addq    $16, %rcx
        leaq    16(%rcx), %r9
        cmpq    %rdx, %r9
        jbe     0b
1:      cmpq    %rdx, %rcx
        jae     9f
        movzbl  (%rsi,%rcx), %r9d
        movb    %r9b, (%rdi,%rcx)
        incq    %rcx
        jmp     1b
2:      movq    %rdx, %rcx              /* from the end */
3:      cmpq    $16, %rcx
        jb      4f
        subq    $16, %rcx
        movdqu  (%rsi,%rcx), %xmm0
        movdqu  %xmm0, (%rdi,%rcx)
        jmp     3b
4:      testq   %rcx, %rcx
        jz      9f
        decq    %rcx
        movzbl  (%rsi,%rcx), %r9d
        movb    %r9b, (%rdi,%rcx)
        jmp     4b
9:      ret
        .size   __tcc_memmove, .-__tcc_memmove

/* void __tcc_bcopy(const void *src, void *dst, unsigned long n) */
        .globl  __tcc_bcopy
        .type   __tcc_bcopy, @function
__tcc_bcopy:
        xchgq   %rdi, %rsi
        jmp     __tcc_memmove
        .size   __tcc_bcopy, .-__tcc_bcopy

/* void *__tcc_mempcpy(void *dst, const void *src, unsigned long n): dst + n */
        .globl  __tcc_mempcpy
        .type   __tcc_mempcpy, @function
__tcc_mempcpy:
        pushq   %rdi
        pushq   %rdx
        call    __tcc_memmove
        popq    %rdx
        popq    %rax
        addq    %rdx, %rax
        ret
        .size   __tcc_mempcpy, .-__tcc_mempcpy

/* int __tcc_memcmp(const void *a, const void *b, unsigned long n): the first
 * differing bytes' difference, as unsigned chars */
        .globl  __tcc_memcmp
        .type   __tcc_memcmp, @function
__tcc_memcmp:
        xorl    %ecx, %ecx
0:      leaq    16(%rcx), %r9
        cmpq    %rdx, %r9
        ja      2f
        movdqu  (%rdi,%rcx), %xmm0
        movdqu  (%rsi,%rcx), %xmm1
        pcmpeqb %xmm1, %xmm0
        pmovmskb %xmm0, %r8d
        cmpl    $0xffff, %r8d
        jne     1f
        movq    %r9, %rcx
        jmp     0b
1:      notl    %r8d
        bsfl    %r8d, %r8d
        addq    %r8, %rcx
        jmp     3f
2:      cmpq    %rdx, %rcx
        jae     4f
        movzbl  (%rdi,%rcx), %eax
        cmpb    (%rsi,%rcx), %al
        jne     3f
        incq    %rcx
        jmp     2b
3:      movzbl  (%rdi,%rcx), %eax
        movzbl  (%rsi,%rcx), %r8d
        subl    %r8d, %eax
        ret
4:      xorl    %eax, %eax
        ret
        .size   __tcc_memcmp, .-__tcc_memcmp
