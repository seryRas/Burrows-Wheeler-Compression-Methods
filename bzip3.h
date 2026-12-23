#ifndef BZIP3_H
#define BZIP3_H

#include <stdbool.h>

#include "BWT.h"
#include "arithmeticEncoding.h"
#include "lzp.h"
#include "rle.h"

#define BZIP3_MODEL_RLE 0b00000001
#define BZIP3_MODEL_LZP 0b00000010
#define BZIP3_MODEL_BWT 0b00000100
#define BZIP3_MODEL_CM 0b00001000

#define BZIP3_DEFAULT_LZP_SEQ 4
#define BZIP3_DEFAULT_LZP_SKIP 20
#define BZIP3_DEFAULT_BLOCK_SIZE (16 * 1024 * 1024)
#ifndef MAX_PATH_LEN
#define MAX_PATH_LEN 1024
#endif

typedef struct {
    unsigned int bwtIndex;        // BWT initial index
    unsigned int origSize;        // Original block size
    unsigned int rleSize;         // Size after RLE (origSize if skipped)
    unsigned int lzpSize;         // Size after LZP (rleSize if skipped)
    unsigned int compressedSize;  // Size of compressed payload
    unsigned char model;          // Bitmask of applied stages (BZIP3_MODEL_*)
    unsigned char lzpSeqSize;     // LZP context sequence size (0 = skipped, 2..8)
    unsigned char cmRate;         // Context Mixing learning rate (0 = skipped, 1..13)
} bzip3Header;

typedef struct {
    unsigned char lzpSeqSize;
    unsigned char lzpSkipBytes;
    unsigned char cmRate;
} bzip3Config;

typedef struct {
    bool decompress;
    bool showHelp;
    const char* filePath;
    unsigned int blockSize;
    unsigned int threadAmount;
    bzip3Config config;
} bzip3CliArgs;

errors parseBzip3Cli(int argc, char** argv, bzip3CliArgs* args);

errors bzip3CompressBlock(unsigned char* inputData, unsigned int dataSize,
                          unsigned char** outputData, unsigned int* outputSize,
                          const bzip3Config* config);

errors bzip3DecompressBlock(unsigned char* inputData, unsigned int inputSize,
                            unsigned char** outputData,
                            unsigned int* outputSize);

#endif
