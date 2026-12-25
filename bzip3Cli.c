#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bzip3.h"

static void printUsage(const char* progName) {
    fprintf(stderr,
            "Usage: %s [-d] [-j <threads>] [-lb <skip_bytes>] [-ls <seq_size>] "
            "[-lr <rate>] <file_path> [block_size_kb]\n",
            progName);
    fprintf(stderr, "  -d               : Decompress file\n");
    fprintf(stderr,
            "  -j <threads>     : Number of threads (default: all available)\n");
    fprintf(stderr,
            "  -lb <skip_bytes> : LZP minimum match length (%u-%u, default %u)\n",
            MIN_SKIP_BYTES, UCHAR_MAX, BZIP3_DEFAULT_LZP_SKIP);
    fprintf(stderr,
            "  -ls <seq_size>   : LZP context sequence size (0 skips LZP, or "
            "%u-%u, default %u)\n",
            MIN_SEQUENCE_SIZE, MAX_SEQUENCE_SIZE, BZIP3_DEFAULT_LZP_SEQ);
    fprintf(stderr,
            "  -lr <rate>       : CM learning rate (%u-%u, default %u)\n",
            CM_MIN_RATE, CM_MAX_RATE, CM_DEFAULT_RATE);
}

static errors parseThreadAmount(const char* valStr,
                                unsigned int* threadAmount) {
    if (!valStr || valStr[0] == '\0') {
        fprintf(stderr, "Missing value for -j. Must be a positive number.\n");
        return configError;
    }

    errno = 0;
    char* endptr = NULL;
    long long parsed = strtoll(valStr, &endptr, 10);
    if (errno != 0 || endptr == valStr || *endptr != '\0' || parsed <= 0 ||
        parsed > 1024) {
        fprintf(stderr, "Invalid thread count '%s'. Must be 1-1024.\n", valStr);
        return configError;
    }

    *threadAmount = (unsigned int)parsed;
    return success;
}

static unsigned char parseUint8Option(const char* flagName, const char* valStr,
                                      unsigned char minVal,
                                      unsigned char maxVal, bool allowZero,
                                      unsigned char defaultVal) {
    if (!valStr || valStr[0] == '\0') {
        if (allowZero) {
            fprintf(stderr,
                    "Error: Missing value for %s (allowed 0 or %u-%u). Using "
                    "default (%u).\n",
                    flagName, minVal, maxVal, defaultVal);
        } else {
            fprintf(stderr,
                    "Error: Missing value for %s (allowed %u-%u). Using "
                    "default (%u).\n",
                    flagName, minVal, maxVal, defaultVal);
        }
        return defaultVal;
    }

    errno = 0;
    char* endptr = NULL;
    long long parsed = strtoll(valStr, &endptr, 10);
    bool valid = (errno == 0 && endptr != valStr && *endptr == '\0' &&
                  ((allowZero && parsed == 0) ||
                   (parsed >= (long long)minVal &&
                    parsed <= (long long)maxVal)));
    if (!valid) {
        if (allowZero) {
            fprintf(stderr,
                    "Error: Invalid value '%s' for %s (allowed 0 or %u-%u). "
                    "Using default (%u).\n",
                    valStr, flagName, minVal, maxVal, defaultVal);
        } else {
            fprintf(stderr,
                    "Error: Invalid value '%s' for %s (allowed %u-%u). Using "
                    "default (%u).\n",
                    valStr, flagName, minVal, maxVal, defaultVal);
        }
        return defaultVal;
    }

    return (unsigned char)parsed;
}

errors parseBzip3Cli(int argc, char** argv, bzip3CliArgs* args) {
    args->decompress = false;
    args->showHelp = false;
    args->filePath = NULL;
    args->blockSize = BZIP3_DEFAULT_BLOCK_SIZE;
    args->threadAmount = 0;
    args->config.lzpSeqSize = BZIP3_DEFAULT_LZP_SEQ;
    args->config.lzpSkipBytes = BZIP3_DEFAULT_LZP_SKIP;
    args->config.cmRate = CM_DEFAULT_RATE;

    const char* blockSizeStr = NULL;

    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "-lb", 3) == 0) {
            const char* valStr = NULL;
            if (argv[i][3] != '\0') {
                valStr = argv[i] + 3;
            } else if (i + 1 < argc) {
                valStr = argv[++i];
            }
            args->config.lzpSkipBytes =
                parseUint8Option("-lb", valStr, MIN_SKIP_BYTES, UCHAR_MAX,
                                 false, BZIP3_DEFAULT_LZP_SKIP);
        } else if (strncmp(argv[i], "-ls", 3) == 0) {
            const char* valStr = NULL;
            if (argv[i][3] != '\0') {
                valStr = argv[i] + 3;
            } else if (i + 1 < argc) {
                valStr = argv[++i];
            }
            args->config.lzpSeqSize =
                parseUint8Option("-ls", valStr, MIN_SEQUENCE_SIZE,
                                 MAX_SEQUENCE_SIZE, true,
                                 BZIP3_DEFAULT_LZP_SEQ);
        } else if (strncmp(argv[i], "-lr", 3) == 0) {
            const char* valStr = NULL;
            if (argv[i][3] != '\0') {
                valStr = argv[i] + 3;
            } else if (i + 1 < argc) {
                valStr = argv[++i];
            }
            args->config.cmRate =
                parseUint8Option("-lr", valStr, CM_MIN_RATE, CM_MAX_RATE, false,
                                 CM_DEFAULT_RATE);
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            for (int j = 1; argv[i][j] != '\0'; j++) {
                if (argv[i][j] == 'd') {
                    args->decompress = true;
                } else if (argv[i][j] == 'j') {
                    const char* valStr = NULL;
                    if (argv[i][j + 1] != '\0') {
                        valStr = argv[i] + j + 1;
                    } else if (i + 1 < argc) {
                        valStr = argv[++i];
                    }
                    errors status =
                        parseThreadAmount(valStr, &args->threadAmount);
                    if (status != success) return status;
                    break;
                } else if (argv[i][j] == 'h') {
                    printUsage(argv[0]);
                    args->showHelp = true;
                    return success;
                } else {
                    fprintf(stderr, "Unknown option: -%c\n", argv[i][j]);
                    printUsage(argv[0]);
                    return configError;
                }
            }
        } else {
            if (!args->filePath) {
                args->filePath = argv[i];
            } else if (!blockSizeStr) {
                blockSizeStr = argv[i];
            } else {
                fprintf(stderr, "Unexpected extra argument: %s\n", argv[i]);
                printUsage(argv[0]);
                return configError;
            }
        }
    }

    if (!args->filePath) {
        printUsage(argv[0]);
        return configError;
    }

    if (blockSizeStr) {
        char* endptr;
        long long kb = strtoll(blockSizeStr, &endptr, 10);

        if (endptr == blockSizeStr || *endptr != '\0') {
            fprintf(stderr, "Invalid block size. Must be a valid number.\n");
            return configError;
        }

        if (kb <= 0) {
            fprintf(stderr, "Invalid block size. Must be > 0.\n");
            return configError;
        }

        if (kb > (long long)(UINT_MAX / 1024)) {
            fprintf(stderr, "Block size too large. Maximum is %u KB.\n",
                    UINT_MAX / 1024);
            return sizeTooBig;
        }

        args->blockSize = (unsigned int)(kb * 1024);
    }

    return success;
}
