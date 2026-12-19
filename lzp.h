#ifndef LZP_H
#define LZP_H

#include <limits.h>

#include "errors.h"

#define BITS64TO16 48
#define HASHING_PRIME 0x9E3779B97F4A7C15ULL
#define LZP_HASH_TABLE_SIZE (1u << 16)
#define ESCAPE_BYTE 0x0B
#define MIN_SEQUENCE_SIZE 2
#define MAX_SEQUENCE_SIZE 8
#define MIN_SKIP_BYTES 0x0C
#define ESCAPE_OVERFLOW 0xFF
#define LZP_CONTEXT_MASK(seqSize)              \
    (((seqSize) == MAX_SEQUENCE_SIZE) ? ~0ULL  \
                                      : ((1ULL << ((seqSize) * CHAR_BIT)) - 1ULL))

errors LZPencode(unsigned char* input, unsigned char* output,
                 unsigned int inputSize, unsigned int* outputSize,
                 unsigned int outputCapacity, unsigned char sequenceSize,
                 unsigned char skipBytesSize);

errors LZPdecode(unsigned char* input, unsigned char* output,
                 unsigned int inputSize, unsigned int* outputSize,
                 unsigned char sequenceSize, unsigned int expectedOutputSize);

#endif