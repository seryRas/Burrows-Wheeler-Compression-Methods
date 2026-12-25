#include <omp.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../bzip2.h"
#include "../bzip3.h"
#include "../mtWriteQueue.h"
#include "test-common.h"

// AI GENERATED FILE
// ============================================================================
//  mtWriteQueue concurrency, ordering, backpressure & error-cleanup tests
// ============================================================================

static bool testQueueInitZeroSlots(void) {
    WriteQueue q;
    unsigned long long inB = 0, outB = 0;
    EXPECT(initWriteQueue(&q, 0, NULL, &inB, &outB, "Test") == configError);
    return true;
}

static bool testQueueOutOfOrderStress(void) {
    // 8 threads submit 400 blocks out of order with backpressure (slotCount=8,
    // so ring buffer wraps 50 times). Every block contains its unique 4-byte
    // ID repeated, and output file must match 0..399 strictly in sequence.
    FILE* tmp = tmpfile();
    EXPECT(tmp != NULL);

    const unsigned int totalBlocks = 400;
    const unsigned int blockBytes = 64;
    const unsigned int numThreads = 8;
    const unsigned int slotCount = numThreads * SLOT_BUFFER_MULTIPLIER;

    unsigned long long totalIn = 0;
    unsigned long long totalOut = 0;
    WriteQueue q;
    EXPECT(initWriteQueue(&q, slotCount, tmp, &totalIn, &totalOut, "Stress") ==
           success);

    omp_lock_t readLock;
    omp_init_lock(&readLock);
    unsigned long long nextBlockId = 0;

#pragma omp parallel num_threads((int)numThreads) default(none) \
    shared(q, readLock, nextBlockId)
    {
        while (true) {
            unsigned long long myId = 0;
            omp_set_lock(&readLock);
            if (hasQueueError(&q) || nextBlockId >= totalBlocks) {
                omp_unset_lock(&readLock);
                break;
            }
            if (!isFreeSlot(&q, nextBlockId)) {
                omp_unset_lock(&readLock);
                sched_yield();
                continue;
            }
            myId = nextBlockId++;
            omp_unset_lock(&readLock);

            // Deliberate uneven work so later blocks regularly finish earlier
            volatile unsigned int spin = 0;
            unsigned int iters = ((myId % 7u) == 0) ? 40000u : 200u;
            for (unsigned int k = 0; k < iters; k++) spin += k;
            (void)spin;

            unsigned char* buf = malloc(blockBytes);
            if (!buf) {
                submitAndDrainSlot(&q, myId, NULL, 0, blockBytes, mallocErr);
                continue;
            }
            unsigned int tag = (unsigned int)myId;
            for (unsigned int i = 0; i < blockBytes; i += 4) {
                memcpy(buf + i, &tag, 4);
            }
            submitAndDrainSlot(&q, myId, buf, blockBytes, blockBytes + 10,
                               success);
        }
    }

    errors finalErr = q.firstErr;
    destroyWriteQueue(&q);
    omp_destroy_lock(&readLock);

    EXPECT(finalErr == success);
    EXPECT(totalIn == (unsigned long long)totalBlocks * (blockBytes + 10));
    EXPECT(totalOut == (unsigned long long)totalBlocks * blockBytes);

    rewind(tmp);
    unsigned char readBuf[64];
    for (unsigned int b = 0; b < totalBlocks; b++) {
        EXPECT(fread(readBuf, 1, blockBytes, tmp) == blockBytes);
        for (unsigned int i = 0; i < blockBytes; i += 4) {
            unsigned int got = 0;
            memcpy(&got, readBuf + i, 4);
            if (got != b) {
                printf("    order mismatch at block %u offset %u: got %u\n", b,
                       i, got);
                fclose(tmp);
                return false;
            }
        }
    }
    fclose(tmp);
    return true;
}

static bool testQueueBackpressureSlowHead(void) {
    // Tight slotCount = 4 with 4 threads, where block 0 is much slower than
    // blocks 1..31 -> exercises isFreeSlot wait + drain without deadlock.
    FILE* tmp = tmpfile();
    EXPECT(tmp != NULL);

    const unsigned int totalBlocks = 32;
    const unsigned int slotCount = 4;
    unsigned long long totalIn = 0, totalOut = 0;
    WriteQueue q;
    EXPECT(initWriteQueue(&q, slotCount, tmp, &totalIn, &totalOut,
                          "Backpressure") == success);

    omp_lock_t readLock;
    omp_init_lock(&readLock);
    unsigned long long nextBlockId = 0;

#pragma omp parallel num_threads(4) default(none) \
    shared(q, readLock, nextBlockId)
    {
        while (true) {
            unsigned long long myId = 0;
            omp_set_lock(&readLock);
            if (hasQueueError(&q) || nextBlockId >= totalBlocks) {
                omp_unset_lock(&readLock);
                break;
            }
            if (!isFreeSlot(&q, nextBlockId)) {
                omp_unset_lock(&readLock);
                sched_yield();
                continue;
            }
            myId = nextBlockId++;
            omp_unset_lock(&readLock);

            if (myId == 0 || myId == 10) {
                volatile unsigned int spin = 0;
                for (unsigned int k = 0; k < 200000u; k++) spin += k;
                (void)spin;
            }

            unsigned char* buf = malloc(1);
            if (buf) buf[0] = (unsigned char)myId;
            submitAndDrainSlot(&q, myId, buf, buf ? 1 : 0, 1,
                               buf ? success : mallocErr);
        }
    }

    errors finalErr = q.firstErr;
    destroyWriteQueue(&q);
    omp_destroy_lock(&readLock);

    EXPECT(finalErr == success);
    EXPECT(totalOut == totalBlocks);

    rewind(tmp);
    unsigned char out[32];
    EXPECT(fread(out, 1, totalBlocks, tmp) == totalBlocks);
    fclose(tmp);
    for (unsigned int i = 0; i < totalBlocks; i++) EXPECT(out[i] == i);
    return true;
}

static bool testQueueMidStreamErrorCleanup(void) {
    // Inject corruptedData at block 5 while later blocks (6..15) already
    // finished and sit in slots -> verify error propagation and zero leaks.
    FILE* tmp = tmpfile();
    EXPECT(tmp != NULL);

    unsigned long long totalIn = 0, totalOut = 0;
    WriteQueue q;
    EXPECT(initWriteQueue(&q, 16, tmp, &totalIn, &totalOut, "ErrTest") ==
           success);

    // Submit blocks 6..12 BEFORE block 5 arrives so they sit buffered in slots
    for (unsigned int id = 6; id <= 12; id++) {
        unsigned char* b = malloc(32);
        memset(b, (unsigned char)id, 32);
        submitAndDrainSlot(&q, id, b, 32, 32, success);
    }
    // Submit blocks 0..4 normally
    for (unsigned int id = 0; id < 5; id++) {
        unsigned char* b = malloc(32);
        memset(b, (unsigned char)id, 32);
        submitAndDrainSlot(&q, id, b, 32, 32, success);
    }
    EXPECT(!hasQueueError(&q));
    EXPECT(totalOut == 5 * 32);

    // Submit block 5 with corruptedData -> must record error, free buffered 6..12
    submitAndDrainSlot(&q, 5, NULL, 0, 32, corruptedData);
    EXPECT(hasQueueError(&q));
    EXPECT(q.firstErr == corruptedData);
    // Blocks 6..12 must NOT have been written after block 5 failed
    EXPECT(totalOut == 5 * 32);

    // Also leave an undrained future slot (block 14) to verify destroyWriteQueue frees it
    unsigned char* leftover = malloc(64);
    submitAndDrainSlot(&q, 14, leftover, 64, 64, success);

    destroyWriteQueue(&q);
    fclose(tmp);
    return true;
}

// ============================================================================
//  CLI parser edge-case tests (bzip2Cli & bzip3Cli)
// ============================================================================

static bool testBzip2CliParsing(void) {
    bzip2CliArgs args;

    // Default arguments
    char* a1[] = {"bzip2", "file.bin"};
    EXPECT(parseBzip2Cli(2, a1, &args) == success);
    EXPECT(!args.decompress && !args.showHelp && args.threadAmount == 0 &&
           args.blockSize == BZIP2_DEFAULT_BLOCK_SIZE &&
           strcmp(args.filePath, "file.bin") == 0);

    // Separate flags + block size
    char* a2[] = {"bzip2", "-d", "-j", "4", "file.bz2", "200"};
    EXPECT(parseBzip2Cli(6, a2, &args) == success);
    EXPECT(args.decompress && args.threadAmount == 4 &&
           args.blockSize == 200u * 1024u);

    // Combined flags -dj8
    char* a3[] = {"bzip2", "-dj8", "file.bz2"};
    EXPECT(parseBzip2Cli(3, a3, &args) == success);
    EXPECT(args.decompress && args.threadAmount == 8);

    // Help flag
    char* a4[] = {"bzip2", "-h"};
    EXPECT(parseBzip2Cli(2, a4, &args) == success && args.showHelp);

    // Error cases
    char* e1[] = {"bzip2"};
    EXPECT(parseBzip2Cli(1, e1, &args) == configError);
    char* e2[] = {"bzip2", "-j", "0", "file.bin"};
    EXPECT(parseBzip2Cli(4, e2, &args) == configError);
    char* e3[] = {"bzip2", "-j", "-2", "file.bin"};
    EXPECT(parseBzip2Cli(4, e3, &args) == configError);
    char* e4[] = {"bzip2", "-j", "abc", "file.bin"};
    EXPECT(parseBzip2Cli(4, e4, &args) == configError);
    char* e4b[] = {"bzip2", "-j", "1025", "file.bin"};
    EXPECT(parseBzip2Cli(4, e4b, &args) == configError);
    char* e5[] = {"bzip2", "-j"};
    EXPECT(parseBzip2Cli(2, e5, &args) == configError);
    char* e6[] = {"bzip2", "file.bin", "0"};
    EXPECT(parseBzip2Cli(3, e6, &args) == configError);
    char* e7[] = {"bzip2", "file.bin", "999999999999"};
    EXPECT(parseBzip2Cli(3, e7, &args) == sizeTooBig);
    char* e8[] = {"bzip2", "-x", "file.bin"};
    EXPECT(parseBzip2Cli(3, e8, &args) == configError);
    char* e9[] = {"bzip2", "a", "100", "extra"};
    EXPECT(parseBzip2Cli(4, e9, &args) == configError);
    return true;
}

static bool testBzip3CliParsing(void) {
    bzip3CliArgs args;

    // Defaults
    char* a1[] = {"bzip3", "file.bin"};
    EXPECT(parseBzip3Cli(2, a1, &args) == success);
    EXPECT(!args.decompress && !args.showHelp && args.threadAmount == 0 &&
           args.blockSize == BZIP3_DEFAULT_BLOCK_SIZE &&
           args.config.lzpSeqSize == BZIP3_DEFAULT_LZP_SEQ &&
           args.config.lzpSkipBytes == BZIP3_DEFAULT_LZP_SKIP &&
           args.config.cmRate == CM_DEFAULT_RATE);

    // All flags together (both attached and separate values)
    char* a2[] = {"bzip3", "-dj6", "-lb32", "-ls", "0", "-lr", "8", "f.bz3",
                  "4096"};
    EXPECT(parseBzip3Cli(9, a2, &args) == success);
    EXPECT(args.decompress && args.threadAmount == 6 &&
           args.config.lzpSkipBytes == 32 && args.config.lzpSeqSize == 0 &&
           args.config.cmRate == 8 && args.blockSize == 4096u * 1024u);

    // Invalid -j / blockSize / unknown flag
    char* e1[] = {"bzip3", "-j", "0", "f"};
    EXPECT(parseBzip3Cli(4, e1, &args) == configError);
    char* e2[] = {"bzip3", "-j", "xyz", "f"};
    EXPECT(parseBzip3Cli(4, e2, &args) == configError);
    char* e2b[] = {"bzip3", "-j", "1025", "f"};
    EXPECT(parseBzip3Cli(4, e2b, &args) == configError);
    char* e3[] = {"bzip3", "f", "-5"};
    EXPECT(parseBzip3Cli(3, e3, &args) == configError);
    char* e4[] = {"bzip3", "f", "999999999999"};
    EXPECT(parseBzip3Cli(3, e4, &args) == sizeTooBig);

    // Invalid -lb/-ls/-lr fall back to defaults cleanly
    char* f1[] = {"bzip3", "-lb", "1", "-ls", "99", "-lr", "0", "f"};
    EXPECT(parseBzip3Cli(8, f1, &args) == success);
    EXPECT(args.config.lzpSkipBytes == BZIP3_DEFAULT_LZP_SKIP &&
           args.config.lzpSeqSize == BZIP3_DEFAULT_LZP_SEQ &&
           args.config.cmRate == CM_DEFAULT_RATE);
    return true;
}

int main(void) {
    testEntry tests[] = {
        {"mtWriteQueue: slotCount == 0 -> configError", testQueueInitZeroSlots},
        {"mtWriteQueue: 8-thread 400-block out-of-order stress",
         testQueueOutOfOrderStress},
        {"mtWriteQueue: tight backpressure with slow block 0",
         testQueueBackpressureSlowHead},
        {"mtWriteQueue: mid-stream error stops writes & frees all slots",
         testQueueMidStreamErrorCleanup},
        {"CLI: parseBzip2Cli flags, -j & error edge cases",
         testBzip2CliParsing},
        {"CLI: parseBzip3Cli flags, -j, -lb/-ls/-lr & error edge cases",
         testBzip3CliParsing},
    };

    return runTests(tests, sizeof(tests) / sizeof(tests[0]));
}
