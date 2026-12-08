#include "lzp.h"

#include <stdint.h>
#include <stdlib.h>

uint16_t hash(uint64_t input) {
    return (uint16_t)((input * HASHING_PRIME) >> BITS64TO16);
}

errors LZPencode(unsigned char* input, unsigned char* output,
                 unsigned int inputSize, unsigned int* outputSize,
                 unsigned char sequenceSize, unsigned char skipBytesSize) {
    if (sequenceSize == 0 || sequenceSize > 8 ||
        skipBytesSize < MIN_SKIP_BYTES)
        return generalError;

    *outputSize = 0;

    if (inputSize < sequenceSize) {
        for (unsigned int i = 0; i < inputSize; i++)
            output[(*outputSize)++] = input[i];
        return success;
    }

    unsigned int* hashTable = calloc(__UINT16_MAX__ + 1, sizeof(unsigned int));
    if (!hashTable) return mallocErr;
    uint64_t context = 0;
    uint64_t mask =
        (sequenceSize == 8) ? ~0ULL : ((1ULL << (sequenceSize * 8)) - 1ULL);
    unsigned int index = 0;
    while (index < sequenceSize) {
        context = context << 8;
        context += input[index];
        output[(*outputSize)++] = input[index++];
    }
    hashTable[hash(context)] = index;

    while (index < inputSize) {
        context = (context << 8) & mask;
        context += input[index];
        uint16_t h = hash(context);
        if (hashTable[h] != 0) {
            unsigned int matchingCount = 0;
            unsigned int position = hashTable[h];
            output[(*outputSize)++] = input[index];
            if (input[index++] == ESCAPE_BYTE)
                output[(*outputSize)++] = ESCAPE_BYTE;

            hashTable[h] = index;

            while (index + matchingCount < inputSize &&
                   input[position + matchingCount] ==
                       input[index + matchingCount])
                matchingCount++;

            if (matchingCount >= skipBytesSize) {
                index += matchingCount;
                output[(*outputSize)++] = ESCAPE_BYTE;
                while (matchingCount >= ESCAPE_OVERFLOW) {
                    matchingCount -= ESCAPE_OVERFLOW;
                    output[(*outputSize)++] = ESCAPE_OVERFLOW;
                }

                output[(*outputSize)++] = matchingCount;

                context = 0;
                for (unsigned int k = index - sequenceSize; k < index; k++) {
                    context = (context << 8) | input[k];
                }
            }
        } else {
            output[(*outputSize)++] = input[index];
            if (input[index++] == ESCAPE_BYTE)
                output[(*outputSize)++] = ESCAPE_BYTE;
            hashTable[h] = index;
        }
    }
    free(hashTable);
    return success;
}
