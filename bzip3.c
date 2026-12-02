#include "bzip3.h"

#include <time.h>

static inline double getElapsedTime(struct timespec* start,
                                    struct timespec* end) {
    return (double)(end->tv_sec - start->tv_sec) +
           (double)(end->tv_nsec - start->tv_nsec) / 1e9;
}

static inline errors freeCompressBuffers(errors status, unsigned char* rle) {
    free(rle);
    return status;
}

static inline errors freeDecompressBuffers(errors status) { return status; }

errors bzip3CompressBlockTimed(unsigned char* inputData, unsigned int dataSize,
                               unsigned char** outputData,
                               unsigned int* outputSize,
                               bzip3StepTiming* timing) {
    if (dataSize == 0) {
        *outputData = NULL;
        *outputSize = 0;
        return success;
    }

    struct timespec stepStart, stepEnd;

    bzip3Header header;
    header.bwtIndex = 0;
    header.origSize = dataSize;
    header.rleSize = dataSize;
    header.lzpSize = dataSize;
    header.compressedSize = 0;
    header.model = 0;

    errors status;
    unsigned char* rleOut = NULL;
    unsigned char* lzpOut = NULL;
    unsigned char* bwtOut = NULL;
    unsigned char* cmOut = NULL;
    unsigned int rleSize = 0;

    // 1. RLE (used only if block is shrinked)
    if (timing) clock_gettime(CLOCK_MONOTONIC, &stepStart);
    status = RLE1encode(inputData, dataSize, &rleOut, &rleSize, NULL);
    if (timing) {
        clock_gettime(CLOCK_MONOTONIC, &stepEnd);
        timing->rleTime += getElapsedTime(&stepStart, &stepEnd);
    }
    if (status != success) return freeCompressBuffers(status, rleOut);

    unsigned char* stageData = inputData;
    unsigned int stageSize = dataSize;
    if (rleSize < dataSize) {
        header.model |= BZIP3_MODEL_RLE;
        header.rleSize = rleSize;
        stageData = rleOut;
        stageSize = rleSize;
    } else {
        free(rleOut);
        rleOut = NULL;
    }

    // TODO: 2. LZP
    // TODO: 3. BWT
    // TODO: 4. Context Mixing / Arithmetic Coding
    return freeCompressBuffers(success, rleOut);
}

errors bzip3CompressBlock(unsigned char* inputData, unsigned int dataSize,
                          unsigned char** outputData,
                          unsigned int* outputSize) {
    return bzip3CompressBlockTimed(inputData, dataSize, outputData, outputSize,
                                   NULL);
}

errors bzip3DecompressBlockTimed(unsigned char* inputData,
                                 unsigned int inputSize,
                                 unsigned char** outputData,
                                 unsigned int* outputSize,
                                 bzip3StepTiming* timing) {
    *outputData = NULL;
    *outputSize = 0;

    if (inputSize < sizeof(bzip3Header)) return corruptedData;

    bzip3Header header;
    memcpy(&header, inputData, sizeof(bzip3Header));

    if (header.compressedSize > inputSize - sizeof(bzip3Header))
        return corruptedData;

    if (header.origSize == 0) {
        return success;
    }

    struct timespec stepStart, stepEnd;
    errors status;
    unsigned char* payload = inputData + sizeof(bzip3Header);

    unsigned char* stageData = payload;
    unsigned int stageSize = header.compressedSize;

    // TODO: 1. Context Mixing / Arithmetic Decode

    // TODO: 2. BWT Retransform

    // TODO: 3. LZP Decode

    // 4. RLE Decode
    if (header.model & BZIP3_MODEL_RLE) {
        if (stageSize != header.rleSize) {
            return freeDecompressBuffers(corruptedData);
        }

        if (timing) clock_gettime(CLOCK_MONOTONIC, &stepStart);
        RLE1info rleInfo;
        RLE1infoInit(&rleInfo, stageData, header.rleSize);
        status = RLE1decode(&rleInfo, outputData, outputSize, header.origSize);
        if (timing) {
            clock_gettime(CLOCK_MONOTONIC, &stepEnd);
            timing->rleTime += getElapsedTime(&stepStart, &stepEnd);
        }

        if (status != success || *outputSize != header.origSize ||
            !rleInfo.done) {
            if (*outputData) {
                free(*outputData);
                *outputData = NULL;
            }
            *outputSize = 0;
            return freeDecompressBuffers(status != success ? status
                                                           : corruptedData);
        }
    } else {
        if (stageSize != header.origSize) {
            return freeDecompressBuffers(corruptedData);
        }

        *outputData = malloc(header.origSize);
        if (!(*outputData)) {
            return freeDecompressBuffers(mallocErr);
        }
        memcpy(*outputData, stageData, header.origSize);
        *outputSize = header.origSize;
    }

    return freeDecompressBuffers(success);
}

errors bzip3DecompressBlock(unsigned char* inputData, unsigned int inputSize,
                            unsigned char** outputData,
                            unsigned int* outputSize) {
    return bzip3DecompressBlockTimed(inputData, inputSize, outputData,
                                     outputSize, NULL);
}

#ifndef BZIP3_TEST

#include <stdbool.h>

static int processCompressBlock(unsigned char* inputData, unsigned int dataSize,
                                FILE* outputFile, unsigned long long* totalOrig,
                                unsigned long long* totalComp,
                                bzip3StepTiming* stepTiming) {
    unsigned char* compressedData = NULL;
    unsigned int compressedSize = 0;
    errors status = bzip3CompressBlockTimed(
        inputData, dataSize, &compressedData, &compressedSize, stepTiming);
    if (status != success) {
        fprintf(stderr, "Compression failed with error: %d\n", status);
        return status;
    }

    if (compressedSize > 0 && outputFile) {
        size_t written = fwrite(compressedData, 1, compressedSize, outputFile);
        if (written < compressedSize) {
            fprintf(stderr, "Error writing compressed data to file\n");
            free(compressedData);
            return fileErr;
        }
    }

    *totalOrig += dataSize;
    *totalComp += compressedSize;

    free(compressedData);
    return success;
}

static int runCompression(const char* filePath, unsigned int blockSize,
                          unsigned long long* totalOrigBytes,
                          unsigned long long* totalCompBytes,
                          bzip3StepTiming* stepTiming) {
    char outPath[1024];
    snprintf(outPath, sizeof(outPath), "%s.bz3", filePath);

    FILE* inputFile = fopen(filePath, "rb");
    if (!inputFile) {
        fprintf(stderr, "Failed to open input file: %s\n", filePath);
        return fileErr;
    }

    FILE* outputFile = fopen(outPath, "wb");
    if (!outputFile) {
        fprintf(stderr, "Failed to create output file: %s\n", outPath);
        fclose(inputFile);
        return fileErr;
    }

    unsigned char* inputData = malloc(blockSize);
    if (!inputData) {
        fclose(inputFile);
        fclose(outputFile);
        return mallocErr;
    }

    int blockNum = 1;
    size_t bytesRead;

    while ((bytesRead = fread(inputData, 1, blockSize, inputFile)) > 0) {
        unsigned int currentSize = (unsigned int)bytesRead;
        int status =
            processCompressBlock(inputData, currentSize, outputFile,
                                 totalOrigBytes, totalCompBytes, stepTiming);
        if (status != success) {
            free(inputData);
            fclose(inputFile);
            fclose(outputFile);
            return status;
        }
        blockNum++;
    }

    if (ferror(inputFile)) {
        fprintf(stderr, "Error reading from input file\n");
        free(inputData);
        fclose(inputFile);
        fclose(outputFile);
        return fileErr;
    }

    free(inputData);
    fclose(inputFile);
    fclose(outputFile);

    if (blockNum == 1) {
        printf("File was empty. No blocks processed.\n");
    } else {
        printf("Compressed: %llu -> %llu bytes (%.2f%%), Output: %s\n",
               *totalOrigBytes, *totalCompBytes,
               *totalOrigBytes > 0
                   ? (double)(*totalCompBytes) / (*totalOrigBytes) * 100.0
                   : 0.0,
               outPath);
    }

    return success;
}

static int runDecompression(const char* filePath,
                            unsigned long long* totalCompBytes,
                            unsigned long long* totalOrigBytes,
                            bzip3StepTiming* stepTiming) {
    char outPath[1024];
    size_t len = strlen(filePath);
    if (len > 4 && strcmp(filePath + len - 4, ".bz3") == 0) {
        size_t baseLen = len - 4;
        snprintf(outPath, sizeof(outPath), "%.*s", (int)baseLen, filePath);
        FILE* check = fopen(outPath, "rb");
        if (check) {
            fclose(check);
            snprintf(outPath, sizeof(outPath), "%.*s.out", (int)baseLen,
                     filePath);
        }
    } else {
        snprintf(outPath, sizeof(outPath), "%s.out", filePath);
    }

    FILE* inputFile = fopen(filePath, "rb");
    if (!inputFile) {
        fprintf(stderr, "Failed to open input file: %s\n", filePath);
        return fileErr;
    }

    FILE* outputFile = fopen(outPath, "wb");
    if (!outputFile) {
        fprintf(stderr, "Failed to create output file: %s\n", outPath);
        fclose(inputFile);
        return fileErr;
    }

    int blockNum = 1;

    while (1) {
        bzip3Header header;
        size_t headerRead = fread(&header, 1, sizeof(bzip3Header), inputFile);
        if (headerRead == 0) {
            break;
        }
        if (headerRead < sizeof(bzip3Header)) {
            fprintf(
                stderr,
                "Error: Truncated header in block %d (read %zu/%zu bytes)\n",
                blockNum, headerRead, sizeof(bzip3Header));
            fclose(inputFile);
            fclose(outputFile);
            return corruptedData;
        }

        if (header.compressedSize >
            UINT_MAX - (unsigned int)sizeof(bzip3Header)) {
            fprintf(stderr, "Error: Invalid block size in block %d\n",
                    blockNum);
            fclose(inputFile);
            fclose(outputFile);
            return corruptedData;
        }

        unsigned int blockSize =
            (unsigned int)sizeof(bzip3Header) + header.compressedSize;
        unsigned char* blockBuffer = malloc(blockSize);
        if (!blockBuffer) {
            fprintf(stderr,
                    "Error: Out of memory allocating %u bytes for block %d\n",
                    blockSize, blockNum);
            fclose(inputFile);
            fclose(outputFile);
            return mallocErr;
        }

        memcpy(blockBuffer, &header, sizeof(bzip3Header));

        size_t payloadRead = fread(blockBuffer + sizeof(bzip3Header), 1,
                                   header.compressedSize, inputFile);
        if (payloadRead < header.compressedSize) {
            fprintf(
                stderr,
                "Error: Truncated payload in block %d (read %zu/%u bytes)\n",
                blockNum, payloadRead, header.compressedSize);
            free(blockBuffer);
            fclose(inputFile);
            fclose(outputFile);
            return corruptedData;
        }

        unsigned char* decompressedData = NULL;
        unsigned int decompressedSize = 0;
        errors status =
            bzip3DecompressBlockTimed(blockBuffer, blockSize, &decompressedData,
                                      &decompressedSize, stepTiming);
        free(blockBuffer);

        if (status != success) {
            fprintf(stderr, "Decompression of block %d failed with error: %d\n",
                    blockNum, status);
            fclose(inputFile);
            fclose(outputFile);
            return status;
        }

        if (decompressedSize > 0) {
            size_t written =
                fwrite(decompressedData, 1, decompressedSize, outputFile);
            if (written < decompressedSize) {
                fprintf(stderr,
                        "Error writing decompressed data for block %d\n",
                        blockNum);
                free(decompressedData);
                fclose(inputFile);
                fclose(outputFile);
                return fileErr;
            }
        }

        *totalCompBytes += blockSize;
        *totalOrigBytes += decompressedSize;

        free(decompressedData);
        blockNum++;
    }

    if (ferror(inputFile)) {
        fprintf(stderr, "Error reading from input file\n");
        fclose(inputFile);
        fclose(outputFile);
        return fileErr;
    }

    fclose(inputFile);
    fclose(outputFile);

    if (blockNum == 1) {
        printf("File was empty. No blocks decompressed.\n");
    } else {
        printf("Decompressed: %llu -> %llu bytes, Output: %s\n",
               *totalCompBytes, *totalOrigBytes, outPath);
    }

    return success;
}

int main(int argc, char** argv) {
    bool decompress = false;
    bool timed = false;
    const char* filePath = NULL;
    const char* blockSizeStr = NULL;

    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] != '\0') {
            for (int j = 1; argv[i][j] != '\0'; j++) {
                if (argv[i][j] == 'd') {
                    decompress = true;
                } else if (argv[i][j] == 't') {
                    timed = true;
                } else if (argv[i][j] == 'h') {
                    fprintf(stderr,
                            "Usage: %s [-d] [-t] <file_path> [block_size_kb]\n",
                            argv[0]);
                    fprintf(stderr, "  -d : Decompress file\n");
                    fprintf(stderr,
                            "  -t : Measure and display execution time\n");
                    return success;
                } else {
                    fprintf(stderr, "Unknown option: -%c\n", argv[i][j]);
                    fprintf(stderr,
                            "Usage: %s [-d] [-t] <file_path> [block_size_kb]\n",
                            argv[0]);
                    return generalError;
                }
            }
        } else {
            if (!filePath) {
                filePath = argv[i];
            } else if (!blockSizeStr) {
                blockSizeStr = argv[i];
            } else {
                fprintf(stderr, "Unexpected extra argument: %s\n", argv[i]);
                fprintf(stderr,
                        "Usage: %s [-d] [-t] <file_path> [block_size_kb]\n",
                        argv[0]);
                return generalError;
            }
        }
    }

    if (!filePath) {
        fprintf(stderr, "Usage: %s [-d] [-t] <file_path> [block_size_kb]\n",
                argv[0]);
        fprintf(stderr, "  -d : Decompress file\n");
        fprintf(stderr, "  -t : Measure and display execution time\n");
        return generalError;
    }

    // Default block size is 16 MB
    unsigned int blockSize = 16 * 1024 * 1024;

    if (blockSizeStr) {
        char* endptr;
        long long kb = strtoll(blockSizeStr, &endptr, 10);

        if (endptr == blockSizeStr || *endptr != '\0') {
            fprintf(stderr, "Invalid block size. Must be a valid number.\n");
            return generalError;
        }

        if (kb <= 0) {
            fprintf(stderr, "Invalid block size. Must be > 0.\n");
            return generalError;
        }

        if (kb > (long long)(UINT_MAX / 1024)) {
            fprintf(stderr, "Block size too large. Maximum is %u KB.\n",
                    UINT_MAX / 1024);
            return sizeTooBig;
        }

        blockSize = (unsigned int)(kb * 1024);
    }

    struct timespec startTime, endTime;
    if (timed) {
        clock_gettime(CLOCK_MONOTONIC, &startTime);
    }

    unsigned long long totalOrigBytes = 0;
    unsigned long long totalCompBytes = 0;
    bzip3StepTiming stepTiming = {0};
    int status;

    if (decompress) {
        status = runDecompression(filePath, &totalCompBytes, &totalOrigBytes,
                                  timed ? &stepTiming : NULL);
    } else {
        status = runCompression(filePath, blockSize, &totalOrigBytes,
                                &totalCompBytes, timed ? &stepTiming : NULL);
    }

    if (status != success) {
        return status;
    }

    if (timed) {
        clock_gettime(CLOCK_MONOTONIC, &endTime);
        double elapsed = (double)(endTime.tv_sec - startTime.tv_sec) +
                         (double)(endTime.tv_nsec - startTime.tv_nsec) / 1e9;
        double sumSteps = stepTiming.rleTime + stepTiming.lzpTime +
                          stepTiming.bwtTime + stepTiming.cmTime;

        printf("\n--- Step Timing Breakdown ---\n");
        printf("Total execution time: %.4f s\n", elapsed);
        if (decompress) {
            printf("Decompression steps:\n");
            printf("  1. CM Decode      : %8.4f s (%8.2f ms) [%5.1f%%]\n",
                   stepTiming.cmTime, stepTiming.cmTime * 1000.0,
                   sumSteps > 0 ? (stepTiming.cmTime / sumSteps) * 100.0 : 0.0);
            printf(
                "  2. BWT Retransform: %8.4f s (%8.2f ms) [%5.1f%%]\n",
                stepTiming.bwtTime, stepTiming.bwtTime * 1000.0,
                sumSteps > 0 ? (stepTiming.bwtTime / sumSteps) * 100.0 : 0.0);
            printf(
                "  3. LZP Decode     : %8.4f s (%8.2f ms) [%5.1f%%]\n",
                stepTiming.lzpTime, stepTiming.lzpTime * 1000.0,
                sumSteps > 0 ? (stepTiming.lzpTime / sumSteps) * 100.0 : 0.0);
            printf(
                "  4. RLE Decode     : %8.4f s (%8.2f ms) [%5.1f%%]\n",
                stepTiming.rleTime, stepTiming.rleTime * 1000.0,
                sumSteps > 0 ? (stepTiming.rleTime / sumSteps) * 100.0 : 0.0);
        } else {
            printf("Compression steps:\n");
            printf(
                "  1. RLE Encode     : %8.4f s (%8.2f ms) [%5.1f%%]\n",
                stepTiming.rleTime, stepTiming.rleTime * 1000.0,
                sumSteps > 0 ? (stepTiming.rleTime / sumSteps) * 100.0 : 0.0);
            printf(
                "  2. LZP Encode     : %8.4f s (%8.2f ms) [%5.1f%%]\n",
                stepTiming.lzpTime, stepTiming.lzpTime * 1000.0,
                sumSteps > 0 ? (stepTiming.lzpTime / sumSteps) * 100.0 : 0.0);
            printf(
                "  3. BWT Transform  : %8.4f s (%8.2f ms) [%5.1f%%]\n",
                stepTiming.bwtTime, stepTiming.bwtTime * 1000.0,
                sumSteps > 0 ? (stepTiming.bwtTime / sumSteps) * 100.0 : 0.0);
            printf("  4. CM Encode      : %8.4f s (%8.2f ms) [%5.1f%%]\n",
                   stepTiming.cmTime, stepTiming.cmTime * 1000.0,
                   sumSteps > 0 ? (stepTiming.cmTime / sumSteps) * 100.0 : 0.0);
        }
        double otherTime = elapsed - sumSteps;
        if (otherTime < 0) otherTime = 0;
        printf("  I/O & overhead    : %8.4f s (%8.2f ms) [%5.1f%%]\n",
               otherTime, otherTime * 1000.0,
               elapsed > 0 ? (otherTime / elapsed) * 100.0 : 0.0);
        printf("-----------------------------\n");
    }

    return success;
}

#endif
