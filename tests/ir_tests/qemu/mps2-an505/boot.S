.syntax unified
.thumb

.text
.align 2
.thumb_func
.section .isr_vector
.global __isr_vector
__isr_vector:
    .long __StackTop            /* 0: Initial Stack Pointer */
    .long Reset_Handler         /* 1: Reset Handler */
    .long NMI_Handler           /* 2: NMI Handler */
    .long HardFault_Handler     /* 3: Hard Fault Handler */
    .long MemManage_Handler     /* 4: MPU Fault Handler */
    .long BusFault_Handler      /* 5: Bus Fault Handler */
    .long UsageFault_Handler    /* 6: Usage Fault Handler */
    .long SecureFault_Handler   /* 7: Secure Fault Handler (ARMv8-M) */
    .long 0                     /* 8: Reserved */
    .long 0                     /* 9: Reserved */
    .long 0                     /* 10: Reserved */
    .long SVC_Handler           /* 11: SVCall Handler */
    .long DebugMon_Handler      /* 12: Debug Monitor Handler */
    .long 0                     /* 13: Reserved */
    .long PendSV_Handler        /* 14: PendSV Handler */
    .long SysTick_Handler       /* 15: SysTick Handler */

    /* External Interrupts - MPS2 AN505 specific */
    .long NONSEC_WATCHDOG_Handler   /* 0: Non-Secure Watchdog */
    .long S32K_TIMER_Handler        /* 1: S32K Timer */
    .long TIMER0_Handler            /* 2: Timer 0 */
    .long TIMER1_Handler            /* 3: Timer 1 */
    .long DUALTIMER_Handler         /* 4: Dual Timer */
    .long MHU0_Handler              /* 5: MHU 0 */
    .long MHU1_Handler              /* 6: MHU 1 */
    .long CRYPTOCELL_Handler        /* 7: CryptoCell */
    .long MPC_Handler               /* 8: MPC Combined */
    .long PPC_Handler               /* 9: PPC Combined */
    .long MSC_Handler               /* 10: MSC Combined */
    .long BRIDGE_ERROR_Handler      /* 11: Bridge Error */
    .long INVALID_INSTR_CACHE_Handler /* 12: Invalid Instruction Cache */
    .long 0                         /* 13: Reserved */
    .long SYS_PPU_Handler           /* 14: SYS PPU */
    .long CPU0_PPU_Handler          /* 15: CPU0 PPU */
    .long CPU1_PPU_Handler          /* 16: CPU1 PPU */
    .long CPU0_DBG_PPU_Handler      /* 17: CPU0 Debug PPU */
    .long CPU1_DBG_PPU_Handler      /* 18: CPU1 Debug PPU */
    .long CRYPT_PPU_Handler         /* 19: Crypt PPU */
    .long 0                         /* 20: Reserved */
    .long RAM0_PPU_Handler          /* 21: RAM0 PPU */
    .long RAM1_PPU_Handler          /* 22: RAM1 PPU */
    .long RAM2_PPU_Handler          /* 23: RAM2 PPU */
    .long RAM3_PPU_Handler          /* 24: RAM3 PPU */
    .long DEBUG_PPU_Handler         /* 25: Debug PPU */
    .long 0                         /* 26: Reserved */
    .long CPU0_CTI_Handler          /* 27: CPU0 CTI */
    .long CPU1_CTI_Handler          /* 28: CPU1 CTI */
    .long 0                         /* 29: Reserved */
    .long 0                         /* 30: Reserved */
    .long 0                         /* 31: Reserved */
    /* GPIO Interrupts */
    .long GPIO0_0_Handler           /* 32: GPIO0 Pin 0 */
    .long GPIO0_1_Handler           /* 33: GPIO0 Pin 1 */
    .long GPIO0_2_Handler           /* 34: GPIO0 Pin 2 */
    .long GPIO0_3_Handler           /* 35: GPIO0 Pin 3 */
    .long GPIO0_4_Handler           /* 36: GPIO0 Pin 4 */
    .long GPIO0_5_Handler           /* 37: GPIO0 Pin 5 */
    .long GPIO0_6_Handler           /* 38: GPIO0 Pin 6 */
    .long GPIO0_7_Handler           /* 39: GPIO0 Pin 7 */
    .long GPIO0_8_Handler           /* 40: GPIO0 Pin 8 */
    .long GPIO0_9_Handler           /* 41: GPIO0 Pin 9 */
    .long GPIO0_10_Handler          /* 42: GPIO0 Pin 10 */
    .long GPIO0_11_Handler          /* 43: GPIO0 Pin 11 */
    .long GPIO0_12_Handler          /* 44: GPIO0 Pin 12 */
    .long GPIO0_13_Handler          /* 45: GPIO0 Pin 13 */
    .long GPIO0_14_Handler          /* 46: GPIO0 Pin 14 */
    .long GPIO0_15_Handler          /* 47: GPIO0 Pin 15 */
    .long GPIO1_0_Handler           /* 48: GPIO1 Pin 0 */
    .long GPIO1_1_Handler           /* 49: GPIO1 Pin 1 */
    .long GPIO1_2_Handler           /* 50: GPIO1 Pin 2 */
    .long GPIO1_3_Handler           /* 51: GPIO1 Pin 3 */
    .long GPIO1_4_Handler           /* 52: GPIO1 Pin 4 */
    .long GPIO1_5_Handler           /* 53: GPIO1 Pin 5 */
    .long GPIO1_6_Handler           /* 54: GPIO1 Pin 6 */
    .long GPIO1_7_Handler           /* 55: GPIO1 Pin 7 */
    .long GPIO1_8_Handler           /* 56: GPIO1 Pin 8 */
    .long GPIO1_9_Handler           /* 57: GPIO1 Pin 9 */
    .long GPIO1_10_Handler          /* 58: GPIO1 Pin 10 */
    .long GPIO1_11_Handler          /* 59: GPIO1 Pin 11 */
    .long GPIO1_12_Handler          /* 60: GPIO1 Pin 12 */
    .long GPIO1_13_Handler          /* 61: GPIO1 Pin 13 */
    .long GPIO1_14_Handler          /* 62: GPIO1 Pin 14 */
    .long GPIO1_15_Handler          /* 63: GPIO1 Pin 15 */
    /* UART Interrupts */
    .long UART0_RX_Handler          /* 64: UART0 RX */
    .long UART0_TX_Handler          /* 65: UART0 TX */
    .long UART0_Combined_Handler    /* 66: UART0 Combined */
    .long UART1_RX_Handler          /* 67: UART1 RX */
    .long UART1_TX_Handler          /* 68: UART1 TX */
    .long UART1_Combined_Handler    /* 69: UART1 Combined */
    /* Not vectors (no device raises IRQ 70/71 here): a marker and _exit, for
       tests/ir_tests/qemu_persistent.py, which stops a reused QEMU there --
       the images carry no symbol table.  The two words fill the padding
       before the 16-byte aligned .text, so no address moves. */
    .long 0x58454354                /* "TCEX" */
    .long _exit

.text
.thumb

/* Reset Handler */
.global Reset_Handler
.type Reset_Handler, %function
.thumb_func
Reset_Handler:
    /* Enable FPU: set CP10 and CP11 to full access in CPACR */
    movw r0, #0xED88            /* CPACR address low */
    movt r0, #0xE000            /* CPACR address high */
    ldr r1, [r0]
    orr r1, r1, #(0xF << 20)    /* Set CP10 and CP11 to full access */
    str r1, [r0]
    dsb                         /* Data Synchronization Barrier */
    isb                         /* Instruction Synchronization Barrier */

    /* Initialize memory before calling into C. */
    /* Up to .bss, not __data_end__: the linker puts initialized orphan sections
       (section(".foo"), .got, .tm_clone_table) after .data in the same RAM/FLASH
       load segment, so the image of [__data_start__, __bss_start__) sits at
       __data_load__ too.  2026-12-10: copying only .data left them zero. */
    ldr r0, =__data_load__
    ldr r1, =__data_start__
    ldr r2, =__bss_start__
1:
    cmp r1, r2
    bhs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b

2:
    ldr r0, =__bss_start__
    ldr r1, =__bss_end__
    movs r2, #0
3:
    cmp r0, r1
    bhs 4f
    str r2, [r0], #4
    b 3b

4:
    /* Jump to _mainCRTStartup (from rdimon-crt0.o) which properly sets up
       argc/argv via semihosting before calling main. */
    bl _mainCRTStartup

    /* If _mainCRTStartup returns (via exit), loop forever. */
.Lloop_forever:
    b .Lloop_forever
.size Reset_Handler, . - Reset_Handler

.type HardFault_Handler, %function
.thumb_func
HardFault_Handler:
    /* Determine active stack pointer (MSP vs PSP) and grab stacked PC. */
    tst lr, #4
    ite eq
    mrseq r0, msp
    mrsne r0, psp

    /* r4 = stacked PC */
    ldr r4, [r0, #24]

    /* Print "HardFault: PC=0x" */
    adr r1, hf_pc_prefix
    movs r0, #4          /* SYS_WRITE0 */
    bkpt 0xAB

    /* Print r4 as 8 hex digits. */
    mov r5, r4
    movs r6, #8
1:
    lsrs r7, r5, #28     /* top nibble */
    cmp r7, #9
    ble 2f
    adds r7, r7, #('A' - 10)
    b 3f
2:
    adds r7, r7, #'0'
3:
    sub sp, sp, #4
    strb r7, [sp]
    mov r1, sp
    movs r0, #3          /* SYS_WRITEC */
    bkpt 0xAB
    add sp, sp, #4
    lsls r5, r5, #4
    subs r6, r6, #1
    bne 1b

    /* Print newline */
    adr r1, hf_nl
    movs r0, #4
    bkpt 0xAB

    /* Dump a few fault status registers as raw hex. */
    adr r1, hf_cfsr_prefix
    movs r0, #4
    bkpt 0xAB
    movw r2, #0xED28      /* CFSR */
    movt r2, #0xE000
    ldr r4, [r2]
    bl hf_print_u32

    adr r1, hf_hfsr_prefix
    movs r0, #4
    bkpt 0xAB
    movw r2, #0xED2C      /* HFSR */
    movt r2, #0xE000
    ldr r4, [r2]
    bl hf_print_u32

    adr r1, hf_bfar_prefix
    movs r0, #4
    bkpt 0xAB
    movw r2, #0xED38      /* BFAR */
    movt r2, #0xE000
    ldr r4, [r2]
    bl hf_print_u32

    adr r1, hf_mmfar_prefix
    movs r0, #4
    bkpt 0xAB
    movw r2, #0xED34      /* MMFAR */
    movt r2, #0xE000
    ldr r4, [r2]
    bl hf_print_u32

    /* Exit QEMU via semihosting so tests fail fast. */
    movs r0, #0x18        /* SYS_EXIT */
    movs r1, #0
    bkpt 0xAB
    b .

/* Prints r4 as 0xXXXXXXXX\n via semihosting. Clobbers r0-r7. */
.thumb_func
hf_print_u32:
    /* Print "0x" */
    adr r1, hf_0x
    movs r0, #4
    bkpt 0xAB
    mov r5, r4
    movs r6, #8
4:
    lsrs r7, r5, #28
    cmp r7, #9
    ble 5f
    adds r7, r7, #('A' - 10)
    b 6f
5:
    adds r7, r7, #'0'
6:
    sub sp, sp, #4
    strb r7, [sp]
    mov r1, sp
    movs r0, #3
    bkpt 0xAB
    add sp, sp, #4
    lsls r5, r5, #4
    subs r6, r6, #1
    bne 4b
    adr r1, hf_nl
    movs r0, #4
    bkpt 0xAB
    bx lr

.align 2
hf_pc_prefix:     .asciz "HardFault: PC=0x"
hf_cfsr_prefix:   .asciz "CFSR="
hf_hfsr_prefix:   .asciz "HFSR="
hf_bfar_prefix:   .asciz "BFAR="
hf_mmfar_prefix:  .asciz "MMFAR="
hf_0x:            .asciz "0x"
hf_nl:            .asciz "\n"

/* Re-align after variable-length strings so following Thumb code is aligned. */
.balign 2

/* Default handler for all other interrupts */
.macro def_irq_handler handler_name
.thumb_func
\handler_name:
    b \handler_name
.endm

/* Core Exception Handlers */
def_irq_handler NMI_Handler
def_irq_handler MemManage_Handler
def_irq_handler BusFault_Handler
def_irq_handler UsageFault_Handler
def_irq_handler SecureFault_Handler
def_irq_handler SVC_Handler
def_irq_handler DebugMon_Handler
def_irq_handler PendSV_Handler
def_irq_handler SysTick_Handler

/* External Interrupt Handlers */
def_irq_handler NONSEC_WATCHDOG_Handler
def_irq_handler S32K_TIMER_Handler
def_irq_handler TIMER0_Handler
def_irq_handler TIMER1_Handler
def_irq_handler DUALTIMER_Handler
def_irq_handler MHU0_Handler
def_irq_handler MHU1_Handler
def_irq_handler CRYPTOCELL_Handler
def_irq_handler MPC_Handler
def_irq_handler PPC_Handler
def_irq_handler MSC_Handler
def_irq_handler BRIDGE_ERROR_Handler
def_irq_handler INVALID_INSTR_CACHE_Handler
def_irq_handler SYS_PPU_Handler
def_irq_handler CPU0_PPU_Handler
def_irq_handler CPU1_PPU_Handler
def_irq_handler CPU0_DBG_PPU_Handler
def_irq_handler CPU1_DBG_PPU_Handler
def_irq_handler CRYPT_PPU_Handler
def_irq_handler RAM0_PPU_Handler
def_irq_handler RAM1_PPU_Handler
def_irq_handler RAM2_PPU_Handler
def_irq_handler RAM3_PPU_Handler
def_irq_handler DEBUG_PPU_Handler
def_irq_handler CPU0_CTI_Handler
def_irq_handler CPU1_CTI_Handler

/* GPIO Interrupt Handlers */
def_irq_handler GPIO0_0_Handler
def_irq_handler GPIO0_1_Handler
def_irq_handler GPIO0_2_Handler
def_irq_handler GPIO0_3_Handler
def_irq_handler GPIO0_4_Handler
def_irq_handler GPIO0_5_Handler
def_irq_handler GPIO0_6_Handler
def_irq_handler GPIO0_7_Handler
def_irq_handler GPIO0_8_Handler
def_irq_handler GPIO0_9_Handler
def_irq_handler GPIO0_10_Handler
def_irq_handler GPIO0_11_Handler
def_irq_handler GPIO0_12_Handler
def_irq_handler GPIO0_13_Handler
def_irq_handler GPIO0_14_Handler
def_irq_handler GPIO0_15_Handler
def_irq_handler GPIO1_0_Handler
def_irq_handler GPIO1_1_Handler
def_irq_handler GPIO1_2_Handler
def_irq_handler GPIO1_3_Handler
def_irq_handler GPIO1_4_Handler
def_irq_handler GPIO1_5_Handler
def_irq_handler GPIO1_6_Handler
def_irq_handler GPIO1_7_Handler
def_irq_handler GPIO1_8_Handler
def_irq_handler GPIO1_9_Handler
def_irq_handler GPIO1_10_Handler
def_irq_handler GPIO1_11_Handler
def_irq_handler GPIO1_12_Handler
def_irq_handler GPIO1_13_Handler
def_irq_handler GPIO1_14_Handler
def_irq_handler GPIO1_15_Handler

/* UART Interrupt Handlers */
def_irq_handler UART0_RX_Handler
def_irq_handler UART0_TX_Handler
def_irq_handler UART0_Combined_Handler
def_irq_handler UART1_RX_Handler
def_irq_handler UART1_TX_Handler
def_irq_handler UART1_Combined_Handler

/* newlib is built with --enable-lite-exit: its crt0 refers to these two only
   weakly, and a weak reference extracts no archive member.  Destructors run
   from exit() once they are linked, so name them here; the section itself is
   dropped by --gc-sections. */
.section .rodata.newlib_exit_refs,"a",%progbits
    .long atexit
    .long __libc_fini_array
