#ifndef ARITHMETIC_ENCODING_H
#define ARITHMETIC_ENCODING_H

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>

#include "errors.h"

#define AE_PROB_BITS 15
#define AE_PROB_SCALE (1u << AE_PROB_BITS)  // 32768
#define AE_MIN_PROB 1
#define AE_MAX_PROB (AE_PROB_SCALE - 1)  // 32767
#define TOP_B_UINT32(num) ((unsigned char)((num) >> 24))
#define GET_MID(high, low, prob) \
    ((low) + (uint32_t)(((uint64_t)((high) - (low)) * (prob)) >> AE_PROB_BITS))

#define B_COMBINATIONS 256
#define SSE_CONTEXTS (2 * B_COMBINATIONS)
#define SSE_BUCKETS 16
#define SSE_NODES (SSE_BUCKETS + 1)
#define SSE_STEP_BITS (AE_PROB_BITS - 4)  // 11 (2048 per bucket)
#define SSE_STEP (1u << SSE_STEP_BITS)
#define SSE_STEP_MASK (SSE_STEP - 1u)

#define CM_MIN_RATE 1
#define CM_MAX_RATE (AE_PROB_BITS - 2)
#define CM_DEFAULT_RATE 4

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
    bool underflow;            // true if decodeBit read past end of input
} ArithmeticDecoder;

typedef struct {
    uint16_t ord0Tree[B_COMBINATIONS];
    uint16_t ord1Tree[B_COMBINATIONS][B_COMBINATIONS];
    uint16_t sseTable[SSE_CONTEXTS][SSE_NODES];
    unsigned char c1;
    unsigned char c2;
    unsigned char run;
} CMState;

errors arithmeticEncoderInit(ArithmeticEncoder* enc,
                             unsigned int initialCapacity);

errors arithmeticEncodeBit(ArithmeticEncoder* enc, unsigned char bit,
                           uint16_t prob);

errors arithmeticEncoderFlush(ArithmeticEncoder* enc);

void arithmeticEncoderFree(ArithmeticEncoder* enc);

errors arithmeticDecoderInit(ArithmeticDecoder* dec, const unsigned char* input,
                             unsigned int inputSize);

int arithmeticDecodeBit(ArithmeticDecoder* dec, uint16_t prob);

errors cmEncode(const unsigned char* input, unsigned int inputSize,
                unsigned char** output, unsigned int* outputSize,
                uint8_t learningRate);

errors cmDecode(const unsigned char* input, unsigned int inputSize,
                unsigned char** output, unsigned int* outputSize,
                unsigned int expectedOutputSize, uint8_t learningRate);

#endif
