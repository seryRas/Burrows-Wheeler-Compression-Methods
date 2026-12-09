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
};

int main(void) {
    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
