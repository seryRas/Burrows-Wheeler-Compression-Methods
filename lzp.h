#ifndef LZP_H
#define LZP_H

#include "errors.h"

#define BITS64TO16 48
#define HASHING_PRIME 0x9E3779B97F4A7C15ULL
#define ESCAPE_BYTE 0x0B
#define MIN_SKIP_BYTES 0x0C
#define ESCAPE_OVERFLOW 0xFF

errors LZPencode(unsigned char* input, unsigned char* output,
                 unsigned int inputSize, unsigned int* outputSize,
                 unsigned char sequenceSize, unsigned char skipBytesSize);

errors LZPdecode(unsigned char* input, unsigned char* output,
                 unsigned int inputSize, unsigned int* outputSize,
                 unsigned char sequenceSize, unsigned int expectedOutputSize);

#endif