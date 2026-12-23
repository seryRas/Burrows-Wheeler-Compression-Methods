#include "../rle.h"
#include "test-common.h"

// AI GENERATED FILE
#define IN_USE_MAP_SIZE 32
#define ALPHABET_SIZE 256

static bool mapHas(const unsigned char* map, unsigned char c) {
    return (map[c / 8] >> (c % 8)) & 1;
}

static unsigned int mapCount(const unsigned char* map) {
    unsigned int n = 0;
    for (unsigned int i = 0; i < ALPHABET_SIZE; i++) n += mapHas(map, i);
    return n;
}

// ============================================================================
//  RLE helpers
// ============================================================================

static bool rle1Vector(const unsigned char* in, unsigned int n,
                       const unsigned char* exp, unsigned int expN) {
    unsigned char map[IN_USE_MAP_SIZE] = {0};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(RLE1encode((unsigned char*)in, n, &out, &outN, map) == success);
    bool ok = bytesMatch(out, outN, exp, expN);
    free(out);
    return ok;
}

// Decodes a whole RLE1 stream by repeatedly calling RLE1decode with the given
// chunk size. Also verifies chunk discipline: every call except the last must
// return exactly chunkSize bytes.
static bool rle1DecodeAll(unsigned char* enc, unsigned int encN,
                          unsigned int chunk, unsigned char** out,
                          unsigned int* outN) {
    RLE1info info;
    RLE1infoInit(&info, enc, encN);
    unsigned int cap = 64, len = 0;
    unsigned char* buf = malloc(cap);

    while (!info.done) {
        unsigned char* part = NULL;
        unsigned int partN = 0;
        if (RLE1decode(&info, &part, &partN, chunk) != success) {
            printf("    RLE1decode returned error\n");
            free(buf);
            return false;
        }
        if (partN == 0) {
            if (info.done) {
                free(part);
                break;
            }
            printf("    RLE1decode stalled (no output, not done)\n");
            free(part);
            free(buf);
            return false;
        }
        if (partN < chunk && !info.done) {
            printf("    short chunk (%u < %u) before end of stream\n", partN,
                   chunk);
            free(part);
            free(buf);
            return false;
        }
        while (len + partN > cap) cap *= 2;
        buf = realloc(buf, cap);
        memcpy(buf + len, part, partN);
        len += partN;
        free(part);
    }
    *out = buf;
    *outN = len;
    return true;
}

static bool rle1RoundTrip(const unsigned char* in, unsigned int n,
                          unsigned int chunk) {
    unsigned char map[IN_USE_MAP_SIZE] = {0};
    unsigned char* enc = NULL;
    unsigned int encN = 0;
    EXPECT(RLE1encode((unsigned char*)in, n, &enc, &encN, map) == success);
    EXPECT(encN <= n + n / SEQ_MAXLEN + 1);

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    bool ok = rle1DecodeAll(enc, encN, chunk, &dec, &decN) &&
              bytesMatch(dec, decN, in, n);
    free(enc);
    free(dec);
    return ok;
}

static const unsigned int chunkSizes[] = {1, 2,  3,   4,   5,
                                          7, 64, 259, 260, 65536};
#define CHUNK_SIZE_COUNT (sizeof(chunkSizes) / sizeof(chunkSizes[0]))

static bool rle1RoundTripAllChunks(const unsigned char* in, unsigned int n) {
    for (unsigned int i = 0; i < CHUNK_SIZE_COUNT; i++) {
        if (!rle1RoundTrip(in, n, chunkSizes[i])) {
            printf("    (chunk size %u)\n", chunkSizes[i]);
            return false;
        }
    }
    return true;
}

static bool rle2Vector(const unsigned char* in, unsigned int n,
                       const unsigned char* exp, unsigned int expN) {
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(RLE2encode((unsigned char*)in, n, &out, &outN, NULL) == success);
    bool ok = bytesMatch(out, outN, exp, expN);
    free(out);
    if (!ok) return false;

    // Decoding the expected vector must give the input back.
    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(RLE2decode((unsigned char*)exp, expN, &dec, &decN, n) == success);
    ok = bytesMatch(dec, decN, in, n);
    free(dec);
    return ok;
}

static bool rle2RoundTrip(const unsigned char* in, unsigned int n) {
    unsigned char* enc = NULL;
    unsigned int encN = 0;
    EXPECT(RLE2encode((unsigned char*)in, n, &enc, &encN, NULL) == success);
    EXPECT(encN <= n * 2 + 2);
    EXPECT(enc[encN - 2] == 0 && enc[encN - 1] == 0);

    unsigned char* dec = NULL;
    unsigned int decN = 0;
    errors r = RLE2decode(enc, encN, &dec, &decN, n);
    free(enc);
    EXPECT(r == success);
    bool ok = bytesMatch(dec, decN, in, n);
    free(dec);
    return ok;
}

static bool rle2DecodeExpectError(const unsigned char* in, unsigned int n,
                                  unsigned int expected) {
    unsigned char* dec = (unsigned char*)0x1;  // must be reset to NULL
    unsigned int decN = 0;
    EXPECT(RLE2decode((unsigned char*)in, n, &dec, &decN, expected) ==
           corruptedData);
    EXPECT(dec == NULL);
    return true;
}

// ============================================================================
//  RLE1encode tests
// ============================================================================

static bool rle1EncEmpty(void) {
    unsigned char* output = NULL;
    unsigned int outSize = 0;
    unsigned char inUseMap[32] = {0};

    errors err = RLE1encode(NULL, 0, &output, &outSize, inUseMap);
    if (err != success) {
        printf("FAIL: Expected success for empty input, got %d\n", err);
        return false;
    }
    if (output != NULL || outSize != 0) {
        printf("FAIL: Expected output=NULL and outSize=0\n");
        return false;
    }
    return true;
}

static bool rle1EncSingle(void) {
    const unsigned char in[] = {'A'};
    return rle1Vector(in, 1, in, 1);
}

static bool rle1EncRun3(void) {
    const unsigned char in[] = {'A', 'A', 'A'};
    return rle1Vector(in, 3, in, 3);
}

static bool rle1EncRun4(void) {
    const unsigned char in[] = {'A', 'A', 'A', 'A'};
    const unsigned char exp[] = {'A', 'A', 'A', 'A', 0};
    return rle1Vector(in, 4, exp, 5);
}

static bool rle1EncRun5(void) {
    const unsigned char in[] = {'A', 'A', 'A', 'A', 'A'};
    const unsigned char exp[] = {'A', 'A', 'A', 'A', 1};
    return rle1Vector(in, 5, exp, 5);
}

static bool rle1EncRun258(void) {
    unsigned char* in = makeRun('A', 258);
    const unsigned char exp[] = {'A', 'A', 'A', 'A', 254};
    bool ok = rle1Vector(in, 258, exp, 5);
    free(in);
    return ok;
}

static bool rle1EncRun259(void) {
    unsigned char* in = makeRun('A', 259);
    const unsigned char exp[] = {'A', 'A', 'A', 'A', 255};
    bool ok = rle1Vector(in, 259, exp, 5);
    free(in);
    return ok;
}

static bool rle1EncRun260(void) {
    unsigned char* in = makeRun('A', 260);
    const unsigned char exp[] = {'A', 'A', 'A', 'A', 255, 'A'};
    bool ok = rle1Vector(in, 260, exp, 6);
    free(in);
    return ok;
}

static bool rle1EncRun263(void) {
    unsigned char* in = makeRun('A', 263);
    const unsigned char exp[] = {'A', 'A', 'A', 'A', 255,
                                 'A', 'A', 'A', 'A', 0};
    bool ok = rle1Vector(in, 263, exp, 10);
    free(in);
    return ok;
}

static bool rle1EncRun518(void) {
    unsigned char* in = makeRun('A', 518);
    const unsigned char exp[] = {'A', 'A', 'A', 'A', 255,
                                 'A', 'A', 'A', 'A', 255};
    bool ok = rle1Vector(in, 518, exp, 10);
    free(in);
    return ok;
}

static bool rle1EncRunThenOther(void) {
    const unsigned char in[] = {'A', 'A', 'A', 'A', 'B'};
    const unsigned char exp[] = {'A', 'A', 'A', 'A', 0, 'B'};
    return rle1Vector(in, 5, exp, 6);
}

static bool rle1EncTwoRuns(void) {
    const unsigned char in[] = {'A', 'A', 'A', 'A', 'A',
                                'A', 'B', 'B', 'B', 'B'};
    const unsigned char exp[] = {'A', 'A', 'A', 'A', 2, 'B', 'B', 'B', 'B', 0};
    return rle1Vector(in, 10, exp, 10);
}

static bool rle1EncZeroBytes(void) {
    const unsigned char in[] = {0, 0, 0, 0, 0, 0};
    const unsigned char exp[] = {0, 0, 0, 0, 2};
    return rle1Vector(in, 6, exp, 5);
}

static bool rle1EncNoRuns(void) {
    const unsigned char in[] = {'A', 'B', 'A', 'B', 'A', 'B'};
    return rle1Vector(in, 6, in, 6);
}

static bool rle1EncWorstCaseExpansion(void) {
    // Runs of exactly 4 are the worst case: 4 bytes -> 5 bytes.
    unsigned int n = 4000;
    unsigned char* in = malloc(n);
    for (unsigned int i = 0; i < n; i++) in[i] = (unsigned char)((i / 4) % 2);
    unsigned char map[IN_USE_MAP_SIZE] = {0};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    errors r = RLE1encode(in, n, &out, &outN, map);
    free(in);
    free(out);
    EXPECT(r == success);
    EXPECT(outN == 5000);
    return true;
}

static bool rle1EncMapRun4(void) {
    const unsigned char in[] = {'A', 'A', 'A', 'A'};
    unsigned char map[IN_USE_MAP_SIZE] = {0};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(RLE1encode((unsigned char*)in, 4, &out, &outN, map) == success);
    free(out);
    EXPECT(mapHas(map, 'A'));
    EXPECT(mapHas(map, 0));  // the length byte must be in the map too
    EXPECT(mapCount(map) == 2);
    return true;
}

static bool rle1EncMapLengthByte(void) {
    unsigned char* in = makeRun('A', 8);
    unsigned char map[IN_USE_MAP_SIZE] = {0};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    errors r = RLE1encode(in, 8, &out, &outN, map);
    free(in);
    free(out);
    EXPECT(r == success);
    EXPECT(mapHas(map, 'A'));
    EXPECT(mapHas(map, 4));
    EXPECT(mapCount(map) == 2);
    return true;
}

static bool rle1EncMapNoRuns(void) {
    const unsigned char in[] = {'A', 'B', 'C', 0xFF};
    unsigned char map[IN_USE_MAP_SIZE] = {0};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(RLE1encode((unsigned char*)in, 4, &out, &outN, map) == success);
    free(out);
    EXPECT(mapHas(map, 'A') && mapHas(map, 'B') && mapHas(map, 'C'));
    EXPECT(mapHas(map, 0xFF));
    EXPECT(mapCount(map) == 4);
    return true;
}

static bool rle1EncMapAll256(void) {
    unsigned char in[256];
    for (int i = 0; i < 256; i++) in[i] = (unsigned char)i;
    unsigned char map[IN_USE_MAP_SIZE] = {0};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(RLE1encode(in, 256, &out, &outN, map) == success);
    free(out);
    EXPECT(mapCount(map) == 256);
    return true;
}

// ============================================================================
//  RLE1decode tests
// ============================================================================

static bool rle1DecInitEmpty(void) {
    RLE1info info;
    RLE1infoInit(&info, NULL, 0);
    EXPECT(info.done);
    return true;
}

static bool rle1DecPauseBeforeLengthByte(void) {
    unsigned char enc[] = {'A', 'A', 'A', 'A', 3};
    RLE1info info;
    RLE1infoInit(&info, enc, 5);
    unsigned char* out = NULL;
    unsigned int outN = 0;

    EXPECT(RLE1decode(&info, &out, &outN, 4) == success);
    EXPECT(outN == 4);
    EXPECT(memcmp(out, "AAAA", 4) == 0);
    EXPECT(!info.done);
    EXPECT(info.charCount == SEQ_MAXLEN);
    EXPECT(info.remainingSize == 1);
    free(out);

    EXPECT(RLE1decode(&info, &out, &outN, 4) == success);
    EXPECT(outN == 3);
    EXPECT(memcmp(out, "AAA", 3) == 0);
    EXPECT(info.done);
    free(out);
    return true;
}

static bool rle1DecPendingRunAcrossChunks(void) {
    unsigned char enc[] = {'A', 'A', 'A', 'A', 255};
    RLE1info info;
    RLE1infoInit(&info, enc, 5);
    unsigned int sizes[3];
    for (int k = 0; k < 3; k++) {
        unsigned char* out = NULL;
        EXPECT(RLE1decode(&info, &out, &sizes[k], 100) == success);
        for (unsigned int i = 0; i < sizes[k]; i++) EXPECT(out[i] == 'A');
        free(out);
    }
    EXPECT(sizes[0] == 100 && sizes[1] == 100 && sizes[2] == 59);
    EXPECT(info.done);
    return true;
}

static bool rle1DecZeroLengthByte(void) {
    unsigned char enc[] = {'A', 'A', 'A', 'A', 0, 'B'};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(rle1DecodeAll(enc, 6, 64, &out, &outN));
    bool ok = bytesMatch(out, outN, (const unsigned char*)"AAAAB", 5);
    free(out);
    return ok;
}

static bool rle1DecTrailingRunOfFourExactChunk(void) {
    unsigned char enc[] = {'A', 'A', 'A', 'A', 0};
    RLE1info info;
    RLE1infoInit(&info, enc, 5);
    unsigned char* out = NULL;
    unsigned int outN = 0;

    EXPECT(RLE1decode(&info, &out, &outN, 4) == success);
    EXPECT(outN == 4);
    EXPECT(memcmp(out, "AAAA", 4) == 0);
    EXPECT(info.done);
    EXPECT(info.remainingSize == 0);
    free(out);
    return true;
}

static bool rle1DecChunkZero(void) {
    unsigned char enc[] = {'A', 'B', 'C'};
    RLE1info info;
    RLE1infoInit(&info, enc, 3);
    unsigned char* out = (unsigned char*)1;
    unsigned int outN = 99;
    EXPECT(RLE1decode(&info, &out, &outN, 0) == success);
    EXPECT(out == NULL && outN == 0);
    EXPECT(!info.done && info.remainingSize == 3);
    return true;
}

static bool rle1DecMissingLengthByteExactChunk(void) {
    unsigned char enc[] = {'A', 'A', 'A', 'A'};
    RLE1info info;
    RLE1infoInit(&info, enc, 4);
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(RLE1decode(&info, &out, &outN, 4) == corruptedData);
    EXPECT(out == NULL && outN == 0);

    RLE1infoInit(&info, enc, 4);
    EXPECT(RLE1decode(&info, &out, &outN, 64) == corruptedData);
    EXPECT(out == NULL && outN == 0);
    return true;
}

static bool rle1DecSingleCallDoneBoundaries(void) {
    // Verify single-call exact-origSize decode (how bzip2/bzip3 call RLE1decode)
    // sets info.done == true across every run boundary, including trailing runs
    // of 4, 259, 263 (259 + 4), and 0x00 runs.
    static const unsigned int lens[] = {1,   2,   3,   4,   5,   8,   258,
                                        259, 260, 262, 263, 264, 518, 522};
    unsigned char syms[] = {0x00, ' ', 'A', 0xFF};
    for (unsigned int s = 0; s < sizeof(syms); s++) {
        for (unsigned int i = 0; i < sizeof(lens) / sizeof(lens[0]); i++) {
            unsigned int n = lens[i];
            unsigned char* in = makeRun(syms[s], n);
            unsigned char* enc = NULL;
            unsigned int encN = 0;
            EXPECT(RLE1encode(in, n, &enc, &encN, NULL) == success);

            RLE1info info;
            RLE1infoInit(&info, enc, encN);
            unsigned char* dec = NULL;
            unsigned int decN = 0;
            errors st = RLE1decode(&info, &dec, &decN, n);
            bool ok = (st == success && info.done && info.remainingSize == 0 &&
                       bytesMatch(dec, decN, in, n));
            free(in);
            free(enc);
            free(dec);
            if (!ok) {
                printf("    single-call failed: sym=0x%02X len=%u\n", syms[s],
                       n);
                return false;
            }
        }
    }
    return true;
}

static bool rle1DecMixedTrailingRunOfFour(void) {
    // Run of 0x00 bytes + mixed literals + trailing 4 spaces (exact enwik9 block 150 pattern)
    unsigned char in[128];
    memset(in, 0x00, 40);
    for (int i = 40; i < 124; i++) in[i] = (unsigned char)('a' + (i % 19));
    memset(in + 124, ' ', 4);

    unsigned char* enc = NULL;
    unsigned int encN = 0;
    EXPECT(RLE1encode(in, sizeof(in), &enc, &encN, NULL) == success);
    EXPECT(encN < sizeof(in));

    RLE1info info;
    RLE1infoInit(&info, enc, encN);
    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(RLE1decode(&info, &dec, &decN, sizeof(in)) == success);
    EXPECT(info.done && info.remainingSize == 0);
    bool ok = bytesMatch(dec, decN, in, sizeof(in));
    free(enc);
    free(dec);
    return ok;
}

static bool rle1DecReinitBetweenBlocks(void) {
    unsigned char block1[] = {'B', 'A', 'A', 'A'};
    unsigned char block2[] = {'A', 'A', 'C'};
    RLE1info info;
    unsigned char* out = NULL;
    unsigned int outN = 0;

    RLE1infoInit(&info, block1, 4);
    EXPECT(RLE1decode(&info, &out, &outN, 64) == success);
    EXPECT(info.done && outN == 4);
    free(out);

    RLE1infoInit(&info, block2, 3);
    EXPECT(RLE1decode(&info, &out, &outN, 64) == success);
    EXPECT(info.done);
    bool ok = bytesMatch(out, outN, block2, 3);
    free(out);
    return ok;
}

static bool rle1RtSingle(void) {
    const unsigned char in[] = {'x'};
    return rle1RoundTripAllChunks(in, 1);
}

static bool rle1RtRunBoundaries(void) {
    static const unsigned int lens[] = {1,   2,   3,   4,   5,   6,   254,
                                        255, 256, 257, 258, 259, 260, 261,
                                        262, 263, 264, 517, 518, 519, 1000};
    for (unsigned int i = 0; i < sizeof(lens) / sizeof(lens[0]); i++) {
        unsigned char* in = makeRun('Q', lens[i]);
        bool ok = rle1RoundTripAllChunks(in, lens[i]);
        free(in);
        if (!ok) {
            printf("    (run length %u)\n", lens[i]);
            return false;
        }
    }
    return true;
}

static bool rle1RtRunsOfFour(void) {
    unsigned int n = 4000;
    unsigned char* in = malloc(n);
    for (unsigned int i = 0; i < n; i++)
        in[i] = (unsigned char)('a' + (i / 4) % 3);
    bool ok = rle1RoundTripAllChunks(in, n);
    free(in);
    return ok;
}

static bool rle1RtAll256(void) {
    unsigned char in[256];
    for (int i = 0; i < 256; i++) in[i] = (unsigned char)i;
    return rle1RoundTripAllChunks(in, 256);
}

static bool rle1RtZeroRuns(void) {
    unsigned int n = 3000;
    unsigned char* in = malloc(n);
    fillRandomRuns(in, n, 2, 600);
    bool ok = rle1RoundTripAllChunks(in, n);
    free(in);
    return ok;
}

static bool rle1RtRandom(void) {
    unsigned int n = 5000;
    unsigned char* in = malloc(n);
    fillRandom(in, n);
    bool ok = rle1RoundTripAllChunks(in, n);
    free(in);
    return ok;
}

static bool rle1RtRandomRuns(void) {
    unsigned int n = 20000;
    unsigned char* in = malloc(n);
    fillRandomRuns(in, n, 4, 700);
    bool ok = rle1RoundTripAllChunks(in, n);
    free(in);
    return ok;
}

// ============================================================================
//  RLE2 tests
// ============================================================================

static bool rle2NoZeros(void) {
    const unsigned char in[] = {1, 2, 3};
    const unsigned char exp[] = {1, 2, 3, 0, 0};
    return rle2Vector(in, 3, exp, 5);
}

static bool rle2SingleZero(void) {
    const unsigned char in[] = {0};
    const unsigned char exp[] = {0, 1, 0, 0};
    return rle2Vector(in, 1, exp, 4);
}

static bool rle2ZerosInMiddle(void) {
    const unsigned char in[] = {5, 0, 0, 0, 7};
    const unsigned char exp[] = {5, 0, 3, 7, 0, 0};
    return rle2Vector(in, 5, exp, 6);
}

static bool rle2ZerosAtEnd(void) {
    const unsigned char in[] = {1, 0, 0};
    const unsigned char exp[] = {1, 0, 2, 0, 0};
    return rle2Vector(in, 3, exp, 5);
}

static bool rle2Zeros255(void) {
    unsigned char* in = makeRun(0, 255);
    const unsigned char exp[] = {0, 255, 0, 0};
    bool ok = rle2Vector(in, 255, exp, 4);
    free(in);
    return ok;
}

static bool rle2Zeros256(void) {
    unsigned char* in = makeRun(0, 256);
    const unsigned char exp[] = {0, 255, 0, 1, 0, 0};
    bool ok = rle2Vector(in, 256, exp, 6);
    free(in);
    return ok;
}

static bool rle2Zeros510(void) {
    unsigned char* in = makeRun(0, 510);
    const unsigned char exp[] = {0, 255, 0, 255, 0, 0};
    bool ok = rle2Vector(in, 510, exp, 6);
    free(in);
    return ok;
}

static bool rle2Zeros511(void) {
    unsigned char* in = makeRun(0, 511);
    const unsigned char exp[] = {0, 255, 0, 255, 0, 1, 0, 0};
    bool ok = rle2Vector(in, 511, exp, 8);
    free(in);
    return ok;
}

static bool rle2WorstCase(void) {
    unsigned int n = 1000;
    unsigned char* in = malloc(n);
    for (unsigned int i = 0; i < n; i++) in[i] = (i % 2) ? 9 : 0;
    unsigned char* out = NULL;
    unsigned int outN = 0;
    errors r = RLE2encode(in, n, &out, &outN, NULL);
    free(out);
    bool ok = r == success && outN == 1502 && rle2RoundTrip(in, n);
    free(in);
    return ok;
}

static bool rle2DecZeroExpectedSize(void) {
    unsigned char input[] = {0, 0};
    unsigned char* output = (unsigned char*)1;
    unsigned int outSize = 1;

    errors err = RLE2decode(input, sizeof(input), &output, &outSize, 0);
    if (err != success) {
        printf("FAIL: Expected success for 0 expected size, got %d\n", err);
        return false;
    }
    if (output != NULL || outSize != 0) {
        printf("FAIL: Expected output=NULL and outSize=0\n");
        return false;
    }
    return true;
}

static bool rle2DecIgnoresAfterEob(void) {
    const unsigned char enc[] = {7, 0, 0, 9, 9};
    unsigned char* dec = NULL;
    unsigned int decN = 0;
    EXPECT(RLE2decode((unsigned char*)enc, 5, &dec, &decN, 10) ==
           corruptedData);
    bool ok = (decN == 0 && dec == NULL);
    free(dec);
    return ok;
}

static bool rle2DecOnlyEob(void) {
    const unsigned char enc[] = {0, 0};
    unsigned char* dec = NULL;
    unsigned int decN = 99;
    EXPECT(RLE2decode((unsigned char*)enc, 2, &dec, &decN, 0) == success);
    EXPECT(decN == 0);
    free(dec);
    return true;
}

static bool rle2DecTruncatedEscape(void) {
    const unsigned char enc[] = {7, 0};
    return rle2DecodeExpectError(enc, 2, 10);
}

static bool rle2DecMissingEob(void) {
    const unsigned char enc[] = {7, 8, 0, 3};
    return rle2DecodeExpectError(enc, 4, 10);
}

static bool rle2DecZeroRunOverflow(void) {
    const unsigned char enc[] = {0, 10, 0, 0};
    return rle2DecodeExpectError(enc, 4, 5);
}

static bool rle2DecLiteralOverflow(void) {
    const unsigned char enc[] = {1, 2, 3, 0, 0};
    return rle2DecodeExpectError(enc, 5, 2);
}

static bool rle2RtRandomWithZeros(void) {
    unsigned int n = 50000;
    unsigned char* in = malloc(n);
    unsigned int i = 0;
    while (i < n) {
        if (rng() % 10 < 7) {
            unsigned int r = 1 + rng() % 700;
            while (r-- > 0 && i < n) in[i++] = 0;
        } else {
            in[i++] = (unsigned char)(1 + rng() % 255);
        }
    }
    bool ok = rle2RoundTrip(in, n);
    free(in);
    return ok;
}

static bool rle2RtAllZeros(void) {
    unsigned int n = 100000;
    unsigned char* in = makeRun(0, n);
    bool ok = rle2RoundTrip(in, n);
    free(in);
    return ok;
}

static bool rle2EncEmptyAndFreqMap(void) {
    unsigned int freq[ALPHABET_SIZE] = {0};
    unsigned char* out = NULL;
    unsigned int outN = 0;
    EXPECT(RLE2encode(NULL, 0, &out, &outN, freq) == success);
    EXPECT(outN == 2 && out[0] == 0 && out[1] == 0);
    EXPECT(freq[0] == 2);
    for (int i = 1; i < ALPHABET_SIZE; i++) EXPECT(freq[i] == 0);
    free(out);

    // Non-empty input: freqMap must match exact byte counts in RLE2 output
    unsigned int n = 20000;
    unsigned char* in = malloc(n);
    fillRandomRuns(in, n, 8, 400);
    memset(freq, 0, sizeof(freq));
    EXPECT(RLE2encode(in, n, &out, &outN, freq) == success);

    unsigned int actualFreq[ALPHABET_SIZE] = {0};
    for (unsigned int i = 0; i < outN; i++) actualFreq[out[i]]++;
    bool ok = (memcmp(freq, actualFreq, sizeof(freq)) == 0);
    free(in);
    free(out);
    return ok;
}

static bool rle2DecEmptyAndShortStream(void) {
    // Empty input when expecting >0 bytes -> corrupted
    EXPECT(rle2DecodeExpectError((const unsigned char*)"", 0, 5));
    // Valid EOB reached early (decoded fewer bytes than expected) -> corrupted
    const unsigned char shortEob[] = {1, 2, 0, 0};
    EXPECT(rle2DecodeExpectError(shortEob, sizeof(shortEob), 5));
    return true;
}

// ============================================================================

static const testEntry tests[] = {
    // RLE1encode
    {"RLE1encode: empty input", rle1EncEmpty},
    {"RLE1encode: single byte", rle1EncSingle},
    {"RLE1encode: run of 3 (no length byte)", rle1EncRun3},
    {"RLE1encode: run of 4 -> length 0", rle1EncRun4},
    {"RLE1encode: run of 5 -> length 1", rle1EncRun5},
    {"RLE1encode: run of 258 -> length 254", rle1EncRun258},
    {"RLE1encode: run of 259 -> length 255 (max)", rle1EncRun259},
    {"RLE1encode: run of 260 -> max + 1 literal", rle1EncRun260},
    {"RLE1encode: run of 263 -> two full groups", rle1EncRun263},
    {"RLE1encode: run of 518 -> two max groups", rle1EncRun518},
    {"RLE1encode: run of 4 followed by other byte", rle1EncRunThenOther},
    {"RLE1encode: two consecutive runs", rle1EncTwoRuns},
    {"RLE1encode: run of 0x00 bytes", rle1EncZeroBytes},
    {"RLE1encode: no runs stays unchanged", rle1EncNoRuns},
    {"RLE1encode: worst-case expansion is exactly +25%",
     rle1EncWorstCaseExpansion},
    {"RLE1encode: inUseMap includes length byte 0", rle1EncMapRun4},
    {"RLE1encode: inUseMap includes length byte 4", rle1EncMapLengthByte},
    {"RLE1encode: inUseMap exact for literals", rle1EncMapNoRuns},
    {"RLE1encode: inUseMap all 256 symbols", rle1EncMapAll256},
    // RLE1decode
    {"RLE1infoInit: empty input is done", rle1DecInitEmpty},
    {"RLE1decode: pause right before length byte",
     rle1DecPauseBeforeLengthByte},
    {"RLE1decode: pending run spans chunks", rle1DecPendingRunAcrossChunks},
    {"RLE1decode: length byte 0", rle1DecZeroLengthByte},
    {"RLE1decode: trailing run of 4 exact chunk",
     rle1DecTrailingRunOfFourExactChunk},
    {"RLE1decode: chunk size 0", rle1DecChunkZero},
    {"RLE1decode: missing length byte at exact chunk -> corrupted",
     rle1DecMissingLengthByteExactChunk},
    {"RLE1decode: single-call done across all run boundaries",
     rle1DecSingleCallDoneBoundaries},
    {"RLE1decode: mixed data + trailing run of 4 (single call)",
     rle1DecMixedTrailingRunOfFour},
    {"RLE1decode: re-init between blocks", rle1DecReinitBetweenBlocks},
    {"RLE1 round trip: single byte", rle1RtSingle},
    {"RLE1 round trip: run length boundaries", rle1RtRunBoundaries},
    {"RLE1 round trip: runs of exactly 4", rle1RtRunsOfFour},
    {"RLE1 round trip: all 256 symbols", rle1RtAll256},
    {"RLE1 round trip: long 0x00/0x01 runs", rle1RtZeroRuns},
    {"RLE1 round trip: random bytes", rle1RtRandom},
    {"RLE1 round trip: random long runs", rle1RtRandomRuns},
    // RLE2
    {"RLE2: no zeros", rle2NoZeros},
    {"RLE2: single zero", rle2SingleZero},
    {"RLE2: zeros in middle", rle2ZerosInMiddle},
    {"RLE2: zeros at end", rle2ZerosAtEnd},
    {"RLE2: 255 zeros (one full chunk)", rle2Zeros255},
    {"RLE2: 256 zeros (chunk + 1)", rle2Zeros256},
    {"RLE2: 510 zeros (two full chunks)", rle2Zeros510},
    {"RLE2: 511 zeros", rle2Zeros511},
    {"RLE2: worst-case expansion", rle2WorstCase},
    {"RLE2decode: 0 expected size", rle2DecZeroExpectedSize},
    {"RLE2decode: trailing garbage -> corrupted", rle2DecIgnoresAfterEob},
    {"RLE2decode: only EOB", rle2DecOnlyEob},
    {"RLE2decode: truncated escape -> corrupted", rle2DecTruncatedEscape},
    {"RLE2decode: missing EOB -> corrupted", rle2DecMissingEob},
    {"RLE2decode: zero run overflow -> corrupted", rle2DecZeroRunOverflow},
    {"RLE2decode: literal overflow -> corrupted", rle2DecLiteralOverflow},
    {"RLE2 round trip: MTF-like data", rle2RtRandomWithZeros},
    {"RLE2 round trip: 100k zeros", rle2RtAllZeros},
    {"RLE2encode: empty input and exact freqMap verification",
     rle2EncEmptyAndFreqMap},
    {"RLE2decode: empty input / early EOB -> corrupted",
     rle2DecEmptyAndShortStream},
};

int main(void) {
    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
