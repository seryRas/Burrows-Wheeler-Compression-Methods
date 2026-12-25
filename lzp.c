#include "lzp.h"

#include <stdint.h>
#include <stdlib.h>

uint16_t hash(uint64_t input) {
    return (uint16_t)((input * HASHING_PRIME) >> BITS64TO16);
}

errors LZPencode(unsigned char* input, unsigned char* output,
                 unsigned int inputSize, unsigned int* outputSize,
                 unsigned int outputCapacity, unsigned char sequenceSize,
                 unsigned char skipBytesSize) {
    if (sequenceSize < MIN_SEQUENCE_SIZE || sequenceSize > MAX_SEQUENCE_SIZE ||
        skipBytesSize < MIN_SKIP_BYTES)
        return configError;

    *outputSize = 0;

    if (inputSize < sequenceSize) {
        if (inputSize > outputCapacity) return resultBigger;
        for (unsigned int i = 0; i < inputSize; i++) output[i] = input[i];
        *outputSize = inputSize;
        return success;
    }

    if (sequenceSize > outputCapacity) return resultBigger;

    unsigned int* hashTable = calloc(LZP_HASH_TABLE_SIZE, sizeof(unsigned int));
    if (!hashTable) return mallocErr;

    uint64_t context = 0;
    uint64_t mask = LZP_CONTEXT_MASK(sequenceSize);
    unsigned int index = 0;
    unsigned int outSize = 0;
    while (index < sequenceSize) {
        context = (context << CHAR_BIT) | input[index];
        output[outSize++] = input[index++];
    }
    hashTable[hash(context)] = index;

    while (index < inputSize) {
        unsigned char c = input[index];
        context = ((context << CHAR_BIT) & mask) | c;
        uint16_t h = hash(context);
        unsigned int position = hashTable[h];

        if (c == ESCAPE_BYTE) {
            if (outputCapacity - outSize < 2) {
                free(hashTable);
                return resultBigger;
            }
            output[outSize++] = ESCAPE_BYTE;
            output[outSize++] = ESCAPE_BYTE;
        } else {
            if (outSize >= outputCapacity) {
                free(hashTable);
                return resultBigger;
            }
            output[outSize++] = c;
        }

        index++;
        hashTable[h] = index;

        if (position != 0) {
            unsigned int matchingCount = 0;
            while (matchingCount < inputSize - index &&
                   input[position + matchingCount] ==
                       input[index + matchingCount]) {
                matchingCount++;
            }

            if (matchingCount >= skipBytesSize) {
                unsigned int tokenBytes =
                    2u + (matchingCount / ESCAPE_OVERFLOW);
                if (outputCapacity - outSize < tokenBytes) {
                    free(hashTable);
                    return resultBigger;
                }

                index += matchingCount;
                output[outSize++] = ESCAPE_BYTE;
                while (matchingCount >= ESCAPE_OVERFLOW) {
                    matchingCount -= ESCAPE_OVERFLOW;
                    output[outSize++] = ESCAPE_OVERFLOW;
                }
                output[outSize++] = (unsigned char)matchingCount;

                context = 0;
                for (unsigned int k = index - sequenceSize; k < index; k++) {
                    context = (context << CHAR_BIT) | input[k];
                }
            }
        }
    }

    free(hashTable);
    *outputSize = outSize;
    return success;
}

errors LZPdecode(unsigned char* input, unsigned char* output,
                 unsigned int inputSize, unsigned int* outputSize,
                 unsigned char sequenceSize, unsigned int expectedOutputSize) {
    if (sequenceSize < MIN_SEQUENCE_SIZE || sequenceSize > MAX_SEQUENCE_SIZE)
        return configError;

    *outputSize = 0;

    if (inputSize < sequenceSize) {
        if (inputSize != expectedOutputSize) return corruptedData;
        for (unsigned int i = 0; i < inputSize; i++)
            output[(*outputSize)++] = input[i];
        return success;
    }

    if (sequenceSize > expectedOutputSize) return corruptedData;

    unsigned int* hashTable = calloc(LZP_HASH_TABLE_SIZE, sizeof(unsigned int));
    if (!hashTable) return mallocErr;
    uint64_t context = 0;
    uint64_t mask = LZP_CONTEXT_MASK(sequenceSize);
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
                if (seqLen < MIN_SKIP_BYTES) {
                    free(hashTable);
                    return corruptedData;
                }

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
