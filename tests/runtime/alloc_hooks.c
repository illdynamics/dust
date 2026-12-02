/* Host hook shim for the ALLOC runtime profile.
 *
 * The generated ALLOC unit is freestanding: it references only these hooks.
 * This shim supplies a deterministic, host-side implementation for testing the
 * profile boundary. It is a test harness, not part of the Dust runtime. */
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
void dust_rt_print_str(dust_str value) { (void)fwrite(value.ptr, 1, value.len, stdout); }

void *dust_rt_alloc(size_t size) { return malloc(size); }
void *dust_rt_realloc(void *ptr, size_t size) { return realloc(ptr, size); }
void dust_rt_free(void *ptr) { free(ptr); }
