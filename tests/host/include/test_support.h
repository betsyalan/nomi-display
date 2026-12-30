#ifndef NOMI_HOST_TEST_SUPPORT_H
#define NOMI_HOST_TEST_SUPPORT_H

#include <stdio.h>

#define TEST_ASSERT(condition)                                               \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "%s:%d: assertion failed: %s\n", __FILE__,       \
                    __LINE__, #condition);                                   \
            return 1;                                                        \
        }                                                                    \
    } while (0)

#endif
