#include "../huffmanEncoding.h"
#include "test-common.h"

// AI GENERATED FILE
// ============================================================================
//  Huffman unit & edgecase tests
// ============================================================================

static bool huffRoundTrip(const unsigned char* in, unsigned int n) {
    if (n == 0) return true;
    unsigned int freq[ALPHABET_SIZE] = {0};
    for (unsigned int i = 0; i < n; i++) freq[in[i]]++;

    unsigned char* enc = NULL;
    unsigned int encN = 0;
    EXPECT(huffmanEncode(freq, (unsigned char*)in, &enc, n, &encN) == success);
    EXPECT(enc != NULL);
    EXPECT(encN >= HUFFMAN_HEADER);

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(huffmanDecode(enc, encN, &dec, &decN, n) == success);
    EXPECT(decN == n);
    bool ok = bytesMatch(dec, decN, in, n);
    free(enc);
    free(dec);
    return ok;
}

static bool huffRtSingle(void) {
    const unsigned char in[] = {'X'};
    return huffRoundTrip(in, 1);
}

static bool huffRtAllSame(void) {
    unsigned char* in = makeRun('A', 5000);
    bool ok = huffRoundTrip(in, 5000);
    free(in);
    return ok;
}

static bool huffRtAllZeros(void) {
    unsigned char* in = makeRun(0, 10000);
    bool ok = huffRoundTrip(in, 10000);
    free(in);
    return ok;
}

static bool huffRtAll256(void) {
    unsigned char in[256];
    for (int i = 0; i < 256; i++) in[i] = (unsigned char)i;
    return huffRoundTrip(in, 256);
}

static bool huffRtSkewedFibonacci(void) {
    unsigned int n = 5000;
    unsigned char* in = malloc(n);
    unsigned int idx = 0;
    for (int i = 0; i < 4000 && idx < n; i++) in[idx++] = 0;
    for (int i = 0; i < 500 && idx < n; i++) in[idx++] = 1;
    for (int i = 0; i < 200 && idx < n; i++) in[idx++] = 2;
    for (int i = 0; i < 100 && idx < n; i++) in[idx++] = 3;
    while (idx < n) in[idx++] = (unsigned char)(rng() % 20 + 4);
    bool ok = huffRoundTrip(in, n);
    free(in);
    return ok;
}

static bool huffRtRandom(void) {
    unsigned int n = 20000;
    unsigned char* in = malloc(n);
    fillRandom(in, n);
    bool ok = huffRoundTrip(in, n);
    free(in);
    return ok;
}

static bool huffDecZeroExpectedSize(void) {
    unsigned char* dec = (unsigned char*)1;
    unsigned int decN = 1;
    unsigned char dummy[HUFFMAN_HEADER] = {0};
    EXPECT(huffmanDecode(dummy, HUFFMAN_HEADER, &dec, &decN, 0) == success);
    EXPECT(dec == NULL && decN == 0);
    return true;
}

static bool huffDecTruncatedHeader(void) {
    unsigned char shortIn[10] = {0};
    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(huffmanDecode(shortIn, 10, &dec, &decN, 10) == corruptedData);
    EXPECT(dec == NULL && decN == 0);
    return true;
}

static bool huffDecDepthTooLarge(void) {
    unsigned char in[HUFFMAN_HEADER + 10] = {0};
    in[0] = 16;
    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(huffmanDecode(in, sizeof(in), &dec, &decN, 10) == corruptedData);
    EXPECT(dec == NULL && decN == 0);
    return true;
}

static bool huffDecZeroActiveSymbols(void) {
    unsigned char in[HUFFMAN_HEADER + 10] = {0};
    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(huffmanDecode(in, sizeof(in), &dec, &decN, 10) == corruptedData);
    EXPECT(dec == NULL && decN == 0);
    return true;
}

static bool huffEncEmptyAndNullFreqMap(void) {
    unsigned char* enc = (unsigned char*)1;
    unsigned int encN = 99;
    EXPECT(huffmanEncode(NULL, NULL, &enc, 0, &encN) == success);
    EXPECT(enc == NULL && encN == 0);

    // NULL frequencyMap auto-counts frequencies
    const char* msg = "Auto frequency map test with repeated letters aaaaaabbb!";
    unsigned int n = (unsigned int)strlen(msg);
    EXPECT(huffmanEncode(NULL, (unsigned char*)msg, &enc, n, &encN) == success);
    EXPECT(enc != NULL && encN >= HUFFMAN_HEADER);

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(huffmanDecode(enc, encN, &dec, &decN, n) == success);
    bool ok = bytesMatch(dec, decN, (const unsigned char*)msg, n);
    free(enc);
    free(dec);
    return ok;
}

static bool huffRtTrueDepthOverflowFibonacci(void) {
    // True Fibonacci frequencies for 22 symbols force an unconstrained Huffman
    // tree of depth 21 (> MAX_DEPTH = 15), triggering multiple halving rounds.
    unsigned int fib[22];
    fib[0] = 1;
    fib[1] = 1;
    unsigned int total = 2;
    for (int i = 2; i < 22; i++) {
        fib[i] = fib[i - 1] + fib[i - 2];
        total += fib[i];
    }

    unsigned char* in = malloc(total);
    EXPECT(in != NULL);
    unsigned int pos = 0;
    unsigned int freq[ALPHABET_SIZE] = {0};
    unsigned int freqOrig[ALPHABET_SIZE] = {0};
    for (int s = 0; s < 22; s++) {
        memset(in + pos, (unsigned char)(s * 11), fib[s]);
        pos += fib[s];
        freq[s * 11] = fib[s];
        freqOrig[s * 11] = fib[s];
    }

    unsigned char* enc = NULL;
    unsigned int encN = 0;
    EXPECT(huffmanEncode(freq, in, &enc, total, &encN) == success);
    // Caller's frequencyMap must not be mutated during depth limiting!
    EXPECT(memcmp(freq, freqOrig, sizeof(freq)) == 0);
    // All emitted header lengths must be <= MAX_DEPTH
    for (int i = 0; i < ALPHABET_SIZE; i++) {
        EXPECT(enc[i] <= MAX_DEPTH);
    }

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(huffmanDecode(enc, encN, &dec, &decN, total) == success);
    bool ok = bytesMatch(dec, decN, in, total);
    free(enc);
    free(dec);
    free(in);
    return ok;
}

static bool huffRtAll256EqualDepth8(void) {
    // All 256 symbols with identical frequency -> depthCounts[8] == 256
    // (would overflow uint8 depthCounts to 0!).
    unsigned int reps = 20;
    unsigned int n = ALPHABET_SIZE * reps;
    unsigned char* in = malloc(n);
    EXPECT(in != NULL);
    for (unsigned int i = 0; i < n; i++) in[i] = (unsigned char)(i % 256);

    unsigned char* enc = NULL;
    unsigned int encN = 0;
    EXPECT(huffmanEncode(NULL, in, &enc, n, &encN) == success);
    for (int i = 0; i < ALPHABET_SIZE; i++) EXPECT(enc[i] == 8);
    EXPECT(encN == HUFFMAN_HEADER + n);

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(huffmanDecode(enc, encN, &dec, &decN, n) == success);
    bool ok = bytesMatch(dec, decN, in, n);
    free(enc);
    free(dec);
    free(in);
    return ok;
}

static bool huffRtBitFlushBoundaries(void) {
    // Test lengths 1..65 across 2-, 3-, and 5-symbol inputs to hit every
    // final-byte bit alignment (0..7 leftover flush bits).
    unsigned char buf[65];
    unsigned int alphabets[] = {2, 3, 5};
    for (int a = 0; a < 3; a++) {
        for (unsigned int n = 1; n <= 65; n++) {
            for (unsigned int i = 0; i < n; i++) {
                buf[i] = (unsigned char)(i % alphabets[a]);
            }
            if (!huffRoundTrip(buf, n)) {
                printf("    failed at alphabet=%u n=%u\n", alphabets[a], n);
                return false;
            }
        }
    }
    return true;
}

static bool huffEncMismatchedFreqMap(void) {
    unsigned char in[] = {'A', 'B', 'C', 'A'};
    unsigned int zeroFreq[ALPHABET_SIZE] = {0};
    unsigned char* enc = NULL;
    unsigned int encN = 0;
    EXPECT(huffmanEncode(zeroFreq, in, &enc, 4, &encN) == configError);
    EXPECT(enc == NULL && encN == 0);

    // Same total count (4), but wrong symbols ('C' missing -> length 0)
    unsigned int badFreq[ALPHABET_SIZE] = {0};
    badFreq['A'] = 2;
    badFreq['B'] = 2;
    EXPECT(huffmanEncode(badFreq, in, &enc, 4, &encN) == configError);
    EXPECT(enc == NULL && encN == 0);
    return true;
}

static bool huffDecCorruptedTablesAndStreams(void) {
    unsigned char* dec = NULL;
    unsigned int decN = 0;

    // 1. Oversubscribed table: 3 symbols with length 1 (Kraft sum = 1.5 > 1)
    unsigned char oversub3[HUFFMAN_HEADER + 16] = {0};
    oversub3[0] = 1;
    oversub3[1] = 1;
    oversub3[2] = 1;
    EXPECT(huffmanDecode(oversub3, sizeof(oversub3), &dec, &decN, 10) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 2. Massively oversubscribed: all 256 symbols with length 1
    unsigned char oversub256[HUFFMAN_HEADER + 16];
    memset(oversub256, 1, HUFFMAN_HEADER);
    memset(oversub256 + HUFFMAN_HEADER, 0, 16);
    EXPECT(huffmanDecode(oversub256, sizeof(oversub256), &dec, &decN, 10) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 3. Undersubscribed / incomplete table: 2 symbols with length 2 (sum 0.5)
    unsigned char undersub[HUFFMAN_HEADER + 16] = {0};
    undersub['A'] = 2;
    undersub['B'] = 2;
    EXPECT(huffmanDecode(undersub, sizeof(undersub), &dec, &decN, 10) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 4. Valid 2-symbol header with 0-byte bitstream (inputSize == HEADER)
    unsigned char zeroPayload[HUFFMAN_HEADER] = {0};
    zeroPayload['A'] = 1;
    zeroPayload['B'] = 1;
    EXPECT(huffmanDecode(zeroPayload, HUFFMAN_HEADER, &dec, &decN, 1) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 5. Truncated bitstream payload on a valid multi-symbol encoding
    unsigned char data[200];
    for (int i = 0; i < 200; i++) data[i] = (unsigned char)('A' + (i % 4));
    unsigned char* enc = NULL;
    unsigned int encN = 0;
    EXPECT(huffmanEncode(NULL, data, &enc, sizeof(data), &encN) == success);
    EXPECT(encN > HUFFMAN_HEADER + 4);
    EXPECT(huffmanDecode(enc, encN - 1, &dec, &decN, sizeof(data)) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);
    EXPECT(huffmanDecode(enc, HUFFMAN_HEADER + 1, &dec, &decN, sizeof(data)) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);
    free(enc);

    // 6. Single-symbol header with invalid length != 1, truncated, or extra byte
    unsigned char badSingle[HUFFMAN_HEADER + 4] = {0};
    badSingle['Z'] = 2;
    EXPECT(huffmanDecode(badSingle, sizeof(badSingle), &dec, &decN, 10) ==
           corruptedData);
    badSingle['Z'] = 1;
    EXPECT(huffmanDecode(badSingle, HUFFMAN_HEADER, &dec, &decN, 10) ==
           corruptedData);
    // Single-symbol 10 bytes needs ceil(10/8) = 2 payload bytes; 4 bytes has trailing garbage
    EXPECT(huffmanDecode(badSingle, sizeof(badSingle), &dec, &decN, 10) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 7. Trailing extra garbage byte appended to valid multi-symbol encoding
    unsigned char* enc2 = NULL;
    unsigned int enc2N = 0;
    EXPECT(huffmanEncode(NULL, data, &enc2, sizeof(data), &enc2N) == success);
    unsigned char* withGarbage = malloc(enc2N + 1);
    memcpy(withGarbage, enc2, enc2N);
    withGarbage[enc2N] = 0xAA;
    EXPECT(huffmanDecode(withGarbage, enc2N + 1, &dec, &decN, sizeof(data)) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);
    free(withGarbage);
    free(enc2);

    return true;
}

// ============================================================================

static const testEntry tests[] = {
    {"Huffman round trip: single byte", huffRtSingle},
    {"Huffman round trip: 5k identical bytes", huffRtAllSame},
    {"Huffman round trip: 10k zero bytes", huffRtAllZeros},
    {"Huffman round trip: all 256 symbols", huffRtAll256},
    {"Huffman round trip: skewed Fibonacci distribution",
     huffRtSkewedFibonacci},
    {"Huffman round trip: 20k random bytes", huffRtRandom},
    {"Huffman decode: zero expected size", huffDecZeroExpectedSize},
    {"Huffman decode: truncated header -> corrupted", huffDecTruncatedHeader},
    {"Huffman decode: depth exceeds max -> corrupted", huffDecDepthTooLarge},
    {"Huffman decode: zero active symbols -> corrupted",
     huffDecZeroActiveSymbols},
    {"Huffman encode: empty input and NULL frequencyMap",
     huffEncEmptyAndNullFreqMap},
    {"Huffman round trip: true >15-bit Fibonacci depth limiting",
     huffRtTrueDepthOverflowFibonacci},
    {"Huffman round trip: all 256 symbols equal depth 8",
     huffRtAll256EqualDepth8},
    {"Huffman round trip: bit flush alignments (1..65)",
     huffRtBitFlushBoundaries},
    {"Huffman encode: mismatched/zero frequencyMap -> configError",
     huffEncMismatchedFreqMap},
    {"Huffman decode: oversubscribed, incomplete, 0-payload & truncated",
     huffDecCorruptedTablesAndStreams},
};

int main(void) {
    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
