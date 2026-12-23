#include "../bzip3.h"
#include "test-common.h"

// AI GENERATED FILE

static bool bzip3RoundTrip(const unsigned char* input, unsigned int n,
                           unsigned char* modelOut) {
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    errors st =
        bzip3CompressBlock((unsigned char*)input, n, &comp, &compN, NULL);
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
    unsigned char model = 0xFF;
    EXPECT(bzip3RoundTrip(&d, 1, &model));
    EXPECT(model == 0);
    return true;
}

static bool testTwoBytes(void) {
    unsigned char d[] = {'A', 'B'};
    unsigned char model = 0xFF;
    EXPECT(bzip3RoundTrip(d, 2, &model));
    EXPECT(model == 0);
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

// Case 1: Raw stored block (incompressible random data -> neither RLE, LZP,
// nor CM shrinks)
static bool testModelRawStored(void) {
    unsigned int n = 50000;
    unsigned char* d = malloc(n);
    rngState = 777;
    fillRandom(d, n);
    unsigned char model = 0xFF;
    bool ok = bzip3RoundTrip(d, n, &model);
    free(d);
    EXPECT(ok);
    EXPECT(model == 0);
    return true;
}

// Case 2: BWT + CM (small alphabet without runs or long repeats -> RLE and LZP
// skipped, BWT + CM shrinks)
static bool testModelBwtCm(void) {
    unsigned int n = 10000;
    unsigned char* d = malloc(n);
    rngState = 12345;
    unsigned char prev = 0;
    for (unsigned int i = 0; i < n; i++) {
        unsigned char c = (unsigned char)('a' + (rng() % 4));
        if (c == prev) c = (unsigned char)('a' + ((c - 'a' + 1) % 4));
        d[i] = c;
        prev = c;
    }
    unsigned char model = 0;
    bool ok = bzip3RoundTrip(d, n, &model);
    free(d);
    EXPECT(ok);
    EXPECT(model == (BZIP3_MODEL_BWT | BZIP3_MODEL_CM));
    return true;
}

// Case 3: RLE + BWT (tiny RLE-shrunk block -> RLE shrinks to 5 bytes, CM
// overhead > 5 bytes so CM is skipped)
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

// Case 4: RLE + BWT + CM (random runs without long repeats -> RLE shrinks, LZP
// skipped, BWT + CM shrinks further)
static bool testModelRleBwtCm(void) {
    unsigned int n = 16000;
    unsigned char* d = malloc(n);
    rngState = 2468;
    unsigned int i = 0;
    unsigned char prev = 0;
    while (i < n) {
        unsigned char c = (unsigned char)('A' + (rng() % 8));
        if (c == prev) c = (unsigned char)('A' + ((c - 'A' + 1) % 8));
        unsigned int runLen = 6 + (rng() % 7);
        if (i + runLen > n) runLen = n - i;
        memset(d + i, c, runLen);
        i += runLen;
        prev = c;
    }
    unsigned char model = 0;
    bool ok = bzip3RoundTrip(d, n, &model);
    free(d);
    EXPECT(ok);
    EXPECT(model == (BZIP3_MODEL_RLE | BZIP3_MODEL_BWT | BZIP3_MODEL_CM));
    return true;
}

// Case 5: LZP + BWT + CM (repeated long phrases with no 4-byte runs -> RLE
// skipped, LZP + BWT + CM shrink)
static bool testModelLzpBwtCm(void) {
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
    EXPECT(model == (BZIP3_MODEL_LZP | BZIP3_MODEL_BWT | BZIP3_MODEL_CM));
    return true;
}

// Case 6: RLE + LZP + BWT + CM (repeated blocks containing long runs -> all
// four stages shrink)
static bool testModelRleLzpBwtCm(void) {
    // Build a 120-byte pattern with runs of length 12 + distinct text, repeated
    // 50 times so RLE, LZP, BWT and CM all apply.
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
    EXPECT(model == (BZIP3_MODEL_RLE | BZIP3_MODEL_LZP | BZIP3_MODEL_BWT |
                     BZIP3_MODEL_CM));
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
                              &compN, NULL) == success);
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
                              &compN, NULL) == success);

    bzip3Header hdr;
    memcpy(&hdr, comp, sizeof(bzip3Header));
    hdr.model |= 0x10;  // unsupported model flag bit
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
    const char* phrase = "some block payload for bwt index corruption testing ";
    unsigned int pLen = (unsigned int)strlen(phrase);
    unsigned int n = pLen * 10;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < 10; i++) memcpy(d + i * pLen, phrase, pLen);

    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlock(d, n, &comp, &compN, NULL) == success);
    free(d);

    bzip3Header hdr;
    memcpy(&hdr, comp, sizeof(bzip3Header));
    EXPECT((hdr.model & BZIP3_MODEL_BWT) != 0);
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

static bool testCorruptedCmRate(void) {
    const char* phrase = "Repeated phrase for testing CM learning rate header! ";
    unsigned int pLen = (unsigned int)strlen(phrase);
    unsigned int n = pLen * 20;
    unsigned char* d = malloc(n);
    for (unsigned int i = 0; i < 20; i++) memcpy(d + i * pLen, phrase, pLen);

    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlock(d, n, &comp, &compN, NULL) == success);
    free(d);

    bzip3Header hdr;
    memcpy(&hdr, comp, sizeof(bzip3Header));
    EXPECT((hdr.model & BZIP3_MODEL_CM) != 0);

    unsigned char badRates[] = {0, CM_MAX_RATE + 1};
    for (int i = 0; i < 2; i++) {
        hdr.cmRate = badRates[i];
        memcpy(comp, &hdr, sizeof(bzip3Header));
        unsigned char* dec = NULL;
        unsigned int decN = 0;
        errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
        if (st != corruptedData || dec != NULL || decN != 0) {
            free(dec);
            free(comp);
            return false;
        }
    }

    free(comp);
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
    EXPECT(bzip3CompressBlock(d, n, &comp, &compN, NULL) == success);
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
                .cmRate = CM_DEFAULT_RATE,
            };
            unsigned char* comp = NULL;
            unsigned int compN = 0;
            if (bzip3CompressBlock(d, n, &comp, &compN, &cfg) != success) {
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

    bzip3Config cfg = {
        .lzpSeqSize = 0,
        .lzpSkipBytes = BZIP3_DEFAULT_LZP_SKIP,
        .cmRate = CM_DEFAULT_RATE,
    };
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlock(d, n, &comp, &compN, &cfg) == success);

    bzip3Header hdr;
    memcpy(&hdr, comp, sizeof(bzip3Header));
    EXPECT((hdr.model & BZIP3_MODEL_LZP) == 0);

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
    free(comp);
    bool ok = (st == success && bytesMatch(dec, decN, d, n));
    free(dec);
    free(d);
    return ok;
}

static bool testCustomCmRateConfig(void) {
    // Use enough data so even the slowest learning rate (CM_MAX_RATE = 13)
    // adapts and shrinks the block via CM.
    unsigned int n = 16384;
    unsigned char* d = malloc(n);
    rngState = 54321;
    for (unsigned int i = 0; i < n; i++) {
        d[i] = (unsigned char)('a' + (rng() % 4));
    }

    for (unsigned char rate = CM_MIN_RATE; rate <= CM_MAX_RATE; rate++) {
        bzip3Config cfg = {
            .lzpSeqSize = BZIP3_DEFAULT_LZP_SEQ,
            .lzpSkipBytes = BZIP3_DEFAULT_LZP_SKIP,
            .cmRate = rate,
        };
        unsigned char* comp = NULL;
        unsigned int compN = 0;
        if (bzip3CompressBlock(d, n, &comp, &compN, &cfg) != success) {
            printf("    compress failed at rate %u\n", rate);
            free(comp);
            free(d);
            return false;
        }
        bzip3Header hdr;
        memcpy(&hdr, comp, sizeof(bzip3Header));
        if (!(hdr.model & BZIP3_MODEL_CM) || hdr.cmRate != rate) {
            printf("    rate %u: model=0x%02X cmRate=%u\n", rate, hdr.model,
                   hdr.cmRate);
            free(comp);
            free(d);
            return false;
        }
        unsigned char* dec = NULL;
        unsigned int decN = 0;
        errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
        free(comp);
        if (st != success || !bytesMatch(dec, decN, d, n)) {
            printf("    decompress mismatch at rate %u\n", rate);
            free(dec);
            free(d);
            return false;
        }
        free(dec);
    }

    free(d);
    return true;
}

static bool testTrailingRunOfFourWithRle(void) {
    // Earlier long run ensures RLE1 shrinks the block (enabling BZIP3_MODEL_RLE),
    // while ending with runs of 3, 4, 5, 258, 259, 260, 263, 518 identical bytes
    // (including spaces and 0x00, mirroring enwik9 block 150).
    static const unsigned int tailLens[] = {3, 4, 5, 258, 259, 260, 263, 518};
    unsigned char tailChars[] = {' ', 0x00, ESCAPE_BYTE, 0xFF};
    for (unsigned int c = 0; c < sizeof(tailChars); c++) {
        for (unsigned int i = 0; i < sizeof(tailLens) / sizeof(tailLens[0]);
             i++) {
            unsigned int tlen = tailLens[i];
            unsigned int n = 120 + tlen;
            unsigned char* d = malloc(n);
            memset(d, 'A', 70);
            for (unsigned int j = 70; j < 120; j++)
                d[j] = (unsigned char)('a' + (j % 13));
            memset(d + 120, tailChars[c], tlen);

            unsigned char* comp = NULL;
            unsigned int compN = 0;
            EXPECT(bzip3CompressBlock(d, n, &comp, &compN, NULL) == success);

            bzip3Header hdr;
            memcpy(&hdr, comp, sizeof(bzip3Header));
            EXPECT((hdr.model & BZIP3_MODEL_RLE) != 0);

            unsigned char* dec = NULL;
            unsigned int decN = 0;
            errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
            free(comp);
            bool ok = (st == success && bytesMatch(dec, decN, d, n));
            free(dec);
            free(d);
            if (!ok) {
                printf("    failed RLE trailing char=0x%02X len=%u\n",
                       tailChars[c], tlen);
                return false;
            }
        }
    }
    return true;
}

static bool testCorruptedHeaderInvariants(void) {
    unsigned char d[200];
    memset(d, 'A', 100);
    for (int i = 100; i < 196; i++) d[i] = (unsigned char)('a' + (i % 11));
    memset(d + 196, ' ', 4);

    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip3CompressBlock(d, sizeof(d), &comp, &compN, NULL) == success);

    unsigned char* work = malloc(compN);
    unsigned char* dec = NULL;
    unsigned int decN = 0;
    bzip3Header hdr;

    // 1. rleSize == 0 -> corruptedData
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip3Header));
    hdr.rleSize = 0;
    memcpy(work, &hdr, sizeof(bzip3Header));
    EXPECT(bzip3DecompressBlock(work, compN, &dec, &decN) == corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 2. lzpSize == 0 -> corruptedData
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip3Header));
    hdr.lzpSize = 0;
    memcpy(work, &hdr, sizeof(bzip3Header));
    EXPECT(bzip3DecompressBlock(work, compN, &dec, &decN) == corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 3. origSize smaller than decoded RLE1 output (leaves trailing bytes)
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip3Header));
    hdr.origSize -= 10;
    memcpy(work, &hdr, sizeof(bzip3Header));
    EXPECT(bzip3DecompressBlock(work, compN, &dec, &decN) == corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 4. origSize larger than decoded RLE1 output -> corruptedData
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip3Header));
    hdr.origSize += 10;
    memcpy(work, &hdr, sizeof(bzip3Header));
    EXPECT(bzip3DecompressBlock(work, compN, &dec, &decN) == corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 5. Raw block (model == 0) with compressedSize != origSize -> corruptedData
    bzip3Header rawHdr = {0};
    rawHdr.origSize = 20;
    rawHdr.rleSize = 20;
    rawHdr.lzpSize = 20;
    rawHdr.compressedSize = 10;
    unsigned char rawBuf[sizeof(bzip3Header) + 10] = {0};
    memcpy(rawBuf, &rawHdr, sizeof(bzip3Header));
    EXPECT(bzip3DecompressBlock(rawBuf, sizeof(rawBuf), &dec, &decN) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);

    // 6. !(model & RLE) with rleSize != origSize -> corruptedData
    rawHdr.rleSize = 19;
    rawHdr.compressedSize = 20;
    unsigned char badRle[sizeof(bzip3Header) + 20] = {0};
    memcpy(badRle, &rawHdr, sizeof(bzip3Header));
    EXPECT(bzip3DecompressBlock(badRle, sizeof(badRle), &dec, &decN) ==
           corruptedData);
    EXPECT(dec == NULL && decN == 0);

    free(work);
    free(comp);
    return true;
}

static bool testCorpusAndFuzzBlocks(void) {
    // 60 randomized structured/run blocks including ESCAPE_BYTE & trailing runs
    unsigned char buf[2048];
    rngState = 271828;
    for (int t = 0; t < 60; t++) {
        unsigned int n = 1 + (rng() % sizeof(buf));
        unsigned int alpha = 1 + (rng() % 24);
        fillRandomRuns(buf, n, alpha, 300);
        // Inject ESCAPE_BYTEs and occasional trailing runs of 4
        if (n >= 8 && (t % 3 == 0)) {
            memset(buf + n - 4, (unsigned char)(t % 2 ? ' ' : ESCAPE_BYTE), 4);
        }
        unsigned char* comp = NULL;
        unsigned int compN = 0;
        if (bzip3CompressBlock(buf, n, &comp, &compN, NULL) != success) {
            free(comp);
            return false;
        }
        unsigned char* dec = NULL;
        unsigned int decN = 0;
        errors st = bzip3DecompressBlock(comp, compN, &dec, &decN);
        free(comp);
        bool ok = (st == success && bytesMatch(dec, decN, buf, n));
        free(dec);
        if (!ok) {
            printf("    fuzz case %d failed (n=%u)\n", t, n);
            return false;
        }
    }

    // Real corpus files
    const char* files[] = {"test suites/paper1", "test suites/fields.c",
                           "test suites/obj1"};
    for (int f = 0; f < 3; f++) {
        FILE* fp = fopen(files[f], "rb");
        if (!fp) continue;
        fseek(fp, 0, SEEK_END);
        long sz = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        unsigned char* data = malloc((size_t)sz);
        size_t rd = fread(data, 1, (size_t)sz, fp);
        fclose(fp);
        unsigned char* comp = NULL;
        unsigned int compN = 0;
        bool ok = (rd == (size_t)sz) &&
                  bzip3CompressBlock(data, (unsigned int)sz, &comp, &compN,
                                     NULL) == success;
        unsigned char* dec = NULL;
        unsigned int decN = 0;
        if (ok) {
            ok = bzip3DecompressBlock(comp, compN, &dec, &decN) == success &&
                 bytesMatch(dec, decN, data, (unsigned int)sz);
        }
        free(comp);
        free(dec);
        free(data);
        if (!ok) {
            printf("    corpus %s failed\n", files[f]);
            return false;
        }
    }
    return true;
}

static bool testInvalidConfig(void) {
    unsigned char d[] = "hello world";
    unsigned char* comp = NULL;
    unsigned int compN = 0;

    bzip3Config bad1 = {
        .lzpSeqSize = 1, .lzpSkipBytes = 40, .cmRate = CM_DEFAULT_RATE};
    bzip3Config bad2 = {
        .lzpSeqSize = 9, .lzpSkipBytes = 40, .cmRate = CM_DEFAULT_RATE};
    bzip3Config bad3 = {.lzpSeqSize = 4,
                        .lzpSkipBytes = MIN_SKIP_BYTES - 1,
                        .cmRate = CM_DEFAULT_RATE};
    bzip3Config bad4 = {.lzpSeqSize = 4, .lzpSkipBytes = 40, .cmRate = 0};
    bzip3Config bad5 = {
        .lzpSeqSize = 4, .lzpSkipBytes = 40, .cmRate = CM_MAX_RATE + 1};

    EXPECT(bzip3CompressBlock(d, 11, &comp, &compN, &bad1) == configError);
    EXPECT(bzip3CompressBlock(d, 11, &comp, &compN, &bad2) == configError);
    EXPECT(bzip3CompressBlock(d, 11, &comp, &compN, &bad3) == configError);
    EXPECT(bzip3CompressBlock(d, 11, &comp, &compN, &bad4) == configError);
    EXPECT(bzip3CompressBlock(d, 11, &comp, &compN, &bad5) == configError);
    return true;
}

int main(void) {
    testEntry tests[] = {
        {"Bzip3 block: empty input", testEmptyInput},
        {"Bzip3 block: single byte", testSingleByte},
        {"Bzip3 block: two bytes", testTwoBytes},
        {"Bzip3 block: banana", testBanana},
        {"Bzip3 block: sizes 1..64", testSizes1To64},
        {"Bzip3 model: raw stored (random data)", testModelRawStored},
        {"Bzip3 model: BWT + CM", testModelBwtCm},
        {"Bzip3 model: RLE + BWT (tiny block)", testModelRleBwt},
        {"Bzip3 model: RLE + BWT + CM", testModelRleBwtCm},
        {"Bzip3 model: LZP + BWT + CM", testModelLzpBwtCm},
        {"Bzip3 model: RLE + LZP + BWT + CM", testModelRleLzpBwtCm},
        {"Bzip3 block: all ESCAPE_BYTE (0x0B)", testAllEscapeBytes},
        {"Bzip3 block: ESCAPE_BYTE inside repeated phrases",
         testEscapeBytesInPhrases},
        {"Bzip3 block: all 256 symbols", testAll256Symbols},
        {"Bzip3 block: alternating 0x00/0xFF", testAlternating00FF},
        {"Bzip3 block: 50k zero bytes", test50kZeros},
        {"Bzip3 block: 100k random runs", test100kRandomRuns},
        {"Bzip3 block: RLE enabled + trailing run of 4",
         testTrailingRunOfFourWithRle},
        {"Bzip3 decompress: corrupted header invariants -> corrupted",
         testCorruptedHeaderInvariants},
        {"Bzip3 block: 60 fuzz blocks + corpus files",
         testCorpusAndFuzzBlocks},
        {"Bzip3 decompress: truncated header -> corrupted",
         testTruncatedHeader},
        {"Bzip3 decompress: truncated payload -> corrupted",
         testTruncatedPayload},
        {"Bzip3 decompress: unsupported model flag -> corrupted",
         testCorruptedModelFlags},
        {"Bzip3 decompress: invalid bwtIndex -> corrupted",
         testCorruptedBwtIndex},
        {"Bzip3 decompress: invalid cmRate -> corrupted",
         testCorruptedCmRate},
        {"Bzip3 decompress: invalid lzpSeqSize -> corrupted",
         testCorruptedLzpSeqSize},
        {"Bzip3 config: custom LZP seqSize & skipBytes round-trip",
         testCustomLzpConfig},
        {"Bzip3 config: seqSize == 0 skips LZP", testLzpDisabledWithSeqZero},
        {"Bzip3 config: custom CM learning rate (1..13) stored in header",
         testCustomCmRateConfig},
        {"Bzip3 config: invalid LZP/CM config -> configError",
         testInvalidConfig},
    };

    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
