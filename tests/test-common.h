#ifndef TEST_COMMON_H
#define TEST_COMMON_H

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// AI GENERATED FILE
// ============================================================================
//  Tiny shared test framework
// ============================================================================

#define EXPECT(cond)                                                         \
    do {                                                                     \
        if (!(cond)) {                                                       \
            printf("    assertion failed: %s (line %d)\n", #cond, __LINE__); \
            return false;                                                    \
        }                                                                    \
    } while (0)

typedef bool (*testFn)(void);

typedef struct {
    const char* name;
    testFn fn;
} testEntry;

// Deterministic PRNG so failures are reproducible.
static unsigned int rngState = 12345;
static inline unsigned int rng(void) {
    rngState = rngState * 1103515245u + 12345u;
    return rngState >> 16;
}

static inline bool bytesMatch(const unsigned char* got, unsigned int gotSize,
                              const unsigned char* exp, unsigned int expSize) {
    if (gotSize != expSize) {
        printf("    size mismatch: got %u, expected %u\n", gotSize, expSize);
        return false;
    }
    for (unsigned int i = 0; i < gotSize; i++) {
        if (got[i] != exp[i]) {
            printf("    first difference at %u: got 0x%02X, expected 0x%02X\n",
                   i, got[i], exp[i]);
            return false;
        }
    }
    return true;
}

static inline unsigned char* makeRun(unsigned char c, unsigned int n) {
    unsigned char* b = malloc(n ? n : 1);
    memset(b, c, n);
    return b;
}

static inline void fillRandom(unsigned char* b, unsigned int n) {
    for (unsigned int i = 0; i < n; i++) b[i] = (unsigned char)rng();
}

// Random symbols from a small alphabet with random run lengths. maxRun > 259
// makes runs cross the RLE1 255-length-byte boundary.
static inline void fillRandomRuns(unsigned char* b, unsigned int n,
                                  unsigned int alphabet, unsigned int maxRun) {
    unsigned int i = 0;
    while (i < n) {
        unsigned char c = (unsigned char)(rng() % alphabet);
        unsigned int r = 1 + rng() % maxRun;
        while (r-- > 0 && i < n) b[i++] = c;
    }
}

static inline int runTests(const testEntry* tests, unsigned int count) {
    unsigned int passes = 0, fails = 0;

    for (unsigned int i = 0; i < count; i++) {
        if (tests[i].fn()) {
            printf("PASS: %s\n", tests[i].name);
            passes++;
        } else {
            printf("FAIL: %s\n", tests[i].name);
            fails++;
        }
    }

    printf("\nTests completed, PASSES: %u, FAILS: %u\n", passes, fails);
    return fails == 0 ? 0 : 1;
}

#endif
