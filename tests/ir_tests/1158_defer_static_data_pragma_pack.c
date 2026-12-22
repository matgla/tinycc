#include <stdio.h>
#include <stddef.h>

#pragma pack(push, 1)
static int packed_sz = (int)sizeof(struct { int a; char b; });
static int packed_off = (int)offsetof(struct { int a; char b; }, b);
struct PackedS { int a; char b; };
static struct { int a; char b; } packed_s = { 10, 20 };
static void *packed_cl = &(struct { int a; char b; }){ 10, 20 };
#pragma pack(pop)

static int plain_sz = (int)sizeof(struct { int a; char b; });
static int plain_off = (int)offsetof(struct { int a; char b; }, b);

static int unused_arr[] = { 1, 2, 3, 4 };
static int used_arr[] = { 10, 20, 30 };

struct Flex { int n; int data[]; };
static struct Flex flex_s = { 2, { 7, 8 } };

__attribute__((noinline))
int read_vals(void)
{
  return packed_sz * 1000 + packed_off * 100 + packed_s.b + ((struct PackedS *)packed_cl)->b + used_arr[1] + flex_s.data[1]
       + plain_sz * 10 + plain_off;
}

int main(void) { printf("%d %d\n", read_vals(), (int)sizeof(unused_arr)); return 0; }
