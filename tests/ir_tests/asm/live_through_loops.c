/* `ctx` is read before the round loops and after them, never inside.  Each
 * round loop needs its constant in a register on every trip, so ctx's register
 * has to go to them (ra:parked_split). */
struct ctx { unsigned digest[5], data[16]; };

#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define ROUND(f, k)                              \
  t = ROL(a, 5) + (f) + e + w[i] + (k);          \
  e = d; d = c; c = ROL(b, 30); b = a; a = t

void rounds(struct ctx *ctx)
{
  unsigned w[80], a, b, c, d, e, t;
  int i;
  for (i = 0; i < 16; ++i) w[i] = ctx->data[i];
  for (i = 16; i < 80; ++i) w[i] = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
  a = ctx->digest[0]; b = ctx->digest[1]; c = ctx->digest[2]; d = ctx->digest[3]; e = ctx->digest[4];
  for (i = 0; i < 20; ++i) { ROUND((b & c) | (~b & d), 0x5a827999u); }
  for (i = 20; i < 40; ++i) { ROUND(b ^ c ^ d, 0x6ed9eba1u); }
  for (i = 40; i < 60; ++i) { ROUND((b & c) | (b & d) | (c & d), 0x8f1bbcdcu); }
  for (i = 60; i < 80; ++i) { ROUND(b ^ c ^ d, 0xca62c1d6u); }
  ctx->digest[0] += a; ctx->digest[1] += b; ctx->digest[2] += c; ctx->digest[3] += d; ctx->digest[4] += e;
}

/* The same with a loop that may run no trip, a byte parameter beside ctx, and
 * a use of ctx on only one path behind the loops. */
unsigned rounds_n(struct ctx *ctx, int n, unsigned char salt)
{
  unsigned w[80], a, b, c, d, e, t;
  int i;
  for (i = 0; i < 80; ++i) w[i] = ctx->data[i & 15] + salt * i;
  a = ctx->digest[0]; b = ctx->digest[1]; c = ctx->digest[2]; d = ctx->digest[3]; e = ctx->digest[4];
  for (i = 0; i < n; ++i) { ROUND((b & c) | (~b & d), 0x5a827999u); }
  for (i = 0; i < n * 2; ++i) { ROUND(b ^ c ^ d, 0x6ed9eba1u); }
  if (a & 1) {
    ctx->digest[0] += a; ctx->digest[1] += b; ctx->digest[2] += c; ctx->digest[3] += d;
    ctx->data[salt & 15] ^= e;
  }
  return a ^ b ^ c ^ d ^ e ^ salt;
}

/* The loops themselves sit in a loop that does read ctx. */
unsigned rounds_nested(struct ctx *ctx, int blocks)
{
  unsigned a = 1, b = 2, c = 3, d = 4, e = 5, t, w[24];
  int i;
  while (blocks-- > 0) {
    for (i = 0; i < 24; ++i) w[i] = ctx->data[i & 15] ^ i;
    for (i = 0; i < 20; ++i) { ROUND((b & c) | (~b & d), 0x5a827999u); }
    for (i = 4; i < 24; ++i) { ROUND(b ^ c ^ d, 0x6ed9eba1u); }
    ctx->digest[blocks % 5] += a;
    ctx->data[blocks & 15] ^= e;
  }
  return a ^ b ^ c ^ d ^ e;
}

struct words { int v[16]; };

/* Sixteen sums, all computed before the first store of the copy out. */
struct words sums(int i)
{
  struct words b;
  for (int k = 0; k < 16; k++) b.v[k] = i * 100 + k;
  return b;
}
