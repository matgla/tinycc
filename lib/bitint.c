/*
 * Multi-word bit-precise integer runtime helpers.
 *
 * Values are little-endian arrays of 32-bit limbs.  The frontend keeps the
 * declared width and signedness beside the value; these helpers implement the
 * operations without requiring a native 128-bit integer type.
 */

/* No system header: a cross compiler's build may have none it can read. */
typedef __UINT32_TYPE__ uint32_t;
typedef __INT32_TYPE__ int32_t;
typedef __UINT64_TYPE__ uint64_t;
typedef __INT64_TYPE__ int64_t;
typedef __UINTPTR_TYPE__ uintptr_t;
typedef __SIZE_TYPE__ size_t;
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);

#define BI_MAX_LIMBS 4
#define BI_EXT_LIMBS 5

static int bi_limbs(int bits)
{
  return (bits + 31) >> 5;
}

static uint32_t bi_top_mask(int bits)
{
  int rem = bits & 31;
  return rem ? (uint32_t)(((uint32_t)1 << rem) - 1) : ~0u;
}

static void bi_truncate(uint32_t *v, int bits)
{
  int n = bi_limbs(bits);
  if (n < BI_MAX_LIMBS)
    for (int i = n; i < BI_MAX_LIMBS; i++)
      v[i] = 0;
  v[n - 1] &= bi_top_mask(bits);
}

static int bi_bit(const uint32_t *v, int bit)
{
  return (int)((v[bit >> 5] >> (bit & 31)) & 1u);
}

static void bi_set_bit(uint32_t *v, int bit, int value)
{
  uint32_t m = (uint32_t)1 << (bit & 31);
  if (value)
    v[bit >> 5] |= m;
  else
    v[bit >> 5] &= ~m;
}

static int bi_negative(const uint32_t *v, int bits, int uns)
{
  return !uns && bi_bit(v, bits - 1);
}

static void bi_negate(uint32_t *v, int bits)
{
  uint32_t carry = 1;
  int n = bi_limbs(bits);
  for (int i = 0; i < n; i++)
  {
    uint32_t x = ~v[i] + carry;
    carry = x < ~v[i];
    v[i] = x;
  }
  bi_truncate(v, bits);
}

static int bi_compare_unsigned(const uint32_t *a, const uint32_t *b, int bits)
{
  int n = bi_limbs(bits);
  for (int i = n - 1; i >= 0; i--)
  {
    if (a[i] != b[i])
      return a[i] < b[i] ? -1 : 1;
  }
  return 0;
}

int __tcc_bitint_compare(const uint32_t *a, const uint32_t *b, int bits, int uns)
{
  if (!uns)
  {
    int an = bi_negative(a, bits, 0), bn = bi_negative(b, bits, 0);
    if (an != bn)
      return an ? -1 : 1;
  }
  return bi_compare_unsigned(a, b, bits);
}

void __tcc_bitint_from_i64(uint32_t *r, uint64_t value, int bits, int src_unsigned)
{
  int n = bi_limbs(bits);
  int negative = !src_unsigned && (value >> 63);
  for (int i = 0; i < BI_MAX_LIMBS; i++)
    r[i] = negative ? ~0u : 0u;
  r[0] = (uint32_t)value;
  if (n > 1)
    r[1] = (uint32_t)(value >> 32);
  bi_truncate(r, bits);
}

void __tcc_bitint_convert(uint32_t *r, const uint32_t *a, int src_bits, int dst_bits,
                          int src_unsigned, int dst_unsigned)
{
  int sn = bi_limbs(src_bits), dn = bi_limbs(dst_bits);
  int negative = !src_unsigned && bi_negative(a, src_bits, 0);
  (void)dst_unsigned;
  for (int i = 0; i < BI_MAX_LIMBS; i++)
    r[i] = i < sn ? a[i] : (negative ? ~0u : 0u);
  if (dst_bits > src_bits && negative && (src_bits & 31))
    r[sn - 1] |= ~bi_top_mask(src_bits);
  if (dn < sn)
    for (int i = dn; i < BI_MAX_LIMBS; i++)
      r[i] = 0;
  bi_truncate(r, dst_bits);
}

/* op: 0 add, 1 subtract, 2 multiply, 3 and, 4 or, 5 xor. */
void __tcc_bitint_binary(uint32_t *r, const uint32_t *a, const uint32_t *b,
                         int op, int bits, int uns)
{
  int n = bi_limbs(bits);
  (void)uns;
  if (op == 2)
  {
    uint32_t t[BI_MAX_LIMBS] = {0, 0, 0, 0};
    for (int i = 0; i < n; i++)
    {
      uint64_t carry = 0;
      for (int j = 0; j + i < n; j++)
      {
        uint64_t cur = (uint64_t)a[j] * b[i] + t[j + i] + carry;
        t[j + i] = (uint32_t)cur;
        carry = cur >> 32;
      }
    }
    for (int i = 0; i < BI_MAX_LIMBS; i++)
      r[i] = t[i];
  }
  else
  {
    uint32_t carry = op == 1;
    for (int i = 0; i < n; i++)
    {
      if (op == 0 || op == 1)
      {
        uint64_t cur = (uint64_t)a[i] + (op == 0 ? b[i] : ~b[i]) + carry;
        r[i] = (uint32_t)cur;
        carry = (uint32_t)(cur >> 32);
      }
      else if (op == 3)
        r[i] = a[i] & b[i];
      else if (op == 4)
        r[i] = a[i] | b[i];
      else
        r[i] = a[i] ^ b[i];
    }
  }
  for (int i = n; i < BI_MAX_LIMBS; i++)
    r[i] = 0;
  bi_truncate(r, bits);
}

void __tcc_bitint_shift(uint32_t *r, const uint32_t *a, int count, int bits, int uns, int left)
{
  uint32_t t[BI_MAX_LIMBS] = {0, 0, 0, 0};
  int sign = !uns && bi_negative(a, bits, 0);
  if (count < 0)
    count = 0;
  if (count >= bits)
  {
    if (!left && sign)
      for (int i = 0; i < BI_MAX_LIMBS; i++)
        t[i] = ~0u;
  }
  else
  {
    for (int i = 0; i < bits; i++)
    {
      int src = left ? i - count : i + count;
      int value = 0;
      if (src >= 0 && src < bits)
        value = bi_bit(a, src);
      else if (!left && sign)
        value = 1;
      bi_set_bit(t, i, value);
    }
  }
  for (int i = 0; i < BI_MAX_LIMBS; i++)
    r[i] = t[i];
  bi_truncate(r, bits);
}

static int bi_compare_ext(const uint32_t *a, const uint32_t *b)
{
  for (int i = BI_EXT_LIMBS - 1; i >= 0; i--)
    if (a[i] != b[i])
      return a[i] < b[i] ? -1 : 1;
  return 0;
}

static void bi_sub_ext(uint32_t *a, const uint32_t *b)
{
  uint32_t borrow = 0;
  for (int i = 0; i < BI_EXT_LIMBS; i++)
  {
    uint64_t cur = (uint64_t)a[i] - b[i] - borrow;
    a[i] = (uint32_t)cur;
    borrow = (cur >> 32) & 1u;
  }
}

void __tcc_bitint_divmod(uint32_t *q, uint32_t *rem_out, const uint32_t *a, const uint32_t *b,
                         int bits, int uns)
{
  uint32_t am[BI_MAX_LIMBS] = {0, 0, 0, 0};
  uint32_t bm[BI_MAX_LIMBS] = {0, 0, 0, 0};
  uint32_t quotient[BI_MAX_LIMBS] = {0, 0, 0, 0};
  uint32_t remainder[BI_MAX_LIMBS] = {0, 0, 0, 0};
  uint32_t ext[BI_EXT_LIMBS] = {0, 0, 0, 0, 0};
  uint32_t rem[BI_EXT_LIMBS] = {0, 0, 0, 0, 0};
  int n = bi_limbs(bits);
  int aneg = bi_negative(a, bits, uns), bneg = bi_negative(b, bits, uns);
  for (int i = 0; i < n; i++)
  {
    am[i] = a[i];
    bm[i] = b[i];
  }
  if (aneg)
    bi_negate(am, bits);
  if (bneg)
    bi_negate(bm, bits);
  for (int i = 0; i < n; i++)
    ext[i] = bm[i];
  {
    int nonzero = 0;
    for (int i = 0; i < n; i++)
      nonzero |= bm[i] != 0;
    if (!nonzero)
      goto done;
  }
  for (int i = bits - 1; i >= 0; i--)
  {
    uint32_t carry = (uint32_t)bi_bit(am, i);
    for (int j = 0; j < BI_EXT_LIMBS; j++)
    {
      uint32_t next = rem[j] >> 31;
      rem[j] = (rem[j] << 1) | carry;
      carry = next;
    }
    if (bi_compare_ext(rem, ext) >= 0)
    {
      bi_sub_ext(rem, ext);
      bi_set_bit(quotient, i, 1);
    }
  }
  for (int i = 0; i < n; i++)
    remainder[i] = rem[i];
done:
  if (aneg != bneg)
    bi_negate(quotient, bits);
  if (aneg)
    bi_negate(remainder, bits);
  bi_truncate(quotient, bits);
  bi_truncate(remainder, bits);
  if (q)
    for (int i = 0; i < BI_MAX_LIMBS; i++)
      q[i] = quotient[i];
  if (rem_out)
    for (int i = 0; i < BI_MAX_LIMBS; i++)
      rem_out[i] = remainder[i];
}

/* IEEE conversion helpers.  Integer-to-floating conversion rounds once to
 * nearest, ties to even.  Floating-to-integer conversion truncates toward
 * zero; out-of-range and non-finite inputs produce zero (their C conversion
 * is undefined, so this is only a deterministic fallback). */
static int bi_highest_bit(const uint32_t *v, int bits)
{
  for (int i = bits - 1; i >= 0; i--)
    if (bi_bit(v, i))
      return i;
  return -1;
}

static uint64_t bi_extract(const uint32_t *v, int start, int count)
{
  uint64_t r = 0;
  for (int i = 0; i < count; i++)
    r |= (uint64_t)bi_bit(v, start + i) << i;
  return r;
}

/* precision includes the hidden bit; fraction is the stored fraction width. */
static uint64_t bi_to_ieee(const uint32_t *a, int bits, int uns, int precision,
                           int fraction, int bias, int max_exp, int sign_shift)
{
  uint32_t mag[BI_MAX_LIMBS] = {0, 0, 0, 0};
  int n = bi_limbs(bits), sign = bi_negative(a, bits, uns);
  int p, e, shift = 0;
  uint64_t sig, out;
  for (int i = 0; i < n; i++)
    mag[i] = a[i];
  if (sign)
    bi_negate(mag, bits);
  p = bi_highest_bit(mag, bits);
  if (p < 0)
    return 0;
  e = p;
  shift = (p + 1) - precision;
  if (shift <= 0)
    sig = bi_extract(mag, 0, p + 1) << (precision - p - 1);
  else
  {
    int half = bi_bit(mag, shift - 1), sticky = 0;
    sig = bi_extract(mag, shift, precision);
    for (int i = 0; i < shift - 1; i++)
      sticky |= bi_bit(mag, i);
    if ((half && sticky) || (half && !sticky && (sig & 1)))
      sig++;
    if (sig == ((uint64_t)1 << precision))
    {
      sig >>= 1;
      e++;
    }
  }
  if (e > max_exp)
  {
    int exp_width = max_exp == 1023 ? 11 : 8;
    return ((uint64_t)sign << sign_shift) | ((uint64_t)((1 << exp_width) - 1) << fraction);
  }
  out = ((uint64_t)sign << sign_shift) | ((uint64_t)(e + bias) << fraction) |
        (sig & (((uint64_t)1 << fraction) - 1));
  return out;
}

double __tcc_bitint_to_double(const uint32_t *a, int bits, int uns)
{
  uint64_t image = bi_to_ieee(a, bits, uns, 53, 52, 1023, 1023, 63);
  double value;
  memcpy(&value, &image, sizeof value);
  return value;
}

float __tcc_bitint_to_float(const uint32_t *a, int bits, int uns)
{
  uint64_t image = bi_to_ieee(a, bits, uns, 24, 23, 127, 127, 31);
  uint32_t bits_image = (uint32_t)image;
  float value;
  memcpy(&value, &bits_image, sizeof value);
  return value;
}

static void bi_from_ieee(uint32_t *r, uint64_t image, int bits, int uns, int precision,
                         int fraction, int bias, int max_exp, int sign_shift)
{
  int exp_width = max_exp == 1023 ? 11 : 8;
  int sign = (int)((image >> sign_shift) & 1);
  int exp = (int)((image >> fraction) & ((1 << exp_width) - 1));
  uint64_t frac = image & (((uint64_t)1 << fraction) - 1);
  uint64_t sig;
  int e, left;
  for (int i = 0; i < BI_MAX_LIMBS; i++)
    r[i] = 0;
  if (exp == 0 || exp == (1 << exp_width) - 1)
    return; /* zero, subnormal (below one), infinity, and NaN */
  e = exp - bias;
  sig = ((uint64_t)1 << (precision - 1)) | frac;
  left = e - (precision - 1);
  if (left >= 0)
  {
    if (left + precision - 1 >= bits)
      return;
    for (int i = 0; i < precision; i++)
      if ((sig >> i) & 1)
        bi_set_bit(r, left + i, 1);
  }
  else
  {
    int shift = -left;
    uint64_t mag;
    if (shift >= precision)
      return;
    mag = sig >> shift;
    if (precision - 1 - shift >= bits)
      return;
    for (int i = 0; i < precision; i++)
      if ((mag >> i) & 1)
        bi_set_bit(r, i, 1);
  }
  if (sign)
    bi_negate(r, bits);
  bi_truncate(r, bits);
  (void)uns;
}

void __tcc_bitint_from_double(uint32_t *r, double value, int bits, int uns)
{
  uint64_t image;
  memcpy(&image, &value, sizeof image);
  bi_from_ieee(r, image, bits, uns, 53, 52, 1023, 1023, 63);
}

void __tcc_bitint_from_float(uint32_t *r, float value, int bits, int uns)
{
  uint32_t image;
  memcpy(&image, &value, sizeof image);
  bi_from_ieee(r, image, bits, uns, 24, 23, 127, 127, 31);
}
