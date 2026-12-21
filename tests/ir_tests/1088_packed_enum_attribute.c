#include <stdio.h>

enum __attribute__((packed)) E_small { A_small = 1, B_small = 2 };
struct S_small { enum E_small e; char c; };

enum __attribute__((packed)) E_neg { A_neg = -1, B_neg = 2 };
struct S_neg { enum E_neg e; char c; };

enum __attribute__((packed)) E_ubyte { A_ubyte = 0, B_ubyte = 255 };
struct S_ubyte { enum E_ubyte e; char c; };

enum __attribute__((packed)) E_ushort { A_ushort = 0, B_ushort = 256 };
struct S_ushort { enum E_ushort e; char c; };

enum __attribute__((packed)) E_sbyte { A_sbyte = -128, B_sbyte = 127 };
enum __attribute__((packed)) E_sshort { A_sshort = -129, B_sshort = 127 };
enum __attribute__((packed)) E_ushort2 { A_ushort2 = 32767, B_ushort2 = 32768 };

enum __attribute__((packed)) E_int { A_int = 0, B_int = 2147483647 };
enum __attribute__((packed)) E_uint { A_uint = 0, B_uint = 4294967295u };
enum __attribute__((packed)) E_ll { A_ll = -1, B_ll = 4294967295u };
enum __attribute__((packed)) E_ull { A_ull = 0, B_ull = 4294967296LL };

enum E_trail { A_trail = 1, B_trail = 2 } __attribute__((packed));
struct S_trail { enum E_trail e; char c; };

enum __attribute__((packed)) E_base_int : int { A_base_int = 1, B_base_int = 2 };
enum __attribute__((packed)) E_base_ubyte : unsigned char { A_base_ubyte = 1, B_base_ubyte = 2 };

enum E_plain { A_plain = 1, B_plain = 2 };
enum E_plain_neg { A_plain_neg = -1, B_plain_neg = 2 };

__attribute__((noinline)) int read_ubyte(enum E_ubyte e) { return (int)e; }
__attribute__((noinline)) int read_sbyte(enum E_sbyte e) { return (int)e; }

int main(void)
{
  printf("%d %d\n", (int)sizeof(enum E_small), (int)sizeof(struct S_small));
  printf("%d %d\n", (int)sizeof(enum E_neg), (int)sizeof(struct S_neg));
  printf("%d %d\n", (int)sizeof(enum E_ubyte), (int)sizeof(struct S_ubyte));
  printf("%d %d\n", (int)sizeof(enum E_ushort), (int)sizeof(struct S_ushort));
  printf("%d %d %d\n", (int)sizeof(enum E_sbyte), (int)sizeof(enum E_sshort), (int)sizeof(enum E_ushort2));
  printf("%d %d %d %d\n", (int)sizeof(enum E_int), (int)sizeof(enum E_uint),
         (int)sizeof(enum E_ll), (int)sizeof(enum E_ull));
  printf("%d %d\n", (int)sizeof(enum E_trail), (int)sizeof(struct S_trail));
  printf("%d %d\n", (int)sizeof(enum E_base_int), (int)sizeof(enum E_base_ubyte));
  printf("%d %d\n", (int)sizeof(enum E_plain), (int)sizeof(enum E_plain_neg));
  printf("%d %d\n", read_ubyte((enum E_ubyte)200), read_sbyte((enum E_sbyte)-5));
  printf("%d %d\n", (int)A_small, (int)B_neg);
  return 0;
}
