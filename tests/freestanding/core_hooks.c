/* Minimal embedding-environment hooks for the CORE runtime profile.
 *
 * The generated CORE translation unit is freestanding and may reference only
 * dust_rt_print_* and dust_rt_trap. This stub is a test harness: it supplies
 * those hooks with host stdio so the linked probe can be executed and its
 * output checked. It is not part of the Dust runtime. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct dust_str { const unsigned char *ptr; size_t len; } dust_str;

_Noreturn void dust_rt_trap(const char *message) {
    fflush(stdout);
    fprintf(stderr, "dust trap: %s\n", message);
    exit(101);
}

void dust_rt_print_i32(int32_t value) { printf("%d", (int)value); }
void dust_rt_print_u32(uint32_t value) { printf("%u", (unsigned)value); }
void dust_rt_print_bool(bool value) { fputs(value ? "true" : "false", stdout); }
void dust_rt_print_str(dust_str value) {
    (void)fwrite(value.ptr, 1, value.len, stdout);
}
