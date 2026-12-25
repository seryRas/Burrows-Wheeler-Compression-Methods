#include "bzip2.h"

static inline errors freeCompressBuffers(errors status, unsigned char* rle1,
                                         unsigned char* bwt, unsigned char* mtf,
                                         unsigned char* rle2,
                                         unsigned char* huff) {
    free(rle1);
    free(bwt);
    free(mtf);
    free(rle2);
    free(huff);
    return status;
}

static inline errors freeDecompressBuffers(errors status, unsigned char* rle2,
                                           unsigned char* mtf,
                                           unsigned char* bwt,
                                           unsigned char* rle1) {
    free(rle2);
    free(mtf);
    free(bwt);
    free(rle1);
    return status;
}

errors bzip2CompressBlock(unsigned char* inputData, unsigned int dataSize,
                          unsigned char** outputData,
                          unsigned int* outputSize) {
    *outputData = NULL;
    *outputSize = 0;

    if (dataSize == 0) {
        return success;
    }

    bzip2Header header;
    header.bwtIndex = 0;
    header.origSize = dataSize;
    memset(header.inUseMap, 0, IN_USE_MAP_SIZE);

    errors status;
    unsigned char* rle1Out = NULL;
    unsigned char* bwtOut = NULL;
    unsigned char* mtfOut = NULL;
    unsigned char* rle2Out = NULL;
    unsigned char* huffOut = NULL;
    unsigned int rle1Size = 0;
    unsigned int rle2Size = 0;
    unsigned int huffSize = 0;

    // 1. RLE 1
    status =
        RLE1encode(inputData, dataSize, &rle1Out, &rle1Size, header.inUseMap);
    if (status != success)
        return freeCompressBuffers(status, rle1Out, bwtOut, mtfOut, rle2Out,
                                   huffOut);
    header.rle1Size = rle1Size;

    // 2. BWT
    bwtOut = malloc(rle1Size);
    if (!bwtOut)
        return freeCompressBuffers(mallocErr, rle1Out, bwtOut, mtfOut, rle2Out,
                                   huffOut);

    status = bwtTransform(rle1Out, rle1Size, bwtOut, &header.bwtIndex);
    free(rle1Out);
    rle1Out = NULL;
    if (status != success)
        return freeCompressBuffers(status, rle1Out, bwtOut, mtfOut, rle2Out,
                                   huffOut);

    // 3. MTF
    unsigned char mtfDict[ALPHABET_SIZE];
    unsigned int dictSize = 0;
    for (int i = 0; i < ALPHABET_SIZE; i++) {
        if (IN_USE_GET(header.inUseMap, i)) {
            mtfDict[dictSize++] = (unsigned char)i;
        }
    }

    mtfOut = malloc(rle1Size);
    if (!mtfOut)
        return freeCompressBuffers(mallocErr, rle1Out, bwtOut, mtfOut, rle2Out,
                                   huffOut);

    status = MTFencode(bwtOut, rle1Size, mtfOut, mtfDict, dictSize);
    free(bwtOut);
    bwtOut = NULL;
    if (status != success)
        return freeCompressBuffers(status, rle1Out, bwtOut, mtfOut, rle2Out,
                                   huffOut);

    // 4. RLE 2
    unsigned int frequencyMap[ALPHABET_SIZE] = {0};
    status = RLE2encode(mtfOut, rle1Size, &rle2Out, &rle2Size, frequencyMap);
    free(mtfOut);
    mtfOut = NULL;
    if (status != success)
        return freeCompressBuffers(status, rle1Out, bwtOut, mtfOut, rle2Out,
                                   huffOut);
    header.rle2Size = rle2Size;

    // 5. Huffman
    status =
        huffmanEncode(frequencyMap, rle2Out, &huffOut, rle2Size, &huffSize);
    free(rle2Out);
    rle2Out = NULL;
    if (status != success)
        return freeCompressBuffers(status, rle1Out, bwtOut, mtfOut, rle2Out,
                                   huffOut);
    header.compressedSize = huffSize;

    // Assemble block: [bzip2Header] + [Huffman Payload]
    if (huffSize > UINT_MAX - (unsigned int)sizeof(bzip2Header))
        return freeCompressBuffers(sizeTooBig, rle1Out, bwtOut, mtfOut, rle2Out,
                                   huffOut);

    *outputSize = (unsigned int)sizeof(bzip2Header) + huffSize;
    *outputData = malloc(*outputSize);
    if (!(*outputData))
        return freeCompressBuffers(mallocErr, rle1Out, bwtOut, mtfOut, rle2Out,
                                   huffOut);

    memcpy(*outputData, &header, sizeof(bzip2Header));
    memcpy(*outputData + sizeof(bzip2Header), huffOut, huffSize);

    return freeCompressBuffers(success, rle1Out, bwtOut, mtfOut, rle2Out,
                               huffOut);
}

errors bzip2DecompressBlock(unsigned char* inputData, unsigned int inputSize,
                            unsigned char** outputData,
                            unsigned int* outputSize) {
    *outputData = NULL;
    *outputSize = 0;

    if (inputSize < sizeof(bzip2Header)) return corruptedData;

    bzip2Header header;
    memcpy(&header, inputData, sizeof(bzip2Header));

    if (header.compressedSize > inputSize - sizeof(bzip2Header))
        return corruptedData;

    if (header.origSize == 0) {
        return success;
    }

    if (header.rle1Size == 0 || header.rle2Size == 0 || header.bwtIndex == 0 ||
        header.bwtIndex > header.rle1Size) {
        return corruptedData;
    }

    errors status;
    unsigned char* huffIn = inputData + sizeof(bzip2Header);
    unsigned char* rle2Dec = NULL;
    unsigned char* mtfDec = NULL;
    unsigned char* bwtDec = NULL;
    unsigned char* rle1Dec = NULL;
    unsigned int rle2DecSize = 0;
    unsigned int mtfDecSize = 0;

    // 1. Huffman Decode
    status = huffmanDecode(huffIn, header.compressedSize, &rle2Dec,
                           &rle2DecSize, header.rle2Size);
    if (status != success || rle2DecSize != header.rle2Size) {
        return freeDecompressBuffers(status != success ? status : corruptedData,
                                     rle2Dec, mtfDec, bwtDec, rle1Dec);
    }

    // 2. RLE 2 Decode
    status =
        RLE2decode(rle2Dec, rle2DecSize, &mtfDec, &mtfDecSize, header.rle1Size);
    free(rle2Dec);
    rle2Dec = NULL;
    if (status != success || mtfDecSize != header.rle1Size) {
        return freeDecompressBuffers(status != success ? status : corruptedData,
                                     rle2Dec, mtfDec, bwtDec, rle1Dec);
    }

    // 3. MTF Decode
    unsigned char mtfDict[ALPHABET_SIZE];
    unsigned int dictSize = 0;
    for (int i = 0; i < ALPHABET_SIZE; i++) {
        if (IN_USE_GET(header.inUseMap, i)) {
            mtfDict[dictSize++] = (unsigned char)i;
        }
    }

    bwtDec = malloc(header.rle1Size);
    if (!bwtDec)
        return freeDecompressBuffers(mallocErr, rle2Dec, mtfDec, bwtDec,
                                     rle1Dec);

    status = MTFdecode(mtfDec, header.rle1Size, bwtDec, mtfDict, dictSize);
    free(mtfDec);
    mtfDec = NULL;
    if (status != success)
        return freeDecompressBuffers(status, rle2Dec, mtfDec, bwtDec, rle1Dec);

    // 4. BWT Retransform
    rle1Dec = malloc(header.rle1Size);
    if (!rle1Dec)
        return freeDecompressBuffers(mallocErr, rle2Dec, mtfDec, bwtDec,
                                     rle1Dec);

    status = bwtRetransform(bwtDec, header.rle1Size, rle1Dec, header.bwtIndex);
    free(bwtDec);
    bwtDec = NULL;
    if (status != success)
        return freeDecompressBuffers(status, rle2Dec, mtfDec, bwtDec, rle1Dec);

    // 5. RLE 1 Decode
    RLE1info rle1Info;
    RLE1infoInit(&rle1Info, rle1Dec, header.rle1Size);
    status = RLE1decode(&rle1Info, outputData, outputSize, header.origSize);
    free(rle1Dec);
    rle1Dec = NULL;
    if (status != success || *outputSize != header.origSize || !rle1Info.done) {
        if (*outputData) {
            free(*outputData);
            *outputData = NULL;
        }
        *outputSize = 0;
        return freeDecompressBuffers(status != success ? status : corruptedData,
                                     rle2Dec, mtfDec, bwtDec, rle1Dec);
    }

    return freeDecompressBuffers(success, rle2Dec, mtfDec, bwtDec, rle1Dec);
}

#ifndef BZIP2_TEST

#include <sched.h>
#include <stdarg.h>

#include "mtWriteQueue.h"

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

static errors runCompression(const char* filePath, unsigned int blockSize,
                             unsigned long long* totalOrigBytes,
                             unsigned long long* totalCompBytes,
                             unsigned int threadAmount) {
    char outPath[MAX_PATH_LEN];
    int pathLen = snprintf(outPath, sizeof(outPath), "%s.bz2", filePath);
    if (pathLen < 0 || (size_t)pathLen >= sizeof(outPath)) {
        return cleanupRun(fileErr, NULL, NULL, NULL,
                          "Output path too long for: %s\n", filePath);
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

    unsigned int numThreads = resolveThreadAmount(threadAmount);
    unsigned int slotCount = numThreads * SLOT_BUFFER_MULTIPLIER;

    WriteQueue queue;
    errors qStatus =
        initWriteQueue(&queue, slotCount, outputFile, totalOrigBytes,
                       totalCompBytes, "Compression");
    if (qStatus != success) {
        return cleanupRun(qStatus, inputFile, outputFile, NULL, NULL);
    }

    omp_lock_t readLock;
    omp_init_lock(&readLock);
    unsigned long long nextBlockId = 0;
    bool eof = false;

#pragma omp parallel num_threads((int)numThreads) default(none) \
    shared(inputFile, blockSize, readLock, nextBlockId, eof, queue)
    {
        unsigned char* inBuf = NULL;

        while (true) {
            unsigned long long myBlockId = 0;
            unsigned int myInSize = 0;

            omp_set_lock(&readLock);
            if (hasQueueError(&queue) || eof) {
                omp_unset_lock(&readLock);
                break;
            }
            if (!isFreeSlot(&queue, nextBlockId)) {
                omp_unset_lock(&readLock);
                sched_yield();
                continue;
            }

            if (!inBuf) {
                inBuf = malloc(blockSize);
                if (!inBuf) {
                    recordError(
                        &queue, mallocErr,
                        "Error: Out of memory allocating input buffer\n");
                    omp_unset_lock(&readLock);
                    break;
                }
            }

            size_t bytesRead = fread(inBuf, 1, blockSize, inputFile);
            if (ferror(inputFile)) {
                recordError(&queue, fileErr, "Error reading from input file\n");
                eof = true;
                omp_unset_lock(&readLock);
                break;
            }
            if (bytesRead == 0) {
                eof = true;
                omp_unset_lock(&readLock);
                break;
            }

            myBlockId = nextBlockId++;
            myInSize = (unsigned int)bytesRead;
            if (bytesRead < blockSize && feof(inputFile)) {
                eof = true;
            }
            omp_unset_lock(&readLock);

            unsigned char* outBuf = NULL;
            unsigned int outSize = 0;
            errors status =
                bzip2CompressBlock(inBuf, myInSize, &outBuf, &outSize);

            submitAndDrainSlot(&queue, myBlockId, outBuf, outSize, myInSize,
                               status);
        }

        free(inBuf);
    }

    errors finalStatus = queue.firstErr;
    destroyWriteQueue(&queue);
    omp_destroy_lock(&readLock);
    cleanupRun(finalStatus, inputFile, outputFile, NULL, NULL);

    if (finalStatus != success) {
        return finalStatus;
    }

    if (nextBlockId == 0) {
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
                               unsigned long long* totalOrigBytes,
                               unsigned int threadAmount) {
    char outPath[MAX_PATH_LEN];
    size_t len = strlen(filePath);
    int pathLen = 0;
    if (len > 4 && strcmp(filePath + len - 4, ".bz2") == 0) {
        size_t baseLen = len - 4;
        pathLen = snprintf(outPath, sizeof(outPath), "%.*s", (int)baseLen,
                           filePath);
        if (pathLen < 0 || (size_t)pathLen >= sizeof(outPath)) {
            return cleanupRun(fileErr, NULL, NULL, NULL,
                              "Output path too long for: %s\n", filePath);
        }
        FILE* check = fopen(outPath, "rb");
        if (check) {
            fclose(check);
            pathLen = snprintf(outPath, sizeof(outPath), "%.*s.out",
                               (int)baseLen, filePath);
        }
    } else {
        pathLen = snprintf(outPath, sizeof(outPath), "%s.out", filePath);
    }
    if (pathLen < 0 || (size_t)pathLen >= sizeof(outPath)) {
        return cleanupRun(fileErr, NULL, NULL, NULL,
                          "Output path too long for: %s\n", filePath);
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

    unsigned int numThreads = resolveThreadAmount(threadAmount);
    unsigned int slotCount = numThreads * SLOT_BUFFER_MULTIPLIER;

    WriteQueue queue;
    errors qStatus =
        initWriteQueue(&queue, slotCount, outputFile, totalCompBytes,
                       totalOrigBytes, "Decompression");
    if (qStatus != success) {
        return cleanupRun(qStatus, inputFile, outputFile, NULL, NULL);
    }

    omp_lock_t readLock;
    omp_init_lock(&readLock);

    unsigned long long nextBlockId = 0;
    bool eof = false;

#pragma omp parallel num_threads((int)numThreads) default(none) \
    shared(inputFile, readLock, nextBlockId, eof, queue)
    {
        while (true) {
            unsigned long long myBlockId = 0;
            unsigned char* blockBuffer = NULL;
            unsigned int blockSize = 0;

            omp_set_lock(&readLock);
            if (hasQueueError(&queue) || eof) {
                omp_unset_lock(&readLock);
                break;
            }
            if (!isFreeSlot(&queue, nextBlockId)) {
                omp_unset_lock(&readLock);
                sched_yield();
                continue;
            }

            bzip2Header header;
            size_t headerRead =
                fread(&header, 1, sizeof(bzip2Header), inputFile);
            if (ferror(inputFile)) {
                recordError(&queue, fileErr, "Error reading from input file\n");
                eof = true;
                omp_unset_lock(&readLock);
                break;
            }
            if (headerRead == 0) {
                eof = true;
                omp_unset_lock(&readLock);
                break;
            }
            if (headerRead < sizeof(bzip2Header)) {
                recordError(&queue, corruptedData,
                            "Error: Truncated header in block %llu (read "
                            "%zu/%zu bytes)\n",
                            nextBlockId + 1, headerRead, sizeof(bzip2Header));
                eof = true;
                omp_unset_lock(&readLock);
                break;
            }
            if (header.compressedSize >
                UINT_MAX - (unsigned int)sizeof(bzip2Header)) {
                recordError(&queue, corruptedData,
                            "Error: Invalid block size in block %llu\n",
                            nextBlockId + 1);
                eof = true;
                omp_unset_lock(&readLock);
                break;
            }

            blockSize =
                (unsigned int)sizeof(bzip2Header) + header.compressedSize;
            blockBuffer = malloc(blockSize);
            if (!blockBuffer) {
                recordError(&queue, mallocErr,
                            "Error: Out of memory allocating %u bytes for "
                            "block %llu\n",
                            blockSize, nextBlockId + 1);
                eof = true;
                omp_unset_lock(&readLock);
                break;
            }

            memcpy(blockBuffer, &header, sizeof(bzip2Header));

            size_t payloadRead = fread(blockBuffer + sizeof(bzip2Header), 1,
                                       header.compressedSize, inputFile);
            if (ferror(inputFile)) {
                free(blockBuffer);
                recordError(&queue, fileErr, "Error reading from input file\n");
                eof = true;
                omp_unset_lock(&readLock);
                break;
            }
            if (payloadRead < header.compressedSize) {
                free(blockBuffer);
                recordError(&queue, corruptedData,
                            "Error: Truncated payload in block %llu (read "
                            "%zu/%u bytes)\n",
                            nextBlockId + 1, payloadRead,
                            header.compressedSize);
                eof = true;
                omp_unset_lock(&readLock);
                break;
            }

            myBlockId = nextBlockId++;
            omp_unset_lock(&readLock);

            unsigned char* decompressedData = NULL;
            unsigned int decompressedSize = 0;
            errors status = bzip2DecompressBlock(
                blockBuffer, blockSize, &decompressedData, &decompressedSize);
            free(blockBuffer);

            submitAndDrainSlot(&queue, myBlockId, decompressedData,
                               decompressedSize, blockSize, status);
        }
    }

    errors finalStatus = queue.firstErr;
    destroyWriteQueue(&queue);
    omp_destroy_lock(&readLock);
    cleanupRun(finalStatus, inputFile, outputFile, NULL, NULL);

    if (finalStatus != success) {
        return finalStatus;
    }

    if (nextBlockId == 0) {
        printf("File was empty. No blocks decompressed.\n");
    } else {
        printf("Decompressed: %llu -> %llu bytes, Output: %s\n",
               *totalCompBytes, *totalOrigBytes, outPath);
    }

    return success;
}

int main(int argc, char** argv) {
    bzip2CliArgs args;
    errors parseStatus = parseBzip2Cli(argc, argv, &args);
    if (parseStatus != success) return parseStatus;
    if (args.showHelp) return success;

    unsigned long long totalOrigBytes = 0;
    unsigned long long totalCompBytes = 0;

    if (args.decompress) {
        return runDecompression(args.filePath, &totalCompBytes, &totalOrigBytes,
                                args.threadAmount);
    }
    return runCompression(args.filePath, args.blockSize, &totalOrigBytes,
                          &totalCompBytes, args.threadAmount);
}

#endif
