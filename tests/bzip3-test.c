#include "../bzip3.h"
#include "test-common.h"

// AI GENERATED FILE

static bool bzip3RoundTrip(const unsigned char* input, unsigned int n,
                           unsigned char* modelOut) {
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    errors st = bzip3CompressBlock((unsigned char*)input, n, &comp, &compN);
    if (st != success) {
        printf("    bzip3CompressBlock failed with error %d\n", st);
        free(comp);
        return false;
    }

    if (n == 0) {
        bool ok = (comp == NULL && compN == 0);
        if (!ok) printf("    expected NULL/0 for empty input\n");
        free(comp);
        return ok;
    }

    if (!comp || compN < sizeof(bzip3Header)) {
        printf("    compressed block too small (%u)\n", compN);
        free(comp);
        return false;
    }

    bzip3Header hdr;
    memcpy(&hdr, comp, sizeof(bzip3Header));
    if (modelOut) *modelOut = hdr.model;

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    st = bzip3DecompressBlock(comp, compN, &dec, &decN);
    free(comp);
    if (st != success) {
        printf("    bzip3DecompressBlock failed with error %d\n", st);
        free(dec);
        return false;
    }

    bool ok = bytesMatch(dec, decN, input, n);
    free(dec);
    return ok;
}

static bool testEmptyInput(void) {
    return bzip3RoundTrip((const unsigned char*)"", 0, NULL);
}

static bool testSingleByte(void) {
    unsigned char d = 'A';
    unsigned char model = 0;
    EXPECT(bzip3RoundTrip(&d, 1, &model));
    EXPECT(model == BZIP3_MODEL_BWT);
    return true;
}

static bool testTwoBytes(void) {
    unsigned char d[] = {'A', 'B'};
    unsigned char model = 0;
    EXPECT(bzip3RoundTrip(d, 2, &model));
    EXPECT(model == BZIP3_MODEL_BWT);
    return true;
}

static bool testBanana(void) {
    unsigned char d[] = "banana";
    return bzip3RoundTrip(d, 6, NULL);
}

static bool testSizes1To64(void) {
    rngState = 9991;
    unsigned char buf[64];
    for (unsigned int n = 1; n <= 64; n++) {
        fillRandom(buf, n);
        if (!bzip3RoundTrip(buf, n, NULL)) {
            printf("    failed at size %u\n", n);
            return false;
        }
    }
    return true;
}

// Case 1: Only BWT (random data -> neither RLE nor LZP shrinks)
static bool testModelBwtOnly(void) {
    unsigned int n = 50000;
    unsigned char* d = malloc(n);
    rngState = 777;
    fillRandom(d, n);
    unsigned char model = 0;
    bool ok = bzip3RoundTrip(d, n, &model);
    free(d);
    EXPECT(ok);
    EXPECT(model == BZIP3_MODEL_BWT);
    return true;
}

// Case 2: RLE + BWT (long single-byte run -> RLE shrinks heavily, LZP does not)
static bool testModelRleBwt(void) {
    unsigned int n = 200;
    unsigned char* d = makeRun('Z', n);
    unsigned char model = 0;
    bool ok = bzip3RoundTrip(d, n, &model);
    free(d);
    EXPECT(ok);
    EXPECT(model == (BZIP3_MODEL_RLE | BZIP3_MODEL_BWT));
    return true;
}

// Case 3: LZP + BWT (repeated long phrases with no 4-byte runs -> RLE skipped,
// LZP shrinks)
static bool testModelLzpBwt(void) {
    const char* phrase =
        "The quick brown fox jumps over the lazy dog 0123456789! "
        "Pack my box with five dozen liquor jugs. ";
    unsigned int pLen = (unsigned int)strlen(phrase);
    unsigned int reps = 40;
    unsigned int n = pLen * reps;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < reps; i++) {
        memcpy(d + i * pLen, phrase, pLen);
    }
    unsigned char model = 0;
    bool ok = bzip3RoundTrip(d, n, &model);
    free(d);
    EXPECT(ok);
    EXPECT(model == (BZIP3_MODEL_LZP | BZIP3_MODEL_BWT));
    return true;
}

// Case 4: RLE + LZP + BWT (repeated blocks containing long runs -> both RLE and
// LZP shrink)
static bool testModelRleLzpBwt(void) {
    // Build a 120-byte pattern with runs of length 10 + distinct text, repeated
    // 50 times so RLE shrinks the runs and LZP shrinks the repeated patterns.
    unsigned char pattern[128];
    unsigned int pLen = 0;
    for (int i = 0; i < 12; i++) pattern[pLen++] = 'A';
    const char* mid1 = "bzip3_pipeline_test_segment_one_";
    memcpy(pattern + pLen, mid1, strlen(mid1));
    pLen += (unsigned int)strlen(mid1);
    for (int i = 0; i < 12; i++) pattern[pLen++] = 'B';
    const char* mid2 = "bzip3_pipeline_test_segment_two_";
    memcpy(pattern + pLen, mid2, strlen(mid2));
    pLen += (unsigned int)strlen(mid2);

    unsigned int reps = 50;
    unsigned int n = pLen * reps;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < reps; i++) {
        memcpy(d + i * pLen, pattern, pLen);
    }

    unsigned char model = 0;
    bool ok = bzip3RoundTrip(d, n, &model);
    free(d);
    EXPECT(ok);
    EXPECT(model == (BZIP3_MODEL_RLE | BZIP3_MODEL_LZP | BZIP3_MODEL_BWT));
    return true;
}

static bool testAllEscapeBytes(void) {
    unsigned int n = 4096;
    unsigned char* d = makeRun(ESCAPE_BYTE, n);
    bool ok = bzip3RoundTrip(d, n, NULL);
    free(d);
    return ok;
}

static bool testEscapeBytesInPhrases(void) {
    unsigned int pLen = 80;
    unsigned int reps = 30;
    unsigned int n = pLen * reps;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < pLen; i++) {
        d[i] = (i % 5 == 0) ? ESCAPE_BYTE : (unsigned char)('a' + (i % 26));
    }
    for (unsigned int r = 1; r < reps; r++) {
        memcpy(d + r * pLen, d, pLen);
    }
    bool ok = bzip3RoundTrip(d, n, NULL);
    free(d);
    return ok;
}

static bool testAll256Symbols(void) {
    unsigned int n = 256 * 20;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < n; i++) d[i] = (unsigned char)(i % 256);
    bool ok = bzip3RoundTrip(d, n, NULL);
    free(d);
    return ok;
}

static bool testAlternating00FF(void) {
    unsigned int n = 10000;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < n; i++) d[i] = (i & 1) ? 0xFF : 0x00;
    bool ok = bzip3RoundTrip(d, n, NULL);
    free(d);
    return ok;
}

static bool test50kZeros(void) {
    unsigned char* d = makeRun(0x00, 50000);
    bool ok = bzip3RoundTrip(d, 50000, NULL);
    free(d);
    return ok;
}

static bool test100kRandomRuns(void) {
    unsigned int n = 100000;
    unsigned char* d = malloc(n);
    rngState = 4321;
    fillRandomRuns(d, n, 16, 400);
    bool ok = bzip3RoundTrip(d, n, NULL);
    free(d);
    return ok;
}

static bool testTruncatedHeader(void) {
    unsigned char buf[4] = {0};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    errors st = bzip3DecompressBlock(buf, 4, &out, &outN);
    EXPECT(st == corruptedData);
    EXPECT(out == NULL && outN == 0);
    return true;
}

static bool testTruncatedPayload(void) {
    const char* s = "hello world hello world hello world";
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlock((unsigned char*)s, (unsigned int)strlen(s), &comp,
                              &compN) == success);
    unsigned char* dec = NULL;
    unsigned int decN = 0;
    errors st = bzip3DecompressBlock(comp, compN - 1, &dec, &decN);
    free(comp);
    EXPECT(st == corruptedData);
    EXPECT(dec == NULL && decN == 0);
    return true;
}

static bool testCorruptedModelFlags(void) {
    const char* s = "some block payload for corruption testing";
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlock((unsigned char*)s, (unsigned int)strlen(s), &comp,
                              &compN) == success);

    bzip3Header hdr;
    memcpy(&hdr, comp, sizeof(bzip3Header));
    hdr.model |= BZIP3_MODEL_CM;
    memcpy(comp, &hdr, sizeof(bzip3Header));

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
    free(comp);
    EXPECT(st == corruptedData);
    EXPECT(dec == NULL && decN == 0);
    return true;
}

static bool testCorruptedBwtIndex(void) {
    const char* s = "some block payload for bwt index corruption testing";
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlock((unsigned char*)s, (unsigned int)strlen(s), &comp,
                              &compN) == success);

    bzip3Header hdr;
    memcpy(&hdr, comp, sizeof(bzip3Header));
    hdr.bwtIndex = 0;  // invalid (valid range is 1..lzpSize)
    memcpy(comp, &hdr, sizeof(bzip3Header));

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
    free(comp);
    EXPECT(st == corruptedData);
    EXPECT(dec == NULL && decN == 0);
    return true;
}

static bool testCorruptedLzpSeqSize(void) {
    const char* phrase =
        "Repeated phrase for testing LZP sequence size header validation! ";
    unsigned int pLen = (unsigned int)strlen(phrase);
    unsigned int n = pLen * 20;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < 20; i++) memcpy(d + i * pLen, phrase, pLen);

    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlock(d, n, &comp, &compN) == success);
    free(d);

    bzip3Header hdr;
    memcpy(&hdr, comp, sizeof(bzip3Header));
    EXPECT((hdr.model & BZIP3_MODEL_LZP) != 0);
    hdr.lzpSeqSize = 0;  // invalid
    memcpy(comp, &hdr, sizeof(bzip3Header));

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
    free(comp);
    EXPECT(st == corruptedData);
    EXPECT(dec == NULL && decN == 0);
    return true;
}

static bool testTimingFieldsPopulated(void) {
    const char* phrase =
        "AAAAAAAAAAAA timing test phrase with both runs and repeats! ";
    unsigned int pLen = (unsigned int)strlen(phrase);
    unsigned int n = pLen * 200;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < 200; i++) memcpy(d + i * pLen, phrase, pLen);

    bzip3StepTiming compTime = {0};
    bzip3StepTiming decTime = {0};
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlockTimed(d, n, &comp, &compN, NULL, &compTime) ==
           success);
    EXPECT(compTime.rleTime > 0.0);
    EXPECT(compTime.lzpTime > 0.0);
    EXPECT(compTime.bwtTime > 0.0);

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(bzip3DecompressBlockTimed(comp, compN, &dec, &decN, &decTime) ==
           success);
    EXPECT(decTime.bwtTime > 0.0);
    EXPECT(decTime.lzpTime > 0.0);
    EXPECT(decTime.rleTime > 0.0);
    EXPECT(bytesMatch(dec, decN, d, n));

    free(comp);
    free(dec);
    free(d);
    return true;
}

static bool testCustomLzpConfig(void) {
    const char* phrase =
        "Custom LZP sequence size and skip bytes test phrase 1234567890! ";
    unsigned int pLen = (unsigned int)strlen(phrase);
    unsigned int n = pLen * 40;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < 40; i++) memcpy(d + i * pLen, phrase, pLen);

    unsigned char seqs[] = {2, 4, 6, 8};
    unsigned char skips[] = {MIN_SKIP_BYTES, 20, 40, 128};
    for (int s = 0; s < 4; s++) {
        for (int k = 0; k < 4; k++) {
            bzip3Config cfg = {
                .lzpSeqSize = seqs[s],
                .lzpSkipBytes = skips[k],
            };
            unsigned char* comp = NULL;
            unsigned int compN = 0;
            if (bzip3CompressBlockTimed(d, n, &comp, &compN, &cfg, NULL) !=
                success) {
                free(comp);
                free(d);
                return false;
            }
            bzip3Header hdr;
            memcpy(&hdr, comp, sizeof(bzip3Header));
            if ((hdr.model & BZIP3_MODEL_LZP) && hdr.lzpSeqSize != seqs[s]) {
                free(comp);
                free(d);
                return false;
            }
            unsigned char* dec = NULL;
            unsigned int decN = 0;
            errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
            free(comp);
            if (st != success || !bytesMatch(dec, decN, d, n)) {
                free(dec);
                free(d);
                return false;
            }
            free(dec);
        }
    }
    free(d);
    return true;
}

static bool testLzpDisabledWithSeqZero(void) {
    const char* phrase =
        "The quick brown fox jumps over the lazy dog 0123456789! "
        "Pack my box with five dozen liquor jugs. ";
    unsigned int pLen = (unsigned int)strlen(phrase);
    unsigned int n = pLen * 40;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < 40; i++) memcpy(d + i * pLen, phrase, pLen);

    bzip3Config cfg = {.lzpSeqSize = 0, .lzpSkipBytes = BZIP3_DEFAULT_LZP_SKIP};
    bzip3StepTiming timing = {0};
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlockTimed(d, n, &comp, &compN, &cfg, &timing) ==
           success);

    bzip3Header hdr;
    memcpy(&hdr, comp, sizeof(bzip3Header));
    EXPECT((hdr.model & BZIP3_MODEL_LZP) == 0);
    EXPECT(timing.lzpTime == 0.0);

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
    free(comp);
    bool ok = (st == success && bytesMatch(dec, decN, d, n));
    free(dec);
    free(d);
    return ok;
}

static bool testInvalidLzpConfig(void) {
    unsigned char d[] = "hello world";
    unsigned char* comp = NULL;
    unsigned int compN = 0;

    bzip3Config bad1 = {.lzpSeqSize = 1, .lzpSkipBytes = 40};
    bzip3Config bad2 = {.lzpSeqSize = 9, .lzpSkipBytes = 40};
    bzip3Config bad3 = {.lzpSeqSize = 4, .lzpSkipBytes = MIN_SKIP_BYTES - 1};

    EXPECT(bzip3CompressBlockTimed(d, 11, &comp, &compN, &bad1, NULL) ==
           configError);
    EXPECT(bzip3CompressBlockTimed(d, 11, &comp, &compN, &bad2, NULL) ==
           configError);
    EXPECT(bzip3CompressBlockTimed(d, 11, &comp, &compN, &bad3, NULL) ==
           configError);
    return true;
}

int main(void) {
    testEntry tests[] = {
        {"Bzip3 block: empty input", testEmptyInput},
        {"Bzip3 block: single byte", testSingleByte},
        {"Bzip3 block: two bytes", testTwoBytes},
        {"Bzip3 block: banana", testBanana},
        {"Bzip3 block: sizes 1..64", testSizes1To64},
        {"Bzip3 model: BWT only (random data)", testModelBwtOnly},
        {"Bzip3 model: RLE + BWT", testModelRleBwt},
        {"Bzip3 model: LZP + BWT", testModelLzpBwt},
        {"Bzip3 model: RLE + LZP + BWT", testModelRleLzpBwt},
        {"Bzip3 block: all ESCAPE_BYTE (0x0B)", testAllEscapeBytes},
        {"Bzip3 block: ESCAPE_BYTE inside repeated phrases",
         testEscapeBytesInPhrases},
        {"Bzip3 block: all 256 symbols", testAll256Symbols},
        {"Bzip3 block: alternating 0x00/0xFF", testAlternating00FF},
        {"Bzip3 block: 50k zero bytes", test50kZeros},
        {"Bzip3 block: 100k random runs", test100kRandomRuns},
        {"Bzip3 decompress: truncated header -> corrupted",
         testTruncatedHeader},
        {"Bzip3 decompress: truncated payload -> corrupted",
         testTruncatedPayload},
        {"Bzip3 decompress: unsupported model flag -> corrupted",
         testCorruptedModelFlags},
        {"Bzip3 decompress: invalid bwtIndex -> corrupted",
         testCorruptedBwtIndex},
        {"Bzip3 decompress: invalid lzpSeqSize -> corrupted",
         testCorruptedLzpSeqSize},
        {"Bzip3 timed: step timings populated on RLE+LZP+BWT",
         testTimingFieldsPopulated},
        {"Bzip3 config: custom LZP seqSize & skipBytes round-trip",
         testCustomLzpConfig},
        {"Bzip3 config: seqSize == 0 skips LZP", testLzpDisabledWithSeqZero},
        {"Bzip3 config: invalid LZP config -> configError",
         testInvalidLzpConfig},
    };

    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
