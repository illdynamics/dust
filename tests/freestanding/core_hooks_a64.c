/* Minimal freestanding AArch64 hooks for the CORE profile cross-build audit.
 * These stubs satisfy the dust_rt_* interface and provide the reset vector
 * (`_start`) for a bare-metal aarch64 ELF. No libc or OS services are used. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct dust_str { const unsigned char *ptr; size_t len; } dust_str;

void dust_rt_print_i32(int32_t value) { (void)value; }
void dust_rt_print_u32(uint32_t value) { (void)value; }
void dust_rt_print_bool(bool value) { (void)value; }
void dust_rt_print_str(dust_str value) { (void)value; }
void dust_rt_trap(const char *message) { (void)message; for (;;) {} }

/* Defined by the generated CORE translation unit. */
int main(void);

void _start(void) {
    (void)main();
    for (;;) {}
}
