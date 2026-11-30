#pragma once
/* Minimal test support: CHECK() records failures and the test keeps going; main() returns test_result(). */
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);        \
            ++g_failures;                                                      \
        }                                                                      \
    } while (0)

static inline int test_result(void) {
    if (g_failures) {
        printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}
