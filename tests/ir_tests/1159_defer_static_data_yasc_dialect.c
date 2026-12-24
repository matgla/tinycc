#pragma yasc
#include <stdio.h>

#pragma tcc c_begin
static int *c_ptr = (int *)0x1000;
static int c_arr[] = { 10, 20 };
static int c_sized[3] = { 1, 2, 3 };
static int *unused_c_ptr = (int *)0x2000;
#pragma tcc c_end

static int y_val = 7;
static int y_arr[] = { 3, 4 };
static int unused_y_val = 9;

__attribute__((noinline))
int read_vals(void)
{
  return (c_ptr != 0 ? 1 : 0) * 100000 + c_arr[1] * 10000 + c_sized[2] * 1000
       + y_val * 100 + y_arr[1] * 10;
}

int main(void)
{
  printf("%d %d %d\n", read_vals(), c_arr[0], y_arr[0]);
  return 0;
}
// expect: 303740 10 3
