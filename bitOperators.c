#ifndef BIT_OPERATORS_C
#define BIT_OPERATORS_C

#include <limits.h>
#include <stdlib.h>

#include "errors.h"

#define UINT_BITS (sizeof(unsigned int) * CHAR_BIT)
#define TOP_BYTE_SHIFT (UINT_BITS - CHAR_BIT)

typedef struct {
    unsigned int leftoverBits;
    unsigned char bitAmount;
    size_t outputIdx;
} writerData;

typedef struct {
    unsigned int incomingBits;
    unsigned char bitAmount;
    unsigned char zeroPadBits;
    size_t inputIdx;
    size_t inputSize;
} readerData;

static inline void writeData(unsigned char size, unsigned int value,
                             unsigned char* output, writerData* data) {
    data->leftoverBits |= value << (UINT_BITS - data->bitAmount - size);
    data->bitAmount += size;
    while (data->bitAmount >= CHAR_BIT) {
        output[data->outputIdx++] =
            (unsigned char)(data->leftoverBits >> TOP_BYTE_SHIFT);
        data->leftoverBits <<= CHAR_BIT;
        data->bitAmount -= CHAR_BIT;
    }
}

static inline void readerFillData(unsigned char* input, readerData* data) {
    while (data->bitAmount <= TOP_BYTE_SHIFT) {
        unsigned char byte = 0;
        if (data->inputIdx < data->inputSize) {
            byte = input[data->inputIdx++];
        } else {
            data->zeroPadBits += CHAR_BIT;
        }
        data->incomingBits |=
            ((unsigned int)byte) << (TOP_BYTE_SHIFT - data->bitAmount);
        data->bitAmount += CHAR_BIT;
    }
}

static inline unsigned short readerGetBits(unsigned char amount,
                                           readerData* data,
                                           unsigned char* input) {
    if (data->bitAmount < amount) readerFillData(input, data);
    return (unsigned short)(data->incomingBits >> (UINT_BITS - amount));
}

static inline void readerMoveBits(unsigned char amount, readerData* data) {
    data->incomingBits = data->incomingBits << amount;
    data->bitAmount -= amount;
}

#endif