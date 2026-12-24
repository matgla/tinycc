.syntax unified
.thumb

.global _start
_start:

.global test_symbolic_imm
test_symbolic_imm:
    add r0, r1, #FWD_K
    sub r0, r1, #FWD_SUB
    and r2, r3, #FWD_AND
    cmp r0, #FWD_CMP
    mov r4, #FWD_MOV
    add r0, pc, #FWD_PC
    ldr r0, [r1, #FWD_LDR]
    str r0, [r1, #FWD_STR]
    ldrb r2, [r3, #FWD_BYTE]
    strb r2, [r3, #FWD_BYTE]
    ldr r0, [r1], #FWD_POST
    ldrd r2, r3, [r1, #FWD_LDRD]
    ldrex r0, [r1, #FWD_LDREX]
    svc #FWD_SVC
    bx lr

.set FWD_K, 5
.set FWD_SUB, 4
.set FWD_AND, 0xff
.set FWD_CMP, 20
.set FWD_MOV, 7
.set FWD_PC, 4
.set FWD_LDR, 8
.set FWD_STR, 12
.set FWD_BYTE, 3
.set FWD_POST, 4
.set FWD_LDRD, 16
.set FWD_LDREX, 8
.set FWD_SVC, 3
