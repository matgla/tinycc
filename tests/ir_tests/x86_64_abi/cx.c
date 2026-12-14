/* _Complex arguments and results (callee side): float/double complex in
 * SSE eightbytes, integer complex in INTEGER ones, the rest on the stack. */
_Complex float c_fadd(_Complex float a, _Complex float b) { return a + b; }
_Complex double c_dmul(_Complex double a, _Complex double b, int k) { return a * b * k; }
_Complex double c_ddiv(double s, _Complex double a, _Complex double b) { return s * a / b; }
_Complex float c_fdiv(_Complex float a, _Complex float b) { return a / b; }
double c_mix(int i, _Complex double a, double x, _Complex float f, long l, _Complex double b)
{
  return i + __real__ a * 10 + __imag__ a * 100 + x * 1000 + __real__ f * 1e4 + __imag__ f * 1e5 + l * 1e6 +
         __real__ b * 1e7 + __imag__ b * 1e8;
}
_Complex double c_many(_Complex double a, _Complex double b, _Complex double c, _Complex double d, _Complex double e)
{
  return a + b * 2 + c * 3 + d * 4 + e * 5;
}
_Complex float c_fmany(_Complex float a, _Complex float b, _Complex float c, _Complex float d, _Complex float e,
                       _Complex float f, _Complex float g, _Complex float h, _Complex float i)
{
  return a + b + c + d + e + f + g + h + i * 10;
}
_Complex int c_int(_Complex int a, int k) { return a * k; }
_Complex long long c_ll(_Complex long long a, _Complex long long b) { return a + b; }
_Complex short c_short(_Complex short a) { return a + a; }
_Complex char c_char(_Complex char a, _Complex long long b) { return a + (_Complex char)b; }
