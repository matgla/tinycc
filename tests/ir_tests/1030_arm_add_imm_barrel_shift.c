#include <stdint.h>
#include <stdio.h>

__attribute__((noinline)) static uintptr_t ptr_shr4(const int *p)
{
  return (uintptr_t)p >> 4;
}

__attribute__((noinline)) static int load_barrel4_imm(const int *arr, int cond)
{
  uintptr_t y = ptr_shr4(arr);
  uintptr_t t = (uintptr_t)(cond & 1);
  uintptr_t off = (t & 2) + 4;
  uintptr_t addr = off + (y << 4);
  return *(const int *)addr;
}

__attribute__((noinline)) static void store_barrel4_imm(int *arr, int cond, int val)
{
  uintptr_t y = ptr_shr4(arr);
  uintptr_t t = (uintptr_t)(cond & 1);
  uintptr_t off = (t & 2) + 4;
  uintptr_t addr = off + (y << 4);
  *(int *)addr = val;
}

int main(void)
{
  _Alignas(16) int arr[4] = {100, 200, 300, 400};
  printf("%d\n", load_barrel4_imm(arr, 1));
  store_barrel4_imm(arr, 1, 777);
  printf("%d %d\n", arr[0], arr[1]);
  return 0;
}
