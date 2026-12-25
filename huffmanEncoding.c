#include "huffmanEncoding.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "bitOperators.c"
#include "errors.h"

static inline void mapCodes(HuffmanMapping* map, unsigned short* nextCodes) {
    for (int i = 0; i < ALPHABET_SIZE; i++) {
        if (map[i].length == 0) continue;
        map[i].code = nextCodes[map[i].length]++;
    }
}

static inline void insertNode(unsigned short* heapArray, unsigned short heapIdx,
                              unsigned short nodeIdx, HuffmanNode* tree) {
    heapArray[heapIdx] = nodeIdx;
    while (heapIdx > 0 &&
           tree[nodeIdx].amount < tree[heapArray[heapIdx - 1]].amount) {
        heapArray[heapIdx] = heapArray[heapIdx - 1];
        heapArray[--heapIdx] = nodeIdx;
    }
}

static inline void combineNodes(unsigned short* heapArray,
                                unsigned short* heapSize, HuffmanNode* tree,
                                unsigned short treeIdx) {
    tree[treeIdx].amount =
        tree[heapArray[0]].amount + tree[heapArray[1]].amount;
    tree[heapArray[0]].parentIdx = treeIdx;
    tree[heapArray[1]].parentIdx = treeIdx;
    heapArray[0] = treeIdx;
    for (int i = 2; i < *heapSize; i++) heapArray[i - 1] = heapArray[i];
    (*heapSize)--;
    int i = 0;
    while (i < (*heapSize) - 1 &&
           tree[heapArray[i]].amount > tree[heapArray[i + 1]].amount) {
        heapArray[i] = heapArray[i + 1];
        heapArray[++i] = treeIdx;
    }
}

static inline void getInitialCodes(unsigned short* codesArray,
                                   unsigned short* depthCounts) {
    unsigned short currentCode = 0;
    for (int i = 1; i <= MAX_DEPTH; i++) {
        codesArray[i] = currentCode;
        currentCode = (unsigned short)((currentCode + depthCounts[i]) << 1);
    }
}

static inline unsigned short getDepth(HuffmanNode* tree, unsigned short nodeIdx,
                                      HuffmanMapping* map) {
    unsigned short depth = 0;
    HuffmanNode node = tree[nodeIdx];
    while (node.parentIdx != ROOT_PARENT) {
        depth++;
        node = tree[node.parentIdx];
    }
    map[nodeIdx].length = (unsigned char)depth;
    if (depth > MAX_DEPTH) return 0;
    return depth;
}

errors huffmanEncode(unsigned int* frequencyMap, unsigned char* input,
                     unsigned char** output, unsigned int inputSize,
                     unsigned int* outputSize) {
    *output = NULL;
    *outputSize = 0;

    if (inputSize == 0) {
        return success;
    }

    unsigned int localFreq[ALPHABET_SIZE] = {0};
    if (!frequencyMap) {
        for (unsigned int i = 0; i < inputSize; i++) localFreq[input[i]]++;
        frequencyMap = localFreq;
    } else {
        uint64_t totalFreq = 0;
        for (int i = 0; i < ALPHABET_SIZE; i++) totalFreq += frequencyMap[i];
        if (totalFreq != inputSize) return configError;
    }

    unsigned int workingFreq[ALPHABET_SIZE];
    memcpy(workingFreq, frequencyMap, sizeof(workingFreq));

    HuffmanNode tree[MAX_NODE_AMOUNT] = {0};
    unsigned short treeIdx = ALPHABET_SIZE;
    unsigned short heapArr[ALPHABET_SIZE] = {0};
    unsigned short heapSize = 0;
    unsigned short depthCounts[MAX_DEPTH + 1] = {0};
    HuffmanMapping map[ALPHABET_SIZE] = {0};

    bool tooDeep;
    do {
        tooDeep = false;
        memset(tree, 0, sizeof(tree));
        memset(heapArr, 0, sizeof(heapArr));
        heapSize = 0;
        treeIdx = ALPHABET_SIZE;

        for (int i = 0; i < ALPHABET_SIZE; i++) {
            if (workingFreq[i] > 0) {
                tree[i].amount = workingFreq[i];
                insertNode(heapArr, heapSize++, i, tree);
            }
        }

        if (heapSize == 0) return configError;

        if (heapSize == 1) {
            uint64_t payloadBytes =
                ((uint64_t)inputSize + (CHAR_BIT - 1u)) / CHAR_BIT;
            if (payloadBytes > UINT_MAX - HUFFMAN_HEADER) return sizeTooBig;
            unsigned int outSize =
                (unsigned int)payloadBytes + HUFFMAN_HEADER;
            *output = calloc(outSize, sizeof(unsigned char));
            if (!(*output)) return mallocErr;
            (*output)[heapArr[0]] = 1;
            *outputSize = outSize;
            return success;
        }

        while (heapSize > 1) combineNodes(heapArr, &heapSize, tree, treeIdx++);
        tree[heapArr[0]].parentIdx = ROOT_PARENT;

        memset(depthCounts, 0, sizeof(depthCounts));
        memset(map, 0, sizeof(map));

        for (int i = 0; i < ALPHABET_SIZE; i++) {
            if (tree[i].amount == 0) continue;
            unsigned short d = getDepth(tree, i, map);
            if (d == 0) {
                tooDeep = true;
                break;
            }
            depthCounts[d]++;
        }

        if (tooDeep) {
            for (int i = 0; i < ALPHABET_SIZE; i++) {
                if (workingFreq[i] > 0) {
                    workingFreq[i] = (workingFreq[i] / 2) + 1;
                }
            }
        }
    } while (tooDeep);

    unsigned short nextCode[MAX_DEPTH + 1] = {0};
    getInitialCodes(nextCode, depthCounts);
    mapCodes(map, nextCode);

    uint64_t payloadBits = 0;
    for (int i = 0; i < ALPHABET_SIZE; i++)
        payloadBits += (uint64_t)frequencyMap[i] * map[i].length;

    uint64_t payloadBytes64 = (payloadBits + (CHAR_BIT - 1u)) / CHAR_BIT;
    if (payloadBytes64 > UINT_MAX - HUFFMAN_HEADER) return sizeTooBig;

    unsigned int allocSize = (unsigned int)payloadBytes64 + HUFFMAN_HEADER;
    *output = malloc(allocSize);
    if (!(*output)) return mallocErr;

    writerData writerInfo = {0};
    for (; writerInfo.outputIdx < ALPHABET_SIZE; writerInfo.outputIdx++) {
        (*output)[writerInfo.outputIdx] = map[writerInfo.outputIdx].length;
    }

    for (unsigned int i = 0; i < inputSize; i++) {
        unsigned char len = map[input[i]].length;
        if (len == 0 ||
            writerInfo.outputIdx + ((writerInfo.bitAmount + len) / CHAR_BIT) >
                allocSize) {
            free(*output);
            *output = NULL;
            *outputSize = 0;
            return configError;
        }
        writeData(len, map[input[i]].code, *output, &writerInfo);
    }

    if (writerInfo.bitAmount > 0) {
        if (writerInfo.outputIdx >= allocSize) {
            free(*output);
            *output = NULL;
            *outputSize = 0;
            return configError;
        }
        (*output)[writerInfo.outputIdx++] =
            (unsigned char)(writerInfo.leftoverBits >> TOP_BYTE_SHIFT);
    }

    *outputSize = (unsigned int)writerInfo.outputIdx;
    return success;
}

errors huffmanDecode(unsigned char* input, unsigned int inputSize,
                     unsigned char** output, unsigned int* outputSize,
                     unsigned int expectedOutputSize) {
    *output = NULL;
    *outputSize = 0;

    if (expectedOutputSize == 0) {
        return success;
    }

    if (inputSize < HUFFMAN_HEADER) return corruptedData;

    unsigned char* lengths = input;
    unsigned short depthCounts[MAX_DEPTH + 1] = {0};
    int activeSymbols = 0;
    int singleSymbol = -1;

    for (int i = 0; i < ALPHABET_SIZE; i++) {
        if (lengths[i] > 0) {
            if (lengths[i] > MAX_DEPTH) return corruptedData;
            depthCounts[lengths[i]]++;
            activeSymbols++;
            singleSymbol = i;
        }
    }

    if (activeSymbols == 0) return corruptedData;

    if (activeSymbols == 1) {
        uint64_t expectedPayload =
            ((uint64_t)expectedOutputSize + (CHAR_BIT - 1u)) / CHAR_BIT;
        if (lengths[singleSymbol] != 1 ||
            (uint64_t)(inputSize - HUFFMAN_HEADER) != expectedPayload) {
            return corruptedData;
        }
        *output = malloc(expectedOutputSize);
        if (!(*output)) return mallocErr;
        memset(*output, (unsigned char)singleSymbol, expectedOutputSize);
        *outputSize = expectedOutputSize;
        return success;
    }

    unsigned int kraftSum = 0;
    for (int d = 1; d <= MAX_DEPTH; d++) {
        kraftSum += (unsigned int)depthCounts[d] << (MAX_DEPTH - d);
    }
    if (kraftSum != DECODE_TABLE_SIZE) return corruptedData;

    *output = malloc(expectedOutputSize);
    if (!(*output)) return mallocErr;

    unsigned short nextCode[MAX_DEPTH + 1] = {0};
    getInitialCodes(nextCode, depthCounts);

    DecodeEntry decodeTable[DECODE_TABLE_SIZE] = {0};

    for (int sym = 0; sym < ALPHABET_SIZE; sym++) {
        unsigned char len = lengths[sym];
        if (len == 0) continue;
        unsigned short code = nextCode[len]++;
        unsigned int baseIdx = (unsigned int)code << (MAX_DEPTH - len);
        unsigned int count = 1U << (MAX_DEPTH - len);
        for (unsigned int j = 0; j < count; j++) {
            decodeTable[baseIdx + j].symbol = (unsigned char)sym;
            decodeTable[baseIdx + j].length = len;
        }
    }

    readerData reader = {0};
    reader.inputSize = inputSize - HUFFMAN_HEADER;
    unsigned char* bitstream = input + HUFFMAN_HEADER;

    for (unsigned int outIdx = 0; outIdx < expectedOutputSize; outIdx++) {
        unsigned short peeked = readerGetBits(MAX_DEPTH, &reader, bitstream);
        DecodeEntry entry = decodeTable[peeked];
        if (entry.length == 0 ||
            reader.bitAmount <
                (unsigned int)reader.zeroPadBits + entry.length) {
            free(*output);
            *output = NULL;
            *outputSize = 0;
            return corruptedData;
        }
        (*output)[outIdx] = entry.symbol;
        readerMoveBits(entry.length, &reader);
    }

    if (reader.inputIdx != reader.inputSize ||
        (unsigned int)reader.bitAmount - (unsigned int)reader.zeroPadBits >=
            CHAR_BIT) {
        free(*output);
        *output = NULL;
        *outputSize = 0;
        return corruptedData;
    }

    *outputSize = expectedOutputSize;
    return success;
}
