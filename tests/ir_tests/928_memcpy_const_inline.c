/* x86_64: memcpy with a constant length from 16 to 512 is inlined as movdqu
   pairs and an overlapping tail; every size class, three alignments, the
   returned pointer. */
#include <stdio.h>
#include <string.h>
static unsigned char src[2048], dst[2048];
static int check(int n, int off, void *r) { int bad = r != dst + off; for (int i = 0; i < 2048; i++) { unsigned char want = (i >= off && i < off + n) ? src[i - off + 3] : 0xEE; if (dst[i] != want) bad = 1; } return bad; }
int main(void) { int bad = 0; for (int i = 0; i < 2048; i++) src[i] = i * 31 + 7;
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 16); if (check(16, off, r)) { bad++; printf("bad %d %d\n", 16, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 17); if (check(17, off, r)) { bad++; printf("bad %d %d\n", 17, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 31); if (check(31, off, r)) { bad++; printf("bad %d %d\n", 31, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 32); if (check(32, off, r)) { bad++; printf("bad %d %d\n", 32, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 33); if (check(33, off, r)) { bad++; printf("bad %d %d\n", 33, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 47); if (check(47, off, r)) { bad++; printf("bad %d %d\n", 47, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 48); if (check(48, off, r)) { bad++; printf("bad %d %d\n", 48, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 63); if (check(63, off, r)) { bad++; printf("bad %d %d\n", 63, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 64); if (check(64, off, r)) { bad++; printf("bad %d %d\n", 64, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 65); if (check(65, off, r)) { bad++; printf("bad %d %d\n", 65, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 100); if (check(100, off, r)) { bad++; printf("bad %d %d\n", 100, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 127); if (check(127, off, r)) { bad++; printf("bad %d %d\n", 127, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 128); if (check(128, off, r)) { bad++; printf("bad %d %d\n", 128, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 129); if (check(129, off, r)) { bad++; printf("bad %d %d\n", 129, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 200); if (check(200, off, r)) { bad++; printf("bad %d %d\n", 200, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 255); if (check(255, off, r)) { bad++; printf("bad %d %d\n", 255, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 256); if (check(256, off, r)) { bad++; printf("bad %d %d\n", 256, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 257); if (check(257, off, r)) { bad++; printf("bad %d %d\n", 257, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 300); if (check(300, off, r)) { bad++; printf("bad %d %d\n", 300, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 383); if (check(383, off, r)) { bad++; printf("bad %d %d\n", 383, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 384); if (check(384, off, r)) { bad++; printf("bad %d %d\n", 384, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 385); if (check(385, off, r)) { bad++; printf("bad %d %d\n", 385, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 500); if (check(500, off, r)) { bad++; printf("bad %d %d\n", 500, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 511); if (check(511, off, r)) { bad++; printf("bad %d %d\n", 511, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 512); if (check(512, off, r)) { bad++; printf("bad %d %d\n", 512, off); } }
  for (int off = 0; off < 3; off++) { memset(dst, 0xEE, sizeof dst); void *r = memcpy(dst + off, src + 3, 513); if (check(513, off, r)) { bad++; printf("bad %d %d\n", 513, off); } }
  printf("memcpy sizes ok: %d\n", bad == 0); return 0; }
