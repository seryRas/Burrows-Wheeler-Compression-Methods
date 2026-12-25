#include "../arithmeticEncoding.h"
#include "test-common.h"

// AI GENERATED FILE

static bool cmRoundTrip(const unsigned char* input, unsigned int n,
                        uint8_t rate, unsigned int* compSizeOut) {
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    errors st = cmEncode(input, n, &comp, &compN, rate);
    if (st != success) {
        printf("    cmEncode failed with error %d\n", st);
        free(comp);
        return false;
    }

    if (n == 0) {
        bool ok = (comp == NULL && compN == 0);
        free(comp);
        return ok;
    }

    if (compSizeOut) *compSizeOut = compN;

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    st = cmDecode(comp, compN, &dec, &decN, n, rate);
    free(comp);
    if (st != success) {
        printf("    cmDecode failed with error %d\n", st);
        free(dec);
        return false;
    }

    bool ok = bytesMatch(dec, decN, input, n);
    free(dec);
    return ok;
}

static bool testEmptyInput(void) {
    return cmRoundTrip((const unsigned char*)"", 0, CM_DEFAULT_RATE, NULL);
}

static bool testConfigErrors(void) {
    unsigned char d[] = "hello";
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(cmEncode(d, 5, &out, &outN, 0) == configError);
    EXPECT(cmEncode(d, 5, &out, &outN, CM_MAX_RATE + 1) == configError);
    EXPECT(cmDecode(d, 5, &out, &outN, 5, 0) == configError);
    EXPECT(cmDecode(d, 5, &out, &outN, 5, CM_MAX_RATE + 1) == configError);
    return true;
}

static bool testCorruptedDecode(void) {
    unsigned char shortBuf[3] = {1, 2, 3};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(cmDecode(NULL, 10, &out, &outN, 10, CM_DEFAULT_RATE) ==
           corruptedData);
    EXPECT(cmDecode(shortBuf, 3, &out, &outN, 10, CM_DEFAULT_RATE) ==
           corruptedData);

    // Truncated by 1 byte & extended with 1 trailing byte -> corruptedData
    unsigned char d[1000];
    for (int i = 0; i < 1000; i++) d[i] = (unsigned char)('a' + (i % 5));
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(cmEncode(d, sizeof(d), &comp, &compN, CM_DEFAULT_RATE) == success);
    EXPECT(compN > 5);

    EXPECT(cmDecode(comp, compN - 1, &out, &outN, sizeof(d), CM_DEFAULT_RATE) ==
           corruptedData);
    EXPECT(out == NULL && outN == 0);

    unsigned char* ext = malloc(compN + 1);
    memcpy(ext, comp, compN);
    ext[compN] = 0x00;
    EXPECT(cmDecode(ext, compN + 1, &out, &outN, sizeof(d), CM_DEFAULT_RATE) ==
           corruptedData);
    EXPECT(out == NULL && outN == 0);

    free(ext);
    free(comp);
    return true;
}

static bool testUniformRuns(void) {
    unsigned int n = 50000;
    unsigned char* d = makeRun('A', n);
    unsigned int compN = 0;
    bool ok = cmRoundTrip(d, n, CM_DEFAULT_RATE, &compN);
    free(d);
    EXPECT(ok);
    EXPECT(compN < 200);
    return true;
}

static bool testAlternatingAndBwtLike(void) {
    unsigned int n = 40000;
    unsigned char* d = malloc(n);
    EXPECT(d != NULL);
    for (unsigned int i = 0; i < n; i++) {
        if (i < 10000)
            d[i] = (i % 10 == 0) ? 'h' : 't';
        else if (i < 20000)
            d[i] = (i & 1) ? 'a' : 'b';
        else if (i < 30000)
            d[i] = 'e';
        else
            d[i] = (i % 7 == 0) ? ' ' : 'l';
    }
    unsigned int compN = 0;
    bool ok = cmRoundTrip(d, n, CM_DEFAULT_RATE, &compN);
    free(d);
    EXPECT(ok);
    EXPECT(compN < n / 4);
    return true;
}

static bool testAllLearningRates(void) {
    const char* text =
        "Burrows-Wheeler Transform + Context Mixing (Order-0 + Order-1 + SSE)! "
        "tttttttthtttttttttthtttttttt llllll ll lllllllllllll ";
    unsigned int tLen = (unsigned int)strlen(text);
    unsigned int n = tLen * 30;
    unsigned char* d = malloc(n);
    EXPECT(d != NULL);
    for (unsigned int i = 0; i < 30; i++) memcpy(d + i * tLen, text, tLen);

    for (uint8_t r = CM_MIN_RATE; r <= CM_MAX_RATE; r++) {
        if (!cmRoundTrip(d, n, r, NULL)) {
            printf("    failed at learningRate=%u\n", r);
            free(d);
            return false;
        }
    }
    free(d);
    return true;
}

static bool testAll256SymbolsRepeated(void) {
    unsigned int n = 256 * 40;
    unsigned char* d = malloc(n);
    EXPECT(d != NULL);
    for (unsigned int i = 0; i < n; i++) d[i] = (unsigned char)(i % 256);
    bool ok = cmRoundTrip(d, n, CM_DEFAULT_RATE, NULL);
    free(d);
    return ok;
}

static bool testIncompressibleRandomReturnsResultBigger(void) {
    unsigned int n = 20000;
    unsigned char* d = malloc(n);
    EXPECT(d != NULL);
    rngState = 77777;
    fillRandom(d, n);

    unsigned char* comp = NULL;
    unsigned int compN = 0;
    errors st = cmEncode(d, n, &comp, &compN, CM_DEFAULT_RATE);
    free(d);
    // Pure random data expands slightly -> should abort with resultBigger
    // (or in rare case compress slightly and decode identically)
    if (st == resultBigger) {
        EXPECT(comp == NULL && compN == 0);
        return true;
    }
    free(comp);
    return false;
}

static bool test100kRandomRuns(void) {
    unsigned int n = 100000;
    unsigned char* d = malloc(n);
    EXPECT(d != NULL);
    rngState = 13579;
    fillRandomRuns(d, n, 16, 200);
    unsigned int compN = 0;
    bool ok = cmRoundTrip(d, n, CM_DEFAULT_RATE, &compN);
    free(d);
    EXPECT(ok);
    EXPECT(compN < n / 5);
    return true;
}

static bool testExtremeBitSaturationAllRates(void) {
    // Long alternating blocks of 0x00 and 0xFF saturate probabilities all the
    // way down to AE_MIN_PROB and up to AE_MAX_PROB, then violently flip.
    unsigned int n = 30000;
    unsigned char* d = malloc(n);
    EXPECT(d != NULL);
    memset(d, 0x00, 10000);
    memset(d + 10000, 0xFF, 10000);
    memset(d + 20000, 0x00, 10000);

    uint8_t rates[] = {CM_MIN_RATE, CM_DEFAULT_RATE, CM_MAX_RATE};
    for (int i = 0; i < 3; i++) {
        if (!cmRoundTrip(d, n, rates[i], NULL)) {
            printf("    extreme saturation failed at rate %u\n", rates[i]);
            free(d);
            return false;
        }
    }
    free(d);
    return true;
}

static bool testTinyInputsAndZeroExpectedDecode(void) {
    unsigned char* out = (unsigned char*)1;
    unsigned int outN = 99;
    unsigned char dummy[8] = {0};
    EXPECT(cmDecode(dummy, 8, &out, &outN, 0, CM_DEFAULT_RATE) == success);
    EXPECT(out == NULL && outN == 0);

    // Sizes 1..32 of identical bytes: tiny ones return resultBigger, larger ones
    // compress and must decode bit-identically.
    unsigned char buf[32];
    memset(buf, 'Z', sizeof(buf));
    for (unsigned int n = 1; n <= 32; n++) {
        unsigned char* comp = NULL;
        unsigned int compN = 0;
        errors st = cmEncode(buf, n, &comp, &compN, CM_DEFAULT_RATE);
        if (st == resultBigger) {
            EXPECT(comp == NULL && compN == 0);
        } else {
            EXPECT(st == success);
            unsigned char* dec = NULL;
            unsigned int decN = 0;
            EXPECT(cmDecode(comp, compN, &dec, &decN, n, CM_DEFAULT_RATE) ==
                   success);
            bool ok = bytesMatch(dec, decN, buf, n);
            free(comp);
            free(dec);
            if (!ok) return false;
        }
    }
    return true;
}

int main(void) {
    testEntry tests[] = {
        {"CM: empty input", testEmptyInput},
        {"CM: invalid learningRate -> configError", testConfigErrors},
        {"CM: truncated/NULL input -> corruptedData", testCorruptedDecode},
        {"CM: 50k identical bytes compression & round-trip", testUniformRuns},
        {"CM: BWT-like clusters & alternating patterns",
         testAlternatingAndBwtLike},
        {"CM: all valid learningRates (1..13)", testAllLearningRates},
        {"CM: all 256 symbols repeated", testAll256SymbolsRepeated},
        {"CM: incompressible random -> resultBigger",
         testIncompressibleRandomReturnsResultBigger},
        {"CM: 100k random runs round-trip", test100kRandomRuns},
        {"CM: extreme 0x00/0xFF saturation across min/default/max rates",
         testExtremeBitSaturationAllRates},
        {"CM: tiny inputs (1..32) & zero expectedOutputSize decode",
         testTinyInputsAndZeroExpectedDecode},
    };

    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
