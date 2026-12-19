#include "bzip3.h"

static inline errors freeCompressBuffers(errors status, unsigned char* rle,
                                         unsigned char* lzp, unsigned char* bwt,
                                         unsigned char* cm) {
    free(rle);
    free(lzp);
    free(bwt);
    free(cm);
    return status;
}

static inline errors freeDecompressBuffers(errors status, unsigned char* cm,
                                           unsigned char* bwt,
                                           unsigned char* lzp) {
    free(cm);
    free(bwt);
    free(lzp);
    return status;
}

errors bzip3CompressBlock(unsigned char* inputData, unsigned int dataSize,
                          unsigned char** outputData, unsigned int* outputSize,
                          const bzip3Config* config) {
    *outputData = NULL;
    *outputSize = 0;

    unsigned char lzpSeqSize =
        config ? config->lzpSeqSize : BZIP3_DEFAULT_LZP_SEQ;
    unsigned char lzpSkipBytes =
        config ? config->lzpSkipBytes : BZIP3_DEFAULT_LZP_SKIP;
    unsigned char cmRate = config ? config->cmRate : CM_DEFAULT_RATE;

    if (lzpSeqSize > MAX_SEQUENCE_SIZE ||
        (lzpSeqSize > 0 &&
         (lzpSeqSize < MIN_SEQUENCE_SIZE || lzpSkipBytes < MIN_SKIP_BYTES)) ||
        cmRate < CM_MIN_RATE || cmRate > CM_MAX_RATE) {
        return configError;
    }

    if (dataSize == 0) {
        return success;
    }

    bzip3Header header = {0};
    header.origSize = dataSize;
    header.rleSize = dataSize;
    header.lzpSize = dataSize;

    errors status;
    unsigned char* rleOut = NULL;
    unsigned char* lzpOut = NULL;
    unsigned char* bwtOut = NULL;
    unsigned char* cmOut = NULL;
    unsigned int rleSize = 0;
    unsigned int lzpSize = 0;
    unsigned int cmSize = 0;

    // 1. RLE (used only if block is shrinked)
    status = RLE1encode(inputData, dataSize, &rleOut, &rleSize, NULL);
    if (status != success)
        return freeCompressBuffers(status, rleOut, lzpOut, bwtOut, cmOut);

    unsigned char* stageData = inputData;
    unsigned int stageSize = dataSize;
    if (rleSize < dataSize) {
        unsigned char* shrunk = realloc(rleOut, rleSize);
        if (shrunk) rleOut = shrunk;
        header.model |= BZIP3_MODEL_RLE;
        header.rleSize = rleSize;
        stageData = rleOut;
        stageSize = rleSize;
    } else {
        free(rleOut);
        rleOut = NULL;
    }
    header.lzpSize = stageSize;

    // 2. LZP (used only if enabled and block is shrinked)
    if (lzpSeqSize > 0 &&
        stageSize >= (unsigned int)lzpSeqSize + (unsigned int)lzpSkipBytes) {
        unsigned int lzpCapacity = stageSize - 1;
        lzpOut = malloc(lzpCapacity);
        if (!lzpOut)
            return freeCompressBuffers(mallocErr, rleOut, lzpOut, bwtOut,
                                       cmOut);

        status = LZPencode(stageData, lzpOut, stageSize, &lzpSize, lzpCapacity,
                           lzpSeqSize, lzpSkipBytes);
        if (status != success && status != resultBigger)
            return freeCompressBuffers(status, rleOut, lzpOut, bwtOut, cmOut);

        if (status == success && lzpSize < stageSize) {
            header.model |= BZIP3_MODEL_LZP;
            header.lzpSize = lzpSize;
            header.lzpSeqSize = lzpSeqSize;
            free(rleOut);
            rleOut = NULL;
            unsigned char* shrunk = realloc(lzpOut, lzpSize);
            if (shrunk) lzpOut = shrunk;
            stageData = lzpOut;
            stageSize = lzpSize;
        } else {
            free(lzpOut);
            lzpOut = NULL;
        }
    }

    // 3. BWT
    bwtOut = malloc(stageSize);
    if (!bwtOut)
        return freeCompressBuffers(mallocErr, rleOut, lzpOut, bwtOut, cmOut);

    status = bwtTransform(stageData, stageSize, bwtOut, &header.bwtIndex);
    free(rleOut);
    rleOut = NULL;
    free(lzpOut);
    lzpOut = NULL;
    if (status != success)
        return freeCompressBuffers(status, rleOut, lzpOut, bwtOut, cmOut);

    header.model |= BZIP3_MODEL_BWT;
    stageData = bwtOut;

    // 4. Context Mixing / Arithmetic Coding
    status = cmEncode(stageData, stageSize, &cmOut, &cmSize, cmRate);
    if (status != success && status != resultBigger)
        return freeCompressBuffers(status, rleOut, lzpOut, bwtOut, cmOut);

    if (status == success && cmSize < stageSize) {
        header.model |= BZIP3_MODEL_CM;
        header.cmRate = cmRate;
        free(bwtOut);
        bwtOut = NULL;
        stageData = cmOut;
        stageSize = cmSize;
    } else {
        free(cmOut);
        cmOut = NULL;
        if (stageSize >= dataSize) {
            // Incompressible block: store raw without BWT overhead
            free(bwtOut);
            bwtOut = NULL;
            header.model = 0;
            header.bwtIndex = 0;
            header.rleSize = dataSize;
            header.lzpSize = dataSize;
            header.lzpSeqSize = 0;
            header.cmRate = 0;
            stageData = inputData;
            stageSize = dataSize;
        }
    }

    header.compressedSize = stageSize;

    // Assemble block: [bzip3Header] + [Payload]
    if (stageSize > UINT_MAX - (unsigned int)sizeof(bzip3Header))
        return freeCompressBuffers(sizeTooBig, rleOut, lzpOut, bwtOut, cmOut);

    *outputSize = (unsigned int)sizeof(bzip3Header) + stageSize;
    *outputData = malloc(*outputSize);
    if (!(*outputData))
        return freeCompressBuffers(mallocErr, rleOut, lzpOut, bwtOut, cmOut);

    memcpy(*outputData, &header, sizeof(bzip3Header));
    memcpy(*outputData + sizeof(bzip3Header), stageData, stageSize);

    return freeCompressBuffers(success, rleOut, lzpOut, bwtOut, cmOut);
}

errors bzip3DecompressBlock(unsigned char* inputData, unsigned int inputSize,
                            unsigned char** outputData,
                            unsigned int* outputSize) {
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

    if (header.model & ~(BZIP3_MODEL_RLE | BZIP3_MODEL_LZP | BZIP3_MODEL_BWT |
                         BZIP3_MODEL_CM)) {
        return corruptedData;
    }

    if (header.rleSize == 0 || header.lzpSize == 0) return corruptedData;
    if (!(header.model & BZIP3_MODEL_RLE) && header.rleSize != header.origSize)
        return corruptedData;
    if (!(header.model & BZIP3_MODEL_LZP) && header.lzpSize != header.rleSize)
        return corruptedData;

    errors status;
    unsigned char* payload = inputData + sizeof(bzip3Header);
    unsigned char* cmDec = NULL;
    unsigned char* bwtDec = NULL;
    unsigned char* lzpDec = NULL;

    unsigned char* stageData = payload;
    unsigned int stageSize = header.compressedSize;

    // 1. Context Mixing / Arithmetic Decode
    if (header.model & BZIP3_MODEL_CM) {
        if (header.cmRate < CM_MIN_RATE || header.cmRate > CM_MAX_RATE) {
            return freeDecompressBuffers(corruptedData, cmDec, bwtDec, lzpDec);
        }

        unsigned int cmDecSize = 0;
        status = cmDecode(stageData, stageSize, &cmDec, &cmDecSize,
                          header.lzpSize, header.cmRate);
        if (status != success || cmDecSize != header.lzpSize) {
            return freeDecompressBuffers(
                status != success ? status : corruptedData, cmDec, bwtDec,
                lzpDec);
        }

        stageData = cmDec;
        stageSize = cmDecSize;
    }

    // 2. BWT Retransform
    if (header.model & BZIP3_MODEL_BWT) {
        if (stageSize != header.lzpSize || header.bwtIndex == 0 ||
            header.bwtIndex > stageSize) {
            return freeDecompressBuffers(corruptedData, cmDec, bwtDec, lzpDec);
        }

        bwtDec = malloc(stageSize);
        if (!bwtDec) {
            return freeDecompressBuffers(mallocErr, cmDec, bwtDec, lzpDec);
        }

        status = bwtRetransform(stageData, stageSize, bwtDec, header.bwtIndex);
        free(cmDec);
        cmDec = NULL;
        if (status != success) {
            return freeDecompressBuffers(status, cmDec, bwtDec, lzpDec);
        }

        stageData = bwtDec;
        stageSize = header.lzpSize;
    }

    // 3. LZP Decode
    if (header.model & BZIP3_MODEL_LZP) {
        if (stageSize != header.lzpSize ||
            header.lzpSeqSize < MIN_SEQUENCE_SIZE ||
            header.lzpSeqSize > MAX_SEQUENCE_SIZE) {
            return freeDecompressBuffers(corruptedData, cmDec, bwtDec, lzpDec);
        }

        lzpDec = malloc(header.rleSize);
        if (!lzpDec) {
            return freeDecompressBuffers(mallocErr, cmDec, bwtDec, lzpDec);
        }

        unsigned int lzpDecSize = 0;
        status = LZPdecode(stageData, lzpDec, stageSize, &lzpDecSize,
                           header.lzpSeqSize, header.rleSize);
        free(cmDec);
        cmDec = NULL;
        free(bwtDec);
        bwtDec = NULL;
        if (status != success || lzpDecSize != header.rleSize) {
            return freeDecompressBuffers(
                status != success ? status : corruptedData, cmDec, bwtDec,
                lzpDec);
        }

        stageData = lzpDec;
        stageSize = lzpDecSize;
    }

    // 4. RLE Decode
    if (header.model & BZIP3_MODEL_RLE) {
        if (stageSize != header.rleSize) {
            return freeDecompressBuffers(corruptedData, cmDec, bwtDec, lzpDec);
        }

        RLE1info rleInfo;
        RLE1infoInit(&rleInfo, stageData, header.rleSize);
        status = RLE1decode(&rleInfo, outputData, outputSize, header.origSize);

        if (status != success || *outputSize != header.origSize ||
            !rleInfo.done) {
            if (*outputData) {
                free(*outputData);
                *outputData = NULL;
            }
            *outputSize = 0;
            return freeDecompressBuffers(
                status != success ? status : corruptedData, cmDec, bwtDec,
                lzpDec);
        }
    } else {
        if (stageSize != header.origSize) {
            return freeDecompressBuffers(corruptedData, cmDec, bwtDec, lzpDec);
        }

        if (stageData == lzpDec && lzpDec != NULL) {
            *outputData = lzpDec;
            lzpDec = NULL;
        } else if (stageData == bwtDec && bwtDec != NULL) {
            *outputData = bwtDec;
            bwtDec = NULL;
        } else if (stageData == cmDec && cmDec != NULL) {
            *outputData = cmDec;
            cmDec = NULL;
        } else {
            *outputData = malloc(header.origSize);
            if (!(*outputData)) {
                return freeDecompressBuffers(mallocErr, cmDec, bwtDec, lzpDec);
            }
            memcpy(*outputData, stageData, header.origSize);
        }
        *outputSize = header.origSize;
    }

    return freeDecompressBuffers(success, cmDec, bwtDec, lzpDec);
}

#ifndef BZIP3_TEST

#include <stdarg.h>

static errors cleanupRun(errors status, FILE* inputFile, FILE* outputFile,
                         void* buffer, const char* errFmt, ...) {
    if (errFmt) {
        va_list args;
        va_start(args, errFmt);
        vfprintf(stderr, errFmt, args);
        va_end(args);
    }
    free(buffer);
    if (inputFile) fclose(inputFile);
    if (outputFile) fclose(outputFile);
    return status;
}

static errors processCompressBlock(unsigned char* inputData,
                                   unsigned int dataSize, FILE* outputFile,
                                   unsigned long long* totalOrig,
                                   unsigned long long* totalComp,
                                   const bzip3Config* config) {
    unsigned char* compressedData = NULL;
    unsigned int compressedSize = 0;
    errors status = bzip3CompressBlock(inputData, dataSize, &compressedData,
                                       &compressedSize, config);
    if (status != success) {
        return cleanupRun(status, NULL, NULL, compressedData,
                          "Compression failed with error: %d\n", status);
    }

    if (compressedSize > 0 && outputFile) {
        size_t written = fwrite(compressedData, 1, compressedSize, outputFile);
        if (written < compressedSize) {
            return cleanupRun(fileErr, NULL, NULL, compressedData,
                              "Error writing compressed data to file\n");
        }
    }

    *totalOrig += dataSize;
    *totalComp += compressedSize;

    free(compressedData);
    return success;
}

static errors runCompression(const char* filePath, unsigned int blockSize,
                             unsigned long long* totalOrigBytes,
                             unsigned long long* totalCompBytes,
                             const bzip3Config* config) {
    char outPath[MAX_PATH_LEN];
    snprintf(outPath, sizeof(outPath), "%s.bz3", filePath);

    FILE* inputFile = fopen(filePath, "rb");
    if (!inputFile) {
        return cleanupRun(fileErr, NULL, NULL, NULL,
                          "Failed to open input file: %s\n", filePath);
    }

    FILE* outputFile = fopen(outPath, "wb");
    if (!outputFile) {
        return cleanupRun(fileErr, inputFile, NULL, NULL,
                          "Failed to create output file: %s\n", outPath);
    }

    unsigned char* inputData = malloc(blockSize);
    if (!inputData) {
        return cleanupRun(mallocErr, inputFile, outputFile, NULL, NULL);
    }

    int blockNum = 1;
    size_t bytesRead;

    while ((bytesRead = fread(inputData, 1, blockSize, inputFile)) > 0) {
        unsigned int currentSize = (unsigned int)bytesRead;
        errors status =
            processCompressBlock(inputData, currentSize, outputFile,
                                 totalOrigBytes, totalCompBytes, config);
        if (status != success) {
            return cleanupRun(status, inputFile, outputFile, inputData, NULL);
        }
        blockNum++;
    }

    if (ferror(inputFile)) {
        return cleanupRun(fileErr, inputFile, outputFile, inputData,
                          "Error reading from input file\n");
    }

    cleanupRun(success, inputFile, outputFile, inputData, NULL);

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

static errors runDecompression(const char* filePath,
                               unsigned long long* totalCompBytes,
                               unsigned long long* totalOrigBytes) {
    char outPath[MAX_PATH_LEN];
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
        return cleanupRun(fileErr, NULL, NULL, NULL,
                          "Failed to open input file: %s\n", filePath);
    }

    FILE* outputFile = fopen(outPath, "wb");
    if (!outputFile) {
        return cleanupRun(fileErr, inputFile, NULL, NULL,
                          "Failed to create output file: %s\n", outPath);
    }

    int blockNum = 1;

    while (1) {
        bzip3Header header;
        size_t headerRead = fread(&header, 1, sizeof(bzip3Header), inputFile);
        if (headerRead == 0) {
            break;
        }
        if (headerRead < sizeof(bzip3Header)) {
            return cleanupRun(
                corruptedData, inputFile, outputFile, NULL,
                "Error: Truncated header in block %d (read %zu/%zu bytes)\n",
                blockNum, headerRead, sizeof(bzip3Header));
        }

        if (header.compressedSize >
            UINT_MAX - (unsigned int)sizeof(bzip3Header)) {
            return cleanupRun(corruptedData, inputFile, outputFile, NULL,
                              "Error: Invalid block size in block %d\n",
                              blockNum);
        }

        unsigned int blockSize =
            (unsigned int)sizeof(bzip3Header) + header.compressedSize;
        unsigned char* blockBuffer = malloc(blockSize);
        if (!blockBuffer) {
            return cleanupRun(
                mallocErr, inputFile, outputFile, NULL,
                "Error: Out of memory allocating %u bytes for block %d\n",
                blockSize, blockNum);
        }

        memcpy(blockBuffer, &header, sizeof(bzip3Header));

        size_t payloadRead = fread(blockBuffer + sizeof(bzip3Header), 1,
                                   header.compressedSize, inputFile);
        if (payloadRead < header.compressedSize) {
            return cleanupRun(
                corruptedData, inputFile, outputFile, blockBuffer,
                "Error: Truncated payload in block %d (read %zu/%u bytes)\n",
                blockNum, payloadRead, header.compressedSize);
        }

        unsigned char* decompressedData = NULL;
        unsigned int decompressedSize = 0;
        errors status = bzip3DecompressBlock(
            blockBuffer, blockSize, &decompressedData, &decompressedSize);
        free(blockBuffer);

        if (status != success) {
            return cleanupRun(
                status, inputFile, outputFile, decompressedData,
                "Decompression of block %d failed with error: %d\n", blockNum,
                status);
        }

        if (decompressedSize > 0) {
            size_t written =
                fwrite(decompressedData, 1, decompressedSize, outputFile);
            if (written < decompressedSize) {
                return cleanupRun(
                    fileErr, inputFile, outputFile, decompressedData,
                    "Error writing decompressed data for block %d\n", blockNum);
            }
        }

        *totalCompBytes += blockSize;
        *totalOrigBytes += decompressedSize;

        free(decompressedData);
        blockNum++;
    }

    if (ferror(inputFile)) {
        return cleanupRun(fileErr, inputFile, outputFile, NULL,
                          "Error reading from input file\n");
    }

    cleanupRun(success, inputFile, outputFile, NULL, NULL);

    if (blockNum == 1) {
        printf("File was empty. No blocks decompressed.\n");
    } else {
        printf("Decompressed: %llu -> %llu bytes, Output: %s\n",
               *totalCompBytes, *totalOrigBytes, outPath);
    }

    return success;
}

int main(int argc, char** argv) {
    bzip3CliArgs args;
    errors parseStatus = parseBzip3Cli(argc, argv, &args);
    if (parseStatus != success) return parseStatus;
    if (args.showHelp) return success;

    unsigned long long totalOrigBytes = 0;
    unsigned long long totalCompBytes = 0;

    if (args.decompress) {
        return runDecompression(args.filePath, &totalCompBytes,
                                &totalOrigBytes);
    }
    return runCompression(args.filePath, args.blockSize, &totalOrigBytes,
                          &totalCompBytes, &args.config);
}

#endif
