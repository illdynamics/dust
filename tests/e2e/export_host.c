#include <stdint.h>
#include <stdio.h>

extern int32_t demo_mul(int32_t a, int32_t b);
extern int64_t demo_scale(int32_t x);

int main(void) {
    printf("%d\n", (int)demo_mul(6, 7));
    printf("%lld\n", (long long)demo_scale(5));
    return 0;
}
