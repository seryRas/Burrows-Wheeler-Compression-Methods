#include "../mtf.h"
#include "test-common.h"

// AI GENERATED FILE
#define IN_USE_MAP_SIZE 32
#define ALPHABET_SIZE 256

static unsigned int buildDict(const unsigned char* inUseMap,
                              unsigned char* dict) {
    unsigned int size = 0;
    for (unsigned int i = 0; i < ALPHABET_SIZE; i++) {
        if (inUseMap[i / 8] & (1 << (i % 8))) dict[size++] = (unsigned char)i;
    }
    return size;
}

// ============================================================================
//  MTF tests
// ============================================================================

static bool mtfEncBanana(void) {
    unsigned char dict[] = {'a', 'b', 'n'};
    unsigned char out[6];
    EXPECT(MTFencode((unsigned char*)"banana", 6, out, dict, 3) == success);
    const unsigned char exp[] = {1, 1, 2, 1, 1, 1};
    EXPECT(bytesMatch(out, 6, exp, 6));
    // Final dictionary state: last symbol 'a' at front.
    EXPECT(dict[0] == 'a' && dict[1] == 'n' && dict[2] == 'b');
    return true;
}

static bool mtfDecBanana(void) {
    unsigned char dict[] = {'a', 'b', 'n'};
    const unsigned char in[] = {1, 1, 2, 1, 1, 1};
    unsigned char out[6];
    EXPECT(MTFdecode((unsigned char*)in, 6, out, dict, 3) == success);
    return bytesMatch(out, 6, (const unsigned char*)"banana", 6);
}

static bool mtfEncRepeatsBecomeZeros(void) {
    unsigned char dict[] = {'a', 'b'};
    unsigned char out[5];
    EXPECT(MTFencode((unsigned char*)"bbbbb", 5, out, dict, 2) == success);
    const unsigned char exp[] = {1, 0, 0, 0, 0};
    return bytesMatch(out, 5, exp, 5);
}

static bool mtfEncFirstAndLastOf256(void) {
    unsigned char dict[256];
    for (int i = 0; i < 256; i++) dict[i] = (unsigned char)i;
    const unsigned char in[] = {255, 255, 0, 255};
    unsigned char out[4];
    EXPECT(MTFencode((unsigned char*)in, 4, out, dict, 256) == success);
    const unsigned char exp[] = {255, 0, 1, 1};
    return bytesMatch(out, 4, exp, 4);
}

static bool mtfEncSingleEntryDict(void) {
    unsigned char dict[] = {'z'};
    unsigned char out[4];
    EXPECT(MTFencode((unsigned char*)"zzzz", 4, out, dict, 1) == success);
    const unsigned char exp[] = {0, 0, 0, 0};
    return bytesMatch(out, 4, exp, 4);
}

static bool mtfEncSymbolMissing(void) {
    unsigned char dict[] = {'a', 'b'};
    unsigned char out[3];
    EXPECT(MTFencode((unsigned char*)"abc", 3, out, dict, 2) == generalError);
    return true;
}

static bool mtfEncEmptyDict(void) {
    unsigned char dict[1] = {0};
    unsigned char out[1];
    EXPECT(MTFencode((unsigned char*)"a", 1, out, dict, 0) == generalError);
    return true;
}

static bool mtfEncEmptyInput(void) {
    unsigned char dict[] = {'a'};
    unsigned char out[1];
    EXPECT(MTFencode((unsigned char*)"", 0, out, dict, 1) == success);
    EXPECT(dict[0] == 'a');
    return true;
}

static bool mtfDecIndexOutOfRange(void) {
    unsigned char dict[] = {'a', 'b', 'c'};
    const unsigned char in[] = {0, 1, 3};
    unsigned char out[3];
    EXPECT(MTFdecode((unsigned char*)in, 3, out, dict, 3) == corruptedData);
    return true;
}

static bool mtfRtRandomFullDict(void) {
    unsigned int n = 10000;
    unsigned char* in = malloc(n);
    unsigned char* enc = malloc(n);
    unsigned char* dec = malloc(n);
    fillRandom(in, n);
    unsigned char d1[256], d2[256];
    for (int i = 0; i < 256; i++) d1[i] = d2[i] = (unsigned char)i;
    bool ok = MTFencode(in, n, enc, d1, 256) == success &&
              MTFdecode(enc, n, dec, d2, 256) == success &&
              bytesMatch(dec, n, in, n);
    free(in);
    free(enc);
    free(dec);
    return ok;
}

static bool mtfRtSparseDict(void) {
    unsigned int n = 5000;
    unsigned char* in = malloc(n);
    unsigned char* enc = malloc(n);
    unsigned char* dec = malloc(n);
    unsigned char map[IN_USE_MAP_SIZE] = {0};
    const unsigned char alphabet[] = {3, 'e', 'q', 200, 255};
    for (unsigned int i = 0; i < n; i++) {
        in[i] = alphabet[rng() % 5];
        map[in[i] / 8] |= (unsigned char)(1 << (in[i] % 8));
    }
    unsigned char d1[256], d2[256];
    unsigned int s1 = buildDict(map, d1), s2 = buildDict(map, d2);
    bool ok = s1 == 5 && MTFencode(in, n, enc, d1, s1) == success;
    for (unsigned int i = 0; ok && i < n; i++) ok = enc[i] < s1;
    ok = ok && MTFdecode(enc, n, dec, d2, s2) == success &&
         bytesMatch(dec, n, in, n);
    free(in);
    free(enc);
    free(dec);
    return ok;
}

static bool mtfDecEmptyInputAndEmptyDict(void) {
    unsigned char dict[] = {'a'};
    unsigned char out[1];
    EXPECT(MTFdecode((unsigned char*)"", 0, out, dict, 1) == success);
    EXPECT(MTFdecode((unsigned char*)"", 0, out, dict, 0) == success);
    const unsigned char in[] = {0};
    EXPECT(MTFdecode((unsigned char*)in, 1, out, dict, 0) == corruptedData);
    return true;
}

static bool mtfWorstCaseAll256Reverse(void) {
    // Accessing the last element of a 256-entry dict 256 times in a row emits
    // index 255 every time, then reverses the dictionary.
    unsigned char in[512];
    for (int i = 0; i < 256; i++) in[i] = (unsigned char)(255 - i);
    for (int i = 0; i < 256; i++) in[256 + i] = (unsigned char)i;

    unsigned char d1[256], d2[256];
    for (int i = 0; i < 256; i++) d1[i] = d2[i] = (unsigned char)i;

    unsigned char enc[512], dec[512];
    EXPECT(MTFencode(in, 512, enc, d1, 256) == success);
    for (int i = 0; i < 256; i++) EXPECT(enc[i] == 255);
    EXPECT(MTFdecode(enc, 512, dec, d2, 256) == success);
    return bytesMatch(dec, 512, in, 512);
}

static bool mtfDecBoundary255With255Dict(void) {
    unsigned char dict[255];
    for (int i = 0; i < 255; i++) dict[i] = (unsigned char)i;
    const unsigned char in[] = {254, 255};
    unsigned char out[2];
    EXPECT(MTFdecode((unsigned char*)in, 2, out, dict, 255) == corruptedData);

    // dictionarySize > 256 -> configError
    unsigned char bigDict[257] = {0};
    EXPECT(MTFencode((unsigned char*)in, 2, out, bigDict, 257) == configError);
    EXPECT(MTFdecode((unsigned char*)in, 2, out, bigDict, 257) == configError);
    return true;
}

// ============================================================================

static const testEntry tests[] = {
    {"MTFencode: banana known vector", mtfEncBanana},
    {"MTFdecode: banana known vector", mtfDecBanana},
    {"MTFencode: repeats become zeros", mtfEncRepeatsBecomeZeros},
    {"MTFencode: first/last of 256 dictionary", mtfEncFirstAndLastOf256},
    {"MTFencode: single entry dictionary", mtfEncSingleEntryDict},
    {"MTFencode: symbol missing from dictionary", mtfEncSymbolMissing},
    {"MTFencode: empty dictionary", mtfEncEmptyDict},
    {"MTFencode: empty input", mtfEncEmptyInput},
    {"MTFdecode: index out of range", mtfDecIndexOutOfRange},
    {"MTF round trip: random, full dictionary", mtfRtRandomFullDict},
    {"MTF round trip: sparse dictionary from inUseMap", mtfRtSparseDict},
    {"MTFdecode: empty input and empty dictionary",
     mtfDecEmptyInputAndEmptyDict},
    {"MTF round trip: worst-case 256 reverse sweep",
     mtfWorstCaseAll256Reverse},
    {"MTFdecode: index 255 out of range for 255-entry dict",
     mtfDecBoundary255With255Dict},
};

int main(void) {
    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
