/* A function after an odd number of data bytes in .text starts on a halfword,
 * as every Thumb instruction does. */
static const unsigned char pad[1] __attribute__((section(".text"))) = { 0 };
static const unsigned char live[4] __attribute__((section(".text"))) = { 'a', 'b', 'c', 'd' };

int rd(int i) { return live[i] + pad[0]; }
int main(void) { return rd(0); }
