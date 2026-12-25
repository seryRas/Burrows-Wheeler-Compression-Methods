#ifndef MT_WRITE_QUEUE_H
#define MT_WRITE_QUEUE_H

#include <omp.h>
#include <stdbool.h>
#include <stdio.h>

#include "errors.h"

#define SLOT_BUFFER_MULTIPLIER 2
#define MAX_THREAD_AMOUNT 1024u

typedef struct {
    unsigned char* output;
    unsigned int outputSize;
    unsigned int inputSize;
    errors status;
    bool ready;
} BlockSlot;

typedef struct {
    BlockSlot* slots;
    unsigned int slotCount;
    unsigned long long nextToWrite;
    bool writerActive;
    omp_lock_t writeLock;
    FILE* outputFile;
    unsigned long long* totalInBytes;
    unsigned long long* totalOutBytes;
    errors firstErr;
    int hasError;
    const char* actionName;
} WriteQueue;

unsigned int resolveThreadAmount(unsigned int requested);

errors initWriteQueue(WriteQueue* q, unsigned int slotCount, FILE* outputFile,
                      unsigned long long* totalInBytes,
                      unsigned long long* totalOutBytes,
                      const char* actionName);

void destroyWriteQueue(WriteQueue* q);

void recordError(WriteQueue* q, errors err, const char* errFmt, ...);

bool hasQueueError(WriteQueue* q);

unsigned long long getNextToWrite(WriteQueue* q);

bool isFreeSlot(WriteQueue* q, unsigned long long nextBlock);

void submitAndDrainSlot(WriteQueue* q, unsigned long long blockId,
                        unsigned char* output, unsigned int outputSize,
                        unsigned int inputSize, errors status);

#endif
