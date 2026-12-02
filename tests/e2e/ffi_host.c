/* S09-T04 FFI host fixture: supplies the audited extern symbols. */
#include <stdint.h>

int32_t c_add(int32_t a, int32_t b) { return a + b; }
int32_t c_abs(int32_t x) { return x < 0 ? -x : x; }
int32_t c_min(int32_t a, int32_t b) { return a < b ? a : b; }
