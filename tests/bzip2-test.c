#include "../bzip2.h"
#include "test-common.h"

// AI GENERATED FILE
// ============================================================================
//  Pipeline helpers
// ============================================================================

static unsigned int buildDict(const unsigned char* inUseMap,
                              unsigned char* dict) {
    unsigned int size = 0;
    for (unsigned int i = 0; i < ALPHABET_SIZE; i++) {
        if (inUseMap[i / 8] & (1 << (i % 8))) dict[size++] = (unsigned char)i;
    }
    return size;
}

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

static bool freePipelineBuffers(bool ok, unsigned char* rle1,
                                unsigned char* bwt, unsigned char* mtf,
                                unsigned char* rle2, unsigned char* mtfDec,
                                unsigned char* bwtDec, unsigned char* rle1Dec,
                                unsigned char* final) {
    free(rle1);
    free(bwt);
    free(mtf);
    free(rle2);
    free(mtfDec);
    free(bwtDec);
    free(rle1Dec);
    free(final);
    return ok;
}

// Full compress -> decompress through every step, checking invariants at each
// stage so a failure points to the step that broke.
static bool pipelineRoundTrip(const unsigned char* input, unsigned int n,
                              unsigned int chunk) {
    unsigned char *rle1 = NULL, *bwt = NULL, *mtf = NULL, *rle2 = NULL;
    unsigned char *mtfDec = NULL, *bwtDec = NULL, *rle1Dec = NULL,
                  *final = NULL;
    unsigned int rle1N = 0, rle2N = 0, mtfDecN = 0, finalN = 0;
    unsigned char dict[ALPHABET_SIZE];
    unsigned int dictN = 0;
    bzip2Header header;
    memset(&header, 0, sizeof(header));

    // ---- compress ----
    if (RLE1encode((unsigned char*)input, n, &rle1, &rle1N, header.inUseMap) !=
        success) {
        printf("    RLE1encode failed\n");
        return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                                   rle1Dec, final);
    }
    {
        unsigned char seen[IN_USE_MAP_SIZE] = {0};
        for (unsigned int i = 0; i < rle1N; i++)
            seen[rle1[i] / 8] |= (unsigned char)(1 << (rle1[i] % 8));
        if (memcmp(seen, header.inUseMap, IN_USE_MAP_SIZE) != 0) {
            printf("    inUseMap does not match RLE1 output\n");
            return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec,
                                       bwtDec, rle1Dec, final);
        }
    }

    bwt = malloc(rle1N);
    if (bwtTransform(rle1, rle1N, bwt, &header.bwtIndex) != success) {
        printf("    bwtTransform failed\n");
        return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                                   rle1Dec, final);
    }
    if (header.bwtIndex > rle1N) {
        printf("    bwtIndex %u out of range\n", header.bwtIndex);
        return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                                   rle1Dec, final);
    }

    dictN = buildDict(header.inUseMap, dict);
    mtf = malloc(rle1N);
    if (MTFencode(bwt, rle1N, mtf, dict, dictN) != success) {
        printf("    MTFencode failed\n");
        return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                                   rle1Dec, final);
    }
    for (unsigned int i = 0; i < rle1N; i++) {
        if (mtf[i] >= dictN) {
            printf("    MTF index %u >= dictSize %u\n", mtf[i], dictN);
            return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec,
                                       bwtDec, rle1Dec, final);
        }
    }

    if (RLE2encode(mtf, rle1N, &rle2, &rle2N, NULL) != success) {
        printf("    RLE2encode failed\n");
        return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                                   rle1Dec, final);
    }

    // ---- decompress ----
    if (RLE2decode(rle2, rle2N, &mtfDec, &mtfDecN, rle1N) != success ||
        !bytesMatch(mtfDec, mtfDecN, mtf, rle1N)) {
        printf("    RLE2decode stage mismatch\n");
        return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                                   rle1Dec, final);
    }

    dictN = buildDict(header.inUseMap, dict);
    bwtDec = malloc(rle1N);
    if (MTFdecode(mtfDec, rle1N, bwtDec, dict, dictN) != success ||
        !bytesMatch(bwtDec, rle1N, bwt, rle1N)) {
        printf("    MTFdecode stage mismatch\n");
        return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                                   rle1Dec, final);
    }

    rle1Dec = malloc(rle1N);
    if (bwtRetransform(bwtDec, rle1N, rle1Dec, header.bwtIndex) != success ||
        !bytesMatch(rle1Dec, rle1N, rle1, rle1N)) {
        printf("    bwtRetransform stage mismatch\n");
        return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                                   rle1Dec, final);
    }

    if (!rle1DecodeAll(rle1Dec, rle1N, chunk, &final, &finalN) ||
        !bytesMatch(final, finalN, input, n)) {
        printf("    RLE1decode stage mismatch\n");
        return freePipelineBuffers(false, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                                   rle1Dec, final);
    }

    return freePipelineBuffers(true, rle1, bwt, mtf, rle2, mtfDec, bwtDec,
                               rle1Dec, final);
}

static bool pipelineAllChunks(const unsigned char* in, unsigned int n) {
    static const unsigned int pc[] = {1, 7, 4096};
    for (unsigned int i = 0; i < 3; i++) {
        if (!pipelineRoundTrip(in, n, pc[i])) {
            printf("    (RLE1 decode chunk size %u)\n", pc[i]);
            return false;
        }
    }
    return true;
}

// ============================================================================
//  Full pipeline tests
// ============================================================================

static bool pipeSingleByte(void) {
    const unsigned char in[] = {'A'};
    return pipelineAllChunks(in, 1);
}

static bool pipeTwoBytes(void) {
    return pipelineAllChunks((const unsigned char*)"AB", 2);
}

static bool pipeBanana(void) {
    return pipelineAllChunks((const unsigned char*)"banana", 6);
}

static bool pipeText(void) {
    const char* text =
        "The quick brown fox jumps over the lazy dog. "
        "Pack my box with five dozen liquor jugs!!!!!!!! "
        "How vexingly quick daft zebras jump.\n\n\n\n\n\n"
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    return pipelineAllChunks((const unsigned char*)text,
                             (unsigned int)strlen(text));
}

static bool pipeAllSame(void) {
    unsigned char* in = makeRun('x', 10000);
    bool ok = pipelineAllChunks(in, 10000);
    free(in);
    return ok;
}

static bool pipeRunBoundaries(void) {
    static const unsigned int lens[] = {3, 4, 5, 258, 259, 260, 263, 518, 519};
    for (unsigned int i = 0; i < sizeof(lens) / sizeof(lens[0]); i++) {
        unsigned char* in = makeRun('a', lens[i]);
        bool ok = pipelineAllChunks(in, lens[i]);
        free(in);
        if (!ok) {
            printf("    (run length %u)\n", lens[i]);
            return false;
        }
    }
    return true;
}

static bool pipeAllZeros(void) {
    unsigned char* in = makeRun(0, 100000);
    bool ok = pipelineAllChunks(in, 100000);
    free(in);
    return ok;
}

static bool pipeAll256(void) {
    unsigned char in[512];
    for (int i = 0; i < 512; i++) in[i] = (unsigned char)(i % 256);
    return pipelineAllChunks(in, 512);
}

static bool pipeBinaryAlternating(void) {
    unsigned int n = 5000;
    unsigned char* in = malloc(n);
    for (unsigned int i = 0; i < n; i++) in[i] = (i % 2) ? 0xFF : 0x00;
    bool ok = pipelineAllChunks(in, n);
    free(in);
    return ok;
}

static bool pipeFibonacci(void) {
    unsigned int n = 10000;
    unsigned char* in = calloc(n, 1);
    in[0] = 'b';
    in[1] = 'a';
    unsigned int la = 1, lb = 1, pos = 2;
    while (pos < n) {
        unsigned int len = la;
        if (pos + len > n) len = n - pos;
        memcpy(in + pos, in + pos - la - lb, len);
        pos += len;
        unsigned int t = la;
        la += lb;
        lb = t;
    }
    bool ok = pipelineAllChunks(in, n);
    free(in);
    return ok;
}

static bool pipeRandom(void) {
    unsigned int n = 50000;
    unsigned char* in = malloc(n);
    fillRandom(in, n);
    bool ok = pipelineAllChunks(in, n);
    free(in);
    return ok;
}

static bool pipeRandomRuns(void) {
    unsigned int n = 100000;
    unsigned char* in = malloc(n);
    fillRandomRuns(in, n, 6, 600);
    bool ok = pipelineAllChunks(in, n);
    free(in);
    return ok;
}

static bool pipeManySmallSizes(void) {
    unsigned char in[64];
    for (unsigned int n = 1; n <= 64; n++) {
        for (unsigned int rep = 0; rep < 20; rep++) {
            fillRandomRuns(in, n, 3, 8);
            if (!pipelineRoundTrip(in, n, 5)) {
                printf("    (size %u, rep %u)\n", n, rep);
                return false;
            }
        }
    }
    return true;
}

// ============================================================================
//  Full bzip2 block compress/decompress end-to-end tests
// ============================================================================

static bool bzipBlockRoundTrip(const unsigned char* in, unsigned int n) {
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip2CompressBlock((unsigned char*)in, n, &comp, &compN) == success);
    if (n == 0) {
        EXPECT(comp == NULL && compN == 0);
        return true;
    }
    EXPECT(comp != NULL && compN > sizeof(bzip2Header));

    unsigned char* decomp = NULL;
    unsigned int decompN = 0;
    EXPECT(bzip2DecompressBlock(comp, compN, &decomp, &decompN) == success);
    EXPECT(decompN == n);
    bool ok = bytesMatch(decomp, decompN, in, n);
    free(comp);
    free(decomp);
    return ok;
}

static bool bzipRtEmpty(void) { return bzipBlockRoundTrip(NULL, 0); }

static bool bzipRtSingleByte(void) {
    const unsigned char in[] = {'Z'};
    return bzipBlockRoundTrip(in, 1);
}

static bool bzipRtTwoBytes(void) {
    return bzipBlockRoundTrip((const unsigned char*)"AB", 2);
}

static bool bzipRtBanana(void) {
    return bzipBlockRoundTrip((const unsigned char*)"banana", 6);
}

static bool bzipRtText(void) {
    const char* text =
        "Bzip2 full block compression with Canonical Huffman, RLE, MTF, and BWT! "
        "The quick brown fox jumps over the lazy dog. 1234567890.";
    return bzipBlockRoundTrip((const unsigned char*)text,
                              (unsigned int)strlen(text));
}

static bool bzipRtAllSame(void) {
    unsigned char* in = makeRun('M', 10000);
    bool ok = bzipBlockRoundTrip(in, 10000);
    free(in);
    return ok;
}

static bool bzipRtAllZeros(void) {
    unsigned char* in = makeRun(0, 50000);
    bool ok = bzipBlockRoundTrip(in, 50000);
    free(in);
    return ok;
}

static bool bzipRtAll256(void) {
    unsigned char in[512];
    for (int i = 0; i < 512; i++) in[i] = (unsigned char)(i % 256);
    return bzipBlockRoundTrip(in, 512);
}

static bool bzipRtRandom(void) {
    unsigned int n = 50000;
    unsigned char* in = malloc(n);
    fillRandom(in, n);
    bool ok = bzipBlockRoundTrip(in, n);
    free(in);
    return ok;
}

static bool bzipRtRandomRuns(void) {
    unsigned int n = 50000;
    unsigned char* in = malloc(n);
    fillRandomRuns(in, n, 8, 300);
    bool ok = bzipBlockRoundTrip(in, n);
    free(in);
    return ok;
}

static bool bzipRtManySmallSizes(void) {
    unsigned char in[64];
    for (unsigned int n = 1; n <= 64; n++) {
        fillRandomRuns(in, n, 4, 10);
        if (!bzipBlockRoundTrip(in, n)) {
            printf("    (size %u failed)\n", n);
            return false;
        }
    }
    return true;
}

static bool bzipDecTruncatedHeader(void) {
    unsigned char shortIn[5] = {0};
    unsigned char* decomp = NULL;
    unsigned int decompN = 0;
    EXPECT(bzip2DecompressBlock(shortIn, sizeof(shortIn), &decomp, &decompN) ==
           corruptedData);
    EXPECT(decomp == NULL && decompN == 0);
    return true;
}

static bool bzipDecTruncatedPayload(void) {
    const unsigned char in[] = "Testing payload truncation detection!";
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip2CompressBlock((unsigned char*)in, sizeof(in), &comp, &compN) ==
           success);

    unsigned char* decomp = NULL;
    unsigned int decompN = 0;
    EXPECT(bzip2DecompressBlock(comp, sizeof(bzip2Header) + 2, &decomp,
                                &decompN) == corruptedData);
    EXPECT(decomp == NULL && decompN == 0);
    free(comp);
    return true;
}

static bool bzipRtTrailingRunsAndBoundaries(void) {
    // Specifically test blocks ending with runs of 3, 4, 5, 258, 259, 260, 263,
    // and 518 identical bytes (including spaces and 0x00), both standalone and
    // preceded by mixed data.
    static const unsigned int tailLens[] = {3, 4, 5, 258, 259, 260, 263, 518};
    unsigned char tailChars[] = {' ', 0x00, 'A', 0xFF};
    for (unsigned int c = 0; c < sizeof(tailChars); c++) {
        for (unsigned int i = 0; i < sizeof(tailLens) / sizeof(tailLens[0]);
             i++) {
            unsigned int tlen = tailLens[i];
            unsigned int n = 128 + tlen;
            unsigned char* buf = malloc(n);
            for (unsigned int j = 0; j < 128; j++)
                buf[j] = (unsigned char)('a' + (j % 23));
            memset(buf + 128, tailChars[c], tlen);
            bool ok = bzipBlockRoundTrip(buf, n);
            free(buf);
            if (!ok) {
                printf("    failed trailing char=0x%02X len=%u\n", tailChars[c],
                       tlen);
                return false;
            }
        }
    }
    return true;
}

static bool bzipRtDeepHuffmanAndUniform256(void) {
    // 1. Uniform all-256 symbols (depthCounts[8] == 256 edge case)
    unsigned int n256 = 256 * 40;
    unsigned char* u = malloc(n256);
    for (unsigned int i = 0; i < n256; i++) u[i] = (unsigned char)(i % 256);
    bool ok = bzipBlockRoundTrip(u, n256);
    free(u);
    if (!ok) return false;

    // 2. Highly skewed distribution pushing Huffman depth > 15 inside bzip2
    unsigned int n = 120000;
    unsigned char* sk = malloc(n);
    rngState = 987654;
    for (unsigned int i = 0; i < n; i++) {
        unsigned int r = rng() % 1000;
        if (r < 700)
            sk[i] = 'e';
        else if (r < 850)
            sk[i] = 't';
        else if (r < 930)
            sk[i] = 'a';
        else if (r < 970)
            sk[i] = 'o';
        else
            sk[i] = (unsigned char)(rng() % 256);
    }
    ok = bzipBlockRoundTrip(sk, n);
    free(sk);
    return ok;
}

static bool bzipDecCorruptedHeaders(void) {
    const char* msg =
        "Payload for bzip2 header corruption validation! AAAAAAAAAA    ";
    unsigned char* comp = NULL;
    unsigned int compN = 0;
    EXPECT(bzip2CompressBlock((unsigned char*)msg, (unsigned int)strlen(msg),
                              &comp, &compN) == success);

    unsigned char* work = malloc(compN);
    unsigned char* decomp = NULL;
    unsigned int decompN = 0;

    // 1. rle1Size == 0 with origSize > 0 -> corruptedData
    memcpy(work, comp, compN);
    bzip2Header hdr;
    memcpy(&hdr, work, sizeof(bzip2Header));
    hdr.rle1Size = 0;
    memcpy(work, &hdr, sizeof(bzip2Header));
    EXPECT(bzip2DecompressBlock(work, compN, &decomp, &decompN) ==
           corruptedData);
    EXPECT(decomp == NULL && decompN == 0);

    // 2. rle2Size == 0 with origSize > 0 -> corruptedData
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip2Header));
    hdr.rle2Size = 0;
    memcpy(work, &hdr, sizeof(bzip2Header));
    EXPECT(bzip2DecompressBlock(work, compN, &decomp, &decompN) ==
           corruptedData);
    EXPECT(decomp == NULL && decompN == 0);

    // 3. bwtIndex == 0 and bwtIndex > rle1Size -> corruptedData
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip2Header));
    hdr.bwtIndex = 0;
    memcpy(work, &hdr, sizeof(bzip2Header));
    EXPECT(bzip2DecompressBlock(work, compN, &decomp, &decompN) ==
           corruptedData);
    hdr.bwtIndex = hdr.rle1Size + 1;
    memcpy(work, &hdr, sizeof(bzip2Header));
    EXPECT(bzip2DecompressBlock(work, compN, &decomp, &decompN) ==
           corruptedData);
    EXPECT(decomp == NULL && decompN == 0);

    // 4. origSize smaller than decoded RLE1 stream (triggers !rle1Info.done)
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip2Header));
    hdr.origSize -= 5;
    memcpy(work, &hdr, sizeof(bzip2Header));
    EXPECT(bzip2DecompressBlock(work, compN, &decomp, &decompN) ==
           corruptedData);
    EXPECT(decomp == NULL && decompN == 0);

    // 5. origSize larger than decoded RLE1 stream -> corruptedData
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip2Header));
    hdr.origSize += 5;
    memcpy(work, &hdr, sizeof(bzip2Header));
    EXPECT(bzip2DecompressBlock(work, compN, &decomp, &decompN) ==
           corruptedData);
    EXPECT(decomp == NULL && decompN == 0);

    // 6. Empty inUseMap -> corruptedData
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip2Header));
    memset(hdr.inUseMap, 0, IN_USE_MAP_SIZE);
    memcpy(work, &hdr, sizeof(bzip2Header));
    EXPECT(bzip2DecompressBlock(work, compN, &decomp, &decompN) ==
           corruptedData);
    EXPECT(decomp == NULL && decompN == 0);

    // 7. Oversubscribed Huffman header embedded inside bzip2 block
    memcpy(work, comp, compN);
    memset(work + sizeof(bzip2Header), 1, HUFFMAN_HEADER);
    EXPECT(bzip2DecompressBlock(work, compN, &decomp, &decompN) ==
           corruptedData);
    EXPECT(decomp == NULL && decompN == 0);

    // 8. compressedSize == HUFFMAN_HEADER (0 payload bytes after Huffman header)
    memcpy(work, comp, compN);
    memcpy(&hdr, work, sizeof(bzip2Header));
    hdr.compressedSize = HUFFMAN_HEADER;
    memcpy(work, &hdr, sizeof(bzip2Header));
    EXPECT(bzip2DecompressBlock(work, (unsigned int)sizeof(bzip2Header) +
                                          HUFFMAN_HEADER,
                                &decomp, &decompN) == corruptedData);
    EXPECT(decomp == NULL && decompN == 0);

    free(work);
    free(comp);
    return true;
}

static bool bzipRtCorpusAndFuzz(void) {
    // 100 randomized structured/run blocks
    unsigned char buf[2048];
    rngState = 314159;
    for (int t = 0; t < 100; t++) {
        unsigned int n = 1 + (rng() % sizeof(buf));
        unsigned int alpha = 1 + (rng() % 32);
        fillRandomRuns(buf, n, alpha, 300);
        if (!bzipBlockRoundTrip(buf, n)) {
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
        bool ok = (rd == (size_t)sz) &&
                  bzipBlockRoundTrip(data, (unsigned int)sz);
        free(data);
        if (!ok) {
            printf("    corpus %s failed\n", files[f]);
            return false;
        }
    }
    return true;
}

// ============================================================================

static const testEntry tests[] = {
    // Pipeline
    {"Pipeline: single byte", pipeSingleByte},
    {"Pipeline: two bytes", pipeTwoBytes},
    {"Pipeline: banana", pipeBanana},
    {"Pipeline: text", pipeText},
    {"Pipeline: 10k identical bytes", pipeAllSame},
    {"Pipeline: RLE1 run boundaries", pipeRunBoundaries},
    {"Pipeline: 100k zero bytes", pipeAllZeros},
    {"Pipeline: all 256 symbols", pipeAll256},
    {"Pipeline: alternating 0x00/0xFF", pipeBinaryAlternating},
    {"Pipeline: Fibonacci string", pipeFibonacci},
    {"Pipeline: 50k random bytes", pipeRandom},
    {"Pipeline: 100k random runs", pipeRandomRuns},
    {"Pipeline: every size 1..64", pipeManySmallSizes},
    // Full Bzip2 Block Compression & Decompression
    {"Bzip2 block round trip: empty input", bzipRtEmpty},
    {"Bzip2 block round trip: single byte", bzipRtSingleByte},
    {"Bzip2 block round trip: two bytes", bzipRtTwoBytes},
    {"Bzip2 block round trip: banana", bzipRtBanana},
    {"Bzip2 block round trip: text paragraph", bzipRtText},
    {"Bzip2 block round trip: 10k identical bytes", bzipRtAllSame},
    {"Bzip2 block round trip: 50k zero bytes", bzipRtAllZeros},
    {"Bzip2 block round trip: all 256 symbols", bzipRtAll256},
    {"Bzip2 block round trip: 50k random bytes", bzipRtRandom},
    {"Bzip2 block round trip: 50k random runs", bzipRtRandomRuns},
    {"Bzip2 block round trip: sizes 1..64", bzipRtManySmallSizes},
    {"Bzip2 decompress: truncated header -> corrupted", bzipDecTruncatedHeader},
    {"Bzip2 decompress: truncated payload -> corrupted",
     bzipDecTruncatedPayload},
    {"Bzip2 block round trip: trailing runs & RLE1 boundaries",
     bzipRtTrailingRunsAndBoundaries},
    {"Bzip2 block round trip: uniform 256 & deep >15-bit Huffman",
     bzipRtDeepHuffmanAndUniform256},
    {"Bzip2 decompress: corrupted headers & embedded Huffman -> corrupted",
     bzipDecCorruptedHeaders},
    {"Bzip2 block round trip: 100 fuzz blocks + corpus files",
     bzipRtCorpusAndFuzz},
};

int main(void) {
    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
