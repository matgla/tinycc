/* The flags of a float or double compare stay live up to the select that reads
 * them: an address materialised in between must not set flags (with a GOT base
 * a string's address is a load plus an add). */
float fg;
double dg;

const char *fpick(void) { return fg > 1e38f ? "inf" : "finite"; }
const char *dpick(void) { return dg > 1e308 ? "inf" : "finite"; }
