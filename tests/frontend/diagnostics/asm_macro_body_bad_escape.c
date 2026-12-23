/* A .macro body's bad escape is said where the body is written, whether or not
 * the macro is ever used. */
__asm__(".data\n"
        ".macro never_used v\n"
        ".asciz \"q\\xz\"\n"
        ".endm\n"
        ".text\n");
