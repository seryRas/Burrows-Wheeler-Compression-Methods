#include "BWT.h"

#include <assert.h>

#define BITVECTOR_BYTE_COUNT(bitCount) (((size_t)(bitCount) + 7u) / 8u)

static inline bool bitvectorGet(const unsigned char* bitvector,
                                unsigned int index) {
    return (bitvector[index >> 3] >> (index & 7u)) & 1u;
}

static inline void bitvectorSet(unsigned char* bitvector, unsigned int index,
                                bool value) {
    unsigned char mask = (unsigned char)(1u << (index & 7u));
    if (value) {
        bitvector[index >> 3] |= mask;
    } else {
        bitvector[index >> 3] &= (unsigned char)~mask;
    }
}

// index is LMS when it is S-type after L-type so index 0 cant be LMS
// sentinel at the end is S-type after L-type so its always LMS
// no two LMS can be next to each other so there is at most half of them
static inline bool isLms(const unsigned char* typedOut, unsigned int index) {
    return index > 0 && bitvectorGet(typedOut, index) == S_TYPE &&
           bitvectorGet(typedOut, index - 1) == L_TYPE;
}

// fills one reusable bucketBounds array with bucket starts or ends from counts
static inline void fillBucketBounds(unsigned int* bucketBounds,
                                    const unsigned int* counts,
                                    unsigned int alphabetSize, bool end) {
    unsigned int count = 1;
    if (end) {
        for (unsigned int i = 0; i < alphabetSize; i++) {
            count += counts[i];
            bucketBounds[i] = count - 1;
        }
    } else {
        for (unsigned int i = 0; i < alphabetSize; i++) {
            bucketBounds[i] = count;
            count += counts[i];
        }
    }
}

errors recursiveSais(const unsigned int* input, unsigned int* suffixArr,
                     unsigned int inputSize, unsigned int alphabetSize,
                     unsigned int freeSpace);

// ===================== Recursive (unsigned int) SA-IS =====================

// starts from 0 because reduced string already has 0 as sentinel at the end
static inline void fillBucketBoundsRec(unsigned int* bucketBounds,
                                       const unsigned int* counts,
                                       unsigned int alphabetSize, bool end) {
    unsigned int count = 0;
    if (end) {
        for (unsigned int i = 0; i < alphabetSize; i++) {
            count += counts[i];
            bucketBounds[i] = count - 1;
        }
    } else {
        for (unsigned int i = 0; i < alphabetSize; i++) {
            bucketBounds[i] = count;
            count += counts[i];
        }
    }
}

// counts frequencies and builds bucket bounds in one array when charCounts doesnt fit
static inline void computeBucketBoundsRec(const unsigned int* input,
                                          unsigned int inputSize,
                                          unsigned int* bucketBounds,
                                          unsigned int alphabetSize, bool end) {
    memset(bucketBounds, 0, sizeof(unsigned int) * (size_t)alphabetSize);
    for (unsigned int i = 0; i < inputSize; i++) {
        bucketBounds[input[i]]++;
    }
    unsigned int count = 0;
    if (end) {
        for (unsigned int i = 0; i < alphabetSize; i++) {
            count += bucketBounds[i];
            bucketBounds[i] = count - 1;
        }
    } else {
        for (unsigned int i = 0; i < alphabetSize; i++) {
            unsigned int c = bucketBounds[i];
            bucketBounds[i] = count;
            count += c;
        }
    }
}

static inline void prepareBucketBoundsRec(const unsigned int* input,
                                          unsigned int inputSize,
                                          const unsigned int* charCounts,
                                          unsigned int* bucketBounds,
                                          unsigned int alphabetSize, bool end) {
    if (charCounts) {
        fillBucketBoundsRec(bucketBounds, charCounts, alphabetSize, end);
    } else {
        computeBucketBoundsRec(input, inputSize, bucketBounds, alphabetSize,
                               end);
    }
}

// last element is sentinel 0 so its S-type and the one before is L-type
// typedOutput comes from calloc so L-type bits are already 0 and only S-type is written
void sortTypesRec(unsigned int inputSize, const unsigned int* input,
                  unsigned char* typedOutput, unsigned int* charCountArr,
                  unsigned int alphabetSize) {
    if (inputSize == 0) return;

    bitvectorSet(typedOutput, inputSize - 1, S_TYPE);
    if (charCountArr) {
        memset(charCountArr, 0, sizeof(unsigned int) * (size_t)alphabetSize);
        charCountArr[input[inputSize - 1]]++;
    }

    if (inputSize < 2) return;

    bool nextType = L_TYPE;
    if (charCountArr) charCountArr[input[inputSize - 2]]++;

    unsigned int i = inputSize - 2;
    while (i-- > 0) {
        bool curType =
            (input[i] < input[i + 1]) || (input[i] == input[i + 1] && nextType);
        if (curType) bitvectorSet(typedOutput, i, S_TYPE);
        nextType = curType;
        if (charCountArr) charCountArr[input[i]]++;
    }
}

static inline void fillLmsRec(const unsigned char* typedOut,
                              unsigned int* bucketEnd, unsigned int* suffArr,
                              unsigned int inputSize,
                              const unsigned int* input) {
    for (unsigned int i = 1; i < inputSize; i++) {
        if (isLms(typedOut, i)) {
            suffArr[bucketEnd[input[i]]--] = i;
        }
    }
}

void lInductionSortRec(unsigned int* suffixArray, unsigned int* bucketBegin,
                       const unsigned char* typedIdx, const unsigned int* input,
                       unsigned int inputSize) {
    for (unsigned int i = 0; i < inputSize; i++) {
        if (suffixArray[i] == EMPTY_IDX || suffixArray[i] == 0) continue;
        unsigned int indexBefore = suffixArray[i] - 1;
        assert(indexBefore != EMPTY_IDX);

        if (bitvectorGet(typedIdx, indexBefore) == L_TYPE) {
            suffixArray[bucketBegin[input[indexBefore]]++] = indexBefore;
        }
    }
}

void sInductionSortRec(unsigned int* suffixArray, unsigned int* bucketEnd,
                       const unsigned char* typedIdx, const unsigned int* input,
                       unsigned int inputSize) {
    unsigned int i = inputSize;
    while ((i--) > 0) {
        if (suffixArray[i] == EMPTY_IDX || suffixArray[i] == 0) continue;
        unsigned int indexBefore = suffixArray[i] - 1;

        if (bitvectorGet(typedIdx, indexBefore) == S_TYPE) {
            suffixArray[bucketEnd[input[indexBefore]]--] = indexBefore;
        }
    }
}

bool compareLmsSubstringsRec(const unsigned int* input,
                             const unsigned char* typedIdx, unsigned int s1Idx,
                             unsigned int s2Idx, unsigned int sentinel) {
    for (unsigned int i = 0;; i++) {
        unsigned int i1 = s1Idx + i;
        unsigned int i2 = s2Idx + i;
        if (i1 == sentinel || i2 == sentinel) return false;
        if (input[i1] != input[i2] ||
            bitvectorGet(typedIdx, i1) != bitvectorGet(typedIdx, i2)) {
            return false;
        }
        if (i > 0) {
            bool endS1 = isLms(typedIdx, i1);
            bool endS2 = isLms(typedIdx, i2);
            if (endS1 || endS2) return endS1 && endS2;
        }
    }
}

// packs LMS to the start of sufArr and writes names at lmsCount + (index >> 1)
// index >> 1 cant collide because LMS arent adjacent and stays inside sufArr
// if duplicates exist packs reduced string to the end of len + freeSpace so child gets merged freeSpace
errors findSameSubstringsRec(const unsigned int* input, unsigned int* sufArr,
                             const unsigned char* typedOut, unsigned int len,
                             unsigned int freeSpace,
                             unsigned int* lmsCountOut) {
    unsigned int lmsCount = 0;
    for (unsigned int i = 0; i < len; i++) {
        if (isLms(typedOut, sufArr[i])) {
            sufArr[lmsCount++] = sufArr[i];
        }
    }

    memset(sufArr + lmsCount, 0xFF,
           sizeof(unsigned int) * (size_t)(len - lmsCount));

    unsigned int lastLmsIndex = EMPTY_IDX;
    unsigned int name = 0;
    for (unsigned int i = 0; i < lmsCount; i++) {
        unsigned int index = sufArr[i];
        bool diff = (lastLmsIndex != EMPTY_IDX) &&
                    !compareLmsSubstringsRec(input, typedOut, lastLmsIndex,
                                             index, len - 1);
        if (diff) name++;
        lastLmsIndex = index;
        sufArr[lmsCount + (index >> 1)] = name;
    }

    if (name + 1 < lmsCount) {
        unsigned int dest = len + freeSpace - 1;
        for (unsigned int i = len; i-- > lmsCount;) {
            if (sufArr[i] != EMPTY_IDX) {
                sufArr[dest--] = sufArr[i];
            }
        }
        assert(dest + 1 == len + freeSpace - lmsCount);
        unsigned int* reducedStr = sufArr + len + freeSpace - lmsCount;

        errors err = recursiveSais(reducedStr, sufArr, lmsCount, name + 1,
                                   len + freeSpace - 2u * lmsCount);
        if (err != success) return err;

        unsigned int j = 0;
        for (unsigned int i = 1; i < len; i++) {
            if (isLms(typedOut, i)) {
                reducedStr[j++] = i;
            }
        }
        assert(j == lmsCount);
        for (unsigned int k = 0; k < lmsCount; k++) {
            sufArr[k] = reducedStr[sufArr[k]];
        }
    }

    *lmsCountOut = lmsCount;
    return success;
}

// moves sorted LMS from start of sufArr to bucket ends from right to left
// works in place because bucketEnd is always >= i so it never overwrites unread values
static inline void finalLmsFillRec(const unsigned int* input,
                                   unsigned int indexAmount,
                                   unsigned int* bucketEnd,
                                   unsigned int* sufArr) {
    for (unsigned int i = indexAmount; i-- > 0;) {
        unsigned int index = sufArr[i];
        sufArr[i] = EMPTY_IDX;
        sufArr[bucketEnd[input[index]]--] = index;
    }
}

// reuses unused middle freeSpace after suffixArr for charCounts and bucketBounds when alphabetSize fits
// falls back to one heapBucket that gets freed before recursing so at most one exists at once
errors recursiveSais(const unsigned int* input, unsigned int* suffixArr,
                     unsigned int inputSize, unsigned int alphabetSize,
                     unsigned int freeSpace) {
    unsigned char* typedOut =
        calloc(BITVECTOR_BYTE_COUNT(inputSize), sizeof(unsigned char));
    if (!typedOut) return mallocErr;

    unsigned int* charCounts = NULL;
    unsigned int* bucketBounds = NULL;
    unsigned int* heapBucket = NULL;

    if (alphabetSize <= freeSpace / 2u) {
        charCounts = suffixArr + inputSize;
        bucketBounds = suffixArr + inputSize + alphabetSize;
    } else if (alphabetSize <= freeSpace) {
        bucketBounds = suffixArr + inputSize;
    } else {
        heapBucket = malloc(sizeof(unsigned int) * (size_t)alphabetSize);
        if (!heapBucket) {
            free(typedOut);
            return mallocErr;
        }
        bucketBounds = heapBucket;
    }

    sortTypesRec(inputSize, input, typedOut, charCounts, alphabetSize);

    memset(suffixArr, 0xFF, sizeof(unsigned int) * (size_t)inputSize);
    prepareBucketBoundsRec(input, inputSize, charCounts, bucketBounds,
                           alphabetSize, true);
    fillLmsRec(typedOut, bucketBounds, suffixArr, inputSize, input);

    prepareBucketBoundsRec(input, inputSize, charCounts, bucketBounds,
                           alphabetSize, false);
    lInductionSortRec(suffixArr, bucketBounds, typedOut, input, inputSize);

    prepareBucketBoundsRec(input, inputSize, charCounts, bucketBounds,
                           alphabetSize, true);
    sInductionSortRec(suffixArr, bucketBounds, typedOut, input, inputSize);

    free(heapBucket);
    heapBucket = NULL;
    charCounts = NULL;
    bucketBounds = NULL;

    unsigned int lmsCount = 0;
    errors err = findSameSubstringsRec(input, suffixArr, typedOut, inputSize,
                                       freeSpace, &lmsCount);
    if (err != success) {
        free(typedOut);
        return err;
    }

    if (alphabetSize <= freeSpace / 2u) {
        charCounts = suffixArr + inputSize;
        bucketBounds = suffixArr + inputSize + alphabetSize;
        memset(charCounts, 0, sizeof(unsigned int) * (size_t)alphabetSize);
        for (unsigned int i = 0; i < inputSize; i++) {
            charCounts[input[i]]++;
        }
    } else if (alphabetSize <= freeSpace) {
        bucketBounds = suffixArr + inputSize;
    } else {
        heapBucket = malloc(sizeof(unsigned int) * (size_t)alphabetSize);
        if (!heapBucket) {
            free(typedOut);
            return mallocErr;
        }
        bucketBounds = heapBucket;
    }

    memset(suffixArr + lmsCount, 0xFF,
           sizeof(unsigned int) * (size_t)(inputSize - lmsCount));
    prepareBucketBoundsRec(input, inputSize, charCounts, bucketBounds,
                           alphabetSize, true);
    finalLmsFillRec(input, lmsCount, bucketBounds, suffixArr);

    prepareBucketBoundsRec(input, inputSize, charCounts, bucketBounds,
                           alphabetSize, false);
    lInductionSortRec(suffixArr, bucketBounds, typedOut, input, inputSize);

    prepareBucketBoundsRec(input, inputSize, charCounts, bucketBounds,
                           alphabetSize, true);
    sInductionSortRec(suffixArr, bucketBounds, typedOut, input, inputSize);

    free(heapBucket);
    free(typedOut);
    return success;
}

// true == S-type    false == L-type
// sorts types (typedOutput[i] = type of i char sentinel at inputSize)
// counts amount of times there is value (charCountArr[i] = amount of ASCII[i])
int sortTypes(unsigned int inputSize, const unsigned char* input,
              unsigned char* typedOutput, unsigned int* charCountArr) {
    bitvectorSet(typedOutput, inputSize, S_TYPE);
    bool nextType = L_TYPE;
    charCountArr[input[inputSize - 1]]++;

    unsigned int i = inputSize - 1;
    while (i-- > 0) {
        bool curType =
            (input[i] < input[i + 1]) || (input[i] == input[i + 1] && nextType);
        if (curType) bitvectorSet(typedOutput, i, S_TYPE);
        nextType = curType;

        if ((++charCountArr[input[i]]) == inputSize) return ALL_SAME_INPUT;
    }
    return EXIT_SUCCESS;
}

static inline void fillLms(const unsigned char* typedOut,
                           unsigned int* bucketEnd, unsigned int* suffArr,
                           unsigned int inputSize, const unsigned char* input) {
    suffArr[0] = inputSize;
    for (unsigned int i = 1; i < inputSize; i++) {
        if (isLms(typedOut, i)) {
            suffArr[bucketEnd[input[i]]--] = i;
        }
    }
}

void lInductionSort(unsigned int* suffixArray, unsigned int* bucketBegin,
                    const unsigned char* typedIdx, const unsigned char* input,
                    unsigned int inputSize) {
    for (unsigned int i = 0; i < inputSize + 1; i++) {
        if (suffixArray[i] == EMPTY_IDX || suffixArray[i] == 0) continue;
        unsigned int indexBefore = suffixArray[i] - 1;
        assert(indexBefore != EMPTY_IDX);

        if (bitvectorGet(typedIdx, indexBefore) == L_TYPE) {
            suffixArray[bucketBegin[input[indexBefore]]++] = indexBefore;
        }
    }
}

void sInductionSort(unsigned int* suffixArray, unsigned int* bucketEnd,
                    const unsigned char* typedIdx, const unsigned char* input,
                    unsigned int inputSize) {
    unsigned int i = inputSize + 1;
    while ((i--) > 0) {
        if (suffixArray[i] == EMPTY_IDX || suffixArray[i] == 0) continue;
        unsigned int indexBefore = suffixArray[i] - 1;

        if (bitvectorGet(typedIdx, indexBefore) == S_TYPE) {
            suffixArray[bucketEnd[input[indexBefore]]--] = indexBefore;
        }
    }
}

bool compareLmsSubstrings(const unsigned char* input,
                          const unsigned char* typedIdx, unsigned int s1Idx,
                          unsigned int s2Idx, unsigned int inputSize) {
    for (unsigned int i = 0;; i++) {
        unsigned int i1 = s1Idx + i;
        unsigned int i2 = s2Idx + i;
        if (i1 == inputSize || i2 == inputSize) return false;
        if (input[i1] != input[i2] ||
            bitvectorGet(typedIdx, i1) != bitvectorGet(typedIdx, i2)) {
            return false;
        }
        if (i > 0) {
            bool endS1 = isLms(typedIdx, i1);
            bool endS2 = isLms(typedIdx, i2);
            if (endS1 || endS2) return endS1 && endS2;
        }
    }
}

// packs LMS to the start of sufArr and writes names at lmsCount + (index >> 1)
// index >> 1 cant collide because LMS arent adjacent and stays inside sufArr
// if duplicates exist packs reduced string to the right end and passes middle gap as freeSpace
errors findSameSubstrings(const unsigned char* input, unsigned int* sufArr,
                          const unsigned char* typedOut, unsigned int len,
                          unsigned int* lmsCountOut) {
    unsigned int saLen = len + 1;

    unsigned int lmsCount = 0;
    for (unsigned int i = 0; i < saLen; i++) {
        if (isLms(typedOut, sufArr[i])) {
            sufArr[lmsCount++] = sufArr[i];
        }
    }

    memset(sufArr + lmsCount, 0xFF,
           sizeof(unsigned int) * (size_t)(saLen - lmsCount));

    unsigned int lastLmsIndex = EMPTY_IDX;
    unsigned int name = 0;
    for (unsigned int i = 0; i < lmsCount; i++) {
        unsigned int index = sufArr[i];
        bool diff = (lastLmsIndex != EMPTY_IDX) &&
                    !compareLmsSubstrings(input, typedOut, lastLmsIndex, index,
                                          len);
        if (diff) name++;
        lastLmsIndex = index;
        sufArr[lmsCount + (index >> 1)] = name;
    }

    if (name + 1 < lmsCount) {
        unsigned int dest = saLen - 1;
        for (unsigned int i = saLen; i-- > lmsCount;) {
            if (sufArr[i] != EMPTY_IDX) {
                sufArr[dest--] = sufArr[i];
            }
        }
        assert(dest + 1 == saLen - lmsCount);
        unsigned int* reducedStr = sufArr + saLen - lmsCount;

        errors err = recursiveSais(reducedStr, sufArr, lmsCount, name + 1,
                                   saLen - 2u * lmsCount);
        if (err != success) return err;

        unsigned int j = 0;
        for (unsigned int i = 1; i < saLen; i++) {
            if (isLms(typedOut, i)) {
                reducedStr[j++] = i;
            }
        }
        assert(j == lmsCount);
        for (unsigned int k = 0; k < lmsCount; k++) {
            sufArr[k] = reducedStr[sufArr[k]];
        }
    }

    *lmsCountOut = lmsCount;
    return success;
}

// moves sorted LMS from start of sufArr to bucket ends from right to left
// sufArr[0] is sentinel so stops at 1 and bucketEnd is always >= i
static inline void finalLmsFill(const unsigned char* input,
                                unsigned int inputSize,
                                unsigned int indexAmount,
                                unsigned int* bucketEnd, unsigned int* sufArr) {
    for (unsigned int i = indexAmount; i-- > 1;) {
        unsigned int index = sufArr[i];
        sufArr[i] = EMPTY_IDX;
        sufArr[bucketEnd[input[index]]--] = index;
    }
    assert(sufArr[0] == inputSize);
    (void)inputSize;
}

errors bwtTransform(unsigned char* input, unsigned int inputSize,
                    unsigned char* output, unsigned int* bwtIndex) {
    if (inputSize == 0) return emptyInput;
    if (inputSize >= UINT_MAX) return sizeTooBig;
    if (inputSize == 1) {
        output[0] = input[0];
        *bwtIndex = 1;
        return success;
    }

    unsigned int saLen = inputSize + 1;
    unsigned char* typedOut =
        calloc(BITVECTOR_BYTE_COUNT(saLen), sizeof(unsigned char));
    if (!typedOut) return mallocErr;

    unsigned int charCounts[ALPHABET_SIZE] = {0};
    if (sortTypes(inputSize, input, typedOut, charCounts) == ALL_SAME_INPUT) {
        *bwtIndex = inputSize;
        memcpy(output, input, inputSize);
        free(typedOut);
        return success;
    }

    unsigned int* suffixArr = malloc((size_t)saLen * sizeof(unsigned int));
    if (!suffixArr) {
        free(typedOut);
        return mallocErr;
    }

    unsigned int bucketBounds[ALPHABET_SIZE];
    memset(suffixArr, 0xFF, (size_t)saLen * sizeof(unsigned int));

    fillBucketBounds(bucketBounds, charCounts, ALPHABET_SIZE, true);
    fillLms(typedOut, bucketBounds, suffixArr, inputSize, input);

    fillBucketBounds(bucketBounds, charCounts, ALPHABET_SIZE, false);
    lInductionSort(suffixArr, bucketBounds, typedOut, input, inputSize);

    fillBucketBounds(bucketBounds, charCounts, ALPHABET_SIZE, true);
    sInductionSort(suffixArr, bucketBounds, typedOut, input, inputSize);

    unsigned int lmsCount = 0;
    errors err =
        findSameSubstrings(input, suffixArr, typedOut, inputSize, &lmsCount);
    if (err != success) {
        free(typedOut);
        free(suffixArr);
        return err;
    }

    memset(suffixArr + lmsCount, 0xFF,
           (size_t)(saLen - lmsCount) * sizeof(unsigned int));
    fillBucketBounds(bucketBounds, charCounts, ALPHABET_SIZE, true);
    finalLmsFill(input, inputSize, lmsCount, bucketBounds, suffixArr);

    fillBucketBounds(bucketBounds, charCounts, ALPHABET_SIZE, false);
    lInductionSort(suffixArr, bucketBounds, typedOut, input, inputSize);

    fillBucketBounds(bucketBounds, charCounts, ALPHABET_SIZE, true);
    sInductionSort(suffixArr, bucketBounds, typedOut, input, inputSize);

    free(typedOut);

    unsigned int packedIdx = 0;
    for (unsigned int i = 0; i <= inputSize; i++) {
        if (suffixArr[i] == 0) {
            *bwtIndex = i;
        } else {
            output[packedIdx++] = input[suffixArr[i] - 1];
        }
    }

    free(suffixArr);
    return success;
}

errors bwtRetransform(unsigned char* input, unsigned int inputSize,
                      unsigned char* output, unsigned int bwtIndex) {
    if (inputSize == 0) return emptyInput;
    if (inputSize >= UINT_MAX) return sizeTooBig;

    if (bwtIndex > inputSize || bwtIndex == 0) {
        return generalError;
    }

    unsigned int* lf = malloc(sizeof(unsigned int) * (size_t)inputSize);
    if (!lf) return mallocErr;

    unsigned int count[ALPHABET_SIZE] = {0};
    for (unsigned int i = 0; i < inputSize; i++) {
        count[input[i]]++;
    }

    unsigned int fStart[ALPHABET_SIZE] = {0};
    unsigned int sum = 1;
    for (int i = 0; i < ALPHABET_SIZE; i++) {
        fStart[i] = sum;
        sum += count[i];
    }

    for (unsigned int i = 0; i < inputSize; i++) {
        lf[i] = fStart[input[i]]++;
    }

    unsigned int currPacked = 0;
    for (unsigned int i = inputSize; i-- > 0;) {
        output[i] = input[currPacked];
        unsigned int nextRow = lf[currPacked];

        if ((i > 0 && nextRow == bwtIndex) || (i == 0 && nextRow != bwtIndex)) {
            free(lf);
            return corruptedData;
        }

        if (nextRow < bwtIndex) {
            currPacked = nextRow;
        } else if (nextRow > bwtIndex) {
            currPacked = nextRow - 1;
        } else {
            currPacked = 0;
        }
    }

    free(lf);
    return success;
}
