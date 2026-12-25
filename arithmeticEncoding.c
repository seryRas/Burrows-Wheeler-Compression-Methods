#include "arithmeticEncoding.h"

#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>

static inline errors writeByte(ArithmeticEncoder* enc) {
    if (enc->size >= enc->capacity) return resultBigger;

    enc->buf[enc->size++] = TOP_B_UINT32(enc->low);
    return success;
}

static inline errors encodeBit(ArithmeticEncoder* enc, unsigned char bit,
                               uint16_t prob) {
    if (prob > AE_MAX_PROB || prob < AE_MIN_PROB) return configError;

    uint32_t midPoint = GET_MID(enc->high, enc->low, prob);
    if (bit)
        enc->high = midPoint;
    else
        enc->low = midPoint + 1;

    while (TOP_B_UINT32(enc->high) == TOP_B_UINT32(enc->low)) {
        errors res = writeByte(enc);
        if (res != success) return res;
        enc->high = (enc->high << CHAR_BIT) + 0xFF;
        enc->low = enc->low << CHAR_BIT;
    }
    return success;
}

static inline int decodeBit(ArithmeticDecoder* dec, uint16_t prob) {
    uint32_t midPoint = GET_MID(dec->high, dec->low, prob);
    int bit;
    if (dec->code <= midPoint) {
        bit = 1;
        dec->high = midPoint;
    } else {
        bit = 0;
        dec->low = midPoint + 1;
    }

    while (TOP_B_UINT32(dec->high) == TOP_B_UINT32(dec->low)) {
        dec->high = (dec->high << CHAR_BIT) + 0xFF;
        dec->low = dec->low << CHAR_BIT;
        unsigned char next = 0;
        if (dec->pos < dec->size) {
            next = dec->buf[dec->pos++];
        } else {
            dec->underflow = true;
        }
        dec->code = (dec->code << CHAR_BIT) | next;
    }
    return bit;
}

errors arithmeticEncoderInit(ArithmeticEncoder* enc, unsigned int capacity) {
    enc->low = 0;
    enc->high = UINT32_MAX;
    enc->size = 0;
    if (capacity == 0) {
        enc->buf = NULL;
    } else {
        enc->buf = malloc(capacity);
        if (!enc->buf) {
            enc->capacity = 0;
            return mallocErr;
        }
    }
    enc->capacity = capacity;
    return success;
}

errors arithmeticEncodeBit(ArithmeticEncoder* enc, unsigned char bit,
                           uint16_t prob) {
    return encodeBit(enc, bit, prob);
}

errors arithmeticEncoderFlush(ArithmeticEncoder* enc) {
    for (size_t i = 0; i < sizeof(uint32_t); i++) {
        errors res = writeByte(enc);
        if (res != success) return res;
        enc->low = enc->low << CHAR_BIT;
    }
    return success;
}

void arithmeticEncoderFree(ArithmeticEncoder* enc) {
    free(enc->buf);
    enc->buf = NULL;
    enc->size = 0;
    enc->capacity = 0;
}

errors arithmeticDecoderInit(ArithmeticDecoder* dec, const unsigned char* input,
                             unsigned int inputSize) {
    if (!input || inputSize < sizeof(uint32_t)) return corruptedData;

    dec->low = 0;
    dec->high = UINT32_MAX;
    dec->code = 0;
    dec->buf = input;
    dec->pos = 0;
    dec->size = inputSize;
    dec->underflow = false;

    for (size_t i = 0; i < sizeof(uint32_t); i++) {
        dec->code = (dec->code << CHAR_BIT) | dec->buf[dec->pos++];
    }
    return success;
}

int arithmeticDecodeBit(ArithmeticDecoder* dec, uint16_t prob) {
    return decodeBit(dec, prob);
}

// ---------------- context mixing

static void cmStateInit(CMState* cm) {
    for (int i = 0; i < B_COMBINATIONS; i++) {
        cm->ord0Tree[i] = AE_PROB_SCALE / 2;
    }

    for (int j = 0; j < B_COMBINATIONS; j++) {
        for (int i = 0; i < B_COMBINATIONS; i++) {
            cm->ord1Tree[j][i] = AE_PROB_SCALE / 2;
        }
    }

    for (int s = 0; s < SSE_CONTEXTS; s++) {
        for (int i = 0; i < SSE_NODES; i++) {
            uint32_t v = (uint32_t)i << SSE_STEP_BITS;
            if (v < AE_MIN_PROB) v = AE_MIN_PROB;
            if (v > AE_MAX_PROB) v = AE_MAX_PROB;
            cm->sseTable[s][i] = (uint16_t)v;
        }
    }

    cm->c1 = 0;
    cm->c2 = 0;
    cm->run = 0;
}

static inline void updateProb(uint16_t* slot, uint8_t learningRate, bool bit) {
    uint32_t prob = *slot;
    if (bit)
        prob += (AE_PROB_SCALE - prob) >> learningRate;
    else
        prob -= prob >> learningRate;
    *slot = (uint16_t)prob;
}

static inline uint16_t cmPredict(const uint16_t* ord0Row, const uint16_t* c1Row,
                                 const uint16_t* c2Row, const uint16_t* sseRow,
                                 unsigned int ctx, unsigned int* sseIdxOut) {
    uint32_t p0 = ord0Row[ctx];
    uint32_t p1 = c1Row[ctx];
    uint32_t p2 = c2Row[ctx];
    uint32_t p = (p0 + (p1 << 1) + p2) >> 2;

    unsigned int idx = p >> SSE_STEP_BITS;
    unsigned int rem = p & SSE_STEP_MASK;
    uint32_t v0 = sseRow[idx];
    uint32_t v1 = sseRow[idx + 1];
    uint32_t sse = (v0 * (SSE_STEP - rem) + v1 * rem) >> SSE_STEP_BITS;

    *sseIdxOut = idx;
    return (uint16_t)((p + sse + sse + sse) >> 2);
}

static inline void cmUpdate(uint16_t* ord0Row, uint16_t* c1Row,
                            uint16_t* sseRow, unsigned int ctx,
                            unsigned int sseIdx, uint8_t learningRate,
                            uint8_t sseRate, bool bit) {
    updateProb(&ord0Row[ctx], learningRate, bit);
    updateProb(&c1Row[ctx], learningRate, bit);
    updateProb(&sseRow[sseIdx], sseRate, bit);
    updateProb(&sseRow[sseIdx + 1], sseRate, bit);
}

static inline void cmFinishByte(CMState* cm, unsigned char byte) {
    cm->run = (byte == cm->c1) ? 1 : 0;
    cm->c2 = cm->c1;
    cm->c1 = byte;
}

errors cmEncode(const unsigned char* input, unsigned int inputSize,
                unsigned char** output, unsigned int* outputSize,
                uint8_t learningRate) {
    *output = NULL;
    *outputSize = 0;

    if (learningRate < CM_MIN_RATE || learningRate > CM_MAX_RATE) {
        return configError;
    }

    if (inputSize == 0) {
        return success;
    }

    CMState* cm = malloc(sizeof(CMState));
    if (!cm) return mallocErr;
    cmStateInit(cm);

    ArithmeticEncoder enc;
    errors st = arithmeticEncoderInit(&enc, inputSize);
    if (st != success) {
        free(cm);
        return st;
    }

    uint16_t* ord0Row = cm->ord0Tree;
    uint8_t sseRate = (uint8_t)(learningRate + 1);

    for (unsigned int i = 0; i < inputSize; i++) {
        unsigned char byte = input[i];
        unsigned int ctx = 1;
        uint16_t* c1Row = cm->ord1Tree[cm->c1];
        const uint16_t* c2Row = cm->ord1Tree[cm->c2];
        uint16_t* sseRow =
            cm->sseTable[((unsigned int)cm->run << CHAR_BIT) | cm->c1];

        for (int b = CHAR_BIT - 1; b >= 0; b--) {
            unsigned char bit = (byte >> b) & 1;
            unsigned int sseIdx;
            uint16_t prob =
                cmPredict(ord0Row, c1Row, c2Row, sseRow, ctx, &sseIdx);

            st = encodeBit(&enc, bit, prob);
            if (st != success) {
                arithmeticEncoderFree(&enc);
                free(cm);
                return st;
            }

            cmUpdate(ord0Row, c1Row, sseRow, ctx, sseIdx, learningRate, sseRate,
                     bit != 0);
            ctx = (ctx << 1) | bit;
        }

        cmFinishByte(cm, byte);
    }

    st = arithmeticEncoderFlush(&enc);
    free(cm);
    if (st != success) {
        arithmeticEncoderFree(&enc);
        return st;
    }

    *output = enc.buf;
    *outputSize = enc.size;
    return success;
}

errors cmDecode(const unsigned char* input, unsigned int inputSize,
                unsigned char** output, unsigned int* outputSize,
                unsigned int expectedOutputSize, uint8_t learningRate) {
    *output = NULL;
    *outputSize = 0;

    if (learningRate < CM_MIN_RATE || learningRate > CM_MAX_RATE) {
        return configError;
    }

    if (expectedOutputSize == 0) {
        return success;
    }

    ArithmeticDecoder dec;
    errors st = arithmeticDecoderInit(&dec, input, inputSize);
    if (st != success) return st;

    CMState* cm = malloc(sizeof(CMState));
    if (!cm) return mallocErr;
    cmStateInit(cm);

    unsigned char* decoded = malloc(expectedOutputSize);
    if (!decoded) {
        free(cm);
        return mallocErr;
    }

    uint16_t* ord0Row = cm->ord0Tree;
    uint8_t sseRate = (uint8_t)(learningRate + 1);

    for (unsigned int i = 0; i < expectedOutputSize; i++) {
        unsigned int ctx = 1;
        uint16_t* c1Row = cm->ord1Tree[cm->c1];
        const uint16_t* c2Row = cm->ord1Tree[cm->c2];
        uint16_t* sseRow =
            cm->sseTable[((unsigned int)cm->run << CHAR_BIT) | cm->c1];

        for (int b = 0; b < CHAR_BIT; b++) {
            unsigned int sseIdx;
            uint16_t prob =
                cmPredict(ord0Row, c1Row, c2Row, sseRow, ctx, &sseIdx);

            int bit = decodeBit(&dec, prob);
            cmUpdate(ord0Row, c1Row, sseRow, ctx, sseIdx, learningRate, sseRate,
                     bit != 0);
            ctx = (ctx << 1) | (unsigned int)bit;
        }

        unsigned char byte = (unsigned char)(ctx & 0xFF);
        decoded[i] = byte;
        cmFinishByte(cm, byte);
    }

    free(cm);
    if (dec.underflow || dec.pos != dec.size) {
        free(decoded);
        return corruptedData;
    }
    *output = decoded;
    *outputSize = expectedOutputSize;
    return success;
}
