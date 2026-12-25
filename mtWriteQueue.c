#include "mtWriteQueue.h"

#include <stdarg.h>
#include <stdlib.h>

unsigned int resolveThreadAmount(unsigned int requested) {
    unsigned int threads = requested;
    if (threads == 0) {
        int maxThreads = omp_get_max_threads();
        threads = maxThreads > 0 ? (unsigned int)maxThreads : 1;
    }
    if (threads > MAX_THREAD_AMOUNT) threads = MAX_THREAD_AMOUNT;
    return threads;
}

errors initWriteQueue(WriteQueue* q, unsigned int slotCount, FILE* outputFile,
                      unsigned long long* totalInBytes,
                      unsigned long long* totalOutBytes,
                      const char* actionName) {
    if (slotCount == 0) return configError;
    q->slots = calloc(slotCount, sizeof(BlockSlot));
    if (!q->slots) return mallocErr;
    q->slotCount = slotCount;
    q->nextToWrite = 0;
    q->writerActive = false;
    omp_init_lock(&q->writeLock);
    q->outputFile = outputFile;
    q->totalInBytes = totalInBytes;
    q->totalOutBytes = totalOutBytes;
    q->firstErr = success;
    q->hasError = 0;
    q->actionName = actionName;
    return success;
}

void destroyWriteQueue(WriteQueue* q) {
    if (q->slots) {
        for (unsigned int i = 0; i < q->slotCount; i++) {
            free(q->slots[i].output);
        }
        free(q->slots);
        q->slots = NULL;
    }
    omp_destroy_lock(&q->writeLock);
}

void recordError(WriteQueue* q, errors err, const char* errFmt, ...) {
#pragma omp critical(mt_queue_error)
    {
        if (q->firstErr == success) {
            q->firstErr = err;
            if (errFmt) {
                va_list args;
                va_start(args, errFmt);
                vfprintf(stderr, errFmt, args);
                va_end(args);
            }
        }
#pragma omp atomic write
        q->hasError = 1;
    }
}

bool hasQueueError(WriteQueue* q) {
    int err;
#pragma omp atomic read
    err = q->hasError;
    return err != 0;
}

unsigned long long getNextToWrite(WriteQueue* q) {
    unsigned long long val;
#pragma omp atomic read
    val = q->nextToWrite;
    return val;
}

bool isFreeSlot(WriteQueue* q, unsigned long long nextBlock) {
    return (nextBlock - getNextToWrite(q)) < q->slotCount;
}

void submitAndDrainSlot(WriteQueue* q, unsigned long long blockId,
                        unsigned char* output, unsigned int outputSize,
                        unsigned int inputSize, errors status) {
    omp_set_lock(&q->writeLock);
    BlockSlot* mySlot = &q->slots[blockId % q->slotCount];
    mySlot->output = output;
    mySlot->outputSize = outputSize;
    mySlot->inputSize = inputSize;
    mySlot->status = status;
    mySlot->ready = true;

    if (!q->writerActive) {
        q->writerActive = true;
        while (q->slots[q->nextToWrite % q->slotCount].ready) {
            unsigned long long idx = q->nextToWrite;
            BlockSlot* slot = &q->slots[idx % q->slotCount];
            BlockSlot cur = *slot;
            slot->output = NULL;
            slot->outputSize = 0;
            slot->inputSize = 0;
            slot->status = success;
            slot->ready = false;

            omp_unset_lock(&q->writeLock);

            if (!hasQueueError(q)) {
                if (cur.status != success) {
                    recordError(q, cur.status,
                                "%s of block %llu failed with error: %d\n",
                                q->actionName, idx + 1, cur.status);
                } else {
                    if (cur.outputSize > 0) {
                        size_t written = fwrite(cur.output, 1, cur.outputSize,
                                                q->outputFile);
                        if (written < cur.outputSize) {
                            recordError(q, fileErr,
                                        "Error writing data for block %llu\n",
                                        idx + 1);
                        } else {
                            *(q->totalInBytes) += cur.inputSize;
                            *(q->totalOutBytes) += cur.outputSize;
                        }
                    } else {
                        *(q->totalInBytes) += cur.inputSize;
                    }
                }
            }
            free(cur.output);

            omp_set_lock(&q->writeLock);
#pragma omp atomic update
            q->nextToWrite++;
        }
        q->writerActive = false;
    }
    omp_unset_lock(&q->writeLock);
}
