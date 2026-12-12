#ifndef ARITHMETIC_ENCODING_H
#define ARITHMETIC_ENCODING_H

#include <limits.h>
#include <stdint.h>

#include "errors.h"

#define AE_PROB_BITS 15
#define AE_PROB_SCALE (1u << AE_PROB_BITS)  // 32768
#define AE_MIN_PROB 1
#define AE_MAX_PROB (AE_PROB_SCALE - 1)  // 32767
#define TOP_B_UINT32(num) ((unsigned char)((num) >> 24))
#define GET_MID(high, low, prob) \
    ((low) + (uint32_t)(((uint64_t)((high) - (low)) * (prob)) >> AE_PROB_BITS))

typedef struct {
    uint32_t low;           // lower bound
    uint32_t high;          // upper bound
    unsigned char* buf;     // output
    unsigned int size;      // current buf index
    unsigned int capacity;  // buf capacity
} ArithmeticEncoder;

typedef struct {
    uint32_t low;              // lower bound
    uint32_t high;             // upper bound
    uint32_t code;             // current 32-bit window from input stream
    const unsigned char* buf;  // input
    unsigned int pos;          // current position in input
    unsigned int size;         // input size
} ArithmeticDecoder;

errors arithmeticEncoderInit(ArithmeticEncoder* enc,
                             unsigned int initialCapacity);

errors arithmeticEncodeBit(ArithmeticEncoder* enc, unsigned char bit,
                           uint16_t prob);

errors arithmeticEncoderFlush(ArithmeticEncoder* enc);

void arithmeticEncoderFree(ArithmeticEncoder* enc);

errors arithmeticDecoderInit(ArithmeticDecoder* dec, const unsigned char* input,
                             unsigned int inputSize);

int arithmeticDecodeBit(ArithmeticDecoder* dec, uint16_t prob);

#endif
