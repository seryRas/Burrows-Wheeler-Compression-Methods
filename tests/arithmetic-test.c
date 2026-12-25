#include "../arithmeticEncoding.h"
#include "test-common.h"

// AI GENERATED FILE

static bool roundTripBits(const unsigned char* bits, const uint16_t* probs,
                          unsigned int bitCount, unsigned int capacity,
                          unsigned int* encodedSizeOut) {
    ArithmeticEncoder enc;
    if (arithmeticEncoderInit(&enc, capacity) != success) {
        printf("    arithmeticEncoderInit failed\n");
        return false;
    }

    for (unsigned int i = 0; i < bitCount; i++) {
        errors st = arithmeticEncodeBit(&enc, bits[i], probs[i]);
        if (st != success) {
            printf("    arithmeticEncodeBit failed at bit %u (err=%d)\n", i,
                   st);
            arithmeticEncoderFree(&enc);
            return false;
        }
    }

    errors st = arithmeticEncoderFlush(&enc);
    if (st != success) {
        printf("    arithmeticEncoderFlush failed (err=%d)\n", st);
        arithmeticEncoderFree(&enc);
        return false;
    }

    if (encodedSizeOut) *encodedSizeOut = enc.size;

    ArithmeticDecoder dec;
    st = arithmeticDecoderInit(&dec, enc.buf, enc.size);
    if (st != success) {
        printf("    arithmeticDecoderInit failed (err=%d)\n", st);
        arithmeticEncoderFree(&enc);
        return false;
    }

    for (unsigned int i = 0; i < bitCount; i++) {
        int got = arithmeticDecodeBit(&dec, probs[i]);
        if (got != (bits[i] ? 1 : 0)) {
            printf("    bit mismatch at %u: got %d, expected %d (prob=%u)\n",
                   i, got, bits[i] ? 1 : 0, probs[i]);
            arithmeticEncoderFree(&enc);
            return false;
        }
    }

    if (dec.underflow || dec.pos != dec.size) {
        printf("    stream framing error: underflow=%d pos=%u size=%u\n",
               dec.underflow, dec.pos, dec.size);
        arithmeticEncoderFree(&enc);
        return false;
    }

    arithmeticEncoderFree(&enc);
    return true;
}

static bool testSingleBits(void) {
    uint16_t probs[] = {AE_MIN_PROB, 100, AE_PROB_SCALE / 2, 32000,
                        AE_MAX_PROB};
    for (int p = 0; p < 5; p++) {
        for (unsigned char b = 0; b <= 1; b++) {
            EXPECT(roundTripBits(&b, &probs[p], 1, 16, NULL));
        }
    }
    return true;
}

static bool testAllZerosAndAllOnes(void) {
    unsigned int n = 10000;
    unsigned char* bits = calloc(n, 1);
    uint16_t* probs = malloc(n * sizeof(uint16_t));
    EXPECT(bits && probs);

    // All zeros with prob = 1 (almost certain 0 -> huge compression!)
    for (unsigned int i = 0; i < n; i++) probs[i] = AE_MIN_PROB;
    unsigned int encSize = 0;
    bool ok = roundTripBits(bits, probs, n, n, &encSize);
    EXPECT(ok);
    EXPECT(encSize < 16);

    // All ones with prob = 32767 (almost certain 1 -> huge compression!)
    memset(bits, 1, n);
    for (unsigned int i = 0; i < n; i++) probs[i] = AE_MAX_PROB;
    ok = roundTripBits(bits, probs, n, n, &encSize);
    free(bits);
    free(probs);
    EXPECT(ok);
    EXPECT(encSize < 16);
    return true;
}

static bool testExtremeMismatch(void) {
    // Predict 1 with 99.997% certainty, but send 0 (and vice versa)
    unsigned int n = 200;
    unsigned char* bits = malloc(n);
    uint16_t* probs = malloc(n * sizeof(uint16_t));
    EXPECT(bits && probs);

    for (unsigned int i = 0; i < n; i++) {
        bits[i] = (unsigned char)(i & 1);
        probs[i] = bits[i] ? AE_MIN_PROB : AE_MAX_PROB;
    }

    // Worst-case expansion is ~15 bits per bit -> ~2 bytes per bit
    bool ok = roundTripBits(bits, probs, n, n * 4 + 16, NULL);
    free(bits);
    free(probs);
    return ok;
}

static bool testRandomBitsAndRandomProbs(void) {
    unsigned int n = 200000;
    unsigned char* bits = malloc(n);
    uint16_t* probs = malloc(n * sizeof(uint16_t));
    EXPECT(bits && probs);

    rngState = 20261212;
    for (unsigned int i = 0; i < n; i++) {
        bits[i] = (unsigned char)(rng() & 1);
        probs[i] = (uint16_t)(AE_MIN_PROB + (rng() % AE_MAX_PROB));
    }

    bool ok = roundTripBits(bits, probs, n, n, NULL);
    free(bits);
    free(probs);
    return ok;
}

static bool testSkewedCompressionRatio(void) {
    // 100,000 bits where ~1% are 1s and prob = 328 (~1%)
    // Theoretical entropy: 100000 * H(0.01) / 8 ~= 1010 bytes (vs 12500 raw)
    unsigned int n = 100000;
    unsigned char* bits = malloc(n);
    uint16_t* probs = malloc(n * sizeof(uint16_t));
    EXPECT(bits && probs);

    rngState = 424242;
    for (unsigned int i = 0; i < n; i++) {
        bits[i] = (rng() % 100 == 0) ? 1 : 0;
        probs[i] = 328;  // 328 / 32768 ~= 1.00%
    }

    unsigned int encSize = 0;
    bool ok = roundTripBits(bits, probs, n, n / 8, &encSize);
    free(bits);
    free(probs);
    EXPECT(ok);
    EXPECT(encSize < 1300);
    return true;
}

static bool testAdaptiveOrder0RoundTrip(void) {
    const char* text =
        "caaa! Burrows-Wheeler Transform + Adaptive Arithmetic Coding test. "
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa "
        "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb ";
    unsigned int textLen = (unsigned int)strlen(text);
    unsigned int reps = 50;
    unsigned int totalBytes = textLen * reps;
    unsigned char* input = malloc(totalBytes);
    EXPECT(input != NULL);
    for (unsigned int i = 0; i < reps; i++) {
        memcpy(input + i * textLen, text, textLen);
    }

    // Encode with simple adaptive Order-0 bit model
    uint16_t model[256];
    for (int i = 0; i < 256; i++) model[i] = AE_PROB_SCALE / 2;

    ArithmeticEncoder enc;
    EXPECT(arithmeticEncoderInit(&enc, totalBytes) == success);
    for (unsigned int i = 0; i < totalBytes; i++) {
        unsigned int ctx = 1;
        for (int b = 7; b >= 0; b--) {
            unsigned char bit = (input[i] >> b) & 1;
            uint16_t p = model[ctx];
            EXPECT(arithmeticEncodeBit(&enc, bit, p) == success);
            if (bit)
                model[ctx] = (uint16_t)(p + ((AE_PROB_SCALE - p) >> 4));
            else
                model[ctx] = (uint16_t)(p - (p >> 4));
            if (model[ctx] < AE_MIN_PROB) model[ctx] = AE_MIN_PROB;
            if (model[ctx] > AE_MAX_PROB) model[ctx] = AE_MAX_PROB;
            ctx = (ctx << 1) | bit;
        }
    }
    EXPECT(arithmeticEncoderFlush(&enc) == success);
    EXPECT(enc.size < totalBytes / 2);

    // Decode with identical adaptive Order-0 bit model
    for (int i = 0; i < 256; i++) model[i] = AE_PROB_SCALE / 2;
    ArithmeticDecoder dec;
    EXPECT(arithmeticDecoderInit(&dec, enc.buf, enc.size) == success);

    unsigned char* decoded = malloc(totalBytes);
    EXPECT(decoded != NULL);
    for (unsigned int i = 0; i < totalBytes; i++) {
        unsigned int ctx = 1;
        for (int b = 0; b < 8; b++) {
            uint16_t p = model[ctx];
            int bit = arithmeticDecodeBit(&dec, p);
            if (bit)
                model[ctx] = (uint16_t)(p + ((AE_PROB_SCALE - p) >> 4));
            else
                model[ctx] = (uint16_t)(p - (p >> 4));
            if (model[ctx] < AE_MIN_PROB) model[ctx] = AE_MIN_PROB;
            if (model[ctx] > AE_MAX_PROB) model[ctx] = AE_MAX_PROB;
            ctx = (ctx << 1) | (unsigned int)bit;
        }
        decoded[i] = (unsigned char)(ctx & 0xFF);
    }

    bool ok = bytesMatch(decoded, totalBytes, input, totalBytes);
    arithmeticEncoderFree(&enc);
    free(decoded);
    free(input);
    return ok;
}

static bool testResultBiggerEarlyAbort(void) {
    ArithmeticEncoder enc;
    // Capacity 0 -> immediately returns resultBigger on flush
    EXPECT(arithmeticEncoderInit(&enc, 0) == success);
    EXPECT(arithmeticEncoderFlush(&enc) == resultBigger);
    arithmeticEncoderFree(&enc);

    // Tiny capacity (4 bytes) with 64 random 50/50 bits -> must return
    // resultBigger
    EXPECT(arithmeticEncoderInit(&enc, 4) == success);
    rngState = 999;
    errors st = success;
    for (int i = 0; i < 64 && st == success; i++) {
        st = arithmeticEncodeBit(&enc, (unsigned char)(rng() & 1),
                                 AE_PROB_SCALE / 2);
    }
    if (st == success) st = arithmeticEncoderFlush(&enc);
    arithmeticEncoderFree(&enc);
    EXPECT(st == resultBigger);
    return true;
}

static bool testConfigAndCorruptedErrors(void) {
    ArithmeticEncoder enc;
    EXPECT(arithmeticEncoderInit(&enc, 32) == success);
    EXPECT(arithmeticEncodeBit(&enc, 1, 0) == configError);
    EXPECT(arithmeticEncodeBit(&enc, 0, AE_PROB_SCALE) == configError);
    arithmeticEncoderFree(&enc);

    ArithmeticDecoder dec;
    unsigned char shortBuf[3] = {0x12, 0x34, 0x56};
    EXPECT(arithmeticDecoderInit(&dec, NULL, 10) == corruptedData);
    EXPECT(arithmeticDecoderInit(&dec, shortBuf, 0) == corruptedData);
    EXPECT(arithmeticDecoderInit(&dec, shortBuf, 3) == corruptedData);
    return true;
}

static bool testZeroBitsAndExactCapacity(void) {
    // 0 bits encoded: flush writes 4 bytes; exact capacity 4 succeeds, 3 fails
    ArithmeticEncoder enc;
    EXPECT(arithmeticEncoderInit(&enc, 4) == success);
    EXPECT(arithmeticEncoderFlush(&enc) == success);
    EXPECT(enc.size == 4);
    ArithmeticDecoder dec;
    EXPECT(arithmeticDecoderInit(&dec, enc.buf, enc.size) == success);
    arithmeticEncoderFree(&enc);

    EXPECT(arithmeticEncoderInit(&enc, 3) == success);
    EXPECT(arithmeticEncoderFlush(&enc) == resultBigger);
    arithmeticEncoderFree(&enc);

    // Exact capacity on a non-trivial bit stream: encSize succeeds, encSize-1 fails
    unsigned char bits[500];
    uint16_t probs[500];
    rngState = 112233;
    for (int i = 0; i < 500; i++) {
        bits[i] = (unsigned char)(rng() & 1);
        probs[i] = (uint16_t)(AE_MIN_PROB + (rng() % AE_MAX_PROB));
    }
    unsigned int exactN = 0;
    EXPECT(roundTripBits(bits, probs, 500, 1000, &exactN));
    EXPECT(exactN > 4);
    EXPECT(roundTripBits(bits, probs, 500, exactN, NULL));

    // exactN - 1 must abort with resultBigger
    EXPECT(arithmeticEncoderInit(&enc, exactN - 1) == success);
    errors st = success;
    for (int i = 0; i < 500 && st == success; i++)
        st = arithmeticEncodeBit(&enc, bits[i], probs[i]);
    if (st == success) st = arithmeticEncoderFlush(&enc);
    arithmeticEncoderFree(&enc);
    EXPECT(st == resultBigger);
    return true;
}

static bool testNarrowRangeAndBoundaryProbs(void) {
    // Stress narrow range (high - low -> 1) and boundary probabilities
    // (1, 2, 16383, 16384, 16385, 32766, 32767) with worst-case flips.
    uint16_t bprobs[] = {AE_MIN_PROB,
                         AE_MIN_PROB + 1,
                         AE_PROB_SCALE / 2 - 1,
                         AE_PROB_SCALE / 2,
                         AE_PROB_SCALE / 2 + 1,
                         AE_MAX_PROB - 1,
                         AE_MAX_PROB};
    unsigned int n = 10000;
    unsigned char* bits = malloc(n);
    uint16_t* probs = malloc(n * sizeof(uint16_t));
    EXPECT(bits && probs);

    for (unsigned int i = 0; i < n; i++) {
        probs[i] = bprobs[i % 7];
        // Deliberately trigger long near-zero-range runs & surprises
        bits[i] = (unsigned char)(((i / 17) ^ i) & 1);
    }

    bool ok = roundTripBits(bits, probs, n, n * 4 + 16, NULL);
    free(bits);
    free(probs);
    return ok;
}

int main(void) {
    testEntry tests[] = {
        {"Arithmetic: single bits across extreme probs", testSingleBits},
        {"Arithmetic: 10k all-0 and all-1 compression",
         testAllZerosAndAllOnes},
        {"Arithmetic: extreme probability mismatch", testExtremeMismatch},
        {"Arithmetic: 200k random bits with random probs",
         testRandomBitsAndRandomProbs},
        {"Arithmetic: 100k skewed bits (1% ones) compression ratio",
         testSkewedCompressionRatio},
        {"Arithmetic: adaptive Order-0 byte round-trip",
         testAdaptiveOrder0RoundTrip},
        {"Arithmetic: capacity overflow -> resultBigger",
         testResultBiggerEarlyAbort},
        {"Arithmetic: invalid prob & short input errors",
         testConfigAndCorruptedErrors},
        {"Arithmetic: 0 bits & exact capacity boundary",
         testZeroBitsAndExactCapacity},
        {"Arithmetic: narrow-range & boundary probabilities stress",
         testNarrowRangeAndBoundaryProbs},
    };

    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
