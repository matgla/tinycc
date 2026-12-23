/* A size or count an int cannot hold is refused, not cut to its low bits. */
__asm__(".data\n.fill 0x100000000, 1, 0\n.text\n");
__asm__(".data\n.skip 0x100000001\n.text\n");
__asm__(".data\n.p2align 0x100000001\n.text\n");
