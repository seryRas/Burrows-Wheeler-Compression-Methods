#include "lzp.h"

#include <stdint.h>
#include <stdlib.h>

uint16_t hash(uint64_t input) {
    return (uint16_t)((input * HASHING_PRIME) >> BITS64TO16);
}

errors LZPencode(unsigned char* input, unsigned char* output,
                 unsigned int inputSize, unsigned int* outputSize,
                 unsigned char sequenceSize, unsigned char skipBytesSize) {
    if (sequenceSize == 0 || sequenceSize > 8 || skipBytesSize < MIN_SKIP_BYTES)
        return configError;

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

errors LZPdecode(unsigned char* input, unsigned char* output,
                 unsigned int inputSize, unsigned int* outputSize,
                 unsigned char sequenceSize, unsigned int expectedOutputSize) {
    if (sequenceSize == 0 || sequenceSize > 8) return configError;

    *outputSize = 0;

    if (inputSize < sequenceSize) {
        if (inputSize != expectedOutputSize) return corruptedData;
        for (unsigned int i = 0; i < inputSize; i++)
            output[(*outputSize)++] = input[i];
        return success;
    }

    if (sequenceSize > expectedOutputSize) return corruptedData;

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
    unsigned int prevPos = 0;

    while (index < inputSize) {
        if (input[index] == ESCAPE_BYTE) {
            if ((++index) >= inputSize) {
                free(hashTable);
                return corruptedData;
            }
            if (input[index] == ESCAPE_BYTE) {
                if (*outputSize >= expectedOutputSize) {
                    free(hashTable);
                    return corruptedData;
                }
                index++;
                output[(*outputSize)++] = ESCAPE_BYTE;
                context = ((context << 8) | ESCAPE_BYTE) & mask;
                uint16_t h = hash(context);
                prevPos = hashTable[h];
                hashTable[h] = *outputSize;
            } else {
                if (prevPos == 0) {
                    free(hashTable);
                    return corruptedData;
                }
                unsigned int remainingOut = expectedOutputSize - *outputSize;
                unsigned int seqLen = 0;
                while (index < inputSize && input[index] == ESCAPE_OVERFLOW) {
                    if (ESCAPE_OVERFLOW > remainingOut - seqLen) {
                        free(hashTable);
                        return corruptedData;
                    }
                    seqLen += ESCAPE_OVERFLOW;
                    index++;
                }
                if (index >= inputSize ||
                    input[index] > remainingOut - seqLen) {
                    free(hashTable);
                    return corruptedData;
                }
                seqLen += input[index++];

                for (unsigned int i = 0; i < seqLen; i++) {
                    output[(*outputSize)++] = output[prevPos + i];
                }

                context = 0;
                for (unsigned int k = *outputSize - sequenceSize;
                     k < *outputSize; k++) {
                    context = (context << 8) | output[k];
                }
                prevPos = 0;
            }
        } else {
            if (*outputSize >= expectedOutputSize) {
                free(hashTable);
                return corruptedData;
            }
            unsigned char c = input[index++];
            output[(*outputSize)++] = c;
            context = ((context << 8) | c) & mask;
            uint16_t h = hash(context);
            prevPos = hashTable[h];
            hashTable[h] = *outputSize;
        }
    }
    free(hashTable);
    if (*outputSize != expectedOutputSize) return corruptedData;
    return success;
}
