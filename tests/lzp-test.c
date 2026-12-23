#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../lzp.h"

// AI GENERATED FILE
// ============================================================================
//  Tiny test framework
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

static unsigned int rngState = 12345;
static unsigned int rng(void) {
    rngState = rngState * 1103515245u + 12345u;
    return rngState >> 16;
}

static bool bytesMatch(const unsigned char* got, unsigned int gotSize,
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

static bool roundTrip(const unsigned char* input, unsigned int inputSize,
                      unsigned char seqSize, unsigned char skipSize,
                      unsigned int* outCompSize) {
    // Worst-case expansion: every byte after seqSize could be ESCAPE_BYTE (2x)
    unsigned int maxEncSize = inputSize * 2 + 16;
    unsigned char* enc = malloc(maxEncSize);
    unsigned char* dec = malloc(inputSize ? inputSize : 1);
    if (!enc || !dec) {
        free(enc);
        free(dec);
        return false;
    }

    unsigned int encSize = 0;
    unsigned int decSize = 0;

    errors e1 = LZPencode((unsigned char*)input, enc, inputSize, &encSize,
                          maxEncSize, seqSize, skipSize);
    if (e1 != success) {
        printf("    LZPencode failed with error %d\n", e1);
        free(enc);
        free(dec);
        return false;
    }

    errors e2 = LZPdecode(enc, dec, encSize, &decSize, seqSize, inputSize);
    if (e2 != success) {
        printf("    LZPdecode failed with error %d\n", e2);
        free(enc);
        free(dec);
        return false;
    }

    bool ok = bytesMatch(dec, decSize, input, inputSize);
    if (outCompSize) *outCompSize = encSize;

    free(enc);
    free(dec);
    return ok;
}

// ============================================================================
//  1. Config error tests
// ============================================================================

static bool testConfigErrors(void) {
    unsigned char in[32] = {0};
    unsigned char out[64];
    unsigned int outSize = 0;

    EXPECT(LZPencode(in, out, 32, &outSize, sizeof(out), 0, MIN_SKIP_BYTES) ==
           configError);
    EXPECT(LZPencode(in, out, 32, &outSize, sizeof(out), 1, MIN_SKIP_BYTES) ==
           configError);
    EXPECT(LZPencode(in, out, 32, &outSize, sizeof(out), 9, MIN_SKIP_BYTES) ==
           configError);
    EXPECT(LZPencode(in, out, 32, &outSize, sizeof(out), 4, 0) == configError);
    EXPECT(LZPencode(in, out, 32, &outSize, sizeof(out), 4,
                     MIN_SKIP_BYTES - 1) == configError);

    EXPECT(LZPdecode(in, out, 32, &outSize, 0, 32) == configError);
    EXPECT(LZPdecode(in, out, 32, &outSize, 1, 32) == configError);
    EXPECT(LZPdecode(in, out, 32, &outSize, 9, 32) == configError);
    return true;
}

// ============================================================================
//  2. Empty & tiny inputs across sequence sizes
// ============================================================================

static bool testSmallSizes(void) {
    unsigned char seqSizes[] = {2, 4, 8};
    for (int s = 0; s < 3; s++) {
        for (unsigned int n = 0; n <= 20; n++) {
            unsigned char buf[20];
            for (unsigned int i = 0; i < n; i++)
                buf[i] = (unsigned char)('a' + (i % 5));
            EXPECT(roundTrip(buf, n, seqSizes[s], MIN_SKIP_BYTES, NULL));
        }
    }
    return true;
}

// ============================================================================
//  3. ESCAPE_BYTE (0x0B) edge cases
// ============================================================================

static bool testAllEscapeBytes(void) {
    unsigned int sizes[] = {1, 3, 4, 5, 16, 100, 1000};
    for (int i = 0; i < 7; i++) {
        unsigned int n = sizes[i];
        unsigned char* buf = malloc(n);
        memset(buf, ESCAPE_BYTE, n);
        bool ok = roundTrip(buf, n, 4, MIN_SKIP_BYTES, NULL);
        free(buf);
        EXPECT(ok);
    }
    return true;
}

static bool testEscapeByteTriggeringMatch(void) {
    // Context ends with ESCAPE_BYTE: "abc\x0B" followed by 50 identical bytes,
    // repeated twice so the match immediately follows an escaped ESCAPE_BYTE!
    unsigned char buf[120];
    unsigned int p = 0;
    for (int rep = 0; rep < 2; rep++) {
        buf[p++] = 'a';
        buf[p++] = 'b';
        buf[p++] = 'c';
        buf[p++] = ESCAPE_BYTE;
        for (int k = 0; k < 50; k++) buf[p++] = (unsigned char)('A' + (k % 26));
    }
    unsigned int compSize = 0;
    EXPECT(roundTrip(buf, p, 4, MIN_SKIP_BYTES, &compSize));
    EXPECT(compSize < p);
    return true;
}

static bool testEscapeByteAtEnd(void) {
    unsigned char buf[] = "hello world\x0B";
    EXPECT(roundTrip(buf, sizeof(buf) - 1, 4, MIN_SKIP_BYTES, NULL));
    return true;
}

// ============================================================================
//  4. Exact match length boundaries (11, 12, 254, 255, 256, 266, 510, 1000)
// ============================================================================

static bool checkExactMatchLen(unsigned int matchLen, unsigned char skipSize,
                               bool expectShrink) {
    // Layout: 4-byte unique marker + <matchLen non-periodic ASCII bytes> + '!'
    //       + same 4-byte marker  + <same matchLen bytes> + '?'
    unsigned int total = 4 + matchLen + 1 + 4 + matchLen + 1;
    unsigned char* buf = malloc(total);
    unsigned int p = 0;

    const unsigned char marker[4] = {0x81, 0x82, 0x83, 0x84};
    unsigned int seed = 0x13579BDFu ^ matchLen;

    memcpy(buf + p, marker, 4);
    p += 4;
    for (unsigned int i = 0; i < matchLen; i++) {
        seed = seed * 1103515245u + 12345u;
        buf[p++] = (unsigned char)(' ' + ((seed >> 16) % 94u));
    }
    buf[p++] = 0x85;

    memcpy(buf + p, marker, 4);
    p += 4;
    memcpy(buf + p, buf + 4, matchLen);
    p += matchLen;
    buf[p++] = 0x86;

    unsigned int compSize = 0;
    bool ok = roundTrip(buf, total, 4, skipSize, &compSize);
    free(buf);
    if (!ok) return false;
    if (expectShrink && !(compSize < total)) {
        printf("    expected compression for matchLen=%u (comp=%u, orig=%u)\n",
               matchLen, compSize, total);
        return false;
    }
    return true;
}

static bool testMatchLengthBoundaries(void) {
    // Just below and at MIN_SKIP_BYTES (12)
    EXPECT(checkExactMatchLen(11, MIN_SKIP_BYTES, false));
    EXPECT(checkExactMatchLen(12, MIN_SKIP_BYTES, true));

    // Around 255 overflow boundary + 266 (255 + ESCAPE_BYTE = 255 + 11!)
    EXPECT(checkExactMatchLen(254, MIN_SKIP_BYTES, true));
    EXPECT(checkExactMatchLen(255, MIN_SKIP_BYTES, true));
    EXPECT(checkExactMatchLen(256, MIN_SKIP_BYTES, true));
    EXPECT(checkExactMatchLen(255 + ESCAPE_BYTE, MIN_SKIP_BYTES, true));
    EXPECT(checkExactMatchLen(510, MIN_SKIP_BYTES, true));
    EXPECT(checkExactMatchLen(510 + ESCAPE_BYTE, MIN_SKIP_BYTES, true));
    EXPECT(checkExactMatchLen(1000, MIN_SKIP_BYTES, true));

    // With skipSize = 40 (bzip3 default)
    EXPECT(checkExactMatchLen(39, 40, false));
    EXPECT(checkExactMatchLen(40, 40, true));
    EXPECT(checkExactMatchLen(300, 40, true));
    return true;
}

// ============================================================================
//  5. Overlapping matches & periodic patterns
// ============================================================================

static bool testOverlappingMatches(void) {
    // Period 1
    unsigned char* run1 = malloc(5000);
    memset(run1, 'A', 5000);
    unsigned int c1 = 0;
    EXPECT(roundTrip(run1, 5000, 4, MIN_SKIP_BYTES, &c1));
    EXPECT(c1 < 100);
    free(run1);

    // Period 4 ("abcdabcd...")
    unsigned char* run4 = malloc(4000);
    for (unsigned int i = 0; i < 4000; i++)
        run4[i] = (unsigned char)('a' + (i % 4));
    unsigned int c4 = 0;
    EXPECT(roundTrip(run4, 4000, 4, MIN_SKIP_BYTES, &c4));
    EXPECT(c4 < 100);
    free(run4);

    // Period 7
    unsigned char* run7 = malloc(5000);
    for (unsigned int i = 0; i < 5000; i++)
        run7[i] = (unsigned char)('0' + (i % 7));
    unsigned int c7 = 0;
    EXPECT(roundTrip(run7, 5000, 4, MIN_SKIP_BYTES, &c7));
    EXPECT(c7 < 100);
    free(run7);

    return true;
}

// ============================================================================
//  6. All sequenceSize values (2 .. 8) & context rebuild after matches
// ============================================================================

static bool testAllSequenceSizes(void) {
    unsigned int n = 4096;
    unsigned char* buf = malloc(n);
    // Build structured repeating paragraphs with occasional edits
    const char* chunk =
        "The quick brown fox jumps over the lazy dog 0123456789! \x0B\xFF\x00 ";
    unsigned int clen = (unsigned int)strlen(chunk);
    for (unsigned int i = 0; i < n; i++) {
        buf[i] = (unsigned char)chunk[i % clen];
        if (i % 257 == 0) buf[i] ^= 0x55;
    }

    for (unsigned char seq = MIN_SEQUENCE_SIZE; seq <= MAX_SEQUENCE_SIZE;
         seq++) {
        unsigned int compSize = 0;
        if (!roundTrip(buf, n, seq, MIN_SKIP_BYTES, &compSize)) {
            printf("    failed for sequenceSize=%u\n", seq);
            free(buf);
            return false;
        }
    }
    free(buf);
    return true;
}

// ============================================================================
//  7. Binary (all 256 byte values), random, and synthetic phrase repeats
// ============================================================================

static bool testAll256SymbolsRepeated(void) {
    unsigned int n = 256 * 50;
    unsigned char* buf = malloc(n);
    for (unsigned int i = 0; i < n; i++) buf[i] = (unsigned char)(i % 256);

    unsigned int compSize = 0;
    bool ok = roundTrip(buf, n, 4, 40, &compSize);
    free(buf);
    EXPECT(ok);
    EXPECT(compSize < 1000);
    return true;
}

static bool testRandomBinary(void) {
    unsigned int n = 50000;
    unsigned char* buf = malloc(n);
    rngState = 98765;
    for (unsigned int i = 0; i < n; i++) buf[i] = (unsigned char)rng();

    bool ok = roundTrip(buf, n, 4, 40, NULL);
    free(buf);
    EXPECT(ok);
    return true;
}

static bool testRandomRepeatedPhrases(void) {
    unsigned int n = 100000;
    unsigned char* buf = malloc(n);
    rngState = 424242;

    // Generate 16 distinct 120-byte phrases and assemble them randomly
    unsigned char phrases[16][120];
    for (int p = 0; p < 16; p++) {
        for (int j = 0; j < 120; j++) phrases[p][j] = (unsigned char)rng();
    }

    unsigned int pos = 0;
    while (pos < n) {
        int p = rng() % 16;
        unsigned int len = 50 + (rng() % 70);
        if (pos + len > n) len = n - pos;
        memcpy(buf + pos, phrases[p], len);
        pos += len;
    }

    unsigned int compSize = 0;
    bool ok = roundTrip(buf, n, 4, 40, &compSize);
    free(buf);
    EXPECT(ok);
    EXPECT(compSize < n / 2);
    return true;
}

static bool testCapacityOverflow(void) {
    unsigned int outSize = 0;

    // 1. Short input (< seqSize) exceeding capacity
    unsigned char small[] = {'a', 'b', 'c'};
    unsigned char tinyOut[2];
    EXPECT(LZPencode(small, tinyOut, 3, &outSize, 2, 4, MIN_SKIP_BYTES) ==
           resultBigger);
    EXPECT(outSize == 0);

    // 2. Initial sequenceSize bytes exceeding capacity
    unsigned char in16[16];
    for (int i = 0; i < 16; i++) in16[i] = (unsigned char)('a' + i);
    EXPECT(LZPencode(in16, tinyOut, 16, &outSize, 3, 4, MIN_SKIP_BYTES) ==
           resultBigger);
    EXPECT(outSize == 0);

    // 3. Random incompressible data with capacity == inputSize - 1
    unsigned int n = 4096;
    unsigned char* rnd = malloc(n);
    unsigned char* buf = malloc(n);
    rngState = 7777;
    for (unsigned int i = 0; i < n; i++) rnd[i] = (unsigned char)rng();
    EXPECT(LZPencode(rnd, buf, n, &outSize, n - 1, 4, MIN_SKIP_BYTES) ==
           resultBigger);
    EXPECT(outSize == 0);
    free(rnd);
    free(buf);

    // 4. Exact boundary on compressible input: exactSize succeeds, exactSize-1
    // returns resultBigger
    unsigned char phrase[200];
    for (int i = 0; i < 200; i++) phrase[i] = (unsigned char)('A' + (i % 20));
    unsigned char outFull[400];
    unsigned int exactSize = 0;
    EXPECT(LZPencode(phrase, outFull, sizeof(phrase), &exactSize,
                     sizeof(outFull), 4, MIN_SKIP_BYTES) == success);
    EXPECT(exactSize < sizeof(phrase));

    unsigned char* exactBuf = malloc(exactSize);
    unsigned int checkSize = 0;
    EXPECT(LZPencode(phrase, exactBuf, sizeof(phrase), &checkSize, exactSize, 4,
                     MIN_SKIP_BYTES) == success);
    EXPECT(checkSize == exactSize);
    EXPECT(LZPencode(phrase, exactBuf, sizeof(phrase), &checkSize,
                     exactSize - 1, 4, MIN_SKIP_BYTES) == resultBigger);
    EXPECT(checkSize == 0);
    free(exactBuf);

    // 5. Overflow right on a 2-byte ESCAPE_BYTE literal
    unsigned char escIn[] = {'a', 'b', 'c', 'd', ESCAPE_BYTE};
    unsigned char escOut[5];
    EXPECT(LZPencode(escIn, escOut, sizeof(escIn), &outSize, 5, 4,
                     MIN_SKIP_BYTES) == resultBigger);
    EXPECT(outSize == 0);

    return true;
}

// ============================================================================
//  8. Corrupted input handling in LZPdecode
// ============================================================================

static bool testCorruptedDecode(void) {
    unsigned char out[256];
    unsigned int outSize = 0;

    // Trailing lone ESCAPE_BYTE
    unsigned char truncEsc[] = {'a', 'b', 'c', 'd', ESCAPE_BYTE};
    EXPECT(LZPdecode(truncEsc, out, sizeof(truncEsc), &outSize, 4, 16) ==
           corruptedData);

    // Match token when prevPos == 0 (never seen context before)
    unsigned char badMatch[] = {'a', 'b', 'c', 'd', 'e', ESCAPE_BYTE, 20};
    EXPECT(LZPdecode(badMatch, out, sizeof(badMatch), &outSize, 4, 64) ==
           corruptedData);

    // Match length below MIN_SKIP_BYTES (0 or 5) -> corrupted
    unsigned char zeroMatch[] = {
        'a', 'b', 'c', 'd', 'e', 'a', 'b', 'c', 'd', ESCAPE_BYTE, 0};
    EXPECT(LZPdecode(zeroMatch, out, sizeof(zeroMatch), &outSize, 4, 9) ==
           corruptedData);
    unsigned char tinyMatch[] = {
        'a', 'b', 'c', 'd', 'e', 'a', 'b', 'c', 'd', ESCAPE_BYTE, 5};
    EXPECT(LZPdecode(tinyMatch, out, sizeof(tinyMatch), &outSize, 4, 14) ==
           corruptedData);

    // Back-to-back match tokens without literal between them (prevPos reset)
    unsigned char dblMatch[] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h',
                                'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p',
                                'a', 'b', 'c', 'd', ESCAPE_BYTE, 12,
                                ESCAPE_BYTE, 12};
    EXPECT(LZPdecode(dblMatch, out, sizeof(dblMatch), &outSize, 4, 44) ==
           corruptedData);

    // inputSize < sequenceSize with mismatched expectedOutputSize
    unsigned char tinyIn[] = {'a', 'b'};
    EXPECT(LZPdecode(tinyIn, out, 2, &outSize, 4, 3) == corruptedData);

    // sequenceSize > expectedOutputSize
    unsigned char seqTooBig[] = {'a', 'b', 'c', 'd'};
    EXPECT(LZPdecode(seqTooBig, out, 4, &outSize, 4, 3) == corruptedData);

    // Truncated overflow chain after valid repeated context:
    // "abcd" -> hash("abcd")=4; "e" -> hash("bcde")=5; "abcd" -> prevPos=4;
    // then ESCAPE_BYTE, ESCAPE_OVERFLOW (missing terminating byte)
    unsigned char truncOverflow[] = {
        'a', 'b', 'c', 'd', 'e', 'a', 'b', 'c', 'd', ESCAPE_BYTE,
        ESCAPE_OVERFLOW};
    EXPECT(LZPdecode(truncOverflow, out, sizeof(truncOverflow), &outSize, 4,
                     256) == corruptedData);

    // Match length exceeds expectedOutputSize (buffer overflow guard)
    unsigned char matchOverflow[] = {
        'a', 'b', 'c', 'd', 'e', 'a', 'b', 'c', 'd', ESCAPE_BYTE, 50};
    EXPECT(LZPdecode(matchOverflow, out, sizeof(matchOverflow), &outSize, 4,
                     20) == corruptedData);

    // Overflow chain (0xFF) exceeds expectedOutputSize
    unsigned char chainOverflow[] = {
        'a', 'b', 'c', 'd', 'e', 'a', 'b', 'c', 'd', ESCAPE_BYTE,
        ESCAPE_OVERFLOW, 1};
    EXPECT(LZPdecode(chainOverflow, out, sizeof(chainOverflow), &outSize, 4,
                     100) == corruptedData);

    // Literal bytes exceed expectedOutputSize
    unsigned char litOverflow[] = {'a', 'b', 'c', 'd', 'e', 'f'};
    EXPECT(LZPdecode(litOverflow, out, sizeof(litOverflow), &outSize, 4, 5) ==
           corruptedData);

    // Decoded size smaller than expectedOutputSize
    EXPECT(LZPdecode(litOverflow, out, sizeof(litOverflow), &outSize, 4, 10) ==
           corruptedData);

    return true;
}

static bool testMatchAtExactEndAndMaxSkip(void) {
    // Match terminating at the exact end of input (no trailing byte) across
    // boundary lengths, plus immediately followed by ESCAPE_BYTE, plus max
    // skipBytesSize == 255.
    unsigned int lens[] = {12, 20, 254, 255, 256, 255 + ESCAPE_BYTE, 510, 511};
    for (unsigned int k = 0; k < sizeof(lens) / sizeof(lens[0]); k++) {
        unsigned int mlen = lens[k];
        unsigned int total = 4 + mlen + 1 + 4 + mlen;
        unsigned char* buf = malloc(total + 1);
        unsigned int p = 0;
        memcpy(buf + p, "WXYZ", 4);
        p += 4;
        for (unsigned int i = 0; i < mlen; i++)
            buf[p++] = (unsigned char)('0' + (i % 67));
        buf[p++] = '!';
        memcpy(buf + p, "WXYZ", 4);
        p += 4;
        for (unsigned int i = 0; i < mlen; i++)
            buf[p++] = (unsigned char)('0' + (i % 67));

        unsigned int compSize = 0;
        bool ok = roundTrip(buf, total, 4, MIN_SKIP_BYTES, &compSize);
        if (!ok || !(compSize < total)) {
            free(buf);
            return false;
        }
        // Now append ESCAPE_BYTE immediately after match
        buf[total] = ESCAPE_BYTE;
        ok = roundTrip(buf, total + 1, 4, MIN_SKIP_BYTES, NULL);
        free(buf);
        if (!ok) return false;
    }

    // skipBytesSize == 255 (UCHAR_MAX)
    EXPECT(checkExactMatchLen(254, UCHAR_MAX, false));
    EXPECT(checkExactMatchLen(255, UCHAR_MAX, true));
    EXPECT(checkExactMatchLen(510, UCHAR_MAX, true));
    return true;
}

static bool testEscapeInInitialHeaderAndBackToBackMatches(void) {
    // Initial sequenceSize bytes are all ESCAPE_BYTE, followed by repeated
    // phrases that trigger consecutive matches separated by single literals.
    unsigned char buf[600];
    unsigned int p = 0;
    for (int i = 0; i < 4; i++) buf[p++] = ESCAPE_BYTE;
    for (int rep = 0; rep < 3; rep++) {
        for (int i = 0; i < 30; i++) buf[p++] = (unsigned char)('A' + (i % 20));
        buf[p++] = ESCAPE_BYTE;
        for (int i = 0; i < 30; i++) buf[p++] = (unsigned char)('a' + (i % 20));
    }
    unsigned int compSize = 0;
    EXPECT(roundTrip(buf, p, 4, MIN_SKIP_BYTES, &compSize));
    EXPECT(compSize < p);
    return true;
}

// ============================================================================
//  9. Real corpus files round-trip
// ============================================================================

static bool testCorpusFile(const char* path, unsigned char seqSize,
                           unsigned char skipSize) {
    FILE* f = fopen(path, "rb");
    if (!f) {
        printf("    could not open %s\n", path);
        return false;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char* buf = malloc((size_t)sz);
    if (!buf) {
        fclose(f);
        return false;
    }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (rd != (size_t)sz) {
        free(buf);
        return false;
    }

    unsigned int compSize = 0;
    bool ok = roundTrip(buf, (unsigned int)sz, seqSize, skipSize, &compSize);
    if (ok) {
        printf("    [info] %s: %ld -> %u bytes (%.2f%%)\n", path, sz, compSize,
               (double)compSize / (double)sz * 100.0);
    }
    free(buf);
    return ok;
}

static bool testCorpusBible(void) {
    return testCorpusFile("test suites/bible.txt", 4, 40);
}

static bool testCorpusWorld192(void) {
    return testCorpusFile("test suites/world192.txt", 4, 40);
}

static bool testCorpusPic(void) {
    return testCorpusFile("test suites/pic", 4, 40);
}

static bool testCorpusEcoli(void) {
    return testCorpusFile("test suites/E.coli", 4, 40);
}

// ============================================================================
//  Runner
// ============================================================================

int main(void) {
    testEntry tests[] = {
        {"Config errors (invalid seqSize / skipSize)", testConfigErrors},
        {"Small & empty inputs (0..20 B, seq 2/4/8)", testSmallSizes},
        {"All ESCAPE_BYTE (0x0B) runs", testAllEscapeBytes},
        {"ESCAPE_BYTE immediately triggering a match",
         testEscapeByteTriggeringMatch},
        {"ESCAPE_BYTE at end of input", testEscapeByteAtEnd},
        {"Exact match length boundaries (11..1000, incl. 255+0x0B)",
         testMatchLengthBoundaries},
        {"Overlapping matches (periods 1, 4, 7)", testOverlappingMatches},
        {"All sequence sizes (2..8) + context rebuild", testAllSequenceSizes},
        {"All 256 byte values repeated 50x", testAll256SymbolsRepeated},
        {"50 KB random binary data", testRandomBinary},
        {"100 KB random repeated phrases", testRandomRepeatedPhrases},
        {"Capacity overflow -> resultBigger (exact boundaries)",
         testCapacityOverflow},
        {"Corrupted input detection in LZPdecode", testCorruptedDecode},
        {"Match at exact EOF, trailing ESCAPE_BYTE & skipSize=255",
         testMatchAtExactEndAndMaxSkip},
        {"ESCAPE_BYTE in initial header & back-to-back matches",
         testEscapeInInitialHeaderAndBackToBackMatches},
        {"Corpus round-trip: bible.txt", testCorpusBible},
        {"Corpus round-trip: world192.txt", testCorpusWorld192},
        {"Corpus round-trip: pic", testCorpusPic},
        {"Corpus round-trip: E.coli", testCorpusEcoli},
    };

    int n = (int)(sizeof(tests) / sizeof(tests[0]));
    int passes = 0;
    int fails = 0;

    for (int i = 0; i < n; i++) {
        if (tests[i].fn()) {
            printf("PASS: %s\n", tests[i].name);
            passes++;
        } else {
            printf("FAIL: %s\n", tests[i].name);
            fails++;
        }
    }

    printf("\nTests completed, PASSES: %d, FAILS: %d\n", passes, fails);
    return fails == 0 ? 0 : 1;
}
