#ifndef HUFFMAN_ENCODING_H
#define HUFFMAN_ENCODING_H

#include <limits.h>

#include "errors.h"

#ifndef ALPHABET_SIZE
#define ALPHABET_SIZE 256
#endif
#define HUFFMAN_HEADER ALPHABET_SIZE
#define MAX_DEPTH 15
#define DECODE_TABLE_SIZE (1u << MAX_DEPTH)
#define MAX_NODE_AMOUNT 511  // 2 * ALPHABET_SIZE - 1
#define ROOT_PARENT __UINT16_MAX__
#define BITS_TO_BYTES(bits) (((bits) + (CHAR_BIT - 1u)) / CHAR_BIT)

typedef struct {
    unsigned int amount;
    unsigned short parentIdx;
} HuffmanNode;

typedef struct {
    unsigned short code;
    unsigned char length;
} HuffmanMapping;

typedef struct {
    unsigned char symbol;
    unsigned char length;
} DecodeEntry;

errors huffmanEncode(unsigned int* frequencyMap, unsigned char* input,
                     unsigned char** output, unsigned int inputSize,
                     unsigned int* outputSize);

errors huffmanDecode(unsigned char* input, unsigned int inputSize,
                     unsigned char** output, unsigned int* outputSize,
                     unsigned int expectedOutputSize);

#endif
