#include "arithmeticEncoding.h"

#include <limits.h>
#include <stdlib.h>

static inline errors writeByte(ArithmeticEncoder* enc) {
    if (enc->size >= enc->capacity) return resultBigger;

    enc->buf[enc->size++] = TOP_B_UINT32(enc->low);
    return success;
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

    for (size_t i = 0; i < sizeof(uint32_t); i++) {
        dec->code = (dec->code << CHAR_BIT) | dec->buf[dec->pos++];
    }
    return success;
}

int arithmeticDecodeBit(ArithmeticDecoder* dec, uint16_t prob) {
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
        unsigned char next = (dec->pos < dec->size) ? dec->buf[dec->pos++] : 0;
        dec->code = (dec->code << CHAR_BIT) | next;
    }
    return bit;
}
