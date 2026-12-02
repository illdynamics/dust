#ifndef DUST_TEST_HARNESS_H
#define DUST_TEST_HARNESS_H

#include <stdio.h>
#include <string.h>

typedef struct DustTestCase {
    const char *name;
    int (*run)(void);
} DustTestCase;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "\n  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return 1; \
    } \
} while (0)

#define CHECK_TRUE(cond) CHECK(cond)

#define CHECK_SIZE_EQ(actual, expected) do { \
    size_t dust_a = (size_t)(actual); \
    size_t dust_e = (size_t)(expected); \
    if (dust_a != dust_e) { \
        fprintf(stderr, "\n  FAIL %s:%d: %s == %zu, expected %zu\n", \
                __FILE__, __LINE__, #actual, dust_a, dust_e); \
        return 1; \
    } \
} while (0)

#define CHECK_INT_EQ(actual, expected) do { \
    long long dust_a = (long long)(actual); \
    long long dust_e = (long long)(expected); \
    if (dust_a != dust_e) { \
        fprintf(stderr, "\n  FAIL %s:%d: %s == %lld, expected %lld\n", \
                __FILE__, __LINE__, #actual, dust_a, dust_e); \
        return 1; \
    } \
} while (0)

#define CHECK_STR_EQ(actual, expected) do { \
    const char *dust_a = (actual); \
    const char *dust_e = (expected); \
    if (dust_a == NULL || dust_e == NULL || strcmp(dust_a, dust_e) != 0) { \
        fprintf(stderr, "\n  FAIL %s:%d: %s != %s\n", \
                __FILE__, __LINE__, #actual, #expected); \
        if (dust_a != NULL) fprintf(stderr, "    actual:   |%s|\n", dust_a); \
        if (dust_e != NULL) fprintf(stderr, "    expected: |%s|\n", dust_e); \
        return 1; \
    } \
} while (0)

#define CHECK_MEM_EQ(actual, expected, len) do { \
    if (memcmp((actual), (expected), (len)) != 0) { \
        fprintf(stderr, "\n  FAIL %s:%d: memory mismatch in %s\n", \
                __FILE__, __LINE__, #actual); \
        return 1; \
    } \
} while (0)

static inline int dust_run_tests(const char *suite, const DustTestCase *tests,
                                 size_t count) {
    size_t i;
    int failed = 0;
    for (i = 0; i < count; i++) {
        printf("%s::%s ... ", suite, tests[i].name);
        fflush(stdout);
        if (tests[i].run() == 0) {
            printf("ok\n");
        } else {
            printf("FAILED\n");
            failed++;
        }
    }
    if (failed != 0) {
        fprintf(stderr, "%s: %d/%zu tests failed\n", suite, failed, count);
        return 1;
    }
    printf("%s: %zu tests passed\n", suite, count);
    return 0;
}

#endif
