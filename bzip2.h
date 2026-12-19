#ifndef BZIP2_H
#define BZIP2_H

#include <stdbool.h>

#include "BWT.h"
#include "rle.h"
#include "mtf.h"
#include "huffmanEncoding.h"

#define IN_USE_MAP_SIZE 32
#define BZIP2_DEFAULT_BLOCK_SIZE (900 * 1024)
#ifndef MAX_PATH_LEN
#define MAX_PATH_LEN 1024
#endif

typedef struct {
    unsigned int bwtIndex;                    // BWT initial index
    unsigned int origSize;                    // Original block size
    unsigned int rle1Size;                    // Size after RLE1 (BWT/MTF size)
    unsigned int rle2Size;                    // Size after RLE2 (Huffman uncompressed size)
    unsigned int compressedSize;              // Size of Huffman payload
    unsigned char inUseMap[IN_USE_MAP_SIZE];  // alphabet thats used in data
} bzip2Header;

typedef struct {
    bool decompress;
    bool showHelp;
    const char* filePath;
    unsigned int blockSize;
} bzip2CliArgs;

errors parseBzip2Cli(int argc, char** argv, bzip2CliArgs* args);

errors bzip2CompressBlock(unsigned char* inputData, unsigned int dataSize,
                          unsigned char** outputData, unsigned int* outputSize);

errors bzip2DecompressBlock(unsigned char* inputData, unsigned int inputSize,
                            unsigned char** outputData,
                            unsigned int* outputSize);

#endif
