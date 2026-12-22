#include <stdio.h>

enum E { A, B } __attribute__((__mode__(__QI__)));
struct S { enum E a, b; };
struct S_padded { char c; enum E e; char d; };

enum F { C, D } __attribute__((__mode__(__QI__))) f;

enum G { H } __attribute__((__mode__(__HI__)));
enum I { J } __attribute__((__mode__(__SI__)));
enum K { L } __attribute__((__mode__(__DI__)));

enum Plain { M, N };

typedef enum { O } __attribute__((__mode__(__QI__))) T_between;
typedef enum { P } T_after __attribute__((__mode__(__QI__)));

enum Base_int : int { Q } __attribute__((__mode__(__QI__)));

__attribute__((noinline)) int read_qi(enum E e) { return (int)e; }

int main(void)
{
  printf("%d %d\n", (int)sizeof(enum E), (int)sizeof(struct S));
  printf("%d %d\n", (int)sizeof(enum E), (int)sizeof(f));
  printf("%d %d %d %d\n", (int)sizeof(struct S_padded), (int)_Alignof(enum E),
         (int)sizeof(enum G), (int)sizeof(enum I));
  printf("%d %d\n", (int)sizeof(enum K), (int)sizeof(enum Plain));
  printf("%d %d\n", (int)sizeof(T_between), (int)sizeof(T_after));
  printf("%d\n", (int)sizeof(enum Base_int));
  printf("%d %d\n", read_qi(B), (int)C);
  return 0;
}
