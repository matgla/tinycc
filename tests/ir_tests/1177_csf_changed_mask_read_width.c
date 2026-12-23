#include <stdio.h>

union U { int w; signed char c; };
union U G;
union V { int w; signed short s; };
union V H;
int sink;

__attribute__((noinline)) void bump(void) { sink++; }
__attribute__((noinline)) int peek(union U *p) { return p->w; }
__attribute__((noinline)) int peekc(union U *p) { return p->c; }
__attribute__((noinline)) int peek16(union V *p) { return p->s; }

/* The report's reproducer. */
__attribute__((noinline)) int f_report(int r, int p)
{
  int b = G.w;
  bump();
  union U x = G;
  G.w = (G.c & -256) | (r & 0xFF);
  int res = (x.w & -256) == p;
  return res * 100 + (b >> 31) + (G.w >> 30);
}

/* Keep the same shape, but make the local address visible to a pure call so
 * the earlier slot forwarding pass cannot hide the copy-source decision. */
__attribute__((noinline)) int f_escape(int r, int p)
{
  int b = G.w;
  bump();
  union U x = G;
  int kept = peek(&x);
  G.w = (G.c & -256) | (r & 0xFF);
  int res = (x.w & -256) == p;
  return res * 100 + (b >> 31) + (G.w >> 30) + (kept - 128);
}

/* The neighbouring 16-bit signed read has the same extension problem. */
__attribute__((noinline)) int f_signed16(int r, int p)
{
  int b = H.w;
  bump();
  union V x = H;
  int kept = peek16(&x);
  H.w = (H.s & -65536) | (r & 0xFFFF);
  int res = (x.w & -65536) == p;
  return res * 100 + (b >> 31) + (H.w >> 30) + (kept + 32768);
}

/* A mask contained in the narrow read's own bits is still safe to forward. */
__attribute__((noinline)) int f_safe(int r, int p)
{
  int b = G.w;
  bump();
  union U x = G;
  int kept = peekc(&x);
  G.w = (G.c & 0xFF) | (r & 0x100);
  int res = (x.w & 0xFF) == p;
  return res * 100 + (b >> 31) + (G.w >> 30) + (kept + 128);
}

int main(void)
{
  G.w = 0x80;
  printf("%d\n", f_report(5, 0));
  G.w = 0x80;
  printf("%d\n", f_escape(5, 0));
  H.w = 0x8000;
  printf("%d\n", f_signed16(5, 0));
  G.w = 0x12345680;
  printf("%d\n", f_safe(0x105, 128));
  return 0;
}
