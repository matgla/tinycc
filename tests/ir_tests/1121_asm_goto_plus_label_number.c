/* docs/bugs/asm-goto-label-number-ignores-plus-operand-hidden-input.md:
 * GCC numbers asm-goto labels after the explicit operands and the hidden
 * inputs of every '+' output.  Keep the report's reproducer, an explicit
 * input, two read-write outputs, and a named-label neighbour. */
#include <stdio.h>

#if defined(__arm__)
#define REPORT_ASM                                                              \
  __asm__ goto("adds %0, %0, #1\n\tcmp %0, #10\n\tbgt %l2"                  \
               : "+r"(x) : : "cc" : first, second)
#define INPUT_ASM                                                               \
  __asm__ goto("adds %0, %0, %1\n\tcmp %0, #10\n\tbgt %l3"                  \
               : "+r"(x) : "r"(y) : "cc" : first, second)
#define TWO_ASM                                                                 \
  __asm__ goto("adds %0, %0, #1\n\tadds %1, %1, #2\n\tb %l4"                 \
               : "+r"(x), "+r"(y) : : : first, second, third)
#define NAMED_ASM                                                               \
  __asm__ goto("adds %0, %0, #1\n\tcmp %0, #10\n\tbgt %l[big]"               \
               : "+r"(x) : : "cc" : big)
#else
#define REPORT_ASM                                                              \
  __asm__ goto("addl $1, %0\n\tcmpl $10, %0\n\tjg %l2"                       \
               : "+r"(x) : : "cc" : first, second)
#define INPUT_ASM                                                               \
  __asm__ goto("addl %1, %0\n\tcmpl $10, %0\n\tjg %l3"                       \
               : "+r"(x) : "r"(y) : "cc" : first, second)
#define TWO_ASM                                                                 \
  __asm__ goto("addl $1, %0\n\taddl $2, %1\n\tjmp %l4"                       \
               : "+r"(x), "+r"(y) : : : first, second, third)
#define NAMED_ASM                                                               \
  __asm__ goto("addl $1, %0\n\tcmpl $10, %0\n\tjg %l[big]"                   \
               : "+r"(x) : : "cc" : big)
#endif

__attribute__((noinline)) int report_case(int x)
{
  REPORT_ASM;
  return x;
first:
  return 100;
second:
  return 200;
}

__attribute__((noinline)) int input_case(int x, int y)
{
  INPUT_ASM;
  return x;
first:
  return 100 + y;
second:
  return 200 + y;
}

__attribute__((noinline)) int two_outputs_case(int x, int y)
{
  TWO_ASM;
  return -1;
first:
  return x * 100 + y;
second:
  return -2;
third:
  return -3;
}

__attribute__((noinline)) int named_case(int x)
{
  NAMED_ASM;
  return x;
big:
  return 100;
}

int main(void)
{
  printf("%d %d\n", report_case(5), report_case(50));
  printf("%d %d\n", input_case(5, 2), input_case(50, 2));
  printf("%d\n", two_outputs_case(5, 1));
  printf("%d %d\n", named_case(5), named_case(50));
  return 0;
}
